#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(a_games_type_called_like_a_device_is_the_games)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    const Game_Results *r = &world.Game_Results;
    PURR_CHECK(r->trace == 1212);
    PURR_CHECK(r->gave == 1217);
    purr_world_free(&world);
}
