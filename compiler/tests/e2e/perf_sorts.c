#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"

// A tick that sorts 1,000 names or things, by how it compares them, beside a tick that sorts nothing: the fastest tenth
// of its ticks, which other programs move least. The hash is of the order
// they came in: the same before and after a change that only makes this faster.

enum { warmup = 20, samples = 200 };
static purr_world world;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

int main(void)
{
    static const char *const names[] = {"nothing", "as they are", "in capitals", "in small letters", "equal to one, small letters",
                                       "things, three of them sorted", "things, three kept", "things, a key a comparison", "things, keys made once",
                                       "falling keys sorted", "falling keys, three kept",
                                       "few by a key", "few by a comparison", "few numbers by a key", "few numbers by a comparison",
                                       "few names by a key", "few names by a comparison",
                                       "two keys, read twice", "two keys, read once"};
    static uint64_t times[samples];
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world);
    static const int few[] = {2, 4, 8, 16, 32, 64};
    for (int run = 0; run < 11 + 6 * 6 + 2; run++) {
        const int how = run < 11 ? run : run >= 11 + 6 * 6 ? 17 + run - (11 + 6 * 6) : 11 + (run - 11) % 6;
        world.Shelf.how = how;
        world.Shelf.few = run < 11 || how >= 17 ? 0 : few[(run - 11) / 6];
        for (int i = -warmup; i < samples; i++) {
            const uint64_t from = purr_time_now_ns();
            purr_world_tick(&world);
            if (i >= 0) times[i] = purr_time_now_ns() - from;
        }
        qsort(times, samples, sizeof times[0], compare);
        if (run >= 11 && how < 17) printf("%3d ", world.Shelf.few);
        printf("%-28s %8.1f us a tick, hash %08x\n", names[how], (double)times[samples / 10] * 1e-3, (unsigned)world.Shelf.hash);
    }
    purr_world_free(&world);
    return 0;
}
