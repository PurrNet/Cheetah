// A ConfigurableJoint's drives set and read by a game's C# (compiler/csharp/tests/identity-joints-drives, whose lowered
// Purr this is, with e2e/identity_joints_drives_joints.purr giving each box the joint the build would), run with the
// Box3D package. Each drive is the package's beside the joint (Box3D.JointDrive), with Unity's spring, damper and most
// force as they are; Unity's targets are the connected body's from the object's, so a target turn of 30 degrees about x
// turns the box -30 about it, as Unity 6000.0's does. A hinge, a slider and a ball joint
// reach their targets and hold; a hinge whose damper alone pushes spins at its target velocity; a hinge given NaN,
// infinities and less than none stays, and every number it gives Box3D is one it takes. The match is the same from a
// snapshot of it and from its bytes, as a client that joins has it, and native and web hash its ticks alike.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

enum { TICKS = 120 };

// The hash of the 120 ticks, one after another: native and web pin the same
#define JOINTS_DRIVES_HASH 0x125f1509b35207c1ull

static bool within(const char *what, const float v, const float low, const float high)
{
    if (v >= low && v <= high) return true;
    printf("    %s is %.7g, not between %g and %g\n", what, v, low, high);
    return false;
}

// The entity with the class `has` asks about, the first
#define FIRST(w, Class) first_with((w), purr_has_##Class)
static purr_entity first_with(purr_world *w, bool (*has)(const purr_world *, purr_entity))
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e)) return e;
    }
    return (purr_entity){0};
}

// The joint that holds `on` (its Box3D joint's `b`): none where there is none
static purr_entity joint_on(purr_world *w, const purr_entity on)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Box3D_Joint(w, e) && purr_entity_equal(purr_get_Box3D_Joint(w, e).b, on)) return e;
    }
    return (purr_entity){0};
}

// How far a body has turned about the world's x or y, in degrees (each of these turns about the one axis)
static float degrees_about(const purr_quaternion q, const int axis)
{
    const float sign = q.value.w < 0 ? -1.0f : 1.0f;
    return 2 * atan2f(sign * (axis == 0 ? q.value.x : q.value.y), sign * q.value.w) * 57.2957795f;
}

static bool finite3(const purr_float3 v)
{
    return isfinite(v.x) && isfinite(v.y) && isfinite(v.z);
}

// The hinge springs to -30 degrees about x and rests, then to 20 once its target is -20 at tick 60; the slider to half a
// meter back along x, then a quarter forward; the spinner spins at -2 radians a second, then 1; the ball joint turns its
// box -30 degrees about y. Each reads its drive and target back as it set them
PURR_TEST(identity_joints_drives_run_reach)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&w);
        const purr_entity turner = FIRST(&w, Turner), lifter = FIRST(&w, Lifter), spinner = FIRST(&w, Spinner), baller = FIRST(&w, Baller);
        const Box3D_Body turned = purr_get_Box3D_Body(&w, turner), lifted = purr_get_Box3D_Body(&w, lifter);
        const Box3D_Body spun = purr_get_Box3D_Body(&w, spinner), balled = purr_get_Box3D_Body(&w, baller);
        if (t == 50) {
            const Turner tr = purr_get_Turner(&w, turner);
            PURR_CHECK(within("the hinge's turn", degrees_about(turned.rotation, 0), -30.3f, -29.7f));
            PURR_CHECK(within("its spring read", tr.spring, 20, 20));
            PURR_CHECK(within("its damper read", tr.damper, 3, 3));
            PURR_CHECK(within("its most read", tr.most, 1000, 1000));
            PURR_CHECK(within("its target's x read", tr.targetX, 0.2588f, 0.2589f));
            PURR_CHECK(tr.mode == 0);
            PURR_CHECK(within("the slider's place", lifted.position.x - 10, -0.52f, -0.48f));
            PURR_CHECK(within("its target read", purr_get_Lifter(&w, lifter).target, 0.5f, 0.5f));
            PURR_CHECK(within("the spinner's speed", spun.angularVelocity.x, -2.001f, -1.999f));
            PURR_CHECK(within("its target read", purr_get_Spinner(&w, spinner).spin, 2, 2));
            PURR_CHECK(within("the ball's turn about y", degrees_about(balled.rotation, 1), -30.3f, -29.7f));
            PURR_CHECK(within("...and about x", balled.rotation.value.x, -1e-3f, 1e-3f));
            PURR_CHECK(within("...and about z", balled.rotation.value.z, -1e-3f, 1e-3f));
            PURR_CHECK(purr_get_Baller(&w, baller).mode == 1);
        }
        if (t == TICKS) {
            PURR_CHECK(within("the hinge's turn", degrees_about(turned.rotation, 0), 19.7f, 20.3f));
            PURR_CHECK(within("its target's x read", purr_get_Turner(&w, turner).targetX, -0.1737f, -0.1736f));
            PURR_CHECK(within("the slider's place", lifted.position.x - 10, 0.23f, 0.27f));
            PURR_CHECK(within("its target read", purr_get_Lifter(&w, lifter).target, -0.25f, -0.25f));
            PURR_CHECK(within("the spinner's speed", spun.angularVelocity.x, 0.999f, 1.001f));
            PURR_CHECK(within("its target read", purr_get_Spinner(&w, spinner).spin, -1, -1));
            PURR_CHECK(within("the ball's turn about y", degrees_about(balled.rotation, 1), -30.3f, -29.7f));
        }
    }
    purr_world_free(&w);
}

