#include "purr/jobs.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "purr/page.h"
#include "purr/text.h"
#include "purr/time.h"
#include "purr/worker.h"


// Below this much work in all (see purr_system_tasks.count), a tick runs on
// one thread: waking the others, and then reading on this one what they
// changed from their caches, would cost more than they'd save. It's about half
// a millisecond's work, or on the web, where waking a worker takes longer,
// one and a half.
//
// A test's own build may lower it, to put a small world's ticks on threads:
// PURR_TEST_PARALLEL_WORK, a compile definition of that test's program, which
// then compiles this file itself (purr_test_parallel_work in
// compiler/tests/CMakeLists.txt). No game's build has it.
#if defined(PURR_TEST_PARALLEL_WORK)
#define PARALLEL_WORK ((uint64_t)(PURR_TEST_PARALLEL_WORK))
#elif defined(__wasm__)
#define PARALLEL_WORK 60000000u
#else
#define PARALLEL_WORK 20000000u
#endif

// A parallel loop's steps go to the other threads past this much work: they're
// awake already, running the tick's tasks, so only a loop with next to nothing
// to do stays on its thread. purrc can't tell how long the loops inside a
// step go on, so a step can be far more work than it reckons: low, so a loop
// that's more work than it looks is shared too.
#ifdef __wasm__
#define LOOP_WORK 300000u
#else
#define LOOP_WORK 100000u
#endif

// A parallel loop in a tick that runs on one thread calls the pool's threads
// in for itself past this much work, as the loop finds it: the tick's
// reckoning comes before its systems run, so a list a system fills, or a grid
// it sets the first cells of, counts as empty there. Waking threads for one
// loop costs less than waking them for a tick, which then runs every system
// on them, so it's a tenth of PARALLEL_WORK.
#define ROUND_WORK (PARALLEL_WORK / 10u)

// A system with fewer chunks than there are threads runs each chunk in pieces
// (purr_system_tasks.run): about two tasks a thread, each worth at least this
// much work (a few microseconds), and up to this many pieces a chunk (two a
// thread on 32 threads: with 16, a chunk of costly rows on 12 threads took a
// round of 12 pieces and then one of 4).
#define PIECE_WORK 250000u
#define MOST_PIECES 64u

// A thread takes a system's tasks a few at a time where each is less work
// than this, as many as come to it, so that a system of many chunks that are
// each next to nothing (a few rows of a cheap loop) costs a look for work and
// a count of what's done for every few, not every one. Never so many that the
// system has fewer takings than there are threads.
#define BATCH_WORK 250000u

// A thread that found nothing to do this many times in a row stops looking
// for a while: it yields its core, or leaves the tick where it can (see work).
#define IDLE_LOOKS 256u

#define NONE UINT32_MAX

// What a nanosecond of a system's time counts as, in purrc's units of work:
// PARALLEL_WORK is half a millisecond of them, and PIECE_WORK a few
// microseconds.
#define WORK_PER_NS 40u

// What a system's last ticks took against what purrc reckoned them, for a
// pool that times its ticks (purr_jobs.timed): sums that lose an eighth each
// tick, so a clock that only tells microseconds apart still says something of
// a system that takes less, and a system that changes is found out in a few
// ticks. purrc counts a call as next to nothing and can't tell how long a loop
// goes on, so a few hundred rows of costly code looked like no work at all:
// the tick stayed on one thread, or the chunk in one piece. Only which threads
// run what depends on this, never a result.
typedef struct system_cost {
    uint64_t ns;
    uint64_t work;
} system_cost;

// Kept by the thread that runs ticks, for each table of systems it runs (a
// server's and a client's worlds of one game share theirs).
#define COST_TABLES 4u

// How many threads a tick goes to, for a pool that times its ticks: one, two,
// four, eight or all of them, the fewest it's no slower on. The work of a tick
// that's just worth threads is over before many of them are awake, and the
// rest only look for some: 1024 bots shooting at each other took as long on
// four threads as on twelve, for half the time of all cores together. And what
// purrc reckons of a system may be several times what it takes, so such a tick
// may be quickest on one. Which it is depends on the game and the machine, so
// it's timed: a trial is TRIAL_TICKS ticks on the number of threads there is
// and as many on another, in turn, so that whatever else goes on is on both:
// the next one down, the next one up, and one thread, which wakes nobody and
// so may be quickest where each step down to it is slower. The next trial comes at once while they find better, and
// after a longer rest each time they don't.
//
// Ticks past TRIAL_MOST_NS go to all the threads and try nothing: threads cost
// a tick far less than that, so they aren't what makes it long. Those between
// TRIAL_NS and it are tried too, since the threads alone can take a tick past
// TRIAL_NS (eight slow cores of a phone: 1.4 ms on all of them, 0.6 ms on one),
// but such a trial ends at the first tick that takes over twice as long.
//
// A way is found for a tick of some work. One with over twice as much starts
// again from all the threads.
#define WAYS 5u
#define TRIAL_TICKS 16u
#define TRIAL_RUN 4u // As many on one, then on the other: a tick finds the threads as the one before it left them
#define LEAST_REST 32u
#define MOST_REST 2048u
#define TRIAL_NOISE 0.03 // Two trials of the same differ by as much: more threads have to be quicker by more
#define TRIAL_NS (2u * (uint64_t)PARALLEL_WORK / WORK_PER_NS)
#define TRIAL_MOST_NS (4u * TRIAL_NS)

enum { TRY_FEWER, TRY_MORE, TRY_ONE, TRIES };

typedef struct tick_ways {
    double took[2][TRIAL_TICKS]; // This trial's ticks, on the way there is and the one tried: ns a unit of work
    uint32_t way;                // The one there is, down from all the threads: 0 is all, WAYS - 1 is one
    uint32_t tried;              // The one this trial tries
    uint32_t ticks;              // This trial's so far
    uint32_t rest, rested;       // The ticks from one trial to the next, and those there have been
    uint32_t turn;               // What the next trial tries: TRY_FEWER, TRY_MORE or TRY_ONE
    uint64_t last_ns;            // The last tick's
    uint64_t found_for;          // The work of a tick, as purrc reckons it, when the way there is was found
} tick_ways;

typedef struct cost_table {
    const purr_system_tasks *systems;
    uint32_t count;
    system_cost *costs;
    tick_ways ways;
} cost_table;
static PURR_THREAD_LOCAL cost_table cost_tables[COST_TABLES];
static PURR_THREAD_LOCAL uint32_t cost_table_next;

static cost_table *costs_of(const purr_tick_systems *tick, const purr_jobs *jobs)
{
    if (!jobs || !jobs->timed || jobs->threads < 2u || !tick->count) return NULL;
    for (uint32_t i = 0; i < COST_TABLES; i++) {
        if (cost_tables[i].systems == tick->systems && cost_tables[i].count == tick->count) return &cost_tables[i];
    }
    cost_table *table = &cost_tables[cost_table_next++ % COST_TABLES]; // The one filled longest ago
    free(table->costs);
    *table = (cost_table){.systems = tick->systems, .count = tick->count,
                          .costs = purr_alloc_zeroed(tick->count, sizeof(system_cost))};
    return table;
}

// The threads a way has: `fewer` ways down from all of them.
static uint32_t way_threads(const uint32_t fewer, const uint32_t most)
{
    if (fewer == 0u) return most;
    const uint32_t threads = 1u << (WAYS - 1u - fewer);
    return threads < most ? threads : most;
}

// The next way from `way` with another number of threads the pool can give, or `way` itself: fewer, or more.
static uint32_t way_beside(const uint32_t way, const bool fewer, const purr_jobs *jobs)
{
    const uint32_t threads = way_threads(way, jobs->threads);
    uint32_t at = way;
    while (fewer ? at + 1u < WAYS : at > 0u) {
        at = fewer ? at + 1u : at - 1u;
        const uint32_t there = way_threads(at, jobs->threads);
        if (there != threads && (there == 1u || there == jobs->threads || jobs->run_some)) return at;
    }
    return way;
}

// The way the next tick goes.
static uint32_t way_next(tick_ways *ways, const purr_jobs *jobs, const uint64_t work)
{
    if (ways->last_ns > TRIAL_MOST_NS) {
        ways->ticks = 0u; // What else there was to a trial went another way
        return 0u;
    }
    if (work / 2u > ways->found_for) {
        ways->way = ways->ticks = ways->rest = ways->rested = 0u;
        ways->turn = TRY_FEWER;
        ways->found_for = work;
    }
    if (ways->rested < ways->rest) {
        ways->rested++;
        ways->tried = ways->way; // In no trial: way_seen leaves this tick out
        return ways->way;
    }
    if (ways->ticks == 0u) {
        for (uint32_t i = 0; i < TRIES; i++) {
            ways->tried = ways->turn == TRY_ONE ? WAYS - 1u : way_beside(ways->way, ways->turn == TRY_FEWER, jobs);
            if (ways->tried != ways->way) break;
            ways->turn = (ways->turn + 1u) % TRIES; // None that way
        }
    }
    return ways->ticks / TRIAL_RUN & 1u ? ways->tried : ways->way;
}

static double middle(double *const took)
{
    for (uint32_t i = 1; i < TRIAL_TICKS; i++) {
        const double at = took[i];
        uint32_t k = i;
        for (; k > 0u && took[k - 1u] > at; k--) took[k] = took[k - 1u];
        took[k] = at;
    }
    return (took[TRIAL_TICKS / 2u - 1u] + took[TRIAL_TICKS / 2u]) / 2.0;
}

// A trial that found nothing better: another comes after a longer rest.
static void way_stays(tick_ways *ways)
{
    ways->ticks = 0u;
    ways->rested = 0u;
    ways->turn = (ways->turn + 1u) % TRIES;
    ways->rest = ways->rest < LEAST_REST ? LEAST_REST : ways->rest < MOST_REST ? ways->rest * 2u : MOST_REST;
}

// What a tick of this much work took on the way it went. A trial over, ticks
// go the way it tried if that has fewer threads and isn't slower, or has more
// and is quicker.
static void way_seen(tick_ways *ways, const uint64_t ns, const uint64_t work)
{
    const bool counts = ways->last_ns <= TRIAL_MOST_NS && ways->tried != ways->way && work;
    ways->last_ns = ns;
    if (!counts) return;
    const uint32_t run = ways->ticks / TRIAL_RUN;
    const uint32_t at = run / 2u * TRIAL_RUN + ways->ticks % TRIAL_RUN;
    ways->took[run & 1u][at] = (double)ns / (double)work;
    if (run & 1u && ns > TRIAL_NS && ways->took[1][at] > ways->took[0][at] * 2.0) {
        way_stays(ways);
        return;
    }
    if (++ways->ticks < 2u * TRIAL_TICKS) return;
    ways->found_for = work;
    const double here = middle(ways->took[0]), there = middle(ways->took[1]);
    if (ways->tried < ways->way ? there < here * (1.0 - TRIAL_NOISE) : there <= here) {
        ways->way = ways->tried;
        ways->ticks = ways->rest = ways->rested = 0u;
        return;
    }
    way_stays(ways);
}

