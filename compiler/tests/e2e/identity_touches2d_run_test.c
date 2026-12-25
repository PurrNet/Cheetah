// Unity's 2D collision and trigger messages in a game written in C# (compiler/csharp/tests/identity-touches2d, whose
// lowered Purr this is), run with the Box2D package: a crate dropped onto the floor hears OnCollisionEnter2D once,
// with what Unity hands it (how fast the floor came at it, where they touch, the way the floor pushes it, what it
// landed on and where that is), and never OnCollisionExit2D; a ball falls through a coin's trigger, which hears
// OnTriggerEnter2D and OnTriggerExit2D once each, as the ball hears OnTriggerEnter2D, before it lands and hears
// OnCollisionEnter2D, which a touch of the trigger never sent it; a bell's [On<T>, Local] OnCollisionEnter2D hears its
// landing at this machine's frame. The package's gravity is 10 meters a second each second. identity_touches2d_run_test.c,
// in 2D.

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
FIND(Crate)
FIND(Coin)
FIND(Ball)
FIND(Floor)

static bool same(const char *what, const int v, const int x)
{
    if (v == x) return true;
    printf("    %s is %d, not %d\n", what, v, x);
    return false;
}

static bool within(const char *what, const float v, const float low, const float high)
{
    if (v >= low && v <= high) return true;
    printf("    %s is %.7g, not between %g and %g\n", what, v, low, high);
    return false;
}

// Three seconds: the crate lands in its 36th tick or so, the ball in its 44th, and both are at rest long before the end
static void play(void)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 150; i++) purr_world_tick(&world);
}

// Each message once a touch: the crate's landing and the pebble's on it, never a parting (nothing leaves it), and the
// floor's Floor counted on through the Collision2D's `gameObject` once, as the crate landed
PURR_TEST(identity_touches2d_run_collision_heard_once)
{
    play();
    Crate c = {0};
    Floor f = {0};
    PURR_REQUIRE(find_Crate(&c));
    PURR_REQUIRE(find_Floor(&f));
    PURR_CHECK(same("Crate.landings", c.landings, 2));
    PURR_CHECK(same("Crate.parted", c.parted, 0));
    PURR_CHECK(c.onFloor);
    PURR_CHECK(same("Floor.landed", f.landed, 1));
    purr_world_free(&world);
}

// The pebble on the crate's top, as the crate rests on the floor: its Collision2D has the pebble's one point, which
// pushes the crate down, and none of the two the crate has with the floor
PURR_TEST(identity_touches2d_run_contacts_of_the_pair)
{
    play();
    Crate c = {0};
    PURR_REQUIRE(find_Crate(&c));
    PURR_CHECK(same("Crate.struck", c.struck, 1));
    PURR_CHECK(within("Crate.strikeNormal.y", c.strikeNormal.y, -1.001f, -0.999f));
    purr_world_free(&world);
}

// Where the crate and the floor touch as the step that met them left them: on the floor's top (a crate that came at
// 7 meters a second is within a step's travel of it), each point's normal from the floor towards the crate, a push up
// (the impulse that stopped it), the crate's own collider in each point as Unity 2D's `otherCollider` and the floor's
// as its `collider`; where the floor is, read of its body (it has no Transform); and the touch on, as Unity's is where
// no effector turned it off
PURR_TEST(identity_touches2d_run_contacts)
{
    play();
    Crate c = {0};
    PURR_REQUIRE(find_Crate(&c));
    printf("    the crate landed with %d points, normal (%g %g), the lowest at %g, a push of %g, the floor at (%g %g)\n", (int)c.points,
           (double)c.normal.x, (double)c.normal.y, (double)c.lowest, (double)c.push, (double)c.floorAt.x, (double)c.floorAt.y);
    PURR_CHECK(c.points >= 1 && c.points <= 2);
    PURR_CHECK(within("Crate.normal.y", c.normal.y, 0.999f, 1.001f));
    PURR_CHECK(within("Crate.normal.x", c.normal.x, -0.001f, 0.001f));
    PURR_CHECK(within("Crate.lowest", c.lowest, -0.15f, 0.15f));
    PURR_CHECK(c.push > 0);
    PURR_CHECK(c.ownCollider && c.floorCollider);
    PURR_CHECK(within("Crate.floorAt.x", c.floorAt.x, 0, 0) && within("Crate.floorAt.y", c.floorAt.y, -0.5f, -0.5f));
    PURR_CHECK(c.touchOn);
    purr_world_free(&world);
}

// How fast the floor came at what landed on it, as the tick began: up, as fast as each fell (the crate's bottom
// 2.5 meters, sqrt(2 * 10 * 2.5) = 7.07 meters a second at the floor; the ball's 3.75, 8.66), give or take what a
// tick's fall adds (0.2 meters a second at 50 ticks a second), and nothing like the none it has once the step stopped
// it. The ball's is read in a method it hands the Collision2D to
PURR_TEST(identity_touches2d_run_relative_velocity)
{
    play();
    Crate c = {0};
    Ball b = {0};
    PURR_REQUIRE(find_Crate(&c));
    PURR_REQUIRE(find_Ball(&b));
    printf("    the floor came at the crate at (%g %g), at the ball at %g up\n", (double)c.came.x, (double)c.came.y, (double)b.rise);
    PURR_CHECK(within("Crate.came.y", c.came.y, 6.85f, 7.3f));
    PURR_CHECK(within("Crate.came.x", c.came.x, -0.001f, 0.001f));
    PURR_CHECK(within("Crate.speed", c.speed, c.came.y - 0.001f, c.came.y + 0.001f));
    PURR_CHECK(within("Ball.rise", b.rise, 8.45f, 8.9f));
    purr_world_free(&world);
}

// The ball through the coin's trigger: the coin hears it come in once, with the ball's collider (its tag, its class),
// and go once; the ball hears the coin's trigger once, and the floor once, which the trigger's touch was not, where a
// ball touches a floor at one point (counted up to its contactCount)
PURR_TEST(identity_touches2d_run_trigger)
{
    play();
    Coin c = {0};
    Ball b = {0};
    PURR_REQUIRE(find_Coin(&c));
    PURR_REQUIRE(find_Ball(&b));
    PURR_CHECK(same("Coin.entered", c.entered, 1));
    PURR_CHECK(same("Coin.left", c.left, 1));
    PURR_CHECK(same("Coin.byPlayer", c.byPlayer, 1));
    PURR_CHECK(c.byBall);
    PURR_CHECK(same("Ball.triggers", b.triggers, 1));
    PURR_CHECK(same("Ball.coins", b.coins, 1));
    PURR_CHECK(same("Ball.landings", b.landings, 1));
    PURR_CHECK(same("Ball.points", b.points, 1));
    purr_world_free(&world);
}

// The bell's OnCollisionEnter2D, marked [On<T>, Local]: heard at this machine's frames, from the events of the ticks
// before each, it rings once as it lands, in this machine's own state
PURR_TEST(identity_touches2d_run_local)
{
    static purr_local local;
    static purr_views views;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 50.0f);
    purr_local_init(&local);
    for (int i = 0; i < 150; i++) {
        purr_world_tick_events(&world, NULL, &events);
        if (i % 2 == 0) continue; // A frame each second tick
        purr_local_events(&local, &events);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    }
    bool found = false;
    for (uint32_t i = 0; i < world.entities.next_unused && !found; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Bell(&world, e)) continue;
        found = true;
        PURR_CHECK(same("Bell's rings", purr_get_Bell_local(&local, e).rings, 1));
    }
    PURR_CHECK(found);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}
