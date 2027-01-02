// The package's PurrRigidbody2D.AddForceAtPosition, GetPointVelocity, GetRelativePointVelocity, centerOfMass and
// worldCenterOfMass from simulated code, in a game written in C# (compiler/csharp/tests/identity-points2d, whose lowered
// Purr this is), run with the Box2D package: a push at a point sends a body as one at its center would and turns it by
// the push's turn about its center of mass over its inertia, as Unity's 2D does (measured);
// a point's speed is the body's and its spin's about that center; the center is the shapes' areas'. Every number below
// is worked out by hand from the C#'s comments: 50 ticks a second, boxes of a kilogram whose inertia is a sixth.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// Whether `v` is (x, y) to within `e`, saying what it is where it isn't
static bool near2(const char *what, const purr_float2 v, const float x, const float y, const float e)
{
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e) return true;
    printf("    %s is (%.9g, %.9g), not (%.9g, %.9g)\n", what, (double)v.x, (double)v.y, (double)x, (double)y);
    return false;
}

static bool near1(const char *what, const float v, const float x, const float e)
{
    if (fabsf(v - x) <= e) return true;
    printf("    %s is %.9g, not %.9g\n", what, (double)v, (double)x);
    return false;
}

// The entity whose Body was put at (x, y) and hasn't gone far from it along x, of the component `type`
#define FIND(type)                                                                     \
    static purr_entity find_##type(const float x)                                      \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (!purr_has_##type(&world, e)) continue;                                 \
            if (fabsf(purr_get_Box2D_Body(&world, e).position.x - x) < 0.5f) return e; \
        }                                                                              \
        return (purr_entity){0};                                                       \
    }
FIND(Pusher)
FIND(Gauge)
FIND(Kicker)
FIND(Kicked)

static Box2D_Body body(const purr_entity e)
{
    return purr_get_Box2D_Body(&world, e);
}

// Ticks until the first Pusher has run `ticks` times
static void tick_to(const int ticks)
{
    while (purr_get_Pusher(&world, find_Pusher(-10)).ticks < ticks) purr_world_tick(&world);
}

// The pushes of the Pushers' third tick: each body goes and turns as worked out, from that tick's step on, and what
// it was given is spent
PURR_TEST(identity_points2d_run_pushed_at_a_point)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Pusher(&world, find_Pusher(-10)) && purr_has_Pusher(&world, find_Pusher(-5)) && purr_has_Pusher(&world, find_Pusher(0)));
    tick_to(2);
    PURR_CHECK(body(find_Pusher(-10)).spin == 0 && body(find_Pusher(0)).velocity.y == 0); // Nothing pushed yet
    tick_to(3);
    const Box2D_Body side = body(find_Pusher(-10)), force = body(find_Pusher(-5)), short_of = body(find_Pusher(0));
    PURR_CHECK(near2("the one pushed at its side's velocity", side.velocity, 0, 10, 1e-4f));
    PURR_CHECK(near1("...its spin", side.spin, 30, 1e-3f));
    PURR_CHECK(near2("the one pushed by a force's velocity", force.velocity, 0, 0.2f, 1e-6f));
    PURR_CHECK(near1("...its spin", force.spin, 0.6f, 1e-5f));
    PURR_CHECK(near2("the one pushed at its place, short of its center's velocity", short_of.velocity, 0, 5, 1e-4f));
    PURR_CHECK(near1("...its spin", short_of.spin, -30, 1e-3f));
    PURR_CHECK(side.impulse.x == 0 && side.impulse.y == 0 && side.turn == 0); // Spent
    PURR_CHECK(short_of.impulse.y == 0 && short_of.turn == 0);
    // ...and on as it went: no gravity, no damping
    purr_world_tick(&world);
    PURR_CHECK(near1("the one pushed at its side's spin a tick on", body(find_Pusher(-10)).spin, 30, 1e-3f));
    PURR_CHECK(near2("...its velocity", body(find_Pusher(-10)).velocity, 0, 10, 1e-4f));
    purr_world_free(&world);
}

// The Gauges' third tick, read of the world the second's step left: the turning one's place goes at its center's speed
// less its turn's of the meter between them, which it reads by both names; its center is a meter along its own x. The
// one of a box and a circle has its center where the two shapes' areas put it, as Unity's 2D has it
PURR_TEST(identity_points2d_run_points_and_centers)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Gauge(&world, find_Gauge(10)) && purr_has_Gauge(&world, find_Gauge(20)) && purr_has_Pusher(&world, find_Pusher(-10)));
    tick_to(2);
    const Box2D_Body was = body(find_Gauge(10));
    const float a = was.angle;
    PURR_CHECK(a > 0.05f && a < 0.08f); // Turned 2 ticks at pi/2 a second
    // Its center's: the speed it was made with, as Unity's 2D has it (measured), though its box is a meter off its place
    PURR_CHECK(near2("the turning one's velocity", was.velocity, 1, 0, 1e-5f));
    PURR_CHECK(near1("...its spin", was.spin, 1.5707964f, 1e-6f));
    tick_to(3);
    const Gauge turning = purr_get_Gauge(&world, find_Gauge(10)), pair = purr_get_Gauge(&world, find_Gauge(20));
    PURR_REQUIRE(turning.ticks == 3 && pair.ticks == 3);
    const float w = was.spin;
    PURR_CHECK(near2("GetPointVelocity of its place", turning.point, was.velocity.x + w * sinf(a), was.velocity.y - w * cosf(a), 1e-5f));
    PURR_CHECK(turning.relative.x == turning.point.x && turning.relative.y == turning.point.y); // The same point
    PURR_CHECK(near2("its centerOfMass", turning.center, 1, 0, 1e-6f));
    PURR_CHECK(near2("its worldCenterOfMass", turning.worldCenter, was.position.x + cosf(a), was.position.y + sinf(a), 1e-5f));
    // pi/4 of circle 2 m up and 1 of box: 2 * (pi/4) / (1 + pi/4)
    const float up = 2.0f * 0.78539816f / 1.78539816f;
    PURR_CHECK(near2("the box and circle's centerOfMass", pair.center, 0, up, 1e-5f));
    PURR_CHECK(near2("...its worldCenterOfMass", pair.worldCenter, 20, 5 + up, 1e-5f));
    PURR_CHECK(pair.point.x == 0 && pair.point.y == 0 && pair.relative.x == 0 && pair.relative.y == 0); // Still
    purr_world_free(&world);
}

// The Kicker's kick of the box an overlap met, another object's body: at its side, so it goes up and turns, from the
// step of the tick it kicked
PURR_TEST(identity_points2d_run_another_kicked_at_a_point)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Kicker(&world, find_Kicker(30)) && purr_has_Kicked(&world, find_Kicked(32)));
    int t = 1;
    for (; t <= 8 && !purr_get_Kicker(&world, find_Kicker(30)).kicked; t++) {
        PURR_CHECK(body(find_Kicked(32)).velocity.y == 0);
        purr_world_tick(&world);
    }
    PURR_REQUIRE(purr_get_Kicker(&world, find_Kicker(30)).kicked);
    printf("    kicked after %d ticks\n", t);
    const Box2D_Body kicked = body(find_Kicked(32));
    PURR_CHECK(near2("the kicked box's velocity", kicked.velocity, 0, 10, 1e-4f));
    PURR_CHECK(near1("...its spin", kicked.spin, 30, 1e-3f));
    PURR_CHECK(near2("the Kicker's own velocity", body(find_Kicker(30)).velocity, 0, 0, 0)); // Not its own
    purr_world_free(&world);
}
