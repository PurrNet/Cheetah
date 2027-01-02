#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/pack.h"
#include "purr_test.h"

// What animator_bridge.c reads of a layer and of the states under it (its layer_play and under_play), field by field
_Static_assert(sizeof(Animator_LayerPlay) == 92 && offsetof(Animator_LayerPlay, pacer) == 16 && offsetof(Animator_LayerPlay, next) == 20
    && offsetof(Animator_LayerPlay, nextPacer) == 36 && offsetof(Animator_LayerPlay, transition) == 40 && offsetof(Animator_LayerPlay, elapsed) == 48
    && offsetof(Animator_LayerPlay, held) == 56 && offsetof(Animator_LayerPlay, heldFrom) == 60 && offsetof(Animator_LayerPlay, heldWeight) == 76,
    "a layer has other fields: change animator_bridge.c's layer_play and layer_key with it");
_Static_assert(sizeof(Animator_Under) == 48 && offsetof(Animator_Under, pacer) == 20 && offsetof(Animator_Under, transition) == 24,
    "a state under a layer has other fields: change animator_bridge.c's under_play with it");

// The pack, as C (purr_add_game's --pack-c for HOST programs)
extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

// game.purr's parameters and states, by number
enum { SPEED, PUNCH, HURT, JUMP, MIRRORED, SCRUB, BLOCK, RELEASE, X, Y, A, B };
enum { MOVE, JAB, HIT, RISE, WAVE, SCRUBBED, BLOCKING, LEAN, TURN };

// A tick is 1/16 s, so every time below is exact in binary
static void init(purr_world *w)
{
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(w, 1.0f / 16.0f);
    purr_world_tick(w);
}

static void ticks(purr_world *w, int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

static void set(purr_world *w, int parameter, float value)
{
    w->Fixture.set = parameter;
    w->Fixture.value = value;
    purr_world_tick(w);
}

static int current(const purr_world *w) { return w->Fixture.current.state; }
static int next(const purr_world *w) { return w->Fixture.next.state; }

static int count(const purr_list l, int value)
{
    int n = 0;
    for (int32_t i = 0; i < purr_list_count(l); i++)
        if (*(const int32_t *)purr_list_at(l, i, sizeof(int32_t)) == value) n++;
    return n;
}

static float weight(const purr_world *w, int i)
{
    const float *v = purr_list_at(w->Fixture.weights, i, sizeof(float));
    return v ? *v : -1;
}

static int near(float a, float b) { return fabsf(a - b) < 1e-5f; }
static int close(float a, float b) { return fabsf(a - b) < 1e-4f; }

static int at(purr_float3 v, float x, float y, float z) { return near(v.x, x) && near(v.y, y) && near(v.z, z); }

PURR_TEST(animator_blend_tree_walks_and_its_root_moves)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(current(&w) == MOVE && next(&w) == -1);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 0) && at(w.Fixture.leftHand, -1, 1, 0) && at(w.Fixture.rightHand, 1, 1, 0));
    PURR_CHECK(at(w.Fixture.moved, 0, 0, 0));

    // Walking, a second: the root goes 1 forward and the step's event fires once, at half the loop
    set(&w, SPEED, 1);
    ticks(&w, 15);
    PURR_CHECK(at(w.Fixture.moved, 0, 0, 1));
    PURR_CHECK(count(w.Fixture.fired, 2) == 1);
    ticks(&w, 16);
    PURR_CHECK(at(w.Fixture.moved, 0, 0, 2));
    PURR_CHECK(count(w.Fixture.fired, 2) == 2);

    // Half way between idle and walk: half as fast
    set(&w, SPEED, 0.5f);
    ticks(&w, 15);
    PURR_CHECK(at(w.Fixture.moved, 0, 0, 2.5f));
    purr_world_free(&w);
}

enum playback_case { LAYER_ONLY, WALKING, EXIT_CYCLE };

static void playback_cost(enum playback_case mode)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, mode == EXIT_CYCLE ? 1.0f / 45.0f : 1.0f / 16.0f);
    w.Fixture.dance = mode == EXIT_CYCLE;
    purr_world_tick(&w);
    const int steps = 4096;
    if (!w.Fixture.dance) set(&w, SPEED, 1);
    if (mode != LAYER_ONLY) w.Fixture.benchPlayback = steps;
    else w.Fixture.benchSteps = steps;
    double best = 1e30;
    for (int i = 0; i < 12; i++) {
        const double start = (double)purr_time_now_ns();
        purr_world_tick(&w);
        const double ns = ((double)purr_time_now_ns() - start) / steps;
        if (ns < best) best = ns;
    }
    const char *name = mode == EXIT_CYCLE ? "exit cycle" : mode == WALKING ? "walking" : "playing layer";
    printf("[measured] %s: %.2f ns/step (best of 12 x 4096)\n", name, best);
    purr_world_free(&w);
}

PURR_TEST(animator_playback_cost)
{
    playback_cost(LAYER_ONLY);
    playback_cost(WALKING);
    playback_cost(EXIT_CYCLE);
}

// Jab ends halfway through a tick. Move takes the remaining 1/90 s at its own
// one-second length, and contributes that much travel at the new blend weight.
PURR_TEST(animator_exit_carries_root_motion)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 45.0f);
    set(&w, PUNCH, 1);
    set(&w, SPEED, 1);
    ticks(&w, 22);
    const float carry = 1.0f / 90.0f;
    PURR_CHECK(current(&w) == JAB && next(&w) == MOVE);
    PURR_CHECK(near(w.Fixture.next.normalizedTime, carry));
    PURR_CHECK(near(w.Fixture.moved.z, carry * (carry / 0.125f)));
    purr_world_free(&w);
}

// A CrossFade is a step on its way in its first, with what it goes to at its start. Any State starts after advancing the source.
PURR_TEST(animator_entry_events_at_45_hz)
{
    enum { CUT, CROSS_FADE, TIMED };
    static purr_world w;
    for (int mode = CUT; mode <= TIMED; mode++) {
        PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
        purr_world_init(&w, 1.0f / 45.0f);
        w.Fixture.stage = true;
        purr_world_tick(&w);
        PURR_CHECK(purr_list_count(w.Fixture.fired) == 0);
        if (mode == CROSS_FADE) {
            w.Fixture.play = 1;
            w.Fixture.fade = 0.2f;
        } else {
            w.Fixture.set = mode == CUT ? 1 : 0;
            w.Fixture.value = 1;
        }
        int seen = 0;
        for (int tick = 0; tick <= 65; tick++) {
            purr_world_tick(&w);
            const int step = tick, way = tick + (mode == CROSS_FADE);
            PURR_CHECK(w.Fixture.inTransition == (mode != CUT && way < 9));
            if (w.Fixture.inTransition) PURR_CHECK(near(w.Fixture.transition.normalizedTime, way / 9.0f));
            int expected[3], n = 0;
            if (mode != CUT && tick == 0) expected[n++] = 20;
            if (mode != CUT && tick == 3) expected[n++] = 21;
            if (tick == 0 || step == 45) {
                expected[n++] = 22;
                expected[n++] = 24;
            }
            if (step == 18 || step == 63) expected[n++] = 23;
            if (purr_list_count(w.Fixture.fired) != seen + n)
                fprintf(stderr, "mode %d tick +%d expected %d events, got %d\n", mode, tick, n,
                        purr_list_count(w.Fixture.fired) - seen);
            PURR_REQUIRE(purr_list_count(w.Fixture.fired) == seen + n);
            for (int i = 0; i < n; i++)
                PURR_CHECK(*(const int32_t *)purr_list_at(w.Fixture.fired, seen++, sizeof(int32_t)) == expected[i]);
        }
        purr_world_free(&w);
    }
}

// Glass March: 44.1 ticks per cycle. The last marker can fall before or on the exit tick.
PURR_TEST(animator_exit_events_at_45_hz)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 45.0f);
    w.Fixture.glass = true;
    ticks(&w, 1103); // 25 cycles and half a tick
    for (int kind = 10; kind <= 13; kind++) PURR_CHECK(count(w.Fixture.fired, kind) == 25);
    PURR_CHECK(current(&w) == 0 && purr_list_count(w.Fixture.entered) == 51);
    PURR_CHECK(close(w.Fixture.current.normalizedTime, 0.5f / (45 * 0.61f)));
    PURR_REQUIRE(purr_list_count(w.Fixture.fired) == 100);
    for (int i = 0; i < 100; i++)
        PURR_CHECK(*(const int32_t *)purr_list_at(w.Fixture.fired, i, sizeof(int32_t)) == 10 + i % 4);
    purr_world_free(&w);
}

// A state left by how far it has played has the events up to where it's left, without a blend and where one ends
PURR_TEST(animator_events_of_the_last_tick)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 60.0f);
    w.Fixture.atEnd = true;
    ticks(&w, 37); // 0.61 s
    PURR_CHECK(current(&w) == 1 && count(w.Fixture.fired, 10) == 1 && count(w.Fixture.fired, 11) == 1);
    ticks(&w, 18);
    PURR_CHECK(current(&w) == 1 && next(&w) == 0 && count(w.Fixture.fired, 12) == 1 && count(w.Fixture.fired, 13) == 0);
    ticks(&w, 4); // 0.367 s, as the blend ends
    PURR_CHECK(current(&w) == 0 && next(&w) == -1 && count(w.Fixture.fired, 13) == 1);
    PURR_CHECK(purr_list_count(w.Fixture.fired) == 4);
    purr_world_free(&w);
}

PURR_TEST(animator_exit_cycle_at_45_hz)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 45.0f);
    w.Fixture.dance = true;
    for (int tick = 1; tick <= 1620; tick++) {
        purr_world_tick(&w);
        const int exits = tick * 2 / 45;
        const float phase = (tick * 2 % 45) / 45.0f;
        const int blending = exits && phase < 0.2f;
        PURR_REQUIRE(purr_list_count(w.Fixture.entered) == exits + 1);
        PURR_REQUIRE(purr_list_count(w.Fixture.fired) == exits + (phase >= 0.5f));
        PURR_REQUIRE((blending ? next(&w) : current(&w)) == exits % 3);
        PURR_REQUIRE(close((blending ? w.Fixture.next : w.Fixture.current).normalizedTime, phase));
        if (blending) PURR_REQUIRE(close(w.Fixture.transition.normalizedTime, phase * 5));
        if (tick == 23) PURR_CHECK(close(w.Fixture.hand.z, phase * 2 * phase * 5));
    }
    PURR_CHECK(w.Fixture.posesDiffer == 0);
    purr_world_free(&w);
}

// At 60 Hz a second isn't an exact number of float steps. Each Step must still land on the
// tick when the displayed normalized time crosses the halfway point of its loop, exactly once.
PURR_TEST(animator_walk_crossings_at_60_hz)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 60.0f);
    const int loops = getenv("PURR_ANIMATOR_LONG") ? 600 : 70;
    int seen = 0, steps = 0, offset = 0;
    for (int tick = 0; tick < loops * 60; tick++) {
        set(&w, SPEED, 1);
        while (seen < purr_list_count(w.Fixture.fired)) {
            const int32_t *kind = purr_list_at(w.Fixture.fired, seen++, sizeof(int32_t));
            if (*kind == 2) {
                offset = tick - (29 + 60 * steps);
                PURR_CHECK(offset == 0);
                steps++;
            }
        }
        const float time = w.Fixture.current.normalizedTime;
        const int whole = (int)time;
        PURR_CHECK(steps == whole + (time - whole >= 0.5f));
    }
    PURR_CHECK(steps == loops);
    PURR_CHECK(w.Fixture.posesDiffer == 0);
    printf("[measured] Walk distance %.7f\n", w.Fixture.moved.z);
    PURR_CHECK(close(w.Fixture.moved.z, (float)loops));
    printf("[measured] Walk at 60 Hz: Step %d offset from an integer beat: %+d ticks\n", steps, offset);
    purr_world_free(&w);
}

