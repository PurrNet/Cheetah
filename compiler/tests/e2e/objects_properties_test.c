#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_properties)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.W.a == 12);  // half 5, 7, 6
    PURR_CHECK(world.W.b == 320); // The list that every setter adds to: 7, 6, 20
    PURR_CHECK(world.W.c == 64);  // 21 + 43
    PURR_CHECK(world.W.d == 44);  // Set through a local that names the object
    PURR_CHECK(world.W.e == 5);
    purr_world_free(&world);
}
