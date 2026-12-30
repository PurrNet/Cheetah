#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(an_out_of_a_call_at_an_entity_is_made_whether_or_not_it_is_there)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
    const int32_t all[] = {
        18, 17, 0, 0, 17, 2, 10, // Hits
        116, 11, 0, // Tells
        109, 8, 208, 8, 8, 6, -94, 1, 4, // Asks
        6, 53, // Was
    };
    const int count = (int)(sizeof all / sizeof all[0]), had = (int)purr_list_count(world.Said.all);
    for (int i = 0; i < had || i < count; i++) {
        const int32_t is = i < had ? *(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) : 0;
        if (i >= had || i >= count || is != all[i]) printf("  line %d says %d, not %d (%d said, %d wanted)\n", i, is, i < count ? all[i] : 0, had, count);
        if (i < had && i < count) PURR_CHECK(is == all[i]);
    }
    PURR_CHECK(had == count);
    PURR_CHECK(world.Said.runs == 5);
}
