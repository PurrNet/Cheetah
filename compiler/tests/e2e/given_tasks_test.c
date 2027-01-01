#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(a_task_started_for_another_entity_is_that_entitys)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 20; i++) purr_world_tick(&world);
    // The tick, then the fighter's hp, where it is, how often it fell, what it saw (its place and its armor) and its count
    const int32_t all[] = {
        3, -20, -1, 1, 23, 0,
        4, -20, -1, 1, 23, 0,
        6, 100, 5, 1, 23, 0,
        8, 100, -1, 2, 23, 0,
        1, // One task counts
        12, 100, 5, 2, 53, 0,
        18, 100, 5, 2, 53, 2, // ...and was ended two ticks on
        45, // Its cheers: one, and a tick later 4 * 10 + 4
    };
    const int count = (int)(sizeof all / sizeof all[0]), had = (int)purr_list_count(world.Said.all);
    for (int i = 0; i < had || i < count; i++) {
        const int32_t is = i < had ? *(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) : 0;
        if (i >= had || i >= count || is != all[i]) printf("  line %d says %d, not %d (%d said, %d wanted)\n", i, is, i < count ? all[i] : 0, had, count);
        if (i < had && i < count) PURR_CHECK(is == all[i]);
    }
    PURR_CHECK(had == count);
    purr_world_free(&world);
}
