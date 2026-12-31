// Unity's Physics2D queries in a game written in C# (compiler/csharp/tests/identity-queries2d, whose lowered Purr this
// is), run with the Box2D package: each class asks Unity's way and keeps what it was answered, and every number below
// is worked out by hand from the scene (Rules.cs) and the classes' comments. Every body is static, so what a query
// meets is the same in every tick once the bodies are in the package's world, which is in the step of the tick that
// made them: the queries run before the step (the lowering's [Before(Box2D.PhysicsStages.Step)]), so they meet them
// from the tick after.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static bool find_##type(type *out)                                                 \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (!purr_has_##type(&world, e)) continue;                                 \
            *out = purr_get_##type(&world, e);                                         \
            return true;                                                               \
        }                                                                              \
        return false;                                                                  \
    }
FIND(Grounder2D)
FIND(Watcher2D)
FIND(Sweeper2D)
FIND(Counter2D)
FIND(Target2D)
FIND(Looper2D)

// Whether `v` is `x` to within what the queries' float arithmetic leaves, saying what it is where it isn't
static bool near1(const char *what, const float v, const float x)
{
    if (fabsf(v - x) <= 1e-4f) return true;
    printf("    %s is %.7g, not %g\n", what, v, x);
    return false;
}

// A cast stops within Box2D's linear slop (5 millimeters) of where the shapes touch: a round shape (a circle, a
// capsule) that far into the wall, a box that far short of it
static bool near_cast(const char *what, const float v, const float x)
{
    if (fabsf(v - x) <= 0.0051f) return true;
    printf("    %s is %.7g, not %g to within 5 millimeters\n", what, v, x);
    return false;
}

static bool near2(const char *what, const purr_float2 v, const float x, const float y, const float e)
{
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e) return true;
    printf("    %s is (%.7g, %.7g), not (%g, %g)\n", what, v.x, v.y, x, y);
    return false;
}

static bool same(const char *what, const int v, const int x)
{
    if (v == x) return true;
    printf("    %s is %d, not %d\n", what, v, x);
    return false;
}

// The scene's first tick and the ones after it, when the queries meet the bodies
static void begin(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
}

// The queries run before the step, as FixedUpdate runs before Unity's 2D physics: in the first tick, the one that
// makes the bodies, they meet nothing, and from the second they meet what the first tick's step put in the package's
// world
PURR_TEST(identity_queries2d_run_before_the_step)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Grounder2D g = {0};
    purr_world_tick(&world);
    PURR_REQUIRE(find_Grounder2D(&g));
    PURR_CHECK(!g.onLedge);
    purr_world_tick(&world);
    PURR_REQUIRE(find_Grounder2D(&g));
    PURR_CHECK(g.onLedge);
    purr_world_free(&world);
}

// A ray down of the ledge's layer alone meets its top; what the hit names is the ledge's place; a ray of the Default
// layer alone (a LayerMask) passes the ledge by; a line that stops short meets nothing; the matrix has every layer meet
PURR_TEST(identity_queries2d_run_ground_check)
{
    begin();
    Grounder2D g = {0};
    PURR_REQUIRE(find_Grounder2D(&g));
    PURR_CHECK(g.onLedge);
    PURR_CHECK(near1("Grounder2D.height", g.height, 1.5f));
    PURR_CHECK(near1("Grounder2D.fraction", g.fraction, 0.3f));
    PURR_CHECK(near2("Grounder2D.normal", g.normal, 0, 1, 1e-4f));
    PURR_CHECK(near2("Grounder2D.point", g.point, 5, 1.5f, 1e-4f));
    PURR_CHECK(near2("Grounder2D.centroid", g.centroid, 5, 1.5f, 1e-4f));
    PURR_CHECK(near2("Grounder2D.ledge", g.ledge, 5, 1, 1e-4f));
    PURR_CHECK(g.onFloor);
    PURR_CHECK(near1("Grounder2D.floorHeight", g.floorHeight, 2.5f));
    PURR_CHECK(!g.line);
    PURR_CHECK(!g.ignores);
    purr_world_free(&world);
}

// Triggers met by every query; the All form; a ray that starts in the trigger, met where it starts with its normal
// against the way; a point's overlap; an endless ray's All, looped over
PURR_TEST(identity_queries2d_run_triggers)
{
    begin();
    Watcher2D w = {0};
    PURR_REQUIRE(find_Watcher2D(&w));
    PURR_CHECK(near1("Watcher2D.toTrigger", w.toTrigger, 0.75f));
    PURR_CHECK(same("Watcher2D.all", w.all, 2));
    PURR_CHECK(w.startMet);
    PURR_CHECK(near1("Watcher2D.inside", w.inside, 0));
    PURR_CHECK(near2("Watcher2D.startNormal", w.startNormal, -1, 0, 1e-4f));
    PURR_CHECK(near2("Watcher2D.startPoint", w.startPoint, -5, 2, 1e-4f));
    PURR_CHECK(same("Watcher2D.points", w.points, 1));
    PURR_CHECK(same("Watcher2D.far", w.far, 1));
    purr_world_free(&world);
}

