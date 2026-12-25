#include "game.h"
#include "purr_test.h"

PURR_TEST(view_lookup_size_blends_without_changing_match)
{
    static purr_world before, now;
    static purr_local local;
    static purr_views views;
    purr_world_init(&before, 1.0f / 60.0f);
    purr_world_tick(&before);
    purr_world_copy(&now, &before);
    purr_world_tick(&now);
    const uint64_t hash = purr_world_hash(&now);
    purr_local_init(&local);
    purr_frame(&now, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.count == 32);
    PURR_CHECK(local.Seen.sum == 32.0f * 193.0f);
    purr_frame(&now, &before, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.count == 32);
    PURR_CHECK(local.Seen.sum == 32.0f * 194.0f);
    PURR_CHECK(purr_world_hash(&now) == hash);
    purr_local_free(&local);
    purr_world_free(&now);
    purr_world_free(&before);
}