// A system's work this tick: purrc's reckoning, or what its last ticks' time
// says of as many rows where that's more.
static uint64_t work_of(const system_cost *cost, const uint64_t work)
{
    if (!cost || !cost->work) return work;
    const double timed = (double)work * (double)cost->ns * (double)WORK_PER_NS / (double)cost->work;
    return timed <= (double)work ? work : timed < 1e18 ? (uint64_t)timed : (uint64_t)1e18;
}

static void note_cost(system_cost *cost, const uint64_t ns, const uint64_t work)
{
    if (!work) return; // Nothing ran (no rows, or a predicted tick that left it out)
    cost->ns = cost->ns - cost->ns / 8u + ns;
    cost->work = cost->work - cost->work / 8u + (work < (uint64_t)1e15 ? work : (uint64_t)1e15);
}

// A system's pages for chunks that go in pieces (system_state.owned)
enum { OWNING = 1, OWNED };

typedef struct pending_entities {
    purr_entity *keys;
    uint32_t count, room;
} pending_entities;

typedef struct task_context {
    purr_queue *queue;
    pending_entities *pending; // Exact final keys; registered when this system joins
    bool settles;
    bool direct_end; // Serial single-task system: purr_row_order_end can register keys directly
    purr_gather *gather; // Its log, where its system's chunks go in pieces (purr/jobs.h); else NULL
} task_context;

// The pieces each of a system's chunks runs in, from how many there are
// against the threads, and how much work they are.
static uint32_t pieces_for(const uint32_t chunks, const uint64_t work, const uint32_t threads)
{
    if (chunks == 0 || chunks >= threads) return 1u;
    uint64_t pieces = (2u * threads + chunks - 1u) / chunks;
    const uint64_t worth = work / chunks / PIECE_WORK;
    if (worth < pieces) pieces = worth;
    return pieces < 1u ? 1u : pieces > MOST_PIECES ? MOST_PIECES : (uint32_t)pieces;
}

static PURR_THREAD_LOCAL task_context *running;
PURR_THREAD_LOCAL purr_queue *purr_task_queue;
PURR_THREAD_LOCAL purr_made_run *purr_made_now;
PURR_THREAD_LOCAL purr_gather *purr_task_gather;

// A run's changes by entity and component: an open table, never more than half full
typedef struct made_note {
    purr_entity entity;
    void *change; // NULL in a place that's free
    uint32_t component;
} made_note;

typedef struct purr_made_notes {
    made_note *at;
    uint32_t count, room;
} purr_made_notes;

static made_note *made_note_at(const purr_made_notes *notes, const purr_entity e, const uint32_t component)
{
    uint64_t h = (e.birth ^ (e.lineage * UINT64_C(0x9E3779B97F4A7C15)) ^ component) * UINT64_C(0xD6E8FEB86659FD93);
    h ^= h >> 32;
    for (uint32_t i = (uint32_t)h & (notes->room - 1u);; i = (i + 1u) & (notes->room - 1u)) {
        made_note *note = &notes->at[i];
        if (!note->change || (note->component == component && purr_entity_equal(note->entity, e))) return note;
    }
}

void purr_made_note(purr_made_run *run, const purr_entity e, const uint32_t component, void *change)
{
    if (!run->notes) run->notes = purr_alloc_zeroed(1, sizeof *run->notes);
    purr_made_notes *notes = run->notes;
    if (notes->count * 2u >= notes->room) {
        const purr_made_notes was = *notes;
        notes->room = was.room ? was.room * 2u : 64u;
        notes->at = purr_alloc_zeroed(notes->room, sizeof *notes->at);
        for (uint32_t i = 0; i < was.room; i++) {
            if (was.at[i].change) *made_note_at(notes, was.at[i].entity, was.at[i].component) = was.at[i];
        }
        free(was.at);
    }
    made_note *note = made_note_at(notes, e, component);
    if (!note->change) notes->count++;
    *note = (made_note){e, change, component};
}

void *purr_made_noted(const purr_made_run *run, const purr_entity e, const uint32_t component)
{
    return run->notes ? made_note_at(run->notes, e, component)->change : NULL;
}

void purr_made_forget(purr_made_run *run)
{
    free(run->notes->at);
    free(run->notes);
    run->notes = NULL;
}

// A done system's tasks' logs, while its `done` runs (purr_gathered)
static PURR_THREAD_LOCAL const purr_gather *gathered;
static PURR_THREAD_LOCAL uint32_t gathered_count;

// An entry after those in `*bytes`, which has `*used` of its `*room` bytes (`first` where it has none yet)
static void gather_append(uint8_t **bytes, uint32_t *used, uint32_t *room, const uint32_t first, const uint32_t tag, const void *entry,
                          const uint32_t size)
{
    const uint32_t padded = (size + 7u) & ~7u;
    if (padded < size || padded > UINT32_MAX - 8u - *used) purr_out_of_memory();
    const uint32_t need = *used + 8u + padded;
    if (need > *room) {
        uint32_t grown = *room ? *room : first;
        while (grown < need) grown = grown > UINT32_MAX / 2u ? UINT32_MAX : grown * 2u;
        *bytes = purr_realloc(*bytes, *room, grown);
        *room = grown;
    }
    const uint32_t head[2] = {tag, size};
    memcpy(*bytes + *used, head, sizeof head);
    if (size) memcpy(*bytes + *used + 8u, entry, size);
    if (padded > size) memset(*bytes + *used + 8u + size, 0, padded - size);
    *used = need;
}

// Into the log's own bytes, which are in the order pushed
static void gather_add(purr_gather *log, const uint32_t tag, const void *entry, const uint32_t size)
{
    gather_append(&log->bytes, &log->used, &log->room, 1024u, tag, entry, size);
    log->open += tag != 0u;
}

// ...and into a share's. (A share's first bytes are few: a log has 65 shares, and a task's entries may be a handful)
static void gather_add_to(purr_gather *log, const uint32_t share, const uint32_t tag, const void *entry, const uint32_t size)
{
    if (!log->lists) log->lists = purr_alloc_zeroed(PURR_GATHER_LISTS, sizeof *log->lists);
    purr_gather_list *list = &log->lists[share];
    gather_append(&list->bytes, &list->used, &list->room, 256u, tag, entry, size);
    list->count += tag != 0u;
    log->shared += tag != 0u;
    if (share < PURR_GATHER_SHARES) log->has |= UINT64_C(1) << share;
}

// (Each of these is handed the log, which its caller read of its thread once, before its rows: purr/jobs.h)
void purr_gather_push(purr_gather *log, const uint32_t tag, const void *entry, const uint32_t size)
{
    if (!log) return;
    gather_add(log, tag, entry, size);
    log->unshared |= 1u; // No share was said for it: its log is in the order pushed
}

// (purr_gather_put_to, in the header, is this for an entry of a share with targets that its list has room for)
void purr_gather_push_to_any(purr_gather *log, const uint32_t tag, const void *entry, const uint32_t size, const uint32_t share)
{
    // One that changes nothing is no entry: its targets are stored nowhere (gone, or not there until the tick's
    // end), which is so whenever it's asked while the tick's systems run
    if (!log || share == PURR_GATHER_NOWHERE) return;
    if (share == PURR_GATHER_ORDERED) { // In the rows' order among themselves, wherever the others go
        gather_add_to(log, share, tag, entry, size);
        log->ordered_open++;
    } else if (share > PURR_GATHER_ORDERED || log->unshared) {
        // Its targets are in two shares, or those of one before it were: in the order pushed from that one on,
        // after everything the task pushed to a share
        gather_add(log, tag, entry, size);
        log->unshared |= 1u;
    } else {
        gather_add_to(log, share, tag, entry, size);
    }
}

void purr_gather_row(purr_gather *log)
{
    if (!log) return;
    // A row's end is where its entries in the rows' order let go of what the row made, and those in the order
    // pushed. An entry of a share with targets ends by itself.
    if (log->ordered_open) {
        gather_add_to(log, PURR_GATHER_ORDERED, 0u, NULL, 0u);
        log->ordered_open = 0u;
    }
    if (!log->open) return;
    gather_add(log, 0u, NULL, 0u);
    log->open = 0u;
}

// A log, empty again for its task's next run
static void gather_reset(purr_gather *log)
{
    // (Only the shares it has entries of: a log is made empty twice a tick, and most of a task's 65 have none)
    for (uint64_t left = log->has; left; left &= left - 1u) {
        purr_gather_list *list = &log->lists[__builtin_ctzll(left)];
        list->used = list->count = 0u;
    }
    if (log->lists) log->lists[PURR_GATHER_ORDERED].used = log->lists[PURR_GATHER_ORDERED].count = 0u;
    log->has = 0u;
    log->used = log->open = log->ordered_open = log->shared = log->unshared = 0u;
}

const purr_gather *purr_gathered(uint32_t *tasks)
{
    *tasks = gathered_count;
    return gathered;
}

// Profiling (purr/profile.h): the jobs', when the host gave them one; the
// systems' first start and last end while a tick runs on threads.

// The least and the most of an atomic clock reading.
static void note_least(_Atomic uint64_t *least, const uint64_t t)
{
    uint64_t seen = atomic_load(least);
    while ((seen == 0 || t < seen) && !atomic_compare_exchange_weak(least, &seen, t)) {
    }
}

static void note_most(_Atomic uint64_t *most, const uint64_t t)
{
    uint64_t seen = atomic_load(most);
    while (t > seen && !atomic_compare_exchange_weak(most, &seen, t)) {
    }
}

purr_entity purr_new_entity_key(purr_entities *t, const purr_entity key)
{
    if (!running || !running->settles) return purr_entity_create_key(t, key);
    pending_entities *pending = running->pending;
    if (pending->count == pending->room) {
        if (pending->room > UINT32_MAX / 2u) purr_out_of_memory();
        const uint32_t room = pending->room ? pending->room * 2u : 8u;
        pending->keys = purr_realloc(pending->keys, (size_t)pending->room * sizeof *pending->keys,
                                    (size_t)room * sizeof *pending->keys);
        pending->room = room;
    }
    pending->keys[pending->count++] = key;
    return key;
}

purr_entity purr_new_entity(purr_entities *t)
{
    return purr_entity_create(t);
}

static void *zeroed(const size_t count, const size_t size)
{
    return purr_alloc_zeroed(count ? count : 1u, size);
}

static void run_task(void *world, const purr_system_tasks *system, task_context *context, const uint32_t task,
                     const uint32_t pieces)
{
    purr_memory_sync(); // Its queue's pages, which another thread may have made in an earlier tick
    running = context;
    purr_task_queue = context->queue;
    purr_task_gather = context->gather;
    system->run(world, task, pieces);
    running = NULL;
    purr_task_queue = NULL;
    purr_task_gather = NULL;
}

// Register exact logical identities in canonical task/source order. No Entity
// value or payload changes at this join: callers already received final keys.
static void settle_system(const purr_tick_systems *tick, const uint32_t tasks, pending_entities *pending)
{
    for (uint32_t task = 0; task < tasks; task++) {
        if (!pending[task].count) continue;
        purr_entity_create_keys(tick->entities, pending[task].keys, pending[task].count);
        free(pending[task].keys);
        memset(&pending[task], 0, sizeof pending[task]);
    }
}

