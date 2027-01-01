#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_element_properties)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(world.W.a == 10);
    PURR_CHECK(world.W.b == 12);
    PURR_CHECK(world.W.c == 604);
    PURR_CHECK(world.W.d == 814);
    PURR_CHECK(world.W.e == 309); // The list that grew after it was given has three
    PURR_CHECK(world.W.f == 10);
    PURR_CHECK(world.W.g == 202);
    PURR_CHECK(world.W.h == 8);
    PURR_CHECK(world.W.i == 1808);
    PURR_CHECK(world.W.j == 122); // 5; 1, 9
    purr_world_free(&world);
}
