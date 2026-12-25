// The package's PurrRigidbody2D kept in a field, and another entity's, in a game written in C# (compiler/csharp/tests/
// identity-kept-bodies2d, whose lowered Purr this is), run with the Box2D package. A field kept from the object's own
// GetComponent is the entity's own Box2D.Body; any other PurrRigidbody2D (a field code fills, `collider.GetComponentInParent<PurrRigidbody2D>()`,
// `collision.gameObject.GetComponent<PurrRigidbody2D>()`, a contact's collider's, `hit.transform.GetComponent<PurrRigidbody2D>()`, `x.GetComponent<PurrRigidbody2D>()`) is the entity
// that has the body, none for scenery. Every number below is worked out by hand from the C#'s comments: 50 ticks a
// second, no gravity but the Faller's.
//
// The scene's entities are made in the first tick and their bodies in a step after, so a query finds them only from
// then: each class here waits for what it asks for rather than counting on the tick it comes.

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
FIND(Runner)
FIND(Faller)
FIND(Pusher2D)
FIND(Bumper2D)
FIND(Prober2D)
FIND(Tugger2D)
FIND(Stopper)
FIND(Weigher2D)

// The body no class of the game's has that is between `from` and `to` along x: the crate, the block, the box, the
// sled (each started a meter or more from any other's place, and none moves that far here)
static bool find_body(const float from, const float to, Box2D_Body *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Box2D_Body(&world, e) || purr_has_Runner(&world, e) || purr_has_Faller(&world, e) ||
            purr_has_Pusher2D(&world, e) || purr_has_Bumper2D(&world, e)) continue;
        const Box2D_Body body = purr_get_Box2D_Body(&world, e);
        if (body.position.x < from || body.position.x > to || body.type == Box2D_BodyType_Static) continue;
        *out = body;
        return true;
    }
    return false;
}

// Whether `v` is (x, y) to within what a step's float arithmetic leaves, saying what it is where it isn't
static bool near2(const char *what, const int tick, const purr_float2 v, const float x, const float y)
{
    const float e = 1e-4f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e) return true;
    printf("    %s at tick %d is (%.7g, %.7g), not (%g, %g)\n", what, tick, v.x, v.y, x, y);
    return false;
}

// Ticks until the Runner has run once
static void begin(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Runner r = {0};
    for (int i = 0; i < 4 && !(find_Runner(&r) && r.ticks == 1); i++) purr_world_tick(&world);
}

// The field kept in Awake is the entity's own body: what it reads is what the last step left, held to 2.5 and pushed
// on by 1, and where it is after the step goes on by that speed for a fiftieth of a second
PURR_TEST(identity_kept_bodies2d_run_a_field_keeps_its_own_body)
{
    begin();
    Runner r = {0};
    static const float moving[] = {0, 1, 2, 3, 3.5f, 3.5f, 3.5f};
    static const float place[] = {0.02f, 0.06f, 0.12f, 0.19f, 0.26f, 0.33f, 0.40f};
    for (int t = 1; t <= 7; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Runner(&r) && r.ticks == t);
        PURR_CHECK(near2("Runner.moving", t, r.moving, moving[t - 1], 0));
        PURR_CHECK(near2("Runner.place", t, r.place, place[t - 1], 0));
        PURR_CHECK(r.own);
    }
    purr_world_free(&world);
}

// A field kept in Start, which makes the body Kinematic there before its first step: it waits where it is, then falls
// from its fifth tick's step (a fifth of a meter a second faster each step: a meter a second when its tenth tick reads
// it, five steps on), then waits again, Kinematic and still, where those five steps left it
PURR_TEST(identity_kept_bodies2d_run_a_field_kept_in_start)
{
    begin();
    Faller f = {0};
    int t = 1;
    for (; t <= 14 && !(find_Faller(&f) && f.ticks >= 10); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Faller(&f) && f.ticks == 10);
    PURR_CHECK(near2("Faller.waited", f.ticks, f.waited, 80, 0));
    PURR_CHECK(near2("Faller.fell", f.ticks, f.fell, 0, -1));
    purr_world_tick(&world);
    Box2D_Body body = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Faller(&world, e)) body = purr_get_Box2D_Body(&world, e);
    }
    PURR_CHECK(body.type == Box2D_BodyType_Kinematic);
    PURR_CHECK(near2("the Faller's velocity", t + 1, body.velocity, 0, 0));
    const purr_float2 stopped = body.position;
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Faller(&world, e)) body = purr_get_Box2D_Body(&world, e);
    }
    PURR_CHECK(near2("the Faller's place", t + 6, body.position, stopped.x, stopped.y));
    // Box2D's four substeps a step each add a quarter of the step's pull and then move by the speed that makes: 20 of
    // them, at 0.05, 0.10, ... 1.00 meters a second for 0.005 seconds each, 0.0525 meters down
    PURR_CHECK(near2("where the Faller stopped", t + 1, stopped, 80, -0.0525f));
    purr_world_free(&world);
}

