// The package's 2D joints in a game written in C# (compiler/csharp/tests/identity-purr-joints2d, whose lowered Purr this
// is), run with the Box2D package: each class finds its joint with GetComponent and reads and changes it as Unity's
// code does. The rigs are rigs.tprefab, as the bake writes them: the object's body is the joint's `a`, the world or
// the connected body `b`. 50 ticks a second, the package's gravity of 10.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static bool find_##type(type *out, purr_entity *at)                                \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (!purr_has_##type(&world, e)) continue;                                 \
            *out = purr_get_##type(&world, e);                                         \
            if (at) *at = e;                                                           \
            return true;                                                               \
        }                                                                              \
        return false;                                                                  \
    }
FIND(Wheel)
FIND(Gate)
FIND(Lift)
FIND(Pendulum)
FIND(Bouncer)
FIND(Cutter)
FIND(Brake)
FIND(Axle)
FIND(Plank)
FIND(Tuner)

// The Hanger whose `weak` is `weak`
static bool find_hanger(const bool weak, Hanger *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Hanger(&world, e)) continue;
        *out = purr_get_Hanger(&world, e);
        if (out->weak == weak) return true;
    }
    return false;
}

static bool near(const char *what, const int tick, const float v, const float want, const float within)
{
    if (fabsf(v - want) <= within) return true;
    printf("    %s at its tick %d is %.7g, not %g (within %g)\n", what, tick, v, want, within);
    return false;
}

static const float radian = 57.2957795f;

// Ticks until the wheel has run `ticks` times (every class is made with it, so each has run as often)
static void until(const int ticks)
{
    Wheel w = {0};
    for (int i = 0; i < ticks + 10 && !(find_Wheel(&w, NULL) && w.ticks >= ticks); i++) purr_world_tick(&world);
}

static void begin(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    until(1);
}

// The disc's hinge motor, turned on by its code at 90 degrees a second: the disc turns at -90 (the hinge's angle is the
// world's end from the disc's), and the joint's speed reads 90
PURR_TEST(identity_purr_joints2d_run_a_hinge_motor_set_from_code_turns_its_disc)
{
    begin();
    until(20);
    Wheel w = {0};
    purr_entity at = {0};
    PURR_REQUIRE(find_Wheel(&w, &at));
    PURR_CHECK(w.motorOn);
    PURR_CHECK(near("Wheel.motorSpeed", w.ticks, w.motorSpeed, 90, 1e-3f));
    PURR_CHECK(near("Wheel.speed", w.ticks, w.speed, 90, 0.5f));
    PURR_CHECK(near("the disc's spin", w.ticks, purr_get_Box2D_Body(&world, at).spin * radian, -90, 0.5f));
    // Its angle: -(the disc's turn) as the last step left it, read before this tick's step turned it 1.8 degrees more
    PURR_CHECK(near("Wheel.angle", w.ticks, w.angle, -purr_get_Box2D_Body(&world, at).angle * radian - 90 * 0.02f, 0.01f));
    purr_world_free(&world);
}

// The gate's limits, set by its code to -10 and 30: it falls about its hinge to its upper limit and rests there,
// turned -30
PURR_TEST(identity_purr_joints2d_run_hinge_limits_set_from_code_hold_the_gate)
{
    begin();
    until(150);
    Gate g = {0};
    purr_entity at = {0};
    PURR_REQUIRE(find_Gate(&g, &at));
    PURR_CHECK(g.limited);
    PURR_CHECK(near("Gate.upper", g.ticks, g.upper, 30, 1e-3f));
    PURR_CHECK(near("Gate.angle", g.ticks, g.angle, 30, 0.5f));
    PURR_CHECK(near("Gate.reference", g.ticks, g.reference, 0, 1e-4f));
    PURR_CHECK(near("the gate's turn", g.ticks, purr_get_Box2D_Body(&world, at).angle * radian, -30, 0.5f));
    purr_world_free(&world);
}

