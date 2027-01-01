// Bodies sent to a place over a step (targets.purr): a kinematic body is where its Target said after the step that
// took it there, to the bit, with how fast it went there in its component and no speed in Box3D's, and what rides it
// went with it and what was in its way was pushed; a dynamic body is put where its Target said as the step starts; and a match set back to a
// snapshot, of a tick whose target the next step takes among them, has the same hashes tick by tick as the match it
// was taken from, as has one whose steps are shared out on the tick's threads. Native and web pin the same hashes.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "targets.h"
#include "purr_test.h"

#ifdef BOX3D_TEST_JOBS
#include "purr/jobs.h"
#include "purr/platform.h"
#endif

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
bool b3t_body_motion(int64_t id, float *out);
void b3t_share_from(int32_t bodies);
int32_t b3t_shared_steps(void);

// The ticks targets_snapshot_replay hashes, from the 4th
#define TARGETS_HASH UINT64_C(0x2d37ba2b5808390d)

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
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

static Box3D_Body body(purr_world *w, const purr_entity e)
{
    return purr_get_Box3D_Body(w, e);
}

// Whether `e`'s body says it goes `x` along x and `z` along z and turns `turns` about y, by its component (and the
// package's own fields of how the last step left it), with Box3D's own still
static bool goes(purr_world *w, const purr_entity e, const float x, const float z, const float turns)
{
    const Box3D_Body b = body(w, e);
    float motion[13] = {0};
    const bool found = b3t_body_motion(b.id, motion);
    bool box3d = found;
    for (int k = 7; k < 13; k++) box3d &= motion[k] == 0;
    const bool kept = fabsf(b.velocity.x - x) <= 1e-3f && b.velocity.y == 0 && fabsf(b.velocity.z - z) <= 1e-3f &&
                      b.angularVelocity.x == 0 && fabsf(b.angularVelocity.y - turns) <= 1e-3f && b.angularVelocity.z == 0 &&
                      b.stepVelocity.x == b.velocity.x && b.stepVelocity.z == b.velocity.z &&
                      b.stepAngularVelocity.y == b.angularVelocity.y;
    if (!box3d || !kept)
        printf("    entity %llu: velocity (%g, %g, %g) kept, turning %g, (%g, %g, %g) in Box3D%s\n", (unsigned long long)e.lineage,
               (double)b.velocity.x, (double)b.velocity.y, (double)b.velocity.z, (double)b.angularVelocity.y, (double)motion[7],
               (double)motion[8], (double)motion[9], found ? "" : " (no such body)");
    return box3d && kept;
}

static bool still(purr_world *w, const purr_entity e)
{
    const Box3D_Body b = body(w, e);
    return goes(w, e, 0, 0, 0) && b.velocity.x == 0 && b.velocity.z == 0 && b.angularVelocity.y == 0;
}

// A kinematic body sent along: where its target said after each step, to the bit, as fast as that took; what rides it is taken
// along by its friction, as it is by a body that moves there over the step and not by one put there; and when it's
// sent nowhere it stays where the last one left it, still. Then turned and sent along z in one tick: both
PURR_TEST(box3d_targets_kinematic)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 9);
    PURR_CHECK(body(&w, w.Targets.platform).position.x == -8.0f);
    for (int tick = 10; tick < 70; tick++) {
        const float x = body(&w, w.Targets.platform).position.x + 0.05f;
        tick_to(&w, tick);
        if (body(&w, w.Targets.platform).position.x != x) printf("    tick %d: the platform is at %.9g, not %.9g\n", tick,
                                                                 (double)body(&w, w.Targets.platform).position.x, (double)x);
        PURR_REQUIRE(body(&w, w.Targets.platform).position.x == x);
        PURR_REQUIRE(body(&w, w.Targets.platform).position.y == 1.0f && body(&w, w.Targets.platform).position.z == 0.0f);
        PURR_REQUIRE(goes(&w, w.Targets.platform, 3, 0, 0));
    }
    const float at = body(&w, w.Targets.platform).position.x;
    printf("    after 60 ticks the platform is at %.3f and the box on it at %.3f\n", (double)at,
           (double)body(&w, w.Targets.rider).position.x);
    PURR_CHECK(at > -5.01f && at < -4.99f);
    PURR_CHECK(body(&w, w.Targets.rider).position.x > at - 0.5f); // Taken along: put there, it would have stayed at -8
    PURR_CHECK(body(&w, w.Targets.rider).position.y > 1.2f);      // ...on the platform
    tick_to(&w, 79);
    PURR_CHECK(body(&w, w.Targets.platform).position.x == at && still(&w, w.Targets.platform));

    // Turned a quarter about y and sent along z in one tick
    const Box3D_Body before = body(&w, w.Targets.platform);
    tick_to(&w, 80);
    const Box3D_Body after = body(&w, w.Targets.platform);
    const float s = 0.70710678f;
    printf("    turned: (%.7f, %.7f, %.7f, %.7f) at z %.7f\n", (double)after.rotation.value.x, (double)after.rotation.value.y,
           (double)after.rotation.value.z, (double)after.rotation.value.w, (double)after.position.z);
    PURR_CHECK(after.position.x == before.position.x && after.position.z == before.position.z + 1.0f);
    PURR_CHECK(after.rotation.value.x == 0 && after.rotation.value.z == 0);
    PURR_CHECK(after.rotation.value.y > s - 1e-6f && after.rotation.value.y < s + 1e-6f);
    PURR_CHECK(after.rotation.value.w > s - 1e-6f && after.rotation.value.w < s + 1e-6f);
    PURR_CHECK(goes(&w, w.Targets.platform, 0, 60, 94.2477796f)); // The whole of the quarter, 90 degrees a tick
    tick_to(&w, 81);
    PURR_CHECK(still(&w, w.Targets.platform));
    purr_world_free(&w);
}

