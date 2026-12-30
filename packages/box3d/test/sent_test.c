// How fast a kinematic body that's sent to a place says it goes (sent.purr), as every engine says of one: as fast as the
// step took it there, from that step until the next, which leaves it still unless it's sent on. Let go of in between, it
// goes on at that speed, a push on top of it, as in Unity, Godot and Unreal, unless code gives it another; anything else
// that's done to it leaves it where it is. Box3D's own body is still all along, so nothing carries it past its place. And a match set back to a
// snapshot of any of those ticks, or whose C world is made again before every tick, or whose steps are shared out, goes
// the same way.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "sent.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
bool b3t_body_motion(int64_t id, float *out);
void b3t_share_from(int32_t bodies);

enum { LANES = 11, TICKS = 24 }; // Each lane but the slow one's

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Sent.tick < tick) purr_world_tick(w);
}

static bool near(const float a, const float b)
{
    return fabsf(a - b) < 2e-3f;
}

static bool goes(purr_world *w, const char *what, const int lane, const float x, const float z, const float turns)
{
    const Box3D_Body b = purr_get_Box3D_Body(w, w->Sent.bodies.at[lane]);
    const bool right = near(b.velocity.x, x) && near(b.velocity.y, 0) && near(b.velocity.z, z) && near(b.angularVelocity.x, 0)
                       && near(b.angularVelocity.y, turns) && near(b.angularVelocity.z, 0);
    if (!right)
        printf("    %s: after tick %d it goes (%g, %g, %g) and turns %g, not (%g, 0, %g) and %g\n", what, w->Sent.tick, (double)b.velocity.x,
               (double)b.velocity.y, (double)b.velocity.z, (double)b.angularVelocity.y, (double)x, (double)z, (double)turns);
    return right;
}

static const char *const names[LANES] = {"stops", "let go", "thrown", "waits", "turns", "put", "turned off", "disabled", "goes", "heavy", "rests"};

PURR_TEST(box3d_sent_says_how_fast_it_goes)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 3);
    for (int i = 0; i < LANES; i++) PURR_CHECK(goes(&w, names[i], i, 0, 0, 0));
    for (int tick = 4; tick < 10; tick++) {
        tick_to(&w, tick);
        for (int i = 0; i < LANES; i++) {
            PURR_CHECK(goes(&w, names[i], i, 3, 0, i == Way_Turns ? 6 : 0));
            float motion[13] = {0};
            PURR_REQUIRE(b3t_body_motion(purr_get_Box3D_Body(&w, w.Sent.bodies.at[i]).id, motion));
            for (int k = 7; k < 13; k++) PURR_CHECK(motion[k] == 0); // Box3D's own goes nowhere by itself
            PURR_CHECK(w.Sent.own.at[i].x == 0 && w.Sent.own.at[i].y == 0 && w.Sent.own.at[i].z == 0);
        }
    }
    const float at = purr_get_Box3D_Body(&w, w.Sent.bodies.at[Way_Stops]).position.x;

    // How fast each goes from tick 10 on, but the one that turned, and still where it isn't said
    static const struct { float x, z; } want[LANES] = {
        [Way_LetGo] = {.x = 3}, [Way_Thrown] = {.x = 6}, [Way_Goes] = {.z = 6}, [Way_Heavy] = {.x = 4.5f},
    };
    static const int when[3] = {10, 11, 16};
    for (int k = 0; k < 3; k++) {
        tick_to(&w, when[k]);
        for (int i = 0; i < LANES; i++) {
            if (i != Way_Turns) PURR_CHECK(goes(&w, names[i], i, want[i].x, want[i].z, 0));
        }
        // What turned goes on as fast as the middle of its box went, a meter from what it was turned about, and turning
        const float c = 0.82533561f, s = 0.56464247f; // Of the 0.6 it was turned by
        PURR_CHECK(goes(&w, names[Way_Turns], Way_Turns, 3 - 6 * s, -6 * c, 6));
    }
    static const float further[LANES] = {[Way_Put] = 5};
    for (int i = 0; i < LANES; i++) {
        if (i == Way_LetGo || i == Way_Thrown || i == Way_Heavy || i == Way_Turns) continue;
        const float x = purr_get_Box3D_Body(&w, w.Sent.bodies.at[i]).position.x;
        if (!near(x, at + further[i])) printf("    %s: it's at %g, not %g\n", names[i], (double)x, (double)(at + further[i]));
        PURR_CHECK(near(x, at + further[i])); // Not past its place
    }
    PURR_CHECK(!purr_has_Box3D_Off(&w, w.Sent.bodies.at[Way_TurnedOff]));
    purr_world_free(&w);
}

// One sent so slowly that Box3D would have it asleep after half a second gets there each tick all the same, and says how fast
PURR_TEST(box3d_sent_slowly)
{
    purr_world w = {0};
    start(&w);
    for (int tick = 1; tick <= 100; tick++) {
        tick_to(&w, tick);
        const Box3D_Body b = purr_get_Box3D_Body(&w, w.Sent.bodies.at[Way_Slow]);
        const bool right = fabsf(b.position.x - 0.0005f * (float)tick) < 1e-6f && fabsf(b.velocity.x - 0.03f) < 1e-5f && !b.asleep;
        if (!right) printf("    tick %d: at %g, going %g%s\n", tick, (double)b.position.x, (double)b.velocity.x, b.asleep ? ", asleep" : "");
        PURR_REQUIRE(right);
    }
    purr_world_free(&w);
}

// Played again from each tick, with what the package kept, without, and with C's world made again before every tick
PURR_TEST(box3d_sent_replayed)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        purr_world_copy(&saved[i], &w);
    }
    for (int way = 0; way < 3; way++) {
        b3t_keep(way != 1);
        for (int from = 2; from < 16; from++) {
            purr_world b = {0};
            purr_world_copy(&b, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 2) b3t_forget();
                purr_world_tick(&b);
                if (purr_world_hash(&b) != went[i]) printf("    way %d from tick %d: tick %d came out different\n", way, from, i);
                PURR_REQUIRE(purr_world_hash(&b) == went[i]);
            }
            purr_world_free(&b);
        }
    }
    b3t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
PURR_TEST(box3d_sent_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a);
    purr_world_init(&b, 1.0f / 60.0f);
    b3t_share_from(1);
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
