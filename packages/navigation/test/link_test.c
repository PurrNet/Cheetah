#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "purr/debug.h"
#include "purr/time.h"
#include "purr_test.h"

#ifdef NAVIGATION_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// Links (link.purr): what they join and when, the ways that go over them, and what those who walk do there.

static purr_world w;

typedef Navigation_LinkInfo Info;
typedef Navigation_LinkWay Way;

static purr_float3 at3(float x, float y, float z) { return (purr_float3){x, y, z}; }

static void begin(void)
{
    memset(&w, 0, sizeof w);
    purr_world_init(&w, 1.0f / 50.0f);
}

static void run(int ticks) { for (int i = 0; i < ticks; i++) purr_world_tick(&w); }

static Plan *floor_at(int id, purr_float3 at, float x, float z, float width, float depth, float cell)
{
    Plan *plan = (Plan *)purr_list_add(&w.Setup.floors, sizeof(Plan), PURR_WHERE_Setup);
    *plan = (Plan){.id = id, .at = at, .size = {x, z, width, depth}, .cell = cell, .price = 4, .radius = 0.5f, .step = 0.4f};
    return plan;
}

static void hole(Plan *plan, float x, float z, float width, float depth)
{
    *(purr_float4 *)purr_list_add(&plan->holes, sizeof(purr_float4), PURR_WHERE_Setup) = (purr_float4){x, z, width, depth};
}

static Info info(purr_float3 start, purr_float3 end)
{
    return (Info){.enabled = true, .start = start, .end = end, .bothWays = true, .everyAgent = true, .mask = -1, .area = -1, .cost = 1, .reach = 1, .sized = true, .follows = true};
}

static Act *act(Acts what, int who)
{
    Act *a = (Act *)purr_list_add(&w.Setup.acts, sizeof(Act), PURR_WHERE_Setup);
    a->what = what;
    a->who = who;
    a->other = a->of = -1;
    return a;
}

static Act *to(Acts what, int who, purr_float3 where)
{
    Act *a = act(what, who);
    a->to = where;
    return a;
}

static void name(purr_text *text, const char *is) { purr_text_set(text, (purr_str){is, (int32_t)strlen(is), (int32_t)strlen(is)}, PURR_WHERE_Setup); }

// One on the object `who`, which is made where there's none
static Info *link_on(int who, purr_float3 start, purr_float3 end)
{
    Act *a = act(Acts_Link, who);
    a->link = info(start, end);
    return &a->link;
}

static Info *link_in(Act *links, purr_float3 start, purr_float3 end)
{
    Info *i = (Info *)purr_list_add(&links->links, sizeof(Info), PURR_WHERE_Setup);
    *i = info(start, end);
    return i;
}

static Question *ask(purr_float3 from, purr_float3 where)
{
    Question *q = (Question *)purr_list_add(&w.Setup.asks, sizeof(Question), PURR_WHERE_Setup);
    *q = (Question){.from = from, .to = where, .mask = -1};
    return q;
}

static const Answer *answer(int i)
{
    static const Answer NONE;
    return i < purr_list_count(w.Log.answers) ? (const Answer *)purr_list_at(w.Log.answers, i, sizeof(Answer)) : &NONE;
}

static purr_float3 corner(const Answer *a, int i)
{
    const int count = purr_list_count(a->corners);
    if (i < 0) i += count;
    return i >= 0 && i < count ? *(const purr_float3 *)purr_list_at(a->corners, i, sizeof(purr_float3)) : at3(NAN, NAN, NAN);
}

static float apart(purr_float3 a, purr_float3 b) { return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)); }

// Whether a path has a corner there
static bool past(const Answer *a, purr_float3 p)
{
    for (int i = 0; i < purr_list_count(a->corners); i++)
        if (apart(corner(a, i), p) < 0.002f) return true;
    return false;
}

static void show(const Answer *a)
{
    printf("    %d %.3f:", a->status, (double)a->length);
    for (int i = 0; i < purr_list_count(a->corners); i++) printf(" (%.3f %.3f %.3f)", (double)corner(a, i).x, (double)corner(a, i).y, (double)corner(a, i).z);
    printf("\n");
}

static bool near_to(float a, float b) { return fabsf(a - b) < 0.002f; }

static const Answer *asks(purr_float3 from, purr_float3 where)
{
    ask(from, where);
    run(1);
    return answer(0);
}

static int ways(void) { return purr_list_count(w.Navigation_LinkWays.all); }

static char heard[4096];
static int said;
static void hears(int kind, const char *text, const char *file, int line)
{
    (void)kind, (void)file, (void)line;
    said++;
    snprintf(heard, sizeof heard, "%s", text);
}

// Two floors of 10 m by 10, the second 4 m up and 3 m further on x
static void two_floors(void)
{
    begin();
    floor_at(0, at3(0, 0, 0), -5, -5, 10, 10, 2);
    floor_at(1, at3(13, 4, 0), -5, -5, 10, 10, 2);
}

// ---------------------------------------------------------------- the ways

PURR_TEST(link_a_jump_between_two_floors)
{
    two_floors();
    link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 2));
    run(2);
    PURR_CHECK(ways() == 2);
    const Answer *a = asks(at3(-4, 0, -3), at3(17, 4, -3));
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && purr_list_count(a->corners) == 4);
    PURR_CHECK(past(a, at3(4.5f, 0, 2)) && past(a, at3(8.5f, 4, 2)) && apart(corner(a, -1), at3(17, 4, -3)) < 0.001f);
    PURR_CHECK(near_to(a->length, 2 * hypotf(8.5f, 5) + hypotf(4, 4)));
    a = asks(at3(17, 4, -3), at3(-4, 0, -3));
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && near_to(a->length, 2 * hypotf(8.5f, 5) + hypotf(4, 4)));
    // On one floor it's as if there were none
    a = asks(at3(-4, 0, -3), at3(3, 0, 4));
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && near_to(a->length, hypotf(7, 7)) && purr_list_count(a->corners) == 2);
    // One way only: from the far side one comes as near as that ground goes
    link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 2))->bothWays = false;
    run(1);
    PURR_CHECK(ways() == 1);
    PURR_CHECK(asks(at3(-4, 0, -3), at3(17, 4, -3))->status == Navigation_PathStatus_Complete);
    a = asks(at3(17, 4, -3), at3(-4, 0, -3));
    PURR_CHECK(a->status == Navigation_PathStatus_Partial && apart(corner(a, -1), at3(8, 4, -3)) < 0.002f);
    // Off, and gone
    link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 2))->enabled = false;
    a = asks(at3(-4, 0, -3), at3(17, 4, -3));
    PURR_CHECK(ways() == 0 && a->status == Navigation_PathStatus_Partial && near_to(corner(a, -1).x, 5));
    link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 2));
    PURR_CHECK(asks(at3(-4, 0, -3), at3(17, 4, -3))->status == Navigation_PathStatus_Complete);
    act(Acts_Destroy, 10);
    run(2);
    PURR_CHECK(ways() == 0 && asks(at3(-4, 0, -3), at3(17, 4, -3))->status == Navigation_PathStatus_Partial);
    purr_world_free(&w);
}

// A goal no link goes to: as near to it as any ground that's come to is
PURR_TEST(link_to_no_goal)
{
    two_floors();
    floor_at(2, at3(30, 0, 0), -5, -5, 10, 10, 2);
    floor_at(3, at3(-30, 0, 0), -5, -5, 10, 10, 2);
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    run(2);
    const Answer *a = asks(at3(-4, 0, 0), at3(28, 0, 1));
    PURR_CHECK(a->status == Navigation_PathStatus_Partial && past(a, at3(8.5f, 4, 0)) && apart(corner(a, -1), at3(18, 4, 1)) < 0.002f);
    // ...which may be the ground one is on
    a = asks(at3(3, 0, 0), at3(-28, 0, 1));
    PURR_CHECK(a->status == Navigation_PathStatus_Partial && !past(a, at3(8.5f, 4, 0)) && apart(corner(a, -1), at3(-5, 0, 1)) < 0.002f);
    purr_world_free(&w);
}

// Twelve floors in a row, each joined to the next one
PURR_TEST(link_many_in_a_row)
{
    begin();
    for (int i = 0; i < 12; i++) floor_at(i, at3((float)i * 6, (float)(i % 3), 0), -2, -2, 4, 4, 1);
    for (int i = 0; i < 11; i++) link_on(20 + i, at3((float)i * 6 + 1.5f, (float)(i % 3), i % 2 ? 1.f : -1.f), at3((float)i * 6 + 4.5f, (float)((i + 1) % 3), i % 2 ? 1.f : -1.f));
    run(2);
    PURR_CHECK(ways() == 22);
    const Answer *a = asks(at3(0, 0, 0), at3(66, 2, 0));
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && purr_list_count(a->corners) == 24);
    // With the seventh gone it ends before that
    act(Acts_Unlink, 26);
    run(1);
    a = asks(at3(0, 0, 0), at3(66, 2, 0));
    PURR_CHECK(a->status == Navigation_PathStatus_Partial && purr_list_count(a->corners) == 14 && near_to(corner(a, -1).x, 38));
    purr_world_free(&w);
}

// A cheap one is gone to even where that's away from the goal, and one that costs more than it saves isn't
PURR_TEST(link_a_teleporter_or_a_long_walk)
{
    begin();
    floor_at(0, at3(0, 0, 0), -50, -5, 100, 10, 2);
    Info *cheap = link_on(10, at3(-48, 0, 0), at3(48, 0, 0));
    cheap->cost = 0;
    cheap->entering = 10;
    run(2);
    const Answer *a = asks(at3(-38, 0, 0), at3(40, 0, 0));
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && past(a, at3(-48, 0, 0)) && past(a, at3(48, 0, 0)));
    // Here both ways cost the same but for half a metre
    a = asks(at3(-20.25f, 0, 0), at3(20, 0, 0));
    PURR_CHECK(!past(a, at3(-48, 0, 0)) && purr_list_count(a->corners) == 2);
    a = asks(at3(-10, 0, 0), at3(11, 0, 0));
    PURR_CHECK(!past(a, at3(-48, 0, 0)) && near_to(a->length, 21));
    // Two of them, one after the other
    cheap = link_on(10, at3(-48, 0, 0), at3(0, 0, 4));
    cheap->cost = 0;
    cheap = link_on(11, at3(0, 0, 4), at3(48, 0, 0));
    cheap->cost = 0;
    run(1);
    a = asks(at3(-38, 0, 0), at3(40, 0, 0));
    PURR_CHECK(past(a, at3(-48, 0, 0)) && past(a, at3(0, 0, 4)) && past(a, at3(48, 0, 0)));
    // One that costs nothing to right where one goes, with nothing left of the way from there
    act(Acts_Unlink, 11);
    link_on(10, at3(-48, 0, 0), at3(48, 0, 0))->cost = 0;
    run(1);
    a = asks(at3(-38, 0, 0), at3(48, 0, 0));
    PURR_CHECK(past(a, at3(-48, 0, 0)) && purr_list_count(a->corners) == 3);
    purr_world_free(&w);
}

// Two triangles as large as the floor: a link is gone to straight, wherever it begins in them
PURR_TEST(link_in_large_triangles)
{
    begin();
    floor_at(0, at3(0, 0, 0), -30, -30, 60, 60, 60);
    floor_at(1, at3(100, 0, 0), -30, -30, 60, 60, 60);
    link_on(10, at3(-3, 0, 11), at3(97, 0, 11));
    link_on(11, at3(-3, 0, -28), at3(97, 0, -28));
    run(2);
    const Answer *a = asks(at3(-20, 0, 5), at3(120, 0, 7));
    PURR_CHECK(purr_list_count(a->corners) == 4 && past(a, at3(-3, 0, 11)));
    PURR_CHECK(near_to(a->length, hypotf(17, 6) + 100 + hypotf(23, 4)));
    a = asks(at3(-20, 0, -20), at3(120, 0, -25));
    PURR_CHECK(purr_list_count(a->corners) == 4 && past(a, at3(-3, 0, -28)));
    purr_world_free(&w);
}

// A wide one is gone over where that's shortest, on ground that's there
PURR_TEST(link_a_wide_one)
{
    begin();
    floor_at(0, at3(0, 0, 0), -10, -10, 20, 20, 2);
    floor_at(1, at3(24, 0, 0), -10, -10, 20, 20, 2);
    link_on(10, at3(9.5f, 0, 0), at3(14.5f, 0, 0))->width = 10;
    run(2);
    const Answer *a = asks(at3(0, 0, 2), at3(24, 0, 4));
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && fabsf(a->length - hypotf(24, 2)) < 0.05f);
    a = asks(at3(5, 0, 8), at3(20, 0, 8));
    PURR_CHECK(past(a, at3(9.5f, 0, 5)) && past(a, at3(14.5f, 0, 5)));
    a = asks(at3(5, 0, -8), at3(20, 0, -8));
    PURR_CHECK(past(a, at3(9.5f, 0, -5)));
    // With a wall over most of it, through what's left: from 5 to 4 m
    to(Acts_Place, 30, at3(9.5f, 0, -1));
    run(1);
    to(Acts_Box, 30, at3(3, 2, 9));
    run(2);
    a = asks(at3(5, 0, -4), at3(20, 0, -4));
    PURR_CHECK(a->status == Navigation_PathStatus_Complete && past(a, at3(14.5f, 0, 4)) && a->length > hypotf(4.5f, 8) * 2);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- what they join