// A kinematic wall sent at 15 m/s pushes the box in its way ahead of it, and is where it was sent each tick; a dynamic
// ball sent 4 m up is there as the tick's step starts, falling from it in the step
PURR_TEST(box3d_targets_push_and_put)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 19);
    const float x = body(&w, w.Targets.pusher).position.x;
    PURR_CHECK(x == 2.0f + 10 * 0.25f); // Ticks 10 to 19
    tick_to(&w, 20);
    const Box3D_Body ball = body(&w, w.Targets.dropped);
    printf("    the ball is at (%.6f, %.6f, %.6f) after the tick that put it\n", (double)ball.position.x, (double)ball.position.y,
           (double)ball.position.z);
    PURR_CHECK(ball.position.x == -15.0f && ball.position.z == -3.0f);
    PURR_CHECK(ball.position.y < 4.0f && ball.position.y > 3.99f); // Put at 4 as the step started, and fell in it
    tick_to(&w, 40);
    const float wall = body(&w, w.Targets.pusher).position.x;
    const float box = body(&w, w.Targets.pushed).position.x;
    printf("    the wall stopped at %.3f with the box at %.3f\n", (double)wall, (double)box);
    PURR_CHECK(wall == 2.0f + 30 * 0.25f || (wall > 9.49f && wall < 9.51f));
    PURR_CHECK(box > wall + 0.3f); // Ahead of it, pushed: not gone through
    PURR_CHECK(still(&w, w.Targets.pusher));
    purr_world_free(&w);
}

// The same ticks from a snapshot: the same hashes, with what the package kept and without. The snapshot of tick 45
// has the target set after that tick's step, which no step has taken yet: played from it, the next tick's step takes
// the body there, as the first time.
PURR_TEST(box3d_targets_snapshot_replay)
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
    PURR_CHECK(purr_get_Box3D_Target(&late, late.Targets.late).moves);
    PURR_CHECK(body(&late, late.Targets.late).position.x == 15.0f);
    for (int round = 0; round < 3; round++) {
        b3t_keep(round != 1);
        purr_world b = {0};
        purr_world_copy(&b, round == 0 ? &late : &saved);
        for (int i = round == 0 ? LATE + 1 : 0; i < TICKS; i++) {
            purr_world_tick(&b);
            if (i == LATE + 1) {
                PURR_CHECK(body(&b, b.Targets.late).position.x == 16.0f && !purr_get_Box3D_Target(&b, b.Targets.late).moves);
                PURR_CHECK(goes(&b, b.Targets.late, 60, 0, 0));
            }
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b3t_keep(true);
    purr_world_free(&late);
    purr_world_free(&saved);
    purr_world_free(&w);
}

// A mover that's sent in the tick code puts what rides it to sleep: Box3D takes the mover along, so its step says nothing
// of it, and it's awake again where it was sent. Nothing of it is left from another match, whose mover stood still for a while
PURR_TEST(box3d_targets_under_one_put_to_sleep)
{
    purr_world w = {0}, other = {0};
    uint64_t came[2];
    for (int round = 0; round < 2; round++) {
        start(&w);
        tick_to(&w, 30);
        if (round) {
            start(&other);
            tick_to(&other, 8);
            PURR_CHECK(body(&other, other.Targets.platform).stepSleepTime > 0);
            PURR_CHECK(body(&other, other.Targets.platform).id == body(&w, w.Targets.platform).id);
        }
        Box3D_Body rider = body(&w, w.Targets.rider);
        rider.asleep = true;
        purr_set_Box3D_Body(&w, w.Targets.rider, rider);
        tick_to(&w, 31);
        PURR_CHECK(!body(&w, w.Targets.platform).asleep && body(&w, w.Targets.platform).stepSleepTime == 0);
        came[round] = purr_world_hash(&w);
        purr_world_free(&w);
        purr_world_free(&other);
    }
    PURR_CHECK(came[0] == came[1]);
}

#ifdef BOX3D_TEST_JOBS
// The same ticks with the steps shared out on the tick's threads, where two bodies awake are enough to share one.
// `MoveTargets` keeps the bodies it sends in the bridge's memory for the step of the same tick, which sends them before
// Box3D's step and lands them after it on the thread that steps, so its tasks read nothing of it. Each tick's hash is
// one thread's, and the ticks hash to the pin.
PURR_TEST(box3d_targets_on_threads)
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
    b3t_share_from(2);
    const int32_t before = b3t_shared_steps();
    uint64_t sequence = 0;
    for (int i = -3; i < TICKS; i++) { // The pin's ticks are from the 4th
        purr_world_tick(&a);
        purr_world_tick_on(&b, jobs);
        const uint64_t hash = purr_world_hash(&b);
        if (purr_world_hash(&a) != hash) printf("    tick %d came out different\n", i + 3);
        PURR_REQUIRE(purr_world_hash(&a) == hash);
        if (i >= 0) sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    const int32_t shared = b3t_shared_steps() - before;
    printf("    %d of the %d steps on %u threads were shared out\n", shared, TICKS + 3, (unsigned)jobs->threads);
    PURR_CHECK(shared > TICKS / 2);
    PURR_CHECK(sequence == TARGETS_HASH);
    b3t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