void purr_run_serial_system(void *world, const purr_system_tasks *system, purr_entities *entities)
{
    uint64_t work = 0u;
    const uint32_t tasks = system->count(world, &work);
    pending_entities stack_spawned[8];
    pending_entities *spawned = tasks <= 8u ? stack_spawned : zeroed(tasks, sizeof *spawned);
    if (tasks <= 8u) memset(stack_spawned, 0, (size_t)tasks * sizeof *stack_spawned);
    for (uint32_t task = 0u; task < tasks; task++) {
        task_context context = {NULL, &spawned[task], true, tasks == 1u, NULL};
        run_task(world, system, &context, task, 1u);
    }
    for (uint32_t task = 0u; task < tasks; task++) {
        if (!spawned[task].count) continue;
        purr_entity_create_keys(entities, spawned[task].keys, spawned[task].count);
        free(spawned[task].keys);
    }
    if (spawned != stack_spawned) free(spawned);
}

// ---------------------------------------------------------------------------
// On threads

// Each on a cache line of its own: threads take tasks of one system while
// others look at the next one's, which they'd otherwise take from each other
// with every task.
typedef struct system_state {
    _Alignas(64) atomic_uint next;
    atomic_uint done;
    atomic_uint waiting;
    atomic_uint settle_waiting;  // Before it settles: its tasks, and the system that spawns before it
    atomic_uint settle_claimed;
    atomic_uint owned;           // Its pages, for chunks that go in pieces (purr_system_tasks.own): not made, being made, made
    uint32_t tasks;
    uint32_t pieces;
    uint32_t first;
    uint32_t next_settle;
    uint32_t batch;
    uint32_t batches;
    uint64_t work;           // As purrc reckons it (purr_system_tasks.count)
    _Atomic uint64_t spent;  // The time its tasks took in all, for a pool that times its ticks
    _Atomic uint64_t began; // Profiling: when its first task started, and its last ended
    _Atomic uint64_t ended;
} system_state;

// A loop a running system shares out (purr_parallel_for), on its stack.
typedef struct loop_job {
    void (*work)(void *context, uint32_t task);
    void *context;
    uint32_t count;
    atomic_uint next;
    atomic_uint done;
} loop_job;

// Where threads find the loops running systems share out. The job lives on its
// system's thread's stack, so that thread waits for every thread looking at
// it (`users`, counted before they look) to be done before it goes.
#define LOOP_SLOTS 8u
typedef struct loop_slot {
    _Atomic(loop_job *) job;
    atomic_uint users;
} loop_slot;

// A task C started (purr_job_start), until the thread that started it has
// waited for it: free, being filled in, ready for a thread to take, running,
// done.
#define TASK_SLOTS 64u
enum { TASK_FREE, TASK_FILLING, TASK_READY, TASK_RUNNING, TASK_DONE };
typedef struct task_slot {
    atomic_uint state;
    void (*work)(void *context);
    void *context;
} task_slot;

typedef struct tick_run {
    loop_slot loops[LOOP_SLOTS];
    task_slot tasks[TASK_SLOTS];
    atomic_uint tasks_ready;
    atomic_uint tasks_used;
    uint32_t threads;
    const purr_jobs *jobs;
    void *world;
    const purr_tick_systems *tick;
    system_state *state;
    uint32_t *dependents;      // The systems that wait for each: system s's from first_dependent[s] to first_dependent[s + 1]
    uint32_t *first_dependent;
    purr_queue *queues;
    purr_gather *gathers;      // Each task's log, for systems that gather (purr/jobs.h)
    pending_entities *spawned;
    atomic_uint finished;
    // The first system that may have something left to give out: every one
    // before it has given out all its tasks and its settling, so a thread
    // looking for work starts here rather than going through them again
    atomic_uint front;
    purr_profile *profile;     // The pool's, to time each system, or NULL
    system_cost *costs;        // What each system's last ticks took, or NULL
} tick_run;

static void relax(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#elif defined(__aarch64__)
    __asm__ __volatile__("yield");
#endif
}

// There's something for `count` more threads to do: the pool's that left the
// tick for want of it (see work) are asked back.
static void ask(const tick_run *r, const uint32_t count)
{
    if (count && r->jobs->more) r->jobs->more(r->jobs->self, count);
}

// The system is done: those waiting for it are one closer to starting, and
// the next to settle its spawns one closer to it.
static void finish_system(tick_run *r, const uint32_t s)
{
    purr_memory_sync(); // What its tasks made on other threads (see purr/page.h)
    uint32_t ready = 0; // What this lets start
    for (uint32_t i = r->first_dependent[s]; i < r->first_dependent[s + 1u]; i++) {
        system_state *waited = &r->state[r->dependents[i]];
        if (atomic_fetch_sub(&waited->waiting, 1u) == 1u) ready += waited->batches;
    }
    if (r->state[s].next_settle != NONE && atomic_fetch_sub(&r->state[r->state[s].next_settle].settle_waiting, 1u) == 1u) ready++;
    atomic_fetch_add(&r->finished, 1u);
    // This thread goes on to one of them itself, so a system that only lets
    // one more task start wakes nobody
    if (ready > 1u) ask(r, ready - 1u);
}

static void finish_tasks(tick_run *r, const uint32_t s, const uint32_t count)
{
    system_state *st = &r->state[s];
    if (atomic_fetch_add(&st->done, count) + count != st->tasks) return;
    if (st->pieces > 1u && r->tick->systems[s].done) {
        purr_memory_sync(); // The pages its pieces wrote on other threads
        // Its tasks' logs, which a system that gathers runs here in their order; and that's its time too
        const uint64_t began = r->profile || r->costs ? purr_time_now_ns() : 0u;
        gathered = &r->gathers[st->first];
        gathered_count = st->tasks;
        r->tick->systems[s].done(r->world);
        gathered = NULL;
        gathered_count = 0u;
        for (uint32_t task = 0; task < st->tasks; task++) gather_reset(&r->gathers[st->first + task]);
        const uint64_t ended = r->profile || r->costs ? purr_time_now_ns() : 0u;
        if (r->profile) note_most(&st->ended, ended);
        if (r->costs) atomic_fetch_add_explicit(&st->spent, ended - began, memory_order_relaxed);
    }
    if (r->tick->systems[s].settles) atomic_fetch_sub(&st->settle_waiting, 1u);
    else finish_system(r, s);
}

// Something this thread can do now: a task of the earliest system that has
// one ready, or a system's settling. False if there's nothing.
static bool work_once(tick_run *r)
{
    const purr_tick_systems *tick = r->tick;
    bool leading = true; // Every system looked at so far has nothing left to give out
    for (uint32_t s = atomic_load_explicit(&r->front, memory_order_relaxed); s < tick->count; s++) {
        system_state *st = &r->state[s];
        const purr_system_tasks *system = &tick->systems[s];
        if (system->settles && atomic_load(&st->settle_waiting) == 0 && !atomic_exchange(&st->settle_claimed, 1u)) {
            purr_memory_sync(); // What its tasks made on other threads (see purr/page.h)
            settle_system(tick, st->tasks, &r->spawned[st->first]);
            finish_system(r, s);
            return true;
        }
        if (atomic_load(&st->next) >= st->tasks) {
            // Its tasks are all given out, and its settling where it has one:
            // nothing more comes of it this tick, so the front can pass it
            if (leading && (!system->settles || atomic_load(&st->settle_claimed))) {
                unsigned at = s;
                atomic_compare_exchange_strong(&r->front, &at, s + 1u);
            } else {
                leading = false;
            }
            continue;
        }
        leading = false;
        if (atomic_load(&st->waiting)) continue;
        // Its pages, before its chunks' pieces write them at once: made by the
        // first thread that gets here, now that what it waits for is done and
        // has left them as this system finds them. The others look elsewhere
        // meanwhile
        if (st->pieces > 1u && system->own && atomic_load(&st->owned) != OWNED) {
            unsigned not_yet = 0u;
            if (!atomic_compare_exchange_strong(&st->owned, &not_yet, OWNING)) continue;
            purr_memory_sync(); // What the systems before it made on other threads
            system->own(r->world);
            atomic_store(&st->owned, OWNED);
            ask(r, st->batches - 1u); // The threads asked for its tasks may have left while there were none to take
        }
        const uint32_t first = atomic_fetch_add(&st->next, st->batch);
        if (first >= st->tasks) continue;
        const uint32_t end = st->tasks - first > st->batch ? first + st->batch : st->tasks;
        purr_memory_sync(); // What the systems before it made on other threads
        const uint64_t began = r->profile || r->costs ? purr_time_now_ns() : 0u;
        if (r->profile) note_least(&st->began, began);
        for (uint32_t task = first; task < end; task++) { // Each with its own queue and handles, as on its own
            task_context context = {&r->queues[st->first + task], &r->spawned[st->first + task], system->settles, false,
                                    st->pieces > 1u ? &r->gathers[st->first + task] : NULL};
            run_task(r->world, system, &context, task, st->pieces);
        }
        const uint64_t ended = r->profile || r->costs ? purr_time_now_ns() : 0u;
        if (r->profile) note_most(&st->ended, ended);
        if (r->costs) atomic_fetch_add_explicit(&st->spent, ended - began, memory_order_relaxed);
        finish_tasks(r, s, end - first);
        return true;
    }
    return false;
}

// The tick this thread works on, while systems run on threads: where its
// systems share their loops out.
static PURR_THREAD_LOCAL tick_run *current;

// Whether this thread can sleep in the work it's given (purr_job_sleep): it's
// one of a pool's that can, in a tick. Only the web asks.
#if defined(__wasm__) && defined(__wasm_atomics__)
static PURR_THREAD_LOCAL bool sleeps;
static void may_sleep(const bool can)
{
    sleeps = can;
}
#else
static void may_sleep(const bool can)
{
    (void)can;
}
#endif

static bool help_loop(tick_run *r)
{
    for (uint32_t i = 0; i < LOOP_SLOTS; i++) {
        loop_slot *slot = &r->loops[i];
        if (!atomic_load_explicit(&slot->job, memory_order_relaxed)) continue;
        atomic_fetch_add(&slot->users, 1u);
        loop_job *job = atomic_load(&slot->job);
        bool did = false;
        if (job) {
            const uint32_t task = atomic_fetch_add(&job->next, 1u);
            if (task < job->count) {
                purr_memory_sync(); // What its system made on its own thread
                job->work(job->context, task);
                atomic_fetch_add(&job->done, 1u);
                did = true;
            }
        }
        atomic_fetch_sub(&slot->users, 1u);
        if (did) return true;
    }
    return false;
}