// A field code fills with what an overlap met: the crate, and not the scenery under it, which has no PurrRigidbody2D.
// Read through it, the crate's speed; pushed through it, half a meter a second, read the tick after
PURR_TEST(identity_kept_bodies2d_run_a_field_names_another_body)
{
    begin();
    Pusher2D p = {0};
    int t = 1;
    for (; t <= 8 && !(find_Pusher2D(&p) && p.pushed); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Pusher2D(&p) && p.pushed);
    printf("    looked %d times, pushed at tick %d\n", p.looks, t);
    PURR_CHECK(p.met == 2);
    PURR_CHECK(p.bodies == 1);
    PURR_CHECK(near2("Pusher2D.crate", t, p.crate, 0, 0));
    purr_world_tick(&world);
    PURR_REQUIRE(find_Pusher2D(&p));
    PURR_CHECK(near2("Pusher2D.crate", t + 1, p.crate, 0.5f, 0));
    Box2D_Body crate = {0};
    PURR_REQUIRE(find_body(11, 13.5f, &crate));
    PURR_CHECK(near2("the crate's velocity", t + 1, crate.velocity, 0.5f, 0));
    purr_world_free(&world);
}

// The ball's first step finds the block and the scenery it starts in: `collision.gameObject.GetComponent<PurrRigidbody2D>()` is the block's body,
// whose damping it sets and reads back, and none for the scenery, and so is the `rigidbody` of the touch's first
// contact; neither is touched again
PURR_TEST(identity_kept_bodies2d_run_what_touched)
{
    begin();
    Bumper2D b = {0};
    int t = 1;
    for (; t <= 6 && !(find_Bumper2D(&b) && b.bodies + b.scenery >= 2); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Bumper2D(&b));
    PURR_CHECK(b.bodies == 1);
    PURR_CHECK(b.scenery == 1);
    PURR_CHECK(b.contactBodies == 1);
    PURR_CHECK(b.damped == 0.25f);
    Box2D_Body block = {0};
    PURR_REQUIRE(find_body(20.6f, 22, &block));
    PURR_CHECK(block.linearDamping == 0.25f);
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    PURR_REQUIRE(find_Bumper2D(&b));
    PURR_CHECK(b.bodies == 1 && b.scenery == 1 && b.contactBodies == 1);
    purr_world_free(&world);
}

// A ray onto scenery: `hit.transform.GetComponent<PurrRigidbody2D>()` is none. A ray onto the box: its body, whose angular damping is set through
// `GetComponent<PurrRigidbody2D>()` of the collider met. A ray onto a part: its GetComponentInParent<PurrRigidbody2D>() is the body it is part
// of, whose place it reads, and its own GetComponent<PurrRigidbody2D>() none
PURR_TEST(identity_kept_bodies2d_run_what_a_ray_met)
{
    begin();
    Prober2D p = {0};
    int t = 1;
    for (; t <= 6 && !(find_Prober2D(&p) && p.onScenery && p.damped && p.partHasBody); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Prober2D(&p) && p.onScenery && p.damped);
    PURR_CHECK(!p.sceneryHasBody);
    PURR_CHECK(p.boxHasBody);
    Box2D_Body box = {0};
    PURR_REQUIRE(find_body(39, 41, &box));
    PURR_CHECK(box.angularDamping == 0.5f);
    PURR_CHECK(p.partHasBody);
    PURR_CHECK(near2("Prober2D.partBodyPlace", t, p.partBodyPlace, 50, 0));
    PURR_CHECK(!p.partOwnBody);
    purr_world_free(&world);
}

