// Unity's CharacterController moved by code, in a game written in C# (compiler/csharp/tests/identity-controller, whose
// lowered Purr this is, with its glue.purr, what unity.json adds a Unity project's game), run with the Box3D package.
// The brief's Walker, on a floor whose top is at y 0, at 50 ticks a second: the server's devices are its, as it has no
// Owner. Held to the floor it rests the skin width above it (0.08), grounded; D held walks it along its right, +x, at
// 6 m/s, 0.12 a tick; Space, as it walks, gives it 5 m/s up, which gravity of -20 takes, and it lands grounded. A walker predicted
// with the wrong input and set back to the tick it was sure of, then ticked again with the right one, has the
// truth's hash at every tick, with the package's world kept from the snapshot and rebuilt from it.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// bridge.c: whether the package keeps C's world for a snapshot, or rebuilds it from the match's components
void b3t_keep(bool on);

enum { BELOW = 4 };

static const purr_devices NONE;

static purr_entity walker(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Walker(w, e)) return e;
    }
    return (purr_entity){0};
}

// A tick whose server's devices are `devices`: D held, or Space pressed
static void tick(purr_world *w, const bool right, const bool jump)
{
    purr_devices d = NONE;
    if (right) purr_button_set(&d.keyboard.d, true);
    if (jump) purr_button_set(&d.keyboard.space, true);
    purr_world_set_server_input(w, purr_input_sample(&d, NULL));
    purr_world_tick(w);
}

static purr_float3 at(purr_world *w)
{
    return purr_get_Transform(w, walker(w)).localPosition;
}

static bool grounded(purr_world *w)
{
    return (purr_get_Box3D_CharacterController(w, walker(w)).collisionFlags & BELOW) != 0;
}

static bool near(const float a, const float b, const float within)
{
    return fabsf(a - b) <= within;
}

// Its body follows its Transform: sent there at each step, where the step leaves it
static bool followed(purr_world *w)
{
    const purr_float3 p = at(w), b = purr_get_Box3D_Body(w, walker(w)).position;
    const bool same = p.x == b.x && p.y == b.y && p.z == b.z;
    if (!same) printf("    its Transform is at (%g, %g, %g), its body at (%g, %g, %g)\n", (double)p.x, (double)p.y, (double)p.z,
                      (double)b.x, (double)b.y, (double)b.z);
    return same;
}

PURR_TEST(identity_controller_run_walks_jumps_and_lands)
{
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < 20; i++) tick(&w, false, false);
    PURR_REQUIRE(purr_has_Walker(&w, walker(&w)));
    // At rest on the floor, its skin width above it, held there
    PURR_CHECK(near(at(&w).y, 0.08f, 0.002f) && near(at(&w).x, 0, 1e-6f) && grounded(&w) && followed(&w));
    PURR_CHECK(purr_get_Walker(&w, walker(&w)).fall == -2.0f + -20.0f / 50.0f);
    // D held: along +x at 6 m/s, still on the floor
    const float from = at(&w).x;
    for (int i = 0; i < 50; i++) tick(&w, true, false);
    printf("    after 50 ticks with D held: (%.5f, %.5f, %.5f)\n", (double)at(&w).x, (double)at(&w).y, (double)at(&w).z);
    PURR_CHECK(near(at(&w).x - from, 6, 1e-3f) && near(at(&w).y, 0.08f, 0.002f) && near(at(&w).z, 0, 1e-6f));
    PURR_CHECK(grounded(&w) && followed(&w));
    // Standing, Space: the script reads isGrounded after a Move of nothing, which touched nothing (a motion shorter than
    // minMoveDistance, as PhysX's controller), so it doesn't jump. Walking, the step it takes lands it, and it does.
    tick(&w, false, false);
    tick(&w, false, true);
    PURR_CHECK(grounded(&w) && near(at(&w).y, 0.08f, 0.002f));
    tick(&w, true, false);
    // Space: up at 5 m/s, gravity takes it, as high as 5 * 5 / 40 = 0.625 over where it was, near enough, a tick at a time
    tick(&w, true, true);
    PURR_CHECK(!grounded(&w) && at(&w).y > 0.08f);
    float top = 0;
    int ticks = 1;
    while (!grounded(&w) && ticks < 200) {
        tick(&w, true, false);
        if (at(&w).y > top) top = at(&w).y;
        ticks++;
    }
    printf("    the jump: %d ticks, its top at %.4f\n", ticks, (double)top);
    PURR_CHECK(top > 0.08f + 0.55f && top < 0.08f + 0.65f);
    PURR_CHECK(ticks >= 24 && ticks <= 27); // 2 * 5 / 20 = 0.5 s, 25 ticks
    PURR_CHECK(grounded(&w) && near(at(&w).y, 0.08f, 0.002f) && followed(&w));
    purr_world_free(&w);
}

// The truth: D held from the start, Space at tick 25. A walker that was sure of tick 15 predicts the ticks after it with
// nothing held, then hears the truth, goes back to tick 15 and ticks again with it: each tick's hash is the truth's
PURR_TEST(identity_controller_run_predicted_and_corrected)
{
    enum { SURE = 15, TICKS = 40, JUMP = 25 };
    static uint64_t truth[TICKS];
    for (int round = 0; round < 2; round++) {
        b3t_keep(round == 0);
        purr_world w = {0}, saved = {0};
        purr_world_init(&w, 1.0f / 50.0f);
        for (int i = 0; i < SURE; i++) tick(&w, true, false);
        purr_world_copy(&saved, &w);
        for (int i = SURE; i < TICKS; i++) {
            tick(&w, true, i == JUMP);
            if (round == 0) truth[i] = purr_world_hash(&w);
            else PURR_REQUIRE(purr_world_hash(&w) == truth[i]);
        }
        // Predicted: nothing held
        purr_world b = {0};
        purr_world_copy(&b, &saved);
        for (int i = SURE; i < TICKS; i++) tick(&b, false, false);
        PURR_CHECK(purr_world_hash(&b) != truth[TICKS - 1]);
        // Corrected: back to the tick it was sure of, and the truth's input
        purr_world_copy(&b, &saved);
        for (int i = SURE; i < TICKS; i++) {
            tick(&b, true, i == JUMP);
            if (purr_world_hash(&b) != truth[i]) printf("    round %d: tick %d came out different\n", round, i);
            PURR_REQUIRE(purr_world_hash(&b) == truth[i]);
        }
        PURR_CHECK(at(&b).x > 2 && followed(&b));
        purr_world_free(&b);
        purr_world_free(&saved);
        purr_world_free(&w);
    }
    b3t_keep(true);
}
