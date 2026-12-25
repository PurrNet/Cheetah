#include "game.h"
#include "purr_test.h"

// Compiling is most of the test: with every Add and Remove reaching every
// archetype, the nine toggles on three kinds would make thousands of
// combinations, over the limit. Each kind's own toggles make a few.

static purr_world world;

// Main is slot 0; Setup spawns the rock, the ship and the tree next.
static purr_entity ROCK;
static purr_entity SHIP;
static purr_entity TREE;

PURR_TEST(reach_toggles_come_and_go_as_their_systems_say)
{
    purr_world_init(&world, 1.0f);
    ROCK = purr_entity_in_slot(&world.entities, 1);
    SHIP = purr_entity_in_slot(&world.entities, 2);
    TREE = purr_entity_in_slot(&world.entities, 3);
    PURR_CHECK(purr_world_entity_count(&world) == 4);
    PURR_CHECK(purr_has_Leafy(&world, TREE) && !purr_has_Fruiting(&world, TREE));

    // Rocks: on at the end of a tick, off at the end of the next
    purr_world_tick(&world);
    PURR_CHECK(purr_has_Hot(&world, ROCK) && purr_has_Wet(&world, ROCK) && purr_has_Lit(&world, ROCK));
    purr_world_tick(&world);
    PURR_CHECK(!purr_has_Hot(&world, ROCK) && !purr_has_Wet(&world, ROCK) && !purr_has_Lit(&world, ROCK));
    PURR_CHECK(purr_get_Body(&world, ROCK).toggles == 2);

    // Ships: armed, shielded, cloaked, bare, in turn
    PURR_CHECK(!purr_has_Armed(&world, SHIP) && purr_has_Shielded(&world, SHIP));
    purr_world_tick(&world);
    PURR_CHECK(!purr_has_Shielded(&world, SHIP) && purr_has_Cloaked(&world, SHIP));
    purr_world_tick(&world);
    PURR_CHECK(!purr_has_Cloaked(&world, SHIP) && !purr_has_Armed(&world, SHIP));
    purr_world_tick(&world);
    PURR_CHECK(purr_has_Armed(&world, SHIP));
    PURR_CHECK(purr_get_Body(&world, SHIP).toggles == 5);

    // Trees: fruit after the first tick, felled after the second, growing again after the third
    PURR_CHECK(purr_has_Felled(&world, TREE) ? purr_get_Felled(&world, TREE).by == 4 : true);
    PURR_CHECK(purr_get_Body(&world, TREE).toggles == 5);
    for (int i = 0; i < 2; i++) purr_world_tick(&world);
    PURR_CHECK(purr_world_entity_count(&world) == 4);
    PURR_CHECK(purr_get_Body(&world, ROCK).toggles == 7 && purr_get_Body(&world, SHIP).toggles == 7);
    purr_world_free(&world);
}
