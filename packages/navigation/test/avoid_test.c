#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "avoid.h"
#include "purr_test.h"

#ifdef NAVIGATION_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// Agents, followers and avoiders going around each other (avoid.purr, avoidance.purr), against bounds with some room: how far they
// come to stand in each other, when they arrive, and that nobody's stuck.

static purr_world w;

enum { GO = 1, STOP, GO_ON, WARP, MOVE, DISABLE, ENABLE, OFF, ON, DESTROY, REMOVE };

typedef struct {
    float deepest; // the most two stood in each other, as a share of how far apart they'd stand
    float off; // the farthest off its ground anybody was
    int arrived, last; // how many, and the tick the last of them did
    int searched, most; // whole searches for a path, of all and of the one with most
    int count;
} Seen_all;

// (One that isn't there, as in the tick that makes them, is all zero)
static const Seen *of(int id)
{
    static const Seen NOBODY;
    for (int i = 0; i < purr_list_count(w.Log.all); i++) {
        const Seen *s = (const Seen *)purr_list_at(w.Log.all, i, sizeof(Seen));
        if (s->id == id) return s;
    }
    return &NOBODY;
}

static float across(purr_float3 a, purr_float3 b) { return hypotf(a.x - b.x, a.z - b.z); }
static float fast(purr_float3 v) { return hypotf(v.x, v.z); }
static bool finite3(purr_float3 v) { return isfinite(v.x) && isfinite(v.y) && isfinite(v.z); }

static void start(Play play, Navigation_Avoidance quality, float half)
{
    memset(&w, 0, sizeof w);
    purr_world_init(&w, 1.0f / 60.0f);
    w.Setup.play = play;
    w.Setup.quality = quality;
    w.Setup.half = half;
    w.Setup.priority = 50;
}

// So many ticks, from the `from`th on what `all` says: or, `until` they've all arrived, up to a second after that
static Seen_all go(int ticks, int from, bool until)
{
    Seen_all all = {0};
    for (int t = 0, there = 0; t < ticks && there < 60; t++) {
        purr_world_tick(&w);
        all.count = purr_list_count(w.Log.all);
        if (until && t > 2 && w.Log.arrived == all.count) there++;
        if (t >= from) all.deepest = fmaxf(all.deepest, w.Log.deepest);
        for (int i = 0; i < all.count; i++) {
            const Seen *s = (const Seen *)purr_list_at(w.Log.all, i, sizeof(Seen));
            if (t > 2) all.off = fmaxf(all.off, s->off);
            if (!finite3(s->at) || !finite3(s->velocity)) all.off = INFINITY;
        }
    }
    for (int i = 0; i < all.count; i++) {
        const Seen *s = (const Seen *)purr_list_at(w.Log.all, i, sizeof(Seen));
        all.searched += s->searched;
        if (s->searched > all.most) all.most = s->searched;
    }
    all.arrived = w.Log.arrived;
    all.last = w.Log.last;
    return all;
}

static Seen_all run(int ticks, int from) { return go(ticks, from, false); }

static Seen_all play(const char *name, Play scenario, Navigation_Avoidance quality, float half, float seconds)
{
    start(scenario, quality, half);
    const Seen_all all = go((int)(seconds * 60), 0, true);
    printf("    %-22s %2d of %2d arrived by %5.2f s, %4.1f%% deep, %d searches (%d of one), %.4f off the ground\n", name, all.arrived, all.count, (double)all.last / 60,
           (double)all.deepest * 100, all.searched, all.most, (double)all.off);
    return all;
}

static void order(int id, int what, purr_float3 to)
{
    w.Setup.order = what;
    w.Setup.who = id;
    w.Setup.to = to;
    purr_world_tick(&w);
}

#define HIGH Navigation_Avoidance_High

// ---------------------------------------------------------------- two

