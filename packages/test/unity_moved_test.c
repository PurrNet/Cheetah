// Objects with physics on them, moved and turned by their Transforms in a Unity project's game, for each package's game
// (box3d/test/unity_moved.purr, box2d/test/unity_moved.purr), with the Purr its unity.json adds to a game whose code does
// so: "movedSource", by which a Rigidbody's object takes its body along, and "partsMovedSource", by which a collider on
// an object under a Rigidbody goes where that object goes on it. Both were once left where they were: the first's
// Transform was put back after the step, and the second was shown in one place and solid in another.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "unity_moved.h"
#include "purr_test.h"

#if UNITY_GLUE_3D
typedef Box3D_Body BODY;
#define BODY_GET purr_get_Box3D_Body
#define NAME(what) box3d_in_unity_##what
#define LONG_TOP 0.5f // How far over its middle a ray down meets a long box that was turned
#define FLOOR_REST 0.5f
#else
typedef Box2D_Body BODY;
#define BODY_GET purr_get_Box2D_Body
#define NAME(what) box2d_in_unity_##what
#define LONG_TOP 2.0f
#define FLOOR_REST 0.2f
#endif
#define NAMED_TEST(name) PURR_TEST(name)

static purr_world world;

#define FIND(kind)                                                                                                     \
    static BODY body_##kind(Transform *t)                                                                              \
    {                                                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                                                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);                                             \
            if (!purr_entity_alive(&world.entities, e) || !purr_has_##kind(&world, e)) continue;                       \
            *t = purr_get_Transform(&world, e);                                                                        \
            return BODY_GET(&world, e);                                                                                \
        }                                                                                                              \
        return (BODY){0};                                                                                              \
    }
FIND(Dyn)
FIND(Kin)
FIND(Turner)
FIND(Late)
FIND(Both)
FIND(Rest)
FIND(Nested)
FIND(Child)

static bool near(const char *what, const float at, const float wanted)
{
    if (fabsf(at - wanted) <= 2e-3f) return true;
    printf("    %s is %g, wanted %g\n", what, (double)at, (double)wanted);
    return false;
}

// How far a body is turned, a quarter turn as pi / 2
static float turn_of(const BODY *b)
{
#if UNITY_GLUE_3D
    return 2.0f * atan2f(b->rotation.value.y, b->rotation.value.w);
#else
    return b->angle;
#endif
}

NAMED_TEST(NAME(a_body_goes_where_code_puts_its_transform))
{
    enum { MOVED = 30, LIFTED = 200, TICKS = 330 };
    const float quarter = 1.5707964f;
    purr_world_init(&world, 1.0f / 60.0f);
    BODY was = {0};
    Transform own = {0};
    int carried = 0, awake = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&world);
        Transform t;
        const BODY child = body_Child(&t);
        // The cart above it goes and turns every tick, which takes it along
        if (tick > 2 && memcmp(&child.position, &was.position, sizeof child.position) != 0) carried++;
        PURR_CHECK(tick < 2 || (near("the body on the cart, its Transform's x", t.localPosition.x, 5) && near("...and y", t.localPosition.y, 3)));
        was = child;
        // ...and another, which its own Transform moved once, from where that put it
        const BODY nested = body_Nested(&t);
        if (tick == MOVED + 1) {
            PURR_CHECK(fabsf(nested.position.x - 120) < 0.6f && fabsf(nested.position.y - 30) < 0.6f);
            own = t;
        }
        if (tick > MOVED + 1) PURR_CHECK(near("the nested body's own x", t.localPosition.x, own.localPosition.x) && near("...and y", t.localPosition.y, own.localPosition.y));
        if (tick == MOVED - 5) {
            const BODY kin = body_Kin(&t);
            PURR_CHECK(near("the kinematic body before", kin.position.y, 5) && near("...its turn", turn_of(&kin), 0));
        }
        if (tick == MOVED + 5) {
            const BODY dyn = body_Dyn(&t);
            PURR_CHECK(near("the dynamic body's place", dyn.position.y, 15) && near("...its turn", turn_of(&dyn), quarter));
            PURR_CHECK(near("...its Transform's place", t.localPosition.y, 15));
            PURR_CHECK(near("...and the speed it kept", dyn.velocity.x, 1));
            const BODY kin = body_Kin(&t);
            PURR_CHECK(near("the kinematic body's place", kin.position.y, 15) && near("...its turn", turn_of(&kin), quarter));
            const BODY turner = body_Turner(&t);
            PURR_CHECK(near("the turned body's place", turner.position.y, 5) && near("...its turn", turn_of(&turner), quarter));
            const BODY late = body_Late(&t);
            PURR_CHECK(near("the late body's place", late.position.y, 15) && near("...its turn", turn_of(&late), quarter));
            const BODY both = body_Both(&t);
            PURR_CHECK(near("where code put a body itself", both.position.y, 7) && near("...its turn", turn_of(&both), quarter));
        }
        if (tick == LIFTED - 5) {
            const BODY rest = body_Rest(&t);
            PURR_CHECK(rest.asleep && near("the body at rest", rest.position.y, FLOOR_REST));
        }
        if (tick > LIFTED && tick < LIFTED + 10) {
            const BODY rest = body_Rest(&t);
            awake += !rest.asleep && rest.position.y > FLOOR_REST + 2.0f;
        }
    }
    Transform t;
    const BODY rest = body_Rest(&t);
    printf("    in %d ticks after it was lifted the sleeping body was up and awake; it came to rest at %g\n", awake, (double)rest.position.y);
    PURR_CHECK(awake >= 7);
    PURR_CHECK(fabsf(rest.position.y - FLOOR_REST) < 0.02f); // It fell again
    PURR_CHECK(carried == TICKS - 3);
    // In the physics world too: rays down meet each where it was put, turned as it was
    printf("    rays down met them at %g, %g, %g and %g\n", (double)world.Rays.dyn, (double)world.Rays.kin, (double)world.Rays.turner, (double)world.Rays.late);
    PURR_CHECK(near("the ray at the dynamic one", world.Rays.dyn, 15 + LONG_TOP) && near("the ray at the kinematic one", world.Rays.kin, 15 + LONG_TOP));
    PURR_CHECK(near("the ray at the turned one", world.Rays.turner, 5 + LONG_TOP) && near("the ray at the late one", world.Rays.late, 15 + LONG_TOP));
    purr_world_free(&world);
}