static bool help_task(tick_run *r)
{
    if (!atomic_load_explicit(&r->tasks_ready, memory_order_relaxed)) return false;
    for (uint32_t i = 0; i < TASK_SLOTS; i++) {
        task_slot *slot = &r->tasks[i];
        unsigned ready = TASK_READY;
        if (atomic_load_explicit(&slot->state, memory_order_relaxed) != TASK_READY) continue;
        if (!atomic_compare_exchange_strong(&slot->state, &ready, TASK_RUNNING)) continue;
        // The threads for the tasks still there are this one's to ask for:
        // whoever started them only asked for the first (purr_job_start). One
        // taken before it was counted leaves the count under what's there,
        // for a moment: nothing to ask for then
        const uint32_t ready_before = atomic_fetch_sub(&r->tasks_ready, 1u);
        if (ready_before > 1u && ready_before <= TASK_SLOTS) ask(r, ready_before - 1u);
        purr_memory_sync(); // What the thread that started it made
        slot->work(slot->context);
        atomic_store(&slot->state, TASK_DONE);
        return true;
    }
    return false;
}

// Which of a pool's threads this one is while it runs a tick's work or a round of a loop's steps (purr_jobs.run's
// `thread`), and 0 otherwise: with the thread itself, who took a loop's task (purr_loop_sends_task). A pool that
// is one thread saying it has more, as tests make, is each of them in turn.
static PURR_THREAD_LOCAL uint32_t loop_thread;

static void work(void *context, const uint32_t thread)
{
    tick_run *r = context;
    const uint32_t thread_was = loop_thread;
    loop_thread = thread;
    current = r;
    if (r->tick->prepare) r->tick->prepare(r->world);
    // A thread with nothing to do spins a little, then lets the system run
    // something else on its core: with a thread on every core, one the
    // system pushes aside for a moment would otherwise hold the tick up for
    // a whole time slice, while the rest spin. Where the pool's threads can
    // sleep, it leaves the tick instead, and whatever makes more work than
    // the threads at it take asks it back (ask): the caller's thread stays, as
    // the tick is its to finish. What a running system shares out comes first,
    // its C's tasks and its loops: what waits for that system waits for them.
    const bool leaves = thread != 0u && r->jobs->more;
    may_sleep(leaves);
    uint32_t idle = 0;
    while (atomic_load(&r->finished) < r->tick->count) {
        if (help_task(r) || help_loop(r) || work_once(r)) {
            idle = 0;
        } else if (++idle < IDLE_LOOKS) {
            relax();
        } else if (leaves) {
            break;
        } else {
            purr_yield();
            idle = 0;
        }
    }
    may_sleep(false);
    current = NULL;
    loop_thread = thread_was;
    purr_scratch_trim(1000000000u); // A spare nothing took for a second, before the thread may sleep
}

// While a tick runs on one thread: the threads it could have had, so its C
// knows there's a pool. And whether the last tick's C started tasks, which
// puts the next one on threads. And the pool, tick and world, for a parallel
// loop that's worth threads all the same (round_loop). Grouped in one struct
// so serial ticks pay one TLS lookup instead of five.
typedef struct serial_state {
    uint32_t threads;
    bool tasks_wanted;
    const purr_jobs *jobs;
    const purr_tick_systems *tick;
    void *world;
} serial_state;

static PURR_THREAD_LOCAL serial_state serial;

typedef struct loop_round {
    loop_job *job;
    const purr_tick_systems *tick;
    void *world;
} loop_round;

static void take_loop(void *context, const uint32_t thread)
{
    const loop_round *round = context;
    loop_job *job = round->job;
    bool prepared = thread == 0u; // The caller's thread is the tick's, prepared already
    const uint32_t thread_was = loop_thread;
    loop_thread = thread;
    for (;;) {
        const uint32_t task = atomic_fetch_add(&job->next, 1u);
        if (task >= job->count) break;
        if (!prepared) { // As a thread of a tick on threads is, before its first task
            purr_memory_sync(); // What the loop's system made on its own thread
            if (round->tick->prepare) round->tick->prepare(round->world);
            prepared = true;
        }
        job->work(job->context, task);
        atomic_fetch_add(&job->done, 1u);
    }
    loop_thread = thread_was;
}

// Whether a loop of `count` tasks reckoned at `cost` is worth a round of the pool's threads, from a tick on one
// thread (round_loop), and whether one in a tick on threads is worth a slot among its loops (purr_parallel_for):
// what both of those go by, and purr_loop_shared, which answers before either is asked.
static bool round_worth(const purr_jobs *jobs, const uint32_t count, const uint64_t cost)
{
    return jobs && jobs->threads >= 2u && count >= 2u && cost >= ROUND_WORK;
}

static bool slot_worth(const uint32_t count, const uint64_t cost)
{
    return count > 1u && cost >= LOOP_WORK;
}

// A loop's steps on the pool's threads, in a round of their own, from a tick
// on one thread. The steps never depend on each other, so it's the same as
// running them here in order. False when there's no pool to have, or the
// loop's too little work for one.
static bool round_loop(const uint32_t count, void (*work_fn)(void *context, uint32_t task), void *context,
                       const uint64_t cost)
{
    serial_state *const st = &serial;
    const purr_jobs *jobs = st->jobs;
    if (!round_worth(jobs, count, cost)) return false;
    loop_job job = {work_fn, context, count, 0u, 0u};
    atomic_init(&job.next, 0u);
    atomic_init(&job.done, 0u);
    loop_round round = {&job, st->tick, st->world};
    st->jobs = NULL; // A loop inside its steps runs in order (the other threads have none)
    purr_memory_sync(); // What the system made, for the other threads
    jobs->run(jobs->self, take_loop, &round);
    st->jobs = jobs;
    purr_memory_sync(); // What the other threads made (see purr/page.h)
    return true;
}

// A frame's pool (purr_loops_enter): its loops' steps on the pool's threads,
// a round each, as round_loop's are for a tick on one thread.
static PURR_THREAD_LOCAL const purr_jobs *frame_jobs;

const purr_jobs *purr_loops_enter(const purr_jobs *jobs)
{
    const purr_jobs *previous = frame_jobs;
    frame_jobs = jobs && jobs->threads > 1u ? jobs : NULL;
    return previous;
}

void purr_loops_leave(const purr_jobs *previous) { frame_jobs = previous; }

// What a frame's loops took against what purrc reckoned them, as a tick's
// systems are measured (system_cost), for a pool that times its work
// (purr_jobs.timed): a loop is known by its steps' function. purrc reckons a
// few steps of costly code (a man posed, his arms solved) at next to nothing,
// and they stayed on the frame's thread however long they took. Only which
// threads run the steps depends on this, never a result. The frame thread's,
// the oldest replaced.
#define FRAME_COSTS 32u
typedef struct frame_cost {
    void (*work)(void *context, uint32_t task);
    system_cost cost;
} frame_cost;
static PURR_THREAD_LOCAL frame_cost frame_costs[FRAME_COSTS];
static PURR_THREAD_LOCAL uint32_t frame_cost_next;

static system_cost *frame_cost_of(void (*work)(void *context, uint32_t task))
{
    for (uint32_t i = 0; i < FRAME_COSTS; i++) {
        if (frame_costs[i].work == work) return &frame_costs[i].cost;
    }
    frame_cost *made = &frame_costs[frame_cost_next++ % FRAME_COSTS];
    *made = (frame_cost){work, {0, 0}};
    return &made->cost;
}

typedef struct frame_job {
    loop_job loop;
    atomic_uint_least64_t spent; // Nanoseconds in its steps, every thread's summed: 0 when it isn't timed
    bool timed;
} frame_job;

static void take_frame_loop(void *context, const uint32_t thread)
{
    frame_job *frame = context;
    loop_job *job = &frame->loop;
    bool synced = thread == 0u; // The caller's thread made what there is to see
    uint64_t began = 0u;
    bool took = false;
    for (;;) {
        const uint32_t task = atomic_fetch_add(&job->next, 1u);
        if (task >= job->count) break;
        if (!synced) {
            purr_memory_sync(); // What the frame made on its own thread
            synced = true;
        }
        if (!took && frame->timed) began = purr_time_now_ns();
        took = true;
        job->work(job->context, task);
        atomic_fetch_add(&job->done, 1u);
    }
    if (took && frame->timed) atomic_fetch_add(&frame->spent, purr_time_now_ns() - began);
}

// A loop outside a tick, on a thread a frame's pool was handed to: its steps
// on the pool's threads when they're worth a round, by purrc's reckoning or by
// what the loop took the last times; here in order otherwise. False for a
// thread with no frame's pool.
static bool frame_loop(const uint32_t count, void (*work_fn)(void *context, uint32_t task), void *context,
                       const uint64_t cost)
{
    const purr_jobs *jobs = frame_jobs;
    if (!jobs) return false;
    // (A loop that says it has no work to share stays here, whatever it took: purrc's par_stays)
    system_cost *measured = jobs->timed && cost ? frame_cost_of(work_fn) : NULL;
    if (count < 2u || work_of(measured, cost) < ROUND_WORK || !cost) {
        const uint64_t began = measured ? purr_time_now_ns() : 0u;
        for (uint32_t task = 0; task < count; task++) work_fn(context, task);
        if (measured && count) note_cost(measured, purr_time_now_ns() - began, cost);
        return true;
    }
    frame_job frame = {{work_fn, context, count, 0u, 0u}, 0u, measured != NULL};
    atomic_init(&frame.loop.next, 0u);
    atomic_init(&frame.loop.done, 0u);
    atomic_init(&frame.spent, 0u);
    frame_jobs = NULL; // A loop inside its steps runs in order (the other threads have none)
    purr_memory_sync();
    jobs->run(jobs->self, take_frame_loop, &frame);
    frame_jobs = jobs;
    purr_memory_sync(); // What the other threads made (see purr/page.h)
    if (measured) note_cost(measured, atomic_load(&frame.spent), cost);
    return true;
}

void purr_parallel_for(const uint32_t count, void (*work_fn)(void *context, uint32_t task), void *context,
                       const uint64_t cost)
{
    tick_run *r = current;
    if (!r && round_loop(count, work_fn, context, cost)) return;
    if (!r && frame_loop(count, work_fn, context, cost)) return;
    if (!r && purr_worker_parallel(count, work_fn, context, cost)) return;
    loop_job job = {work_fn, context, count, 0u, 0u};
    atomic_init(&job.next, 0u);
    atomic_init(&job.done, 0u);
    loop_slot *slot = NULL;
    for (uint32_t i = 0; r && slot_worth(count, cost) && i < LOOP_SLOTS && !slot; i++) {
        loop_job *none = NULL;
        if (atomic_compare_exchange_strong(&r->loops[i].job, &none, &job)) slot = &r->loops[i];
    }
    if (!slot) { // On this thread, in order
        for (uint32_t task = 0; task < count; task++) work_fn(context, task);
        return;
    }
    ask(r, count - 1u); // This thread takes its share
    for (;;) {
        const uint32_t task = atomic_fetch_add(&job.next, 1u);
        if (task >= count) break;
        work_fn(context, task);
        atomic_fetch_add(&job.done, 1u);
    }
    while (atomic_load(&job.done) < count) relax();
    atomic_store(&slot->job, NULL);
    while (atomic_load(&slot->users)) relax();
    purr_memory_sync(); // What the other threads made (see purr/page.h)
}

bool purr_loop_shared(const uint32_t count, const uint64_t cost)
{
    tick_run *r = current;
    if (!r) return round_worth(serial.jobs, count, cost); // A tick on one thread, or no tick: round_loop's test
    if (!slot_worth(count, cost)) return false;
    for (uint32_t i = 0; i < LOOP_SLOTS; i++) { // purr_parallel_for's, less the slot itself, which is only its to take
        if (!atomic_load_explicit(&r->loops[i].job, memory_order_relaxed)) return true;
    }
    return false;
}

