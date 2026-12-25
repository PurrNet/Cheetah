// A method and a lambda subscribed to a C# event that use their own object's PurrRigidbody2D, for a game written in C#
// (compiler/csharp/tests/identity-events-bodies2d, whose lowered Purr this is), run with the Box2D package. The Bell
// rings on its first two ticks; the Ball's Push, subscribed to it, pushes the Ball's body (kept in its field) up by 2 at
// each ring, and the lambda subscribed after it pushes it right by 4 at the second. A raise hands each the Ball's
// Box2D.Body, as a call through a reference does. Every number below is worked out by hand from the C#'s comments: 50
// ticks a second, no gravity, a 2 kilogram ball, and the Bell's Ring before the step.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

typedef struct Seen {
    Bell bell;
    Ball ball;
    Box2D_Body body;
    bool all;
} Seen;

static Seen look(void)
{
    Seen s = {0};
    int found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Bell(&world, e)) {
            s.bell = purr_get_Bell(&world, e);
            found++;
        }
        if (purr_has_Ball(&world, e) && purr_has_Box2D_Body(&world, e)) {
            s.ball = purr_get_Ball(&world, e);
            s.body = purr_get_Box2D_Body(&world, e);
            found++;
        }
    }
    s.all = found == 2;
    return s;
}

// Whether `v` is `want` to within what a step's float arithmetic leaves, saying what it is where it isn't
static bool near(const char *what, const int tick, const float v, const float want)
{
    if (fabsf(v - want) <= 1e-4f) return true;
    printf("    %s at tick %d is %.7g, not %g\n", what, tick, v, want);
    return false;
}

PURR_TEST(identity_events_bodies2d_each_subscriber_pushes_its_own_body)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Seen s = look();
    // The scene's entities are made in the first tick: the ticks until the Bell has rung once count for nothing
    for (int i = 0; i < 4 && !(s.all && s.bell.rung == 1); i++) {
        purr_world_tick(&world);
        s = look();
    }
    PURR_REQUIRE(s.all && s.bell.rung == 1);
    float height = 0;
    for (int t = 1; t <= 5; t++) {
        if (t > 1) {
            purr_world_tick(&world);
            s = look();
        }
        const int rings = t < 2 ? t : 2;
        PURR_REQUIRE(s.all && s.bell.rung == rings);
        // Push at each ring: 2 up at once, 1 meter a second for 2 kilograms, from that tick's step
        PURR_CHECK(s.ball.pushes == rings);
        PURR_CHECK(near("the ball's velocity up", t, s.body.velocity.y, (float)rings));
        // The lambda at the second ring: 4 right, 2 meters a second
        PURR_CHECK(near("the ball's velocity right", t, s.body.velocity.x, t < 2 ? 0.0f : 2.0f));
        height += 0.02f * (float)rings;
        PURR_CHECK(near("the ball's height", t, s.body.position.y, height));
    }
    purr_world_free(&world);
}
