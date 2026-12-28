#include <math.h>
#include <stdio.h>
#include <string.h>

#include "bones_2d.h"
#include "purr/pack.h"
#include "purr_test.h"

// 2D colliders on bones (bones_2d.purr): every one is on its body where this tick's pose has the bone, turned and sized
// with it, and is there for what the tick's physics hits.

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

static bool is(const char *what, const purr_float2 v, const float x, const float y)
{
    if (fabsf(v.x - x) < 1e-3f && fabsf(v.y - y) < 1e-3f) return true;
    printf("    %s (%g %g), wanted (%g %g)\n", what, (double)v.x, (double)v.y, (double)x, (double)y);
    return false;
}

// Where the hand's Transform has a point of its object, on the body
static purr_float2 on_hand(const Transform *hand, const float x, const float y)
{
    const float angle = 2 * atan2f(hand->localRotation.value.z, hand->localRotation.value.w), c = cosf(angle), s = sinf(angle);
    const float px = hand->localScale.x * x, py = hand->localScale.y * y;
    return (purr_float2){hand->localPosition.x + c * px - s * py, hand->localPosition.y + s * px + c * py};
}

// A body on the hand of the flipped rig: at half a meter along the hand's x axis, and turned to where that axis goes
static bool on_flipped(const purr_world *w, const int which, const float x, const float y, const float angle)
{
    const Box2D_Body body = purr_get_Box2D_Body(w, w->Rig.flipped.at[which]);
    const float off = remainderf(body.angle - angle, 2 * 3.1415927f);
    if (fabsf(off) >= 1e-3f) printf("    flipped %d turned %g, wanted %g\n", which, (double)body.angle, (double)angle);
    return is("the flipped hand's body is at", body.position, x, y) && fabsf(off) < 1e-3f;
}

