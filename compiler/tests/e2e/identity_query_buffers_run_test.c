// Unity's NonAlloc queries in a game written in C# (compiler/csharp/tests/identity-query-buffers, whose lowered Purr
// this is), run with the Box3D package: the corpus's separation, an overlap into an array its class keeps for it and
// read to the count the call returns; a ray into an array of hits, and into one shorter than what it meets; and the
// other NonAlloc forms. 50 ticks a second. Every body is static, so a query meets the same bodies in every tick from
// the second (the bodies are in the package's world from the step of the first, and the queries run before the step);
// what moves is the units' Transforms.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Sensor)
FIND(Probe)

// The entity whose body is at (x, 0, z): a unit or a crate
static purr_entity body_at(const float x, const float z)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Box3D_Body(&world, e)) continue;
        const Box3D_Body b = purr_get_Box3D_Body(&world, e);
        if (b.position.x == x && b.position.z == z) return e;
    }
    return (purr_entity){0};
}

static purr_float3 place(const purr_entity e)
{
    return purr_get_Transform(&world, e).localPosition;
}

static bool near1(const char *what, const int tick, const float v, const float x, const float e)
{
    if (fabsf(v - x) <= e) return true;
    printf("    %s at tick %d is %.9g, not %.9g\n", what, tick, (double)v, (double)x);
    return false;
}

// One unit's push as Separation.cs works it out, along x alone (the units are on a line along x): away from the other
// by 4 times (1 - the distance over 1.2), at most 3 meters a second, for a tick
static float pushed(const float self, const float other)
{
    const float away = self - other, dist = fabsf(away);
    float ratio = dist / 1.2f;
    if (ratio > 1) ratio = 1;
    const float weight = 1.0f - ratio;
    float push = (away / dist) * weight * 4.0f;
    if (fabsf(push) > 3.0f) push = push > 0 ? 3.0f : -3.0f;
    return self + push * (1.0f / 50.0f);
}

// The two units a meter apart find each other in their overlap (each finds its own body too, and passes it by) and
// push apart along x; the one alone finds only itself and stays. Worked out tick by tick in floats: the first unit
// moves, then the second, from where the first has just gone, as Unity's Updates do one after another. Each stops
// pushing as they come 1.2 meters apart, the overlap's radius, where the weight is none.
PURR_TEST(identity_query_buffers_run_units_part)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    const purr_entity a = body_at(0, 0), b = body_at(1, 0), alone = body_at(0, 10);
    PURR_REQUIRE(!purr_entity_is_null(a) && !purr_entity_is_null(b) && !purr_entity_is_null(alone));
    float xa = place(a).x, xb = place(b).x;
    for (int tick = 2; tick <= 300; tick++) {
        purr_world_tick(&world);
        xa = pushed(xa, xb);
        xb = pushed(xb, xa);
        if (tick <= 60) {
            PURR_CHECK(near1("the first unit", tick, place(a).x, xa, 1e-5f));
            PURR_CHECK(near1("the second unit", tick, place(b).x, xb, 1e-5f));
        }
    }
    PURR_CHECK(near1("how far apart they are", 300, place(b).x - place(a).x, 1.2f, 1e-4f));
    PURR_CHECK(place(a).y == 0 && place(a).z == 0 && place(b).y == 0 && place(b).z == 0);
    PURR_CHECK(place(alone).x == 0 && place(alone).y == 0 && place(alone).z == 10);
    purr_world_free(&world);
}

// The ray from (17, 0, 0) along x meets the three crates (spheres half a meter round at 20, 21 and 22) at 2.5, 3.5 and
// 4.5 meters: 3 in an array of 4, the nearest the first crate; and 2 in an array of 2, the two nearest, so the farther
// of what it kept is 3.5
PURR_TEST(identity_query_buffers_run_a_ray_fills_its_array)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    const Sensor s = purr_get_Sensor(&world, find_Sensor());
    PURR_CHECK(s.met == 3);
    PURR_CHECK(near1("the nearest hit's distance", 2, s.nearest, 2.5f, 1e-4f));
    PURR_CHECK(purr_entity_equal(s.nearestIs, body_at(20, 0)));
    PURR_CHECK(s.kept == 2);
    PURR_CHECK(near1("the farther of the two kept", 2, s.second, 3.5f, 1e-4f));
    purr_world_free(&world);
}

// The overlap box around the crates finds three and keeps two, the array's length, two different crates; an overlap
// that finds nothing returns 0 and leaves the array's first none; each cast meets the three; the capsule overlap
// around them keeps two
PURR_TEST(identity_query_buffers_run_the_other_forms)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    const Probe p = purr_get_Probe(&world, find_Probe());
    PURR_CHECK(p.boxed == 2 && p.room == 2 && p.twoFound);
    PURR_CHECK(p.inOne == 1); // ...and an array of 1 made where it's handed holds one of the three
    PURR_CHECK(p.none == 0 && p.firstIsNone);
    PURR_CHECK(p.swept == 3 && p.sweptAlong == 3 && p.boxSwept == 3 && p.pill == 3);
    PURR_CHECK(p.capsule == 2);
    purr_world_free(&world);
}

// The overlap around the lamp finds it on the second tick, and nothing once the lamp has turned itself off (its third
// tick), as Unity's leaves out a collider whose object is off: its body is out of the package's world
PURR_TEST(identity_query_buffers_run_an_object_off_is_left_out)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    purr_world_tick(&world);
    PURR_CHECK(purr_get_Probe(&world, find_Probe()).lit == 1);
    for (int tick = 3; tick <= 10; tick++) purr_world_tick(&world);
    PURR_CHECK(purr_get_Probe(&world, find_Probe()).lit == 0);
    purr_world_free(&world);
}
