#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"

// A tick that compares a set with a list, or reads a list from a place, by each way of writing it: the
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
    static const char *const names[] = {"nothing", "subset, key by key", "subset, met", "intersect, key by key", "intersect, met",
                                        "equal, both ways", "equal, counts first", "element, counted", "element, its place",
                                        "skip, counted", "skip, its place", "two joined, a list", "two joined, two loops"};
    static const int sizes[] = {4, 16, 100, 1000};
    static uint64_t times[samples];
    purr_world_init(&world, 1.0f / 60.0f);
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        world.Bag.count = sizes[s];
        printf("%d values, a set of as many\n", sizes[s]);
        for (int how = 1; how < 13; how++) {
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
