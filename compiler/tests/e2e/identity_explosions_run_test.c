// The package's PurrRigidbody.AddExplosionForce, AddForceAtPosition, GetPointVelocity, GetRelativePointVelocity,
// ClosestPointOnBounds, centerOfMass and worldCenterOfMass, in a game written in C# (compiler/csharp/tests/
// identity-explosions, whose lowered Purr this is), run with the Box3D package: what a blast gives each body an overlap
// found is what Unity 6000.0.85f2 gives it, a push at a point turns the body about its
// center of mass, a point of a turning body goes as fast as it turns, and the weight of two shapes is centered between
// them by their volumes. 50 ticks a second, no gravity, no damping, and nothing touches.
//
// Every class counts its ticks from the first, the same tick, and what one reads is what the step of the tick before
// left: what a tick's code pushes is in the Body as that tick ends, and in the next tick's reads.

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
FIND(Barrel)
FIND(Charge)
FIND(Spinner)
FIND(Weigher)

// The crate numbered `number`
static purr_entity find_crate(const int number)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Crate(&world, e) && purr_get_Crate(&world, e).number == number) return e;
    }
    return (purr_entity){0};
}

static Box3D_Body body(const purr_entity e)
{
    return purr_get_Box3D_Body(&world, e);
}

// Ticked until every class has counted `to` ticks (the Barrel's count is each one's)
static void tick_to(const int to)
{
    while (purr_get_Barrel(&world, find_Barrel()).ticks < to) purr_world_tick(&world);
}

// Whether `v` is (x, y, z) to within what a step's float arithmetic leaves, saying what it is where it isn't
static bool near3(const char *what, const int tick, const purr_float3 v, const float x, const float y, const float z)
{
    const float e = 1e-4f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e && fabsf(v.z - z) <= e) return true;
    printf("    %s at tick %d is (%.7g, %.7g, %.7g), not (%.7g, %.7g, %.7g)\n", what, tick, (double)v.x, (double)v.y, (double)v.z,
           (double)x, (double)y, (double)z);
    return false;
}

static bool still(const char *what, const int tick, const purr_entity e)
{
    const Box3D_Body b = body(e);
    return near3(what, tick, b.velocity, 0, 0, 0) && near3(what, tick, b.angularVelocity, 0, 0, 0);
}

