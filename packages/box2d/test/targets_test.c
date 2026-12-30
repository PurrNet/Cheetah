// Bodies sent to a place over a step (targets.purr), as Unity's 2D sends them: a kinematic body is where its Target
// said after the step that took it there, to the bit, with the speed it had before in its component and in Box2D's, and
// what rode it went with it and what was in its way was pushed; one going along goes on after it; a dynamic body sent
// up is where the step took it, gravity pulling on it in that step, with the speed it had; one turned turns as far as
// it was turned, keeping its speed, about its centre as Unity's 2D turns one; and a match set back to a snapshot, of a
// tick whose target the next step takes among them, or with C's world made from the match's image before every tick,
// has the same hashes tick by tick as the match it was taken from, as has one whose steps are shared out on the
// tick's threads. Native and web pin the same hashes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "purr/math.h"
#include "purr_test.h"
#include "targets.h"

#ifdef BOX2D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);
bool b2t_body_motion(int64_t id, float *out);
void b2t_share_from(int32_t bodies);
int32_t b2t_shared_steps(void);

// The ticks targets_snapshot_replay hashes, from the 4th
#define TARGETS_HASH UINT64_C(0x6b4a50e5a76ca057)

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void ticks(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Targets.tick < tick) ticks(w, 1);
}

static Box2D_Body body(purr_world *w, const purr_entity e)
{
    return purr_get_Box2D_Body(w, e);
}

static bool same(const float a, const float b)
{
    return memcmp(&a, &b, sizeof a) == 0;
}

// Whether `e`'s body goes at (vx, vy) with spin `spin`, to the bit, by its component (and the package's own fields of
// where the last step left it) and by Box2D's own
static bool going(purr_world *w, const purr_entity e, const float vx, const float vy, const float spin)
{
    const Box2D_Body b = body(w, e);
    float motion[6] = {0};
    const bool found = b2t_body_motion(b.id, motion);
    const bool box2d = found && same(motion[3], vx) && same(motion[4], vy) && same(motion[5], spin);
    const bool kept = same(b.velocity.x, vx) && same(b.velocity.y, vy) && same(b.spin, spin) && same(b.stepVelocity.x, vx) &&
                      same(b.stepVelocity.y, vy) && same(b.stepSpin, spin);
    if (!box2d || !kept)
        printf("    entity %llu: velocity (%.9g, %.9g) spin %.9g kept, (%.9g, %.9g) spin %.9g in Box2D%s; (%.9g, %.9g) spin %.9g "
               "wanted\n",
               (unsigned long long)e.lineage, (double)b.velocity.x, (double)b.velocity.y, (double)b.spin, (double)motion[3],
               (double)motion[4], (double)motion[5], found ? "" : " (no such body)", (double)vx, (double)vy, (double)spin);
    return box2d && kept;
}

static bool still(purr_world *w, const purr_entity e)
{
    return going(w, e, 0, 0, 0);
}

// A kinematic body sent along: where its target said after each step, to the bit, and still; what rides it is taken
// along by its friction, as it is by a body that moves there over the step and not by one put there; and when it's
// sent nowhere it stays where the last one left it. Then turned and sent up in one tick: both
PURR_TEST(box2d_targets_kinematic)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 9);
    PURR_CHECK(body(&w, w.Targets.platform).position.x == -8.0f);
    for (int tick = 10; tick < 70; tick++) {
        const float x = body(&w, w.Targets.platform).position.x + 0.05f;
        tick_to(&w, tick);
        if (body(&w, w.Targets.platform).position.x != x)
            printf("    tick %d: the platform is at %.9g, not %.9g\n", tick, (double)body(&w, w.Targets.platform).position.x, (double)x);
        PURR_REQUIRE(body(&w, w.Targets.platform).position.x == x);
        PURR_REQUIRE(body(&w, w.Targets.platform).position.y == 1.0f && body(&w, w.Targets.platform).angle == 0.0f);
        PURR_REQUIRE(still(&w, w.Targets.platform));
    }
    const float at = body(&w, w.Targets.platform).position.x;
    printf("    after 60 ticks the platform is at %.3f and the box on it at %.3f\n", (double)at,
           (double)body(&w, w.Targets.rider).position.x);
    PURR_CHECK(at > -5.01f && at < -4.99f);
    PURR_CHECK(body(&w, w.Targets.rider).position.x > at - 0.5f); // Taken along: put there, it would have stayed at -8
    PURR_CHECK(body(&w, w.Targets.rider).position.y > 1.2f);      // ...on the platform
    tick_to(&w, 79);
    PURR_CHECK(body(&w, w.Targets.platform).position.x == at && still(&w, w.Targets.platform));

    // Turned a quarter and sent up in one tick
    const Box2D_Body before = body(&w, w.Targets.platform);
    tick_to(&w, 80);
    const Box2D_Body after = body(&w, w.Targets.platform);
    printf("    turned: %.7f at y %.7f\n", (double)after.angle, (double)after.position.y);
    PURR_CHECK(after.position.x == before.position.x && after.position.y == before.position.y + 1.0f);
    PURR_CHECK(after.angle > 1.5707953f && after.angle < 1.5707973f);
    PURR_CHECK(still(&w, w.Targets.platform));
    purr_world_free(&w);
}

