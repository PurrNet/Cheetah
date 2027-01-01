#include "game.h"
#include "purr_test.h"

PURR_TEST(names_of_types)
{
    static purr_world world;
    const int names = 22;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Sum.n == 2 * names && world.Sum.marks == 2 * names && world.Sum.letters == 2 * names);
    purr_world_tick(&world);
    PURR_CHECK(world.Sum.n == 6 * names && world.Sum.marks == 6 * names && world.Sum.letters == 4 * names);
    purr_world_free(&world);
}
