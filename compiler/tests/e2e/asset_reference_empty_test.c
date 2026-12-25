#include "game.h"
#include "purr_test.h"
PURR_TEST(asset_reference_local_type_without_any_assets)
{
    purr_world w = {0};
    purr_world_init(&w, .1f); purr_world_tick(&w);
    PURR_CHECK(w.Probe.count == 0);
    purr_world_free(&w);
}
