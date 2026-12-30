// A component the code has just added, read, changed and called on the lines after its AddComponent, in a game written
// in Unity's C# (compiler/csharp/tests/identity-added-uses, whose lowered Purr this is). 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world w;

// The one entity that has a T
#define THE(T) the(purr_has_##T)

static purr_entity the(bool (*has)(const purr_world *, purr_entity))
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (has(&w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_entity keeper(const int way)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Keeper(&w, e) && purr_get_Keeper(&w, e).way == way) return e;
    }
    return (purr_entity){0};
}

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&w);
}

// Until the court's objects have run once
static bool begin(void)
{
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < 4; i++) {
        purr_world_tick(&w);
        if (purr_has_User(&w, THE(User)) && purr_get_User(&w, THE(User)).ticks == 1) return true;
    }
    return false;
}

static bool near3(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    if (fabsf(v.x - x) < 1e-3f && fabsf(v.y - y) < 1e-3f && fabsf(v.z - z) < 1e-3f) return true;
    printf("    %s is (%g, %g, %g), not (%g, %g, %g)\n", what, v.x, v.y, v.z, x, y, z);
    return false;
}
#define IS(v, ...) near3(#v, v, __VA_ARGS__)

PURR_TEST(in_unity_a_component_is_read_and_called_right_after_its_add)
{
    PURR_REQUIRE(begin());
    User user = purr_get_User(&w, THE(User));
    // Its default, then as each line left it: a field, a method, a test, a TryGetComponent, a method of its own
    PURR_CHECK(user.before == 0 && user.made == 1 && user.changed == 10 && user.doubled == 20);
    PURR_CHECK(user.there == 111 && user.found == 10 && user.later == 11);
    PURR_REQUIRE(purr_has_Shield(&w, THE(User)));
    PURR_CHECK(purr_get_Shield(&w, THE(User)).power == 11 && purr_get_Shield(&w, THE(User)).boosts == 1);
    PURR_CHECK(purr_get_Shield(&w, THE(User)).ticks == 0); // (its own methods run from the next tick on)

    // In a field, as an argument, as what a method gives, and at once
    const Holder holder = purr_get_Holder(&w, THE(Holder));
    PURR_CHECK(holder.seen == 9 && holder.high == 4 && holder.above == 6);
    PURR_CHECK(holder.taken == 6 && holder.given == 3 && holder.direct == 8 && holder.maybe == 5);

    ticks(1);
    PURR_CHECK(purr_get_Shield(&w, THE(User)).ticks == 1);
    ticks(1);
    PURR_CHECK(purr_get_User(&w, THE(User)).found == 15);     // One it only reads
    PURR_CHECK(purr_get_Holder(&w, THE(Holder)).after == 5); // The field holds it still
    purr_world_free(&w);
}

PURR_TEST(in_unity_a_component_added_to_another_object_is_found_at_once)
{
    PURR_REQUIRE(begin());
    const Other other = purr_get_Other(&w, THE(Other));
    PURR_CHECK(other.seen == 14 && other.onMade == 13 && other.speed == 3 && other.stays == 11);
    PURR_REQUIRE(purr_has_Shield(&w, other.target) && purr_has_Shield(&w, other.made) && purr_has_Shield(&w, other.second));
    PURR_CHECK(purr_get_Shield(&w, other.target).power == 4);
    PURR_CHECK(purr_get_Shield(&w, other.made).power == 13 && purr_get_Shield(&w, other.made).boosts == 1);
    PURR_CHECK(purr_get_Shield(&w, other.second).power == 6);
    // One whose methods move the object gives it a place
    PURR_REQUIRE(purr_has_Mover(&w, other.bare) && purr_has_Transform(&w, other.bare) && purr_has_Mover(&w, other.made));
    const float from = purr_get_Transform(&w, other.bare).localPosition.x, on = purr_get_Transform(&w, other.made).localPosition.x;
    ticks(2);
    PURR_CHECK(purr_get_Transform(&w, other.bare).localPosition.x == from + 6);
    PURR_CHECK(purr_get_Transform(&w, other.made).localPosition.x == on + 8);
    purr_world_free(&w);
}

PURR_TEST(in_unity_a_component_that_is_there_or_a_new_one)
{
    PURR_REQUIRE(begin());
    for (int tick = 1; tick <= 4; tick++) {
        // Each way to write it raises the one it has, and the first tick's is new
        for (int way = 1; way <= 9; way++) {
            const purr_entity e = keeper(way);
            PURR_REQUIRE(purr_has_Shield(&w, e));
            if (purr_get_Shield(&w, e).power != 1 + tick) printf("    way %d has %d after %d ticks\n", way, purr_get_Shield(&w, e).power, tick);
            PURR_CHECK(purr_get_Shield(&w, e).power == 1 + tick);
        }
        PURR_REQUIRE(purr_has_Shield(&w, keeper(10)));
        PURR_CHECK(purr_get_Shield(&w, keeper(10)).power == tick);
        ticks(1);
    }
    purr_world_free(&w);
}

