// Shapes as Unity makes them (shapes.purr): a box and a capsule turned on
// their bodies, a body's mass set over what its shapes make, and the friction
// and bounce a material gives, mixed as Box3D mixes them. Native and web pin
// the same hashes.

#include <math.h>
#include <stdio.h>
#include <string.h>
#include "shapes.h"
#include "purr_test.h"

void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);
bool b3t_mass_data(int64_t id, float *out);

// The ticks shapes_snapshot_replay hashes, from the start
#define SHAPES_HASH UINT64_C(0x420542af5fc49f85)

// What Box3D has of a body's mass: as b3MassData is laid out
typedef struct mass_data {
    float mass;
    purr_float3 center;
    float inertia[9]; // By columns
} mass_data;
_Static_assert(sizeof(mass_data) == 13 * sizeof(float), "b3MassData's layout");

static mass_data mass_of(purr_world *w, const purr_entity e)
{
    mass_data m;
    memset(&m, 0, sizeof m);
    PURR_CHECK(b3t_mass_data(purr_get_Box3D_Body(w, e).id, (float *)&m));
    return m;
}

static void start(purr_world *w)
{
    b3t_check(true, true); // Every page Box3D writes, the commit marks: a mass set and a shape changed among them
    b3t_forget();
    purr_world_init(w, 1.0f / 60.0f);
}

