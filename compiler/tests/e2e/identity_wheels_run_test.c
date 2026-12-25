// The package's PurrWheelCollider in a game written in C# (compiler/csharp/tests/identity-wheels, whose lowered Purr this
// is), run with the Box3D package at 50 ticks a second: a car driven through its wheels, each on an object of its own,
// every member of a wheel read and set by a class on its object, and the same through a reference.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The entity that has the component `type`
#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Driver)
FIND(Mechanic)
FIND(Tuner)

static bool near(const char *what, const float is, const float wanted, const float within)
{
    if (fabsf(is - wanted) <= within) return true;
    printf("    %s is %.7g, not %.7g\n", what, (double)is, (double)wanted);
    return false;
}

static bool near3(const char *what, const purr_float3 is, const float x, const float y, const float z, const float within)
{
    if (fabsf(is.x - x) <= within && fabsf(is.y - y) <= within && fabsf(is.z - z) <= within) return true;
    printf("    %s is (%.7g, %.7g, %.7g), not (%.7g, %.7g, %.7g)\n", what, (double)is.x, (double)is.y, (double)is.z, (double)x, (double)y,
           (double)z);
    return false;
}

static Driver driver(void)
{
    return purr_get_Driver(&world, find_Driver());
}

static Box3D_Wheel wheel(const purr_entity e)
{
    return purr_get_Box3D_Wheel(&world, e);
}

static purr_entity entity_at(const purr_list list, const int32_t i)
{
    const purr_entity *at = purr_list_at(list, i, sizeof *at);
    return at ? *at : (purr_entity){0};
}

static AxleInfo axle_at(const purr_list list, const int32_t i)
{
    const AxleInfo *at = purr_list_at(list, i, sizeof *at);
    return at ? *at : (AxleInfo){0};
}

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

// The driver has the four wheels their own objects handed it, by the two fields, the array and the axles; the car
// stands on them, a quarter of its weight on each; it goes when they are driven, turns as they are steered, and stops
// when the back ones are braked.
PURR_TEST(identity_wheels_run_the_car_is_driven)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Driver(&world, find_Driver()));
    const purr_entity car = find_Driver();
    Driver d = driver();
    PURR_REQUIRE(purr_list_count(d.rear) == 2 && purr_list_count(d.axles) == 2);
    const purr_entity wheels[4] = {d.frontLeft, d.frontRight, entity_at(d.rear, 0), entity_at(d.rear, 1)};
    for (int i = 0; i < 4; i++) {
        PURR_REQUIRE(purr_has_Box3D_Wheel(&world, wheels[i]));
        PURR_CHECK(purr_entity_equal(purr_get_Box3D_Part(&world, wheels[i]).of, car));
        const Box3D_Wheel w = wheel(wheels[i]);
        PURR_CHECK(near3("a wheel's center", w.center, i % 2 ? 0.9f : -0.9f, 0, i < 2 ? 1.4f : -1.4f, 0));
        const AxleInfo axle = axle_at(d.axles, i / 2);
        PURR_CHECK(purr_entity_equal(i % 2 ? axle.right : axle.left, wheels[i]));
    }

    // At rest on its springs: nothing drives it, and each wheel carries a quarter of the car
    ticks(150);
    d = driver();
    PURR_CHECK(d.grounded == 4 && d.gas == 0);
    for (int i = 0; i < 4; i++) {
        const Box3D_Wheel w = wheel(wheels[i]);
        PURR_CHECK(w.grounded && near("a wheel's force", w.force, 1500 * 10 / 4.0f, 20) && near("its sprung mass", w.sprungMass, 375, 0.5f));
    }
    PURR_CHECK(near("the speed at rest", d.speed, 0, 0.01f));

    // Driven: the front by the driver's 1500 at a quarter of the gas, the back by what the axles add each tick
    d.gas = 0.25f;
    PURR_REQUIRE(purr_set_Driver(&world, car, d));
    ticks(100);
    PURR_CHECK(near("the front's torque", wheel(wheels[0]).motorTorque, 375, 0) && near("the back's", wheel(wheels[2]).motorTorque, 250, 0));
    Box3D_Body body = purr_get_Box3D_Body(&world, car);
    d = driver();
    const float turns = body.velocity.z / 0.35f * 60 / 6.2831853f; // in a minute, of a wheel that rolls
    PURR_CHECK(body.velocity.z > 3 && body.velocity.z < 9);
    PURR_CHECK(near("the wheels' speed", d.speed, turns, turns * 0.1f));

    // Steered to the right, by the axle's 20 after the driver's 30
    d.gas = 0;
    d.turn = 1;
    PURR_REQUIRE(purr_set_Driver(&world, car, d));
    ticks(50);
    PURR_CHECK(near("the front's steering", wheel(wheels[1]).steerAngle, 20, 0) && near("the back's", wheel(wheels[3]).steerAngle, 0, 0));
    body = purr_get_Box3D_Body(&world, car);
    d = driver();
    PURR_CHECK(body.angularVelocity.y > 0.1f && d.slip != 0);

    // Braked by the back alone, straight again, until it stands; the axles add nothing now
    d.turn = 0;
    d.braking = true;
    PURR_REQUIRE(purr_set_Driver(&world, car, d));
    for (int i = 2; i < 4; i++) {
        Box3D_Wheel w = wheel(wheels[i]);
        w.motorTorque = 0;
        PURR_REQUIRE(purr_set_Box3D_Wheel(&world, wheels[i], w));
    }
    ticks(1);
    PURR_CHECK(near("the back's brakes", wheel(wheels[3]).brakeTorque, 3000, 0) && near("the front's", wheel(wheels[0]).brakeTorque, 0, 0));
    ticks(300);
    body = purr_get_Box3D_Body(&world, car);
    PURR_CHECK(near3("the braked car's speed", body.velocity, 0, 0, 0, 0.02f));
    PURR_CHECK(driver().grounded == 4);
    purr_world_free(&world);
}