PURR_TEST(in_unity_a_component_destroyed_and_added_again_is_the_last_line_s)
{
    PURR_REQUIRE(begin());
    Turner turner = purr_get_Turner(&w, THE(Turner));
    PURR_CHECK(turner.gone == 1 && turner.again == 5 && turner.last == 6);
    PURR_REQUIRE(purr_has_Shield(&w, THE(Turner)));
    PURR_CHECK(purr_get_Shield(&w, THE(Turner)).power == 6);
    ticks(2);
    PURR_CHECK(purr_get_Turner(&w, THE(Turner)).changed == 9 && purr_get_Shield(&w, THE(Turner)).power == 9);
    ticks(2);
    PURR_CHECK(purr_get_Turner(&w, THE(Turner)).replaced == 20 && purr_get_Shield(&w, THE(Turner)).power == 20);
    purr_world_free(&w);
}

PURR_TEST(in_unity_a_struct_is_read_and_changed_right_after_its_add)
{
    PURR_REQUIRE(begin());
    const Tank tank = purr_get_Tank(&w, THE(Tank));
    PURR_CHECK(tank.filled == 7 && tank.has && tank.tried == 5 && tank.spare == 0 && tank.refilled == 15);
    PURR_REQUIRE(purr_has_Fuel(&w, THE(Tank)) && purr_has_Spare(&w, THE(Tank)));
    PURR_CHECK(purr_get_Fuel(&w, THE(Tank)).left == 15);
    purr_world_free(&w);
}

PURR_TEST(in_unity_a_body_is_set_right_after_its_add)
{
    PURR_REQUIRE(begin());
    const Thrower thrower = purr_get_Thrower(&w, THE(Thrower));
    PURR_CHECK(thrower.mass == 3 && thrower.speed == 5);
    PURR_REQUIRE(purr_has_Box3D_Body(&w, THE(Thrower)));
    PURR_CHECK(purr_get_Box3D_Body(&w, THE(Thrower)).mass == 3);
    const float from = purr_get_Transform(&w, THE(Thrower)).localPosition.y;
    ticks(10); // 5 a second for ten ticks, and nothing pulls it down
    PURR_CHECK(fabsf(purr_get_Transform(&w, THE(Thrower)).localPosition.y - from - 1) < 0.11f);
    purr_world_free(&w);
}

static purr_entity hinged(const bool later)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Hinged(&w, e) && purr_get_Hinged(&w, e).later == later) return e;
    }
    return (purr_entity){0};
}

static bool near4(const purr_quaternion one, const purr_quaternion other)
{
    const purr_float4 a = one.value, b = other.value;
    return fabsf(a.x - b.x) < 1e-4f && fabsf(a.y - b.y) < 1e-4f && fabsf(a.z - b.z) < 1e-4f && fabsf(a.w - b.w) < 1e-4f;
}

PURR_TEST(in_unity_a_joint_is_found_and_set_on_any_line_after_its_add)
{
    PURR_REQUIRE(begin());
    const Hinged at_once = purr_get_Hinged(&w, hinged(false)), later = purr_get_Hinged(&w, hinged(true));
    PURR_CHECK(later.found == 11 && fabsf(later.limit - 60) < 1e-3f && fabsf(later.speed - 90) < 1e-3f);
    PURR_REQUIRE(purr_has_Box3D_Joint(&w, at_once.hinge) && purr_has_Box3D_Joint(&w, later.hinge));
    // The same joint, whichever lines set it
    const Box3D_Joint a = purr_get_Box3D_Joint(&w, at_once.hinge), b = purr_get_Box3D_Joint(&w, later.hinge);
    PURR_CHECK(IS(b.anchorB, a.anchorB.x, a.anchorB.y, a.anchorB.z) && near4(a.rotationB, b.rotationB) && near4(a.rotationA, b.rotationA));
    const Box3D_RevoluteJoint x = purr_get_Box3D_RevoluteJoint(&w, at_once.hinge), y = purr_get_Box3D_RevoluteJoint(&w, later.hinge);
    PURR_CHECK(y.enableLimit && x.lowerAngle == y.lowerAngle && x.upperAngle == y.upperAngle);
    PURR_CHECK(y.enableMotor && x.motorSpeed == y.motorSpeed && x.maxMotorTorque == y.maxMotorTorque);
    PURR_CHECK(purr_get_Box3D_Measured(&w, later.hinge).breakForce == 5000);
    // ...and it holds and turns its box the same
    for (int i = 0; i < 60; i++) purr_world_tick(&w);
    const Box3D_Body one = purr_get_Box3D_Body(&w, hinged(false)), other = purr_get_Box3D_Body(&w, hinged(true));
    PURR_CHECK(near4(one.rotation, other.rotation) && fabsf(one.rotation.value.y) > 0.2f);
    PURR_CHECK(IS(other.position, one.position.x, one.position.y, one.position.z + 20));
    purr_world_free(&w);
}

PURR_TEST(in_unity_a_coroutine_uses_what_it_added_before_and_after_it_waits)
{
    PURR_REQUIRE(begin());
    PURR_CHECK(purr_get_Waiter(&w, THE(Waiter)).now == 3 && purr_get_Waiter(&w, THE(Waiter)).after == 0);
    ticks(2);
    PURR_CHECK(purr_get_Waiter(&w, THE(Waiter)).after == 4);
    purr_world_free(&w);
}
