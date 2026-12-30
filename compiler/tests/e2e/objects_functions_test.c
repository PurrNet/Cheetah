#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_functions)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    for (int i = 0; i < 2; i++) purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Mine.plus == 6 * 100 + 7 * 10 + 2);
    PURR_CHECK(local.Mine.turned == 100);
    PURR_CHECK(local.Mine.seen == 201);
    PURR_CHECK(local.Mine.filled == 210);
    PURR_CHECK(local.Mine.next == 23);
    purr_local_free(&local);
    purr_world_free(&world);
}
