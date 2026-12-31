// Bodies damped once a step, as Unity's are (damping.purr, Physics.dampOnce): pushed by 20 m/s², thrown at 10 m/s, falling, turned
// and spinning, for each damping what Unity 6000.3 did with the same, at 60 steps a second. On the tick's threads too, and
// with C's world made anew from the match's before every tick

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "damping.h"
#include "purr/math.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_forget(void);
void b3t_check(bool on, bool whenever);
void b3t_share_from(int32_t bodies);
int32_t b3t_shared_steps(void);

// The match's hash after the last tick, the same on every platform
#define DAMPING_HASH UINT64_C(0x2e3d0be0eccb01aa)

enum { TICKS = 120 };

#define DT (1.0f / 60.0f)

static const struct { float damping; int tick; float pushed, pushed_at, thrown, thrown_at, falling, turned, spun; } unity[] = {
    {0, 1, 0.33333f, 0.00556f, 10, 0.16667f, -0.16350f, 0.33333f, 10},
    {0, 5, 1.66667f, 0.08333f, 10, 0.83333f, -0.81750f, 1.66667f, 10},
    {0, 30, 10, 2.58333f, 10, 5, -4.90500f, 10, 10},
    {0, 120, 39.99999f, 40.33334f, 10, 20, -19.61999f, 39.99999f, 10},
    {0.05f, 1, 0.33306f, 0.00555f, 9.99167f, 0.16653f, -0.16336f, 0.33306f, 9.99167f},
    {0.05f, 5, 1.66251f, 0.08317f, 9.95840f, 0.83125f, -0.81546f, 1.66251f, 9.95840f},
    {0.05f, 30, 9.87187f, 2.56051f, 9.75300f, 4.93593f, -4.84215f, 9.87187f, 9.75300f},
    {0.05f, 120, 38.04839f, 38.99973f, 9.04800f, 19.02420f, -18.66272f, 38.04839f, 9.04800f},
    {1, 1, 0.32778f, 0.00546f, 9.83333f, 0.16389f, -0.16078f, 0.32778f, 9.83333f},
    {1, 5, 1.58516f, 0.08015f, 9.19399f, 0.79258f, -0.77752f, 1.58516f, 9.19399f},
    {1, 30, 7.78839f, 2.17476f, 6.03981f, 3.89419f, -3.82021f, 7.78839f, 6.03981f},
    {1, 120, 17.04957f, 22.56794f, 1.33074f, 8.52478f, -8.36281f, 17.04957f, 1.33074f},
    {5, 1, 0.30556f, 0.00509f, 9.16667f, 0.15278f, -0.14988f, 0.30556f, 9.16667f},
    {5, 5, 1.29350f, 0.06841f, 6.47228f, 0.64675f, -0.63446f, 1.29350f, 6.47228f},
    {5, 30, 3.39713f, 1.21053f, 0.73509f, 1.69857f, -1.66629f, 3.39713f, 0.73509f},
    {5, 120, 3.66656f, 6.66113f, 0.00029f, 1.83328f, -1.79845f, 3.66656f, 0.00029f},
    {20, 1, 0.22222f, 0.00370f, 6.66667f, 0.11111f, -0.10900f, 0.22222f, 6.66667f},
    {20, 5, 0.57888f, 0.03626f, 1.31687f, 0.28944f, -0.28394f, 0.57888f, 1.31687f},
    {20, 30, 0.66666f, 0.31111f, 0.00005f, 0.33333f, -0.32700f, 0.66666f, 0.00005f},
    {20, 120, 0.66667f, 1.31111f, 0, 0.33333f, -0.32700f, 0.66667f, 0},
    {60, 1, 0, 0, 0, 0, 0, 0, 0},
    {60, 120, 0, 0, 0, 0, 0, 0, 0},
};

static bool near(const float got, const float want, const char *what, const float damping, const int tick)
{
    if (purr_abs_f(got - want) < 0.003f) return true;
    printf("    damping %g, tick %d: %s %g, and Unity's is %g\n", (double)damping, tick, what, (double)got, (double)want);
    return false;
}

