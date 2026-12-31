// A tick's systems as tasks (purr/jobs.h): what a system whose chunks go in
// pieces is called with, and when. The pool here is one thread that says it
// has eight, so nothing rests on how threads fall.

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/jobs.h"
#include "purr/time.h"
#include "purr_test.h"

static void alone_run(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

static uint32_t asked;

static void count_more(void *self, const uint32_t count)
{
    (void)self;
    asked += count;
}

static char happened[128];

static void note(const char what)
{
    const size_t n = strlen(happened);
    if (n + 1 < sizeof happened) happened[n] = what;
}

static uint32_t pieces_seen[3];
static uint32_t tasks_run[3];

static uint32_t heavy_count(const void *world, uint64_t *work)
{
    (void)world;
    *work = UINT64_C(1) << 32;
    return 2;
}

static uint32_t light_count(const void *world, uint64_t *work)
{
    (void)world;
    *work = 1;
    return 1;
}

#define SYSTEM(n, letter)                                                        \
    static void run_##n(void *world, const uint32_t task, const uint32_t pieces) \
    {                                                                            \
        (void)world;                                                             \
        (void)task;                                                              \
        pieces_seen[n] = pieces;                                                 \
        tasks_run[n]++;                                                          \
        note(letter);                                                            \
    }
SYSTEM(0, 'a')
SYSTEM(1, 'b')
SYSTEM(2, 'c')

static void own_1(void *world)
{
    (void)world;
    note('[');
}

static void done_1(void *world)
{
    (void)world;
    note(']');
}

static void own_2(void *world)
{
    (void)world;
    note('(');
}

PURR_TEST(jobs_pieces_are_begun_and_ended_around_their_system)
{
    static const uint32_t after_first[1] = {0}, after_second[1] = {1};
    const purr_system_tasks systems[3] = {
        {.count = heavy_count, .run = run_0, .splits = true, .name = "first"},
        {.count = heavy_count, .run = run_1, .own = own_1, .done = done_1, .splits = true, .wait_count = 1, .waits = after_first,
         .name = "second"},
        {.count = light_count, .run = run_2, .own = own_2, .splits = true, .wait_count = 1, .waits = after_second, .name = "third"},
    };
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 3, NULL, &queue, &entities};
    const purr_jobs eight = {.threads = 8, .run = alone_run, .more = count_more};
    memset(happened, 0, sizeof happened);
    memset(pieces_seen, 0, sizeof pieces_seen);
    memset(tasks_run, 0, sizeof tasks_run);
    asked = 0;
    purr_run_systems(NULL, &tick, &eight);
    PURR_CHECK(pieces_seen[0] == 8 && tasks_run[0] == 16);
    PURR_CHECK(pieces_seen[1] == 8 && tasks_run[1] == 16);
    PURR_CHECK(pieces_seen[2] == 1 && tasks_run[2] == 1);
    PURR_CHECK(strcmp(happened, "aaaaaaaaaaaaaaaa[bbbbbbbbbbbbbbbb]c") == 0);
    if (strcmp(happened, "aaaaaaaaaaaaaaaa[bbbbbbbbbbbbbbbb]c") != 0) printf("    it went %s\n", happened);
    PURR_CHECK(asked >= 15);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

static uint32_t many_count(const void *world, uint64_t *work)
{
    (void)world;
    *work = 64u * 1000u;
    return 64;
}

static uint32_t many_seen[64];

static void run_many(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    pieces_seen[2] = pieces;
    tasks_run[2]++;
    if (task < 64u) many_seen[task]++;
}

PURR_TEST(jobs_cheap_tasks_are_taken_a_few_at_a_time)
{
    static const uint32_t after_first[1] = {0};
    const purr_system_tasks systems[2] = {
        {.count = heavy_count, .run = run_0, .splits = true, .name = "first"},
        {.count = many_count, .run = run_many, .splits = true, .wait_count = 1, .waits = after_first, .name = "many"},
    };
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 2, NULL, &queue, &entities};
    const purr_jobs eight = {.threads = 8, .run = alone_run, .more = count_more};
    memset(pieces_seen, 0, sizeof pieces_seen);
    memset(tasks_run, 0, sizeof tasks_run);
    memset(many_seen, 0, sizeof many_seen);
    asked = 0;
    purr_run_systems(NULL, &tick, &eight);
    PURR_CHECK(tasks_run[0] == 16 && tasks_run[2] == 64 && pieces_seen[2] == 1);
    bool once = true;
    for (uint32_t i = 0; i < 64u; i++) once &= many_seen[i] == 1u;
    PURR_CHECK(once);
    PURR_CHECK(asked == 7);
    if (asked != 7) printf("    asked for %u threads\n", asked);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// A tick on one thread, whose system's parallel loops are each worth threads
// or not, as they find themselves: the pool comes in for the costly one alone,
// and a loop inside its steps runs where it is.
static uint32_t rounds;
static uint32_t prepared;
static uint32_t steps_seen[3][40];

static void counted_round(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, 1); // Another thread first: it takes every step
    work(context, 0);
}

static void prepare_thread(void *world)
{
    (void)world;
    prepared++;
}

static void inner_step(void *context, const uint32_t task)
{
    (void)context;
    if (task < 40u) steps_seen[2][task]++;
}

static void costly_step(void *context, const uint32_t task)
{
    (void)context;
    if (task < 40u) steps_seen[0][task]++;
    if (task == 0) purr_parallel_for(40, inner_step, NULL, UINT64_C(1) << 40);
}

static void cheap_step(void *context, const uint32_t task)
{
    (void)context;
    if (task < 40u) steps_seen[1][task]++;
}

static void run_loops(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)task;
    (void)pieces;
    purr_parallel_for(40, costly_step, NULL, UINT64_C(1) << 40);
    purr_parallel_for(40, cheap_step, NULL, 40);
}

