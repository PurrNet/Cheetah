// What a loop finds once before it runs is what it would have found each turn (objects_once.purr): each case's number is
// worked out beside it there.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(objects_found_once_are_the_ones_each_turn_has)
{
    static purr_world w, was, again;
    purr_world_init(&w, 1.0f);
    const char *const want = "31 25 208003 311 25 0 2010201 35240 1505 6002 104 0 3 6660175 104 1294 30 888 598113 595263 2468 13570246 951727 152637 ";
    for (int t = 0; t < 49; t++) {
        purr_world_copy(&was, &w); // The pages of a world that's kept are copied before they're written
        const uint64_t before = purr_world_hash(&was);
        purr_world_tick(&w);
        PURR_CHECK(w.Match.total == 15600);
        const purr_str said = purr_text_view(w.Match.said);
        if (t == 48 && !purr_str_eq(said, purr_str_from_cstr(want))) {
            printf("    said   %.*s\n    wanted %s\n", (int)said.bytes, said.ptr, want);
            PURR_CHECK(false);
        }
        PURR_CHECK(purr_world_hash(&was) == before);
        purr_world_copy(&again, &was);
        purr_world_tick(&again);
        PURR_CHECK(purr_world_hash(&again) == purr_world_hash(&w));
        purr_world_free(&again);
        purr_world_free(&was);
    }
    purr_world_free(&w);
}