NAMED_TEST(NAME(a_child_collider_goes_where_its_object_goes_on_the_body))
{
    enum { TICKS = 150 };
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < TICKS; tick++) purr_world_tick(&world);
    printf("    %d shapes looked at: %g meters from where their objects are at most, and turned %g from them\n", world.Seen.shapes,
           (double)world.Seen.shapeOff, (double)world.Seen.turnOff);
    PURR_CHECK(world.Seen.shapes > 4 * TICKS && world.Seen.shapeOff < 1e-3f && world.Seen.turnOff < 1e-5f);
    // One nothing moved is what it was made in every tick, however the body goes and turns
    PURR_CHECK(world.Seen.wrote == 0);
    purr_world_free(&world);
}

// What Unity's colliders are at each scale (6000.0): how high a ray down meets one 0.3 to the right of its object's middle,
// and 0.3 to the left, or NONE. The scales: as made, 2 3 1, -2 1 1, 0 0 0, and back
#define NONE -100.0f
#if UNITY_GLUE_3D
enum { ROWS = 9 };
static const char *const whats[ROWS] = {"box", "sphere", "capsule", "capsule along z", "hull", "mesh", "character", "board", "wheel"};
#else
enum { ROWS = 6 };
static const char *const whats[ROWS] = {"box", "circle", "capsule", "capsule along x", "edge", "board"};
#endif

// The top of a round `off` from its middle, over which its round end is `up`
static float round_top(const float up, const float radius, const float off)
{
    return up + sqrtf(radius * radius - off * off);
}

static void wanted_tops(const int scale, float tops[ROWS][2])
{
    for (int i = 0; i < ROWS; i++) tops[i][0] = tops[i][1] = NONE;
    if (scale == 3) return; // As small as nothing: under no ray that isn't through its middle
    const float x = scale == 1 ? 2.0f : scale == 2 ? -2.0f : 1.0f, y = scale == 1 ? 3.0f : 1.0f, wide = fabsf(x);
    const int side = x > 0 ? 0 : 1; // Where what is on one side of its object only is
    const float c = cosf(0.5235988f), s = sinf(0.5235988f);
    tops[0][side] = 0.5f * y;
    for (int k = 0; k < 2; k++) {
        const float at = (k ? -0.3f : 0.3f) - x;
#if UNITY_GLUE_3D
        const float off = sqrtf(0.3f * 0.3f + 0.1f * 0.1f); // (the rays are 0.1 along z too)
        const float most = fmaxf(wide, y);
        tops[3][k] = scale == 0 || scale == 4 ? 0.4f : round_top(0, 0.5f * most, off); // 2 long along z, and as wide or wider: a ball
        // Half as high from tick 15 on, by code, and never less high than wide
        tops[6][k] = scale == 0 ? round_top(1.5f, 0.5f, off) : scale == 1 ? round_top(3.5f, 1, off) : round_top(1, 0.5f * wide, off);
        // Turned as its object is, which is mirrored with what's above it, and sized along its own axes there
        const float thick = 0.1f * (wide * s * s + y * c * c);
        tops[7][k] = at * (x > 0 ? s : -s) / c + thick / c;
#else
        const float off = 0.3f, most = fmaxf(wide, y);
        tops[3][k] = 0.5f * y;
        // Its points as its object's are, wherever those go
        tops[5][k] = y * (s * (at / x + 0.1f * s) / c + 0.1f * c);
#endif
        tops[1][k] = round_top(y, 0.5f * most, off);
        // As high as its object is, and as wide: round where that's no higher than it's wide
        tops[2][k] = round_top(fmaxf(y - 0.5f * wide, 0), 0.5f * wide, off);
    }
#if UNITY_GLUE_3D
    tops[4][side] = y * (1 - 0.3f / wide - 0.1f); // Its far face, x + y + z = 1 before any scale
    tops[5][side] = y;
#else
    tops[4][side] = y;
#endif
}

