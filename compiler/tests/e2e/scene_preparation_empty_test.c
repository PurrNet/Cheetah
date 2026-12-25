#include "game.h"
#include "purr_test.h"

PURR_TEST(scene_preparation_empty_and_local_readiness)
{
    purr_world world = {0};
    purr_local local = {0};
    static purr_views views;
    purr_world_init(&world, 0.1f);
    purr_local_init(&local);
    PURR_CHECK(!purr_world_prepare_pending(&world));
    purr_frame(&world, NULL, 1.0f, &world, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.UI.matchReady && !local.UI.ready);
    purr_frame(&world, NULL, 1.0f, &world, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.UI.matchReady && local.UI.ready);
    PURR_CHECK(!purr_world_scene_prepared(&world, (purr_entity){0}, (purr_player_id){0}));
    purr_local_free(&local);
    purr_world_free(&world);
}
