#include "game.h"
#include "purr_test.h"

PURR_TEST(mut_callables_forward_the_callers_storage_and_preserve_modes)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    const uint64_t hash = purr_world_hash(&world);
    const float expected[] = {3, 3, 7, 7, 11, 11, 11, 12, 12, 15, 5, 7, 20, 5, 2};
    for (int frame = 0; frame < 3; frame++) {
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(local.State.frames == frame + 1);
        for (unsigned i = 0; i < sizeof expected / sizeof expected[0]; i++)
            PURR_CHECK(local.State.results.at[i] == expected[i]);
        PURR_CHECK(purr_world_hash(&world) == hash);
    }
    purr_local_free(&local);
    purr_world_free(&world);
}
