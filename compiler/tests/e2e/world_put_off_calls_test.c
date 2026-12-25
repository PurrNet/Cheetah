// Systems whose writes through the World are in functions and methods they
// call, in functions those call, and in the blocks of calls copied into them
// (world_put_off_calls.purr): the world on threads, where the functions'
// second forms log each write, is one thread's, where the same forms make
// them in place, and the rows' in order, where the functions run as they're
// written (put_off_test.h).

#include "put_off_test.h"

enum { GUNS = 2000 };

static bool same(const purr_world *a, const purr_world *b)
{
    return memcmp(&a->Tally, &b->Tally, sizeof a->Tally) == 0;
}

// The targets' Health and Armor, and the singleton
static uint64_t left(const purr_world *w)
{
    uint64_t h = PUT_OFF_SEED;
    for (int i = 0; i < 16; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        const bool alive = purr_entity_alive(&w->entities, slot);
        const bool has_health = alive && purr_has_Health(w, slot), has_armor = alive && purr_has_Armor(w, slot);
        h = PUT_OFF_MIX(h, has_health);
        h = PUT_OFF_MIX(h, has_armor);
        if (has_health) {
            const Health health = purr_get_Health(w, slot);
            h = PUT_OFF_MIX(h, health.value);
            h = PUT_OFF_MIX(h, health.hits);
            h = PUT_OFF_MIX(h, health.last);
        }
        if (has_armor) {
            const Armor armor = purr_get_Armor(w, slot);
            h = PUT_OFF_MIX(h, armor.value);
            h = PUT_OFF_MIX(h, armor.dents);
        }
    }
    h = PUT_OFF_MIX(h, w->Tally.value);
    h = PUT_OFF_MIX(h, w->Tally.count);
    h = PUT_OFF_MIX(h, w->Tally.struck);
    h = PUT_OFF_MIX(h, w->Tally.spent);
    return PUT_OFF_MIX(h, w->Tally.heat);
}

// Every target that has a Health was written by a gun, and every Armor too; the singleton counted every gun; the
// function that rolls sent some of its rolls on, and some rows queued a component by theirs
static void did(const purr_world *w)
{
    int with_health = 0, with_armor = 0, gone = 0;
    for (int i = 0; i < 16; i++) {
        const purr_entity slot = w->Board.slots.at[i];
        if (!purr_entity_alive(&w->entities, slot)) {
            gone++;
            continue;
        }
        if (purr_has_Health(w, slot)) {
            const Health health = purr_get_Health(w, slot);
            PURR_CHECK(health.value != 1000 + i && health.hits != 0 && health.last >= 0 && health.last < GUNS);
            with_health++;
        }
        if (purr_has_Armor(w, slot)) {
            const Armor armor = purr_get_Armor(w, slot);
            PURR_CHECK(armor.value != i && armor.dents != 0);
            with_armor++;
        }
    }
    PURR_CHECK(gone == 2 && with_health == 12 && with_armor == 10);
    PURR_CHECK(w->Tally.count == GUNS * PUT_OFF_TICKS && w->Tally.value != 0 && w->Tally.heat != 0.0f);
    PURR_CHECK(w->Tally.struck > GUNS && w->Tally.spent > 20 && w->Tally.spent < GUNS);
}

static const put_off_game game = {.word = "putoffcalls", .same = same, .left = left, .did = did};

PURR_TEST(world_writes_in_functions_put_off_on_threads_are_one_threads)
{
    const uint32_t logged = put_off_fakes(&game);
#ifndef PURR_PUT_OFF_IN_ORDER
    // An entry for each write each row comes to, whatever function it's in, and for each statement of Mixed's
    // that changes its singleton. By system, a tick:
    const uint32_t direct = GUNS;                      // Hit
    const uint32_t deep = GUNS * 4u + 1200u;           // Volley's three Hits and its Set; a Hit more where `done` is even (id % 5 of 0, 2, 4)
    const uint32_t methods = GUNS * 2u;                // Fire, Cool
    const uint32_t again = 2u * (667u + 2u * 667u + 3u * 666u); // Spread: a Hit and an Edit a level, id % 3 + 1 levels
    const uint32_t leaves = (GUNS - 667u) + 41u * 40u; // Careful where id % 3 isn't 0; Charge where id % 50 is 40 at most
    // Twice's block twice; Stamp's two, and its block's Hit and Set; Never's none; Echo's block twice; Seal's Stamp and Hit
    const uint32_t blocks = GUNS * (2u + 4u + 0u + 2u + 3u);
    const uint32_t mixed = GUNS * 6u;                  // Two of its own, Hit, and three of its singleton
    const uint32_t rolls = GUNS;                       // Lucky
    PURR_CHECK(logged == (uint32_t)PUT_OFF_TICKS_ON_THREADS * (direct + deep + methods + again + leaves + blocks + mixed + rolls));
#else
    (void)logged;
#endif
}

#ifdef PURR_PUT_OFF_THREADS
PURR_TEST(world_writes_in_functions_put_off_on_the_pool_are_one_threads)
{
    put_off_pool(&game);
}
#endif
