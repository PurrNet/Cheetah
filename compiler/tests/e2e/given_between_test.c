#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/debug.h"
#include "purr_test.h"

static purr_world world;
static int said, said_else;

static void hear(const int kind, const char *text, const char *file, const int line)
{
    (void)file;
    (void)line;
    if (kind == PURR_DEBUG_ERROR && strstr(text, "it has no Aura")) said++;
    else said_else++;
}

PURR_TEST(what_a_call_needs_is_what_the_overloads_between_mean)
{
    purr_debug_log_to(hear);
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 12; i++) purr_world_tick(&world);
    purr_debug_log_to(NULL);
    const int32_t all[] = {
        4, 5, // Born
        10, 5, 5, 8, 4, 5, // Both
        8, 3, 8, 12, 10, 10, 10, // Others
        -2, 8, 0, // Hurting
        16, 10, // Nobody, Heard
        10, 8, // Later
        5, 5, 5, 13, 13, 100, 0, 0, 7, // Before
        200, 200, 300, 300, // Pushing
        4, // Gone
        1, 13, 2, 17, 20, 9, 4, 1205, 10131, 13, // Kinds
        13142, 14, 17, 19, // Rows
    };
    const int count = (int)(sizeof all / sizeof all[0]), had = (int)purr_list_count(world.Said.all);
    for (int i = 0; i < had || i < count; i++) {
        const int32_t is = i < had ? *(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) : 0;
        if (i >= had || i >= count || is != all[i]) printf("  line %d says %d, not %d (%d said, %d wanted)\n", i, is, i < count ? all[i] : 0, had, count);
        if (i < had && i < count) PURR_CHECK(is == all[i]);
    }
    PURR_CHECK(had == count);
    PURR_CHECK(said == 1); // The Expected's, and nothing where a Maybe says there may be no entity
    PURR_CHECK(said_else == 0);
}
