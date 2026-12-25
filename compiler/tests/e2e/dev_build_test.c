#include <string.h>

#include "game.h"
#include "purr_test.h"

// One game built twice: with dev (DEV_BUILD defined here) and without. A dev build lists its dev views, which run
// only while they're shown; the other has none, and its match is the one the dev build's is when nothing dev is used.

static purr_views views;

static void frame(const purr_world *w, purr_local *local)
{
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
}

PURR_TEST(dev_build_views_shown)
{
    static purr_world world;
    static purr_local local;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
#ifdef DEV_BUILD
    PURR_REQUIRE(purr_dev_view_names[0] != NULL);
    PURR_CHECK(strcmp(purr_dev_view_names[0], "GunTools") == 0);
    PURR_CHECK(purr_dev_view_names[1] == NULL);
#else
    PURR_CHECK(purr_dev_view_names[0] == NULL);
#endif
    frame(&world, &local); // Not shown: it doesn't run
    PURR_CHECK(local.Drawn.game == 1 && local.Drawn.tools == 0);
    const uint8_t on[1] = {1};
    purr_show_dev_views(on);
    frame(&world, &local);
#ifdef DEV_BUILD
    PURR_CHECK(local.Drawn.game == 2 && local.Drawn.tools == 1);
#else
    PURR_CHECK(local.Drawn.game == 2 && local.Drawn.tools == 0);
#endif
    purr_show_dev_views(NULL);
    frame(&world, &local);
    PURR_CHECK(local.Drawn.game == 3 && local.Drawn.tools <= 1);
    for (int i = 0; i < 10; i++) purr_world_tick(&world);
    PURR_CHECK(world.Shots.fired == 3 && world.Shots.guns == 1);
    purr_local_free(&local);
    purr_world_free(&world);
}
