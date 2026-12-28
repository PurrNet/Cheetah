#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "bones_moved.h"
#include "purr/pack.h"
#include "purr_test.h"

// Shapes on the bones of an animator whose object code moves on its body and sizes (bones_moved.purr): each is where the
// bone is drawn, and as large. In Unity a collider under a bone goes by the Transforms above it, the animator's object's
// among them.

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;
static int ticks;

static bool is(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    if (fabsf(v.x - x) < 1e-3f && fabsf(v.y - y) < 1e-3f && fabsf(v.z - z) < 1e-3f) return true;
    printf("    %s (%g %g %g), wanted (%g %g %g)\n", what, (double)v.x, (double)v.y, (double)v.z, (double)x, (double)y, (double)z);
    return false;
}

// After the tick each tenth begins, the box: where, and how large
static void box_is(const float x, const float y, const float z, const float a, const float b, const float c)
{
    const Box3D_Box box = purr_get_Box3D_Box(&w, w.Rig.box);
    PURR_CHECK(is("the box is at", box.offset, x, y, z) && is("...of", box.size, a, b, c));
}
static void ball_is(const float x, const float y, const float z, const float radius)
{
    const Box3D_Sphere ball = purr_get_Box3D_Sphere(&w, w.Rig.ball);
    PURR_CHECK(is("the ball is at", ball.offset, x, y, z) && fabsf(ball.radius - radius) < 1e-3f);
}
static void hull_is(const float x, const float y, const float z, const float a, const float b, const float c)
{
    const Box3D_HullCollider hull = purr_get_Box3D_HullCollider(&w, w.Rig.hull);
    PURR_CHECK(!hull.off && is("the hull is at", hull.moveOffset, x, y, z) && is("...scaled by", hull.moveScale, a, b, c));
}
static void go(const int to)
{
    for (; ticks <= to * 10 + 2; ticks++) purr_world_tick(&w);
}

PURR_TEST(shapes_on_bones_go_with_the_animators_object)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    // The hand is at (0, 1, 1) in the model, turned a quarter, twice its size: the box half a meter on along its z
    go(0);
    const Transform first = purr_get_Transform(&w, w.Rig.tag);
    PURR_CHECK(is("the tag is held at", first.localPosition, 0, 0, 0.5f));
    box_is(1, 1, 1, 2, 4, 6);
    ball_is(0, 1, 1, 0.25f);
    hull_is(0, 1, 1, 2, 2, 2);
    go(1); // The model twice the size
    box_is(2, 2, 2, 4, 8, 12);
    ball_is(0, 2, 2, 0.5f);
    hull_is(0, 2, 2, 4, 4, 4);
    go(2); // ...its own, a meter up and turned a quarter
    box_is(1, 2, -1, 2, 4, 6);
    ball_is(1, 2, 0, 0.25f);
    hull_is(1, 2, 0, 2, 2, 2);
    go(3); // ...and the body's object twice the size
    box_is(2, 2, 2, 4, 8, 12);
    hull_is(0, 2, 2, 4, 4, 4);
    go(4); // None: as good as nothing, where the model is
    PURR_CHECK(purr_get_Box3D_HullCollider(&w, w.Rig.hull).off && purr_get_Box3D_Sphere(&w, w.Rig.ball).radius < 0.001f);
    go(5); // Three times as long along the model's z, which is the hand's x
    box_is(1, 1, 3, 6, 4, 6);
    ball_is(0, 1, 3, 0.75f);
    hull_is(0, 1, 3, 6, 2, 2);
    go(6); // The hull's object off: its collider is out, though it has a size
    PURR_CHECK(purr_get_Box3D_HullCollider(&w, w.Rig.hull).off);
    go(7); // ...and back
    hull_is(0, 1, 1, 2, 2, 2);
    go(8); // Off, and the model none
    PURR_CHECK(purr_get_Box3D_HullCollider(&w, w.Rig.hull).off);
    for (; ticks <= 92; ticks++) { // Its object on again: nothing is there to meet, in no tick
        purr_world_tick(&w);
        PURR_CHECK(purr_get_Box3D_HullCollider(&w, w.Rig.hull).off);
    }
    // Bodies of their own: a kinematic one goes with the hand, its Transform on it as it was to the bit; a dynamic one is where
    // the physics has it, and its Transform too
    const Box3D_Body tag = purr_get_Box3D_Body(&w, w.Rig.tag);
    const Transform held = purr_get_Transform(&w, w.Rig.tag), limp = purr_get_Transform(&w, w.Rig.rag);
    PURR_CHECK(is("the tag's body is at", tag.position, 21, 1, 1) && fabsf(fabsf(tag.rotation.value.y) - 0.70710678f) < 1e-3f);
    PURR_CHECK(memcmp(&held, &first, sizeof held) == 0);
    PURR_CHECK(is("the rag's body is at", purr_get_Box3D_Body(&w, w.Rig.rag).position, 30, 1, 0) && is("...its Transform", limp.localPosition, 0, 1, 0));
    purr_world_free(&w);
}
