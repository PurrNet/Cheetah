// A body's locks and its `paused` (pause.purr): locked along x it falls and goes nowhere along x, locked along y it goes
// along x and doesn't fall, locked along both and turning none it's still, and one locked as it goes stops along that
// axis at the step and goes on when it's freed; paused, it's out of Box2D's world, found by no query, what touched it
// parted, and its component keeps its speeds, a speed written then setting them and a place written then putting it
// there; back where its component says at those speeds, touching again; an entity that's on again doesn't bring a
// paused body back, and a body paused no more while its entity is off comes back as any other of an entity that was
// off, still; one spawned paused is out until it isn't. A match set back to a snapshot of a tick with a body paused,
// or whose C world is made again from the match's image before every tick, has the same hashes tick by tick. Native and
// web pin the same hashes.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "pauses.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);
bool b2t_body_in(int64_t id);

// The ticks pause_snapshot_replay hashes, from the 4th
#define PAUSE_HASH UINT64_C(0x8cc7e08e4328a502)

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

static void tick_to(purr_world *w, const int tick)
{
    while (w->Pauses.tick < tick) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static Box2D_Body body(purr_world *w, const purr_entity e)
{
    return purr_get_Box2D_Body(w, e);
}

static bool in(purr_world *w, const purr_entity e)
{
    return b2t_body_in(body(w, e).id);
}

static void say(const char *what, const Box2D_Body b)
{
    printf("    %s: at (%.6f, %.6f) turned %g, going (%g, %g) spinning %g, %s\n", what, (double)b.position.x,
           (double)b.position.y, (double)b.angle, (double)b.velocity.x, (double)b.velocity.y, (double)b.spin,
           b.asleep ? "asleep" : "awake");
}

// Locked along x from the start, going (3, 0): it falls, at x -30 to the bit, going nothing along x; locked along y,
// going (3, 0) with gravity: 3 m/s along x and at y 20 to the bit; locked along both and turning none, going (3, 1)
// and spinning 2: where it was, going and spinning nothing
PURR_TEST(box2d_locks_hold_their_axes)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 10);
    const Box2D_Body upright = body(&w, w.Pauses.upright), level = body(&w, w.Pauses.level), pinned = body(&w, w.Pauses.pinned);
    say("locked along x", upright);
    say("locked along y", level);
    say("locked along both", pinned);
    PURR_CHECK(upright.position.x == -30 && upright.velocity.x == 0 && upright.position.y < 19.9f && upright.velocity.y < -1);
    PURR_CHECK(level.position.y == 20 && level.velocity.y == 0 && level.velocity.x == 3 && level.position.x > -25 + 0.49f);
    PURR_CHECK(pinned.position.x == -20 && pinned.position.y == 20 && pinned.angle == 0);
    PURR_CHECK(pinned.velocity.x == 0 && pinned.velocity.y == 0 && pinned.spin == 0);
    purr_world_free(&w);
}

// Going (3, 0) with no gravity: locked along x at tick 10, it goes nothing from that step, where that step left it;
// freed at 20 and sent (2, 1), it goes so from that step
PURR_TEST(box2d_a_lock_set_and_taken_off)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 9);
    const Box2D_Body was = body(&w, w.Pauses.late);
    PURR_CHECK(was.velocity.x == 3);
    tick_to(&w, 10);
    const Box2D_Body locked = body(&w, w.Pauses.late);
    say("locked at tick 10", locked);
    PURR_CHECK(locked.velocity.x == 0 && locked.velocity.y == 0 && locked.position.x == was.position.x);
    tick_to(&w, 19);
    PURR_CHECK(body(&w, w.Pauses.late).position.x == was.position.x && body(&w, w.Pauses.late).position.y == was.position.y);
    tick_to(&w, 20);
    const Box2D_Body freed = body(&w, w.Pauses.late);
    say("freed at tick 20", freed);
    PURR_CHECK(freed.velocity.x == 2 && freed.velocity.y == 1 && freed.position.x > was.position.x);
    purr_world_free(&w);
}

// No gravity, going (3, 0) and spinning 1: paused from tick 10, out of the world, where it was, with its speeds; sent
// (0, 2) at 15, it says so and stays; put at (1, 5) at 16, it's there; back at 20, from there at (0, 2), spinning 1
PURR_TEST(box2d_paused_keeps_its_speeds)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 9);
    PURR_CHECK(in(&w, w.Pauses.ball));
    const Box2D_Body was = body(&w, w.Pauses.ball);
    for (int tick = 10; tick <= 14; tick++) {
        tick_to(&w, tick);
        const Box2D_Body b = body(&w, w.Pauses.ball);
        PURR_REQUIRE(!in(&w, w.Pauses.ball));
        PURR_REQUIRE(b.position.x == was.position.x && b.position.y == was.position.y && b.angle == was.angle);
        PURR_REQUIRE(b.velocity.x == 3 && b.velocity.y == 0 && b.spin == 1);
    }
    tick_to(&w, 15);
    say("the ball sent (0, 2) while paused", body(&w, w.Pauses.ball));
    PURR_CHECK(!in(&w, w.Pauses.ball) && body(&w, w.Pauses.ball).velocity.x == 0 && body(&w, w.Pauses.ball).velocity.y == 2);
    PURR_CHECK(body(&w, w.Pauses.ball).position.x == was.position.x && body(&w, w.Pauses.ball).position.y == was.position.y);
    tick_to(&w, 16);
    say("the ball put at (1, 5) while paused", body(&w, w.Pauses.ball));
    PURR_CHECK(body(&w, w.Pauses.ball).position.x == 1 && body(&w, w.Pauses.ball).position.y == 5);
    PURR_CHECK(body(&w, w.Pauses.ball).velocity.y == 2 && body(&w, w.Pauses.ball).spin == 1);
    tick_to(&w, 19);
    PURR_CHECK(!in(&w, w.Pauses.ball) && body(&w, w.Pauses.ball).position.y == 5);
    tick_to(&w, 20);
    const Box2D_Body back = body(&w, w.Pauses.ball);
    say("the ball back", back);
    PURR_CHECK(in(&w, w.Pauses.ball) && !back.asleep && back.velocity.x == 0 && back.velocity.y == 2 && back.spin == 1);
    PURR_CHECK(back.position.x == 1 && back.position.y > 5 + 0.03f && back.position.y < 5 + 0.04f && back.angle > 0);
    purr_world_free(&w);
}

