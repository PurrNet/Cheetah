#include <math.h>
#include <stdio.h>

#include "bones_sized.h"
#include "purr/pack.h"
#include "purr_test.h"

// Shapes on the bones of an animator whose own size code sets (bones_sized.purr): each is as large as the code has it, by its
// object's scale and the pose's, and where the bone is.

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;

static bool is(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    if (fabsf(v.x - x) < 1e-3f && fabsf(v.y - y) < 1e-3f && fabsf(v.z - z) < 1e-3f) return true;
    printf("    %s (%g %g %g), wanted (%g %g %g)\n", what, (double)v.x, (double)v.y, (double)v.z, (double)x, (double)y, (double)z);
    return false;
}

// Which way a capsule stands on its body, to within its two ends
static bool stands(const purr_quaternion q, const float x, const float y, const float z)
{
    const purr_float3 up = {2 * (q.value.x * q.value.y - q.value.z * q.value.w), 1 - 2 * (q.value.x * q.value.x + q.value.z * q.value.z),
                            2 * (q.value.y * q.value.z + q.value.x * q.value.w)};
    const float sign = up.x * x + up.y * y + up.z * z < 0 ? -1.0f : 1.0f;
    return is("the capsule stands along", (purr_float3){sign * up.x, sign * up.y, sign * up.z}, x, y, z);
}

PURR_TEST(shapes_on_bones_have_the_size_code_gives)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    int tick = 0;
    // The hand is at (0, 1, 1), its x the body's -z and its z the body's x, twice its size
    for (; tick < 5; tick++) purr_world_tick(&w);
    Box3D_Box box = purr_get_Box3D_Box(&w, w.Rig.box);
    Box3D_Sphere ball = purr_get_Box3D_Sphere(&w, w.Rig.ball);
    Box3D_Capsule capsule = purr_get_Box3D_Capsule(&w, w.Rig.capsule);
    PURR_CHECK(is("the box is at", box.offset, 1, 1, 1) && is("...of", box.size, 2, 4, 6));
    const Box3D_Box steady = purr_get_Box3D_Box(&w, w.Rig.steady);
    PURR_CHECK(is("the one that doesn't grow is at", steady.offset, 0.5f, 1, 1) && is("...of", steady.size, 1, 2, 3));
    PURR_CHECK(is("the ball is at", ball.offset, 0, 3, 1) && fabsf(ball.radius - 1.5f) < 1e-3f);
    PURR_CHECK(stands(capsule.rotation, 0, 1, 0) && fabsf(capsule.radius - 1) < 1e-3f && fabsf(capsule.height - 4) < 1e-3f);
    for (; tick < 15; tick++) purr_world_tick(&w);
    box = purr_get_Box3D_Box(&w, w.Rig.box);
    ball = purr_get_Box3D_Sphere(&w, w.Rig.ball);
    capsule = purr_get_Box3D_Capsule(&w, w.Rig.capsule);
    PURR_CHECK(is("the box is at", box.offset, 0, 1, 1) && is("...of", box.size, 2, 2, 2));
    // Its center 1 along its x, by its object's 2 and the hand's
    PURR_CHECK(is("the ball is at", ball.offset, 0, 3, -3) && fabsf(ball.radius - 6) < 1e-3f);
    PURR_CHECK(stands(capsule.rotation, 1, 0, 0) && fabsf(capsule.radius - 1) < 1e-3f && fabsf(capsule.height - 6) < 1e-3f);
    for (; tick < 25; tick++) purr_world_tick(&w);
    capsule = purr_get_Box3D_Capsule(&w, w.Rig.capsule);
    PURR_CHECK(fabsf(capsule.radius - 1) < 1e-3f && fabsf(capsule.height - 6) < 1e-3f); // -3 is as long as 3, as in Unity
    purr_world_free(&w);
}
