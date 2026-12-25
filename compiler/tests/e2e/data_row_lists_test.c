#include <stdio.h>
#include <stdint.h>
#include <string.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

static purr_world world;

static bool is(const purr_text text, const char *what)
{
    const purr_str says = purr_text_read(&world.heap, text);
    return (size_t)says.bytes == strlen(what) && memcmp(says.ptr, what, strlen(what)) == 0;
}

PURR_TEST(data_row_lists_read_by_element)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    const Read r = world.Read;
    PURR_CHECK(r.count == 3 && r.wholeCount == 3);
    PURR_CHECK(r.second.x == 4 && r.second.y == 5 && r.second.z == 6);
    PURR_CHECK(r.timeOfLast == 1.0f);
    // Past either end: the element type's zero
    PURR_CHECK(r.past.x == 0 && r.past.y == 0 && r.past.z == 0);
    PURR_CHECK(r.before.x == 0 && r.before.y == 0 && r.before.z == 0);
    // A field the row doesn't give: its default's
    PURR_CHECK(r.marks == 2 && r.markAt1 == 8);
    PURR_CHECK(r.sum == 1 + 4 + 7);
    PURR_CHECK(r.nameChars == 10 && r.nameCount == 4);
    PURR_CHECK(is(r.nameAt1, "bc") && is(r.nameAt2, "...") && is(r.nameAt3, "d\"\xC3\xA9?") && is(r.namePast, ""));
    PURR_CHECK(is(r.nameUsual, "one") && r.usualCount == 2 && r.noneNames == 0);
    // Elements that hold text
    PURR_CHECK(r.lineCount == 3 && is(r.lineAt0, "Hello, all of you out there (2)"));
    PURR_CHECK(r.linePast == 0 && r.lineSum == 900 + 27 + 3);
    // One taken and changed is the code's own
    PURR_CHECK(is(r.kept, "Hello, all of you out there!"));
    // A foreach, which leaves and skips as any does, and asks for its row once
    PURR_CHECK(is(r.walked, "a...") && r.broke == 7);
    PURR_CHECK(r.walkedKeys == 1.5f + 3 + 6 + 9 && r.asked == 1);
    PURR_CHECK(r.shortCount == 1 && r.shortMarks == 0);
    PURR_CHECK(r.bareCount == 0 && r.bareMarks == 2);
    PURR_CHECK(r.noneCount == 0 && r.noneTime == 0);
    // A data type with no row: its lists' element readers are made all the same
    PURR_CHECK(r.rowlessCount == 0 && r.rowlessTime == 0);
    purr_world_free(&world);
}

PURR_TEST(data_row_lists_across_a_tasks_waits)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int t = 0; t < 10; t++) purr_world_tick(&world);
    PURR_CHECK(is(world.Told.all, "Hello, all of you out there...abc...d\"\xC3\xA9?"));
    PURR_CHECK(world.Told.weight == 9);
    purr_world_free(&world);
}

// The least tick of 200, printed: `perf` in a release build says what a read costs.
PURR_TEST(data_row_lists_cost)
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    uint64_t least = UINT64_MAX;
    for (int t = 0; t < 200; t++) {
        const uint64_t began = purr_time_now_ns();
        purr_world_tick(&world);
        const uint64_t took = purr_time_now_ns() - began;
        if (took < least) least = took;
    }
    printf("    100000 entities summing a row's 8-element list, 100000 finding a word among a row's 16: the least tick "
           "of 200 %.3f ms\n", (double)least / 1e6);
    purr_world_free(&world);
}
