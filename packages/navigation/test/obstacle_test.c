#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "obstacle.h"
#include "purr/time.h"
#include "purr_test.h"

#ifdef NAVIGATION_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// A sanitizer slows some of a tick down much more than the rest, so how two ticks compare is left to the other builds
#if defined(__SANITIZE_ADDRESS__) || defined(__SANITIZE_THREAD__)
#define SANITIZED 1
#elif defined(__has_feature)
#if __has_feature(address_sanitizer) || __has_feature(thread_sanitizer)
#define SANITIZED 1
#endif
#endif
#ifndef SANITIZED
#define SANITIZED 0
#endif

// Obstacles (obstacle.purr): what they cut in the ground and when, and what those who walk it do about it.

static purr_world w;

#define AGENT Kinds_Agent
#define FOLLOWER Kinds_Follower
#define STRIDER Kinds_Strider

static void start(purr_world *world, Play play, Kinds kind, int count, bool other)
{
    memset(world, 0, sizeof *world);
    purr_world_init(world, 1.0f / 50.0f);
    world->Setup.play = play;
    world->Setup.kind = kind;
    world->Setup.count = count;
    world->Setup.other = other;
}

static const Seen *of(int id)
{
    static const Seen NOBODY = {.arrived = -1};
    for (int i = 0; i < purr_list_count(w.Log.all); i++) {
        const Seen *s = (const Seen *)purr_list_at(w.Log.all, i, sizeof(Seen));
        if (s->id == id) return s;
    }
    return &NOBODY;
}

static const Cut *cut(int ground)
{
    static const Cut NONE;
    return ground < purr_list_count(w.Log.cuts) ? (const Cut *)purr_list_at(w.Log.cuts, ground, sizeof(Cut)) : &NONE;
}

static void run(int ticks) { for (int i = 0; i < ticks; i++) purr_world_tick(&w); }

static void order(int who, Orders what, purr_float3 to)
{
    w.Setup.order = what;
    w.Setup.who = who;
    w.Setup.to = to;
    purr_world_tick(&w);
    w.Setup.order = Orders_None;
}

static void told(int who, Orders what) { order(who, what, (purr_float3){0}); }

static void ask(float x, float z, float tox, float toz)
{
    w.Asks.on = true;
    w.Asks.from = (purr_float3){x, 0, z};
    w.Asks.to = (purr_float3){tox, 0, toz};
}

static void outline(const purr_float2 *corners, int count)
{
    w.Setup.shape = Navigation_ObstacleShape_Outline;
    for (int i = 0; i < count; i++) *(purr_float2 *)purr_list_add(&w.Setup.outline, sizeof *corners, 0) = corners[i];
}

// ---------------------------------------------------------------- a door

PURR_TEST(obstacle_door_shuts_on_those_who_have_another_way)
{
    for (int kind = 0; kind < 3; kind++) {
        start(&w, Play_Doors, (Kinds)kind, 6, true);
        ask(-3, 0, 3, 0);
        w.Setup.still = false;
        run(50);
        PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - 6) < 0.001f && !w.Log.blocked && w.Log.meshes == 0);
        told(0, Orders_Shut);
        // It's cut in this very tick, and all who were to go through it have another way
        PURR_CHECK(cut(0)->holes == 1 && w.Log.meshes == 1 && w.Log.status == Navigation_PathStatus_Complete && w.Log.length > 15);
        PURR_CHECK(w.Log.blocked && fabsf(w.Log.hit.x - -0.7f) < 0.001f);
        PURR_CHECK(w.Log.early == Navigation_PathStatus_Complete); // (asked before that, it was open)
        w.Asks.on = false;
        float through = 0, fastest = 0;
        for (int t = 0; t < 600 && w.Log.arrived < 6; t++) {
            purr_world_tick(&w);
            for (int i = 0; i < 6; i++)
                if (fabsf(of(i)->at.x) < 0.3f && fabsf(of(i)->at.z) < 2) through++;
        }
        for (int i = 0; i < 6; i++) fastest = fmaxf(fastest, of(i)->fastest);
        printf("    kind %d: %d of 6 there at %d, %d and %d searches, %.2f m/s at most\n", kind, w.Log.arrived, w.Log.last, of(0)->searched, of(1)->searched, (double)fastest);
        PURR_CHECK(w.Log.arrived == 6 && through == 0 && of(0)->searched == 2 && fastest < 3.6f);
        purr_world_free(&w);
    }
}

// In the first tick that has it too, whichever system is written first
PURR_TEST(obstacle_door_shut_from_the_start_is_known_to_who_asks)
{
    start(&w, Play_Doors, AGENT, 0, false);
    w.Setup.shut = true;
    ask(-3, 0, 3, 0);
    run(2); // (The first makes the scene)
    PURR_CHECK(cut(0)->holes == 1 && w.Log.early == Navigation_PathStatus_Complete);
    PURR_CHECK(w.Log.plain == Navigation_PathStatus_Partial);
    // ...and each tick has that tick's
    told(0, Orders_Open);
    PURR_CHECK(w.Log.early == Navigation_PathStatus_Partial && w.Log.plain == Navigation_PathStatus_Complete);
    told(0, Orders_Shut);
    PURR_CHECK(w.Log.early == Navigation_PathStatus_Complete && w.Log.plain == Navigation_PathStatus_Partial);
    purr_world_free(&w);
}

PURR_TEST(obstacle_door_shuts_and_opens)
{
    for (int kind = 0; kind < 3; kind++) {
        start(&w, Play_Doors, (Kinds)kind, 6, false);
        w.Setup.still = false;
        run(50);
        ask(-3, 0, 3, 0);
        told(0, Orders_Shut);
        PURR_CHECK(w.Log.status == Navigation_PathStatus_Partial);
        w.Asks.on = false;
        run(300);
        // They stand before it, as near to where they go as they can come
        for (int i = 0; i < 6; i++) {
            const Seen *s = of(i);
            PURR_CHECK((s->any ? s->status == Navigation_PathStatus_Partial : kind == 0) && fabsf(s->at.x) > 0.39f && fabsf(s->at.x) < 3 && (s->at.x < 0) == (i % 2 == 0));
        }
        PURR_CHECK(w.Log.arrived == 0);
        told(0, Orders_Open);
        PURR_CHECK(cut(0)->holes == 0 && w.Log.meshes == 0);
        for (int t = 0; t < 1500 && w.Log.arrived < 6; t++) purr_world_tick(&w); // (agents face to face in a door take their time)
        printf("    kind %d: %d of 6 there at %d\n", kind, w.Log.arrived, w.Log.last);
        PURR_CHECK(w.Log.arrived == 6);
        purr_world_free(&w);
    }
}

// Its hole is there and gone as the obstacle is, whatever takes it away, and in the tick after that
PURR_TEST(obstacle_goes_with_its_hole)
{
    start(&w, Play_Doors, AGENT, 0, false);
    run(2);
    PURR_CHECK(cut(0)->holes == 0 && cut(0)->changes == 0 && w.Log.meshes == 0);
    told(0, Orders_Shut);
    PURR_CHECK(cut(0)->holes == 1);
    told(0, Orders_Off); // (what's added or taken away is so at the end of a tick)
    run(1);
    PURR_CHECK(cut(0)->holes == 0 && w.Log.meshes == 0);
    told(0, Orders_On);
    run(1);
    PURR_CHECK(cut(0)->holes == 1 && w.Log.meshes == 1);
    told(0, Orders_Remove);
    run(1);
    PURR_CHECK(cut(0)->holes == 0 && w.Log.meshes == 0);
    w.Setup.carves = true;
    w.Setup.size = (purr_float3){1, 1, 4};
    told(0, Orders_Put);
    run(1);
    PURR_CHECK(cut(0)->holes == 1 && fabsf(cut(0)->bounds.w - 2.5f) < 0.001f);
    // One that has one is changed at once, and isn't there without a size
    w.Setup.size.z = 6;
    told(0, Orders_Put);
    PURR_CHECK(cut(0)->holes == 1 && fabsf(cut(0)->bounds.w - 3.5f) < 0.001f);
    w.Setup.size.z = 0;
    told(0, Orders_Put);
    PURR_CHECK(cut(0)->holes == 1 && fabsf(cut(0)->bounds.w - 3.5f) < 0.001f);
    told(0, Orders_Destroy);
    run(1);
    PURR_CHECK(cut(0)->holes == 0 && w.Log.meshes == 0);
    purr_world_free(&w);
    // Taken off an object that's destroyed in the same tick, and in the tick after it first cut too
    for (int i = 0; i < 4; i++) {
        start(&w, Play_Doors, AGENT, 0, false);
        run(2);
        told(0, Orders_Shut);
        PURR_CHECK(cut(0)->holes == 1);
        if (i < 2) run(3);
        told(0, i % 2 == 0 ? Orders_RemoveDestroy : Orders_DestroyRemove);
        run(1);
        PURR_CHECK(cut(0)->holes == 0 && w.Log.meshes == 0);
        purr_world_free(&w);
    }
}

// Said one after another in one tick, the last word counts: whatever was there, and however it's taken away
PURR_TEST(obstacle_changed_again_in_one_tick)
{
    static const Orders WHAT[] = {Orders_Remove, Orders_Put, Orders_PutBeside, Orders_Give};
    int wrong = 0;
    for (int had = 0; had < 4; had++) // (by one run of code, and by one each)
        for (int of = 0; of < 4 + 16 + 64; of++) {
            start(&w, Play_Doors, AGENT, 0, false);
            w.Setup.turns = had > 1;
            run(2);
            told(0, had % 2 ? Orders_Shut : Orders_Remove);
            run(1);
            w.Setup.carves = true;
            w.Setup.size = (purr_float3){1, 1, 2};
            const int count = of < 4 ? 1 : of < 20 ? 2 : 3;
            int left = of < 4 ? of : of < 20 ? of - 4 : of - 20;
            Orders last = Orders_None;
            for (int i = 0; i < count; i++, left /= 4) *(Orders *)purr_list_add(&w.Setup.also, sizeof(Orders), 0) = last = WHAT[left % 4];
            told(0, Orders_None);
            purr_list_clear(&w.Setup.also, sizeof(Orders));
            run(40); // (one that's elsewhere is cut once it has stood still there)
            const bool cuts = last == Orders_Put || last == Orders_PutBeside;
            const float at = last == Orders_PutBeside ? 5 : 0;
            if (cut(0)->holes == cuts && w.Log.obstacles == (last != Orders_Remove) && (!cuts || fabsf((cut(0)->bounds.x + cut(0)->bounds.z) * 0.5f - at) < 0.001f)) continue;
            if (wrong++ < 5) printf("    %s, %d said%s, no. %d: %d holes, %d obstacles, at %.2f\n", had % 2 ? "one there" : "none there", count, had > 1 ? " by one run each" : "", of < 4 ? of : of < 20 ? of - 4 : of - 20, cut(0)->holes, w.Log.obstacles, (double)(cut(0)->bounds.x + cut(0)->bounds.z) * 0.5);
        }
    PURR_CHECK(wrong == 0);
    purr_world_free(&w);
}