static purr_float3 f3(const float x, const float y, const float z)
{
    return (purr_float3){.x = x, .y = y, .z = z};
}
static purr_float3 add(const purr_float3 a, const purr_float3 b)
{
    return f3(a.x + b.x, a.y + b.y, a.z + b.z);
}
static purr_float3 cross(const purr_float3 a, const purr_float3 b)
{
    return f3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static float clampf(const float v, const float low, const float high)
{
    return v < low ? low : v > high ? high : v;
}

// `v` turned by `q`
static purr_float3 rotate(const purr_quaternion q, const purr_float3 v)
{
    const purr_float3 u = f3(q.value.x, q.value.y, q.value.z);
    const purr_float3 t = cross(u, v);
    const purr_float3 t2 = f3(2 * t.x, 2 * t.y, 2 * t.z);
    return add(add(v, f3(q.value.w * t2.x, q.value.w * t2.y, q.value.w * t2.z)), cross(u, t2));
}

// What Unity 6 gives a cube a meter across, unturned, of `mass` and centered at `at`, of a blast of `force` at
// `blast` reaching `radius` and seen `upwards` lower, in ForceMode.Impulse: the speed and the spin it has after it, worked
// out here by the formula found from what Unity was measured to do, for a blast
// outside the cube. Whether it reaches is returned.
static bool unity_blast(const purr_float3 at, const float mass, const float force, const purr_float3 blast, const float radius,
                        const float upwards, purr_float3 *speed, purr_float3 *spin)
{
    const purr_float3 closest = f3(clampf(blast.x, at.x - 0.5f, at.x + 0.5f), clampf(blast.y, at.y - 0.5f, at.y + 0.5f),
                                   clampf(blast.z, at.z - 0.5f, at.z + 0.5f));
    const purr_float3 off = f3(closest.x - blast.x, closest.y - blast.y, closest.z - blast.z);
    const float distance = sqrtf(off.x * off.x + off.y * off.y + off.z * off.z);
    if (radius > 0 && distance > radius) return false;
    const float falloff = radius > 0 ? 1 - distance / radius : 1;
    const purr_float3 seen = f3(blast.x, blast.y - upwards, blast.z);
    const purr_float3 point = f3(clampf(seen.x, at.x - 0.5f, at.x + 0.5f), clampf(seen.y, at.y - 0.5f, at.y + 0.5f),
                                 clampf(seen.z, at.z - 0.5f, at.z + 0.5f));
    purr_float3 along = f3(point.x - seen.x, point.y - seen.y, point.z - seen.z);
    const float length = sqrtf(along.x * along.x + along.y * along.y + along.z * along.z);
    along = f3(along.x / length, along.y / length, along.z / length);
    const purr_float3 push = f3(along.x * force * falloff, along.y * force * falloff, along.z * force * falloff);
    *speed = f3(push.x / mass, push.y / mass, push.z / mass);
    // A cube's inertia about its center is a sixth of its mass about each axis
    const purr_float3 turn = cross(f3(point.x - at.x, point.y - at.y, point.z - at.z), push);
    *spin = f3(turn.x * 6 / mass, turn.y * 6 / mass, turn.z * 6 / mass);
    return true;
}

// The Barrel blows up on its tenth tick, at the origin, 10 at once, reaching 10 m: the crate at (-3, -1.5, 0) is pushed
// as Unity pushed one with the blast where it was measured (case B: (3, 1.5, 0) from a cube at the origin), turning, and
// the one of 2 kilograms at (0, 0, -4) straight away, with half the speed; the Charge's crate, 103 m off, not at all. The
// Barrel itself, scenery, is found but not pushed
PURR_TEST(identity_explosions_run_a_blast_pushes_what_it_reaches)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Barrel(&world, find_Barrel()) && purr_has_Crate(&world, find_crate(1)));
    tick_to(9);
    PURR_CHECK(still("crate 1", 9, find_crate(1)) && still("crate 2", 9, find_crate(2)));
    PURR_CHECK(purr_get_Barrel(&world, find_Barrel()).pushed == 0);
    tick_to(10);
    PURR_CHECK(purr_get_Barrel(&world, find_Barrel()).pushed == 2);
    Box3D_Body crate = body(find_crate(1));
    PURR_CHECK(near3("crate 1's speed", 10, crate.velocity, -6.784767f, -2.713907f, 0));
    PURR_CHECK(near3("crate 1's spin", 10, crate.angularVelocity, 0, 0, 12.21258f));
    purr_float3 speed, spin;
    PURR_REQUIRE(unity_blast(f3(0, 0, -4), 2, 10, f3(0, 0, 0), 10, 0, &speed, &spin));
    crate = body(find_crate(2));
    PURR_CHECK(near3("crate 2's speed", 10, crate.velocity, speed.x, speed.y, speed.z));
    PURR_CHECK(near3("crate 2's speed", 10, crate.velocity, 0, 0, -3.25f));
    PURR_CHECK(near3("crate 2's spin", 10, crate.angularVelocity, 0, 0, 0));
    PURR_CHECK(still("crate 3", 10, find_crate(3)));
    purr_world_free(&world);
}

// The Charge blows up on its twentieth tick as the corpus's barrel does: 700 over the tick at (100, 0, 0), reaching 6 m,
// seen 1.5 m lower, ForceMode.Force. Its crate, at (103, 0, 0), takes a tick's worth, 14 at once, up and away, turning
PURR_TEST(identity_explosions_run_the_corpus_blast)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(19);
    PURR_CHECK(purr_get_Charge(&world, find_Charge()).ticks == 19);
    PURR_CHECK(still("crate 3", 19, find_crate(3)));
    tick_to(20);
    purr_float3 speed, spin;
    PURR_REQUIRE(unity_blast(f3(103, 0, 0), 1, 700.0f / 50.0f, f3(100, 0, 0), 6, 1.5f, &speed, &spin));
    printf("    crate 3: Unity's formula gives the speed (%.6f, %.6f, %.6f) and the spin (%.6f, %.6f, %.6f)\n", (double)speed.x,
           (double)speed.y, (double)speed.z, (double)spin.x, (double)spin.y, (double)spin.z);
    const Box3D_Body crate = body(find_crate(3));
    PURR_CHECK(near3("crate 3's speed", 20, crate.velocity, speed.x, speed.y, speed.z));
    PURR_CHECK(near3("crate 3's spin", 20, crate.angularVelocity, spin.x, spin.y, spin.z));
    purr_world_free(&world);
}

