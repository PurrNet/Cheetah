#include <stdint.h>
#include "game.h"
#include "purr_test.h"

PURR_TEST(task_deadlines_accept_negative_clocks_and_saturate)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    world.Time.tick = -15;
    purr_world_tick(&world);
    PURR_CHECK(world.Log.started && !world.Log.finished);
    PURR_CHECK(world.Time.tick == -14);
    world.Time.tick = 84;
    purr_world_tick(&world);
    PURR_CHECK(!world.Log.finished);
    purr_world_tick(&world);
    PURR_CHECK(world.Log.finished);
    purr_world_free(&world);

    purr_world_init(&world, 1.0f);
    world.Time.tick = INT32_MAX - 1;
    purr_world_tick(&world);
    PURR_CHECK(world.Log.started && !world.Log.finished);
    PURR_CHECK(world.Time.tick == INT32_MAX);
    purr_world_tick(&world);
    PURR_CHECK(world.Log.finished);
    PURR_CHECK(world.Time.tick == INT32_MIN);
    purr_world_tick(&world);
    PURR_CHECK(world.Time.tick == INT32_MIN + 1);
    purr_world_free(&world);
}
