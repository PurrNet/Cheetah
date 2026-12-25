// Loops over what `FindAll<T>()` finds, in methods other code calls and across waits, as the C# front end lowers
// them (compiler/csharp/tests/identity-found-waits, whose expected Purr this game is), run. A method that loops is
// handed the query by the method the simulation runs; a loop that waits goes over the entities it kept as it
// started, each asked for again through the World when the loop comes to it. A tick is a tenth of a second and
// `age` counts them, so a stamp is the tick the code ran in.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_entity FOE[5], SCOUT, SWEEPER, HERALD, FINDER, LOOKOUT, SQUINT; // As the scene's Setup spawns them: the foes of rank 1 to 4

static void start(void)
{
    purr_world_init(&world, 0.1f);
    for (uint32_t i = 1; i <= 4; i++) FOE[i] = purr_entity_in_slot(&world.entities, i);
    SCOUT = purr_entity_in_slot(&world.entities, 5);
    SWEEPER = purr_entity_in_slot(&world.entities, 6);
    HERALD = purr_entity_in_slot(&world.entities, 7);
    FINDER = purr_entity_in_slot(&world.entities, 8);
    LOOKOUT = purr_entity_in_slot(&world.entities, 9);
    SQUINT = purr_entity_in_slot(&world.entities, 10);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Sweeper sweeper(void)
{
    return purr_get_Sweeper(&world, SWEEPER);
}

static Scout scout(void)
{
    return purr_get_Scout(&world, SCOUT);
}

static Herald herald(void)
{
    return purr_get_Herald(&world, HERALD);
}

static Finder finder(void)
{
    return purr_get_Finder(&world, FINDER);
}

static Foe foe(int rank)
{
    return purr_get_Foe(&world, FOE[rank]);
}

// The sweeper's list of numbers, by place
static int32_t kept(int at)
{
    return *(const int32_t *)purr_list_at(sweeper().kept, at, sizeof(int32_t));
}

// The foe the sweeper makes in its second tick, wherever it was put: the slot the third foe left, or a new one
static purr_entity late(void)
{
    for (uint32_t i = 1; i <= 11; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_entity_alive(&world.entities, e) && purr_has_Foe(&world, e) && purr_get_Foe(&world, e).rank == 9) return e;
    }
    return (purr_entity){0};
}

// `foreach (var foe in FindAll<Foe>()) { ...; yield return null; }`: one foe a tick, of the four there were when the
// loop started. The third destroyed itself in the first tick, and is `null` when the loop comes to it; the one made
// in the second tick is not in the loop, whatever slot it was given.
PURR_TEST(identity_found_waits_a_loop_that_waits_goes_over_the_foes_it_started_with)
{
    start();
    PURR_REQUIRE(purr_has_Foe(&world, FOE[1]) && purr_has_Foe(&world, FOE[4]) && purr_has_Sweeper(&world, SWEEPER));
    ticks(1); // Sweep runs to its first `yield` inside Update
    PURR_CHECK(sweeper().swept == 1 && foe(1).hp == 9 && foe(2).hp == 10);
    PURR_CHECK(!purr_entity_alive(&world.entities, FOE[3]));
    ticks(1);
    PURR_CHECK(sweeper().swept == 2 && foe(2).hp == 9 && sweeper().gone == 0);
    const purr_entity made = late();
    PURR_REQUIRE(!purr_entity_is_null(made) && !purr_entity_equal(made, FOE[3]));
    ticks(1); // The third is gone: `continue`, and the fourth in the same tick
    PURR_CHECK(sweeper().swept == 3 && sweeper().gone == 1 && foe(4).hp == 9 && sweeper().sweptAt == 0);
    ticks(1);
    PURR_CHECK(sweeper().swept == 3 && sweeper().sweptAt == 4);
    ticks(6);
    PURR_CHECK(sweeper().swept == 3 && sweeper().gone == 1 && sweeper().sweptAt == 4);
    PURR_CHECK(purr_get_Foe(&world, made).hp == 10 && purr_get_Foe(&world, made).struck == 0);
    PURR_CHECK(foe(1).hp == 9 && foe(2).hp == 9 && foe(4).hp == 9);
    purr_world_free(&world);
}

// A chain's loop that waits tests each foe when the loop comes to it, as LINQ does: `f != null && f.rank >= 2`
// passes the second and the fourth, and the third, gone by then, fails its `!= null`.
PURR_TEST(identity_found_waits_a_chains_loop_tests_each_foe_as_it_comes_to_it)
{
    start();
    ticks(1);
    PURR_CHECK(sweeper().weakHit == 1 && foe(1).struck == 0 && foe(2).struck == 1 && foe(4).struck == 0);
    ticks(1);
    PURR_CHECK(sweeper().weakHit == 2 && foe(4).struck == 1 && sweeper().weakAt == 0);
    ticks(1);
    PURR_CHECK(sweeper().weakHit == 2 && sweeper().weakAt == 3);
    ticks(5);
    PURR_CHECK(sweeper().weakHit == 2 && foe(1).struck == 0 && foe(2).struck == 1 && foe(4).struck == 1);
    purr_world_free(&world);
}

