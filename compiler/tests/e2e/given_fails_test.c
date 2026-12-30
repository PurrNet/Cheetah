#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(a_function_that_fails_is_called_at_an_entity)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    const int32_t all[] = {
        18, -1, 0, 10, -1, 17, 1, 16, 8, 20, -1, 5, 13, 0, // Values
        17, 5, 4, 0, 12, -1, 43, 1, 34, -9, // Errors
        0, 0, 2, -1, 0, // Marked
    };
    const int count = (int)(sizeof all / sizeof all[0]), had = (int)purr_list_count(world.Said.all);
    for (int i = 0; i < had || i < count; i++) {
        const int32_t is = i < had ? *(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) : 0;
        if (i >= had || i >= count || is != all[i]) printf("  line %d says %d, not %d (%d said, %d wanted)\n", i, is, i < count ? all[i] : 0, had, count);
        if (i < had && i < count) PURR_CHECK(is == all[i]);
    }
    PURR_CHECK(had == count);
}
