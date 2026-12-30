// LINQ over entities, as the C# front end lowers it (compiler/csharp/tests/identity-linq-entities, whose expected Purr
// this game is), run. Every number is worked out by hand from the C#.
//
// Four units, in the order they are made: a (team 2, no owner), b (team 1, owned by a), c (team 2, owned by a) and d
// (team 1, owned by b). One roster, whose `units` are a, a missing one, c, b, d and a again, and whose `objects` its
// Start fills with each one's object (a missing one for the missing one). In its second tick it turns c's object off,
// which FindAll<Unit>() passes over from then on, as Unity's search does.
//
// The rows FindAll<Unit>() gives come in the simulation's order: only counts are read of them here.
#include <stddef.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Handles are given as spawns are recorded: the Main scene, then what its Setup spawns
static purr_entity A, B, C, D, ROSTER;

static void start(void)
{
    purr_world_init(&world, 0.1f);
    A = purr_entity_in_slot(&world.entities, 1);
    B = purr_entity_in_slot(&world.entities, 2);
    C = purr_entity_in_slot(&world.entities, 3);
    D = purr_entity_in_slot(&world.entities, 4);
    ROSTER = purr_entity_in_slot(&world.entities, 5);
}

static void ticks(int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

static Roster roster(void)
{
    return purr_get_Roster(&world, ROSTER);
}

static purr_entity entity_at(const purr_list list, const int32_t i)
{
    const purr_entity *at = purr_list_at(list, i, sizeof *at);
    return at ? *at : (purr_entity){0};
}

// The scene is what the test says it is: the roster's objects are its units' entities, the missing one none
PURR_TEST(identity_linq_entities_the_scene)
{
    start();
    PURR_REQUIRE(purr_has_Unit(&world, A) && purr_has_Unit(&world, D) && purr_has_Roster(&world, ROSTER));
    ticks(1);
    const Roster r = roster();
    PURR_REQUIRE(purr_list_count(r.units) == 6 && purr_list_count(r.objects) == 6);
    PURR_CHECK(purr_entity_equal(entity_at(r.objects, 0), A) && purr_entity_equal(entity_at(r.objects, 2), C));
    PURR_CHECK(purr_entity_equal(entity_at(r.objects, 1), (purr_entity){0}));
    PURR_CHECK(purr_entity_equal(purr_get_Unit(&world, D).owner, B));
}

// `new List<Unit>(units) { units[2] }`: the six it has and c again
PURR_TEST(identity_linq_entities_a_copy_with_one_more)
{
    start();
    ticks(1);
    PURR_CHECK(roster().copied == 7 && roster().keyed == 2);
    PURR_CHECK(purr_entity_equal(roster().lastCopied, C));
    PURR_CHECK(purr_list_count(roster().units) == 6);
}

// What FindAll<Unit>()'s rows name, each once: owners null, a, a and b are three (two set), and the objects four,
// then three once c's is off
PURR_TEST(identity_linq_entities_distinct_after_a_select)
{
    start();
    ticks(1);
    Roster r = roster();
    PURR_CHECK(r.ticks == 1);
    PURR_CHECK(r.owners == 3);
    PURR_CHECK(r.ownersSet == 2);
    PURR_CHECK(r.made == 4);
    ticks(2);
    r = roster();
    PURR_CHECK(r.ticks == 3);
    PURR_CHECK(r.owners == 3);    // a's, b's and d's: none, a and b
    PURR_CHECK(r.ownersSet == 2);
    PURR_CHECK(r.made == 3);      // c's object is off, and FindAll<Unit>() passes over it
}

// OfType passes over the missing one and Cast keeps it, in a list of references and in a list of objects
PURR_TEST(identity_linq_entities_of_type_and_cast)
{
    start();
    ticks(1);
    Roster r = roster();
    PURR_CHECK(r.present == 5 && r.listed == 6);
    PURR_CHECK(purr_entity_equal(r.lastPresent, A));
    PURR_CHECK(purr_entity_equal(r.firstListed, A));
    PURR_CHECK(r.presentObjects == 5 && r.listedObjects == 6);
    // The lambda after OfType is handed each object's entity: all five are on, then four
    PURR_CHECK(r.on == 5);
    // Each object's Unit, the missing one none: five
    PURR_CHECK(r.components == 5);
    ticks(2);
    r = roster();
    PURR_CHECK(r.on == 4);
    PURR_CHECK(r.presentObjects == 5 && r.listedObjects == 6);
    PURR_CHECK(r.components == 5); // an object that is off still has its components
}

// Groups of references: by owner (none, a, b: three), by team in the order the first of each comes (2 with three rows,
// 1 with two), and the owner with the most units owned in the list (a: c and b)
PURR_TEST(identity_linq_entities_groups)
{
    start();
    ticks(1);
    const Roster r = roster();
    PURR_CHECK(r.groups == 3);
    PURR_CHECK(r.pairTeam == 1);
    PURR_CHECK(r.groupOrder == 95); // (2 * 3 + 3) * 10 + (1 * 3 + 2)
    PURR_CHECK(purr_entity_equal(r.mostOwned, A));
}
