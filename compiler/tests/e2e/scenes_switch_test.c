#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(scenes_switch_unloads_the_loaded_scenes_and_loads_one)
{
    purr_world_init(&world, 1.0f);
    PURR_CHECK(world.Stats.mains == 1);
    PURR_CHECK(purr_world_entity_count(&world) == 1);
    purr_world_tick(&world);
    PURR_CHECK(world.Stats.huds == 1);
    PURR_CHECK(purr_world_entity_count(&world) == 3); // Main, the HUD a function loaded, and the wall

    // A function's switch: Main and the HUD go, the arena loads with its props, and the wall stays
    purr_world_tick(&world);
    PURR_CHECK(world.Stats.arenas == 1 && world.Stats.round == 1);
    PURR_CHECK(world.Stats.hudsGone == 1);
    PURR_CHECK(world.Stats.mains == 1); // Never without a scene, so Main didn't come back
    PURR_CHECK(purr_world_entity_count(&world) == 4);

    // A HUD loaded earlier in the tick goes with the first arena
    purr_world_tick(&world);
    PURR_CHECK(world.Stats.arenas == 2 && world.Stats.round == 2);
    PURR_CHECK(world.Stats.huds == 2 && world.Stats.hudsGone == 2);
    PURR_CHECK(world.Stats.propsGone == 2);
    PURR_CHECK(world.Stats.mains == 1);
    PURR_CHECK(purr_world_entity_count(&world) == 4);

    // A function's unload of the last scene: Main loads again
    purr_world_tick(&world);
    PURR_CHECK(world.Stats.propsGone == 4);
    PURR_CHECK(world.Stats.mains == 2);
    PURR_CHECK(purr_world_entity_count(&world) == 2); // Main and the wall
}

PURR_TEST(scenes_switch_is_the_same_from_a_snapshot)
{
    purr_world a = {0}, b = {0};
    purr_world_init(&a, 1.0f);
    purr_world_tick(&a);
    purr_world_tick(&a);
    purr_world_copy(&b, &a);
    purr_world_tick(&a);
    purr_world_tick(&b);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(b.Stats.arenas == 2 && purr_world_entity_count(&b) == 4);
    purr_world_free(&a);
    purr_world_free(&b);
}

PURR_TEST(scenes_switch_reuses_slots_across_two_thousand_arenas)
{
    purr_world match = {0}, copy = {0};
    purr_world_init(&match, 1.0f / 60.0f);
    purr_world_tick(&match); // One permanent wall, outside the switching scenes.
    for (int cycle = 1; cycle <= 1000; cycle++) {
        match.Stats.step = 1; // Replay the switch/switch/unload sequence in the same world.
        purr_world_tick(&match);
        PURR_REQUIRE(purr_world_entity_count(&match) == 4);
        purr_world_copy(&copy, &match);
        for (int step = 0; step < 2; step++) {
            purr_world_tick(&match);
            purr_world_tick(&copy);
            PURR_REQUIRE(purr_world_hash(&match) == purr_world_hash(&copy));
        }
        PURR_REQUIRE(purr_world_entity_count(&match) == 2);
        PURR_REQUIRE(match.Stats.mains == cycle + 1);
        PURR_REQUIRE(match.Stats.arenas == 2 * cycle);
        PURR_REQUIRE(match.Stats.propsGone == 4 * cycle);
        PURR_REQUIRE(match.Stats.hudsGone == cycle + 1);
    }
    purr_world_free(&copy);
    purr_world_free(&match);
}
