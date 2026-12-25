// Bodies that code puts to sleep and wakes, and what `asleep` reads
// (sleep.purr): a crate at rest and one on its way, what goes to sleep with a
// body, bodies spawned asleep, and all of it through what a match does to a
// world.
//
// Every image that's written as what changed of the last one is compared with
// the image written whole (b2t_check), as in the package's other tests:
// putting a body to sleep and waking one are calls an image in parts follows.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sleeping.h"
#include "purr/math.h"
#include "purr/net.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);
void b2t_images(int32_t *whole, int32_t *in_parts);
int32_t b2t_restores(void);

#define DT (1.0f / 60.0f)

static purr_world a;
static purr_world b;
static purr_world kept;

static void start(purr_world *w, const Case which)
{
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(w, DT);
    w->Nap.which = which;
}

static void tick(purr_world *w, const int ticks)
{
    for (int i = 0; i < ticks; i++) purr_world_tick(w);
}

// The entity a case marked with this number
static purr_entity marked(const purr_world *w, const int index)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Mark(w, e) && purr_get_Mark(w, e).index == index) return e;
    }
    return (purr_entity){0};
}

static Box2D_Body body(const purr_world *w, const int index)
{
    return purr_get_Box2D_Body(w, marked(w, index));
}

// What a system of a game's writes into a body after the step: the next
// tick's step has it
static void put(purr_world *w, const int index, const Box2D_Body value)
{
    purr_set_Box2D_Body(w, marked(w, index), value);
}

static void lull(purr_world *w, const int index, const bool asleep)
{
    Box2D_Body value = body(w, index);
    value.asleep = asleep;
    put(w, index, value);
}

static bool same(const purr_float2 at, const purr_float2 as)
{
    return at.x == as.x && at.y == as.y;
}

static bool still(const Box2D_Body value)
{
    return value.velocity.x == 0.0f && value.velocity.y == 0.0f && value.spin == 0.0f;
}

// Ticks until a tick steps nothing, and whether one came within `most`
static bool rests(purr_world *w, const int most)
{
    for (int i = 0; i < most; i++) {
        purr_world_tick(w);
        if (!w->Box2D_Physics.moved) return true;
    }
    return false;
}

// A world at rest that nothing is done to: no tick steps it, so its state is
// the one it was at
static bool stays(purr_world *w)
{
    const int64_t stamp = w->Box2D_Physics.stamp;
    bool as_it_was = true;
    for (int i = 0; i < 60; i++) {
        purr_world_tick(w);
        as_it_was = as_it_was && !w->Box2D_Physics.moved && w->Box2D_Physics.stamp == stamp;
    }
    return as_it_was;
}

static void throw_ball(purr_world *w, const float x, const float y, const float dx, const float dy)
{
    w->Nap.throws = true;
    w->Nap.from = purr_f2(x, y);
    w->Nap.speed = purr_f2(dx, dy);
}