// A sorted list from a method the coroutine calls: 4, 3, 2, 1 as the loop starts, the 3 gone when the loop comes
// to it.
PURR_TEST(identity_found_waits_a_sorted_list_is_made_by_a_method_the_coroutine_calls)
{
    start();
    ticks(1);
    PURR_CHECK(sweeper().order == 4);
    ticks(1);
    PURR_CHECK(sweeper().order == 42);
    ticks(1);
    PURR_CHECK(sweeper().order == 421 && sweeper().orderAt == 0);
    ticks(1);
    PURR_CHECK(sweeper().order == 421 && sweeper().orderAt == 4);
    purr_world_free(&world);
}

// A coroutine that sorts, as a method does: the chain its loop goes over is a list sorted by rank as the loop starts
// in the first tick (1, 2, 3, 4), the 3 gone when the loop comes to it, so the loop ends in the fourth tick; the
// object's list sorted then (2, 5, 1 to 1, 2, 5), and after a wait sorted the other way by a comparison that reads the
// object's field (5, 2, 1), with a list of its own (1, 2, 3) and a chain made into a list (1, 2, 5) in the fifth.
PURR_TEST(identity_found_waits_a_coroutine_sorts)
{
    start();
    ticks(1);
    PURR_CHECK(sweeper().rising == 1);
    ticks(2);
    PURR_CHECK(sweeper().rising == 124 && sweeper().risingAt == 0);
    ticks(1);
    PURR_CHECK(sweeper().risingAt == 4 && sweeper().firsts == 1 && purr_list_count(sweeper().kept) == 3);
    PURR_CHECK(kept(0) == 1 && kept(1) == 2 && kept(2) == 5);
    ticks(1);
    PURR_CHECK(sweeper().firsts == 1515 && sweeper().sortedAt == 5);
    PURR_CHECK(kept(0) == 5 && kept(1) == 2 && kept(2) == 1);
    purr_world_free(&world);
}

// A loop that doesn't wait reads the rows where they are, in a coroutine, in a method other code calls, in a chain
// in one and in a property's `get`: each sees the foes of the tick it runs in.
PURR_TEST(identity_found_waits_a_loop_that_does_not_wait_reads_the_foes_of_its_tick)
{
    start();
    ticks(1); // Ranks 1 to 4
    PURR_CHECK(sweeper().helped == 3 && !sweeper().strong);
    PURR_CHECK(scout().above == 2 && scout().most == 4 && scout().strong == 2);
    ticks(1); // The third is gone
    PURR_CHECK(sweeper().helped == 2 && !sweeper().strong);
    PURR_CHECK(scout().above == 1 && scout().most == 4 && scout().strong == 1);
    PURR_CHECK(sweeper().counted == 0);
    ticks(1); // ...and a 9 was made. Tally started: its loop ran inside Update
    PURR_CHECK(sweeper().helped == 3 && sweeper().strong);
    PURR_CHECK(scout().above == 2 && scout().most == 90 && scout().strong == 2);
    PURR_CHECK(sweeper().counted == 4 && sweeper().total == 16);
    ticks(1);
    PURR_CHECK(sweeper().counted == 4 && sweeper().total == 116);
    purr_world_free(&world);
}

// Another object's methods that loop, called through a reference: one reads that object (`most` is the 90 its own
// Update found earlier in the tick, and all four foes are below it), one changes it (two foes above 3).
PURR_TEST(identity_found_waits_another_objects_method_that_loops_is_handed_the_foes_too)
{
    start();
    ticks(2);
    PURR_CHECK(sweeper().told == 0 && scout().marks == 0);
    ticks(1);
    PURR_CHECK(sweeper().told == 904 && scout().marks == 2);
    ticks(3);
    PURR_CHECK(sweeper().told == 904 && scout().marks == 2);
    purr_world_free(&world);
}

