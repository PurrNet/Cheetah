#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;

PURR_TEST(objects_fails)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Picked.good == 6 && local.Picked.bad == -1);
    PURR_CHECK(world.Said.seen == 99);
    PURR_CHECK(world.Said.plain == 11);
    PURR_CHECK(world.Said.first == 2 && world.Said.second == 2 && world.Said.third == 2);
    purr_world_free(&world);
}