PURR_TEST(avoid_two_head_on)
{
    // Straight at each other: 16 m at 3.5 m/s are 4.6 s, and they take less than half a second more
    static const struct { const char *name; Navigation_Avoidance quality; float half, by; } HOW[] = {
        {"open", HIGH, 0, 5.3f}, {"3 m wide", HIGH, 1.5f, 5.3f}, {"1.2 m wide", HIGH, 0.6f, 5.6f},
        {"good", Navigation_Avoidance_Good, 0, 5.3f}, {"medium", Navigation_Avoidance_Medium, 0, 5.3f}, {"low", Navigation_Avoidance_Low, 0, 5.4f}, {"none", Navigation_Avoidance_None, 0, 6.5f},
    };
    for (int i = 0; i < (int)(sizeof HOW / sizeof *HOW); i++) {
        const Seen_all all = play(HOW[i].name, Play_Pair, HOW[i].quality, HOW[i].half, 7);
        PURR_CHECK(all.arrived == 2 && all.last < HOW[i].by * 60 && all.deepest < 0.02f && all.off < 0.01f && all.most == 1);
        purr_world_free(&w);
    }
}

PURR_TEST(avoid_one_that_matters_more_goes_straight)
{
    start(Play_Pair, HIGH, 0);
    w.Setup.priority = 10;
    float aside = 0, other = 0, deepest = 0;
    for (int t = 0; t < 360; t++) {
        purr_world_tick(&w);
        aside = fmaxf(aside, fabsf(of(0)->at.z));
        other = fmaxf(other, fabsf(of(1)->at.z));
        deepest = fmaxf(deepest, w.Log.deepest);
    }
    PURR_CHECK(aside < 0.001f && other > 0.95f && deepest < 0.02f && w.Log.arrived == 2);
    purr_world_free(&w);
}