// Every member set by a class on the wheel's own object, and read by it in the tick after: what Unity's own come back
// as, held to what Unity holds them to (a mass of 0 is 0.00001, a damping of 0 is 0.001, a turn past 360 is 360).
PURR_TEST(identity_wheels_run_every_member)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Tuner(&world, find_Tuner()));
    const purr_entity at = find_Tuner();
    Tuner t = purr_get_Tuner(&world, at);
    PURR_REQUIRE(t.ticks == 1);
    // As it was spawned, before the first step
    PURR_CHECK(near("radius", t.radius, 0.35f, 0) && near("distance", t.distance, 0.3f, 0) && near("mass", t.mass, 20, 0));
    PURR_CHECK(near("damping", t.damping, 0.25f, 0) && near("app", t.app, 0, 0) && near("spring", t.spring, 35000 + 4500, 0));
    PURR_CHECK(near("stiffness", t.stiffness, 1 + 0.2f, 0) && t.on && !t.limited && t.left == 0 && !t.stands && !t.onGround);
    PURR_CHECK(near3("center", t.center, -0.8f, 0, -0.8f, 0));

    ticks(1);
    t = purr_get_Tuner(&world, at);
    PURR_CHECK(near("radius", t.radius, 0.4f, 0) && near("distance", t.distance, 0.2f, 0) && near("mass", t.mass, 0.00001f, 0));
    PURR_CHECK(near("damping", t.damping, 0.001f, 0) && near("app", t.app, 0.1f, 0) && near("spring", t.spring, 23000, 0));
    PURR_CHECK(near("stiffness", t.stiffness, 2 + 0.3f, 1e-6f) && t.limited && t.left == 1 << 4 && near("steered", t.steered, 360, 0));
    PURR_CHECK(near3("center", t.center, 0, 0.1f, 0, 1e-6f));
    PURR_CHECK(wheel(at).targetPosition == 1);

    ticks(1);
    t = purr_get_Tuner(&world, at);
    PURR_CHECK(near("radius", t.radius, 0.5f, 1e-6f) && near("distance", t.distance, 0.4f, 1e-6f) && near("steered", t.steered, 10, 0));
    PURR_CHECK(near3("center", t.center, 0, 1.1f, 0, 1e-6f) && near("sprung", t.sprung, 100, 0));
    PURR_CHECK(near("turning", t.turning, 90, 1) && near("spun", t.spun, 15, 0.2f)); // (its axle's damping slows it a little)

    // Turned off, then on again
    ticks(1);
    t = purr_get_Tuner(&world, at);
    PURR_CHECK(!t.on && !t.stands && near("sprung", t.sprung, 0, 0));
    ticks(1);
    t = purr_get_Tuner(&world, at);
    PURR_CHECK(t.on && t.ticks == 5 && t.sprung > 0);
    purr_world_free(&world);
}