PURR_TEST(animator_trigger_exit_time_and_events)
{
    static purr_world w;
    init(&w);
    set(&w, PUNCH, 1);
    PURR_CHECK(current(&w) == JAB && w.Fixture.attack);
    PURR_CHECK(near(w.Fixture.current.normalizedTime, 0) && near(w.Fixture.current.length, 0.5f));
    PURR_CHECK(count(w.Fixture.entered, JAB) == 1 && count(w.Fixture.left, MOVE) == 1);
    PURR_CHECK(purr_list_count(w.Fixture.fired) == 0);

    // A quarter second in, the hand is out and the hitbox's event fired, once, with its parameters
    ticks(&w, 4);
    PURR_CHECK(near(w.Fixture.current.normalizedTime, 0.5f));
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 1));
    PURR_CHECK(count(w.Fixture.fired, 1) == 1 && near(w.Fixture.firedFloat, 0.3f) && w.Fixture.firedInt == 7);

    // At its end it goes back to Move over 2 ticks, by its exit time; the trigger was used up
    ticks(&w, 4);
    PURR_CHECK(current(&w) == JAB && next(&w) == MOVE && w.Fixture.inTransition);
    PURR_CHECK(near(w.Fixture.transition.duration, 0.125f) && near(w.Fixture.transition.normalizedTime, 0));
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == JAB && next(&w) == MOVE && near(w.Fixture.transition.normalizedTime, 0.5f));
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == MOVE && next(&w) == -1 && !w.Fixture.inTransition && !w.Fixture.attack);
    ticks(&w, 8);
    PURR_CHECK(current(&w) == MOVE);
    PURR_CHECK(count(w.Fixture.fired, 1) == 1);
    PURR_CHECK(count(w.Fixture.left, JAB) == 1);
    purr_world_free(&w);
}

PURR_TEST(animator_any_state_and_exit)
{
    static purr_world w;
    init(&w);
    set(&w, HURT, 1);
    PURR_CHECK(current(&w) == MOVE && next(&w) == HIT && w.Fixture.transition.anyState);
    ticks(&w, 2);
    PURR_CHECK(current(&w) == HIT && next(&w) == -1);
    // Hurt again while hit: Any State doesn't go to Hit from Hit
    set(&w, HURT, 1);
    PURR_CHECK(current(&w) == HIT && next(&w) == -1);
    // Hit's end goes to Exit, which is the layer's Entry again: Move, at once
    ticks(&w, 1);
    PURR_CHECK(current(&w) == MOVE && next(&w) == -1);
    // ...and the trigger the second Hurt left takes it to Hit again from there, as Unity's would
    ticks(&w, 1);
    PURR_CHECK(current(&w) == MOVE && next(&w) == HIT);
    ticks(&w, 2);
    PURR_CHECK(current(&w) == HIT && next(&w) == -1);
    purr_world_free(&w);
}

// Into a sub-state machine through its Entry, and out through its Exit by the way its node goes on
PURR_TEST(animator_sub_state_machine)
{
    static purr_world w;
    init(&w);
    set(&w, JUMP, 1);
    PURR_CHECK(current(&w) == RISE);
    PURR_CHECK(at(w.Fixture.hand, 0, 2, 0));
    ticks(&w, 7);
    PURR_CHECK(current(&w) == RISE && near(w.Fixture.current.normalizedTime, 0.875f));
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == MOVE);
    PURR_CHECK(count(w.Fixture.entered, RISE) == 1 && count(w.Fixture.left, RISE) == 1);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 0));
    purr_world_free(&w);
}

PURR_TEST(animator_mirror)
{
    static purr_world w;
    init(&w);
    w.Fixture.play = WAVE;
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == WAVE);
    PURR_CHECK(at(w.Fixture.leftHand, -1, 2, 0) && at(w.Fixture.rightHand, 1, 1, 0) && at(w.Fixture.hand, 0, 1, 0));
    // Mirrored, the right hand waves instead
    set(&w, MIRRORED, 1);
    PURR_CHECK(at(w.Fixture.rightHand, 1, 2, 0) && at(w.Fixture.leftHand, -1, 1, 0) && at(w.Fixture.hand, 0, 1, 0));

    // Root motion mirrored: right becomes left, and the turn goes the other way
    w.Fixture.play = TURN;
    w.Fixture.moved = (purr_float3){0, 0, 0};
    w.Fixture.turned = (purr_quaternion){{0, 0, 0, 1}};
    ticks(&w, 17); // (the first shows its start)
    PURR_CHECK(current(&w) == TURN);
    const float half = sqrtf(0.5f);
    PURR_CHECK(close(w.Fixture.moved.x, -1) && close(w.Fixture.moved.y, 0) && close(w.Fixture.moved.z, 0));
    PURR_CHECK(close(w.Fixture.turned.value.y, -half) && close(w.Fixture.turned.value.w, half));
    // Past its end, a clip that doesn't loop moves no more
    ticks(&w, 4);
    PURR_CHECK(close(w.Fixture.moved.x, -1) && close(w.Fixture.turned.value.y, -half));

    set(&w, MIRRORED, 0);
    w.Fixture.play = TURN;
    w.Fixture.moved = (purr_float3){0, 0, 0};
    w.Fixture.turned = (purr_quaternion){{0, 0, 0, 1}};
    ticks(&w, 17);
    PURR_CHECK(close(w.Fixture.moved.x, 1) && close(w.Fixture.moved.z, 0));
    PURR_CHECK(close(w.Fixture.turned.value.y, half) && close(w.Fixture.turned.value.w, half));
    PURR_CHECK(w.Fixture.posesDiffer == 0);
    purr_world_free(&w);
}

// A synced layer plays its own motion for the base layer's state, on the bones its mask has, by its weight
PURR_TEST(animator_synced_layer_and_mask)
{
    static purr_world w;
    init(&w);
    w.Fixture.weightLayer = 1;
    w.Fixture.weight = 1;
    purr_world_tick(&w);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, -1) && at(w.Fixture.leftHand, -1, 1, 0));
    w.Fixture.weightLayer = 1;
    w.Fixture.weight = 0.5f;
    purr_world_tick(&w);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, -0.5f));
    // Where it has no motion for the state, the base layer's shows
    set(&w, PUNCH, 1);
    ticks(&w, 4);
    PURR_CHECK(current(&w) == JAB && at(w.Fixture.hand, 0, 1, 1));
    PURR_CHECK(w.Fixture.posesDiffer == 0);
    purr_world_free(&w);
}

// An additive layer adds how far its clip is from its first frame
PURR_TEST(animator_additive_layer)
{
    static purr_world w;
    init(&w);
    w.Fixture.weightLayer = 2;
    w.Fixture.weight = 1;
    ticks(&w, 4);
    PURR_CHECK(at(w.Fixture.hand, 0.5f, 1, 0) && at(w.Fixture.leftHand, -1, 1, 0));
    w.Fixture.weightLayer = 2;
    w.Fixture.weight = 0.5f;
    purr_world_tick(&w);
    PURR_CHECK(at(w.Fixture.hand, 0.25f, 1, 0));
    // On another pose: the jab's hand, half right of it
    set(&w, PUNCH, 1);
    ticks(&w, 4);
    PURR_CHECK(at(w.Fixture.hand, 0.25f, 1, 1));
    PURR_CHECK(w.Fixture.posesDiffer == 0);
    purr_world_free(&w);
}

// A state's time can be a parameter's (Motion Time)
PURR_TEST(animator_motion_time)
{
    static purr_world w;
    init(&w);
    w.Fixture.set = SCRUB;
    w.Fixture.value = 0.5f;
    w.Fixture.play = SCRUBBED;
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == SCRUBBED && near(w.Fixture.current.normalizedTime, 0.5f));
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 1));
    ticks(&w, 3);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 1));
    set(&w, SCRUB, 0.25f);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 0.5f));
    purr_world_free(&w);
}

static void damp(purr_world *w, float value, float dampTime, float deltaTime)
{
    w->Fixture.damped = true;
    w->Fixture.dampTime = dampTime;
    w->Fixture.deltaTime = deltaTime;
    set(w, SPEED, value);
    w->Fixture.damped = false;
}

// SetFloat with a damp time, as Unity's: each value is the one Unity 6000.3.29f1's Animator gave for the same calls,
// to the bit (GetFloat after each SetFloat("X", value, dampTime, deltaTime))
PURR_TEST(animator_damped_value_is_unitys)
{
    static purr_world w;
    init(&w);
    static const float toward_one[] = {0.166666657f, 0.305555522f, 0.421296269f, 0.5177469f, 0.5981224f, 0.665102f,
                                       0.720918357f, 0.767432f};
    for (int i = 0; i < 8; i++) {
        damp(&w, 1, 0.5f, 0.1f);
        PURR_CHECK(w.Fixture.speed == toward_one[i]);
    }
    static const float back[] = {0.639526665f, 0.5329389f, 0.444115758f, 0.370096475f, 0.308413744f, 0.257011443f};
    for (int i = 0; i < 6; i++) {
        damp(&w, 0, 0.5f, 0.1f);
        PURR_CHECK(w.Fixture.speed == back[i]);
    }
    // No damp time: the value at once; a step longer than the damp time; a step of nothing
    damp(&w, 5, 0, 0.1f);
    PURR_CHECK(w.Fixture.speed == 5);
    static const float down[] = {1.42857146f, 0.4081633f, 0.1166181f};
    for (int i = 0; i < 3; i++) {
        damp(&w, 0, 0.2f, 0.5f);
        PURR_CHECK(w.Fixture.speed == down[i]);
    }
    damp(&w, 1, 0.5f, 0);
    PURR_CHECK(w.Fixture.speed == 0.1166181f);
    // A tick's step: nothing is kept between calls but the value
    set(&w, SPEED, 0);
    static const float tick[] = {0.0322580673f, 0.06347555f, 0.0936860144f, 0.122921951f};
    for (int i = 0; i < 4; i++) {
        damp(&w, 1, 0.5f, 1.0f / 60.0f);
        PURR_CHECK(w.Fixture.speed == tick[i]);
    }
    purr_world_free(&w);
}

PURR_TEST(animator_one_second_fade_at_60_hz)
{
    static purr_world w;
    PURR_REQUIRE(purr_assets_load(purr_game_pack, purr_game_pack_size));
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    w.Fixture.play = JAB;
    w.Fixture.fade = 1.0f;
    w.Fixture.fixedTime = true;
    ticks(&w, 15);
    PURR_CHECK(near(w.Fixture.next.normalizedTime, 14.0f / 30));
    PURR_CHECK(near(w.Fixture.transition.normalizedTime, 0.25f));
    PURR_CHECK(count(w.Fixture.fired, 1) == 0);
    ticks(&w, 1);
    PURR_CHECK(near(w.Fixture.next.normalizedTime, 0.5f));
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 16.0f / 60));
    PURR_CHECK(count(w.Fixture.fired, 1) == 1);
    ticks(&w, 43);
    PURR_CHECK(current(&w) == MOVE && next(&w) == JAB);
    PURR_CHECK(near(w.Fixture.transition.normalizedTime, 59.0f / 60.0f));
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == JAB && !w.Fixture.inTransition);
    PURR_CHECK(near(w.Fixture.current.normalizedTime, 59.0f / 30));
    purr_world_free(&w);
}

PURR_TEST(animator_play_and_cross_fade)
{
    static purr_world w;
    init(&w);
    // A quarter second into Jab, from Move
    w.Fixture.play = JAB;
    w.Fixture.fade = 0.25f;
    w.Fixture.fixedTime = true;
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == MOVE && next(&w) == JAB && w.Fixture.inTransition);
    PURR_CHECK(near(w.Fixture.transition.normalizedTime, 0.25f) && w.Fixture.transition.transition == -1);
    PURR_CHECK(w.Fixture.next.normalizedTime == 0); // (it shows its start)
    ticks(&w, 3);
    PURR_CHECK(current(&w) == JAB && next(&w) == -1 && near(w.Fixture.current.normalizedTime, 0.375f));
    ticks(&w, 1);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 1) && count(w.Fixture.fired, 1) == 1);

    // Played at a time: there for a tick, and on from there
    w.Fixture.play = JAB;
    w.Fixture.fade = 0;
    w.Fixture.playTime = 0.25f;
    purr_world_tick(&w);
    PURR_CHECK(current(&w) == JAB && w.Fixture.current.normalizedTime == 0.25f);
    ticks(&w, 1);
    PURR_CHECK(near(w.Fixture.current.normalizedTime, 0.375f) && count(w.Fixture.fired, 1) == 1);
    purr_world_tick(&w);
    PURR_CHECK(count(w.Fixture.fired, 1) == 2);
    purr_world_free(&w);
}

// A transition its destination's own interrupts: what showed is held, and the new one goes from there
PURR_TEST(animator_interruption)
{
    static purr_world w;
    init(&w);
    set(&w, BLOCK, 1);
    PURR_CHECK(current(&w) == MOVE && next(&w) == BLOCKING);
    ticks(&w, 2);
    set(&w, RELEASE, 1);
    PURR_CHECK(current(&w) == BLOCKING && next(&w) == MOVE);
    // Move was entered as the match began, and again now
    PURR_CHECK(count(w.Fixture.left, MOVE) == 1 && count(w.Fixture.entered, MOVE) == 2);
    // What shows: Move and Block as they were, 3/8 of the way, going to Move
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 0.5f * 0.375f));
    ticks(&w, 4);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 0.5f * 0.375f * 0.5f));
    ticks(&w, 4);
    PURR_CHECK(current(&w) == MOVE && next(&w) == -1);
    PURR_CHECK(count(w.Fixture.left, BLOCKING) == 1);
    PURR_CHECK(at(w.Fixture.hand, 0, 1, 0));
    purr_world_free(&w);
}

