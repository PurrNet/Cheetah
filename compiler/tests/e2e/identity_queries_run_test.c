// Unity's Physics queries in a game written in C# (compiler/csharp/tests/identity-queries, whose lowered Purr this is),
// run with the Box3D package: each class asks Unity's way and keeps what it was answered, and every number below is
// worked out by hand from the scene (Rules.cs) and the classes' comments. Every body is static, so what a query meets
// is the same in every tick once the bodies are in the package's world, which is in the step of the tick that made
// them: the queries run before the step (the lowering's [Before(Box3D.PhysicsStages.Step)]), so they meet them from
// the tick after.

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
FIND(Grounder)
FIND(Watcher)
FIND(Sweeper)
FIND(Counter)
FIND(Target)
FIND(Sorter)

// Whether `v` is `x` to within what the queries' float arithmetic leaves, saying what it is where it isn't
static bool near1(const char *what, const float v, const float x)
{
    if (fabsf(v - x) <= 1e-4f) return true;
    printf("    %s is %.7g, not %g\n", what, v, x);
    return false;
}

// A cast stops within Box3D's linear slop (5 millimeters) of where the shapes touch: a round shape (a sphere, a
// capsule) that far into the wall, a box that far short of it, where PhysX's sweep stops at the touch
static bool near_cast(const char *what, const float v, const float x)
{
    if (fabsf(v - x) <= 0.0051f) return true;
    printf("    %s is %.7g, not %g to within 5 millimeters\n", what, v, x);
    return false;
}

static bool near3(const char *what, const purr_float3 v, const float x, const float y, const float z)
{
    const float e = 1e-4f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e && fabsf(v.z - z) <= e) return true;
    printf("    %s is (%.7g, %.7g, %.7g), not (%g, %g, %g)\n", what, v.x, v.y, v.z, x, y, z);
    return false;
}

static bool same(const char *what, const int v, const int x)
{
    if (v == x) return true;
    printf("    %s is %d, not %d\n", what, v, x);
    return false;
}

// The scene's first tick and the one after it, when the queries first meet the bodies
static void begin(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
}

// The queries run before the step, as FixedUpdate runs before PhysX's: in the first tick, the one that makes the
// bodies, they meet nothing, and from the second they meet what the first tick's step put in the package's world
PURR_TEST(identity_queries_run_before_the_step)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Grounder g = {0};
    purr_world_tick(&world);
    PURR_REQUIRE(find_Grounder(&g));
    PURR_CHECK(!g.onLedge);
    purr_world_tick(&world);
    PURR_REQUIRE(find_Grounder(&g));
    PURR_CHECK(g.onLedge);
    purr_world_free(&world);
}

// A ray down of the ledge's layer alone meets its top; what the hit names is the ledge's place and its Target; a ray
// of the default layer alone passes the ledge by
PURR_TEST(identity_queries_run_ground_check)
{
    begin();
    Grounder g = {0};
    PURR_REQUIRE(find_Grounder(&g));
    PURR_CHECK(g.onLedge);
    PURR_CHECK(near1("Grounder.height", g.height, 1.5f));
    PURR_CHECK(near3("Grounder.normal", g.normal, 0, 1, 0));
    PURR_CHECK(near3("Grounder.ledge", g.ledge, 5, 1, 0));
    PURR_CHECK(g.onFloor);
    PURR_CHECK(near1("Grounder.floorHeight", g.floorHeight, 2.5f));
    purr_world_free(&world);
}

// Triggers met where a query says nothing of them and passed by with Ignore; All forms, lines, an endless ray, a Ray's
// GetPoint
PURR_TEST(identity_queries_run_triggers)
{
    begin();
    Watcher w = {0};
    PURR_REQUIRE(find_Watcher(&w));
    PURR_CHECK(near1("Watcher.toTrigger", w.toTrigger, 0.75f));
    PURR_CHECK(near1("Watcher.pastTrigger", w.pastTrigger, 2.5f));
    PURR_CHECK(same("Watcher.all", w.all, 2));
    PURR_CHECK(same("Watcher.allSolid", w.allSolid, 1));
    PURR_CHECK(w.line);
    PURR_CHECK(!w.lineSolid);
    PURR_CHECK(near3("Watcher.end", w.end, -5, 1, 0));
    PURR_CHECK(same("Watcher.far", w.far, 1));
    purr_world_free(&world);
}

