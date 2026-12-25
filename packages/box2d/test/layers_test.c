// The game's own layer matrix (layers.purr, UseLayerMatrix: Unity's Physics2D.IgnoreLayerCollision as a game runs). A
// box at rest on the floor whose layer and the floor's are set not to meet parts from it in that tick's step and falls
// through; one set back while it's sunk in the floor touches it again and is pushed out; one asleep falls as one awake
// does; one on a layer past the rows the list has, whose pair with the floor never changes while the floor's row does,
// never parts from it nor touches it again; two boxes made anew while their layers don't meet still never meet; one asleep inside a block whose
// layer it meets again is woken and pushed out; a sensor never sees a body on a layer it doesn't meet, while another
// sees one; a layer set not to meet itself lets a box on it fall through another on it. A match set back to a snapshot
// from before layers are set apart, and from while they are, or whose C world is made again from the match's image
// before every tick, has the same hashes tick by tick. Native and web pin the same hashes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "layers.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

// The ticks layers_snapshot_replay hashes, from the 4th
#define LAYERS_HASH UINT64_C(0x78cc78cac6f6e7d7)

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Layers.tick < tick) {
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

// At rest on the floor until tick 20, when layers 8 and 0 are set not to meet: it parts from the floor in that tick's
// step, and is in it by tick 40, falling as it would through nothing (20 ticks at 10 m/s/s: 3.33 m/s)
PURR_TEST(box2d_layers_apart_falls_through)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 19);
    const Box2D_Body rested = body(&w, w.Layers.crate);
    say("the crate at rest", rested);
    PURR_CHECK(w.Layers.crateParted == 0 && rested.position.y > 0.49f && rested.position.y < 0.51f);
    tick_to(&w, 20);
    PURR_CHECK(w.Layers.crateParted == 1);
    tick_to(&w, 40);
    const Box2D_Body fallen = body(&w, w.Layers.crate);
    say("the crate at tick 40", fallen);
    PURR_CHECK(w.Layers.crateParted == 1 && fallen.position.y < 0 && fallen.velocity.y < -3.3f);
    purr_world_free(&w);
}

// Layers 9 and 0 apart at tick 20, it sinks into the floor; at 24, meeting again while it's in the floor, it touches the
// floor in that tick's step and is pushed back out onto it
PURR_TEST(box2d_layers_meet_again)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 19);
    const int touched = w.Layers.sunkTouched;
    PURR_CHECK(touched == 1 && w.Layers.sunkParted == 0);
    tick_to(&w, 23);
    const Box2D_Body sunk = body(&w, w.Layers.sunk);
    say("sunk at tick 23", sunk);
    PURR_CHECK(w.Layers.sunkParted == 1 && sunk.position.y < 0.49f);
    tick_to(&w, 24);
    PURR_CHECK(w.Layers.sunkTouched == touched + 1);
    tick_to(&w, 80);
    const Box2D_Body out = body(&w, w.Layers.sunk);
    say("out at tick 80", out);
    PURR_CHECK(out.position.y > 0.48f && out.position.y < 0.52f && w.Layers.sunkTouched == touched + 1);
    purr_world_free(&w);
}

// Asleep on the floor by tick 59; layers 10 and 0 apart at 60, its touch ends, which wakes it, and it falls as it would
// through nothing (10 ticks at 10 m/s/s: 1.67 m/s)
PURR_TEST(box2d_layers_apart_wakes)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 59);
    const Box2D_Body slept = body(&w, w.Layers.sleeper);
    say("the sleeper at tick 59", slept);
    PURR_CHECK(slept.asleep);
    tick_to(&w, 70);
    const Box2D_Body fell = body(&w, w.Layers.sleeper);
    say("the sleeper at tick 70", fell);
    PURR_CHECK(!fell.asleep && fell.position.y < 0.4f && fell.velocity.y < -1.6f);
    purr_world_free(&w);
}

// On layer 25, past the rows the game's list has (20 of them, to layer 19), so it meets every layer, and its pair with
// the floor's never changes while the floor's row does at ticks 20, 24 and 60: one touch from its first steps, never
// parted, still at rest at tick 80
PURR_TEST(box2d_layers_bystander_keeps_its_touch)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 80);
    const Box2D_Body still = body(&w, w.Layers.bystander);
    say("the bystander at tick 80", still);
    printf("    touched %d, parted %d\n", w.Layers.bystanderTouched, w.Layers.bystanderParted);
    PURR_CHECK(w.Layers.bystanderTouched == 1 && w.Layers.bystanderParted == 0);
    PURR_CHECK(still.position.y > 0.49f && still.position.y < 0.51f);
    purr_world_free(&w);
}

// Layers 18 and 19 apart from tick 1, its box and the stand's made larger at 3, two new shapes: it goes on falling
// through, as it would through nothing (29 ticks at 10 m/s/s: 4.83 m/s), where a shape that met the stand would be
// pushed out of it
PURR_TEST(box2d_layers_shapes_made_anew)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 30);
    const Box2D_Body grown = body(&w, w.Layers.grown);
    say("grown at tick 30", grown);
    PURR_CHECK(grown.position.y < -0.5f && grown.velocity.y < -4.8f);
    purr_world_free(&w);
}

// Spawned 0.4 m into a block, with no gravity, their layers apart from tick 1: asleep there by 49, still in it; meeting
// again at 50, it's woken, touches the block in that step, and is pushed out along x by 70
PURR_TEST(box2d_layers_meet_wakes_inside)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 49);
    const Box2D_Body slept = body(&w, w.Layers.inside);
    say("inside, asleep", slept);
    PURR_CHECK(slept.asleep && slept.position.x == 60);
    tick_to(&w, 50);
    PURR_CHECK(!body(&w, w.Layers.inside).asleep);
    tick_to(&w, 70);
    const Box2D_Body out = body(&w, w.Layers.inside);
    say("inside, at tick 70", out);
    PURR_CHECK(out.position.x < 59.65f);
    purr_world_free(&w);
}

// A box on a layer the sensor's doesn't meet falls through the sensor and the sensor never sees it; another, on a layer
// it meets, falls through one and is seen
PURR_TEST(box2d_layers_sensor)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 70);
    const Box2D_Body faller = body(&w, w.Layers.faller), faller2 = body(&w, w.Layers.faller2);
    say("the faller apart", faller);
    say("the other", faller2);
    printf("    sensed: %d and %d\n", w.Layers.fallerSensed, w.Layers.faller2Sensed);
    PURR_CHECK(faller.position.y < 1 && faller2.position.y < 1);
    PURR_CHECK(w.Layers.fallerSensed == 0 && w.Layers.faller2Sensed >= 1);
    purr_world_free(&w);
}

// Layer 17 set not to meet itself at tick 30: the box on it parts from its base, also on 17, and falls through
PURR_TEST(box2d_layers_apart_from_itself)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 29);
    PURR_CHECK(w.Layers.topParted == 0);
    tick_to(&w, 50);
    const Box2D_Body top = body(&w, w.Layers.top);
    say("the top at tick 50", top);
    PURR_CHECK(w.Layers.topParted == 1 && top.position.y < 0 && top.velocity.y < -3.3f);
    purr_world_free(&w);
}

// The same ticks from a snapshot: the same hashes, with what the package kept and without, and with C's world made
// again from the match's image before every tick. From tick 18's (before layers 8 and 9 are set apart from 0) and tick
// 22's (while they are)
PURR_TEST(box2d_layers_snapshot_replay)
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
    PURR_CHECK(sequence == LAYERS_HASH);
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
