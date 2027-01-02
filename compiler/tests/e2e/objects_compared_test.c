#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_compared)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    PURR_CHECK(world.Hand.found == 1 && world.Hand.missing == -1);
    PURR_CHECK(world.Hand.left == 2);
    PURR_CHECK(!world.Hand.other);
    PURR_CHECK(world.Hand.same);
    PURR_CHECK(world.Hand.taken == 435);
    PURR_CHECK(world.Hand.added == 787899);
    PURR_CHECK(world.Hand.sum == 3);
    PURR_CHECK(world.Hand.alike == 300111);
    purr_world_free(&world);
}