// The Spinner pushed at points of its own, each mode: what its code read each tick is the speed and the spin the pushes
// before gave it, and the two points it asked of go as fast as it turns them. A cube turns the same about any axis, so
// its spin stays as it was given
PURR_TEST(identity_explosions_run_pushed_at_points)
{
    // The speed and the spin after each push: 2 up at half a meter along x, at once (a kilogram, a sixth of one about
    // each axis); 1 along z at half a meter up, a change of speed that no mass divides; 50 along x there over the tick,
    // the same; 100 along -z at half a meter along x over the tick, 2 at once
    const purr_float3 speeds[5] = {f3(0, 0, 0), f3(0, 2, 0), f3(0, 2, 1), f3(1, 2, 1), f3(1, 2, -1)};
    const purr_float3 spins[5] = {f3(0, 0, 0), f3(0, 0, 6), f3(0.5f, 0, 6), f3(0.5f, 0, 5.5f), f3(0.5f, 6, 5.5f)};
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Spinner(&world, find_Spinner()));
    bool right = true;
    for (int tick = 2; tick <= 45 && right; tick++) {
        tick_to(tick);
        const Spinner s = purr_get_Spinner(&world, find_Spinner());
        const int pushes = tick <= 10 ? 0 : tick <= 20 ? 1 : tick <= 30 ? 2 : tick <= 40 ? 3 : 4;
        right = near3("the speed it read", tick, s.speed, speeds[pushes].x, speeds[pushes].y, speeds[pushes].z) &&
                near3("the spin it read", tick, s.spin, spins[pushes].x, spins[pushes].y, spins[pushes].z);
        // GetPointVelocity of the point half a meter along x from it; GetRelativePointVelocity of the one half a meter up
        // in its own frame, which it turned with it
        const purr_float3 side = add(s.speed, cross(s.spin, f3(0.5f, 0, 0)));
        const purr_float3 top = add(s.speed, cross(s.spin, rotate(s.turn, f3(0, 0.5f, 0))));
        right = right && near3("its side's speed", tick, s.side, side.x, side.y, side.z) &&
                near3("its top's speed", tick, s.top, top.x, top.y, top.z);
    }
    PURR_CHECK(right);
    // ...and it turned: the top is no longer straight up
    const Spinner s = purr_get_Spinner(&world, find_Spinner());
    PURR_CHECK(fabsf(s.turn.value.w) < 0.999f);
    purr_world_free(&world);
}

// The Weigher's weight, a box a meter across with a ball a meter across 2 m above it, of one density: centered between
// them by their volumes, 2 m times the ball's share up, in its own frame and in the world; and the nearest point of the
// box around the two to one 3 m along x and 0.2 up from it, on the box's side
PURR_TEST(identity_explosions_run_weight_and_bounds)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(3);
    const float ball = 4.0f / 3.0f * 3.14159265f * 0.125f;
    const float up = 2 * ball / (1 + ball);
    const Weigher w = purr_get_Weigher(&world, find_Weigher());
    PURR_CHECK(near3("its center of mass", 3, w.center, 0, up, 0));
    PURR_CHECK(near3("its center of mass in the world", 3, w.worldCenter, 0, up, -50));
    PURR_CHECK(near3("the nearest point of its bounds", 3, w.nearest, 0.5f, 0.2f, -50));
    purr_world_free(&world);
}

// ...and once its code made it kinematic and turns it, 2 degrees a tick about where it is: its weight stays where it was, and
// what turns goes about its place, as Unity 6000.0.85f2 and 6000.3.29f1 have it of one that was dynamic
PURR_TEST(identity_explosions_run_weight_of_one_that_is_held)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    const float ball = 4.0f / 3.0f * 3.14159265f * 0.125f;
    const float up = 2 * ball / (1 + ball), step = 2 * 3.14159265f / 180;
    for (int tick = 4; tick <= 12; tick++) {
        tick_to(tick);
        const Weigher w = purr_get_Weigher(&world, find_Weigher());
        const float turned = step * (float)(tick - 4), spin = tick > 4 ? step * 50 : 0;
        PURR_CHECK(near3("its center of mass", tick, w.heldCenter, 0, up, 0));
        PURR_CHECK(near3("its center of mass in the world", tick, w.heldWorldCenter, -up * sinf(turned), up * cosf(turned), -50));
        PURR_CHECK(near3("its place's speed", tick, w.place, 0, 0, 0));
        PURR_CHECK(near3("its top's speed", tick, w.top, -spin * cosf(turned), -spin * sinf(turned), 0));
    }
    purr_world_free(&world);
}
