#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plays.h"
#include "purr/pack.h"
#include "purr_test.h"

// States that code plays and fades into (plays.purr), held to the tick. What's asked of the first, which has Unity's rules,
// is what the Unity editor does, 2022.3 and 7 (tests/engine_against_match, game/plays).

extern const unsigned char purr_game_pack[];
extern const size_t purr_game_pack_size;

enum { A, B, C, WALKS, OFFSET, FAST };
enum { UNITY = 1, PLAIN = 2, GOES_ON = 4 }; // Which of the three

static purr_world w;

static void begin(const float step)
{
    static bool loaded;
    if (!loaded) loaded = purr_assets_load(purr_game_pack, purr_game_pack_size);
    purr_world_init(&w, step);
}

static void start(void)
{
    begin(1.0f / 16.0f);
    purr_world_tick(&w); // Each is a tick into A
}

static void ticks(const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(&w);
}

static Want play(const int state) { return (Want){.asked = true, .state = state}; }
static Want play_at(const int state, const float time) { return (Want){.asked = true, .state = state, .timed = true, .time = time}; }
static Want fade(const int state, const float seconds) { return (Want){.asked = true, .state = state, .fade = seconds}; }
static Want fade_lengths(const int state, const float lengths) { return (Want){.asked = true, .state = state, .fade = lengths, .lengths = true}; }

static void go(const Want want)
{
    w.Asked.first = want;
    purr_world_tick(&w);
}

static bool near(const float a, const float b) { return fabsf(a - b) < 1e-4f; }

// Whether those of `who` are in `state` at `time`, on their way to `next` with so much of it through, each bone at `x` and `y`
static bool is(const int who, const int state, const float time, const int next, const float next_time, const float part, const float x, const float y)
{
    const Looked *all[3] = {&w.Seen.unity, &w.Seen.plain, &w.Seen.goesOn};
    bool good = true;
    for (int i = 0; i < 3; i++) {
        const Looked *l = all[i];
        if (!(who & 1 << i)) continue;
        if (l->state == state && near(l->time, time) && l->next == next && (next < 0 || (near(l->nextTime, next_time) && near(l->part, part)))
            && near(l->place.x, x) && near(l->place.y, y)) continue;
        printf("    %s: in %d at %g, to %d at %g, %g of it, at (%g, %g)\n    wanted %d at %g, to %d at %g, %g of it, at (%g, %g)\n",
               i == 0 ? "Unity's" : i == 1 ? "the plain one" : "the one that goes on", l->state, (double)l->time, l->next, (double)l->nextTime, (double)l->part,
               (double)l->place.x, (double)l->place.y, state, (double)time, next, (double)next_time, (double)part, (double)x, (double)y);
        good = false;
    }
    return good;
}
#define IN(who, state, time, x, y) is(who, state, time, -1, 0, 0, x, y)

// ...and what each told of in this tick: its clips' events and the states entered and left, a decimal each
static bool told(const int who, const int events, const int entered, const int left)
{
    const Looked *all[3] = {&w.Seen.unity, &w.Seen.plain, &w.Seen.goesOn};
    bool good = true;
    for (int i = 0; i < 3; i++) {
        const Looked *l = all[i];
        if (!(who & 1 << i) || (l->events == events && l->entered == entered && l->left == left)) continue;
        printf("    %d: events %d, entered %d, left %d, wanted %d, %d, %d\n", i, l->events, l->entered, l->left, events, entered, left);
        good = false;
    }
    return good;
}

PURR_TEST(a_state_that_code_plays_shows_its_start_for_a_tick)
{
    start();
    PURR_CHECK(IN(UNITY | PLAIN | GOES_ON, A, 1.0f / 16, 1, 0));
    go(play(B));
    PURR_CHECK(IN(UNITY | PLAIN, B, 0, 0, 100) && IN(GOES_ON, B, 1.0f / 16, 0, 101));
    PURR_CHECK(told(UNITY | PLAIN | GOES_ON, 1, 10, 1));
    for (int i = 1; i < 16; i++) {
        ticks(1);
        PURR_CHECK(IN(UNITY | PLAIN, B, (float)i / 16, 0, 100 + (float)i));
        PURR_CHECK(told(UNITY | PLAIN, i == 5 ? 10 : 0, 0, 0) && told(GOES_ON, i == 4 ? 10 : i == 15 ? 101 : 0, 0, 0));
    }
    ticks(1);
    PURR_CHECK(told(UNITY | PLAIN, 101, 0, 0));
    purr_world_free(&w);
}

