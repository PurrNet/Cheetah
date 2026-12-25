// A body's own weight (weights.purr, Weight and Weigh: Unity's Rigidbody2D.mass and inertia). A box of a kilogram that
// weighs 4 goes a quarter as fast for an impulse and turns as one of 4; one of inertia 2 turns half as fast for a turn
// of 1; a mass or an inertia that's no number above 0 is the shapes'; one automatic weighs its shapes. A mass outlives
// Box2D working it out again as a part comes and goes and a box grows, as Unity's does, and an inertia set outlives
// them too, where one not set is the shapes' made as heavy; a kinematic body and one whose turn is locked keep theirs
// for when they turn; a body of no shape falls, of sensors alone turns by 1. Box2D is given a weight only where it has
// anything else. A match set back to a snapshot, rolled back in the world that went on, and joined from its bytes, has
// the same hashes and the same weights tick by tick. Native and web pin the same hashes.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "weights.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);
int32_t b2t_weighed(void);

// The ticks weights_snapshot_replay hashes, from the first
#define WEIGHTS_HASH UINT64_C(0x7e91f1fa0540443f)

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Weights.tick < tick) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static Box2D_Body body(purr_world *w, const purr_entity e)
{
    return purr_get_Box2D_Body(w, e);
}

static bool near(const char *what, const float got, const float want, const float within)
{
    if (fabsf(got - want) <= within) return true;
    printf("    %s is %.9g, not %.9g\n", what, (double)got, (double)want);
    return false;
}

static bool weighs(const char *what, const purr_float2 got, const float mass, const float inertia)
{
    printf("    %s: mass %.9g, inertia %.9g\n", what, (double)got.x, (double)got.y);
    return near(what, got.x, mass, 1e-5f * fmaxf(1, mass)) && near(what, got.y, inertia, 1e-5f * fmaxf(1, inertia));
}

// A box of a kilogram set to weigh 4, and one of 8 of inertia 2: Box2D has those, and pushes and turns them by them as
// Unity's does (an impulse of 8 makes 2 m/s, a turn of 1 1.5 rad/s, and 0.5 of inertia 2)
PURR_TEST(box2d_a_weight_is_the_bodys)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 3);
    PURR_CHECK(weighs("the light box", w.Weights.lightWeight, 4, 4.0f / 6));
    PURR_CHECK(weighs("the set box", w.Weights.setWeight, 8, 2));
    tick_to(&w, 5);
    const Box2D_Body light = body(&w, w.Weights.light), set = body(&w, w.Weights.set);
    PURR_CHECK(near("the light box's speed", light.velocity.x, 2, 1e-5f) && near("its spin", light.spin, 1.5f, 1e-5f));
    PURR_CHECK(near("the set box's spin", set.spin, 0.5f, 1e-5f));
    purr_world_free(&w);
}

// A box of a kilogram set to weigh 8 in the tick it's pushed with an impulse of 8 goes 1 m/s, as Unity's: the push is
// given at the step, after the tick has done what it does to the body's weight (bridge.c, push_old), and not with the
// mass the last step left it
PURR_TEST(box2d_a_push_takes_the_ticks_weight)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 5);
    const Box2D_Body pushed = body(&w, w.Weights.pushed);
    PURR_CHECK(near("the pushed box's speed", pushed.velocity.x, 1, 1e-6f) && near("as read", w.Weights.pushedVelocity.x, 1, 1e-6f));
    purr_world_free(&w);
}

// What Box2D works out of a body's shapes, whatever it's given: the box of 1 kg and the ball on it, (4.13 kg, their
// inertia about their center, 1), the ball's half a meter across two meters along; a sensor of 2 by 1, 2 kg and no
// inertia, as nothing solid weighs anything
PURR_TEST(box2d_shapes_weigh_what_box2d_works_out)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 12);
    const purr_float3 grown = w.Weights.grownShapes, sensed = w.Weights.sensedShapes;
    const float ball = 3.14159265f * 0.25f, mass = 1 + ball;
    printf("    the box and the ball: (%.7g, %.7g, %g); the sensor: (%g, %g, %g)\n", (double)grown.x, (double)grown.y, (double)grown.z,
           (double)sensed.x, (double)sensed.y, (double)sensed.z);
    PURR_CHECK(near("the box and the ball's mass", grown.x, mass, 1e-5f) && near("their inertia", grown.y, 4.5355597f * mass / 4, 1e-4f) && grown.z == 1);
    PURR_CHECK(near("the sensor's mass", sensed.x, 2, 1e-6f) && sensed.y == 0 && sensed.z == 1);
    purr_world_free(&w);
}

