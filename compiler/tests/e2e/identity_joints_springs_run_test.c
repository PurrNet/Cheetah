// Unity's springs made, read and changed by a game's C# (compiler/csharp/tests/identity-joints-springs, whose lowered
// Purr this is), run with the Box3D package. Each spring is the package's drive beside the joint (Box3D.JointDrive), with
// Unity's stiffness and damper as they are. A box's hinge springs it to 45 degrees, and to -30 by a spring of
// acceleration, and is turned off; a ball hung by a SpringJoint rests its weight's stretch and the Tolerance below where
// it was, then a meter further when its Max Distance is set; a hinge and a SpringJoint given
// NaN, infinities and less than none stay, and every number they give Box3D is one it takes. The match is the same from
// a snapshot of it and from its bytes, as a client that joins has it, and native and web hash its ticks alike.

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

enum { TICKS = 100 };

// The hash of the 100 ticks, one after another: including the pending body marker before attachment
#define JOINTS_SPRINGS_HASH 0xc54f6a168ca89d4dull

static bool same(const char *what, const int v, const int x)
{
    if (v == x) return true;
    printf("    %s is %d, not %d\n", what, v, x);
    return false;
}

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

// The joint that holds `on` (its Box3D joint's `b`) and has the settings `has` asks about: none where there is none
static purr_entity joint_on(purr_world *w, const purr_entity on, bool (*has)(const purr_world *, purr_entity))
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Box3D_Joint(w, e) && purr_entity_equal(purr_get_Box3D_Joint(w, e).b, on) && has(w, e)) return e;
    }
    return (purr_entity){0};
}

static float apart(const purr_float3 a, const purr_float3 b)
{
    const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
    return sqrtf(x * x + y * y + z * z);
}

// The swing's spring, 20 newton meters a radian with a damper of 3, turns its box, a sixth of a kilogram square meter, to
// 45 degrees. At tick 60 its target is set to -30 and it is made a spring of acceleration of 120 with a damper of 18
// (useAcceleration), which turn that box alike: it turns to -30, and is let be once it's turned off at tick 90
PURR_TEST(identity_joints_springs_run_swing)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&w);
        const purr_entity box = FIRST(&w, Swing);
        const Swing s = purr_get_Swing(&w, box);
        if (t == 2) {
            PURR_CHECK(s.on);
            PURR_CHECK(!s.accelerated);
            PURR_CHECK(within("the spring read", s.stiffness, 20, 20));
            PURR_CHECK(within("the damper read", s.damper, 3, 3));
            PURR_CHECK(within("the target read", s.target, 45, 45));
        }
        if (t == 55) {
            PURR_CHECK(within("the swing's angle at tick 55", s.angle, 44, 46));
            const purr_entity hinge = joint_on(&w, box, purr_has_Box3D_RevoluteJoint);
            PURR_REQUIRE(!purr_entity_is_null(hinge));
            const Box3D_RevoluteJoint r = purr_get_Box3D_RevoluteJoint(&w, hinge);
            const Box3D_JointDrive d = purr_get_Box3D_JointDrive(&w, hinge);
            PURR_CHECK(within("the drive's stiffness", d.stiffness, 20, 20));
            PURR_CHECK(within("the drive's damping", d.damping, 3, 3));
            PURR_CHECK(!d.acceleration);
            PURR_CHECK(within("the hinge's target", r.targetAngle, 0.785f, 0.786f));
        }
        if (t == 89) {
            PURR_CHECK(within("the swing's angle at tick 89", s.angle, -31, -29));
            PURR_CHECK(within("the target read at tick 89", s.target, -30, -30));
            PURR_CHECK(within("the spring read at tick 89", s.stiffness, 120, 120));
            PURR_CHECK(within("the damper read at tick 89", s.damper, 18, 18));
            PURR_CHECK(s.accelerated);
            const Box3D_JointDrive d = purr_get_Box3D_JointDrive(&w, joint_on(&w, box, purr_has_Box3D_RevoluteJoint));
            PURR_CHECK(within("the drive's stiffness at tick 89", d.stiffness, 120, 120));
            PURR_CHECK(within("the drive's damping at tick 89", d.damping, 18, 18));
            PURR_CHECK(d.acceleration);
        }
    }
    const purr_entity box = FIRST(&w, Swing);
    PURR_CHECK(!purr_get_Swing(&w, box).on);
    const purr_entity hinge = joint_on(&w, box, purr_has_Box3D_RevoluteJoint);
    PURR_REQUIRE(!purr_entity_is_null(hinge));
    const Box3D_JointDrive off = purr_get_Box3D_JointDrive(&w, hinge);
    PURR_CHECK(off.stiffness == 0 && off.damping == 0);
    // It turned about its middle, where it is
    const Box3D_Body body = purr_get_Box3D_Body(&w, box);
    PURR_CHECK(within("the swing's height", body.position.y, 2.99f, 3.01f));
    purr_world_free(&w);
}