// A kinematic wall sent at 15 m/s pushes the box in its way ahead of it, and is where it was sent each tick. A
// kinematic body going along x sent 10 cm up is there after the step, not further along, and goes along again with
// the speed it had; turned a quarter, it's turned that to the bit as it goes on along x at its speed; a dynamic body
// falling, sent 1 m up, is there less what gravity pulled it in the step, as Unity's is, with the speed it had
PURR_TEST(box2d_targets_push_glide_and_lift)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 19);
    const float x = body(&w, w.Targets.pusher).position.x;
    PURR_CHECK(x == 2.0f + 10 * 0.25f); // Ticks 10 to 19
    const Box2D_Body glider = body(&w, w.Targets.glider);
    const Box2D_Body lifted = body(&w, w.Targets.lifted);
    PURR_CHECK(glider.position.x > -14.7f && lifted.velocity.y < -2.0f);
    tick_to(&w, 20);
    const Box2D_Body glided = body(&w, w.Targets.glider);
    printf("    the glider went from (%.7f, %.7f) to (%.7f, %.7f)\n", (double)glider.position.x, (double)glider.position.y,
           (double)glided.position.x, (double)glided.position.y);
    PURR_CHECK(glided.position.x == glider.position.x && glided.position.y == glider.position.y + 0.1f);
    PURR_CHECK(going(&w, w.Targets.glider, 1, 0, 0));
    const Box2D_Body up = body(&w, w.Targets.lifted);
    const float to = lifted.position.y + 1.0f;
    printf("    the falling box sent from %.6f to %.6f is at %.6f, going %.6f\n", (double)lifted.position.y, (double)to,
           (double)up.position.y, (double)up.velocity.y);
    PURR_CHECK(up.position.x == 15.0f);
    PURR_CHECK(up.position.y < to && up.position.y > to - 0.005f); // Gravity pulled on it in the step
    PURR_CHECK(going(&w, w.Targets.lifted, lifted.velocity.x, lifted.velocity.y, lifted.spin));
    tick_to(&w, 21);
    PURR_CHECK(body(&w, w.Targets.glider).position.x > glided.position.x + 0.016f);
    PURR_CHECK(body(&w, w.Targets.glider).position.y == glided.position.y);
    PURR_CHECK(body(&w, w.Targets.lifted).position.y < up.position.y); // Falling again
    tick_to(&w, 24);
    const Box2D_Body gliding = body(&w, w.Targets.glider);
    tick_to(&w, 25);
    const Box2D_Body turned = body(&w, w.Targets.glider);
    printf("    the glider turned to %.7f from x %.7f to %.7f\n", (double)turned.angle, (double)gliding.position.x,
           (double)turned.position.x);
    PURR_CHECK(gliding.angle == 0.0f && same(turned.angle, 1.5707964f)); // Box2D's angle of the framework's quarter turn
    PURR_CHECK(purr_abs_f(turned.position.x - (gliding.position.x + 1.0f / 60.0f)) < 1e-5f);
    PURR_CHECK(turned.position.y == gliding.position.y);
    PURR_CHECK(going(&w, w.Targets.glider, 1, 0, 0));
    tick_to(&w, 40);
    const float wall = body(&w, w.Targets.pusher).position.x;
    const float box = body(&w, w.Targets.pushed).position.x;
    printf("    the wall stopped at %.3f with the box at %.3f\n", (double)wall, (double)box);
    PURR_CHECK(wall > 9.49f && wall < 9.51f);
    PURR_CHECK(box > wall + 0.3f); // Ahead of it, pushed: not gone through
    PURR_CHECK(still(&w, w.Targets.pusher));
    purr_world_free(&w);
}

// One sent so slowly that Box2D would have it asleep after half a second gets there each tick all the same
PURR_TEST(box2d_targets_slowly)
{
    purr_world w = {0};
    start(&w);
    for (int tick = 1; tick <= 100; tick++) {
        tick_to(&w, tick);
        const Box2D_Body b = body(&w, w.Targets.slow);
        const bool right = purr_abs_f(b.position.x - 0.0005f * (float)tick) < 1e-6f && b.position.y == 20 && b.velocity.x == 0 && !b.asleep;
        if (!right) printf("    tick %d: at (%g, %g)%s\n", tick, (double)b.position.x, (double)b.position.y, b.asleep ? ", asleep" : "");
        PURR_REQUIRE(right);
    }
    purr_world_free(&w);
}

