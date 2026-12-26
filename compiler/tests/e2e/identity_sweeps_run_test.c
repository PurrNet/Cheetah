// Unity's sweeps of a Rigidbody from simulated code, in a game written in C# (compiler/csharp/tests/identity-sweeps,
// whose lowered Purr this is), run with the Box3D package: SweepTest and SweepTestAll of a kinematic body of two boxes,
// asked on its second tick, before a trigger, a wall on a layer it doesn't meet, and a wall; and of another object's
// body, a ball. What each says is what Unity's said of the same (measured), its 0.0025 aside.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool near(const float x, const float y)
{
    return fabsf(x - y) < 0.006f; // Box3D's slop
}

PURR_TEST(identity_sweeps_run_the_body_sweeps)
{
    purr_world_init(&world, 1.0f / 50.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    Mover m = {0};
    Asker a = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Mover(&world, e)) m = purr_get_Mover(&world, e);
        if (purr_has_Asker(&world, e)) a = purr_get_Asker(&world, e);
    }
    PURR_REQUIRE(m.ticks >= 2 && a.ticks >= 2);
    printf("    met %d: %.6g at (%.6g, %.6g, %.6g) normal (%.6g, %.6g, %.6g); solid %d: %.6g; near %d up %d still %d\n", m.met,
           (double)m.distance, (double)m.point.x, (double)m.point.y, (double)m.point.z, (double)m.normal.x, (double)m.normal.y,
           (double)m.normal.z, m.solid, (double)m.solidDistance, m.near, m.up, m.still);
    printf("    all %d: %.6g to %.6g; solids %d; within 4 %d; moved %.6g; the ball's %.6g\n", m.all, (double)m.allFirst,
           (double)m.allLast, m.solids, m.firsts, (double)m.movedDistance, (double)a.distance);
    // The box meets the trigger, however long the direction is, and not itself
    PURR_CHECK(m.met && near(m.distance, 2.4f) && near(m.point.x, 2.9f) && m.normal.x < -0.999f && !m.own);
    // ...with Ignore the wall, which its second box, 1 ahead, meets first; the wall on layer 2 is passed by
    PURR_CHECK(m.solid && near(m.solidDistance, 6) && m.wallHit);
    // Nothing within a meter, none over it but its own box, and nothing where it goes nowhere
    PURR_CHECK(!m.near && !m.up && !m.still);
    // Every box tells of its own hit, nearest first
    PURR_CHECK(m.all == 3 && near(m.allFirst, 2.4f) && near(m.allLast, 7) && m.solids == 2 && m.firsts == 1);
    // From where the code put the body
    PURR_CHECK(near(m.movedDistance, 5));
    // Another object's body, the ball
    PURR_CHECK(near(a.distance, 4));
    purr_world_free(&world);
}
