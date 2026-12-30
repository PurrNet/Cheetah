// The package's PurrRigidbody.MovePosition, MoveRotation and Move from simulated code, in a game written in C#
// (compiler/csharp/tests/identity-moves, whose lowered Purr this is), run with the Box3D package: a kinematic body sent
// along is where it was sent after each step, to the bit, and says how fast it went there, and what rides it went with
// it; a dynamic one is put there as the step starts; a MovePosition and a MoveRotation in one tick are one target, and
// Move both. Every number below is worked out by hand from the C#'s comments: 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The entity that has the component `type`, and none where none has
#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Platform)
FIND(Crate)
FIND(Hopper)
FIND(Turner)

static Box3D_Body body(const purr_entity e)
{
    return purr_get_Box3D_Body(&world, e);
}

// Ticked until the Platform's code has counted `to` ticks, as each class's own count is the one its comments say
static void tick_to(const int to)
{
    while (purr_get_Platform(&world, find_Platform()).ticks < to) purr_world_tick(&world);
}

// Going at `velocity` and turning at `spin`, by its component, and its target spent. A place's last bit is worth more in
// a speed, 50 ticks a second
static bool goes(const char *what, const purr_entity e, const purr_float3 velocity, const purr_float3 spin)
{
    const Box3D_Body b = body(e);
    const bool right = fabsf(b.velocity.x - velocity.x) <= 1e-4f && fabsf(b.velocity.y - velocity.y) <= 1e-4f &&
                       fabsf(b.velocity.z - velocity.z) <= 1e-4f && fabsf(b.angularVelocity.x - spin.x) <= 1e-4f &&
                       fabsf(b.angularVelocity.y - spin.y) <= 1e-4f && fabsf(b.angularVelocity.z - spin.z) <= 1e-4f;
    const bool spent = !purr_get_Box3D_Target(&world, e).moves && !purr_get_Box3D_Target(&world, e).turns;
    if (!right || !spent)
        printf("    the %s's velocity is (%g, %g, %g), its spin (%g, %g, %g), its target %s\n", what, (double)b.velocity.x,
               (double)b.velocity.y, (double)b.velocity.z, (double)b.angularVelocity.x, (double)b.angularVelocity.y,
               (double)b.angularVelocity.z, spent ? "spent" : "still set");
    return right && spent;
}

// Still, to the bit, and its target spent
static bool still(const char *what, const purr_entity e)
{
    const Box3D_Body b = body(e);
    return goes(what, e, (purr_float3){0}, (purr_float3){0}) && b.velocity.x == 0 && b.velocity.y == 0 && b.velocity.z == 0 &&
           b.angularVelocity.x == 0 && b.angularVelocity.y == 0 && b.angularVelocity.z == 0;
}

static bool near1(const float v, const float want)
{
    return fabsf(v - want) <= 1e-6f;
}