PURR_TEST(a_fade_that_code_starts_shows_its_first_step)
{
    start();
    go(fade(B, 0.25f));
    PURR_CHECK(is(UNITY | PLAIN, A, 2.0f / 16, B, 0, 0.25f, 0.75f * 2, 0.25f * 100));
    PURR_CHECK(is(GOES_ON, A, 2.0f / 16, B, 1.0f / 16, 0.25f, 0.75f * 2, 0.25f * 101));
    PURR_CHECK(told(UNITY | PLAIN, 1, 10, 0) && told(GOES_ON, 1, 10, 1));
    ticks(1);
    PURR_CHECK(is(UNITY | PLAIN, A, 3.0f / 16, B, 1.0f / 16, 0.5f, 0.5f * 3, 0.5f * 101));
    ticks(1);
    PURR_CHECK(is(UNITY | PLAIN, A, 4.0f / 16, B, 2.0f / 16, 0.75f, 0.25f * 4, 0.75f * 102));
    ticks(1);
    PURR_CHECK(IN(UNITY | PLAIN, B, 3.0f / 16, 0, 103) && IN(GOES_ON, B, 4.0f / 16, 0, 104) && told(UNITY | PLAIN, 0, 0, 1));
    purr_world_free(&w);
}

PURR_TEST(the_last_that_code_asked_for_is_what_counts)
{
    start();
    w.Asked.second = play(C);
    go(play(B));
    PURR_CHECK(IN(UNITY | PLAIN, C, 0, 0, 0) && told(UNITY | PLAIN, 0, 100, 1));
    PURR_CHECK(IN(GOES_ON, C, 2.0f / 16, 2, 0) && told(GOES_ON, 0, 100, 1));
    // A fade after a Play goes from what played
    w.Asked.second = fade(B, 0.25f);
    go(play(A));
    PURR_CHECK(is(UNITY | PLAIN, C, 2.0f / 16, B, 0, 0.25f, 0.75f * 2, 0.25f * 100) && told(UNITY | PLAIN, 1, 10, 0));
    // ...and one of a Play after a fade is none
    w.Asked.second = play_at(A, 0.5f);
    go(fade(C, 0.25f));
    PURR_CHECK(IN(UNITY | PLAIN, A, 0.5f, 8, 0) && IN(GOES_ON, A, 9.0f / 16, 9, 0));
    purr_world_free(&w);
}

PURR_TEST(played_with_no_time_the_state_that_plays_goes_on)
{
    start();
    go(play(A));
    PURR_CHECK(IN(UNITY | PLAIN | GOES_ON, A, 2.0f / 16, 2, 0) && told(UNITY | PLAIN | GOES_ON, 0, 0, 0));
    go(play_at(A, 0));
    PURR_CHECK(IN(UNITY | PLAIN, A, 0, 0, 0) && IN(GOES_ON, A, 1.0f / 16, 1, 0) && told(UNITY | PLAIN | GOES_ON, 0, 1, 1));
    // On its way to another it starts again
    ticks(4);
    go(fade(B, 0.25f));
    ticks(1);
    go(play(A));
    PURR_CHECK(IN(UNITY | PLAIN, A, 0, 0, 0) && told(UNITY | PLAIN, 0, 1, 11));
    PURR_CHECK(IN(GOES_ON, A, 8.0f / 16, 8, 0));
    purr_world_free(&w);
}

// What was last shown is held, and the state that played is the one that it says it is, a step further on. Without Unity's
// rules that one goes on
PURR_TEST(a_fade_over_a_fade_goes_from_what_was_shown)
{
    start();
    go(fade(B, 0.25f));
    go(fade(C, 0.25f));
    PURR_CHECK(is(UNITY | PLAIN, A, 3.0f / 16, C, 0, 0.25f, 0.75f * 1.5f, 0.75f * 25) && told(UNITY | PLAIN, 0, 100, 10));
    ticks(1);
    PURR_CHECK(is(UNITY, A, 3.0f / 16, C, 2.0f / 16, 0.5f, 0.5f * 1.5f + 0.5f * 2, 0.5f * 25));
    PURR_CHECK(is(PLAIN, A, 4.0f / 16, C, 2.0f / 16, 0.5f, 0.5f * 1.5f + 0.5f * 2, 0.5f * 25));
    ticks(2);
    PURR_CHECK(IN(UNITY | PLAIN, C, 6.0f / 16, 6, 0));
    purr_world_free(&w);
}

// Half of A, which is a second, for its first step, and from then on, as A plays no more, half of C, which is half of one
PURR_TEST(a_way_of_so_many_lengths_from_a_held_pose_goes_by_the_next_state)
{
    start();
    go(fade(B, 0.25f));
    go(fade_lengths(C, 0.5f));
    PURR_CHECK(near(w.Seen.unity.part, 1.0f / 8) && near(w.Seen.plain.part, 1.0f / 8));
    for (int i = 1; i < 4; i++) {
        ticks(1);
        PURR_CHECK(w.Seen.unity.next == C && near(w.Seen.unity.part, 1.0f / 8 + (float)i / 4) && near(w.Seen.plain.part, (1 + (float)i) / 8));
    }
    ticks(1);
    PURR_CHECK(w.Seen.unity.state == C && w.Seen.unity.next == -1);
    purr_world_free(&w);
}

