// What a game does with the Box3D package (course.purr): systems ordered
// against the step, what a view sees of a body, an impulse given where a body
// is spawned, bodies at rest that code moves, gravity that changes, and
// sensors.
//
// Every image that's written as what changed of the last one is compared with
// the image written whole (b3t_check), as in the package's other tests: what
// these do to a world, they do to bodies that are asleep or never move.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "course.h"
#include "purr/math.h"
#include "purr/net.h"
#include "purr/time.h"
#include "purr/resident.h"
#include "purr_test.h"

// What the match holds of Box3D's state: the pages its resident keeps (purr/resident.h), in bytes
static int physics_bytes(const purr_world *w)
{
    return w->Box3D_Physics.state.pages ? (int)w->Box3D_Physics.state.pages->count * PURR_ARENA_PAGE : 0;
}


// bridge.c
void b3t_forget(void);
void b3t_narrow(bool on);
void b3t_check(bool on, bool whenever);
void b3t_images(int32_t *whole, int32_t *in_parts);
uint64_t b3t_image_hash(void);
int32_t b3t_restores(void);
int32_t b3t_rebuilds(void);

#define DT (1.0f / 60.0f)

static purr_world a;

static void start(purr_world *w, const Case which)
{
    b3t_forget();
    b3t_check(true, true);
    purr_world_init(w, DT);
    w->Course.which = which;
}

static void tick(purr_world *w, const int ticks)
{
    for (int i = 0; i < ticks; i++) purr_world_tick(w);
}

typedef bool has_fn(const purr_world *, purr_entity);

// The one entity with this component
static purr_entity the(const purr_world *w, has_fn *has)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (has(w, e)) return e;
    }
    return (purr_entity){0};
}

static Box3D_Body body_of(const purr_world *w, has_fn *has)
{
    return purr_get_Box3D_Body(w, the(w, has));
}

static bool near(const float x, const float y)
{
    return purr_abs_f(x - y) < 0.001f;
}

// ---------------------------------------------------------------------------
// Systems ordered against the step

