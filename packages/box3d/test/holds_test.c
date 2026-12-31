// What a joint says it holds (holds.purr): Joint's force and torque, and Measured's, are what a box at rest needs to stay
// where it is, for every kind of joint, by its locked axes, its limits, its springs, its motors and its drives, whichever
// way its frame and its other body are turned. A joint of the box's own (Measured.own) leaves out what a hinge's, a
// slider's and a ball's motor, spring and drive give, as Unity's joints do (measured in Unity 6000.3.27f1: currentForce,
// currentTorque, and which of them Break Force and Break Torque break). A box that can't turn is held as well, with no
// torque. A wheel's motor turns it as hard as it's told. A thin pole's joint holds it in every step.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "holds.h"
#include "purr_test.h"

enum { KINDS = Kind_Weld + 1, REST = 250 };

static const char *const names[KINDS] = {
    "hinge, lower limit", "hinge, upper limit", "hinge aslant", "hinge, motor", "hinge, spring", "hinge, drive", "hinge, motor into its limit",
    "hinge past half a turn",
    "slider, lower limit", "slider, upper limit", "slider aslant", "slider, motor", "slider, spring", "slider, drive", "slider, motor into its limit",
    "ball, cone", "ball, lower twist", "ball, upper twist", "ball, cone and twist", "ball, motor", "ball, spring", "ball, drive", "ball, motor into its limit",
    "wheel, spring", "wheel, lower limit", "wheel, upper limit", "wheel, motor", "wheel, steered", "wheel, steering limit",
    "motor joint, springs", "motor joint, speeds", "rope", "rope, longest", "rope, spring", "weld",
};

static purr_entity at(const purr_list list, const int index)
{
    return *(const purr_entity *)purr_list_at(list, index, sizeof(purr_entity));
}

static purr_float3 plus(const purr_float3 a, const purr_float3 b)
{
    return (purr_float3){a.x + b.x, a.y + b.y, a.z + b.z};
}

