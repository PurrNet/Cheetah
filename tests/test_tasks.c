#include <stdlib.h>
#include <string.h>

#include "purr/tasks.h"
#include "purr_test.h"

// A world's waiting tasks, found without looking at each (purr/tasks.h). What a pass is handed has to be what a
// pass that goes through every row of every table finds, in the same order, whatever happened to the world since:
// the tests here run a world both ways and hold the two against each other, then pin each rule by itself.

// A task's row: purr_task, then a frame that says what the task does each time it goes on
typedef struct task_row {
    purr_task task;
    uint32_t steps;     // How many times it went on
    int32_t does;       // Above 0: waits that many ticks, again and again. Otherwise one of the ones below
    uint32_t cancelled; // Its handle was cancelled (a game keeps that in its handles' store)
    uint32_t purr_pad;
} task_row;

enum {
    EACH = 0,    // Goes on every tick
    ONCE = -1,   // Waits a tick and ends
    ASKS = -2,   // Looks every tick whether it can go on (a wait that is not a time), and ends the fourth time
    STORED = -3, // Waits for an answer
    STARTS = -4, // Starts another each time it goes on
    KILLS = -5,  // Destroys an entity each time
    MIXED = -6,  // Waits of different lengths
    STOPS = -7,  // Cancels another's handle
    ENDS = -8,   // Ends another outright
};

enum { KINDS = 4 };
static const uint32_t row_sizes[] = {sizeof(task_row)};
static const purr_columns row_columns = {1, 4, row_sizes}; // 16 rows a page, so a few tasks are many pages

typedef struct world {
    purr_entities entities;
    purr_table tables[KINDS];
    purr_waits waits;
    uint32_t order;
    int32_t tick;
} world;

static bool row_cancelled(const void *world_v, const uint32_t kind, const uint32_t row)
{
    const world *w = world_v;
    return ((const task_row *)purr_table_get(&w->tables[kind], &row_columns, row, 0))->cancelled != 0;
}

static const purr_task_kind kinds[KINDS] = {
    {offsetof(world, tables[0]), &row_columns},
    {0, NULL}, // None of this kind waits in the world, as a program's local-only functions
    {offsetof(world, tables[2]), &row_columns},
    {offsetof(world, tables[3]), &row_columns},
};
static const purr_task_tables tables = {kinds, KINDS, offsetof(world, waits), offsetof(world, entities), row_cancelled};
static const uint32_t real_kinds[3] = {0, 2, 3};

// A world run one way: `indexed` with what is kept beside its tables, otherwise by going through every row
typedef struct sim {
    world w;
    bool indexed;
    purr_entity *made; // Every entity made, alive or not
    uint32_t made_count, made_room;
    uint32_t *went; // The order of each task that went on, as they went
    uint32_t went_count, went_room;
    uint32_t handed; // How many tasks the indexed passes were handed to look at
} sim;

static uint32_t mix(uint32_t a, const uint32_t b)
{
    a ^= b * 0x9E3779B9u;
    a ^= a >> 15;
    a *= 0x85EBCA6Bu;
    a ^= a >> 13;
    a *= 0xC2B2AE35u;
    return a ^ (a >> 16);
}

static task_row *row_at(world *w, const uint32_t kind, const uint32_t row)
{
    return purr_table_cell(&w->tables[kind], &row_columns, row, 0);
}

static uint32_t rows_of(const world *w)
{
    return w->tables[0].count + w->tables[2].count + w->tables[3].count;
}

static void sim_free(sim *s)
{
    purr_waits_free(&s->w.waits);
    for (uint32_t k = 0; k < 3; k++) purr_table_free(&s->w.tables[real_kinds[k]], &row_columns);
    purr_entities_free(&s->w.entities);
    free(s->made);
    free(s->went);
    memset(s, 0, sizeof *s);
}

static purr_entity sim_make(sim *s)
{
    if (s->made_count == s->made_room) {
        s->made_room = s->made_room ? s->made_room * 2u : 64u;
        s->made = realloc(s->made, s->made_room * sizeof *s->made);
    }
    return s->made[s->made_count++] = purr_entity_create(&s->w.entities);
}

static void went(sim *s, const uint32_t order)
{
    if (s->went_count == s->went_room) {
        s->went_room = s->went_room ? s->went_room * 2u : 256u;
        s->went = realloc(s->went, s->went_room * sizeof *s->went);
    }
    s->went[s->went_count++] = order;
}

// When a task that has gone on `steps` times looks again
static int32_t wake_after(const int32_t does, const uint32_t order, const uint32_t steps, const int32_t now)
{
    const uint32_t h = mix(order, steps);
    if (does > 0) return now + does;
    switch (does) {
    case EACH: return now + 1;
    case ONCE: return steps ? PURR_TASK_DONE : now + 1;
    case ASKS: return steps >= 4 ? PURR_TASK_DONE : now;
    case STORED: return steps >= 3 ? PURR_TASK_DONE : INT32_MAX;
    case MIXED: return now + 1 + (int32_t)(h % 7u);
    default: return now + 1 + (int32_t)(h % 3u);
    }
}

// Starts a task: it runs until it first waits, then waits in its kind's table
static void sim_start(sim *s, const uint32_t kind, const purr_entity owner, const int32_t does)
{
    world *w = &s->w;
    const uint32_t order = w->order++;
    const int32_t wake = wake_after(does, order, 0, w->tick);
    if (wake < 0) return;
    const uint32_t row = purr_table_add(&w->tables[kind], &row_columns);
    *row_at(w, kind, row) = (task_row){{order, wake, owner, {0}, 0, 0}, 0, does, 0, 0};
    if (s->indexed) purr_waits_started(w, &tables, kind, row, order, wake, owner, false);
}

static void sim_cancel(sim *s, const uint32_t kind, const uint32_t row)
{
    task_row *t = row_at(&s->w, kind, row);
    if (t->task.wake < 0 || t->cancelled) return;
    t->cancelled = 1;
    if (s->indexed) purr_waits_stop(&s->w, &tables, kind, row);
}

static void sim_end(sim *s, const uint32_t kind, const uint32_t row)
{
    task_row *t = row_at(&s->w, kind, row);
    if (t->task.wake < 0) return;
    t->task.wake = PURR_TASK_DONE;
    if (s->indexed) purr_waits_ended_early(&s->w, &tables, kind, row);
}

// An answer comes for a task that waits for one
static void sim_answer(sim *s, const uint32_t kind, const uint32_t row, const int32_t wake)
{
    task_row *t = row_at(&s->w, kind, row);
    if (t->task.wake != INT32_MAX) return;
    t->task.wake = wake;
    if (s->indexed) purr_waits_woke(&s->w, &tables, kind, row);
}

// A task goes on: `r` is a copy of its row, as the table's rows may move under it
static int32_t step(sim *s, task_row *r, const uint32_t kind, const uint32_t row)
{
    world *w = &s->w;
    r->steps++;
    went(s, r->task.order);
    const uint32_t h = mix(r->task.order, r->steps);
    const uint32_t other = real_kinds[(h >> 4) % 3u];
    const uint32_t count = w->tables[other].count;
    switch (r->does) {
    case STARTS:
        if (rows_of(w) < 1500u) {
            static const int32_t children[] = {ONCE, 1, 2, 5, MIXED, ASKS, ONCE, 3};
            sim_start(s, real_kinds[h % 3u], r->task.owner, children[(h >> 8) % 8u]);
        }
        break;
    case KILLS:
        if (s->made_count) purr_entity_destroy(&w->entities, s->made[(h >> 8) % s->made_count]);
        break;
    case STOPS:
        if (count) sim_cancel(s, other, (h >> 8) % count);
        break;
    case ENDS: // (Never itself: the task that is going on is not in its row. Generated code keeps it apart too)
        if (count && !(other == kind && (h >> 8) % count == row)) sim_end(s, other, (h >> 8) % count);
        break;
    default: break;
    }
    return wake_after(r->does, r->task.order, r->steps, w->tick);
}

