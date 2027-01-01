#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_cached)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    for (int tick = 0; tick < 5; tick++) {
        purr_world_tick(&world);
        PURR_CHECK(world.W.first == 3);
        PURR_CHECK(world.W.shared == 4);
        PURR_CHECK(world.W.second == 32);
        PURR_CHECK(world.W.looked == 3);
        PURR_CHECK(world.W.counted == 6);
        PURR_CHECK(world.W.sum == 112);
        PURR_CHECK(world.W.again == 64);
    }
    purr_world_free(&world);
}
