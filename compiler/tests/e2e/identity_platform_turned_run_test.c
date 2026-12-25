// Unity's PlatformEffector2D turned from code, in a game written in C# (compiler/csharp/tests/identity-platform-turned,
// whose lowered Purr this is), run with the Box2D package: `effector.rotationalOffset = 180;` turns the Ledge's OneWay a
// half turn, and the crate that comes down on it falls through, as Unity's does; `platform.rotationalOffset = 0;` turns
// it back, and the crate that falls on it after rests there. `offset` is what `rotationalOffset` reads. Every number
// below is worked out from Rules.cs: 50 ticks a second, a pull of 10 meters a second each second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool find_ledge(Ledge *out, Box2D_OneWay *one_way, UnityPlatformEffector2D *effector)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Ledge(&world, e) || !purr_has_Box2D_OneWay(&world, e) || !purr_has_UnityPlatformEffector2D(&world, e))
            continue;
        *out = purr_get_Ledge(&world, e);
        *one_way = purr_get_Box2D_OneWay(&world, e);
        *effector = purr_get_UnityPlatformEffector2D(&world, e);
        return true;
    }
    return false;
}

// The height of the crate on the left (x < 0), or the one on the right
static bool crate_height(const bool left, float *y)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Crate(&world, e) || !purr_has_Box2D_Body(&world, e)) continue;
        const Box2D_Body body = purr_get_Box2D_Body(&world, e);
        if ((body.position.x < 0) != left) continue;
        *y = body.position.y;
        return true;
    }
    return false;
}

static void tick_to(int *tick, const int to)
{
    while (*tick < to) {
        purr_world_tick(&world);
        (*tick)++;
    }
}

// One-way from below until the thirtieth tick, the offset read 0. Turned a half turn there: the OneWay's angle is pi at
// once, the offset read 180. The left crate reaches the Ledge's top on the 46th tick and falls through it (under its
// bottom, y -0.25, by the 60th) to the floor. Turned back on the eightieth, the offset 0; the right crate reaches the
// Ledge on the 121st and rests on it, its middle at 0.75, by the 200th, the left one on the floor, its middle at -4.5.
PURR_TEST(identity_platform_turned_run_a_ledge_dropped_through_and_held_again)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Ledge ledge = {0};
    Box2D_OneWay one_way = {0};
    UnityPlatformEffector2D effector = {0};
    int tick = 0;
    float y = 0;
    tick_to(&tick, 29);
    PURR_REQUIRE(find_ledge(&ledge, &one_way, &effector) && crate_height(true, &y));
    PURR_CHECK(ledge.ticks == 29 && ledge.offset == 0 && one_way.angle == 0 && effector.rotationalOffset == 0);
    PURR_CHECK(y > 1);
    // Tick 30 turns it a half turn through the field
    tick_to(&tick, 30);
    PURR_REQUIRE(find_ledge(&ledge, &one_way, &effector));
    if (ledge.offset != 180 || one_way.angle != 3.14159274f)
        printf("    at tick 30 the offset reads %.9g and the angle is %.9g\n", ledge.offset, one_way.angle);
    PURR_CHECK(ledge.offset == 180 && effector.rotationalOffset == 180 && one_way.angle == 3.14159274f);
    // ...and the left crate falls through it: under the Ledge by tick 60
    tick_to(&tick, 60);
    PURR_REQUIRE(crate_height(true, &y));
    if (!(y < -0.75f)) printf("    the left crate at tick %d is at %.7g, not under the Ledge\n", tick, y);
    PURR_CHECK(y < -0.75f);
    // Tick 80 turns it back through a local of GetComponent, in a method of its own
    tick_to(&tick, 80);
    PURR_REQUIRE(find_ledge(&ledge, &one_way, &effector));
    PURR_CHECK(ledge.offset == 0 && effector.rotationalOffset == 0 && one_way.angle == 0);
    // The left crate on the floor; the right one, which fell on the Ledge after, held there
    tick_to(&tick, 200);
    PURR_REQUIRE(crate_height(true, &y));
    if (!(fabsf(y + 4.5f) < 0.02f)) printf("    the left crate at tick %d is at %.7g, not on the floor\n", tick, y);
    PURR_CHECK(fabsf(y + 4.5f) < 0.02f);
    PURR_REQUIRE(crate_height(false, &y));
    if (!(fabsf(y - 0.75f) < 0.02f)) printf("    the right crate at tick %d is at %.7g, not on the Ledge\n", tick, y);
    PURR_CHECK(fabsf(y - 0.75f) < 0.02f);
    PURR_REQUIRE(find_ledge(&ledge, &one_way, &effector));
    PURR_CHECK(ledge.ticks == 200 && ledge.offset == 0);
    const uint64_t hash = purr_world_hash(&world);
    if (hash != 0xBF533F2E34CD1930ull) printf("    the world's hash at tick %d is 0x%016llXull\n", tick, (unsigned long long)hash);
    PURR_CHECK(hash == 0xBF533F2E34CD1930ull);
    purr_world_free(&world);
}