// A `Start` that is a coroutine: its loop keeps the four foes there are as it starts, and comes to one every 0.2 s.
// The method it asks for with `Invoke` loops over the foes of the tick it runs in.
PURR_TEST(identity_found_waits_a_start_that_waits_and_an_invoked_method_loop_too)
{
    start();
    PURR_REQUIRE(purr_has_Herald(&world, HERALD));
    // Start ran to its first `yield` as the scene was made, before the first tick, whose clock it waits by
    PURR_CHECK(herald().called == 1 && herald().last == 1 && herald().later == 0);
    ticks(2);
    PURR_CHECK(herald().called == 1 && herald().last == 1);
    ticks(1);
    PURR_CHECK(herald().called == 2 && herald().last == 2 && herald().later == 0);
    ticks(1); // Later, 0.3 s on: the foes of ranks 1, 2, 4 and 9
    PURR_CHECK(herald().later == 16);
    ticks(1); // The third is gone: counted, and `last` stays
    PURR_CHECK(herald().called == 3 && herald().last == 2);
    ticks(2);
    PURR_CHECK(herald().called == 4 && herald().last == 4);
    ticks(2);
    PURR_CHECK(herald().called == 4 && herald().last == 104 && herald().later == 16);
    purr_world_free(&world);
}

// Unity's own spelling, `FindObjectsOfType<Foe>()` and `FindObjectsByType<Foe>(...)`, finds what `FindAll<Foe>()`
// does: a loop and a chain read the foes of their tick with no array made, a method other code calls is handed
// them, and a loop that waits goes over the foes there were as it started.
PURR_TEST(identity_found_waits_unitys_own_spelling_finds_the_same_foes)
{
    start();
    PURR_REQUIRE(purr_has_Finder(&world, FINDER));
    // Start's coroutine ran to its first `yield` as the scene was made
    PURR_CHECK(finder().swept == 1 && foe(1).seen == 100 && foe(2).seen == 0);
    ticks(1); // The four foes, of ranks 1 to 4; the loop that waits counts its tick from this one
    Finder f = finder();
    PURR_CHECK(f.total == 10 && f.looked == 4 && f.strong == 2 && f.count == 4 && !f.nine && f.above == 3 && f.ends == 14 && f.listed == 10);
    PURR_CHECK(f.swept == 1 && foe(1).seen == 101 && foe(2).seen == 1 && foe(4).seen == 1);
    ticks(1); // The third destroyed itself: ranks 1, 2 and 4
    f = finder();
    PURR_CHECK(f.total == 7 && f.looked == 7 && f.strong == 1 && f.count == 3 && !f.nine && f.above == 2 && f.ends == 14 && f.listed == 7);
    PURR_CHECK(f.swept == 2 && f.gone == 0 && foe(2).seen == 102 && foe(4).seen == 2);
    ticks(1); // And the one the sweeper made, of rank 9, which the loop that waits never comes to
    f = finder();
    PURR_CHECK(f.total == 16 && f.looked == 11 && f.strong == 2 && f.count == 4 && f.nine && f.above == 3 && f.ends == 19 && f.listed == 16);
    PURR_CHECK(f.swept == 3 && f.gone == 1 && foe(4).seen == 103 && f.sweptAt == 0);
    ticks(1);
    PURR_CHECK(finder().swept == 3 && finder().sweptAt == 4);
    ticks(2);
    f = finder();
    PURR_CHECK(f.swept == 3 && f.gone == 1 && f.sweptAt == 4 && f.looked == 23);
    PURR_CHECK(purr_get_Foe(&world, late()).seen == 4 && foe(1).seen == 106);
    purr_world_free(&world);
}

// `IEnumerator Look() { yield return null; foreach (var foe in FindAll<Foe>()) ... }` and `Glance()`, which waits
// `new WaitForFixedUpdate()` first and counts `FindObjectsOfType<Foe>()`, started in the lookout's fourth tick: their
// calls hand them no query, and once they have waited they go over the foes of the tick they go on in, the one the
// sweeper made among them (ranks 1, 2, 4 and 9). The squint's, whose first statement is no wait purrc is sure of, are
// handed their query and find the same.
PURR_TEST(identity_found_waits_a_coroutine_that_waits_first_finds_the_foes_once_it_has_waited)
{
    start();
    PURR_REQUIRE(purr_has_Lookout(&world, LOOKOUT));
    ticks(4); // Look starts, and waits at once
    PURR_CHECK(purr_get_Lookout(&world, LOOKOUT).age == 4 && purr_get_Lookout(&world, LOOKOUT).seen == 0 && purr_get_Lookout(&world, LOOKOUT).glanced == 0);
    ticks(1);
    const Lookout l = purr_get_Lookout(&world, LOOKOUT);
    PURR_CHECK(l.seen == 16 && l.seenAt == 5 && l.glanced == 4);
    ticks(2);
    PURR_CHECK(purr_get_Lookout(&world, LOOKOUT).seen == 16);
    // The squint's, started in its first tick: `Count` went on in the second, after that tick's changes, the sweeper's
    // foe among them (1, 2, 4 and 9); `Peer` waited 0.2 seconds, two ticks
    const Squint s = purr_get_Squint(&world, SQUINT);
    PURR_CHECK(s.counted == 4 && s.peered == 16);
    purr_world_free(&world);
}