PURR_TEST(link_ends_join_ground_within_reach)
{
    begin();
    floor_at(0, at3(0, 0, 0), -5, -5, 10, 10, 2)->step = 0.7f;
    floor_at(1, at3(13, 0, 0), -5, -5, 10, 10, 2)->radius = 0.3f;
    // All round it by a metre
    link_on(10, at3(5.9f, 0, 0), at3(8.5f, 0.5f, 0));
    run(2);
    PURR_CHECK(ways() == 2 && past(asks(at3(0, 0, 0), at3(13, 0, 0)), at3(5, 0, 0)));
    link_on(10, at3(5.8f, 0.8f, 0), at3(8.5f, 0, 0));
    run(1);
    PURR_CHECK(ways() == 0);
    // Beside it, and above or below it
    Info *i = link_on(10, at3(5.9f, 0.9f, 0), at3(8.5f, 0, 0));
    i->rise = (purr_optional_float){.value = 1, .ok = true};
    run(1);
    PURR_CHECK(ways() == 2);
    i = link_on(10, at3(5.9f, 1.1f, 0), at3(8.5f, 0, 0));
    i->rise = (purr_optional_float){.value = 1, .ok = true};
    run(1);
    PURR_CHECK(ways() == 0);
    // As far as those who walk there are wide, and as high as they step up: 0.5 and 0.7 m, and 0.3 and 0.4 m
    static const struct { float x, y, x2, y2; int ways; } SIZES[] = {{5.45f, 0.65f, 7.75f, 0.35f, 2}, {5.55f, 0, 8.5f, 0, 0}, {4, 0.75f, 8.5f, 0, 0}, {4, 0, 7.65f, 0, 0}, {4, 0, 8.5f, -0.45f, 0}};
    for (int k = 0; k < 5; k++) {
        i = link_on(10, at3(SIZES[k].x, SIZES[k].y, 0), at3(SIZES[k].x2, SIZES[k].y2, 0));
        i->reach = -1;
        i->rise = (purr_optional_float){.value = -1, .ok = true};
        run(1);
        PURR_CHECK(ways() == SIZES[k].ways);
    }
    // The floor within its height, of two above each other
    floor_at(2, at3(0, 1.5f, 0), -5, -5, 10, 10, 2);
    i = link_on(10, at3(0, 1.3f, 0), at3(8.5f, 0, 0));
    i->rise = (purr_optional_float){.value = 0.5f, .ok = true};
    run(2);
    const Way *way = (const Way *)purr_list_at(w.Navigation_LinkWays.all, 0, sizeof(Way));
    PURR_CHECK(ways() == 2 && near_to(way->a.y > way->b.y ? way->a.y : way->b.y, 1.5f));
    // An end that comes down on what's under it: the nearest, no further than it may, and never one above it
    static const struct { float y, falls, y2, falls2, width; int ways; float on; } FALLS[] = {
        {0, 0, 6, 4, 0, 0, 0}, {0, 0, 6, 5, 0, 2, 1.5f}, {0, 0, 1, 1.1f, 0, 2, 0}, {0, 0, 1, 0.9f, 0, 0, 0}, {1.5f, 0, 1.5f, 0, 0, 0, 0}, {1.5f, 1.6f, 1.5f, 0, 0, 2, 1.5f}, {0, 0, 6, 4, 1, 0, 0}, {0, 0, 6, 5, 1, 6, 1.5f}};
    for (int k = 0; k < 8; k++) {
        i = link_on(10, at3(8.5f, FALLS[k].y, 0), at3(0, FALLS[k].y2, 0));
        i->reach = 0.2f;
        i->startFalls = FALLS[k].falls;
        i->endFalls = FALLS[k].falls2;
        i->width = FALLS[k].width;
        run(1);
        PURR_CHECK(ways() == FALLS[k].ways);
        way = ways() ? (const Way *)purr_list_at(w.Navigation_LinkWays.all, 0, sizeof(Way)) : NULL;
        PURR_CHECK(!way || (near_to(way->a.y > way->b.y ? way->a.y : way->b.y, FALLS[k].on) && near_to(way->a.y < way->b.y ? way->a.y : way->b.y, 0)));
    }
    // The edge of a wide one lies over ground, or it isn't there
    i = link_on(10, at3(5.2f, 0, 0), at3(8.5f, 0, 0));
    i->width = 4;
    run(1);
    PURR_CHECK(ways() == 0);
    i = link_on(10, at3(4.8f, 0, 6), at3(8.5f, 0, 6)); // (from z = 4 to 5 alone)
    i->width = 4;
    run(1);
    PURR_CHECK(ways() > 0);
    for (int k = 0; k < ways(); k++) PURR_CHECK(((const Way *)purr_list_at(w.Navigation_LinkWays.all, k, sizeof(Way)))->a.z <= 5.001f);
    purr_world_free(&w);
}

// One that joins nothing says so once, and what to do; one that's off, or that joins something in time, says nothing
PURR_TEST(link_with_no_ground_says_so)
{
    purr_debug_log_to(hears);
    two_floors();
    said = 0;
    link_on(10, at3(4.5f, 0, 0), at3(11, 7, 0));
    link_on(11, at3(4.5f, 0, 0), at3(11, 7, 0))->enabled = false;
    link_on(12, at3(4.5f, 0, 0), at3(11, 6, 0));
    run(50);
    PURR_CHECK(said == 0);
    link_on(12, at3(4.5f, 0, 0), at3(11, 4, 0));
    run(200);
    PURR_CHECK(said == 1 && strstr(heard, "its end is at") && strstr(heard, "3.00 m above or below it") && !strstr(heard, "its start"));
    printf("    %s\n", heard);
    // ...and says it again once it was there and isn't
    link_on(10, at3(4.5f, 0, 0), at3(11, 4, 0));
    run(2);
    PURR_CHECK(ways() == 4);
    act(Acts_Remove, 1);
    run(150);
    PURR_CHECK(said == 3 && ways() == 0);
    // One that can't be is told why
    link_on(12, at3(4.5f, 0, 0), at3(11, 4, 0))->width = -2;
    run(3);
    PURR_CHECK(said == 4 && strstr(heard, "its width is -2"));
    printf("    %s\n", heard);
    // One of a list by its place there: it may be the level's as well as code's
    link_in(act(Acts_Links, 11), at3(4.5f, 0, 0), at3(11, 4, 0))->width = -3;
    run(3);
    PURR_CHECK(said == 5 && strstr(heard, "link 0 of entity"));
    purr_debug_log_to(NULL);
    purr_world_free(&w);
}

// A list that code gives an object is replaced whole, and is beside the one that's placed there
PURR_TEST(link_lists_from_code)
{
    two_floors();
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    Act *a = act(Acts_Links, 10);
    link_in(a, at3(4.5f, 0, 2), at3(8.5f, 4, 2));
    link_in(a, at3(4.5f, 0, 4), at3(8.5f, 4, 4));
    run(2);
    PURR_CHECK(ways() == 6);
    PURR_CHECK(past(asks(at3(4, 0, 4), at3(9, 4, 4)), at3(4.5f, 0, 4)));
    a = act(Acts_Links, 10);
    link_in(a, at3(4.5f, 0, 2), at3(8.5f, 4, 2))->bothWays = false;
    run(1);
    PURR_CHECK(ways() == 3 && !past(asks(at3(4, 0, 4), at3(9, 4, 4)), at3(4.5f, 0, 4)));
    act(Acts_Links, 10);
    run(2);
    PURR_CHECK(ways() == 2);
    act(Acts_Unlink, 10);
    run(2);
    PURR_CHECK(ways() == 0);
    purr_world_free(&w);
}

// Who may take it: by the bits of a mask, and by the agent type
PURR_TEST(link_masks_and_agent_types)
{
    begin();
    // (Grid's are from 0 to 4 each way, and so are Tiles', which has a floor at y = 3 too)
    name((purr_text *)purr_list_add(&w.Setup.bakes, sizeof(purr_text), PURR_WHERE_Setup), "Grid");
    name((purr_text *)purr_list_add(&w.Setup.bakes, sizeof(purr_text), PURR_WHERE_Setup), "Tiles");
    floor_at(0, at3(20, 0, 0), -5, -5, 10, 10, 2);
    Info *i = link_on(10, at3(3, 0, 0.5f), at3(16, 0, 0));
    i->mask = 4;
    run(2);
    PURR_CHECK(ways() == 4); // (both types have ground there, and both walk what code made)
    Question *q = ask(at3(1, 0, 1), at3(20, 0, 0));
    q = ask(at3(1, 0, 1), at3(20, 0, 0));
    q->mask = 1;
    q = ask(at3(1, 0, 1), at3(20, 0, 0));
    name(&q->agent, "Grid");
    q = ask(at3(1, 0, 1), at3(20, 0, 0));
    q->mask = 5;
    run(1);
    PURR_CHECK(answer(0)->status == Navigation_PathStatus_Complete && answer(1)->status == Navigation_PathStatus_Partial && answer(2)->status == Navigation_PathStatus_Complete && answer(3)->status == Navigation_PathStatus_Complete);
    // For one type alone, the project's first by its own name too
    static const char *const TYPES[] = {"", "Grid", "Walker"};
    for (int k = 0; k < 3; k++) {
        i = link_on(10, at3(3, 0, 0.5f), at3(16, 0, 0));
        i->everyAgent = false;
        if (k) name(&i->agent, TYPES[k]);
        run(1);
        PURR_CHECK(ways() == 2);
        for (int type = 0; type < 3; type++) {
            q = ask(at3(1, 0, 1), at3(20, 0, 0));
            if (type) name(&q->agent, TYPES[type]);
        }
        run(1);
        for (int type = 0; type < 3; type++) PURR_CHECK(answer(type)->status == ((k == 1) == (type == 1) ? Navigation_PathStatus_Complete : Navigation_PathStatus_Partial));
    }
    purr_world_free(&w);
}

// Said one after another in one tick, by one run of code or by one each, the last word counts: the link is where that has it, open or
// closed, and what's closed where there's none is told so
PURR_TEST(link_changed_again_in_one_tick)
{
    static const Info NONE;
    int wrong = 0, tried = 0;
    purr_debug_log_to(hears);
    for (int all = 0; all < 2; all++) // (one that's placed, or those of a list)
        for (int had = 0; had < 3; had++)
            for (int runs = 0; runs < 2; runs++)
                for (int count = 1; count < 5; count++)
                    for (int no = 0, many = (int)powf(5, (float)count); no < many; no += count == 4 ? 3 : 1) {
                        two_floors();
                        act(Acts_Doers, 0);
                        const Info at[] = {info(at3(4.5f, 0, -2), at3(8.5f, 4, -2)), info(at3(4.5f, 0, 2), at3(8.5f, 4, 2))};
                        act(Acts_None, 10);
                        if (had) {
                            if (all) *link_in(act(Acts_Links, 10), at3(0, 0, 0), at3(0, 0, 0)) = at[0];
                            else act(Acts_Link, 10)->link = at[0];
                        }
                        run(2);
                        if (had == 2) act(Acts_Close, 10)->of = all - 1;
                        run(1);
                        // What there is by the end: whether, which of the two, and whether that's closed
                        bool is = had > 0, closed = had == 2;
                        int which = 0, tells = 0;
                        said = 0;
                        for (int i = 0, left = no; i < count; i++, left /= 5) {
                            const int what = left % 5;
                            Act *a = runs ? (Act *)purr_list_add(&w.Setup.turns, sizeof(Act), PURR_WHERE_Setup) : act(Acts_None, 10);
                            *a = (Act){.who = 10, .other = -1, .of = all - 1};
                            if (what == 0) {
                                a->what = all ? (left / 5) % 2 ? Acts_Links : Acts_Unlinks : Acts_Unlink; // (none is as good as taken away)
                                is = closed = false;
                            } else if (what < 3) {
                                a->what = all ? Acts_Links : Acts_Link, a->link = NONE, which = what - 1;
                                if (all) *link_in(a, at3(0, 0, 0), at3(0, 0, 0)) = at[which];
                                else a->link = at[which], a->of = -1;
                                closed = closed && is && !all; // (a list is all of them as they're to be)
                                is = true;
                            } else {
                                a->what = what == 3 ? Acts_Close : Acts_Open;
                                if (is) closed = what == 3;
                                else tells++;
                            }
                        }
                        run(2);
                        tried++;
                        const Way *way = ways() ? (const Way *)purr_list_at(w.Navigation_LinkWays.all, 0, sizeof(Way)) : NULL;
                        bool good = said == tells && ways() == (is && !closed ? 2 : 0) && (!way || fabsf(way->a.z - (which ? 2.0f : -2.0f)) < 0.001f);
                        // One that's closed is there all the same
                        if (good && closed) act(Acts_Open, 10)->of = all - 1, run(2), good = said == tells && ways() == 2;
                        if (!good && wrong++ < 8) printf("    %s, had %d, %s, %d of them, no. %d: %d ways and %d errors, to be %d, %d, %d and %d\n", all ? "a list" : "one", had, runs ? "one run each" : "one run", count, no, ways(), said, is, which, closed, tells);
                        purr_world_free(&w);
                    }
    printf("    %d wrong of %d\n", wrong, tried);
    PURR_CHECK(wrong == 0);
    purr_debug_log_to(NULL);
}