// The same through a reference, to a wheel on an object twice the size of the trailer: a length set is twice that long
// in the match and reads back as it was set. `attachedRigidbody` and GetComponentInParent<PurrRigidbody>() find the
// trailer, and the searches every wheel there is.
PURR_TEST(identity_wheels_run_through_a_reference)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Mechanic(&world, find_Mechanic()));
    Mechanic m = purr_get_Mechanic(&world, find_Mechanic());
    PURR_REQUIRE(purr_has_Box3D_Wheel(&world, m.spare));
    PURR_CHECK(near("reach", m.reach, (0.35f + 0.3f) / 2, 1e-6f));
    Box3D_Wheel spare = wheel(m.spare);
    PURR_CHECK(near("radius", spare.radius, 0.4f, 1e-6f) && near("distance", spare.suspensionDistance, 0.2f, 1e-6f) && near("mass", spare.mass, 30, 0) &&
               near("app", spare.forceAppPointDistance, 0.1f, 1e-6f));
    PURR_CHECK(near3("center", spare.center, 0.8f, -0.2f, 0.8f, 1e-6f));
    PURR_CHECK(spare.mask == (INT64_C(0xFFFFFFFF) & ~INT64_C(0x10)) || spare.mask == ~INT64_C(0x10));
    PURR_CHECK(near("the own wheel's brakes", wheel(find_Mechanic()).brakeTorque, 50, 0));
    const purr_entity trailer = purr_get_Box3D_Part(&world, m.spare).of;
    PURR_CHECK(purr_entity_equal(m.holds, trailer) && m.carried);
    PURR_CHECK(m.wheels == 8 && m.parts == 8);
    // The first wheel a search finds is set, and no other
    int damped = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Box3D_Wheel(&world, e) && wheel(e).dampingRate == 0.375f) damped++;
    }
    PURR_CHECK(damped == 1);
    ticks(1);
    m = purr_get_Mechanic(&world, find_Mechanic());
    PURR_CHECK(near("reach", m.reach, 0.2f + 0.1f, 1e-6f));
    bool stood = false;
    for (int i = 0; i < 60; i++) {
        ticks(1);
        m = purr_get_Mechanic(&world, find_Mechanic());
        stood |= m.pressed > 0;
    }
    PURR_CHECK(stood);
    spare = wheel(m.spare);
    const Box3D_Body body = purr_get_Box3D_Body(&world, trailer);
    PURR_CHECK(near("distance", spare.suspensionDistance, 0, 0));
    // Its place is its center on the trailer, with no travel left
    const purr_float3 from = {m.at.x - body.position.x, m.at.y - body.position.y, m.at.z - body.position.z};
    PURR_CHECK(near("how far the place is from the trailer's", sqrtf(from.x * from.x + from.y * from.y + from.z * from.z),
                    sqrtf(0.8f * 0.8f * 2 + 0.2f * 0.2f), 0.01f));
    purr_world_free(&world);
}
