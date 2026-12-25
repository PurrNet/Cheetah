// Prints what each use of game.purr costs a time, the least of many ticks over 20,000 of them, on one thread.

#include <stdio.h>
#include <time.h>

#include "game.h"

static purr_world world;

static double now(void)
{
    struct timespec at;
    timespec_get(&at, TIME_UTC);
    return (double)at.tv_sec * 1e9 + (double)at.tv_nsec;
}

int main(void)
{
    static const char *const uses[] = {"nothing", "read", "change", "call", "helper"};
    purr_world_init(&world, 1.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    double none = 0;
    for (int use = 0; use < 5; use++) {
        double least = 1e18;
        for (int i = 0; i < 400; i++) {
            world.Which.use = use;
            const double from = now();
            purr_world_tick(&world);
            const double took = now() - from;
            if (took < least) least = took;
        }
        if (!use) none = least;
        else printf("%s %.2f ns  ", uses[use], (least - none) / 20000);
    }
    printf("\n");
    return 0;
}