static void probe(purr_world *w, int motion)
{
    w->Fixture.probe = motion;
    purr_world_tick(w);
}

PURR_TEST(animator_blend_tree_weights)
{
    static purr_world w;
    init(&w);
    set(&w, SPEED, 0.25f);
    probe(&w, 0);
    PURR_CHECK(near(weight(&w, 0), 0.75f) && near(weight(&w, 1), 0.25f));

    // 2D, cartesian and directional
    set(&w, X, 0.5f);
    probe(&w, 10);
    PURR_CHECK(near(weight(&w, 0), 0.5f) && near(weight(&w, 1), 0.5f) && near(weight(&w, 2), 0));
    probe(&w, 12);
    PURR_CHECK(near(weight(&w, 0), 0.5f) && near(weight(&w, 1), 0.5f) && near(weight(&w, 2), 0) && near(weight(&w, 3), 0));
    set(&w, X, 1);
    probe(&w, 12);
    PURR_CHECK(near(weight(&w, 1), 1) && near(weight(&w, 0), 0));
    set(&w, X, 0);
    set(&w, Y, 1);
    probe(&w, 10);
    PURR_CHECK(near(weight(&w, 2), 1) && near(weight(&w, 0), 0));

    // Direct: each child its own parameter's weight, made to add up to 1 where it says
    set(&w, A, 0.5f);
    set(&w, B, 0.25f);
    probe(&w, 11);
    PURR_CHECK(near(weight(&w, 0), 0.5f) && near(weight(&w, 1), 0.25f));
    probe(&w, 13);
    PURR_CHECK(near(weight(&w, 0), 2.0f / 3.0f) && near(weight(&w, 1), 1.0f / 3.0f));
    purr_world_free(&w);
}

// The same inputs give the same world, bit for bit
PURR_TEST(animator_same_inputs_same_world)
{
    static purr_world a, b;
    init(&a);
    init(&b);
    for (int i = 0; i < 96; i++) {
        const int parameter = i % 13 == 0 ? PUNCH : i % 7 == 0 ? SPEED : i % 29 == 0 ? HURT : i % 11 == 0 ? BLOCK
            : i % 17 == 0 ? RELEASE : i % 23 == 0 ? JUMP : -1;
        a.Fixture.set = b.Fixture.set = parameter;
        a.Fixture.value = b.Fixture.value = parameter == SPEED ? (float)(i % 5) / 4.0f : 1;
        a.Fixture.weightLayer = b.Fixture.weightLayer = i % 19 == 0 ? 1 + i % 2 : -1;
        a.Fixture.weight = b.Fixture.weight = 0.75f;
        purr_world_tick(&a);
        purr_world_tick(&b);
    }
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(memcmp(&a.Fixture.hand, &b.Fixture.hand, sizeof a.Fixture.hand) == 0);
    // What a host shows (Poses, every bone at once) is each bone's LocalPose, bit for bit, in every tick of it
    PURR_CHECK(a.Fixture.posesDiffer == 0);
    purr_world_free(&a);
    purr_world_free(&b);
}

// What a frame's pose costs: the view works out every bone of a fighter (Poses, as its Show does), here the rig's 60
// bones in a blend of two clips that move them all, timed as ticks that do it 100 times and ticks that don't
PURR_TEST(animator_pose_cost)
{
    static purr_world w;
    init(&w);
    double without = 1e30, with = 1e30;
    for (int run = 0; run < 20; run++) {
        w.Fixture.bench = 0;
        double start = (double)purr_time_now_ns() * 1e-9;
        purr_world_tick(&w);
        double took = (double)purr_time_now_ns() * 1e-9 - start;
        if (took < without) without = took;
        w.Fixture.bench = 100;
        start = (double)purr_time_now_ns() * 1e-9;
        purr_world_tick(&w);
        took = (double)purr_time_now_ns() * 1e-9 - start;
        if (took < with) with = took;
    }
    PURR_CHECK(w.Fixture.benchBones == 60);
    const double one = (with - without) / 100;
    printf("[measured] a pose of 60 bones in a blend of two clips: %.1f us; 8 fighters a frame: %.1f us (the least of 20 ticks)\n",
        one * 1e6, 8 * one * 1e6);
    PURR_CHECK(one > 0);
    purr_world_free(&w);
}

// ---------------------------------------------------------------------------
// IK, on the Body: a humanoid at its rest, its left hip at (-0.1, 1, 0) and legs of two half meters

static int within(purr_float3 v, purr_float3 at, float limit)
{
    return fabsf(v.x - at.x) < limit && fabsf(v.y - at.y) < limit && fabsf(v.z - at.z) < limit;
}

static float distance(purr_float3 a, purr_float3 b)
{
    return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
}

static void reach(purr_world *w, float x, float y, float z, float weight)
{
    w->Reach.goal = true;
    w->Reach.target = (purr_float3){x, y, z};
    w->Reach.weight = weight;
    purr_world_tick(w);
}

PURR_TEST(animator_ik_foot_reaches_a_raised_target)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(at(w.Reach.foot, -0.1f, 0, 0) && at(w.Reach.knee, -0.1f, 0.5f, 0));
    const purr_float3 target = {-0.1f, 0.3f, 0.2f};
    reach(&w, target.x, target.y, target.z, 1);
    printf("    the foot at (%g, %g, %g) for (%g, %g, %g), the knee at (%g, %g, %g)\n", (double)w.Reach.foot.x,
           (double)w.Reach.foot.y, (double)w.Reach.foot.z, (double)target.x, (double)target.y, (double)target.z,
           (double)w.Reach.knee.x, (double)w.Reach.knee.y, (double)w.Reach.knee.z);
    PURR_CHECK(within(w.Reach.foot, target, 1e-4f));
    // The bones keep their lengths, the hip where it was; a straight leg's knee bends forward
    PURR_CHECK(at(w.Reach.hip, -0.1f, 1, 0));
    PURR_CHECK(close(distance(w.Reach.hip, w.Reach.knee), 0.5f) && close(distance(w.Reach.knee, w.Reach.foot), 0.5f));
    PURR_CHECK(w.Reach.knee.z > 0.1f);

    // The foot turned to its goal's rotation as well
    const float half = 0.15f;
    w.Reach.rotation = (purr_quaternion){{sinf(half), 0, 0, cosf(half)}};
    w.Reach.rotationWeight = 1;
    purr_world_tick(&w);
    const purr_float4 q = w.Reach.footRotation.value;
    PURR_CHECK(fabsf(q.x - sinf(half)) < 1e-4f && fabsf(q.y) < 1e-4f && fabsf(q.z) < 1e-4f && fabsf(q.w - cosf(half)) < 1e-4f);
    PURR_CHECK(within(w.Reach.foot, target, 1e-4f));

    // A rig that isn't a humanoid's: the goal names the foot, and its parent and grandparent bend, the same
    const purr_float3 humanoid = w.Reach.knee;
    w.Reach.generic = true;
    purr_world_tick(&w);
    PURR_CHECK(memcmp(&humanoid, &w.Reach.knee, sizeof humanoid) == 0 && within(w.Reach.foot, target, 1e-4f));
    purr_world_free(&w);
}

// A tick's goals are its own: set after the step, the pose read after them in the tick is solved; a tick that sets
// none has none
PURR_TEST(animator_ik_goals_are_a_ticks)
{
    static purr_world w;
    init(&w);
    const purr_float3 target = {-0.1f, 0.3f, 0.2f};
    reach(&w, target.x, target.y, target.z, 1);
    PURR_CHECK(within(w.Reach.foot, target, 1e-4f));
    w.Reach.goal = false;
    purr_world_tick(&w);
    PURR_CHECK(at(w.Reach.foot, -0.1f, 0, 0));
    w.Reach.late = true;
    reach(&w, target.x, target.y, target.z, 1);
    PURR_CHECK(within(w.Reach.foot, target, 1e-4f));
    w.Reach.goal = false;
    purr_world_tick(&w);
    PURR_CHECK(at(w.Reach.foot, -0.1f, 0, 0));
    purr_world_free(&w);
}

PURR_TEST(animator_ik_unreachable_target_fully_extends_towards_it)
{
    static purr_world w;
    init(&w);
    reach(&w, -0.1f, -1.5f, 1, 1);
    // From the hip, 2.5 down and 1 forward: the leg straight along that way, its length of 1
    const float length = sqrtf(2.5f * 2.5f + 1);
    const purr_float3 way = {0, -2.5f / length, 1 / length};
    PURR_CHECK(within(w.Reach.foot, (purr_float3){-0.1f, 1 + way.y, way.z}, 1e-4f));
    PURR_CHECK(within(w.Reach.knee, (purr_float3){-0.1f, 1 + 0.5f * way.y, 0.5f * way.z}, 1e-4f));

    // At the hip itself, and with the hint on the leg's line: nothing is a NaN, the bones keep their lengths
    w.Reach.hint = (purr_float3){-0.1f, 0.5f, 0};
    w.Reach.hintWeight = 1;
    reach(&w, -0.1f, 1, 0, 1);
    PURR_CHECK(w.Reach.foot.x == w.Reach.foot.x && w.Reach.knee.y == w.Reach.knee.y);
    PURR_CHECK(close(distance(w.Reach.hip, w.Reach.knee), 0.5f) && close(distance(w.Reach.knee, w.Reach.foot), 0.5f));
    PURR_CHECK(close(distance(w.Reach.hip, w.Reach.foot), 0));
    reach(&w, -0.1f, 0.4f, 0, 1);
    PURR_CHECK(within(w.Reach.foot, (purr_float3){-0.1f, 0.4f, 0}, 1e-4f));
    purr_world_free(&w);
}

PURR_TEST(animator_ik_hint_chooses_the_knees_side)
{
    static purr_world w;
    init(&w);
    // 0.6 below the hip: the knee 0.3 down the way and 0.4 to a side
    w.Reach.hintWeight = 1;
    w.Reach.hint = (purr_float3){-0.1f, 0.5f, 1};
    reach(&w, -0.1f, 0.4f, 0, 1);
    PURR_CHECK(within(w.Reach.knee, (purr_float3){-0.1f, 0.7f, 0.4f}, 1e-4f) && within(w.Reach.foot, (purr_float3){-0.1f, 0.4f, 0}, 1e-4f));
    w.Reach.hint = (purr_float3){-0.1f, 0.5f, -1};
    reach(&w, -0.1f, 0.4f, 0, 1);
    PURR_CHECK(within(w.Reach.knee, (purr_float3){-0.1f, 0.7f, -0.4f}, 1e-4f) && within(w.Reach.foot, (purr_float3){-0.1f, 0.4f, 0}, 1e-4f));
    w.Reach.hint = (purr_float3){2, 0.5f, 0};
    reach(&w, -0.1f, 0.4f, 0, 1);
    PURR_CHECK(within(w.Reach.knee, (purr_float3){0.3f, 0.7f, 0}, 1e-4f));
    // Half the hint's weight: half the way round from forward to the side
    w.Reach.hintWeight = 0.5f;
    reach(&w, -0.1f, 0.4f, 0, 1);
    const float side = 0.4f * sqrtf(0.5f);
    PURR_CHECK(within(w.Reach.knee, (purr_float3){-0.1f + side, 0.7f, side}, 1e-4f));
    purr_world_free(&w);
}

PURR_TEST(animator_ik_half_weight_blends)
{
    static purr_world w;
    init(&w);
    reach(&w, -0.1f, 0.3f, 0.2f, 0.5f);
    PURR_CHECK(within(w.Reach.foot, (purr_float3){-0.1f, 0.15f, 0.1f}, 1e-4f));
    purr_world_free(&w);
}