// The wild hinge's drive and targets given NaN, infinities, numbers past the largest float's root and less than none:
// read back as held, a NaN as the number it had, and its joint stays with every number Box3D takes
PURR_TEST(identity_joints_drives_run_what_a_drive_cant_hold_is_held)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&w);
        const purr_entity wild = FIRST(&w, Wild), joint = joint_on(&w, wild);
        PURR_REQUIRE(!purr_entity_is_null(joint));
        const Box3D_Body body = purr_get_Box3D_Body(&w, wild);
        PURR_CHECK(finite3(body.position) && finite3(body.velocity) && finite3(body.angularVelocity));
        const Box3D_RevoluteJoint hinge = purr_get_Box3D_RevoluteJoint(&w, joint);
        const Box3D_JointDrive drive = purr_get_Box3D_JointDrive(&w, joint);
        PURR_CHECK(isfinite(hinge.targetAngle) && fabsf(hinge.targetAngle) <= 3.1416f);
        PURR_CHECK(drive.stiffness >= 0 && drive.stiffness <= 1e12f);
        PURR_CHECK(drive.damping >= 0 && drive.damping <= 1e12f);
        PURR_CHECK(drive.maxForce >= 0 && drive.maxForce <= 1e12f);
        PURR_CHECK(fabsf(drive.speed) <= 1e6f);
        const Wild r = purr_get_Wild(&w, wild);
        if (t == 9) {
            PURR_CHECK(within("a NaN spring", r.spring, 0, 0));
            PURR_CHECK(within("an infinite damper", r.damper, 3.4028235e38f, 3.4028235e38f));
            PURR_CHECK(within("a force below none", r.most, 0, 0));
            PURR_CHECK(within("an infinite speed", r.spinX, 1e6f, 1e6f));
            PURR_CHECK(within("a NaN speed", r.spinY, 0, 0));
            PURR_CHECK(within("a speed of 1e30", r.spinZ, 1e6f, 1e6f));
            PURR_CHECK(within("a place of -infinity", r.placeX, -1e6f, -1e6f));
            PURR_CHECK(within("a NaN turn's x", r.turnX, 0, 0));
            PURR_CHECK(within("...and its w", r.turnW, 1, 1));
            // A Maximum Force of none: nothing drives it
            PURR_CHECK(drive.stiffness == 0 && drive.damping == 0);
        }
        if (t == 20) {
            PURR_CHECK(within("a spring of 3e38", r.spring, 3e38f, 3e38f));
            PURR_CHECK(within("an infinite force", r.most, 3.4028235e38f, 3.4028235e38f));
            PURR_CHECK(within("a turn of huge parts' x", r.turnX, 0.7071f, 0.7072f));
            PURR_CHECK(within("...and its w", r.turnW, 0, 0));
            PURR_CHECK(within("a speed of 1e7", r.spinX, 1e6f, 1e6f));
            PURR_CHECK(within("...and of -1e7", r.spinY, -1e6f, -1e6f));
            PURR_CHECK(within("its drive's stiffness", drive.stiffness, 1e12f, 1e12f));
            PURR_CHECK(within("its drive's most", drive.maxForce, 1e12f, 1e12f));
        }
        // Tick 25's drive, turn and speeds of NaN keep what tick 10 set
        if (t == 30) {
            PURR_CHECK(within("a NaN spring after 3e38", r.spring, 3e38f, 3e38f));
            PURR_CHECK(within("...damper", r.damper, 3e38f, 3e38f));
            PURR_CHECK(within("...and force after an infinity", r.most, 3.4028235e38f, 3.4028235e38f));
            PURR_CHECK(within("a NaN turn's x", r.turnX, 0.7071f, 0.7072f));
            PURR_CHECK(within("a NaN speed after 1e7", r.spinX, 1e6f, 1e6f));
            PURR_CHECK(within("...and after -1e7", r.spinY, -1e6f, -1e6f));
            PURR_CHECK(drive.stiffness == 1e12f && drive.damping == 1e12f);
        }
    }
    purr_world_free(&w);
}

// The match from snapshots at ticks 4 and 30 and from its bytes at 30, as a client that joins has it: tick for tick
// the same, and its ticks' hashes pinned, native and web alike
PURR_TEST(identity_joints_drives_run_snapshot_and_join)
{
    static uint64_t went[TICKS + 1];
    static purr_world w, saved[2], b;
    purr_world_init(&w, 1.0f / 50.0f);
    uint64_t sequence = 0;
    void *bytes = NULL;
    uint32_t size = 0;
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&w);
        went[t] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[t], sizeof went[t]);
        if (t == 4) purr_world_copy(&saved[0], &w);
        if (t == 30) {
            purr_world_copy(&saved[1], &w);
            size = purr_world_pack(&w, NULL, 0);
            bytes = malloc(size);
            PURR_REQUIRE(bytes != NULL);
            PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
        }
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == JOINTS_DRIVES_HASH);
    for (int from = 0; from < 2; from++) {
        purr_world_copy(&b, &saved[from]);
        for (int t = from ? 31 : 5; t <= TICKS; t++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[t]) printf("    from snapshot %d: tick %d came out different\n", from, t);
            PURR_REQUIRE(purr_world_hash(&b) == went[t]);
        }
        purr_world_free(&b);
    }
    PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&b) == went[30]);
    for (int t = 31; t <= TICKS; t++) {
        purr_world_tick(&b);
        if (purr_world_hash(&b) != went[t]) printf("    joined: tick %d came out different\n", t);
        PURR_REQUIRE(purr_world_hash(&b) == went[t]);
    }
    purr_world_free(&b);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}
