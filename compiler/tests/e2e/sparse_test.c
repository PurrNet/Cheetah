#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Main is slot 0; Setup spawns the stunned rock, the rock, the wet body and
// the body stunned through Add, in that order.
static purr_entity STUNNED_ROCK;
static purr_entity ROCK;
static purr_entity WET;
static purr_entity ADDED;

static void ticks(const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&world);
}

PURR_TEST(sparse_components_come_and_go_in_place)
{
    purr_world_init(&world, 1.0f);
    STUNNED_ROCK = purr_entity_in_slot(&world.entities, 1);
    ROCK = purr_entity_in_slot(&world.entities, 2);
    WET = purr_entity_in_slot(&world.entities, 3);
    ADDED = purr_entity_in_slot(&world.entities, 4);
    // Both rocks are one archetype (Body, Rock): Stunned and Burning are rows' own
    PURR_CHECK(purr_world_entity_count(&world) == 5);
    PURR_CHECK(purr_has_Stunned(&world, STUNNED_ROCK) && !purr_has_Stunned(&world, ROCK));
    PURR_CHECK(purr_has_Stunned(&world, ADDED) && purr_get_Stunned(&world, ADDED).left == 1);
    PURR_CHECK(purr_get_Stunned(&world, STUNNED_ROCK).left == 2);
    PURR_CHECK(strcmp(purr_text_read(&world.heap, purr_get_Stunned(&world, STUNNED_ROCK).by).ptr, "setup") == 0);
    PURR_CHECK(!purr_has_Burning(&world, ROCK) && !purr_has_Burning(&world, STUNNED_ROCK));
    const uint64_t fresh = purr_world_hash(&world);

    // Tick 0: the stunned ones count down (one recovers), the others step; nothing burns yet
    ticks(1);
    PURR_CHECK(purr_get_Stunned(&world, STUNNED_ROCK).left == 1 && purr_get_Body(&world, STUNNED_ROCK).steps == 0);
    PURR_CHECK(!purr_has_Stunned(&world, ADDED) && purr_get_Body(&world, ADDED).hits == 1);
    PURR_CHECK(purr_get_Body(&world, ROCK).steps == 1 && purr_get_Body(&world, WET).steps == 1);
    PURR_CHECK(!purr_has_Burning(&world, ROCK));

    // Tick 1: the rocks catch fire; the last stunned one recovers
    ticks(1);
    PURR_CHECK(purr_has_Burning(&world, ROCK) && purr_has_Burning(&world, STUNNED_ROCK));
    PURR_CHECK(!purr_has_Stunned(&world, STUNNED_ROCK) && purr_get_Body(&world, STUNNED_ROCK).hits == 2);
    PURR_CHECK(purr_get_Body(&world, ADDED).steps == 1);

    // Tick 2: fires go out; the wet body slips, its text new
    ticks(1);
    PURR_CHECK(!purr_has_Burning(&world, ROCK));
    PURR_CHECK(purr_has_Stunned(&world, WET));
    PURR_CHECK(strcmp(purr_text_read(&world.heap, purr_get_Stunned(&world, WET).by).ptr, "slip 2") == 0);
    PURR_CHECK(purr_get_Body(&world, WET).steps == 3);

    // Tick 3: it recovers, and its text goes with it
    ticks(1);
    PURR_CHECK(!purr_has_Stunned(&world, WET) && purr_get_Stunned(&world, WET).left == 0);
    PURR_CHECK(purr_set_Stunned(&world, WET, (Stunned){.left = 5}) == false); // Not there to set

    // Everything in place: the same entities as at the start, in the same archetypes
    PURR_CHECK(purr_world_entity_count(&world) == 5);
    PURR_CHECK(purr_world_hash(&world) != fresh);
    purr_world_free(&world);
}

// Setting a sparse component through the host's API only works where the row has it.
PURR_TEST(sparse_set_and_get_follow_presence)
{
    purr_world_init(&world, 1.0f);
    STUNNED_ROCK = purr_entity_in_slot(&world.entities, 1);
    ROCK = purr_entity_in_slot(&world.entities, 2);
    WET = purr_entity_in_slot(&world.entities, 3);
    ADDED = purr_entity_in_slot(&world.entities, 4);
    PURR_CHECK(purr_set_Stunned(&world, ROCK, (Stunned){.left = 9}) == false);
    PURR_CHECK(purr_get_Stunned(&world, ROCK).left == 0);
    PURR_CHECK(purr_set_Stunned(&world, STUNNED_ROCK, (Stunned){.left = 9, .by = purr_get_Stunned(&world, STUNNED_ROCK).by}));
    PURR_CHECK(purr_get_Stunned(&world, STUNNED_ROCK).left == 9);
    purr_world_free(&world);
}