// A crate at rest on the floor: a ray down meets it; paused at tick 40, the touch with the floor parts and the ray meets
// the floor; back at 45, where it was, and touching the floor again
PURR_TEST(box2d_paused_parts_and_touches_again)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 39);
    const int touched = w.Pauses.touched, parted = w.Pauses.parted;
    const Box2D_Body was = body(&w, w.Pauses.crate);
    PURR_CHECK(touched >= 1 && purr_entity_equal(w.Pauses.seen, w.Pauses.crate));
    tick_to(&w, 40);
    PURR_CHECK(!in(&w, w.Pauses.crate) && w.Pauses.parted == parted + 1 && w.Pauses.touched == touched);
    PURR_CHECK(purr_entity_equal(w.Pauses.seen, w.Pauses.floor));
    tick_to(&w, 44);
    const Box2D_Body out = body(&w, w.Pauses.crate);
    PURR_CHECK(out.position.x == was.position.x && out.position.y == was.position.y && out.angle == was.angle);
    tick_to(&w, 45);
    printf("    back: touched %d, parted %d\n", w.Pauses.touched, w.Pauses.parted);
    PURR_CHECK(in(&w, w.Pauses.crate) && w.Pauses.touched == touched + 1 && w.Pauses.parted == parted + 1);
    PURR_CHECK(purr_entity_equal(w.Pauses.seen, w.Pauses.crate));
    purr_world_free(&w);
}

// Going (2, 0): paused at tick 50 and its entity off from 52, the body stays out when the entity is on again at 55, with
// its speed, and is back at 60, when it's paused no more, going so. The other, its entity off from 70 and paused then
// too, paused no more at 72 while it's off: its speed is gone, as an off one's is, and it's back at 75, still
PURR_TEST(box2d_paused_and_off)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 55);
    const Box2D_Body held = body(&w, w.Pauses.twin);
    say("the twin on again, paused", held);
    PURR_CHECK(!in(&w, w.Pauses.twin) && held.velocity.x == 2);
    tick_to(&w, 59);
    PURR_CHECK(!in(&w, w.Pauses.twin) && body(&w, w.Pauses.twin).position.x == held.position.x);
    tick_to(&w, 60);
    const Box2D_Body back = body(&w, w.Pauses.twin);
    say("the twin paused no more", back);
    PURR_CHECK(in(&w, w.Pauses.twin) && back.velocity.x == 2 && back.position.x > held.position.x);
    tick_to(&w, 71);
    PURR_CHECK(!in(&w, w.Pauses.other) && body(&w, w.Pauses.other).velocity.x == 2);
    tick_to(&w, 74);
    const Box2D_Body off = body(&w, w.Pauses.other);
    say("the other paused no more, off", off);
    PURR_CHECK(!in(&w, w.Pauses.other) && off.velocity.x == 0);
    tick_to(&w, 75);
    const Box2D_Body on = body(&w, w.Pauses.other);
    say("the other on again", on);
    PURR_CHECK(in(&w, w.Pauses.other) && on.velocity.x == 0 && on.position.x == off.position.x);
    purr_world_free(&w);
}

// Spawned paused, going (1, 0) with no gravity: out, where it was spawned, going so, until it's paused no more at 30,
// and then going so from there
PURR_TEST(box2d_spawned_paused)
{
    purr_world w = {0};
    start(&w);
    tick_to(&w, 29);
    const Box2D_Body was = body(&w, w.Pauses.ghost);
    PURR_CHECK(!in(&w, w.Pauses.ghost) && was.position.x == 20 && was.position.y == 10 && was.velocity.x == 1);
    tick_to(&w, 30);
    const Box2D_Body back = body(&w, w.Pauses.ghost);
    say("the ghost back", back);
    PURR_CHECK(in(&w, w.Pauses.ghost) && back.velocity.x == 1 && back.position.x > 20);
    purr_world_free(&w);
}

// The same ticks from a snapshot: the same hashes, with what the package kept and without, and with C's world made
// again from the match's image before every tick. From tick 12's (the ball paused) and tick 56's (the twin's entity on
// again, the body paused still)
PURR_TEST(box2d_pause_snapshot_replay)
{
    enum { TICKS = 100, FIRST = 12 - 4, SECOND = 56 - 4 }; // From the 4th tick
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
    PURR_CHECK(sequence == PAUSE_HASH);
    for (int round = 0; round < 6; round++) {
        const int from = round & 1, way = round >> 1; // way 0: kept; 1: nothing kept; 2: C's world made every tick
        b2t_keep(way != 1);
        purr_world b = {0};
        purr_world_copy(&b, &saved[from]);
        for (int i = (from ? SECOND : FIRST) + 1; i < TICKS; i++) {
            if (way == 2) b2t_forget();
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i + 4);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        purr_world_free(&b);
    }
    b2t_keep(true);
    purr_world_free(&saved[0]);
    purr_world_free(&saved[1]);
    purr_world_free(&w);
}
