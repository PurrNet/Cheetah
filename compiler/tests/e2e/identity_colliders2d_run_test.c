// Unity's Collider2D turned off and on, in a game written in C# (compiler/csharp/tests/identity-colliders2d, whose
// lowered Purr this is), run with the Box2D package. `GetComponent<Collider2D>().enabled = false` is the object's
// CollisionFilter turned off: its shapes meet nothing and no query finds them, until it is turned on again.
// `isTrigger = true` makes its shape a sensor, which the package makes again; `friction` and `bounciness` read the
// shape's. Every number below is worked out by hand from the C#'s comments: 50 ticks a second, Box2D's gravity of 10
// meters a second each second, four substeps a step.
//
// The scene's entities are made in the first tick and their bodies in a step after, so a query finds them only from
// then: each class here waits for what it asks for rather than counting on the tick it comes.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The Dier that dies on `tick`, into `out`, and its body
static bool find_dier(const int tick, Dier *out, Box2D_Body *body)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Dier(&world, e) || purr_get_Dier(&world, e).dieAt != tick) continue;
        *out = purr_get_Dier(&world, e);
        if (body) *body = purr_get_Box2D_Body(&world, e);
        return true;
    }
    return false;
}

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
FIND(Blinker)
FIND(Lookout)
FIND(Feeler)

// The Ghost made a trigger or solid on `tick`, into `out`
static bool find_ghost(const int tick, Ghost *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Ghost(&world, e) || purr_get_Ghost(&world, e).turnAt != tick) continue;
        *out = purr_get_Ghost(&world, e);
        return true;
    }
    return false;
}

// Where a body that let go at rest at `y0` is after `n` substeps of Box2D's (each adds a substep's pull to its speed,
// then moves it by that speed): 10 * 0.005 * k meters a second in the k-th, for 0.005 seconds
static float fallen(const float y0, const int n) { return y0 - 0.000125f * (float)n * (float)(n + 1); }

// The Dier that dies on its tenth tick: it stood on the floor and touched it once; its collider turned off, it falls
// through from that tick's step, the touch ends and none begins. Its FixedUpdate reads where the step before left it:
// 4 * (t - 10) substeps after it let go, below -1 first at its 33rd tick (88 substeps are 0.979 meters, 92 are 1.0695)
PURR_TEST(identity_colliders2d_run_a_collider_turned_off_falls_through)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Dier d = {0};
    Box2D_Body body = {0};
    for (int i = 0; i < 12 && !(find_dier(10, &d, &body) && d.ticks == 9); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_dier(10, &d, &body) && d.ticks == 9);
    PURR_CHECK(d.touches == 1);
    PURR_CHECK(d.partings == 0);
    PURR_CHECK(!d.dead);
    // Standing: Box2D's soft contact lets it a little into the floor, no more than its slop
    PURR_CHECK(fabsf(d.place.x) < 1e-4f && d.place.y <= 0 && d.place.y > -0.01f);
    const float y0 = d.place.y;
    purr_world_tick(&world);
    PURR_REQUIRE(find_dier(10, &d, &body) && d.ticks == 10);
    PURR_CHECK(d.dead && d.diedAt == 10);
    PURR_CHECK(!d.onAfter);
    for (int i = 0; i < 30 && d.fellAt == 0; i++) {
        purr_world_tick(&world);
        PURR_REQUIRE(find_dier(10, &d, &body));
        if (d.ticks == 32 && fabsf(d.place.y - fallen(y0, 88)) > 2e-3f)
            printf("    at tick 32 the Dier is at y %.7g, not %.7g\n", d.place.y, fallen(y0, 88));
        PURR_CHECK(d.ticks != 32 || fabsf(d.place.y - fallen(y0, 88)) <= 2e-3f);
    }
    printf("    fell below -1 at tick %d, at y %.7g\n", d.fellAt, d.place.y);
    PURR_CHECK(d.fellAt == 33);
    PURR_CHECK(fabsf(d.place.y - fallen(y0, 92)) <= 2e-3f);
    PURR_CHECK(d.touches == 1);
    PURR_CHECK(d.partings == 1);
    purr_world_free(&world);
}

