// Unity's NavMeshLink in a game written in C# (compiler/csharp/tests/identity-link, whose lowered Purr this is), run with the
// Navigation package at 50 ticks a second: two floors with a gap between them and a ladder over it, one who crosses by itself and
// one who leaps; the ladder pulled up while one is on its way to it; and what code reads and sets of a link, and gives an object.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Keeper)
FIND(Ladder)
FIND(Leaper)
FIND(LinkAt)
FIND(Planks)
FIND(Runner)
FIND(Scout)

// Changes a component of an entity's, `as` being it
#define CHANGE(type, e, ...)                             \
    do {                                                 \
        type as = purr_get_##type(&world, e);            \
        __VA_ARGS__;                                     \
        PURR_REQUIRE(purr_set_##type(&world, e, as));    \
    } while (0)

static void ticks(const int count)
{
    for (int i = 0; i < count; i++) purr_world_tick(&world);
}

static void start(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
}

static purr_float3 at(const purr_entity e) { return purr_get_Transform(&world, e).localPosition; }
static bool near(const purr_float3 p, const float x, const float z) { return fabsf(p.x - x) <= 0.05f && fabsf(p.z - z) <= 0.05f; }
static Navigation_LinkInfo link_of(const purr_entity e) { return purr_get_Navigation_Link(&world, e).info; }

// How many ticks one takes to a place, and how high it goes on its way
static int walks(const purr_entity e, const float x, const float z, float *high)
{
    *high = -100;
    for (int i = 0; i < 1000; i++) {
        if (near(at(e), x, z)) return i;
        ticks(1);
        *high = fmaxf(*high, at(e).y);
    }
    return 1000;
}

// One goes over the ladder by itself, at its own speed, and is told of it on the way
PURR_TEST(identity_link_run_crosses)
{
    start();
    const purr_entity runner = find_Runner();
    CHANGE(Runner, runner, as.goes = true);
    ticks(5);
    PURR_CHECK(near(purr_get_Runner(&world, runner).ahead, 8.5f, 0));
    float high;
    const int took = walks(runner, 18, 0, &high);
    printf("    there in %d ticks\n", took);
    PURR_CHECK(took < 300 && fabsf(high) < 0.05f);
    const Runner r = purr_get_Runner(&world, runner);
    PURR_CHECK(r.crossed == 1 && r.dropped == 0 && near(r.ahead, 11.5f, 0));
    PURR_CHECK(purr_entity_equal(r.on, find_Ladder()));
    purr_world_free(&world);
}

// ...and one leaps, as its own code has it
PURR_TEST(identity_link_run_leaps)
{
    start();
    const purr_entity leaper = find_Leaper();
    CHANGE(Leaper, leaper, as.goes = true);
    float high;
    const int took = walks(leaper, 18, 2, &high);
    printf("    there in %d ticks, up to %.2f m\n", took, (double)high);
    PURR_CHECK(took < 300 && high > 1.9f && high < 2.1f);
    PURR_CHECK(fabsf(at(leaper).y) < 0.01f);
    purr_world_free(&world);
}

// The ladder is pulled up while one is on its way to it: it stops at the edge, and goes on when it's let down again. By the one
// who's on it, who still finishes
PURR_TEST(identity_link_run_pulled_up)
{
    start();
    const purr_entity runner = find_Runner(), ladder = find_Ladder(), keeper = find_Keeper();
    CHANGE(Runner, runner, as.goes = true);
    ticks(40);
    PURR_CHECK(at(runner).x > 2.5f && at(runner).x < 8);
    CHANGE(Keeper, keeper, as.bridge = ladder, as.ladder = ladder, as.shuts = true);
    ticks(300);
    printf("    waits at %.2f %.2f\n", (double)at(runner).x, (double)at(runner).z);
    PURR_CHECK(link_of(ladder).closed && at(runner).x < 9.05f && purr_get_Runner(&world, runner).crossed == 0);
    CHANGE(Navigation_Link, ladder, as.info.closed = false);
    CHANGE(Runner, runner, as.shuts = true);
    float high;
    const int took = walks(runner, 18, 0, &high);
    printf("    there in %d more\n", took);
    PURR_CHECK(took < 300 && link_of(ladder).closed);
    purr_world_free(&world);
}

// A way that's asked for alone leads over it too, by both its ends. Not while it's shut, nor where its area isn't one they walk
PURR_TEST(identity_link_run_asked_for)
{
    start();
    const purr_entity scout = find_Scout(), ladder = find_Ladder();
    ticks(2);
    Scout s = purr_get_Scout(&world, scout);
    PURR_CHECK(s.found == Navigation_PathStatus_Complete && purr_list_count(s.corners) >= 3);
    bool over = false;
    for (int i = 1; i < purr_list_count(s.corners); i++) {
        const purr_float3 a = *(const purr_float3 *)purr_list_at(s.corners, i - 1, sizeof a), b = *(const purr_float3 *)purr_list_at(s.corners, i, sizeof b);
        printf("    %.2f %.2f to %.2f %.2f\n", (double)a.x, (double)a.z, (double)b.x, (double)b.z);
        over = over || (near(a, 8.5f, 0) && near(b, 11.5f, 0));
    }
    PURR_CHECK(over && s.stopped && s.stop.x < 9.05f); // (a walk straight on ends at the edge)
    CHANGE(Navigation_Link, ladder, as.info.closed = true);
    ticks(2);
    PURR_CHECK(purr_get_Scout(&world, scout).found == Navigation_PathStatus_Partial);
    CHANGE(Navigation_Link, ladder, as.info.closed = false, as.info.area = 2, as.info.mask = 1 << 2);
    ticks(2);
    PURR_CHECK(purr_get_Scout(&world, scout).found == Navigation_PathStatus_Complete);
    CHANGE(Scout, scout, as.areas = ~(1 << 2));
    ticks(2);
    PURR_CHECK(purr_get_Scout(&world, scout).found == Navigation_PathStatus_Partial);
    purr_world_free(&world);
}

// Each member read, and each set
PURR_TEST(identity_link_run_members)
{
    start();
    const purr_entity one = find_Ladder();
    CHANGE(Ladder, one, as.asks = true);
    ticks(1);
    const Ladder l = purr_get_Ladder(&world, one);
    PURR_CHECK(l.start.x == -1.5f && l.end.x == 1.5f && l.wide == 0 && l.costs == -1 && l.kind == 0 && l.there && l.goes && l.both && !l.along && !l.busy && l.tied); // (its end and `raft` are none)
    CHANGE(Ladder, one, as.asks = false, as.tunes = true);
    ticks(1);
    const Navigation_LinkInfo i = link_of(one);
    PURR_CHECK(i.start.z == -1 && i.end.x == 1.5f && i.end.y == 2 && i.width == 2.5f && i.reach == 0 && i.area == 3 && i.mask == 1 << 3);
    PURR_CHECK(!i.enabled && !i.closed && !i.bothWays && i.follows && purr_entity_is_null(i.startOf) && purr_entity_is_null(i.endOf));
    purr_world_free(&world);
}

// Another object turns the ladder's, through a field, a lookup and a search, and one it made this tick
PURR_TEST(identity_link_run_others)
{
    start();
    const purr_entity keeper = find_Keeper(), ladder = find_Ladder();
    CHANGE(Keeper, keeper, as.old = ladder, as.ladder = ladder, as.crosses = true);
    ticks(1);
    Navigation_LinkInfo i = link_of(ladder);
    PURR_CHECK(i.closed && !i.bothWays && i.cost == 2 && i.area == -1 && i.follows && purr_entity_equal(i.startOf, ladder));
    CHANGE(Keeper, keeper, as.open = 1, as.drops = true);
    ticks(1);
    const purr_entity last = purr_get_Keeper(&world, keeper).last;
    PURR_REQUIRE(purr_has_Navigation_Link(&world, last));
    i = link_of(last);
    PURR_CHECK(i.enabled && !i.closed && i.end.z == 6 && i.width == 1 && i.reach == 0);
    purr_world_free(&world);
}

// One of the links code gave an object, by which it is
static Navigation_LinkInfo given(const purr_entity of, const int index)
{
    LinkAt at = purr_get_LinkAt(&world, find_LinkAt());
    at.of = of;
    at.index = index;
    PURR_CHECK(purr_set_LinkAt(&world, find_LinkAt(), at));
    ticks(1);
    return purr_get_LinkAt(&world, find_LinkAt()).link;
}

static int entities_with_a_link(void)
{
    int count = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) count += purr_has_Navigation_Link(&world, purr_entity_in_slot(&world.entities, i));
    return count;
}