// The Platform sent 5 cm along x a tick from its tenth to its sixty-ninth: after each of those ticks it's 5 cm on from
// where the last left it, to the bit, at 2.5 m/s, as its code reads it the tick after; the crate went with it, on it.
// Then it stays, still
PURR_TEST(identity_moves_run_a_platform_carries_what_rides_it)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Platform(&world, find_Platform()) && purr_has_Crate(&world, find_Crate()));
    tick_to(9);
    PURR_CHECK(body(find_Platform()).position.x == -8.0f);
    for (int tick = 10; tick < 70; tick++) {
        const float was = body(find_Platform()).position.x;
        const float x = was + 0.05f;
        tick_to(tick);
        const Box3D_Body b = body(find_Platform());
        if (b.position.x != x) printf("    tick %d: the platform is at %.9g, not %.9g\n", tick, (double)b.position.x, (double)x);
        PURR_REQUIRE(b.position.x == x && b.position.y == 1.0f && b.position.z == 0.0f);
        PURR_REQUIRE(goes("platform", find_Platform(), (purr_float3){.x = 2.5f}, (purr_float3){0}));
        // What its code read this tick, before it sent it: where the last tick left it, and how fast that one took it
        const Platform p = purr_get_Platform(&world, find_Platform());
        PURR_REQUIRE(p.place.x == was);
        PURR_REQUIRE(fabsf(p.speed.x - (tick > 10 ? 2.5f : 0.0f)) <= 1e-4f && p.speed.y == 0 && p.speed.z == 0);
    }
    const float at = body(find_Platform()).position.x;
    const Box3D_Body crate = body(find_Crate());
    printf("    the platform stopped at %.4f, the crate on it at (%.4f, %.4f)\n", (double)at, (double)crate.position.x,
           (double)crate.position.y);
    PURR_CHECK(at > -5.01f && at < -4.99f);
    PURR_CHECK(crate.position.x > at - 0.5f); // Taken along: put there a tick at a time, it would have stayed at -8
    PURR_CHECK(crate.position.y > 1.2f);      // ...on it
    tick_to(90);
    PURR_CHECK(body(find_Platform()).position.x == at && still("platform", find_Platform()));
    purr_world_free(&world);
}

// The Hopper sent 4 m up at x -15 on its twentieth tick: there as the step starts, and fallen from there in it. The
// Turner sent a meter along z and turned a quarter about y on its thirtieth, by two calls: both, in a fiftieth of a
// second; and on its fortieth back, by Move
PURR_TEST(identity_moves_run_put_and_turned)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    while (purr_get_Hopper(&world, find_Hopper()).ticks < 20) purr_world_tick(&world);
    const Box3D_Body hopper = body(find_Hopper());
    printf("    the hopper is at (%.6f, %.6f, %.6f) after the tick that sent it\n", (double)hopper.position.x,
           (double)hopper.position.y, (double)hopper.position.z);
    PURR_CHECK(hopper.position.x == -15.0f && hopper.position.z == -3.0f);
    PURR_CHECK(hopper.position.y < 4.0f && hopper.position.y > 3.99f);
    PURR_CHECK(!purr_get_Box3D_Target(&world, find_Hopper()).moves);

    while (purr_get_Turner(&world, find_Turner()).ticks < 30) purr_world_tick(&world);
    Box3D_Body turner = body(find_Turner());
    printf("    the turner is at (%g, %g, %g), turned (%.7f, %.7f, %.7f, %.7f)\n", (double)turner.position.x,
           (double)turner.position.y, (double)turner.position.z, (double)turner.rotation.value.x, (double)turner.rotation.value.y,
           (double)turner.rotation.value.z, (double)turner.rotation.value.w);
    PURR_CHECK(turner.position.x == 5.0f && turner.position.y == 2.0f && turner.position.z == 6.0f);
    PURR_CHECK(near1(turner.rotation.value.x, 0) && near1(turner.rotation.value.y, 0.70710678f));
    PURR_CHECK(near1(turner.rotation.value.z, 0) && near1(turner.rotation.value.w, 0.70710678f));
    PURR_CHECK(goes("turner", find_Turner(), (purr_float3){.z = 50}, (purr_float3){.y = 78.539816f}));
    purr_world_tick(&world);
    PURR_CHECK(still("turner", find_Turner()));
    while (purr_get_Turner(&world, find_Turner()).ticks < 40) purr_world_tick(&world);
    turner = body(find_Turner());
    PURR_CHECK(turner.position.x == 5.0f && turner.position.y == 2.0f && turner.position.z == 5.0f);
    PURR_CHECK(turner.rotation.value.x == 0 && turner.rotation.value.y == 0 && turner.rotation.value.z == 0 &&
               turner.rotation.value.w == 1);
    PURR_CHECK(goes("turner", find_Turner(), (purr_float3){.z = -50}, (purr_float3){.y = -78.539816f}));
    purr_world_tick(&world);
    PURR_CHECK(still("turner", find_Turner()));
    purr_world_free(&world);
}
