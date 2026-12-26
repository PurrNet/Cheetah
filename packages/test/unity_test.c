// The Purr a physics package adds to a Unity project (its unity.json's
// "source": a body starts where its entity's Transform is, and the Transform
// follows the body), in a match, for each package's game (box3d/test/unity.purr,
// box2d/test/unity.purr): what purr unity compiles, taken from the file by the
// build.
//
// A Transform is what a Unity project shows a GameObject by, so it has to be
// where the body is at the end of the tick that moved it. FollowTransform's
// place in the stage was a number once, and went stale as the package's own
// systems were numbered again: it then ran before the step, and every
// GameObject was shown where its body had been a tick before.
// purr_cli_unity_physics holds the order; this holds what the order is for.
//
// And what a tick costs in which nothing moved, with a level of static bodies and bodies at rest on them, each
// on an entity with a Transform: no page of a Transform is the match's own after it, so a snapshot of that tick
// has none to keep and the wire none to carry, and what FollowTransform took for each body is printed.
//
// The games have a body under an entity with a Transform of its own, so they're compiled as a Unity project is:
// where an entity is asks what's above it. That body is held to the world's place under a cart that goes and
// turns; and Box2D's turn about z, which the package writes with fewer sines than `quaternion.Euler` takes, is
// held to Euler's bits.
//
// And a post, a static body, that code slides by its Transform, as Unity code moves a collider with no Rigidbody:
// its Transform stays where the code put it and its body goes there, in the physics world too (a ray down meets it).
// But not a joint's own static body, which the bake puts under the body it holds to the world: it stays where it
// began. And in 2D a floor turned a quarter of a radian, which nothing moves: its body isn't written in any tick
// after its first step, and the box on it falls asleep.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "unity.h"
#include "purr/jobs.h"
#include "purr/profile.h"
#include "purr_test.h"

#define DT (1.0f / 60.0f)

#if UNITY_GLUE_3D
typedef Box3D_Body BODY;
#define BODY_GET purr_get_Box3D_Body
#define TEST_NAME box3d_in_unity_a_transform_is_where_its_body_is_each_tick
#define REST_NAME box3d_in_unity_a_tick_at_rest_writes_no_transform
#define UNDER_NAME box3d_in_unity_a_body_under_a_transform_is_where_the_world_has_it
#define ARM_NAME box3d_in_unity_a_static_body_turns_with_the_object_above_it
#define PHYSICS Box3D_Physics
#define PACKAGE "Box3D."
// The game's archetypes with a body (unity.h): the level's, the crates on it, the riders, the ball
#define TABLES(DO) \
    DO(arch0_Box3D_Body_Box3D_Box_Transform) DO(arch1_Box3D_Body_Box3D_Box_Crate_Transform) DO(arch3_Box3D_Body_Box3D_Box_Rider_Transform) \
    DO(arch4_Box3D_Body_Box3D_Box_Ball_Transform)
#else
typedef Box2D_Body BODY;
#define BODY_GET purr_get_Box2D_Body
#define TEST_NAME box2d_in_unity_a_transform_is_where_its_body_is_each_tick
#define REST_NAME box2d_in_unity_a_tick_at_rest_writes_no_transform
#define UNDER_NAME box2d_in_unity_a_body_under_a_transform_is_where_the_world_has_it
#define ARM_NAME box2d_in_unity_a_static_body_turns_with_the_object_above_it
#define PHYSICS Box2D_Physics
#define PACKAGE "Box2D."
// ...and the turned floor and the box at rest on it
#define TABLES(DO) \
    DO(arch0_Box2D_Body_Box2D_Box_Transform) DO(arch1_Box2D_Body_Box2D_Box_Crate_Transform) DO(arch3_Box2D_Body_Box2D_Box_Rider_Transform) \
    DO(arch4_Box2D_Body_Box2D_Box_Ball_Transform) DO(arch6_Box2D_Body_Box2D_Box_Tilt_Transform) DO(arch7_Box2D_Body_Box2D_Box_Leaner_Transform)
#endif
#define NAMED_TEST(name) PURR_TEST(name) // TEST_NAME expanded first

