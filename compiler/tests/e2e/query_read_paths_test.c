#include "game.h"
#include "purr_test.h"

PURR_TEST(query_read_paths_keep_property_and_swizzle_lane_meanings)
{
    static purr_world world, snapshot;
    purr_world_init(&world, 1.0f);
    purr_world_copy(&snapshot, &world);
    const uint64_t before = purr_world_hash(&snapshot);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.property == 5.0f);
    PURR_CHECK(world.Seen.swizzle == 5.0f);
    PURR_CHECK(purr_world_hash(&snapshot) == before);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
