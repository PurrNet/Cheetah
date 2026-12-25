// Pairs of entities whose shapes never meet (ignore.purr, IgnorePairs: Unity's Physics2D.IgnoreCollision). A box at rest
// on the floor whose pair with it is ignored parts from it in that tick's step and falls through; one ignored and then
// not, while it's sunk in the floor, touches it again and is pushed out; one asleep falls as one awake does; one asleep
// inside a block it's no longer ignored with is woken and pushed out; two boxes made anew while their pair is ignored
// still never meet; a sensor never sees a body whose pair with it is ignored, while another sees one; a pair whose
// entity is destroyed goes from the list. A match set back to a snapshot from before a
// pair is ignored, and from while two are, or whose C world is made again from the match's image before every tick,
// has the same hashes tick by tick. Native and web pin the same hashes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "ignoring.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

// The ticks ignore_snapshot_replay hashes, from the 4th
#define IGNORE_HASH UINT64_C(0x25641f86e2a8e26d)

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Ignoring.tick < tick) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static Box2D_Body body(purr_world *w, const purr_entity e)
{
    return purr_get_Box2D_Body(w, e);
}

static void say(const char *what, const Box2D_Body b)
{
    printf("    %s: at (%.6f, %.6f), going (%g, %g), %s\n", what, (double)b.position.x, (double)b.position.y,
           (double)b.velocity.x, (double)b.velocity.y, b.asleep ? "asleep" : "awake");
}

// Whether the game's list has the pair of `a` and `b`, either way round
static bool ignored(purr_world *w, const purr_entity a, const purr_entity b)
{
    const int32_t count = purr_list_count(w->Ignoring.ignored);
    for (int32_t i = 0; i < count; i++) {
        const Box2D_IgnoredPair *pair = purr_list_at(w->Ignoring.ignored, i, sizeof *pair);
        if ((purr_entity_equal(pair->a, a) && purr_entity_equal(pair->b, b)) || (purr_entity_equal(pair->a, b) && purr_entity_equal(pair->b, a)))
            return true;
    }
    return false;
}

// At rest on the floor until tick 20, when its pair with the floor is ignored: it parts from the floor in that tick's
// step, and is in it by tick 40, falling as it would through nothing (20 ticks at 10 m/s/s: 3.33 m/s)
PURR_TEST(box2d_ignored_pair_falls_through)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 19);
    const Box2D_Body rested = body(&w, w.Ignoring.crate);
    say("the crate at rest", rested);
    PURR_CHECK(w.Ignoring.crateParted == 0 && rested.position.y > 0.49f && rested.position.y < 0.51f);
    tick_to(&w, 20);
    PURR_CHECK(w.Ignoring.crateParted == 1);
    tick_to(&w, 40);
    const Box2D_Body fallen = body(&w, w.Ignoring.crate);
    say("the crate at tick 40", fallen);
    PURR_CHECK(w.Ignoring.crateParted == 1 && fallen.position.y < 0 && fallen.velocity.y < -3.3f);
    purr_world_free(&w);
}

// Ignored at tick 20, it sinks into the floor; at 24, no longer ignored while it's in the floor, it touches the floor
// in that tick's step and is pushed back out onto it
PURR_TEST(box2d_ignored_pair_meets_again)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 19);
    const int touched = w.Ignoring.sunkTouched;
    PURR_CHECK(touched == 1 && w.Ignoring.sunkParted == 0);
    tick_to(&w, 23);
    const Box2D_Body sunk = body(&w, w.Ignoring.sunk);
    say("sunk at tick 23", sunk);
    PURR_CHECK(w.Ignoring.sunkParted == 1 && sunk.position.y < 0.49f);
    tick_to(&w, 24);
    PURR_CHECK(!ignored(&w, w.Ignoring.sunk, w.Ignoring.floor));
    PURR_CHECK(w.Ignoring.sunkTouched == touched + 1);
    tick_to(&w, 80);
    const Box2D_Body out = body(&w, w.Ignoring.sunk);
    say("out at tick 80", out);
    PURR_CHECK(out.position.y > 0.48f && out.position.y < 0.52f && w.Ignoring.sunkTouched == touched + 1);
    purr_world_free(&w);
}