static purr_world world;

static purr_entity the_ball(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Ball(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity the_post(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Post(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity the_swing(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Swing(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity the_anchor(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Anchor(w, e)) return e;
    }
    return (purr_entity){0};
}

#if !UNITY_GLUE_3D
static purr_entity the_tilt(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Tilt(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity the_leaner(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Leaner(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity the_placed(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Placed(w, e)) return e;
    }
    return (purr_entity){0};
}
#endif

// Whether the Transform says, to the bit, what the package's FollowTransform writes of this body
static bool follows(const Transform *t, const BODY *body)
{
#if UNITY_GLUE_3D
    return memcmp(&t->localPosition, &body->position, sizeof body->position) == 0
           && memcmp(&t->localRotation, &body->rotation, sizeof body->rotation) == 0;
#else
    const purr_quaternion turned = purr_euler_q((purr_float3){0, 0, body->angle});
    return memcmp(&t->localPosition.x, &body->position.x, sizeof(float)) == 0
           && memcmp(&t->localPosition.y, &body->position.y, sizeof(float)) == 0 && t->localPosition.z == 3.0f // Its z is kept
           && memcmp(&t->localRotation, &turned, sizeof turned) == 0;
#endif
}

NAMED_TEST(TEST_NAME)
{
    enum { TICKS = 240 };
    purr_world_init(&world, DT);
    int moved = 0;
    int turned = 0;
    bool began = false;
    int unstepped = 0;
    world.Plan.slide = true; // The post slides (unity.purr)
    world.Plan.hang = true; // ...and a body hangs from a joint to the world
    bool hung = false;
    BODY held = {0}; // The joint's own body, where it began
    int swung = 0; // Ticks the hung body went in
    float last_x = 0.0f;
    float stretched = 0.0f; // The most the joint let the body from 2 meters of the place it hangs from
#if !UNITY_GLUE_3D
    BODY tilted = {0}; // The turned floor's body after its first step
    int written = 0; // Ticks after that whose body of it wasn't that, to the bit
    int put_back = 0; // Ticks after code placed a static body by its component that it wasn't there
#endif
    BODY before = {0};
    for (int tick = -1; tick < TICKS; tick++) {
        if (tick >= 0) purr_world_tick(&world); // Tick -1 is the match as the scene spawned it, before the first
#if !UNITY_GLUE_3D
        const purr_entity tilt = the_tilt(&world);
        if (!purr_entity_is_null(tilt)) {
            const BODY b = BODY_GET(&world, tilt);
            if (tilted.id == 0) tilted = b;
            else if (memcmp(&b, &tilted, sizeof b) != 0) written++;
        }
        const purr_entity placed = the_placed(&world);
        if (tick >= 100 && !purr_entity_is_null(placed)) {
            const BODY b = BODY_GET(&world, placed);
            if (b.position.x != -22.0f || b.position.y != 21.5f || fabsf(b.angle - 0.5f) > 1e-6f) put_back++;
        }
#endif
        const purr_entity swing = the_swing(&world);
        const purr_entity anchor = the_anchor(&world);
        if (!purr_entity_is_null(swing) && !purr_entity_is_null(anchor)) {
            const BODY s = BODY_GET(&world, swing);
            const BODY a = BODY_GET(&world, anchor);
            if (s.id != 0 && a.id != 0) {
                if (!hung) {
                    held = a;
                    hung = true;
#if UNITY_GLUE_3D
                } else if (memcmp(&a.position, &held.position, sizeof a.position) != 0 || memcmp(&a.rotation, &held.rotation, sizeof a.rotation) != 0) {
                    printf("    tick %d: the joint's own body is at (%g, %g, %g), not where it began (%g, %g, %g)\n", tick, (double)a.position.x,
                           (double)a.position.y, (double)a.position.z, (double)held.position.x, (double)held.position.y, (double)held.position.z);
                    PURR_REQUIRE(false);
                }
                const float dz = s.position.z - a.position.z;
#else
                } else if (memcmp(&a.position, &held.position, sizeof a.position) != 0 || memcmp(&a.angle, &held.angle, sizeof a.angle) != 0) {
                    printf("    tick %d: the joint's own body is at (%g, %g), not where it began (%g, %g)\n", tick, (double)a.position.x,
                           (double)a.position.y, (double)held.position.x, (double)held.position.y);
                    PURR_REQUIRE(false);
                }
                const float dz = 0.0f;
#endif
                if (s.position.x != last_x) swung++;
                last_x = s.position.x;
                const float dx = s.position.x - a.position.x, dy = s.position.y - a.position.y;
                const float off = fabsf(sqrtf(dx * dx + dy * dy + dz * dz) - 2.0f);
                if (off > stretched) stretched = off;
            }
        }
        const purr_entity ball = the_ball(&world);
        if (purr_entity_is_null(ball)) continue;
        const BODY body = BODY_GET(&world, ball);
        const Transform t = purr_get_Transform(&world, ball);
        if (body.id == 0) { // Not stepped yet
            // Where its Transform has it already, not where its Body said (9, 9, 9), as code that runs before the
            // step reads it in the next tick (a Start, a FixedUpdate in the first tick: each package's PlaceAtSpawn)
#if UNITY_GLUE_3D
            PURR_CHECK(follows(&t, &body));
#else
            // ...in x and y, and turned as it's turned about z: the angle of its quaternion, Euler's 0.5 again to
            // within a float's rounding
            PURR_CHECK(body.position.x == t.localPosition.x && body.position.y == t.localPosition.y);
            PURR_CHECK(fabsf(body.angle - 0.5f) < 1e-6f);
#endif
            unstepped++;
            continue;
        }
        if (!began) {
            // It started where its Transform had it, not where its Body said (9, 9): a step of its fall from there
            PURR_CHECK(body.position.x > 0.99f && body.position.x < 1.1f && body.position.y > 3.9f && body.position.y <= 4.0f);
#if UNITY_GLUE_3D
            PURR_CHECK(body.position.z > 1.99f && body.position.z < 2.1f);
            PURR_CHECK(body.rotation.value.x != 0.0f && body.rotation.value.z != 0.0f); // Turned as the Transform was
#else
            PURR_CHECK(body.angle > 0.45f && body.angle < 0.6f);
#endif
            began = true;
        } else {
            if (memcmp(&body.position, &before.position, sizeof body.position) != 0) moved++;
#if UNITY_GLUE_3D
            if (memcmp(&body.rotation, &before.rotation, sizeof body.rotation) != 0) turned++;
#else
            if (body.angle != before.angle) turned++;
#endif
        }
        // In this tick: the place the step just left the body, not the one before it
        if (!follows(&t, &body)) {
            printf("    tick %d: the Transform is at (%g, %g, %g) and the body at (%g, %g): a tick ago it was at (%g, %g)\n", tick,
                   (double)t.localPosition.x, (double)t.localPosition.y, (double)t.localPosition.z, (double)body.position.x,
                   (double)body.position.y, (double)before.position.x, (double)before.position.y);
        }
        PURR_REQUIRE(follows(&t, &body));
        if (tick == 151) PURR_CHECK(body.position.x < -2.0f && body.position.y > 5.0f); // Where code put it (unity.purr)
        before = body;
    }
    PURR_CHECK(began);
    // It fell, bounced and rolled: a Transform a tick behind would have been somewhere else in every one of these
    printf("    the body moved in %d of %d ticks and turned in %d\n", moved, TICKS, turned);
    PURR_CHECK(moved > 60 && turned > 60);
    PURR_CHECK(unstepped == 1); // Seen once between its spawn and its first step
    // The post code slides by its Transform before each step (unity.purr, Slide), a static body: its Transform is where
    // the code put it, 0.05 meters a tick, not put back where the body was, and its body is there (StaticAtTransform),
    // in Box3D's world too: a ray down where it comes meets it
    const purr_entity post = the_post(&world);
    PURR_REQUIRE(!purr_entity_is_null(post));
    float slid = -6.0f;
    for (int i = 0; i < TICKS; i++) slid = slid + 0.05f;
    const Transform pt = purr_get_Transform(&world, post);
    const BODY pb = BODY_GET(&world, post);
#if UNITY_GLUE_3D
    PURR_CHECK(pt.localPosition.x == slid && pt.localPosition.y == 0.5f && pt.localPosition.z == 6.0f);
#else
    PURR_CHECK(pt.localPosition.x == slid && pt.localPosition.y == 20.5f && pt.localPosition.z == 3.0f);
#endif
    PURR_CHECK(follows(&pt, &pb));
    printf("    the ray down at x = 4 met the post on tick %d\n", world.Spot.tick);
    PURR_CHECK(purr_entity_equal(world.Spot.met, post));
    // The joint's own static body (unity.purr, Hang) stayed where it began, where its Transform was at its first step
    // (once dragged by then), in every tick: not taken along by its Transform, which code drags 0.05 meters a tick
#if UNITY_GLUE_3D
    const double held_z = (double)held.position.z;
#else
    const double held_z = 0.0;
#endif
    printf("    the hung body went in %d ticks, its joint's own body stayed at (%g, %g, %g), and it was %g meters off 2 from it at most\n",
           swung, (double)held.position.x, (double)held.position.y, held_z, (double)stretched);
    PURR_CHECK(hung && swung > 100 && stretched < 0.05f);
#if UNITY_GLUE_3D
    PURR_CHECK(held.position.x == -10.0f + 0.05f && held.position.y == 8.0f && held.position.z == -6.0f);
#else
    PURR_CHECK(held.position.x == -10.0f + 0.05f && held.position.y == 8.0f && held.angle == 0.0f);
    // The turned floor: its body as its first step left it in every tick after, and the box on it asleep
    const purr_entity leaner = the_leaner(&world);
    PURR_REQUIRE(!purr_entity_is_null(leaner));
    const BODY lb = BODY_GET(&world, leaner);
    printf("    the turned floor's body was written in %d ticks after its first step; the box on it is at (%g, %g), %s\n", written,
           (double)lb.position.x, (double)lb.position.y, lb.asleep ? "asleep" : "awake");
    PURR_CHECK(tilted.id != 0 && written == 0);
    PURR_CHECK(lb.asleep && lb.position.y > 0.0f);
    // The static body code placed by its component in tick 100 (unity.purr, Place) stayed there in every tick after,
    // not put back where its Transform was, and its Transform went there, turned as it is
    const purr_entity placed = the_placed(&world);
    PURR_REQUIRE(!purr_entity_is_null(placed));
    const BODY plb = BODY_GET(&world, placed);
    const Transform plt = purr_get_Transform(&world, placed);
    const float plt_angle = 2.0f * purr_atan2_f(plt.localRotation.value.z, plt.localRotation.value.w);
    printf("    the static body code placed is at (%g, %g) turned %.9g, its Transform at (%g, %g, %g) turned %.9g; %d ticks it wasn't there\n",
           (double)plb.position.x, (double)plb.position.y, (double)plb.angle, (double)plt.localPosition.x, (double)plt.localPosition.y,
           (double)plt.localPosition.z, (double)plt_angle, put_back);
    PURR_CHECK(put_back == 0);
    PURR_CHECK(plt.localPosition.x == plb.position.x && plt.localPosition.y == plb.position.y && plt.localPosition.z == 3.0f);
    PURR_CHECK(fabsf(plt_angle - 0.5f) < 1e-6f);
#endif
    purr_world_free(&world);
}

static purr_entity the_rider(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Rider(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity the_cart(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Cart(w, e)) return e;
    }
    return (purr_entity){0};
}

static bool near(const float a, const float b)
{
    return fabsf(a - b) <= 1e-3f * (1.0f + fabsf(b));
}

static purr_quaternion turn_of(const BODY *body)
{
#if UNITY_GLUE_3D
    return body->rotation;
#else
    return purr_euler_q((purr_float3){0, 0, body->angle});
#endif
}

// Whether two quaternions are one turn, to within a float's rounding: q and -q are
static bool same_place_turned(const purr_quaternion a, const purr_quaternion b)
{
    const float dot = a.value.x * b.value.x + a.value.y * b.value.y + a.value.z * b.value.z + a.value.w * b.value.w;
    return fabsf(dot) > 1.0f - 1e-5f;
}

// A body under an entity with a Transform of its own, as a prefab's nested object is, is where the physics world
// has it whatever is above it, and its Transform says the place under its parent that puts it there. The cart
// above the rider goes and turns every tick and is twice the size (unity.purr): the rider falls straight down as
// any body does, and its Transform, taken through the cart's as that is at the tick's end, is where the body is.
NAMED_TEST(UNDER_NAME)
{
    enum { TICKS = 120 };
    purr_world_init(&world, DT);
    world.Plan.riders = 1;
    world.Plan.turning = true;
    bool began = false;
    BODY first = {0};
    BODY before = {0};
    int fell = 0;
#if !UNITY_GLUE_3D
    int below = 0;
#endif
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&world);
        const purr_entity rider = the_rider(&world);
        const purr_entity cart = the_cart(&world);
        if (purr_entity_is_null(rider) || purr_entity_is_null(cart)) continue;
        const BODY body = BODY_GET(&world, rider);
        if (body.id == 0) continue; // Not stepped yet
        const Transform t = purr_get_Transform(&world, rider);
        const Transform above = purr_get_Transform(&world, cart);
        const purr_float4x4 to_world = purr_trs_f4x4(above.localPosition, purr_normalize_q(above.localRotation), above.localScale);
        const purr_float3 at = purr_transform_f4x4(to_world, t.localPosition);
        if (!began) {
            first = body;
            began = true;
        } else if (body.position.y < before.position.y) fell++;
        // Straight down: nothing of the cart's going or turning is the body's
        PURR_CHECK(body.position.x == first.position.x);
        if (!near(at.x, body.position.x) || !near(at.y, body.position.y)) {
            printf("    tick %d: the Transform has the rider at (%g, %g) and the body is at (%g, %g)\n", tick, (double)at.x, (double)at.y,
                   (double)body.position.x, (double)body.position.y);
        }
        PURR_REQUIRE(near(at.x, body.position.x) && near(at.y, body.position.y));
#if UNITY_GLUE_3D
        PURR_CHECK(body.position.z == first.position.z);
        PURR_CHECK(near(at.z, body.position.z));
#endif
        // Its Transform's turn is one under the cart too, which with the cart's is the body's own: about z the other
        // way from the ball in 2D, so its angle goes below zero
        const purr_quaternion turned = purr_mul_q(purr_normalize_q(above.localRotation), t.localRotation);
        PURR_CHECK(same_place_turned(turned, turn_of(&body)));
#if !UNITY_GLUE_3D
        if (body.angle < 0.0f) below++;
#endif
        // ...and the Transform isn't the body's place itself: it's a place under the cart
        PURR_CHECK(fabsf(t.localPosition.x - body.position.x) > 1.0f);
        before = body;
    }
    PURR_CHECK(began && fell > 100);
#if !UNITY_GLUE_3D
    PURR_CHECK(below > 50);
#endif
    purr_world_free(&world);
}

static purr_entity the_arm(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Arm(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity the_blade(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_entity_alive(&w->entities, e) && purr_has_Blade(w, e)) return e;
    }
    return (purr_entity){0};
}

// A collider with no Rigidbody on a child of an object code turns (unity.purr, Arms): it goes round with that object
// and turns as it does, in the physics world too, from its first step. It once went round and kept its own turn, so a
// door on a hinge object was solid where it had been. And once the arm stops, no tick writes its body
NAMED_TEST(ARM_NAME)
{
    enum { TICKS = 90, TURNS = 60 }; // The arm turns in the first TURNS (unity.purr, TurnArm)
    purr_world_init(&world, DT);
    world.Plan.swing = true;
    int stepped = 0, written = 0;
    BODY before = {0};
    purr_quaternion first = {0}, last = {0};
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&world);
        const purr_entity blade = the_blade(&world), arm = the_arm(&world);
        if (purr_entity_is_null(blade) || purr_entity_is_null(arm)) continue;
        const BODY body = BODY_GET(&world, blade);
        if (body.id == 0) continue; // Not stepped yet
        const Transform t = purr_get_Transform(&world, blade), above = purr_get_Transform(&world, arm);
        const purr_float3 at = purr_transform_f4x4(purr_trs_f4x4(above.localPosition, purr_normalize_q(above.localRotation), above.localScale), t.localPosition);
        PURR_CHECK(near(body.position.x, at.x) && near(body.position.y, at.y));
        last = turn_of(&body);
        PURR_CHECK(same_place_turned(last, purr_mul_q(purr_normalize_q(above.localRotation), t.localRotation)));
        if (!stepped++) first = last;
        else if (tick > TURNS + 1 && memcmp(&body, &before, sizeof body) != 0) written++;
        before = body;
    }
    printf("    the blade was stepped in %d ticks, a ray met its far end in %d, and it was written in %d after the arm stopped\n", stepped,
           world.Edge.met, written);
    PURR_CHECK(stepped > TURNS && world.Edge.met >= stepped - 1 && written == 0);
    PURR_CHECK(!same_place_turned(first, last)); // It did turn
    purr_world_free(&world);
}

#if !UNITY_GLUE_3D
static bool same_turn(const float angle)
{
    const purr_quaternion euler = purr_euler_q((purr_float3){0, 0, angle});
    const purr_quaternion about_z = purr_mul_q(purr_identity_q(), purr_axisangle_q((purr_float3){0.0f, 0.0f, 1.0f}, angle));
    return memcmp(&euler, &about_z, sizeof euler) == 0;
}

// The package's FollowTransform turns a Transform about z by `quaternion.identity * quaternion.AxisAngle(z, angle)`,
// which is `quaternion.Euler(0, 0, angle)` to the bit, with a third of its sines and cosines: Euler makes the same
// product after a turn of nothing about y and one about x, and those two multiplied are the identity, bit for bit.
// Held here for angles of every size and sign, since code can set a body's to any, though Box2D keeps one it
// stepped between -pi and pi: some picked, and one in every 4,099 of all a float can be, the ones that are no
// number among them. (Every tick of the first test holds the game's own Transform to Euler's bits besides.)
PURR_TEST(box2d_in_unity_a_turn_about_z_is_eulers)
{
    static const float some[] = {0.0f,       -0.0f,      1e-30f,     -1e-30f,   0.5f,     -0.5f,  1.5707964f,    -1.5707964f,
                                 3.1415927f, -3.1415927f, 3.1415925f, 4.0f,      -4.0f,    4.712389f, -4.712389f, 6.2831855f,
                                 -6.2831855f, 7.0f,       -7.0f,      100.0f,    -100.0f,  1e10f,  -1e10f,        3.4028235e38f,
                                 -3.4028235e38f};
    uint32_t differ = 0;
    for (size_t i = 0; i < sizeof some / sizeof some[0]; i++) {
        if (!same_turn(some[i])) {
            printf("    a turn of %g about z isn't Euler's\n", (double)some[i]);
            differ++;
        }
    }
    uint32_t tried = 0;
    for (uint64_t bits = 0; bits < (UINT64_C(1) << 32); bits += 4099) {
        const uint32_t as = (uint32_t)bits;
        float angle;
        memcpy(&angle, &as, sizeof angle);
        if (!same_turn(angle) && differ++ < 8) printf("    a turn of %g (%08x) about z isn't Euler's\n", (double)angle, as);
        tried++;
    }
    printf("    %u angles turned about z as Euler turns them\n", tried);
    PURR_CHECK(differ == 0);
}
#endif

// The pages of a table's columns from `first` on, `lanes` of them, that the match has to itself. With a snapshot
// taken before a tick, those are the ones the tick left different: every other page is the snapshot's too, kept
// once and hashed once (purr/page.h).
static uint32_t own_pages(const purr_table *t, const purr_columns *c, const uint32_t first, const uint32_t lanes)
{
    uint32_t own = 0;
    for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
        for (uint32_t k = first; k < first + lanes; k++) own += purr_page_refs(t->pages[chunk * c->count + k]) == 1;
    }
    return own;
}

