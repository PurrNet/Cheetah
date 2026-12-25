// What N joints that can break cost a tick against N that can't (packages/box2d/test/breaks.purr): the same pendulums,
// swinging, every joint holding its bob each step, with Box2D.Breakable of a Break Force and Torque none reaches, or
// without. Each world ticked by itself, the two in turn for four rounds of 300 ticks after 60 to settle; printed are
// the least, the quarter and the median tick of each and what Breakable adds a joint at the median. Nothing is
// checked of the times, which are the machine's; that none broke is.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

#define DT (1.0f / 60.0f)
#define TICKS 300
#define ROUNDS 4

static int by_size(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

// Ticks a world of `joints` pendulums, `breakable` or not, ROUNDS times TICKS, into `times`: how many joints are left
static int run(const int joints, const bool breakable, uint64_t *times)
{
    static purr_world w; // (Too big for the stack)
    purr_world_init(&w, DT);
    w.Size.joints = joints;
    w.Size.breakable = breakable;
    for (int i = 0; i < 60; i++) purr_world_tick(&w);
    for (int i = 0; i < TICKS; i++) {
        const uint64_t began = purr_time_now_ns();
        purr_world_tick(&w);
        times[i] = purr_time_now_ns() - began;
    }
    int left = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        left += purr_has_Box2D_Joint(&w, e) && purr_get_Box2D_Joint(&w, e).enabled;
    }
    purr_world_free(&w);
    return left;
}

PURR_TEST(box2d_breakable_joints_cost)
{
    static const int counts[] = {100, 1000};
    for (size_t c = 0; c < sizeof counts / sizeof counts[0]; c++) {
        const int n = counts[c];
        static uint64_t plain[TICKS * ROUNDS], breakable[TICKS * ROUNDS];
        for (int r = 0; r < ROUNDS; r++) {
            // In turn, the order turned each round
            const bool first = r % 2 == 0;
            PURR_CHECK(run(n, !first, first ? plain + r * TICKS : breakable + r * TICKS) == n);
            PURR_CHECK(run(n, first, first ? breakable + r * TICKS : plain + r * TICKS) == n);
        }
        qsort(plain, TICKS * ROUNDS, sizeof plain[0], by_size);
        qsort(breakable, TICKS * ROUNDS, sizeof breakable[0], by_size);
        const int q = TICKS * ROUNDS / 4, m = TICKS * ROUNDS / 2;
        printf("    %d joints: a tick takes %.4f / %.4f / %.4f ms (least / quarter / median) unbreakable, %.4f / %.4f / %.4f breakable: "
               "%.1f ns a breakable joint at the median\n",
               n, plain[0] / 1e6, plain[q] / 1e6, plain[m] / 1e6, breakable[0] / 1e6, breakable[q] / 1e6, breakable[m] / 1e6,
               ((double)breakable[m] - (double)plain[m]) / n);
    }
}
