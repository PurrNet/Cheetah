// A physics package in a game whose code sets the match's time scale (box3d/test/time_scale.purr,
// box2d/test/time_scale.purr): the package holds the step in a tick the scale gives none (each package's held.inc). The
// test sets the scale between ticks, as a command would, in Purr's Time.Scale.
//
// Paused, the step is held: nothing moves, and a world nothing was done to keeps its stamp; set going again, the bodies
// go on as a match that never paused, to the bit, tick for tick of the step. A touch the last step said isn't said again
// in a tick the step is held, though code moved a body then, which goes where it was put and stays there until the
// next step, and then falls. At half the scale the step is every other tick, and the bodies are where a match at the
// whole scale has them at half the ticks, to the bit. A match set back to a snapshot of a paused tick, before and
// after a write the hold took in, has the same hashes tick by tick: with what the package kept, without, and with C's
// world made again from the match's own every tick.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "purr_test.h"
#include "time_scale.h"

#define DT (1.0f / 60.0f)

#if TIME_SCALE_3D
typedef Box3D_Body BODY;
#define BODY_GET purr_get_Box3D_Body
#define BODY_SET purr_set_Box3D_Body
#define PHYSICS Box3D_Physics
#define NAME(what) box3d_time_scale_##what
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
#define CHECK_IMAGES() b3t_check(true, true)
#define FORGET() b3t_forget()
#define KEEP(on) b3t_keep(on)

static bool same_body(const BODY a, const BODY b)
{
    return memcmp(&a.position, &b.position, sizeof a.position) == 0 && memcmp(&a.rotation, &b.rotation, sizeof a.rotation) == 0 &&
           memcmp(&a.velocity, &b.velocity, sizeof a.velocity) == 0 &&
           memcmp(&a.angularVelocity, &b.angularVelocity, sizeof a.angularVelocity) == 0;
}
#else
typedef Box2D_Body BODY;
#define BODY_GET purr_get_Box2D_Body
#define BODY_SET purr_set_Box2D_Body
#define PHYSICS Box2D_Physics
#define NAME(what) box2d_time_scale_##what
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);
#define CHECK_IMAGES() b2t_check(true, true)
#define FORGET() b2t_forget()
#define KEEP(on) b2t_keep(on)

static bool same_body(const BODY a, const BODY b)
{
    return memcmp(&a.position, &b.position, sizeof a.position) == 0 && memcmp(&a.angle, &b.angle, sizeof a.angle) == 0 &&
           memcmp(&a.velocity, &b.velocity, sizeof a.velocity) == 0 && memcmp(&a.spin, &b.spin, sizeof a.spin) == 0;
}
#endif

static float height(const BODY b) { return b.position.y; }
static float falling(const BODY b) { return b.velocity.y; }
#define NAMED_TEST(name) PURR_TEST(name) // NAME expanded first

static void start(purr_world *w)
{
    CHECK_IMAGES();
    FORGET();
    KEEP(true);
    purr_world_init(w, DT);
}

static void tick(purr_world *w)
{
    purr_world_tick(w);
    (void)purr_world_hash(w);
}

static void tick_to(purr_world *w, const int to)
{
    while (w->Scaled.tick < to) tick(w);
}

static BODY ball(purr_world *w)
{
    return BODY_GET(w, w->Scaled.ball);
}

static BODY crate(purr_world *w)
{
    return BODY_GET(w, w->Scaled.crate);
}

// The tick the ball first touches the floor in, at the whole scale
static int landing(void)
{
    purr_world w = {0};
    start(&w);
    while (w.Scaled.touched == 0 && w.Scaled.tick < 200) tick(&w);
    const int at = w.Scaled.tick;
    purr_world_free(&w);
    return at;
}

// Ten ticks at the whole scale, thirty paused, and then on: each paused tick has the ball where tick 10 left it, the
// world's stamp as it was, and no fixed step; and each tick after has it where a match that never paused has it after
// as many steps, to the bit, its touches with it (it lands in those)
NAMED_TEST(NAME(paused_holds_the_step))
{
    enum { BEFORE = 10, PAUSED = 30, AFTER = 40 };
    static BODY whole[BEFORE + AFTER + 1];
    static int touched[BEFORE + AFTER + 1];
    purr_world r = {0};
    start(&r);
    for (int i = 1; i <= BEFORE + AFTER; i++) {
        tick(&r);
        whole[i] = ball(&r);
        touched[i] = r.Scaled.touched;
    }
    purr_world_free(&r);
    PURR_REQUIRE(touched[BEFORE] == 0 && touched[BEFORE + AFTER] >= 1); // It lands after the pause

    purr_world w = {0};
    start(&w);
    tick_to(&w, BEFORE);
    PURR_REQUIRE(same_body(ball(&w), whole[BEFORE]));
    const int64_t stamp = w.PHYSICS.stamp;
    w.Time_Scale.value = 0;
    for (int i = 0; i < PAUSED; i++) {
        tick(&w);
        PURR_REQUIRE(w.Scaled.steps == BEFORE);
        PURR_REQUIRE(same_body(ball(&w), whole[BEFORE]));
        PURR_REQUIRE(w.PHYSICS.stamp == stamp && !w.PHYSICS.moved);
        PURR_REQUIRE(w.Time.delta == 0);
    }
    w.Time_Scale.value = 1;
    for (int i = 1; i <= AFTER; i++) {
        tick(&w);
        if (!same_body(ball(&w), whole[BEFORE + i])) printf("    %d ticks after the pause, the ball isn't where it would be\n", i);
        PURR_REQUIRE(same_body(ball(&w), whole[BEFORE + i]));
        PURR_REQUIRE(w.Scaled.touched == touched[BEFORE + i]);
    }
    printf("    paused %d ticks at tick %d: the ball lands as it would have, %d ticks later\n", PAUSED, BEFORE, PAUSED);
    purr_world_free(&w);
}