enum { TRANSFORM_LANES = sizeof(Transform) / 4 };

#define OWN_TRANSFORMS(arch) +own_pages(&w->arch, &purr_columns_##arch, purr_column_##arch##_Transform, TRANSFORM_LANES)
#define OWN_AT_ALL(arch) +own_pages(&w->arch, &purr_columns_##arch, 0, purr_columns_##arch.count)
#define ALL_PAGES(arch) +w->arch.chunks * (uint32_t)TRANSFORM_LANES

static uint32_t own_transforms(const purr_world *w)
{
    return 0 TABLES(OWN_TRANSFORMS);
}

// ...and of every column of the tables with a body: the entities, each Body, each Box, each Transform
static uint32_t own_at_all(const purr_world *w)
{
    return 0 TABLES(OWN_AT_ALL);
}

static uint32_t transform_pages(const purr_world *w)
{
    return 0 TABLES(ALL_PAGES);
}

enum { RIDER_EVERY = 64 }; // A body under a cart for every so many of the level's

// What a tick at rest left, and took
typedef struct rest {
    uint32_t pages;  // Pages of Transforms there are
    uint32_t moving; // ...and the most of them a tick made the match's own while things moved
    // Bytes of a tick at rest as a delta from the tick before, the most of the ticks. Box3D's physics world is
    // resident state, which a delta has none of where its base has the state (purr/resident.h, The field in a
    // delta)
    uint32_t delta;
    double follow_ms;  // FollowTransform in a tick at rest: the least of the ticks
    double start_ms;   // StartAtTransform
    double package_ms; // The package's systems, those two among them
    bool rested;       // It got that far
} rest;

