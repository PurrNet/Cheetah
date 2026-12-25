// A method of another object that uses that object's own PurrRigidbody2D, for a game written in C#
// (compiler/csharp/tests/identity-reach-bodies2d, whose lowered Purr this is), run with the Box2D package: 3D's
// identity_reach_bodies_run_test.c in 2D. `ball.Kick(2)` where Kick pushes the Ball's body kept in its field,
// `ball.Rising()` where Rising reads it, and `struck.Kick(2)` through an interface, whose Puck asks its own with
// GetComponent. Each is handed that entity's Box2D.Body. Every number below is worked out by hand from the C#'s
// comments: 50 ticks a second, no gravity, and the callers before the step.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct Seen {
    Kicker kicker;
    Striker striker;
    Ball ball;
    Box2D_Body ballBody, puckBody;
    bool all;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Kicker(&world, e)) {
            s.kicker = purr_get_Kicker(&world, e);
            found++;
        }
        if (purr_has_Striker(&world, e)) {
            s.striker = purr_get_Striker(&world, e);
            found++;
        }
        if (purr_has_Ball(&world, e) && purr_has_Box2D_Body(&world, e)) {
            s.ball = purr_get_Ball(&world, e);
            s.ballBody = purr_get_Box2D_Body(&world, e);
            found++;
        }
        if (purr_has_Puck(&world, e) && purr_has_Box2D_Body(&world, e)) {
            s.puckBody = purr_get_Box2D_Body(&world, e);
            found++;
        }
    }
    s.all = found == 4;
    return s;
}

// Whether `v` is `want` to within what a step's float arithmetic leaves, saying what it is where it isn't
static bool near(const char *what, const int tick, const float v, const float want)
{
    if (fabsf(v - want) <= 1e-4f) return true;
    printf("    %s at tick %d is %.7g, not %g\n", what, tick, v, want);
    return false;
}

PURR_TEST(identity_reach_bodies2d_each_call_uses_the_other_entitys_body)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until the Kicker has run once count for nothing
    for (int i = 0; i < 4 && !(s.all && s.kicker.ticks == 1); i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_REQUIRE(s.all && s.kicker.ticks == 1);
    for (int t = 1; t <= 6; t++) {
        if (t > 1) {
            purr_world_tick(&world);
            s = look();
        }
        PURR_REQUIRE(s.all && s.kicker.ticks == t);
        // The Kicker's first tick kicks the ball up by 2 at once (2 kilograms: 1 meter a second, from that tick's
        // step), through its body kept in the field; Rising, read before the step, is 0 that tick and 1 after
        PURR_CHECK(s.ball.kicks == 1);
        PURR_CHECK(near("Kicker.rising", t, s.kicker.rising, t == 1 ? 0.0f : 1.0f));
        PURR_CHECK(near("the ball's velocity", t, s.ballBody.velocity.y, 1));
        PURR_CHECK(near("the ball's height", t, s.ballBody.position.y, 0.02f * t));
        // The Striker's first two ticks kick the puck through the interface, the Puck's own Kick on its own body:
        // half a meter a second along x each time (4 kilograms)
        const int strikes = t < 2 ? t : 2;
        PURR_CHECK(s.striker.strikes == strikes);
        PURR_CHECK(near("the puck's velocity", t, s.puckBody.velocity.x, 0.5f * strikes));
        PURR_CHECK(near("the puck's place", t, s.puckBody.position.x, t == 1 ? 10.01f : 10.01f + 0.02f * (t - 1)));
    }
    purr_world_free(&world);
}