// No number above 0 is none said: a mass of -3 or not a number, an inertia of 0 or infinite, are the box's own; an
// automatic one weighs its box (of density 2) whatever its mass says, and turns by the inertia it's set
PURR_TEST(box2d_a_weight_not_said_is_the_shapes)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 4);
    PURR_CHECK(weighs("told -3 and 0", w.Weights.oddWeight, 1, 1.0f / 6));
    PURR_CHECK(weighs("told no number and infinity", w.Weights.strangeWeight, 1, 1.0f / 6));
    PURR_CHECK(weighs("automatic", w.Weights.autoWeight, 2, 3));
    purr_world_free(&w);
}

// A body of no shape that weighs 4 falls, as Unity's does, and turns by 1; one with no Weight Box2D weighs nothing, and
// it stays. A sensor alone, weighing 4, turns by 1 too
PURR_TEST(box2d_nothing_solid_turns_by_one)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 6);
    PURR_CHECK(weighs("no shape", w.Weights.bareWeight, 4, 1));
    PURR_CHECK(weighs("a sensor alone", w.Weights.sensedWeight, 4, 1));
    const Box2D_Body bare = body(&w, w.Weights.bare), bareless = body(&w, w.Weights.bareless);
    printf("    no shape goes %g; with no Weight %g\n", (double)bare.velocity.y, (double)bareless.velocity.y);
    PURR_CHECK(near("no shape's speed", bare.velocity.y, -1, 1e-4f) && bareless.velocity.y == 0);
    purr_world_free(&w);
}

// Probe M6 and C1 of Unity's: a body that weighs 4 keeps 4 as a ball comes on it, its inertia the two shapes' made as
// heavy, its center theirs; set to 1, it keeps 1 as the ball goes. One with the ball from the start keeps 4 as it goes,
// turning as its box alone of 4 would, and as its box grows to 2 by 2
PURR_TEST(box2d_a_weight_outlives_its_shapes)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 9);
    PURR_CHECK(weighs("before the ball", w.Weights.grownWeight, 4, 4.0f / 6));
    PURR_CHECK(weighs("with a ball from the start", w.Weights.shedWeight, 4, 4.5355597f));
    tick_to(&w, 12);
    PURR_CHECK(weighs("with the ball", w.Weights.grownWeight, 4, 4.5355597f));
    printf("    its center (%.7f, %.7f)\n", (double)w.Weights.grownCenter.x, (double)w.Weights.grownCenter.y);
    PURR_CHECK(near("its center", w.Weights.grownCenter.x, 0.8798017f, 1e-5f) && w.Weights.grownCenter.y == 0);
    tick_to(&w, 21);
    PURR_CHECK(weighs("set to turn by 1", w.Weights.grownWeight, 4, 1));
    tick_to(&w, 27);
    PURR_CHECK(weighs("the ball gone", w.Weights.grownWeight, 4, 1));
    PURR_CHECK(near("its center", w.Weights.grownCenter.x, 0, 1e-6f));
    PURR_CHECK(weighs("the other's ball gone", w.Weights.shedWeight, 4, 4.0f / 6));
    tick_to(&w, 32);
    PURR_CHECK(weighs("its box grown to 2 by 2", w.Weights.shedWeight, 4, 4 * 8.0f / 12));
    purr_world_free(&w);
}

// A kinematic body weighs nothing to Box2D, and has its Weight once it's dynamic; one whose turn is locked has no
// inertia, and its set one once it's unlocked
PURR_TEST(box2d_a_weight_waits_to_turn)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 4);
    PURR_CHECK(weighs("kinematic", w.Weights.stillWeight, 0, 0));
    PURR_CHECK(weighs("locked", w.Weights.frozenWeight, 1, 0));
    tick_to(&w, 16);
    PURR_CHECK(weighs("made dynamic", w.Weights.stillWeight, 3, 5));
    PURR_CHECK(weighs("unlocked", w.Weights.frozenWeight, 1, 2));
    purr_world_free(&w);
}

// Box2D is given a weight only where it has another: in a tick where nothing's weight, shapes, type or locks changed,
// none; where one did, that one. In the first, the seven whose Weight isn't what their shapes make: not the three whose
// is (a mass of 1 and no inertia said, as their box weighs, and the locked one, which turns by none), as what Weigh
// works out of the shapes is Box2D's own to the bit, nor the kinematic one
PURR_TEST(box2d_weighs_only_what_changed)
{
    purr_world w = {0};
    const int32_t first = b2t_weighed();
    start(&w);
    tick_to(&w, 1);
    printf("    given %d in the first tick\n", (int)(b2t_weighed() - first));
    PURR_CHECK(b2t_weighed() - first == 7);
    tick_to(&w, 19);
    const int32_t before = b2t_weighed();
    tick_to(&w, 20);
    const int32_t set = b2t_weighed();
    tick_to(&w, 24);
    const int32_t after = b2t_weighed();
    tick_to(&w, 40);
    const int32_t settled = b2t_weighed();
    tick_to(&w, 60);
    printf("    given %d at tick 20, %d from 21 to 24, %d from 41 to 60\n", (int)(set - before), (int)(after - set),
           (int)(b2t_weighed() - settled));
    PURR_CHECK(set - before == 1 && after == set && b2t_weighed() == settled);
    purr_world_free(&w);
}