// A level of `scenery` static bodies with a body on each of the first `crates`, played until nothing moves, and
// then some ticks at rest, each kept and hashed as a match's are
static void at_rest(const int scenery, const int crates, rest *r)
{
    enum { LIFTED = 150, SETTLE = 3000, QUIET = 10, TICKS = 30 }; // The game lifts its ball in tick 150 (unity.purr)
    static purr_world last;
    static purr_profile profile;
    const purr_jobs jobs = {.threads = 1, .profile = &profile};
    *r = (rest){.follow_ms = 1e9, .start_ms = 1e9, .package_ms = 1e9};
    purr_world_init(&world, DT);
    world.Plan.scenery = scenery;
    world.Plan.crates = crates;
    world.Plan.riders = scenery / RIDER_EVERY; // Under carts that stay: what's above an entity is asked of a world with some
    int quiet = 0;
    int tick = 0;
    for (; tick < SETTLE && quiet < QUIET; tick++) {
        purr_world_copy(&last, &world);
        purr_world_tick(&world);
        (void)purr_world_hash(&world);
        const uint32_t own = own_transforms(&world);
        if (tick > 2 && own > r->moving) r->moving = own; // Not the ticks that made the level
        quiet = world.PHYSICS.moved || tick <= LIFTED ? 0 : quiet + 1;
    }
    printf("    %d static bodies, %d on them and %d under carts: at rest after %d ticks\n", scenery, crates, scenery / RIDER_EVERY, tick);
    PURR_REQUIRE(quiet == QUIET);
    r->pages = transform_pages(&world);
    for (int i = 0; i < TICKS; i++) {
        purr_world_copy(&last, &world);
        purr_profile_clear(&profile);
        purr_world_tick_on(&world, &jobs);
        (void)purr_world_hash(&world);
        PURR_REQUIRE(!world.PHYSICS.moved);
        // Nothing moved: no Transform's page is the match's own, and no other page of an entity with a body
        PURR_CHECK(own_transforms(&world) == 0);
        PURR_CHECK(own_at_all(&world) == 0);
        uint32_t size = 0;
        uint8_t *delta = purr_world_pack_delta(&world, &last, NULL, 0, &size);
        PURR_REQUIRE(delta != NULL);
        free(delta);
        if (size > r->delta) r->delta = size;
        double package = 0;
        for (uint32_t s = 0; s < profile.systems.count; s++) {
            const purr_profile_time *t = &profile.systems.items[s];
            if (strncmp(t->name, PACKAGE, sizeof PACKAGE - 1) != 0) continue;
            package += t->total;
            if (!strcmp(t->name, PACKAGE "FollowTransform") && t->total < r->follow_ms) r->follow_ms = t->total;
            if (!strcmp(t->name, PACKAGE "StartAtTransform") && t->total < r->start_ms) r->start_ms = t->total;
        }
        if (package < r->package_ms) r->package_ms = package;
    }
    purr_world_free(&last);
    purr_world_free(&world);
    r->rested = true;
}