// A circle, a box, a box turned 45 degrees and capsules standing and lying cast to the wall; a thin circle's All meets
// the trigger and the wall
PURR_TEST(identity_queries2d_run_casts)
{
    begin();
    Sweeper2D s = {0};
    PURR_REQUIRE(find_Sweeper2D(&s));
    PURR_CHECK(near_cast("Sweeper2D.circle", s.circle, 9));
    PURR_CHECK(near2("Sweeper2D.circleCentroid", s.circleCentroid, 9, 3, 0.0051f));
    PURR_CHECK(near_cast("Sweeper2D.box", s.box, 9));
    PURR_CHECK(near2("Sweeper2D.boxNormal", s.boxNormal, -1, 0, 1e-4f));
    PURR_CHECK(near2("Sweeper2D.wallAt", s.wallAt, 10, 3, 1e-6f));
    PURR_CHECK(near2("Sweeper2D.wallUp", s.wallUp, 0, 1, 1e-6f));
    PURR_CHECK(near_cast("Sweeper2D.turned", s.turned, 8.7928932f));
    PURR_CHECK(near_cast("Sweeper2D.standing", s.standing, 9));
    PURR_CHECK(near_cast("Sweeper2D.lying", s.lying, 8.5f));
    PURR_CHECK(same("Sweeper2D.hits", s.hits, 2));
    purr_world_free(&world);
}

// Overlaps of every layer and of one, an area, a capsule, a turned box, points, and the first collider found as the
// entity with its Target2D
PURR_TEST(identity_queries2d_run_overlaps)
{
    begin();
    Counter2D c = {0};
    PURR_REQUIRE(find_Counter2D(&c));
    PURR_CHECK(same("Counter2D.top", c.top, 1));
    PURR_CHECK(same("Counter2D.wide", c.wide, 3));
    PURR_CHECK(same("Counter2D.layered", c.layered, 1));
    PURR_CHECK(same("Counter2D.area", c.area, 1));
    PURR_CHECK(same("Counter2D.capsule", c.capsule, 1));
    PURR_CHECK(same("Counter2D.box", c.box, 1));
    PURR_CHECK(c.hasPoint);
    PURR_CHECK(c.nothing);
    PURR_CHECK(c.isTarget);
    PURR_CHECK(same("Counter2D.targets", c.targets, 1));
    PURR_CHECK(c.there);
    PURR_CHECK(!c.elsewhere);
    PURR_CHECK(c.hits > 0);
    PURR_CHECK(same("Counter2D.none", c.none, -1));
    purr_world_free(&world);
}

// Two walls on one layer told apart by the z of their objects, as a loop's two halves are: a query's depths, both ends
// included, either way round, of a ray, a line, a cast and the overlaps, a wall with no Transform at z 0
PURR_TEST(identity_queries2d_run_depths)
{
    begin();
    Looper2D l = {0};
    PURR_REQUIRE(find_Looper2D(&l));
    PURR_CHECK(near1("Looper2D.every", l.every, 2.5f));
    PURR_CHECK(near1("Looper2D.near", l.near, 4.5f));
    PURR_CHECK(near1("Looper2D.far", l.far, 2.5f));
    PURR_CHECK(near1("Looper2D.only", l.only, 2.5f));
    PURR_CHECK(near1("Looper2D.swapped", l.swapped, 4.5f));
    PURR_CHECK(l.none);
    PURR_CHECK(near1("Looper2D.line", l.line, 4.5f));
    PURR_CHECK(near_cast("Looper2D.circle", l.circle, 4));
    PURR_CHECK(same("Looper2D.both", l.both, 2));
    PURR_CHECK(same("Looper2D.nearHits", l.nearHits, 1));
    PURR_CHECK(same("Looper2D.overlaps", l.overlaps, 2));
    PURR_CHECK(same("Looper2D.nearOverlaps", l.nearOverlaps, 1));
    PURR_CHECK(l.farPoint);
    PURR_CHECK(!l.nearPoint);
    purr_world_free(&world);
}

// The ledge's Target2D is counted on once a tick by the Grounder2D's hit; it reads the package's gravity, and sets it
// once it has been hit more than three times, read the tick after
PURR_TEST(identity_queries2d_run_gravity)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Target2D t = {0};
    bool was_set = false;
    for (int tick = 1; tick <= 12; tick++) {
        purr_world_tick(&world);
        PURR_REQUIRE(find_Target2D(&t));
        if (was_set) PURR_CHECK(near1("Target2D.fall", t.fall, -4.9f));
        else PURR_CHECK(near1("Target2D.fall", t.fall, -10));
        if (t.hits > 3) was_set = true;
    }
    PURR_CHECK(was_set);
    PURR_CHECK(t.hits >= 9);
    purr_world_free(&world);
}
