// Bodies out of the world while their entity has Off (off.purr): out of Box3D's world and moved by nothing, found by no
// query, what touched them parted; back where their component says, awake, with its speeds (one written while out
// among them), touching again; a body whose BodySettings keep it out stays out when its Off goes; a Target sends a body
// that's out nowhere; and a match set back to a snapshot of a tick with bodies out, or whose C world is made again
// from the match's state before every tick, or whose steps are shared out on the tick's threads, has the same hashes
// tick by tick. Native and web pin the same hashes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "offs.h"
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
bool b3t_body_in(int64_t id);
void b3t_share_from(int32_t bodies);
int32_t b3t_shared_steps(void);

// The ticks off_snapshot_replay hashes, from the 4th
#define OFF_HASH UINT64_C(0x192b2fff29495fc0)

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Offs.tick < tick) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static Box3D_Body body(purr_world *w, const purr_entity e)
{
    return purr_get_Box3D_Body(w, e);
}

static bool in(purr_world *w, const purr_entity e)
{
    return b3t_body_in(body(w, e).id);
}

static bool at(const Box3D_Body b, const float x, const float y, const float z)
{
    return b.position.x == x && b.position.y == y && b.position.z == z;
}

static bool near(const float a, const float b)
{
    return a > b - 1e-4f && a < b + 1e-4f;
}

static void say(const char *what, const Box3D_Body b)
{
    printf("    %s: at (%.6f, %.6f, %.6f), going (%g, %g, %g)\n", what, (double)b.position.x, (double)b.position.y,
           (double)b.position.z, (double)b.velocity.x, (double)b.velocity.y, (double)b.velocity.z);
}

// A ball going 3 m/s with no gravity: out from tick 11 to 20, where it was, and back at 21 going as fast from there;
// out again from 31, put and sped at 33 while out, and back at 36 from where it was put, going as it was sped. A box
// with BodySettings going 2 m/s: out from 13 to 27, and back at 28 going as fast, ConfigureBodies bringing it back
PURR_TEST(box3d_off_out_and_back_with_its_speeds)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 10);
    PURR_CHECK(in(&w, w.Offs.ball));
    const Box3D_Body was = body(&w, w.Offs.ball);
    for (int tick = 11; tick <= 20; tick++) {
        tick_to(&w, tick);
        PURR_REQUIRE(!in(&w, w.Offs.ball));
        PURR_REQUIRE(at(body(&w, w.Offs.ball), was.position.x, was.position.y, was.position.z));
    }
    tick_to(&w, 21);
    const Box3D_Body back = body(&w, w.Offs.ball);
    say("the ball back", back);
    PURR_CHECK(in(&w, w.Offs.ball) && !back.asleep);
    PURR_CHECK(back.velocity.x == 3.0f && back.velocity.y == 0 && back.velocity.z == 0);
    PURR_CHECK(near(back.position.x, was.position.x + 3.0f / 60.0f) && back.position.y == was.position.y);

    tick_to(&w, 32);
    PURR_CHECK(!in(&w, w.Offs.ball));
    tick_to(&w, 33);
    PURR_CHECK(!in(&w, w.Offs.ball) && at(body(&w, w.Offs.ball), 0, 5, 4));
    tick_to(&w, 35);
    PURR_CHECK(!in(&w, w.Offs.ball) && at(body(&w, w.Offs.ball), 0, 5, 4));
    tick_to(&w, 36);
    const Box3D_Body put = body(&w, w.Offs.ball);
    say("the ball put while out, back", put);
    PURR_CHECK(in(&w, w.Offs.ball));
    PURR_CHECK(put.velocity.x == 0 && put.velocity.y == 0 && put.velocity.z == 2.0f);
    PURR_CHECK(put.position.x == 0 && put.position.y == 5 && near(put.position.z, 4 + 2.0f / 60.0f));
    purr_world_free(&w);

    start(&w);
    tick_to(&w, 12);
    const Box3D_Body held = body(&w, w.Offs.held);
    for (int tick = 13; tick <= 27; tick++) {
        tick_to(&w, tick);
        PURR_REQUIRE(!in(&w, w.Offs.held));
        PURR_REQUIRE(at(body(&w, w.Offs.held), held.position.x, held.position.y, held.position.z));
    }
    tick_to(&w, 28);
    say("the box with settings back", body(&w, w.Offs.held));
    PURR_CHECK(in(&w, w.Offs.held) && body(&w, w.Offs.held).velocity.z == 2.0f);
    PURR_CHECK(near(body(&w, w.Offs.held).position.z, held.position.z + 2.0f / 60.0f));
    purr_world_free(&w);
}