// What FollowTransform takes of a body that moved: `bodies` of them falling, with nothing under them, the least of
// some ticks. Every one of their Transforms' pages is the match's own after each.
static void falling(const int bodies, rest *r)
{
    enum { BEFORE = 10, TICKS = 60 };
    static purr_world last;
    static purr_profile profile;
    const purr_jobs jobs = {.threads = 1, .profile = &profile};
    *r = (rest){.follow_ms = 1e9, .start_ms = 1e9, .package_ms = 1e9};
    purr_world_init(&world, DT);
    world.Plan.falling = bodies;
    world.Plan.riders = bodies / RIDER_EVERY; // As the world at rest has
    for (int tick = 0; tick < BEFORE + TICKS; tick++) {
        purr_world_copy(&last, &world);
        purr_profile_clear(&profile);
        purr_world_tick_on(&world, &jobs);
        (void)purr_world_hash(&world);
        if (tick < BEFORE) continue;
        const uint32_t own = own_transforms(&world);
        if (own > r->moving) r->moving = own;
        for (uint32_t s = 0; s < profile.systems.count; s++) {
            const purr_profile_time *t = &profile.systems.items[s];
            if (!strcmp(t->name, PACKAGE "FollowTransform") && t->total < r->follow_ms) r->follow_ms = t->total;
        }
    }
    r->pages = transform_pages(&world);
    purr_world_free(&last);
    purr_world_free(&world);
    r->rested = true;
}

