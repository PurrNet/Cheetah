#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(a_call_at_a_row_is_what_its_entity_would_get)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    const int32_t all[] = {
        -4, 202, 11, 41, -3, 201, 201, 10, 40, -30, -20, -10, 8, 222, 21, 81, 217, 26, 56, // Reads
        28, -28, 18, -18, 9, 0, 39, 0, // Changes
        -1859, 5, -37, 0, 0, -839, 5, -27, 0, 0, -3, -4, 0, 0, -3, -4, 0, 0, // Values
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
