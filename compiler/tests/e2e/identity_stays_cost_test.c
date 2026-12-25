// What a Stay costs a pair a tick (compiler/csharp/tests/identity-stays-cost, and -cost2d, which includes this file):
// the same `count` triggers each with a body in it, whose script hears OnTriggerStay (Listener) or only OnTriggerEnter
// (Quiet), each world ticked by itself, the two in turn for ROUNDS rounds of TICKS ticks after 60 to settle. Printed
// are the least, the quarter and the median tick of each and what a Stay adds a pair at the median. Nothing is
// checked of the times, which are the machine's; that every Listener heard a Stay every tick is.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

#define TICKS 300
#define ROUNDS 20
#define SETTLE 60

static int by_size(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

// Ticks a world of `count` triggers, heard by Listeners where `stays`, into `times`: the Stays the Listeners heard
static int64_t run(const int count, const bool stays, uint64_t *times)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    w.Size.count = count;
    w.Size.stays = stays;
    for (int i = 0; i < SETTLE; i++) purr_world_tick(&w);
    for (int i = 0; i < TICKS; i++) {
        const uint64_t began = purr_time_now_ns();
        purr_world_tick(&w);
        times[i] = purr_time_now_ns() - began;
    }
    int64_t heard = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Listener(&w, e)) heard += purr_get_Listener(&w, e).stays;
    }
    purr_world_free(&w);
    return heard;
}

PURR_TEST(identity_stays_cost_a_stay_a_pair)
{
    static const int counts[] = {100, 1000};
    for (size_t c = 0; c < sizeof counts / sizeof counts[0]; c++) {
        const int n = counts[c];
        static uint64_t quiet[TICKS * ROUNDS], listened[TICKS * ROUNDS];
        bool all = true;
        for (int r = 0; r < ROUNDS; r++) {
            const bool first = r % 2 == 0; // The order turned each round
            int64_t heard = run(n, !first, first ? quiet + r * TICKS : listened + r * TICKS);
            heard += run(n, first, first ? listened + r * TICKS : quiet + r * TICKS);
            // Every pair a Stay every tick but the first two: spawned at the first, in at its step or the next, and a 2D
            // Stay from the tick after the Enter
            all &= heard >= (int64_t)n * (SETTLE + TICKS - 2);
        }
        PURR_CHECK(all);
        qsort(quiet, TICKS * ROUNDS, sizeof quiet[0], by_size);
        qsort(listened, TICKS * ROUNDS, sizeof listened[0], by_size);
        const int q = TICKS * ROUNDS / 4, m = TICKS * ROUNDS / 2;
        printf("    %d pairs: a tick takes %.4f / %.4f / %.4f ms (least / quarter / median) with no Stay, %.4f / %.4f / %.4f with one: "
               "%.1f ns a pair at the median, %.1f at the least\n",
               n, quiet[0] / 1e6, quiet[q] / 1e6, quiet[m] / 1e6, listened[0] / 1e6, listened[q] / 1e6, listened[m] / 1e6,
               ((double)listened[m] - (double)quiet[m]) / n, ((double)listened[0] - (double)quiet[0]) / n);
    }
}
