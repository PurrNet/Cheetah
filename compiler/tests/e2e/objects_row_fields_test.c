#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_row_fields)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    purr_world_tick(&world);
    for (int i = 0; i < 3; i++) purr_frame(&world, NULL, 1, &world, NULL, 1, &local, &views);
    PURR_CHECK(local.Seen.right == 120 && local.Seen.moved == 0);
}
