// The package's PurrRigidbody2D.MovePosition, MoveRotation and MovePositionAndRotation from simulated code, in a game written in
// C# (compiler/csharp/tests/identity-moves2d, whose lowered Purr this is), run with the Box2D package as Unity's 2D sends
// a body: a kinematic body sent along is where it was sent after each step, to the bit, with the speed it had, and what
// rides it went with it; a dynamic one sent up is there less what gravity pulled it in the step, with the speed it had;
// a MovePosition and a MoveRotation in one tick are one target, and MovePositionAndRotation both. Every number below is
// worked out by hand from the C#'s comments: 50 ticks a second.

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The entity that has the component `type`, and none where none has
#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Platform)
FIND(Crate)
FIND(Hopper)
FIND(Turner)

static Box2D_Body body(const purr_entity e)
{
    return purr_get_Box2D_Body(&world, e);
}

static bool same(const float a, const float b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

// Going at (vx, vy) with no spin, to the bit, by its component, and its target spent
static bool going(const char *what, const purr_entity e, const float vx, const float vy)
{
    const Box2D_Body b = body(e);
    const bool speed = same(b.velocity.x, vx) && same(b.velocity.y, vy) && b.spin == 0;
    const bool spent = !purr_get_Box2D_Target(&world, e).moves && !purr_get_Box2D_Target(&world, e).turns;
    if (!speed || !spent)
        printf("    the %s's velocity is (%.9g, %.9g), its spin %g, its target %s; (%.9g, %.9g) wanted\n", what, (double)b.velocity.x,
               (double)b.velocity.y, (double)b.spin, spent ? "spent" : "still set", (double)vx, (double)vy);
    return speed && spent;
}

// The Platform sent 5 cm along x a tick from its tenth to its sixty-ninth: after each of those ticks it's 5 cm on from
// where the last left it, to the bit, and still, as its code reads it; the crate went with it, on it. Then it stays
PURR_TEST(identity_moves2d_run_a_platform_carries_what_rides_it)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Platform(&world, find_Platform()) && purr_has_Crate(&world, find_Crate()));
    while (purr_get_Platform(&world, find_Platform()).ticks < 9) purr_world_tick(&world);
    PURR_CHECK(body(find_Platform()).position.x == -8.0f);
    for (int tick = 10; tick < 70; tick++) {
        const float was = body(find_Platform()).position.x;
        const float x = was + 0.05f;
        while (purr_get_Platform(&world, find_Platform()).ticks < tick) purr_world_tick(&world);
        const Box2D_Body b = body(find_Platform());
        if (b.position.x != x) printf("    tick %d: the platform is at %.9g, not %.9g\n", tick, (double)b.position.x, (double)x);
        PURR_REQUIRE(b.position.x == x && b.position.y == 1.0f && b.angle == 0.0f);
        PURR_REQUIRE(going("platform", find_Platform(), 0, 0));
        // What its code read this tick, before it sent it: where the last tick left it, still
        const Platform p = purr_get_Platform(&world, find_Platform());
        PURR_REQUIRE(p.place.x == was);
        PURR_REQUIRE(p.speed.x == 0 && p.speed.y == 0);
    }
    const float at = body(find_Platform()).position.x;
    const Box2D_Body crate = body(find_Crate());
    printf("    the platform stopped at %.4f, the crate on it at (%.4f, %.4f)\n", (double)at, (double)crate.position.x,
           (double)crate.position.y);
    PURR_CHECK(at > -5.01f && at < -4.99f);
    PURR_CHECK(crate.position.x > at - 0.5f); // Taken along: put there a tick at a time, it would have stayed at -8
    PURR_CHECK(crate.position.y > 1.2f);      // ...on it
    while (purr_get_Platform(&world, find_Platform()).ticks < 90) purr_world_tick(&world);
    PURR_CHECK(body(find_Platform()).position.x == at && going("platform", find_Platform(), 0, 0));
    purr_world_free(&world);
}

// The Hopper, falling, sent a meter up on its twentieth tick: there less what gravity pulled it in that step (Box2D's
// four substeps: 10 m/s² by 0.02 s squared by 5/8, 2.5 mm), and falling as fast as before. The Turner, going along x,
// sent a meter up and turned a quarter on its thirtieth by two calls: both, not further along x, and going along x
// again; and on its fortieth back where it started, turned back, by MovePositionAndRotation
PURR_TEST(identity_moves2d_run_sent_up_and_turned)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    while (purr_get_Hopper(&world, find_Hopper()).ticks < 19) purr_world_tick(&world);
    const Box2D_Body falling = body(find_Hopper());
    purr_world_tick(&world);
    const Box2D_Body hopper = body(find_Hopper());
    const float to = falling.position.y + 1.0f;
    printf("    the hopper went from %.6f to %.6f, sent to %.6f, going %.6f\n", (double)falling.position.y,
           (double)hopper.position.y, (double)to, (double)hopper.velocity.y);
    PURR_CHECK(falling.velocity.y < -3.0f); // Falling for 19 ticks
    PURR_CHECK(hopper.position.x == 10.0f);
    PURR_CHECK(hopper.position.y < to && hopper.position.y > to - 0.003f);
    PURR_CHECK(going("hopper", find_Hopper(), falling.velocity.x, falling.velocity.y));

    while (purr_get_Turner(&world, find_Turner()).ticks < 29) purr_world_tick(&world);
    const Box2D_Body before = body(find_Turner());
    purr_world_tick(&world);
    Box2D_Body turner = body(find_Turner());
    printf("    the turner went from (%.6f, %.6f) to (%.6f, %.6f), turned %.7f\n", (double)before.position.x,
           (double)before.position.y, (double)turner.position.x, (double)turner.position.y, (double)turner.angle);
    PURR_CHECK(before.position.x > 5.5f); // Going along x for 29 ticks
    PURR_CHECK(turner.position.x == before.position.x && turner.position.y == before.position.y + 1.0f);
    PURR_CHECK(turner.angle > 1.5707953f && turner.angle < 1.5707973f);
    PURR_CHECK(going("turner", find_Turner(), 1, 0));
    purr_world_tick(&world);
    PURR_CHECK(body(find_Turner()).position.x > turner.position.x + 0.019f); // ...and along again
    while (purr_get_Turner(&world, find_Turner()).ticks < 40) purr_world_tick(&world);
    turner = body(find_Turner());
    PURR_CHECK(turner.position.x == 5.0f && turner.position.y == 2.0f && turner.angle == 0.0f);
    PURR_CHECK(going("turner", find_Turner(), 1, 0));
    purr_world_free(&world);
}
