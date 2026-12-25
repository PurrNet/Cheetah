// Where Box2D centers a body's weight (centers.purr), as Unity's Rigidbody2D.centerOfMass and worldCenterOfMass read
// it, each as Unity 6000.0.85f2 gave it for the same colliders: a box a meter from the body's place is centered there,
// in the body's frame and in the world as the body is turned; a box and a ball 2 m above it by their areas (Unity's
// (0, 0.8798017)); a kinematic body's at its place, as Box2D turns one; and a body Box2D has no such body of yet, at
// its place. The same from a world made from the match's image.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "centers.h"
#include "purr/math.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

static bool near2(const purr_float2 v, const float x, const float y, const float within)
{
    if (purr_abs_f(v.x - x) <= within && purr_abs_f(v.y - y) <= within) return true;
    printf("    (%.7f, %.7f), not (%.7f, %.7f)\n", (double)v.x, (double)v.y, (double)x, (double)y);
    return false;
}

static void asked(const bool forgetting)
{
    purr_world w = {0};
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(&w, 1.0f / 60.0f);
    while (w.Centers.tick < 3) {
        if (forgetting) b2t_forget();
        purr_world_tick(&w);
        (void)purr_world_hash(&w);
    }
    const Centers c = w.Centers;
    printf("    the offset box's (%.7f, %.7f), in the world (%.7f, %.7f); the pair's (%.7f, %.7f)\n", (double)c.offsetLocal.x,
           (double)c.offsetLocal.y, (double)c.offsetWorld.x, (double)c.offsetWorld.y, (double)c.pairLocal.x, (double)c.pairLocal.y);
    PURR_CHECK(near2(c.offsetLocal, 1, 0, 1e-6f));
    PURR_CHECK(near2(c.offsetWorld, 1, 10, 1e-6f));
    PURR_CHECK(near2(c.pairLocal, 0, 0.8798017f, 1e-6f));
    PURR_CHECK(near2(c.turnedLocal, 1, 0, 1e-6f));
    // ...in the world, turned 30 degrees: the package turns a body to the angle it's given by the framework's sines, and
    // reads it back by Box2D's arctangent, a hair off (29.998966 degrees: its worst is 0.0016, 2.8e-5 radians)
    const float angle = purr_get_Box2D_Body(&w, c.turned).angle;
    printf("    the box turned 30 degrees reads back %.6f\n", (double)(angle * 57.2957795f));
    PURR_CHECK(purr_abs_f(angle - 0.52359878f) < 3e-5f);
    PURR_CHECK(near2(c.turnedWorld, 10.8660254f, 10.5f, 3e-5f));
    PURR_CHECK(near2(c.stillLocal, 0, 0, 0));
    PURR_CHECK(near2(c.lateLocal, 0, 0, 0));
    PURR_CHECK(near2(c.lateWorld, 20, 10, 0));
    purr_world_free(&w);
}

PURR_TEST(box2d_centers)
{
    asked(false);
}

// ...with C's world made from the match's image before every tick
PURR_TEST(box2d_centers_from_the_image)
{
    asked(true);
}