// Each body beside Unity's of the same damping, after `tick` ticks
static bool as_unity(const purr_world *w, const int tick)
{
    bool right = true;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Damped(w, e)) continue;
        const Damped its = purr_get_Damped(w, e);
        const Box3D_Body body = purr_get_Box3D_Body(w, e);
        const float x = body.position.x - its.start;
        for (size_t k = 0; k < sizeof unity / sizeof *unity; k++) {
            if (unity[k].tick != tick || unity[k].damping != its.damping) continue;
#define NEAR(got, want, what) right &= near(got, want, what, its.damping, tick)
            if (its.way == Way_Pushed) NEAR(body.velocity.x, unity[k].pushed, "pushed to"), NEAR(x, unity[k].pushed_at, "pushed as far as");
            if (its.way == Way_Thrown) NEAR(body.velocity.x, unity[k].thrown, "thrown, goes"), NEAR(x, unity[k].thrown_at, "thrown as far as");
            // (not how far: gravity comes in each substep, so a fall is a little behind Unity's)
            if (its.way == Way_Falling) NEAR(body.velocity.y, unity[k].falling, "falls at");
            if (its.way == Way_Turned) NEAR(body.angularVelocity.y, unity[k].turned, "turned to");
            if (its.way == Way_Spun) NEAR(body.angularVelocity.y, unity[k].spun, "spun, turns at");
            // Unity's kinematic bodies have no damping
            if (its.way == Way_Kinematic) NEAR(x, (float)tick * DT, "a kinematic body went");
#undef NEAR
        }
    }
    return right;
}

PURR_TEST(box3d_damps_once_a_step_as_unity)
{
    static purr_world w;
    for (int run = 0; run < 2; run++) {
        b3t_forget();
        b3t_check(true, true);
        purr_world_init(&w, DT);
        for (int i = 1; i <= TICKS; i++) {
            if (run) b3t_forget();
            purr_world_tick(&w);
            PURR_CHECK(as_unity(&w, i));
        }
        const uint64_t hash = purr_world_hash(&w);
        printf("    run %d hashes to 0x%016llx\n", run + 1, (unsigned long long)hash);
        PURR_CHECK(hash == DAMPING_HASH);
        purr_world_free(&w);
    }
}

// How fast the body thrown with a damping of 20 goes
static float thrown_at_20(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Damped(w, e)) continue;
        const Damped its = purr_get_Damped(w, e);
        if (its.way == Way_Thrown && its.damping == 20) return purr_get_Box3D_Body(w, e).velocity.x;
    }
    return 0;
}

// Two matches of one program, stepped in turns: one's bodies are damped once a step throughout, and are Unity's to the bit
// with the other beside it, which turns that off and on again as it goes and has either from the very step it says so
PURR_TEST(box3d_damps_once_in_the_match_that_says_so)
{
    static purr_world on, turns;
    b3t_forget();
    b3t_check(true, true);
    purr_world_init(&on, DT);
    purr_world_init(&turns, DT);
    purr_world_tick(&on);
    purr_world_tick(&turns);
    const float substep = 1 / (1 + DT / 4 * 20), in_substeps = substep * substep * substep * substep, once = 1 - DT * 20;
    for (int i = 2; i <= TICKS; i++) {
        purr_world_tick(&on);
        const bool off = i / 3 % 2 == 0;
        turns.Box3D_Physics.dampOnce = !off;
        const float before = thrown_at_20(&turns);
        purr_world_tick(&turns);
        if (before < 0.001f) continue;
        const float left = thrown_at_20(&turns) / before, want = off ? in_substeps : once;
        if (purr_abs_f(left - want) > 0.0005f) printf("    tick %d, %s: %g of its speed left, not %g\n", i, off ? "in substeps" : "once", (double)left, (double)want);
        PURR_CHECK(purr_abs_f(left - want) <= 0.0005f);
    }
    PURR_CHECK(as_unity(&on, TICKS));
    PURR_CHECK(purr_world_hash(&on) == DAMPING_HASH);
    purr_world_free(&on);
    purr_world_free(&turns);
}

#ifdef BOX3D_TEST_JOBS
PURR_TEST(box3d_damps_once_a_step_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world w;
    b3t_forget();
    purr_world_init(&w, DT);
    b3t_share_from(2);
    const int32_t before = b3t_shared_steps();
    for (int i = 0; i < TICKS; i++) purr_world_tick_on(&w, jobs);
    PURR_CHECK(b3t_shared_steps() - before == TICKS);
    PURR_CHECK(purr_world_hash(&w) == DAMPING_HASH);
    b3t_share_from(0);
    purr_world_free(&w);
}
#endif