// Ticks until the body is awake, and whether it was within `most`
static bool wakes(purr_world *w, const int index, const int most)
{
    for (int i = 0; i < most; i++) {
        purr_world_tick(w);
        if (!body(w, index).asleep) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// A crate at rest

PURR_TEST(box2d_a_resting_crate_put_to_sleep_costs_nothing)
{
    start(&a, Case_Rest);
    tick(&a, 12); // On the floor, and not yet asleep: Box2D waits half a second for that
    Box2D_Body crate = body(&a, 0);
    PURR_CHECK(!crate.asleep && !body(&a, 1).asleep);
    const purr_float2 at = crate.position;
    lull(&a, 0, true);
    purr_world_tick(&a);
    crate = body(&a, 0);
    PURR_CHECK(crate.asleep && same(crate.position, at) && still(crate));
    PURR_CHECK(!body(&a, 1).asleep);

    PURR_REQUIRE(rests(&a, 120));
    PURR_CHECK(body(&a, 0).asleep && body(&a, 1).asleep && still(body(&a, 1)));
    PURR_CHECK(stays(&a));
    PURR_CHECK(same(body(&a, 0).position, at));

    const int64_t stamp = a.Box2D_Physics.stamp;
    lull(&a, 0, false);
    purr_world_tick(&a);
    PURR_CHECK(a.Box2D_Physics.moved && a.Box2D_Physics.stamp != stamp);
    PURR_CHECK(!body(&a, 0).asleep && body(&a, 1).asleep);
    PURR_REQUIRE(rests(&a, 120));
    PURR_CHECK(body(&a, 0).asleep);

    throw_ball(&a, 5.0f, 6.0f, 0.0f, -12.0f);
    PURR_REQUIRE(wakes(&a, 1, 120));
    PURR_CHECK(body(&a, 0).asleep); // And not the first, which it never touched

    crate = body(&a, 0);
    crate.type = Box2D_BodyType_Static;
    put(&a, 0, crate);
    purr_world_tick(&a);
    PURR_CHECK(!body(&a, 0).asleep);
    purr_world_free(&a);
}

// A world whose bodies don't fall asleep by themselves: one that code puts to
// sleep sleeps all the same.
PURR_TEST(box2d_sleeps_a_body_where_none_falls_asleep)
{
    start(&a, Case_Rest);
    a.Box2D_Physics.sleeping = false;
    tick(&a, 150);
    PURR_CHECK(!body(&a, 0).asleep && !body(&a, 1).asleep && a.Box2D_Physics.moved); // At rest for two seconds, and awake
    const purr_float2 at = body(&a, 0).position;
    lull(&a, 0, true);
    tick(&a, 90);
    PURR_CHECK(body(&a, 0).asleep && same(body(&a, 0).position, at) && !body(&a, 1).asleep);
    throw_ball(&a, 0.0f, 6.0f, 0.0f, -12.0f);
    PURR_REQUIRE(wakes(&a, 0, 120));
    tick(&a, 120);
    PURR_CHECK(!body(&a, 0).asleep); // ...and doesn't fall asleep again
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// A crate on its way

PURR_TEST(box2d_a_moving_body_put_to_sleep_stops_where_it_is)
{
    start(&a, Case_Flight);
    tick(&a, 12);
    Box2D_Body crate = body(&a, 0);
    PURR_CHECK(!crate.asleep && crate.velocity.x == 2.0f && crate.velocity.y < -1.0f && crate.position.y > 4.0f);
    const purr_float2 at = crate.position;
    const float falling = crate.velocity.y;
    lull(&a, 0, true);
    purr_world_tick(&a);
    crate = body(&a, 0);
    printf("    a crate falling at %g, put to sleep at a height of %g: a tick later it's at %g, going at %g\n", (double)falling, (double)at.y,
           (double)crate.position.y, (double)crate.velocity.y);
    PURR_CHECK(crate.asleep && same(crate.position, at) && still(crate));
    PURR_CHECK(stays(&a)); // It's all there was to step
    PURR_CHECK(same(body(&a, 0).position, at));

    throw_ball(&a, at.x - 6.0f, at.y, 12.0f, 0.0f);
    PURR_REQUIRE(wakes(&a, 0, 120));
    tick(&a, 20);
    crate = body(&a, 0);
    PURR_CHECK(!crate.asleep && crate.position.y < at.y - 0.3f && crate.velocity.y < -1.0f);

    crate.position = purr_f2(7.0f, 7.0f);
    crate.asleep = true;
    put(&a, 0, crate);
    purr_world_tick(&a);
    crate = body(&a, 0);
    PURR_CHECK(crate.asleep && crate.position.x == 7.0f && crate.position.y == 7.0f && still(crate));
    PURR_REQUIRE(rests(&a, 1200)); // Once the ball has gone
    PURR_CHECK(stays(&a));

    lull(&a, 0, false);
    tick(&a, 20);
    crate = body(&a, 0);
    PURR_CHECK(!crate.asleep && crate.position.x == 7.0f && crate.position.y < 6.6f);

    PURR_REQUIRE(rests(&a, 600));
    crate = body(&a, 0);
    PURR_CHECK(crate.asleep && crate.position.y < 0.6f);
    crate.position.y = 3.0f;
    put(&a, 0, crate);
    purr_world_tick(&a);
    PURR_CHECK(!body(&a, 0).asleep);
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// What goes to sleep with a body, and wakes with it

PURR_TEST(box2d_sleep_takes_what_a_body_touches)
{
    start(&a, Case_Plank);
    tick(&a, 8);
    Box2D_Body slider = body(&a, 1);
    PURR_CHECK(slider.velocity.x > 2.0f && !slider.asleep && !body(&a, 0).asleep);
    const purr_float2 at = slider.position;
    const float sliding = slider.velocity.x;
    lull(&a, 0, true);
    purr_world_tick(&a);
    slider = body(&a, 1);
    printf("    a crate sliding at %g along a plank that's put to sleep: a tick later it's going at %g, at %g where it was at %g\n",
           (double)sliding, (double)slider.velocity.x, (double)slider.position.x, (double)at.x);
    PURR_CHECK(body(&a, 0).asleep && slider.asleep && same(slider.position, at) && still(slider));
    PURR_CHECK(!body(&a, 2).asleep && !body(&a, 3).asleep);

    const Box2D_Body lift = body(&a, 2);
    PURR_CHECK(still(lift));
    lull(&a, 3, true);
    purr_world_tick(&a);
    PURR_CHECK(body(&a, 3).asleep && body(&a, 2).asleep && same(body(&a, 2).position, lift.position));
    PURR_CHECK(stays(&a)); // All four are asleep

    lull(&a, 2, false);
    purr_world_tick(&a);
    PURR_CHECK(!body(&a, 2).asleep && !body(&a, 3).asleep && body(&a, 0).asleep && body(&a, 1).asleep);

    lull(&a, 0, false);
    tick(&a, 3);
    PURR_CHECK(!body(&a, 0).asleep && !body(&a, 1).asleep);
    Box2D_Body plank = body(&a, 0);
    slider = body(&a, 1);
    plank.asleep = true;
    slider.impulse = purr_f2(1.0f, 2.0f);
    put(&a, 0, plank);
    put(&a, 1, slider);
    purr_world_tick(&a);
    PURR_CHECK(body(&a, 0).asleep && body(&a, 1).asleep && still(body(&a, 1)) && body(&a, 1).impulse.y == 0.0f);
    lull(&a, 1, false);
    tick(&a, 3);
    PURR_CHECK(!body(&a, 0).asleep && !body(&a, 1).asleep);
    plank = body(&a, 0);
    slider = body(&a, 1);
    slider.asleep = true;
    plank.impulse = purr_f2(1.0f, 2.0f);
    put(&a, 0, plank);
    put(&a, 1, slider);
    purr_world_tick(&a);
    PURR_CHECK(body(&a, 0).asleep && body(&a, 1).asleep && still(body(&a, 0)) && body(&a, 0).impulse.y == 0.0f);

    slider = body(&a, 1);
    throw_ball(&a, slider.position.x, slider.position.y + 6.0f, 0.0f, -12.0f);
    PURR_REQUIRE(wakes(&a, 1, 120));
    PURR_CHECK(!body(&a, 0).asleep);
    purr_world_free(&a);
}

PURR_TEST(box2d_a_stack_goes_to_sleep_from_its_bottom)
{
    start(&a, Case_Stack);
    tick(&a, 15);
    for (int i = 0; i < 7; i++) PURR_CHECK(!body(&a, i).asleep);
    lull(&a, 0, true);
    purr_world_tick(&a);
    for (int i = 0; i < 5; i++) PURR_CHECK(body(&a, i).asleep && still(body(&a, i)));
    PURR_CHECK(!body(&a, 5).asleep && body(&a, 5).velocity.y < -1.0f && !body(&a, 6).asleep);
    const float top = body(&a, 4).position.y;

    int landed = 0;
    for (int i = 1; i < 200 && !landed; i++) {
        purr_world_tick(&a);
        if (!body(&a, 4).asleep) landed = i;
    }
    printf("    a stack put to sleep from its bottom crate wakes %d ticks later, when a crate lands on it\n", landed);
    PURR_REQUIRE(landed);
    purr_world_tick(&a);
    for (int i = 0; i < 5; i++) PURR_CHECK(!body(&a, i).asleep);
    PURR_CHECK(purr_abs_f(body(&a, 4).position.y - top) < 0.2f); // It stood where it slept

    PURR_REQUIRE(rests(&a, 900));
    for (int i = 0; i < 7; i++) PURR_CHECK(body(&a, i).asleep);
    PURR_CHECK(stays(&a));
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// Spawned asleep

// New bodies reach Box2D in the second tick, after Arrange's spawns were played back. Changing the
// world's settings in that tick must not override the sleep they were spawned with.
static void spawns_asleep_through_world_wake(const bool sleeping, const purr_float2 gravity)
{
    start(&a, Case_Spawned);
    purr_world_tick(&a);
    PURR_REQUIRE(body(&a, 0).id == 0);
    a.Box2D_Physics.sleeping = sleeping;
    a.Box2D_Physics.gravity = gravity;
    Box2D_Body lift = body(&a, 3);
    lift.asleep = true; // Keep the whole world at rest, including its otherwise moving lift
    put(&a, 3, lift);
    purr_world_tick(&a);

    PURR_CHECK(body(&a, 0).asleep && same(body(&a, 0).position, purr_f2(0.0f, 5.0f)) && still(body(&a, 0)));
    const Box2D_Body pushed = body(&a, 1);
    PURR_CHECK(pushed.asleep && same(pushed.position, purr_f2(3.0f, 5.0f)) && still(pushed));
    PURR_CHECK(pushed.impulse.x == 0.0f && pushed.impulse.y == 0.0f);
    PURR_CHECK(!body(&a, 2).asleep);
    PURR_CHECK(body(&a, 3).asleep && same(body(&a, 3).position, lift.position) && still(body(&a, 3)));
    for (int i = 0; i < 3; i++) {
        const Box2D_Body crate = body(&a, 4 + i);
        PURR_CHECK(crate.asleep && same(crate.position, purr_f2(-12.0f, 0.5f + (float)i)) && still(crate));
    }
    PURR_CHECK(stays(&a)); // No steps or stamp changes while these bodies remain asleep

    const int64_t stamp = a.Box2D_Physics.stamp;
    lull(&a, 0, false);
    tick(&a, 10);
    const Box2D_Body woke = body(&a, 0);
    PURR_CHECK(!woke.asleep && woke.velocity.y * gravity.y > 0.0f);
    PURR_CHECK((woke.position.y - 5.0f) * gravity.y > 0.0f);
    PURR_CHECK(a.Box2D_Physics.moved && a.Box2D_Physics.stamp != stamp);
    PURR_CHECK(body(&a, 1).asleep && same(body(&a, 1).position, purr_f2(3.0f, 5.0f)));
    PURR_CHECK(a.Box2D_Physics.sleeping == sleeping);
    purr_world_free(&a);
}

PURR_TEST(box2d_spawns_asleep_when_automatic_sleeping_turns_off)
{
    spawns_asleep_through_world_wake(false, purr_f2(0.0f, -10.0f));
    spawns_asleep_through_world_wake(false, purr_f2(0.0f, 10.0f));
}

PURR_TEST(box2d_spawns_asleep_when_gravity_changes)
{
    spawns_asleep_through_world_wake(true, purr_f2(0.0f, 10.0f));
}

PURR_TEST(box2d_spawns_a_body_asleep)
{
    start(&a, Case_Spawned);
    tick(&a, 3);
    Box2D_Body hung = body(&a, 0);
    Box2D_Body pushed = body(&a, 1);
    PURR_CHECK(hung.asleep && hung.position.x == 0.0f && hung.position.y == 5.0f && still(hung));
    PURR_CHECK(pushed.asleep && pushed.position.x == 3.0f && pushed.position.y == 5.0f && still(pushed));
    PURR_CHECK(pushed.impulse.x == 0.0f && pushed.impulse.y == 0.0f);
    PURR_CHECK(!body(&a, 2).asleep); // A static body is neither
    Box2D_Body lift = body(&a, 3);
    PURR_CHECK(!lift.asleep && lift.velocity.x == 1.0f);
    tick(&a, 40);
    PURR_CHECK(body(&a, 0).position.y == 5.0f && body(&a, 1).position.y == 5.0f);
    PURR_CHECK(a.Box2D_Physics.moved); // The lift is going

    lift = body(&a, 3);
    lull(&a, 3, true);
    purr_world_tick(&a);
    PURR_CHECK(body(&a, 3).asleep && still(body(&a, 3)) && same(body(&a, 3).position, lift.position));
    PURR_CHECK(stays(&a));

    const int64_t stamp = a.Box2D_Physics.stamp;
    lull(&a, 2, true);
    purr_world_tick(&a);
    PURR_CHECK(!body(&a, 2).asleep && !a.Box2D_Physics.moved && a.Box2D_Physics.stamp == stamp);

    lift = body(&a, 3);
    lift.velocity = purr_f2(1.0f, 0.0f);
    put(&a, 3, lift);
    tick(&a, 10);
    PURR_CHECK(!body(&a, 3).asleep && body(&a, 3).position.x > lift.position.x + 0.1f);
    PURR_CHECK(body(&a, 0).asleep && body(&a, 1).asleep);

    throw_ball(&a, -6.0f, 5.0f, 12.0f, 0.0f);
    PURR_REQUIRE(wakes(&a, 0, 120));
    tick(&a, 20);
    PURR_CHECK(body(&a, 0).position.y < 4.7f && body(&a, 1).asleep && body(&a, 1).position.y == 5.0f);

    PURR_CHECK(body(&a, 4).asleep && body(&a, 5).asleep && body(&a, 6).asleep && body(&a, 6).position.y == 2.5f);
    throw_ball(&a, -18.0f, 0.5f, 12.0f, 0.0f);
    int woke[3] = {0, 0, 0};
    for (int i = 1; i < 120 && !woke[2]; i++) {
        purr_world_tick(&a);
        for (int k = 0; k < 3; k++) {
            if (!woke[k] && !body(&a, 4 + k).asleep) woke[k] = i;
        }
    }
    printf("    of three crates spawned asleep on each other, the bottom one wakes when a ball hits it, the next %d ticks later, the top one %d\n",
           woke[1] - woke[0], woke[2] - woke[0]);
    PURR_CHECK(woke[0] && woke[1] >= woke[0] && woke[2] >= woke[1] && woke[2] - woke[0] <= 6);
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// Gravity

PURR_TEST(box2d_gravity_wakes_what_sleeps_and_not_what_is_put_to_sleep_with_it)
{
    start(&a, Case_Rest);
    tick(&a, 12);
    lull(&a, 1, true);
    purr_world_tick(&a);
    PURR_CHECK(body(&a, 1).asleep);
    a.Box2D_Physics.gravity = purr_f2(0.0f, 10.0f);
    tick(&a, 10);
    PURR_CHECK(!body(&a, 0).asleep && !body(&a, 1).asleep && body(&a, 1).velocity.y > 1.0f);
    const purr_float2 at = body(&a, 0).position;
    a.Box2D_Physics.gravity = purr_f2(0.0f, -10.0f);
    lull(&a, 0, true);
    purr_world_tick(&a);
    PURR_CHECK(body(&a, 0).asleep && same(body(&a, 0).position, at) && still(body(&a, 0)));
    PURR_CHECK(!body(&a, 1).asleep);
    tick(&a, 19);
    PURR_CHECK(same(body(&a, 0).position, at) && body(&a, 1).velocity.y < -1.0f); // It hangs, and the other is on its way down
    purr_world_free(&a);
}

PURR_TEST(box2d_gravity_wakes_manual_sleep_when_automatic_sleeping_is_off)
{
    start(&a, Case_Flight);
    a.Box2D_Physics.sleeping = false;
    tick(&a, 12);
    lull(&a, 0, true);
    purr_world_tick(&a);
    const purr_float2 at = body(&a, 0).position;
    PURR_CHECK(body(&a, 0).asleep && still(body(&a, 0)));
    PURR_CHECK(stays(&a)); // Manual sleep still leaves a world that nothing steps

    a.Box2D_Physics.gravity = purr_f2(0.0f, 10.0f);
    tick(&a, 10);
    PURR_CHECK(!body(&a, 0).asleep && body(&a, 0).velocity.y > 1.0f && body(&a, 0).position.y > at.y);
    PURR_CHECK(!a.Box2D_Physics.sleeping);

    const purr_float2 above = body(&a, 0).position;
    a.Box2D_Physics.gravity = purr_f2(0.0f, -10.0f);
    lull(&a, 0, true);
    purr_world_tick(&a);
    PURR_CHECK(body(&a, 0).asleep && same(body(&a, 0).position, above) && still(body(&a, 0)));
    PURR_CHECK(stays(&a));

    lull(&a, 0, false);
    tick(&a, 180);
    PURR_CHECK(body(&a, 0).position.y < 0.6f && !body(&a, 0).asleep && a.Box2D_Physics.moved);
    PURR_CHECK(!a.Box2D_Physics.sleeping);
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// All of it is the match's

// The scripted match after its ticks, on every platform and in every
// configuration: whether a body is asleep is in its component and in Box2D's
// image.
#define SCRIPT_HASH UINT64_C(0xd714d63e57990a8a)
#define SCRIPT_IMAGES_HASH UINT64_C(0x9f30066b5eff183a)

enum { SCRIPT_TICKS = 320, KEPT_AT = 95 };

// What the script has done by each of these ticks
static void look(const purr_world *w, const int ticks)
{
    if (ticks == 22) {
        for (int i = 0; i < 5; i++) PURR_CHECK(body(w, i).asleep); // The stack, from its bottom
        PURR_CHECK(!body(w, 5).asleep);
    }
    if (ticks == 56) PURR_CHECK(body(w, 0).asleep && body(w, 4).asleep); // Again, after the crate landed on it
    if (ticks == 66) PURR_CHECK(!body(w, 0).asleep && !body(w, 4).asleep); // Woken from its middle
    if (ticks == 82) PURR_CHECK(body(w, 1).asleep && body(w, 4).asleep && still(body(w, 4))); // Asleep, though one was pushed
    if (ticks == 110) {
        const Box2D_Body aside = body(w, 6);
        PURR_CHECK(aside.asleep && aside.position.x == 12.0f && aside.position.y == 6.0f);
    }
    if (ticks == 128) PURR_CHECK(body(w, 7).asleep && still(body(w, 7)) && body(w, 8).asleep);
    if (ticks == 160) {
        const Box2D_Body late = body(w, 9);
        PURR_CHECK(late.asleep && late.position.x == -10.0f && late.position.y == 4.0f);
    }
    if (ticks == 180) PURR_CHECK(!body(w, 7).asleep && body(w, 7).velocity.x == -0.5f && !body(w, 8).asleep);
    if (ticks == 215) PURR_CHECK(!body(w, 6).asleep && body(w, 6).position.y < 5.8f);
    if (ticks == 229) PURR_CHECK(body(w, 3).asleep && !body(w, 6).asleep);
    if (ticks == 236) PURR_CHECK(body(w, 6).asleep && still(body(w, 6)) && !body(w, 3).asleep && !body(w, 7).asleep);
    if (ticks == 300) PURR_CHECK(!body(w, 6).asleep);
}

// The scripted match, with every tick's hash. With `again`, C's world is made
// from the match's image before every tick.
static void play(purr_world *w, uint64_t *hashes, const bool again, purr_world *at_kept)
{
    start(w, Case_Script);
    for (int i = 0; i < SCRIPT_TICKS; i++) {
        if (again) b2t_forget();
        purr_world_tick(w);
        hashes[i] = purr_world_hash(w);
        if (!again) look(w, i + 1);
        if (i + 1 == KEPT_AT && at_kept) purr_world_copy(at_kept, w);
    }
}

PURR_TEST(box2d_sleep_is_the_matchs)
{
    static uint64_t went[SCRIPT_TICKS];
    int32_t whole;
    int32_t parts_before;
    int32_t parts_after;
    b2t_images(&whole, &parts_before);
    play(&a, went, false, &kept);
    b2t_images(&whole, &parts_after);
    uint64_t images = 0;
    for (int i = 0; i < SCRIPT_TICKS; i++) images = purr_hash_more(images, &went[i], sizeof went[i]);
    printf("    the world's hash is %016llx, and its %d images' %016llx; %d of them were written in parts\n",
           (unsigned long long)went[SCRIPT_TICKS - 1], (int)SCRIPT_TICKS, (unsigned long long)purr_hash_end(images),
           (int)(parts_after - parts_before));
    PURR_CHECK(went[SCRIPT_TICKS - 1] == SCRIPT_HASH);
    PURR_CHECK(purr_hash_end(images) == SCRIPT_IMAGES_HASH);
    PURR_CHECK(parts_after - parts_before > SCRIPT_TICKS / 2);

    const int32_t before = b2t_restores();
    for (int round = 0; round < 3; round++) {
        purr_world_copy(&b, &kept);
        for (int i = KEPT_AT; i < SCRIPT_TICKS; i++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
    }
    PURR_CHECK(b2t_restores() - before >= 3);

    const uint32_t size = purr_world_pack(&kept, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(purr_world_pack(&kept, bytes, size) == size);
    b2t_forget();
    PURR_REQUIRE(purr_world_unpack(&b, bytes, size));
    free(bytes);
    for (int i = KEPT_AT; i < SCRIPT_TICKS; i++) {
        purr_world_tick(&b);
        PURR_REQUIRE(purr_world_hash(&b) == went[i]);
    }

    static uint64_t again[SCRIPT_TICKS];
    const int32_t restores = b2t_restores();
    play(&b, again, true, NULL);
    PURR_CHECK(b2t_restores() - restores == SCRIPT_TICKS - 1); // All but the first, which has no image to make it from
    for (int i = 0; i < SCRIPT_TICKS; i++) {
        if (again[i] != went[i]) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(again[i] == went[i]);
    }
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&kept);
    b2t_check(false, false);
}