PURR_TEST(animator_ik_look_at_turns_the_head)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(at(w.Reach.facing, 0, 0, 1));
    // The head at (0, 1.7, 0): to look at (1, 1.7, 1) it faces half way between x and z
    w.Reach.look = true;
    w.Reach.lookAt = (purr_float3){1, 1.7f, 1};
    w.Reach.lookWeight = 1;
    purr_world_tick(&w);
    const float h = sqrtf(0.5f);
    PURR_CHECK(within(w.Reach.facing, (purr_float3){h, 0, h}, 1e-4f));
    // The body turning half of it, the head the rest: the head faces it all the same, the chest where it was
    w.Reach.lookBody = 1;
    purr_world_tick(&w);
    PURR_CHECK(within(w.Reach.facing, (purr_float3){h, 0, h}, 1e-4f) && within(w.Reach.chest, (purr_float3){0, 1.4f, 0}, 1e-4f));
    w.Reach.lookBody = 0;
    // Behind it, 135 degrees round: clamped at half (a quarter turn), the head faces the side
    w.Reach.lookAt = (purr_float3){-1, 1.7f, -1};
    w.Reach.lookClamp = 0.5f;
    purr_world_tick(&w);
    PURR_CHECK(within(w.Reach.facing, (purr_float3){-1, 0, 0}, 1e-4f));
    // Weight half: half the turn
    w.Reach.lookClamp = 0;
    w.Reach.lookAt = (purr_float3){1, 1.7f, 0};
    w.Reach.lookWeight = 0.5f;
    purr_world_tick(&w);
    PURR_CHECK(within(w.Reach.facing, (purr_float3){h, 0, h}, 1e-4f));
    purr_world_free(&w);
}

// The Rig's pose as a tick left it. A world's lists are read through the heap of the world last ticked, so each is
// copied out right after its world's tick.
typedef struct rig_pose {
    int32_t count;
    Animator_BonePose pose[64], model[64], local[64];
} rig_pose;

static void take(const purr_world *w, rig_pose *out)
{
    memset(out, 0, sizeof *out);
    const purr_list lists[3] = {w->Reach.rigPose, w->Reach.rigModel, w->Reach.rigLocal};
    Animator_BonePose *into[3] = {out->pose, out->model, out->local};
    out->count = purr_list_count(lists[0]);
    if (out->count > 64) out->count = 64;
    for (int k = 0; k < 3; k++)
        for (int32_t i = 0; i < out->count; i++) {
            const Animator_BonePose *p = purr_list_at(lists[k], i, sizeof(Animator_BonePose));
            if (p) into[k][i] = *p;
        }
}

static int same_poses(const Animator_BonePose *a, const Animator_BonePose *b, int32_t count)
{
    return count > 0 && memcmp(a, b, (size_t)count * sizeof *a) == 0;
}

// A goal and a look whose weights are 0 are no IK: every bone of an animated pose the same bits as with none
PURR_TEST(animator_ik_weight_zero_is_the_same_bits)
{
    static purr_world a, b;
    static rig_pose pa, pb;
    init(&a);
    init(&b);
    a.Reach.rig = true;
    a.Reach.rigWeight = 0;
    for (int i = 0; i < 7; i++) {
        purr_world_tick(&a);
        take(&a, &pa);
        purr_world_tick(&b);
        take(&b, &pb);
        PURR_CHECK(pa.count == 60 && pb.count == 60);
        PURR_CHECK(same_poses(pa.pose, pb.pose, 60) && same_poses(pa.model, pb.model, 60) && same_poses(pa.local, pb.local, 60));
    }
    // ...while the goals are the match's: its hash has them
    PURR_CHECK(purr_world_hash(&a) != purr_world_hash(&b));
    // At a weight, the pose moves, and Poses and LocalPose agree on it bit for bit
    a.Reach.rigWeight = 1;
    purr_world_tick(&a);
    take(&a, &pa);
    purr_world_tick(&b);
    take(&b, &pb);
    PURR_CHECK(!same_poses(pa.pose, pb.pose, 60) && !same_poses(pa.model, pb.model, 60));
    PURR_CHECK(same_poses(pa.pose, pa.local, 60));
    purr_world_free(&a);
    purr_world_free(&b);
}

static void wander(purr_world *w, int i)
{
    w->Reach.goal = i % 5 != 0;
    w->Reach.target = (purr_float3){-0.1f + 0.05f * (float)(i % 3), 0.2f + 0.1f * (float)(i % 4), 0.1f * (float)(i % 7)};
    w->Reach.weight = (float)(i % 4) / 3.0f;
    w->Reach.hint = (purr_float3){(float)(i % 2), 0.5f, 1};
    w->Reach.hintWeight = 0.5f;
    w->Reach.look = i % 3 == 0;
    w->Reach.lookAt = (purr_float3){(float)(i % 5) - 2, 1.7f, 1};
    w->Reach.lookWeight = 0.75f;
    w->Reach.rig = i % 2 == 0;
    w->Reach.rigWeight = 0.5f;
}

// The same goals give the same world, and a world rolled back and played again with them is the same world
PURR_TEST(animator_ik_same_inputs_same_world)
{
    static purr_world a, b, saved;
    static rig_pose pa, pb;
    init(&a);
    init(&b);
    for (int i = 0; i < 24; i++) {
        wander(&a, i);
        wander(&b, i);
        purr_world_tick(&a);
        take(&a, &pa);
        purr_world_tick(&b);
        take(&b, &pb);
        if (i == 11) purr_world_copy(&saved, &a);
    }
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b));
    PURR_CHECK(memcmp(&a.Reach.knee, &b.Reach.knee, sizeof a.Reach.knee) == 0);
    PURR_CHECK(same_poses(pa.pose, pb.pose, 60));
    uint32_t knee[3];
    memcpy(knee, &a.Reach.knee, sizeof knee);
    printf("    the knee's bits after 24 ticks: %08x %08x %08x\n", knee[0], knee[1], knee[2]);
    // Hash every bone of the 60-bone Humanoid (local, model, Poses) to pin bit-identity across optimizations
    uint64_t rig_hash = purr_hash_more(0, pa.pose, (size_t)pa.count * sizeof pa.pose[0]);
    rig_hash = purr_hash_more(rig_hash, pa.model, (size_t)pa.count * sizeof pa.model[0]);
    rig_hash = purr_hash_more(rig_hash, pa.local, (size_t)pa.count * sizeof pa.local[0]);
    printf("    the 60-bone IK pose hash: %016llx\n", (unsigned long long)rig_hash);
    PURR_CHECK(rig_hash == UINT64_C(0xef9b8d9eeba8f48d));
    PURR_CHECK(same_poses(pa.pose, pa.local, 60));
    for (int i = 12; i < 24; i++) {
        wander(&saved, i);
        purr_world_tick(&saved);
    }
    PURR_CHECK(purr_world_hash(&saved) == purr_world_hash(&a));
    PURR_CHECK(memcmp(&saved.Reach.knee, &a.Reach.knee, sizeof a.Reach.knee) == 0);
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&saved);
}

// A view's goal moves what this machine shows, and nothing of the match's
PURR_TEST(animator_ik_view_only_goals_leave_the_match_be)
{
    static purr_world w, twin;
    static purr_local local;
    static purr_views views;
    init(&w);
    init(&twin);
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(within(local.Shows.foot, (purr_float3){0.1f, 0, 0}, 1e-5f));
    const uint64_t before = purr_world_hash(&w);
    PURR_CHECK(before == purr_world_hash(&twin));

    // Set before Shown in the frame ([Before(Animator.Shown)]): shown in that frame
    const purr_float3 target = {0.1f, 0.3f, 0.2f};
    local.Shows.goal = true;
    local.Shows.target = target;
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(within(local.Shows.foot, target, 1e-4f));
    PURR_CHECK(purr_world_hash(&w) == before);
    // Ticks after: the match's world is the twin's, which showed nothing
    for (int i = 0; i < 4; i++) {
        purr_world_tick(&w);
        purr_world_tick(&twin);
        purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&twin));
    PURR_CHECK(within(local.Shows.foot, target, 1e-4f));
    // A frame that sets none shows none: a frame's goals are its own
    local.Shows.goal = false;
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(within(local.Shows.foot, (purr_float3){0.1f, 0, 0}, 1e-5f));
    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&twin);
}

// What IK costs: the Humanoid's 60 bones in a blend of two clips, with four limbs' goals (position, rotation and
// hint) and a look (body, head and eyes), against the same pose with none
PURR_TEST(animator_ik_cost)
{
    static purr_world w;
    init(&w);
    // Ticks that work the pose out 100 times and ticks that don't, with goals and without
    double least[4] = {1e30, 1e30, 1e30, 1e30};
    for (int run = 0; run < 20; run++) {
        for (int k = 0; k < 4; k++) {
            w.Reach.rig = k >= 2;
            w.Reach.rigWeight = 1;
            w.Fixture.humanBench = k % 2 ? 100 : 0;
            double start = (double)purr_time_now_ns() * 1e-9;
            purr_world_tick(&w);
            double took = (double)purr_time_now_ns() * 1e-9 - start;
            if (took < least[k]) least[k] = took;
        }
    }
    const double pose = (least[1] - least[0]) / 100, ik = (least[3] - least[2]) / 100;
    printf("[measured] a pose of 60 bones with 4 limb goals and a look: %.1f us, %.1f us of it IK (%.1f us without); "
           "8 fighters a frame: %.1f us (the least of 20 ticks)\n",
           ik * 1e6, (ik - pose) * 1e6, pose * 1e6, 8 * ik * 1e6);
    PURR_CHECK(ik > 0 && pose > 0);
    purr_world_free(&w);
}

// What 10 bone-collider ModelPose calls on the 60-bone Humanoid with IK cost in one tick
PURR_TEST(animator_ik_bones_cost)
{
    static purr_world w;
    init(&w);
    double least[2] = {1e30, 1e30};
    for (int run = 0; run < 20; run++) {
        for (int k = 0; k < 2; k++) {
            w.Reach.rig = true;
            w.Reach.rigWeight = 1;
            w.Fixture.bonesBench = k ? 50 : 0;
            double start = (double)purr_time_now_ns() * 1e-9;
            purr_world_tick(&w);
            double took = (double)purr_time_now_ns() * 1e-9 - start;
            if (took < least[k]) least[k] = took;
        }
    }
    const double one = (least[1] - least[0]) / 50;
    printf("[measured] 10 bone ModelPose calls on 60 bones with IK: %.1f us; 8 fighters a frame: %.1f us (the least of 20 ticks)\n",
        one * 1e6, 8 * one * 1e6);
    PURR_CHECK(one > 0);
    purr_world_free(&w);
}

// Pose cache: mid-tick IK and parameter mutations miss immediately, and rollback restores bit-identical poses
PURR_TEST(animator_pose_cache_rollback_and_mutation)
{
    static purr_world w, saved, replay;
    static rig_pose p_orig, p_after, p_replayed;
    init(&w);
    w.Reach.rig = true;
    w.Reach.rigWeight = 1;
    for (int i = 0; i < 4; i++) purr_world_tick(&w);
    purr_world_copy(&saved, &w);
    // Tick once more and record original tick-5 pose
    purr_world_tick(&w);
    take(&w, &p_orig);
    PURR_CHECK(p_orig.count == 60 && same_poses(p_orig.pose, p_orig.local, 60));
    // Advance 6 more ticks to populate the cache with later poses, then mutate mid-tick
    w.Reach.mutateMidTick = true;
    for (int i = 0; i < 6; i++) purr_world_tick(&w);
    PURR_CHECK(w.Reach.cacheMismatch == 0);
    PURR_CHECK(!within(w.Reach.midBefore, w.Reach.midAfterIK, 1e-3f));
    take(&w, &p_after);
    PURR_CHECK(!same_poses(p_orig.model, p_after.model, 60));
    // Roll back to tick 4 and tick once: cached poses from ticks 5..10 must never bleed into tick 5
    purr_world_copy(&replay, &saved);
    purr_world_tick(&replay);
    take(&replay, &p_replayed);
    PURR_CHECK(same_poses(p_orig.pose, p_replayed.pose, 60));
    PURR_CHECK(same_poses(p_orig.model, p_replayed.model, 60));
    PURR_CHECK(same_poses(p_orig.local, p_replayed.local, 60));
    purr_world_free(&w);
    purr_world_free(&saved);
    purr_world_free(&replay);
}

// animator_bridge.c, called as the package calls it
typedef struct sampled {
    purr_float3 position;
    purr_quaternion rotation;
    purr_float3 scale;
} sampled;
sampled animator_sample(const uint8_t *samples, int32_t size, int32_t tracks, int32_t frames, int32_t track, float frame);
sampled animator_root(const uint8_t *samples, int32_t size, int32_t tracks, int32_t frames, float frame);

// A clip of one track and two frames, the position going 0 to 2 in x, with root motion going 0 to 4 in z
static int32_t one_track(uint8_t *bytes)
{
    const float floats[] = {0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 0, 0, 0, 0, 0, 1, 1, 1, 1,
        0, 0, 0, 0, 0, 0, 1, 0, 0, 4, 0, 0, 0, 1};
    memcpy(bytes, "PURRCLIP", 8);
    const uint32_t header[] = {1, 1, 2, 1};
    memcpy(bytes + 8, header, sizeof header);
    memcpy(bytes + 24, floats, sizeof floats);
    return (int32_t)(24 + sizeof floats);
}

