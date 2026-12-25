// The single-hit queries and overlaps that meet sensors where they're asked to,
// as Unity's 2D queries meet triggers, and a point's overlap (sensors.purr): a
// sensor box a meter wide at x = 4 and a solid one at x = 8, asked along the
// line y = 0 from x = 0 to 12.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "sensing.h"
#include "purr/math.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);

static purr_world w;

static purr_entity marked(const int index)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (purr_has_Mark(&w, e) && purr_get_Mark(&w, e).index == index) return e;
    }
    return (purr_entity){0};
}

// Within Box2D's linear slop along the 12 meters asked: a cast stops that near
// a face, as Box2D's casts do (B2_LINEAR_SLOP, 5 mm), and a ray meets it
static bool near(const float value, const float to)
{
    return fabsf(value - to) * 12.0f < 0.0051f;
}

// A hit on the marked entity's face toward the ray's start, `fraction` of the way
static bool met(const Told told, const int index, const float fraction)
{
    const Box2D_RayHit hit = told.hit;
    if (!told.any || !purr_entity_equal(hit.entity, marked(index))) return false;
    if (!near(hit.fraction, fraction)) {
        printf("    met %d at %.7g, and not at %.7g\n", index, (double)hit.fraction, (double)fraction);
        return false;
    }
    return hit.normal.x == -1.0f && hit.normal.y == 0.0f;
}

static Told told_at(const purr_list list, const int i)
{
    return *(const Told *)purr_list_at(list, i, sizeof(Told));
}

static int32_t count_at(const purr_list list, const int i)
{
    return *(const int32_t *)purr_list_at(list, i, sizeof(int32_t));
}

static void start(void)
{
    b2t_forget();
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    PURR_REQUIRE(w.Asked.ticks >= 2);
}

PURR_TEST(box2d_a_single_ray_meets_a_sensor_where_its_asked_to)
{
    start();
    PURR_CHECK(met(w.Asked.ray, 2, 7.5f / 12.0f));        // Sensors passed by, as they were
    PURR_CHECK(met(w.Asked.rayPassing, 2, 7.5f / 12.0f)); // ...and with the flag false
    PURR_CHECK(met(w.Asked.raySensors, 1, 3.5f / 12.0f)); // The sensor first, with it
    const Box2D_RayHit inside = w.Asked.rayInside.hit;
    PURR_CHECK(w.Asked.rayInside.any && purr_entity_equal(inside.entity, marked(2)) && inside.fraction == 0.0f);
    PURR_CHECK(inside.normal.x == 0.0f && inside.normal.y == 0.0f && inside.point.x == 8.0f && inside.point.y == 0.0f);
    purr_world_free(&w);
}

PURR_TEST(box2d_a_single_cast_meets_a_sensor_where_its_asked_to)
{
    start();
    // Box, circle, capsule and polygon reach a quarter meter ahead of their middles; the segment reaches nowhere ahead
    static const float ahead[5] = {0.25f, 0.25f, 0.25f, 0.25f, 0.0f};
    static const char *names[5] = {"box", "circle", "capsule", "polygon", "segment"};
    PURR_REQUIRE(purr_list_count(w.Asked.casts) == 5 && purr_list_count(w.Asked.castsSensors) == 5);
    for (int i = 0; i < 5; i++) {
        const bool passed = met(told_at(w.Asked.casts, i), 2, (7.5f - ahead[i]) / 12.0f);
        const bool sensor = met(told_at(w.Asked.castsSensors, i), 1, (3.5f - ahead[i]) / 12.0f);
        if (!passed || !sensor) printf("    the %s's cast: past the sensor %d, at it %d\n", names[i], passed, sensor);
        PURR_CHECK(passed && sensor);
    }
    PURR_CHECK(met(w.Asked.plainCast, 2, 7.25f / 12.0f)); // The overload with no flag passes sensors by
    purr_world_free(&w);
}

PURR_TEST(box2d_an_overlap_finds_a_sensor_where_its_asked_to)
{
    start();
    PURR_REQUIRE(purr_list_count(w.Asked.overlaps) == 5 && purr_list_count(w.Asked.overlapsSensors) == 5);
    for (int i = 0; i < 5; i++) PURR_CHECK(count_at(w.Asked.overlaps, i) == 0 && count_at(w.Asked.overlapsSensors, i) == 1);
    PURR_CHECK(w.Asked.plainOverlap == 0);
    PURR_CHECK(w.Asked.around == 1 && w.Asked.aroundSensors == 2);
    purr_world_free(&w);
}

PURR_TEST(box2d_a_point_overlaps_what_its_in_or_on)
{
    start();
    PURR_CHECK(w.Asked.pointSensor == 0 && w.Asked.pointSensorMet == 1);
    PURR_CHECK(w.Asked.pointWall == 1);
    PURR_CHECK(w.Asked.pointEdge == 1 && w.Asked.pointWithin == 1); // On its face, or within half a millimeter of it
    PURR_CHECK(w.Asked.pointNear == 0);                              // A millimeter off is off
    PURR_CHECK(w.Asked.pointBetween == 0);
    purr_world_free(&w);
}
