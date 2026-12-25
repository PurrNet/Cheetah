// Per-entity systems whose put-off writes through the World are decided by reads through an Entity<T>, and made
// through one (entity_of_put_off.purr): the world's hash and its packed bytes are one thread's, tick by tick,
// beside a snapshot and after a rollback too, and the rows' in order (put_off_test.h). Whether a reference's entity
// has its T is the same asked in the row, on its thread, and when the log runs.

#include "put_off_test.h"

// Each target's Marked, Health and Armor
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        const bool alive = purr_entity_alive(&w->entities, slot);
        const bool marked = alive && purr_has_Marked(w, slot), has_health = alive && purr_has_Health(w, slot);
        h = PUT_OFF_MIX(h, alive);
        h = PUT_OFF_MIX(h, marked);
        h = PUT_OFF_MIX(h, has_health);
        if (has_health) {
            const Health health = purr_get_Health(w, slot);
            h = PUT_OFF_MIX(h, health.value);
            h = PUT_OFF_MIX(h, health.hits);
        }
    }
    return h;
}

// A write through a `target` changes a Health's value and one through a `spare` its hits: a target that never had
// Marked keeps its first value, and one with no Armor its first hits
static void did(const purr_world *w)
{
    int gone = 0, marked = 0, untouched = 0, unhit = 0, late = 0;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        if (!purr_entity_alive(&w->entities, slot)) {
            gone++;
            continue;
        }
        if (purr_has_Marked(w, slot)) marked++;
        if (!purr_has_Health(w, slot)) continue;
        const Health health = purr_get_Health(w, slot);
        if (i % 4 == 2 && i % 12 != 2) { // Health and Armor, never Marked
            PURR_CHECK(!purr_has_Marked(w, slot) && health.value == 1000 && health.hits != 0);
            untouched++;
        } else if (i % 4 == 2) { // ...Marked since the end of tick 4
            PURR_CHECK(purr_has_Marked(w, slot) && health.value != 1000 && health.hits != 0);
            late++;
        } else if (i % 2 == 1) { // Marked and no Armor
            PURR_CHECK(!purr_has_Armor(w, slot) && health.value != 1000 && health.hits == 0);
            unhit++;
        } else {
            PURR_CHECK(health.value != 1000 && health.hits != 0);
        }
    }
    PURR_CHECK(gone == 6 && marked == 28 && untouched == 8 && late == 4 && unhit == 12);
}

static const put_off_game game = {.word = "entityofputoff", .left = left, .did = did};

PURR_TEST(entity_of_reads_put_off_on_threads_are_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // Each of the 3000 guns logs, each tick, at least Finish's `if` and Leech's run
    PURR_CHECK(logged >= (uint32_t)PUT_OFF_TICKS_ON_THREADS * 3000u * 2u);
#else
    (void)logged;
#endif
}

// A target that lost its Marked is no entity through the guns' references from the tick after: its value, which
// every tick changed until then, stays, where its rows run on threads and what they write is put off
PURR_TEST(entity_of_put_off_writes_stop_where_the_component_went)
{
    static purr_world w;
    const purr_jobs fake8 = {.threads = 8u, .run = put_off_second_first};
    int32_t value[PUT_OFF_TICKS] = {0};
    purr_world_init(&w, 1.0f);
    for (int i = 0; i < PUT_OFF_TICKS; i++) {
        purr_world_tick_on(&w, &fake8);
        const purr_entity slot = w.Board.slots.at[1];
        PURR_CHECK(purr_entity_alive(&w.entities, slot) && purr_has_Health(&w, slot));
        value[i] = purr_get_Health(&w, slot).value;
    }
    PURR_CHECK(!purr_has_Marked(&w, w.Board.slots.at[1]));
    int changes = 0, last = -1;
    for (int i = 1; i < PUT_OFF_TICKS; i++) {
        if (value[i] != value[i - 1]) {
            changes++;
            last = i;
        }
    }
    // Changed while it had Marked (the tick that takes it off still runs with it), and by nothing after
    PURR_CHECK(changes >= 1 && last >= 1 && last <= 3);
    PURR_CHECK(value[PUT_OFF_TICKS - 1] == value[last] && value[last] != 1000);
    purr_world_free(&w);
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(entity_of_reads_put_off_on_the_pool_are_one_threads)
{
    put_off_pool(&game);
}
#endif
