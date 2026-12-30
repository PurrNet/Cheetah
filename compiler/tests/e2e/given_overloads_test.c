#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;

PURR_TEST(a_call_is_of_the_overload_it_means_whatever_the_others_need)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 13; i++) purr_world_tick(&world);
    const int32_t all[] = {
        250, 400, 4, 42, 0, 10, 1, 15, 75, 300, 30, // Turns
        300, 75, 11, // Own
        1, // Nobody
        7, 65, 2, 6, 6, 65, 4, 11, 9, 8, 7, // Others
        20, 10, // Costs
        15, // Dear
        5, 5, 5, 65, 5, 11, 4, 1, // Reading
        7, 7, // Mending
        50, // Filling
        50, 60, 61, // Taking
        23, 60, // Making
        200, 100, // Keeping
    };
    const int count = (int)(sizeof all / sizeof all[0]), had = (int)purr_list_count(world.Said.all);
    for (int i = 0; i < had || i < count; i++) {
        const int32_t is = i < had ? *(const int32_t *)purr_list_at(world.Said.all, i, sizeof(int32_t)) : 0;
        if (i >= had || i >= count || is != all[i]) printf("  line %d says %d, not %d (%d said, %d wanted)\n", i, is, i < count ? all[i] : 0, had, count);
        if (i < had && i < count) PURR_CHECK(is == all[i]);
    }
    PURR_CHECK(had == count);
}

PURR_TEST(an_inputs_sanitize_calls_the_overload_that_needs_nothing)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_set_server_input(&world, (Pad){.a = 9});
    purr_world_tick(&world);
    PURR_CHECK(world.Heard.pad == 5); // Bank's gold is 40
}

PURR_TEST(a_lambda_a_kept_function_and_a_view_are_the_overload_that_needs_nothing)
{
    purr_local_init(&local);
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.lambda == 4.0f);
    PURR_CHECK(local.Seen.kept == 3.0f);
    PURR_CHECK(local.Seen.count == 3);
    PURR_CHECK(local.Seen.peek == 11);
    PURR_CHECK(local.Seen.at == 12);
}