// A is played at twice its speed, and then at others: how far it's on its way goes by that in each step, and stands still with it
PURR_TEST(a_way_of_so_many_lengths_goes_by_the_speed_of_what_it_leaves)
{
    start();
    go(play(FAST));
    go(fade_lengths(B, 0.5f));
    PURR_CHECK(near(w.Seen.unity.part, 0.25f) && near(w.Seen.plain.part, 0.125f));
    static const struct { float pace, part; } STEPS[] = {{0.5f, 0.375f}, {0, 0.375f}, {-0.5f, 0.5f}};
    for (int i = 0; i < 3; i++) {
        w.Asked.pace = STEPS[i].pace;
        ticks(1);
        PURR_CHECK(w.Seen.unity.next == B && near(w.Seen.unity.part, STEPS[i].part));
    }
    // Over another, it's half of C at the speed of A, and its first step half of A
    w.Asked.pace = 1;
    go(fade_lengths(C, 0.5f));
    PURR_CHECK(w.Seen.unity.next == C && near(w.Seen.unity.part, 0.25f));
    ticks(1);
    PURR_CHECK(w.Seen.unity.next == C && near(w.Seen.unity.part, 0.75f));
    ticks(1);
    PURR_CHECK(w.Seen.unity.state == C && w.Seen.unity.next == -1);
    purr_world_free(&w);
}

// Its event in the step in which a parameter or code sends it on, with nothing to pass over. None of one on its way to another
PURR_TEST(a_state_that_is_cut_off_plays_its_last_step_in_unity)
{
    start();
    go(play(B));
    ticks(4);
    w.Asked.on = true;
    ticks(1);
    PURR_CHECK(IN(UNITY, C, 0, 0, 0) && told(UNITY, 10, 100, 10) && told(PLAIN, 0, 100, 10));
    purr_world_free(&w);
    for (int passes = 0; passes < 2; passes++) {
        start();
        go(play(B));
        ticks(3);
        go(passes ? fade(A, 0.25f) : play_at(B, 4.0f / 16));
        go(play(C));
        PURR_CHECK(IN(UNITY | PLAIN, C, 0, 0, 0) && told(UNITY, passes ? 0 : 10, 100, passes ? 11 : 10) && told(PLAIN, 0, 100, passes ? 11 : 10));
        purr_world_free(&w);
    }
}

// ...and so does a transition that another interrupts, by the one it goes to as well: the state that played is still the one
PURR_TEST(a_transition_that_is_interrupted_holds_what_was_shown)
{
    start();
    w.Asked.way = true;
    ticks(3); // Begun at the end of a step, it's a step on its way in the next
    w.Asked.way = false;
    PURR_CHECK(is(UNITY | PLAIN, A, 4.0f / 16, B, 2.0f / 16, 0.5f, 0.5f * 4, 0.5f * 102));
    w.Asked.over = true;
    ticks(1);
    PURR_CHECK(is(UNITY, A, 5.0f / 16, C, 0, 0, 0.5f * 4, 0.5f * 102) && w.Seen.plain.state == B);
    ticks(1);
    PURR_CHECK(is(UNITY, A, 5.0f / 16, C, 2.0f / 16, 0.25f, 0.75f * 2 + 0.25f * 2, 0.75f * 51));
    ticks(3);
    PURR_CHECK(IN(UNITY, C, 8.0f / 16, 8, 0));
    purr_world_free(&w);
}

// As measured in the editor at 60 ticks a second: it counts how much is through in floats, a step at a time
PURR_TEST(a_fade_ends_in_the_step_that_it_ends_in_in_unity)
{
    static const struct { float seconds; int steps; } FADES[] = {{0.05f, 3}, {0.1f, 6}, {0.15f, 9}, {0.2f, 13}, {0.25f, 15}, {0.3f, 18}, {0.5f, 30}, {1, 61}};
    for (size_t i = 0; i < sizeof FADES / sizeof *FADES; i++) {
        begin(1.0f / 60.0f);
        purr_world_tick(&w);
        go(fade(B, FADES[i].seconds));
        int steps = 1;
        for (; w.Seen.unity.next == B && steps < 100; steps++) purr_world_tick(&w);
        if (steps != FADES[i].steps) printf("    %g s: %d steps, not %d\n", (double)FADES[i].seconds, steps, FADES[i].steps);
        PURR_CHECK(steps == FADES[i].steps);
        purr_world_free(&w);
    }
}

