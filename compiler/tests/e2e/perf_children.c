#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"

// A tick that goes through a parent's children, by each way a loop over them is written: the fastest tenth of its
// ticks, which other programs move least, with what a tick that goes through none costs.

enum { warmup = 20, samples = 200 };
static purr_world world;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    static const char *const names[] = {"nothing", "by index, the count asked", "child by child", "child by child, counted", "by index, the count kept", "the same, the child followed", "every Part under a tree", "...link by link"};
    static const int sizes[] = {1, 8, 64, 512};
    static uint64_t times[samples];
    purr_world_init(&world, 1.0f / 60.0f);
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        world.Family.children = sizes[s];
        printf("children: %d\n", sizes[s]);
        int by_index = 0;
        for (int how = 0; how < 8; how++) {
            world.Family.how = how;
            for (int i = -warmup; i < samples; i++) {
                const uint64_t from = purr_time_now_ns();
                purr_world_tick(&world);
                if (i >= 0) times[i] = purr_time_now_ns() - from;
            }
            qsort(times, samples, sizeof times[0], compare);
            printf("    %-30s %8.2f us a tick\n", names[how], (double)times[samples / 10] * 1e-3);
            if (how == 1) by_index = world.Family.hash;
            if (how > 2 && how < 6 && world.Family.hash != by_index) {
                fprintf(stderr, "%s gave %d, where the index gave %d\n", names[how], world.Family.hash, by_index);
                return 1;
            }
            if (how >= 6 && world.Family.hash != sizes[s] * (sizes[s] + 1) / 2) {
                fprintf(stderr, "%s gave %d\n", names[how], world.Family.hash);
                return 1;
            }
        }
    }
    purr_world_free(&world);
    return 0;
}