PURR_TEST(jobs_costly_loops_in_a_tick_on_one_thread_call_threads_in)
{
    const purr_system_tasks systems[1] = {{.count = light_count, .run = run_loops, .name = "loops"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 1, prepare_thread, &queue, &entities};
    const purr_jobs eight = {.threads = 8, .run = counted_round};
    rounds = 0;
    prepared = 0;
    memset(steps_seen, 0, sizeof steps_seen);
    purr_run_systems(NULL, &tick, &eight);
    PURR_CHECK(rounds == 1u);
    PURR_CHECK(prepared == 2u); // The tick's thread, and the other one before its first step
    bool once = true;
    for (uint32_t k = 0; k < 3u; k++) {
        for (uint32_t i = 0; i < 40u; i++) once &= steps_seen[k][i] == 1u;
    }
    PURR_CHECK(once);
    // With no pool, or one thread, the same loops run in order
    rounds = 0;
    purr_run_systems(NULL, &tick, NULL);
    PURR_CHECK(rounds == 0u);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// Outside a tick, between purr_loops_enter and purr_loops_leave (a frame's
// views): a costly loop takes the pool's threads in a round of its own, a
// cheap one and a loop inside a step run in order, and after leave none do.
PURR_TEST(jobs_loops_outside_a_tick_call_a_frames_pool_in)
{
    const purr_jobs eight = {.threads = 8, .run = counted_round};
    const purr_jobs one = {.threads = 1, .run = counted_round};
    rounds = 0;
    memset(steps_seen, 0, sizeof steps_seen);
    run_loops(NULL, 0, 1); // No pool yet
    PURR_CHECK(rounds == 0u);
    const purr_jobs *const before = purr_loops_enter(&eight);
    PURR_CHECK(before == NULL);
    run_loops(NULL, 0, 1);
    PURR_CHECK(rounds == 1u); // The costly loop's; not the cheap one's, nor the one inside a step
    PURR_CHECK(purr_loops_enter(&one) == &eight); // A pool of one thread is none
    run_loops(NULL, 0, 1);
    PURR_CHECK(rounds == 1u);
    purr_loops_leave(&eight);
    run_loops(NULL, 0, 1);
    PURR_CHECK(rounds == 2u);
    purr_loops_leave(before);
    run_loops(NULL, 0, 1);
    PURR_CHECK(rounds == 2u);
    bool each = true;
    for (uint32_t k = 0; k < 3u; k++) {
        for (uint32_t i = 0; i < 40u; i++) each &= steps_seen[k][i] == 5u;
    }
    PURR_CHECK(each);
}

// A frame's loop of a few steps purrc reckons at little, each of which takes a
// quarter of a millisecond: on a pool that times its work it runs in order the
// first time and goes to the pool from the second, by what it took; on one
// that doesn't, never. A loop that says it has no work to share stays put.
static uint32_t slow_steps;

static void slow_step(void *context, const uint32_t task)
{
    (void)context;
    (void)task;
    slow_steps++;
    const uint64_t until = purr_time_now_ns() + 250000u;
    while (purr_time_now_ns() < until) {
    }
}

PURR_TEST(jobs_a_frames_costly_steps_go_to_the_pool_once_timed)
{
    const purr_jobs timed = {.threads = 8, .run = counted_round, .timed = true};
    const purr_jobs untimed = {.threads = 8, .run = counted_round};
    rounds = 0;
    slow_steps = 0;
    const purr_jobs *const before = purr_loops_enter(&untimed);
    for (int i = 0; i < 3; i++) purr_parallel_for(4, slow_step, NULL, 4000);
    PURR_CHECK(rounds == 0u);
    purr_loops_leave(before);
    purr_loops_enter(&timed);
    purr_parallel_for(4, slow_step, NULL, 4000);
    PURR_CHECK(rounds == 0u); // Nothing measured yet: purrc's reckoning alone
    purr_parallel_for(4, slow_step, NULL, 4000);
    purr_parallel_for(4, slow_step, NULL, 4000);
    PURR_CHECK(rounds == 2u);
    purr_parallel_for(1, slow_step, NULL, 1000); // One step is never shared out
    purr_parallel_for(4, slow_step, NULL, 0);    // Nor a loop with no work to share
    PURR_CHECK(rounds == 2u);
    purr_loops_leave(before);
    PURR_CHECK(slow_steps == 29u);
}

PURR_TEST(jobs_on_one_thread_make_no_pieces)
{
    static const uint32_t after_first[1] = {0};
    const purr_system_tasks systems[2] = {
        {.count = heavy_count, .run = run_0, .splits = true, .name = "first"},
        {.count = heavy_count, .run = run_1, .own = own_1, .done = done_1, .splits = true, .wait_count = 1, .waits = after_first,
         .name = "second"},
    };
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 2, NULL, &queue, &entities};
    memset(happened, 0, sizeof happened);
    memset(pieces_seen, 0, sizeof pieces_seen);
    memset(tasks_run, 0, sizeof tasks_run);
    purr_run_systems(NULL, &tick, NULL);
    PURR_CHECK(pieces_seen[0] == 1 && pieces_seen[1] == 1 && tasks_run[0] == 2 && tasks_run[1] == 2);
    PURR_CHECK(strcmp(happened, "aabb") == 0);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// Final keys are available inside each split task before physical registration.
typedef struct keyed_world {
    purr_entities entities;
    purr_entity observed[16];
    bool premature;
} keyed_world;
static void run_keyed(void *world, const uint32_t task, const uint32_t pieces)
{
    keyed_world *w = world;
    (void)pieces;
    const purr_entity key = {UINT64_C(0x123456789abcdef0), UINT64_C(0xfedcba9876543210) + task};
    w->observed[task] = purr_new_entity_key(&w->entities, key);
    if (purr_entity_alive(&w->entities, key)) w->premature = true;
}
PURR_TEST(jobs_split_spawns_return_final_full_keys)
{
    const purr_system_tasks systems[] = {
        {.count = heavy_count, .run = run_keyed, .splits = true, .spawns = true, .settles = true, .name = "keys"},
    };
    const purr_jobs eight = {.threads = 8, .run = alone_run};
    keyed_world w = {0};
    purr_queue queue = {0};
    const purr_tick_systems tick = {systems, 1, NULL, &queue, &w.entities};
    purr_run_systems(&w, &tick, &eight);
    PURR_CHECK(!w.premature && w.entities.next_unused == 16u);
    for (uint32_t i = 0; i < 16u; i++) {
        const purr_entity key = {UINT64_C(0x123456789abcdef0), UINT64_C(0xfedcba9876543210) + i};
        PURR_CHECK(purr_entity_equal(w.observed[i], key));
        PURR_CHECK(purr_entity_alive(&w.entities, key));
        PURR_CHECK(purr_entity_slot_index(&w.entities, key) == i);
    }
    purr_entities_free(&w.entities);
    purr_queue_free(&queue);
}

// A tick that's just worth threads goes to as many as it's quickest on, by how long its ticks took. Reckoned at twice
// what puts one on threads: `few_ns` is what it takes on one thread, shared among its pieces, and a round costs what its
// pool says.
static uint64_t few_ns, round_ns;
static uint32_t rounds_had;

static void spin(const uint64_t ns)
{
    const uint64_t until = purr_time_now_ns() + ns;
    while (purr_time_now_ns() < until) {
    }
}

static uint32_t few_count(const void *world, uint64_t *work)
{
    (void)world;
    *work = 80000000; // Above PARALLEL_WORK on both native (20M) and WebAssembly (60M)
    return 1;
}

static void run_few(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)task;
    pieces_seen[0] = pieces;
    spin(few_ns / pieces / pieces); // As if that many threads had them at once
}

static void few_round(void *self, const uint32_t others, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    (void)others; // The same however many: with more pieces on more threads, each step down is slower but the last
    rounds_had++;
    spin(round_ns);
    work(context, 0);
}

static void all_round(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    few_round(self, 7u, work, context);
}

PURR_TEST(jobs_a_small_tick_goes_to_the_threads_its_quickest_on)
{
    // Tables of their own: what a thread knows of a tick's times goes by its systems
    static const purr_system_tasks on_one[1] = {{.count = few_count, .run = run_few, .splits = true, .name = "one"}};
    static const purr_system_tasks on_all[1] = {{.count = few_count, .run = run_few, .splits = true, .name = "all"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_jobs timed = {.threads = 8, .run = all_round, .run_some = few_round, .timed = true};
    const purr_jobs untimed = {.threads = 8, .run = all_round, .run_some = few_round};

    // A round costs more than it saves: before long most ticks have none. Asked until it's so, since the machine
    // may hold a trial up
    few_ns = 20000u;
    round_ns = 60000u;
    const purr_tick_systems one = {on_one, 1, NULL, &queue, &entities};
    uint32_t had = 100u;
    for (uint32_t i = 0; i < 100u && had > 25u; i++) {
        rounds_had = 0;
        for (uint32_t t = 0; t < 100u; t++) purr_run_systems(NULL, &one, &timed);
        had = rounds_had;
    }
    PURR_CHECK(had <= 25u);
    rounds_had = 0; // A pool that isn't timed goes by purrc's reckoning alone
    for (uint32_t t = 0; t < 10u; t++) purr_run_systems(NULL, &one, &untimed);
    PURR_CHECK(rounds_had == 10u);

    // And where every thread makes it quicker, most ticks have them all: sixteen pieces
    few_ns = 400000u;
    round_ns = 0u;
    const purr_tick_systems all = {on_all, 1, NULL, &queue, &entities};
    uint32_t whole = 0u;
    for (uint32_t i = 0; i < 100u && whole < 75u; i++) {
        whole = 0u;
        for (uint32_t t = 0; t < 100u; t++) {
            purr_run_systems(NULL, &all, &timed);
            whole += pieces_seen[0] == 16u;
        }
    }
    PURR_CHECK(whole >= 75u);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// The threads alone take this tick past a millisecond, where it takes less than half of one on one thread: it has to get off
// them all the same. As on a phone whose cores are slow to wake.
PURR_TEST(jobs_a_tick_only_its_threads_make_long_leaves_them)
{
    static const purr_system_tasks systems[1] = {{.count = few_count, .run = run_few, .splits = true, .name = "woken"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_jobs timed = {.threads = 8, .run = all_round, .run_some = few_round, .timed = true};
    const purr_tick_systems tick = {systems, 1, NULL, &queue, &entities};
    few_ns = 400000u;
    round_ns = 1200000u;
    uint32_t had = 100u;
    for (uint32_t i = 0; i < 20u && had > 25u; i++) {
        rounds_had = 0;
        for (uint32_t t = 0; t < 100u; t++) purr_run_systems(NULL, &tick, &timed);
        had = rounds_had;
    }
    PURR_CHECK(had <= 25u);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// ...and one the threads make quicker, past a millisecond too, keeps them.
PURR_TEST(jobs_a_long_tick_its_threads_make_quicker_keeps_them)
{
    static const purr_system_tasks systems[1] = {{.count = few_count, .run = run_few, .splits = true, .name = "long"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_jobs timed = {.threads = 8, .run = all_round, .run_some = few_round, .timed = true};
    const purr_tick_systems tick = {systems, 1, NULL, &queue, &entities};
    few_ns = 6000000u;
    round_ns = 1400000u;
    uint32_t whole = 0u;
    for (uint32_t i = 0; i < 10u && whole < 90u; i++) {
        whole = 0u;
        for (uint32_t t = 0; t < 100u; t++) {
            purr_run_systems(NULL, &tick, &timed);
            whole += pieces_seen[0] == 16u;
        }
    }
    PURR_CHECK(whole >= 90u);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// Rows purrc reckons as next to nothing that take two milliseconds: a pool
// that times its ticks puts the next tick on threads, the chunk in pieces.
static uint32_t slow_count(const void *world, uint64_t *work)
{
    (void)world;
    *work = 1000;
    return 1;
}

static void run_slow(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)task;
    pieces_seen[0] = pieces;
    tasks_run[0]++;
    const uint64_t until = purr_time_now_ns() + 2000000u / pieces;
    while (purr_time_now_ns() < until) {
    }
}

PURR_TEST(jobs_costly_rows_go_in_pieces_once_timed)
{
    static const purr_system_tasks systems[1] = {{.count = slow_count, .run = run_slow, .splits = true, .name = "slow"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 1, NULL, &queue, &entities};
    const purr_jobs untimed = {.threads = 8, .run = alone_run};
    const purr_jobs timed = {.threads = 8, .run = alone_run, .timed = true};
    for (uint32_t i = 0; i < 3u; i++) { // By purrc's reckoning alone: one thread, every tick
        memset(tasks_run, 0, sizeof tasks_run);
        purr_run_systems(NULL, &tick, &untimed);
        PURR_CHECK(pieces_seen[0] == 1 && tasks_run[0] == 1);
    }
    memset(tasks_run, 0, sizeof tasks_run);
    purr_run_systems(NULL, &tick, &timed); // Nothing known of it yet
    PURR_CHECK(pieces_seen[0] == 1 && tasks_run[0] == 1);
    for (uint32_t i = 0; i < 3u; i++) { // And stays in pieces, timed on threads
        memset(tasks_run, 0, sizeof tasks_run);
        purr_run_systems(NULL, &tick, &timed);
        PURR_CHECK(pieces_seen[0] == 16 && tasks_run[0] == 16);
    }
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// A gathering system's log (purr/jobs.h, purr_gather): its tasks' entries reach `done` in the tasks' order,
// whatever order the tasks ran in; there's no log where its chunks go in one piece, nor on one thread.
static uint32_t gather_sum, gather_entries, gather_rows, gather_logs, gather_direct;
static bool gather_ordered;

static uint32_t one_heavy_chunk(const void *world, uint64_t *work)
{
    (void)world;
    *work = UINT64_C(1) << 32;
    return 1;
}

static void run_gather(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)pieces;
    purr_gather *const log = purr_task_gather; // Read once, as generated code reads it, and handed to what logs
    if (!log) { // In one piece: the statements run where they are
        gather_direct++;
        return;
    }
    for (uint32_t row = 0; row < 3u; row++) {
        const uint32_t value[3] = {task, row, task * 100u + row}; // An entry of 12 bytes: read back from a multiple of 8
        purr_gather_push(log, 1u, value, sizeof value);
        if (row == 1u) purr_gather_push(log, 2u, NULL, 0u); // ...and one of none
        purr_gather_row(log);
        purr_gather_row(log); // A row that logged nothing ends with nothing
    }
}

static void done_gather(void *world)
{
    (void)world;
    uint32_t tasks = 0;
    const purr_gather *logs = purr_gathered(&tasks);
    gather_logs = tasks;
    uint32_t expected_task = 0, expected_row = 0;
    for (uint32_t t = 0; t < tasks; t++) {
        for (uint32_t at = 0; at < logs[t].used;) {
            uint32_t head[2];
            memcpy(head, logs[t].bytes + at, sizeof head);
            if (head[0] == 1u) {
                uint32_t value[3];
                memcpy(value, logs[t].bytes + at + 8u, sizeof value);
                gather_ordered &= value[0] == expected_task && value[1] == expected_row && value[0] == t;
                gather_sum += value[2];
                gather_entries++;
            } else if (head[0] == 0u) {
                gather_rows++;
                if (++expected_row == 3u) {
                    expected_row = 0;
                    expected_task++;
                }
            }
            at += 8u + ((head[1] + 7u) & ~7u);
        }
    }
}

// Runs its work as thread 1 first, then as the caller's
static void second_then_first(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 1);
    work(context, 0);
}

PURR_TEST(jobs_a_gathering_systems_logs_reach_done_in_task_order)
{
    const purr_system_tasks systems[1] = {{.count = one_heavy_chunk, .run = run_gather, .done = done_gather, .splits = true, .name = "gather"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 1, NULL, &queue, &entities};
    const purr_jobs eight = {.threads = 8, .run = second_then_first};
    for (int again = 0; again < 2; again++) { // The logs are kept and start empty each tick
        gather_sum = gather_entries = gather_rows = gather_logs = gather_direct = 0;
        gather_ordered = true;
        purr_run_systems(NULL, &tick, &eight);
        PURR_CHECK(gather_logs == 16u && gather_entries == 48u && gather_rows == 48u && gather_direct == 0u && gather_ordered);
        PURR_CHECK(gather_sum == 100u * 3u * (15u * 16u / 2u) + 16u * 3u);
    }
    uint32_t none = 7;
    PURR_CHECK(purr_gathered(&none) == NULL && none == 0u && purr_task_gather == NULL);
    // On one thread there's one piece, and no log
    gather_logs = gather_direct = 0;
    purr_run_systems(NULL, &tick, NULL);
    PURR_CHECK(gather_direct == 1u && gather_logs == 0u);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// Each of the log's functions puts what it's given in the log it's handed, and reads no thread's own: generated
// code reads that once, before a task's rows, and hands it to everything that logs (purr/jobs.h). So a log handed
// here, where no task runs and the thread's own is NULL, takes its entries all the same; and handed none, each
// does nothing.
PURR_TEST(jobs_the_logs_functions_take_the_log_they_are_handed)
{
    PURR_CHECK(purr_task_gather == NULL);
    const uint32_t value = 7u;
    uint32_t head[2], read = 0;
    purr_gather plain = {0}; // Pushed with no share: its bytes, in the order pushed
    purr_gather_push(&plain, 3u, &value, sizeof value);
    PURR_CHECK(plain.used == 16u && plain.open == 1u && plain.unshared != 0u);
    memcpy(head, plain.bytes, sizeof head);
    memcpy(&read, plain.bytes + 8u, sizeof read);
    PURR_CHECK(head[0] == 3u && head[1] == sizeof value && read == 7u);
    purr_gather_row(&plain);
    PURR_CHECK(plain.used == 24u && plain.open == 0u);
    purr_gather by_share = {0}; // Pushed with a share: its share's list, twice (the second has the room the first made)
    purr_gather_push_to(&by_share, 4u, &value, sizeof value, 5u);
    purr_gather_push_to(&by_share, 4u, &value, sizeof value, 5u);
    PURR_CHECK(by_share.used == 0u && by_share.shared == 2u && by_share.has == UINT64_C(1) << 5 && by_share.lists != NULL);
    PURR_CHECK(by_share.lists[5].count == 2u && by_share.lists[5].used == 32u && by_share.unshared == 0u);
    purr_gather_plain(&by_share); // ...and in the order pushed from here on
    purr_gather_push_to(&by_share, 4u, &value, sizeof value, 5u);
    PURR_CHECK(by_share.unshared != 0u && by_share.used == 16u && by_share.lists[5].count == 2u);
    // Handed none: nothing, of either log
    purr_gather_push(NULL, 3u, &value, sizeof value);
    purr_gather_push_to(NULL, 4u, &value, sizeof value, 5u);
    purr_gather_row(NULL);
    purr_gather_plain(NULL);
    PURR_CHECK(plain.used == 24u && by_share.used == 16u && by_share.shared == 2u && purr_task_gather == NULL);
    free(plain.bytes);
    for (uint32_t i = 0; i < PURR_GATHER_LISTS; i++) free(by_share.lists[i].bytes);
    free(by_share.lists);
    free(by_share.bytes);
}

// The logs' run shared out (purr/jobs.h, purr_gather_push_to): each task logs entries for shares, some for the
// share in the rows' order with their rows' ends, and `done` asks whether the run is shared out. Where it is,
// each share's entries come in the tasks' order and the order they were pushed, whichever order the shares are
// taken in, and every entry is in exactly one. Where it isn't, each task's log comes in turn: its shares' entries,
// then those in the order pushed (from an entry of two shares on, or one pushed with no share, or all of them
// once the task has said so), then those in the rows' order. Either way one share's entries are in the order
// they were pushed.
enum { SHARED_ROWS = 300, SHARED_TASKS = 16, SHARED_TURN_TASK = 9, SHARED_TURN_ROW = 77 };
// What the tasks push: 0 by share, 1 with one entry of two shares, 2 with one that says no share, 3 all to one
// share, 4 a few entries, 6 by share once each has said its log is in the order pushed
static uint32_t shared_mode;
static uint32_t shared_cost;
static uint32_t shared_answer, shared_seen, shared_row_ends, shared_ordered_ends, shared_tasks_run;
static bool shared_in_order;
static atomic_uint shared_walked;

// A row's entry: its task, its row, and the share it's of
typedef struct shared_entry {
    uint32_t task, row, share;
} shared_entry;

static uint32_t shared_rows(void)
{
    return shared_mode == 4u ? 2u : SHARED_ROWS;
}

static uint32_t shared_share(const uint32_t task, const uint32_t row)
{
    if (shared_mode == 3u) return 5u;
    return (task * 7u + row * 13u) % 9u == 8u ? PURR_GATHER_ORDERED : (task + row * 5u) % PURR_GATHER_SHARES;
}

// Whether a row's entry is one of those in the order pushed: of no share, though it has targets
static bool shared_plain(const uint32_t task, const uint32_t row)
{
    if (shared_share(task, row) == PURR_GATHER_ORDERED) return false;
    if (shared_mode == 6u) return true;
    return (shared_mode == 1u || shared_mode == 2u) && task == SHARED_TURN_TASK && row >= SHARED_TURN_ROW;
}

static void run_shared(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)pieces;
    purr_gather *const log = purr_task_gather;
    if (!log) return;
    if (shared_mode == 6u) purr_gather_plain(log);
    for (uint32_t row = 0; row < shared_rows(); row++) {
        const shared_entry entry = {task, row, shared_share(task, row)};
        const bool turn = task == SHARED_TURN_TASK && row == SHARED_TURN_ROW;
        if (row % 11u == 3u) { // One whose targets are stored nowhere: no entry, and no row's end for it alone
            purr_gather_push_to(log, 1u, &entry, sizeof entry, PURR_GATHER_NOWHERE);
        } else if (shared_mode == 1u && turn) {
            purr_gather_push_to(log, 1u, &entry, sizeof entry, PURR_GATHER_CROSSED);
        } else if (shared_mode == 2u && turn) {
            purr_gather_push(log, 1u, &entry, sizeof entry);
        } else {
            purr_gather_push_to(log, 1u, &entry, sizeof entry, entry.share);
        }
        purr_gather_row(log);
    }
}

// One share's entries, or all: in the tasks' order, and each share's in its rows'
static void walk_shared(const purr_gather *logs, const uint32_t tasks, const uint32_t share)
{
    uint32_t seen = 0, ends = 0;
    bool ordered = true;
    for (uint32_t t = 0; t < tasks; t++) {
        purr_gather_walk walk = purr_gather_begin(&logs[t], share);
        uint32_t last[PURR_GATHER_LISTS], last_plain = UINT32_MAX;
        bool reached_plain = false, reached_ordered = false;
        for (uint32_t i = 0; i < PURR_GATHER_LISTS; i++) last[i] = UINT32_MAX;
        for (const uint8_t *at; (at = purr_gather_next(&walk));) {
            // Of all of a log: its shares' entries, then those in the order pushed, then those in the rows' order
            const bool plain = share == PURR_GATHER_ALL && !walk.ordered && walk.part == 1u;
            ordered &= !reached_ordered || walk.ordered;
            ordered &= !reached_plain || plain || walk.ordered;
            reached_plain |= plain;
            reached_ordered |= walk.ordered;
            uint32_t tag;
            memcpy(&tag, at, sizeof tag);
            if (tag == 0u) {
                ordered &= plain || walk.ordered; // A row's end follows no entry of a share with targets
                ends++;
                continue;
            }
            shared_entry entry;
            memcpy(&entry, at + 8u, sizeof entry);
            ordered &= entry.task == t && entry.share < PURR_GATHER_LISTS;
            ordered &= entry.share == shared_share(t, entry.row) && plain == shared_plain(t, entry.row);
            ordered &= walk.ordered == (entry.share == PURR_GATHER_ORDERED);
            ordered &= share == PURR_GATHER_ALL || entry.share == share;
            ordered &= entry.row % 11u != 3u; // Never one that was stored nowhere
            if (entry.share < PURR_GATHER_LISTS) {
                ordered &= last[entry.share] == UINT32_MAX || entry.row > last[entry.share];
                last[entry.share] = entry.row;
            }
            if (plain) { // ...and those are in the order pushed, whatever shares they're of
                ordered &= last_plain == UINT32_MAX || entry.row > last_plain;
                last_plain = entry.row;
            }
            seen++;
        }
    }
    if (!ordered) shared_in_order = false;
    atomic_fetch_add(&shared_walked, seen);
    if (share == PURR_GATHER_ALL) shared_row_ends = ends;
    if (share == PURR_GATHER_ORDERED) shared_ordered_ends = ends;
    if (share != PURR_GATHER_ALL && share != PURR_GATHER_ORDERED && ends) shared_in_order = false; // A row's end is the ordered share's
}

static void share_shared(void *context, const uint32_t task)
{
    const purr_gather_run *run = context;
    walk_shared(run->logs, run->tasks, run->share[task]);
}

static void done_shared(void *world)
{
    (void)world;
    purr_gather_run run = {0};
    run.logs = purr_gathered(&run.tasks);
    shared_tasks_run = run.tasks;
    shared_answer = purr_gather_shared(&run, shared_cost) ? 1u : 2u;
    if (shared_answer == 1u) {
        // The shares with entries, each once, the one with most first
        bool once[PURR_GATHER_LISTS] = {false};
        uint32_t before = UINT32_MAX;
        for (uint32_t i = 0; i < run.count; i++) {
            uint32_t entries = 0;
            for (uint32_t t = 0; t < run.tasks; t++) entries += run.logs[t].lists ? run.logs[t].lists[run.share[i]].count : 0u;
            if (once[run.share[i]] || !entries || entries > before) shared_in_order = false;
            once[run.share[i]] = true;
            before = entries;
        }
        shared_seen = run.count;
        purr_parallel_for(run.count, share_shared, &run, run.cost);
    } else {
        walk_shared(run.logs, run.tasks, PURR_GATHER_ALL);
    }
}

// What a tick of the mode logs: its entries, and the rows' ends that follow those in the rows' order (`ordered`)
// and those in the order pushed (`plain`)
static uint32_t shared_logged(uint32_t *ordered, uint32_t *plain)
{
    uint32_t entries = 0;
    *ordered = *plain = 0u;
    for (uint32_t t = 0; t < SHARED_TASKS; t++) {
        for (uint32_t row = 0; row < shared_rows(); row++) {
            if (row % 11u == 3u) continue;
            entries++;
            *ordered += shared_share(t, row) == PURR_GATHER_ORDERED;
            *plain += shared_plain(t, row);
        }
    }
    return entries;
}

PURR_TEST(jobs_a_gathering_systems_logs_run_is_shared_out_by_share)
{
    const purr_system_tasks systems[1] = {{.count = one_heavy_chunk, .run = run_shared, .done = done_shared, .splits = true, .name = "shared"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 1, NULL, &queue, &entities};
    const purr_jobs eight = {.threads = 8, .run = second_then_first};
    uint32_t ordered_rows = 0, plain_rows = 0;
    for (int again = 0; again < 2; again++) { // The shares start empty each tick, as the logs do
        shared_mode = 0u;
        shared_cost = 1000u;
        shared_answer = shared_seen = shared_row_ends = shared_ordered_ends = 0u;
        shared_in_order = true;
        atomic_store(&shared_walked, 0u);
        purr_run_systems(NULL, &tick, &eight);
        PURR_CHECK(shared_tasks_run == SHARED_TASKS && shared_answer == 1u && shared_in_order);
        PURR_CHECK(shared_seen == PURR_GATHER_LISTS); // Every share has entries, and the ordered one
        // Each entry in one share, once: every eleventh row's is stored nowhere and isn't logged
        PURR_CHECK(atomic_load(&shared_walked) == shared_logged(&ordered_rows, &plain_rows));
        PURR_CHECK(atomic_load(&shared_walked) == SHARED_TASKS * (SHARED_ROWS - (SHARED_ROWS + 7u) / 11u));
        // The ordered share has the ends of the rows that logged an entry for it, and no other's
        PURR_CHECK(ordered_rows != 0u && plain_rows == 0u && shared_ordered_ends == ordered_rows);
    }
    // What keeps the run on this thread, a task's log after another: an entry of two shares, an entry that says
    // no share, entries all of one share, entries too few to be worth a thread (32 of them, reckoned at 100 each;
    // and, 5, the 4,368 of the first tick reckoned next to nothing), and tasks that said their logs are in the
    // order pushed
    for (uint32_t mode = 1; mode <= 6u; mode++) {
        shared_mode = mode == 5u ? 0u : mode;
        shared_cost = mode == 5u ? 1u : mode == 4u ? 100u : 1000u;
        shared_answer = shared_row_ends = 0u;
        shared_in_order = true;
        atomic_store(&shared_walked, 0u);
        purr_run_systems(NULL, &tick, &eight);
        PURR_CHECK(shared_answer == 2u && shared_in_order);
        PURR_CHECK(atomic_load(&shared_walked) == shared_logged(&ordered_rows, &plain_rows)); // Every entry
        PURR_CHECK(shared_row_ends == ordered_rows + plain_rows);
        // From the entry that turned its task's log on, that task's are in the order pushed; and all of them are
        // where every task said so
        if (mode == 1u || mode == 2u) PURR_CHECK(plain_rows != 0u && plain_rows < SHARED_ROWS - SHARED_TURN_ROW);
        if (mode == 6u) PURR_CHECK(plain_rows + ordered_rows == atomic_load(&shared_walked));
        if (mode == 3u || mode == 4u || mode == 5u) PURR_CHECK(plain_rows == 0u);
    }
    // ...and the next tick's is shared out again
    shared_mode = 0u;
    shared_cost = 1000u;
    shared_answer = 0u;
    shared_in_order = true;
    atomic_store(&shared_walked, 0u);
    purr_run_systems(NULL, &tick, &eight);
    PURR_CHECK(shared_answer == 1u && shared_in_order && atomic_load(&shared_walked) == shared_logged(&ordered_rows, &plain_rows));
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// purr_loop_shared (purr/jobs.h) says what purr_parallel_for then does with the same count and cost, across
// both of its thresholds: from a tick on one thread, whether it makes a round of the pool; from a tick on
// threads, whether it asks the pool's threads in.
static uint32_t said_all, said_yes, said_wrong;

static void no_step(void *context, const uint32_t task)
{
    (void)context;
    (void)task;
}

static void run_asking(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)pieces;
    if (task) return;
    static const uint32_t counts[] = {0u, 1u, 2u, 40u};
    static const uint64_t costs[] = {0u,       40u,      99999u,   100000u,  299999u,           300000u,
                                     1999999u, 2000000u, 5999999u, 6000000u, UINT64_C(1) << 40};
    for (uint32_t i = 0; i < sizeof counts / sizeof counts[0]; i++) {
        for (uint32_t k = 0; k < sizeof costs / sizeof costs[0]; k++) {
            const bool said = purr_loop_shared(counts[i], costs[k]);
            const uint32_t before = rounds + asked;
            purr_parallel_for(counts[i], no_step, NULL, costs[k]);
            said_all++;
            said_yes += said;
            said_wrong += said != (rounds + asked != before);
        }
    }
    said_wrong += !purr_loop_shared(40, UINT64_C(1) << 40) || purr_loop_shared(1, UINT64_C(1) << 40) || purr_loop_shared(40, 40);
}

// Loops inside loops, each of which takes a place among the tick's loops: there are eight (jobs.c's
// LOOP_SLOTS), so the ninth and the tenth find none, and are told so before they ask
static uint32_t deep_said[10];

static void deep_step(void *context, const uint32_t task)
{
    const uint32_t depth = *(const uint32_t *)context; // The loops running around this step
    if (task) return;
    deep_said[depth] = purr_loop_shared(2, UINT64_C(1) << 40) ? 1u : 2u;
    uint32_t inside = depth + 1u;
    if (inside < 10u) purr_parallel_for(2, deep_step, &inside, UINT64_C(1) << 40);
}

static void run_deep(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)pieces;
    if (task) return;
    uint32_t none = 0;
    deep_step(&none, 0);
}

PURR_TEST(jobs_a_loop_is_told_whether_threads_would_come)
{
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_system_tasks light[1] = {{.count = light_count, .run = run_asking, .name = "asking"}};
    const purr_system_tasks heavy[1] = {{.count = heavy_count, .run = run_asking, .splits = true, .name = "asking"}};
    const purr_system_tasks deep[1] = {{.count = heavy_count, .run = run_deep, .splits = true, .name = "deep"}};
    const purr_tick_systems on_one = {light, 1, NULL, &queue, &entities};
    const purr_tick_systems on_many = {heavy, 1, NULL, &queue, &entities};
    const purr_tick_systems nested = {deep, 1, NULL, &queue, &entities};
    const purr_jobs round_pool = {.threads = 8, .run = counted_round};
    const purr_jobs tick_pool = {.threads = 8, .run = alone_run, .more = count_more};
    const purr_jobs one = {.threads = 1, .run = counted_round};

    // A tick on one thread, with a pool: yes from the work a round is worth
    rounds = asked = said_all = said_yes = said_wrong = 0;
    purr_run_systems(NULL, &on_one, &round_pool);
    PURR_CHECK(said_all == 44u && said_wrong == 0u && said_yes >= 2u && said_yes <= 8u && rounds == said_yes);
    // ...and with none, or one of one thread: never
    rounds = asked = said_all = said_yes = 0;
    said_wrong = 3; // The three it's asked outright, which need a pool
    purr_run_systems(NULL, &on_one, NULL);
    purr_run_systems(NULL, &on_one, &one);
    PURR_CHECK(said_all == 88u && said_wrong == 5u && said_yes == 0u && rounds == 0u);

    // A tick on threads: yes from the work a loop's place is worth, which is less
    rounds = asked = said_all = said_yes = said_wrong = 0;
    purr_run_systems(NULL, &on_many, &tick_pool);
    PURR_CHECK(said_all == 44u && said_wrong == 0u && said_yes >= 12u && said_yes <= 16u && rounds == 0u);
    if (said_wrong) printf("    %u of %u answers weren't what the loop did\n", said_wrong, said_all);

    // ...while there's a place left
    memset(deep_said, 0, sizeof deep_said);
    asked = 0;
    purr_run_systems(NULL, &nested, &tick_pool);
    bool told = true;
    for (uint32_t depth = 0; depth < 10u; depth++) told &= deep_said[depth] == (depth < 8u ? 1u : 2u);
    PURR_CHECK(told);

    // Outside a tick, a frame's pool or none: never (a frame's threads aren't a tick's)
    PURR_CHECK(!purr_loop_shared(40, UINT64_C(1) << 40));
    const purr_jobs *const before = purr_loops_enter(&round_pool);
    PURR_CHECK(!purr_loop_shared(40, UINT64_C(1) << 40));
    purr_loops_leave(before);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// What a loop's tasks record reaches the loop's queue in the tasks' order, whichever threads took them
// (purr_loop_sends): the tasks here go in pairs, each pair taken by the thread the test names, and record
// one item or a few hundred each, so some fill pages that move whole and some are copied.
typedef struct sent_item {
    uint32_t size, task, n, unused;
} sent_item;

static purr_queue sends_world;
static purr_loop_sends *sends;
static const uint32_t *sends_takers; // Which thread takes each pair
static uint32_t sends_pairs;
static uint32_t sends_base;   // The first task of the pair that's running
static uint32_t sends_taker;  // ...and the thread that takes it
static uint32_t sends_direct[8]; // What the loop's queue held after each pair, before the end
static bool sends_restored;

static void named_round(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    work(context, sends_taker); // It takes both
    if (sends_taker) work(context, 0);
}

static uint32_t items_of(const uint32_t task)
{
    return 1u + task % 3u * 150u; // A page holds 255
}

static void sending_step(void *context, const uint32_t task)
{
    (void)context;
    const uint32_t mine = sends_base + task;
    purr_queue *const before = purr_task_queue;
    purr_queue *const was = purr_loop_sends_task(sends, mine);
    sends_restored &= was == before;
    for (uint32_t n = 0; n < items_of(mine); n++) {
        sent_item *item = purr_queue_push(purr_recording(&sends_world), sizeof *item);
        item->task = mine;
        item->n = n;
    }
    purr_task_queue = was;
}

static void run_sending(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)task;
    (void)pieces;
    purr_queue *const into = purr_recording(&sends_world);
    sends = purr_loop_sends_begin(sends_pairs * 2u);
    for (uint32_t pair = 0; pair < sends_pairs; pair++) {
        sends_base = pair * 2u;
        sends_taker = sends_takers[pair];
        purr_parallel_for(2, sending_step, NULL, UINT64_C(1) << 40);
        sends_direct[pair] = into->count;
    }
    purr_loop_sends_end(sends, into);
}

// Every task's items, in the tasks' order and each task's own
static bool sent_in_order(const uint32_t tasks)
{
    purr_queue_place at = {0u, 0u};
    for (uint32_t task = 0; task < tasks; task++) {
        for (uint32_t n = 0; n < items_of(task); n++) {
            const sent_item *item = purr_queue_next(&sends_world, &at);
            if (!item || item->task != task || item->n != n) return false;
        }
    }
    return purr_queue_next(&sends_world, &at) == NULL;
}

PURR_TEST(jobs_a_loops_tasks_record_in_their_order_whoever_takes_them)
{
    const purr_system_tasks systems[1] = {{.count = light_count, .run = run_sending, .name = "sending"}};
    purr_queue queue = {0};
    purr_entities entities = {0};
    const purr_tick_systems tick = {systems, 1, NULL, &queue, &entities};
    const purr_jobs eight = {.threads = 8, .run = named_round};
    uint32_t first_pair = 0, all = 0;
    for (uint32_t task = 0; task < 12u; task++) {
        all += items_of(task);
        if (task < 2u) first_pair += items_of(task);
    }

    // The loop's own thread, another, its own again, a third twice, and the second again
    static const uint32_t mixed[6] = {0u, 1u, 0u, 2u, 2u, 1u};
    sends_takers = mixed;
    sends_pairs = 6;
    sends_restored = true;
    rounds = 0;
    purr_run_systems(NULL, &tick, &eight);
    PURR_CHECK(rounds == 6u && sends_restored && purr_task_queue == NULL);
    PURR_CHECK(sends_world.count == all && sent_in_order(12));
    // What its own thread took from the first task on went straight in; what it took after another's waited
    PURR_CHECK(sends_direct[0] == first_pair && sends_direct[5] == first_pair);
    purr_queue_clear(&sends_world);

    // Another thread from the first task on: nothing goes in before the end
    static const uint32_t others[3] = {3u, 3u, 0u};
    sends_takers = others;
    sends_pairs = 3;
    purr_run_systems(NULL, &tick, &eight);
    PURR_CHECK(sends_direct[2] == 0u && sent_in_order(6) && sends_restored);
    purr_queue_clear(&sends_world);

    // No pool: every task is the loop's own thread's, and all of it went straight in
    static const uint32_t own[6] = {0u, 0u, 0u, 0u, 0u, 0u};
    sends_takers = own;
    sends_pairs = 6;
    rounds = 0;
    purr_run_systems(NULL, &tick, NULL);
    PURR_CHECK(rounds == 0u && sends_direct[5] == all && sent_in_order(12) && sends_restored);

    purr_queue_free(&sends_world);
    purr_queue_free(&queue);
    purr_entities_free(&entities);
}

// The rows of a system whose queue is put in its entities' order after them (purr_row_order): what each queued, in
// the order it did, by its entity, whatever order the rows ran in, and the slots of what they spawned the same way:
// a world's hash is of those too.
static purr_entity shuffled_row(const uint32_t n, const uint32_t rows, const uint32_t stride)
{
    const uint32_t at = (uint32_t)((uint64_t)n * stride % rows); // Each once: rows is a prime, or the stride is 1
    return (purr_entity){UINT64_C(5) + at / 3u, UINT64_C(0x8000000000000000) ^ ((uint64_t)at << 40)};
}

static bool rows_sorted(const uint32_t rows, const uint32_t stride, const uint32_t first)
{
    purr_queue world = {0};
    for (uint32_t i = 0; i < first; i++) *(sent_item *)purr_queue_push(&world, sizeof(sent_item)) = (sent_item){.size = sizeof(sent_item), .task = UINT32_MAX, .n = i};
    purr_entities made = {0};
    purr_row_order *const o = purr_row_order_begin();
    uint32_t all = 0;
    for (uint32_t n = 0; n < rows; n++) {
        const purr_entity row = shuffled_row(n, rows, stride);
        const uint32_t at = (uint32_t)((uint64_t)n * stride % rows);
        for (uint32_t k = 0; k < at % 4u * (at % 5u ? 1u : 90u); k++, all++) { // One in four queues nothing; a page holds 255
            sent_item *item = purr_queue_push(purr_recording(&world), sizeof *item);
            item->task = at;
            item->n = k;
            if (k < 2u) purr_new_entity_key(&made, (purr_entity){UINT64_C(9), ((uint64_t)(at + 1u) << 32) | k});
        }
        purr_row_ran(o, row);
    }
    bool same = world.count == first && made.next_unused == 0u; // Nothing before the end
    purr_row_order_end(o, &world, &made);
    same &= purr_task_queue == NULL && world.count == first + all;
    // By birth, then lineage, whose top bit is set: the order `at` counts in
    uint32_t slots = 0;
    purr_queue_place place = {0u, 0u};
    for (uint32_t i = 0; same && i < first; i++) {
        const sent_item *item = purr_queue_next(&world, &place);
        same = item && item->task == UINT32_MAX && item->n == i;
    }
    for (uint32_t at = 0; at < rows; at++) {
        for (uint32_t k = 0; same && k < at % 4u * (at % 5u ? 1u : 90u); k++) {
            const sent_item *item = purr_queue_next(&world, &place);
            same = item && item->task == at && item->n == k;
            if (k < 2u) same &= purr_entity_slot_index(&made, (purr_entity){UINT64_C(9), ((uint64_t)(at + 1u) << 32) | k}) == slots++;
        }
    }
    same &= purr_queue_next(&world, &place) == NULL && made.next_unused == slots;
    purr_queue_free(&world);
    purr_entities_free(&made);
    return same;
}

PURR_TEST(jobs_a_systems_rows_queue_in_their_entities_order)
{
    static const uint32_t counts[] = {1u, 2u, 7u, 11u, 13u, 17u, 31u, 67u, 257u, 1009u};
    for (uint32_t i = 0; i < sizeof counts / sizeof *counts; i++) {
        PURR_CHECK(rows_sorted(counts[i], 1u, i));                    // In order already
        PURR_CHECK(rows_sorted(counts[i], counts[i] > 1u ? counts[i] - 1u : 1u, 0u)); // Backwards
        PURR_CHECK(rows_sorted(counts[i], counts[i] / 3u + 1u, 300u));
    }
}

typedef struct serial_order_world {
    purr_queue queue;
    purr_entities entities;
    uint32_t rows, stride;
} serial_order_world;

static uint32_t serial_order_count(const void *world, uint64_t *work)
{
    const serial_order_world *w = world;
    *work = w->rows;
    return 1u;
}

static void serial_order_run(void *world, uint32_t task, uint32_t pieces)
{
    (void)task;
    (void)pieces;
    serial_order_world *w = world;
    purr_row_order *const o = purr_row_order_begin();
    for (uint32_t n = 0; n < w->rows; n++) {
        const purr_entity row = shuffled_row(n, w->rows, w->stride);
        const uint32_t at = (uint32_t)((uint64_t)n * w->stride % w->rows);
        sent_item *item = purr_queue_push(purr_recording(&w->queue), sizeof *item);
        item->task = at;
        item->n = 0u;
        purr_new_entity_key(&w->entities, (purr_entity){UINT64_C(11), (uint64_t)(at + 1u)});
        purr_row_ran(o, row);
    }
    purr_row_order_end(o, &w->queue, &w->entities);
}

PURR_TEST(jobs_serial_single_task_row_order_settles_keys_directly)
{
    static const uint32_t strides[] = {1u, 66u, 23u};
    for (uint32_t s = 0; s < 3u; s++) {
        serial_order_world w = {.rows = 67u, .stride = strides[s]};
        const purr_system_tasks sys = {.count = serial_order_count, .run = serial_order_run, .spawns = true, .settles = true};
        const purr_tick_systems tick = {.systems = &sys, .count = 1u, .queue = &w.queue, .entities = &w.entities};
        purr_run_systems(&w, &tick, NULL);
        PURR_REQUIRE(w.queue.count == 67u && w.entities.next_unused == 67u);
        purr_queue_place place = {0u, 0u};
        for (uint32_t at = 0; at < 67u; at++) {
            const sent_item *item = purr_queue_next(&w.queue, &place);
            PURR_REQUIRE(item && item->task == at);
            PURR_CHECK(purr_entity_slot_index(&w.entities, (purr_entity){UINT64_C(11), (uint64_t)(at + 1u)}) == at);
        }
        purr_queue_free(&w.queue);
        purr_entities_free(&w.entities);
    }
}

// A loop a row can end, whose rows spawn (purr_loop_broke, purr_loop_keys_task). The tasks go in pairs, taken in
// the order the test names, each by the thread it names, so pairs past the one that ends the loop have run,
// recorded and spawned before it does. What reaches the loop's queue and the entities' table is what the tasks
// up to the first that ended it recorded and spawned, in the tasks' order, and nothing of the others'.
static purr_entities break_table;
static const uint32_t *break_order;  // The pairs, in the order they're taken
static const uint32_t *break_takers; // ...and the thread that takes each
static uint32_t break_pairs;
static uint32_t break_at;      // The task that ends the loop, part of the way through its items (UINT32_MAX: none)
static uint32_t break_also;    // A later task that ends it too, when it runs
static uint32_t break_skipped; // The tasks that left because one before them had ended it
static uint32_t break_ran;     // purr_loop_ran's answer, once every task was through
static bool break_early;       // A key was in the table while tasks ran

static uint32_t break_items(const uint32_t task)
{
    return task == break_at || task == break_also ? 1u + items_of(task) / 2u : items_of(task);
}

static purr_entity break_key(const uint32_t task, const uint32_t n)
{
    return (purr_entity){UINT64_C(77), ((uint64_t)(task + 1u) << 32) | n};
}

static void breaking_step(void *context, const uint32_t task)
{
    (void)context;
    const uint32_t mine = sends_base + task;
    if (purr_loop_skips(sends, mine)) {
        break_skipped++;
        return;
    }
    purr_queue *const was = purr_loop_sends_task(sends, mine);
    purr_loop_keys_task(sends, mine);
    for (uint32_t n = 0; n < break_items(mine); n++) {
        sent_item *item = purr_queue_push(purr_recording(&sends_world), sizeof *item);
        item->task = mine;
        item->n = n;
        if (n % 40u) continue;
        const purr_entity key = break_key(mine, n); // The key is the task's to use at once
        break_early |= !purr_entity_equal(purr_new_entity_key(&break_table, key), key) || purr_entity_alive(&break_table, key);
    }
    if (mine == break_at || mine == break_also) purr_loop_broke(sends, mine);
    purr_loop_keys_done(sends, mine);
    purr_task_queue = was;
}

static void run_breaking(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)pieces;
    if (task) return;
    purr_queue *const into = purr_recording(&sends_world);
    sends = purr_loop_sends_begin(break_pairs * 2u);
    for (uint32_t i = 0; i < break_pairs; i++) {
        sends_base = break_order[i] * 2u;
        sends_taker = break_takers[i];
        purr_parallel_for(2, breaking_step, NULL, UINT64_C(1) << 40);
    }
    break_ran = purr_loop_ran(sends);
    purr_loop_keys_end(sends, &break_table);
    purr_loop_sends_end(sends, into);
}

// The items and the keys of the tasks before `ran`, in the tasks' order and each task's own; no other key
static bool broke_in_order(const uint32_t tasks, const uint32_t ran)
{
    purr_queue_place at = {0u, 0u};
    uint32_t slot = 0;
    for (uint32_t task = 0; task < tasks; task++) {
        for (uint32_t n = 0; n < break_items(task); n++) {
            const purr_entity key = break_key(task, n);
            if (task >= ran) {
                if (n % 40u == 0u && purr_entity_alive(&break_table, key)) return false;
                continue;
            }
            const sent_item *item = purr_queue_next(&sends_world, &at);
            if (!item || item->task != task || item->n != n) return false;
            if (n % 40u == 0u && purr_entity_slot_index(&break_table, key) != slot++) return false;
        }
    }
    return purr_queue_next(&sends_world, &at) == NULL && break_table.next_unused == slot;
}

static bool breaks(const purr_tick_systems *tick, const purr_jobs *jobs, const uint32_t pairs, const uint32_t *order,
                   const uint32_t *takers, const uint32_t at, const uint32_t also, const uint32_t ran, const uint32_t skipped)
{
    break_order = order;
    break_takers = takers;
    break_pairs = pairs;
    break_at = at;
    break_also = also;
    break_skipped = break_ran = 0;
    break_early = false;
    purr_run_systems(NULL, tick, jobs);
    const bool right = break_ran == ran && break_skipped == skipped && !break_early && broke_in_order(pairs * 2u, ran)
        && purr_task_queue == NULL;
    if (!right) printf("    ran %u for %u, skipped %u for %u, early %d\n", break_ran, ran, break_skipped, skipped, break_early);
    purr_queue_clear(&sends_world);
    purr_entities_free(&break_table);
    memset(&break_table, 0, sizeof break_table);
    return right;
}

PURR_TEST(jobs_a_loop_a_task_ends_keeps_what_came_before_it)
{
    const purr_system_tasks light[1] = {{.count = light_count, .run = run_breaking, .name = "breaking"}};
    const purr_system_tasks heavy[1] = {
        {.count = heavy_count, .run = run_breaking, .splits = true, .spawns = true, .settles = true, .name = "breaking"}};
    purr_queue queue = {0};
    const purr_tick_systems on_one = {light, 1, NULL, &queue, &break_table};
    const purr_tick_systems on_many = {heavy, 1, NULL, &sends_world, &break_table}; // What its system records joins there
    const purr_jobs eight = {.threads = 8, .run = named_round};
    const purr_jobs alone = {.threads = 8, .run = alone_run};
    static const uint32_t in_order[4] = {0u, 1u, 2u, 3u};
    static const uint32_t last_first[4] = {3u, 2u, 1u, 0u};
    static const uint32_t middle_first[4] = {2u, 0u, 1u, 3u};
    static const uint32_t others[4] = {1u, 2u, 3u, 1u};
    static const uint32_t same[4] = {1u, 1u, 1u, 1u};
    static const uint32_t mixed[4] = {1u, 0u, 2u, 0u};
    static const uint32_t own[4] = {0u, 0u, 0u, 0u};
    const uint32_t none = UINT32_MAX;

    // No task ends it: every task's, whatever order they ran in, and every key in the tasks' order
    PURR_CHECK(breaks(&on_one, &eight, 4, in_order, others, none, none, 8, 0));
    PURR_CHECK(breaks(&on_one, &eight, 4, last_first, mixed, none, none, 8, 0));
    PURR_CHECK(breaks(&on_one, &eight, 4, middle_first, own, none, none, 8, 0));
    // One thread takes them all, one after another: one run, which stops at the task that ends it
    PURR_CHECK(breaks(&on_one, &eight, 4, in_order, same, 3, none, 4, 4));
    PURR_CHECK(breaks(&on_one, &eight, 4, in_order, own, 3, none, 4, 4));
    PURR_CHECK(breaks(&on_one, &eight, 4, in_order, same, 2, 5, 3, 5));
    PURR_CHECK(breaks(&on_one, &eight, 4, in_order, own, 0, none, 1, 7));
    // The tasks past it ran first, and recorded and spawned: none of that is kept
    PURR_CHECK(breaks(&on_one, &eight, 4, last_first, others, 3, none, 4, 0));
    PURR_CHECK(breaks(&on_one, &eight, 4, last_first, mixed, 2, none, 3, 1)); // (Its pair's other task, after it, leaves)
    PURR_CHECK(breaks(&on_one, &eight, 4, last_first, same, 1, none, 2, 0));
    // ...one of which ended the loop itself, until an earlier one did: the first is the one that counts
    PURR_CHECK(breaks(&on_one, &eight, 4, middle_first, others, 3, 5, 4, 2));
    PURR_CHECK(breaks(&on_one, &eight, 4, middle_first, mixed, 3, 4, 4, 3));
    PURR_CHECK(breaks(&on_one, &eight, 4, last_first, own, 1, 6, 2, 1));
    // The last task ends it: everything is kept, to where it stopped
    PURR_CHECK(breaks(&on_one, &eight, 4, last_first, mixed, 7, none, 8, 0));

    // In a tick on threads the keys wait once more, for the system's own join: none is in the table while its
    // tasks run, and all that were kept are after, in the same order
    PURR_CHECK(breaks(&on_many, &alone, 4, in_order, own, none, none, 8, 0));
    PURR_CHECK(breaks(&on_many, &alone, 4, middle_first, own, 3, 5, 4, 2));
    PURR_CHECK(breaks(&on_many, &alone, 4, last_first, own, 2, none, 3, 1));
    purr_queue_free(&sends_world);
    purr_queue_free(&queue);
}

// A search (purr_loop_next, purr_loop_window), run as generated code runs one: rows in order to where it's told,
// then a window of runs as tasks of a block of their own, and so on. Whichever row ends it, what reaches the
// loop's queue and the entities' table is what the rows up to that one recorded and spawned, in the rows' order,
// each once: the foreach's. A row records an item, and one row in five spawns.
static uint32_t search_count, search_per, search_end; // Its rows, a run of them, and the row that ends it (UINT32_MAX: none)
static uint64_t search_step;      // What a row is reckoned at
static uint32_t search_spin_ns;   // What a row takes, for a pool with a clock
static bool search_windows_fast;  // ...in order: a window's rows take nothing (so a window earns its call back, whatever the machine does meanwhile)
static uint64_t *search_memory;   // What the search remembers of its runs (purr_loop_search.memory), or NULL
static uint32_t search_first;     // The row its first window began at (UINT32_MAX: none)
static uint32_t search_windows;   // The windows it was given
static uint32_t search_total;     // The rows its folds would count: in order, and those of the runs up to the one that broke
static uint32_t search_gone;      // The rows gone through, kept or not
static bool search_asked_wrong;   // A window that wasn't whole runs from where the search was
static bool search_nests;         // A run's thread waits at its first row while other threads take every run left
static uint32_t search_depth;
static bool search_inside;        // The search is under way: a round asked for now is a window's
static void (*search_work)(void *context, uint32_t thread); // The window's round under way, for a thread that joins it late
static void *search_round;

typedef struct search_cx {
    uint32_t count, per, from; // The window's end, a run, and its first row
    purr_loop_sends *sends;
    uint32_t *parts;
} search_cx;

static void nesting_round(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    rounds++;
    if (search_inside) { // (Not the tick's own round, where the tick is on the threads)
        search_work = work;
        search_round = context;
    }
    work(context, 1); // Another thread first, which takes what it finds; a run of its that waits lets more in
    work(context, 0);
    search_work = NULL;
}

// A pool that can call in some of its threads: how often it was asked to, and for how many the last time
static uint32_t some_rounds, some_others;

static void some_round(void *self, const uint32_t others, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    some_rounds++;
    some_others = others;
    work(context, 1);
    work(context, 0);
}

// A system that says it's no work: a pool with a clock never has what it took put its tick on the threads
static uint32_t no_work_count(const void *world, uint64_t *work)
{
    (void)world;
    *work = 0;
    return 1;
}

static void search_row(const uint32_t row, const bool in_order)
{
    sent_item *item = purr_queue_push(purr_recording(&sends_world), sizeof *item);
    item->task = row;
    item->n = 0;
    if (row % 5u == 0u) purr_new_entity_key(&break_table, break_key(row, 0));
    search_gone++;
    if (!search_spin_ns || (search_windows_fast && !in_order)) return;
    const uint64_t until = purr_time_now_ns() + search_spin_ns;
    while (purr_time_now_ns() < until) {
    }
}

static void search_run(void *context, const uint32_t task)
{
    const search_cx *cx = context;
    purr_queue *const was = purr_loop_sends_task(cx->sends, task);
    purr_loop_keys_task(cx->sends, task);
    const uint32_t first = cx->from + task * cx->per;
    const uint32_t end = cx->count - first > cx->per ? first + cx->per : cx->count;
    uint32_t done = 0;
    if (search_nests && search_work && task % 3u == 1u && search_depth < 4u) {
        search_depth++;
        search_work(search_round, 1u + search_depth); // They're done, every one, before this run's first row
        search_depth--;
    }
    for (uint32_t row = first; row < end; row++) {
        if ((row & 15u) == 0u && purr_loop_skips(cx->sends, task)) break; // (As a generated run asks, every sixteenth row)
        search_row(row, false);
        done++;
        if (row == search_end) {
            purr_loop_broke(cx->sends, task);
            break;
        }
    }
    cx->parts[task] = done;
    purr_loop_keys_done(cx->sends, task);
    purr_task_queue = was;
}

static void run_search(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)world;
    (void)pieces;
    if (task) return;
    purr_queue *const into = purr_recording(&sends_world);
    const uint32_t count = search_count, per = search_per;
    const uint32_t tasks = (count + per - 1u) / per;
    purr_loop_search search = {.memory = search_memory};
    uint32_t at = 0, to = count;
    search_inside = true;
    for (;;) {
        const uint32_t runs = tasks > 1u ? purr_loop_next(&search, at, count, per, search_step, &to) : 0u;
        search_asked_wrong |= to <= at || to > count;
        if (runs) {
            if (!search_windows) search_first = at;
            search_windows++;
            search_asked_wrong |= (uint64_t)(runs - 1u) * per >= to - at || (uint64_t)runs * per < to - at;
            purr_loop_sends *const block = purr_loop_sends_begin(runs);
            uint32_t *const parts = calloc(runs, sizeof *parts);
            const search_cx cx = {to, per, at, block, parts};
            const bool ended = purr_loop_window(&search, block, runs, search_run, (void *)(uintptr_t)&cx);
            const uint32_t ran = purr_loop_ran(block);
            search_asked_wrong |= ended != (ran < runs || (search_end >= at && search_end < to));
            purr_loop_keys_end(block, &break_table);
            purr_loop_sends_end(block, into);
            for (uint32_t t = 0; t < ran; t++) search_total += parts[t];
            free(parts);
            if (ended) break;
            at = to;
            if (at >= count) break;
            continue;
        }
        bool ended = false;
        for (; at < to && !ended; at++) {
            search_row(at, true);
            search_total++;
            ended = at == search_end;
        }
        if (ended || at >= count) break;
    }
    search_inside = false;
}

// The search over `count` rows that row `end` ends, on `jobs`: whether it left what the foreach leaves
static bool searches(const purr_tick_systems *tick, const purr_jobs *jobs, const uint32_t count, const uint32_t end)
{
    search_count = count;
    search_end = end;
    search_total = search_gone = search_windows = 0;
    search_first = UINT32_MAX;
    search_asked_wrong = false;
    purr_run_systems(NULL, tick, jobs);
    const uint32_t kept = end < count ? end + 1u : count;
    bool right = search_total == kept && search_gone >= kept && !search_asked_wrong && purr_task_queue == NULL;
    purr_queue_place at = {0u, 0u};
    uint32_t slot = 0;
    for (uint32_t row = 0; row < count; row++) {
        const purr_entity key = break_key(row, 0);
        if (row >= kept) {
            right &= row % 5u != 0u || !purr_entity_alive(&break_table, key);
            continue;
        }
        const sent_item *item = purr_queue_next(&sends_world, &at);
        right &= item && item->task == row;
        if (row % 5u == 0u) right &= purr_entity_slot_index(&break_table, key) == slot++;
    }
    right &= purr_queue_next(&sends_world, &at) == NULL && break_table.next_unused == slot;
    if (!right) printf("    %u rows ended by row %u: counted %u for %u, went through %u, in %u windows%s\n", count, end, search_total,
                       kept, search_gone, search_windows, search_asked_wrong ? ", one of them no window" : "");
    purr_queue_clear(&sends_world);
    purr_entities_free(&break_table);
    memset(&break_table, 0, sizeof break_table);
    return right;
}

PURR_TEST(jobs_a_search_is_the_foreach_whichever_row_ends_it)
{
    const purr_system_tasks light[1] = {{.count = light_count, .run = run_search, .name = "search"}};
    const purr_system_tasks heavy[1] = {
        {.count = heavy_count, .run = run_search, .splits = true, .spawns = true, .settles = true, .name = "search"}};
    purr_queue queue = {0};
    const purr_tick_systems on_one = {light, 1, NULL, &queue, &break_table};
    const purr_tick_systems on_many = {heavy, 1, NULL, &sends_world, &break_table}; // What its system records joins there
    const purr_jobs eight = {.threads = 8, .run = nesting_round};
    const purr_jobs alone = {.threads = 8, .run = alone_run};
    const purr_jobs timed = {.threads = 8, .run = nesting_round, .timed = true};
    const uint32_t none = UINT32_MAX;
    // Rows reckoned at 2.5 microseconds each, in runs of seven: by the reckoning, which is all a pool with no
    // clock has, the search's lead is some tens of rows (jobs.c, SEARCH_PART and SEARCH_ONE; three times as many
    // on the web), its first window half as many again, and the rest go to every thread
    search_step = 100000u;
    search_per = 7u;
    search_spin_ns = 0u;

    // With no pool, or a pool of one thread, it's never given a window, and is the foreach
    const purr_jobs lone = {.threads = 1, .run = nesting_round};
    search_nests = false;
    rounds = 0;
    PURR_CHECK(searches(&on_one, NULL, 600, none) && search_windows == 0u);
    PURR_CHECK(searches(&on_one, NULL, 600, 311) && search_windows == 0u && search_gone == 312u);
    PURR_CHECK(searches(&on_one, &lone, 600, none) && search_windows == 0u);
    PURR_CHECK(searches(&on_one, &lone, 600, 311) && search_windows == 0u && search_gone == 312u);
    PURR_CHECK(rounds == 0u);

    // One that ends in its first rows never calls a thread, and one that never ends calls them twice, in two rounds
    PURR_CHECK(searches(&on_one, &eight, 600, 0) && rounds == 0u && search_windows == 0u && search_gone == 1u);
    PURR_CHECK(searches(&on_one, &eight, 600, 30) && rounds == 0u && search_gone == 31u);
    PURR_CHECK(searches(&on_one, &eight, 600, none) && rounds == 2u && search_windows == 2u && search_gone == 600u);
    // ...the first of them for one thread more, where the pool can call in some of its threads, and the second
    // for them all
    const purr_jobs some = {.threads = 8, .run = nesting_round, .run_some = some_round};
    rounds = some_rounds = some_others = 0;
    PURR_CHECK(searches(&on_one, &some, 600, none) && search_windows == 2u && some_rounds == 1u && some_others == 1u && rounds == 1u);
    rounds = 0;
    // Few rows past its lead are one window more, and too few are none: in order to the end
    PURR_CHECK(searches(&on_one, &eight, 6, none) && search_windows == 0u);
#ifdef __wasm__
    PURR_CHECK(searches(&on_one, &eight, 123, none) && search_windows == 0u);
    PURR_CHECK(searches(&on_one, &eight, 150, none) && search_windows == 1u);
#else
    PURR_CHECK(searches(&on_one, &eight, 43, none) && search_windows == 0u);
    PURR_CHECK(searches(&on_one, &eight, 60, none) && search_windows == 1u);
#endif

    // Every row there is ends it in turn, and none does. One thread takes a window's runs in order: no row past the
    // one that ends it is gone through, as no run past that one is handed out
    bool right = true, exact = true;
    for (uint32_t end = 0; end <= 600u; end++) {
        right &= searches(&on_one, &eight, 600, end < 600u ? end : none);
        exact &= search_gone == (end < 600u ? end + 1u : 600u);
        right &= searches(&on_one, &alone, 600, end < 600u ? end : none);
        exact &= search_gone == (end < 600u ? end + 1u : 600u);
    }
    PURR_CHECK(right);
    PURR_CHECK(exact);
    // ...and with runs' threads waiting at their first row while other threads take every run left: runs past the
    // one that ends it have run, recorded and spawned by then, and none of that is kept
    search_nests = true;
    right = true;
    bool past = false;
    for (uint32_t end = 0; end <= 600u; end++) {
        right &= searches(&on_one, &eight, 600, end < 600u ? end : none);
        past |= end < 600u && search_gone > end + 1u;
    }
    PURR_CHECK(right);
    PURR_CHECK(past);
    // A loop with a ragged end, and one of two runs
    for (uint32_t end = 0; end <= 601u; end += 3u) right &= searches(&on_one, &eight, 601, end < 601u ? end : none);
    for (uint32_t end = 0; end <= 13u; end++) right &= searches(&on_one, &eight, 13, end < 13u ? end : none);
    PURR_CHECK(right);

    // In a tick on threads a window is a place among the tick's loops, its keys wait for the system's own join,
    // and the rows are the same. A call of every thread is reckoned at four times as much there (the threads have
    // left the tick and are called back: jobs.c, SEARCH_LOST), so it waits for a second window of one thread more
    // to have paid for it: three windows where a tick on one thread has two
    search_nests = false;
    for (uint32_t end = 0; end <= 600u; end += 7u) right &= searches(&on_many, &alone, 600, end < 600u ? end : none);
    right &= searches(&on_many, &alone, 600, none) && search_windows == 3u;
    PURR_CHECK(right);

    // A pool with a clock goes by what the rows took, which no two runs of this agree on: whatever it says, the
    // rows are the same. (Two microseconds a row: a few hundred rows are past any lead.)
    const purr_system_tasks unreckoned[1] = {{.count = no_work_count, .run = run_search, .name = "search"}};
    const purr_tick_systems on_one_timed = {unreckoned, 1, NULL, &queue, &break_table};
    search_spin_ns = 2000u;
    search_nests = true;
    uint32_t windows = 0;
    for (uint32_t end = 0; end <= 600u; end += 67u) {
        right &= searches(&on_one_timed, &timed, 600, end < 600u ? end : none);
        windows += search_windows;
    }
    PURR_CHECK(windows > 0u);
    search_nests = false;
    for (uint32_t end = 5; end <= 600u; end += 119u) right &= searches(&on_many, &timed, 600, end < 600u ? end : none);
    PURR_CHECK(right);
    search_spin_ns = 0u;
    purr_queue_free(&sends_world);
    purr_queue_free(&queue);
}

// What a search remembers of its runs (purr_loop_search.memory; jobs.c has the rule, and the word these name)
#define WORD_NEED(doublings) ((uint64_t)(doublings) << 8u)
#define WORD_MISSED (UINT64_C(1) << 11u)
#define WORD_LONG (UINT64_C(1) << 12u)
#define WORD_LENT (UINT64_C(1) << 13u)
#define WORD_EARNED (UINT64_C(1) << 14u)

static uint64_t remembered; // The word of the search these tests run

// One run of the search over `count` rows that row `end` ends, with `remembered` what it is: whether its rows were
// the foreach's. A run with a loan has its first window where its first run of rows ends (seven rows: what a run
// is reckoned at here); one without has read the clock only once by then.
static bool remembers(const purr_tick_systems *tick, const purr_jobs *jobs, const uint32_t count, const uint32_t end, bool *lent)
{
    search_memory = &remembered;
    const bool right = searches(tick, jobs, count, end);
    search_memory = NULL;
    *lent = search_first == 7u;
    return right;
}

// ...with `before` remembered as it begins: what's remembered after it
static bool remembers_from(const purr_tick_systems *tick, const purr_jobs *jobs, const uint64_t before, const uint32_t end,
                           const bool lent, const uint64_t after)
{
    bool was_lent = false;
    remembered = before;
    const bool right = remembers(tick, jobs, 700, end, &was_lent);
    if (!right || was_lent != lent || remembered != after)
        printf("    remembering %016llx, ended by row %u: %s, %016llx after (for %s, %016llx)\n", (unsigned long long)before, end,
               was_lent ? "a loan" : "no loan", (unsigned long long)remembered, lent ? "a loan" : "none", (unsigned long long)after);
    return right && was_lent == lent && remembered == after;
}

PURR_TEST(jobs_a_search_remembers_its_runs_and_decides_no_row)
{
    const purr_system_tasks unreckoned[1] = {{.count = no_work_count, .run = run_search, .name = "search"}};
    purr_queue queue = {0};
    const purr_tick_systems on_one = {unreckoned, 1, NULL, &queue, &break_table};
    const purr_jobs timed = {.threads = 8, .run = nesting_round, .timed = true};
    const purr_jobs untimed = {.threads = 8, .run = nesting_round};
    const uint32_t none = UINT32_MAX;
    search_per = 7u;
    search_nests = false;

    // The word's turns. 700 rows that take 800 microseconds each in order and nothing in a window: a run no row
    // ends is long and earns any loan back, whatever the machine does meanwhile; one that ends at its first row
    // is short and calls no thread; one that ends in its window's first run (row 9) loses its loan, and is long
    // by the seven rows before it (5.6 milliseconds: long on the web too, where that's 2.7). A run is reckoned at
    // seven rows, so a search with a loan has its first window at row 7.
    search_step = 9362u;
    search_spin_ns = 800000u;
    search_windows_fast = true;
    const uint64_t done = WORD_LONG | WORD_LENT | WORD_EARNED;
    // Trusted after two long runs in a row, and for as long as its runs are long and its loans earned
    PURR_CHECK(remembers_from(&on_one, &timed, 0u, none, false, WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, WORD_LONG, none, false, 1u | WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 1u | WORD_LONG, none, true, 2u | done));
    PURR_CHECK(remembers_from(&on_one, &timed, 2u | done, none, true, 3u | done));
    PURR_CHECK(remembers_from(&on_one, &timed, 254u | done, none, true, 255u | done));
    PURR_CHECK(remembers_from(&on_one, &timed, 255u | done, none, true, 255u | done));
    // A run that wasn't long ends the trust, however many came before; so does a loan earned by a run that wasn't
    PURR_CHECK(remembers_from(&on_one, &timed, 5u, none, false, WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 5u | WORD_NEED(1) | WORD_LENT | WORD_EARNED, none, false, WORD_NEED(1) | WORD_LONG));
    // A trusted search that ends in its first run of rows calls no thread and is no longer trusted
    rounds = 0;
    PURR_CHECK(remembers_from(&on_one, &timed, 2u | done, 0, false, 3u) && search_windows == 0u && rounds == 0u);
    PURR_CHECK(remembers_from(&on_one, &timed, 3u, none, false, WORD_LONG));
    // A loan lost ends the trust; the second with none earned between doubles the need, and each after, to 128
    PURR_CHECK(remembers_from(&on_one, &timed, 2u | done, 9, true, 3u | WORD_LONG | WORD_LENT));
    PURR_CHECK(remembers_from(&on_one, &timed, 3u | WORD_LONG | WORD_LENT, none, false, WORD_MISSED | WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 1u | WORD_MISSED | WORD_LONG, 9, true, 2u | WORD_MISSED | WORD_LONG | WORD_LENT));
    PURR_CHECK(remembers_from(&on_one, &timed, 2u | WORD_MISSED | WORD_LONG | WORD_LENT, none, false, WORD_NEED(1) | WORD_MISSED | WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 2u | WORD_NEED(1) | WORD_MISSED | WORD_LONG, none, false, 3u | WORD_NEED(1) | WORD_MISSED | WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 3u | WORD_NEED(1) | WORD_MISSED | WORD_LONG, none, true, 4u | WORD_NEED(1) | WORD_MISSED | done));
    PURR_CHECK(remembers_from(&on_one, &timed, 9u | WORD_NEED(5) | WORD_MISSED | WORD_LONG | WORD_LENT, none, false, WORD_NEED(6) | WORD_MISSED | WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 9u | WORD_NEED(6) | WORD_MISSED | WORD_LONG | WORD_LENT, none, false, WORD_NEED(6) | WORD_MISSED | WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 126u | WORD_NEED(6) | WORD_LONG, none, false, 127u | WORD_NEED(6) | WORD_LONG));
    PURR_CHECK(remembers_from(&on_one, &timed, 127u | WORD_NEED(6) | WORD_LONG, none, true, 128u | WORD_NEED(6) | done));
    // ...and a loan a long run earned back sets the need to two again
    PURR_CHECK(remembers_from(&on_one, &timed, 4u | WORD_NEED(1) | WORD_MISSED | done, none, true, 5u | done));
    // Any 64 bits are a word: a need past the most is the most, and the bits that are nothing's are dropped
    PURR_CHECK(remembers_from(&on_one, &timed, 200u | WORD_NEED(7) | WORD_LONG, none, true, 201u | WORD_NEED(6) | done));
    PURR_CHECK(remembers_from(&on_one, &timed, UINT64_C(0xffffffffffff0000) | 1u | WORD_LONG, none, true, 2u | done));
    PURR_CHECK(remembers_from(&on_one, &timed, UINT64_MAX, none, true, 255u | done)); // (...which read as a loan a long run earned)
    // A run is long by its windows' rows too: rows of 100 microseconds are 0.7 milliseconds gone through where the
    // loan's window begins, which isn't long, and 70 by its end, which is. (A slow moment in those seven rows makes
    // them long by themselves, and then this shows nothing: it can't fail for it.)
    search_spin_ns = 100000u;
    PURR_CHECK(remembers_from(&on_one, &timed, 2u | done, none, true, 3u | done));
    search_spin_ns = 800000u;

    // As it goes, from nothing. Long and short turn about is never two long runs in a row, so never a loan: the
    // search without what's remembered, which is also what two worlds get whose one loop is long in the one
    // and short in the other
    bool right = true, lent = false, any = false;
    remembered = 0u;
    for (int run = 0; run < 8; run++) {
        right &= remembers(&on_one, &timed, 700, run % 2 ? 0u : none, &lent);
        any |= lent;
    }
    PURR_CHECK(right && !any && remembered == 1u); // (One long run before the last, which was short)
    // Long two runs in three, the third ending just past its first run of rows: it's lent twice, loses both, and
    // then needs four long runs in a row, which it gets only when the pattern stops
    static const bool lends[15] = {false, false, true, false, false, true, false, false, false, false, false, false, false, true, true};
    remembered = 0u;
    for (int run = 0; run < 15; run++) {
        right &= remembers(&on_one, &timed, 700, run < 9 && run % 3 == 2 ? 9u : none, &lent);
        if (lent != lends[run]) printf("    run %d of the pattern: %s\n", run, lent ? "a loan" : "no loan");
        right &= lent == lends[run];
    }
    PURR_CHECK(right && remembered == (5u | done));
    // Rows that can't make a run long get no loan, whatever is remembered, and such a run isn't long: 28 rows of
    // two microseconds. After the first seven, 21 still justify a thread even on web (42 us),
    // while the whole run stays short with instrumentation overhead. Its first window comes where
    // the search without what's remembered has it. (The clock could be read across a moment the machine took the
    // thread away, which reads as slow rows: asked until it wasn't, a hundred times. Android's
    // emulator takes ten microseconds to read it, so no row there is two long by it, and this says nothing.)
    search_spin_ns = 2000u;
    const uint64_t asked = purr_time_now_ns();
    for (int i = 0; i < 100; i++) (void)purr_time_now_ns();
    bool none_lent = purr_time_now_ns() - asked > 100u * 1000u;
    for (int attempt = 0; attempt < 100 && !none_lent; attempt++) {
        remembered = 200u | WORD_LONG;
        search_memory = &remembered;
        right &= searches(&on_one, &timed, 28, none);
        search_memory = NULL;
        none_lent = search_first != 7u && remembered == 201u;
    }
    PURR_CHECK(right && none_lent);
    // A pool with no clock remembers nothing and reads nothing remembered: the windows it gives are the ones it
    // gave, and the word is as it was
    search_step = 100000u;
    search_spin_ns = 0u;
    search_windows_fast = false;
    remembered = 200u | WORD_LONG;
    search_memory = &remembered;
    rounds = 0;
    PURR_CHECK(searches(&on_one, &untimed, 600, none) && rounds == 2u && search_windows == 2u && remembered == (200u | WORD_LONG));
    search_memory = NULL;

    // Whatever is remembered, the rows are the foreach's. Every row of 600 ends the search in turn, and none, with
    // the word set before each run: trusted (a loan each run: eight microseconds a row make 600 rows long, on
    // the web too, where long is three times as much), never to be trusted, and other bits; then with every
    // search's word poisoned by the runtime as its run begins
    search_spin_ns = 8000u;
    search_nests = true;
    uint32_t loans = 0;
    uint64_t bits = UINT64_C(0x9e3779b97f4a7c15);
    for (uint32_t end = 0; end <= 600u; end++) {
        remembered = 255u | WORD_LONG;
        search_memory = &remembered;
        right &= searches(&on_one, &timed, 600, end < 600u ? end : none);
        loans += search_first == 1u; // (A run is reckoned at one row here)
        if (end % 3u == 0u) {
            remembered = WORD_NEED(6) | WORD_MISSED;
            right &= searches(&on_one, &timed, 600, end < 600u ? end : none);
        }
        if (end % 7u == 0u) {
            bits = bits * UINT64_C(6364136223846793005) + UINT64_C(1442695040888963407);
            remembered = bits;
            right &= searches(&on_one, &timed, 600, end < 600u ? end : none);
        }
        search_memory = NULL;
    }
    PURR_CHECK(right);
    PURR_CHECK(loans > 500u); // (Every run but those a row of the first run ends; a slow moment can cost a few more)
    remembered = 0u;
    search_memory = &remembered;
    purr_loop_memory_poison(true, 255u | WORD_LONG);
    for (uint32_t end = 3; end <= 600u; end += 41u) {
        right &= searches(&on_one, &timed, 600, end < 600u ? end : none);
        right &= (remembered & 0xffu) == 255u; // What was put there, with this run's account of itself
    }
    purr_loop_memory_poison(true, UINT64_MAX);
    for (uint32_t end = 3; end <= 600u; end += 41u) right &= searches(&on_one, &timed, 600, end < 600u ? end : none);
    purr_loop_memory_poison(false, 0u);
    search_memory = NULL;
    PURR_CHECK(right);
    search_spin_ns = 0u;
    search_nests = false;
    purr_queue_free(&sends_world);
    purr_queue_free(&queue);
}

static uint32_t serial_spawn_count(const void *world, uint64_t *work)
{
    (void)world;
    *work = 4u;
    return 2u;
}

static void serial_spawn_run(void *world, const uint32_t task, const uint32_t pieces)
{
    (void)pieces;
    purr_entities *e = world;
    if (task == 0u) {
        const purr_entity k0 = {10u, 1u}, k1 = {10u, 2u};
        (void)purr_new_entity_key(e, k0);
        (void)purr_new_entity_key(e, k1);
        PURR_CHECK(!purr_entity_alive(e, k0) && purr_entity_slot_index(e, k0) == UINT32_MAX);
    } else {
        const purr_entity k2 = {10u, 3u};
        (void)purr_new_entity_key(e, k2);
        PURR_CHECK(purr_entity_slot_index(e, (purr_entity){10u, 1u}) == UINT32_MAX);
    }
}

PURR_TEST(jobs_run_serial_system_settles_spawned_keys_in_task_order)
{
    purr_entities e = {0};
    const purr_system_tasks sys = {.count = serial_spawn_count, .run = serial_spawn_run, .spawns = true, .settles = true, .name = "serial_spawn"};
    purr_run_serial_system(&e, &sys, &e);
    const uint32_t s0 = purr_entity_slot_index(&e, (purr_entity){10u, 1u});
    const uint32_t s1 = purr_entity_slot_index(&e, (purr_entity){10u, 2u});
    const uint32_t s2 = purr_entity_slot_index(&e, (purr_entity){10u, 3u});
    PURR_CHECK(s0 != UINT32_MAX && s1 == s0 + 1u && s2 == s1 + 1u);
    purr_entities_free(&e);
}
