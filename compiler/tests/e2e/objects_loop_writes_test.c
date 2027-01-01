// The same match whether or not a copy of the world is made before each tick, as a session does to go back: a loop reads
// what it wrote
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(a_loop_reads_what_it_wrote_to_an_object_whoever_has_a_copy)
{
    static const int want[] = {234, 567, 115, 123, 234, 272, 471, 222, 45, 678, 76, 222, 123};
    static purr_world one, copied, was;
    purr_world_init(&one, 1.0f / 60.0f);
    purr_world_init(&copied, 1.0f / 60.0f);
    purr_world_tick(&one); // (Its entity is there from here on)
    purr_world_tick(&copied);
    for (int t = 0; t < (int)(sizeof want / sizeof *want); t++) {
        purr_world_copy(&was, &copied);
        purr_world_tick(&one);
        purr_world_tick(&copied);
        if (one.Seen.sums.at[t] != want[t] || copied.Seen.sums.at[t] != want[t]) printf("    tick %d: %d, copied %d, not %d\n", t, one.Seen.sums.at[t], copied.Seen.sums.at[t], want[t]);
        PURR_CHECK(one.Seen.sums.at[t] == want[t]);
        PURR_CHECK(copied.Seen.sums.at[t] == want[t]);
        PURR_CHECK(purr_world_hash(&one) == purr_world_hash(&copied));
    }
    purr_world_free(&was);
    purr_world_free(&copied);
    purr_world_free(&one);
}
