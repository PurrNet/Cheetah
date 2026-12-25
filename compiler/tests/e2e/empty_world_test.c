#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(empty_world_ticks_with_no_entities)
{
    purr_world_init(&world, 0.5f);
    PURR_CHECK(purr_world_entity_count(&world) == 1); // Only the Main scene
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(purr_world_entity_count(&world) == 1);
    PURR_CHECK(world.Time.tick == 3);
    PURR_CHECK(world.Time.dt == 0.5f);
    PURR_CHECK(world.Time.t == 1.5f); // tick * dt
    PURR_CHECK(world.Time.tickRate == 2);
}

// Time.tickRate is 1 / dt to the nearest: every rate a game can set comes back,
// and a dt no rate fits is 0.
PURR_TEST(empty_world_tick_rate_is_one_over_dt)
{
    for (int rate = 1; rate <= 1000; rate++) {
        purr_world_init(&world, 1.0f / (float)rate);
        PURR_CHECK(world.Time.tickRate == rate && world.Time.t == 0.0f);
        if (world.Time.tickRate != rate) break;
    }
    purr_world_init(&world, 0.3f);
    PURR_CHECK(world.Time.tickRate == 3);
    purr_world_init(&world, 0.0f);
    PURR_CHECK(world.Time.tickRate == 0);
    purr_world_init(&world, -1.0f);
    PURR_CHECK(world.Time.tickRate == 0);
    purr_world_init(&world, 1e-30f);
    PURR_CHECK(world.Time.tickRate == 0);
    purr_world_free(&world);
}
