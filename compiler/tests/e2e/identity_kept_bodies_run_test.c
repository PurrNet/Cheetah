// The package's PurrRigidbody kept in a field, and another entity's, in a game written in C# (compiler/csharp/tests/
// identity-kept-bodies, whose lowered Purr this is), run with the Box3D package. A field kept from the object's own
// GetComponent is the entity's own Box3D.Body; any other PurrRigidbody (a field code fills, `collider.GetComponentInParent<PurrRigidbody>()`,
// `collision.gameObject.GetComponent<PurrRigidbody>()`, `hit.transform.GetComponent<PurrRigidbody>()`, `x.GetComponent<PurrRigidbody>()`) is the entity that has the body, none for
// scenery. Every number below is worked out by hand from the C#'s comments: 50 ticks a second, no gravity.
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
FIND(Car)
FIND(Pusher)
FIND(Bumper)
FIND(Prober)
FIND(Tugger)
FIND(Weigher)
FIND(Twin)

// The body of the given mass that no class of the game's has: the crate, the block, the box
static bool find_body(const float mass, Box3D_Body *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Box3D_Body(&world, e) || purr_has_Car(&world, e) || purr_has_Pusher(&world, e) || purr_has_Bumper(&world, e)
            || purr_has_Twin(&world, e)) continue;
        const Box3D_Body body = purr_get_Box3D_Body(&world, e);
        if (body.mass != mass) continue;
        *out = body;
        return true;
    }
    return false;
}

// Whether `v` is (x, y, z) to within what a step's float arithmetic leaves, saying what it is where it isn't
static bool near3(const char *what, const int tick, const purr_float3 v, const float x, const float y, const float z)
{
    const float e = 1e-4f;
    if (fabsf(v.x - x) <= e && fabsf(v.y - y) <= e && fabsf(v.z - z) <= e) return true;
    printf("    %s at tick %d is (%.7g, %.7g, %.7g), not (%g, %g, %g)\n", what, tick, v.x, v.y, v.z, x, y, z);
    return false;
}

// Ticks until the Car has run once
static void begin(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Car c = {0};
    for (int i = 0; i < 4 && !(find_Car(&c) && c.ticks == 1); i++) purr_world_tick(&world);
}

// The field kept in Awake is the entity's own body: what it reads is what the last step left, held to 2.5 and pushed
// on by 1, and where it is after the step goes on by that speed for a fiftieth of a second
PURR_TEST(identity_kept_bodies_run_a_field_keeps_its_own_body)
{
    begin();
    Car c = {0};
    static const float moving[] = {0, 1, 2, 3, 3.5f, 3.5f, 3.5f};
    static const float place[] = {0.02f, 0.06f, 0.12f, 0.19f, 0.26f, 0.33f, 0.40f};
    for (int t = 1; t <= 7; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Car(&c) && c.ticks == t);
        PURR_CHECK(near3("Car.moving", t, c.moving, 0, 0, moving[t - 1]));
        PURR_CHECK(near3("Car.place", t, c.place, 0, 0, place[t - 1]));
    }
    purr_world_free(&world);
}

// A field code fills with what an overlap met: the crate, and not the scenery under it, which has no PurrRigidbody. Read
// through it, the crate's mass and speed; pushed through it, half a meter a second, read the tick after
PURR_TEST(identity_kept_bodies_run_a_field_names_another_body)
{
    begin();
    Pusher p = {0};
    int t = 1;
    for (; t <= 8 && !(find_Pusher(&p) && p.pushed); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Pusher(&p) && p.pushed);
    printf("    looked %d times, pushed at tick %d\n", p.looks, t);
    PURR_CHECK(p.met == 2);
    PURR_CHECK(p.bodies == 1);
    PURR_CHECK(p.weight == 4);
    PURR_CHECK(near3("Pusher.crate", t, p.crate, 0, 0, 0));
    purr_world_tick(&world);
    PURR_REQUIRE(find_Pusher(&p));
    PURR_CHECK(near3("Pusher.crate", t + 1, p.crate, 0.5f, 0, 0));
    Box3D_Body crate = {0};
    PURR_REQUIRE(find_body(4, &crate));
    PURR_CHECK(near3("the crate's velocity", t + 1, crate.velocity, 0.5f, 0, 0));
    purr_world_free(&world);
}

