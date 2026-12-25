// How fast two bodies came together (speeds.purr, Physics.TouchVelocity): of a dynamic body the speed it had as the
// step that found the touch started, with what code wrote in that tick and without what it pushed, and of a kinematic
// one that's sent the speed it was sent at in the step before, by which the two came to touch, as Unity's
// Collision.relativeVelocity has them (unity/Physics measures both). And a match set back to any of its ticks goes the same way from there.

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include "speeds.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
void b3t_share_from(int32_t bodies);

enum { LANES = 12, TICKS = 12 };

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 50.0f);
}

static bool near(const purr_float3 a, const double x, const double y, const double z)
{
    return fabs(a.x - x) < 1e-3 && fabs(a.y - y) < 1e-3 && fabs(a.z - z) < 1e-3;
}

PURR_TEST(box3d_speeds_at_touch)
{
    // The tick each pair meets in, where the lane is about it, and how fast the mover came at the crate
    static const struct { const char *name; int tick; double x, z; } want[LANES] = {
        {"thrown", 0, 5, 0}, {"sent", 0, 2, 0}, {"sent once", 6, 5, 0}, {"sent slower", 6, 5, 0}, {"put and sent", 6, 5, 0},
        {"put", 5, 0, 0}, {"turned", 6, 0, 0}, {"driven", 0, 3, 0}, {"slowed", 6, 1, 0}, {"pushed", 6, 5, 0},
        {"made", 6, 5, 0}, {"holds", 0, 2, 0},
    };
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    for (int i = 0; i < LANES; i++) {
        const purr_float3 crate = w.Speeds.crates.at[i].speed, mover = w.Speeds.movers.at[i].speed;
        const int tick = w.Speeds.crates.at[i].tick;
        const bool right = near(crate, want[i].x, 0, want[i].z) && near(mover, -want[i].x, 0, -want[i].z) &&
                           (want[i].tick ? tick == want[i].tick : tick > 0) && w.Speeds.movers.at[i].tick == tick;
        if (!right)
            printf("    %s: tick %d, the crate heard (%.4f, %.4f, %.4f) and the mover (%.4f, %.4f, %.4f)\n", want[i].name, tick,
                   (double)crate.x, (double)crate.y, (double)crate.z, (double)mover.x, (double)mover.y, (double)mover.z);
        PURR_CHECK(right);
    }
    PURR_CHECK(near(w.Speeds.held.speed, -2, 0, 0)); // A part's: its body's
    purr_world_free(&w);
}

// Played again from each tick, with what the package kept and without: how fast each body was sent the tick before is
// in the match
PURR_TEST(box3d_speeds_replayed)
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
        b3t_keep(from % 2 == 0);
        for (int i = from; i < TICKS; i++) {
            purr_world_tick(&saved[from]);
            if (purr_world_hash(&saved[from]) != went[i]) printf("    from %d: tick %d came out different\n", from, i);
            PURR_REQUIRE(purr_world_hash(&saved[from]) == went[i]);
        }
        purr_world_free(&saved[from]);
    }
    b3t_keep(true);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
PURR_TEST(box3d_speeds_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a);
    purr_world_init(&b, 1.0f / 50.0f);
    b3t_share_from(2);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        PURR_REQUIRE(purr_world_hash(&a) == purr_world_hash(&b));
    }
    b3t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
