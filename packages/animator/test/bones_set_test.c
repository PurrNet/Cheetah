#include <math.h>
#include <stdio.h>

#include "bones_set.h"
#include "purr/pack.h"
#include "purr_test.h"

// Bones code moves after the animator's step (bones_set.purr): one pose, in the entities under the bone, the shapes the
// physics steps, the package's functions and what a machine shows, for that tick alone.

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static purr_world w;
static purr_local local;
static purr_views views;
static int ticks;

static bool is(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    if (fabsf(v.x - x) < 1e-4f && fabsf(v.y - y) < 1e-4f && fabsf(v.z - z) < 1e-4f) return true;
    printf("    tick %d: %s (%g %g %g), wanted (%g %g %g)\n", ticks, what, (double)v.x, (double)v.y, (double)v.z, (double)x, (double)y, (double)z);
    return false;
}

// Ticks to one in the middle of a plan's ten
static void go(const int to)
{
    for (; ticks < to * 10 + 5; ticks++) purr_world_tick(&w);
}

// Where the hand is in the object, everywhere it's asked for. `hit`: ...by the tick's physics
static void hand_is(const float x, const float y, const float z, const bool hit)
{
    const Arms arms = purr_get_Arms(&w, w.Rig.body);
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(is("the hand is at", arms.handAt, x, y, z) && is("the hand shows at", local.Shows.hand, x, y, z));
    if (hit) {
        PURR_CHECK(is("the finger is at", arms.fingerAt, 7 + x, y, z));
        PURR_CHECK(is("the box is at", purr_get_Box3D_Box(&w, w.Rig.box).offset, x, y, z));
        PURR_CHECK(is("the tag's body is at", purr_get_Box3D_Body(&w, w.Rig.tag).position, 7 + x, y, z));
    }
    PURR_CHECK(is("the ball is at", purr_get_Box3D_Sphere(&w, w.Rig.ball).offset, 0, 0, 0));
}

PURR_TEST(a_bone_code_moves_moves_what_is_on_it)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    purr_local_init(&local);
    go(0);
    hand_is(0, 3, 1, true);
    PURR_CHECK(purr_get_Arms(&w, w.Rig.body).set == 0);
    const purr_float3 gun = purr_get_Arms(&w, w.Rig.body).gunAt;
    go(1); // Turned: the hand's out along x
    hand_is(1, 3, 0, true);
    PURR_CHECK(purr_get_Arms(&w, w.Rig.body).set == 1);
    go(2); // A meter up, and as the animation turns it
    hand_is(0, 4, 1, true);
    go(3); // After the physics: what's asked for after that has it
    hand_is(1, 3, 0, false);
    PURR_CHECK(is("the box was at", purr_get_Box3D_Box(&w, w.Rig.box).offset, 0, 3, 1));
    go(4); // The animation's own again, and the gun a meter along the object's z from where it was on the hand
    hand_is(0, 3, 1, true);
    PURR_CHECK(is("the gun is at", purr_get_Arms(&w, w.Rig.body).gunAt, gun.x, gun.y, gun.z + 1));
    go(6);
    PURR_CHECK(is("the gun stays at", purr_get_Arms(&w, w.Rig.body).gunAt, gun.x, gun.y, gun.z + 1));
    purr_local_free(&local);
    purr_world_free(&w);
}