// One that's told what it is goes on as it did, in every way
PURR_TEST(obstacle_told_what_it_is)
{
    static purr_world untold;
    static const purr_float2 DENT[] = {{-1, -1}, {1, -1}, {1, 1}, {0, 0}, {-1, 1}};
    for (int k = 0; k < 3; k++) {
        start(&w, Play_Doors, k == 2 ? Kinds_Avoiding : AGENT, 4, true);
        run(2);
        told(0, Orders_Remove);
        w.Setup.carves = k < 2;
        w.Setup.always = k == 1;
        w.Setup.size = (purr_float3){1, 1, 2};
        if (k > 0) outline(DENT, 5);
        w.Setup.still = false;
        told(0, Orders_Put);
        order(0, Orders_Turn, (purr_float3){0, 0.7f, 0});
        order(0, Orders_Move, (purr_float3){0.8f, 0, -0.5f});
        run(20);
        if (k == 0) order(0, Orders_Move, (purr_float3){0});
        if (k == 0) order(0, Orders_Turn, (purr_float3){0});
        run(5);
        purr_world_copy(&untold, &w);
        for (int t = 0; t < 40; t++) {
            told(0, Orders_Put);
            untold.Setup.who = w.Setup.who, untold.Setup.to = w.Setup.to;
            purr_world_tick(&untold);
            if (w.Log.hash != untold.Log.hash) printf("    %d: apart in tick %d\n", k, t);
            PURR_REQUIRE(w.Log.hash == untold.Log.hash);
        }
        purr_world_free(&untold);
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- one that moves

PURR_TEST(obstacle_crate_is_cut_once_it_stands)
{
    start(&w, Play_Crate, AGENT, 0, false);
    ask(0, 0, 4, 0);
    run(2);
    // As wide as it is and an agent's radius more
    PURR_CHECK(cut(0)->holes == 1 && fabsf(cut(0)->bounds.x + 1) < 0.001f && fabsf(cut(0)->bounds.w - 1) < 0.001f);
    PURR_CHECK(fabsf(fmaxf(fabsf(w.Log.nearest.x), fabsf(w.Log.nearest.z)) - 1) < 0.001f);
    order(0, Orders_Move, (purr_float3){2, 0, 0});
    int moved = 0;
    for (int i = 0; i < 50; i++) {
        purr_world_tick(&w);
        if (cut(0)->holes == 0) moved++;
    }
    PURR_CHECK(moved >= 47 && w.Log.meshes == 0 && fabsf(w.Log.shaped.x - 2) < 0.01f);
    told(0, Orders_Move);
    int still = 0;
    while (still < 60 && cut(0)->holes == 0) {
        purr_world_tick(&w);
        still++;
    }
    PURR_CHECK(still >= 24 && still <= 26 && fabsf(cut(0)->bounds.x - 1.02f) < 0.03f && w.Log.shaped.x == 0);
    // A little further is nothing to it, and it turned is another outline
    const int changes = cut(0)->changes;
    order(0, Orders_Place, (purr_float3){2.1f, 0, 0});
    run(5);
    PURR_CHECK(cut(0)->changes == changes);
    order(0, Orders_Turn, (purr_float3){0, 1, 0});
    run(39);
    PURR_CHECK(cut(0)->holes == 0);
    told(0, Orders_Turn);
    run(30);
    PURR_CHECK(cut(0)->holes == 1 && cut(0)->bounds.z - cut(0)->bounds.x > 2.3f);
    purr_world_free(&w);
}

// It drives on a deck that turns as it goes: what's on it stands still on it
PURR_TEST(obstacle_on_a_deck)
{
    start(&w, Play_Deck, AGENT, 1, false);
    run(5);
    PURR_CHECK(cut(0)->holes == 1);
    const int changes = cut(0)->changes;
    order(-1, Orders_Move, (purr_float3){3, 0, 0});
    w.Setup.still = false;
    run(200);
    const Seen *s = of(0);
    printf("    %.2f %.2f %.2f, %d changes\n", (double)s->at.x, (double)s->at.y, (double)s->at.z, cut(0)->changes - changes);
    PURR_CHECK(cut(0)->holes == 1 && cut(0)->changes == changes);
    PURR_CHECK(fabsf(s->at.x - (11 + 12)) < 0.5f && fabsf(s->at.z) < 0.1f && s->searched == 1);
    // On its own it moves over it
    order(0, Orders_Move, (purr_float3){0});
    run(5);
    PURR_CHECK(cut(0)->holes == 0);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- walked around

// How far a place is from a box from above, `at` its middle and turned from x to z
static float off_box(purr_float3 p, purr_float3 at, float turn, float half_x, float half_z)
{
    float dx = p.x - at.x, dz = p.z - at.z;
    float x = fabsf(dx * cosf(turn) + dz * sinf(turn)) - half_x, z = fabsf(-dx * sinf(turn) + dz * cosf(turn)) - half_z;
    if (x <= 0 && z <= 0) return fmaxf(x, z);
    return hypotf(fmaxf(x, 0), fmaxf(z, 0));
}

typedef struct Went { int ticks; float nearest, fastest, slowest, aside; } Went;

// Takes the one who walks over the floor, past one as `Setup` says
static Went goes(Kinds kind, purr_float3 at, float turned, purr_float3 moves, int most)
{
    float hx = w.Setup.size.x / 2, hz = w.Setup.size.z / 2;
    w.Setup.at = at;
    w.Setup.turned = turned;
    order(77, Orders_Put, (purr_float3){0});
    run(1);
    order(77, Orders_Move, moves);
    w.Setup.still = false;
    Went went = {0, 1e9f, 0, 1e9f, 0};
    for (int t = 0; t < most && of(0)->arrived < 0; t++) {
        purr_world_tick(&w);
        const Seen *s = of(0);
        float off = w.Setup.shape == Navigation_ObstacleShape_Round ? hypotf(s->at.x - w.Log.place.x, s->at.z - w.Log.place.z) - w.Setup.radius : off_box(s->at, w.Log.place, w.Log.turn, hx, hz);
        went.nearest = fminf(went.nearest, off);
        went.fastest = fmaxf(went.fastest, hypotf(s->velocity.x, s->velocity.z));
        if (t > 25 && s->at.x < 7) went.slowest = fminf(went.slowest, hypotf(s->velocity.x, s->velocity.z));
        went.aside = fmaxf(went.aside, fabsf(s->at.z));
        went.ticks = t;
    }
    printf("    kind %d: there %d after %d, %.3f m off at least, %.2f to %.2f m/s, %.2f aside\n", kind, of(0)->arrived >= 0, went.ticks, (double)went.nearest, (double)went.slowest, (double)went.fastest, (double)went.aside);
    return went;
}

static const Kinds AROUND[] = {AGENT, Kinds_Avoiding, Kinds_Drifter};

PURR_TEST(obstacle_gone_around)
{
    static const struct { purr_float3 size, at; float turned; purr_float3 moves; } WAYS[] = {
        {{1, 2, 1}, {0, 0, 0}, 0, {0}},
        {{0.5f, 2, 6}, {0, 0, 0.8f}, 0, {0}}, // a wall, whose near end is on the right
        {{3, 2, 0.4f}, {0, 0, 0}, 0.8f, {0}},
        {{1, 2, 1}, {0, 0, -4}, 0, {0, 0, 1.8f}}, // it crosses its way
        {{1, 2, 3}, {6, 0, 0}, 0.3f, {-2, 0, 0}}, // it comes at it
    };
    for (int i = 0; i < 5; i++)
        for (int k = 0; k < 3; k++) {
            start(&w, Play_Open, AROUND[k], 1, false);
            w.Setup.size = WAYS[i].size;
            Went went = goes(AROUND[k], WAYS[i].at, WAYS[i].turned, WAYS[i].moves, 600);
            PURR_CHECK(of(0)->arrived >= 0 && went.nearest > 0.49f && went.fastest < 3.6f);
            purr_world_free(&w);
        }
}

// An L with its dent toward the one who comes, and the way round it is past its other end
PURR_TEST(obstacle_with_a_dent)
{
    static const purr_float2 L[] = {{-1.5f, -1.5f}, {1.5f, -1.5f}, {1.5f, -0.5f}, {-0.5f, -0.5f}, {-0.5f, 1.5f}, {-1.5f, 1.5f}};
    for (int k = 0; k < 3; k++) {
        start(&w, Play_Open, AROUND[k], 1, false);
        outline(L, 6);
        w.Setup.height = 2;
        w.Setup.at = (purr_float3){0};
        w.Setup.turned = 3.1415927f;
        told(77, Orders_Put);
        w.Setup.still = false;
        float nearest = 1e9f, most = 0;
        for (int t = 0; t < 500 && of(0)->arrived < 0; t++) {
            run(1);
            const purr_float3 at = of(0)->at;
            const float along = off_box(at, (purr_float3){0, 0, 1}, 0, 1.5f, 0.5f), across = off_box(at, (purr_float3){1, 0, 0}, 0, 0.5f, 1.5f);
            nearest = fminf(nearest, fminf(along, across));
            most = fmaxf(most, at.z);
        }
        printf("    kind %d: there %d at %d, %.3f m off at least, %.2f to the left\n", AROUND[k], of(0)->arrived >= 0, of(0)->arrived, (double)nearest, (double)most);
        PURR_CHECK(of(0)->arrived >= 0 && nearest > 0.49f && most < 0.1f);
        // It's put on who stands there: out by the nearest side of all, which isn't one between its parts
        run(50);
        w.Setup.still = true;
        w.Setup.at = (purr_float3){of(0)->at.x + 0.9f, 0, of(0)->at.z + 1.05f};
        w.Setup.turned = 0;
        told(78, Orders_Put);
        const purr_float3 stood = of(0)->at;
        float fastest = 0;
        for (int t = 0; t < 60; t++) {
            run(1);
            fastest = fmaxf(fastest, hypotf(of(0)->velocity.x, of(0)->velocity.z));
        }
        const purr_float3 out = of(0)->at;
        printf("      put on it, it goes %.2f %.2f, at %.2f m/s at most\n", (double)(out.x - stood.x), (double)(out.z - stood.z), (double)fastest);
        PURR_CHECK(fastest < 3.6f && fabsf(out.x - stood.x) < 0.04f && fabsf(out.z - stood.z + 0.95f) < 0.04f);
        purr_world_free(&w);
    }
}

// Corners that go round the other way keep one in, and one who is outside of them walks in
PURR_TEST(obstacle_keeps_in)
{
    static const purr_float2 PEN[] = {{-2, -2}, {-2, 2}, {2, 2}, {2, -2}};
    for (int k = 0; k < 3; k++) {
        start(&w, Play_Open, AROUND[k], 1, false);
        outline(PEN, 4);
        w.Setup.height = 2;
        w.Setup.at = (purr_float3){-3, 0, 0};
        told(77, Orders_Put);
        w.Setup.still = false;
        float fastest = 0;
        for (int t = 0; t < 400; t++) {
            run(1);
            fastest = fmaxf(fastest, hypotf(of(0)->velocity.x, of(0)->velocity.z));
        }
        printf("    kind %d: stands at %.3f %.3f\n", AROUND[k], (double)of(0)->at.x, (double)of(0)->at.z);
        PURR_CHECK(of(0)->at.x > -1.7f && of(0)->at.x < -1.499f && fabsf(of(0)->at.z) < 1.51f && fastest < 3.6f);
        purr_world_free(&w);
    }
}

// Put on one who stands there, it has them out by the nearest side, no faster than they walk; and one that comes at them has
// them step aside
PURR_TEST(obstacle_has_one_out_of_it)
{
    for (int k = 0; k < 3; k++) {
        start(&w, Play_Open, AROUND[k], 1, false);
        run(1);
        w.Setup.size = (purr_float3){4, 2, 3};
        w.Setup.at = (purr_float3){-8.5f, 0, -0.9f};
        told(77, Orders_Put);
        run(2);
        float fastest = 0;
        for (int t = 0; t < 50; t++) {
            run(1);
            fastest = fmaxf(fastest, hypotf(of(0)->velocity.x, of(0)->velocity.z));
        }
        const purr_float3 out = of(0)->at;
        PURR_CHECK(fabsf(out.x - -8) < 0.01f && fabsf(out.z - 1.1f) < 0.02f && fastest < 3.6f);
        float nearest = 1e9f;
        order(77, Orders_Move, (purr_float3){0, 0, 1});
        for (int t = 0; t < 150; t++) {
            run(1);
            nearest = fminf(nearest, off_box(of(0)->at, w.Log.place, w.Log.turn, 2, 1.5f));
        }
        printf("    kind %d: out at %.2f %.2f, %.2f m/s at most; %.3f m off as it comes on, at %.2f %.2f\n", AROUND[k], (double)out.x, (double)out.z, (double)fastest, (double)nearest, (double)of(0)->at.x, (double)of(0)->at.z);
        PURR_CHECK(nearest > 0.49f);
        purr_world_free(&w);
    }
}

// Whom it's nothing to: those who don't go around its layers, fly over it, or walk where it's for those who fly
PURR_TEST(obstacle_for_some)
{
    static const struct { Kinds kind; int mask; bool volume; float y; bool off; } FOR[] = {
        {Kinds_Drifter, 1, false, 0, true}, {Kinds_Drifter, 2, false, 0, false}, {Kinds_Avoiding, 6, false, 0, false}, {AGENT, -1, true, 0, false},
        {Kinds_Flyer, -1, true, 0, true}, {Kinds_Flyer, -1, false, 0, false}, {AGENT, -1, false, 2.5f, false}, {AGENT, -1, false, 1.5f, true}, {AGENT, -1, false, -1.95f, false},
    };
    for (int i = 0; i < 9; i++) {
        start(&w, Play_Open, FOR[i].kind, 1, false);
        w.Setup.mask = FOR[i].mask;
        w.Setup.volume = FOR[i].volume;
        w.Setup.size = (purr_float3){1, 2, 1};
        w.Setup.center.y = 1;
        w.Setup.at = (purr_float3){0, FOR[i].y, 0};
        told(77, Orders_Put);
        w.Setup.still = false;
        float aside = 0;
        for (int t = 0; t < 400 && of(0)->arrived < 0; t++) {
            run(1);
            aside = fmaxf(aside, fmaxf(fabsf(of(0)->at.z), fabsf(of(0)->at.y)));
        }
        if (of(0)->arrived < 0 || (aside > 0.4f) != FOR[i].off) printf("    %d: there %d, %.2f aside\n", i, of(0)->arrived, (double)aside);
        PURR_CHECK(of(0)->arrived >= 0 && (aside > 0.4f) == FOR[i].off);
        purr_world_free(&w);
    }
}

// Those who fly go round it by whichever way is the shortest, over it too
PURR_TEST(obstacle_flown_around)
{
    static const purr_float2 L[] = {{-1.5f, -1.5f}, {1.5f, -1.5f}, {1.5f, -0.5f}, {-0.5f, -0.5f}, {-0.5f, 1.5f}, {-1.5f, 1.5f}};
    for (int i = 0; i < 6; i++) {
        start(&w, Play_Open, Kinds_Flyer, 1, false);
        w.Setup.volume = true;
        w.Setup.size = i == 0 ? (purr_float3){1, 1, 1} : i == 1 ? (purr_float3){1, 1, 12} : (purr_float3){2, 5, 2};
        w.Setup.height = i == 3 ? 6 : 1;
        w.Setup.radius = 1;
        w.Setup.shape = i == 3 ? Navigation_ObstacleShape_Round : i == 4 ? Navigation_ObstacleShape_Outline : i == 5 ? Navigation_ObstacleShape_Ball : Navigation_ObstacleShape_Box;
        if (i == 4) outline(L, 6);
        w.Setup.at = (purr_float3){0, i == 5 ? 0.7f : 0, i == 2 ? -4 : i == 5 ? 0.7f : 0};
        w.Setup.turned = i == 2 ? 0.5f : 0;
        told(77, Orders_Put);
        run(1);
        if (i == 2) order(77, Orders_Move, (purr_float3){0, 0, 1.8f});
        w.Setup.still = false;
        float nearest = 1e9f, aside = 0, over = 0, fastest = 0, slowest = 1e9f;
        for (int t = 0; t < 500 && of(0)->arrived < 0; t++) {
            run(1);
            const purr_float3 at = of(0)->at, v = of(0)->velocity;
            float flat = i == 3 ? hypotf(at.x, at.z) - 1 : off_box(at, w.Log.place, w.Log.turn, w.Setup.size.x / 2, w.Setup.size.z / 2);
            float high = fabsf(at.y) - (i == 3 ? 3 : w.Setup.size.y / 2);
            if (i == 4) {
                flat = fminf(off_box(at, (purr_float3){0, 0, -1}, 0, 1.5f, 0.5f), off_box(at, (purr_float3){-1, 0, 0}, 0, 0.5f, 1.5f));
                high = fmaxf(-at.y, at.y - 1);
            }
            const float speed = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
            if (i == 5) {
                flat = sqrtf(at.x * at.x + (at.y - 0.7f) * (at.y - 0.7f) + (at.z - 0.7f) * (at.z - 0.7f)) - 1;
                high = 0;
            }
            nearest = fminf(nearest, flat > 0 || high > 0 ? hypotf(fmaxf(flat, 0), fmaxf(high, 0)) : fmaxf(flat, high));
            aside = fmaxf(aside, fabsf(at.z));
            over = fmaxf(over, fabsf(at.y));
            fastest = fmaxf(fastest, speed);
            if (at.x < 7) slowest = fminf(slowest, speed);
        }
        if (i == 5) PURR_CHECK(aside < 0.4f && over < 0.4f); // (past a cylinder's rim it would go further aside)
        printf("    %d: there %d after %d, %.3f m off at least, %.2f to %.2f m/s, %.2f aside and %.2f over\n", i, of(0)->arrived >= 0, of(0)->arrived, (double)nearest, (double)slowest, (double)fastest, (double)aside, (double)over);
        PURR_CHECK(of(0)->arrived >= 0 && nearest > (i == 2 ? 0.46f : 0.49f) && fastest < 3.6f && (i != 1 || aside < 2));
        purr_world_free(&w);
    }
}

// Two with a gap nobody gets through are gone round as one; and a hole that's no wider than its obstacle has nobody scrape along it
PURR_TEST(obstacle_with_no_room)
{
    for (int k = 0; k < 3; k++) {
        start(&w, Play_Open, AROUND[k], 1, false);
        w.Setup.size = (purr_float3){1, 2, 2};
        w.Setup.at = (purr_float3){0, 0, 1};
        told(77, Orders_Put);
        w.Setup.at = (purr_float3){0, 0, -1.8f};
        told(78, Orders_Put);
        w.Setup.still = false;
        float nearest = 1e9f;
        int t = 0;
        for (; t < 400 && of(0)->arrived < 0; t++) {
            run(1);
            nearest = fminf(nearest, fminf(off_box(of(0)->at, (purr_float3){0, 0, 1}, 0, 0.5f, 1), off_box(of(0)->at, (purr_float3){0, 0, -1.8f}, 0, 0.5f, 1)));
        }
        printf("    kind %d: there %d after %d, %.3f m off at least\n", AROUND[k], of(0)->arrived >= 0, t, (double)nearest);
        PURR_CHECK(of(0)->arrived >= 0 && nearest > 0.49f && t < 270);
        purr_world_free(&w);
    }
    for (int grows = 0; grows < 2; grows++) {
        start(&w, Play_Open, AGENT, 1, false);
        w.Setup.size = (purr_float3){1, 2, 3};
        w.Setup.carves = true;
        w.Setup.grows = grows != 0;
        w.Setup.at = (purr_float3){0, 0, 0.3f};
        told(77, Orders_Put);
        w.Setup.still = false;
        float nearest = 1e9f;
        for (int t = 0; t < 400 && of(0)->arrived < 0; t++) {
            run(1);
            nearest = fminf(nearest, off_box(of(0)->at, w.Setup.at, 0, 0.5f, 1.5f));
        }
        printf("    %s: there at %d, %.3f m off at least, %d searches\n", grows ? "wider" : "as it is", of(0)->arrived, (double)nearest, of(0)->searched);
        PURR_CHECK(of(0)->arrived >= 0 && nearest > 0.49f && cut(0)->holes == 1 && fabsf(cut(0)->bounds.x - (grows ? -1 : -0.5f)) < 0.01f);
        purr_world_free(&w);
    }
}

// Its deck moves, turns and leans over, and one who walks there goes around it as on any floor
PURR_TEST(obstacle_gone_around_on_a_deck)
{
    for (int i = 0; i < 6; i++) {
        // (A follower is carried by what its own code makes of that, which is nothing here)
        const Kinds kind = i < 3 ? AGENT : Kinds_Avoiding;
        start(&w, Play_Deck, kind, 1, false);
        w.Setup.leans = i % 3 == 0 ? 0 : 0.35f;
        run(2);
        w.Setup.size = (purr_float3){1, 2, 3};
        w.Setup.center.y = 1;
        w.Setup.leans = 0;
        told(0, Orders_Put);
        PURR_CHECK(cut(0)->holes == 0);
        if (i < 3) order(-1, Orders_Move, (purr_float3){3, 0, 1});
        if (i < 2) order(-1, Orders_Turn, (purr_float3){0, 0.3f, 0});
        w.Setup.still = false;
        float nearest = 1e9f, high = 0;
        for (int t = 0; t < 260; t++) {
            run(1);
            nearest = fminf(nearest, off_box(w.Log.local, (purr_float3){0}, 0, 0.5f, 1.5f));
            high = fmaxf(high, fabsf(w.Log.local.y));
        }
        printf("    kind %d%s: %.3f m off at least, at %.2f %.2f, %.3f over it\n", kind, i % 3 == 0 ? "" : ", leaning", (double)nearest, (double)w.Log.local.x, (double)w.Log.local.z, (double)high);
        PURR_CHECK(nearest > 0.49f && fabsf(w.Log.local.x - 6) < 0.5f && fabsf(w.Log.local.z) < 0.5f && high < (i < 3 ? 0.01f : 0.15f));
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- holes

// Each is as it is from above, wider by an agent's radius
PURR_TEST(obstacle_from_above)
{
    static const purr_float2 L[] = {{-1.5f, -1.5f}, {1.5f, -1.5f}, {1.5f, -0.5f}, {-0.5f, -0.5f}, {-0.5f, 1.5f}, {-1.5f, 1.5f}};
    static const struct { Navigation_ObstacleShape shape; purr_float3 size; float radius, height, leans, scale; purr_float4 bounds; float near; bool upright; float wide; } WAYS[] = {
        {Navigation_ObstacleShape_Round, {0}, 1, 1, 0, 1, {-1.5f, -1.5f, 1.5f, 1.5f}, 1.5f, false, 0},
        {Navigation_ObstacleShape_Round, {0}, 0.5f, 4, 1.5707963f, 1, {-2.5f, -1, 2.5f, 1}, 1, false, 0},
        {Navigation_ObstacleShape_Box, {1, 1, 3}, 0, 0, 0.7853982f, 1, {-1.2071f, -2, 1.2071f, 2}, 1.2071f, false, 0},
        {Navigation_ObstacleShape_Box, {1, 1, 1}, 0, 0, 0, 2, {-1.5f, -1.5f, 1.5f, 1.5f}, 1.5f, false, 0},
        {Navigation_ObstacleShape_Outline, {0}, 0, 1, 0, 1, {-2, -2, 2, 2}, 0, false, 0},
        {Navigation_ObstacleShape_Outline, {0}, 0, 3, 1.5707963f, 1, {-3.5f, -2, 0.5f, 2}, 0.5f, false, 0}, // up on its side, and thin
        {Navigation_ObstacleShape_Ball, {0}, 1, 0, 1, 1, {-1.5f, -1.5f, 1.5f, 1.5f}, 1.5f, false, 0}, // (one has no height)
        {Navigation_ObstacleShape_Ball, {0}, 1, 0, 0, 1, {-2.5f, -2.5f, 2.5f, 2.5f}, 2.5f, false, 2},
        {Navigation_ObstacleShape_Round, {0}, 0.5f, 4, 1.5707963f, 1, {-1, -1, 1, 1}, 1, true, 0}, // it lies, and is taken to stand
        {Navigation_ObstacleShape_Round, {0}, 0.5f, 4, 0.7f, 1, {-2, -2, 2, 2}, 2, true, 3},
        {Navigation_ObstacleShape_Round, {0}, 0.5f, 4, 3.1415927f, 1, {-1, -1, 1, 1}, 1, true, 0}, // ...and on its head
        {Navigation_ObstacleShape_Outline, {0}, 0, 1, 0.5f, 1, {-2, -2, 2, 2}, 0, true, 0},
    };
    for (int i = 0; i < 12; i++) {
        start(&w, Play_Open, AGENT, 0, false);
        w.Setup.shape = WAYS[i].shape;
        w.Setup.size = WAYS[i].size;
        w.Setup.radius = WAYS[i].radius;
        w.Setup.height = WAYS[i].height;
        w.Setup.leans = WAYS[i].leans;
        w.Setup.scale = (purr_float3){WAYS[i].scale, WAYS[i].wide > 0 ? WAYS[i].wide : WAYS[i].scale, WAYS[i].scale};
        w.Setup.upright = WAYS[i].upright;
        w.Setup.center.y = WAYS[i].upright && WAYS[i].shape == Navigation_ObstacleShape_Round ? WAYS[i].height / 2 : 0;
        if (WAYS[i].shape == Navigation_ObstacleShape_Outline) outline(L, 6);
        w.Setup.carves = true;
        told(77, Orders_Put);
        ask(0, 0, 4, 0);
        run(1);
        const purr_float4 is = cut(0)->bounds, to = WAYS[i].bounds;
        const float off = fmaxf(fmaxf(fabsf(is.x - to.x), fabsf(is.y - to.y)), fmaxf(fabsf(is.z - to.z), fabsf(is.w - to.w)));
        const float near = hypotf(w.Log.nearest.x, w.Log.nearest.z);
        if (off > 0.021f || fabsf(near - WAYS[i].near) > 0.021f) printf("    %d: %.3f %.3f to %.3f %.3f, and the nearest %.3f off\n", i, (double)is.x, (double)is.y, (double)is.z, (double)is.w, (double)near);
        PURR_CHECK(cut(0)->holes == 1 && off <= 0.021f && fabsf(near - WAYS[i].near) <= 0.021f);
        // From its object's place up, however that leans
        if (WAYS[i].upright) PURR_CHECK(fabsf(cut(0)->high + 0.1f - WAYS[i].height * fmaxf(WAYS[i].wide, 1)) < 0.001f && fabsf(cut(0)->low + 1.9f) < 0.001f);
        purr_world_free(&w);
    }
}

// Each floor has a mesh of its own, however many are cut
PURR_TEST(obstacle_on_many_floors)
{
    start(&w, Play_Many, AGENT, 0, false);
    run(2);
    PURR_CHECK(w.Log.meshes == 5);
    float first = 0;
    for (int again = 0; again < 4; again++) {
        // They're all cut again, or two of them are, or they're made again where they aren't there
        if (again == 1 || again == 2)
            for (int i = 0; i < 5; i += again) order(i, Orders_Place, (purr_float3){again == 1 ? 1.0f : 0.0f, 0, (float)i * 20});
        if (again == 1 || again == 2) run(40);
        if (again == 3) {
            told(0, Orders_Lose);
            PURR_CHECK(w.Log.meshes == 5 || w.Log.meshes == 0);
        }
        for (int i = 0; i < 5; i++) {
            ask(-5, (float)i * 20 + 0.5f, 5, (float)i * 20 + 0.5f);
            run(1);
            const float at = again == 1 || (again >= 2 && i % 2 == 1) ? 1 : 0;
            if (again == 0 && i == 0) first = w.Log.length;
            // (A corner is cut off where it's an agent's radius from the obstacle's own)
            const float cut_off = 0.292893f, length = at == 0 ? first : hypotf(5 + cut_off, 1.5f) + 2 - 2 * cut_off + hypotf(3 + cut_off, 1.5f);
            if (fabsf(w.Log.length - length) > 0.001f) printf("    %d on floor %d: %.3f, not %.3f\n", again, i, (double)w.Log.length, (double)length);
            PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - length) <= 0.001f && w.Log.blocked && fabsf(w.Log.hit.x - (at - 1)) < 0.001f);
        }
    }
    told(12, Orders_Destroy);
    run(1);
    PURR_CHECK(w.Log.meshes == 4);
    told(-1, Orders_Destroy);
    run(1);
    PURR_CHECK(w.Log.meshes == 0);
    purr_world_free(&w);
}

// Those moved by their own code alone keep off a hole's edges as off any other's, though a cut mesh has no list of those
PURR_TEST(obstacle_edges_push_nobody_in)
{
    float went[2] = {0};
    for (int made = 0; made < 2; made++) {
        start(&w, Play_Between, Kinds_Passer, 8, made != 0);
        run(2);
        PURR_CHECK(cut(0)->holes == (made != 0 ? 0 : 2));
        w.Setup.still = false;
        float off = 0, aside = 0;
        for (int t = 0; t < 500 && w.Log.arrived < 8; t++) {
            run(1);
            for (int i = 0; i < 8; i++) {
                off = fmaxf(off, of(i)->off);
                if (fabsf(of(i)->at.x) < 5) aside = fmaxf(aside, fabsf(of(i)->at.z));
            }
        }
        went[made] = aside;
        printf("    %s: %d of 8 there at %d, %.3f m off the ground at most, out to %.3f\n", made ? "made so" : "cut", w.Log.arrived, w.Log.last, (double)off, (double)aside);
        PURR_CHECK(w.Log.arrived >= 6 && off < 0.01f && aside < 1.51f);
        purr_world_free(&w);
    }
    PURR_CHECK(went[0] > 1 && went[1] > 1);
}

// One that's an entity of its own, and is where another object is
PURR_TEST(obstacle_of_another_object)
{
    // Its hole goes where that does, and stays there where that's gone
    start(&w, Play_Crate, AGENT, 0, false);
    w.Setup.ofThing = 0;
    w.Setup.carves = true;
    w.Setup.size = (purr_float3){2, 1, 2};
    w.Setup.center = (purr_float3){3, 0.5f, 0};
    run(2);
    told(77, Orders_Put);
    run(1); // (one that is spawned is there from the next tick on)
    PURR_CHECK(cut(0)->holes == 2 && fabsf(cut(0)->bounds.x - 1.5f) < 0.01f && fabsf(cut(0)->bounds.z - 4.5f) < 0.01f);
    order(0, Orders_Place, (purr_float3){-4, 0, 2});
    run(60);
    PURR_CHECK(cut(0)->holes == 2 && fabsf(cut(0)->bounds.x + 2.5f) < 0.01f && fabsf(cut(0)->bounds.y - 0.5f) < 0.01f);
    told(0, Orders_Destroy);
    run(60);
    PURR_CHECK(cut(0)->holes == 1 && fabsf(cut(0)->bounds.x + 2.5f) < 0.01f && fabsf(cut(0)->bounds.y - 0.5f) < 0.01f);
    told(77, Orders_Open);
    PURR_CHECK(cut(0)->holes == 0);
    purr_world_free(&w);
    // It's nothing to go around for that object, and is for anyone else
    for (int kind = 0; kind < 2; kind++) {
        const Kinds who = kind == 0 ? AGENT : Kinds_Flyer;
        float aside[3];
        int there[3];
        for (int i = 0; i < 3; i++) {
            start(&w, Play_Open, who, 1, false);
            w.Setup.volume = who == Kinds_Flyer;
            w.Setup.size = (purr_float3){1, 1, 1};
            w.Setup.center = i == 2 ? (purr_float3){0} : (purr_float3){0.6f, 0, 0.2f};
            w.Setup.ofUnit = i == 1 ? 0 : -1;
            run(1);
            if (i > 0) told(77, Orders_Put);
            else run(1);
            w.Setup.still = false;
            aside[i] = 0;
            for (int t = 0; t < 700 && of(0)->arrived < 0; t++) {
                run(1);
                aside[i] = fmaxf(aside[i], fabsf(of(0)->at.z));
            }
            there[i] = of(0)->arrived;
            purr_world_free(&w);
        }
        printf("    kind %d: %.2f aside with its own, there at %d and %d, and %.2f past another's\n", who, (double)aside[1], there[0], there[1], (double)aside[2]);
        PURR_CHECK(there[0] >= 0 && there[1] == there[0] && aside[1] == aside[0] && aside[2] > 0.5f);
    }
}

// One on an object under one's own, however far down, goes where one goes: it's nothing to go around until it's under it no more
PURR_TEST(obstacle_under_who_walks)
{
    static const char *const WHERE[] = {"with none", "on a child", "on a child's child", "with a child's place"};
    for (int kind = 0; kind < 2; kind++) {
        const Kinds who = kind == 0 ? AGENT : Kinds_Flyer;
        float straight = 0;
        int there = 0;
        for (int below = 0; below < 4; below++)
            for (int frees = 0; frees < (below ? 2 : 1); frees++) {
                start(&w, Play_Open, who, 1, false);
                w.Setup.volume = who == Kinds_Flyer;
                w.Setup.size = (purr_float3){1, 1, 1};
                w.Setup.center = who == AGENT ? (purr_float3){-0.2f, 0, 2} : (purr_float3){2, 0, 0.2f}; // (2 m ahead: an agent turns the way it goes)
                w.Setup.ofUnit = 0;
                w.Setup.below = below;
                run(1);
                if (below > 0) told(77, Orders_Put);
                else run(1);
                w.Setup.still = false;
                float aside = 0;
                for (int t = 0; t < 700 && of(0)->arrived < 0; t++) {
                    if (frees && t == 80) told(77, Orders_Free);
                    else run(1);
                    aside = fmaxf(aside, fabsf(of(0)->at.z));
                }
                if (below == 0) {
                    straight = aside;
                    there = of(0)->arrived;
                }
                if (!frees) printf("    kind %d, %s: %.2f aside, there at %d", who, WHERE[below], (double)aside, of(0)->arrived);
                else printf(", and %.2f and %d once it's no longer there", (double)aside, of(0)->arrived);
                if (frees || !below) printf("\n");
                if (frees) PURR_CHECK(of(0)->arrived > there && aside > 0.6f);
                else PURR_CHECK(there >= 0 && of(0)->arrived == there && aside == straight);
                purr_world_free(&w);
            }
    }
    // ...and so is one on an object under who one goes to, and nothing else there is
    for (int below = 1; below < 4; below++) {
        float aside[2] = {0};
        for (int i = 0; i < 2; i++) {
            start(&w, Play_Open, Kinds_Flyer, 1, false);
            w.Setup.volume = true;
            w.Setup.chases = i == 0;
            w.Setup.enabled = false;
            run(1);
            told(78, Orders_Put);
            w.Setup.enabled = true;
            w.Setup.center.z = 0.2f;
            w.Setup.ofThing = 78;
            w.Setup.below = below;
            told(77, Orders_Put);
            w.Setup.still = false;
            for (int t = 0; t < 700 && of(0)->arrived < 0; t++) {
                run(1);
                aside[i] = fmaxf(aside[i], fabsf(of(0)->at.z));
            }
            PURR_CHECK(of(0)->arrived >= 0);
            purr_world_free(&w);
        }
        printf("    %s of who it flies to: %.2f aside, and %.2f for anyone else\n", WHERE[below], (double)aside[0], (double)aside[1]);
        PURR_CHECK(aside[0] < 0.01f && aside[1] > 0.6f);
    }
}

// One that's told not to look for another way by itself goes as far as it can on its old one, and says that it's stale
PURR_TEST(obstacle_with_no_new_path)
{
    start(&w, Play_Doors, AGENT, 1, true);
    w.Setup.stays = true;
    w.Setup.still = false;
    run(30);
    told(0, Orders_Shut);
    run(200);
    const Seen *s = of(0);
    PURR_CHECK(s->stale && s->any && !s->pending && s->searched == 1 && s->arrived < 0 && s->at.x > -1.3f && s->at.x < -0.69f);
    order(0, Orders_Send, (purr_float3){8, 0, 0});
    PURR_CHECK(!of(0)->stale && of(0)->status == Navigation_PathStatus_Complete);
    run(400);
    PURR_CHECK(of(0)->arrived >= 0 && of(0)->searched == 2);
    purr_world_free(&w);
}

// ...and looks for one as it's sent again, to the same place or to one close by. (A Walker may be sent in every tick)
PURR_TEST(obstacle_with_no_new_path_until_sent)
{
    for (int kind = 0; kind < 3; kind++)
        for (int other = kind == Kinds_Strider; other < 2; other++) {
            start(&w, Play_Doors, (Kinds)kind, 1, true);
            w.Setup.stays = true;
            w.Setup.still = false;
            run(30);
            told(0, Orders_Shut);
            run(200);
            PURR_CHECK(of(0)->stale && of(0)->searched == 1 && of(0)->arrived < 0);
            order(0, Orders_Send, (purr_float3){6, 0, -1.5f + 0.2f * (float)other}); // (6, -1.5 is where it goes)
            run(2);
            PURR_CHECK(!of(0)->stale && of(0)->status == Navigation_PathStatus_Complete);
            for (int t = 0; t < 600 && of(0)->arrived < 0; t++) run(1);
            printf("    kind %d, %d: there at %d, %d searches\n", kind, other, of(0)->arrived, of(0)->searched);
            PURR_CHECK(of(0)->arrived >= 0 && of(0)->searched == 2);
            purr_world_free(&w);
        }
}

// ---------------------------------------------------------------- ground that's closed

static void rooms(Kinds kind, int count, purr_float3 from, purr_float3 to)
{
    start(&w, Play_Rooms, kind, count, false);
    w.Setup.start = from;
    w.Setup.goal = to;
    ask(-6, 0, 6, 0);
}

static void layers(int region, int bits) { order(region, Orders_Layers, (purr_float3){(float)bits, 0, 0}); }

static bool in_room(purr_float3 at) { return fabsf(at.x) < 3.9f && fabsf(at.z) < 2.1f; }

// How long the way from one hall to the other is by the other room, past two of its corners
static float by_the_other(void) { return 2 * hypotf(2, 4) + 8; }

PURR_TEST(obstacle_region_closed_and_opened)
{
    for (int kind = 0; kind < 3; kind++) {
        rooms((Kinds)kind, 1, (purr_float3){-9, 0, 0}, (purr_float3){9, 0, 0});
        w.Setup.still = false;
        run(20);
        PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - 12) < 0.001f && !w.Log.blocked);
        layers(1, 0);
        PURR_CHECK(w.Log.early == Navigation_PathStatus_Complete && cut(1)->changes == 1 && cut(1)->holes == 0);
        PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - by_the_other()) < 0.001f && w.Log.blocked && fabsf(w.Log.hit.x + 4) < 0.001f);
        run(100);
        for (int t = 0; t < 700 && w.Log.arrived == 0; t++) {
            run(1);
            PURR_CHECK(!in_room(of(0)->at));
        }
        printf("    kind %d: there at %d, %d searches, %.2f m/s at most\n", kind, of(0)->arrived, of(0)->searched, (double)of(0)->fastest);
        PURR_CHECK(w.Log.arrived == 1 && of(0)->searched == 2 && of(0)->fastest < 3.6f);
        purr_world_free(&w);

        // With both closed it stands where the ground ends, and goes on as one opens
        rooms((Kinds)kind, 1, (purr_float3){-9, 0, 0}, (purr_float3){9, 0, 0});
        w.Setup.still = false;
        run(20);
        layers(1, 0);
        layers(2, 0);
        PURR_CHECK(w.Log.status == Navigation_PathStatus_Partial);
        run(200);
        PURR_CHECK(w.Log.arrived == 0 && fabsf(of(0)->at.x + 4) < 0.35f && of(0)->off < 0.001f);
        layers(1, 2);
        PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - 12) < 0.001f);
        for (int t = 0; t < 400 && w.Log.arrived == 0; t++) run(1);
        PURR_CHECK(w.Log.arrived == 1);
        purr_world_free(&w);
    }
}