// The links code gives an object, all at once, and takes away
PURR_TEST(identity_link_run_given_in_code)
{
    start();
    const purr_entity one = find_Planks();
    CHANGE(Planks, one, as.lays = true, as.far = find_Ladder());
    ticks(1);
    PURR_REQUIRE(purr_has_Navigation_Links(&world, one) && purr_has_Navigation_Links(&world, find_Ladder()));
    Navigation_LinkInfo i = given(one, 1);
    PURR_CHECK(purr_get_LinkAt(&world, find_LinkAt()).count == 5);
    PURR_CHECK(i.start.z == 0 && i.end.x == 3 && i.end.z == 1 && i.width == 2 && i.reach == 0 && !i.bothWays && !i.closed);
    i = given(one, 2);
    PURR_CHECK(i.area == -1 && i.mask == 1 << 2 && i.cost == 5 && i.follows && purr_entity_equal(i.startOf, one) && !i.everyAgent);
    for (int k = 3; k < 5; k++) { // As Unity's comes: a `default`, and a field nothing set
        i = given(one, k);
        PURR_CHECK(i.start.z == -2.5f && i.end.z == 2.5f && i.area == 0 && i.mask == 1 && i.reach == -1 && i.single && i.enabled && i.bothWays && !i.follows);
    }
    PURR_CHECK(given(find_Ladder(), 0).closed);
    CHANGE(Planks, one, as.lifts = true);
    ticks(2);
    PURR_CHECK(!purr_has_Navigation_Links(&world, one));
    purr_world_free(&world);
}

// ...and those it adds one at a time, as Unity code does: each is another, and all but the first an entity of its own
PURR_TEST(identity_link_run_added_in_code)
{
    start();
    const purr_entity one = find_Planks();
    const int had = entities_with_a_link();
    CHANGE(Planks, one, as.adds = true);
    ticks(1);
    PURR_REQUIRE(purr_has_Navigation_Link(&world, one));
    PURR_CHECK(link_of(one).end.z == 2.5f && !link_of(one).everyAgent && link_of(one).single);
    CHANGE(Planks, one, as.falls = true);
    ticks(1);
    PURR_CHECK(!purr_has_Navigation_Link(&world, one) && entities_with_a_link() == had);
    CHANGE(Planks, one, as.falls = false, as.more = true);
    ticks(1);
    PURR_CHECK(entities_with_a_link() == had + 2);
    PURR_CHECK(link_of(one).end.x == 3 && link_of(one).end.z == 0 && link_of(one).cost == 2);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Navigation_Link(&world, e) || !purr_entity_equal(purr_get_Navigation_Link(&world, e).of, one)) continue;
        PURR_CHECK(link_of(e).end.x == 3 && link_of(e).end.z == 1 && link_of(e).width == 1 && link_of(e).cost == 2);
    }
    purr_world_free(&world);
}
