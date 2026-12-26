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
    int carried = 0, awake = 0;
    for (int tick = 0; tick < TICKS; tick++) {
        purr_world_tick(&world);
        Transform t;
        const BODY child = body_Child(&t);
        // The cart above it went and turned, which takes no body along: its place is the world's
        if (tick > 2 && memcmp(&child.position, &was.position, sizeof child.position) != 0) carried++;
        was = child;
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
            const BODY nested = body_Nested(&t);
            PURR_CHECK(near("the nested body's x", nested.position.x, 120) && near("...its y", nested.position.y, 30));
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
    const BODY rest = body_Rest(&t), nested = body_Nested(&t);
    printf("    in %d ticks after it was lifted the sleeping body was up and awake; it came to rest at %g\n", awake, (double)rest.position.y);
    PURR_CHECK(awake >= 7);
    PURR_CHECK(fabsf(rest.position.y - FLOOR_REST) < 0.02f); // It fell again
    PURR_CHECK(near("the nested body in the end", nested.position.y, 30));
    PURR_CHECK(carried == 0);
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