// A character riding a rising lift stops during the pause. The first step back at the old speed
// must send that speed to the physics world again, even though it matches the last moving step.
NAMED_TEST(NAME(rider_resumes_at_the_same_speed))
{
    purr_world w = {0};
    start(&w);
    tick(&w);
    BODY rider = ball(&w);
#if TIME_SCALE_3D
    rider.type = Box3D_BodyType_Kinematic;
    rider.angularVelocity.y = 0;
#else
    rider.type = Box2D_BodyType_Kinematic;
    rider.spin = 0;
#endif
    rider.velocity.y = 3;
    BODY_SET(&w, w.Scaled.ball, rider);
    tick(&w);
    rider = ball(&w);
    const float y = height(rider);
    PURR_REQUIRE(rider.velocity.y == 3);
    w.Time_Scale.value = 0;
    rider.velocity.y = 0;
    BODY_SET(&w, w.Scaled.ball, rider);
    tick(&w);
    tick(&w);
    rider = ball(&w);
    PURR_REQUIRE(height(rider) == y && rider.velocity.y == 0);
    w.Time_Scale.value = 1;
    rider.velocity.y = 3;
    BODY_SET(&w, w.Scaled.ball, rider);
    tick(&w);
    PURR_REQUIRE(height(ball(&w)) > y + 0.049f && height(ball(&w)) < y + 0.051f);
    purr_world_free(&w);
}

// Paused the tick after the ball lands, with the crate put 4 m up five ticks in: the landing is said once, the crate
// is where it was put and stays there with the speed it had, its world's stamp another from that tick, and once the
// scale is 1 again the crate falls
NAMED_TEST(NAME(a_touch_is_said_once_and_a_write_is_taken))
{
    const int landed = landing();
    purr_world w = {0};
    start(&w);
    tick_to(&w, landed);
    PURR_REQUIRE(w.Scaled.touched == 1);
    const int parted = w.Scaled.parted;
    const BODY lying = ball(&w);
    const float going = falling(crate(&w));
    w.Scaled.liftAt = landed + 5;
    w.Time_Scale.value = 0;
    int64_t stamp = w.PHYSICS.stamp;
    for (int i = 1; i <= 20; i++) {
        tick(&w);
        PURR_REQUIRE(w.Scaled.touched == 1 && w.Scaled.parted == parted);
        PURR_REQUIRE(same_body(ball(&w), lying));
        if (w.Scaled.tick == landed + 5) {
            PURR_REQUIRE(w.PHYSICS.moved && w.PHYSICS.stamp != stamp); // The write, taken in
            stamp = w.PHYSICS.stamp;
        } else {
            PURR_REQUIRE(!w.PHYSICS.moved && w.PHYSICS.stamp == stamp);
        }
        // Put up with the speed it had (what resting on the floor left it), as a Rigidbody's position written is
        if (w.Scaled.tick >= landed + 5) PURR_REQUIRE(height(crate(&w)) == 4.5f && falling(crate(&w)) == going);
    }
    w.Time_Scale.value = 1;
    for (int i = 0; i < 5; i++) tick(&w);
    printf("    the crate put up while paused: at %.4f, going %.4f, five ticks after the pause\n", (double)height(crate(&w)),
           (double)falling(crate(&w)));
    PURR_CHECK(height(crate(&w)) < 4.5f && falling(crate(&w)) < 0);
    PURR_CHECK(w.Scaled.touched == 1);
    purr_world_free(&w);
}

