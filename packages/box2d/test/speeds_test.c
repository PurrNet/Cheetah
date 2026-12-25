// How fast two bodies came together where they touch (speeds.purr, Physics.TouchVelocity): each body's speed as the
// step that found the touch started, with what code wrote, pushed and sent in that tick, and its spin where the two
// meet, as Unity's Collision2D.relativeVelocity has them (unity/Physics2D measures both). And a match set back to any
// of its ticks goes the same way from there.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "speeds.h"
#include "purr_test.h"

#ifdef BOX2D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);
void b2t_share_from(int32_t bodies);

enum { LANES = 12, HOLDS = 11, TICKS = 12 };

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 50.0f);
}

static bool near(const purr_float2 a, const double x, const double y, const double by)
{
    return fabs(a.x - x) < by && fabs(a.y - y) < by;
}

PURR_TEST(box2d_speeds_at_touch)
{
    // The tick each pair meets in, where the lane is about it, and how fast the mover came at the crate. One that spins
    // is as fast there as how far its middle is from where the two meet, which is in the middle of what they overlap by
    static const struct { const char *name; int tick; double x, y, by; } want[LANES] = {
        {"thrown", 0, 5, 0, 1e-3}, {"sent", 0, 2, 0, 1e-3}, {"sent once", 6, 0, 0, 1e-3}, {"sent slower", 6, 1, 0, 1e-3},
        {"put", 5, 0, 0, 1e-3}, {"sent, dynamic", 0, 2, 0, 1e-3}, {"slowed", 6, 1, 0, 1e-3}, {"pushed", 6, 2, 0, 1e-3},
        {"made", 6, 5, 0, 1e-3}, {"spun", 0, 1, 3.1416, 0.1}, {"swung", 0, 2, 1.2, 0.15}, {"holds", 0, 0, 0, 0},
    };
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    for (int i = 0; i < HOLDS; i++) {
        const purr_float2 crate = w.Speeds.crates.at[i].speed, mover = w.Speeds.movers.at[i].speed;
        const int tick = w.Speeds.crates.at[i].tick;
        const bool right = near(crate, want[i].x, want[i].y, want[i].by) && near(mover, -(double)crate.x, -(double)crate.y, 1e-3) &&
                           (want[i].tick ? tick == want[i].tick : tick > 0) && w.Speeds.movers.at[i].tick == tick;
        if (!right)
            printf("    %s: tick %d, the crate heard (%.4f, %.4f) and the mover (%.4f, %.4f)\n", want[i].name, tick,
                   (double)crate.x, (double)crate.y, (double)mover.x, (double)mover.y);
        PURR_CHECK(right);
    }
    // Each part of one body where it touches: the one over its middle goes back as the body turns, the one under it on
    for (int i = 0; i < 2; i++) {
        const purr_float2 crate = w.Speeds.byParts.at[i].speed, part = w.Speeds.parts.at[i].speed;
        const bool right = near(crate, i == 0 ? 1 : 5, 1, 0.05) && near(part, -(double)crate.x, -(double)crate.y, 1e-3);
        if (!right)
            printf("    part %d: the crate heard (%.4f, %.4f) and the part (%.4f, %.4f)\n", i, (double)crate.x, (double)crate.y,
                   (double)part.x, (double)part.y);
        PURR_CHECK(right);
    }
    purr_world_free(&w);
}

// Played again from each tick, with what the package kept and without
PURR_TEST(box2d_speeds_replayed)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&saved[i], &w);
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
    }
    for (int from = 0; from < TICKS; from++) {
        b2t_keep(from % 2 == 0);
        for (int i = from; i < TICKS; i++) {
            purr_world_tick(&saved[from]);
            if (purr_world_hash(&saved[from]) != went[i]) printf("    from %d: tick %d came out different\n", from, i);
            PURR_REQUIRE(purr_world_hash(&saved[from]) == went[i]);
        }
        purr_world_free(&saved[from]);
    }
    b2t_keep(true);
    purr_world_free(&w);
}

#ifdef BOX2D_TEST_JOBS
PURR_TEST(box2d_speeds_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a);
    purr_world_init(&b, 1.0f / 50.0f);
    b2t_share_from(2);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    b2t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