// Asleep on the floor by tick 59; its pair with the floor ignored at 60, its touch ends, which wakes it, and it falls as
// it would through nothing (10 ticks at 10 m/s/s: 1.67 m/s)
PURR_TEST(box2d_ignored_pair_wakes)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 59);
    const Box2D_Body slept = body(&w, w.Ignoring.sleeper);
    say("the sleeper at tick 59", slept);
    PURR_CHECK(slept.asleep);
    tick_to(&w, 70);
    const Box2D_Body fell = body(&w, w.Ignoring.sleeper);
    say("the sleeper at tick 70", fell);
    PURR_CHECK(!fell.asleep && fell.position.y < 0.4f && fell.velocity.y < -1.6f);
    purr_world_free(&w);
}

// Ignored with its stand from tick 1, its box and the stand's made larger at 3, two new shapes: it goes on falling
// through, as it would through nothing (29 ticks at 10 m/s/s: 4.83 m/s), where a shape that met the stand would be
// pushed out of it
PURR_TEST(box2d_ignored_pair_shapes_made_anew)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 30);
    const Box2D_Body grown = body(&w, w.Ignoring.grown);
    say("grown at tick 30", grown);
    PURR_CHECK(grown.position.y < -0.5f && grown.velocity.y < -4.8f);
    purr_world_free(&w);
}

// Spawned 0.4 m into a block, with no gravity, their pair ignored from tick 1: asleep there by 49, still in it; no longer
// ignored at 50, it's woken, touches the block in that step, and is pushed out along x by 70
PURR_TEST(box2d_unignored_wakes_inside)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 49);
    const Box2D_Body slept = body(&w, w.Ignoring.inside);
    say("inside, asleep", slept);
    PURR_CHECK(slept.asleep && slept.position.x == 60);
    tick_to(&w, 50);
    PURR_CHECK(!body(&w, w.Ignoring.inside).asleep);
    tick_to(&w, 70);
    const Box2D_Body out = body(&w, w.Ignoring.inside);
    say("inside, at tick 70", out);
    PURR_CHECK(out.position.x < 59.65f);
    purr_world_free(&w);
}

// Its pair with a sensor ignored, a box falls through the sensor and the sensor never sees it; another, not ignored,
// falls through one and is seen
PURR_TEST(box2d_ignored_pair_sensor)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 70);
    const Box2D_Body faller = body(&w, w.Ignoring.faller), faller2 = body(&w, w.Ignoring.faller2);
    say("the ignored faller", faller);
    say("the other", faller2);
    printf("    sensed: %d and %d\n", w.Ignoring.fallerSensed, w.Ignoring.faller2Sensed);
    PURR_CHECK(faller.position.y < 1 && faller2.position.y < 1);
    PURR_CHECK(w.Ignoring.fallerSensed == 0 && w.Ignoring.faller2Sensed >= 1);
    purr_world_free(&w);
}

// Ignored with the floor at tick 40 and destroyed at 45 (at that tick's end): the pair is in the list at 45 and gone
// from it at 46
PURR_TEST(box2d_ignored_pair_goes_with_its_entity)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 45);
    const purr_entity gone = w.Ignoring.gone;
    const int32_t had = purr_list_count(w.Ignoring.ignored);
    PURR_CHECK(ignored(&w, gone, w.Ignoring.floor));
    tick_to(&w, 46);
    PURR_CHECK(!ignored(&w, gone, w.Ignoring.floor) && purr_list_count(w.Ignoring.ignored) == had - 1);
    PURR_CHECK(purr_list_count(w.Ignoring.applied) == had - 1);
    purr_world_free(&w);
}

// The same ticks from a snapshot: the same hashes, with what the package kept and without, and with C's world made
// again from the match's image before every tick. From tick 18's (before the crate's pair and the sunk one's are
// ignored) and tick 22's (while they are)
PURR_TEST(box2d_ignore_snapshot_replay)
{
    enum { TICKS = 100, FIRST = 18 - 4, SECOND = 22 - 4 }; // From the 4th tick
    static uint64_t went[TICKS];
    purr_world w = {0}, saved[2] = {{0}};
    start(&w);
    tick_to(&w, 3);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
        if (i == FIRST) purr_world_copy(&saved[0], &w);
        if (i == SECOND) purr_world_copy(&saved[1], &w);
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == IGNORE_HASH);
    for (int round = 0; round < 6; round++) {
        const int from = round & 1, way = round >> 1; // way 0: kept; 1: nothing kept; 2: C's world made every tick
        b2t_keep(way != 1);
        purr_world b = {0};
        purr_world_copy(&b, &saved[from]);
        for (int i = (from ? SECOND : FIRST) + 1; i < TICKS; i++) {
            if (way == 2) b2t_forget();
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i + 4);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b2t_keep(true);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}