// Other layers are walked by others, those it has already are nothing new, and as it was baked it's as if it had never changed
PURR_TEST(obstacle_region_on_other_layers)
{
    rooms(AGENT, 0, (purr_float3){0}, (purr_float3){0});
    w.Asks.mask = 1 | 2;
    run(2);
    PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete);
    layers(1, 8);
    PURR_CHECK(cut(1)->changes == 1 && w.Log.status == Navigation_PathStatus_Partial);
    w.Asks.mask = 1 | 8;
    run(1);
    PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && fabsf(w.Log.length - 12) < 0.001f);
    static purr_world told_again;
    purr_world_copy(&told_again, &w);
    layers(1, 8);
    purr_world_tick(&told_again);
    told_again.Setup.who = w.Setup.who; // (all that's left of the order)
    told_again.Setup.to = w.Setup.to;
    PURR_CHECK(cut(1)->changes == 1 && purr_world_hash(&w) == purr_world_hash(&told_again));
    purr_world_free(&told_again);
    // A region that has none such says so, and nothing changes
    layers(3, 1);
    PURR_CHECK(cut(1)->changes == 1);
    layers(1, 2);
    w.Asks.mask = 1 | 2;
    run(1);
    PURR_CHECK(cut(1)->changes == 2 && w.Log.status == Navigation_PathStatus_Complete);
    purr_world_free(&w);
}