PURR_TEST(a_way_out_of_it_is_looked_for_once_its_start_was_shown)
{
    start();
    w.Asked.on = true;
    go(play(B));
    PURR_CHECK(IN(UNITY, B, 0, 0, 100) && told(UNITY, 1, 10, 1));
    PURR_CHECK(w.Seen.plain.state == C);
    ticks(1);
    PURR_CHECK(IN(UNITY, C, 0, 0, 0) && told(UNITY, 0, 100, 10));
    purr_world_free(&w);
}

// Unity plays a whole step into what it shows first: root motion and events from before the start, but none of a round before
PURR_TEST(unity_plays_a_step_into_the_start)
{
    start();
    go(play_at(WALKS, 0.5f));
    PURR_CHECK(near(w.Seen.unity.walked, 2.0f / 16) && near(w.Seen.plain.walked, 0) && near(w.Seen.goesOn.walked, 6.0f / 16));
    ticks(1);
    PURR_CHECK(near(w.Seen.unity.walked, 6.0f / 16) && near(w.Seen.plain.walked, 6.0f / 16));
    go(play_at(WALKS, 0));
    PURR_CHECK(near(w.Seen.unity.walked, 6.0f / 16) && near(w.Seen.plain.walked, 0)); // (The end of the loop)
    go(play_at(B, 5.0f / 16));
    PURR_CHECK(told(UNITY, 10, 10, 100) && told(PLAIN, 0, 10, 100) && told(GOES_ON, 0, 10, 100));
    go(play_at(B, 0));
    PURR_CHECK(told(UNITY | PLAIN | GOES_ON, 1, 10, 10));
    purr_world_free(&w);
}

// Unity counts a state's time without its Cycle Offset
PURR_TEST(a_cycle_offset_is_past_the_time_it_is_played_at)
{
    start();
    go(play(OFFSET));
    PURR_CHECK(IN(UNITY, OFFSET, 0, 0, 104) && w.Seen.plain.place.y == 104);
    go(play_at(OFFSET, 0.25f));
    PURR_CHECK(IN(UNITY, OFFSET, 0.25f, 0, 108));
    ticks(1);
    PURR_CHECK(IN(UNITY, OFFSET, 5.0f / 16, 0, 109));
    purr_world_free(&w);
}

PURR_TEST(asked_for_before_the_first_step)
{
    begin(1.0f / 16.0f);
    go(play(B));
    PURR_CHECK(IN(UNITY | PLAIN, B, 0, 0, 100) && IN(GOES_ON, B, 1.0f / 16, 0, 101));
    purr_world_free(&w);
    // Unity fades from the default state, which others aren't in yet
    begin(1.0f / 16.0f);
    go(fade(B, 0.25f));
    PURR_CHECK(is(UNITY, A, 1.0f / 16, B, 0, 0.25f, 0.75f, 25));
    PURR_CHECK(IN(PLAIN, B, 0, 0, 100) && IN(GOES_ON, B, 1.0f / 16, 0, 101));
    purr_world_free(&w);
}

// What code that runs after the animator asks for is heard in its next step: a world that was copied, or sent to a player
// who joins, in between goes there too
PURR_TEST(what_waits_for_the_next_step_is_kept_with_the_world)
{
    for (int fades = 0; fades < 2; fades++) {
        start();
        w.Asked.late = true;
        go(fades ? fade(B, 0.25f) : play_at(B, 0.5f));
        PURR_CHECK(IN(UNITY | PLAIN | GOES_ON, A, 2.0f / 16, 2, 0));
        static purr_world back, joined;
        purr_world_copy(&back, &w);
        const uint32_t size = purr_world_pack(&w, NULL, 0);
        uint8_t *const bytes = malloc(size);
        PURR_REQUIRE(bytes && purr_world_pack(&w, bytes, size) == size);
        PURR_REQUIRE(purr_world_unpack(&joined, bytes, size));
        free(bytes);
        for (int i = 0; i < 6; i++) {
            purr_world_tick(&w);
            purr_world_tick(&back);
            purr_world_tick(&joined);
            PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&w) && purr_world_hash(&joined) == purr_world_hash(&w));
            if (i == 0 && fades) PURR_CHECK(is(UNITY | PLAIN, A, 3.0f / 16, B, 0, 0.25f, 0.75f * 3, 25));
            if (i == 0 && !fades) PURR_CHECK(IN(UNITY | PLAIN, B, 0.5f, 0, 108) && IN(GOES_ON, B, 9.0f / 16, 0, 109));
        }
        purr_world_free(&joined);
        purr_world_free(&back);
        purr_world_free(&w);
    }
}
