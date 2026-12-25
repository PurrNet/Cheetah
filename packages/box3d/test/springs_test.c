// The engines' joint springs as the package's drive, and as they were before it, side by side (springs.purr): where each
// rests, how long it takes and how far it goes past, printed and held to what the numbers say
#include <math.h>
#include <stdio.h>
#include "springs.h"
#include "purr_test.h"

void b3t_check(bool enabled, bool whenever);

enum { RIGS = 15, TICKS = 500, RATE = 50 };

static Box3D_Body body(purr_world *w, int rig)
{
    return purr_get_Box3D_Body(w, *(const purr_entity *)purr_list_at(w->Rigs.bodies, rig, sizeof(purr_entity)));
}

// How far a rig's body has turned down about z in degrees, or gone down in meters
static float gone(const Box3D_Body b, bool turns)
{
    return turns ? -2 * atan2f(b.rotation.value.z, b.rotation.value.w) * 57.2957795f : -b.position.y;
}

static bool near(const char *what, float a, float b, float by)
{
    if (fabsf(a - b) <= by) return true;
    printf("    %s is %.5f, not %.5f\n", what, (double)a, (double)b);
    return false;
}

typedef struct {
    float start, rest, settled, past; // Settled: seconds until it stays within a fiftieth of its way; past: percent of its way
} spring_run;

static spring_run runs[RIGS];

static void run_all(void)
{
    static float went[RIGS][TICKS + 1];
    static bool ran;
    if (ran) return;
    ran = true;
    purr_world w = {0};
    b3t_check(true, true);
    purr_world_init(&w, 1.0f / RATE);
    purr_world_tick(&w);
    for (int t = 0; t <= TICKS; t++) {
        for (int r = 0; r < RIGS; r++) went[r][t] = gone(body(&w, r), r < 3 || r == 5 || r == 6 || r > 12);
        purr_world_tick(&w);
    }
    purr_world_free(&w);
    for (int r = 0; r < RIGS; r++) {
        spring_run *s = &runs[r];
        *s = (spring_run){.start = went[r][0], .rest = went[r][TICKS]};
        const float way = s->rest - s->start;
        for (int t = 0; t <= TICKS; t++) {
            if (fabsf(went[r][t] - s->rest) > 0.02f * fabsf(way)) s->settled = (float)(t + 1) / RATE;
            if (way != 0) s->past = fmaxf(s->past, 100 * (went[r][t] - s->rest) / way);
        }
    }
}

static void show(const char *what, int rig, const char *unit)
{
    printf("    %-34s rests %8.4f %s, settles in %5.2f s, goes %5.1f%% past\n", what, (double)runs[rig].rest, unit, (double)runs[rig].settled, (double)runs[rig].past);
}

// Where 100 newton meters a radian hold a kilogram a meter out: 100 a = 10 cos a, 5.7 degrees down
static float drooped(void)
{
    float a = 0;
    for (int i = 0; i < 50; i++) a = 0.1f * cosf(a);
    return a * 57.2957795f;
}

PURR_TEST(box3d_a_hinges_spring_holds_what_its_stiffness_says)
{
    run_all();
    show("a hinge, Unity's before", 0, "deg");
    show("a hinge, Godot's before", 1, "deg");
    show("a hinge, now", 2, "deg");
    PURR_CHECK(near("the hinge's rest", runs[2].rest, drooped(), 0.01f));
    PURR_CHECK(near("...as Unity's was", runs[2].rest, runs[0].rest, 0.02f));
    PURR_CHECK(near("...in the same time", runs[2].settled, runs[0].settled, 0.05f));
    PURR_CHECK(near("...going as far past", runs[2].past, runs[0].past, 0.5f));
    PURR_CHECK(runs[1].rest > 3.5f * runs[2].rest); // Four times as soft: over the arm it swings on as well
}

PURR_TEST(box3d_a_sliders_spring_holds_what_its_stiffness_says)
{
    run_all();
    show("a slider, Unity's and Godot's before", 3, "m");
    show("a slider, now", 4, "m");
    PURR_CHECK(near("the slider's rest", runs[4].rest, 0.2f, 0.0005f));
    PURR_CHECK(near("...as it was", runs[4].rest, runs[3].rest, 0.0005f));
    PURR_CHECK(near("...in the same time", runs[4].settled, runs[3].settled, 0.05f));
    PURR_CHECK(near("...going as far past", runs[4].past, runs[3].past, 0.5f));
}

PURR_TEST(box3d_a_balls_drive_holds_what_its_stiffness_says_every_way)
{
    run_all();
    show("a configurable joint, before", 5, "deg");
    show("a configurable joint, now", 6, "deg");
    PURR_CHECK(near("the ball's rest", runs[6].rest, drooped(), 0.01f));
    PURR_CHECK(runs[5].rest < 0.75f * runs[6].rest); // As stiff as its mean inertia made it: half as stiff again
}

PURR_TEST(box3d_a_distance_joints_drive_pulls)
{
    run_all();
    show("a SpringJoint, before", 7, "m");
    show("a SpringJoint, now", 8, "m");
    PURR_CHECK(near("the spring's rest", runs[8].rest, 0.225f, 0.0005f));
    PURR_CHECK(near("...as it was", runs[8].rest, runs[7].rest, 0.0005f));
    PURR_CHECK(near("...in the same time", runs[8].settled, runs[7].settled, 0.05f));
    PURR_CHECK(near("one that only pulls", runs[9].rest, 1.2f, 0.004f));
}

PURR_TEST(box3d_a_drive_damps_alone_and_holds_its_most)
{
    run_all();
    // For 501 ticks. A damper of 10 under 10 newtons goes down a meter a second, a tenth of a second behind
    const float seconds = (TICKS + 1.0f) / RATE;
    PURR_CHECK(near("a damper alone", runs[10].rest, seconds - 0.1f, 0.02f));
    // Falling at 10, and pushed down at 5 more or 2.5 more
    PURR_CHECK(near("a most of acceleration", runs[11].rest, 0.5f * 15 * seconds * seconds, 1));
    PURR_CHECK(near("a most of force", runs[12].rest, 0.5f * 12.5f * seconds * seconds, 1));
}

PURR_TEST(box3d_a_drive_of_no_end_of_damping_is_a_motor)
{
    run_all();
    printf("    a motor of 30 newton meters turns to %.4f degrees, and as a drive to %.4f\n", (double)runs[13].rest, (double)runs[14].rest);
    PURR_CHECK(near("the motor's angle", runs[14].rest, runs[13].rest, 0.05f));
}
