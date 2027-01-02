#include "game.h"
#include "purr_test.h"

PURR_TEST(lists_two_names)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Saw.whole == 1 && world.Saw.inside == 2);
    PURR_CHECK(world.Saw.back == 19 && world.Saw.apart == 24);
    PURR_CHECK(world.Saw.part == 23 && world.Saw.beside == 14);
    PURR_CHECK(world.Saw.element == 23 && world.Saw.held == 23);
    PURR_CHECK(world.Saw.own == 45 && world.Saw.alone == 53);
    purr_world_free(&world);
}
