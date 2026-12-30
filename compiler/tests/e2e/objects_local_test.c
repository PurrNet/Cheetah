#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_local)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    for (int tick = 0; tick < 3; tick++) {
        purr_world_tick(&world);
        const uint64_t hash = purr_world_hash(&world);
        for (int i = 0; i < 2; i++) purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(purr_world_hash(&world) == hash);
    }
    PURR_CHECK(local.Seen.frames == 6);
    PURR_CHECK(local.Seen.best == 31 * 100 + 3); // The first row, as its other names have it
    PURR_CHECK(local.Seen.total == 7);
    PURR_CHECK(local.Seen.own == 34);
    PURR_CHECK(local.Seen.listed == 3 * 1000 + 5 * 100 + 9 * 10 + 3);
    PURR_CHECK(local.Seen.last.count == 31);
    PURR_CHECK(local.Seen.waited == 9);
    purr_local_free(&local);
    purr_world_free(&world);
}