PURR_TEST(two_d_colliders_follow_bones)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 16.0f);
    float last = 0;
    int moved = 0;
    for (int tick = 0; tick < 8; tick++) {
        purr_world_tick(&w);
        const Transform hand = purr_get_Transform(&w, w.Rig.hand);
        const Box2D_Circle circle = purr_get_Box2D_Circle(&w, w.Rig.hand);
        const purr_float2 at = on_hand(&hand, 0.5f, 0);
        PURR_CHECK(is("the circle is at", circle.offset, at.x, at.y));
        PURR_CHECK(fabsf(circle.radius - 0.25f * hand.localScale.x) < 1e-3f);
        moved += fabsf(circle.offset.x - last) > 1e-3f;
        last = circle.offset.x;
    }
    PURR_CHECK(moved >= 3);
    // The hand at (1, 1) on the body, turned a quarter, twice its size
    const Box2D_Circle circle = purr_get_Box2D_Circle(&w, w.Rig.hand);
    PURR_CHECK(is("the circle is at", circle.offset, 1, 2) && fabsf(circle.radius - 0.5f) < 1e-3f);
    const Box2D_Polygon box = purr_get_Box2D_Polygon(&w, w.Rig.hand);
    PURR_REQUIRE(purr_list_count(box.points) == 4);
    const purr_float2 *corner = purr_list_at(box.points, 0, sizeof *corner), *across = purr_list_at(box.points, 2, sizeof *across);
    PURR_CHECK(is("the box's corner is at", *corner, 3, 2) && is("...and the one across", *across, -1, 0));
    const Box2D_Capsule capsule = purr_get_Box2D_Capsule(&w, w.Rig.hand);
    PURR_CHECK(is("the capsule is from", capsule.a, 2.5f, 1) && is("...to", capsule.b, -0.5f, 1) && fabsf(capsule.radius - 0.5f) < 1e-3f);
    const Box2D_Segment blade = purr_get_Box2D_Segment(&w, w.Rig.blade);
    PURR_CHECK(is("the blade is from", blade.a, 1, 1) && is("...to", blade.b, 1, 5));
    PURR_CHECK(!w.Rig.metBefore && w.Rig.met);
    // The one with no body: its static body is the bone's place, its shape as large as the bone
    const Box2D_Body ring = purr_get_Box2D_Body(&w, w.Rig.ring);
    const Box2D_Circle around = purr_get_Box2D_Circle(&w, w.Rig.ring);
    PURR_CHECK(is("the ring's body is at", ring.position, 21, 1) && fabsf(ring.angle - 1.5707963f) < 1e-3f);
    PURR_CHECK(is("the ring is at", around.offset, 1, 0) && fabsf(around.radius - 0.5f) < 1e-3f);
    // Under a flipped hip: the hand at (-1, 1), its x axis up and its y axis along x, twice its size
    const float quarter = 1.5707963f;
    PURR_CHECK(on_flipped(&w, 0, 29, 2, quarter));
    PURR_CHECK(on_flipped(&w, 1, 38, -1, 2 * quarter));
    PURR_CHECK(on_flipped(&w, 2, 49, 2, quarter));
    const Transform hand = purr_get_Transform(&w, w.Rig.flipped.at[3]);
    const purr_float2 hand_x = on_hand(&hand, 1, 0), hand_y = on_hand(&hand, 0, 1);
    PURR_CHECK(is("its x goes to", hand_x, -1, 3) && is("...and its y to", hand_y, 1, 1));
    const Transform end = purr_get_Transform(&w, w.Rig.flipped.at[4]);
    PURR_CHECK(is("the arm's end is at", (purr_float2){end.localPosition.x, end.localPosition.y}, 0.5f, 2));
    // Bodies of their own: a kinematic one goes with the hand, its Transform on it as it was to the bit however long that is
    const Transform first = purr_get_Transform(&w, w.Rig.tag);
    PURR_CHECK(is("the tag is held at", (purr_float2){first.localPosition.x, first.localPosition.y}, 0.5f, 0));
    int swung = 0;
    for (int tick = 8; tick < 300; tick++) {
        purr_world_tick(&w);
        const Transform on = purr_get_Transform(&w, w.Rig.tagHand);
        const purr_float2 at = on_hand(&on, 0.5f, 0);
        const Box2D_Body tag = purr_get_Box2D_Body(&w, w.Rig.tag);
        const float angle = 2 * atan2f(on.localRotation.value.z, on.localRotation.value.w);
        PURR_CHECK(is("the tag's body is at", tag.position, 70 + at.x, at.y) && fabsf(tag.angle - angle) < 1e-3f);
        swung += fabsf(angle) > 0.1f && fabsf(angle) < quarter - 0.1f;
    }
    PURR_CHECK(swung > 50);
    const Transform held = purr_get_Transform(&w, w.Rig.tag);
    PURR_CHECK( memcmp(&held, &first, sizeof held) == 0);
    // ...a dynamic one stays where the physics has it, and its Transform too
    const Box2D_Body rag = purr_get_Box2D_Body(&w, w.Rig.rag);
    const Transform limp = purr_get_Transform(&w, w.Rig.rag);
    PURR_CHECK(is("the rag's body is at", rag.position, 80, 1) && is("...its Transform", (purr_float2){limp.localPosition.x, limp.localPosition.y}, 0, 1));
    // ...and one code places is there, and goes on with the hand from there
    purr_world_tick(&w);
    PURR_CHECK(is("the tag knocked away is at", purr_get_Box2D_Body(&w, w.Rig.tag).position, 75, 5));
    const Transform away = purr_get_Transform(&w, w.Rig.tag);
    for (int tick = 0; tick < 3; tick++) {
        purr_world_tick(&w);
        const Transform on = purr_get_Transform(&w, w.Rig.tagHand);
        const purr_float2 at = on_hand(&on, away.localPosition.x, away.localPosition.y);
        PURR_CHECK(is("...and then at", purr_get_Box2D_Body(&w, w.Rig.tag).position, 70 + at.x, at.y));
    }
    purr_world_free(&w);
}
