// The package's PurrRigidbody kept in a list, in a game written in C# (compiler/csharp/tests/identity-body-lists, whose lowered
// Purr this is), run with the Box3D package: the corpus's magnet keeps every body of the scene with its tag, found by
// FindObjectsOfType<PurrRigidbody>() as it starts, pulls each one each tick and drops the one that's gone; a trigger keeps
// what comes in and lets go of what leaves, lifting what it holds; and a census counts the bodies Unity's searches find,
// scenery left out. 50 ticks a second, no gravity, no damping.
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
FIND(Census)
FIND(Magnet)
FIND(Scrap)
FIND(Updraft)

// The body that is at `y` and `z` as the scene starts, and was spawned with none of the game's classes
static purr_entity find_crate(const float y, const float z)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Box3D_Body(&world, e) || purr_has_Scrap(&world, e) || purr_has_Updraft(&world, e)) continue;
        const Box3D_Body b = purr_get_Box3D_Body(&world, e);
        if (fabsf(b.position.y - y) < 0.5f && fabsf(b.position.z - z) < 0.5f) return e;
    }
    return (purr_entity){0};
}

static Box3D_Body body(const purr_entity e)
{
    return purr_get_Box3D_Body(&world, e);
}

static Census census(void)
{
    return purr_get_Census(&world, find_Census());
}

// Ticked until every class has counted `to` ticks (the Census's count is each one's)
static void tick_to(const int to)
{
    while (census().ticks < to) purr_world_tick(&world);
}

// Whether `v` is (x, y, z) to within `e`, saying what it is where it isn't
static bool near3(const char *what, const int tick, const purr_float3 v, const float x, const float y, const float z, const float e)
{
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e && fabsf(v.z - z) <= e) return true;
    printf("    %s at tick %d is (%.7g, %.7g, %.7g), not (%.7g, %.7g, %.7g)\n", what, tick, (double)v.x, (double)v.y, (double)v.z,
           (double)x, (double)y, (double)z);
    return false;
}

// The entity at `i` of a list of entities, or none
static purr_entity entity_at(const purr_list list, const int32_t i)
{
    const purr_entity *at = purr_list_at(list, i, sizeof *at);
    return at ? *at : (purr_entity){0};
}

// The magnet keeps Scrap, the one body tagged Metal as it woke (the tag set in Scrap's Awake is there for the Magnet's
// Start, which is spawned after it: Rules.cs), and not the untagged crate, nor the trigger, which is scenery. Each tick it pulls Scrap toward the origin at 50 newtons over the square of the distance, worked out here tick
// by tick from where the step left it, and Scrap's speed and place are that; the untagged crate stays where it is. Scrap
// is destroyed on its thirtieth tick, and on the next the Magnet's loop finds its reference gone and drops it. What the
// Magnet counts of its bodies that are there before its loop (`kept`, `bodies.Where(b => b != null).Count()`) is one
// while Scrap is, and none from the tick that finds it gone.
PURR_TEST(identity_body_lists_run_the_magnet_keeps_pulls_and_drops)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Magnet(&world, find_Magnet()) && purr_has_Scrap(&world, find_Scrap()));
    const purr_entity scrap = find_Scrap();
    const purr_entity plain = find_crate(3, 0);
    PURR_REQUIRE(!purr_entity_is_null(plain));
    const Magnet magnet = purr_get_Magnet(&world, find_Magnet());
    PURR_CHECK(purr_list_count(magnet.bodies) == 1);
    PURR_CHECK(purr_entity_equal(entity_at(magnet.bodies, 0), scrap));
    PURR_CHECK(magnet.kept == 1);
    // What the pull gives, as the Magnet's code works it out in floats from the place the step before left
    float x = 3, v = 0;
    const float dt = 1.0f / 50.0f;
    v += -(50.0f / (x * x)) * dt;
    x += v * dt;
    for (int tick = 1; tick <= 29; tick++) {
        if (tick > 1) {
            tick_to(tick);
            v += -(50.0f / (x * x)) * dt;
            x += v * dt;
        }
        const Box3D_Body b = body(scrap);
        if (!near3("Scrap's speed", tick, b.velocity, v, 0, 0, 1e-4f) || !near3("Scrap's place", tick, b.position, x, 0, 0, 1e-4f)) {
            PURR_CHECK(false);
            break;
        }
        PURR_CHECK(near3("the untagged crate's speed", tick, body(plain).velocity, 0, 0, 0, 0));
    }
    PURR_CHECK(purr_list_count(purr_get_Magnet(&world, find_Magnet()).bodies) == 1);
    // Scrap is gone as its thirtieth tick ends, and the Magnet still holds what is now a reference to nothing
    tick_to(30);
    PURR_CHECK(!purr_entity_alive(&world.entities, scrap));
    PURR_CHECK(purr_list_count(purr_get_Magnet(&world, find_Magnet()).bodies) == 1);
    PURR_CHECK(purr_get_Magnet(&world, find_Magnet()).kept == 1);
    tick_to(31);
    PURR_CHECK(purr_list_count(purr_get_Magnet(&world, find_Magnet()).bodies) == 0);
    PURR_CHECK(purr_get_Magnet(&world, find_Magnet()).kept == 0);
    tick_to(40);
    PURR_CHECK(purr_list_count(purr_get_Magnet(&world, find_Magnet()).bodies) == 0);
    PURR_CHECK(near3("the untagged crate's place", 40, body(plain).position, 0, 3, 0, 0));
    purr_world_free(&world);
}

