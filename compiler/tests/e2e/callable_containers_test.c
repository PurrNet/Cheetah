#include "game.h"
#include "purr_test.h"

PURR_TEST(callables_take_and_give_lists_maps_sets_and_arrays)
{
    static purr_world world;
    static purr_local local;
    static purr_views views;
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_local_init(&local);
    const int32_t expected[] = {3, 3, 33, 2, 32, 30, 127, 0};
    for (int frame = 0; frame < 3; frame++) {
        purr_frame(&world, NULL, 1, NULL, NULL, 1, &local, &views);
        PURR_CHECK(local.State.frames == frame + 1);
        for (unsigned i = 0; i < sizeof expected / sizeof expected[0]; i++) PURR_CHECK(local.State.results.at[i] == expected[i]);
    }
    purr_local_free(&local);
    purr_world_free(&world);
}
