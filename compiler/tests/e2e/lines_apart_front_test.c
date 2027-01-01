#include "game.h"
#include "purr_test.h"

PURR_TEST(lines_apart_front)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.got0 == 1477 && world.Seen.got1 == 377);
    purr_world_free(&world);
}
