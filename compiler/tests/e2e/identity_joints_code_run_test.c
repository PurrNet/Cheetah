// Unity's joints made, found, read, changed and destroyed by a game's C# (compiler/csharp/tests/identity-joints-code,
// whose lowered Purr this is), run with the Box3D package. A sticky ball falls on a crate and is welded to it by the
// FixedJoint its OnCollisionEnter adds, and lets go by Destroy 20 ticks after; a door's motor drives its HingeJoint to
// its limit and back, read by its angle and velocity; a box reads the force its weld to the world holds and breaks it
// by lowering its Break Force; a hinge given NaN, infinities and its own body stays and holds; a tether's hinge is
// connected to a destroyed body, the world, and back. The match is the same from a snapshot of it and from its bytes,
// as a client that joins has it, and native and web hash its ticks alike.

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr_test.h"

enum { TICKS = 100 };

// The hash of the 100 ticks, one after another: including the pending body marker before attachment
#define JOINTS_CODE_HASH 0x92a0cd143aa669fcull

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

static bool finite3(const purr_float3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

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

// The joint that holds `on` (its Box3D joint's `b`), the first: none where there is none
static purr_entity joint_on(purr_world *w, const purr_entity on)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Box3D_Joint(w, e) && purr_entity_equal(purr_get_Box3D_Joint(w, e).b, on)) return e;
    }
    return (purr_entity){0};
}

// The sticky ball welds itself to the crate it falls on, the weld made at the end of the tick it touched in, connected to
// the crate's body and measured with the Break Force its lines set, under the ball's entity; it lets go 20 ticks after
PURR_TEST(identity_joints_code_run_sticky)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    int made = 0, gone = 0;
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&w);
        const purr_entity ball = FIRST(&w, Sticky), weld = joint_on(&w, ball);
        if (!made && !purr_entity_is_null(weld)) {
            made = t;
            const Box3D_Joint j = purr_get_Box3D_Joint(&w, weld);
            PURR_CHECK(purr_has_Box3D_WeldJoint(&w, weld));
            PURR_CHECK(purr_has_Box3D_Body(&w, j.a) && !purr_entity_equal(j.a, weld) && !purr_entity_equal(j.a, ball));
            PURR_CHECK(within("the crate's mass", purr_get_Box3D_Body(&w, j.a).mass, 4, 4));
            PURR_CHECK(within("the weld's Break Force", purr_get_Box3D_Measured(&w, weld).breakForce, 1000, 1000));
            PURR_CHECK(same("the ball's sticks", purr_get_Sticky(&w, ball).stuck, 1));
        }
        if (made && !gone && purr_entity_is_null(weld)) gone = t;
    }
    printf("    welded at tick %d, let go at tick %d\n", made, gone);
    PURR_CHECK(made > 10 && made < 60);
    PURR_CHECK(same("the ticks the weld held", gone - made, 20));
    const Sticky ball = purr_get_Sticky(&w, FIRST(&w, Sticky));
    PURR_CHECK(same("the ball's sticks", ball.stuck, 1));
    PURR_CHECK(same("the ball's let-gos", ball.let, 1));
    PURR_CHECK(same("the ticks it found its weld", ball.held, 20));
    purr_world_free(&w);
}

// The door's motor drives it at 90 degrees a second to its limit of 30, where it rests (at 30.07: Box3D's limit gives a
// little to the motor's 10 newton meters); turned the other way at tick 40, to -30
PURR_TEST(identity_joints_code_run_door)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= TICKS; t++) {
        purr_world_tick(&w);
        const Door d = purr_get_Door(&w, FIRST(&w, Door));
        if (t == 6) {
            PURR_CHECK(within("the door's speed at tick 6", d.speed, 85, 95));
            PURR_CHECK(within("the door's angle at tick 6", d.angle, 4, 11));
        }
        if (t == 35) {
            PURR_CHECK(within("the door's angle at its limit", d.angle, 28.5f, 31.5f));
            PURR_CHECK(within("the door's speed at its limit", d.speed, -3, 3));
            PURR_CHECK(within("the door's upper limit", d.limit, 29.999f, 30.001f));
        }
    }
    const Door d = purr_get_Door(&w, FIRST(&w, Door));
    PURR_CHECK(within("the door's angle, turned back", d.angle, -31.5f, -28.5f));
    // It turned about its hinge: its middle is half a meter from the hinge's line, at the height it started
    const Box3D_Body body = purr_get_Box3D_Body(&w, FIRST(&w, Door));
    PURR_CHECK(within("the door's height", body.position.y, 2.95f, 3.05f));
    purr_world_free(&w);
}

// The box reads its weld's force, its weight; its Break Force lowered to 5 at tick 20, before the step, the weld breaks
// in that step, and GetComponent<Joint>() is none from tick 21
PURR_TEST(identity_joints_code_run_snapper)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= 15; t++) purr_world_tick(&w);
    Snapper s = purr_get_Snapper(&w, FIRST(&w, Snapper));
    PURR_CHECK(within("the weld's force", s.force, 9.7f, 10.3f));
    PURR_CHECK(same("the box's ticks with no weld", s.gone, 0));
    const purr_entity weld = joint_on(&w, FIRST(&w, Snapper));
    PURR_REQUIRE(!purr_entity_is_null(weld));
    // To the world: the static body of its own
    PURR_CHECK(purr_entity_equal(purr_get_Box3D_Joint(&w, weld).a, weld));
    PURR_CHECK(purr_get_Box3D_Body(&w, weld).type == Box3D_BodyType_Static);
    for (int t = 16; t <= 30; t++) purr_world_tick(&w);
    s = purr_get_Snapper(&w, FIRST(&w, Snapper));
    PURR_CHECK(same("the box's ticks with no weld", s.gone, 10));
    PURR_CHECK(purr_entity_is_null(joint_on(&w, FIRST(&w, Snapper))));
    purr_world_free(&w);
}

