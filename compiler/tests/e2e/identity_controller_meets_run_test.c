// Unity's CharacterController meeting bodies and triggers, in a game written in C# (compiler/csharp/tests/
// identity-controller-meets, whose lowered Purr this is, with identity-controller's glue.purr), run with the Box3D
// package at 50 ticks a second. A strider walked by SimpleMove from a meter up falls straight down as gravity takes it,
// lands grounded and walks, goes through a trigger, which hears it come in and go out (and it hears the trigger), and up
// a step under its step offset; one whose step offset is set lower stops at the step. A box dropped on one turned off,
// and on one that lets bodies through, falls through it to the floor; one dropped on a strider that stands lands on its
// head. A match set back to a snapshot has the same hashes tick by tick, with the package's world kept and rebuilt.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// bridge.c: whether the package keeps C's world for a snapshot, or rebuilds it from the match's components
void b3t_keep(bool on);

enum { LANES = 5, BELOW = 4 };

// The strider in the lane at z 4 * `lane`
static purr_entity strider(purr_world *w, const int lane)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Strider(w, e) && lroundf(purr_get_Transform(w, e).localPosition.z / 4) == lane) return e;
    }
    return (purr_entity){0};
}

// The box dropped in the lane at z 4 * `lane` (2 to 4): a Box near x 0 over the floor, of no class
static purr_entity crate(purr_world *w, const int lane)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Box3D_Box(w, e) || purr_has_Gate(w, e)) continue;
        const purr_float3 p = purr_get_Box3D_Body(w, e).position;
        if (fabsf(p.x) < 1.5f && p.y > 0 && lroundf(p.z / 4) == lane) return e;
    }
    return (purr_entity){0};
}

static purr_entity gate(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Gate(w, e)) return e;
    }
    return (purr_entity){0};
}

// The one on an object twice its size
static purr_entity croucher(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Croucher(w, e)) return e;
    }
    return (purr_entity){0};
}

static purr_float3 at(purr_world *w, const int lane)
{
    return purr_get_Transform(w, strider(w, lane)).localPosition;
}

static Strider of(purr_world *w, const int lane)
{
    return purr_get_Strider(w, strider(w, lane));
}

static bool near(const float a, const float b, const float within)
{
    return fabsf(a - b) <= within;
}

static void ticks(purr_world *w, const int count)
{
    for (int i = 0; i < count; i++) {
        purr_world_tick(w);
        (void)purr_world_hash(w);
    }
}

static void said(purr_world *w, const char *when)
{
    for (int lane = 0; lane < LANES; lane++) {
        const purr_float3 p = at(w, lane);
        printf("    %s, strider %d: (%.4f, %.4f, %.4f)%s\n", when, lane, (double)p.x, (double)p.y, (double)p.z, of(w, lane).grounded ? ", grounded" : "");
    }
    for (int lane = 2; lane < LANES; lane++) {
        const purr_float3 p = purr_get_Box3D_Body(w, crate(w, lane)).position;
        printf("    %s, the box in lane %d: (%.4f, %.4f, %.4f)\n", when, lane, (double)p.x, (double)p.y, (double)p.z);
    }
}

