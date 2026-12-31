// A ball thrown hard at the ground spins forward from it, by as much as the friction of the hit slowed it, and no faster than an eighth
// of a turn a step (spin.purr). The cap was put on in the middle of the hit, where friction is counted twice for a moment and then
// taken back, so the hardest hits spun the ball backward. A body with a joint still has it put on there and only there: a rope comes
// apart without, and a motor that turns a wheel past the cap pushes as often as it's put on.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "spin.h"
#include "purr_test.h"

enum { BALLS = 24, TICKS = 90 };

static float length(const purr_float3 v)
{
    return sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
}

static void throw_them(const int rate)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / (float)rate);
    const float cap = 0.25f * 3.14159265f * (float)rate;
    bool seen[BALLS] = {0};
    Box3D_Body rolled[2] = {0};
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
            if (purr_has_Rolled(&w, e) && tick == 1) rolled[purr_get_Rolled(&w, e).ordinal] = body;
            // Also not in the step whose last substep has the hit
            if (purr_has_Grazed(&w, e)) PURR_CHECK(length(body.angularVelocity) < 1.001f * cap && (tick > 1 || -body.angularVelocity.z > 0.99f * cap));
            // What the hits push it to turn about the axes that are locked takes nothing from the turn it has about the free one
            if (purr_has_Upright(&w, e)) PURR_CHECK(fabsf(body.angularVelocity.y - purr_get_Upright(&w, e).spin) < 0.01f * purr_get_Upright(&w, e).spin);
            if (!purr_has_Ball(&w, e)) continue;
            const Ball ball = purr_get_Ball(&w, e);
            // It turns an eighth of a turn at most in any step, the hit's own too
            const purr_float4 a = ball.facing.value, b = body.rotation.value;
            PURR_CHECK(2 * acosf(fminf(1, fabsf(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w))) * (float)rate < 1.001f * cap);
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
    // The one put down spinning ten times as fast as a body can goes off as the other
    PURR_CHECK(rolled[0].velocity.x > 1 && fabsf(rolled[1].velocity.x - rolled[0].velocity.x) < 0.01f * rolled[0].velocity.x);
    purr_world_free(&w);
}

PURR_TEST(box3d_a_ball_that_hits_the_ground_hard_spins_forward)
{
    throw_them(60);
    throw_them(100);
}

// Every substep cuts the wheel's spin to the cap once, and the motor gives it back, which turns the body that has the motor the other
// way. (Cut three times a substep, the motor pushed twice as hard, and cars turned over)
PURR_TEST(box3d_a_motor_past_the_cap_pushes_no_harder)
{
    static purr_world w;
    const int rate = 60, substeps = 4;
    purr_world_init(&w, 1.0f / (float)rate);
    for (int tick = 1; tick <= rate; tick++) purr_world_tick(&w);
    int cars = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Driven(&w, e)) continue;
        const Driven driven = purr_get_Driven(&w, e);
        const float turned = -purr_get_Box3D_Body(&w, e).angularVelocity.z, wheel = purr_get_Box3D_Body(&w, driven.wheel).angularVelocity.z;
        // Once to get the wheel going, and then what each cut took from it
        const float cap = 0.25f * 3.14159265f * (float)rate, want = driven.inertia * (driven.speed + (driven.speed - cap) * (float)(rate * substeps));
        const bool right = fabsf(turned - want) < 0.02f * want && fabsf(wheel - driven.speed) < 0.01f * driven.speed;
        if (!right) printf("    a motor of %g turned its body to %g radians a second, not %g, and the wheel to %g\n", (double)driven.speed, (double)turned, (double)want, (double)wheel);
        PURR_CHECK(right);
        cars++;
    }
    PURR_CHECK(cars == 2);
    purr_world_free(&w);
}

// Its links pass the cap many times over as it whips about
PURR_TEST(box3d_a_rope_whose_end_is_thrown_stays_whole)
{
    static purr_world w;
    const int rate = 30;
    purr_world_init(&w, 1.0f / (float)rate);
    int links = 0;
    float fastest = 0, gap = 0;
    for (int tick = 1; tick <= 5 * rate; tick++) {
        purr_world_tick(&w);
        links = 0;
        gap = 0;
        for (uint32_t i = 0; i < w.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&w.entities, i);
            if (!purr_has_Link(&w, e)) continue;
            const Link link = purr_get_Link(&w, e);
            const Box3D_Body body = purr_get_Box3D_Body(&w, e);
            links++;
            fastest = fmaxf(fastest, length(body.velocity) / link.thrown);
            gap = fmaxf(gap, link.gap);
        }
    }
    const bool right = fastest < 1.5f && gap < 0.05f;
    if (!right) printf("    %g times as fast as the end was thrown, %g m apart at the end\n", (double)fastest, (double)gap);
    PURR_CHECK(right);
    PURR_CHECK(links == 36);
    purr_world_free(&w);
}