static void go_on(sim *s, const uint32_t kind, const uint32_t row, const uint32_t at)
{
    world *w = &s->w;
    task_row r = *row_at(w, kind, row);
    if (r.task.wake < 0 || r.task.wake > w->tick) return; // Ended since the pass began, or not due
    int32_t wake = r.cancelled ? PURR_TASK_DONE : step(s, &r, kind, row);
    task_row *back = row_at(w, kind, row);
    if (back->cancelled) wake = PURR_TASK_DONE; // Cancelled as it went on
    back->steps = r.steps;
    back->task.wake = wake;
    if (s->indexed) purr_waits_went(w, &tables, at, kind, row, r.task.order, wake);
}

typedef struct due {
    uint32_t kind, row, order;
} due;

static int by_order(const void *a, const void *b)
{
    const uint32_t x = ((const due *)a)->order, y = ((const due *)b)->order;
    return x < y ? -1 : x > y ? 1 : 0;
}

// The pass as it was: every row of every table looked at
static void pass_scan(sim *s)
{
    world *w = &s->w;
    for (uint32_t k = 0; k < 3; k++) {
        const uint32_t kind = real_kinds[k];
        for (uint32_t row = 0; row < w->tables[kind].count; row++) {
            task_row *t = row_at(w, kind, row);
            if (t->task.wake < 0) continue;
            if ((!purr_entity_is_null(t->task.owner) && !purr_entity_alive(&w->entities, t->task.owner)) || t->cancelled) t->task.wake = PURR_TASK_DONE;
        }
    }
    const uint32_t most = rows_of(w);
    due *list = malloc((most ? most : 1u) * sizeof *list);
    uint32_t n = 0;
    for (uint32_t k = 0; k < 3; k++) {
        const uint32_t kind = real_kinds[k];
        for (uint32_t row = 0; row < w->tables[kind].count; row++) {
            const task_row *t = row_at(w, kind, row);
            if (t->task.wake >= 0 && t->task.wake <= w->tick) list[n++] = (due){kind, row, t->task.order};
        }
    }
    qsort(list, n, sizeof *list, by_order);
    for (uint32_t i = 0; i < n; i++) go_on(s, list[i].kind, list[i].row, 0);
    free(list);
    for (uint32_t k = 0; k < 3; k++) {
        const uint32_t kind = real_kinds[k];
        for (uint32_t row = w->tables[kind].count; row-- > 0;) {
            if (row_at(w, kind, row)->task.wake < 0) purr_table_remove_row(&w->tables[kind], &row_columns, row);
        }
    }
}

// The pass as generated code runs it now
static void pass_indexed(sim *s)
{
    world *w = &s->w;
    const purr_task_at *ending;
    const purr_wait_due *going;
    uint32_t ending_count, count;
    if (!purr_waits_pass(w, &tables, w->tick, &ending, &ending_count, &going, &count)) return;
    s->handed += count;
    for (uint32_t i = 0; i < ending_count; i++) {
        row_at(w, ending[i].kind, ending[i].row)->task.wake = PURR_TASK_DONE;
        purr_waits_went_far(w, &tables, PURR_WAIT_NONE, ending[i].kind, ending[i].row, 0u, PURR_TASK_DONE);
    }
    for (uint32_t i = 0; i < count; i++) go_on(s, going[i].kind, going[i].row, i);
    const purr_task_at *leaving;
    const uint32_t left = purr_waits_leaving(w, &tables, &leaving);
    for (uint32_t i = 0; i < left; i++) purr_waits_remove(w, &tables, leaving[i].kind, leaving[i].row);
}

static void sim_pass(sim *s)
{
    if (s->indexed) pass_indexed(s);
    else pass_scan(s);
}

static void world_copy(world *to, const world *from)
{
    purr_entities_copy(&to->entities, &from->entities);
    for (uint32_t k = 0; k < 3; k++) purr_table_copy(&to->tables[real_kinds[k]], &from->tables[real_kinds[k]], &row_columns);
    purr_waits_copy(&to->waits, &from->waits);
    to->order = from->order;
    to->tick = from->tick;
}

static uint64_t world_print(const world *w)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (uint32_t k = 0; k < 3; k++) {
        const purr_table *t = &w->tables[real_kinds[k]];
        for (uint32_t row = 0; row < t->count; row++) {
            const uint8_t *bytes = purr_table_get(t, &row_columns, row, 0);
            for (uint32_t i = 0; i < sizeof(task_row); i++) h = (h ^ bytes[i]) * UINT64_C(1099511628211);
        }
        h = (h ^ t->count) * UINT64_C(1099511628211);
    }
    return h;
}

// Whether the two worlds' tables are the same, row for row and byte for byte, and the same tasks went on in the
// same order
static bool same(const sim *a, const sim *b)
{
    if (a->went_count != b->went_count
        || (a->went_count && memcmp(a->went, b->went, a->went_count * sizeof *a->went) != 0)) // none: no list to read
        return false;
    if (a->w.order != b->w.order) return false;
    for (uint32_t k = 0; k < 3; k++) {
        const purr_table *x = &a->w.tables[real_kinds[k]], *y = &b->w.tables[real_kinds[k]];
        if (x->count != y->count) return false;
        for (uint32_t row = 0; row < x->count; row++) {
            if (memcmp(purr_table_get(x, &row_columns, row, 0), purr_table_get(y, &row_columns, row, 0), sizeof(task_row)) != 0) return false;
        }
    }
    return true;
}

// What a tick's systems do, the same in both worlds: said by the tick and the seed alone
static void systems(sim *s, const uint32_t seed)
{
    world *w = &s->w;
    const uint32_t t = mix(seed, (uint32_t)w->tick);
    for (uint32_t i = 0; i < 1u + t % 3u; i++) sim_make(s);
    static const int32_t starts[] = {EACH, 1, 2, 7, ONCE, ASKS, STORED, STARTS, KILLS, MIXED, STOPS, ENDS, 40, 3, MIXED, ONCE};
    const uint32_t count = (t >> 4) % 6u;
    for (uint32_t i = 0; i < count && rows_of(w) < 1500u; i++) {
        const uint32_t h = mix(t, i);
        // (An owner that is gone already: its task ends in the next pass. And no owner: its world's)
        const purr_entity owner = h % 9u == 0 ? (purr_entity){0} : s->made[(h >> 3) % s->made_count];
        sim_start(s, real_kinds[(h >> 12) % 3u], owner, starts[(h >> 16) % 16u]);
    }
    if (t % 5u == 0 && s->made_count) purr_entity_destroy(&w->entities, s->made[(t >> 9) % s->made_count]);
    const uint32_t kind = real_kinds[(t >> 20) % 3u];
    const uint32_t rows = w->tables[kind].count;
    if (rows && t % 7u == 0) sim_cancel(s, kind, (t >> 8) % rows);
    if (rows && t % 11u == 0) sim_end(s, kind, (t >> 6) % rows);
    for (uint32_t k = 0; k < 3; k++) { // The answers of the tick: every third task that waits for one
        for (uint32_t row = 0; row < w->tables[real_kinds[k]].count; row++) {
            if (mix(t, row + k) % 3u == 0) sim_answer(s, real_kinds[k], row, w->tick + (int32_t)(mix(t, row) % 3u));
        }
    }
}

