// The objects a local Main starts with (objects_local_main.purr): this machine's own, and others each time it loads.
#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_local_main_has_its_own)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 0.05f);
    purr_local_init(&local);
    for (int i = 0; i < 7; i++) {
        purr_views_begin(&views, &(purr_devices){0});
        purr_frame(&world, NULL, 1.0f, &world, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.Seen.hp == 444);
    }
    PURR_CHECK(local.Seen.loads == 2);
    purr_local_free(&local);
    purr_world_free(&world);
}