// The lift's slider motor, at 1 meter a second along the world's up from the lift's end: the lift goes down at 1, and
// its translation grows by 0.02 a tick
PURR_TEST(identity_purr_joints2d_run_a_slider_motor_moves_the_lift)
{
    begin();
    until(10);
    Lift l = {0};
    purr_entity at = {0};
    PURR_REQUIRE(find_Lift(&l, &at));
    const float before = l.translation, y = purr_get_Box2D_Body(&world, at).position.y;
    PURR_CHECK(near("Lift.speed", l.ticks, l.speed, 1, 0.01f));
    until(20);
    PURR_REQUIRE(find_Lift(&l, &at));
    PURR_CHECK(near("Lift.translation", l.ticks, l.translation - before, 0.2f, 0.01f));
    PURR_CHECK(near("the lift's fall", l.ticks, y - purr_get_Box2D_Body(&world, at).position.y, 0.2f, 0.01f));
    purr_world_free(&world);
}

// The rope of 2 meters made 1 at the pendulum's tenth tick, and the spring made 4 hertz
PURR_TEST(identity_purr_joints2d_run_a_distance_and_a_spring_set_from_code)
{
    begin();
    until(9);
    Pendulum p = {0};
    purr_entity at = {0};
    PURR_REQUIRE(find_Pendulum(&p, &at));
    PURR_CHECK(near("Pendulum.distance", p.ticks, p.distance, 2, 1e-5f));
    PURR_CHECK(!p.rope);
    until(80);
    PURR_REQUIRE(find_Pendulum(&p, &at));
    PURR_CHECK(near("Pendulum.distance", p.ticks, p.distance, 1, 1e-5f));
    const purr_float2 ball = purr_get_Box2D_Body(&world, at).position;
    PURR_CHECK(near("the ball from the rope's end", p.ticks, sqrtf((ball.x - 15) * (ball.x - 15) + (ball.y - 8) * (ball.y - 8)), 1, 0.01f));
    Bouncer b = {0};
    PURR_REQUIRE(find_Bouncer(&b, NULL));
    PURR_CHECK(near("Bouncer.frequency", b.ticks, b.frequency, 4, 1e-5f));
    PURR_CHECK(near("Bouncer.damping", b.ticks, b.damping, 0.25f, 1e-5f));
    PURR_CHECK(near("Bouncer.distance", b.ticks, b.distance, 1, 1e-5f));
    purr_world_free(&world);
}

// A weld holding a box of a kilogram reads its weight, 10 newtons. The first's Break Force, lowered to 5 by its code at
// its fifth tick, breaks it in the sixth tick's step: GetComponent finds none from its seventh. The other's, 100 as the
// bake writes it, holds
PURR_TEST(identity_purr_joints2d_run_a_weld_breaks_past_its_break_force)
{
    begin();
    until(4);
    Hanger weak = {0}, strong = {0};
    PURR_REQUIRE(find_hanger(true, &weak) && find_hanger(false, &strong));
    PURR_CHECK(!weak.broken);
    PURR_CHECK(near("Hanger.force", weak.ticks, weak.force, 10, 0.5f));
    PURR_CHECK(weak.breakForce > 3e38f);
    PURR_CHECK(near("Hanger.breakForce", strong.ticks, strong.breakForce, 100, 0));
    until(6);
    PURR_REQUIRE(find_hanger(true, &weak));
    PURR_CHECK(!weak.broken);
    PURR_CHECK(near("Hanger.breakForce", weak.ticks, weak.breakForce, 5, 0));
    until(7);
    PURR_REQUIRE(find_hanger(true, &weak));
    PURR_CHECK(weak.broken);
    until(60);
    PURR_REQUIRE(find_hanger(true, &weak) && find_hanger(false, &strong));
    PURR_CHECK(weak.broken);
    PURR_CHECK(!strong.broken);
    PURR_CHECK(near("Hanger.force", strong.ticks, strong.force, 10, 0.5f));
    purr_world_free(&world);
}