static uint32_t owned_by_scan(const world *w, const purr_entity owner, const uint32_t kind)
{
    uint32_t n = 0;
    for (uint32_t k = 0; k < 3; k++) {
        if (kind != PURR_TASK_ANY && kind != real_kinds[k]) continue;
        for (uint32_t row = 0; row < w->tables[real_kinds[k]].count; row++) {
            const task_row *t = purr_table_get(&w->tables[real_kinds[k]], &row_columns, row, 0);
            n += t->task.wake >= 0 && !t->cancelled && purr_entity_equal(t->task.owner, owner);
        }
    }
    return n;
}

// A world run both ways through everything that happens to one: tasks of every sort started by systems and by
// tasks, owners destroyed between passes and during them, handles cancelled, answers, snapshots and worlds set back
// to them, a world that came as bytes, ticks with no pass and ticks with two. What happens in a tick is said by the
// tick, so a world set back runs the same ticks again.
static void both_ways(const uint32_t seed, const int32_t ticks)
{
    sim a = {.indexed = true}, b = {0};
    world kept_a = {0}, kept_b = {0};
    uint32_t kept_made = 0, kept_went = 0;
    bool kept = false;
    const size_t most = (size_t)ticks * 8u + 16u;
    uint64_t *prints = calloc(most, sizeof *prints);
    bool *set_back = calloc(most, sizeof *set_back);
    int32_t back_at = -1, kept_tick = 0;
    for (int32_t i = 0; i < ticks; i++) {
        uint32_t t = mix(seed ^ 0xABCDu, (uint32_t)a.w.tick);
        sim *both[2] = {&a, &b};
        for (int side = 0; side < 2; side++) {
            sim *s = both[side];
            systems(s, seed);
            sim_pass(s);
            if (t % 13u == 0) sim_pass(s); // A second pass in one tick
        }
        PURR_REQUIRE(same(&a, &b));
        // Its print is what the same tick gave the first time, when the world was set back and ran it again
        const uint64_t print = world_print(&a.w);
        if (prints[a.w.tick]) PURR_CHECK(prints[a.w.tick] == print);
        prints[a.w.tick] = print;
        if (a.made_count) {
            const purr_entity owner = a.made[t % a.made_count];
            const uint32_t kind = t % 4u == 3u ? PURR_TASK_ANY : real_kinds[t % 3u];
            PURR_CHECK(purr_waits_count(&a.w, &tables, owner, kind, a.w.tick) == owned_by_scan(&a.w, owner, kind));
            const purr_task_at *owned;
            const uint32_t n = purr_waits_owned(&a.w, &tables, owner, PURR_TASK_ANY, a.w.tick, &owned);
            PURR_CHECK(n == owned_by_scan(&a.w, owner, PURR_TASK_ANY));
            for (uint32_t k = 0; k < n; k++) {
                PURR_CHECK(purr_entity_equal(row_at(&a.w, owned[k].kind, owned[k].row)->task.owner, owner));
                if (k) PURR_CHECK(owned[k - 1u].kind < owned[k].kind || (owned[k - 1u].kind == owned[k].kind && owned[k - 1u].row < owned[k].row));
            }
        }
        if (t % 17u == 3u) { // A snapshot
            world_copy(&kept_a, &a.w);
            world_copy(&kept_b, &b.w);
            kept_made = a.made_count;
            kept_went = a.went_count;
            kept_tick = a.w.tick;
            kept = true;
            back_at = a.w.tick + 1 + (int32_t)(t % 9u);
        } else if (kept && back_at >= 0 && a.w.tick >= back_at) {
            back_at = -1;
            if (!set_back[a.w.tick]) { // The world set back to it, once: the ticks since run again, and give the same
                set_back[a.w.tick] = true;
                world_copy(&a.w, &kept_a);
                world_copy(&b.w, &kept_b);
                a.made_count = b.made_count = kept_made;
                a.went_count = b.went_count = kept_went;
                t = mix(seed ^ 0xABCDu, (uint32_t)kept_tick); // What followed the snapshot in its tick follows again
                back_at = kept_tick + 1 + (int32_t)(t % 9u);
            }
        }
        if (t % 29u == 5u) purr_waits_free(&a.w.waits); // As a world that came as bytes has none
        if (t % 31u == 7u) { // ...and its entity table says nothing of who went
            for (int side = 0; side < 2; side++) {
                purr_entities *e = &both[side]->w.entities;
                const uint32_t size = purr_entities_packed_size(e);
                uint8_t *bytes = malloc(size);
                purr_writer out = {bytes, size, 0, false, false};
                purr_entities_pack(e, &out);
                purr_entities_free(e);
                purr_reader in = {bytes, size, 0, false};
                PURR_REQUIRE(purr_entities_unpack(e, &in));
                free(bytes);
            }
            purr_waits_free(&a.w.waits);
        }
        const int32_t on = t % 23u == 9u ? 7 : t % 19u == 4u ? 3 : 1; // Ticks with no pass
        a.w.tick += on;
        b.w.tick += on;
    }
    PURR_CHECK(a.went_count > (uint32_t)ticks); // (Something happened)
    free(prints);
    free(set_back);
    purr_waits_free(&kept_a.waits);
    purr_waits_free(&kept_b.waits);
    for (uint32_t k = 0; k < 3; k++) {
        purr_table_free(&kept_a.tables[real_kinds[k]], &row_columns);
        purr_table_free(&kept_b.tables[real_kinds[k]], &row_columns);
    }
    purr_entities_free(&kept_a.entities);
    purr_entities_free(&kept_b.entities);
    sim_free(&a);
    sim_free(&b);
}

PURR_TEST(tasks_found_are_the_tasks_a_look_at_every_row_finds)
{
    for (uint32_t seed = 1; seed <= 12; seed++) both_ways(seed * 7919u, 500);
}

// What is kept, but for the tick it was last looked at: its memory, and how much of it is used
typedef struct kept_state {
    const void *soon, *arrived, *buckets, *owners, *beside, *stopped, *left;
    uint32_t counts[12];
} kept_state;

static kept_state kept_of(const purr_waits *x)
{
    return (kept_state){x->soon, x->arrived, x->buckets, x->owners, x->beside, x->stopped, x->left,
                        {x->soon_count, x->soon_room, x->arrived_count, x->arrived_room, x->bucket_count, x->bucket_room, x->owner_count,
                         x->owner_room, x->owner_pages, x->stopped_room, x->left_room, x->built}};
}

// Ten thousand tasks that wait and none due: a pass is told there is nothing to do, and nothing that is kept is
// written, grown or made again.
PURR_TEST(tasks_waiting_cost_a_pass_nothing)
{
    sim s = {.indexed = true};
    for (uint32_t i = 0; i < 10000; i++) sim_start(&s, real_kinds[i % 3u], sim_make(&s), 100000 + (int32_t)(i % 50u));
    sim_pass(&s); // The first makes what is kept
    const uint64_t made = purr_waits_made, sorted = purr_waits_sorted;
    const kept_state before = kept_of(&s.w.waits);
    for (int32_t tick = 1; tick <= 1000; tick++) {
        s.w.tick = tick;
        const purr_task_at *ending;
        const purr_wait_due *going;
        uint32_t ending_count = 1, count = 1;
        PURR_CHECK(!purr_waits_pass(&s.w, &tables, tick, &ending, &ending_count, &going, &count));
        PURR_CHECK(ending_count == 0 && count == 0);
    }
    const kept_state after = kept_of(&s.w.waits);
    PURR_CHECK(memcmp(&before, &after, sizeof before) == 0);
    PURR_CHECK(purr_waits_made == made && purr_waits_sorted == sorted);
    PURR_CHECK(s.went_count == 0 && rows_of(&s.w) == 10000u);
    sim_free(&s);
}