// A crate at rest on the floor: a ray down meets it; out from tick 41, the touch with the floor parts, the ray meets
// the floor and the crate stays where it was; back at 46, where it was, and touching the floor again
PURR_TEST(box3d_off_parts_and_touches_again)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 40);
    const int touched = w.Offs.touched, parted = w.Offs.parted;
    const Box3D_Body was = body(&w, w.Offs.crate);
    printf("    the crate touched %d times and parted %d by tick 40, resting at %.6f\n", touched, parted, (double)was.position.y);
    PURR_CHECK(touched >= 1 && purr_entity_equal(w.Offs.seen, w.Offs.crate));
    tick_to(&w, 41);
    PURR_CHECK(!in(&w, w.Offs.crate) && w.Offs.parted == parted + 1 && w.Offs.touched == touched);
    PURR_CHECK(purr_entity_equal(w.Offs.seen, w.Offs.floor));
    tick_to(&w, 45);
    PURR_CHECK(purr_entity_equal(w.Offs.seen, w.Offs.floor) && w.Offs.parted == parted + 1);
    PURR_CHECK(at(body(&w, w.Offs.crate), was.position.x, was.position.y, was.position.z));
    tick_to(&w, 47);
    printf("    back: touched %d, parted %d\n", w.Offs.touched, w.Offs.parted);
    PURR_CHECK(in(&w, w.Offs.crate) && w.Offs.touched == touched + 1 && w.Offs.parted == parted + 1);
    PURR_CHECK(purr_entity_equal(w.Offs.seen, w.Offs.crate));
    purr_world_free(&w);
}

// A ball with BodySettings: out from tick 50, its settings saying so; off from 53 to 56 inside that, and still out when
// its Off goes, until its settings say it's in at 60, back going as it went. A kinematic lift sent up by its Target
// every tick: out from 16 to 24, and sent nowhere while out
PURR_TEST(box3d_off_beside_settings_and_targets)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 15);
    const float lift = body(&w, w.Offs.lift).position.y;
    for (int tick = 16; tick <= 24; tick++) {
        tick_to(&w, tick);
        PURR_REQUIRE(!in(&w, w.Offs.lift) && body(&w, w.Offs.lift).position.y == lift);
    }
    tick_to(&w, 25);
    printf("    the lift stayed at %.6f while out, and is at %.6f back\n", (double)lift, (double)body(&w, w.Offs.lift).position.y);
    PURR_CHECK(in(&w, w.Offs.lift) && body(&w, w.Offs.lift).position.y > lift + 0.05f);

    tick_to(&w, 49);
    PURR_CHECK(in(&w, w.Offs.sleeper));
    const Box3D_Body was = body(&w, w.Offs.sleeper);
    for (int tick = 50; tick <= 59; tick++) {
        tick_to(&w, tick);
        PURR_REQUIRE(!in(&w, w.Offs.sleeper));
    }
    tick_to(&w, 60);
    say("the ball with settings back", body(&w, w.Offs.sleeper));
    PURR_CHECK(in(&w, w.Offs.sleeper) && body(&w, w.Offs.sleeper).velocity.x == 1.0f);
    PURR_CHECK(near(body(&w, w.Offs.sleeper).position.x, was.position.x + 1.0f / 60.0f));
    purr_world_free(&w);
}