// What a system's logs must hold for their run to be shared out (purr_gather_shared), in purrc's reckoning of the
// entries, and half of it what the other threads must be able to take off the thread that asks. The threads are
// awake, running the tick's tasks, so it's little: measured on entries reckoned at 52 (an Edit of two fields),
// sharing took longer at 25 and 50 of them (0.4 to 0.9 us on two threads, 0.7 to 1.1 on twenty-four), the same
// at 100, and less from 200 on (3.4 to 2.4, and 3.4 to 2.9), so the line is at about 150.
#define GATHER_WORK 8000u

bool purr_gather_shared(purr_gather_run *run, const uint32_t entry_cost)
{
    const tick_run *r = current;
    run->count = 0u;
    run->cost = 0u;
    if (!r || r->threads < 2u) return false;
    // Few entries: before anything is asked of each share
    uint64_t all = 0u;
    for (uint32_t task = 0; task < run->tasks; task++) {
        if (run->logs[task].unshared) return false;
        all += run->logs[task].shared;
    }
    const uint64_t cost = entry_cost ? entry_cost : 1u;
    if (all * cost < GATHER_WORK) return false;
    uint32_t counts[PURR_GATHER_LISTS] = {0};
    for (uint32_t task = 0; task < run->tasks; task++) {
        const purr_gather *log = &run->logs[task];
        if (!log->shared) continue;
        for (uint64_t left = log->has; left; left &= left - 1u) {
            const uint32_t share = (uint32_t)__builtin_ctzll(left);
            counts[share] += log->lists[share].count;
        }
        counts[PURR_GATHER_ORDERED] += log->lists[PURR_GATHER_ORDERED].count;
    }
    // The shares that have entries, the one with most first: the thread that asks takes that one, and each
    // thread that comes the biggest left
    uint64_t most = 0u;
    for (uint32_t share = 0; share < PURR_GATHER_LISTS; share++) {
        if (!counts[share]) continue;
        uint32_t at = run->count++;
        for (; at > 0u && counts[run->share[at - 1u]] < counts[share]; at--) run->share[at] = run->share[at - 1u];
        run->share[at] = (uint8_t)share;
        if (counts[share] > most) most = counts[share];
    }
    // One share's entries are one thread's, and the threads have no more than their number of them at once
    const uint64_t each = (all + r->threads - 1u) / r->threads;
    const uint64_t taken = all - (most > each ? most : each);
    if (run->count < 2u || taken * cost < GATHER_WORK / 2u) return false;
    run->cost = all * cost < LOOP_WORK ? LOOP_WORK : all * cost;
    return purr_loop_shared(run->count, run->cost);
}

// What a loop's tasks record, in the tasks' order whichever threads run them (purr/jobs.h). A task records into
// the queue of the first task of its run: the tasks one thread took one after another, which it recorded in
// their order already. The loop's own thread's run from task 0 has no queue: it records where it would have
// with no tasks at all, so a loop no other thread came to costs it nothing.
typedef struct task_sends {
    purr_queue queue;         // Its run's, when it's the first of one
    purr_queue *into;         // Where it records: its run's first task's queue, or NULL for the loop's own thread's
    _Atomic(const void *) by; // The thread that took it, and which of the pool's it was then (loop_thread): only
    uint32_t index;           // ...that thread reads `into` and `index` back, having found itself in `by`
    // What it spawned (purr_loop_keys_task): its run's keys, when it's the first of one; what `running` is on its
    // thread while it runs, which has purr_new_entity_key keep a key there; and what `running` was
    pending_entities keys;
    task_context spawning;
    task_context *was;
} task_sends;

struct purr_loop_sends {
    uint32_t count;
    atomic_uint broke; // The first task that ended the loop (purr_loop_broke), or UINT32_MAX
    const void *home;  // The thread that began the loop, as `by` and `index` are
    uint32_t home_index;
    task_sends task[];
};

purr_loop_sends *purr_loop_sends_begin(const uint32_t tasks)
{
    purr_loop_sends *sends = purr_alloc_zeroed(1u, sizeof *sends + (size_t)tasks * sizeof sends->task[0]);
    sends->count = tasks;
    atomic_init(&sends->broke, UINT32_MAX);
    sends->home = &loop_thread;
    sends->home_index = loop_thread;
    return sends;
}

purr_queue *purr_loop_sends_task(purr_loop_sends *sends, const uint32_t task)
{
    const void *const me = &loop_thread;
    const uint32_t index = loop_thread;
    task_sends *t = &sends->task[task];
    purr_queue *into = &t->queue;
    if (task > 0u && atomic_load_explicit(&t[-1].by, memory_order_relaxed) == me && t[-1].index == index) {
        into = t[-1].into; // The task before it was this thread's too, and is done: on after it
    } else if (task == 0u && me == sends->home && index == sends->home_index) {
        into = NULL;
    }
    t->into = into;
    t->index = index;
    atomic_store_explicit(&t->by, me, memory_order_relaxed);
    purr_queue *const was = purr_task_queue;
    if (into) purr_task_queue = into;
    return was;
}

void purr_loop_sends_end(purr_loop_sends *sends, purr_queue *into)
{
    purr_memory_sync(); // What the tasks recorded on other threads
    const uint32_t ran = purr_loop_ran(sends);
    for (uint32_t t = 0; t < sends->count; t++) {
        purr_queue *from = &sends->task[t].queue;
        if (!from->kept) continue; // Not a run's first task, or one that recorded nothing
        // (A run that starts past the task that ended the loop is all past it, and one that starts before it ends
        // with it at the latest: the thread that ran it skips what follows.)
        if (t < ran) purr_queue_append(into, from);
        purr_queue_free(from);
    }
    free(sends);
}

// The keys a loop's tasks spawned. A task keeps its run's as a system's task keeps its own for its join: `running`
// is a context of the task's while it runs, which says they settle later (purr_new_entity_key).
void purr_loop_keys_task(purr_loop_sends *sends, const uint32_t task)
{
    task_sends *t = &sends->task[task];
    // The task before it was this thread's too, and is done (purr_loop_sends_task wrote `by` and `index`): on after
    // it. Only then is what that task kept this thread's to read.
    const bool run = task > 0u && atomic_load_explicit(&t[-1].by, memory_order_relaxed) == (const void *)&loop_thread
        && t[-1].index == loop_thread && t[-1].spawning.pending;
    t->spawning = (task_context){NULL, run ? t[-1].spawning.pending : &t->keys, true, false, NULL};
    t->was = running;
    running = &t->spawning;
}

void purr_loop_keys_done(purr_loop_sends *sends, const uint32_t task)
{
    running = sends->task[task].was;
}

void purr_loop_keys_end(purr_loop_sends *sends, purr_entities *t)
{
    purr_memory_sync(); // The keys other threads kept
    const uint32_t ran = purr_loop_ran(sends);
    for (uint32_t task = 0; task < sends->count; task++) {
        pending_entities *keys = &sends->task[task].keys;
        for (uint32_t i = 0; task < ran && i < keys->count; i++) purr_new_entity_key(t, keys->keys[i]);
        free(keys->keys);
        memset(keys, 0, sizeof *keys);
    }
}

void purr_loop_broke(purr_loop_sends *sends, const uint32_t task)
{
    uint32_t seen = atomic_load(&sends->broke);
    while (task < seen && !atomic_compare_exchange_weak(&sends->broke, &seen, task)) {
    }
}

bool purr_loop_skips(const purr_loop_sends *sends, const uint32_t task)
{
    return atomic_load(&sends->broke) < task;
}

uint32_t purr_loop_ran(const purr_loop_sends *sends)
{
    const uint32_t broke = atomic_load(&sends->broke);
    return broke < sends->count ? broke + 1u : sends->count;
}

// A loop a `break` can end (purr/jobs.h, purr_loop_search). What holds of every one, whichever rows end it: it is
// never behind the foreach it was by more than one part in SEARCH_PART of what the foreach took to get as far.
// Calling threads in is what can put it behind, when the search ends before they have done anything, so a
// window calls threads only when what calling them costs is within what its windows have saved so far and that
// part of the rows gone through, as the foreach would have taken them.
#define SEARCH_PART 32u

// What calling threads in costs the loop's thread, however little they find to do, in work: one thread (3
// microseconds on the machine this was measured on, 3 to 4 read) and every thread (14; 12 to 15 read). Three
// times that on the web, as the other bars are, where waking a worker takes longer. So a search's lead, the rows
// it goes through in order before any thread is called, is SEARCH_PART times SEARCH_ONE: 100 microseconds of
// rows, by the clock where the pool has one. (These are the call alone. A window of one thread more that buys
// nothing reads 4.4 to 4.8 microseconds end to end, its block and the wait for its thread to stop included, so
// the worst search read is one part in 22 behind, not 32:
// And SEARCH_ALL is the call from a tick on one thread, a round of the pool's. From a
// tick that's on the threads a call of every thread is SEARCH_LOST, below: four times as much.)
#define SEARCH_ONE (ROUND_WORK / 16u)
#define SEARCH_ALL (ROUND_WORK / 4u + ROUND_WORK / 32u)

// The clock is first read once the loop's rows are reckoned at this much (a run's worth: purrc's ROW_TASK_WORK),
// so a search that ends in its first rows never reads one, and a reading is little beside the rows between two.
#define SEARCH_LOOK 65536u

enum { SEARCH_BEGINS, SEARCH_LOOKS, SEARCH_LEADS, SEARCH_WINDOWS, SEARCH_STAYS };

// What a search remembers from one run to the next (purr_loop_search.memory). A run is
// *long* when the rows it went through, at the rate its own first rows took in order by the clock, are worth
// SEARCH_LONG: 900 microseconds. After as many long runs in a row as it needs (two at first) a search is
// trusted: it reads the clock at its first row and after one run's worth of rows, and where the rows left can
// make it long at that rate it's lent one call of every thread, so its next ask gives a window of every run
// left, where it would have gone on in order to its lead's end. A run that isn't long ends the trust. So does a
// loan that isn't earned back (its window ended with less than nothing saved: the loop ended before the threads
// had made up their call, or none came); the second of those with no earned one between doubles the need, and
// each one after, to 128; a loan a long run earned back sets it to two again.
//
// What that can cost: a loan not earned back leaves its run behind the foreach by one call of every thread and
// no more (its first run was the foreach), and it comes after long runs of its own, two at least. That call
// reads 17 to 58 microseconds end to end where a long search's tick is, on the threads: the threads have left
// the tick by then, and those called back must come and go before the tick can end (SEARCH_LOST: four calls as
// SEARCH_ALL reckons one, which is the call alone and from a tick on one thread). SEARCH_LONG is sixteen of
// those, so the two long runs took 32 of them in order: one part in SEARCH_PART of the long runs before it,
// beside each run's own part. SEARCH_LOST is also what any window with every thread is reckoned to cost in a
// tick that's on the threads (purr_loop_next), a loan's or not: with SEARCH_ALL there, a search that ended as
// such a window began read 4 to 8% behind the foreach, and the call that bought nothing 42 microseconds.
//
// The word: how many long runs in a row (to 255), the need's doublings, whether the last loan was lost, and of
// the run last begun, whether it was seen to be long, whether a loan's window ended in it, and whether that
// was earned back. Each run folds the one before into the first three as it begins. Every field is taken out
// by its mask and held to its range, so any 64 bits are a word; and runs of one place that overlap (the same
// loop in two worlds of one process, on two threads) each read and write it whole, so it holds some run's
// account. It decides which rows go in order and which in a window, and so no result.
#define SEARCH_LOST (4u * SEARCH_ALL)
#define SEARCH_LONG ((uint64_t)(SEARCH_PART / 2u) * SEARCH_LOST)
#define SEARCH_NEEDS 6u // The need's doublings at most: 2 << 6 long runs in a row
#define MEMORY_STREAK UINT64_C(0xff)
#define MEMORY_NEED_AT 8u
#define MEMORY_NEED UINT64_C(7)
#define MEMORY_MISSED (UINT64_C(1) << 11u)
#define MEMORY_LONG (UINT64_C(1) << 12u)
#define MEMORY_LENT (UINT64_C(1) << 13u)
#define MEMORY_EARNED (UINT64_C(1) << 14u)
#define SEARCH_DRAWN (1u << 31u) // In purr_loop_search.told: the window under way is a loan's