// Closed to all, and open again; and ground that's switched off, which no end joins
PURR_TEST(link_closed_and_ground_off)
{
    two_floors();
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    run(2);
    act(Acts_Close, 10);
    PURR_CHECK(asks(at3(-4, 0, 0), at3(17, 4, 0))->status == Navigation_PathStatus_Partial && ways() == 0);
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0)); // (it stays closed, whatever else is changed)
    run(1);
    PURR_CHECK(ways() == 0);
    act(Acts_Open, 10);
    PURR_CHECK(asks(at3(-4, 0, 0), at3(17, 4, 0))->status == Navigation_PathStatus_Complete && ways() == 2);
    act(Acts_Off, 1);
    run(2);
    PURR_CHECK(ways() == 0);
    act(Acts_On, 1);
    run(2);
    PURR_CHECK(ways() == 2 && asks(at3(-4, 0, 0), at3(17, 4, 0))->status == Navigation_PathStatus_Complete);
    act(Acts_Off, 10);
    run(2);
    PURR_CHECK(ways() == 0);
    act(Acts_On, 10);
    // For nobody, until it's for someone again
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0))->mask = 0;
    said = 0;
    purr_debug_log_to(hears);
    PURR_CHECK(asks(at3(-4, 0, 0), at3(17, 4, 0))->status == Navigation_PathStatus_Partial);
    run(150);
    purr_debug_log_to(NULL);
    PURR_CHECK(said == 0);
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    PURR_CHECK(asks(at3(-4, 0, 0), at3(17, 4, 0))->status == Navigation_PathStatus_Complete);
    // One that doesn't follow its object is where it was once it's open again, and goes to that once it's switched on again
    static const float WHERE[] = {0, 0, 1, 2};
    for (int k = 0; k < 4; k++) {
        if (k == 0) link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0))->follows = false;
        if (k == 1) act(Acts_Close, 10), to(Acts_Place, 10, at3(0, 0, 1)), run(2), act(Acts_Open, 10);
        if (k == 2) act(Acts_Update, 10);
        if (k == 3) {
            link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0))->enabled = false;
            to(Acts_Place, 10, at3(0, 0, 2));
            run(2);
            link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0))->follows = false;
        }
        run(2);
        PURR_CHECK(ways() == 2 && near_to(((const Way *)purr_list_at(w.Navigation_LinkWays.all, 0, sizeof(Way)))->a.z, WHERE[k]));
    }
    purr_world_free(&w);
}

// Two decks of one ship, with a ladder between them: they sail and turn, and what's joined stays so
PURR_TEST(link_on_a_ship)
{
    two_floors();
    link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 2));
    link_on(11, at3(-4.5f, 0, 0), at3(-4.5f, 0, 4));
    Act *a = act(Acts_Link, 0);
    a->link = info(at3(-4, 0, -4), at3(4, 0, -4));
    a->link.cost = 0;
    run(2);
    const float walks = asks(at3(-4, 0, -3), at3(4, 0, -3))->length;
    PURR_CHECK(near_to(walks, 10));
    to(Acts_Go, 0, at3(-30, 0, 20));
    to(Acts_Turn, 0, at3(0, 2, 0));
    run(60);
    to(Acts_Go, 0, at3(0, 0, 0));
    to(Acts_Turn, 0, at3(0, 0, 0));
    run(1);
    const int number = w.Navigation_LinkWays.number;
    run(1);
    PURR_CHECK(ways() == 2 && w.Navigation_LinkWays.number == number);
    // (It went 36 m to the left and 24 on, and turned by 2.4)
    const float c = cosf(2.4f), n = sinf(2.4f);
    a = NULL;
    const Answer *b = asks(at3(-36 - 4 * c - 3 * n, 0, 24 + 4 * n - 3 * c), at3(-36 + 4 * c - 3 * n, 0, 24 - 4 * n - 3 * c));
    PURR_CHECK(b->status == Navigation_PathStatus_Complete && purr_list_count(b->corners) == 4 && fabsf(b->length - 10) < 0.01f);
    purr_world_free(&w);
}

// Ground cut from under an end takes the link away in the same tick, or moves its end to what's near
PURR_TEST(link_a_hole_over_an_end)
{
    two_floors();
    link_on(10, at3(4, 0, 0), at3(9, 4, 0));
    run(2);
    to(Acts_Place, 30, at3(4, 0, 0));
    run(1);
    to(Acts_Box, 30, at3(4, 2, 4));
    run(1); // (it's there from the end of this tick on)
    PURR_CHECK(ways() == 2);
    run(1);
    PURR_CHECK(ways() == 0 && asks(at3(-4, 0, 0), at3(17, 4, 0))->status == Navigation_PathStatus_Partial);
    act(Acts_Unbox, 30);
    run(2);
    PURR_CHECK(ways() == 2 && asks(at3(-4, 0, 0), at3(17, 4, 0))->status == Navigation_PathStatus_Complete);
    // A small one: the end is beside it then
    to(Acts_Box, 30, at3(0.6f, 2, 0.6f));
    run(2);
    const Answer *a = asks(at3(-4, 0, 0), at3(17, 4, 0));
    PURR_CHECK(ways() == 2 && a->status == Navigation_PathStatus_Complete && !past(a, at3(4, 0, 0)) && near_to(fabsf(corner(a, -3).x - 4) > fabsf(corner(a, -3).z) ? fabsf(corner(a, -3).x - 4) : fabsf(corner(a, -3).z), 0.8f));
    purr_world_free(&w);
}

// From a dock to a ferry that sails and turns, both ends being places on those
PURR_TEST(link_a_dock_and_a_ferry)
{
    begin();
    floor_at(0, at3(0, 0, 0), -5, -5, 10, 10, 2);
    floor_at(1, at3(9, 0.2f, 0), -3, -6, 6, 12, 1)->turned = 0;
    to(Acts_Place, 41, at3(6.5f, 0, 0)); // the gangway's end, which isn't on the ferry's object but where it's put
    run(1);
    Act *a = act(Acts_Link, 0);
    a->link = info(at3(4.5f, 0, 0), at3(0, 0, 0));
    a->other = 41;
    run(2);
    PURR_CHECK(ways() == 2 && asks(at3(0, 0, 0), at3(10, 0, 3))->status == Navigation_PathStatus_Complete);
    // The ferry goes, and both of it are in time with it
    link_on(0, at3(4.5f, 0, 0), at3(6.5f, 0, 0))->reach = 1.4f;
    to(Acts_Go, 1, at3(1, 0, 0));
    run(1);
    int most = 0;
    for (int t = 0; t < 150; t++) {
        run(1);
        if (ways() == 0) break;
        const Way *way = (const Way *)purr_list_at(w.Navigation_LinkWays.all, 0, sizeof(Way));
        const float edge = way->a.x > way->b.x ? way->a.x : way->b.x;
        PURR_REQUIRE(near_to(edge, 6 + 0.02f * (float)(t + 2)) || near_to(edge, 6.5f));
        most = t;
    }
    PURR_CHECK(most > 88 && most < 96 && ways() == 0);
    to(Acts_Go, 1, at3(-1, 0, 0));
    run(40);
    PURR_CHECK(ways() == 2);
    // An end on the ferry itself turns with it
    to(Acts_Go, 1, at3(0, 0, 0));
    to(Acts_Turn, 1, at3(0, 1, 0));
    link_on(1, at3(-2.5f, 0, 0), at3(2.5f, 0, 5));
    run(25);
    PURR_CHECK(ways() == 4);
    purr_world_free(&w);
}

