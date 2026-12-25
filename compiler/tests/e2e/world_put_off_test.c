// A per-entity system that changes other entities' components through its
// World runs its rows on threads and those writes from a log, in the rows'
// order (world_put_off.purr): the world's hash, its packed bytes and what its
// handlers logged are one thread's, tick by tick, beside a snapshot and after
// a rollback too, and the rows' in order (put_off_test.h).

#include "put_off_test.h"

static bool same_list(const purr_world *a, const purr_list la, const purr_world *b, const purr_list lb, const uint32_t size)
{
    if (purr_list_count(la) != purr_list_count(lb)) return false;
    for (int32_t i = 0; i < purr_list_count(la); i++) {
        const void *x = purr_list_read(&a->heap, la, i, size);
        const void *y = purr_list_read(&b->heap, lb, i, size);
        if (!x || !y || memcmp(x, y, size) != 0) return false;
    }
    return true;
}

// The singleton the rows gather into with its list, and the handlers' log
static bool same(const purr_world *a, const purr_world *b)
{
    return memcmp(&a->Tally, &b->Tally, sizeof a->Tally) == 0 && same_list(a, a->Tally.ids, b, b->Tally.ids, sizeof(int32_t))
        && same_list(a, a->Log.seen, b, b->Log.seen, sizeof(int32_t));
}

// The targets' Health and Armor, the last gun's Mark, and the singleton
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        const bool alive = purr_entity_alive(&w->entities, slot);
        const bool has_health = alive && purr_has_Health(w, slot), has_armor = alive && purr_has_Armor(w, slot);
        h = PUT_OFF_MIX(h, has_health);
        h = PUT_OFF_MIX(h, has_armor);
        if (has_health) {
            const Health health = purr_get_Health(w, slot);
            h = PUT_OFF_MIX(h, health.value);
            h = PUT_OFF_MIX(h, health.hits);
        }
        if (has_armor) {
            const Armor armor = purr_get_Armor(w, slot);
            h = PUT_OFF_MIX(h, armor.value);
            h = PUT_OFF_MIX(h, armor.dents);
        }
    }
    const Mark mark = purr_get_Mark(w, w->Board.last);
    h = PUT_OFF_MIX(h, mark.value);
    h = PUT_OFF_MIX(h, mark.steps);
    h = PUT_OFF_MIX(h, w->Tally.shots);
    h = PUT_OFF_MIX(h, w->Tally.heat);
    for (int32_t i = 0; i < purr_list_count(w->Tally.ids); i++) {
        const int32_t *id = purr_list_read(&w->heap, w->Tally.ids, i, sizeof(int32_t));
        if (id) h = PUT_OFF_MIX(h, *id);
    }
    return h;
}

// Targets edited by many guns, some gone, a singleton gathered into, events
static void did(const purr_world *w)
{
    int with_health = 0, with_armor = 0, gone = 0;
    for (int i = 0; i < 48; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        if (!purr_entity_alive(&w->entities, slot)) {
            gone++;
            continue;
        }
        if (purr_has_Health(w, slot)) {
            const Health health = purr_get_Health(w, slot);
            PURR_CHECK(health.hits != 0 && health.value != 1000);
            with_health++;
        }
        if (purr_has_Armor(w, slot)) {
            PURR_CHECK(purr_get_Armor(w, slot).dents != 0);
            with_armor++;
        }
    }
    PURR_CHECK(gone == 6 && with_health == 36 && with_armor == 30);
    const Mark mark = purr_get_Mark(w, w->Board.last);
    PURR_CHECK(mark.steps == 0 && mark.value == 0); // No gun has the last one as its mate
    PURR_CHECK(w->Tally.shots == 6000 * PUT_OFF_TICKS && w->Tally.heat != 0.0f && purr_list_count(w->Tally.ids) == 15 * PUT_OFF_TICKS);
    PURR_CHECK(purr_list_count(w->Log.seen) == 60 * PUT_OFF_TICKS);
}

static const put_off_game game = {.word = "putoff", .same = same, .left = left, .did = did};

PURR_TEST(world_writes_put_off_on_threads_are_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // Each of the 3000 guns logs at least Shoot's first Edit, Burn's, and Count's three statements, each tick
    PURR_CHECK(logged >= (uint32_t)PUT_OFF_TICKS_ON_THREADS * 3000u * 5u);
#else
    (void)logged;
#endif
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(world_writes_put_off_on_the_pool_are_one_threads)
{
    put_off_pool(&game);
}
#endif