static atomic_bool memory_poisoned;
static _Atomic uint64_t memory_poison;

void purr_loop_memory_poison(const bool on, const uint64_t word)
{
    atomic_store(&memory_poison, word);
    atomic_store(&memory_poisoned, on);
}

// A run begins: the run before folded into what's remembered, and whether the search is trusted now
static bool search_trusted(const purr_loop_search *search)
{
    if (atomic_load_explicit(&memory_poisoned, memory_order_relaxed))
        __atomic_store_n(search->memory, atomic_load_explicit(&memory_poison, memory_order_relaxed), __ATOMIC_RELAXED);
    const uint64_t was = __atomic_load_n(search->memory, __ATOMIC_RELAXED);
    if (!was) return false; // No run of it has been long yet
    uint64_t streak = was & MEMORY_STREAK, need = was >> MEMORY_NEED_AT & MEMORY_NEED;
    if (need > SEARCH_NEEDS) need = SEARCH_NEEDS;
    bool missed = (was & MEMORY_MISSED) != 0u, ran_long = (was & MEMORY_LONG) != 0u;
    if (was & MEMORY_LENT) {
        if (!(was & MEMORY_EARNED)) { // A loan lost: the trust it spent is gone, and the second running doubles the need
            if (missed && need < SEARCH_NEEDS) need++;
            missed = true;
            ran_long = false;
        } else if (ran_long) {
            missed = false;
            need = 0u;
        }
    }
    streak = ran_long ? (streak < MEMORY_STREAK ? streak + 1u : MEMORY_STREAK) : 0u;
    __atomic_store_n(search->memory, streak | need << MEMORY_NEED_AT | (missed ? MEMORY_MISSED : 0u), __ATOMIC_RELAXED);
    return streak >= UINT64_C(2) << need;
}

// The rows a run has gone through are worth `seen_ns` in order, as far as is known: long, or not yet
static void search_seen(purr_loop_search *search, const double seen_ns)
{
    if (!search->memory || (search->told & (uint32_t)MEMORY_LONG) || seen_ns < (double)SEARCH_LONG / (double)WORK_PER_NS) return;
    search->told |= (uint32_t)MEMORY_LONG;
    __atomic_fetch_or(search->memory, MEMORY_LONG, __ATOMIC_RELAXED);
}

// The row a search goes to in order from `at`: `rows` on, one at least, the loop's end at most
static uint32_t search_to(const uint32_t at, const uint32_t count, const double rows)
{
    if (rows >= (double)(count - at)) return count;
    return at + (rows >= 1.0 ? (uint32_t)rows : 1u);
}

uint32_t purr_loop_next(purr_loop_search *search, const uint32_t at, const uint32_t count, const uint32_t per,
                        const uint64_t step, uint32_t *to)
{
    *to = count;
    const tick_run *r = current;
    const purr_jobs *jobs = r ? r->jobs : serial.jobs; // The threads its windows would have (purr_loop_window)
    if (!jobs || jobs->threads < 2u || search->phase == SEARCH_STAYS || at >= count || !per) { // None: in order to its end
        search->phase = SEARCH_STAYS;
        return 0u;
    }
    // (Every thread in a tick that's on the threads: they have left it by now and are called back, SEARCH_LOST)
    const double one_ns = (double)SEARCH_ONE / (double)WORK_PER_NS;
    const double all_ns = (double)(r ? SEARCH_LOST : SEARCH_ALL) / (double)WORK_PER_NS;
    if (search->phase == SEARCH_BEGINS) {
        const double reckoned = (double)(step ? step : 1u);
        search->row_ns = reckoned / (double)WORK_PER_NS; // purrc's reckoning, until a clock says
        search->phase = jobs->timed ? SEARCH_LOOKS : SEARCH_WINDOWS;
        // (With no clock, the lead by the reckoning: the windows' test below finds it that far. And nothing
        // remembered: such a pool is the same every time.)
        if (!jobs->timed) search->memory = NULL;
        if (jobs->timed) {
            if (search->memory && search_trusted(search)) { // It has run long: its rate from its first run, and a loan
                search->lent_ns = all_ns;
                search->marked = at;
                search->mark_ns = purr_time_now_ns();
                search->phase = SEARCH_LEADS;
            }
            *to = search_to(at, count, (double)SEARCH_LOOK / reckoned);
            return 0u;
        }
    } else if (search->phase == SEARCH_LOOKS) { // The clock's first reading, and as many rows again for its second
        search->marked = at;
        search->mark_ns = purr_time_now_ns();
        search->phase = SEARCH_LEADS;
        *to = search_to(at, count, (double)at);
        return 0u;
    } else if (search->phase == SEARCH_LEADS) { // What a row takes: the rows since the first reading, by the clock
        const uint64_t took = purr_time_now_ns() - search->mark_ns;
        if (!took) { // Too few rows for the clock to tell: four times as many
            *to = search_to(at, count, 3.0 * (double)at);
            return 0u;
        }
        search->row_ns = (double)took / (at > search->marked ? (double)(at - search->marked) : 1.0);
        search->phase = SEARCH_WINDOWS;
    }
    // What it may spend on calling threads: what its windows have saved, and its part of the rows gone through
    // (those before the clock's first reading at the others' rate)
    const double gone_ns = search->row_ns * (double)at;
    search_seen(search, gone_ns);
    double may_ns = search->saved_ns + gone_ns / (double)SEARCH_PART;
    const uint32_t left = count - at;
    const uint64_t runs_left = ((uint64_t)left + per - 1u) / per;
    const double left_ns = search->row_ns * (double)left;
    if (runs_left < 2u || left_ns < 4.0 * one_ns) { // What a thread could take off the rows left is less than calling it
        search->phase = SEARCH_STAYS;
        return 0u;
    }
    // What a search that has run long is lent (above), where its rows can make this run long too; else nothing
    if (search->lent_ns > 0.0 && gone_ns + left_ns >= (double)SEARCH_LONG / (double)WORK_PER_NS) may_ns += search->lent_ns;
    else search->lent_ns = 0.0;
    if (may_ns < one_ns) {
        // On in order to where it may call one thread, at this rate; never to more than four times the rows gone
        // through, as the rows ahead may take longer than these did; and with a clock and no window yet, read
        // again there, for the rate over more rows
        double more = (one_ns - search->saved_ns) * (double)SEARCH_PART / search->row_ns - (double)at + 1.0;
        if (at && more > 3.0 * (double)at) more = 3.0 * (double)at;
        *to = search_to(at, count, more);
        if (jobs->timed && !search->others) search->phase = SEARCH_LEADS;
        return 0u;
    }
    // A window. With every thread, every run that's left; with one thread more, the runs of half as many rows as
    // it has gone through, so that what's gone through past the row that ends it is never more than a part of
    // what the foreach went through. (Every thread for rows that are little beside calling them is one thread.)
    uint64_t runs = runs_left;
    search->others = UINT32_MAX;
    if (may_ns < all_ns) {
        search->others = 1u;
        runs = ((uint64_t)at / 2u + per - 1u) / per;
        if (runs < 2u) runs = 2u;
        if (runs > runs_left) runs = runs_left;
    } else if (left_ns < 2.0 * all_ns) {
        search->others = 1u;
    }
    const uint64_t end = (uint64_t)at + runs * per;
    *to = end < count ? (uint32_t)end : count;
    search->window_ns = (double)(*to - at) * search->row_ns;
    search->gone_ns = gone_ns;
    // The window a search is given with a loan in hand is the loan's, which is spent. (It's the one after its
    // first run of rows, which without what's remembered would not have had its rate yet.)
    if (search->lent_ns > 0.0) search->told |= SEARCH_DRAWN;
    search->lent_ns = 0.0;
    return (uint32_t)runs;
}

// A window's tasks, as its threads take them: one that a task before it has ended the loop for is past the
// loop's end, and so is every task after it. It's not started, and none of those is handed out: they count as
// done for the loop's thread, which waits for as many as there were. (That it's not started is part of being
// right, too: it ends a thread's run of tasks at the one that ended the loop, purr_loop_sends_end.)
typedef struct search_window {
    loop_job job; // Whose work is search_task, of this
    purr_loop_sends *sends;
    void (*work)(void *context, uint32_t task);
    void *context;
} search_window;

static void search_task(void *context, const uint32_t task)
{
    search_window *window = context;
    if (purr_loop_skips(window->sends, task)) {
        const uint32_t next = atomic_exchange(&window->job.next, window->job.count);
        if (next < window->job.count) atomic_fetch_add(&window->job.done, window->job.count - next);
        return;
    }
    window->work(window->context, task);
}