// NaN, infinities and the box's own body given its hinge: it stays, every number it holds is one Box3D takes, and it
// holds the box where it is
PURR_TEST(identity_joints_code_run_safe)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= 40; t++) purr_world_tick(&w);
    const purr_entity box = FIRST(&w, Safe), hinge = joint_on(&w, box);
    const Safe s = purr_get_Safe(&w, box);
    PURR_CHECK(same("the ticks the hinge was there", s.there, 39));
    PURR_CHECK(isfinite(s.angle));
    PURR_REQUIRE(!purr_entity_is_null(hinge));
    const Box3D_Joint j = purr_get_Box3D_Joint(&w, hinge);
    PURR_CHECK(purr_entity_equal(j.a, hinge));
    PURR_CHECK(finite3(j.anchorA) && finite3(j.anchorB));
    const Box3D_RevoluteJoint r = purr_get_Box3D_RevoluteJoint(&w, hinge);
    PURR_CHECK(isfinite(r.lowerAngle) && isfinite(r.upperAngle) && r.lowerAngle <= r.upperAngle);
    PURR_CHECK(isfinite(r.motorSpeed) && isfinite(r.maxMotorTorque));
    const Box3D_Body body = purr_get_Box3D_Body(&w, box);
    PURR_CHECK(within("the box's height", body.position.y, 4.95f, 5.05f));
    PURR_CHECK(within("the box's x", body.position.x, 29.95f, 30.05f));
    purr_world_free(&w);
}

// The strong hinge's motor of `force = Mathf.Infinity`, then of an infinity worked out as it runs: the most torque the
// package's joints take, 1e12, read back as that. The joint stays and spins the box at the motor's speed, 90 degrees a
// second about x and then -45; a motor of NaN keeps both
PURR_TEST(identity_joints_code_run_strong)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= 40; t++) {
        purr_world_tick(&w);
        const purr_entity box = FIRST(&w, Strong);
        if (t >= 2) PURR_REQUIRE(!purr_entity_is_null(joint_on(&w, box)));
        const Box3D_Body body = purr_get_Box3D_Body(&w, box);
        if (t == 15) PURR_CHECK(within("its spin", fabsf(body.angularVelocity.x), 1.5697f, 1.5719f));
        if (t == 28 || t == 40) PURR_CHECK(within("its spin, back", fabsf(body.angularVelocity.x), 0.7849f, 0.7859f));
        if (t == 15 || t == 28) PURR_CHECK(within("its force read", purr_get_Strong(&w, box).force, 1e12f, 1e12f));
    }
    const purr_entity box = FIRST(&w, Strong), hinge = joint_on(&w, box);
    const Strong s = purr_get_Strong(&w, box);
    PURR_CHECK(same("the ticks the hinge was there", s.there, 39));
    PURR_CHECK(within("its force read after NaN", s.force, 1e12f, 1e12f));
    const Box3D_RevoluteJoint r = purr_get_Box3D_RevoluteJoint(&w, hinge);
    PURR_CHECK(within("its motor's most", r.maxMotorTorque, 1e12f, 1e12f));
    PURR_CHECK(within("its motor's speed after NaN", fabsf(r.motorSpeed), 0.7853f, 0.7854f));
    PURR_CHECK(r.enableMotor);
    purr_world_free(&w);
}

// The tether's hinge, connected to the first post, then to the second's body after it was destroyed (the world), then
// to the first again
PURR_TEST(identity_joints_code_run_tether)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 50.0f);
    for (int t = 1; t <= 30; t++) purr_world_tick(&w);
    const purr_entity box = FIRST(&w, Tether), hinge = joint_on(&w, box);
    const Tether t = purr_get_Tether(&w, box);
    PURR_CHECK(t.connected);
    PURR_CHECK(t.toWorld);
    PURR_CHECK(t.again);
    PURR_REQUIRE(!purr_entity_is_null(hinge));
    const purr_entity post = purr_get_Box3D_Joint(&w, hinge).a;
    PURR_CHECK(purr_has_Post(&w, post) && !purr_get_Post(&w, post).second);
    purr_world_free(&w);
}

// The same ticks from a snapshot, and from the match's bytes as a client that joins has them: the same hash at every
// tick after. From tick 10 (the ball not yet stuck, the door moving) and tick 30 (the ball stuck, the box's weld broken)
PURR_TEST(identity_joints_code_run_snapshot_and_join)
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
        if (t == 30) {
            purr_world_copy(&saved[1], &w);
            size = purr_world_pack(&w, NULL, 0);
            bytes = malloc(size);
            PURR_REQUIRE(bytes != NULL);
            PURR_REQUIRE(purr_world_pack(&w, bytes, size) == size);
        }
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == JOINTS_CODE_HASH);
    for (int from = 0; from < 2; from++) {
        purr_world_copy(&b, &saved[from]);
        for (int t = from ? 31 : 11; t <= TICKS; t++) {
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