// Of a hundred thousand that wait, a pass is handed the hundred whose tick has come and no other, in the order they
// started, with nothing put in order: they started in it. (The first pass after they start is also handed the
// hundred of the tick after, which wait among the ones to look at and not in a tick's list.)
PURR_TEST(tasks_due_are_all_a_pass_is_handed)
{
    sim s = {.indexed = true};
    const purr_entity owner = sim_make(&s);
    sim_pass(&s);
    // A hundred wait for each tick, and once they have gone on they wait for long
    for (uint32_t i = 0; i < 100000; i++) sim_start(&s, real_kinds[i % 3u], i % 2u ? owner : (purr_entity){0}, 1 + (int32_t)(i / 100u));
    for (uint32_t k = 0; k < 3; k++) {
        for (uint32_t row = 0; row < s.w.tables[real_kinds[k]].count; row++) row_at(&s.w, real_kinds[k], row)->does = 1000000;
    }
    const uint64_t sorted = purr_waits_sorted, made = purr_waits_made;
    for (int32_t tick = 1; tick <= 300; tick++) {
        s.w.tick = tick;
        const uint32_t handed = s.handed, went_before = s.went_count;
        sim_pass(&s);
        PURR_CHECK(s.handed - handed == (tick == 1 ? 200u : 100u));
        PURR_REQUIRE(s.went_count - went_before == 100u);
        for (uint32_t i = 0; i < 100; i++) PURR_CHECK(s.went[went_before + i] == (uint32_t)(tick - 1) * 100u + i);
    }
    PURR_CHECK(purr_waits_sorted == sorted && purr_waits_made == made);
    sim_free(&s);
}

// Tasks that go on every tick stay where they are among the ones to look at: a pass writes nothing of what is kept
// for them, a snapshot's pages stay the world's own, and nothing is put in order.
PURR_TEST(tasks_that_go_on_every_tick_are_kept_as_they_are)
{
    sim s = {.indexed = true};
    for (uint32_t i = 0; i < 5000; i++) sim_start(&s, real_kinds[i % 3u], sim_make(&s), EACH);
    s.w.tick = 1;
    sim_pass(&s);
    world snapshot = {0};
    world_copy(&snapshot, &s.w);
    const uint64_t sorted = purr_waits_sorted, made = purr_waits_made;
    const kept_state before = kept_of(&s.w.waits);
    for (int32_t tick = 2; tick <= 50; tick++) {
        s.w.tick = tick;
        const uint32_t went_before = s.went_count;
        sim_pass(&s);
        PURR_REQUIRE(s.went_count - went_before == 5000u);
        for (uint32_t i = 0; i < 5000; i += 499) PURR_CHECK(s.went[went_before + i] == i);
    }
    const kept_state after = kept_of(&s.w.waits);
    PURR_CHECK(memcmp(&before, &after, sizeof before) == 0);
    PURR_CHECK(s.w.waits.soon == snapshot.waits.soon); // The page the snapshot shares, never copied to be written
    PURR_CHECK(purr_waits_sorted == sorted && purr_waits_made == made);
    purr_waits_free(&snapshot.waits);
    for (uint32_t k = 0; k < 3; k++) purr_table_free(&snapshot.tables[real_kinds[k]], &row_columns);
    purr_entities_free(&snapshot.entities);
    sim_free(&s);
}

// A task the next pass looks at anyway (it asks each tick, or its time is the tick the pass is in) joins the ones
// that pass looks at: no tick's list is made for it
PURR_TEST(tasks_the_next_pass_looks_at_make_no_list)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s); // (Nothing waits: what is kept is made, empty)
    s.w.tick = 2;
    for (uint32_t i = 0; i < 100; i++) sim_start(&s, real_kinds[i % 3u], sim_make(&s), ASKS);
    PURR_CHECK(s.w.waits.arrived_count == 100u);
    PURR_CHECK(s.w.waits.bucket_count == 0u);
    const uint32_t went_before = s.went_count;
    sim_pass(&s);
    PURR_CHECK(s.went_count - went_before == 100u);
    PURR_CHECK(s.w.waits.arrived_count == 0u && s.w.waits.bucket_count == 0u);
    sim_free(&s);
}

// A task whose time comes at the pass after the next waits among the ones to look at too: no tick's list is made
// for it, it is looked at once before its time and left as it is, and goes on at its tick. So tasks that a tick's
// systems start to go on a tick later, and tasks that wait two ticks again and again, cost no list.
PURR_TEST(tasks_due_at_the_pass_after_the_next_make_no_list)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s);
    s.w.tick = 2;
    for (uint32_t i = 0; i < 100; i++) sim_start(&s, real_kinds[i % 3u], (purr_entity){0}, i % 2u ? ONCE : 2); // Due at 3, and at 4
    PURR_CHECK(s.w.waits.arrived_count == 50u && s.w.waits.bucket_count == 1u); // The ones for 4 wait in its list
    uint32_t handed = s.handed;
    sim_pass(&s); // Tick 2: the ones for 3 are looked at, and none goes on
    PURR_CHECK(s.handed - handed == 50u && s.went_count == 0u);
    PURR_CHECK(s.w.waits.soon_count == 50u && s.w.waits.bucket_count == 1u);
    s.w.tick = 3;
    sim_pass(&s);
    PURR_CHECK(s.went_count == 50u && rows_of(&s.w) == 50u && s.w.waits.soon_count == 0u);
    s.w.tick = 4;
    sim_pass(&s); // The ones that wait two ticks go on, and wait for 6: the pass after the next, so in no list
    PURR_CHECK(s.went_count == 100u && s.w.waits.soon_count == 50u && s.w.waits.bucket_count == 0u);
    const uint64_t sorted = purr_waits_sorted;
    for (int32_t tick = 5; tick <= 20; tick++) {
        s.w.tick = tick;
        handed = s.handed;
        const uint32_t went_before = s.went_count;
        sim_pass(&s);
        PURR_CHECK(s.handed - handed == 50u); // Looked at each tick, and going on every other
        PURR_CHECK(s.went_count - went_before == (tick % 2 ? 0u : 50u));
        PURR_CHECK(s.w.waits.bucket_count == 0u);
    }
    PURR_CHECK(purr_waits_sorted == sorted);
    sim_free(&s);
}

// A task is one of its owner's tasks, found from the owner, from the first time it waits in a tick's list. One
// that starts and ends without waiting so long never is: nothing is kept by its owner for it.
PURR_TEST(tasks_that_never_wait_in_a_list_are_kept_by_no_owner)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s);
    s.w.tick = 2;
    for (uint32_t i = 0; i < 300; i++) sim_start(&s, real_kinds[i % 3u], sim_make(&s), i % 3u ? ONCE : EACH);
    PURR_CHECK(s.w.waits.owner_count == 0u && s.w.waits.loose == 300u);
    sim_pass(&s);
    s.w.tick = 3;
    sim_pass(&s); // The ones that wait a tick and end have ended
    PURR_CHECK(rows_of(&s.w) == 100u && s.w.waits.owner_count == 0u && s.w.waits.loose == 100u);
    for (int32_t tick = 4; tick <= 30; tick++) {
        s.w.tick = tick;
        sim_pass(&s);
    }
    PURR_CHECK(s.w.waits.owner_count == 0u && s.w.waits.loose == 100u); // Going on every tick: never in a list
    // One that waits long is its owner's from its start, and one that comes to wait long from when it does
    const purr_entity owner = sim_make(&s);
    sim_start(&s, 0, owner, 50);
    PURR_CHECK(s.w.waits.owner_count == 1u && s.w.waits.loose == 100u);
    for (uint32_t row = 0; row < s.w.tables[2].count; row++) row_at(&s.w, 2, row)->does = 40; // Kind 2's wait long from here on
    const uint32_t others = s.w.tables[2].count;
    s.w.tick = 31;
    sim_pass(&s);
    PURR_CHECK(s.w.waits.owner_count == 1u + others && s.w.waits.loose == 100u - others);
    // ...and stays its owner's once it is, back among the ones to look at or not, until it ends
    for (uint32_t row = 0; row < s.w.tables[2].count; row++) row_at(&s.w, 2, row)->does = EACH;
    for (int32_t tick = 71; tick <= 75; tick++) {
        s.w.tick = tick;
        sim_pass(&s);
    }
    PURR_CHECK(s.w.waits.owner_count == 1u + others && s.w.waits.loose == 100u - others);
    for (uint32_t row = 0; row < s.w.tables[2].count; row++) row_at(&s.w, 2, row)->does = ONCE;
    s.w.tick = 76;
    sim_pass(&s);
    s.w.tick = 77;
    sim_pass(&s);
    PURR_CHECK(s.w.tables[2].count == 0u && s.w.waits.owner_count == 1u && s.w.waits.loose == 100u - others);
    sim_free(&s);
}

