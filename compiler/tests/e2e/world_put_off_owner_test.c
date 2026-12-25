// Statements put off until a system's entities are done, which hand the
// row's own component to code that asks whose it is (world_put_off_owner.purr):
// the world on threads, where they run from the log, is one thread's, where
// they run in place, and the rows' in order (put_off_test.h).

#include "put_off_test.h"

enum { GUNS = 2000, LEADS = 21, SCOUTS = 33 };

static bool same(const purr_world *a, const purr_world *b)
{
    return memcmp(&a->Tally, &b->Tally, sizeof a->Tally) == 0;
}

// The targets' Health and the singleton
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int i = 0; i < 16; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        const bool has = purr_entity_alive(&w->entities, slot) && purr_has_Health(w, slot);
        h = PUT_OFF_MIX(h, has);
        if (!has) continue;
        const Health health = purr_get_Health(w, slot);
        h = PUT_OFF_MIX(h, health.value);
        h = PUT_OFF_MIX(h, health.was);
        h = PUT_OFF_MIX(h, health.hits);
        h = PUT_OFF_MIX(h, health.last);
        h = PUT_OFF_MIX(h, health.teller);
        h = PUT_OFF_MIX(h, health.placed);
        h = PUT_OFF_MIX(h, health.beside);
    }
    h = PUT_OFF_MIX(h, w->Tally.value);
    h = PUT_OFF_MIX(h, w->Tally.marks);
    h = PUT_OFF_MIX(h, w->Tally.heat);
    return PUT_OFF_MIX(h, w->Tally.last);
}

// Every target's last marker and teller is the last of the query's rows that names it: a gun that has Lead and
// that target, which the entity a row runs for (one with Scout) never is. The singleton's is the last gun there is.
static void did(const purr_world *w)
{
    int with_health = 0, gone = 0;
    for (int i = 0; i < 16; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        if (!purr_entity_alive(&w->entities, slot)) {
            gone++;
            continue;
        }
        if (!purr_has_Health(w, slot)) continue;
        with_health++;
        const Health health = purr_get_Health(w, slot);
        PURR_CHECK(health.value != 1000 + i && health.was != 0 && health.hits != 0);
        PURR_CHECK(purr_entity_alive(&w->entities, health.last) && purr_has_Lead(w, health.last));
        PURR_CHECK(purr_entity_equal(purr_get_Gun(w, health.last).target, slot));
        PURR_CHECK(purr_entity_equal(health.teller, health.last));
        PURR_CHECK(purr_entity_equal(health.placed, slot));
        PURR_CHECK(purr_entity_equal(health.beside, w->Board.slots.at[(i + 2) % 16]));
    }
    PURR_CHECK(gone == 2 && with_health == 12);
    PURR_CHECK(purr_entity_alive(&w->entities, w->Tally.last) && purr_get_Gun(w, w->Tally.last).id == GUNS - 1);
    PURR_CHECK(w->Tally.value != 0 && w->Tally.marks != 0 && w->Tally.heat != 0.0f);
}

static const put_off_game game = {.word = "putoffowner", .same = same, .left = left, .did = did};

PURR_TEST(put_off_statements_handed_a_rows_component_are_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // An entry for each put-off statement of each row: Owner's, Through's, Method's and Read's one, Sum's three, and
    // one for each of the query's rows of each entity Rows runs for
    PURR_CHECK(logged == (uint32_t)PUT_OFF_TICKS_ON_THREADS * (uint32_t)(4 * GUNS + 3 * GUNS + SCOUTS * LEADS));
#else
    (void)logged;
#endif
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(put_off_statements_handed_a_rows_component_on_the_pool_are_one_threads)
{
    put_off_pool(&game);
}
#endif