// The Dier that dies on its sixtieth tick, its body asleep on the floor by then (Box2D puts a body still for half a
// second to sleep): turning its collider off wakes it, and it falls as the other did, below -1 on its 83rd tick
PURR_TEST(identity_colliders2d_run_a_sleeping_body_wakes_when_its_collider_turns_off)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Dier d = {0};
    Box2D_Body body = {0};
    for (int i = 0; i < 62 && !(find_dier(60, &d, &body) && d.ticks == 59); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_dier(60, &d, &body) && d.ticks == 59);
    PURR_CHECK(body.asleep);
    PURR_CHECK(d.touches == 1 && d.partings == 0);
    for (int i = 0; i < 40 && d.fellAt == 0; i++) {
        purr_world_tick(&world);
        PURR_REQUIRE(find_dier(60, &d, &body));
    }
    printf("    fell below -1 at tick %d\n", d.fellAt);
    PURR_CHECK(d.diedAt == 60);
    PURR_CHECK(d.fellAt == 83);
    PURR_CHECK(d.partings == 1);
    purr_world_free(&world);
}

// The Blinker's box, found by an overlap, is turned off through the field that keeps it: the tick after, the overlap
// finds nothing there and `enabled` reads false; turned on through a local, the tick after that the overlap finds it
// again. What the overlap found first, read as another's collider, was on
PURR_TEST(identity_colliders2d_run_a_kept_collider_off_and_on)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Blinker b = {0};
    for (int i = 0; i < 12 && !(find_Blinker(&b) && b.step == 3); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_Blinker(&b) && b.step == 3);
    printf("    found first at tick %d\n", b.firstFound);
    PURR_CHECK(b.ticks == b.firstFound + 2);
    PURR_CHECK(b.foundSaysOn);
    PURR_CHECK(b.readOn);
    PURR_CHECK(!b.foundWhileOff);
    PURR_CHECK(!b.readOff);
    PURR_CHECK(b.foundAgain);
    PURR_CHECK(b.readAgain);
    purr_world_free(&world);
}

// The Ghost standing on its floor, made a trigger on its tenth tick: until then it touched the floor once and nothing
// came into it; `isTrigger` read false before the set and true after. The package makes its shape again in that tick's
// step, and its touch with the floor goes on through it, a trigger's now, as Unity's does: no OnCollisionExit2D and
// no OnTriggerEnter2D. It falls through from that step as the Dier does, and the floor leaves it, a trigger's parting
// heard in the tick whose step it was, once its top is under the floor's bottom, its middle under y -2: in the step of
// its 41st tick, 128 substeps after it let go (2.064 meters; 124 are 1.9375, where its 41st FixedUpdate reads it)
PURR_TEST(identity_colliders2d_run_a_collider_made_a_trigger_lets_go_of_its_floor)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Ghost g = {0};
    for (int i = 0; i < 12 && !(find_ghost(10, &g) && g.ticks == 9); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_ghost(10, &g) && g.ticks == 9);
    PURR_CHECK(g.touches == 1 && g.partings == 0 && g.entered == 0 && g.left == 0);
    PURR_CHECK(g.place.y <= 0 && g.place.y > -0.01f);
    purr_world_tick(&world);
    PURR_REQUIRE(find_ghost(10, &g) && g.ticks == 10);
    const float y0 = g.place.y;
    PURR_CHECK(!g.before);
    PURR_CHECK(g.after);
    for (int i = 0; i < 60 && g.left == 0; i++) {
        purr_world_tick(&world);
        PURR_REQUIRE(find_ghost(10, &g));
    }
    printf("    parted at tick %d, the floor came in at %d and left at %d, at y %.7g\n", g.partedAt, g.enteredAt, g.leftAt,
           g.place.y);
    PURR_CHECK(g.touches == 1);
    PURR_CHECK(g.partings == 0);
    PURR_CHECK(g.entered == 0);
    PURR_CHECK(g.left == 1 && g.leftAt == 41);
    PURR_CHECK(fabsf(g.place.y - fallen(y0, 124)) <= 2e-3f);
    purr_world_free(&world);
}