static int still(sampled s)
{
    return s.position.x == 0 && s.position.y == 0 && s.position.z == 0 && s.rotation.value.w == 1;
}

// Bytes that aren't such a clip, or are cut short, move nothing and are read no further than their end
PURR_TEST(animator_samples_read_safely)
{
    uint8_t bytes[256];
    const int32_t size = one_track(bytes);
    PURR_CHECK(near(animator_sample(bytes, size, 1, 2, 0, 0.5f).position.x, 1));
    PURR_CHECK(near(animator_sample(bytes, size, 1, 2, 0, 9).position.x, 2));
    PURR_CHECK(near(animator_sample(bytes, size, 1, 2, 0, -1).position.x, 0));
    PURR_CHECK(near(animator_sample(bytes, size, 1, 2, 0, NAN).position.x, 0));
    PURR_CHECK(near(animator_root(bytes, size, 1, 2, 0.25f).position.z, 1));
    // Exact frame boundaries (frac == 0 and frac == 1) take the sample's bits directly without lerp/nlerp
    {
        const sampled s0 = animator_sample(bytes, size, 1, 2, 0, 0.0f);
        const sampled s1 = animator_sample(bytes, size, 1, 2, 0, 1.0f);
        PURR_CHECK(s0.position.x == 0.0f && s0.rotation.value.w == 1.0f && s0.scale.x == 1.0f);
        PURR_CHECK(s1.position.x == 2.0f && s1.rotation.value.w == 1.0f && s1.scale.x == 1.0f);
        const sampled r0 = animator_root(bytes, size, 1, 2, 0.0f);
        const sampled r1 = animator_root(bytes, size, 1, 2, 1.0f);
        PURR_CHECK(r0.position.z == 0.0f && r0.rotation.value.w == 1.0f);
        PURR_CHECK(r1.position.z == 4.0f && r1.rotation.value.w == 1.0f);
    }

    PURR_CHECK(still(animator_sample(bytes, size, 1, 2, 1, 1)));
    PURR_CHECK(still(animator_sample(bytes, size, 1, 2, -1, 1)));
    PURR_CHECK(still(animator_sample(bytes, size - 1, 1, 2, 0, 1)));
    PURR_CHECK(still(animator_sample(bytes, size, 2, 2, 0, 1)));
    PURR_CHECK(still(animator_sample(bytes, size, 1, 3, 0, 1)));
    PURR_CHECK(still(animator_sample(NULL, 0, 1, 2, 0, 1)));
    PURR_CHECK(still(animator_root(bytes, size - 4, 1, 2, 1)));
    bytes[0] = 'X';
    PURR_CHECK(still(animator_sample(bytes, size, 1, 2, 0, 1)));
}

// Source interruption keeps the source as current, leaves the cancelled destination, and uses the source's length for
// relative duration; LocalPose(-1) returns identity BonePose; CrossFade with NaN duration finishes immediately
PURR_TEST(animator_source_interruption_and_guards)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(w.InterruptProbe.current == 0 && w.InterruptProbe.next == -1);
    // Out-of-bounds LocalPose returns identity rotation and unit scale
    PURR_CHECK(near(w.InterruptProbe.invalidLocal.rotation.value.w, 1) && near(w.InterruptProbe.invalidLocal.scale.x, 1));
    // Trigger Base -> Short (0.5 s, interruptible by Source)
    w.InterruptProbe.set = 0;
    purr_world_tick(&w);
    PURR_CHECK(w.InterruptProbe.current == 0 && w.InterruptProbe.next == 1);
    ticks(&w, 2);
    // Trigger Base -> Target (ordered before transition 1, relative duration 0.5 of Base's length 1.0 = 0.5 s)
    w.InterruptProbe.set = 1;
    purr_world_tick(&w);
    // Current stays Base (0), cancelled destination Short (1) was left, duration is 0.5 s (not 0.125 s of Short)
    PURR_CHECK(w.InterruptProbe.current == 0 && w.InterruptProbe.next == 2);
    PURR_CHECK(near(w.InterruptProbe.duration, 0.5f));
    PURR_CHECK(count(w.InterruptProbe.left, 1) == 1 && count(w.InterruptProbe.left, 0) == 0);
    // Finishes after 8 ticks (0.5 s at 1/16 s/tick), leaving Base (0)
    ticks(&w, 8);
    PURR_CHECK(w.InterruptProbe.current == 2 && w.InterruptProbe.next == -1);
    PURR_CHECK(count(w.InterruptProbe.left, 0) == 1);

    // CrossFade with NaN duration completes immediately instead of stalling
    w.InterruptProbe.fadeNaN = true;
    purr_world_tick(&w);
    PURR_CHECK(w.InterruptProbe.current == 2 && w.InterruptProbe.next == -1);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- rules that compare a state's own time

enum { FALLING, SWING, SPEEDS, WALK, YAW, PITCH, ARMS };
enum { RUN, START, LOOP, SWINGING, AIMING };

static void jump(purr_world *w, int parameter, float value)
{
    w->JumpProbe.set = parameter;
    w->JumpProbe.value = value;
    purr_world_tick(w);
}

static float part(const purr_world *w, int i)
{
    const float *v = purr_list_at(w->JumpProbe.weights, i, sizeof(float));
    return v ? *v : -1;
}

static int parts(purr_world *w, int motion, float a, float b, float c, float d)
{
    w->JumpProbe.probe = motion;
    purr_world_tick(w);
    return near(part(w, 0), a) && near(part(w, 1), b) && (c < 0 || near(part(w, 2), c)) && (d < 0 || near(part(w, 3), d));
}

PURR_TEST(animator_rules_by_how_far_a_state_played)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(w.JumpProbe.current == RUN);
    jump(&w, FALLING, 1);
    PURR_CHECK(w.JumpProbe.current == START);
    // Start is 8 ticks long. It leaves once a quarter is left, the 6th after it was entered, and not before
    ticks(&w, 5);
    PURR_CHECK(w.JumpProbe.current == START && w.JumpProbe.next == -1);
    ticks(&w, 1);
    PURR_CHECK(w.JumpProbe.current == START && w.JumpProbe.next == LOOP);
    // Its blend is 8 ticks by the square of the part: a quarter shown half way in, and it goes on where Start has ended
    ticks(&w, 3);
    PURR_CHECK(near(w.JumpProbe.into, 0.25f));
    ticks(&w, 2);
    PURR_CHECK(near(w.JumpProbe.into, 0.5625f));
    ticks(&w, 2);
    PURR_CHECK(w.JumpProbe.current == LOOP && w.JumpProbe.next == -1);
    ticks(&w, 9);
    PURR_CHECK(w.JumpProbe.current == LOOP);
    jump(&w, FALLING, 0);
    PURR_CHECK(w.JumpProbe.current == RUN);

    // Interrupted while it blends, by its destination's rule
    jump(&w, FALLING, 1);
    ticks(&w, 8);
    PURR_CHECK(w.JumpProbe.current == START && w.JumpProbe.next == LOOP);
    jump(&w, FALLING, 0);
    PURR_CHECK(w.JumpProbe.current == RUN && w.JumpProbe.next == -1);
    purr_world_free(&w);
}

PURR_TEST(animator_a_bool_is_a_trigger_where_one_sets_it)
{
    static purr_world w;
    init(&w);
    w.JumpProbe.trigger = true;
    jump(&w, SWING, 0);
    PURR_CHECK(w.JumpProbe.current == SWINGING && w.JumpProbe.swing == 0);
    // Swing is 8 ticks long, and goes back as it ends, for good
    ticks(&w, 7);
    PURR_CHECK(w.JumpProbe.current == SWINGING);
    ticks(&w, 1);
    PURR_CHECK(w.JumpProbe.current == RUN);
    ticks(&w, 4);
    PURR_CHECK(w.JumpProbe.current == RUN);

    // Set as a bool it stays, and it swings again once it's gone back: in that step its state shows whole still, and is
    // over, so it's left again
    jump(&w, SWING, 1);
    PURR_CHECK(w.JumpProbe.current == SWINGING && w.JumpProbe.swing == 1);
    ticks(&w, 7);
    PURR_CHECK(near(w.JumpProbe.at, 1));
    ticks(&w, 1);
    PURR_CHECK(w.JumpProbe.current == RUN);
    ticks(&w, 1);
    PURR_CHECK(w.JumpProbe.current == SWINGING && w.JumpProbe.swing == 1 && near(w.JumpProbe.at, 0.125f));
    purr_world_free(&w);
}

// Entry's transitions are asked as a layer begins, or from its first Exit on
PURR_TEST(animator_begins_by_entry_or_in_its_default_state)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(w.StartProbe.byEntry == 1 && w.StartProbe.inDefault == 0);
    ticks(&w, 6);
    PURR_CHECK(w.StartProbe.inDefault == 0);
    // Calm is 8 ticks long, and goes to Exit as it ends
    ticks(&w, 2);
    PURR_CHECK(w.StartProbe.byEntry == 1 && w.StartProbe.inDefault == 1);
    purr_world_free(&w);
}

// A state whose animations have no length is a second long where the controller says so, and its length is told by its speed
PURR_TEST(animator_a_state_with_no_length_lasts_a_second)
{
    static purr_world w;
    init(&w);
    const Animator_StateInfo *now = &w.LastProbe.now;
    PURR_CHECK(now->state == 0 && near(now->normalizedTime, 1 / 16.0f) && near(now->length, 1));
    ticks(&w, 6);
    PURR_CHECK(now->state == 0 && near(now->normalizedTime, 7 / 16.0f));
    ticks(&w, 1);
    PURR_CHECK(now->state == 1 && near(now->length, 1));
    ticks(&w, 23);
    PURR_CHECK(now->state == 1 && near(now->normalizedTime, 23 / 16.0f));
    ticks(&w, 1);
    PURR_CHECK(now->state == 2 && near(now->length, 0.5f));
    purr_world_free(&w);
}

// A blend from or to a state with no motion is all the other's on the first layer: its walk goes on at its own pace
PURR_TEST(animator_a_blend_with_a_state_with_no_motion)
{
    static purr_world w;
    init(&w);
    w.LastProbe.fade = 3;
    for (int i = 0; i < 12; i++) {
        purr_world_tick(&w);
        PURR_CHECK(near(w.LastProbe.moved.z, 1 / 16.0f));
    }
    PURR_CHECK(w.LastProbe.now.state == 3);
    w.LastProbe.fade = 0;
    for (int i = 0; i < 7; i++) {
        purr_world_tick(&w);
        PURR_CHECK(w.LastProbe.now.state == 3 && near(w.LastProbe.moved.z, 1 / 16.0f));
    }
    purr_world_tick(&w);
    PURR_CHECK(w.LastProbe.now.state == 0 && near(w.LastProbe.moved.z, 0));
    purr_world_free(&w);
}

// ---------------------------------------------------------------- sync groups and marks, as Unreal's

static void stride(purr_world *w, int parameter, float value)
{
    w->StrideProbe.set = parameter;
    w->StrideProbe.value = value;
    purr_world_tick(w);
}

// Where Dash is as Stride is somewhere: both evenly between the same two feet's marks
static float dash_as(float at)
{
    at -= floorf(at - 0.25f);
    const float own = at < 0.75f ? (at - 0.25f) * 0.5f : 0.25f + (at - 0.75f) * 1.5f;
    return own - floorf(own);
}

PURR_TEST(animator_states_of_a_sync_group_keep_in_step)
{
    static purr_world w;
    init(&w);
    ticks(&w, 5);
    PURR_CHECK(w.StrideProbe.current == 0 && near(w.StrideProbe.stride, 6 / 16.0f));
    // The other layer's has no marks: it's as far through its own, and fires nothing as it follows
    PURR_CHECK(near(w.StrideProbe.nod, 6 / 16.0f));

    // Entered where the one shown is, by the feet's marks, and in step with it all through the blend
    stride(&w, 0, 1);
    PURR_CHECK(w.StrideProbe.next == 1);
    for (int i = 1; i <= 3; i++)
    {
        purr_world_tick(&w);
        PURR_CHECK(near(w.StrideProbe.dashes, (float)(1 + i) / 8) && near(w.StrideProbe.stride, (float)(7 + i) / 16));
        PURR_CHECK(near(w.StrideProbe.dash, dash_as(w.StrideProbe.stride)) && near(w.StrideProbe.nod, w.StrideProbe.stride));
    }
    // Then Dash is shown more, and it's the one that goes at its own pace: an eighth of itself a tick
    float own = w.StrideProbe.dash;
    for (int i = 4; i < 7; i++)
    {
        purr_world_tick(&w);
        own += 0.125f;
        PURR_CHECK(near(w.StrideProbe.dash, own) && near(dash_as(w.StrideProbe.stride), own));
    }
    ticks(&w, 1);
    PURR_CHECK(w.StrideProbe.current == 1 && w.StrideProbe.next == -1 && near(w.StrideProbe.dash, own + 0.125f));
    // Each one's middle was passed while both were blended: the leader's alone fired
    PURR_REQUIRE(purr_list_count(w.StrideProbe.fired) == 2);
    const int *fired = purr_list_at(w.StrideProbe.fired, 0, sizeof *fired);
    PURR_CHECK(fired[0] == 31 && fired[1] == 32);
    purr_world_free(&w);
}