// Exactly straight at one who stands: each goes past to the same side, and past one that doesn't do the half that's left to it
PURR_TEST(avoid_straight_at_one_who_stands)
{
    static const char *const KINDS[] = {"agents", "followers", "avoiders", "...over ground"};
    for (int turn = 0; turn < 6; turn++) {
        start(Play_Straight, HIGH, 0);
        w.Setup.seed = turn;
        run(2, 0);
        float left[4] = {0}, right[4] = {0}, deepest = 0;
        int last[4] = {0};
        purr_float3 from[32] = {0};
        for (int i = 0; i < 32; i++) from[i] = of(i)->at;
        for (int t = 0; t < 5 * 60; t++) {
            purr_world_tick(&w);
            deepest = fmaxf(deepest, w.Log.deepest);
            for (int i = 0; i < 32; i++) {
                const purr_float3 at = of(i)->at;
                const float aside = (at.z - from[i].z) * cosf((float)turn * 0.4f) - (at.x - from[i].x) * sinf((float)turn * 0.4f);
                if (i % 2 == 0) { left[i / 8] = fmaxf(left[i / 8], aside); right[i / 8] = fmaxf(right[i / 8], -aside); }
                if (i % 2 == 0 && fast(of(i)->velocity) > 0.5f) last[i / 8] = t;
                if (i % 8 != 1 && i % 2 == 1) PURR_CHECK(across(at, from[i]) == 0);
            }
        }
        for (int k = 0; k < 4; k++) {
            if (turn == 0) printf("    %-15s there by %.2f s, %.2f m aside\n", KINDS[k], (double)last[k] / 60, (double)fmaxf(left[k], right[k]));
            PURR_CHECK(last[k] < 4.2f * 60 && fminf(left[k], right[k]) < 0.1f && fmaxf(left[k], right[k]) > 0.9f);
        }
        PURR_CHECK(w.Log.arrived == 32 && deepest < 0.05f);
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- many

PURR_TEST(avoid_groups_go_through_each_other)
{
    const Seen_all open = play("25 against 25", Play_Groups, HIGH, 0, 28);
    PURR_CHECK(open.arrived >= 45 && open.deepest < 0.12f && open.off < 0.01f && open.most <= 3);
    // Where each ends, to the bit, on every platform: another only where how they go around each other was changed
    uint64_t hash = UINT64_C(0xcbf29ce484222325);
    for (int i = 0; i < 50; i++) {
        const purr_float3 at = of(i)->at;
        uint32_t bits[3];
        memcpy(bits, &at, sizeof bits);
        for (int k = 0; k < 3; k++) hash = (hash ^ bits[k]) * UINT64_C(0x100000001b3);
    }
    if (hash != UINT64_C(0xb68642644ee57ea3)) printf("    they end as 0x%016llx\n", (unsigned long long)hash);
    PURR_CHECK(hash == UINT64_C(0xb68642644ee57ea3));
    purr_world_free(&w);
    const Seen_all tight = play("...in 8 m", Play_Groups, HIGH, 3.5f, 24);
    PURR_CHECK(tight.arrived >= 32 && tight.deepest < 0.15f && tight.off < 0.01f && tight.most <= 3);
    purr_world_free(&w);
}

// The worse one looks ahead, the later it turns, and still nobody comes to stand in another
PURR_TEST(avoid_each_quality_keeps_apart)
{
    static const Navigation_Avoidance ALL[] = {Navigation_Avoidance_None, Navigation_Avoidance_Low, Navigation_Avoidance_Medium, Navigation_Avoidance_Good, HIGH};
    static const char *const NAMES[] = {"none", "low", "medium", "good", "high"};
    float turned[5];
    for (int i = 0; i < 5; i++) {
        const Seen_all all = play(NAMES[i], Play_Groups, ALL[i], 0, 7);
        PURR_CHECK(all.deepest < 0.16f && all.off < 0.01f);
        purr_world_free(&w);
        // How far apart two that come at each other are as they begin to turn
        start(Play_Pair, ALL[i], 0);
        turned[i] = 0;
        for (int t = 0; t < 300 && turned[i] == 0; t++) {
            purr_world_tick(&w);
            if (fabsf(of(0)->velocity.z) > 0.02f) turned[i] = across(of(0)->at, of(1)->at);
        }
        purr_world_free(&w);
    }
    printf("    they begin to turn %.2f, %.2f, %.2f, %.2f and %.2f m apart\n", (double)turned[0], (double)turned[1], (double)turned[2], (double)turned[3], (double)turned[4]);
    PURR_CHECK(turned[0] < turned[1] && turned[1] < turned[2] && turned[2] < turned[3] && turned[3] < turned[4]);
}

PURR_TEST(avoid_through_a_door_from_both_sides)
{
    // Each time they stand a little differently
    for (int seed = 1; seed <= 3; seed++) {
        start(Play_Doorway, HIGH, 0);
        w.Setup.seed = seed;
        const Seen_all all = go(32 * 60, 0, true);
        printf("    door: %d of 12 arrived by %.2f s, %.1f%% deep, %d searches\n", all.arrived, (double)all.last / 60, (double)all.deepest * 100, all.searched);
        PURR_CHECK(all.arrived == 12 && all.deepest < 0.08f && all.off < 0.01f && all.most <= 8);
        purr_world_free(&w);
    }
}

PURR_TEST(avoid_all_to_one_place)
{
    const Seen_all all = play("30 to one place", Play_OneGoal, HIGH, 0, 15);
    PURR_CHECK(all.deepest < 0.08f && all.off < 0.01f && all.most == 1);
    float farthest = 0;
    for (int i = 0; i < 30; i++) farthest = fmaxf(farthest, across(of(i)->at, purr_f3(0, 0, 0)));
    PURR_CHECK(farthest < 6); // they're all around it
    purr_world_free(&w);
}

PURR_TEST(avoid_one_goes_through_a_crowd_that_stands)
{
    const Seen_all walks = play("through 49", Play_Through, HIGH, 0, 9);
    PURR_CHECK(walks.arrived == 50 && walks.last < 7.8f * 60 && walks.deepest < 0.05f); // 24 m at 3.5 m/s are 6.9 s
    // Those who weren't in its way stand where they did, the rest near there, and nobody still moves
    for (int i = 0; i < 49; i++) {
        const float moved = across(of(i)->at, purr_f3((float)(i % 7) * 1.4f - 4.2f, 0, (float)(i / 7) * 1.4f - 4.2f));
        PURR_CHECK(moved < (i < 3 ? 0.001f : 5));
        PURR_CHECK(fast(of(i)->velocity) == 0 && fast(of(i)->over) == 0 && of(i)->remaining == 0);
    }
    purr_world_free(&w);
    const Seen_all driven = play("...moved by code", Play_Driven, HIGH, 0, 8);
    PURR_CHECK(across(of(49)->at, purr_f3(12, 0, 0)) < 0.2f && fabsf(of(49)->at.z) < 0.001f && driven.deepest < 0.12f); // it never stepped aside
    purr_world_free(&w);
}

// ---------------------------------------------------------------- the ground

PURR_TEST(avoid_only_those_on_ones_floor)
{
    start(Play_Bridge, HIGH, 0);
    run(3, 0);
    float aside = 0, slope = 0, nearest = 100;
    for (int t = 0; t < 420; t++) {
        purr_world_tick(&w);
        aside = fmaxf(aside, fmaxf(fabsf(of(0)->at.z), fabsf(of(1)->at.x))); // one on the bridge as the other goes under it
        slope = fmaxf(slope, fabsf(of(2)->at.z));
        nearest = fminf(nearest, across(of(2)->at, of(3)->at));
    }
    PURR_CHECK(w.Log.arrived == 4 && aside < 0.001f && slope > 0.4f && nearest > 0.98f);
    purr_world_free(&w);
}

PURR_TEST(avoid_on_ground_that_moves)
{
    start(Play_Ferry, HIGH, 0);
    float deepest = 0, aside = 0;
    for (int t = 0; t < 1200; t++) {
        purr_world_tick(&w);
        deepest = fmaxf(deepest, w.Log.deepest);
        // One at rest at the deck's edge is seen to go as the deck does, and steps aside with the one on the shore it comes by
        if (t == 30) PURR_CHECK(fabsf(of(4)->seen.x - 3) < 0.1f && fast(of(4)->over) < 0.5f);
        if (t == 150) aside = of(4)->at.z - of(2)->at.z;
    }
    printf("    on a deck: %.1f%% deep, two that passed came to be %.2f m apart sideways\n", (double)deepest * 100, (double)aside);
    PURR_CHECK(w.Log.arrived == 5 && w.Log.last < 9 * 60 && deepest < 0.05f && aside > 0.9f && aside < 1.5f);
    // The two on the deck are where they were sent on it
    PURR_CHECK(across(of(0)->at, of(1)->at) > 5.9f && across(of(0)->at, of(1)->at) < 6.1f);
    purr_world_free(&w);
}

// Someone at the corner of its path: it goes past them on the outside, whether they step aside or matter more
PURR_TEST(avoid_one_who_stands_at_a_corner)
{
    for (int priority = 10; priority <= 50; priority += 40) {
        start(Play_Corner, HIGH, 0);
        w.Setup.priority = priority;
        const Seen_all all = run(9 * 60, 0);
        printf("    a corner with one of priority %d at it: by %.2f s, %d searches\n", priority, (double)all.last / 60, all.searched);
        PURR_CHECK(across(of(0)->at, purr_f3(6, 0, -6)) < 0.01f && all.last < 8 * 60 && all.deepest < 0.03f && all.most <= 3 && all.off < 0.01f);
        if (priority == 10) PURR_CHECK(across(of(1)->at, purr_f3(-0.5f, 0, 0)) < 0.001f);
        purr_world_free(&w);
    }
}

// Along an edge and round its end with nobody near, it walks as if there were nothing to go around
PURR_TEST(avoid_nobody_near_an_edge)
{
    start(Play_Alone, HIGH, 0);
    for (int t = 0; t < 40; t++) purr_world_tick(&w);
    for (int t = 0; t < 80; t++) {
        purr_world_tick(&w);
        PURR_CHECK(fabsf(fast(of(0)->velocity) - 3.5f) < 0.01f);
    }
    const Seen_all all = run(7 * 60, 0);
    PURR_CHECK(all.arrived == 1 && all.last < 6.8f * 60 && all.most == 1); // 19 m and two bends
    purr_world_free(&w);
}

// Moved by their own code, which nothing else keeps on the ground
PURR_TEST(avoid_edges_by_a_walker)
{
    const Seen_all wide = play("walkers in 6 m", Play_Walled, HIGH, 3, 20);
    PURR_CHECK(wide.arrived >= 18 && wide.off < 0.01f && wide.deepest < 0.1f);
    purr_world_free(&w);
    const Seen_all tight = play("...in 3 m", Play_Walled, HIGH, 1.5f, 10);
    PURR_CHECK(tight.arrived >= 8 && tight.off < 0.01f && tight.deepest < 0.15f);
    purr_world_free(&w);
}

// In a jump the edges are still those of the ground under it, and past one it's led no further out
PURR_TEST(avoid_edges_in_the_air_and_past_them)
{
    for (int placed = 0; placed < 2; placed++) {
        float out[3] = {0}, low[3] = {0}, high = 0;
        for (int how = 0; how < 3; how++) {
            start(Play_Jump, HIGH, how == 2 ? 1.6f : 1.3f); // the ground's edge is at 1.5
            w.Setup.room = how == 1 ? 1.2f : 0;
            w.Setup.volume = placed;
            run(2, 0);
            low[how] = 9;
            for (int t = 0; t < 240; t++) {
                purr_world_tick(&w);
                out[how] = fmaxf(out[how], fmaxf(of(0)->at.z, of(1)->at.z));
                low[how] = fminf(low[how], fminf(of(0)->at.z, of(1)->at.z));
                high = fmaxf(high, fabsf(of(0)->at.y - (how == 1 ? 1.2f : 0)));
            }
            PURR_CHECK(w.Log.arrived == 2 && w.Log.deepest < 0.02f);
            purr_world_free(&w);
        }
        printf("    %-22s out to %.3f, %.3f in the air, %.3f from past it, and aside to %.2f, %.2f, %.2f\n", placed ? "its walker elsewhere" : "its walker nowhere", (double)out[0],
               (double)out[1], (double)out[2], (double)low[0], (double)low[1], (double)low[2]);
        PURR_CHECK(out[0] < 1.501f && fabsf(out[1] - out[0]) < 0.001f && fabsf(low[1] - low[0]) < 0.001f && out[2] < 1.601f && low[0] < 0.7f && high == 0);
    }
}

// ---------------------------------------------------------------- those that stand

PURR_TEST(avoid_one_at_rest_makes_way)
{
    start(Play_Standing, HIGH, 0);
    const Seen_all all = run(8 * 60, 60);
    PURR_CHECK(across(of(0)->at, purr_f3(6, 0, 0)) < 0.01f && all.deepest < 0.05f);
    for (int i = 1; i < 6; i++) {
        const float moved = across(of(i)->at, purr_f3((float)i * 1.5f - 4.5f, 0, 0));
        PURR_CHECK(fast(of(i)->velocity) == 0 && of(i)->remaining == 0 && fast(of(i)->desired) == 0);
        PURR_CHECK(i == 5 ? moved < 0.001f : moved < 2); // one that matters more stays
    }
    // Two that touched, with nobody near, are apart and at rest
    PURR_CHECK(across(of(6)->at, of(7)->at) > 0.99f && across(of(6)->at, of(7)->at) < 1.1f && fast(of(6)->velocity) == 0 && fast(of(7)->velocity) == 0);
    purr_world_free(&w);
    // Twenty in one place part, each its own way
    const Seen_all heap = play("20 in one place", Play_Heap, HIGH, 0, 1);
    PURR_CHECK(heap.count == 20);
    PURR_CHECK(run(4 * 60, 60).deepest < 0.03f);
    for (int i = 0; i < 20; i++) PURR_CHECK(fast(of(i)->velocity) == 0 && across(of(i)->at, purr_f3(0, 0, 0)) < 6);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- followers, that code moves

PURR_TEST(avoid_followers_go_as_theyre_told_is_safe)
{
    // How one goes changes at once there, and they hardly touch, as with Godot's own solver
    const Seen_all all = play("followers", Play_Followers, HIGH, 0, 14);
    PURR_CHECK(all.arrived >= 42 && all.deepest < 0.05f);
    purr_world_free(&w);
    start(Play_Most, HIGH, 0);
    w.Setup.most = 40; // more than 10, and all 24 of them count
    const Seen_all most = run(8 * 60, 0);
    PURR_CHECK(most.deepest < 0.05f);
    purr_world_free(&w);
}

PURR_TEST(avoid_followers_by_layer_and_height)
{
    start(Play_Layers, HIGH, 0);
    run(3, 0);
    float aside[10] = {0};
    for (int t = 0; t < 360; t++) {
        purr_world_tick(&w);
        for (int i = 0; i < 10; i++) aside[i] = fmaxf(aside[i], fabsf(of(i)->at.z - (float)(i / 2 * 10)));
    }
    PURR_CHECK(aside[0] > 0.4f && aside[1] > 0.4f); // they see each other
    PURR_CHECK(aside[2] < 0.001f && aside[3] < 0.001f); // ...on a layer neither looks at
    PURR_CHECK(aside[4] < 0.001f && aside[5] < 0.001f); // ...on one they leave out
    PURR_CHECK(aside[6] > 0.75f && aside[7] < 0.001f); // one matters more
    PURR_CHECK(aside[8] < 0.001f && aside[9] < 0.001f); // one doesn't avoid, so nobody sees it
    PURR_CHECK(of(0)->at.y > 2.9f && of(2)->at.y == 0); // up as was wanted, or not at all
    purr_world_free(&w);
}

PURR_TEST(avoid_flyers_in_all_directions)
{
    const Seen_all all = play("flyers", Play_Flyers, HIGH, 0, 7);
    PURR_CHECK(all.arrived == 16 && all.last < 6 * 60 && all.deepest < 0.03f);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- who's seen

PURR_TEST(avoid_those_that_are_there)
{
    const purr_float3 none = purr_f3(0, 0, 0);
    start(Play_Seen, HIGH, 0);
    run(3, 0);
    PURR_CHECK(of(1)->layers == 1);
    // Off, disabled, or destroyed, nobody goes around it: it's walked straight through
    static const int GONE[] = {DISABLE, OFF, DESTROY, REMOVE};
    for (int i = 0; i < 4; i++) {
        purr_world_free(&w);
        start(Play_Seen, HIGH, 0);
        run(3, 0);
        order(1, GONE[i], none);
        order(0, GO, purr_f3(6, 0, 0));
        float aside = 0;
        for (int t = 0; t < 150; t++) {
            purr_world_tick(&w);
            aside = fmaxf(aside, fabsf(of(0)->at.z));
        }
        PURR_CHECK(aside == 0 && across(of(0)->at, purr_f3(6, 0, 0)) < 0.01f);
        if (GONE[i] == DISABLE || GONE[i] == REMOVE) PURR_CHECK(of(1)->layers == 0);
        if (GONE[i] == DISABLE || GONE[i] == OFF) {
            // ...and once it's back, it's gone around again
            order(1, GONE[i] == DISABLE ? ENABLE : ON, none);
            order(0, GO, none);
            for (int t = 0; t < 150; t++) {
                purr_world_tick(&w);
                aside = fmaxf(aside, fabsf(of(0)->at.z));
            }
            PURR_CHECK(aside > 0.3f && of(1)->layers == 1);
        }
    }
    purr_world_free(&w);
    // Warped or put elsewhere, it's seen there from that tick on, and not to come from where it was at any speed
    for (int how = WARP; how <= MOVE; how++) {
        start(Play_Seen, HIGH, 0);
        run(3, 0);
        order(1, how, purr_f3(0.5f, 0, 0));
        run(1, 0);
        PURR_CHECK(across(of(0)->at, of(1)->at) > 0.5f && fast(of(1)->seen) < 4);
        run(60, 0);
        PURR_CHECK(across(of(0)->at, of(1)->at) > 0.98f && across(of(0)->at, none) < 1.1f && fast(of(0)->velocity) == 0);
        purr_world_free(&w);
    }
    // One that's told to stop on its way stops, makes way, and goes on
    start(Play_Seen, HIGH, 0);
    run(3, 0);
    order(0, GO, purr_f3(-8, 0, 0));
    run(60, 0);
    order(0, STOP, none);
    run(60, 0);
    const purr_float3 stood = of(0)->at;
    PURR_CHECK(fast(of(0)->velocity) == 0 && of(0)->any && of(0)->remaining > 1);
    order(1, GO, purr_f3(-12, 0, 0));
    run(400, 0);
    PURR_CHECK(across(of(1)->at, purr_f3(-12, 0, 0)) < 0.01f && fast(of(0)->velocity) == 0 && of(0)->any);
    PURR_CHECK(across(of(0)->at, stood) > 0.1f && across(of(0)->at, stood) < 2);
    order(0, GO_ON, none);
    run(300, 0);
    PURR_CHECK(across(of(0)->at, purr_f3(-8, 0, 0)) < 0.01f && !of(0)->any && of(0)->searched <= 2);
    purr_world_free(&w);
}

// An Agent is what others see of an object that has an Avoider or a Follower too, while it's on
PURR_TEST(avoid_one_with_two_of_them)
{
    start(Play_Mixed, HIGH, 0);
    run(3, 0);
    PURR_CHECK(of(0)->layers == 1 && of(1)->layers == 1);
    order(0, DISABLE, purr_f3(0, 0, 0));
    order(1, DISABLE, purr_f3(0, 0, 0));
    run(2, 0);
    PURR_CHECK(of(0)->layers == 2 && of(1)->layers == 4);
    order(0, REMOVE, purr_f3(0, 0, 0));
    order(1, ENABLE, purr_f3(0, 0, 0));
    run(2, 0);
    PURR_CHECK(of(0)->layers == 2 && of(1)->layers == 1);
    purr_world_free(&w);
}

// No radius, no speed, no numbers: nobody goes to a place that is none, and the rest go on
PURR_TEST(avoid_by_numbers_that_are_none)
{
    for (int volume = 0; volume < 2; volume++) {
        start(Play_Odd, HIGH, 0);
        w.Setup.volume = volume;
        const Seen_all all = run(5 * 60, 0);
        PURR_CHECK(all.count == 14 && isfinite(all.off) && all.off < 0.01f);
        for (int i = 0; i < 14; i++) PURR_CHECK(across(of(i < 8 ? i : i + 2)->at, purr_f3(0, 0, 0)) < 30);
        purr_world_free(&w);
    }
}

// Two points in one place: the tick ends, and both get where they go
PURR_TEST(avoid_two_with_no_radius_in_one_place)
{
    for (int volume = 0; volume < 2; volume++) {
        start(Play_Points, HIGH, 0);
        w.Setup.volume = volume;
        run(3 * 60, 0);
        for (int i = 0; i < 2; i++) PURR_CHECK(across(of(i)->at, purr_f3(3, 0, 0)) < 0.2f);
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- the same everywhere

static void crowd(purr_world *of_it)
{
    memset(of_it, 0, sizeof *of_it);
    purr_world_init(of_it, 1.0f / 60.0f);
    of_it->Setup.play = Play_Many;
    of_it->Setup.quality = HIGH;
    of_it->Setup.count = 200;
    of_it->Setup.room = 24;
}

// Rolled back and played again, and for one who joins in the middle
PURR_TEST(avoid_the_same_again)
{
    static purr_world kept, joined;
    crowd(&w);
    memset(&kept, 0, sizeof kept);
    for (int t = 0; t < 90; t++) purr_world_tick(&w);
    purr_world_copy(&kept, &w);
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL && purr_world_pack(&w, bytes, size) == size && purr_world_unpack(&joined, bytes, size));
    free(bytes);
    uint64_t hashes[60];
    for (int t = 0; t < 60; t++) {
        purr_world_tick(&w);
        hashes[t] = purr_world_hash(&w);
    }
    purr_world_copy(&w, &kept);
    for (int t = 0; t < 60; t++) {
        purr_world_tick(&w);
        purr_world_tick(&joined);
        PURR_REQUIRE(purr_world_hash(&w) == hashes[t] && purr_world_hash(&joined) == hashes[t]);
    }
    purr_world_free(&w);
    purr_world_free(&kept);
    purr_world_free(&joined);
}

#ifdef NAVIGATION_TEST_JOBS
PURR_TEST(avoid_the_same_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    static purr_world b;
    crowd(&w);
    crowd(&b);
    for (int t = 0; t < 120; t++) {
        purr_world_tick(&w);
        purr_world_tick_on(&b, jobs);
        PURR_REQUIRE(purr_world_hash(&w) == purr_world_hash(&b));
    }
    purr_world_free(&w);
    purr_world_free(&b);
}
#endif
