// A body and a collider must skip a disabled box (shape_disabled.purr). The expected answers are from Unity 6000.3.31f1

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "shape_disabled.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);

static purr_world w;

static void start(void)
{
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(&w, 1.0f / 60.0f);
}

static void tick_to(const int tick)
{
    while (w.Seen.tick < tick) purr_world_tick(&w);
}

static bool at(const purr_float2 p, const float x, const float y)
{
    return fabsf(p.x - x) < 0.001f && fabsf(p.y - y) < 0.001f;
}

static void all_enabled(const Seen *s)
{
    PURR_CHECK(s->nearIn && s->farIn && s->farOwnIn);
    PURR_CHECK(at(s->nearest, 105, 0.51f) && at(s->farNearest, 105, 0.51f));
    PURR_CHECK(s->gap.valid && fabsf(s->gap.distance - 2.98f) < 0.001f);
    PURR_CHECK(s->farGap.valid && fabsf(s->farGap.distance - 2.98f) < 0.001f);
    PURR_CHECK(s->casts > 0 && s->farCasts > 0);
    PURR_CHECK(s->overlaps == 1 && s->farOverlaps == 1);
}

PURR_TEST(box2d_a_body_answers_without_its_disabled_box)
{
    start();
    const Seen *s = &w.Seen;
    tick_to(199);
    all_enabled(s);
    tick_to(201);
    PURR_CHECK(s->nearIn); // Its other box is there still
    PURR_CHECK(!s->farIn);
    PURR_CHECK(!s->farOwnIn);
    PURR_CHECK(at(s->nearest, 100.51f, 0.5f) || at(s->nearest, 100.509f, 0.503f)); // The near box's corner, with the skin
    PURR_CHECK(at(s->farNearest, 105, 2)); // The point itself, as of an entity with no shape
    PURR_CHECK(s->gap.valid && fabsf(s->gap.distance - 7.98f) < 0.001f);
    PURR_CHECK(!s->farGap.valid);
    PURR_CHECK(s->casts == 0 && s->farCasts == 0);
    PURR_CHECK(s->overlaps == 0 && s->farOverlaps == 0);
    tick_to(301);
    all_enabled(s);
    purr_world_free(&w);
}