// The bob's spring, 50 newtons a meter with a damper of 10, rests its kilogram about 0.221 meters below where it was hung,
// 0.196 for its weight and the Tolerance's 0.025, and 1.221 once its Max Distance is 1, which it falls freely before the
// spring takes it. Box3D's soft spring rests a little further than PhysX's, 0.224 and 1.224,
// and comes back to it slowly: 150 ticks
PURR_TEST(identity_joints_springs_run_bob)
{
    enum { BOB_TICKS = 150 };
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= BOB_TICKS; t++) {
        purr_world_tick(&w);
        const purr_entity ball = FIRST(&w, Bob), spring = joint_on(&w, ball, purr_has_Box3D_DistanceJoint);
        if (t == 49 || t == BOB_TICKS) {
            PURR_REQUIRE(!purr_entity_is_null(spring));
            const Box3D_Joint j = purr_get_Box3D_Joint(&w, spring);
            const Box3D_DistanceJoint d = purr_get_Box3D_DistanceJoint(&w, spring);
            const Bob b = purr_get_Bob(&w, ball);
            PURR_CHECK(purr_entity_equal(j.a, spring));
            const Box3D_JointDrive pull = purr_get_Box3D_JointDrive(&w, spring);
            PURR_CHECK(within("the drive's stiffness", pull.stiffness, 50, 50));
            PURR_CHECK(within("the drive's damping", pull.damping, 10, 10));
            PURR_CHECK(within("the spring's push", d.upperSpringForce, 0, 0));
            PURR_CHECK(within("the spring read", b.stiffness, 50, 50));
            PURR_CHECK(within("the damper read", b.damper, 10, 10));
            PURR_CHECK(within("the Tolerance read", b.tolerance, 0.025f, 0.025f));
            PURR_CHECK(within("the Min Distance read", b.minDistance, 0, 0));
            const float hung = apart(purr_get_Box3D_Body(&w, ball).position, purr_get_Box3D_Body(&w, spring).position);
            if (t == 49) {
                PURR_CHECK(within("the length at tick 49", d.length, 0.025f, 0.025f));
                PURR_CHECK(within("the Max Distance read at tick 49", b.maxDistance, 0, 0));
                PURR_CHECK(within("the stretch at tick 49", hung, 0.218f, 0.232f));
            } else {
                PURR_CHECK(within("the length at the end", d.length, 1.025f, 1.025f));
                PURR_CHECK(within("the Max Distance read at the end", b.maxDistance, 1, 1));
                PURR_CHECK(within("the stretch at the end", hung, 1.218f, 1.229f));
            }
        }
    }
    PURR_CHECK(same("the ticks GetComponent<SpringJoint>() found it", purr_get_Bob(&w, FIRST(&w, Bob)).found, BOB_TICKS - 1));
    purr_world_free(&w);
}

