#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"

// A tick that takes a list's values that are in a set the code has, or are not, by each way of writing it: the
// fastest tenth of its ticks, which other programs move least.

enum { warmup = 20, samples = 200 };
static purr_world world;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    static const char *const names[] = {"nothing", "shared, by a copy", "shared, tested and met", "shared, tested",
                                        "excluded, by a copy", "excluded, tested and met", "excluded, tested"};
    static const int sizes[][2] = {{10, 1000}, {100, 100}, {1000, 10}, {1000, 1000}};
    static uint64_t times[samples];
    purr_world_init(&world, 1.0f / 60.0f);
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        world.Bag.count = sizes[s][0];
        world.Bag.size = sizes[s][1];
        printf("%d values, a set of %d\n", sizes[s][0], sizes[s][1]);
        for (int how = 1; how < 7; how++) {
            world.Bag.how = how;
            for (int i = -warmup; i < samples; i++) {
                const uint64_t from = purr_time_now_ns();
                purr_world_tick(&world);
                if (i >= 0) times[i] = purr_time_now_ns() - from;
            }
            qsort(times, samples, sizeof times[0], compare);
            printf("    %-26s %8.2f us a tick, hash %08x\n", names[how], (double)times[samples / 10] * 1e-3, (unsigned)world.Bag.hash);
        }
    }
    purr_world_free(&world);
    return 0;
}