// At half the scale from the first tick: the step is every other tick, and after 2k ticks the bodies are where a
// match at the whole scale has them after k, to the bit
NAMED_TEST(NAME(half_steps_every_other_tick))
{
    enum { STEPS = 45 };
    static BODY whole[STEPS + 1], crates[STEPS + 1];
    purr_world r = {0};
    start(&r);
    for (int i = 1; i <= STEPS; i++) {
        tick(&r);
        whole[i] = ball(&r);
        crates[i] = crate(&r);
    }
    const int touched = r.Scaled.touched;
    purr_world_free(&r);
    purr_world w = {0};
    start(&w);
    w.Time_Scale.value = 0.5f;
    for (int i = 1; i <= 2 * STEPS; i++) {
        tick(&w);
        PURR_REQUIRE(w.Scaled.steps == i / 2);
        if (i % 2) continue;
        if (!same_body(ball(&w), whole[i / 2])) printf("    tick %d at half isn't step %d at the whole scale\n", i, i / 2);
        PURR_REQUIRE(same_body(ball(&w), whole[i / 2]) && same_body(crate(&w), crates[i / 2]));
    }
    printf("    %d ticks at half the scale: %d steps, the ball where %d whole ticks leave it\n", 2 * STEPS, w.Scaled.steps, STEPS);
    PURR_CHECK(w.Scaled.steps == STEPS && w.Scaled.touched == touched);
    purr_world_free(&w);
}

// The scale each tick of the replay has: paused from tick 11 to 25, the whole scale before and after. Set from the
// tick the world is at, so a world set back to a snapshot has the same
static void drive(purr_world *w)
{
    const int next = w->Scaled.tick + 1;
    w->Time_Scale.value = next >= 11 && next <= 25 ? 0.0f : 1.0f;
}

// From tick 12's snapshot (paused) and tick 16's (paused, the crate's lift at 15 taken in), the same hashes tick by tick
// to 70: with what the package kept, without, and with C's world made again from the match's own before every tick. In
// 2D the crate is pushed at 14 too, paused: the push is the world's in that tick, as a write is, and not one kept in C
// for the next step (bridge.c, push_old), which a world made again from the match's would lose
NAMED_TEST(NAME(snapshot_replay))
{
    enum { TICKS = 70, FIRST = 12, SECOND = 16 };
    static uint64_t went[TICKS + 1];
    purr_world w = {0}, saved[2] = {{0}};
    start(&w);
    w.Scaled.liftAt = 15;
#if !TIME_SCALE_3D
    w.Scaled.pushAt = 14;
#endif
    for (int i = 1; i <= TICKS; i++) {
        drive(&w);
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        if (i == FIRST) purr_world_copy(&saved[0], &w);
        if (i == SECOND) purr_world_copy(&saved[1], &w);
    }
    PURR_CHECK(height(crate(&w)) < 4.5f); // It fell once the pause was over
#if !TIME_SCALE_3D
    printf("    the crate pushed while paused: at x %.4f by tick %d\n", (double)crate(&w).position.x, TICKS);
    PURR_CHECK(crate(&w).position.x > 6); // ...going along x as it fell, by the push given while paused
#endif
    for (int round = 0; round < 6; round++) {
        const int from = round & 1, way = round >> 1; // way 0: kept; 1: nothing kept; 2: C's world made every tick
        KEEP(way != 1);
        purr_world b = {0};
        purr_world_copy(&b, &saved[from]);
        for (int i = (from ? SECOND : FIRST) + 1; i <= TICKS; i++) {
            if (way == 2) FORGET();
            drive(&b);
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    KEEP(true);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}

#if TIME_SCALE_3D
// An impulse a paused tick gives the floor leaves the world's memory as it was, under a stamp of its own. The match set
// back to before it, whose memory is the same, goes on under the stamp it had
PURR_TEST(box3d_time_scale_same_memory_another_stamp)
{
    enum { PAUSED_AT = 12 };
    purr_world saved = {0}, plain = {0}, pushed = {0}, back = {0};
    start(&saved);
    while (saved.Scaled.tick < PAUSED_AT) {
        drive(&saved);
        tick(&saved);
    }
    purr_world_copy(&plain, &saved);
    drive(&plain);
    purr_world_tick(&plain);

    purr_world_copy(&pushed, &saved);
    BODY floor = BODY_GET(&pushed, pushed.Scaled.floor);
    floor.impulse.y = 1;
    BODY_SET(&pushed, pushed.Scaled.floor, floor);
    drive(&pushed);
    purr_world_tick(&pushed);
    PURR_REQUIRE(pushed.PHYSICS.stamp != saved.PHYSICS.stamp);

    purr_world_copy(&back, &saved);
    drive(&back);
    purr_world_tick(&back);
    PURR_CHECK(back.PHYSICS.stamp == plain.PHYSICS.stamp);
    PURR_CHECK(purr_world_hash(&back) == purr_world_hash(&plain));
    purr_world_free(&saved);
    purr_world_free(&plain);
    purr_world_free(&pushed);
    purr_world_free(&back);
}
#endif
