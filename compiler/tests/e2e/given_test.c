#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// What the game said since `from`, against `all`
static int said(const purr_world *w, const int from, const int32_t *all, const int count)
{
    const int had = (int)purr_list_count(w->Said.all) - from;
    for (int i = 0; i < had || i < count; i++) {
        const int32_t is = i < had ? *(const int32_t *)purr_list_at(w->Said.all, from + i, sizeof(int32_t)) : 0;
        if (i >= had || i >= count || is != all[i]) printf("  line %d says %d, not %d (%d said, %d wanted)\n", i, is, i < count ? all[i] : 0, had, count);
        if (i < had && i < count) PURR_CHECK(is == all[i]);
    }
    PURR_CHECK(had == count);
    return from + had;
}

PURR_TEST(given_what_the_functions_a_call_reaches_need)
{
    purr_world world = {0}, snapshot = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const int32_t calls[] = {17, 43, 56, 57, 5, 14, 77, 88, 99, 13, 9, 8, 10, 9, 7, 31, 5606, 0, 61, 62, -55, 63, -62, 65, 64, 70};
    int at = said(&world, 0, calls, (int)(sizeof calls / sizeof calls[0]));
    PURR_CHECK(world.Bank.gold == 3);
    PURR_CHECK(world.Bank.own == 3);
    purr_world_tick(&world);
    const int32_t rows[] = {56, 1056, 0, 6056, 3056, 7, 1007, 0, 6007, 3007, 1, 1001, 0, 6001, 3001};
    at = said(&world, at, rows, (int)(sizeof rows / sizeof rows[0]));
    purr_world_copy(&snapshot, &world);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const int32_t generic[] = {58, 56, 8, 9, 40, 41, 7, 2, 7, 0, 3, 1, 8, 0, 0, 0};
    at = said(&world, at, generic, (int)(sizeof generic / sizeof generic[0]));
    for (int i = 0; i < 13; i++) purr_world_tick(&world);
    const int32_t tasks[] = {17, 117, 317, 11, -4, 111, -5, 311, -6, 1317, 1006};
    said(&world, at, tasks, (int)(sizeof tasks / sizeof tasks[0]));
    // And again from a copy
    for (int i = 0; i < 16; i++) purr_world_tick(&snapshot);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&snapshot));
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
