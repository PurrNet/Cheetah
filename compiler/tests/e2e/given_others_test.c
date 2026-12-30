#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(a_call_at_another_entity_takes_its_turn_in_the_line)
{
    purr_world world = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 4; i++) purr_world_tick(&world);
    const int32_t all[] = {
        2017, 1616, 1514, 1300, 12, 12, 110, 2, // Turns
        6, 5, 4, 2, 1, 0, -2, 3, -1, // Gives
        5, 4, 7, 0, -3, // Finds
        506, 707, 15, 31, // Steps
        4, 43, // Was
        43, // Kept
        77, 0, -1, -1, // Lists
        34, // Holds
        202, 303, 4, 48, 3, 1, // Passes
        31, // Asking
        1000, -200, // Both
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
