// A frozen RigidBody2D whose Freeze Mode is Kinematic, moved 3 px and 0.05 rad a tick: Godot 4.7.2's goes there over the step,
// so it pushes what's in its way, says 180 px and 3 rad a second in the tick after each move, and 0 again once it stops.

#include <math.h>
#include <stdio.h>

#include "frozen.h"
#include "purr_test.h"

PURR_TEST(godot_a_frozen_body_that_is_moved_says_how_fast)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int tick = 1; tick <= 20; tick++) {
        purr_world_tick(&w);
        const Box2D_Body held = purr_get_Box2D_Body(&w, w.Moved.held);
        const int moves = tick < 5 ? 0 : tick < 10 ? tick - 4 : 5;
        const float goes = tick >= 5 && tick < 10 ? 180.0f : 0.0f, spins = tick >= 5 && tick < 10 ? 3.0f : 0.0f;
        const bool right = fabsf(held.position.x - 3.0f * (float)moves) < 1e-3f && fabsf(held.position.y) < 1e-3f && fabsf(held.angle - 0.05f * (float)moves) < 1e-4f
                           && fabsf(held.velocity.x - goes) < 1e-2f && fabsf(held.velocity.y) < 1e-2f && fabsf(held.spin - spins) < 1e-3f;
        if (!right) printf("    tick %d: at %g, turned %g, %g a second and turning %g\n", tick, (double)held.position.x, (double)held.angle, (double)held.velocity.x, (double)held.spin);
        PURR_CHECK(right);
    }
    const Box2D_Body pusher = purr_get_Box2D_Body(&w, w.Moved.pusher), ball = purr_get_Box2D_Body(&w, w.Moved.ball);
    if (!(ball.velocity.x > 100.0f && ball.position.x > pusher.position.x + 31.0f)) printf("    the ball is at %g, %g a second\n", (double)ball.position.x, (double)ball.velocity.x);
    PURR_CHECK(ball.velocity.x > 100.0f && ball.position.x > pusher.position.x + 31.0f); // It was hit, and flies on
    purr_world_free(&w);
}
