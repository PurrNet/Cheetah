// 2D shapes sized again at the scale their entity is spawned at (scaled.purr; box2d.purr, MadeAt), and one spawned at the
// scale it was made at as it was, to the bit.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include "scaled.h"
#include "purr_test.h"

static purr_entity made(purr_world *w, const int i)
{
    return *(const purr_entity *)purr_list_at(w->Scaled.made, i, sizeof(purr_entity));
}

static bool is(const purr_float2 v, const float x, const float y) { return fabsf(v.x - x) < 1e-5f && fabsf(v.y - y) < 1e-5f; }

PURR_TEST(box2d_a_shape_is_sized_by_the_scale_its_spawned_at)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    const Box2D_Box box = purr_get_Box2D_Box(&w, made(&w, 0)), as_made = purr_get_Box2D_Box(&w, made(&w, 1));
    PURR_CHECK(is(box.size, 2, 6) && is(box.offset, 2, -3));
    PURR_CHECK(as_made.size.x == 0.1f && as_made.size.y == 0.2f && as_made.offset.x == 0.7f && as_made.offset.y == 0.9f);
    const Box2D_Circle circle = purr_get_Box2D_Circle(&w, made(&w, 2));
    PURR_CHECK(fabsf(circle.radius - 1.5f) < 1e-5f && is(circle.offset, 2, -3));
    const Box2D_Capsule capsule = purr_get_Box2D_Capsule(&w, made(&w, 3));
    // 0.5 by 1.5, so 1 by 4.5: its ends a radius in from its tips, as Unity's
    PURR_CHECK(is(capsule.a, 0, 1.75f) && is(capsule.b, 0, -1.75f) && fabsf(capsule.radius - 0.5f) < 1e-5f);
    const Box2D_Polygon polygon = purr_get_Box2D_Polygon(&w, made(&w, 4));
    const purr_float2 *points = purr_list_at(polygon.points, 0, sizeof *points);
    PURR_CHECK(is(points[1], 2, 0) && is(points[2], 0, -3) && polygon.radius == 0.1f);
    const Box2D_Segment segment = purr_get_Box2D_Segment(&w, made(&w, 5));
    PURR_CHECK(is(segment.a, -2, -3) && is(segment.b, 2, -3));
    purr_world_free(&w);
}