PURR_TEST(box3d_orders_a_games_systems)
{
    start(&a, Case_Order);
    tick(&a, 2); // The bodies are spawned in the first tick, and made in the second
    Box3D_Body early = body_of(&a, purr_has_Early);
    Box3D_Body late = body_of(&a, purr_has_Late);
    PURR_CHECK(early.velocity.x == 1.0f && near(early.position.x, DT));
    PURR_CHECK(late.velocity.x == 1.0f && late.position.x == 0.0f);
    tick(&a, 1);
    early = body_of(&a, purr_has_Early);
    late = body_of(&a, purr_has_Late);
    PURR_CHECK(early.velocity.x == 2.0f && near(early.position.x, 3.0f * DT));
    PURR_CHECK(late.velocity.x == 2.0f && near(late.position.x, DT));
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// What a view sees

static purr_world b;
static purr_world previous;
static purr_local local;
static purr_views views;

static void put(purr_world *w, has_fn *has, const Box3D_Body body)
{
    purr_set_Box3D_Body(w, the(w, has), body);
}

// How alike two rotations are: 1 for the same one, less for others
static float alike(const purr_quaternion p, const purr_quaternion q)
{
    return purr_abs_f(purr_dot_q(purr_normalize_q(p), purr_normalize_q(q)));
}

PURR_TEST(box3d_views_see_a_body_between_two_ticks)
{
    start(&a, Case_Turning);
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    tick(&a, 40);
    purr_world_copy(&previous, &a);
    purr_world_tick(&a);
    const purr_quaternion was = body_of(&previous, purr_has_Spinner).rotation;
    const purr_quaternion is = body_of(&a, purr_has_Spinner).rotation;
    purr_frame(&a, &previous, 0.5f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(alike(was, is) < 0.99999f);
    PURR_CHECK(near(alike(local.Seen.rotation, was), alike(local.Seen.rotation, is)));
    PURR_CHECK(alike(local.Seen.rotation, was) > alike(was, is));
    PURR_CHECK(near(local.Seen.position.y, 5.0f));
    purr_local_free(&local);
    purr_world_free(&a);
    purr_world_free(&previous);
}

// The match says a body is somewhere else than this machine drew it, as the
// server does of what a client predicted: what a view sees doesn't jump there.
// It's where it was drawn, and gets to where the match says over a few frames.
PURR_TEST(box3d_views_glide_through_a_correction)
{
    start(&a, Case_Turning);
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    tick(&a, 30);
    purr_world_copy(&previous, &a);
    purr_world_tick(&a);
    const Box3D_Body drawn = body_of(&a, purr_has_Spinner);
    purr_frame(&a, &previous, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Seen.position.x == drawn.position.x && alike(local.Seen.rotation, drawn.rotation) > 0.99999f);

    purr_world_copy(&b, &a);
    Box3D_Body said = drawn;
    said.position.x += 1.0f;
    said.rotation = purr_mul_q(purr_axisangle_q(purr_f3(0.0f, 1.0f, 0.0f), 1.0f), drawn.rotation);
    put(&b, purr_has_Spinner, said);
    const uint64_t hash = purr_world_hash(&b);
    const purr_view_correction correction = {.before = &a, .before_previous = &previous, .after = &b,
        .after_previous = &previous, .alpha = 1.0f};
    purr_local_correct(&local, &correction);
    purr_frame(&b, &previous, 1.0f, NULL, NULL, 1.0f, &local, &views);
    printf("    drawn at %g, and said to be at %g and turned a radian more: a view sees it at %g, turned %g of the way", (double)drawn.position.x,
           (double)said.position.x, (double)local.Seen.position.x,
           (double)(2.0f * purr_acos_f(purr_min_f(1.0f, alike(local.Seen.rotation, drawn.rotation)))));
    PURR_CHECK(near(local.Seen.position.x, drawn.position.x) && alike(local.Seen.rotation, drawn.rotation) > 0.9999f);
    purr_local_frame_time(&local, 0.075f);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&local, 0.075f, 0.075f);
#endif
    purr_frame(&b, &previous, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const float turned = 2.0f * purr_acos_f(purr_min_f(1.0f, alike(local.Seen.rotation, drawn.rotation)));
    printf(", then at %g and %g\n", (double)local.Seen.position.x, (double)turned);
    PURR_CHECK(near(local.Seen.position.x, drawn.position.x + 0.5f) && purr_abs_f(turned - 0.5f) < 0.01f);
    PURR_CHECK(near(alike(local.Seen.rotation, drawn.rotation), alike(local.Seen.rotation, said.rotation)));
    PURR_CHECK(purr_world_hash(&b) == hash && body_of(&b, purr_has_Spinner).position.x == said.position.x);
    purr_local_free(&local);
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&previous);
}

// ---------------------------------------------------------------------------
// An impulse where a body is spawned

PURR_TEST(box3d_gives_a_new_body_its_impulse)
{
    start(&a, Case_Impulse);
    tick(&a, 2);
    const Box3D_Body thrown = body_of(&a, purr_has_Thrown);
    printf("    spawned with an impulse of 3000 and an angular one of 500, a crate goes at %g and turns at %g\n", (double)thrown.velocity.x,
           (double)thrown.angularVelocity.z);
    PURR_CHECK(near(thrown.velocity.x, 3.0f) && thrown.velocity.y == 0.0f && near(thrown.angularVelocity.z, 3.0f));
    PURR_CHECK(thrown.impulse.x == 0.0f && thrown.angularImpulse.z == 0.0f); // Given, once
    tick(&a, 1);
    const Box3D_Body nudged = body_of(&a, purr_has_Nudged);
    PURR_CHECK(nudged.velocity.x == thrown.velocity.x && nudged.velocity.y == thrown.velocity.y
               && nudged.angularVelocity.z == thrown.angularVelocity.z);
    tick(&a, 30);
    PURR_CHECK(body_of(&a, purr_has_Thrown).velocity.x == thrown.velocity.x); // And not again
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// Bodies at rest

// Ticks until a tick steps nothing, and whether one came within `most`
static bool rests(purr_world *w, const int most)
{
    for (int i = 0; i < most; i++) {
        purr_world_tick(w);
        if (!w->Box3D_Physics.moved) return true;
    }
    return false;
}

// A world at rest that nothing is done to: no tick steps it, so its state is
// the one it was at
static bool stays(purr_world *w)
{
    const int64_t stamp = w->Box3D_Physics.stamp;
    bool still = true;
    for (int i = 0; i < 60; i++) {
        purr_world_tick(w);
        still = still && !w->Box3D_Physics.moved && w->Box3D_Physics.stamp == stamp;
    }
    return still;
}

PURR_TEST(box3d_wakes_a_body_that_code_moves)
{
    start(&a, Case_Rest);
    PURR_REQUIRE(rests(&a, 600));
    PURR_CHECK(stays(&a));

    Box3D_Body sleeper = body_of(&a, purr_has_Sleeper);
    PURR_CHECK(near(sleeper.position.y, 0.5f));
    sleeper.position.y = 5.0f;
    put(&a, purr_has_Sleeper, sleeper);
    tick(&a, 20);
    PURR_CHECK(a.Box3D_Physics.moved);
    const float falling = body_of(&a, purr_has_Sleeper).position.y;
    printf("    a sleeping crate put at 5 is at %g a third of a second later\n", (double)falling);
    PURR_CHECK(falling < 4.9f && body_of(&a, purr_has_Sleeper).velocity.y < -1.0f);
    PURR_REQUIRE(rests(&a, 600));
    PURR_CHECK(near(body_of(&a, purr_has_Sleeper).position.y, 0.5f));
    PURR_CHECK(stays(&a));

    Box3D_Body tilted = body_of(&a, purr_has_Tilted);
    const purr_quaternion turned = purr_axisangle_q(purr_f3(0.0f, 0.0f, 1.0f), 0.5f);
    tilted.rotation = turned;
    put(&a, purr_has_Tilted, tilted);
    tick(&a, 5);
    PURR_CHECK(a.Box3D_Physics.moved);
    PURR_REQUIRE(rests(&a, 600));
    const float lies = alike(body_of(&a, purr_has_Tilted).rotation, turned);
    printf("    a sleeping crate turned by 0.5 is %g from how it was turned once it's at rest\n",
           (double)(2.0f * purr_acos_f(purr_min_f(1.0f, lies))));
    PURR_CHECK(lies < 0.99f);

    // A body that never moves, moved from under a crate asleep on it: the crate falls to the floor
    PURR_CHECK(body_of(&a, purr_has_Rider).position.y > 3.0f);
    Box3D_Body ledge = body_of(&a, purr_has_Ledge);
    ledge.position.x = 14.0f;
    put(&a, purr_has_Ledge, ledge);
    PURR_REQUIRE(rests(&a, 600));
    const Box3D_Body rider = body_of(&a, purr_has_Rider);
    printf("    a crate asleep on a ledge that's moved away comes to rest at %g\n", (double)rider.position.y);
    PURR_CHECK(near(rider.position.y, 0.5f));
    PURR_CHECK(body_of(&a, purr_has_Ledge).position.x == 14.0f);
    PURR_CHECK(stays(&a));
    purr_world_free(&a);
}

PURR_TEST(box3d_gravity_that_changes_wakes_the_world)
{
    start(&a, Case_Rest);
    PURR_REQUIRE(rests(&a, 600));
    const int64_t stamp = a.Box3D_Physics.stamp;
    PURR_CHECK(stays(&a));

    a.Box3D_Physics.gravity = purr_f3(0.0f, 10.0f, 0.0f);
    purr_world_tick(&a);
    PURR_CHECK(a.Box3D_Physics.moved && a.Box3D_Physics.stamp != stamp); // Stepped, though nothing was awake
    tick(&a, 30);
    const Box3D_Body sleeper = body_of(&a, purr_has_Sleeper);
    printf("    with gravity turned upwards, a crate that slept on the floor is at %g half a second later\n", (double)sleeper.position.y);
    PURR_CHECK(sleeper.position.y > 1.0f && sleeper.velocity.y > 1.0f);
    PURR_CHECK(body_of(&a, purr_has_Rider).position.y > 4.2f);

    a.Box3D_Physics.gravity = purr_f3(0.0f, -10.0f, 0.0f);
    PURR_REQUIRE(rests(&a, 900));
    PURR_CHECK(body_of(&a, purr_has_Sleeper).position.y < 2.0f);
    PURR_CHECK(stays(&a));
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// Sensors

// The match of sensors after its 330 ticks, on every platform and in every
// configuration: what a sensor holds of its visitors is in Box3D's image.
#define SENSORS_HASH UINT64_C(0x36b15308eabf9875)
#define SENSORS_IMAGES_HASH UINT64_C(0x69cd087b1b7a982b)

enum { SENSOR_TICKS = 330, LOOK = 150, SPRING = 250, RELEASE = 280 };

static Heard heard_by(const purr_world *w, has_fn *has)
{
    return purr_get_Heard(w, the(w, has));
}

// The match of sensors, with every tick's hash: the bait goes from its trap at
// one tick and the snare from around its prey at another. With `again`, C's
// world is made from the match's image before every tick. `at_look` is the
// world as it was while the probe was still falling.
static void play_sensors(purr_world *w, uint64_t *hashes, const bool again, purr_world *at_look)
{
    start(w, Case_Sensors);
    for (int i = 0; i < SENSOR_TICKS; i++) {
        w->Course.spring = i == SPRING;
        w->Course.release = i == RELEASE;
        if (again) b3t_forget();
        purr_world_tick(w);
        hashes[i] = purr_world_hash(w);
        if (i == LOOK && at_look) purr_world_copy(at_look, w);
    }
}

PURR_TEST(box3d_sensors_report)
{
    static uint64_t went[SENSOR_TICKS];
    int32_t whole;
    int32_t in_parts;
    b3t_images(&whole, &in_parts);
    const int32_t parts_before = in_parts;
    play_sensors(&a, went, false, &previous);
    b3t_images(&whole, &in_parts);

    const purr_world *w = &previous;
    const Heard gate = heard_by(w, purr_has_Gate);
    const Heard fence = heard_by(w, purr_has_Fence);
    const Heard marble = heard_by(w, purr_has_Marble);
    const Heard shelf = heard_by(w, purr_has_Shelf);
    const Heard probe = heard_by(w, purr_has_Probe);
    const Heard floor = heard_by(w, purr_has_Floor);
    const Heard trap = heard_by(w, purr_has_Trap);
    const Heard bait = heard_by(w, purr_has_Bait);
    printf("    the gate heard %d come and %d go, the marble %d and %d, the probe %d and %d, the shelf %d and %d, the floor %d and %d\n",
           (int)gate.touched, (int)gate.parted, (int)marble.touched, (int)marble.parted, (int)probe.touched, (int)probe.parted,
           (int)shelf.touched, (int)shelf.parted, (int)floor.touched, (int)floor.parted);
    PURR_CHECK(gate.touched == 1 && gate.parted == 1 && gate.gone == 0);
    PURR_CHECK(purr_entity_equal(gate.last, the(w, purr_has_Marble)));
    PURR_CHECK(marble.touched == 2 && marble.parted == 1);
    PURR_CHECK(purr_entity_equal(marble.last, the(w, purr_has_Floor)));
    PURR_CHECK(body_of(w, purr_has_Marble).position.y < 1.0f);
    PURR_CHECK(fence.touched == 0 && fence.parted == 0);
    PURR_CHECK(probe.touched == 2 && probe.parted == 2 && shelf.touched == 1 && shelf.parted == 1);
    PURR_CHECK(purr_entity_equal(shelf.last, the(w, purr_has_Probe)) && purr_entity_equal(probe.last, the(w, purr_has_Floor)));
    PURR_CHECK(body_of(w, purr_has_Probe).position.y < -2.0f); // Nothing stopped it
    PURR_CHECK(trap.touched == 1 && trap.parted == 0 && purr_entity_equal(trap.last, the(w, purr_has_Bait)));
    PURR_CHECK(bait.touched == 2 && bait.parted == 0);
    PURR_CHECK(floor.touched == 4 && floor.parted == 1);

    const Heard trap_after = heard_by(&a, purr_has_Trap);
    const Heard prey = heard_by(&a, purr_has_Prey);
    PURR_CHECK(trap_after.touched == 1 && trap_after.parted == 1 && trap_after.gone == 1);
    PURR_CHECK(purr_entity_equal(trap_after.last, (purr_entity){0}));
    PURR_CHECK(prey.touched == 2 && prey.parted == 1 && prey.gone == 1);
    const Heard floor_after = heard_by(&a, purr_has_Floor);
    PURR_CHECK(floor_after.touched == 4 && floor_after.parted == 2 && floor_after.gone == 1);
    PURR_CHECK(a.Box3D_Physics.bodies == 10 && a.Box3D_Physics.shapes == 10);
    PURR_CHECK(!a.Box3D_Physics.moved); // And it all came to rest
    PURR_CHECK(stays(&a));

    uint64_t images = 0;
    for (int i = 0; i < SENSOR_TICKS; i++) images = purr_hash_more(images, &went[i], sizeof went[i]);
    printf("    the world's hash is %016llx, and its %d images' %016llx; %d of them were written in parts\n",
           (unsigned long long)went[SENSOR_TICKS - 1], (int)SENSOR_TICKS, (unsigned long long)purr_hash_end(images),
           (int)(in_parts - parts_before));
    PURR_CHECK(went[SENSOR_TICKS - 1] == SENSORS_HASH);
    PURR_CHECK(purr_hash_end(images) == SENSORS_IMAGES_HASH);
    PURR_CHECK(in_parts - parts_before > 100); // With sensors in it, an image in parts is still the image written whole

    static uint64_t again[SENSOR_TICKS];
    const int32_t before = b3t_restores();
    b3t_narrow(true);
    play_sensors(&b, again, true, NULL);
    b3t_narrow(false);
    PURR_CHECK(b3t_restores() - before == SENSOR_TICKS - 1); // All but the first, which has no image to make it from
    for (int i = 0; i < SENSOR_TICKS; i++) {
        if (again[i] != went[i]) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(again[i] == went[i]);
    }
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&previous);
}

// ---------------------------------------------------------------------------
// A match played for its hashes, as a host scripts it

typedef void script_fn(purr_world *w, int tick);

// A case for `ticks` ticks, with what a host does before each, and every
// tick's hash. With `again`, C's world is made from the match's image before
// every tick.
static void play(purr_world *w, const Case which, const int ticks, script_fn *script, uint64_t *hashes, const bool again)
{
    start(w, which);
    for (int i = 0; i < ticks; i++) {
        if (script) script(w, i);
        if (again) b3t_forget();
        purr_world_tick(w);
        hashes[i] = purr_world_hash(w);
    }
}

static uint64_t all_of(const uint64_t *hashes, const int count)
{
    uint64_t hash = 0;
    for (int i = 0; i < count; i++) hash = purr_hash_more(hash, &hashes[i], sizeof hashes[i]);
    return purr_hash_end(hash);
}

// The same match with C's world made from the image before every tick, and
// solved 4 contacts at a time: tick for tick the match that never was.
static bool again_the_same(const Case which, const int ticks, script_fn *script, const uint64_t *went)
{
    static uint64_t again[1024];
    b3t_narrow(true);
    play(&b, which, ticks, script, again, true);
    b3t_narrow(false);
    bool same = true;
    for (int i = 0; i < ticks && same; i++) {
        if (again[i] != went[i]) printf("    tick %d came out different\n", i);
        same = again[i] == went[i];
    }
    purr_world_free(&b);
    return same;
}

static int count_of(const purr_world *w, has_fn *has)
{
    int count = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) count += has(w, purr_entity_in_slot(&w->entities, i));
    return count;
}

static const purr_entity nobody = {0};

// ---------------------------------------------------------------------------
// Shapes on entities of their own

#define PARTS_HASH UINT64_C(0x1ffa0e448bddd0e3)

enum { PART_TICKS = 460, SAW = 200, CLEAR = 340 };

static void script_parts(purr_world *w, const int tick)
{
    w->Course.saw = tick == SAW;
    w->Course.clear = tick == CLEAR;
}

PURR_TEST(box3d_parts_are_shapes_on_entities_of_their_own)
{
    static uint64_t went[PART_TICKS];
    const purr_quaternion upright = {{0.0f, 0.0f, 0.0f, 1.0f}};
    purr_entity table = nobody;
    purr_entity floor = nobody;
    start(&a, Case_Parts);
    for (int i = 0; i < PART_TICKS; i++) {
        script_parts(&a, i);
        purr_world_tick(&a);
        went[i] = purr_world_hash(&a);
        const purr_world *w = &a;
        if (i == 1) {
            table = the(w, purr_has_Table);
            floor = the(w, purr_has_Floor);
            PURR_CHECK(w->Box3D_Physics.bodies == 4 && w->Box3D_Physics.shapes == 9);
            PURR_CHECK(w->Box3D_Physics.parts.live == 5 && count_of(w, purr_has_Leg) == 4);
            const Box3D_Part leg = purr_get_Box3D_Part(w, the(w, purr_has_Leg));
            PURR_CHECK(leg.box != 0 && leg.sphere == 0 && purr_entity_equal(leg.of, table));
            PURR_CHECK(count_of(w, purr_has_Stray) == 0 && count_of(w, purr_has_Nobody) == 1);
        }
        if (i == SAW - 1) {
            const Box3D_Body body = purr_get_Box3D_Body(w, table);
            printf("    a table of a top and four legs, each a part, rests with its body at %g\n", (double)body.position.y);
            PURR_CHECK(!w->Box3D_Physics.moved && near(body.position.y, 0.1f) && alike(body.rotation, upright) > 0.99999f);
            const Heard at_table = purr_get_Heard(w, table);
            const Heard at_floor = purr_get_Heard(w, floor);
            PURR_CHECK(at_table.touched == 4 && at_table.ownParts == 4 && at_table.otherParts == 0 && at_table.parted == 0);
            PURR_CHECK(purr_has_Leg(w, at_table.lastPart) && purr_entity_equal(at_table.last, floor)
                       && purr_entity_equal(at_table.lastOtherPart, floor));
            PURR_CHECK(at_floor.touched == 4 && at_floor.otherParts == 4 && at_floor.ownParts == 0);
            PURR_CHECK(purr_has_Leg(w, at_floor.lastOtherPart) && purr_entity_equal(at_floor.lastPart, floor));
            const purr_entity stand = the(w, purr_has_Stand);
            const purr_entity cup = the(w, purr_has_Cup);
            const purr_entity pea = the(w, purr_has_Pea);
            const Heard at_stand = purr_get_Heard(w, stand);
            const Heard at_pea = purr_get_Heard(w, pea);
            printf("    the stand heard %d come and %d go, %d of them by its cup; the cup had %d in it at most\n", (int)at_stand.touched,
                   (int)at_stand.parted, (int)at_stand.ownParts, (int)w->Peeked.most);
            PURR_CHECK(at_stand.touched == 2 && at_stand.parted == 1 && at_stand.ownParts == 2);
            PURR_CHECK(at_pea.touched == 2 && at_pea.parted == 1 && at_pea.otherParts == 2 && purr_entity_equal(at_pea.last, stand));
            PURR_CHECK(purr_get_Heard(w, cup).touched == 0);
            PURR_CHECK(w->Peeked.most == 1 && purr_entity_equal(w->Peeked.who, pea) && w->Peeked.now == 0 && !w->Peeked.stand);
            PURR_CHECK(near(purr_get_Box3D_Body(w, pea).position.y, 1.2f));
        }
        if (i == SAW + 1) {
            PURR_CHECK(count_of(w, purr_has_Leg) == 2 && w->Box3D_Physics.parts.live == 3 && purr_has_Table(w, table));
            PURR_CHECK(w->Box3D_Physics.moved && purr_list_count(w->Box3D_Physics.goneShapes) == 0);
            const Heard at_table = purr_get_Heard(w, table);
            const Heard at_floor = purr_get_Heard(w, floor);
            PURR_CHECK(at_floor.parted == 2 && at_floor.gone == 0 && purr_entity_equal(at_floor.last, table)
                       && purr_entity_equal(at_floor.lastOtherPart, nobody));
            PURR_CHECK(at_table.parted == 2 && purr_entity_equal(at_table.last, floor) && purr_entity_equal(at_table.lastPart, nobody));
        }
        if (i == CLEAR - 1) {
            const Box3D_Body body = purr_get_Box3D_Body(w, table);
            printf("    with two legs gone it comes to rest tipped by %g\n", (double)(2.0f * purr_acos_f(purr_min_f(1.0f, alike(body.rotation, upright)))));
            PURR_CHECK(!w->Box3D_Physics.moved && alike(body.rotation, upright) < 0.999f);
        }
        if (i == CLEAR + 2) {
            PURR_CHECK(count_of(w, purr_has_Table) == 0 && count_of(w, purr_has_Leg) == 0);
            PURR_CHECK(w->Box3D_Physics.parts.live == 1 && purr_list_count(w->Box3D_Physics.goneShapes) == 0);
            PURR_CHECK(purr_get_Heard(w, floor).gone > 0); // What it lay on heard it part, from no entity
        }
    }
    PURR_CHECK(!a.Box3D_Physics.moved && stays(&a));
    printf("    the match's %d ticks hash to %016llx\n", (int)PART_TICKS, (unsigned long long)all_of(went, PART_TICKS));
    PURR_CHECK(all_of(went, PART_TICKS) == PARTS_HASH);
    purr_world_free(&a);
    PURR_CHECK(again_the_same(Case_Parts, PART_TICKS, script_parts, went));
}

// ---------------------------------------------------------------------------
// A body's type, and how it's to be, written after it's made

#define CHANGES_HASH UINT64_C(0xaf4e26e6da37e61f)

enum { CHANGE_TICKS = 900 };

static void retype(purr_world *w, has_fn *has, const Box3D_BodyType type, const purr_float3 velocity)
{
    Box3D_Body body = body_of(w, has);
    body.type = type;
    body.velocity = velocity;
    put(w, has, body);
}

static void script_changes(purr_world *w, const int tick)
{
    if (tick == 10) retype(w, purr_has_Shifter, Box3D_BodyType_Static, body_of(w, purr_has_Shifter).velocity);
    if (tick == 20) retype(w, purr_has_Shifter, Box3D_BodyType_Dynamic, purr_f3(0.0f, 0.0f, 0.0f));
    if (tick == 30) retype(w, purr_has_Shifter, Box3D_BodyType_Kinematic, purr_f3(1.0f, 0.0f, 0.0f));
    if (tick == 40) retype(w, purr_has_Shifter, Box3D_BodyType_Static, purr_f3(1.0f, 0.0f, 0.0f));
    if (tick == 50) retype(w, purr_has_Shifter, Box3D_BodyType_Kinematic, purr_f3(0.0f, 0.0f, 2.0f));
    if (tick == 60) retype(w, purr_has_Shifter, Box3D_BodyType_Dynamic, purr_f3(0.0f, 0.0f, 2.0f));
    Box3D_Body floater = body_of(w, purr_has_Floater);
    if (tick == 10) floater.gravityScale = 0.0f;
    if (tick == 20) floater.linearDamping = 5.0f;
    if (tick == 45) {
        floater.bullet = true;
        floater.angularDamping = 2.0f;
    }
    if (tick == 600) { // Asleep in the air by now: it wakes to fall, with nothing to slow it
        floater.gravityScale = 1.0f;
        floater.linearDamping = 0.0f;
    }
    if (tick == 10 || tick == 20 || tick == 45 || tick == 600) put(w, purr_has_Floater, floater);
    // Two crates asleep, one on the other. The one on top is moved by code and let go again, and the one
    // under it made never to move and let go again
    if (tick == 400) retype(w, purr_has_Perched, Box3D_BodyType_Kinematic, purr_f3(0.0f, 0.0f, 0.0f));
    if (tick == 420) retype(w, purr_has_Perched, Box3D_BodyType_Dynamic, purr_f3(0.0f, 0.0f, 0.0f));
    if (tick == 440) retype(w, purr_has_Sitter, Box3D_BodyType_Static, purr_f3(0.0f, 0.0f, 0.0f));
    if (tick == 460) retype(w, purr_has_Sitter, Box3D_BodyType_Dynamic, purr_f3(0.0f, 0.0f, 0.0f));
}

PURR_TEST(box3d_a_bodys_type_and_settings_change)
{
    static uint64_t went[CHANGE_TICKS];
    Box3D_Body was = {0};
    Box3D_Body ball = {0};
    Heard top = {0};
    Heard under = {0};
    Heard ground = {0};
    int32_t whole;
    int32_t in_parts;
    start(&a, Case_Changes);
    for (int i = 0; i < CHANGE_TICKS; i++) {
        script_changes(&a, i);
        b3t_images(&whole, &in_parts);
        const int32_t parts_before = in_parts;
        purr_world_tick(&a);
        b3t_images(&whole, &in_parts);
        went[i] = purr_world_hash(&a);
        const purr_world *w = &a;
        const Box3D_Body body = body_of(w, purr_has_Shifter);
        const Box3D_Body floater = body_of(w, purr_has_Floater);
        if (i == 9) {
            was = body;
            ball = floater;
            PURR_CHECK(body.velocity.y < -1.0f && floater.velocity.y < -1.0f);
        }
        if (i == 10 || i == 19) {
            PURR_CHECK(body.position.y == was.position.y && body.velocity.y == 0.0f && body.stepType == Box3D_BodyType_Static);
        }
        if (i == 29) PURR_CHECK(body.position.y < was.position.y - 0.05f && body.velocity.y < -1.0f);
        if (i == 30) was = body;
        if (i == 39) {
            printf("    made kinematic with a speed of 1 along x, a falling crate goes %g in 9 ticks and falls %g\n",
                   (double)(body.position.x - was.position.x), (double)(was.position.y - body.position.y));
            PURR_CHECK(body.velocity.x == 1.0f && body.velocity.y == 0.0f && body.position.y == was.position.y);
            PURR_CHECK(near(body.position.x - was.position.x, 9.0f * DT));
            was = body;
        }
        if (i == 49) PURR_CHECK(body.position.x == was.position.x && body.velocity.x == 0.0f);
        if (i == 59) PURR_CHECK(body.position.z > 0.25f && body.velocity.z == 2.0f && body.velocity.y == 0.0f);
        if (i == 69) PURR_CHECK(body.velocity.y < -1.0f && body.velocity.z > 1.9f);

        if (i == 10 || i == 19) PURR_CHECK(floater.velocity.y == ball.velocity.y && floater.stepGravityScale == 0.0f);
        if (i == 44) {
            printf("    a ball falling at %g with no gravity and a damping of 5 falls at %g after 25 ticks\n", (double)ball.velocity.y,
                   (double)floater.velocity.y);
            PURR_CHECK(floater.velocity.y < 0.0f && floater.velocity.y > 0.3f * ball.velocity.y);
        }
        if (i == 45) PURR_CHECK(floater.stepBullet && floater.stepAngularDamping == 2.0f && floater.stepLinearDamping == 5.0f);
        if (i == 599) {
            ball = floater;
            PURR_CHECK(!w->Box3D_Physics.moved && floater.velocity.y == 0.0f && floater.position.y > 5.0f);
        }
        if (i == 620) PURR_CHECK(floater.velocity.y < -1.0f && floater.position.y < ball.position.y);

        if (i == 399) {
            top = heard_by(w, purr_has_Perched);
            under = heard_by(w, purr_has_Sitter);
            ground = heard_by(w, purr_has_Floor);
            PURR_CHECK(!w->Box3D_Physics.moved && top.touched == 1 && under.touched == 2);
        }
        // A body's type is a call Box3D's marks follow (box3d/CHANGES.md): the tick's commit marks what it wrote, and
        // not the whole world
        if (i == 400 || i == 420 || i == 440 || i == 460) PURR_CHECK(w->Box3D_Physics.moved && in_parts == parts_before + 1);
        if (i == 400 || i == 419 || i == 420 || i == 439) {
            const Heard now = heard_by(w, purr_has_Perched);
            const Heard below = heard_by(w, purr_has_Sitter);
            PURR_CHECK(now.touched == top.touched && now.parted == top.parted);
            PURR_CHECK(below.touched == under.touched && below.parted == under.parted);
        }
        // A body that never moves doesn't touch the floor, which doesn't either: those two parted. The crate
        // on it still touches it
        if (i == 440 || i == 459) {
            const Heard below = heard_by(w, purr_has_Sitter);
            PURR_CHECK(below.parted == under.parted + 1 && below.touched == under.touched);
            PURR_CHECK(purr_entity_equal(below.last, the(w, purr_has_Floor)));
            PURR_CHECK(heard_by(w, purr_has_Floor).parted == ground.parted + 1);
            PURR_CHECK(heard_by(w, purr_has_Perched).parted == top.parted && heard_by(w, purr_has_Perched).touched == top.touched);
        }
        if (i == 460) {
            const Heard below = heard_by(w, purr_has_Sitter);
            PURR_CHECK(below.touched == under.touched + 1 && below.parted == under.parted + 1);
            PURR_CHECK(heard_by(w, purr_has_Perched).touched == top.touched);
        }
    }
    PURR_CHECK(!a.Box3D_Physics.moved && stays(&a));
    PURR_CHECK(near(body_of(&a, purr_has_Perched).position.y, 1.5f) && near(body_of(&a, purr_has_Sitter).position.y, 0.5f));
    printf("    the match's %d ticks hash to %016llx\n", (int)CHANGE_TICKS, (unsigned long long)all_of(went, CHANGE_TICKS));
    PURR_CHECK(all_of(went, CHANGE_TICKS) == CHANGES_HASH);
    purr_world_free(&a);
    PURR_CHECK(again_the_same(Case_Changes, CHANGE_TICKS, script_changes, went));
}

// ---------------------------------------------------------------------------
// How the world is tuned, and what meets hard

#define TUNING_HASH UINT64_C(0xfa30e2e3355e43bb)

enum { TUNE_TICKS = 150 };

// What a run of the tuning's match came to
typedef struct tuned {
    Heard crate;      // What the dropped crate heard
    Heard ground;     // ...and the floor
    Box3D_Body ended; // Where the crate is at the end
    float deepest;    // The lowest the crate got
    float rebound;    // The fastest it went up after it landed
    float bounced;    // The fastest the ball went up
    float sunk;       // Where the crate that started in the floor is after 12 ticks
} tuned;

typedef void tune_fn(purr_world *w, int tick);

static tuned tune(purr_world *w, tune_fn *how, uint64_t *hashes)
{
    tuned out = {.deepest = 100.0f};
    start(w, Case_Tuning);
    for (int i = 0; i < TUNE_TICKS; i++) {
        if (how) how(w, i);
        purr_world_tick(w);
        if (hashes) hashes[i] = purr_world_hash(w);
        if (i < 2) continue;
        const Box3D_Body crate = body_of(w, purr_has_Dropped);
        const Box3D_Body ball = body_of(w, purr_has_Bouncy);
        if (crate.position.y < out.deepest) out.deepest = crate.position.y;
        if (heard_by(w, purr_has_Dropped).touched > 0 && crate.velocity.y > out.rebound) out.rebound = crate.velocity.y;
        if (ball.velocity.y > out.bounced) out.bounced = ball.velocity.y;
        if (i == 13) out.sunk = body_of(w, purr_has_Sunk).position.y;
    }
    out.crate = heard_by(w, purr_has_Dropped);
    out.ground = heard_by(w, purr_has_Floor);
    out.ended = body_of(w, purr_has_Dropped);
    return out;
}

static void no_hits(purr_world *w, const int tick)
{
    (void)tick;
    w->Box3D_Physics.hitSpeed = 50.0f;
}

static void late_hits(purr_world *w, const int tick)
{
    w->Box3D_Physics.hitSpeed = tick < 30 ? 50.0f : 1.0f; // Said while the crate is still falling
}

static void lively(purr_world *w, const int tick)
{
    (void)tick;
    w->Box3D_Physics.bounceSpeed = 0.1f;
}

static void slow_push(purr_world *w, const int tick)
{
    (void)tick;
    w->Box3D_Physics.contactSpeed = 0.2f;
}

static void soft(purr_world *w, const int tick)
{
    (void)tick;
    w->Box3D_Physics.contactStiffness = 3.0f;
}

static void springy(purr_world *w, const int tick)
{
    (void)tick;
    w->Box3D_Physics.contactStiffness = 8.0f;
    w->Box3D_Physics.contactDamping = 0.1f;
}

static void stiff_but_damped(purr_world *w, const int tick)
{
    (void)tick;
    w->Box3D_Physics.contactStiffness = 8.0f;
}

static void sleepless(purr_world *w, const int tick)
{
    (void)tick;
    w->Box3D_Physics.sleeping = false;
}

PURR_TEST(box3d_the_world_is_tuned_by_its_fields)
{
    static uint64_t went[TUNE_TICKS];
    const tuned plain = tune(&a, NULL, went);
    printf("    a crate dropped 2.5 m hit the floor at %g: it heard %d hit%s, pushed towards (%g, %g, %g) at (%g, %g, %g)\n",
           (double)plain.crate.hitSpeed, (int)plain.crate.hits, plain.crate.hits == 1 ? "" : "s", (double)plain.crate.hitNormal.x,
           (double)plain.crate.hitNormal.y, (double)plain.crate.hitNormal.z, (double)plain.crate.hitPoint.x, (double)plain.crate.hitPoint.y,
           (double)plain.crate.hitPoint.z);
    PURR_CHECK(plain.crate.hits >= 1 && plain.crate.hitSpeed > 6.0f && plain.crate.hitSpeed < 7.5f);
    PURR_CHECK(purr_entity_equal(plain.crate.hitBy, the(&a, purr_has_Floor)) && purr_entity_equal(plain.ground.hitBy, the(&a, purr_has_Dropped)));
    PURR_CHECK(plain.crate.hitNormal.y > 0.99f && plain.ground.hitNormal.y < -0.99f);
    PURR_CHECK(plain.ground.hitSpeed == plain.crate.hitSpeed && purr_abs_f(plain.crate.hitPoint.y) < 0.1f
               && purr_abs_f(plain.crate.hitPoint.x) < 0.6f);
    PURR_CHECK(plain.ground.hits == plain.crate.hits);
    printf("    the match's %d ticks hash to %016llx\n", (int)TUNE_TICKS, (unsigned long long)all_of(went, TUNE_TICKS));
    PURR_CHECK(all_of(went, TUNE_TICKS) == TUNING_HASH);
    purr_world_free(&a);
    PURR_CHECK(again_the_same(Case_Tuning, TUNE_TICKS, NULL, went));

    // A threshold nothing reaches: no hit, and the same world otherwise, to the bit
    const tuned quiet = tune(&a, no_hits, NULL);
    PURR_CHECK(quiet.crate.hits == 0 && quiet.ground.hits == 0);
    PURR_CHECK(memcmp(&quiet.ended.position, &plain.ended.position, sizeof plain.ended.position) == 0
               && memcmp(&quiet.ended.rotation, &plain.ended.rotation, sizeof plain.ended.rotation) == 0);
    purr_world_free(&a);
    const tuned told = tune(&a, late_hits, NULL);
    PURR_CHECK(told.crate.hits == plain.crate.hits && told.crate.hitSpeed == plain.crate.hitSpeed);
    purr_world_free(&a);

    const tuned bouncy = tune(&a, lively, NULL);
    printf("    a ball that lands at 0.6 goes up at %g, and at %g with a bounce threshold of 0.1\n", (double)plain.bounced,
           (double)bouncy.bounced);
    PURR_CHECK(plain.bounced < 0.05f && bouncy.bounced > 0.3f);
    purr_world_free(&a);

    const tuned pushed = tune(&a, slow_push, NULL);
    printf("    a crate that starts 0.3 in the floor is at %g after 12 ticks, and at %g pushed out at 0.2 at most\n", (double)plain.sunk,
           (double)pushed.sunk);
    PURR_CHECK(pushed.sunk < plain.sunk - 0.1f && pushed.sunk < 0.3f && plain.sunk > 0.45f);
    purr_world_free(&a);

    const tuned sinking = tune(&a, soft, NULL);
    printf("    the crate gets down to %g as it lands, and to %g on contacts of 3 cycles a second\n", (double)plain.deepest,
           (double)sinking.deepest);
    PURR_CHECK(sinking.deepest < plain.deepest - 0.005f);
    purr_world_free(&a);

    const tuned damped = tune(&a, stiff_but_damped, NULL);
    purr_world_free(&a);
    const tuned sprung = tune(&a, springy, NULL);
    printf("    on contacts of 8 cycles a second it comes back up at %g, and at %g with a damping of 0.1\n", (double)damped.rebound,
           (double)sprung.rebound);
    PURR_CHECK(sprung.rebound > damped.rebound + 0.2f);
    purr_world_free(&a);

    (void)tune(&a, sleepless, NULL);
    bool stepped = true;
    for (int i = 0; i < 400; i++) {
        purr_world_tick(&a);
        stepped = stepped && a.Box3D_Physics.moved;
    }
    PURR_CHECK(stepped);
    a.Box3D_Physics.sleeping = true;
    PURR_REQUIRE(rests(&a, 600));
    PURR_CHECK(stays(&a));
    a.Box3D_Physics.sleeping = false;
    purr_world_tick(&a);
    PURR_CHECK(a.Box3D_Physics.moved);
    tick(&a, 200);
    PURR_CHECK(a.Box3D_Physics.moved);
    a.Box3D_Physics.sleeping = true;
    PURR_REQUIRE(rests(&a, 600));
    purr_world_free(&a);
}

// ---------------------------------------------------------------------------
// What code asks of the world

#define ASKING_HASH UINT64_C(0xed1066049c1c9b31)
#define ANSWERS_HASH UINT64_C(0xa85b85fc823111a8)

enum { ASK_TICKS = 260, DOOM = 120 };

static void script_asking(purr_world *w, const int tick)
{
    w->Course.doom = tick == DOOM;
}

// Two sets of answers, but for what's said of the wall that goes
static bool same_answers(Answers x, Answers y)
{
    memset(&x.doomed, 0, sizeof x.doomed);
    memset(&y.doomed, 0, sizeof y.doomed);
    return memcmp(&x, &y, sizeof x) == 0;
}

static bool close3(const purr_float3 v, const float x, const float y, const float z)
{
    return purr_abs_f(v.x - x) < 0.01f && purr_abs_f(v.y - y) < 0.01f && purr_abs_f(v.z - z) < 0.01f;
}

PURR_TEST(box3d_answers_what_code_asks)
{
    static uint64_t went[ASK_TICKS];
    static uint64_t images[ASK_TICKS];
    static Answers said[ASK_TICKS];
    int32_t whole;
    int32_t in_parts;
    b3t_images(&whole, &in_parts);
    const int32_t parts_before = in_parts;
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    start(&a, Case_Asking);
    for (int i = 0; i < ASK_TICKS; i++) {
        script_asking(&a, i);
        purr_world_tick(&a);
        went[i] = purr_world_hash(&a);
        images[i] = b3t_image_hash();
        said[i] = a.Asked.late;
        const purr_world *w = &a;
        if (i >= 2) {
            if (!same_answers(a.Asked.early, said[i - 1])) printf("    tick %d: asked before the step, the answers aren't the last tick's\n", i);
            PURR_REQUIRE(same_answers(a.Asked.early, said[i - 1]));
        }
        purr_frame(&a, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        if (i >= 1) {
            if (!same_answers(local.Glimpse.seen, said[i])) printf("    tick %d: a view's answers aren't the match's\n", i);
            PURR_REQUIRE(same_answers(local.Glimpse.seen, said[i]));
        }
        const Answers *now = &a.Asked.late;
        if (i == 0) PURR_CHECK(!now->wall.any && now->over == 0 && a.Asked.zone == 0); // No step yet: nothing to find
        if (i == 5) {
            const purr_entity wall = the(w, purr_has_Wall);
            const purr_entity post = the(w, purr_has_Post);
            printf("    a ray along x meets the wall %g of the way, at (%g, %g, %g), facing (%g, %g, %g)\n", (double)now->wall.hit.fraction,
                   (double)now->wall.hit.point.x, (double)now->wall.hit.point.y, (double)now->wall.hit.point.z, (double)now->wall.hit.normal.x,
                   (double)now->wall.hit.normal.y, (double)now->wall.hit.normal.z);
            PURR_CHECK(now->wall.any && purr_entity_equal(now->wall.hit.entity, wall) && purr_entity_equal(now->wall.hit.part, wall));
            PURR_CHECK(near(now->wall.hit.fraction, 0.45f) && close3(now->wall.hit.point, 4.5f, 1.0f, 0.0f)
                       && close3(now->wall.hit.normal, -1.0f, 0.0f, 0.0f));
            PURR_CHECK(now->twin.any && purr_has_Twin(w, now->twin.hit.entity) && near(now->twin.hit.fraction, 0.45f));
            PURR_CHECK(now->knob.any && purr_entity_equal(now->knob.hit.entity, post)
                       && purr_entity_equal(now->knob.hit.part, the(w, purr_has_Knob)) && near(now->knob.hit.fraction, 0.4f)
                       && close3(now->knob.hit.normal, 0.0f, 1.0f, 0.0f));
            PURR_CHECK(!now->nothing.any && purr_entity_equal(now->nothing.hit.entity, nobody) && now->nothing.hit.fraction == 0.0f);
            PURR_CHECK(!now->within.any);
            PURR_CHECK(now->turner.any && purr_entity_equal(now->turner.hit.entity, the(w, purr_has_Turner)));
            PURR_CHECK(now->doomed.any && near(now->doomed.hit.fraction, 3.5f / 12.0f));
            printf("    a ball cast down 6 m onto a crate stops %g of the way, and a box cast along x at the wall %g\n",
                   (double)now->ball.hit.fraction, (double)now->block.hit.fraction);
            PURR_CHECK(now->ball.any && purr_entity_equal(now->ball.hit.entity, the(w, purr_has_Resting))
                       && purr_abs_f(now->ball.hit.fraction - 0.25f) < 0.005f && close3(now->ball.hit.normal, 0.0f, 1.0f, 0.0f)
                       && close3(now->ball.hit.point, 0.0f, 1.0f, 5.0f));
            PURR_CHECK(now->block.any && purr_entity_equal(now->block.hit.entity, wall) && now->block.hit.fraction > 0.37f
                       && now->block.hit.fraction < 0.39f && close3(now->block.hit.normal, -1.0f, 0.0f, 0.0f));
            PURR_CHECK(now->pill.any && purr_entity_equal(now->pill.hit.entity, the(w, purr_has_Turner)));
            PURR_CHECK(now->around == 1 && now->capsule == 2);
            PURR_CHECK(a.Asked.zone == 1 && purr_entity_equal(a.Asked.zoneFirst, the(w, purr_has_Resting)));
        }
        if (i >= 1) PURR_CHECK(a.Asked.sorted && a.Asked.listed == now->over && now->over >= 3);
        if (i == DOOM) PURR_CHECK(now->doomed.any && !local.Glimpse.seen.doomed.any);
        if (i == DOOM + 1) PURR_CHECK(!a.Asked.early.doomed.any && !now->doomed.any);
        if (i != DOOM && i >= 1) PURR_CHECK(local.Glimpse.seen.doomed.any == now->doomed.any);
    }
    b3t_images(&whole, &in_parts);
    const Answers last = a.Asked.late;
    printf("    at the end the big box overlaps %d bodies; %d of the match's images were written in parts\n", (int)last.over,
           (int)(in_parts - parts_before));
    PURR_CHECK(last.over >= 3 && last.over <= 6 && a.Asked.asked == ASK_TICKS);
    PURR_CHECK(in_parts - parts_before > 100);

    uint64_t answers = 0;
    for (int i = 0; i < ASK_TICKS; i++) answers = purr_hash_more(answers, &said[i], sizeof said[i]);
    printf("    the match's %d ticks hash to %016llx, and what was answered in them to %016llx\n", (int)ASK_TICKS,
           (unsigned long long)all_of(went, ASK_TICKS), (unsigned long long)purr_hash_end(answers));
    PURR_CHECK(all_of(went, ASK_TICKS) == ASKING_HASH);
    PURR_CHECK(purr_hash_end(answers) == ANSWERS_HASH);

    b3t_forget();
    const int32_t rebuilt = b3t_rebuilds();
    memset(&local.Glimpse, 0, sizeof local.Glimpse);
    purr_frame(&a, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(b3t_rebuilds() == rebuilt + 1 && same_answers(local.Glimpse.seen, last));
    const int32_t restored = b3t_restores();
    purr_frame(&a, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    purr_world_tick(&a);
    PURR_CHECK(b3t_rebuilds() == rebuilt + 1 && b3t_restores() == restored);
    purr_local_free(&local);
    purr_world_free(&a);

    static Answers again[ASK_TICKS];
    const int32_t rebuilds = b3t_rebuilds();
    const int32_t restores = b3t_restores();
    b3t_narrow(true);
    start(&b, Case_Asking);
    for (int i = 0; i < ASK_TICKS; i++) {
        script_asking(&b, i);
        b3t_forget();
        purr_world_tick(&b);
        again[i] = b.Asked.late;
        if (purr_world_hash(&b) != went[i]) printf("    tick %d came out different\n", i);
        PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        PURR_REQUIRE(memcmp(&again[i], &said[i], sizeof said[i]) == 0);
    }
    b3t_narrow(false);
    PURR_CHECK(b3t_rebuilds() - rebuilds == ASK_TICKS - 1 && b3t_restores() - restores == ASK_TICKS - 1);
    purr_world_free(&b);

    start(&b, Case_Asking);
    b.Course.mute = true;
    for (int i = 0; i < ASK_TICKS; i++) {
        script_asking(&b, i);
        purr_world_tick(&b);
        if (b3t_image_hash() != images[i]) printf("    tick %d: Box3D's image isn't what it is when nothing is asked\n", i);
        PURR_REQUIRE(b3t_image_hash() == images[i]);
    }
    PURR_CHECK(b.Asked.asked == 0);
    purr_world_free(&b);
}

// What a view is told of `w`, on the local state there is
static Answers glimpse(const purr_world *w)
{
    memset(&local.Glimpse, 0, sizeof local.Glimpse);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    return local.Glimpse.seen;
}

// A view asks the world it's handed, wherever C's own is: at another match, at none as every one was let go of, or in an
// arena whose memory was given back. And on a local state made since, whose registry of arenas is another
// (purr_residents_adopt)
PURR_TEST(box3d_a_view_asks_the_world_it_is_handed)
{
    static purr_world copy, joined;
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    start(&a, Case_Asking);
    tick(&a, 40);
    purr_world_copy(&copy, &a);
    const Answers early = a.Asked.late;
    PURR_CHECK(early.wall.any && early.over >= 3 && same_answers(glimpse(&a), early));
    tick(&a, 100);
    const Answers later = a.Asked.late;
    PURR_CHECK(!same_answers(early, later));

    // All that C had goes, with the local state as it was, with another made before, and with another made after. Either
    // match is the first to ask then, whichever of them was in the first arena
    for (int round = 0; round < 6; round++) {
        if (round / 2 == 1) purr_local_init(&local);
        b3t_forget();
        if (round / 2 == 2) purr_local_init(&local);
        if (round & 1) PURR_CHECK(same_answers(glimpse(&copy), early));
        PURR_CHECK(same_answers(glimpse(&a), later));
        PURR_CHECK(same_answers(glimpse(&copy), early));
        PURR_CHECK(same_answers(glimpse(&a), later));
    }

    // In another arena each time, with the memory of the one before given back
    purr_resident_arenas_test(0, true);
    for (int turn = 0; turn < 6; turn++) {
        PURR_CHECK(same_answers(glimpse(turn & 1 ? &copy : &a), turn & 1 ? early : later));
        if (turn == 3) purr_local_init(&local);
    }
    purr_resident_arenas_test(0, false);

    // The match ends and another starts: nothing is found before its first step, and the old one's copy is still there
    purr_world_free(&a);
    purr_world_init(&a, DT);
    a.Course.which = Case_Asking;
    const Answers nothing = glimpse(&a);
    PURR_CHECK(!nothing.wall.any && !nothing.ball.any && nothing.over == 0 && nothing.around == 0);
    PURR_CHECK(same_answers(glimpse(&copy), early));
    PURR_CHECK(glimpse(&a).over == 0);
    tick(&a, 40);
    PURR_CHECK(same_answers(a.Asked.late, early) && same_answers(glimpse(&a), early));

    // One that joins, and asks before it ticks
    const uint32_t size = purr_world_pack(&copy, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&copy, bytes, size) == size);
    b3t_forget();
    PURR_CHECK(purr_world_unpack(&joined, bytes, size));
    free(bytes);
    PURR_CHECK(same_answers(glimpse(&joined), early));
    purr_world_free(&a);
    purr_world_free(&copy);
    PURR_CHECK(same_answers(glimpse(&joined), early));
    b3t_forget();
    PURR_CHECK(same_answers(glimpse(&joined), early));
    purr_world_free(&joined);
    purr_local_free(&local);
}

// What it takes to make C's world for a question it has none at, which a tick
// that goes back in time pays too: said, and not checked, as times are the
// machine's.
PURR_TEST(box3d_asking_costs)
{
    start(&a, Case_Asking);
    tick(&a, 200);
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    b3t_check(false, false);
    uint64_t there = UINT64_MAX;
    uint64_t made = UINT64_MAX;
    for (int round = 0; round < 20; round++) {
        uint64_t began = purr_time_now_ns();
        purr_frame(&a, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        uint64_t took = purr_time_now_ns() - began;
        if (took < there) there = took;
        b3t_forget();
        began = purr_time_now_ns();
        purr_frame(&a, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        took = purr_time_now_ns() - began;
        if (took < made) made = took;
    }
    printf("    a view that asks 13 questions of a world of %d bodies takes %.1f us, and %.1f when C's world is made from the image first "
           "(%d bytes)\n",
           (int)a.Box3D_Physics.bodies, (double)there / 1e3, (double)made / 1e3, physics_bytes(&a));
    purr_local_free(&local);
    purr_world_free(&a);
}
