// What Unity's Transform members leave, in the world's space, for a game written as simulated identities
// (compiler/csharp/tests/identity-places-run, whose lowered Purr this is). Each number is what Unity gives for the
// same scene, worked out by hand:
//
//   the anchor is at (10, 0, 0), a quarter turn about y, twice the size. A quarter turn about y takes x to -z and
//   z to x. So a child at local l is at (10, 0, 0) + turn(2 * l), and its rotation is the anchor's before its own.
//
// Each entity under the anchor goes there itself, `transform.SetParent(anchor.transform, false)` in its first tick
// (Under.cs), so every number below is also one of a parent given by the C#.

#include <math.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define HALF 0.70710678f

static bool near(float a, float b)
{
    return fabsf(a - b) <= 1e-4f;
}

static bool near3(purr_float3 v, float x, float y, float z)
{
    return near(v.x, x) && near(v.y, y) && near(v.z, z);
}

// A rotation and its negative turn the same way
static bool nearq(purr_quaternion q, float x, float y, float z, float w)
{
    const purr_float4 v = q.value;
    return (near(v.x, x) && near(v.y, y) && near(v.z, z) && near(v.w, w)) || (near(v.x, -x) && near(v.y, -y) && near(v.z, -z) && near(v.w, -w));
}

static void run(void)
{
    purr_world_init(&world, 1.0f / 30.0f);
    // The parents are given in the first tick and there from the second; what acts once has acted by the fourth
    for (int i = 0; i < 6; i++) purr_world_tick(&world);
}

#define PROBE(arch) PURR_AT(&world, arch, Probe, 0)
#define PLACE(arch) PURR_AT(&world, arch, Transform, 0)

// An entity under the anchor reads its own place: transform.position, rotation, the directions, lossyScale, the
// matrix and what goes through it
PURR_TEST(identity_places_run_reads_its_own_under_a_parent)
{
    run();
    PURR_REQUIRE(world.arch1_Probe_Under_Transform.count == 1);
    const Probe p = PROBE(arch1_Probe_Under_Transform);
    PURR_CHECK(near3(p.place, 10, 0, -2));
    PURR_CHECK(nearq(p.facing, 0, HALF, 0, HALF));
    PURR_CHECK(near3(p.forward, 1, 0, 0));
    PURR_CHECK(near3(p.right, 0, 0, -1));
    PURR_CHECK(near3(p.up, 0, 1, 0));
    PURR_CHECK(near3(p.scale, 2, 2, 2));
    // TransformPoint(0, 0, 1): one unit along its z, which is two along the world's x
    PURR_CHECK(near3(p.point, 12, 0, -2));
    PURR_CHECK(near3(p.back, 0, 0, 1));
    // TransformDirection keeps the length, TransformVector takes the scale
    PURR_CHECK(near3(p.direction, 1, 0, 0));
    PURR_CHECK(near3(p.vector, 2, 0, 0));
    PURR_CHECK(near(p.matrix.c0.x, 0) && near(p.matrix.c0.y, 0) && near(p.matrix.c0.z, -2) && near(p.matrix.c0.w, 0));
    PURR_CHECK(near(p.matrix.c1.x, 0) && near(p.matrix.c1.y, 2) && near(p.matrix.c1.z, 0));
    PURR_CHECK(near(p.matrix.c2.x, 2) && near(p.matrix.c2.y, 0) && near(p.matrix.c2.z, 0));
    PURR_CHECK(near(p.matrix.c3.x, 10) && near(p.matrix.c3.y, 0) && near(p.matrix.c3.z, -2) && near(p.matrix.c3.w, 1));
}

// One with no parent, a quarter turn about x (y to z, z to -y) and three times the size along y: its rotation in
// the world is its own, bit for bit, and so are the directions it gives
PURR_TEST(identity_places_run_reads_its_own_with_no_parent)
{
    run();
    PURR_REQUIRE(world.arch2_Probe_Transform.count == 1);
    const Probe p = PROBE(arch2_Probe_Transform);
    const Transform own = PLACE(arch2_Probe_Transform);
    PURR_CHECK(p.place.x == 0 && p.place.y == 0 && p.place.z == 5);
    PURR_CHECK(p.facing.value.x == own.localRotation.value.x && p.facing.value.y == own.localRotation.value.y
        && p.facing.value.z == own.localRotation.value.z && p.facing.value.w == own.localRotation.value.w);
    PURR_CHECK(nearq(p.facing, HALF, 0, 0, HALF));
    PURR_CHECK(near3(p.forward, 0, -1, 0));
    PURR_CHECK(near3(p.right, 1, 0, 0));
    PURR_CHECK(near3(p.up, 0, 0, 1));
    PURR_CHECK(near3(p.scale, 1, 3, 1));
    PURR_CHECK(near3(p.point, 0, -1, 5));
    PURR_CHECK(near3(p.back, 0, 0, 1));
    PURR_CHECK(near3(p.direction, 0, -1, 0));
    PURR_CHECK(near3(p.vector, 0, -1, 0));
}

