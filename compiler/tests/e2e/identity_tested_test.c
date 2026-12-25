// A test of a reference and the read it guards, as the C# front end lowers them to one look
// (compiler/csharp/tests/identity-tested, whose expected Purr this game is), run: each form with the entity there,
// with it gone, and for a reference that names nothing. Every number is worked out by hand from the C#, and holds
// whether the test and the read are one look or two.
//
// A tick is a tenth of a second. The spare is a Mark (worth 9, rank 5); the prey a Mark (worth 4, rank 2) that
// leaves the match at the end of its third tick; the tag a Tag (worth 7, rank 1); the looker names the prey as its
// target, the spare and the tag; the loner names nothing.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity SPARE, PREY, TAG, LOOKER, LONER;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    SPARE = purr_entity_in_slot(&world.entities, 1);
    PREY = purr_entity_in_slot(&world.entities, 2);
    TAG = purr_entity_in_slot(&world.entities, 3);
    LOOKER = purr_entity_in_slot(&world.entities, 4);
    LONER = purr_entity_in_slot(&world.entities, 5);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Looker looker(void)
{
    return purr_get_Looker(&world, LOOKER);
}

static Looker loner(void)
{
    return purr_get_Looker(&world, LONER);
}

// The entity is there: each form reads it
PURR_TEST(identity_tested_a_read_under_its_test_is_the_entitys_where_it_is_there)
{
    start();
    PURR_REQUIRE(purr_has_Mark(&world, SPARE) && purr_has_Mark(&world, PREY) && purr_has_Tag(&world, TAG));
    PURR_REQUIRE(purr_has_Looker(&world, LOOKER) && purr_has_Looker(&world, LONER));
    ticks(2);
    const Looker l = looker();
    PURR_CHECK(l.and == 2);                      // Once a tick: 4 > 3
    PURR_CHECK(l.chain == 1 && l.or == 0);       // 4 > 3 and 2 > 1; there, and 4 is not under 3
    PURR_CHECK(l.choice == 4 && l.turned == 2 && l.maybe == 4);
    PURR_CHECK(l.under == 6);                    // 4, and 2 more
    PURR_CHECK(l.underOne == 4 && l.underBraced == 2 && l.underElse == 6);
    PURR_CHECK(l.guard == 6 && l.guardOne == 2);
    PURR_CHECK(l.guardSecond == 14);             // The spare's 9 + 5
    PURR_CHECK(l.loop == 20);                    // The prey's 4 + 2 and the spare's 9 + 5
    PURR_CHECK(l.then == 6 && l.argued == 4);
    // The forms left as they are
    PURR_CHECK(l.tagged == 7 && l.wrote == 4 && l.after == 6 && l.between == 2);
    PURR_CHECK(l.mixed == 0);                    // 4 is not under 3
    PURR_CHECK(l.beside == 2 && l.stays == 0 && l.staysSum == 6);
    PURR_CHECK(l.either == 1 && l.noisy == 2);   // 4 is not over 100, and 2 is over 1
    PURR_CHECK(l.afterRolls == 8);               // Four times a tick: After's test, Between, Beside and Noisy
    PURR_CHECK(purr_get_Mark(&world, PREY).touched == 2);
}

// The entity is gone: each form gives its other value, and what an `if` held is not run
PURR_TEST(identity_tested_a_read_under_its_test_is_not_made_where_the_entity_is_gone)
{
    start();
    ticks(3);
    PURR_CHECK(looker().and == 3 && looker().afterRolls == 12);
    ticks(1); // The prey left at the end of the third tick
    PURR_REQUIRE(!purr_has_Mark(&world, PREY) && purr_has_Mark(&world, SPARE));
    for (int more = 0; more < 2; more++) {
        const Looker l = looker();
        PURR_CHECK(l.and == 3);                  // No more
        PURR_CHECK(l.chain == 0 && l.or == 1);
        PURR_CHECK(l.choice == -1 && l.turned == -2 && l.maybe == -3);
        PURR_CHECK(l.under == -4);
        PURR_CHECK(l.underOne == -5 && l.underBraced == 2 && l.underElse == -6); // No `else`: as it was left
        PURR_CHECK(l.guard == -7 && l.guardOne == -8 && l.guardSecond == -9);
        PURR_CHECK(l.loop == 14);                // The spare alone
        PURR_CHECK(l.then == -10 && l.argued == -11);
        PURR_CHECK(l.tagged == 7 && l.wrote == -14 && l.after == 6 && l.between == -15);
        PURR_CHECK(l.mixed == 1);                // A read of what is gone gives zeros, where C# throws: 0 is under 3
        PURR_CHECK(l.afterRolls == 12);          // None rolls where the entity is gone
        PURR_CHECK(l.either == 0 && l.noisy == 2); // A rank of zero is not over 1; nothing sets `noisy` again
        PURR_CHECK(l.beside == -16 && l.stays == 1 + more && l.staysSum == 0); // What is gone reads as zeros
        ticks(1);
    }
}

// A reference that names nothing, from the first tick
PURR_TEST(identity_tested_a_reference_that_names_nothing_reads_nothing)
{
    start();
    ticks(2);
    const Looker l = loner();
    PURR_CHECK(l.and == 0 && l.chain == 0 && l.or == 1);
    PURR_CHECK(l.choice == -1 && l.turned == -2 && l.maybe == -3);
    PURR_CHECK(l.under == -4 && l.underOne == -5 && l.underBraced == 0 && l.underElse == -6);
    PURR_CHECK(l.guard == -7 && l.guardOne == -8 && l.guardSecond == -9);
    PURR_CHECK(l.loop == 0 && l.then == -10 && l.argued == -11);
    PURR_CHECK(l.tagged == -13 && l.wrote == -14 && l.after == 0 && l.afterRolls == 0 && l.between == -15);
    PURR_CHECK(l.mixed == 1 && l.beside == -16 && l.stays == 2 && l.staysSum == 0);
    PURR_CHECK(l.either == 0 && l.noisy == 0);
}

// The spare stays: a look that finds its entity finds this tick's values of it
PURR_TEST(identity_tested_a_look_finds_the_values_the_entity_has)
{
    start();
    ticks(1);
    Mark changed = purr_get_Mark(&world, SPARE);
    changed.worth = 1;
    changed.rank = 30;
    PURR_CHECK(purr_set_Mark(&world, SPARE, changed));
    ticks(1);
    PURR_CHECK(looker().guardSecond == 31 && looker().loop == 37);
}