// One whose own ground is closed walks out of it, to as near to where it goes as is open. An agent does so by where there's a way,
// where the nearest open ground is behind a wall, and one that's moved by others is told that ground
PURR_TEST(obstacle_region_closed_under_one)
{
    static const purr_float3 FROM[] = {{0.5f, 0, 0.5f}, {-1, 0, 1.8f}}, TO[] = {{2, 0, 1.5f}, {0, 0, 5}};
    for (int i = 0; i < 2; i++)
        for (int kind = 0; kind < 3; kind++) {
            rooms((Kinds)kind, 1, FROM[i], TO[i]);
            run(2);
            w.Setup.still = false;
            run(2);
            layers(1, 0);
            const float on = kind == 1 ? 0.31f : 0.001f; // (a follower is done that near to where its path ends)
            float between = 0;
            int out = -1;
            for (int t = 0; t < 250; t++) {
                run(1);
                const purr_float3 at = of(0)->at;
                if (out < 0 && of(0)->off < on) out = t;
                if (fabsf(at.x) < 3.9f && at.z > 2.01f && at.z < 3.9f) between++;
            }
            printf("    %d, kind %d: out after %d, at %.2f %.2f after %d, %.2f m/s at most, %d searches\n", i, kind, out, (double)of(0)->at.x, (double)of(0)->at.z, of(0)->arrived, (double)of(0)->fastest, of(0)->searched);
            PURR_CHECK(out > 20 && out < 70 && of(0)->fastest < 3.6f && of(0)->off < on && (between == 0 || kind != 0));
            PURR_CHECK(i == 0 ? hypotf(of(0)->at.x - 4, of(0)->at.z - 1.5f) < 0.35f : hypotf(of(0)->at.x, of(0)->at.z - 5) < 0.4f);
            purr_world_free(&w);
        }
}