PURR_TEST(identity_controller_meets_run_falls_walks_and_meets)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    ticks(&w, 5);
    for (int lane = 0; lane < LANES; lane++) PURR_REQUIRE(purr_has_Strider(&w, strider(&w, lane)));
    // From a meter up, falling straight down, not yet on the ground
    PURR_CHECK(at(&w, 0).x == 0 && at(&w, 0).y < 1.08f && at(&w, 0).y > 0.08f && !of(&w, 0).grounded);
    // The one turned off at its 10th tick stays where it was then
    ticks(&w, 5);
    const purr_float3 still = at(&w, 2);
    ticks(&w, 40);
    said(&w, "tick 50");
    // Landed after 22 ticks, and on along x at 3 m/s since; its step offset set from code; off from its 10th tick; letting
    // bodies through
    PURR_CHECK(of(&w, 0).grounded && near(at(&w, 0).y, 0.08f, 0.002f) && near(at(&w, 0).x, 28 * 0.06f, 1e-3f));
    PURR_CHECK(of(&w, 1).climbs == 0.1f && of(&w, 0).climbs == 0.3f);
    PURR_CHECK(of(&w, 2).off && !of(&w, 1).off && of(&w, 3).letsThrough && !of(&w, 4).letsThrough);
    ticks(&w, 50);
    said(&w, "tick 100");
    // Up the step 0.25 high at full speed; the one whose offset is 0.1 at the step, the round of its lower sphere on the
    // step's edge, which is at x 4: the sphere's center 0.33 above the edge, its radius from it, and its skin less far along
    PURR_CHECK(near(at(&w, 0).x, 78 * 0.06f, 1e-3f) && near(at(&w, 0).y, 0.33f, 0.002f) && of(&w, 0).grounded);
    PURR_CHECK(near(at(&w, 1).x, 3.544f, 0.003f) && near(at(&w, 1).y, 0.08f, 0.002f));
    // Through the trigger: it heard the strider come in and go out, once each, and the strider heard it
    PURR_CHECK(purr_get_Gate(&w, gate(&w)).entered == 1 && purr_get_Gate(&w, gate(&w)).left == 1 && of(&w, 0).gates == 1);
    // Off, it stayed where it was, and the box fell through it to the floor
    const purr_float3 now = at(&w, 2);
    PURR_CHECK(now.x == still.x && now.y == still.y && now.z == still.z && near(now.y, 0.08f, 0.002f));
    PURR_CHECK(near(purr_get_Box3D_Body(&w, crate(&w, 2)).position.y, 0.5f, 0.01f));
    // Letting bodies through, it stands on the floor, and the box fell through it
    PURR_CHECK(of(&w, 3).grounded && near(at(&w, 3).y, 0.08f, 0.002f) && near(purr_get_Box3D_Body(&w, crate(&w, 3)).position.y, 0.5f, 0.01f));
    // ...and on the one that stands, the box is on its head, 2.08 up, which it doesn't move
    PURR_CHECK(of(&w, 4).grounded && near(at(&w, 4).y, 0.08f, 0.002f) && near(purr_get_Box3D_Body(&w, crate(&w, 4)).position.y, 2.08f + 0.5f, 0.01f));
    purr_world_free(&w);
}

// Its code reads and sets its size as its object has it, and it is twice that in the world, its feet where they were
PURR_TEST(identity_controller_meets_run_sizes_of_a_scaled_object)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    ticks(&w, 5);
    Croucher c = purr_get_Croucher(&w, croucher(&w));
    Box3D_Capsule size = purr_get_Box3D_Capsule(&w, croucher(&w));
    PURR_CHECK(c.stood == 2 && c.across == 0.5f && c.crouched == 2 && c.middle.y == 1);
    PURR_CHECK(size.height == 4 && size.radius == 0.5f && size.offset.y == 2);
    ticks(&w, 45);
    c = purr_get_Croucher(&w, croucher(&w));
    size = purr_get_Box3D_Capsule(&w, croucher(&w));
    PURR_CHECK(c.crouched == 1 && c.middle.y == 0.5f);
    PURR_CHECK(size.height == 2 && size.radius == 0.5f && size.offset.y == 1);
    PURR_CHECK(near(purr_get_Transform(&w, croucher(&w)).localPosition.y, 0.08f, 0.002f));
    purr_world_free(&w);
}

// From tick 5, before the strider turned off is, through the boxes landing: each tick's hash from a snapshot is the
// truth's, with C's world kept for the snapshot and rebuilt from the match's components
PURR_TEST(identity_controller_meets_run_snapshot_replay)
{
    enum { TICKS = 90 };
    static uint64_t went[TICKS];
    purr_world w = {0}, saved = {0};
    b3t_keep(true);
    purr_world_init(&w, 1.0f / 50.0f);
    ticks(&w, 5);
    purr_world_copy(&saved, &w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
    }
    for (int round = 0; round < 2; round++) {
        b3t_keep(round == 0);
        purr_world b = {0};
        purr_world_copy(&b, &saved);
        for (int i = 0; i < TICKS; i++) {
            purr_world_tick(&b);
            if (purr_world_hash(&b) != went[i]) printf("    round %d: tick %d came out different\n", round, i + 6);
            PURR_REQUIRE(purr_world_hash(&b) == went[i]);
        }
        PURR_CHECK(of(&b, 2).off && near(purr_get_Box3D_Body(&b, crate(&b, 4)).position.y, 2.58f, 0.01f));
        purr_world_free(&b);
    }
    b3t_keep(true);
    purr_world_free(&saved);
    purr_world_free(&w);
}