PURR_TEST(animator_a_blend_goes_at_the_pace_of_what_it_shows_most)
{
    static purr_world w;
    init(&w);
    stride(&w, 0, 1);
    ticks(&w, 8);
    PURR_CHECK(w.StrideProbe.current == 1);
    // A quarter of Dash: from the start of Stride, at its pace
    stride(&w, 1, 1);
    PURR_CHECK(w.StrideProbe.current == 2 && near(w.StrideProbe.stride, 1 / 16.0f) && near(w.StrideProbe.dash, dash_as(1 / 16.0f)));
    ticks(&w, 6);
    PURR_CHECK(near(w.StrideProbe.stride, 7 / 16.0f) && near(w.StrideProbe.dash, dash_as(7 / 16.0f)));
    // Three quarters: on from there, at Dash's
    float own = w.StrideProbe.dash;
    w.StrideProbe.set = 2;
    w.StrideProbe.value = 75;
    for (int i = 0; i < 40; i++)
    {
        purr_world_tick(&w);
        own += 0.125f;
        own -= floorf(own);
        const float off = fabsf(w.StrideProbe.dash - own);
        PURR_CHECK(off < 1e-5f || off > 1 - 1e-5f);
    }
    // Nothing else of the group plays, and the second layer's leads after all
    const int before = purr_list_count(w.StrideProbe.fired);
    ticks(&w, 16);
    const int *fired = purr_list_at(w.StrideProbe.fired, 0, sizeof *fired);
    int nods = 0;
    for (int i = before; i < purr_list_count(w.StrideProbe.fired); i++) nods += fired[i] == 33;
    PURR_CHECK(nods == 2);
    purr_world_free(&w);
}

// The part of a loop past the last whole one
static float past_loop(float at) { return at - floorf(at); }

static bool same_part(float a, float b)
{
    const float off = fabsf(past_loop(a) - past_loop(b));
    return off < 1e-4f || off > 1 - 1e-4f;
}

static void gait(purr_world *w, int parameter, float value)
{
    w->GaitProbe.set = parameter;
    w->GaitProbe.value = value;
}

PURR_TEST(animator_loops_with_other_numbers_of_marks_keep_in_step)
{
    static purr_world w;
    init(&w);
    // Stride leads Nod, that shows more and has no marks, at its own pace: a sixteenth of itself a tick, from init's
    for (int i = 1; i <= 40; i++)
    {
        purr_world_tick(&w);
        PURR_CHECK(same_part(w.GaitProbe.stride, (float)(i + 1) / 16) && same_part(w.GaitProbe.nod, w.GaitProbe.stride) && w.GaitProbe.dash < 0);
    }
    // It still leads Dash, whose next foot is down as its own is: four of them a loop, and Dash's six
    float own = w.GaitProbe.stride;
    gait(&w, 0, 125);
    for (int i = 0; i < 100; i++)
    {
        purr_world_tick(&w);
        own += 1 / 16.0f;
        PURR_CHECK(same_part(w.GaitProbe.stride, own) && same_part(w.GaitProbe.dash * 6, w.GaitProbe.stride * 4));
    }
    // Then Dash leads, at an eighth of itself a tick, on from there
    own = w.GaitProbe.dash;
    gait(&w, 0, 175);
    for (int i = 0; i < 100; i++)
    {
        purr_world_tick(&w);
        own += 1 / 8.0f;
        PURR_CHECK(same_part(w.GaitProbe.dash, own) && same_part(w.GaitProbe.dash * 6, w.GaitProbe.stride * 4));
    }
    // Nod with Stride again, and then alone: on from where it was, at its own pace, and back
    gait(&w, 0, 50);
    purr_world_tick(&w);
    PURR_CHECK(same_part(w.GaitProbe.nod, w.GaitProbe.stride));
    own = w.GaitProbe.nod;
    gait(&w, 0, 0);
    for (int i = 0; i < 21; i++)
    {
        purr_world_tick(&w);
        own += 1 / 8.0f;
        PURR_CHECK(same_part(w.GaitProbe.nod, own) && w.GaitProbe.stride < 0);
    }
    gait(&w, 0, 25);
    for (int i = 0; i < 21; i++)
    {
        purr_world_tick(&w);
        own += 1 / 16.0f;
        PURR_CHECK(same_part(w.GaitProbe.nod, own) && same_part(w.GaitProbe.stride, own));
    }
    purr_world_free(&w);
}

PURR_TEST(animator_a_blend_by_paces_goes_between_them)
{
    static purr_world w;
    init(&w);
    gait(&w, 1, 1);
    ticks(&w, 3);
    // Halfway between a loop a second and two: one and a half, where the length between them, 0.75, would be 1.33
    gait(&w, 0, 50);
    purr_world_tick(&w);
    float own = w.GaitProbe.nod;
    for (int i = 0; i < 40; i++)
    {
        purr_world_tick(&w);
        own += 1.5f / 16;
        PURR_CHECK(same_part(w.GaitProbe.nod, own) && same_part(w.GaitProbe.stride, own));
    }
    purr_world_free(&w);
}

// ---------------------------------------------------------------- states that go on, as Unreal's

enum { GO, ARM, WHICH, OVER };

static void go(purr_world *w, int parameter, float value)
{
    w->GoProbe.set = parameter;
    w->GoProbe.value = value;
    purr_world_tick(w);
}

// Whether a layer plays a motion once, by so much of it and so many ticks in
static int seen(purr_list shows, int layer, int motion, float weight, int in)
{
    int found = 0;
    for (int32_t i = 0; i < purr_list_count(shows); i++) {
        const Seen *s = purr_list_at(shows, i, sizeof *s);
        if (s->layer != layer || s->state != motion) continue;
        if (!near(s->weight, weight) || !near(s->time, (float)in / 16)) printf("    motion %d: %g at %g\n", motion, s->weight, s->time * 16);
        found += near(s->weight, weight) && near(s->time, (float)in / 16) ? 1 : 100;
    }
    return found == 1;
}

static int plays(const purr_world *w, int layer, int motion, float weight, int in) { return seen(w->GoProbe.shows, layer, motion, weight, in); }

PURR_TEST(animator_an_interrupted_transition_goes_on)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(plays(&w, 0, 0, 1, 1));
    // Taken before the step's time is: a tick of the blend is over at once
    go(&w, GO, 1);
    PURR_CHECK(plays(&w, 0, 0, 7 / 8.0f, 2) && plays(&w, 0, 1, 1 / 8.0f, 1));
    ticks(&w, 3);
    PURR_CHECK(plays(&w, 0, 0, 0.5f, 5) && plays(&w, 0, 1, 0.5f, 4));
    // Back to what shows still, on from where it is and in half the time. The first blend goes on under that
    go(&w, GO, 0);
    PURR_CHECK(plays(&w, 0, 0, 17 / 32.0f, 6) && plays(&w, 0, 1, 15 / 32.0f, 5) && w.GoProbe.under == 1);
    ticks(&w, 2);
    PURR_CHECK(plays(&w, 0, 0, 25 / 32.0f, 8) && plays(&w, 0, 1, 7 / 32.0f, 7));
    ticks(&w, 1);
    PURR_CHECK(plays(&w, 0, 0, 1, 9) && w.GoProbe.under == 0);
    // One that's gone for good starts over
    go(&w, GO, 1);
    ticks(&w, 7);
    PURR_CHECK(plays(&w, 0, 1, 1, 8) && w.GoProbe.under == 0);
    go(&w, GO, 0);
    PURR_CHECK(plays(&w, 0, 0, 1 / 8.0f, 1));
    purr_world_free(&w);
}

PURR_TEST(animator_a_layer_that_shows_nowhere_waits)
{
    static purr_world w;
    init(&w);
    ticks(&w, 3);
    PURR_CHECK(!plays(&w, 1, 2, 1, 4) && !plays(&w, 2, 2, 1, 4));
    go(&w, ARM, 1);
    ticks(&w, 2);
    PURR_CHECK(plays(&w, 1, 2, 1, 3) && plays(&w, 2, 2, 1, 3));
    go(&w, ARM, 0);
    ticks(&w, 4);
    go(&w, ARM, 1);
    PURR_CHECK(plays(&w, 1, 2, 1, 4) && plays(&w, 2, 2, 1, 1));
    purr_world_free(&w);
}

PURR_TEST(animator_a_blend_that_stops_and_a_state_that_waits)
{
    static purr_world w;
    init(&w);
    go(&w, WHICH, 1);
    ticks(&w, 1);
    PURR_CHECK(plays(&w, 3, 3, 0.5f, 3) && plays(&w, 3, 4, 0.5f, 2));
    // Back over half of its half second, from the halves they were at
    go(&w, WHICH, 0);
    PURR_CHECK(plays(&w, 3, 3, 0.625f, 4) && plays(&w, 3, 4, 0.375f, 3));
    ticks(&w, 2);
    PURR_CHECK(plays(&w, 3, 3, 0.875f, 6) && plays(&w, 3, 4, 0.125f, 5));
    ticks(&w, 5); // (It waits from the step on that it's through in, as what shows nothing isn't played)
    PURR_CHECK(plays(&w, 3, 3, 1, 11) && w.GoProbe.under == 1);
    go(&w, WHICH, 1);
    PURR_CHECK(plays(&w, 3, 3, 0.75f, 12) && plays(&w, 3, 4, 0.25f, 6) && w.GoProbe.under == 0);
    purr_world_free(&w);
}

PURR_TEST(animator_a_layer_that_is_hidden_waits_and_one_that_ticks_does_not)
{
    static purr_world w;
    init(&w);
    go(&w, OVER, 1); // Which fades in over two ticks: the fifth has a weight of 0, and goes on till it's hidden
    PURR_CHECK(plays(&w, 5, 0, 0.5f, 1) && plays(&w, 4, 2, 1, 2));
    ticks(&w, 1);
    PURR_CHECK(plays(&w, 5, 0, 1, 2) && plays(&w, 4, 2, 1, 2));
    ticks(&w, 3);
    PURR_CHECK(plays(&w, 5, 0, 1, 5) && plays(&w, 4, 2, 1, 2));
    go(&w, OVER, 0);
    PURR_CHECK(plays(&w, 5, 0, 0.5f, 6) && plays(&w, 4, 2, 1, 3));
    purr_world_free(&w);
}

// ---------------------------------------------------------------- state machines in states, as Unreal's

enum { OUT, IN, ONLY };
enum { IDLES, WALKS, NODS };

static void nest(purr_world *w, int parameter, float value)
{
    w->NestProbe.set = parameter;
    w->NestProbe.value = value;
    purr_world_tick(w);
}

static int nested(const purr_world *w, int layer, int motion, float weight, int in) { return seen(w->NestProbe.shows, layer, motion, weight, in); }

// What was entered and left in the last tick, of the first layer: 100 for none
static int went(const purr_world *w, int first, int then)
{
    int got[3] = {100, 100, 100}, n = 0;
    for (int32_t i = 0; i < purr_list_count(w->NestProbe.went) && n < 3; i++) {
        const int32_t s = *(const int32_t *)purr_list_at(w->NestProbe.went, i, sizeof s);
        if (s >= -3 && s <= 2) got[n++] = s;
    }
    if (got[0] != first || got[1] != then) printf("    went %d, %d\n", got[0], got[1]);
    return got[0] == first && got[1] == then && n < 3;
}