// What another entity reads of the one under the anchor through a reference is what that one reads of itself: the
// same bits for its place, its rotation and what comes of them
PURR_TEST(identity_places_run_reads_anothers_as_it_reads_its_own)
{
    run();
    PURR_REQUIRE(world.arch3_Watcher.count == 1);
    const Watcher w = PURR_AT(&world, arch3_Watcher, Watcher, 0);
    const Probe p = PROBE(arch1_Probe_Under_Transform);
    PURR_CHECK(near3(w.place, 10, 0, -2));
    PURR_CHECK(memcmp(&w.place, &p.place, sizeof p.place) == 0);
    PURR_CHECK(memcmp(&w.facing, &p.facing, sizeof p.facing) == 0);
    PURR_CHECK(memcmp(&w.forward, &p.forward, sizeof p.forward) == 0);
    PURR_CHECK(memcmp(&w.right, &p.right, sizeof p.right) == 0);
    PURR_CHECK(memcmp(&w.direction, &p.direction, sizeof p.direction) == 0);
    PURR_CHECK(near3(w.scale, 2, 2, 2));
    PURR_CHECK(near3(w.point, 12, 0, -2));
    PURR_CHECK(near3(w.back, 0, 0, 1));
    PURR_CHECK(near(w.matrix.c3.x, 10) && near(w.matrix.c3.z, -2) && near(w.matrix.c2.x, 2) && near(w.matrix.c0.z, -2));
}

// transform.rotation = Quaternion.identity under the anchor: it faces the world's z, and what it keeps is what
// undoes the anchor's turn
PURR_TEST(identity_places_run_sets_a_rotation_in_the_world)
{
    run();
    const Probe p = PROBE(arch4_Facer_Probe_Under_Transform);
    PURR_CHECK(near3(p.place, 10, 2, 0));
    PURR_CHECK(nearq(p.facing, 0, 0, 0, 1));
    PURR_CHECK(near3(p.forward, 0, 0, 1));
    PURR_CHECK(near3(p.right, 1, 0, 0));
    PURR_CHECK(nearq(PLACE(arch4_Facer_Probe_Under_Transform).localRotation, 0, -HALF, 0, HALF));
}

// transform.LookAt of a point straight behind the world's z from where it is
PURR_TEST(identity_places_run_looks_at_a_point)
{
    run();
    const Probe p = PROBE(arch5_Looker_Probe_Under_Transform);
    PURR_CHECK(near3(p.place, 10, 0, 0));
    PURR_CHECK(near3(p.forward, 0, 0, -1));
    PURR_CHECK(near3(p.up, 0, 1, 0));
    PURR_CHECK(near3(p.right, -1, 0, 0));
}

// transform.SetPositionAndRotation in the world: the place it keeps is the anchor's own space's, (-1.5, 1, -4.5),
// and the rotation it keeps is none, the anchor's being the quarter turn asked for
PURR_TEST(identity_places_run_sets_a_place_and_a_rotation)
{
    run();
    const Probe p = PROBE(arch6_Placer_Probe_Under_Transform);
    const Transform own = PLACE(arch6_Placer_Probe_Under_Transform);
    PURR_CHECK(near3(p.place, 1, 2, 3));
    PURR_CHECK(near3(p.forward, 1, 0, 0));
    PURR_CHECK(near3(own.localPosition, -1.5f, 1, -4.5f));
    PURR_CHECK(nearq(own.localRotation, 0, 0, 0, 1));
}

// transform.RotateAround the anchor's place, a quarter about y, from (12, 0, 0): to (10, 0, -2), turned with it
PURR_TEST(identity_places_run_turns_about_a_point)
{
    run();
    const Probe p = PROBE(arch7_Orbiter_Probe_Under_Transform);
    PURR_CHECK(PURR_AT(&world, arch7_Orbiter_Probe_Under_Transform, Orbiter, 0).done);
    PURR_CHECK(near3(p.place, 10, 0, -2));
    PURR_CHECK(near3(p.forward, 0, 0, -1));
    PURR_CHECK(near3(p.right, -1, 0, 0));
}

