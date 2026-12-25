#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"

// A tick that takes from a pool and gives back to it 100 times, by each way of keeping it: the fastest tenth of its
// ticks, which other programs move least.

enum { warmup = 20, samples = 200 };
static purr_world world;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    static const char *const names[] = {"nothing", "a map's queue, copied out and back", "a map's queue, changed where it is", "a queue of its own"};
    static const int sizes[] = {8, 64, 512};
    static uint64_t times[samples];
    purr_world_init(&world, 1.0f / 60.0f);
    for (size_t s = 0; s < sizeof sizes / sizeof sizes[0]; s++) {
        world.Pools.size = sizes[s];
        printf("queues of %d\n", sizes[s]);
        for (int how = 1; how < 4; how++) {
            world.Pools.how = how;
            for (int i = -warmup; i < samples; i++) {
                const uint64_t from = purr_time_now_ns();
                purr_world_tick(&world);
                if (i >= 0) times[i] = purr_time_now_ns() - from;
            }
            qsort(times, samples, sizeof times[0], compare);
            printf("    %-36s %8.2f us a tick\n", names[how], (double)times[samples / 10] * 1e-3);
        }
    }
    purr_world_free(&world);
    return 0;
}