bool purr_loop_window(purr_loop_search *search, purr_loop_sends *sends, const uint32_t runs,
                      void (*work_fn)(void *context, uint32_t task), void *context)
{
    search_window window = {{search_task, &window, runs, 0u, 0u}, sends, work_fn, context};
    atomic_init(&window.job.next, 0u);
    atomic_init(&window.job.done, 0u);
    tick_run *r = current;
    const purr_jobs *jobs = r ? r->jobs : serial.jobs;
    uint32_t others = jobs ? jobs->threads - 1u : 0u; // The threads beside this one it calls in
    if (others > search->others) others = search->others;
    if (runs && others > runs - 1u) others = runs - 1u;
    const bool timed = jobs && jobs->timed;
    const uint64_t began = timed ? purr_time_now_ns() : 0u;
    if (r) { // In a tick that's on the threads: in a slot among its loops, as purr_parallel_for's
        loop_slot *slot = NULL;
        for (uint32_t i = 0; others && i < LOOP_SLOTS && !slot; i++) {
            loop_job *none = NULL;
            if (atomic_compare_exchange_strong(&r->loops[i].job, &none, &window.job)) slot = &r->loops[i];
        }
        if (slot) ask(r, others);
        else others = 0u;
        for (;;) {
            const uint32_t task = atomic_fetch_add(&window.job.next, 1u);
            if (task >= runs) break;
            search_task(&window, task);
            atomic_fetch_add(&window.job.done, 1u);
        }
        if (slot) {
            while (atomic_load(&window.job.done) < runs) relax();
            atomic_store(&slot->job, NULL);
            while (atomic_load(&slot->users)) relax();
            purr_memory_sync(); // What the other threads made (see purr/page.h)
        }
    } else if (jobs && others) { // In a tick on one thread: a round of the pool's, as round_loop's
        serial_state *const st = &serial;
        loop_round round = {&window.job, st->tick, st->world};
        st->jobs = NULL; // A loop inside its steps runs in order (the other threads have none)
        purr_memory_sync(); // What the system made, for the other threads
        if (jobs->run_some && others < jobs->threads - 1u) jobs->run_some(jobs->self, others, take_loop, &round);
        else jobs->run(jobs->self, take_loop, &round);
        st->jobs = jobs;
        purr_memory_sync(); // What the other threads made
    } else { // No thread to call (purr_loop_next gives no window then)
        others = 0u;
        for (uint32_t task = 0; task < runs; task++) search_task(&window, task);
    }
    // What it took less than its rows would have in order: by the clock, or as its threads share them evenly.
    // By the clock, a window a run ended is counted to the run before that one (what's known of where it ended;
    // nothing reads what's saved once the loop has ended but what's remembered of it, which may read short).
    const bool ended = atomic_load(&sends->broke) != UINT32_MAX;
    if (timed) {
        const double rows_ns = ended && runs ? search->window_ns * (double)(purr_loop_ran(sends) - 1u) / (double)runs : search->window_ns;
        search->saved_ns += rows_ns - (double)(purr_time_now_ns() - began);
        search_seen(search, search->gone_ns + rows_ns);
        if (search->memory && (search->told & SEARCH_DRAWN)) // A loan's window: earned back, or lost
            __atomic_fetch_or(search->memory, MEMORY_LENT | (search->saved_ns >= 0.0 ? MEMORY_EARNED : 0u), __ATOMIC_RELAXED);
        search->told &= ~SEARCH_DRAWN;
    } else {
        search->saved_ns += search->window_ns * (double)others / ((double)others + 1.0);
    }
    return ended;
}

purr_job purr_job_start(void (*work_fn)(void *context), void *context)
{
    tick_run *r = current;
    if (r) {
        atomic_store_explicit(&r->tasks_used, 1u, memory_order_relaxed);
        for (uint32_t i = 0; i < TASK_SLOTS; i++) {
            task_slot *slot = &r->tasks[i];
            unsigned none = TASK_FREE;
            if (!atomic_compare_exchange_strong(&slot->state, &none, TASK_FILLING)) continue;
            slot->work = work_fn;
            slot->context = context;
            atomic_store(&slot->state, TASK_READY);
            // A thread for the first of them, which asks for the rest's as it
            // takes it: code that starts a run of tasks pays for one call
            if (atomic_fetch_add(&r->tasks_ready, 1u) == 0u) ask(r, 1u);
            return i + 1u;
        }
    } else if (serial.threads > 1u) {
        serial.tasks_wanted = true;
    }
    work_fn(context); // No thread to give it to, or no room to say so
    return 0;
}

void purr_job_wait(const purr_job job)
{
    tick_run *r = current;
    if (!job || !r) return;
    task_slot *slot = &r->tasks[job - 1u];
    unsigned ready = TASK_READY;
    if (atomic_compare_exchange_strong(&slot->state, &ready, TASK_RUNNING)) { // Nobody took it: here, then
        atomic_fetch_sub(&r->tasks_ready, 1u);
        slot->work(slot->context);
    } else {
        uint32_t idle = 0;
        while (atomic_load(&slot->state) != TASK_DONE) {
            if (++idle < 256u) {
                relax();
            } else {
                purr_yield();
                idle = 0;
            }
        }
    }
    atomic_store(&slot->state, TASK_FREE);
    purr_memory_sync(); // What the thread that ran it made (see purr/page.h)
}

uint32_t purr_job_threads(void)
{
    const tick_run *r = current;
    return r ? r->threads : serial.threads > 1u ? serial.threads : 1u;
}

#if defined(__wasm__) && defined(__wasm_atomics__)

// Threads in purr_job_sleep, or on their way in. A sleeper counts itself
// before the wait looks at the word, and whoever changed the word looks for
// sleepers after, so one of the two sees the other: a wake that finds no
// sleeper has nobody to wake.
static atomic_uint sleeping;

bool purr_job_sleep(const uint32_t *word, const uint32_t seen)
{
    if (!sleeps) return false; // The page's own thread can't wait
    atomic_fetch_add(&sleeping, 1u);
    __builtin_wasm_memory_atomic_wait32((int32_t *)(uintptr_t)word, (int32_t)seen, -1);
    atomic_fetch_sub(&sleeping, 1u);
    return true;
}

void purr_job_wake(const uint32_t *word)
{
    if (atomic_load(&sleeping)) __builtin_wasm_memory_atomic_notify((int32_t *)(uintptr_t)word, UINT32_MAX);
}

#else

bool purr_job_sleep(const uint32_t *word, const uint32_t seen)
{
    (void)word;
    (void)seen;
    return false; // A pause and a yield are there for the wait
}

void purr_job_wake(const uint32_t *word)
{
    (void)word;
}

#endif

// The ticks this thread handed over to run beside its frame, by where they say they're done and where they're asked to
// be, NULL for a single one (purr/jobs.h)
static PURR_THREAD_LOCAL const purr_jobs *beside_jobs;
static PURR_THREAD_LOCAL const uint32_t *beside_done;
static PURR_THREAD_LOCAL uint32_t *beside_stop;

void purr_tick_beside(const purr_jobs *jobs, const uint32_t *done, uint32_t *stop)
{
    beside_jobs = jobs;
    beside_done = done;
    beside_stop = stop;
}

void purr_tick_ended(const purr_jobs *jobs, const uint32_t *done)
{
    const bool last = beside_done == done;
    // With others handed over since this one returned, the pool's thread is on theirs
    if (last || !__atomic_load_n(done, __ATOMIC_ACQUIRE)) jobs->led(jobs->self);
    if (!last) return;
    beside_jobs = NULL;
    beside_done = NULL;
    beside_stop = NULL;
}

void purr_ticks_settle(void)
{
    if (!beside_done || __atomic_load_n(beside_done, __ATOMIC_ACQUIRE)) return;
    if (beside_stop) __atomic_store_n(beside_stop, 1u, __ATOMIC_RELEASE);
    beside_jobs->led(beside_jobs->self);
}

// Each task's queue, kept from tick to tick by the thread that runs ticks, so
// their pages are made once rather than every tick.
static PURR_THREAD_LOCAL purr_queue *kept_queues;
static PURR_THREAD_LOCAL uint32_t kept_count;

// ...and each task's log, its bytes kept the same way
static PURR_THREAD_LOCAL purr_gather *kept_gathers;
static PURR_THREAD_LOCAL uint32_t kept_gather_count;

static purr_gather *task_gathers(const uint32_t tasks)
{
    if (tasks > kept_gather_count) {
        kept_gathers = purr_realloc(kept_gathers, kept_gather_count * sizeof *kept_gathers, tasks * sizeof *kept_gathers);
        memset(&kept_gathers[kept_gather_count], 0, (tasks - kept_gather_count) * sizeof *kept_gathers);
        kept_gather_count = tasks;
    }
    for (uint32_t i = 0; i < tasks; i++) gather_reset(&kept_gathers[i]);
    return kept_gathers;
}

static purr_queue *task_queues(const uint32_t tasks)
{
    if (tasks > kept_count) {
        kept_queues = purr_realloc(kept_queues, kept_count * sizeof *kept_queues, tasks * sizeof *kept_queues);
        memset(&kept_queues[kept_count], 0, (tasks - kept_count) * sizeof *kept_queues);
        kept_count = tasks;
    }
    return kept_queues;
}

// ...and the one a system's rows record in when they run in the tables' order. Systems don't nest: one a thread
static PURR_THREAD_LOCAL purr_row_order kept_order;
// The keys its rows spawned, kept as a task of several keeps its own for the join (purr_new_entity_key), how many of
// them are a noted row's, and the thread's `running` before
static PURR_THREAD_LOCAL pending_entities order_keys;
static PURR_THREAD_LOCAL uint32_t order_keys_seen;
static PURR_THREAD_LOCAL task_context order_context;
static PURR_THREAD_LOCAL task_context *order_running;

purr_row_order *purr_row_order_begin(void)
{
    purr_row_order *o = &kept_order;
    purr_queue_clear(&o->queue);
    o->seen = 0u;
    o->end = (purr_queue_place){0u, 0u};
    o->in_order = true;
    o->count = 0u;
    o->was = purr_task_queue;
    purr_task_queue = &o->queue;
    order_keys.count = order_keys_seen = 0u;
    order_context = running ? *running : (task_context){0};
    order_context.pending = &order_keys;
    order_context.settles = true;
    order_running = running;
    running = &order_context;
    return o;
}

void purr_row_order_note(purr_row_order *o, const purr_entity row)
{
    if (o->count == o->room) {
        if (o->room > UINT32_MAX / 2u) purr_out_of_memory();
        const uint32_t room = o->room ? 2u * o->room : 64u;
        if ((uint64_t)room * 2u * sizeof *o->rows > SIZE_MAX) purr_out_of_memory();
        o->rows = purr_realloc(o->rows, 2u * (size_t)o->room * sizeof *o->rows, 2u * (size_t)room * sizeof *o->rows);
        o->room = room;
    }
    if (o->count && purr_entity_compare(o->rows[o->count - 1u].row, row) > 0) o->in_order = false;
    o->rows[o->count++] = (purr_row_queued){row, o->end, o->queue.count - o->seen, order_keys_seen, order_keys.count - order_keys_seen};
    order_keys_seen = order_keys.count;
    o->seen = o->queue.count;
    o->end = purr_queue_end(&o->queue);
}

// Merged from runs of 8 put in order one at a time: a few dozen most ticks. `spare` has room for as many. Returns
// which of the two they ended in.
static purr_row_queued *rows_queued_sort(purr_row_queued *rows, purr_row_queued *spare, const uint32_t count)
{
    for (uint32_t from = 0; from < count; from += 8u) {
        const uint32_t to = count - from < 8u ? count : from + 8u;
        for (uint32_t i = from + 1u; i < to; i++) {
            const purr_row_queued one = rows[i];
            uint32_t k = i;
            for (; k > from && purr_entity_compare(rows[k - 1u].row, one.row) > 0; k--) rows[k] = rows[k - 1u];
            rows[k] = one;
        }
    }
    for (uint32_t each = 8u; each < count; each = each > UINT32_MAX / 2u ? UINT32_MAX : 2u * each) {
        uint32_t from = 0;
        while (from < count) {
            const uint32_t middle = count - from < each ? count : from + each;
            const uint32_t to = count - middle < each ? count : middle + each;
            uint32_t a = from, b = middle;
            for (uint32_t i = from; i < to; i++) {
                const bool first = a < middle && (b == to || purr_entity_compare(rows[a].row, rows[b].row) <= 0);
                spare[i] = first ? rows[a++] : rows[b++];
            }
            from = to;
        }
        purr_row_queued *const was = rows;
        rows = spare;
        spare = was;
    }
    return rows;
}