// The same tick by tick: played again from a snapshot of tick 8 (before the ball) and one of 22 (after the inertia is
// set), with what the package kept, without, and with C's world made again from the image before every tick
PURR_TEST(box2d_weights_snapshot_replay)
{
    enum { TICKS = 60, FIRST = 8 - 1, SECOND = 22 - 1 };
    static uint64_t went[TICKS];
    purr_world w = {0}, saved[2] = {{0}};
    start(&w);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
        if (i == FIRST) purr_world_copy(&saved[0], &w);
        if (i == SECOND) purr_world_copy(&saved[1], &w);
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == WEIGHTS_HASH);
    for (int round = 0; round < 6; round++) {
        const int from = round & 1, way = round >> 1; // way 0: kept; 1: nothing kept; 2: C's world made every tick
        b2t_keep(way != 1);
        purr_world b = {0};
        purr_world_copy(&b, &saved[from]);
        for (int i = (from ? SECOND : FIRST) + 1; i < TICKS; i++) {
            if (way == 2) b2t_forget();
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i + 1);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b2t_keep(true);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}

// Rolled back: the world that went on to tick 40 set back to its tick 9, before the ball came and the inertia was set,
// with C's world of tick 40 kept, plays the same ticks again to the same hashes and weights
PURR_TEST(box2d_weights_roll_back)
{
    enum { TICKS = 40, BACK = 9 };
    static uint64_t went[TICKS + 1];
    purr_world w = {0}, saved = {0};
    start(&w);
    while (w.Weights.tick < TICKS) {
        purr_world_tick(&w);
        went[w.Weights.tick] = purr_world_hash(&w);
        if (w.Weights.tick == BACK) purr_world_copy(&saved, &w);
    }
    const purr_float2 grown = w.Weights.grownWeight, shed = w.Weights.shedWeight;
    purr_world_copy(&w, &saved);
    PURR_CHECK(w.Weights.tick == BACK);
    while (w.Weights.tick < TICKS) {
        purr_world_tick(&w);
        if (purr_world_hash(&w) != went[w.Weights.tick]) printf("    tick %d came out different\n", (int)w.Weights.tick);
        PURR_REQUIRE(purr_world_hash(&w) == went[w.Weights.tick]);
    }
    PURR_CHECK(weighs("rolled back, then on to 40", w.Weights.grownWeight, grown.x, grown.y));
    PURR_CHECK(weighs("the other", w.Weights.shedWeight, shed.x, shed.y));
    purr_world_free(&saved);
    purr_world_free(&w);
}

// A player who joins at tick 21, after the inertia is set and before the ball goes, gets the world as bytes and has
// none of C's: the same hashes and weights to tick 40
PURR_TEST(box2d_weights_join)
{
    enum { TICKS = 40, JOIN = 21 };
    static uint64_t went[TICKS + 1];
    purr_world w = {0}, joined = {0};
    start(&w);
    uint8_t *bytes = NULL;
    uint32_t size = 0;
    while (w.Weights.tick < TICKS) {
        purr_world_tick(&w);
        went[w.Weights.tick] = purr_world_hash(&w);
        if (w.Weights.tick == JOIN) {
            size = purr_world_pack(&w, NULL, 0);
            bytes = malloc(size);
            PURR_REQUIRE(bytes && purr_world_pack(&w, bytes, size) == size);
        }
    }
    b2t_forget();
    PURR_REQUIRE(purr_world_unpack(&joined, bytes, size));
    while (joined.Weights.tick < TICKS) {
        purr_world_tick(&joined);
        if (purr_world_hash(&joined) != went[joined.Weights.tick]) printf("    tick %d came out different\n", (int)joined.Weights.tick);
        PURR_REQUIRE(purr_world_hash(&joined) == went[joined.Weights.tick]);
    }
    PURR_CHECK(weighs("joined, at 40", joined.Weights.grownWeight, w.Weights.grownWeight.x, w.Weights.grownWeight.y));
    PURR_CHECK(weighs("the other", joined.Weights.shedWeight, w.Weights.shedWeight.x, w.Weights.shedWeight.y));
    free(bytes);
    purr_world_free(&joined);
    purr_world_free(&w);
}