// The ball's first step finds the block and the scenery it starts in: `collision.gameObject.GetComponent<PurrRigidbody>()` is the block's body,
// whose mass it reads and whose damping it sets, and none for the scenery; and neither is touched again
PURR_TEST(identity_kept_bodies_run_what_touched)
{
    begin();
    Bumper b = {0};
    int t = 1;
    for (; t <= 6 && !(find_Bumper(&b) && b.bodies + b.scenery >= 2); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Bumper(&b));
    PURR_CHECK(b.bodies == 1);
    PURR_CHECK(b.scenery == 1);
    PURR_CHECK(b.bumped == 3);
    Box3D_Body block = {0};
    PURR_REQUIRE(find_body(3, &block));
    PURR_CHECK(block.linearDamping == 0.25f);
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    PURR_REQUIRE(find_Bumper(&b));
    PURR_CHECK(b.bodies == 1 && b.scenery == 1);
    purr_world_free(&world);
}

// A ray onto scenery: `hit.transform.position` is where the scenery's body is, though the build gives scenery no
// Transform, and `hit.transform.GetComponent<PurrRigidbody>()` is none. A ray onto the box: its body's mass, and its angular damping set through
// `GetComponent<PurrRigidbody>()` of the collider met. A ray onto a part: its GetComponentInParent<PurrRigidbody>() is the body it is part of,
// and its own GetComponent<PurrRigidbody>() none
PURR_TEST(identity_kept_bodies_run_what_a_ray_met)
{
    begin();
    Prober p = {0};
    int t = 1;
    for (; t <= 6 && !(find_Prober(&p) && p.onScenery && p.damped); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Prober(&p) && p.onScenery && p.damped);
    PURR_CHECK(near3("Prober.floor", t, p.floor, 30, -1, 0));
    PURR_CHECK(!p.sceneryHasBody);
    PURR_CHECK(p.boxMass == 5);
    Box3D_Body box = {0};
    PURR_REQUIRE(find_body(5, &box));
    PURR_CHECK(box.angularDamping == 0.5f);
    PURR_CHECK(p.partBodyMass == 6);
    PURR_CHECK(!p.partHasBody);
    purr_world_free(&world);
}

// Another entity's body pushed by a method that asks the physics nothing (Tugger.Pull) is pushed in its own tick's
// step, as Unity's FixedUpdate pushes: what runs after the step (Watch) sees it moving in the tick of the push, a
// meter a second (2 at once over 2 kilograms), where a push left to the next step would be seen a tick later
PURR_TEST(identity_kept_bodies_run_a_push_through_a_reference_is_its_ticks)
{
    begin();
    Tugger g = {0};
    int t = 1;
    for (; t <= 8 && !(find_Tugger(&g) && g.movingAt != 0); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Tugger(&g) && g.pushedAt != 0 && g.movingAt != 0);
    PURR_CHECK(g.pulls == g.watches);
    if (g.movingAt != g.pushedAt) printf("    pushed in the tick Pull counts %d, seen moving in the tick Watch counts %d\n", g.pushedAt, g.movingAt);
    PURR_CHECK(g.movingAt == g.pushedAt);
    PURR_CHECK(near3("Tugger.moving", t, g.moving, 1, 0, 0));
    purr_world_free(&world);
}

// A push from a method after every other one (Tugger.Lift, `[After(Stages.Tick)]`) is in its own tick's step too: it is
// before the step and after every method but those after it, so Watch, after the step, sees the
// box rising in the tick of the push. After Watch as well, the push would be seen a tick later
PURR_TEST(identity_kept_bodies_run_a_push_after_every_method_is_its_ticks)
{
    begin();
    Tugger g = {0};
    for (int t = 1; t <= 12 && !(find_Tugger(&g) && g.risingAt != 0); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Tugger(&g) && g.liftedAt != 0 && g.risingAt != 0);
    PURR_CHECK(g.lifts == g.watches);
    PURR_CHECK(g.liftedAt == g.movingAt + 1);
    if (g.risingAt != g.liftedAt) printf("    lifted in the tick Lift counts %d, seen rising in the tick Watch counts %d\n", g.liftedAt, g.risingAt);
    PURR_CHECK(g.risingAt == g.liftedAt);
    purr_world_free(&world);
}