// A rope turned off at the cutter's fifth tick and on at its eighth, read from the next, and destroyed at its tenth:
// none from its eleventh. It's to the world (no connected body), and its bodies don't meet
PURR_TEST(identity_purr_joints2d_run_a_joint_turned_off_on_and_destroyed)
{
    begin();
    Cutter c = {0};
    for (int t = 1; t <= 12; t++) {
        until(t);
        PURR_REQUIRE(find_Cutter(&c, NULL) && c.ticks == t);
        PURR_CHECK(c.there == (t <= 10));
        if (t > 10) continue;
        PURR_CHECK(c.on == !(t >= 6 && t <= 8));
        PURR_CHECK(c.free);
        PURR_CHECK(!c.collides);
    }
    purr_world_free(&world);
}

// A friction joint's forces and a wheel joint's suspension, set and read back
PURR_TEST(identity_purr_joints2d_run_friction_and_wheel_members)
{
    begin();
    until(3);
    Brake b = {0};
    Axle a = {0};
    PURR_REQUIRE(find_Brake(&b, NULL) && find_Axle(&a, NULL));
    PURR_CHECK(near("Brake.force", b.ticks, b.force, 20, 0));
    PURR_CHECK(near("Brake.torque", b.ticks, b.torque, 5, 0));
    PURR_CHECK(near("Axle.frequency", a.ticks, a.frequency, 3, 0));
    PURR_CHECK(near("Axle.speed", a.ticks, a.speed, -180, 1));
    purr_world_free(&world);
}

// The Twisted box whose body began at x `x` (45.5 lowered by code, 48.5 the Inspector's torque and Disable, 51 the
// Inspector's force and Disable)
static bool find_twisted(const float x, Twisted *out, purr_entity *at)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Twisted(&world, e) || fabsf(purr_get_Box2D_Body(&world, e).position.x - x) > 0.5f) continue;
        *out = purr_get_Twisted(&world, e);
        if (at) *at = e;
        return true;
    }
    return false;
}

// Breaking by torque, and Break Action Disable against Destroy. A box hung at its corner twists its weld by its weight
// times half its width, 5 newton meters: the first's Break Torque, lowered to 1 by its code at its fifth tick, breaks
// it in that tick's step and destroys it (none from the sixth), and the box falls; the second's Inspector Break Torque
// of 2 with Disable turns the weld off in the first step, its entity kept and the joint read off from then on; and the
// third, hung at its top (no twist), by its Break Force of 5 with Disable, likewise. Neither box is held after
PURR_TEST(identity_purr_joints2d_run_welds_break_by_torque_destroyed_or_turned_off)
{
    begin();
    until(4);
    Twisted lowered = {0}, disabled = {0}, forced = {0};
    purr_entity a = {0}, b = {0}, c = {0};
    PURR_REQUIRE(find_twisted(45.5f, &lowered, &a));
    PURR_CHECK(lowered.there && lowered.on);
    PURR_CHECK(near("Twisted.torque", lowered.ticks, fabsf(lowered.torque), 5, 0.5f));
    PURR_CHECK(lowered.breakTorque > 3e38f);
    PURR_REQUIRE(find_twisted(48.5f, &disabled, &b) && find_twisted(51, &forced, &c));
    PURR_CHECK(disabled.there && !disabled.on);
    PURR_CHECK(near("Twisted.breakTorque", disabled.ticks, disabled.breakTorque, 2, 0));
    PURR_CHECK(forced.there && !forced.on);
    until(6);
    PURR_REQUIRE(find_twisted(45.5f, &lowered, &a));
    PURR_CHECK(lowered.there && lowered.on);
    PURR_CHECK(near("Twisted.breakTorque", lowered.ticks, lowered.breakTorque, 1, 0));
    until(7);
    PURR_REQUIRE(find_twisted(45.5f, &lowered, &a));
    PURR_CHECK(!lowered.there);
    until(40);
    PURR_REQUIRE(find_twisted(45.5f, &lowered, &a) && find_twisted(48.5f, &disabled, &b) && find_twisted(51, &forced, &c));
    PURR_CHECK(!lowered.there);
    PURR_CHECK(disabled.there && !disabled.on);
    PURR_CHECK(forced.there && !forced.on);
    // Each falls, held by nothing: below where it hung by more than a meter
    PURR_CHECK(purr_get_Box2D_Body(&world, a).position.y < 6);
    PURR_CHECK(purr_get_Box2D_Body(&world, b).position.y < 6);
    PURR_CHECK(purr_get_Box2D_Body(&world, c).position.y < 6);
    purr_world_free(&world);
}

