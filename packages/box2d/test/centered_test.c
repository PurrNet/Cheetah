// Distances with no one shortest way out (centered.purr, Physics.Distance): round shapes about one point part across the
// longer one, each point on its own shape's surface, and opposite ways asked the other way around. And a body asked
// where code put it.

#include <math.h>
#include <stdbool.h>

#include "centered.h"
#include "purr_test.h"

static purr_world w;

static bool near(const float x, const float y)
{
    return fabsf(x - y) < 0.001f;
}

static bool at(const purr_float2 p, const float x, const float y)
{
    return near(p.x, x) && near(p.y, y);
}

PURR_TEST(box2d_parts_round_shapes_about_one_point)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&w);
    const Answers a = w.Answers;

    // The way from the first into the second is along x, so the first's surface is that way and the second's the other
    const float way = a.smallLarge.normal.x;
    PURR_CHECK(a.smallLarge.valid && a.smallLarge.overlapped && near(a.smallLarge.distance, -20));
    PURR_CHECK(near(fabsf(way), 1) && at(a.smallLarge.normal, way, 0));
    PURR_CHECK(at(a.smallLarge.pointA, 5 * way, 0) && at(a.smallLarge.pointB, -15 * way, 0));
    PURR_CHECK(at(a.largeSmall.normal, -way, 0));
    PURR_CHECK(at(a.largeSmall.pointA, -15 * way, 0) && at(a.largeSmall.pointB, 5 * way, 0));

    // Off the rail, not along it
    const float off = a.beadRail.normal.y;
    PURR_CHECK(a.beadRail.valid && a.beadRail.overlapped && near(a.beadRail.distance, -5));
    PURR_CHECK(near(fabsf(off), 1) && at(a.beadRail.normal, 0, off));
    PURR_CHECK(at(a.beadRail.pointA, 100, 5 * off) && at(a.beadRail.pointB, 100, 0));

    // ...nor along a turned one, off its middle
    const purr_float2 out = a.pearlSlope.normal;
    PURR_CHECK(a.pearlSlope.valid && a.pearlSlope.overlapped && near(a.pearlSlope.distance, -5));
    PURR_CHECK(near(3 * out.x + out.y, 0) && near(out.x * out.x + out.y * out.y, 1));
    purr_world_free(&w);
}

PURR_TEST(box2d_says_how_far_a_body_is_from_where_code_put_it)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 2; i++) purr_world_tick(&w);
    const Answers a = w.Answers;
    PURR_CHECK(a.moverWall.valid && !a.moverWall.overlapped && near(a.moverWall.distance, 10) && at(a.moverWall.normal, 1, 0));
    PURR_CHECK(a.placedWall.valid && a.placedWall.overlapped && near(a.placedWall.distance, -5) && at(a.placedWall.normal, 1, 0));
    PURR_CHECK(near(a.placedWall.pointA.x, 195) && near(a.placedWall.pointB.x, 190));
    PURR_CHECK(!a.nowhereWall.valid);
    purr_world_free(&w);
}