// A dynamic body going up, turned an eighth: turned an eighth, and still going up as it went, with no spin after; a
// dynamic body whose box is a meter off its place, turned an eighth, is turned about its centre, as Unity's 2D turns
// one (its centre stays, its place swings round it), and is still after, where it stays (to Box2D's rounding of a
// turned body's place from its centre, a step at a time)
PURR_TEST(box2d_targets_turns)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 29);
    const Box2D_Body spinner = body(&w, w.Targets.spinner);
    const Box2D_Body swinger = body(&w, w.Targets.swinger);
    PURR_CHECK(spinner.angle == 0.0f && spinner.velocity.x == 0.0f && spinner.velocity.y == 2.0f);
    PURR_CHECK(swinger.position.x == -10.0f && swinger.position.y == 8.0f && swinger.angle == 0.0f);
    tick_to(&w, 30);
    const float eighth = PURR_PI_F * 0.125f;
    const Box2D_Body spun = body(&w, w.Targets.spinner);
    printf("    the spinner turned to %.7f of %.7f, from y %.6f to %.6f\n", (double)spun.angle, (double)eighth,
           (double)spinner.position.y, (double)spun.position.y);
    PURR_CHECK(purr_abs_f(spun.angle - eighth) < 1e-5f);
    PURR_CHECK(spun.position.x == spinner.position.x);
    PURR_CHECK(purr_abs_f(spun.position.y - (spinner.position.y + 2.0f / 60.0f)) < 1e-4f);
    PURR_CHECK(going(&w, w.Targets.spinner, 0, 2, 0));
    const Box2D_Body swung = body(&w, w.Targets.swinger);
    const float x = -9.0f - purr_cos_f(eighth), y = 8.0f - purr_sin_f(eighth); // Its centre, (-9, 8), less its box's way
    printf("    the swinger turned to %.7f at (%.7f, %.7f), about its centre: (%.7f, %.7f)\n", (double)swung.angle,
           (double)swung.position.x, (double)swung.position.y, (double)x, (double)y);
    PURR_CHECK(purr_abs_f(swung.angle - eighth) < 1e-5f);
    PURR_CHECK(purr_abs_f(swung.position.x - x) < 1e-5f && purr_abs_f(swung.position.y - y) < 1e-5f);
    PURR_CHECK(still(&w, w.Targets.swinger));
    tick_to(&w, 32);
    const Box2D_Body after = body(&w, w.Targets.swinger);
    PURR_CHECK(after.angle == swung.angle);
    PURR_CHECK(purr_abs_f(after.position.x - swung.position.x) < 1e-5f && purr_abs_f(after.position.y - swung.position.y) < 1e-5f);
    purr_world_free(&w);
}

// The same ticks from a snapshot, and with C's world made from the match's image before every tick: the same hashes,
// with what the package kept and without. The snapshot of tick 45 has the target set after that tick's step, which no
// step has taken yet: played from it, the next tick's step takes the body there, as the first time.
PURR_TEST(box2d_targets_snapshot_replay)
{
    enum { TICKS = 120, LATE = 45 - 4 }; // From the 4th tick
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0}, late = {0};
    start(&w);
    ticks(&w, 3);
    purr_world_copy(&saved, &w);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
        if (i == LATE) purr_world_copy(&late, &w);
    }
    printf("    the targets' %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == TARGETS_HASH);
    PURR_CHECK(purr_get_Box2D_Target(&late, late.Targets.late).moves);
    PURR_CHECK(body(&late, late.Targets.late).position.x == 15.0f);
    for (int round = 0; round < 4; round++) {
        b2t_keep(round != 1);
        purr_world b = {0};
        purr_world_copy(&b, round == 0 ? &late : &saved);
        b2t_forget();
        for (int i = round == 0 ? LATE + 1 : 0; i < TICKS; i++) {
            if (round == 3) b2t_forget(); // C's world made from the image every tick
            purr_world_tick(&b);
            if (i == LATE + 1) {
                PURR_CHECK(body(&b, b.Targets.late).position.x == 16.0f && !purr_get_Box2D_Target(&b, b.Targets.late).moves);
                PURR_CHECK(still(&b, b.Targets.late));
            }
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b2t_keep(true);
    purr_world_free(&late);
    purr_world_free(&saved);
    purr_world_free(&w);
}

#ifdef BOX2D_TEST_JOBS
// The same ticks with the steps shared out on the tick's threads, where two bodies awake are enough to share one.
// `MoveTargets` keeps the bodies it sends in the bridge's memory (`aims`) for the step of the same tick, which sends
// them before Box2D's step and lands them after it on the thread that steps, so its tasks read nothing of it. Each
// tick's hash is one thread's, and the ticks hash to the pin.
PURR_TEST(box2d_targets_on_threads)
{
    enum { TICKS = 120 };
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a);
    purr_world_init(&b, 1.0f / 60.0f);
    b2t_share_from(2);
    const int32_t before = b2t_shared_steps();
    uint64_t sequence = 0;
    for (int i = -3; i < TICKS; i++) { // The pin's ticks are from the 4th
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        const uint64_t hash = purr_world_hash(&b);
        if (purr_world_hash(&a) != hash) printf("    tick %d came out different\n", i + 3);
        PURR_REQUIRE(purr_world_hash(&a) == hash);
        if (i >= 0) sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    const int32_t shared = b2t_shared_steps() - before;
    printf("    %d of the %d steps on %u threads were shared out\n", shared, TICKS + 3, (unsigned)jobs->threads);
    PURR_CHECK(shared > TICKS / 2);
    PURR_CHECK(sequence == TARGETS_HASH);
    b2t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
