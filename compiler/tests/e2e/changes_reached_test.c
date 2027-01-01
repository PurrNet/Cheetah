// Whose entities a change in a function reaches (changes_reached.purr): each way its entity gets there, one a match

#include <stdint.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static void play(const int act, const int ticks)
{
    purr_world_init(&world, 1.0f / 30.0f);
    world.Game.act = act;
    for (int i = 0; i < ticks; i++) purr_world_tick(&world);
}

// How many have `of`, and how many of those are marked
#define COUNT(of, marked, all, with)                                                    \
    do {                                                                                \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                     \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);              \
            if (!purr_has_##of(&world, e)) continue;                                    \
            all++;                                                                      \
            with += purr_has_##marked(&world, e);                                       \
        }                                                                               \
    } while (0)

#define CASE(name, act, of, marked, before, after)                                      \
    PURR_TEST(name)                                                                     \
    {                                                                                   \
        for (int turn = 0; turn < 2; turn++) { /* Not in a match that plays another */  \
            int all = 0, with = 0;                                                      \
            play(turn ? act : -1, 5);                                                   \
            COUNT(of, marked, all, with);                                               \
            PURR_CHECK(all == ((act) >= 14 ? turn : 1) && with == (turn ? after : before)); \
            purr_world_free(&world);                                                    \
        }                                                                               \
    }

CASE(any_out_of_a_list, 0, OfList, MarkedList, 0, 1)
CASE(any_from_a_field, 1, OfField, MarkedField, 0, 1)
CASE(any_of_a_row, 2, OfRow, MarkedRow, 0, 1)
CASE(any_by_a_lookup, 3, OfLookup, MarkedLookup, 0, 1)
CASE(any_that_a_function_gives, 4, OfReturned, MarkedReturned, 0, 1)
CASE(any_in_an_event, 5, OfEvent, MarkedEvent, 0, 1)
CASE(any_in_a_command, 6, OfCommand, MarkedCommand, 0, 1)
CASE(any_of_two, 7, OfEither, MarkedEither, 0, 1)
CASE(any_in_a_local_that_changes, 8, OfChanged, MarkedChanged, 0, 1)
CASE(any_where_one_call_of_two_is, 9, OfSeveral, MarkedSeveral, 0, 1)
CASE(any_where_it_calls_itself, 10, OfTurned, MarkedTurned, 0, 1)
CASE(any_in_a_task, 11, OfTask, MarkedTask, 0, 1)
CASE(any_through_two, 12, OfTwo, MarkedTwo, 0, 1)
CASE(any_taken_from, 13, OfStripped, Worn, 1, 0)
CASE(any_of_a_prefab_value, 14, OfPrefab, MarkedPrefab, 0, 1)
CASE(any_loaded, 15, Yard, MarkedScene, 0, 1)

PURR_TEST(any_through_a_value)
{
    static purr_local local;
    static purr_views views;
    static purr_devices devices;
    purr_world_init(&world, 1.0f / 30.0f);
    for (int frame = 1; frame <= 3; frame++) {
        purr_world_tick(&world);
        purr_views_begin(&views, &devices);
        purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Seen.marked == (frame > 1)); // By the second, and it sees so itself
    }
    purr_world_free(&world);
}

// Those that are followed are all marked in a match of their own ways
#define MARKED(of, marked, want)                                                        \
    do {                                                                                \
        int all = 0, with = 0;                                                          \
        COUNT(of, marked, all, with);                                                   \
        PURR_CHECK(all == want && with == want);                                        \
    } while (0)

PURR_TEST(followed_ones_are_marked)
{
    play(-1, 5);
    MARKED(OfThis, MarkedThis, 2);
    MARKED(OfBorn, MarkedBorn, 1);
    MARKED(OfHeard, MarkedHeard, 1);
    MARKED(OfMade, MarkedMade, 1);
    MARKED(OfHeld, MarkedHeld, 1);
    MARKED(OfNamed, MarkedNamed, 1);
    MARKED(OfPicked, MarkedPicked, 1);
    MARKED(OfGiven, MarkedGiven, 1);
    MARKED(OfMethod, MarkedMethod, 1);
    MARKED(OfUsed, MarkedUsed, 1);
    MARKED(OfUsed, Extra, 1);
    int all = 0, with = 0;
    COUNT(OfBare, Coat, all, with);
    PURR_CHECK(all == 1 && with == 0);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_MarkedThis(&world, e)) PURR_CHECK(purr_get_MarkedThis(&world, e).from == (purr_has_Extra(&world, e) ? 2 : 1));
        // One is where what it's under has it, whichever way it got there
        if (purr_has_Load(&world, e)) PURR_CHECK(purr_get_Load(&world, e).at.x == 6.0f);
        if (purr_has_Cargo(&world, e)) PURR_CHECK(purr_get_Cargo(&world, e).at.x == 51.0f);
    }
    purr_world_free(&world);
}

// ...and so are a query's rows, whatever else changes them in the same tick
PURR_TEST(rows_are_marked)
{
    play(-1, 5);
    MARKED(OfRows, MarkedRows, 2);
    MARKED(OfAway, MarkedAway, 1);
    MARKED(OfPassed, MarkedPassed, 1);
    MARKED(OfSaid, MarkedSaid, 1);
    MARKED(OfBoth, Left, 1);
    MARKED(OfBoth, Right, 1);
    MARKED(StepThree, StepTwo, 1);
    MARKED(StepThree, StepOne, 1);
    MARKED(Spot, MarkedSpot, 1);
    int all = 0, with = 0;
    COUNT(MarkedShed, OfShed, all, with); // Marked in the tick that took it
    PURR_CHECK(all == 2 && with == 0);
    all = with = 0;
    COUNT(StepThree, OfSteps, all, with);
    PURR_CHECK(all == 1 && with == 0);
    all = with = 0;
    COUNT(OfCoated, Coated, all, with);
    PURR_CHECK(all == 1 && with == 0);
    all = with = 0;
    COUNT(OfSpot, MarkedSpot, all, with);
    PURR_CHECK(all == 2 && with == 1);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Nested(&world, e)) PURR_CHECK(purr_get_Nested(&world, e).at.x == 8.0f);
    }
    purr_world_free(&world);
}
