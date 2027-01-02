#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_workers)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&world);
    for (int i = 0; i < 20 && !local.Land.done; i++) purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Land.done == 1);
    PURR_CHECK(local.Land.n == 20);
    PURR_CHECK(local.Land.marks == 11);
    PURR_CHECK(local.Land.best == 100);
    PURR_CHECK(local.Land.seen == 4 * 1000 + 9 * 10 + 100 + 1 + 20 + 3);
    PURR_CHECK(local.Land.sorted == 123);
    PURR_CHECK(local.Land.given == 2 * 100 + 8); // What it was given is as it was
    PURR_CHECK(local.Land.raised == 101 * 10 + 1);
    PURR_CHECK(local.Land.none == 1);
    PURR_CHECK(local.Land.joined == 107 * 1000 + 105);
    PURR_CHECK(local.Land.stacked == (5 * 10 + 8 * 2) * 10 + 2);
    for (int i = 0; i < 20 && !local.Loads.total; i++) purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
    PURR_CHECK(local.Loads.total == 10 * 100 + 14);
    PURR_CHECK(purr_world_hash(&world) == hash);
    purr_local_free(&local);
    purr_world_free(&world);
}