static purr_float3 cross(const purr_float3 a, const purr_float3 b)
{
    return (purr_float3){a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}

static purr_float3 turned(const purr_quaternion by, const purr_float3 v)
{
    const purr_float3 q = {by.value.x, by.value.y, by.value.z};
    const purr_float3 t = cross(q, v), twice = {2 * t.x, 2 * t.y, 2 * t.z}, more = cross(q, twice);
    const float w = by.value.w;
    return (purr_float3){v.x + w * twice.x + more.x, v.y + w * twice.y + more.y, v.z + w * twice.z + more.z};
}

static bool is(const char *rig, const char *what, const purr_float3 got, const purr_float3 want)
{
    const float x = got.x - want.x, y = got.y - want.y, z = got.z - want.z, off = sqrtf(x * x + y * y + z * z);
    if (off < 0.05f) return true;
    printf("    %s: %s (%.3f, %.3f, %.3f), not (%.3f, %.3f, %.3f)\n", rig, what, (double)got.x, (double)got.y, (double)got.z,
           (double)want.x, (double)want.y, (double)want.z);
    return false;
}

// The torque that keeps a box's weight from turning it about its joint's anchor
static purr_float3 upright(purr_world *w, const purr_entity joint)
{
    const Box3D_Joint j = purr_get_Box3D_Joint(w, joint);
    return cross(turned(purr_get_Box3D_Body(w, j.b).rotation, j.anchorB), (purr_float3){0, -9.81f, 0});
}

static const purr_float3 WEIGHT = {0, 9.81f, 0}, NONE = {0, 0, 0};

PURR_TEST(box3d_joints_say_what_they_hold)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < REST; i++) purr_world_tick(&w);
    static const char *const sets[] = {"", ", its own", ", a box that can't turn any more", ", a box that can't turn"};
    for (int i = 0; i < 4 * KINDS; i++) {
        const int kind = i % KINDS, set = i / KINDS;
        const bool own = set == 1, stiff = set > 1;
        char rig[80];
        snprintf(rig, sizeof rig, "%s%s", names[kind], sets[set]);
        const purr_entity joint = at(w.Rigs.joints, i);
        const Box3D_Joint j = purr_get_Box3D_Joint(&w, joint);
        const Box3D_Measured m = purr_get_Box3D_Measured(&w, joint);
        const Box3D_Body box = purr_get_Box3D_Body(&w, j.b);
        PURR_CHECK(fabsf(box.velocity.x) + fabsf(box.velocity.y) + fabsf(box.velocity.z) < 0.01f);
        const purr_float3 holds = stiff ? NONE : upright(&w, joint);
        PURR_CHECK(is(rig, "Joint.force is", j.force, WEIGHT));
        PURR_CHECK(is(rig, "Joint.torque is", j.torque, holds));
        purr_float3 force = WEIGHT, torque = holds;
        // Its own: what holds a hinge's and a ball's turn, or how far a slider slid, isn't counted where a motor, a spring or
        // a drive does it; and a limit holds what the motor pushes into it too
        if (own && (kind == Kind_HingeMotor || kind == Kind_HingeSpring || kind == Kind_HingeDrive)) torque.z = 0;
        if (own && (kind == Kind_BallMotor || kind == Kind_BallSpring || kind == Kind_BallDrive)) torque = NONE;
        if (own && (kind == Kind_SliderMotor || kind == Kind_SliderSpring || kind == Kind_SliderDrive)) force = NONE;
        if (own && kind == Kind_HingeBoth) torque = plus(torque, (purr_float3){0, 0, 10});
        if (own && kind == Kind_BallBoth) torque = plus(torque, (purr_float3){10, 0, 0});
        if (own && kind == Kind_SliderBoth) force = plus(force, (purr_float3){0, 10, 0});
        PURR_CHECK(is(rig, "Measured.force is", m.force, force));
        PURR_CHECK(is(rig, "Measured.torque is", m.torque, torque));
    }
    // Two joints of one box: the ball has its weight, and the ParallelJoint the torque
    static const char *const levels[] = {"parallel", "parallel past half a turn", "parallel, a box that can't turn any more"};
    for (int i = 0; i < 3; i++) {
        const purr_entity level = at(w.Rigs.levels, 2 * i), ball = at(w.Rigs.levels, 2 * i + 1);
        PURR_CHECK(is(levels[i], "Joint.force is", purr_get_Box3D_Joint(&w, level).force, NONE));
        PURR_CHECK(is(levels[i], "Joint.torque is", purr_get_Box3D_Joint(&w, level).torque, i == 2 ? NONE : upright(&w, ball)));
        PURR_CHECK(is(levels[i], "its ball's Joint.force is", purr_get_Box3D_Joint(&w, ball).force, WEIGHT));
        PURR_CHECK(is(levels[i], "its ball's Joint.torque is", purr_get_Box3D_Joint(&w, ball).torque, NONE));
    }
    // Which broke: the hinge's limit past 8 newton meters and the slider's past 5 newtons, and past 8 the motor of a hinge that
    // isn't the box's own
    static const bool breaks[] = {false, false, false, true, false, true, false, true, false};
    for (int i = 0; i < (int)(sizeof breaks / sizeof *breaks); i++) {
        const bool broke = !purr_has_Box3D_Joint(&w, at(w.Rigs.breaking, i));
        if (broke != breaks[i]) printf("    breaking %d: %s\n", i, broke ? "broke" : "held");
        PURR_CHECK(broke == breaks[i]);
    }
    // The joints of thin poles held them all the while: one that lets go for a step has several times the weight in the next
    static const char *const poles[] = {"hinge", "weld", "slider", "motor joint", "ball"};
    for (int i = 0; i < (int)(sizeof poles / sizeof *poles); i++) {
        int broken = 0;
        for (int j = 0; j < 40; j++) broken += !purr_has_Box3D_Joint(&w, at(w.Rigs.poles, 40 * i + j));
        if (broken) printf("    %d of 40 thin poles broke off their %s\n", broken, poles[i]);
        PURR_CHECK(broken == 0);
    }
    purr_world_free(&w);
}

// A box that 2 newton meters turn about an axis it weighs 1/6 kilogram square meters about
PURR_TEST(box3d_a_wheels_motor_turns_as_hard_as_its_told)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < 50; i++) purr_world_tick(&w);
    for (int i = 0; i < 2; i++) {
        const float spin = purr_get_Box3D_Body(&w, at(w.Rigs.wheels, i)).angularVelocity.z;
        printf("    %s: %.3f radians a second after a second\n", i ? "steered" : "not steered", (double)spin);
        PURR_CHECK(fabsf(spin - 12) < 0.05f);
    }
    purr_world_free(&w);
}
