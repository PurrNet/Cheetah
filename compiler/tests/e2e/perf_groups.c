#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"

// A tick that groups 1,000 rows by one of 10 keys, beside a tick that groups nothing: the fastest tenth of its ticks,
// which other programs move least. The hash is of the counts (the totals), in the groups' order.

enum { warmup = 20, samples = 200 };
static purr_world world;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    static const char *const names[] = {"nothing", "rows, looked up twice", "rows, looked up once", "a count kept", "totals of the rows", "a total kept"};
    static uint64_t times[samples];
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    for (int how = 0; how < 6; how++) {
        world.Shelf.how = how;
        for (int i = -warmup; i < samples; i++) {
            const uint64_t from = purr_time_now_ns();
            purr_world_tick(&world);
            if (i >= 0) times[i] = purr_time_now_ns() - from;
        }
        qsort(times, samples, sizeof times[0], compare);
        printf("%-24s %8.1f us a tick, hash %08x\n", names[how], (double)times[samples / 10] * 1e-3, (unsigned)world.Shelf.hash);
    }
    purr_world_free(&world);
    return 0;
}