#if !UNITY_GLUE_3D
PURR_TEST(box2d_in_unity_a_one_way_platforms_up_turns_with_its_object)
{
    purr_world_init(&world, 1.0f / 60.0f);
    int found = 0;
    for (int tick = 0; tick < 60; tick++) {
        purr_world_tick(&world);
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&world.entities, i);
            if (!purr_entity_alive(&world.entities, e) || !purr_has_Platform(&world, e)) continue;
            found++;
            // Whole turns aside
            PURR_CHECK(near("the platform's up", fmodf(purr_get_Box2D_OneWay(&world, e).angle, 6.28318531f), tick < 30 ? 0.8f : tick < 50 ? 1.5f : 2.2f));
        }
    }
    PURR_CHECK(found == 60);
    purr_world_free(&world);
}
#endif

NAMED_TEST(NAME(a_collider_is_as_large_as_its_object))
{
    purr_world_init(&world, 1.0f / 60.0f);
    int wrong = 0;
    for (int tick = 0; tick < 50; tick++) {
        purr_world_tick(&world);
        if (tick % 10 != 8) continue;
        float tops[ROWS][2];
        wanted_tops(tick / 10, tops);
        for (int i = 0; i < 2 * ROWS; i++) {
            const float is = *(const float *)purr_list_at(world.Grown.tops, i, sizeof is), should = tops[i / 2][i % 2];
            printf("%s%s %g", i ? ", " : "    ", i % 2 ? "and" : whats[i / 2], (double)is);
            if (fabsf(is - should) > 2e-3f && ++wrong) printf(" (wanted %g)", (double)should);
        }
        printf("\n");
#if UNITY_GLUE_3D
        const Box3D_Wheel wheel = purr_get_Box3D_Wheel(&world, *(const purr_entity *)purr_list_at(world.Grown.made, 8, sizeof(purr_entity)));
        const float by = tick / 10 == 1 ? 3.0f : 1.0f, across = tick / 10 == 1 ? 2.0f : tick / 10 == 2 ? -2.0f : 1.0f;
        // A mesh on its body's own object is the one that was cooked, at its body's scale
        const Box3D_MeshCollider mesh = purr_get_Box3D_MeshCollider(&world, *(const purr_entity *)purr_list_at(world.Grown.made, 5, sizeof(purr_entity)));
        PURR_CHECK(mesh.scale.x == 1 && mesh.scale.y == 1 && mesh.off == (tick / 10 == 3));
        if (tick / 10 != 3) {
            PURR_CHECK(near("the mesh's scale", mesh.moveScale.x, across) && near("...and up", mesh.moveScale.y, by));
            PURR_CHECK(near("the wheel's radius", wheel.radius, 0.4f * by) && near("...its travel", wheel.suspensionDistance, 0.3f * by));
            PURR_CHECK(near("...its place", wheel.center.x, across) && near("...along z", wheel.center.z, 1));
        }
#endif
    }
    PURR_CHECK(wrong == 0);
#if UNITY_GLUE_3D
    // Spawned at half the scale its prefab was baked at
    const Box3D_Sphere half = purr_get_Box3D_Sphere(&world, *(const purr_entity *)purr_list_at(world.Grown.made, 9, sizeof(purr_entity)));
    PURR_CHECK(near("a sphere spawned smaller, its radius", half.radius, 0.5f) && near("...and its height", half.offset.y, 1));
#endif
    purr_world_free(&world);
}