PURR_TEST(animator_a_machine_that_fades_out_changes_state)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(nested(&w, 0, IDLES, 1, 1));
    // Out of the machine: Idle isn't left in it
    nest(&w, OUT, 1);
    PURR_CHECK(nested(&w, 0, IDLES, 7 / 8.0f, 2) && nested(&w, 0, NODS, 1 / 8.0f, 1) && went(&w, 2, 100));
    nest(&w, IN, 1);
    PURR_CHECK(nested(&w, 0, NODS, 2 / 8.0f, 2) && nested(&w, 0, IDLES, 6 / 8.0f * 3 / 4, 3) && nested(&w, 0, WALKS, 6 / 8.0f * 1 / 4, 1) && went(&w, -1, 1));
    ticks(&w, 2);
    PURR_CHECK(nested(&w, 0, NODS, 4 / 8.0f, 4) && nested(&w, 0, IDLES, 4 / 8.0f * 1 / 4, 5) && nested(&w, 0, WALKS, 4 / 8.0f * 3 / 4, 3));
    ticks(&w, 1); // Idle is gone, and Walk fades on
    PURR_CHECK(nested(&w, 0, NODS, 5 / 8.0f, 5) && !nested(&w, 0, IDLES, 0, 6) && nested(&w, 0, WALKS, 3 / 8.0f, 4) && w.NestProbe.under == 0);
    ticks(&w, 3);
    PURR_CHECK(nested(&w, 0, NODS, 1, 8));
    // In anew, at its first state, and on to Walk on the way
    nest(&w, OUT, 0);
    PURR_CHECK(nested(&w, 0, NODS, 7 / 8.0f, 9) && nested(&w, 0, IDLES, 1 / 8.0f * 3 / 4, 1) && nested(&w, 0, WALKS, 1 / 8.0f * 1 / 4, 1));
    ticks(&w, 4);
    PURR_CHECK(nested(&w, 0, NODS, 3 / 8.0f, 13) && nested(&w, 0, WALKS, 5 / 8.0f, 5) && w.NestProbe.under == 0);
    purr_world_free(&w);
}

PURR_TEST(animator_a_machine_gone_back_to_is_as_far_wherever_it_shows)
{
    static purr_world w;
    init(&w);
    nest(&w, OUT, 1);
    ticks(&w, 3);
    nest(&w, IN, 1); // Out is 5 eighths through, and In a quarter
    PURR_CHECK(nested(&w, 0, NODS, 5 / 8.0f, 5) && nested(&w, 0, WALKS, 3 / 8.0f * 1 / 4, 1));
    // Back in over what's left of it, 5 eighths of half a second. Nod is left, and nothing in it is entered
    nest(&w, OUT, 0);
    const float back = 1 / 5.0f, nod = 6 / 8.0f * (1 - back);
    PURR_CHECK(nested(&w, 0, NODS, nod, 6) && nested(&w, 0, IDLES, (1 - nod) / 2, 7) && nested(&w, 0, WALKS, (1 - nod) / 2, 2) && went(&w, -3, 100));
    // Then to Idle again, from half: it takes half as long, both where it fades out and where it's back
    nest(&w, IN, 0);
    const float less = 7 / 8.0f * (1 - 2 / 5.0f), walk = 3 / 4.0f * (1 - 1 / 2.0f);
    PURR_CHECK(nested(&w, 0, NODS, less, 7) && nested(&w, 0, WALKS, (1 - less) * walk, 3) && nested(&w, 0, IDLES, (1 - less) * (1 - walk), 8) && went(&w, -2, 0));
    ticks(&w, 3);
    PURR_CHECK(nested(&w, 0, IDLES, 1, 11) && w.NestProbe.under == 0);
    purr_world_free(&w);
}

PURR_TEST(animator_a_transition_only_an_active_machine_takes)
{
    static purr_world w;
    init(&w);
    nest(&w, OUT, 1);
    nest(&w, ONLY, 1);
    PURR_CHECK(nested(&w, 0, IDLES, 6 / 8.0f, 3) && !nested(&w, 0, WALKS, 0, 1));
    nest(&w, OUT, 0); // It's taken where the machine comes back
    PURR_CHECK(nested(&w, 0, WALKS, (1 - 3 / 8.0f * 1 / 2) / 4, 1));
    ticks(&w, 8);
    PURR_CHECK(nested(&w, 0, WALKS, 1, 9));
    purr_world_free(&w);
}

PURR_TEST(animator_a_machine_that_fades_out_counts_its_states_time)
{
    static purr_world w;
    init(&w);
    ticks(&w, 1);
    nest(&w, OUT, 1); // Idle is three ticks in, and goes to Walk in the fifth
    PURR_CHECK(nested(&w, 1, IDLES, 7 / 8.0f, 3));
    ticks(&w, 1);
    PURR_CHECK(nested(&w, 1, IDLES, 6 / 8.0f, 4) && nested(&w, 1, NODS, 2 / 8.0f, 2));
    ticks(&w, 1);
    PURR_CHECK(nested(&w, 1, WALKS, 5 / 8.0f, 1) && nested(&w, 1, NODS, 3 / 8.0f, 3) && !nested(&w, 1, IDLES, 0, 5));
    // Entered anew, it is so where it fades out too
    nest(&w, OUT, 0);
    PURR_CHECK(nested(&w, 1, NODS, 4 / 8.0f * 2 / 3, 4) && nested(&w, 1, IDLES, 2 / 3.0f, 1) && !nested(&w, 1, WALKS, 0, 2));
    purr_world_free(&w);
}

PURR_TEST(animator_a_blend_poses_goes_on_as_it_fades_out)
{
    static purr_world w;
    init(&w);
    nest(&w, IN, 1);
    PURR_CHECK(nested(&w, 2, IDLES, 7 / 8.0f, 2) && nested(&w, 2, WALKS, 1 / 8.0f, 1));
    nest(&w, OUT, 1); // Its blend isn't cut short by that
    PURR_CHECK(nested(&w, 2, NODS, 1 / 8.0f, 1) && nested(&w, 2, WALKS, 7 / 8.0f * 2 / 8, 2) && nested(&w, 2, IDLES, 7 / 8.0f * 6 / 8, 3));
    nest(&w, IN, 0); // ...and is by one of its own
    PURR_CHECK(nested(&w, 2, NODS, 2 / 8.0f, 2) && nested(&w, 2, WALKS, 6 / 8.0f * 2 / 8 * 1 / 2, 3) && nested(&w, 2, IDLES, 6 / 8.0f * 7 / 8, 4));
    purr_world_free(&w);
}

// ---------------------------------------------------------------- what else Unreal's players have

enum { AGAIN, TIME };

static void hear(purr_world *w, int parameter, float value)
{
    w->HearProbe.set = parameter;
    w->HearProbe.value = value;
    purr_world_tick(w);
}

// How many of a layer's clips are shown so much, and so many ticks in
static int shown(const purr_world *w, int layer, float weight, int in)
{
    int found = 0;
    for (int32_t i = 0; i < purr_list_count(w->HearProbe.shows); i++) {
        const Seen *s = purr_list_at(w->HearProbe.shows, i, sizeof *s);
        found += s->layer == layer && near(s->weight, weight) && near(s->time, (float)in / 16);
    }
    return found;
}

// How often a layer fired an event in the last tick
static int heard(const purr_world *w, int layer, int kind)
{
    int found = 0;
    for (int32_t i = 0; i < purr_list_count(w->HearProbe.fired); i++)
        found += *(const int32_t *)purr_list_at(w->HearProbe.fired, i, sizeof(int32_t)) == layer * 100 + kind;
    return found;
}

PURR_TEST(animator_a_state_is_entered_again_from_itself)
{
    static purr_world w;
    init(&w);
    ticks(&w, 5);
    PURR_CHECK(shown(&w, 0, 1, 6) == 1 && shown(&w, 1, 1, 6) == 1);
    // One begins again, over what it was, and the other just goes on
    hear(&w, AGAIN, 1);
    PURR_CHECK(shown(&w, 0, 0.75f, 6) == 1 && shown(&w, 0, 0.25f, 1) == 1 && shown(&w, 1, 1, 7) == 1);
    PURR_CHECK(heard(&w, 0, 41) == 0 && heard(&w, 1, 42) == 0);
    ticks(&w, 1);
    PURR_CHECK(shown(&w, 0, 0.5f, 6) == 1 && shown(&w, 0, 0.5f, 2) == 1 && shown(&w, 1, 1, 8) == 1);
    PURR_CHECK(heard(&w, 0, 41) == 0 && heard(&w, 1, 42) == 1);
    ticks(&w, 2);
    PURR_CHECK(shown(&w, 0, 1, 4) == 1 && shown(&w, 1, 1, 10) == 1 && w.HearProbe.under == 0);
    // Again before that's done, each that was left is there still
    ticks(&w, 2);
    hear(&w, AGAIN, 1);
    hear(&w, AGAIN, 1);
    PURR_CHECK(shown(&w, 0, 0.375f, 6) == 1 && shown(&w, 0, 0.375f, 1) == 1 && shown(&w, 0, 0.25f, 1) == 1);
    PURR_CHECK(heard(&w, 0, 41) == 0);
    ticks(&w, 3);
    PURR_CHECK(shown(&w, 0, 1, 4) == 1 && w.HearProbe.under == 0);
    // Taken in every tick, it's over and over at its start, and what it was is gone
    w.HearProbe.hold = true;
    int most = 0;
    for (int i = 0; i < 100; i++) {
        purr_world_tick(&w);
        if (w.HearProbe.under > most) most = w.HearProbe.under;
    }
    printf("    %d under it at most\n", most);
    PURR_CHECK(most < 40);
    w.HearProbe.hold = false;
    ticks(&w, 5);
    PURR_CHECK(w.HearProbe.under == 0 && shown(&w, 0, 1, 6) == 1);
    purr_world_free(&w);
}

PURR_TEST(animator_a_time_thats_put_passes_nothing)
{
    static purr_world w;
    init(&w);
    hear(&w, TIME, 0.25f);
    hear(&w, TIME, 0.75f);
    PURR_CHECK(heard(&w, 2, 42) == 0 && heard(&w, 3, 42) == 1);
    PURR_CHECK(shown(&w, 2, 1, 12) == 1 && shown(&w, 3, 1, 12) == 1);
    purr_world_free(&w);
}

PURR_TEST(animator_a_time_goes_round_a_loop)
{
    enum { MOVED = 3, NEAREST = 11, FORWARDS, FROM };
    static purr_world w;
    init(&w);
    PURR_CHECK(heard(&w, FORWARDS, 42) == 0 && heard(&w, FROM, 42) == 1);
    hear(&w, TIME, 0.25f);
    hear(&w, TIME, 0.875f); // Over its event at a half, or back over its start
    PURR_CHECK(heard(&w, MOVED, 42) == 1 && heard(&w, NEAREST, 42) == 0 && heard(&w, FORWARDS, 42) == 1);
    hear(&w, TIME, 0.25f); // Past its end
    PURR_CHECK(heard(&w, MOVED, 42) == 0 && heard(&w, NEAREST, 42) == 0 && heard(&w, FORWARDS, 42) == 0);
    hear(&w, TIME, 0.125f); // All the way round, or back
    PURR_CHECK(heard(&w, NEAREST, 42) == 0 && heard(&w, FORWARDS, 42) == 1);
    hear(&w, TIME, 0.5f);
    PURR_CHECK(heard(&w, NEAREST, 42) == 1 && heard(&w, FORWARDS, 42) == 1);
    hear(&w, TIME, 1.5f); // It stops at its end, which isn't its start
    for (int layer = MOVED; layer <= FROM; layer += layer == MOVED ? 8 : 1) PURR_CHECK(shown(&w, layer, 1, 16) == 1);
    hear(&w, TIME, -1);
    for (int layer = MOVED; layer <= FROM; layer += layer == MOVED ? 8 : 1) PURR_CHECK(shown(&w, layer, 1, 0) == 1);
    purr_world_free(&w);
}

PURR_TEST(animator_what_turns_in_a_blend_turns_whole)
{
    static purr_world w;
    init(&w);
    ticks(&w, 6);
    const SpinProbe *p = &w.SpinProbe;
    PURR_CHECK(!near(p->whole.position.x, 0) && !near(p->whole.rotation.value.y, 0));
    PURR_CHECK(near(p->moved.x * 8, p->whole.position.x) && near(p->moved.z * 8, p->whole.position.z)); // A quarter's half
    PURR_CHECK(near(p->turned.value.y, p->whole.rotation.value.y) && near(p->turned.value.w, p->whole.rotation.value.w));
    // A layer that shows half is heard from a half on, and one that shows less isn't
    ticks(&w, 4);
    PURR_CHECK(p->heard == 1);
    w.SpinProbe.over = 0.25f;
    ticks(&w, 16);
    PURR_CHECK(p->heard == 1);
    purr_world_free(&w);
}