// A sphere, a box and a capsule cast to the wall; a sphere that starts in the floor, passed by alone and met at no
// distance by the All form
PURR_TEST(identity_queries_run_casts)
{
    begin();
    Sweeper s = {0};
    PURR_REQUIRE(find_Sweeper(&s));
    PURR_CHECK(near_cast("Sweeper.sphere", s.sphere, 9));
    PURR_CHECK(near3("Sweeper.point", s.point, 0, 3, 9.5f));
    PURR_CHECK(near3("Sweeper.facing", s.facing, 0, 0, -1));
    PURR_CHECK(near_cast("Sweeper.box", s.box, 9));
    PURR_CHECK(near_cast("Sweeper.capsule", s.capsule, 9.25f));
    PURR_CHECK(same("Sweeper.walls", s.walls, 2));
    PURR_CHECK(s.passedStart);
    PURR_CHECK(same("Sweeper.startAll", s.startAll, 1));
    PURR_CHECK(near3("Sweeper.startNormal", s.startNormal, -1, 0, 0));
    PURR_CHECK(near3("Sweeper.startPoint", s.startPoint, 0, 0, 0));
    purr_world_free(&world);
}

// Overlaps of every layer and of one, Colliders as their entities, triggers in and out, a capsule through the wall and
// one lying along x over the floor, which a capsule left standing would reach
PURR_TEST(identity_queries_run_overlaps)
{
    begin();
    Counter c = {0};
    PURR_REQUIRE(find_Counter(&c));
    PURR_CHECK(same("Counter.near", c.near, 2));
    PURR_CHECK(same("Counter.nearGround", c.nearGround, 1));
    PURR_CHECK(same("Counter.targets", c.targets, 1));
    PURR_CHECK(same("Counter.inTrigger", c.inTrigger, 1));
    PURR_CHECK(same("Counter.inTriggerSolid", c.inTriggerSolid, 0));
    PURR_CHECK(c.crowded);
    PURR_CHECK(!c.crowdedSolid);
    PURR_CHECK(c.boxed);
    PURR_CHECK(c.pill);
    PURR_CHECK(same("Counter.through", c.through, 1));
    PURR_CHECK(!c.lying);
    purr_world_free(&world);
}

// Unity's layers as numbers: "Ledge" named is 8, after Unity's own; masks named and a LayerMask field are bits; the
// Sorter is on Default; the ray of the field's mask meets the ledge, on layer 8 (identity_queries_layer.purr), and one
// of Default's passes it by to the floor; Unity's default matrix has Default meet the ledge's layer
PURR_TEST(identity_queries_run_layers)
{
    begin();
    Sorter s = {0};
    PURR_REQUIRE(find_Sorter(&s));
    PURR_CHECK(same("Sorter.ledgeLayer", s.ledgeLayer, 8));
    PURR_CHECK(same("Sorter.ledgeMask", s.ledgeMask, 256));
    PURR_CHECK(same("Sorter.both", s.both, 257));
    PURR_CHECK(same("Sorter.none", s.none, 0));
    PURR_CHECK(same("Sorter.bits", s.bits, 256));
    PURR_CHECK(same("Sorter.mine", s.mine, 0));
    PURR_CHECK(same("Sorter.metLayer", s.metLayer, 8));
    PURR_CHECK(s.meets);
    PURR_CHECK(near1("Sorter.floorHeight", s.floorHeight, 2.5f));
    purr_world_free(&world);
}

// The ledge's Target is counted on once a tick by the Grounder's hit; it reads the package's gravity, and sets it once
// it has been hit more than three times, read the tick after
PURR_TEST(identity_queries_run_gravity)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Target t = {0};
    bool was_set = false;
    for (int tick = 1; tick <= 12; tick++) {
        purr_world_tick(&world);
        PURR_REQUIRE(find_Target(&t));
        if (was_set) PURR_CHECK(near1("Target.fall", t.fall, -4.9f));
        else PURR_CHECK(near1("Target.fall", t.fall, -10));
        if (t.hits > 3) was_set = true;
    }
    PURR_CHECK(was_set);
    PURR_CHECK(t.hits >= 9);
    purr_world_free(&world);
}