// A task that is none of its owner's tasks yet ends with its owner all the same, in the pass after the owner
// went and before any task goes on: found among the ones to look at, by its owner's sign. An owner that was gone
// when the task started too, and so where nothing says which entities went.
PURR_TEST(tasks_kept_by_no_owner_end_with_their_owner)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s);
    s.w.tick = 2;
    purr_entity owners[200];
    for (uint32_t i = 0; i < 200; i++) {
        owners[i] = sim_make(&s);
        sim_start(&s, real_kinds[i % 3u], owners[i], EACH);
        if (i % 4u == 0) sim_start(&s, real_kinds[(i + 1u) % 3u], owners[i], EACH); // Some have two
    }
    sim_pass(&s);
    PURR_CHECK(s.w.waits.owner_count == 0u && rows_of(&s.w) == 250u);
    for (uint32_t i = 0; i < 200; i += 3) purr_entity_destroy(&s.w.entities, owners[i]); // 67 go, 17 of them with two tasks
    s.w.tick = 3;
    uint32_t went_before = s.went_count;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == 250u - 67u - 17u);
    PURR_CHECK(s.went_count - went_before == 250u - 67u - 17u); // The others went on, and none of theirs
    for (uint32_t k = 0; k < 3; k++) {
        for (uint32_t row = 0; row < s.w.tables[real_kinds[k]].count; row++) {
            PURR_CHECK(purr_entity_alive(&s.w.entities, row_at(&s.w, real_kinds[k], row)->task.owner));
        }
    }
    PURR_CHECK(s.w.waits.loose == rows_of(&s.w));
    // An owner that is gone when its task starts: the task ends in the next pass, before it goes on
    sim_start(&s, 0, owners[0], EACH);
    sim_start(&s, 2, owners[3], ONCE);
    const uint32_t rows = rows_of(&s.w);
    s.w.tick = 4;
    went_before = s.went_count;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == rows - 2u && s.went_count - went_before == rows - 2u);
    // Nothing says which entities went (the entity table came as bytes): each of their owners is asked
    purr_entity_destroy(&s.w.entities, owners[1]);
    purr_entity_destroy(&s.w.entities, owners[2]);
    {
        purr_entities *e = &s.w.entities;
        const uint32_t size = purr_entities_packed_size(e);
        uint8_t *bytes = malloc(size);
        purr_writer out = {bytes, size, 0, false, false};
        purr_entities_pack(e, &out);
        purr_entities_free(e);
        purr_reader in = {bytes, size, 0, false};
        PURR_REQUIRE(purr_entities_unpack(e, &in));
        free(bytes);
    }
    const uint64_t made = purr_waits_made;
    s.w.tick = 5;
    went_before = s.went_count;
    sim_pass(&s);
    PURR_CHECK(purr_waits_made == made); // (What is kept was not made again: the pass asked)
    PURR_CHECK(rows_of(&s.w) == rows - 4u && s.went_count - went_before == rows - 4u);
    // What is kept made again from the tables (a world that came as bytes): its tasks carry their owners' signs as
    // before, and one whose owner was gone before that, with nothing to say so, is found as it is made
    sim_start(&s, 3, owners[1], EACH);
    purr_waits_free(&s.w.waits);
    s.w.tick = 6;
    went_before = s.went_count;
    sim_pass(&s);
    PURR_CHECK(purr_waits_made == made + 1u && s.w.waits.loose == rows - 4u);
    PURR_CHECK(rows_of(&s.w) == rows - 4u && s.went_count - went_before == rows - 4u);
    purr_entity_destroy(&s.w.entities, owners[4]);
    purr_entity_destroy(&s.w.entities, owners[5]);
    s.w.tick = 7;
    went_before = s.went_count;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == rows - 7u && s.went_count - went_before == rows - 7u); // (owners[4] had two)
    sim_free(&s);
}

// Counting or ending an entity's tasks finds them from the entity: the first time, every task joins its owner's,
// and from then on each joins them as it starts.
PURR_TEST(tasks_are_all_their_owners_once_an_entitys_are_counted)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s);
    s.w.tick = 2;
    purr_entity owners[50];
    for (uint32_t i = 0; i < 50; i++) {
        owners[i] = sim_make(&s);
        for (uint32_t k = 0; k <= i % 3u; k++) sim_start(&s, real_kinds[k], owners[i], EACH);
        if (i == 24) sim_pass(&s); // The first 25's are among the ones to look at; the others' still as they came
    }
    PURR_CHECK(s.w.waits.soon_count && s.w.waits.arrived_count && s.w.waits.soon_count + s.w.waits.arrived_count == rows_of(&s.w));
    PURR_CHECK(s.w.waits.owner_count == 0u && s.w.waits.loose == rows_of(&s.w) && !s.w.waits.eager);
    PURR_CHECK(purr_waits_count(&s.w, &tables, owners[5], PURR_TASK_ANY, s.w.tick) == 3u);
    PURR_CHECK(s.w.waits.owner_count == 50u && s.w.waits.loose == 0u && s.w.waits.eager);
    for (uint32_t i = 0; i < 50; i++) {
        PURR_CHECK(purr_waits_count(&s.w, &tables, owners[i], PURR_TASK_ANY, s.w.tick) == 1u + i % 3u);
        PURR_CHECK(purr_waits_count(&s.w, &tables, owners[i], 2, s.w.tick) == (i % 3u >= 1u ? 1u : 0u));
    }
    s.w.tick = 3;
    sim_pass(&s);
    const purr_entity late = sim_make(&s);
    sim_start(&s, 3, late, ONCE);
    PURR_CHECK(s.w.waits.owner_count == 51u && s.w.waits.loose == 0u); // Its owner's as it starts
    PURR_CHECK(purr_waits_count(&s.w, &tables, late, PURR_TASK_ANY, s.w.tick) == 1u);
    // A snapshot's world counts the same way from the start
    world snapshot = {0};
    world_copy(&snapshot, &s.w);
    PURR_CHECK(snapshot.waits.eager && snapshot.waits.loose == 0u);
    purr_waits_free(&snapshot.waits);
    for (uint32_t k = 0; k < 3; k++) purr_table_free(&snapshot.tables[real_kinds[k]], &row_columns);
    purr_entities_free(&snapshot.entities);
    purr_entity_destroy(&s.w.entities, owners[5]);
    s.w.tick = 4;
    sim_pass(&s);
    // (Its three ended with it, and the late one's, which waited a tick, by itself)
    PURR_CHECK(purr_waits_count(&s.w, &tables, owners[5], PURR_TASK_ANY, s.w.tick) == 0u && s.w.waits.owner_count == 49u);
    sim_free(&s);
}