// Each tick hashed, as a match's is: rows nothing wrote since are said to be so (purr_rows_same), and the runs of
// them Weigh found nothing to do for are left alone
static void ticks(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static bool near(const float a, const float b, const float within)
{
    return fabsf(a - b) <= within;
}

// A box turned on a body that isn't is where the same box on a body turned the same way is: a ball rolls down
// each the same way. A capsule turned a quarter about z lies along x and rolls across it. What's asked about
// with a turned box or capsule is found where the shape reaches, turned.
PURR_TEST(box3d_turned_shapes_are_where_they_are_turned)
{
    purr_world w = {0};
    start(&w);
    ticks(&w, 90);
    const Box3D_Body ball = purr_get_Box3D_Body(&w, w.Shapes.ball);
    const Box3D_Body too = purr_get_Box3D_Body(&w, w.Shapes.ballToo);
    printf("    a ball on the turned box is at (%.4f, %.4f), and on the turned body at (%.4f, %.4f)\n", (double)ball.position.x,
           (double)ball.position.y, (double)too.position.x, (double)too.position.y);
    PURR_CHECK(ball.position.x < 0.6f && ball.velocity.x < -0.3f); // Down the slope, which falls towards -x
    PURR_CHECK(near(ball.position.x, too.position.x, 0.01f) && near(ball.position.y, too.position.y, 0.01f));
    PURR_CHECK(near(ball.position.z, 0, 0.001f) && near(too.position.z, 10, 0.001f));

    const Box3D_Body pill = purr_get_Box3D_Body(&w, w.Shapes.pill);
    printf("    the capsule laid along x rests %.4f above the floor\n", (double)pill.position.y);
    PURR_CHECK(near(pill.position.y, 0.25f, 0.02f)); // On its side, a radius up: standing, it would be 1
    // Rolled about its length, it goes across: 2 m/s across and turning about x as fast as that rolls a radius of 0.25
    Box3D_Body rolled = pill;
    rolled.velocity = (purr_float3){0, 0, -2};
    rolled.angularVelocity = (purr_float3){-8, 0, 0};
    purr_set_Box3D_Body(&w, w.Shapes.pill, rolled);
    ticks(&w, 30);
    const Box3D_Body after = purr_get_Box3D_Body(&w, w.Shapes.pill);
    printf("    rolled about x, it went %.4f across and %.4f along\n", (double)(after.position.z - pill.position.z),
           (double)(after.position.x - pill.position.x));
    PURR_CHECK(after.position.z - pill.position.z < -0.5f && fabsf(after.position.x - pill.position.x) < 0.1f);
    PURR_CHECK(near(after.position.y, 0.25f, 0.02f) && after.angularVelocity.x < -2 && fabsf(after.angularVelocity.y) < 0.1f);

    PURR_CHECK(w.Shapes.turnedBox && !w.Shapes.straightBox && w.Shapes.askedTurned && !w.Shapes.turnedBack);
    PURR_CHECK(w.Shapes.turnedCapsule && !w.Shapes.straightCapsule);
    purr_world_free(&w);
}

// A body's mass, where code sets it, is the body's whatever its shapes make: its inertia is theirs, as much less
// or more as the mass is, and it stays so through what has Box3D work it out again
PURR_TEST(box3d_a_mass_set_is_the_bodys)
{
    purr_world w = {0};
    start(&w);
    ticks(&w, 2);
    const mass_data heavy = mass_of(&w, w.Shapes.heavy), light = mass_of(&w, w.Shapes.light);
    printf("    a box set to 10 kg weighs %.4f with inertia %.6f; one by its density %.4f with %.6f\n", (double)heavy.mass,
           (double)heavy.inertia[0], (double)light.mass, (double)light.inertia[0]);
    PURR_CHECK(heavy.mass == 10.0f && light.mass == 1000.0f);
    PURR_CHECK(near(heavy.inertia[0], 10.0f / 6, 1e-5f) && near(heavy.inertia[4], 10.0f / 6, 1e-5f) && near(heavy.inertia[8], 10.0f / 6, 1e-5f));
    PURR_CHECK(near(light.inertia[0], 1000.0f / 6, 1e-3f));
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Shapes.heavy).weighed == 1 && purr_get_Box3D_Body(&w, w.Shapes.light).weighed == 0);

    // The same push makes one a hundred times as fast as the other
    Box3D_Body a = purr_get_Box3D_Body(&w, w.Shapes.heavy), b = purr_get_Box3D_Body(&w, w.Shapes.light);
    a.impulse = b.impulse = (purr_float3){10, 0, 0};
    a.angularImpulse = b.angularImpulse = (purr_float3){0, 0, 1};
    purr_set_Box3D_Body(&w, w.Shapes.heavy, a);
    purr_set_Box3D_Body(&w, w.Shapes.light, b);
    ticks(&w, 1);
    a = purr_get_Box3D_Body(&w, w.Shapes.heavy);
    b = purr_get_Box3D_Body(&w, w.Shapes.light);
    printf("    pushed alike: %.6f and %.6f m/s, turning %.6f and %.6f\n", (double)a.velocity.x, (double)b.velocity.x,
           (double)a.angularVelocity.z, (double)b.angularVelocity.z);
    PURR_CHECK(near(a.velocity.x, 1, 1e-5f) && near(b.velocity.x, 0.01f, 1e-7f));
    PURR_CHECK(near(a.angularVelocity.z, 0.6f, 1e-4f) && near(b.angularVelocity.z, 0.006f, 1e-6f));

    // Its weight centered past its edge, a box tips over that edge
    const mass_data tipped = mass_of(&w, w.Shapes.tipped);
    PURR_CHECK(tipped.center.x == 0.7f && tipped.center.y == 0 && tipped.center.z == 0 && tipped.mass == 1000.0f);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Shapes.tipped).weighed == 2);

    // Another mass at the 24th tick, and a part at the 27th: the mass stays as set
    ticks(&w, 24 - 3);
    PURR_CHECK(mass_of(&w, w.Shapes.heavy).mass == 12.0f);
    ticks(&w, 27 - 24);
    PURR_CHECK(mass_of(&w, w.Shapes.heavy).mass == 12.0f);

    // Box3D works the mass out again for a part, the part's size, the body's size and its type: what's set stays
    // set. The body is at rest by then, so nothing writes its row but what's said, and for the part and its size
    // not even that.
    ticks(&w, 69 - 27);
    PURR_CHECK(purr_get_Box3D_Body(&w, w.Shapes.grown).asleep);
    ticks(&w, 1);
    PURR_CHECK(mass_of(&w, w.Shapes.grown).mass == 10.0f); // A part, at the 70th
    ticks(&w, 5);
    PURR_CHECK(mass_of(&w, w.Shapes.grown).mass == 10.0f); // Its size, at the 75th
    ticks(&w, 5);
    PURR_CHECK(mass_of(&w, w.Shapes.grown).mass == 10.0f); // The body's, at the 80th
    ticks(&w, 5);
    const mass_data twenty = mass_of(&w, w.Shapes.grown); // 20 kg, at the 85th
    PURR_CHECK(twenty.mass == 20.0f);
    ticks(&w, 5); // Kinematic at the 90th: no mass
    PURR_CHECK(mass_of(&w, w.Shapes.grown).mass == 0);
    ticks(&w, 5); // Dynamic again at the 95th
    const mass_data again = mass_of(&w, w.Shapes.grown);
    PURR_CHECK(memcmp(&again, &twenty, sizeof again) == 0); // From the same shapes, the same numbers
    ticks(&w, 5); // Back to its shapes' at the 100th: the box of 2 and its part of 2, by their densities
    PURR_CHECK(mass_of(&w, w.Shapes.grown).mass == 4000.0f && purr_get_Box3D_Body(&w, w.Shapes.grown).weighed == 0);

    ticks(&w, 20);
    const Box3D_Body over = purr_get_Box3D_Body(&w, w.Shapes.tipped);
    printf("    the box weighted past its edge turned to (%.4f, %.4f, %.4f, %.4f), and is %.4f along\n", (double)over.rotation.value.x,
           (double)over.rotation.value.y, (double)over.rotation.value.z, (double)over.rotation.value.w, (double)over.position.x);
    PURR_CHECK(over.rotation.value.z < -0.3f && over.position.x > 40.3f); // Over to +x, about -z
    purr_world_free(&w);
}