// transform.Translate(0, 0, 1) goes along its own forward, the world's x under the anchor, by one unit of the
// world's; with Space.World, along the world's own axes
PURR_TEST(identity_places_run_steps_along_its_own_axes)
{
    run();
    const Probe p = PROBE(arch8_Probe_Stepper_Under_Transform);
    PURR_CHECK(near3(p.place, 11, 3, 0));
    PURR_CHECK(near3(p.forward, 1, 0, 0));
}

// transform.Rotate(0, 90, 0, Space.World), then transform.rotation *= a quarter about y: three quarters in all
PURR_TEST(identity_places_run_turns_about_the_worlds_axes)
{
    run();
    const Probe p = PROBE(arch9_Probe_Spinner_Under_Transform);
    PURR_CHECK(near3(p.place, 10, 4, 0));
    PURR_CHECK(near3(p.forward, -1, 0, 0));
    PURR_CHECK(near3(p.right, 0, 0, 1));
}

// Another entity's: target.transform.rotation = Quaternion.identity, then target.transform.Translate(0, 0, 1),
// which is along the forward that gave it
PURR_TEST(identity_places_run_changes_anothers)
{
    run();
    const Probe p = PROBE(arch10_Probe_Turned_Under_Transform);
    PURR_CHECK(PURR_AT(&world, arch11_Turner, Turner, 0).done);
    PURR_CHECK(near3(p.forward, 0, 0, 1));
    PURR_CHECK(near3(p.place, 8, 0, 1));
}

// transform.SetParent(above.transform) keeps the place in the world: an entity at the origin, facing the world's z,
// under the probe at (10, 0, -2) a quarter turn about y and twice the size, keeps as its own what undoes those. What
// is above it reads back: transform.parent, transform.root, IsChildOf, and the places of both
PURR_TEST(identity_places_run_goes_under_keeping_its_place)
{
    run();
    PURR_REQUIRE(world.arch12_Leaf_Transform.count == 1);
    const Leaf l = PURR_AT(&world, arch12_Leaf_Transform, Leaf, 0);
    const Transform own = PLACE(arch12_Leaf_Transform);
    PURR_CHECK(l.held && l.same && l.rooted && l.under && l.itself && l.grand && l.last);
    PURR_CHECK(!l.over);
    PURR_CHECK(near3(l.place, 0, 0, 0));
    PURR_CHECK(near3(l.parentPlace, 10, 0, -2));
    PURR_CHECK(near3(l.rootPlace, 10, 0, 0));
    PURR_CHECK(near3(own.localPosition, -1, 0, -5));
    PURR_CHECK(nearq(own.localRotation, 0, -HALF, 0, HALF));
    PURR_CHECK(near3(own.localScale, 0.5f, 0.5f, 0.5f));
}

// transform.parent = null keeps the place in the world too: from (0, 0, 2) under the anchor, which is (14, 0, 0), a
// quarter turn about y and twice the size, all of which are then its own
PURR_TEST(identity_places_run_leaves_keeping_its_place)
{
    run();
    PURR_REQUIRE(world.arch13_Leaver_Under_Transform.count == 1);
    const Leaver l = PURR_AT(&world, arch13_Leaver_Under_Transform, Leaver, 0);
    const Transform own = PLACE(arch13_Leaver_Under_Transform);
    PURR_CHECK(l.free);
    PURR_CHECK(near3(l.place, 14, 0, 0));
    PURR_CHECK(near3(own.localPosition, 14, 0, 0));
    PURR_CHECK(nearq(own.localRotation, 0, HALF, 0, HALF));
    PURR_CHECK(near3(own.localScale, 2, 2, 2));
}

// One object under two names: one.transform.localPosition = (1, 2, 3), then one.transform.localPosition =
// other.transform.localPosition * 2, which reads what the line before left; its size the same way
PURR_TEST(identity_places_run_reads_what_the_line_before_left)
{
    run();
    PURR_REQUIRE(world.arch15_Pairer.count == 1);
    const Pairer p = PURR_AT(&world, arch15_Pairer, Pairer, 0);
    PURR_CHECK(p.done);
    PURR_CHECK(near3(p.left, 2, 4, 6));
    PURR_CHECK(near3(p.size, 4, 2, 2));
}

// The same ticks give the same world
PURR_TEST(identity_places_run_is_the_same_twice)
{
    run();
    const uint64_t first = purr_world_hash(&world);
    run();
    PURR_CHECK(purr_world_hash(&world) == first);
}
