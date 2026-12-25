#include "game.h"
#include "purr_test.h"

#if defined(PURR_HAS_ASSETS)
#error Collection signatures alone must not enable asset loading.
#endif

PURR_TEST(asset_collection_signatures_compile_without_assets)
{
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_tick(&world);
    purr_world_free(&world);
}