PURR_TEST(animator_which_of_a_blends_clips_are_heard)
{
    static purr_world w;
    init(&w);
    ticks(&w, 6);
    PURR_CHECK(!heard(&w, 4, 42) && !heard(&w, 5, 42));
    ticks(&w, 1);
    PURR_CHECK(heard(&w, 4, 41) == 0 && heard(&w, 4, 42) == 1); // Chime shows a quarter, and is heard from a half on
    PURR_CHECK(heard(&w, 5, 41) == 1 && heard(&w, 5, 42) == 1); // ...by how much the blend shows
    PURR_CHECK(heard(&w, 6, 41) == 0 && heard(&w, 6, 42) == 1);
    PURR_CHECK(heard(&w, 7, 41) == 0 && heard(&w, 7, 42) == 0);
    PURR_CHECK(heard(&w, 8, 41) == 1 && heard(&w, 9, 41) == 0 && heard(&w, 10, 42) == 1); // Of a group, the leader and who says so
    purr_world_free(&w);
}

PURR_TEST(animator_ik_of_what_faces_another_way)
{
    static purr_world w;
    init(&w);
    const purr_float3 knee = w.JumpProbe.knee, gaze = w.JumpProbe.gaze;
    PURR_CHECK(near(knee.x / 100, 0.3f) && near(knee.y / 100, 0) && near(knee.z / 100, 0.6f));
    PURR_CHECK(near(gaze.x, 0.70710678f) && near(gaze.y, 0.70710678f) && near(gaze.z, 0));
    purr_world_free(&w);
}

PURR_TEST(animator_trees_in_a_plane_and_a_layer_by_a_parameter)
{
    static purr_world w;
    init(&w);
    PURR_CHECK(near(w.JumpProbe.arms, 0.25f));
    jump(&w, ARMS, 0.75f);
    PURR_CHECK(near(w.JumpProbe.arms, 0.75f));

    // A line that goes around: 125 is 25
    jump(&w, WALK, 1000);
    jump(&w, SPEEDS, 125);
    PURR_CHECK(parts(&w, 0, 0.75f, 0.25f, -1, -1));

    // A diamond of two triangles: the middle, half way up, at a corner
    PURR_CHECK(parts(&w, 6, 0.5f, 0.5f, 0, 0));
    jump(&w, PITCH, 45);
    PURR_CHECK(parts(&w, 6, 0.25f, 0.25f, 0.5f, 0));
    jump(&w, PITCH, 90);
    PURR_CHECK(parts(&w, 6, 0, 0, 1, 0));
    // Past an end it's held there, and around the other it comes from the other side
    jump(&w, PITCH, -500);
    PURR_CHECK(parts(&w, 6, 0, 0, 0, 1));
    jump(&w, PITCH, 0);
    jump(&w, YAW, 270);
    PURR_CHECK(parts(&w, 6, 0.75f, 0.25f, 0, 0));
    // Outside every triangle, the nearest edge's: in ends' own parts, (0.75, 0.75 of the way) is on the edge's middle
    jump(&w, YAW, 90);
    jump(&w, PITCH, 90);
    PURR_CHECK(parts(&w, 6, 0, 0.25f, 0.75f, 0));

    // Speed over Walk aims, for a quarter of a second
    jump(&w, WALK, 50);
    PURR_CHECK(w.JumpProbe.current == AIMING);
    jump(&w, WALK, 1000);
    ticks(&w, 2);
    PURR_CHECK(w.JumpProbe.current == AIMING);
    ticks(&w, 1);
    PURR_CHECK(w.JumpProbe.current == RUN);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- the ways Unreal puts a layer on another

static const Animator_BonePose *stacked(purr_world *w, int layer, float weight)
{
    w->StackProbe.layer = layer;
    w->StackProbe.weight = weight;
    purr_world_tick(w);
    static const Animator_BonePose nothing[3];
    PURR_CHECK(w->StackProbe.differ == 0);
    PURR_CHECK(purr_list_count(w->StackProbe.pose) == 3);
    const Animator_BonePose *pose = purr_list_at(w->StackProbe.pose, 0, sizeof *pose);
    return pose ? pose : nothing;
}

static purr_quaternion turned(float x, float y, float z, float degrees)
{
    return purr_axisangle_q((purr_float3){x, y, z}, degrees * 0.017453292519943295f);
}

static int same(purr_quaternion a, purr_quaternion b)
{
    return fabsf(purr_dot_f4(a.value, b.value)) > 0.999999f;
}

PURR_TEST(animator_layers_of_differences_and_in_the_objects_space)
{
    static purr_world w;
    init(&w);
    const purr_quaternion root = turned(0, 1, 0, 90), spine = turned(1, 0, 0, 90), twist = turned(0, 0, 1, 90),
                          none = turned(1, 0, 0, 0);
    const Animator_BonePose *p = stacked(&w, 0, 1);
    PURR_CHECK(same(p[0].rotation, root) && same(p[1].rotation, spine) && same(p[2].rotation, none));

    // Differences, on the parent's side: whole, then half
    p = stacked(&w, 1, 1);
    PURR_CHECK(same(p[0].rotation, root) && same(p[1].rotation, purr_mul_q(twist, spine)) && same(p[2].rotation, none));
    PURR_CHECK(at(p[1].position, 0.5f, 1, 0) && at(p[1].scale, 2, 1, 1) && at(p[2].scale, 1, 1, 1));
    p = stacked(&w, 1, 0.5f);
    PURR_CHECK(same(p[1].rotation, purr_mul_q(turned(0, 0, 1, 45), spine)));
    PURR_CHECK(at(p[1].position, 0.25f, 1, 0) && at(p[1].scale, 1.5f, 1, 1));

    // ...and in the object's space: the arm, which has none, stays as it's turned there
    const purr_quaternion whole = purr_mul_q(root, spine);
    p = stacked(&w, 2, 1);
    PURR_CHECK(same(p[0].rotation, root) && same(purr_mul_q(root, p[1].rotation), purr_mul_q(twist, whole)));
    PURR_CHECK(same(purr_mul_q(purr_mul_q(root, p[1].rotation), p[2].rotation), whole));
    PURR_CHECK(at(p[1].position, 0.5f, 1, 0) && at(p[1].scale, 2, 1, 1));
    p = stacked(&w, 2, 0.5f);
    PURR_CHECK(same(purr_mul_q(root, p[1].rotation), purr_mul_q(turned(0, 0, 1, 45), whole)));

    // Level in the object from the spine on, on a root that isn't
    p = stacked(&w, 3, 1);
    PURR_CHECK(same(p[0].rotation, root) && same(p[1].rotation, purr_inverse_q(root)) && same(p[2].rotation, none));
    PURR_CHECK(at(p[2].position, 0, 2, 0));

    // Half of the spine and all of the arm, on their parents and in the object
    p = stacked(&w, 4, 1);
    PURR_CHECK(same(p[0].rotation, root) && same(p[1].rotation, turned(1, 0, 0, 45)) && at(p[2].position, 0, 2, 0));
    p = stacked(&w, 4, 0.5f);
    PURR_CHECK(same(p[1].rotation, purr_nlerp_q(spine, none, 0.25f)) && at(p[2].position, 0, 1.5f, 0));
    p = stacked(&w, 5, 1);
    PURR_CHECK(same(purr_mul_q(root, p[1].rotation), purr_nlerp_q(whole, none, 0.5f)));
    PURR_CHECK(same(purr_mul_q(purr_mul_q(root, p[1].rotation), p[2].rotation), none) && at(p[2].position, 0, 2, 0));
    purr_world_free(&w);
}

PURR_TEST(animator_fades_a_layer_in_from_a_state_with_no_motion)
{
    static purr_world w;
    init(&w);
    const purr_quaternion spine = turned(1, 0, 0, 90), none = turned(1, 0, 0, 0);
    const Animator_BonePose *p = stacked(&w, 6, 1);
    PURR_CHECK(same(p[1].rotation, spine));
    w.StackProbe.fade = 4;
    p = stacked(&w, 6, 1);
    PURR_CHECK(same(p[1].rotation, purr_nlerp_q(spine, none, 0.25f)));
    p = stacked(&w, 6, 1);
    PURR_CHECK(same(p[1].rotation, purr_nlerp_q(spine, none, 0.5f)));
    p = stacked(&w, 6, 0.5f);
    PURR_CHECK(same(p[1].rotation, purr_nlerp_q(spine, none, 0.375f)));
    p = stacked(&w, 6, 1);
    PURR_CHECK(same(p[1].rotation, none));

    // ...and out to it
    w.StackProbe.fade = 3;
    p = stacked(&w, 6, 1);
    PURR_CHECK(same(p[1].rotation, purr_nlerp_q(spine, none, 0.75f)));
    for (int i = 0; i < 3; i++) p = stacked(&w, 6, 1);
    PURR_CHECK(same(p[1].rotation, spine));
    purr_world_free(&w);
}

static const Animator_BonePose *piled(purr_world *w, int go)
{
    w->PileProbe.go = go;
    purr_world_tick(w);
    static const Animator_BonePose nothing[3];
    PURR_CHECK(w->PileProbe.differ == 0);
    PURR_CHECK(purr_list_count(w->PileProbe.pose) == 3);
    const Animator_BonePose *pose = purr_list_at(w->PileProbe.pose, 0, sizeof *pose);
    return pose ? pose : nothing;
}

PURR_TEST(animator_a_machine_over_what_it_shows)
{
    static purr_world w;
    init(&w);
    const purr_quaternion root = turned(0, 1, 0, 90), spine = turned(1, 0, 0, 90), twist = turned(0, 0, 1, 90),
                          none = turned(1, 0, 0, 0);
    // A state with no motion of its own: the walk under it, Twist on that, and the walk moves the object
    const Animator_BonePose *p = piled(&w, -1);
    PURR_CHECK(same(p[0].rotation, none) && same(p[1].rotation, twist) && at(p[1].position, 0.5f, 1, 0) && at(p[1].scale, 2, 1, 1));
    PURR_CHECK(near(w.PileProbe.moved.z, 1 / 16.0f) && near(w.PileProbe.length, 0.25f));
    for (int i = 0; i < 16; i++) piled(&w, -1);
    PURR_CHECK(w.PileProbe.fired == 1 && near(w.PileProbe.loud, 1));

    // Fading out as another fades in, which moves it by as much of its own as it's over
    p = piled(&w, 3);
    PURR_CHECK(same(p[1].rotation, turned(0, 0, 1, 67.5f)) || same(p[1].rotation, purr_nlerp_q(none, twist, 0.75f)));
    PURR_CHECK(near(w.PileProbe.moved.z, 0.75f / 16)); // (what comes in shows its start)
    p = piled(&w, -1);
    PURR_CHECK(near(w.PileProbe.moved.z, 1.5f / 16));
    for (int i = 0; i < 2; i++) p = piled(&w, -1);
    PURR_CHECK(same(p[1].rotation, none) && at(p[1].position, 0, 1, 0) && near(w.PileProbe.moved.z, 2 / 16.0f));
    // What it hides fires nothing, nor does the layer that plays the same again
    const int before = w.PileProbe.fired;
    for (int i = 0; i < 16; i++) piled(&w, -1);
    PURR_CHECK(w.PileProbe.fired == before + 2 && near(w.PileProbe.loud, 1));
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_REQUIRE(purr_list_count(local.PileShown.clips) == 1);
    const Animator_ShownClip *c = purr_list_at(local.PileShown.clips, 0, sizeof *c);
    PURR_CHECK(c[0].layer == 1 && near(c[0].weight, 1));

    // One with a motion of its own, and Twist on that in the object's space: but for the arm, which the third layer has on
    // its parent again
    p = piled(&w, 2);
    for (int i = 0; i < 3; i++) p = piled(&w, -1);
    const purr_quaternion whole = purr_mul_q(root, spine);
    PURR_CHECK(same(p[0].rotation, root) && same(purr_mul_q(root, p[1].rotation), purr_mul_q(twist, whole)));
    PURR_CHECK(same(p[2].rotation, none));
    PURR_CHECK(near(w.PileProbe.moved.z, 0));
    purr_world_free(&w);
}

PURR_TEST(animator_tells_the_clips_it_shows)
{
    static purr_world w;
    static purr_local local;
    static purr_views views;
    init(&w);
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    stacked(&w, 1, 0.5f);
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_REQUIRE(purr_list_count(local.StackShown.clips) == 2);
    const Animator_ShownClip *c = purr_list_at(local.StackShown.clips, 0, sizeof *c);
    PURR_CHECK(c[0].hash == 71 && c[0].layer == 0 && near(c[0].weight, 1) && near(c[0].time, 2 / 16.0f));
    PURR_CHECK(c[1].hash == 73 && c[1].layer == 1 && near(c[1].weight, 0.5f));
    // A loop's seconds go on
    ticks(&w, 6);
    purr_frame(&w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    c = purr_list_at(local.StackShown.clips, 0, sizeof *c);
    PURR_CHECK(near(c[0].time, 8 / 16.0f));
    purr_world_free(&w);
}
