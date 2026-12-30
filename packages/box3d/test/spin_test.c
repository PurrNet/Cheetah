// A ball thrown hard at the ground spins forward from it, by as much as the friction of the hit slowed it, and no faster than an eighth
// of a turn a step (spin.purr). The cap was put on in the middle of the hit, where friction is counted twice for a moment and then
// taken back, so the hardest hits spun the ball backward.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "spin.h"
#include "purr_test.h"

enum { BALLS = 24, TICKS = 90 };

static void throw_them(const int rate)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / (float)rate);
    const float cap = 0.25f * 3.14159265f * (float)rate;
    bool seen[BALLS] = {0};
    for (int tick = 1; tick <= TICKS; tick++) {
        purr_world_tick(&w);
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (!purr_has_Box3D_Body(&w, e)) continue;
            const Box3D_Body body = purr_get_Box3D_Body(&w, e);
            if (purr_has_Top(&w, e)) {
                const bool free = purr_has_Box3D_BodySettings(&w, e);
                PURR_CHECK(fabsf(body.angularVelocity.y - (free ? 400 : cap)) < 0.01f * cap);
            }
            if (!purr_has_Ball(&w, e)) continue;
            const Ball ball = purr_get_Ball(&w, e);
            if (seen[ball.ordinal] || ball.before.y >= 0 || body.velocity.y <= 0) continue;
            seen[ball.ordinal] = true;
            // A solid ball pushed at its rim turns by 5/2 of what the push slowed it by, over its radius. (Not to the bit: it's pushed in
            // the middle of the gap, or of the overlap, that the step began with)
            const float before = hypotf(ball.before.x, ball.before.z), x = ball.before.x / before, z = ball.before.z / before;
            const float want = fminf(cap, 2.5f * (before - hypotf(body.velocity.x, body.velocity.z)) / ball.radius);
            const float spin = z * body.angularVelocity.x - x * body.angularVelocity.z;
            const bool right = fabsf(spin - want) < 0.15f * want;
            if (!right) printf("    %d a second, ball %d of %g m: it spins at %g, not %g\n", rate, ball.ordinal, (double)ball.radius, (double)spin, (double)want);
            PURR_CHECK(right);
        }
    }
    for (int i = 0; i < BALLS; i++) PURR_CHECK(seen[i]);
    purr_world_free(&w);
}

PURR_TEST(box3d_a_ball_that_hits_the_ground_hard_spins_forward)
{
    throw_them(60);
    throw_them(100);
}