// Its object's size is its ends' too, or isn't; a second one is on an entity of its own with that object's place
PURR_TEST(link_on_objects)
{
    two_floors();
    link_on(0, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    Act *a = act(Acts_Link, 42);
    a->of = 0;
    a->link = info(at3(4.5f, 0, 2), at3(8.5f, 4, 2));
    run(2);
    PURR_CHECK(ways() == 4 && past(asks(at3(4, 0, 3), at3(9, 4, 3)), at3(4.5f, 0, 2)));
    act(Acts_Destroy, 0);
    run(2);
    PURR_CHECK(ways() == 0);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- those who walk over them

static Walks *unit(Acts kind, int who, purr_float3 at, purr_float3 goal)
{
    Act *a = to(kind, who, at);
    a->goal = goal;
    a->walks = (Walks){.mask = -1, .speed = 3.5f, .falls = 1};
    return &a->walks;
}

static void send(int who, purr_float3 goal) { act(Acts_Send, who)->goal = goal; }

static const Seen *seen(int who)
{
    static const Seen NONE;
    for (int i = 0; i < purr_list_count(w.Log.units); i++) {
        const Seen *s = (const Seen *)purr_list_at(w.Log.units, i, sizeof(Seen));
        if (s->id == who) return s;
    }
    return &NONE;
}

static float size_of(purr_float3 v) { return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z); }

// Until it's on a link, or off it again: how many ticks that took, or `most`
static int until(int who, bool on, int most)
{
    int t = 0;
    while (t < most && seen(who)->on != on) run(1), t++;
    return t;
}

static void show_unit(int who)
{
    const Seen *s = seen(who);
    printf("    unit %d at (%.3f %.3f %.3f) place (%.3f %.3f %.3f) v %.3f on %d status %d any %d stale %d remaining %.3f met %d searched %d waits %d corners", who, (double)s->at.x, (double)s->at.y, (double)s->at.z, (double)s->place.x,
        (double)s->place.y, (double)s->place.z, (double)size_of(s->velocity), s->on, s->status, s->any, s->stale, (double)s->remaining, s->met, s->searched, s->waits);
    for (int i = 0; i < purr_list_count(s->corners); i++) {
        const purr_float3 p = *(const purr_float3 *)purr_list_at(s->corners, i, sizeof(purr_float3));
        printf(" (%.2f %.2f %.2f)", (double)p.x, (double)p.y, (double)p.z);
    }
    printf("\n");
}

// Whether it's there, and what it does where it isn't
static bool there(int who, purr_float3 p, float by)
{
    if (apart(seen(who)->at, p) < by) return true;
    show_unit(who);
    return false;
}

static const purr_float3 LEFT = {-4, 0, -3}, RIGHT = {17, 4, -3}, FROM = {4.5f, 0, 2}, INTO = {8.5f, 4, 2};

// One floor, a jump, and on: at its own speed all the way, and straight
PURR_TEST(link_an_agent_goes_over)
{
    two_floors();
    link_on(10, FROM, INTO);
    unit(Acts_Agent, 50, LEFT, RIGHT);
    run(3);
    const float whole = 2 * hypotf(8.5f, 5) + hypotf(4, 4);
    const Seen *s = seen(50);
    PURR_CHECK(s->status == Navigation_PathStatus_Complete && fabsf(s->remaining - whole) < 0.1f && !s->on && purr_list_count(s->corners) == 4);
    PURR_CHECK(s->after.any && apart(s->after.from, FROM) < 0.001f && apart(s->after.to, INTO) < 0.001f && apart(s->after.entry, FROM) < 0.001f);
    const int before = until(50, true, 400);
    PURR_CHECK(before > 100 && before < 200 && w.Log.busy == 1);
    s = seen(50);
    PURR_CHECK(apart(s->at, FROM) < 2.25f * 0.5f && s->by.any && !s->by.back && apart(s->by.from, FROM) < 0.001f && apart(s->by.to, INTO) < 0.001f && !s->after.any);
    int over = 0, bends = 0;
    float left = s->remaining, off = 0;
    purr_float3 was = s->at;
    while (over < 200) {
        run(1);
        s = seen(50);
        if (!s->on) break;
        over++;
        // (It gets on from some way off the line, so its way bends once within a tick)
        const bool bent = size_of(s->velocity) < 3.49f;
        bends += bent;
        PURR_CHECK(size_of(s->velocity) < 3.501f && size_of(s->velocity) > 2.4f && near_to(size_of(s->desired), 3.5f));
        PURR_CHECK(apart(s->at, s->place) < 1e-5f && apart(s->next, INTO) < 0.001f && s->status == Navigation_PathStatus_Complete);
        PURR_CHECK(left - s->remaining > 0.069f && left - s->remaining < 0.0705f && (bent || fabsf(apart(s->at, was) - 0.07f) < 0.0005f));
        const float along = (s->at.x - FROM.x) / 4;
        if (along > 0 && s->at.y > 0) off = fmaxf(off, apart(s->at, at3(FROM.x + 4 * along, 4 * along, 2)));
        left = s->remaining;
        was = s->at;
    }
    // (5.66 m, and up to 1.1 to its beginning)
    PURR_CHECK(over >= 79 && over <= 98 && off < 0.001f && bends <= 1);
    PURR_CHECK(near_to(size_of(s->velocity), 3.5f) && w.Log.busy == 0 && !s->by.any && fabsf(s->at.y - 4) < 1e-5f);
    float slowest = 100;
    for (int t = 0; t < 120; t++) {
        run(1);
        slowest = fminf(slowest, size_of(seen(50)->velocity));
    }
    PURR_CHECK(slowest > 3.4f);
    run(60);
    PURR_CHECK(there(50, RIGHT, 0.01f) && !seen(50)->any && seen(50)->remaining == 0 && seen(50)->searched == 1);
    // And back
    send(50, LEFT);
    PURR_CHECK(until(50, true, 400) < 400 && seen(50)->by.back && apart(seen(50)->by.to, FROM) < 0.001f);
    run(400);
    PURR_CHECK(there(50, LEFT, 0.01f));
    purr_world_free(&w);
}

// Has one in the middle of the jump
static void midway(void)
{
    two_floors();
    link_on(10, FROM, INTO);
    unit(Acts_Agent, 50, at3(2, 0, 2), RIGHT);
    run(3);
    until(50, true, 200);
    run(50);
    const Seen *s = seen(50);
    PURR_REQUIRE(s->on && s->at.y > 1 && s->at.y < 3);
}

// What it's told on a link
PURR_TEST(link_orders_on_the_way_over)
{
    // Another goal: it goes over first
    midway();
    send(50, LEFT);
    run(1);
    PURR_CHECK(seen(50)->on && seen(50)->status == Navigation_PathStatus_Complete && purr_list_count(seen(50)->corners) == 4 && apart(seen(50)->next, INTO) < 0.001f);
    PURR_CHECK(until(50, false, 100) < 60 && seen(50)->at.y == 4 && until(50, true, 100) < 100);
    run(400);
    PURR_CHECK(there(50, LEFT, 0.01f));
    purr_world_free(&w);
    // None: it's on the ground it was going to, and stands there
    midway();
    act(Acts_Reset, 50);
    run(1);
    PURR_CHECK(!seen(50)->on && there(50, INTO, 0.001f) && size_of(seen(50)->velocity) == 0 && !seen(50)->any);
    run(20);
    PURR_CHECK(there(50, INTO, 0.001f));
    purr_world_free(&w);
    // Put where it is, or off and on again: on the ground nearest to that
    for (int k = 0; k < 2; k++) {
        midway();
        const purr_float3 was = seen(50)->at;
        const purr_float3 ground = was.y > 2.5f ? at3(8, 4, 2) : at3(5, 0, 2);
        if (k) act(Acts_Disable, 50);
        else to(Acts_Warp, 50, was);
        run(1);
        PURR_CHECK(!seen(50)->on && w.Log.busy == 0);
        if (k) {
            PURR_CHECK(apart(seen(50)->at, was) < 0.001f);
            act(Acts_Enable, 50);
            run(2);
        }
        PURR_CHECK(apart(seen(50)->at, ground) < 0.001f && !seen(50)->any);
        purr_world_free(&w);
    }
    // Held in the air, and on from there; and faster
    midway();
    act(Acts_Stop, 50);
    run(1);
    const purr_float3 held = seen(50)->at;
    run(30);
    PURR_CHECK(apart(seen(50)->at, held) == 0 && seen(50)->on && size_of(seen(50)->velocity) == 0);
    act(Acts_Resume, 50);
    to(Acts_Speed, 50, at3(7, 0, 0));
    run(1);
    PURR_CHECK(fabsf(apart(seen(50)->at, held) - 0.14f) < 0.001f);
    // Nothing else moves it
    to(Acts_Move, 50, at3(0, 0, 1));
    run(1);
    PURR_CHECK(near_to(seen(50)->at.z, 2) && fabsf(apart(seen(50)->at, held) - 0.28f) < 0.001f);
    to(Acts_Place, 50, at3(0, 0, 0));
    run(2);
    PURR_CHECK(near_to(seen(50)->at.z, 2) && fabsf(apart(seen(50)->at, held) - 0.56f) < 0.001f && seen(50)->on);
    // At its end at once
    act(Acts_Complete, 50);
    run(1);
    PURR_CHECK(!seen(50)->on && seen(50)->at.y == 4 && seen(50)->at.x < 8.7f && size_of(seen(50)->velocity) > 3);
    run(200);
    PURR_CHECK(there(50, RIGHT, 0.01f));
    // ...which it says where there's none
    purr_debug_log_to(hears);
    said = 0;
    act(Acts_Complete, 50);
    run(1);
    PURR_CHECK(said == 1 && strstr(heard, "is on no link"));
    purr_debug_log_to(NULL);
    purr_world_free(&w);
}

// What becomes of the link: one that walks to it finds another way or stops, and one that's on it goes over all the same
PURR_TEST(link_gone_with_someone_on_the_way)
{
    static const Acts HOW[] = {Acts_None, Acts_Unlink, Acts_Destroy, Acts_Off, Acts_Close, Acts_Link};
    for (int k = 0; k < 6; k++) {
        for (int other = 0; other < 2; other++) {
            two_floors();
            link_on(10, FROM, INTO);
            if (other) link_on(11, at3(4.5f, 0, -4), at3(8.5f, 4, -4))->cost = 3;
            unit(Acts_Agent, 50, at3(-4, 0, 2), at3(17, 4, 2));
            run(40);
            PURR_CHECK(seen(50)->status == Navigation_PathStatus_Complete && near_to(seen(50)->after.from.z, 2));
            if (k == 0) link_on(10, FROM, INTO)->enabled = false;
            else if (HOW[k] == Acts_Link) link_on(10, at3(-4, 0, 0), at3(-4, 0, 4)); // (it's moved, and goes nowhere of use)
            else act(HOW[k], HOW[k] == Acts_Close ? 50 : 10);
            run(4);
            const Seen *s = seen(50);
            PURR_CHECK(s->status == (other ? Navigation_PathStatus_Complete : Navigation_PathStatus_Partial) && !s->stale && s->after.any == (other != 0));
            if (other) PURR_CHECK(near_to(s->after.from.z, -4));
            run(500);
            PURR_CHECK(there(50, other ? at3(17, 4, 2) : at3(5, 0, 2), 0.02f));
            if (other || k == 2) {
                purr_world_free(&w);
                continue;
            }
            // It goes on once there's a way again
            PURR_CHECK(!seen(50)->any);
            if (HOW[k] == Acts_Off) act(Acts_On, 10);
            else if (HOW[k] == Acts_Close) act(Acts_Open, 50);
            else link_on(10, FROM, INTO);
            run(300);
            PURR_CHECK(there(50, at3(17, 4, 2), 0.02f));
            purr_world_free(&w);
        }
        midway();
        if (k == 0) link_on(10, FROM, INTO)->enabled = false;
        else if (HOW[k] == Acts_Link) link_on(10, at3(-4, 0, 0), at3(-4, 0, 4));
        else act(HOW[k], HOW[k] == Acts_Close ? 50 : 10);
        run(3);
        PURR_CHECK(ways() == (HOW[k] == Acts_Link ? 2 : 0) && seen(50)->on && apart(seen(50)->by.to, INTO) < 0.001f);
        run(300);
        PURR_CHECK(there(50, RIGHT, 0.01f));
        purr_world_free(&w);
    }
    // A shorter one that comes on has nobody turn round
    two_floors();
    link_on(10, at3(4.5f, 0, -4), at3(8.5f, 4, -4));
    link_on(11, FROM, INTO)->enabled = false;
    unit(Acts_Agent, 50, at3(-4, 0, 2), at3(17, 4, 2));
    run(20);
    link_on(11, FROM, INTO);
    run(10);
    PURR_CHECK(near_to(seen(50)->after.from.z, -4) && seen(50)->searched == 1);
    run(500);
    PURR_CHECK(there(50, at3(17, 4, 2), 0.02f));
    purr_world_free(&w);
}

// One that stands as near its goal as it could come goes on by itself once there's a way, however that comes about, and not with `repaths` off
PURR_TEST(link_that_comes_where_the_way_ended)
{
    static const Acts KINDS[] = {Acts_Agent, Acts_Follower, Acts_Strider};
    enum { SWITCHED, OPENED, PLACED, GIVEN, MOVED, GROUND_ON, GROUND_MADE, GROUND_COMES, FURTHER_ON, FURTHER_GROUND, HOW };
    for (int how = 0; how < HOW; how++)
        for (int k = 0; k < 3; k++)
            for (int stays = 0; stays < 2; stays++) {
                const bool further = how == FURTHER_ON || how == FURTHER_GROUND;
                begin();
                floor_at(0, at3(0, 0, 0), -5, -5, 10, 10, 2);
                if (how != GROUND_MADE && how != FURTHER_GROUND) floor_at(1, at3(13, 4, 0), -5, -5, 10, 10, 2);
                purr_float3 goal = RIGHT;
                if (further) {
                    // Three links on, over two floors that are further from the goal than where it stands
                    floor_at(2, at3(-13, 0, 0), -5, -5, 10, 10, 2);
                    floor_at(3, at3(-26, 0, 0), -5, -5, 10, 10, 2);
                    link_on(11, at3(-4.5f, 0, 1), at3(-8.5f, 0, 1));
                    link_on(12, at3(-17.5f, 0, 1), at3(-21.5f, 0, 1));
                }
                const purr_float3 from = further ? at3(-26, 0, 2) : FROM;
                if (how == SWITCHED || how == FURTHER_ON) link_on(10, from, INTO)->enabled = false;
                else if (how == OPENED) link_on(10, from, INTO)->closed = true;
                else if (how == MOVED) link_on(10, at3(0, 0, 0), at3(0, 0, 4));
                else if (how != PLACED && how != GIVEN) link_on(10, from, INTO);
                run(1);
                if (how == GROUND_ON) act(Acts_Off, 1);
                if (how == GROUND_COMES) to(Acts_Place, 1, at3(60, 4, 0));
                Act *made = to(KINDS[k], 50, at3(2, 0, -3));
                made->goal = goal;
                made->walks = (Walks){.mask = -1, .speed = 3.5f, .falls = 1, .stays = stays};
                run(100);
                const purr_float3 stood = seen(50)->at;
                bool ok = fabsf(stood.x - 5) < 0.4f && !seen(50)->on;
                switch (how) {
                case SWITCHED: case PLACED: case MOVED: case FURTHER_ON: link_on(10, from, INTO); break;
                case OPENED: act(Acts_Open, 10); break;
                case GIVEN: link_in(act(Acts_Links, 20), from, INTO); break;
                case GROUND_ON: act(Acts_On, 1); break;
                case GROUND_COMES: to(Acts_Place, 1, at3(13, 4, 0)); break;
                default: floor_at(1, at3(13, 4, 0), -5, -5, 10, 10, 2); break;
                }
                run(further ? 1100 : 350);
                ok = ok && (stays ? apart(seen(50)->at, stood) < 0.4f : apart(seen(50)->at, goal) < 0.4f);
                PURR_CHECK(ok);
                if (!ok) {
                    printf("    way %d, one of kind %d%s, which stood at (%.2f %.2f %.2f)\n", how, k, stays ? " that stays" : "", (double)stood.x, (double)stood.y, (double)stood.z);
                    show_unit(50);
                }
                purr_world_free(&w);
            }
}

// One that closes and opens all the time: it's waited for at its beginning, and nobody looks for a way each time
PURR_TEST(link_that_closes_all_the_time)
{
    static const Acts KINDS[] = {Acts_Agent, Acts_Follower, Acts_Strider};
    static const int EACH[] = {1, 2, 3, 7, 20};
    for (int e = 0; e < 5; e++)
        for (int from = 0; from < 2; from++)
            for (int k = 0; k < 3; k++) {
                two_floors();
                link_on(10, FROM, INTO)->single = e == 2;
                unit(KINDS[k], 50, LEFT, RIGHT);
                int on = -1, shut = 0;
                for (int t = 0; t < 700; t++) {
                    const bool closed = (t / EACH[e] + from) % 2;
                    if (t % EACH[e] == 0) act(closed ? Acts_Close : Acts_Open, 10);
                    run(1);
                    if (on < 0 && seen(50)->on) on = t, shut += closed;
                }
                PURR_CHECK(there(50, RIGHT, 0.35f) && on >= 0 && on < 220 && !shut && seen(50)->searched <= 4);
                purr_world_free(&w);
            }
    // Sent elsewhere while it waits, it goes there
    two_floors();
    link_on(10, FROM, INTO);
    unit(Acts_Agent, 50, LEFT, RIGHT);
    for (int t = 0; t < 60; t++) act(t % 2 ? Acts_Close : Acts_Open, 10), run(1);
    send(50, at3(-4, 0, 4));
    for (int t = 0; t < 300; t++) act(t % 2 ? Acts_Close : Acts_Open, 10), run(1);
    PURR_CHECK(there(50, at3(-4, 0, 4), 0.02f) && !seen(50)->any);
    // Closed for good, it's gone from to as near as one can come
    send(50, RIGHT);
    for (int t = 0; t < 60; t++) act(t % 2 ? Acts_Open : Acts_Close, 10), run(1);
    act(Acts_Close, 10);
    run(500);
    PURR_CHECK(there(50, at3(5, 0, -3), 0.02f) && !seen(50)->any);
    act(Acts_Open, 10);
    run(500);
    PURR_CHECK(there(50, RIGHT, 0.02f));
    purr_world_free(&w);
}

// The ground it comes to is cut, or gone, while it's on its way there
PURR_TEST(link_to_ground_that_goes)
{
    midway();
    to(Acts_Place, 30, at3(8.5f, 4, 2));
    run(1);
    to(Acts_Box, 30, at3(3, 2, 3));
    until(50, false, 100);
    PURR_CHECK(there(50, INTO, 0.1f));
    run(300);
    PURR_CHECK(there(50, RIGHT, 0.02f));
    purr_world_free(&w);
    midway();
    floor_at(2, at3(13, 2, 0), -5, -5, 10, 10, 2);
    act(Acts_Destroy, 1);
    run(1);
    PURR_CHECK(seen(50)->on);
    until(50, false, 100);
    run(1);
    PURR_CHECK(there(50, at3(8.5f, 2, 2), 0.1f));
    run(300);
    PURR_CHECK(there(50, at3(17, 2, -3), 0.02f));
    purr_world_free(&w);
}

// Many at once, or one after the other: of those who stand at it, who came first
PURR_TEST(link_a_crowd_goes_over)
{
    for (int single = 0; single < 2; single++) {
        two_floors();
        link_on(10, FROM, INTO)->single = single != 0;
        for (int i = 0; i < 12; i++) unit(Acts_Agent, 50 + i, at3(-4 + (float)(i % 4) * 1.5f, 0, -3 + (float)(i / 4) * 1.5f), at3(11 + (float)(i % 4) * 1.5f, 4, -3 + (float)(i / 4) * 1.5f));
        int most = 0, stood = 0, free = 0, turned = 0, came[12] = {0};
        int bends[12] = {0}, stands[12] = {0}, past_first = 0; // (for how many ticks it stood there)
        int t = 0;
        for (; t < 2400 && w.Log.crossed < 12; t++) {
            run(1);
            int on = 0, waiting = 0;
            for (int i = 0; i < 12; i++) {
                const Seen *s = seen(50 + i);
                on += s->on;
                waiting += s->waits >= 0;
                if (single && s->on && stands[i] > 0)
                    for (int j = 0; j < 12; j++) past_first += j != i && stands[j] > 2 && seen(50 + j)->waits >= 0 && seen(50 + j)->waits < came[i];
                came[i] = s->waits;
                stands[i] = s->waits >= 0 && apart(s->at, FROM) < 2.25f * 0.5f ? stands[i] + 1 : 0;
                // (Once within a tick, at the link's beginning)
                if (s->on && fabsf(size_of(s->velocity) - 3.5f) > 0.002f && bends[i]++) turned++;
            }
            if (on > most) most = on;
            if (single && on > 1) stood++;
            if (single && on == 0 && waiting > 0) free++;
        }
        printf("    12 over %s: at most %d on it, in %d ticks; %d of them with nobody on it and someone waiting\n", single ? "a single one" : "one", most, t, free);
        PURR_CHECK(w.Log.crossed == 12 && turned == 0 && stood == 0 && (single ? most == 1 : most >= 4));
        // (One tick to notice that it's off, and one to get on)
        PURR_CHECK(!single || (free <= 24 && t < 12 * 105 + 300));
        PURR_CHECK(past_first == 0);
        run(400);
        // (Who's there already makes room for who comes)
        for (int i = 0; i < 12; i++) PURR_CHECK(!seen(50 + i)->any && seen(50 + i)->searched == 1 && apart(seen(50 + i)->at, at3(11 + (float)(i % 4) * 1.5f, 4, -3 + (float)(i / 4) * 1.5f)) < 3);
        purr_world_free(&w);
    }
    // Whoever is taken off it leaves it to the next at once, and who has other orders waits no more
    for (int k = 0; k < 4; k++) {
        two_floors();
        link_on(10, FROM, INTO)->single = true;
        for (int i = 0; i < 3; i++) unit(Acts_Agent, 50 + i, at3(3 - (float)i, 0, 2), at3(12, 4, (float)i));
        run(3);
        until(50, true, 100);
        run(40);
        PURR_CHECK(seen(50)->on && !seen(51)->on && seen(51)->waits >= 0);
        if (k == 0) act(Acts_Destroy, 50);
        if (k == 1) act(Acts_Disable, 50);
        if (k == 2) to(Acts_Warp, 50, at3(0, 0, 0));
        if (k == 3) act(Acts_Reset, 50);
        if (k == 1) send(51, at3(-4, 0, 0)), run(1);
        PURR_CHECK(until(k == 1 ? 52 : 51, true, 40) <= 2 + (k == 1) * 30);
        if (k == 1) PURR_CHECK(seen(51)->waits < 0);
        purr_world_free(&w);
    }
}

// One that code takes over stands at the beginning, is nowhere else than its object, and is at the other end once code says so
PURR_TEST(link_a_crossing_of_ones_own)
{
    two_floors();
    link_on(10, FROM, INTO);
    unit(Acts_Agent, 50, at3(2, 0, 2), RIGHT)->own = true;
    run(3);
    until(50, true, 200);
    run(10);
    const Seen *s = seen(50);
    PURR_CHECK(s->on && apart(s->at, FROM) < 1e-5f && size_of(s->velocity) == 0 && apart(s->by.to, INTO) < 0.001f && apart(s->next, INTO) < 0.001f && w.Log.busy == 1);
    // Others get by
    unit(Acts_Agent, 51, at3(0, 0, 2), at3(12, 4, 2));
    run(150);
    PURR_CHECK(seen(51)->at.y > 1 && apart(seen(50)->at, FROM) < 1e-5f);
    to(Acts_Place, 50, at3(6, 5, 3));
    run(1);
    s = seen(50);
    PURR_CHECK(s->on && apart(s->at, at3(6, 5, 3)) == 0 && apart(s->place, s->at) < 1e-5f && size_of(s->velocity) > 100);
    run(20);
    PURR_CHECK(apart(seen(50)->at, at3(6, 5, 3)) == 0 && size_of(seen(50)->velocity) == 0 && fabsf(seen(50)->remaining - apart(at3(6, 5, 3), INTO) - hypotf(8.5f, 5)) < 0.01f);
    // By itself from there, and then not any more
    act(Acts_Auto, 50);
    run(10);
    const float left = seen(50)->remaining;
    PURR_CHECK(fabsf(left + 0.7f - apart(at3(6, 5, 3), INTO) - hypotf(8.5f, 5)) < 0.02f);
    act(Acts_Own, 50);
    run(10);
    PURR_CHECK(seen(50)->on && fabsf(seen(50)->remaining - left) < 0.001f);
    act(Acts_Complete, 50);
    run(1);
    // (...as fast as it came)
    PURR_CHECK(!seen(50)->on && there(50, INTO, 0.1f) && size_of(seen(50)->velocity) > 3);
    run(250);
    PURR_CHECK(there(50, RIGHT, 0.01f));
    // Its code brings it over
    unit(Acts_Agent, 52, at3(2, 0, 2), RIGHT)->own = true;
    run(1);
    purr_world_free(&w);
    two_floors();
    link_on(10, FROM, INTO);
    Walks *u = unit(Acts_Agent, 50, at3(2, 0, 2), RIGHT);
    u->own = u->carried = true;
    run(3);
    until(50, true, 200);
    const int took = until(50, false, 400);
    PURR_CHECK(took > 140 && took < 146);
    run(200);
    PURR_CHECK(there(50, RIGHT, 0.01f));
    purr_world_free(&w);
    // One whose object isn't moved by it: it goes over, and the object stays
    two_floors();
    link_on(10, FROM, INTO);
    unit(Acts_Agent, 50, at3(2, 0, 2), RIGHT)->still = true;
    run(3);
    until(50, true, 200);
    PURR_CHECK(seen(50)->on);
    until(50, false, 200);
    PURR_CHECK(!seen(50)->on && seen(50)->place.y == 4 && apart(seen(50)->at, at3(2, 0, 2)) == 0);
    purr_world_free(&w);
}

// Those whose objects aren't moved by them go over links by themselves all the same, one at a time where it's so, wherever their objects
// are put meanwhile and wherever the other end goes
PURR_TEST(link_an_agent_that_leaves_its_object_alone)
{
    for (int k = 0; k < 4; k++) {
        two_floors();
        link_on(10, FROM, INTO)->single = k & 1;
        for (int i = 0; i < 2; i++) unit(Acts_Agent, 50 + i, at3(2 - 1.5f * (float)i, 0, 2), at3(12, 4, 2 - 3 * (float)i))->still = true;
        run(3);
        until(50, true, 200);
        PURR_CHECK(seen(50)->on);
        if (k & 2) to(Acts_Place, 50, at3(500, 300, -200)), to(Acts_Go, 1, at3(0, 0.2f, 0));
        int both = 0;
        for (int t = 0; t < 600; t++) {
            run(1);
            both += seen(50)->on && seen(51)->on;
            if (k & 2 && t == 49) to(Acts_Go, 1, at3(0, 0, 0));
        }
        PURR_CHECK((both == 0) == (k & 1) && w.Log.crossed == 2);
        // (Who's there already makes room for who comes)
        for (int i = 0; i < 2; i++) {
            const Seen *s = seen(50 + i);
            PURR_CHECK(!s->on && !s->any && hypotf(s->place.x - 12, s->place.z - (2 - 3 * (float)i)) < 0.3f && (k & 2 ? s->place.y > 4.1f && s->place.y < 4.3f : near_to(s->place.y, 4)));
        }
        PURR_CHECK(apart(seen(51)->at, at3(0.5f, 0, 2)) == 0 && apart(seen(50)->at, k & 2 ? at3(500, 300, -200) : at3(2, 0, 2)) == 0);
        purr_world_free(&w);
    }
}

// From a dock that sinks to a ferry that sails and turns
PURR_TEST(link_an_agent_boards_a_ferry)
{
    for (int back = 0; back < 2; back++) {
        begin();
        floor_at(0, at3(0, 0, 0), -5, -5, 10, 10, 2);
        floor_at(1, at3(13, 1, 0), -5, -5, 10, 10, 2);
        to(Acts_Place, 41, at3(0, 0, 0));
        run(1);
        Act *a = act(Acts_Link, 0);
        a->link = info(at3(4.5f, 0, 1), at3(0, 0, 0));
        a->other = 41;
        run(1);
        // The gangway's other end stays with the ferry
        to(Acts_Place, 41, at3(8.5f, 1, 1));
        to(Acts_Go, 0, at3(0, -0.3f, 0));
        to(Acts_Go, 1, at3(1, 0, 0.5f));
        to(Acts_Go, 41, at3(1, 0, 0.5f));
        if (back) unit(Acts_Agent, 50, at3(13, 1, 0), at3(-3, 0, 1));
        else unit(Acts_Agent, 50, at3(0, 0, 0), at3(16, 1, 0));
        run(2);
        until(50, true, 300);
        purr_float3 was = seen(50)->at;
        float most = 0, least = 100;
        int over = 0, bends = 0;
        for (; over < 400 && seen(50)->on; over++) {
            run(1);
            const Seen *s = seen(50);
            bends += s->on && size_of(s->velocity) < 3.49f;
            PURR_CHECK(size_of(s->velocity) < 3.501f || !s->on);
            most = fmaxf(most, apart(s->at, was));
            least = fminf(least, apart(s->at, was));
            was = s->at;
        }
        PURR_CHECK(over > 40 && over < 200 && most < 0.1f && least > 0.04f && bends <= 1);
        const float after = (float)purr_list_count(w.Log.units); // (one)
        PURR_CHECK(after == 1);
        run(300);
        PURR_CHECK(!seen(50)->any && !seen(50)->on);
        purr_world_free(&w);
    }
}

// One that's told the way: at a link's beginning once, with where it goes to, and then on to the other end
PURR_TEST(link_a_follower_leaps)
{
    two_floors();
    link_on(10, at3(4.5f, 0.3f, 2), at3(8.5f, 4.4f, 2));
    unit(Acts_Follower, 50, LEFT, RIGHT);
    run(3);
    const Seen *s = seen(50);
    const int corners = purr_list_count(s->corners);
    PURR_CHECK(s->status == Navigation_PathStatus_Complete && corners >= 4 && s->waits <= 1 && s->met == 0);
    until(50, true, 400);
    s = seen(50);
    run(1); // (Events are heard as the next tick begins)
    s = seen(50);
    PURR_CHECK(s->on && s->met == 1 && s->link.any && apart(s->link.from, FROM) < 0.001f && apart(s->link.to, INTO) < 0.001f);
    PURR_CHECK(apart(s->link.entry, at3(4.5f, 0.3f, 2)) < 0.001f && apart(s->link.exit, at3(8.5f, 4.4f, 2)) < 0.001f && apart(s->next, INTO) < 0.001f && w.Log.busy == 1);
    PURR_CHECK(purr_list_count(s->corners) == corners && s->waits > 0 && s->waits < corners);
    // It's off the line by far less than what has it look again, and is on it until it's there
    to(Acts_Place, 50, at3(6.5f, 5, 2));
    run(3);
    PURR_CHECK(seen(50)->on && seen(50)->changed == 1);
    until(50, false, 200);
    PURR_CHECK(there(50, INTO, 0.4f));
    run(300);
    s = seen(50);
    PURR_CHECK(s->done && apart(s->at, RIGHT) < 0.35f && s->met == 1 && s->changed == 1 && s->passed >= corners - 1);
    // Told where to on the way over it's led on from the other end, and isn't told of the link again
    send(50, LEFT);
    until(50, true, 400);
    run(20);
    send(50, at3(-4, 0, 3));
    run(1);
    run(1);
    PURR_CHECK(seen(50)->on && seen(50)->met == 2 && seen(50)->changed == 3 && apart(seen(50)->next, FROM) < 0.001f);
    run(400);
    PURR_CHECK(there(50, at3(-4, 0, 3), 0.35f) && seen(50)->met == 2);
    // Thrown off it, it looks from where it is
    send(50, RIGHT);
    until(50, true, 400);
    to(Acts_Place, 50, at3(-4, 0, 4));
    run(2);
    PURR_CHECK(!seen(50)->on && seen(50)->changed == 5 && seen(50)->status == Navigation_PathStatus_Complete);
    run(600);
    PURR_CHECK(there(50, RIGHT, 0.35f) && seen(50)->met == 4);
    // The link goes while it's on its way to it
    send(50, LEFT);
    run(60);
    link_on(10, FROM, INTO)->enabled = false;
    run(400);
    PURR_CHECK(near_to(seen(50)->at.y, 4) && seen(50)->met == 4 && !seen(50)->on);
    purr_world_free(&w);
}

// One that a game leads itself: it's told once, and walks, or is launched and comes down there, or elsewhere
PURR_TEST(link_a_walker_is_launched)
{
    for (int k = 0; k < 3; k++) {
        two_floors();
        floor_at(2, at3(6.5f, -3, 0), -1.5f, -5, 3, 10, 1); // a pit between them...
        link_on(10, FROM, INTO);
        link_on(11, at3(6.5f, -3, -4), at3(4.5f, 0, -4))->bothWays = false; // ...with a ladder out of it
        Walks *u = unit(Acts_Strider, 50, LEFT, RIGHT);
        u->leaps = k > 0;
        u->falls = k == 2 ? 0.4f : 1;
        run(3);
        PURR_CHECK(seen(50)->status == Navigation_PathStatus_Complete && purr_list_count(seen(50)->corners) == 4);
        until(50, true, 400);
        const Seen *s = seen(50);
        PURR_CHECK(s->met == 1 && apart(s->link.to, INTO) < 0.001f && apart(s->next, INTO) < 0.001f);
        if (k < 2) {
            const int over = until(50, false, 200);
            PURR_CHECK(over > 20 && over < 120 && fabsf(seen(50)->at.y - 4) < 1);
            run(300);
            PURR_CHECK(seen(50)->met == 1);
        } else {
            until(50, false, 400);
            PURR_CHECK(near_to(seen(50)->at.y, -3) && seen(50)->status == Navigation_PathStatus_Complete && near_to(seen(50)->after.from.y, -3));
            // It's lucky the next time
            for (int t = 0; t < 1500 && seen(50)->met < 3; t++) run(1);
            PURR_CHECK(seen(50)->met == 3);
        }
        if (k < 2) PURR_CHECK(there(50, RIGHT, 0.35f));
        purr_world_free(&w);
    }
}

// A view sees what's left of a way as the match has it, though the grounds it goes over have spaces far from each other: also of
// one who comes down on other ground than the link's
PURR_TEST(link_seen_by_views)
{
    static const Acts KINDS[] = {Acts_Agent, Acts_Follower, Acts_Strider, Acts_Strider};
    static purr_world before;
    static purr_local local;
    static purr_views views;
    for (int k = 0; k < 4; k++) {
        begin();
        floor_at(0, at3(0, 0, 0), -5, -5, 10, 10, 2);
        floor_at(1, at3(38, 4, 0), -30, -5, 10, 10, 2);
        floor_at(2, at3(-40, -3, 0), 45, -5, 3, 10, 1);
        link_on(10, FROM, INTO);
        link_on(11, at3(6.5f, -3, -4), at3(4.5f, 0, -4))->bothWays = false;
        Walks *u = unit(KINDS[k], 50, LEFT, RIGHT);
        u->leaps = k > 1;
        u->falls = k == 3 ? 0.4f : 1;
        run(3);
        purr_local_init(&local);
        memset(&views, 0, sizeof views);
        float worst = 0, beside = 0;
        int on = 0;
        for (int t = 0; t < 400; t++) {
            purr_world_copy(&before, &w);
            run(1);
            purr_frame(&w, &before, 0.5f, NULL, NULL, 1.0f, &local, &views);
            const Seen *s = seen(50);
            on += s->on;
            if (!s->any) continue;
            worst = fmaxf(worst, fabsf(local.Watched.remaining - s->remaining));
            beside = fmaxf(beside, apart(local.Watched.next, s->next));
        }
        printf("    what a view has of %s is at most %.2f m off, and where it goes next %.2f m\n", k == 0 ? "an agent" : k == 1 ? "a follower" : k == 2 ? "a walker" : "one who fell", (double)worst, (double)beside);
        PURR_CHECK(on > 5 && worst < 0.3f && beside < 0.3f);
        purr_local_free(&local);
        purr_world_free(&before);
        purr_world_free(&w);
    }
}

// Who goes after someone on other ground searches now and again, and not every tick
PURR_TEST(link_a_chase)
{
    static const Acts KINDS[] = {Acts_Agent, Acts_Follower, Acts_Strider};
    for (int k = 0; k < 3; k++) {
        two_floors();
        link_on(10, FROM, INTO);
        unit(Acts_Agent, 50, at3(17, 4, -3), at3(17, 4, 4))->speed = 1.5f;
        unit(KINDS[k], 51, at3(-4, 0, -4), at3(0, 0, 0))->chases = true;
        run(5);
        const int from = seen(51)->searched;
        run(100);
        const int first = seen(51)->searched - from;
        PURR_CHECK(first < 12 && seen(51)->status == Navigation_PathStatus_Complete);
        send(50, at3(9, 4, -4));
        int over = 0;
        for (int t = 0; t < 200; t++) {
            run(1);
            const Seen *s = seen(51);
            over += s->on;
            // Wherever its goal goes meanwhile, it comes off a link where that lands
            PURR_CHECK(!s->on || k != 1 || near_to(s->next.x, 8.5f));
        }
        PURR_CHECK(over > 40 && over < 130);
        const int all = seen(51)->searched;
        send(50, at3(-4, 0, 4));
        run(1100);
        printf("    a chase over it: %d searches in 105 ticks, %d in 305, %d in 1405\n", first, all, seen(51)->searched);
        PURR_CHECK(all < 60 && there(51, at3(-4, 0, 4), 1.2f));
        purr_world_free(&w);
    }
}

// Two floors that were baked in one, with a drop between them and a ladder, and what a metre costs from 0.5 on
static void ledges(void)
{
    begin();
    name((purr_text *)purr_list_add(&w.Setup.bakes, sizeof(purr_text), PURR_WHERE_Setup), "Ledge");
    run(2);
}

// Those a bake made: they're no entities, and are closed and opened by who's told of them
PURR_TEST(link_that_was_baked)
{
    ledges();
    PURR_CHECK(ways() == 3);
    for (int i = 0; i < ways(); i++) {
        const Way *way = (const Way *)purr_list_at(w.Navigation_LinkWays.all, i, sizeof(Way));
        // (A metre of its area costs 2 to the 0.5 of another, and one of the ladder 0.5 to that)
        PURR_CHECK(way->surface == 0 && near_to(way->cost, sqrtf(18) * (way->index == 0 ? 4 : 1)) && (way->index == 1 || !way->back));
    }
    PURR_CHECK(past(asks(at3(5, 3, -11), at3(5, 0, 9)), at3(8, 3, -2.5f)) && past(asks(at3(2, 0, 9), at3(2, 3, -11)), at3(8, 0, 0.5f)));
    unit(Acts_Agent, 50, at3(8, 3, -8), at3(8, 0, 9));
    unit(Acts_Agent, 51, at3(5, 0, 5), at3(5, 3, -11));
    run(3);
    PURR_CHECK(seen(50)->after.kind == 2 && seen(50)->after.single && seen(50)->open && seen(50)->after.surface == 0 && apart(seen(50)->after.entry, at3(8, 3, -2.5f)) < 0.001f);
    // (What the bake says of it is kept with the way, for those who don't have the bake)
    const Navigation_LinkCrossing *kept = &seen(50)->kept;
    PURR_CHECK(kept->kind == 2 && apart(kept->entry, seen(50)->after.entry) < 0.001f && apart(kept->exit, seen(50)->after.exit) < 0.001f && apart(kept->exit, at3(8, 0, 0.5f)) < 0.001f);
    kept = &seen(51)->kept;
    PURR_CHECK(kept->kind == 2 && kept->back && kept->entry.y == 0 && kept->exit.y == 3 && apart(kept->exit, seen(51)->after.exit) < 0.001f);
    // Closed: one goes by the other, and one has no way but as near as it gets, until it's open again
    act(Acts_Close, 50);
    run(3);
    PURR_CHECK(ways() == 1 && seen(50)->after.kind == 1 && !seen(50)->after.single && seen(50)->status == Navigation_PathStatus_Complete && seen(51)->status == Navigation_PathStatus_Partial);
    run(200);
    PURR_CHECK(seen(51)->at.y == 0);
    act(Acts_Open, 50);
    run(3);
    PURR_CHECK(ways() == 3 && seen(51)->status == Navigation_PathStatus_Complete);
    // Closed with someone on it, who goes on
    until(51, true, 400);
    PURR_CHECK(seen(51)->on && seen(51)->open && seen(51)->by.back);
    act(Acts_Close, 51);
    run(2);
    PURR_CHECK(seen(51)->on && !seen(51)->open && ways() == 1);
    run(400);
    PURR_CHECK(there(51, at3(5, 3, -11), 0.02f) && there(50, at3(8, 0, 9), 0.02f) && seen(51)->searched <= 3);
    act(Acts_Open, 51);
    // Something's on its end, and gone again
    to(Acts_Place, 30, at3(8, 0, 0.5f));
    run(1);
    to(Acts_Box, 30, at3(3, 2, 3));
    run(2);
    PURR_CHECK(ways() == 1);
    act(Acts_Unbox, 30);
    run(2);
    PURR_CHECK(ways() == 3);
    // It all sails and turns
    to(Acts_Go, 100, at3(1, 0.2f, 0));
    to(Acts_Turn, 100, at3(0, 0.1f, 0));
    send(50, at3(20, 3, -5));
    PURR_CHECK(until(50, true, 400) < 400);
    act(Acts_Close, 50);
    until(50, false, 200);
    run(1);
    PURR_CHECK(!seen(50)->on && seen(50)->at.y > 2.9f && seen(50)->status != Navigation_PathStatus_Invalid);
    // That it's closed is forgotten with its ground
    PURR_CHECK(ways() == 1 && purr_list_count(w.Navigation_LinkNews.shut) == 1);
    act(Acts_Destroy, 100);
    run(2);
    PURR_CHECK(ways() == 0 && purr_list_count(w.Navigation_LinkNews.shut) == 0);
    purr_world_free(&w);
}

// A baked link that one goes over at a time, from both its sides, and past one who's stopped in front of it. The same bake on other ground
// has its own
PURR_TEST(link_baked_for_one_at_a_time)
{
    begin();
    for (int k = 0; k < 2; k++) name((purr_text *)purr_list_add(&w.Setup.bakes, sizeof(purr_text), PURR_WHERE_Setup), "Ledge");
    run(1);
    to(Acts_Place, 101, at3(50, 0, 0));
    run(2);
    PURR_CHECK(ways() == 6);
    for (int i = 0; i < 12; i++) {
        const float x = (float)(i / 6) * 50 + 7 + (float)(i % 3);
        const purr_float3 above = at3(x, 3, -8), beneath = at3(x, 0, 6);
        if (i % 6 < 3) unit(Acts_Agent, 50 + i, above, beneath);
        else unit(Acts_Agent, 50 + i, beneath, above);
    }
    int most[2] = {0}, together = 0, stopped = -1, past_it = 0;
    for (int t = 0; t < 1500; t++) {
        run(1);
        int on[2] = {0};
        for (int i = 0; i < 12; i++) {
            const Seen *s = seen(50 + i);
            on[i / 6] += s->on;
            if (stopped < 0 && s->waits >= 0) act(Acts_Stop, 50 + i), stopped = i;
        }
        for (int k = 0; k < 2; k++) most[k] = on[k] > most[k] ? on[k] : most[k];
        together += on[0] && on[1];
        if (t == 899) past_it = w.Log.crossed, act(Acts_Resume, 50 + stopped);
    }
    printf("    12 over two baked ones: at most %d and %d on them, on both for %d ticks; %d went past the one that was stopped\n", most[0], most[1], together, past_it);
    PURR_CHECK(most[0] == 1 && most[1] == 1 && together > 100 && stopped >= 0 && past_it == 11 && w.Log.crossed == 12);
    purr_world_free(&w);
}

// ---------------------------------------------------------------- against the exact answer

#define SIDE 9
typedef struct { bool open[SIDE][SIDE]; purr_float3 at; float turn; } Level;
typedef struct { int floor; float x, z; } Spot;
typedef struct { Spot a, b; float cost, entering; bool both; } Jump;

static uint32_t dice_state;
static float dice(float from, float below)
{
    dice_state = dice_state * 1664525u + 1013904223u;
    return from + (below - from) * (float)(dice_state >> 8) / 16777216.0f;
}

static purr_float3 out_of(const Level *l, Spot s)
{
    const float c = cosf(l->turn), n = sinf(l->turn);
    return at3(l->at.x + s.x * c + s.z * n, l->at.y, l->at.z - s.x * n + s.z * c);
}

static bool open_at(const Level *l, float x, float z)
{
    const int i = (int)floorf(x), j = (int)floorf(z);
    return i >= 0 && j >= 0 && i < SIDE && j < SIDE && l->open[j][i];
}

// Whether one sees another over a level's ground: no closed square is in between, nor a corner that two of them share
static bool sees(const Level *l, double x, double z, double x2, double z2)
{
    for (int j = 0; j < SIDE; j++)
        for (int i = 0; i < SIDE; i++) {
            if (l->open[j][i]) continue;
            double from = 0, till = 1;
            const double lo[2] = {i + 1e-5, j + 1e-5}, hi[2] = {i + 1 - 1e-5, j + 1 - 1e-5}, p[2] = {x, z}, d[2] = {x2 - x, z2 - z};
            for (int k = 0; k < 2; k++) {
                if (fabs(d[k]) < 1e-12) {
                    if (p[k] <= lo[k] || p[k] >= hi[k]) from = 2;
                    continue;
                }
                double a = (lo[k] - p[k]) / d[k], b = (hi[k] - p[k]) / d[k];
                if (a > b) { const double t = a; a = b; b = t; }
                if (a > from) from = a;
                if (b < till) till = b;
            }
            if (from < till) return false;
        }
    // (Nor along the line between two of them)
    for (int k = 0; k < SIDE; k++) {
        const double mid = k + 0.5;
        if (x == x2 && x == floor(x) && mid > fmin(z, z2) && mid < fmax(z, z2) && !l->open[k][(int)x] && !l->open[k][(int)x - 1]) return false;
        if (z == z2 && z == floor(z) && mid > fmin(x, x2) && mid < fmax(x, x2) && !l->open[(int)z][k] && !l->open[(int)z - 1][k]) return false;
    }
    return true;
}

// The least it costs from one place to another, over a graph of all corners that see each other. Below 0: there's no way
static double exact(const Level *levels, int count, const Jump *jumps, int jump_count, Spot from, Spot where)
{
    static Spot nodes[1024];
    static double cost[1024];
    static bool done[1024];
    int n = 0;
    nodes[n++] = from;
    nodes[n++] = where;
    for (int k = 0; k < jump_count; k++) {
        nodes[n++] = jumps[k].a;
        nodes[n++] = jumps[k].b;
    }
    for (int f = 0; f < count; f++)
        for (int j = 1; j < SIDE; j++)
            for (int i = 1; i < SIDE; i++) {
                const int closed = !levels[f].open[j][i] + !levels[f].open[j - 1][i] + !levels[f].open[j][i - 1] + !levels[f].open[j - 1][i - 1];
                if (closed == 1) nodes[n++] = (Spot){f, (float)i, (float)j};
            }
    for (int i = 0; i < n; i++) {
        cost[i] = i == 0 ? 0 : 1e30;
        done[i] = false;
    }
    while (true) {
        int at = -1;
        for (int i = 0; i < n; i++)
            if (!done[i] && cost[i] < 1e29 && (at < 0 || cost[i] < cost[at])) at = i;
        if (at < 0) return -1;
        if (at == 1) return cost[1];
        done[at] = true;
        for (int i = 0; i < n; i++) {
            if (done[i] || nodes[i].floor != nodes[at].floor) continue;
            const double far = hypot(nodes[i].x - nodes[at].x, nodes[i].z - nodes[at].z);
            if (cost[at] + far < cost[i] && sees(&levels[nodes[at].floor], nodes[at].x, nodes[at].z, nodes[i].x, nodes[i].z)) cost[i] = cost[at] + far;
        }
        if (at < 2 || at >= 2 + jump_count * 2) continue;
        const Jump *jump = &jumps[(at - 2) / 2];
        const int other = at ^ 1;
        if ((at & 1) && !jump->both) continue;
        const double over = (double)apart(out_of(&levels[jump->a.floor], jump->a), out_of(&levels[jump->b.floor], jump->b)) * jump->cost + jump->entering;
        if (cost[at] + over < cost[other]) cost[other] = cost[at] + over;
    }
}

// How far a place is from the nearest ground that's come to
static float nearest(const Level *levels, int count, const Jump *jumps, int jump_count, Spot from, purr_float3 goal)
{
    static bool got[4][SIDE][SIDE];
    memset(got, 0, sizeof got);
    got[from.floor][(int)from.z][(int)from.x] = true;
    for (bool more = true; more;) {
        more = false;
        for (int f = 0; f < count; f++)
            for (int j = 0; j < SIDE; j++)
                for (int i = 0; i < SIDE; i++) {
                    if (got[f][j][i] || !levels[f].open[j][i]) continue;
                    if (!((i > 0 && got[f][j][i - 1]) || (j > 0 && got[f][j - 1][i]) || (i + 1 < SIDE && got[f][j][i + 1]) || (j + 1 < SIDE && got[f][j + 1][i]))) continue;
                    got[f][j][i] = more = true;
                }
        for (int k = 0; k < jump_count; k++) {
            bool *a = &got[jumps[k].a.floor][(int)jumps[k].a.z][(int)jumps[k].a.x], *b = &got[jumps[k].b.floor][(int)jumps[k].b.z][(int)jumps[k].b.x];
            if (*a && !*b) *b = more = true;
            if (*b && !*a && jumps[k].both) *a = more = true;
        }
    }
    float best = INFINITY;
    for (int f = 0; f < count; f++) {
        const float c = cosf(levels[f].turn), n = sinf(levels[f].turn), x = goal.x - levels[f].at.x, z = goal.z - levels[f].at.z;
        const float px = x * c - z * n, pz = x * n + z * c;
        for (int j = 0; j < SIDE; j++)
            for (int i = 0; i < SIDE; i++)
                if (got[f][j][i]) best = fminf(best, sqrtf(powf(px - fminf(fmaxf(px, (float)i), (float)i + 1), 2) + powf(goal.y - levels[f].at.y, 2) + powf(pz - fminf(fmaxf(pz, (float)j), (float)j + 1), 2)));
    }
    return best;
}

static Spot somewhere(const Level *levels, int floor)
{
    while (true) {
        const Spot s = {floor, dice(0.1f, SIDE - 0.1f), dice(0.1f, SIDE - 0.1f)};
        if (open_at(&levels[floor], s.x, s.z)) return s;
    }
}

static void level(Level *l, int f, float full)
{
    l->at = at3((float)f * 14, dice(-2, 2), dice(-3, 3));
    l->turn = dice(-3, 3);
    for (int j = 0; j < SIDE; j++)
        for (int i = 0; i < SIDE; i++) l->open[j][i] = dice(0, 1) > full;
    // (None that meet at a corner alone: a line through that is over no ground)
    for (int again = 0; again < SIDE; again++)
        for (int j = 1; j < SIDE; j++)
            for (int i = 1; i < SIDE; i++)
                if (l->open[j][i] == l->open[j - 1][i - 1] && l->open[j - 1][i] == l->open[j][i - 1] && l->open[j][i] != l->open[j - 1][i]) l->open[j][i] = l->open[j - 1][i] = l->open[j][i - 1] = l->open[j - 1][i - 1] = true;
}

// Random floors with holes and links between them, some of which cost next to nothing, against a search that looks at everything
PURR_TEST(link_ways_against_the_exact_ones)
{
    static Level levels[4];
    static Jump jumps[24];
    double worst[2] = {1, 1}, sum[2] = {0, 0};
    int many[2] = {0, 0}, none = 0, over = 0;
    for (int map = 0; map < 60; map++) {
        dice_state = 7919u * (uint32_t)(map + 1);
        const bool plain = map % 4 == 3; // one floor with no links: today's search
        const int floors = plain ? 1 : 1 + map % 4, count = plain ? 0 : 1 + (int)dice(0, 24);
        begin();
        for (int f = 0; f < floors; f++) {
            level(&levels[f], f, dice(0, 0.45f));
            Plan *plan = floor_at(f, levels[f].at, 0, 0, SIDE, SIDE, 1);
            plan->turned = levels[f].turn;
            for (int j = 0; j < SIDE; j++)
                for (int i = 0; i < SIDE; i++)
                    if (!levels[f].open[j][i]) hole(plan, (float)i, (float)j, 1, 1);
        }
        for (int k = 0; k < count; k++) {
            jumps[k] = (Jump){.a = somewhere(levels, (int)dice(0, (float)floors)), .b = somewhere(levels, (int)dice(0, (float)floors)), .both = dice(0, 1) < 0.6f};
            const float kind = dice(0, 1);
            jumps[k].cost = kind < 0.2f ? 0 : kind < 0.4f ? dice(0, 1) : kind < 0.7f ? 1 : dice(1, 4);
            jumps[k].entering = kind < 0.3f ? dice(0, 3) : 0;
            Info *i = link_on(100 + k, out_of(&levels[jumps[k].a.floor], jumps[k].a), out_of(&levels[jumps[k].b.floor], jumps[k].b));
            i->bothWays = jumps[k].both;
            i->cost = jumps[k].cost;
            i->entering = jumps[k].entering;
        }
        run(2);
        PURR_CHECK(ways() >= count);
        static Spot from[20], where[20];
        for (int q = 0; q < 20; q++) {
            from[q] = somewhere(levels, (int)dice(0, (float)floors));
            where[q] = somewhere(levels, (int)dice(0, (float)floors));
            ask(out_of(&levels[from[q].floor], from[q]), out_of(&levels[where[q].floor], where[q]));
        }
        run(1);
        for (int q = 0; q < 20; q++) {
            const Answer *a = answer(q);
            const double best = exact(levels, floors, jumps, count, from[q], where[q]);
            if (best < 0) {
                // ...and it ends as near there as any ground that's come to is
                none++;
                PURR_CHECK(a->status == Navigation_PathStatus_Partial);
                const purr_float3 goal = out_of(&levels[where[q].floor], where[q]);
                PURR_CHECK(apart(corner(a, -1), goal) < nearest(levels, floors, jumps, count, from[q], goal) + 0.002f);
                continue;
            }
            PURR_CHECK(a->status == Navigation_PathStatus_Complete);
            if (a->status != Navigation_PathStatus_Complete) printf("    map %d %d: none of %.3f, floors %d links %d\n", map, q, best, floors, count), show(a);
            // What it costs is worked out from its corners: those of a link come one after the other
            double cost = 0;
            for (int i = 1; i < purr_list_count(a->corners); i++) {
                const purr_float3 p = corner(a, i - 1), n = corner(a, i);
                double step = apart(p, n);
                for (int k = 0; k < count; k++) {
                    const purr_float3 s = out_of(&levels[jumps[k].a.floor], jumps[k].a), e = out_of(&levels[jumps[k].b.floor], jumps[k].b);
                    const bool there = apart(p, s) < 0.003f && apart(n, e) < 0.003f, back = jumps[k].both && apart(p, e) < 0.003f && apart(n, s) < 0.003f;
                    if (!there && !back) continue;
                    over++;
                    step = apart(s, e) * jumps[k].cost + jumps[k].entering;
                }
                cost += step;
            }
            const double ratio = best > 0.01 ? cost / best : 1;
            PURR_CHECK(ratio > 0.998);
            if (ratio > 1.5 || ratio < 0.998) printf("    map %d %d: %.3f of %.3f\n", map, q, cost, best), show(a);
            if (ratio > worst[plain]) worst[plain] = ratio;
            sum[plain] += ratio;
            many[plain]++;
        }
        purr_world_free(&w);
    }
    printf("    %d ways over links, %.4f of the exact ones on the whole and %.3f at worst (with none: %d, %.4f and %.3f); %d links gone over, %d with no way\n", many[0], sum[0] / many[0], worst[0], many[1], sum[1] / many[1], worst[1], over, none);
}

// ---------------------------------------------------------------- the same on every machine

// (What's [Native] is in the hash of one who has all of it, and isn't of one who lost it)
static uint64_t hash_without_native(const purr_world *from)
{
    static purr_world copy;
    purr_world_copy(&copy, from);
    copy.Setup.loses = true;
    purr_world_tick(&copy);
    return purr_world_hash(&copy);
}

// (A match's lists are only its own while it's the one that's used)
static uint32_t hash_of_answers(purr_world *of)
{
    purr_text_use(&of->heap, NULL);
    uint32_t hash = 2166136261u;
    const int count = purr_list_count(of->Log.answers);
    for (int i = 0; i < count; i++) {
        const Answer *a = (const Answer *)purr_list_at(of->Log.answers, i, sizeof(Answer));
        const int corners = purr_list_count(a->corners);
        const uint8_t *bytes[] = {(const uint8_t *)&a->status, (const uint8_t *)&a->length, corners > 0 ? (const uint8_t *)purr_list_at(a->corners, 0, sizeof(purr_float3)) : NULL};
        const size_t sizes[] = {sizeof a->status, sizeof a->length, (size_t)corners * sizeof(purr_float3)};
        for (int part = 0; part < 3; part++)
            for (size_t k = 0; k < sizes[part]; k++) hash = (hash ^ bytes[part][k]) * 16777619u;
    }
    return hash;
}

static bool same_answers(purr_world *a, purr_world *b) { return hash_of_answers(a) == hash_of_answers(b); }

// Eight ticks from `w` on, twice, are the same; and one who joins by all of the match, and one who lacks what's [Native], go on as it does
static void rolls_back_and_joins(void (*meanwhile)(int tick), int then)
{
    static purr_world before, joined, bare;
    static uint64_t went[8];
    purr_world_copy(&before, &w);
    for (int again = 0; again < 2; again++) {
        for (int t = 0; t < 8; t++) {
            meanwhile(t);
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
    const bool unpacked = purr_world_unpack(&joined, bytes, packed);
    free(bytes);
    if (!unpacked) printf("    %u of %u\n", packed, size);
    PURR_REQUIRE(unpacked);
    purr_world_copy(&bare, &w);
    bare.Setup.loses = true; // (as the tick ends)
    purr_world_tick(&bare);
    purr_world_tick(&w);
    purr_world_tick(&joined);
    PURR_CHECK(purr_world_hash(&bare) != purr_world_hash(&w));
    int apart_at = -1;
    for (int t = 0; t < then && apart_at < 0; t++) {
        purr_world_tick(&w);
        purr_world_tick(&joined);
        purr_world_tick(&bare);
        if (!same_answers(&w, &bare) || purr_world_hash(&w) != purr_world_hash(&joined) || hash_without_native(&w) != hash_without_native(&bare)) apart_at = t;
    }
    if (apart_at >= 0) printf("    not the same in tick %d after that\n", apart_at);
    PURR_CHECK(apart_at < 0);
    purr_world_free(&joined);
    purr_world_free(&bare);
    purr_world_free(&before);
    run(1); // (what's read from here is the last world's that ran)
}

static void changes(int tick)
{
    if (tick == 1) link_on(10, at3(4.5f, 0, 2), at3(8.5f, 4, 1))->width = 2;
    if (tick == 2) act(Acts_Destroy, 11);
    if (tick == 3) to(Acts_Box, 30, at3(3, 2, 1));
    if (tick == 4) link_in(act(Acts_Links, 12), at3(4.5f, 0, -2), at3(8.5f, 4, -1));
    if (tick == 5) to(Acts_Go, 1, at3(0.2f, 0, 0.3f));
    if (tick == 6) to(Acts_Turn, 1, at3(0, 0.1f, 0));
}

PURR_TEST(link_ways_rolled_back_and_joined)
{
    two_floors();
    link_on(10, at3(4.5f, 0, 0), at3(8.5f, 4, 0));
    link_on(11, at3(4.5f, 0, 1), at3(8.5f, 4, 1));
    link_on(12, at3(-4.5f, 0, 1), at3(2, 0, 1))->cost = 0;
    to(Acts_Place, 30, at3(4.5f, 0, 2));
    run(3);
    ask(at3(-4, 0, 0), at3(17, 4, 0));
    ask(at3(17, 4, 3), at3(-4, 0, -3));
    ask(at3(-3, 0, 3), at3(4, 0, -3));
    w.Setup.keeps = true;
    run(1);
    rolls_back_and_joins(changes, 40);
    PURR_CHECK(ways() > 0 && answer(0)->status == Navigation_PathStatus_Complete);
    purr_world_free(&w);
}

// Both ends of everyone's way are the same on every machine, whatever happens on it
static void moves(int tick)
{
    if (tick == 0) link_on(10, FROM, INTO)->enabled = false;
    if (tick == 1) send(50, at3(12, 4, 3));
    if (tick == 2) to(Acts_Box, 30, at3(3, 2, 1));
    if (tick == 3) link_on(10, FROM, at3(8.5f, 4, 3))->single = true;
    if (tick == 4) to(Acts_Go, 1, at3(0.2f, 0, 0.3f));
    if (tick == 4) act(Acts_Close, 52);
    if (tick == 5) act(Acts_Destroy, 11);
    if (tick == 6) act(Acts_Complete, 51);
    if (tick == 6) act(Acts_Open, 52);
    if (tick == 7) to(Acts_Warp, 53, at3(12, 4, 0));
}

PURR_TEST(link_crossings_rolled_back_and_joined)
{
    for (int after = 0; after < 5; after++) {
        two_floors();
        link_on(10, FROM, INTO);
        link_on(11, at3(4.5f, 0, -1), at3(8.5f, 4, -1))->single = true;
        link_on(12, at3(4.5f, 0, -3), at3(8.5f, 4, -3))->width = 2;
        to(Acts_Place, 30, at3(9, 4, 2));
        unit(Acts_Agent, 50, at3(3, 0, 2), RIGHT);
        unit(Acts_Agent, 51, at3(3, 0, 1), RIGHT)->own = true;
        unit(Acts_Agent, 52, at3(2, 0, -1), RIGHT);
        unit(Acts_Agent, 53, at3(3, 0, -1), RIGHT);
        unit(Acts_Agent, 54, at3(1, 0, -1), RIGHT);
        unit(Acts_Follower, 55, at3(3, 0, -3), RIGHT);
        unit(Acts_Strider, 56, at3(3, 0, -4), RIGHT)->leaps = true;
        unit(Acts_Agent, 57, at3(3, 0, 4), at3(0, 0, 0));
        unit(Acts_Agent, 58, at3(0, 0, 4), at3(0, 0, 0))->chases = true;
        run(20 + after * 18);
        rolls_back_and_joins(moves, 100);
        PURR_CHECK(w.Log.crossed > 0);
        purr_world_free(&w);
    }
}

// ---------------------------------------------------------------- how long it takes

// ...and over those that were baked, closed and opened again while one's on its way
static void bake_moves(int tick)
{
    if (tick == 1) act(Acts_Close, 50);
    if (tick == 3) to(Acts_Box, 30, at3(1, 2, 1));
    if (tick == 4) act(Acts_Open, 50);
    if (tick == 5) to(Acts_Go, 100, at3(0.5f, 0, 0.3f));
    if (tick == 6) act(Acts_Unbox, 30);
}

PURR_TEST(link_that_was_baked_rolled_back_and_joined)
{
    for (int after = 0; after < 3; after++) {
        ledges();
        to(Acts_Place, 30, at3(2, 0, 0.5f));
        unit(Acts_Agent, 50, at3(8, 3, -5), at3(8, 0, 9));
        unit(Acts_Agent, 51, at3(8, 0, 3), at3(5, 3, -11));
        unit(Acts_Agent, 52, at3(2, 3, -5), at3(2, 0, 9));
        unit(Acts_Follower, 53, at3(6, 3, -4), at3(8, 0, 9));
        run(20 + after * 25);
        rolls_back_and_joins(bake_moves, 100);
        PURR_CHECK(w.Log.crossed > 0);
        purr_world_free(&w);
    }
}

static double ms_since(uint64_t from) { return (double)(purr_time_now_ns() - from) / 1e6; }
static int by_time(const void *a, const void *b) { return *(const double *)a < *(const double *)b ? -1 : *(const double *)a > *(const double *)b; }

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

// 40 paths a tick over 18,000 triangles, with links that few of them are shorter by, and with ones that all of them need
PURR_TEST(link_paths_over_a_big_floor)
{
    static const int MANY[] = {0, 10, 100, 1000};
    for (int needed = 0; needed < 2; needed++) {
        printf("    %s:", needed ? "needed by all" : "of little use");
        for (int k = needed; k < 4; k++) {
            begin();
            Plan *plan = floor_at(0, at3(0, 0, 0), 0, 0, 100, 100, 1);
            for (int i = 0; i < 10; i++)
                for (int j = 0; j < 10; j++) hole(plan, (float)i * 10 + 3, (float)j * 10 + 3, 3, 3);
            if (needed) hole(plan, 50, 0, 1, 100);
            dice_state = 5;
            for (int i = 0; i < MANY[k]; i++) {
                float x = dice(1, 98), z = dice(1, 98);
                if (needed) x = 49.5f;
                Info *link = link_on(100 + i, at3(x, 0, z), at3(needed ? 51.5f : x + 1, 0, z));
                link->cost = needed ? 1 : 1.5f;
            }
            run(2);
            for (int i = 0; i < 40; i++) ask(at3(dice(1, 48), 0, dice(1, 99)), at3(dice(52, 99), 0, dice(1, 99)));
            w.Setup.keeps = true;
            run(1);
            const double took = ticks(7);
            int whole = 0;
            float length = 0;
            for (int i = 0; i < 40; i++) {
                whole += answer(i)->status == Navigation_PathStatus_Complete;
                length += answer(i)->length;
            }
            printf(" %d links %.0f us a path (%d ways, %.0f m)%s", MANY[k], took * 1000 / 40, ways(), (double)length / 40, k < 3 ? "," : "\n");
            PURR_CHECK(whole == 40);
            purr_world_free(&w);
        }
    }
}

PURR_TEST(link_at_rest)
{
    begin();
    floor_at(0, at3(0, 0, 0), 0, 0, 100, 100, 2);
    run(5);
    const double none = ticks(50);
    dice_state = 5;
    for (int i = 0; i < 1000; i++) link_on(100 + i, at3(dice(1, 99), 0, dice(1, 99)), at3(dice(1, 99), 0, dice(1, 99)));
    const uint64_t from = purr_time_now_ns();
    run(2);
    const double first = ms_since(from);
    PURR_CHECK(ways() == 2000);
    printf("    1,000 links at rest %.3f ms a tick, and %.3f with none (%.2f to join them all)\n", ticks(50), none, first);
    purr_world_free(&w);
}

// Many agents on two floors, each on its way over to a place on the other one and back: over 40 links, over ones that one goes over at a
// time, or with no links, where they walk as far on their own floor
static void crowd(int count, int links, bool single)
{
    begin();
    floor_at(0, at3(0, 0, 0), 0, 0, 100, 48, 2);
    floor_at(1, at3(0, 3, 0), 0, 52, 100, 48, 2);
    for (int i = 0; i < links; i++) link_on(2000 + i, at3((float)i * 2.4f + 2, 0, 47.5f), at3((float)i * 2.4f + 2, 3, 52.5f))->single = single;
    dice_state = 7;
    for (int i = 0; i < count; i++) {
        const bool up = i % 2 != 0;
        const float x = dice(1, 99), z = dice(1, 47), x2 = dice(1, 99), z2 = dice(1, 47);
        unit(Acts_Agent, 3000 + i, at3(x, up ? 3 : 0, up ? z + 52 : z), links ? at3(x2, up ? 0 : 3, up ? z2 : z2 + 52) : at3(x2, up ? 3 : 0, up ? z2 + 52 : z2));
    }
    run(2);
}

PURR_TEST(link_a_thousand_agents)
{
    static const char *const SAID[] = {"with no links", "over 40", "over 40 that one crosses at a time"};
    printf("    1,000 agents a tick:");
    for (int k = 0; k < 3; k++) {
        crowd(1000, k ? 40 : 0, k == 2);
        run(100);
        const double took = ticks(30);
        int on = 0;
        for (int i = 0; i < 1000; i++) on += seen(3000 + i)->on;
        printf("%s %s %.3f ms (%d on one, %d went over)", k ? "," : "", SAID[k], took, on, w.Log.crossed);
        PURR_CHECK(k == 0 || on > 10);
        purr_world_free(&w);
    }
    printf("\n");
}

#ifdef NAVIGATION_TEST_JOBS
// The computer's threads, and which of them ran something
static const purr_jobs *pool;
static uint8_t worked[256];
typedef struct { void (*work)(void *context, uint32_t thread); void *context; } Round;
static void in_round(void *context, uint32_t thread)
{
    const Round *round = context;
    if (thread < 256) worked[thread] = 1;
    round->work(round->context, thread);
}
static void run_round(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    Round round = {work, context};
    pool->run(self, in_round, &round);
}

PURR_TEST(link_the_same_on_threads)
{
    pool = purr_platform_jobs();
    if (!pool) {
        puts("    one core: nothing to compare");
        return;
    }
    // (Timed, or so few would never go to threads: purrc reckons that they're little work, and a tick or two shows that they aren't)
    const purr_jobs all = {.self = pool->self, .threads = pool->threads, .run = run_round, .more = pool->more, .timed = true};
    const purr_jobs *jobs = &all;
    static purr_world b;
    crowd(1000, 40, true);
    run(100);
    purr_world_copy(&b, &w);
    for (int t = 0; t < 50; t++) {
        if (t == 20) {
            link_on(2000, at3(2, 0, 47.5f), at3(3, 3, 52.5f))->width = 2;
            purr_world_copy(&b, &w);
        }
        purr_world_tick(&w);
        purr_world_tick_on(&b, jobs);
        PURR_REQUIRE(purr_world_hash(&w) == purr_world_hash(&b));
    }
    PURR_CHECK(w.Log.crossed > 0);
    int threads = 0;
    for (int i = 0; i < 256; i++) threads += worked[i];
    printf("    on %d of %u threads\n", threads, pool->threads);
    purr_world_free(&w);
    purr_world_free(&b);
}
#endif