// ---------------------------------------------------------------- what views see

static purr_world before;
static purr_local local;
static purr_views views;

static float apart(purr_float3 a, purr_float3 b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

// How far off a view in between this tick and the last has what's asked of the first who walks: no more than that one goes in a tick
static float off(void)
{
    const Watch *is = &w.Log.watch, *has = &local.Watched.has;
    purr_frame(&w, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
    float most = fmaxf(fabsf(has->remaining - is->remaining), fabsf(has->beyond - is->beyond));
    most = fmaxf(most, fmaxf(apart(has->next, is->next), fmaxf(apart(has->last, is->last), apart(has->goal, is->goal))));
    return most;
}

static float watch(int ticks)
{
    float most = 0;
    for (int t = 0; t < ticks; t++) {
        purr_world_copy(&before, &w);
        run(1);
        most = fmaxf(most, off());
    }
    return most;
}

static float ordered(int who, Orders what, purr_float3 to)
{
    purr_world_copy(&before, &w);
    order(who, what, to);
    return off();
}

static void looks(void)
{
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
}

static void looked(void)
{
    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&w);
}

// One around whom a hole is cut, and one whose region is closed: the way out of it comes from nowhere
PURR_TEST(obstacle_views_see_the_way_out)
{
    for (int closed = 0; closed < 2; closed++)
        for (int kind = 0; kind < 3; kind++) {
            looks();
            if (closed) rooms((Kinds)kind, 1, (purr_float3){0.5f, 0, 0.5f}, (purr_float3){2, 0, 1.5f});
            else start(&w, Play_Open, (Kinds)kind, 1, false);
            run(2);
            w.Setup.still = false;
            float most = watch(closed ? 2 : 40);
            const float before_it = most;
            w.Setup.size = (purr_float3){4, 2, 4};
            w.Setup.carves = w.Setup.always = true;
            w.Setup.at = (purr_float3){of(0)->at.x + 0.5f, 0, 0.3f};
            const float then = closed ? ordered(1, Orders_Layers, (purr_float3){0}) : ordered(77, Orders_Put, (purr_float3){0});
            const float left = w.Log.watch.remaining;
            most = watch(250);
            printf("    %s, kind %d: a view is at most %.2f m off before, %.2f as it is, %.2f from then on, with %.1f m to go\n", closed ? "closed" : "cut", kind, (double)before_it, (double)then, (double)most, (double)left);
            PURR_CHECK(before_it < 0.1f && then < 0.1f && most < 0.1f && left > 0.5f && left < 20);
            looked();
        }
}

// One that's put on other ground, whose space is far from the last one's
PURR_TEST(obstacle_views_see_who_is_put_on_other_ground)
{
    for (int kind = 0; kind < 3; kind++) {
        looks();
        start(&w, Play_Many, (Kinds)kind, 1, false);
        w.Setup.start = (purr_float3){-5, 0, 3};
        w.Setup.goal = (purr_float3){-5, 0, 37};
        run(2);
        w.Setup.still = false;
        const float before_it = watch(5);
        const float then = ordered(0, Orders_Lift, (purr_float3){5, 0, 43});
        const float left = w.Log.watch.remaining;
        const float most = watch(100);
        printf("    kind %d: a view is at most %.2f m off before, %.2f as it is, %.2f from then on, with %.1f m to go\n", kind, (double)before_it, (double)then, (double)most, (double)left);
        PURR_CHECK(before_it < 0.1f && then < 0.1f && most < 0.1f && left > 10 && left < 20);
        looked();
    }
}

// One that's sent elsewhere, and one whose way is cut in two by a door
PURR_TEST(obstacle_views_see_another_way)
{
    for (int kind = 0; kind < 3; kind++)
        for (int stays = 0; stays < 2; stays++) {
            looks();
            start(&w, Play_Doors, (Kinds)kind, 1, true);
            w.Setup.stays = stays;
            run(2);
            w.Setup.still = false;
            const float before_it = watch(20);
            const float shut = fmaxf(ordered(0, Orders_Shut, (purr_float3){0}), watch(20));
            const float sent = fmaxf(ordered(0, Orders_Send, (purr_float3){-18, 0, 8}), watch(20));
            printf("    kind %d%s: a view is at most %.2f m off before, %.2f with the door shut, %.2f sent elsewhere\n", kind, stays ? ", which keeps its way" : "", (double)before_it, (double)shut, (double)sent);
            PURR_CHECK(before_it < 0.1f && shut < 0.1f && sent < 0.1f);
            looked();
        }
}

// Nobody who's far from it, or whose way isn't over it, looks for another
PURR_TEST(obstacle_region_closed_far_off)
{
    for (int kind = 0; kind < 3; kind++) {
        rooms((Kinds)kind, 1, (purr_float3){-9, 0, -5}, (purr_float3){-5, 0, 5});
        w.Setup.still = false;
        run(20);
        for (int t = 0; t < 40; t++) {
            layers(1, t % 2 == 0 ? 0 : 2);
            PURR_CHECK(!of(0)->stale);
        }
        PURR_CHECK(cut(1)->changes == 40 && of(0)->searched == 1);
        run(150);
        PURR_CHECK(w.Log.arrived == 1 && of(0)->searched == 1);
        purr_world_free(&w);
    }
}

// A hole in it is there as it opens again, and is gone if its obstacle went meanwhile
PURR_TEST(obstacle_region_with_a_hole)
{
    rooms(AGENT, 1, (purr_float3){-9, 0, 0}, (purr_float3){9, 0, 0});
    run(2);
    w.Setup.carves = true;
    w.Setup.size = (purr_float3){1, 1, 2};
    w.Setup.center.y = 0.5f;
    told(77, Orders_Put);
    run(2);
    const float round = 2 * hypotf(5, 1.5f) + 2 - 0; // (its corners cut off a little)
    PURR_CHECK(cut(1)->holes == 1 && w.Log.meshes == 1 && w.Log.length > 12.3f && w.Log.length < round);
    const float past = w.Log.length;
    layers(1, 0);
    PURR_CHECK(cut(1)->holes == 1 && cut(1)->changes == 2 && fabsf(w.Log.length - by_the_other()) < 0.001f);
    layers(1, 2);
    PURR_CHECK(cut(1)->holes == 1 && w.Log.length == past);
    layers(1, 0);
    told(77, Orders_Destroy);
    run(1);
    PURR_CHECK(cut(1)->holes == 0 && w.Log.meshes == 0 && fabsf(w.Log.length - by_the_other()) < 0.001f);
    layers(1, 2);
    PURR_CHECK(fabsf(w.Log.length - 12) < 0.001f);
    w.Setup.still = false;
    run(400);
    PURR_CHECK(w.Log.arrived == 1);
    purr_world_free(&w);
}

PURR_TEST(obstacle_region_closed_rolled_back_and_joined)
{
    static purr_world before, joined;
    for (int kind = 0; kind < 3; kind++) {
        rooms((Kinds)kind, 1, (purr_float3){-6, 0, 0}, (purr_float3){9, 0, 0});
        w.Setup.still = false;
        run(30);
        purr_world_copy(&before, &w);
        static uint64_t went[8];
        for (int again = 0; again < 2; again++) {
            for (int t = 0; t < 8; t++) {
                if (t == 3) layers(1, 0);
                else run(1);
                const uint64_t hash = purr_world_hash(&w);
                PURR_CHECK(again == 0 || hash == went[t]);
                went[t] = hash;
            }
            PURR_CHECK(fabsf(w.Log.length - by_the_other()) < 0.001f);
            if (again == 0) {
                purr_world_copy(&w, &before);
                run(1);
                PURR_CHECK(fabsf(w.Log.length - 12) < 0.001f); // (open, as it was)
                purr_world_copy(&w, &before);
            }
        }
        const uint32_t size = purr_world_pack(&w, NULL, 0);
        uint8_t *bytes = malloc(size + 64);
        const uint32_t packed = purr_world_pack(&w, bytes, size + 64);
        PURR_REQUIRE(purr_world_unpack(&joined, bytes, packed));
        free(bytes);
        for (int t = 0; t < 60; t++) {
            purr_world_tick(&w);
            purr_world_tick(&joined);
            PURR_REQUIRE(joined.Log.length == w.Log.length && purr_world_hash(&w) == purr_world_hash(&joined));
        }
        purr_world_free(&joined);
        purr_world_free(&before);
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- one over the ground of others

PURR_TEST(obstacle_is_as_wide_as_those_who_walk_there)
{
    start(&w, Play_Sizes, AGENT, 0, false);
    run(2);
    PURR_CHECK(cut(0)->holes == 1 && cut(1)->holes == 1 && w.Log.meshes == 2);
    PURR_CHECK(fabsf(cut(0)->bounds.x - 0.75f) < 0.001f && fabsf(cut(1)->bounds.x - 1.4f) < 0.001f);
    // Over those who are 2 m tall, and not in the way of those of 1.44 m
    order(0, Orders_Place, (purr_float3){2, 1.6f, 2});
    run(40);
    PURR_CHECK(cut(0)->holes == 1 && cut(1)->holes == 0 && w.Log.meshes == 1);
    // One whose top is as high as the ground is a part of it
    order(0, Orders_Place, (purr_float3){2, -1, 2});
    run(40);
    PURR_CHECK(cut(0)->holes == 0 && cut(1)->holes == 0 && w.Log.meshes == 0);
    purr_world_free(&w);
}

static void put(int kinds, int under)
{
    w.Setup.kinds = kinds;
    w.Setup.under = under;
    told(0, Orders_Put);
}

// Each ground says which kinds cut it, as Unreal's NavMeshes do, and whoever asks for one finds it all the same
PURR_TEST(obstacle_cuts_the_grounds_that_take_it)
{
    static const struct { int kinds, first, second; } WAYS[] = {{3, 1, 1}, {2, 1, 1}, {1, 0, 1}, {0, 0, 0}, {6, 1, 1}, {4, 0, 1}, {-1, 1, 1}, {1, 0, 1}};
    start(&w, Play_Sizes, AGENT, 0, false);
    w.Setup.cutBy = 2;
    w.Setup.carves = true;
    w.Setup.size = (purr_float3){0.5f, 1, 0.5f};
    w.Setup.center.y = 0.5f;
    run(2);
    PURR_CHECK(cut(0)->holes == 0 && cut(1)->holes == 1 && w.Log.meshes == 1);
    for (int i = 0; i < 8; i++) {
        put(WAYS[i].kinds, 0); // ...in the same tick
        PURR_CHECK(cut(0)->holes == WAYS[i].first && cut(1)->holes == WAYS[i].second && w.Log.meshes == WAYS[i].first + WAYS[i].second);
        ask(0.2f, 2, 3.8f, 2);
        for (int grid = 0; grid < 2; grid++) {
            w.Asks.grid = grid != 0;
            run(1);
            const bool holed = grid ? WAYS[i].first : WAYS[i].second;
            PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && w.Log.blocked == holed);
            PURR_CHECK((w.Log.length > (grid ? 4.57f : 3.61f)) == holed); // (The first has dear ground in its middle, which it goes round anyway)
        }
        w.Asks.on = false;
    }
    purr_world_free(&w);
    // Code's own takes the first
    start(&w, Play_Crate, AGENT, 0, false);
    w.Setup.carves = true;
    run(2);
    for (int i = 0; i < 8; i++) {
        put(WAYS[i].kinds, 0);
        PURR_CHECK(cut(0)->holes == (WAYS[i].kinds & 1));
    }
    purr_world_free(&w);
}

// A sign over ground that those of 2 m walk under, and one they don't fit under
PURR_TEST(obstacle_over_the_ground)
{
    for (int area = -1; area < 2; area += 2)
        for (int under = 0; under < 3; under++) {
            start(&w, Play_Crate, AGENT, 0, false);
            w.Setup.carves = true;
            w.Setup.area = area;
            w.Setup.size.y = 0.2f;
            w.Setup.center.y = 2.2f;
            run(2);
            put(1, under);
            PURR_CHECK(cut(0)->holes == 0);
            w.Setup.center.y = 1.5f;
            for (int other = 0; other < 4; other++) { // ...as it's changed in play, too
                const int now = (under + other) % 3;
                put(1, now);
                const int holes = now == 1 || (now == 0 && area < 0);
                PURR_CHECK(cut(0)->holes == holes && (!holes || cut(0)->area == area));
            }
            // One that stands on it cuts it whatever it says
            w.Setup.center.y = 0.1f;
            put(1, under);
            PURR_CHECK(cut(0)->holes == 1 && cut(0)->area == area);
            purr_world_free(&w);
        }
}

// Who walks a ground steps up on what's as low as their step, and what's higher is in their way
PURR_TEST(obstacle_stepped_over)
{
    static const struct { float high; bool steps; int first, second; } WAYS[] = {{0.3f, true, 0, 1}, {0.3f, false, 1, 1}, {0.45f, true, 1, 1}, {0.08f, true, 0, 0}, {0.08f, false, 1, 1}, {2, true, 1, 1}, {0.3f, true, 0, 1}};
    start(&w, Play_Sizes, AGENT, 0, false);
    w.Setup.step = 0.35f; // The second's is none, as code's own ground's
    w.Setup.carves = true;
    run(2);
    for (int i = 0; i < 7; i++) {
        w.Setup.size = (purr_float3){0.5f, WAYS[i].high, 0.5f};
        w.Setup.center.y = WAYS[i].high / 2;
        w.Setup.steps = WAYS[i].steps;
        told(0, Orders_Put);
        PURR_CHECK(cut(0)->holes == WAYS[i].first && cut(1)->holes == WAYS[i].second);
        PURR_CHECK(!WAYS[i].first || fabsf(cut(0)->high - WAYS[i].high + (WAYS[i].steps ? 0.35f : fminf(0.1f, WAYS[i].high / 2))) < 0.001f);
    }
    // ...and changed by itself
    w.Setup.steps = false;
    told(0, Orders_Put);
    PURR_CHECK(cut(0)->holes == 1);
    purr_world_free(&w);
    start(&w, Play_Crate, AGENT, 0, false);
    w.Setup.carves = true;
    w.Setup.steps = true;
    run(2);
    for (int i = 0; i < 2; i++) {
        w.Setup.size.y = i ? 0.3f : 0.08f;
        w.Setup.center.y = w.Setup.size.y / 2;
        told(0, Orders_Put);
        PURR_CHECK(cut(0)->holes == i && (!i || fabsf(cut(0)->high - 0.2f) < 0.001f));
    }
    purr_world_free(&w);
}

// How wide its hole is, half a metre each way of which is for who walks by, and how high
static bool is_wide(double x, double z, double high)
{
    const purr_float4 b = cut(0)->bounds;
    const bool right = cut(0)->holes == 1 && fabs(b.z - b.x - 1 - x) < 0.05 && fabs(b.w - b.y - 1 - z) < 0.05 && fabs(cut(0)->high - high + 0.1) < 0.001;
    if (!right) printf("    %.3f by %.3f and up to %.3f, not %.3f by %.3f and %.3f\n", (double)(b.z - b.x) - 1, (double)(b.w - b.y) - 1, (double)cut(0)->high + 0.1, x, z, high);
    return right;
}

// One size for every shape, as Unity's: its middle is at 0.5
PURR_TEST(obstacle_sized_as_unitys)
{
    start(&w, Play_Crate, AGENT, 1, false);
    run(2);
    PURR_CHECK(is_wide(1, 1, 1));
    order(0, Orders_Size, (purr_float3){3, 2, 5});
    PURR_CHECK(is_wide(3, 5, 1.5));
    w.Setup.shape = Navigation_ObstacleShape_Round;
    told(0, Orders_Shape);
    PURR_CHECK(is_wide(3, 3, 1.5));
    w.Setup.shape = Navigation_ObstacleShape_Box;
    told(0, Orders_Shape);
    PURR_CHECK(is_wide(3, 5, 1.5));
    order(0, Orders_Tall, (purr_float3){0, 4, 0});
    PURR_CHECK(is_wide(3, 5, 2.5));
    order(0, Orders_Wide, (purr_float3){1, 0, 0});
    PURR_CHECK(is_wide(2, 2, 2.5));
    w.Setup.shape = Navigation_ObstacleShape_Round;
    told(0, Orders_Shape);
    PURR_CHECK(is_wide(2, 2, 2.5));
    purr_world_free(&w);
}

PURR_TEST(obstacle_of_another_area)
{
    start(&w, Play_Dear, AGENT, 1, false);
    ask(-6, 0.2f, 6, 0.2f);
    run(2);
    // Round it, as through it is 3 m at four times the price; and as good as a hole for those who don't walk that area
    PURR_CHECK(cut(0)->holes == 1 && cut(0)->area == 1 && w.Log.status == Navigation_PathStatus_Complete && w.Log.length > 12.1f && w.Log.length < 13 && !w.Log.blocked);
    w.Asks.mask = 1;
    run(1);
    PURR_CHECK(w.Log.status == Navigation_PathStatus_Complete && w.Log.length > 12.1f && w.Log.blocked && fabsf(w.Log.hit.x + 1.5f) < 0.001f);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- in it

// One it's put on walks out by itself, no faster than it walks, and on
PURR_TEST(obstacle_put_on_one_who_walks)
{
    for (int kind = 0; kind < 3; kind++) {
        start(&w, Play_Crate, (Kinds)kind, 1, false);
        run(2);
        order(0, Orders_Place, (purr_float3){-3, 0, 5});
        w.Setup.still = false;
        run(30);
        PURR_CHECK(cut(0)->holes == 1);
        const purr_float3 at = of(0)->at;
        // Around it, a little nearer to one side
        w.Setup.size = (purr_float3){4, 1, 4};
        w.Setup.carves = true;
        w.Setup.center = (purr_float3){0, 0.5f, 0};
        told(0, Orders_Destroy);
        w.Setup.at = (purr_float3){at.x + 0.3f, 0, at.z + 0.6f};
        w.Setup.order = Orders_Put;
        w.Setup.who = 77;
        purr_world_tick(&w);
        w.Setup.order = Orders_None;
        purr_world_tick(&w);
        PURR_CHECK(cut(0)->holes == 1 && of(0)->off > 1);
        int out = 0;
        for (; out < 200 && of(0)->off > 0.01f; out++) {
            PURR_CHECK(of(0)->any && (kind != 0 || (of(0)->stale && of(0)->pending && of(0)->remaining > 5)));
            purr_world_tick(&w);
        }
        const int way = out;
        for (; out < 600 && w.Log.arrived == 0; out++) purr_world_tick(&w);
        printf("    kind %d: out after %d ticks, there after %d, %.2f m/s at most, %d searches\n", kind, way, out, (double)of(0)->fastest, of(0)->searched);
        PURR_CHECK(way > 20 && way < 60 && w.Log.arrived == 1 && of(0)->fastest < 3.6f && of(0)->searched == 2);
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- many

static double ms_since(uint64_t from) { return (double)(purr_time_now_ns() - from) / 1e6; }

static int by_time(const void *a, const void *b) { return *(const double *)a < *(const double *)b ? -1 : *(const double *)a > *(const double *)b; }

// What half of the ticks take no longer than: others use this machine too
static double ticks(int count)
{
    static double each[1024];
    for (int t = 0; t < count; t++) {
        const uint64_t from = purr_time_now_ns();
        run(1);
        each[t] = ms_since(from);
    }
    qsort(each, count, sizeof *each, by_time);
    return each[count / 2];
}

static int count_stale(void)
{
    int stale = 0;
    for (int i = 0; i < purr_list_count(w.Log.all); i++) stale += ((const Seen *)purr_list_at(w.Log.all, i, sizeof(Seen)))->stale;
    return stale;
}

// A door that shuts on 1,000 whose way it was: the ground is whole for none of them, and each has to look for where to go now
PURR_TEST(obstacle_door_shuts_on_a_crowd)
{
    start(&w, Play_Crowd, AGENT, 1000, false);
    w.Setup.still = false;
    const double first = ticks(1);
    const double open = ticks(25);
    const uint64_t from = purr_time_now_ns();
    told(0, Orders_Shut);
    const double shuts = ms_since(from);
    const int waited = count_stale();
    int waits = 0;
    double searching = 0;
    for (; count_stale() > 0 && waits < 400; waits++) {
        const uint64_t tick = purr_time_now_ns();
        run(1);
        searching += ms_since(tick);
    }
    const double shut = ticks(25);
    int in = 0;
    for (int i = 0; i < 64; i++) in += of(i)->off > 0.01f;
    printf("    open %.2f ms a tick (%.1f in the first), %.2f as it shuts on %d, %.2f while they search for %d ticks, %.2f after that\n", open, first, shuts, waited, searching / waits, waits, shut);
    PURR_CHECK(cut(0)->holes == 1 && waited > 900 && waits > 20 && waits < 300 && in == 0);
    purr_world_free(&w);
}

// 100 that stand still cost next to nothing where they've cut their holes, and only those near them anything where they're gone around
PURR_TEST(obstacle_at_rest)
{
    static purr_world worlds[3];
    static double each[3][30];
    static const char *const WHAT[] = {"with none", "with 100 holes", "with 100 gone around"};
    for (int with = 0; with < 3; with++) {
        start(&w, Play_Rest, AGENT, 1000, with > 0);
        w.Setup.carves = with == 1;
        w.Setup.still = false;
        run(5);
        PURR_CHECK(cut(0)->holes == (with == 1 ? 100 : 0));
        purr_world_copy(&worlds[with], &w);
        purr_world_free(&w);
    }
    // (By turns, so that whatever else runs on this machine is in all of them)
    for (int t = 0; t < 30; t++)
        for (int with = 0; with < 3; with++) {
            const uint64_t from = purr_time_now_ns();
            purr_world_tick(&worlds[with]);
            each[with][t] = ms_since(from);
        }
    printf("    1,000 agents a tick:");
    for (int with = 0; with < 3; with++) {
        qsort(each[with], 30, sizeof(double), by_time);
        printf(" %.2f ms %s%s", each[with][7], WHAT[with], with < 2 ? "," : "\n");
        purr_world_free(&worlds[with]);
    }
    PURR_CHECK(SANITIZED || (each[1][7] < each[0][7] * 2.2 && each[2][7] < each[0][7] * 2.5));
}

// ---------------------------------------------------------------- the same on every machine

static uint64_t hash_without_meshes(const purr_world *from)
{
    static purr_world copy;
    purr_world_copy(&copy, from);
    copy.Setup.order = Orders_Lose;
    purr_world_tick(&copy);
    return purr_world_hash(&copy);
}

PURR_TEST(obstacle_rolled_back_and_joined)
{
    static purr_world before, joined, bare;
    start(&w, Play_Doors, AGENT, 6, true);
    ask(-3, 0, 3, 0);
    w.Setup.still = false;
    run(50);
    purr_world_copy(&before, &w);
    // Eight ticks over a door that shuts, and once more
    for (int again = 0; again < 2; again++) {
        static uint64_t went[8];
        for (int t = 0; t < 8; t++) {
            if (t == 3) told(0, Orders_Shut);
            else run(1);
            const uint64_t hash = purr_world_hash(&w);
            PURR_CHECK(again == 0 || hash == went[t]);
            went[t] = hash;
        }
        if (again == 0) purr_world_copy(&w, &before);
    }
    // One who joins by all of the match, and one whose world lacks the cut meshes
    const uint32_t size = purr_world_pack(&w, NULL, 0);
    uint8_t *bytes = malloc(size + 64);
    const uint32_t packed = purr_world_pack(&w, bytes, size + 64);
    PURR_REQUIRE(purr_world_unpack(&joined, bytes, packed));
    free(bytes);
    purr_world_copy(&bare, &w);
    bare.Setup.order = Orders_Lose; // (as the tick ends)
    purr_world_tick(&bare);
    bare.Setup.order = Orders_None;
    purr_world_tick(&w);
    purr_world_tick(&joined);
    PURR_CHECK(purr_world_hash(&bare) != purr_world_hash(&w));
    for (int t = 0; t < 60; t++) {
        purr_world_tick(&w);
        purr_world_tick(&joined);
        purr_world_tick(&bare);
        PURR_REQUIRE(bare.Log.length == w.Log.length && bare.Log.early == w.Log.early && bare.Log.nearest.x == w.Log.nearest.x);
        PURR_REQUIRE(purr_world_hash(&w) == purr_world_hash(&joined));
        PURR_REQUIRE(hash_without_meshes(&w) == hash_without_meshes(&bare));
    }
    purr_world_free(&joined);
    purr_world_free(&bare);
    purr_world_free(&before);
    purr_world_free(&w);
}

// Those that move, and are gone around or cut again as they do
PURR_TEST(obstacle_that_moves_rolled_back_and_joined)
{
    static purr_world before, joined;
    static const Kinds KINDS[] = {AGENT, Kinds_Avoiding, Kinds_Flyer, FOLLOWER};
    for (int k = 0; k < 4; k++) {
        start(&w, Play_Rest, KINDS[k], 60, true);
        w.Setup.things = 40;
        w.Setup.carves = w.Setup.always = k == 3;
        w.Setup.volume = k == 2;
        w.Setup.still = false;
        run(2);
        order(-1, Orders_Turn, (purr_float3){0, 0.7f, 0});
        order(-1, Orders_Move, (purr_float3){0.8f, 0, -0.5f});
        run(20);
        PURR_CHECK(cut(0)->holes == (k == 3 ? 40 : 0));
        purr_world_copy(&before, &w);
        static uint64_t went[8];
        for (int again = 0; again < 2; again++) {
            for (int t = 0; t < 8; t++) {
                run(1);
                const uint64_t hash = purr_world_hash(&w);
                PURR_CHECK(again == 0 || hash == went[t]);
                went[t] = hash;
            }
            if (again == 0) purr_world_copy(&w, &before);
        }
        const uint32_t size = purr_world_pack(&w, NULL, 0);
        uint8_t *bytes = malloc(size + 64);
        const uint32_t packed = purr_world_pack(&w, bytes, size + 64);
        PURR_REQUIRE(purr_world_unpack(&joined, bytes, packed));
        free(bytes);
        for (int t = 0; t < 20; t++) {
            purr_world_tick(&w);
            purr_world_tick(&joined);
            PURR_REQUIRE(purr_world_hash(&w) == purr_world_hash(&joined));
        }
        purr_world_free(&joined);
        purr_world_free(&before);
        purr_world_free(&w);
    }
}

#ifdef NAVIGATION_TEST_JOBS
PURR_TEST(obstacle_the_same_on_threads)
{
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        puts("    one core: nothing to compare");
        return;
    }
    static purr_world b;
    for (int cuts = 0; cuts < 2; cuts++) {
        start(&w, Play_Rest, AGENT, 300, true);
        w.Setup.carves = w.Setup.always = cuts != 0;
        w.Setup.still = false;
        order(-1, Orders_Move, (purr_float3){1.5f, 0, -0.5f});
        purr_world_copy(&b, &w);
        for (int t = 0; t < 25; t++) {
            purr_world_tick(&w);
            purr_world_tick_on(&b, jobs);
            PURR_REQUIRE(purr_world_hash(&w) == purr_world_hash(&b));
        }
        purr_world_free(&w);
        purr_world_free(&b);
    }
}
#endif