// The crate flying into the trigger at 5 m/s along z touches it as its step ends at z 17.5 (its face at the trigger's,
// 18), on tick 25, and the Updraft keeps it (once: it stays in for 50 ticks), and lets go of it as it leaves past z
// 22.5, on tick 75. The list changes after the tick's step, where Unity's trigger messages come too, so what the
// Updraft counts in a tick is what its list held as the tick before ended. Each tick it holds the crate it lifts it
// 5 m/s² (ForceMode.Acceleration), a tenth of a meter a second a tick: 5 m/s up after the 50, and its speed along z
// untouched
PURR_TEST(identity_body_lists_run_the_trigger_keeps_what_is_in_it)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Updraft(&world, find_Updraft()));
    const purr_entity crate = find_crate(0, 15);
    PURR_REQUIRE(!purr_entity_is_null(crate));
    int held = 0, entered_at = 0, left_at = 0, before = 0;
    for (int tick = 1; tick <= 120; tick++) {
        tick_to(tick);
        const Updraft u = purr_get_Updraft(&world, find_Updraft());
        if (u.entered == 1 && !entered_at) entered_at = tick;
        if (u.left == 1 && !left_at) left_at = tick;
        PURR_CHECK(u.holding == before);
        PURR_CHECK(u.entered <= 1 && u.left <= 1);
        before = (int)purr_list_count(u.inside);
        PURR_CHECK(before == 0 || purr_entity_equal(entity_at(u.inside, 0), crate));
        held += u.holding;
    }
    PURR_CHECK(entered_at == 25 && left_at == 75 && held == 50);
    const Updraft u = purr_get_Updraft(&world, find_Updraft());
    PURR_CHECK(u.entered == 1 && u.left == 1 && u.holding == 0 && purr_list_count(u.inside) == 0);
    PURR_CHECK(near3("the crate's speed", 120, body(crate).velocity, 0, 5, 5, 1e-4f));
    purr_world_free(&world);
}

// The census counts the bodies that move (Scrap, the untagged crate and the flying one; not the trigger, scenery, nor
// the classes with no body), and the first is Scrap, where it starts; once Scrap is gone, as its thirtieth tick ends,
// there are two, and the first is the untagged crate, which never moves
PURR_TEST(identity_body_lists_run_the_census_counts_bodies)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Census(&world, find_Census()));
    Census c = census();
    PURR_CHECK(c.ticks == 1 && c.bodies == 3 && c.any);
    PURR_CHECK(near3("the first body", 1, c.first, 3, 0, 0, 0));
    tick_to(30);
    c = census();
    PURR_CHECK(c.bodies == 3 && c.first.x < 3 && c.first.x > 0);
    tick_to(31);
    c = census();
    PURR_CHECK(c.bodies == 2 && c.any);
    PURR_CHECK(near3("the first body", 31, c.first, 0, 3, 0, 0));
    purr_world_free(&world);
}