// Ending an entity's tasks asks which they are (purr_waits_owned), and may be the first thing in a world to ask: it
// puts every task among its owner's as counting does
PURR_TEST(tasks_are_all_their_owners_once_an_entitys_are_listed)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s);
    s.w.tick = 2;
    purr_entity owners[20];
    for (uint32_t i = 0; i < 20; i++) {
        owners[i] = sim_make(&s);
        for (uint32_t k = 0; k <= i % 3u; k++) sim_start(&s, real_kinds[k], owners[i], EACH);
        if (i == 9) sim_pass(&s); // The first ten's are among the ones to look at; the others' still as they came
    }
    PURR_CHECK(s.w.waits.owner_count == 0u && s.w.waits.loose == rows_of(&s.w) && !s.w.waits.eager);
    const purr_task_at *at;
    PURR_CHECK(purr_waits_owned(&s.w, &tables, owners[5], PURR_TASK_ANY, s.w.tick, &at) == 3u);
    PURR_CHECK(s.w.waits.owner_count == 20u && s.w.waits.loose == 0u && s.w.waits.eager);
    for (uint32_t i = 0; i < 20; i++) {
        const uint32_t n = purr_waits_owned(&s.w, &tables, owners[i], PURR_TASK_ANY, s.w.tick, &at);
        PURR_CHECK(n == 1u + i % 3u);
        for (uint32_t k = 0; k < n; k++) PURR_CHECK(purr_entity_equal(row_at(&s.w, at[k].kind, at[k].row)->task.owner, owners[i]));
    }
    sim_free(&s);
}

// Where many tasks end in one pass, the tasks that move into their rows are renamed where they are among the ones
// to look at: each of those got its place beside its row as the pass ended. Where few end, the one that moves is
// looked for by when it started. Either way the tasks go on from the rows they are in.
PURR_TEST(tasks_moved_by_many_rows_going_keep_their_places)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s);
    s.w.tick = 2;
    for (uint32_t i = 0; i < 3000; i++) sim_start(&s, real_kinds[i % 3u], (purr_entity){0}, i < 1500u ? ONCE : EACH);
    sim_pass(&s);
    PURR_CHECK(!s.w.waits.placed);
    s.w.tick = 3;
    uint32_t went_before = s.went_count;
    sim_pass(&s); // Half end: the other half move into their rows
    PURR_CHECK(s.w.waits.placed && rows_of(&s.w) == 1500u && s.w.waits.soon_count == 1500u);
    s.w.tick = 4;
    went_before = s.went_count;
    sim_pass(&s);
    PURR_REQUIRE(s.went_count - went_before == 1500u);
    for (uint32_t i = 0; i < 1500; i++) PURR_CHECK(s.went[went_before + i] == 1500u + i);
    // One ends: nothing is given a place
    const purr_task_at *ending;
    const purr_wait_due *going;
    uint32_t ending_count, count;
    s.w.tick = 5;
    row_at(&s.w, 0, 0)->does = ONCE; // (It goes on once more, and ends)
    sim_pass(&s);
    PURR_CHECK(!s.w.waits.placed && rows_of(&s.w) == 1499u);
    s.w.tick = 6;
    PURR_REQUIRE(purr_waits_pass(&s.w, &tables, 6, &ending, &ending_count, &going, &count));
    PURR_REQUIRE(count == 1499u && ending_count == 0u);
    for (uint32_t i = 0; i < count; i++) PURR_CHECK(row_at(&s.w, going[i].kind, going[i].row)->task.order == going[i].order);
    const purr_task_at *leaving;
    PURR_CHECK(purr_waits_leaving(&s.w, &tables, &leaving) == 0u);
    sim_free(&s);
}

// The places are good for the rows the pass that gave them takes out, and no longer: tasks join the ones to look
// at and leave them before the next pass ends, and the task that moves into a row then is looked for by when it
// started.
PURR_TEST(tasks_places_are_good_for_one_pass)
{
    for (uint32_t way = 0; way < 2; way++) {
        sim s = {.indexed = true};
        s.w.tick = 1;
        sim_pass(&s);
        s.w.tick = 2;
        for (uint32_t i = 0; i < 400; i++) sim_start(&s, 0, (purr_entity){0}, i < 200u ? ONCE : i == 200u ? 50 : EACH);
        sim_pass(&s);
        s.w.tick = 3;
        sim_pass(&s); // Half end: the one that waits long is in row 0 now, and the 199 that go on each tick have their places
        PURR_CHECK(s.w.waits.placed && rows_of(&s.w) == 200u && row_at(&s.w, 0, 0)->does == 50);
        if (way == 0) { // Two join, and the one that waits long is ended outright: the last to join moves into its row
            sim_start(&s, 0, (purr_entity){0}, EACH);
            sim_start(&s, 0, (purr_entity){0}, EACH);
            sim_end(&s, 0, 0);
        } else { // One of them is ended outright, the ones after it closing up: the last row's task moves into its row
            sim_end(&s, 0, 3);
        }
        s.w.tick = 4;
        sim_pass(&s);
        PURR_CHECK(!s.w.waits.placed && rows_of(&s.w) == (way == 0 ? 201u : 199u));
        s.w.tick = 5;
        const purr_task_at *ending;
        const purr_wait_due *going;
        uint32_t ending_count, count;
        PURR_REQUIRE(purr_waits_pass(&s.w, &tables, 5, &ending, &ending_count, &going, &count));
        PURR_REQUIRE(count == (way == 0 ? 201u : 198u));
        for (uint32_t i = 0; i < count; i++) PURR_CHECK(row_at(&s.w, going[i].kind, going[i].row)->task.order == going[i].order);
        const purr_task_at *leaving;
        PURR_CHECK(purr_waits_leaving(&s.w, &tables, &leaving) == 0u);
        sim_free(&s);
    }
}

// An entity said to have gone that is alive when the pass comes (one that was away and is back) keeps its tasks,
// the ones found from it and the ones found among the tasks to look at.
PURR_TEST(tasks_of_an_entity_that_went_and_is_back_go_on)
{
    sim s = {.indexed = true};
    s.w.tick = 1;
    sim_pass(&s);
    s.w.tick = 2;
    const purr_entity owner = sim_make(&s), other = sim_make(&s);
    sim_start(&s, 0, owner, EACH);
    sim_start(&s, 2, owner, 30);
    sim_start(&s, 3, other, EACH);
    sim_start(&s, 0, other, 30);
    PURR_CHECK(s.w.waits.owner_count == 2u && s.w.waits.loose == 2u);
    sim_pass(&s);
    purr_entities_gone_note(&s.w.entities, owner);
    purr_entity_destroy(&s.w.entities, other);
    s.w.tick = 3;
    const uint32_t went_before = s.went_count;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == 2u && s.went_count - went_before == 1u);
    PURR_CHECK(s.w.waits.owner_count == 1u && s.w.waits.loose == 1u);
    sim_free(&s);
}

// Tasks of several kinds that started one after another and end in one pass leave their tables with nothing put in
// order: each kind's are parted from the others', and are in their rows' order already
PURR_TEST(tasks_of_several_kinds_that_end_together_are_not_put_in_order)
{
    sim s = {.indexed = true};
    sim_pass(&s);
    for (uint32_t i = 0; i < 300; i++) sim_start(&s, real_kinds[i % 3u], sim_make(&s), ONCE);
    PURR_CHECK(rows_of(&s.w) == 300u);
    const uint64_t sorted = purr_waits_sorted, made = purr_waits_made;
    s.w.tick = 1;
    sim_pass(&s);
    PURR_CHECK(s.went_count == 300u && rows_of(&s.w) == 0u);
    PURR_CHECK(purr_waits_sorted == sorted && purr_waits_made == made);
    // ...and where they end out of their rows' order they are put in it: every other one first, then the rest, whose
    // rows moved as the first ones left
    for (uint32_t i = 0; i < 300; i++) sim_start(&s, real_kinds[i % 3u], sim_make(&s), i % 2u ? 2 : 1);
    for (uint32_t k = 0; k < 3; k++) {
        for (uint32_t row = 0; row < s.w.tables[real_kinds[k]].count; row++) row_at(&s.w, real_kinds[k], row)->does = ONCE;
    }
    s.w.tick = 2;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == 150u);
    s.w.tick = 3;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == 0u && s.went_count == 600u);
    sim_free(&s);
}

