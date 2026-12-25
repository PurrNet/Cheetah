#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/time.h"

// What a tick of each of perf_lowered.purr's ways takes, the one by hand first and the form the front ends lower to after
// it: the fastest tenth of its ticks, less a tick that does nothing. Each pair's hash is one: they do the same.
// `perf_lowered <name>` times those whose name has it.

enum { warmup = 20, samples = 400 };
static purr_world world;

static int compare(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static uint64_t times[samples];

static double timed(const int how, unsigned *hash)
{
    purr_world_init(&world, 1.0f / 60.0f);
    world.Shelf.how = -1;
    purr_world_tick(&world);
    world.Shelf.hash = 0;
    world.Shelf.how = how;
    for (int i = -warmup; i < samples; i++) {
        const uint64_t from = purr_time_now_ns();
        purr_world_tick(&world);
        if (i >= 0) times[i] = purr_time_now_ns() - from;
    }
    qsort(times, samples, sizeof times[0], compare);
    *hash = (unsigned)world.Shelf.hash;
    purr_world_free(&world);
    return (double)times[samples / 10] * 1e-3;
}

int main(int argc, char **argv)
{
    static const char *const names[] = {"any", "count", "find index", "find last", "where", "select", "fold", "remove all", "remove some"};
    enum { lists = sizeof names / sizeof names[0], all = lists + 2 };
    static const char *const guards[] = {"machine", "tree"};
    unsigned hand, form;
    const double nothing = timed(-1, &hand);
    printf("%-12s %10s %10s   us a tick, over a tick of nothing (%.1f)\n", "", "by hand", "the form", nothing);
    int wrong = 0;
    for (int i = 0; i < all; i++) {
        const char *name = i < lists ? names[i] : guards[i - lists];
        if (argc > 1 && !strstr(name, argv[1])) continue;
        const int how = i < lists ? i * 2 : 100 + (i - lists) * 2;
        double a = timed(how, &hand), b = timed(how + 1, &form);
        for (int round = 0; round < 2; round++) { // The best of three, taken in turn: the machine's own noise is on both
            unsigned again;
            const double c = timed(how, &again), d = timed(how + 1, &again);
            if (c < a) a = c;
            if (d < b) b = d;
        }
        printf("%-12s %10.1f %10.1f   %s\n", name, a - nothing, b - nothing, hand == form ? "" : "NOT THE SAME");
        wrong += hand != form;
    }
    return wrong != 0;
}