void purr_row_order_end(purr_row_order *o, purr_queue *world, purr_entities *t)
{
    purr_task_queue = o->was;
    running = order_running;
    purr_queue *into = purr_recording(world);
    const bool direct = !running || !running->settles
        || (running->direct_end && (!running->pending || running->pending->count == 0u));
    if (o->in_order) {
        purr_queue_append(into, &o->queue);
        if (direct) purr_entity_create_keys(t, order_keys.keys, order_keys.count);
        else {
            for (uint32_t i = 0; i < order_keys.count; i++) purr_new_entity_key(t, order_keys.keys[i]);
        }
        return;
    }
    const purr_row_queued *const rows = rows_queued_sort(o->rows, o->rows + o->room, o->count);
    purr_entity batch[64];
    uint32_t batch_count = 0u;
    for (uint32_t i = 0; i < o->count; i++) {
        purr_queue_place at = rows[i].from;
        for (uint32_t k = 0; k < rows[i].count; k++) {
            const void *item = purr_queue_next(&o->queue, &at);
            uint32_t size;
            memcpy(&size, item, sizeof size);
            memcpy(purr_queue_push(into, size), item, size);
        }
        if (direct) {
            for (uint32_t k = 0; k < rows[i].keys; k++) {
                batch[batch_count++] = order_keys.keys[rows[i].keys_from + k];
                if (batch_count == 64u) {
                    purr_entity_create_keys(t, batch, batch_count);
                    batch_count = 0u;
                }
            }
        } else {
            for (uint32_t k = 0; k < rows[i].keys; k++) purr_new_entity_key(t, order_keys.keys[rows[i].keys_from + k]);
        }
    }
    if (batch_count) purr_entity_create_keys(t, batch, batch_count);
}

static void run_on_threads(void *world, const purr_tick_systems *tick, const purr_jobs *jobs, const uint32_t threads,
                           system_cost *costs)
{
    const uint32_t count = tick->count;
    // The systems' states, from the first cache line that starts in their memory
    void *state_memory = zeroed((size_t)count + 1u, sizeof(system_state));
    const uintptr_t line = _Alignof(system_state);
    system_state *states = (system_state *)(((uintptr_t)state_memory + line - 1u) & ~(line - 1u));
    tick_run r = {.world = world, .tick = tick, .state = states,
                  .first_dependent = zeroed(count + 1u, sizeof(uint32_t)), .profile = jobs->profile,
                  .threads = jobs->threads, .jobs = jobs, .costs = costs};
    for (uint32_t i = 0; i < LOOP_SLOTS; i++) {
        atomic_init(&r.loops[i].job, NULL);
        atomic_init(&r.loops[i].users, 0u);
    }
    for (uint32_t i = 0; i < TASK_SLOTS; i++) atomic_init(&r.tasks[i].state, TASK_FREE);
    atomic_init(&r.tasks_ready, 0u);
    atomic_init(&r.tasks_used, 0u);
    uint32_t tasks = 0;
    uint32_t edges = 0;
    uint32_t last_spawner = NONE;
    for (uint32_t s = 0; s < count; s++) {
        const purr_system_tasks *system = &tick->systems[s];
        system_state *st = &r.state[s];
        uint64_t work;
        const uint32_t chunks = system->count(world, &work);
        st->work = work;
        work = work_of(costs ? &costs[s] : NULL, work);
        st->pieces = system->splits && system->splits != PURR_SPLITS_WHOLE ? pieces_for(chunks, work, threads) : 1u;
        st->tasks = chunks * st->pieces;
        // A few at a time where each is next to nothing, but no fewer takings
        // than threads. Whole chunks by purrc's reckoning alone: their time on
        // threads is as much waiting for memory as work, and a million cheap
        // rows went 5% slower taken a chunk at a time for it
        const uint64_t each = (st->pieces > 1u ? work : st->work) / st->tasks;
        const uint64_t worth = each ? (BATCH_WORK + each - 1u) / each : st->tasks;
        const uint32_t most = st->tasks / threads;
        st->batch = worth < most ? (uint32_t)worth : most ? most : 1u;
        st->batches = (st->tasks + st->batch - 1u) / st->batch;
        st->first = tasks;
        st->next_settle = NONE;
        tasks += st->tasks;
        atomic_init(&st->next, 0u);
        atomic_init(&st->done, 0u);
        atomic_init(&st->waiting, system->wait_count);
        atomic_init(&st->settle_claimed, 0u);
        atomic_init(&st->owned, 0u);
        atomic_init(&st->spent, 0u);
        atomic_init(&st->began, 0u);
        atomic_init(&st->ended, 0u);
        // Spawns hand out IDs in the tick's order: a system that settles its
        // spawns does so once its tasks are done and the one before it is
        // (one that hands them out as it runs waits for it in the schedule)
        atomic_init(&st->settle_waiting, 1u + (last_spawner != NONE ? 1u : 0u));
        if (system->spawns) {
            if (last_spawner != NONE && system->settles) r.state[last_spawner].next_settle = s;
            last_spawner = s;
        }
        edges += system->wait_count;
        for (uint32_t i = 0; i < system->wait_count; i++) r.first_dependent[system->waits[i] + 1u]++;
    }
    for (uint32_t s = 0; s < count; s++) r.first_dependent[s + 1u] += r.first_dependent[s];
    r.dependents = zeroed(edges, sizeof(uint32_t));
    uint32_t *filled = zeroed(count, sizeof(uint32_t));
    for (uint32_t s = 0; s < count; s++) {
        for (uint32_t i = 0; i < tick->systems[s].wait_count; i++) {
            const uint32_t on = tick->systems[s].waits[i];
            r.dependents[r.first_dependent[on] + filled[on]++] = s;
        }
    }
    free(filled);
    r.queues = task_queues(tasks);
    r.gathers = task_gathers(tasks);
    r.spawned = zeroed(tasks, sizeof *r.spawned);
    atomic_init(&r.finished, 0u);
    atomic_init(&r.front, 0u);

    if (threads < jobs->threads) jobs->run_some(jobs->self, threads - 1u, work, &r);
    else jobs->run(jobs->self, work, &r);
    purr_memory_sync(); // What the other threads made (see purr/page.h)
    serial.tasks_wanted = atomic_load(&r.tasks_used) != 0u;
    for (uint32_t s = 0; costs && s < count; s++) note_cost(&costs[s], atomic_load(&r.state[s].spent), r.state[s].work);
    if (r.profile) {
        purr_profile_count(&r.profile->systems, count);
        for (uint32_t s = 0; s < count; s++) {
            purr_profile_add(&r.profile->systems, s, tick->systems[s].name, atomic_load(&r.state[s].began),
                             atomic_load(&r.state[s].ended));
        }
    }

    // What they recorded, in the order one thread would have
    for (uint32_t t = 0; t < tasks; t++) {
        purr_queue_append(tick->queue, &r.queues[t]); // Its pages go to the world's, for the empty ones the world kept
    }
    free(r.spawned);
    free(r.dependents);
    free(r.first_dependent);
    free(state_memory);
}

// ---------------------------------------------------------------------------

void purr_run_systems(void *world, const purr_tick_systems *tick, const purr_jobs *jobs)
{
    // C that started tasks in the last tick has work purrc can't see: on
    // threads again, until a tick starts none
    cost_table *table = costs_of(tick, jobs);
    system_cost *costs = table ? table->costs : NULL;
    serial_state *const st = &serial;
    uint64_t work_in_all = st->tasks_wanted ? PARALLEL_WORK : 0;
    for (uint32_t s = 0; s < tick->count && jobs && jobs->threads > 1 && work_in_all < PARALLEL_WORK; s++) {
        uint64_t work = 0;
        tick->systems[s].count(world, &work);
        work_in_all += work_of(costs ? &costs[s] : NULL, work);
    }
    tick_ways *ways = NULL; // Those this tick is timed for
    uint32_t way = 0u;
    uint64_t reckoned = 0u, way_began = 0u;
    if (jobs && jobs->threads > 1 && work_in_all >= PARALLEL_WORK) {
        if (table && !st->tasks_wanted) { // C's tasks are asked for as it runs: they have all the threads
            for (uint32_t s = 0; s < tick->count; s++) {
                uint64_t work = 0;
                tick->systems[s].count(world, &work);
                reckoned += work;
            }
            ways = &table->ways;
            way = way_next(ways, jobs, reckoned);
            way_began = purr_time_now_ns();
        }
        const uint32_t threads = way_threads(way, jobs->threads);
        if (threads > 1u) {
            run_on_threads(world, tick, jobs, threads, costs);
            if (ways) way_seen(ways, purr_time_now_ns() - way_began, reckoned);
            purr_entities_settle(tick->entities);
            return;
        }
    }
    if (jobs && jobs->threads > 1) st->tasks_wanted = false; // A tick with no threads to have says nothing of the next
    st->threads = jobs ? jobs->threads : 1u;
    st->jobs = jobs && jobs->threads > 1u ? jobs : NULL;
    st->tick = tick;
    st->world = world;

    // One thread, in order, recording straight into the world's queue, with
    // the same tasks and keyed registration joins as on threads
    if (tick->prepare) tick->prepare(world);
    purr_profile *profile = jobs ? jobs->profile : NULL;
    if (profile) purr_profile_count(&profile->systems, tick->count);
    uint64_t ended = costs && !profile ? purr_time_now_ns() : 0u; // A system starts where the one before it ended
    for (uint32_t s = 0; s < tick->count; s++) {
        const purr_system_tasks *system = &tick->systems[s];
        uint64_t work;
        const uint32_t tasks = system->count(world, &work);
        pending_entities stack_spawned[8];
        pending_entities *spawned = NULL;
        if (system->settles) {
            if (tasks <= 8u) {
                memset(stack_spawned, 0, (size_t)tasks * sizeof *stack_spawned);
                spawned = stack_spawned;
            } else {
                spawned = zeroed(tasks, sizeof *spawned);
            }
        }
        const uint64_t began = profile ? purr_time_now_ns() : ended;
        for (uint32_t task = 0; task < tasks; task++) {
            task_context context = {NULL, spawned ? &spawned[task] : NULL, system->settles, tasks == 1u, NULL};
            run_task(world, system, &context, task, 1u);
        }
        if (spawned) settle_system(tick, tasks, spawned);
        if (profile || costs) ended = purr_time_now_ns();
        if (profile) purr_profile_add(&profile->systems, s, system->name, began, ended);
        if (costs) note_cost(&costs[s], ended - began, work);
        if (spawned && spawned != stack_spawned) free(spawned);
    }
    st->threads = 0;
    st->jobs = NULL;
    st->tick = NULL;
    st->world = NULL;
    if (ways) way_seen(ways, purr_time_now_ns() - way_began, reckoned);
    purr_entities_settle(tick->entities);
}