// The same ticks from a snapshot: the same hashes, with what the package kept and without, and with C's world made
// again from the match's state before every tick. From tick 20's (the ball's Off gone, its body still out, which the
// next tick brings back) and tick 33's (the ball out, put and sped in that tick)
PURR_TEST(box3d_off_snapshot_replay)
{
    enum { TICKS = 120, FIRST = 20 - 4, SECOND = 33 - 4 }; // From the 4th tick
    static uint64_t went[TICKS];
    purr_world w = {0}, saved[2] = {{0}};
    start(&w);
    tick_to(&w, 3);
    uint64_t sequence = 0;
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        sequence = purr_hash_more(sequence, &went[i], sizeof went[i]);
        if (i == FIRST) purr_world_copy(&saved[0], &w);
        if (i == SECOND) purr_world_copy(&saved[1], &w);
    }
    printf("    the %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == OFF_HASH);
    for (int round = 0; round < 6; round++) {
        const int from = round & 1, way = round >> 1; // way 0: kept; 1: nothing kept; 2: C's world made every tick
        b3t_keep(way != 1);
        purr_world b = {0};
        purr_world_copy(&b, &saved[from]);
        for (int i = (from ? SECOND : FIRST) + 1; i < TICKS; i++) {
            if (way == 2) b3t_forget();
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i + 4);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b3t_keep(true);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}

#ifdef BOX3D_TEST_JOBS
// The same ticks with the steps shared out on the tick's threads, where one body awake is enough to share one: each
// tick's hash is one thread's, the 120 from the 4th hash to OFF_HASH, and every tick a body goes out or comes back in
// is a shared step. The joints beside them are off_threads_test.c's
PURR_TEST(box3d_off_on_threads)
{
    enum { TICKS = 120 };
    // The ticks a body goes out or comes back in (off.purr): the ball, the box with settings, the lift, the crate, and
    // the ball with settings (out by them at 50, off at 53, its Off gone at 57, in by them at 60)
    static const int turns[] = {11, 13, 16, 21, 25, 28, 31, 36, 41, 46, 50, 53, 57, 60};
    static bool shared_at[TICKS + 4];
    const purr_jobs *jobs = purr_platform_jobs();
    if (!jobs) {
        printf("    one core: nothing to compare\n");
        return;
    }
    purr_world a = {0}, b = {0};
    start(&a);
    purr_world_init(&b, 1.0f / 60.0f);
    b3t_share_from(1);
    int shared = 0;
    uint64_t sequence = 0;
    for (int i = -3; i < TICKS; i++) { // The pin's ticks are from the 4th
        purr_world_tick(&a);
        const int32_t before = b3t_shared_steps();
        purr_world_tick_on(&b, jobs);
        shared_at[b.Offs.tick] = b3t_shared_steps() > before;
        shared += shared_at[b.Offs.tick];
        const uint64_t hash = purr_world_hash(&b);
        if (purr_world_hash(&a) != hash) printf("    tick %d came out different\n", b.Offs.tick);
        PURR_REQUIRE(purr_world_hash(&a) == hash);
        if (i >= 0) sequence = purr_hash_more(sequence, &hash, sizeof hash);
    }
    printf("    %d of the %d steps on %u threads were shared out\n", shared, TICKS + 3, (unsigned)jobs->threads);
    for (size_t k = 0; k < sizeof turns / sizeof *turns; k++) {
        if (!shared_at[turns[k]]) printf("    tick %d's step wasn't shared out\n", turns[k]);
        PURR_CHECK(shared_at[turns[k]]);
    }
    PURR_CHECK(sequence == OFF_HASH);
    b3t_share_from(0);
    purr_world_free(&a);
    purr_world_free(&b);
}
#endif
