// Objects under a Rigidbody turned off with their colliders while the body stays on, in a Unity project's game, for each
// package's game (box3d/test/unity_parts_off.purr, box2d/test/unity_parts_off.purr), with the Purr its unity.json adds
// to a game whose code does so ("partsOffSource"): the colliders leave the body and are back with their objects, as
// Unity's do. They once stayed, solid and weighing, while nothing showed them.

#include <math.h>
#include <stdio.h>

#include "unity_parts_off.h"
#include "purr_test.h"

#if UNITY_GLUE_3D
#define NAME(what) box3d_in_unity_##what
#define BODY_GET purr_get_Box3D_Body
#define ROUND 0.52359878 // The volume of a sphere 1 across
void b3t_forget(void);
#define FORGET b3t_forget
#else
#define NAME(what) box2d_in_unity_##what
#define BODY_GET purr_get_Box2D_Body
#define ROUND 0.78539816 // The area of a circle 1 across
void b2t_forget(void);
#define FORGET b2t_forget
#endif
#define NAMED_TEST(name) PURR_TEST(name)

enum { TICKS = 100, HITS = 9 };

static purr_world world;

static bool weighs(const char *what, const int tick, const int i, const double mass, const double center)
{
    const purr_float2 got = *(const purr_float2 *)purr_list_at(world.Seen.weights, i, sizeof got);
    if (fabs(got.x - mass) <= 1e-4 && fabs(got.y - center) <= 1e-4) return true;
    printf("    tick %d, %s weighs %g centered at %g, not %g at %g\n", tick, what, (double)got.x, (double)got.y, mass, center);
    return false;
}

// Whether each thing's object is on as tick `tick`'s step runs, in the order of Seen.hits
static bool wanted(const int tick, const int i)
{
    const bool crate = tick < 40 || tick >= 50, arm = crate && (tick < 10 || tick >= 20);
    switch (i) {
    case 0: return crate;
    case 1: case 2: return arm;
    case 3: return arm && (tick < 30 || tick >= 60);
    case 4: return true;
    case 5: return tick >= 15;
    default: return tick < 10 || tick >= 30; // lone's, one off by its own `enabled` too, one of no size till then
    }
}

NAMED_TEST(NAME(a_child_turned_off_takes_its_colliders_out_of_the_body))
{
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_tick(&world); // Tick 0 makes them, for the next
    int wrong = 0;
    float rested = 0, fell = 0;
    int parted = 0;
    for (int tick = 1; tick < TICKS; tick++) {
        purr_world_tick(&world);
        const Seen *seen = &world.Seen;
        PURR_REQUIRE(purr_list_count(seen->hits) == HITS);
        // A turn in a tick is seen from its own step on, or the next one's
        const bool turning = tick == 10 || tick == 15 || tick == 20 || tick == 30 || tick == 40 || tick == 50 || tick == 60;
        if (tick < 3 || turning) continue;
        for (int i = 0; i < HITS; i++) {
            const bool hit = *(const bool *)purr_list_at(seen->hits, i, sizeof(bool));
            if (hit != wanted(tick, i) && ++wrong) printf("    tick %d, ray %d %s\n", tick, i, hit ? "hit" : "missed");
        }
        // What each weighs: its colliders that are on, spread over its Mass; and, off itself, whatever it did
        if (wanted(tick, 0)) {
            const double arm = wanted(tick, 1), tip = wanted(tick, 3), all = 1 + arm * (1 + ROUND) + tip;
            wrong += !weighs("the crate", tick, 0, 2, (arm * (2 + ROUND * 3) + tip * 4) / all);
        }
        wrong += !weighs("the late one", tick, 1, 2, wanted(tick, 5) ? 1 : 0);
        wrong += !weighs("the one with one collider", tick, 2, 3, wanted(tick, 6) ? 2 : 0);
        if (tick == 59) {
            rested = BODY_GET(&world, seen->ball).position.y;
            parted = seen->parted;
            PURR_CHECK(seen->touched == 1);
        }
        if (tick == 90) fell = BODY_GET(&world, seen->ball).position.y;
    }
    PURR_CHECK(wrong == 0);
    printf("    the ball rested at %g and fell to %g\n", (double)rested, (double)fell);
    PURR_CHECK(fabsf(rested - 1) < 0.02f && fell < 0);
    PURR_CHECK(parted == 0 && world.Seen.parted == 1); // The package says the end; what Unity's scripts hear is the lowering's
    purr_world_free(&world);
}

// The same ticks from a snapshot in any of them, with C's worlds made again from it
NAMED_TEST(NAME(a_child_turned_off_rolls_back))
{
    static uint64_t hashes[TICKS];
    static purr_world saved[TICKS / 5], again;
    purr_world_init(&world, 1.0f / 60.0f);
    for (int tick = 0; tick < TICKS; tick++) {
        if (tick % 5 == 1) purr_world_copy(&saved[tick / 5], &world);
        purr_world_tick(&world);
        hashes[tick] = purr_world_hash(&world);
    }
    int wrong = 0;
    for (int from = 0; from < TICKS / 5; from++) {
        purr_world_copy(&again, &saved[from]);
        FORGET();
        for (int tick = from * 5 + 1; tick < TICKS; tick++) {
            purr_world_tick(&again);
            if (purr_world_hash(&again) == hashes[tick]) continue;
            printf("    from tick %d, tick %d came out another\n", from * 5 + 1, tick);
            wrong++;
            break;
        }
        purr_world_free(&saved[from]);
    }
    PURR_CHECK(wrong == 0);
    purr_world_free(&again);
    purr_world_free(&world);
}
