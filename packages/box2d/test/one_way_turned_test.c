// One-way platforms turned under crates resting on them, asleep or not (packages/box2d/test/one_way_turned.purr): each crate falls
// through, as Unity's do. Box2D keeps a resting touch's manifold from step to step without asking the pre-solve
// callback (contact recycling), and a sleeping body's touches aren't stepped at all, so without the package's
// b2Shape_ResetContacts each crate would stay on its platform after the turn. The world's hash is pinned (native).

#include <stdio.h>

#include "oneway_turned.h"
#include "purr_test.h"

#define PI 3.14159265f
#define TURN 200 // The tick after which the platforms are turned
#define AFTER 90

static purr_world w;

static purr_entity find(const bool platform, const int number)
{
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (platform ? purr_has_Platform(&w, e) && purr_get_Platform(&w, e).number == number
                     : purr_has_Crate(&w, e) && purr_get_Crate(&w, e).number == number)
            return e;
    }
    return (purr_entity){0};
}

static void turn(const int number, const float angle, const float arc)
{
    const purr_entity platform = find(true, number);
    Box2D_OneWay o = purr_get_Box2D_OneWay(&w, platform);
    o.angle = angle;
    o.arc = arc;
    purr_set_Box2D_OneWay(&w, platform, o);
}

static uint64_t play(float *before, float *next, float *after, bool *asleep)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int t = 1; t <= TURN; t++) purr_world_tick(&w);
    for (int n = 0; n < 4; n++) {
        const Box2D_Body crate = purr_get_Box2D_Body(&w, find(false, n));
        before[n] = crate.position.y;
        asleep[n] = crate.asleep;
    }
    turn(0, PI, PI);
    turn(1, -PI, PI);
    turn(2, 0, 0);
    turn(3, PI, PI);
    for (int t = 1; t <= AFTER; t++) {
        purr_world_tick(&w);
        if (t == 1)
            for (int n = 0; n < 4; n++) next[n] = purr_get_Box2D_Body(&w, find(false, n)).position.y;
    }
    for (int n = 0; n < 4; n++) after[n] = purr_get_Box2D_Body(&w, find(false, n)).position.y;
    const uint64_t hash = purr_world_hash(&w);
    purr_world_free(&w);
    return hash;
}

#define TURNED_HASH UINT64_C(0x9920d90531bfd865)
PURR_TEST(box2d_one_way_turned_under_a_crate_lets_it_through)
{
    float before[4], next[4], after[4];
    bool asleep[4];
    const uint64_t hash = play(before, next, after, asleep);
    for (int n = 0; n < 4; n++) {
        printf("    crate %d: at %g, %s, as its platform turns; at %g the tick after, %g %d ticks after\n", n,
               (double)before[n], asleep[n] ? "asleep" : "awake", (double)next[n], (double)after[n], AFTER);
        // On its platform (its top at 3.25, the crate's middle half a meter over it), asleep but the fourth, and then on
        // the floor
        PURR_CHECK(before[n] > 3.7f && before[n] < 3.8f && asleep[n] == (n < 3));
        PURR_CHECK(next[n] < before[n]); // Falling from the first step after the turn, as Unity's (Stays2DMeasured)
        PURR_CHECK(after[n] > 0.45f && after[n] < 0.55f); // On the floor, its top at 0
    }
    float again_before[4], again_next[4], again_after[4];
    printf("    hash %016llx\n", (unsigned long long)hash);
    PURR_CHECK(play(again_before, again_next, again_after, asleep) == hash);
    PURR_CHECK(hash == TURNED_HASH);
}