// Another entity's body pushed by a method that asks the physics nothing (Tugger2D.Pull) is pushed in its own tick's
// step, as Unity's FixedUpdate pushes: what runs after the step (Watch) sees it moving in the tick of the push, a
// meter a second (2 at once over 2 kilograms), where a push left to the next step would be seen a tick later
PURR_TEST(identity_kept_bodies2d_run_a_push_through_a_reference_is_its_ticks)
{
    begin();
    Tugger2D g = {0};
    int t = 1;
    for (; t <= 8 && !(find_Tugger2D(&g) && g.movingAt != 0); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Tugger2D(&g) && g.pushedAt != 0 && g.movingAt != 0);
    PURR_CHECK(g.pulls == g.watches);
    if (g.movingAt != g.pushedAt) printf("    pushed in the tick Pull counts %d, seen moving in the tick Watch counts %d\n", g.pushedAt, g.movingAt);
    PURR_CHECK(g.movingAt == g.pushedAt);
    PURR_CHECK(near2("Tugger2D.moving", t, g.moving, 1, 0));
    purr_world_free(&world);
}

// Another object's GetComponent<PurrRigidbody2D>(), tested against null and stopped: the sled, which slid at 3 meters a
// second, is still from the Stopper's fifth tick; the Stopper itself has no body, so one is stopped
PURR_TEST(identity_kept_bodies2d_run_another_objects_body_from_getcomponent)
{
    begin();
    Stopper s = {0};
    Box2D_Body sled = {0};
    PURR_REQUIRE(find_body(69, 75, &sled));
    PURR_CHECK(near2("the sled's velocity", 1, sled.velocity, 3, 0));
    int t = 1;
    for (; t <= 8 && !(find_Stopper(&s) && s.ticks >= 5); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Stopper(&s) && s.ticks == 5);
    PURR_CHECK(s.stopped == 1);
    PURR_REQUIRE(find_body(69, 75, &sled));
    PURR_CHECK(near2("the sled's velocity", t, sled.velocity, 0, 0));
    const float x = sled.position.x;
    PURR_CHECK(x > 70.1f);
    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    PURR_REQUIRE(find_body(69, 75, &sled));
    PURR_CHECK(sled.position.x == x);
    PURR_REQUIRE(find_Stopper(&s));
    PURR_CHECK(s.stopped == 1);
    purr_world_free(&world);
}

// Another entity's Rigidbody2D read as the tick started (Weigher2D, `target.Previous()`): in the tick Shove gives the
// box a gravity scale of 2, Weigh, after it, reads the box as the tick began, at rest at (100, 0) with a scale of 0, and
// Measure its mass, 5, though the box leaves that tick with a scale of 2; in the next Weigh reads the 2
PURR_TEST(identity_kept_bodies2d_run_previous_is_the_ticks_start)
{
    begin();
    Weigher2D w = {0};
    int t = 1;
    for (; t <= 8 && !(find_Weigher2D(&w) && w.shovedAt != 0); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Weigher2D(&w) && w.shovedAt != 0);
    PURR_CHECK(w.shoves == w.weighs);
    PURR_CHECK(w.missing == 0);
    PURR_CHECK(w.weight == 5);
    PURR_CHECK(w.scale == 0);
    PURR_CHECK(near2("Weigher2D.before", t, w.before, 0, 0));
    PURR_CHECK(near2("Weigher2D.place", t, w.place, 100, 0));
    PURR_CHECK(w.turned == 0);
    PURR_CHECK(w.damped);
    // ...as Try does by TryGetComponent: the 2 Shove gave now, 0 as the tick started
    PURR_CHECK(w.tried == 2);
    PURR_CHECK(w.triedBefore == 0);
    Box2D_Body box = {0};
    PURR_REQUIRE(find_body(99, 101, &box));
    PURR_CHECK(box.gravityScale == 2);
    PURR_CHECK(box.linearDamping == 0.25f);
    // Shove, ordered after Find alone, is still before the step, as a FixedUpdate is before Unity's 2D physics: the box
    // fell in that tick's step, gaining 2 * 10 * 0.02 = 0.4 m/s down. After the step, it would leave the tick at rest
    if (!(box.velocity.y < -0.39f && box.velocity.y > -0.41f)) printf("    the box leaves tick %d going %.7g, not -0.4\n", t, box.velocity.y);
    PURR_CHECK(box.velocity.y < -0.39f && box.velocity.y > -0.41f);
    purr_world_tick(&world);
    PURR_REQUIRE(find_Weigher2D(&w));
    PURR_CHECK(w.scale == 2);
    PURR_CHECK(w.triedBefore == 2);
    purr_world_free(&world);
}