// The Ghost falling as a trigger toward its floor from two meters over where it would rest, made solid on its fifth
// tick: it lands on the floor, a touch, and nothing came into it or left it; `isTrigger` read true before the set and
// false after. Its body is made in its first tick's step and falls from the next, so it comes down the two meters in
// the step of its 33rd tick, 128 substeps on (2.064 meters; 124 are 1.9375)
PURR_TEST(identity_colliders2d_run_a_trigger_made_solid_lands)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Ghost g = {0};
    for (int i = 0; i < 80 && !(find_ghost(5, &g) && g.touches > 0 && g.ticks > g.touchedAt + 20); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_ghost(5, &g));
    printf("    touched at tick %d, at rest at y %.7g\n", g.touchedAt, g.place.y);
    PURR_CHECK(g.before);
    PURR_CHECK(!g.after);
    PURR_CHECK(g.touches == 1 && g.touchedAt == 33 && g.partings == 0);
    PURR_CHECK(g.entered == 0 && g.left == 0);
    PURR_CHECK(g.place.y <= 0 && g.place.y > -0.01f);
    purr_world_free(&world);
}

// The still Ghost, a trigger half in its floor, which comes into it once, made solid and given gravity on its sixth
// tick: its touch with the floor goes on through it, a solid one's now, as it's pushed out to stand on the floor, and
// nothing more is heard (no OnTriggerExit2D, no OnCollisionEnter2D)
PURR_TEST(identity_colliders2d_run_a_trigger_made_solid_in_its_floor_stands_on_it)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Ghost g = {0};
    for (int i = 0; i < 60 && !(find_ghost(6, &g) && g.ticks == 50); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_ghost(6, &g) && g.ticks == 50);
    printf("    the floor came in at tick %d; at y %.7g on its 50th\n", g.enteredAt, g.place.y);
    PURR_CHECK(g.before);
    PURR_CHECK(!g.after);
    PURR_CHECK(g.entered == 1 && g.left == 0);
    PURR_CHECK(g.touches == 0 && g.partings == 0);
    PURR_CHECK(g.place.y <= 0 && g.place.y > -0.01f);
    purr_world_free(&world);
}

// What a collider is made of, read: the Feeler's own box, a trigger of friction 0.2 and bounce 0.5 as its scene gave
// it, and the Blinker's, which an overlap found, solid and of the package's defaults, a friction of 0.6 and no bounce
PURR_TEST(identity_colliders2d_run_what_a_collider_is_made_of)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Feeler f = {0};
    for (int i = 0; i < 8 && !(find_Feeler(&f) && f.asked); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_Feeler(&f) && f.asked);
    PURR_CHECK(f.trigger);
    PURR_CHECK(f.friction == 0.2f);
    PURR_CHECK(f.bounciness == 0.5f);
    PURR_CHECK(!f.blinkerTrigger);
    PURR_CHECK(f.blinkerFriction == 0.6f);
    PURR_CHECK(f.blinkerBounciness == 0);
    purr_world_free(&world);
}

// An object with no collider: its GetComponent<Collider2D>() is none, and HasComponent<Collider2D>() false; the
// Blinker's, asked through the object an overlap found, is there
PURR_TEST(identity_colliders2d_run_none_where_there_is_no_collider)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Lookout l = {0};
    for (int i = 0; i < 8 && !(find_Lookout(&l) && l.asked); i++) purr_world_tick(&world);
    PURR_REQUIRE(find_Lookout(&l) && l.asked);
    PURR_CHECK(l.ownIsNone);
    PURR_CHECK(!l.hasOwn);
    PURR_CHECK(l.othersIsThere);
    purr_world_free(&world);
}
