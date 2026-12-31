#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(a_call_means_a_c_function_as_it_means_any_other)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    const int32_t all[] = {
        30, 400, 56, 333, 80, 7000, 80000, 11, 3, 11, 111, 116, 51, 0, // Plain
        30, 118, 400, 7, 118, 2000, // Own
    };
    const int count = (int)(sizeof all / sizeof all[0]), had = (int)purr_list_count(world.Said.all);
    for (int i = 0; i < had || i < count; i++) {
        const int32_t is = i < had ? *(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) : 0;
        if (i >= had || i >= count || is != all[i]) printf("  line %d says %d, not %d (%d said, %d wanted)\n", i, is, i < count ? all[i] : 0, had, count);
        if (i < had && i < count) PURR_CHECK(is == all[i]);
    }
    PURR_CHECK(had == count);
}
