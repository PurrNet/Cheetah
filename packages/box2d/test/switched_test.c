// What a body weighs as its colliders are turned off and made sensors from code (switched.purr), as Unity has it
// (measured in 6000.0.85f2): one that's off, or a sensor, is out of its center and its inertia and comes back to them;
// a body said to weigh 4 weighs 4 throughout, and one that weighs what its shapes do weighs the ones left. With none
// left solid it turns by 1 about its own origin, and keeps a mass: its sensors', or the ones' that are off, so a body
// whose last collider is turned off falls on as it did. Set back to a snapshot, it plays the same.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "switched.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Switched.tick < tick) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

// What a body weighs, where its center is along x, and how it turns about it (about z)
static bool weighs(purr_world *w, const purr_entity e, const char *what, const float mass, const float center, const float inertia)
{
    const bool own = purr_entity_equal(e, w->Switched.own);
    const purr_float2 weight = own ? w->Switched.ownWeight : w->Switched.shapesWeight;
    const float got[3] = {weight.x, (own ? w->Switched.ownCenter : w->Switched.shapesCenter).x, weight.y};
    const bool right = fabsf(got[0] - mass) <= 1e-5f && fabsf(got[1] - center) <= 1e-5f && fabsf(got[2] - inertia) <= 1e-4f;
    if (!right)
        printf("    tick %d, %s: mass %g, center %g, inertia %g, not %g, %g and %g\n", (int)w->Switched.tick, what, (double)got[0],
               (double)got[1], (double)got[2], (double)mass, (double)center, (double)inertia);
    return right;
}

typedef struct weight { int tick; float mass, center, inertia, shapes_mass, shapes_inertia; } weight;

// Unity's numbers for the one that weighs 4 (its center, its inertia about z), the shapes' own for the other
static const weight weights[] = {
    {2, 4, 1.5f, 9.666667f, 4, 9.666667f},   // Both
    {4, 4, 0, 0.6666667f, 2, 0.3333333f},    // The part off
    {6, 4, 1.5f, 9.666667f, 4, 9.666667f},   // On again
    {8, 4, 0, 0.6666667f, 2, 0.3333333f},    // The part a sensor
    {10, 4, 0, 1, 2, 1},                     // The first off too: the sensor's mass
    {12, 4, 0, 1, 4, 1},                     // Both off: the mass they had
    {14, 4, 0, 0.6666667f, 2, 0.3333333f},   // The first on
    {16, 4, 0, 1, 4, 1},                     // Both sensors
    {18, 4, 1.5f, 9.666667f, 4, 9.666667f},  // Both solid
};

PURR_TEST(box2d_what_is_off_or_a_sensor_weighs_nothing)
{
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < (int)(sizeof weights / sizeof *weights); i++) {
        const weight *is = &weights[i];
        tick_to(&w, is->tick);
        PURR_CHECK(weighs(&w, w.Switched.own, "the one of 4", is->mass, is->center, is->inertia));
        PURR_CHECK(weighs(&w, w.Switched.shapes, "the one its shapes weigh", is->shapes_mass, is->center, is->shapes_inertia));
    }
    purr_world_free(&w);
}

// Played again from a snapshot of each tick, with what the package kept, without, and with C's world made again
PURR_TEST(box2d_switched_replays)
{
    enum { TICKS = 22 };
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        purr_world_copy(&saved[i], &w);
    }
    for (int way = 0; way < 3; way++) {
        b2t_keep(way != 1);
        for (int from = 0; from < TICKS - 1; from++) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 2) b2t_forget();
                purr_world_tick(&w);
                if (purr_world_hash(&w) != went[i]) printf("    way %d from %d: tick %d came out different\n", way, from + 1, i + 1);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    b2t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