// Box3D mixes two shapes' friction as the square root of the product and their bounce as the larger: a ball that
// bounces bounces on a floor that doesn't, and a box with none slides on a rough floor
PURR_TEST(box3d_materials_mix_as_box3d_mixes)
{
    purr_world w = {0};
    start(&w);
    ticks(&w, 10);
    Box3D_Body slick = purr_get_Box3D_Body(&w, w.Shapes.slick), rough = purr_get_Box3D_Body(&w, w.Shapes.rough);
    slick.velocity = rough.velocity = (purr_float3){5, 0, 0};
    purr_set_Box3D_Body(&w, w.Shapes.slick, slick);
    purr_set_Box3D_Body(&w, w.Shapes.rough, rough);
    float bouncy = 0, dull = 0;
    bool fell = false, fell_too = false;
    for (int i = 0; i < 120; i++) {
        purr_world_tick(&w);
        const Box3D_Body a = purr_get_Box3D_Body(&w, w.Shapes.bouncy), b = purr_get_Box3D_Body(&w, w.Shapes.dull);
        // The highest each is after it first came down
        fell = fell || a.position.y < 0.3f;
        fell_too = fell_too || b.position.y < 0.3f;
        if (fell && a.position.y > bouncy) bouncy = a.position.y;
        if (fell_too && b.position.y > dull) dull = b.position.y;
    }
    slick = purr_get_Box3D_Body(&w, w.Shapes.slick);
    rough = purr_get_Box3D_Body(&w, w.Shapes.rough);
    printf("    after coming down from 3, a ball with bounce 0.8 rose to %.4f and one with none to %.4f\n", (double)bouncy, (double)dull);
    printf("    sent at 5 m/s over a floor with friction 1, a box with none goes %.4f m/s two seconds on, one with 1 %.4f\n",
           (double)slick.velocity.x, (double)rough.velocity.x);
    PURR_CHECK(fell && fell_too && bouncy > 1.0f && dull < 0.3f);
    PURR_CHECK(slick.velocity.x > 4.9f && fabsf(rough.velocity.x) < 0.01f && slick.position.x > rough.position.x + 5);
    purr_world_free(&w);
}

// The same ticks from a snapshot, through every change of the game's: the same hashes, with the runs Weigh found
// nothing to do for left alone or gone through. And from the snapshot of a tick that wrote a mass after Weigh,
// which Box3D doesn't have yet: the next tick has it, as it did the first time, though the rows are as they were.
PURR_TEST(box3d_shapes_snapshot_replay)
{
    enum { TICKS = 100, LATE = 40 - 4 }; // From the 4th tick; the 40th wrote a mass after the step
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
    printf("    the shapes' %d ticks hash to %016llx\n", TICKS, (unsigned long long)sequence);
    PURR_CHECK(sequence == SHAPES_HASH);
    PURR_CHECK(mass_of(&w, w.Shapes.still).mass == 50.0f && purr_get_Box3D_Body(&late, late.Shapes.still).asleep);
    // The late one first, while what Weigh kept of the run it set back is still kept
    for (int round = 0; round < 3; round++) {
        b3t_keep(round != 1);
        purr_world b = {0};
        purr_world_copy(&b, round == 0 ? &late : &saved);
        for (int i = round == 0 ? LATE + 1 : 0; i < TICKS; i++) {
            purr_world_tick(&b);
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