// NaN, infinities and less than none given the wild box's springs: a NaN keeps the number the spring had (Unity's
// default where the joint was made that tick), an infinity is the largest float, a SpringJoint's length is held to the
// most the package takes; both joints stay, every number they give Box3D is one it takes, and the hinge holds the box
// where it is
PURR_TEST(identity_joints_springs_run_wild)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= 40; t++) {
        purr_world_tick(&w);
        const purr_entity box = FIRST(&w, Wild);
        const purr_entity hinge = joint_on(&w, box, purr_has_Box3D_RevoluteJoint);
        const purr_entity spring = joint_on(&w, box, purr_has_Box3D_DistanceJoint);
        if (t < 2) continue;
        PURR_REQUIRE(!purr_entity_is_null(hinge) && !purr_entity_is_null(spring));
        const Box3D_RevoluteJoint r = purr_get_Box3D_RevoluteJoint(&w, hinge);
        const Box3D_DistanceJoint d = purr_get_Box3D_DistanceJoint(&w, spring);
        const UnityJointSprung hs = purr_get_UnityJointSprung(&w, hinge), ss = purr_get_UnityJointSprung(&w, spring);
        if (t == 4) {
            PURR_CHECK(hs.spring == 0 && hs.damper == FLT_MAX && hs.targetPosition == 0);
            PURR_CHECK(ss.spring == -5 && within("a NaN damper, Unity's default", ss.damper, 0.2f, 0.2f));
            PURR_CHECK(ss.maxDistance == FLT_MAX && ss.tolerance == -1);
            PURR_CHECK(within("its length, an infinite Max Distance", d.length, 1e12f, 1e12f));
        }
        if (t == 7) {
            PURR_CHECK(hs.spring == FLT_MAX && hs.damper == FLT_MAX && hs.targetPosition == -FLT_MAX);
            PURR_CHECK(ss.spring == FLT_MAX && ss.minDistance == 0 && ss.maxDistance == -FLT_MAX && ss.tolerance == -1);
            PURR_CHECK(within("its length, a Max Distance of -infinity", d.length, 0.005f, 0.005f));
        }
        const Box3D_JointDrive hd = purr_get_Box3D_JointDrive(&w, hinge), sd = purr_get_Box3D_JointDrive(&w, spring);
        PURR_CHECK(hd.stiffness >= 0 && hd.stiffness <= 1e12f && hd.damping >= 0 && hd.damping <= 1e12f && isfinite(r.targetAngle));
        PURR_CHECK(sd.stiffness >= 0 && sd.stiffness <= 1e12f && sd.damping >= 0 && sd.damping <= 1e12f);
        PURR_CHECK(isfinite(d.length) && d.length >= 0.005f && isfinite(d.upperSpringForce));
        PURR_CHECK(purr_entity_equal(purr_get_Box3D_Joint(&w, spring).a, spring));
    }
    const purr_entity box = FIRST(&w, Wild);
    PURR_CHECK(same("the ticks both joints were there", purr_get_Wild(&w, box).there, 39));
    const Box3D_Body body = purr_get_Box3D_Body(&w, box);
    PURR_CHECK(within("the box's height", body.position.y, 4.95f, 5.05f));
    PURR_CHECK(within("the box's x", body.position.x, 19.95f, 20.05f));
    purr_world_free(&w);
}

// The same ticks from a snapshot, and from the match's bytes as a client that joins has them: the same hash at every
// tick after. From tick 10 (the swing turning, the bob falling) and tick 60 (the swing's target set, the bob's Max
// Distance set ten ticks before)
PURR_TEST(identity_joints_springs_run_snapshot_and_join)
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
        if (t == 10) purr_world_copy(&saved[0], &w);
        if (t == 60) {
            purr_world_copy(&saved[1], &w);
            size = purr_world_pack(&w, NULL, 0);
            bytes = malloc(size);
            PURR_REQUIRE(bytes != NULL);
            PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
        }
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == JOINTS_SPRINGS_HASH);
    for (int from = 0; from < 2; from++) {
        purr_world_copy(&b, &saved[from]);
        for (int t = from ? 61 : 11; t <= TICKS; t++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[t]) printf("    from snapshot %d: tick %d came out different\n", from, t);
            PURR_REQUIRE(purr_world_hash(&b) == went[t]);
        }
        purr_world_free(&b);
    }
    PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&b) == went[60]);
    for (int t = 61; t <= TICKS; t++) {
        purr_world_tick(&b);
        if (purr_world_hash(&b) != went[t]) printf("    joined: tick %d came out different\n", t);
        PURR_REQUIRE(purr_world_hash(&b) == went[t]);
    }
    purr_world_free(&b);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}
