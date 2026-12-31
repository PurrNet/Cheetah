// A ball thrown hard at the ground spins forward from it, by as much as the friction of the hit slowed it, and no faster than an eighth
// of a turn a step (spin.purr). The cap was put on in the middle of the hit, where friction is counted twice for a moment and then
// taken back, so the hardest hits spun the ball backward. A body with a joint still has it put on there, as a rope comes apart without.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "spin.h"
#include "purr_test.h"

enum { BALLS = 12, TICKS = 90 };

static void throw_them(const int rate)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / (float)rate);
    const float cap = 0.25f * 3.14159265f * (float)rate;
    bool seen[BALLS] = {0};
    Box2D_Body rolled[2] = {0};
    for (int tick = 1; tick <= TICKS; tick++) {
        purr_world_tick(&w);
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (!purr_has_Box2D_Body(&w, e)) continue;
            const Box2D_Body body = purr_get_Box2D_Body(&w, e);
            if (purr_has_Top(&w, e)) PURR_CHECK(fabsf(body.spin - cap) < 0.01f * cap);
            if (purr_has_Rolled(&w, e) && tick == 1) rolled[purr_get_Rolled(&w, e).ordinal] = body;
            if (!purr_has_Ball(&w, e)) continue;
            const Ball ball = purr_get_Ball(&w, e);
            // It turns an eighth of a turn at most in any step, the hit's own too
            PURR_CHECK(fabsf(remainderf(body.angle - ball.facing, 2 * 3.14159265f)) * (float)rate < 1.001f * cap);
            if (seen[ball.ordinal] || ball.before.y >= 0 || body.velocity.y <= 0) continue;
            seen[ball.ordinal] = true;
            // A disk pushed at its rim turns by twice what the push slowed it by, over its radius. (Not to the bit: it's pushed in the
            // middle of the gap, or of the overlap, that the step began with.) One that goes right turns clockwise, which is below 0
            const float want = fminf(cap, 2 * (fabsf(ball.before.x) - fabsf(body.velocity.x)) / ball.radius);
            const float spin = ball.before.x > 0 ? -body.spin : body.spin;
            const bool right = fabsf(spin - want) < 0.15f * want;
            if (!right) printf("    %d a second, ball %d of %g m: it spins at %g, not %g\n", rate, ball.ordinal, (double)ball.radius, (double)spin, (double)want);
            PURR_CHECK(right);
        }
    }
    for (int i = 0; i < BALLS; i++) PURR_CHECK(seen[i]);
    // The one put down spinning ten times as fast as a body can goes off as the other
    PURR_CHECK(rolled[0].velocity.x > 1 && fabsf(rolled[1].velocity.x - rolled[0].velocity.x) < 0.01f * rolled[0].velocity.x);
    purr_world_free(&w);
}

PURR_TEST(box2d_a_ball_that_hits_the_ground_hard_spins_forward)
{
    throw_them(60);
    throw_them(100);
}

// Its links reach the cap many times over as it whips about
PURR_TEST(box2d_a_rope_whose_end_is_thrown_stays_whole)
{
    static purr_world w;
    const int rate = 30;
    purr_world_init(&w, 1.0f / (float)rate);
    int links = 0;
    float fastest = 0, turning = 0, gap = 0;
    for (int tick = 1; tick <= 5 * rate; tick++) {
        purr_world_tick(&w);
        links = 0;
        gap = 0;
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (!purr_has_Link(&w, e)) continue;
            const Link link = purr_get_Link(&w, e);
            const Box2D_Body body = purr_get_Box2D_Body(&w, e);
            links++;
            fastest = fmaxf(fastest, hypotf(body.velocity.x, body.velocity.y) / link.thrown);
            turning = fmaxf(turning, fabsf(body.spin));
            gap = fmaxf(gap, link.gap);
        }
    }
    const bool right = fastest < 1.5f && turning < 1.001f * 0.25f * 3.14159265f * (float)rate && gap < 0.05f;
    if (!right) printf("    %g times as fast as the end was thrown, %g radians a second at most, %g m apart at the end\n", (double)fastest, (double)turning, (double)gap);
    PURR_CHECK(right);
    PURR_CHECK(links == 13);
    purr_world_free(&w);
}
