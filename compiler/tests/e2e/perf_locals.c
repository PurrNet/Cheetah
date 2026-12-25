#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"

// A tick that has each element of a list in a local, or a list in one, as a copy and where it is: the fastest
// tenth of its ticks, which other programs move least.

enum { warmup = 20, samples = 200 };
static purr_world world;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    static const char *const names[] = {"nothing", "each element, changed", "each element, read", "one list, changed", "one list, read",
                                        "each number, out each", "each number, out once", "one in 8, out once", "one in 8, out each",
                                        "each number, in place", "one in 8, in place"};
    static const int sizes[][2] = {{100, 8}, {100, 100}, {1000, 100}, {8, 1000}};
    static uint64_t times[samples];
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        purr_world_init(&world, 1.0f / 60.0f);
        world.Slots.count = sizes[s][0];
        world.Slots.each = sizes[s][1];
        printf("%d elements, each with a list of %d\n", sizes[s][0], sizes[s][1]);
        for (int how = 0; how < 11; how++) {
            world.Slots.how = how;
            for (int i = -warmup; i < samples; i++) {
                const uint64_t from = purr_time_now_ns();
                purr_world_tick(&world);
                if (i >= 0) times[i] = purr_time_now_ns() - from;
            }
            qsort(times, samples, sizeof times[0], compare);
            printf("    %-24s %8.2f us a tick, hash %08x\n", names[how], (double)times[samples / 10] * 1e-3, (unsigned)world.Slots.hash);
        }
        purr_world_free(&world);
    }
    return 0;
}