static void expect_order(sim *s, const uint32_t from, const uint32_t *orders, const uint32_t count)
{
    PURR_REQUIRE(s->went_count - from == count);
    for (uint32_t i = 0; i < count; i++) PURR_CHECK(s->went[from + i] == orders[i]);
}

// The three times tasks to look at are not in the order they started, each put in it, and counted.
// A list of one tick that got waits of different lengths: the one that started first came to it last.
PURR_TEST(tasks_of_one_tick_with_waits_of_different_lengths_go_on_in_start_order)
{
    sim s = {.indexed = true};
    sim_pass(&s);
    sim_start(&s, 0, (purr_entity){0}, 9); // 0, due at 9
    sim_start(&s, 2, (purr_entity){0}, 6); // 1, due at 6
    s.w.tick = 3;
    sim_pass(&s);
    sim_start(&s, 3, (purr_entity){0}, 3); // 2, due at 6: after 1, in order
    s.w.tick = 4;
    sim_pass(&s);
    sim_start(&s, 0, (purr_entity){0}, 5); // 3, due at 9: after 0, in order
    PURR_CHECK(s.w.waits.bucket_count == 2u);
    s.w.tick = 6;
    const uint64_t sorted = purr_waits_sorted;
    sim_pass(&s);
    expect_order(&s, 0, (const uint32_t[]){1, 2}, 2);
    PURR_CHECK(purr_waits_sorted == sorted); // In order as they came: nothing to do
    // 1 and 2 wait again, for 12 and 9: tick 9's list is 0, 3, 2 now, the one that started before 3 behind it. 4
    // starts for 9 too
    sim_start(&s, 2, (purr_entity){0}, 3); // 4, due at 9
    s.w.tick = 9;
    const uint64_t before = purr_waits_sorted;
    const uint32_t from = s.went_count;
    sim_pass(&s);
    expect_order(&s, from, (const uint32_t[]){0, 2, 3, 4}, 4);
    PURR_CHECK(purr_waits_sorted == before + 1u); // Put in order, once
    sim_free(&s);
}

// A task an answer woke joins the ones to look at behind tasks that started after it.
PURR_TEST(tasks_an_answer_woke_go_on_in_start_order)
{
    sim s = {.indexed = true};
    sim_pass(&s);
    sim_start(&s, 0, (purr_entity){0}, STORED); // 0
    sim_start(&s, 2, (purr_entity){0}, STORED); // 1
    sim_start(&s, 3, (purr_entity){0}, EACH);   // 2
    sim_start(&s, 0, (purr_entity){0}, EACH);   // 3
    s.w.tick = 1;
    sim_pass(&s);
    expect_order(&s, 0, (const uint32_t[]){2, 3}, 2);
    s.w.tick = 2;
    sim_answer(&s, 2, 0, 2); // 1 first, then 0: neither in start order
    sim_answer(&s, 0, 0, 2);
    const uint64_t sorted = purr_waits_sorted;
    sim_pass(&s);
    expect_order(&s, 2, (const uint32_t[]){0, 1, 2, 3}, 4);
    PURR_CHECK(purr_waits_sorted == sorted + 1u);
    // An answer for a tick still to come: it waits in that tick's list, and joins in its turn
    s.w.tick = 3;
    sim_answer(&s, 0, 0, 5);
    sim_pass(&s);
    expect_order(&s, 6, (const uint32_t[]){2, 3}, 2);
    s.w.tick = 5;
    sim_answer(&s, 2, 0, 5);
    sim_pass(&s);
    expect_order(&s, 8, (const uint32_t[]){0, 1, 2, 3}, 4);
    sim_free(&s);
}

// A world that came as bytes has its rows wherever the rows taken out before left them: what is made from them is
// put in the order they started, the tasks due now and each later tick's.
PURR_TEST(tasks_of_a_world_that_came_as_bytes_go_on_in_start_order)
{
    sim s = {.indexed = true};
    for (uint32_t i = 0; i < 40; i++) sim_start(&s, 0, (purr_entity){0}, i % 4u == 0 ? ONCE : i % 4u == 1 ? EACH : 3);
    s.w.tick = 1;
    sim_pass(&s); // The ten that end leave, and the last rows take their places: the rows are out of order now
    bool ordered = true;
    for (uint32_t row = 1; row < s.w.tables[0].count; row++) ordered = ordered && row_at(&s.w, 0, row - 1u)->task.order < row_at(&s.w, 0, row)->task.order;
    PURR_REQUIRE(!ordered);
    for (int32_t tick = 2; tick <= 6; tick++) {
        purr_waits_free(&s.w.waits); // As it comes to a late joiner, after a migration, a reload: nothing kept
        const uint64_t made = purr_waits_made, sorted = purr_waits_sorted;
        s.w.tick = tick;
        const uint32_t from = s.went_count;
        sim_pass(&s);
        PURR_CHECK(purr_waits_made == made + 1u);
        PURR_CHECK(purr_waits_sorted > sorted);
        PURR_REQUIRE(s.went_count > from);
        for (uint32_t i = from + 1u; i < s.went_count; i++) PURR_CHECK(s.went[i - 1u] < s.went[i]);
        PURR_CHECK(s.went_count - from == (tick == 3 || tick == 6 ? 30u : 10u));
    }
    sim_free(&s);
}

// A world set back to a snapshot has the snapshot's: nothing is made again and nothing put in order, and the ticks
// run again give what they gave.
PURR_TEST(tasks_of_a_world_set_back_are_the_snapshots)
{
    sim s = {.indexed = true};
    for (uint32_t i = 0; i < 300; i++) sim_start(&s, real_kinds[i % 3u], sim_make(&s), i % 3u ? (int32_t)(1u + i % 5u) : EACH);
    world snapshot = {0};
    for (int32_t tick = 1; tick <= 4; tick++) {
        s.w.tick = tick;
        sim_pass(&s);
    }
    world_copy(&snapshot, &s.w);
    const uint32_t went_at = s.went_count;
    const uint64_t sorted_before = purr_waits_sorted;
    for (int32_t tick = 5; tick <= 12; tick++) {
        s.w.tick = tick;
        if (tick == 7) purr_entity_destroy(&s.w.entities, s.made[10]);
        sim_pass(&s);
    }
    const uint32_t first_count = s.went_count - went_at;
    uint32_t *first = malloc(first_count * sizeof *first);
    memcpy(first, s.went + went_at, first_count * sizeof *first);
    const uint64_t print = world_print(&s.w);
    const uint64_t made = purr_waits_made, sorted = purr_waits_sorted;
    world_copy(&s.w, &snapshot);
    s.went_count = went_at;
    for (int32_t tick = 5; tick <= 12; tick++) {
        s.w.tick = tick;
        if (tick == 7) purr_entity_destroy(&s.w.entities, s.made[10]);
        sim_pass(&s);
    }
    // (What the ticks put in order the first time, waits of different lengths that came to one tick, they put in
    // order again, and no more)
    PURR_CHECK(purr_waits_made == made && purr_waits_sorted - sorted == sorted - sorted_before);
    PURR_REQUIRE(s.went_count - went_at == first_count);
    PURR_CHECK(memcmp(first, s.went + went_at, first_count * sizeof *first) == 0);
    PURR_CHECK(world_print(&s.w) == print);
    // ...and the snapshot is what it was: the world wrote its own pages
    world_copy(&s.w, &snapshot);
    s.went_count = went_at;
    for (int32_t tick = 5; tick <= 12; tick++) {
        s.w.tick = tick;
        if (tick == 7) purr_entity_destroy(&s.w.entities, s.made[10]);
        sim_pass(&s);
    }
    PURR_CHECK(world_print(&s.w) == print);
    // A world whose tick is set back with nothing else: made again
    s.w.tick = 3;
    sim_pass(&s);
    PURR_CHECK(purr_waits_made == made + 1u);
    free(first);
    purr_waits_free(&snapshot.waits);
    for (uint32_t k = 0; k < 3; k++) purr_table_free(&snapshot.tables[real_kinds[k]], &row_columns);
    purr_entities_free(&snapshot.entities);
    sim_free(&s);
}