// FollowTransform runs for every body every tick and writes what the body says. Where that's what the Transform
// had, the page is as it was, and is given back for the one a snapshot shares (purr/table.h): a tick at rest
// leaves no Transform's page the match's own, however many bodies there are, so its snapshot keeps none, and a
// delta from the tick before carries none. A tick with things moving does leave some, which is what says the
// count can see one. The times are the machine's, and printed for whoever asks what the two systems take.
NAMED_TEST(REST_NAME)
{
    enum { SCENERY = 4000, CRATES = 400 };
    rest few;
    rest many;
    at_rest(0, 0, &few);
    at_rest(SCENERY, CRATES, &many);
    rest fell;
    falling(SCENERY + CRATES, &fell);
    PURR_REQUIRE(few.rested && many.rested && fell.rested);
    const int bodies = SCENERY + CRATES + SCENERY / RIDER_EVERY + 2; // ...and the floor and the ball
    printf("    of %u pages of Transforms a tick with bodies moving made %u the match's own, and one at rest none\n", many.pages,
           many.moving);
    printf("    in a tick at rest: FollowTransform %.4f ms (%.1f ns a body), StartAtTransform %.4f ms (%.1f ns), the package's systems %.4f ms\n",
           many.follow_ms, many.follow_ms * 1e6 / bodies, many.start_ms, many.start_ms * 1e6 / bodies, many.package_ms);
    printf("    with %d bodies falling: FollowTransform %.4f ms (%.1f ns a body), %u of %u pages of Transforms the match's own after a tick\n",
           SCENERY + CRATES, fell.follow_ms, fell.follow_ms * 1e6 / (SCENERY + CRATES), fell.moving, fell.pages);
    PURR_CHECK(many.moving > 0 && few.moving > 0 && fell.moving > 0);
    printf("    a tick at rest as a delta from the one before: %u bytes with %d bodies, %u with 2\n", many.delta, bodies, few.delta);
    // What's in it is the tick's own (the time, the step's count), none of it a body's, and none of the physics
    // world, in the match's heap (Box2D's) or resident (Box3D's): a few bytes more for larger numbers in it, where
    // one lane of one chunk of Transforms is thousands
    PURR_CHECK(many.delta < few.delta + 32);
}
