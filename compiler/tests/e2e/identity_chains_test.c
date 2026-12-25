// LINQ over a list, a list of references and the rows FindAll<T>() finds, and a list's own searches, as the C# front
// end lowers them (compiler/csharp/tests/identity-chains, whose expected Purr this game is), run. Every number is
// worked out by hand from the C#.
//
// Five units, in the order they are made: (hp 3, reach 1.5, team 0), (8, 0.5, 1), (0, 4, 0), (6, 2.5, 1) and
// (8, 3, 0). One squad, whose `units` name the first, the third and the fourth, and whose `scores` are 4, -1, 7, 2
// and 7. Nothing changes a unit's hp, so each tick works out the same, but for what `ready` (false in the first
// tick) stands before.
//
// The rows FindAll<Unit>() gives come in the simulation's order, which is the same on every machine and is not the
// order the units were made in: nothing here rests on it.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity UNIT[5], SQUAD;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    for (int i = 0; i < 5; i++) UNIT[i] = purr_entity_in_slot(&world.entities, (uint32_t)(1 + i));
    SQUAD = purr_entity_in_slot(&world.entities, 6);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Squad squad(void)
{
    return purr_get_Squad(&world, SQUAD);
}

static bool is(purr_entity e, int unit)
{
    return purr_entity_equal(e, UNIT[unit]);
}

// Count and Sum, over a list, a list of references, what a Select gives and a query's rows
PURR_TEST(identity_chains_counts_and_totals)
{
    start();
    PURR_REQUIRE(purr_has_Squad(&world, SQUAD) && purr_has_Unit(&world, UNIT[4]));
    ticks(1);
    const Squad s = squad();
    PURR_CHECK(s.ticks == 1 && !s.ready);
    PURR_CHECK(s.alive == 2);           // Of the three it names, the third unit has no hp
    PURR_CHECK(s.total == 19);          // 4 - 1 + 7 + 2 + 7
    PURR_CHECK(s.doubled == 38);
    PURR_CHECK(s.hpSum == 9);           // 3 + 0 + 6
    PURR_CHECK(s.evens == 2);           // 4 and 2: -1 % 2 is -1
    PURR_CHECK(s.tripled == 3);         // 12, 21 and 21 of 12, -3, 21, 6, 21
    PURR_CHECK(s.unitCount == 5 && s.team0 == 3);
    PURR_CHECK(s.direct == 116);        // 5 scores, the first 4, the last 7, and 100 for there being any
    PURR_CHECK(s.reaches == 11.5f);     // 1.5 + 0.5 + 4 + 2.5 + 3, each sum exact
}

// Any, All, First, Last and Contains: a loop that ends at the row that answers
PURR_TEST(identity_chains_searches)
{
    start();
    ticks(1);
    const Squad s = squad();
    PURR_CHECK(s.anyStrong && !s.allAlive);
    PURR_CHECK(is(s.firstHurt, 0) && is(s.lastAlive, 3));
    PURR_CHECK(s.firstScore == 7 && s.lastScore == 2);
    PURR_CHECK(s.has && s.hasDouble && !s.hasNone);
    PURR_CHECK(s.negative);
}

// The first and the last of a sorted chain: the best row, and of equal keys the first (the last, for Last)
PURR_TEST(identity_chains_the_first_of_a_sorted_chain_is_its_best_row)
{
    start();
    ticks(1);
    const Squad s = squad();
    PURR_CHECK(is(s.weakest, 0));       // Of those with hp: 3, 8, 6, 8
    // 8 twice: the first of the two in the rows' order, as a stable sort leaves it first, and the last of them
    PURR_CHECK(is(s.strongest, 1) || is(s.strongest, 4));
    PURR_CHECK(is(s.lastStrong, 1) || is(s.lastStrong, 4));
    PURR_CHECK(!purr_entity_equal(s.strongest, s.lastStrong));
    PURR_CHECK(s.nearestReach == 0.5f); // What a Select after the sort gives of the best row
    // A list's order is known. By a quarter, 4, -1, 7, 2 and 7 have the keys 1, 0, 1, 0 and 1
    PURR_CHECK(s.tieFirst == -1 && s.tieLast == 7);
    PURR_CHECK(s.tieDown == 4 && s.tieDownLast == 2);
    PURR_CHECK(s.far == 4 && s.farLast == 7); // Every key the largest float, and every key the least int
}

// Min and Max, of ints, floats, longs and doubles
PURR_TEST(identity_chains_least_and_greatest)
{
    start();
    ticks(1);
    const Squad s = squad();
    PURR_CHECK(s.least == 2 && s.most == 7);
    PURR_CHECK(s.reach == 4.0f && s.nearest == 0.5f);
    PURR_CHECK(s.big == 7000000000LL);
    PURR_CHECK(s.wide == -0.5);
}

// A foreach over a chain, and the lists a chain makes where the code asks for one
PURR_TEST(identity_chains_loops_and_lists)
{
    start();
    ticks(1);
    const Squad s = squad();
    PURR_CHECK(s.best == 18);                           // 4 + 7 + 7
    PURR_CHECK(s.strongCount == 3 && s.strongSum == 22); // 8, 6 and 8
    PURR_CHECK(is(s.sortedFirst, 3) && is(s.sortedLast, 2)); // By hp from the most: 6, 3, 0
    PURR_CHECK(s.rankedFirst == -1);
    PURR_CHECK(s.order == 83680);                       // By reach: the hp of 0.5, 1.5, 2.5, 3 and 4
    PURR_CHECK(s.copyCount == 65);                      // The copy has six, the list still five
    PURR_CHECK(s.arrayLength == 4);                     // 4, 7, 2 and 7
    PURR_CHECK(s.hits == 2);                            // The list was made before the loop added to what it read
    PURR_CHECK(purr_list_count(s.scores) == 5);
    // A loop over a chain that changes the rows it finds
    for (int i = 0; i < 5; i++) PURR_CHECK(purr_get_Unit(&world, UNIT[i]).marked == (i == 2));
}

// A chain behind `&&`, `||` and `?:` runs when C# runs it, and one in a method the code calls is that method's loop
PURR_TEST(identity_chains_under_a_test_and_through_a_method)
{
    start();
    ticks(1);
    PURR_CHECK(squad().guarded == 0 && squad().picked == -1 && squad().either == 1); // Not ready: no loop ran
    PURR_CHECK(squad().within == 1);
    PURR_CHECK(squad().above == 3 && squad().over == 18);
    ticks(2);
    const Squad s = squad();
    PURR_CHECK(s.ticks == 3 && s.ready);
    PURR_CHECK(s.guarded == 2);         // The second and the third tick
    PURR_CHECK(s.picked == 3);          // 4, 7 and 7
    PURR_CHECK(s.either == 0);          // Ready, and -1 is no more than 0
    PURR_CHECK(s.within == 2);          // Ready, and every score is over -5: the loop ran and found none under
    PURR_CHECK(s.total == 19 && s.best == 18 && purr_list_count(s.scores) == 5); // Each tick works out the same
}

// A list's own Find, FindLast, FindIndex, Exists, TrueForAll and FindAll
PURR_TEST(identity_chains_a_lists_own_searches)
{
    start();
    ticks(1);
    const Squad s = squad();
    PURR_CHECK(s.found == 7 && s.foundLast == 2);
    PURR_CHECK(s.index == 3 && s.noIndex == -1);
    PURR_CHECK(s.exists && s.every);
    PURR_CHECK(s.bigs == 3);
    PURR_CHECK(is(s.hurt, 2));
}
