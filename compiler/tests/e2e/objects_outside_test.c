#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_outside)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Bag.read == 43 && world.Bag.length == 22);
    PURR_CHECK(world.Bag.grown == 33 && world.Bag.failed == 1);
    PURR_CHECK(world.Bag.kinds == 81);
    purr_world_free(&world);
}