// The plank's prefab spawned turned a quarter (Level): its weld to the world, whose own static body the glue turns as
// the object is (Box2D.StartJointAtTransform), holds it where it was spawned, turned 90 degrees with its left end, now
// its lower, at (60, 7). A weld whose world end stayed unturned would twist it back toward 0
PURR_TEST(identity_purr_joints2d_run_a_world_weld_on_a_prefab_spawned_turned_holds_it_turned)
{
    begin();
    until(60);
    Plank p = {0};
    purr_entity at = {0};
    PURR_REQUIRE(find_Plank(&p, &at));
    PURR_CHECK(near("Plank.angle", 60, p.angle, 90, 0.5f));
    PURR_CHECK(near("Plank.at.x", 60, p.at.x, 60, 0.01f));
    PURR_CHECK(near("Plank.at.y", 60, p.at.y, 8, 0.01f));
    purr_world_free(&world);
}

// The world's hash after 200 ticks of every rig, the welds broken by force and by torque and turned off among them: the
// same run twice, and the bits pinned (crossplatform: native here; web wasn't run by the piece that pinned it)
#define JOINTS2D_HASH UINT64_C(0x086245d9391f78cc)
PURR_TEST(identity_purr_joints2d_run_the_world_with_breaking_joints_hashes_the_same)
{
    uint64_t hashes[2];
    for (int run = 0; run < 2; run++) {
        begin();
        until(200);
        hashes[run] = purr_world_hash(&world);
        purr_world_free(&world);
    }
    printf("    hash %016llx, again %016llx\n", (unsigned long long)hashes[0], (unsigned long long)hashes[1]);
    PURR_CHECK(hashes[0] == hashes[1]);
    PURR_CHECK(hashes[0] == JOINTS2D_HASH);
}

// The members no other rig sets (Tuner): a weld's Frequency and Damping Ratio, a slider's limits (given the upper
// first, taken in order) and Use Limits, a rope made of a distance joint and its distance, a spring's distance, Enable
// Collision, and Connected Rigid Body set to another body at the third tick and to none, the world, at the sixth; each
// read back the tick it's set and after
PURR_TEST(identity_purr_joints2d_run_the_other_members_set_and_read_back)
{
    begin();
    Tuner t = {0};
    PURR_REQUIRE(find_Tuner(&t, NULL));
    PURR_CHECK(near("Tuner.frequency", t.ticks, t.frequency, 3, 0));
    PURR_CHECK(near("Tuner.damping", t.ticks, t.damping, 0.5f, 0));
    PURR_CHECK(near("Tuner.low", t.ticks, t.low, -0.25f, 1e-6f));
    PURR_CHECK(near("Tuner.high", t.ticks, t.high, 0.5f, 1e-6f));
    PURR_CHECK(t.limited);
    PURR_CHECK(t.rope);
    PURR_CHECK(near("Tuner.ropeLength", t.ticks, t.ropeLength, 1.5f, 0));
    PURR_CHECK(near("Tuner.springLength", t.ticks, t.springLength, 2, 0));
    PURR_CHECK(near("Tuner.reference", t.ticks, t.reference, 0, 1e-4f));
    PURR_CHECK(!t.collides && !t.connected && !t.toOther);
    until(2);
    PURR_REQUIRE(find_Tuner(&t, NULL));
    PURR_CHECK(t.collides && !t.connected);
    until(3);
    PURR_REQUIRE(find_Tuner(&t, NULL));
    PURR_CHECK(t.connected && t.toOther);
    until(5);
    PURR_REQUIRE(find_Tuner(&t, NULL));
    PURR_CHECK(t.connected && t.toOther);
    until(6);
    PURR_REQUIRE(find_Tuner(&t, NULL));
    PURR_CHECK(!t.connected && !t.toOther);
    // The slider, along the world's up from where it began, is held within its limits by the step (the weld holds
    // the box where it is, so it stays at 0, within them)
    PURR_CHECK(t.slid >= -0.25f - 0.01f && t.slid <= 0.5f + 0.01f);
    purr_world_free(&world);
}