// An entity's tasks end in the pass after it went, found from the entity: the pass is handed them to end, and none
// of the thousands whose owners live is looked at.
PURR_TEST(tasks_end_with_their_owner_found_from_it)
{
    sim s = {.indexed = true};
    for (uint32_t i = 0; i < 3000; i++) {
        const purr_entity owner = sim_make(&s);
        sim_start(&s, real_kinds[i % 3u], owner, 100000);
        if (i % 100u == 0) sim_start(&s, real_kinds[(i + 1u) % 3u], owner, 100000); // Two of one owner, of two kinds
    }
    s.w.tick = 1;
    sim_pass(&s);
    PURR_CHECK(purr_waits_count(&s.w, &tables, s.made[200], PURR_TASK_ANY, 1) == 2u);
    PURR_CHECK(purr_waits_count(&s.w, &tables, s.made[200], real_kinds[200 % 3u], 1) == 1u);
    PURR_CHECK(purr_waits_count(&s.w, &tables, s.made[201], PURR_TASK_ANY, 1) == 1u);
    purr_entity_destroy(&s.w.entities, s.made[200]);
    purr_entity_destroy(&s.w.entities, s.made[7]);
    s.w.tick = 2;
    const purr_task_at *ending;
    const purr_wait_due *going;
    uint32_t ending_count, count;
    PURR_REQUIRE(purr_waits_pass(&s.w, &tables, 2, &ending, &ending_count, &going, &count));
    PURR_CHECK(ending_count == 3u && count == 0u);
    for (uint32_t i = 0; i < ending_count; i++) {
        const purr_entity owner = row_at(&s.w, ending[i].kind, ending[i].row)->task.owner;
        PURR_CHECK(purr_entity_equal(owner, s.made[200]) || purr_entity_equal(owner, s.made[7]));
        if (i) PURR_CHECK(ending[i - 1u].kind < ending[i].kind || (ending[i - 1u].kind == ending[i].kind && ending[i - 1u].row < ending[i].row));
        row_at(&s.w, ending[i].kind, ending[i].row)->task.wake = PURR_TASK_DONE;
        purr_waits_went_far(&s.w, &tables, PURR_WAIT_NONE, ending[i].kind, ending[i].row, 0u, PURR_TASK_DONE);
    }
    const purr_task_at *leaving;
    const uint32_t left = purr_waits_leaving(&s.w, &tables, &leaving);
    PURR_CHECK(left == 3u);
    for (uint32_t i = 0; i < left; i++) purr_waits_remove(&s.w, &tables, leaving[i].kind, leaving[i].row);
    PURR_CHECK(rows_of(&s.w) == 3030u - 3u);
    PURR_CHECK(purr_waits_count(&s.w, &tables, s.made[200], PURR_TASK_ANY, 2) == 0u);
    // More entities gone between two passes than the table lists: every owner is asked, and the same tasks end
    for (uint32_t i = 0; i < 70000; i++) purr_entity_destroy(&s.w.entities, purr_entity_create(&s.w.entities));
    purr_entity_destroy(&s.w.entities, s.made[300]);
    s.w.tick = 3;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == 3030u - 5u);
    purr_entity_destroy(&s.w.entities, s.made[301]); // ...and the list is kept again after it
    s.w.tick = 4;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == 3030u - 6u);
    // A task started for an entity that is gone already ends in the next pass, as one looked at would
    sim_start(&s, 0, s.made[301], 100000);
    s.w.tick = 5;
    sim_pass(&s);
    PURR_CHECK(rows_of(&s.w) == 3030u - 6u);
    sim_free(&s);
}

// A row taken out is the last row's from then on: whatever named the last row's task names it where it is now.
PURR_TEST(tasks_moved_into_a_row_taken_out_are_found_there)
{
    sim s = {.indexed = true};
    const purr_entity owner = sim_make(&s);
    sim_pass(&s);
    sim_start(&s, 0, (purr_entity){0}, ONCE);   // 0, row 0: ends at tick 1
    sim_start(&s, 0, owner, 50);                 // 1, row 1: in tick 50's list
    sim_start(&s, 0, owner, EACH);               // 2, row 2: looked at each tick
    sim_start(&s, 0, owner, STORED);             // 3, row 3: waits for an answer
    sim_start(&s, 0, (purr_entity){0}, ONCE);   // 4, row 4
    sim_start(&s, 0, owner, 50);                 // 5, row 5: the last, in tick 50's list after 1
    s.w.tick = 1;
    sim_pass(&s); // 0 and 4 end: row 4 goes (5 moves into it), then row 0 (5 moves again)
    PURR_REQUIRE(s.w.tables[0].count == 4u);
    PURR_CHECK(row_at(&s.w, 0, 0)->task.order == 5u);
    PURR_CHECK(purr_waits_count(&s.w, &tables, owner, 0, 1) == 4u);
    sim_cancel(&s, 0, 3); // The one that waits for an answer, stopped: its row is the last
    sim_start(&s, 0, (purr_entity){0}, ONCE); // 6, row 4
    s.w.tick = 2;
    sim_pass(&s); // 3 ends (stopped), 6 ends: rows 4 and 3 go
    PURR_REQUIRE(s.w.tables[0].count == 3u);
    s.w.tick = 50;
    const uint32_t from = s.went_count;
    sim_pass(&s);
    expect_order(&s, from, (const uint32_t[]){1, 2, 5}, 3); // 5 found in the row it moved to, after 1 as it started
    purr_entity_destroy(&s.w.entities, owner);
    s.w.tick = 51;
    sim_pass(&s);
    PURR_CHECK(s.w.tables[0].count == 0u); // Every one of the owner's, wherever its row went
    sim_free(&s);
}

// A stopped task ends in the next pass before any goes on, and never goes on again; neither it nor one ended
// outright is counted among its owner's from then on.
PURR_TEST(tasks_stopped_and_ended_go_on_no_more)
{
    sim s = {.indexed = true};
    const purr_entity owner = sim_make(&s);
    sim_pass(&s);
    for (uint32_t i = 0; i < 6; i++) sim_start(&s, real_kinds[i % 3u], owner, EACH);
    s.w.tick = 1;
    sim_pass(&s);
    PURR_CHECK(s.went_count == 6u);
    sim_cancel(&s, 2, 0); // Order 1
    sim_end(&s, 3, 1);    // Order 5
    PURR_CHECK(purr_waits_count(&s.w, &tables, owner, PURR_TASK_ANY, 1) == 4u);
    PURR_CHECK(purr_waits_count(&s.w, &tables, owner, 2, 1) == 1u && purr_waits_count(&s.w, &tables, owner, 3, 1) == 1u);
    s.w.tick = 2;
    sim_pass(&s);
    expect_order(&s, 6, (const uint32_t[]){0, 2, 3, 4}, 4);
    PURR_CHECK(rows_of(&s.w) == 4u);
    PURR_CHECK(purr_waits_count(&s.w, &tables, owner, PURR_TASK_ANY, 2) == 4u);
    sim_free(&s);
}