// One's own body by two names, beside the script and by a field that names it: what a line sets by one, the next line
// reads by the other
PURR_TEST(identity_kept_bodies_run_one_body_by_two_names)
{
    begin();
    Twin twin = {0};
    for (int i = 0; i < 6 && !(find_Twin(&twin) && twin.ticks == 1); i++) purr_world_tick(&world);
    for (int t = 1; t <= 4; t++) {
        if (t > 1) purr_world_tick(&world);
        PURR_REQUIRE(find_Twin(&twin) && twin.ticks == t);
        const float speed = (float)t;
        PURR_CHECK(near3("Twin.moving", t, twin.moving, 0, speed - 1, 0));
        PURR_CHECK(near3("Twin.movingSet", t, twin.movingSet, 0, speed, 0));
        PURR_CHECK(near3("Twin.both", t, twin.both, 0, speed * 2, 0));
        PURR_CHECK(twin.mass == (t % 2 ? 2.0f : 3.0f) && twin.massSet == (t % 2 ? 3.0f : 2.0f));
    }
    purr_world_free(&world);
}

// Another entity's body read as the tick started (Weigher.Weigh, `target.Previous()`): in the tick Shove sets the box's
// velocity, Weigh, after it, reads the box as the tick began, at rest at (70, 0, 0) and 7 kilograms, though the box
// leaves that tick moving; in the next it reads, bit for bit, what the box had when that tick began
PURR_TEST(identity_kept_bodies_run_previous_is_the_ticks_start)
{
    begin();
    Weigher w = {0};
    int t = 1;
    for (; t <= 8 && !(find_Weigher(&w) && w.shovedAt != 0); t++) purr_world_tick(&world);
    PURR_REQUIRE(find_Weigher(&w) && w.shovedAt != 0);
    PURR_CHECK(w.shoves == w.weighs);
    PURR_CHECK(w.missing == 0);
    PURR_CHECK(w.weight == 7);
    PURR_CHECK(near3("Weigher.before", t, w.before, 0, 0, 0));
    PURR_CHECK(near3("Weigher.place", t, w.place, 70, 0, 0));
    PURR_CHECK(w.turned.value.x == 0 && w.turned.value.y == 0 && w.turned.value.z == 0 && w.turned.value.w == 1);
    PURR_CHECK(w.damped);
    // ...as Try does by TryGetComponent: the 3 along y Shove gave now, at rest as the tick started
    PURR_CHECK(w.tried == 3);
    PURR_CHECK(near3("Weigher.triedBefore", t, w.triedBefore, 0, 0, 0));
    PURR_CHECK(near3("Weigher.foundBefore", t, w.foundBefore, 0, 0, 0));
    PURR_CHECK(w.untried > 0);
    Box3D_Body box = {0};
    PURR_REQUIRE(find_body(7, &box));
    if (!(box.velocity.y > 2.9f)) printf("    the box leaves tick %d at (%.7g, %.7g, %.7g)\n", t, box.velocity.x, box.velocity.y, box.velocity.z);
    PURR_CHECK(box.velocity.y > 2.9f && box.velocity.y <= 3);
    PURR_CHECK(box.linearDamping == 0.25f);
    // Shove, ordered after Find alone, is still before the step, as a FixedUpdate is before Unity's physics: the box
    // moved in that tick's step, about 3 * 0.02 meters. After the step, it would leave the tick where it was
    if (!(box.position.y > 0.05f && box.position.y < 0.061f)) printf("    the box leaves tick %d at height %.7g, not 0.06\n", t, box.position.y);
    PURR_CHECK(box.position.y > 0.05f && box.position.y < 0.061f);
    const purr_float3 began = box.velocity;
    purr_world_tick(&world);
    PURR_REQUIRE(find_Weigher(&w));
    PURR_CHECK(w.before.x == began.x && w.before.y == began.y && w.before.z == began.z);
    PURR_CHECK(w.triedBefore.x == began.x && w.triedBefore.y == began.y && w.triedBefore.z == began.z);
    PURR_CHECK(w.foundBefore.x == began.x && w.foundBefore.y == began.y && w.foundBefore.z == began.z);
    purr_world_free(&world);
}
