#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_sorted)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_CHECK(world.Bag.first == 9);
    PURR_CHECK(world.Bag.last == 20);
    PURR_CHECK(world.Bag.tied == 111);
    purr_world_free(&world);
}
