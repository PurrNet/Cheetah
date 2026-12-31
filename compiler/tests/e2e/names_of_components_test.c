#include "game.h"
#include "purr_test.h"

PURR_TEST(names_of_components)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    const int names = 19;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    PURR_CHECK(world.Sum.n == names && world.Sum.log == 2 * names); // Each has the one object by both of its names
    purr_world_tick(&world);
    PURR_CHECK(world.Sum.n == 3 * names && world.Sum.log == 6 * names);
    PURR_CHECK(world.Sum.others == 211);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 0.01f, &local, &views);
    PURR_CHECK(local.Seen.x == 2.0f * (float)names);
    purr_local_free(&local);
    purr_world_free(&world);
}
