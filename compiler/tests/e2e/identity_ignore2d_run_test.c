// Unity's Physics2D.IgnoreCollision and GetIgnoreCollision in simulated code, in a game written in C#
// (compiler/csharp/tests/identity-ignore2d, whose lowered Purr this is), run with the Box2D package: the Faller2D, at
// rest on the floor, ignores its pair with the floor on its tenth tick and falls through it from that tick's step,
// hearing it part from the floor once (OnCollisionExit2D), and what it reads of the pair is true from then on; the Sinker2D ignores its pair on its tenth tick and says it meets
// again on its thirteenth, so it sinks for three ticks and is pushed back out. A pair of a collider with itself, or
// with none, is no pair. 50 ticks a second, gravity 10 meters a second each second down (the package's), so a body
// falling as through nothing gains 0.2 m/s a step; Box2D's four substeps a step move it 0.02 v - 0.0025 meters in a
// step that begins at velocity v.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static purr_entity find_##type(void)                                               \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (purr_has_##type(&world, e)) return e;                                  \
        }                                                                              \
        return (purr_entity){0};                                                       \
    }
FIND(Faller2D)
FIND(Sinker2D)

static void tick_to(int *tick, const int to)
{
    while (*tick < to) {
        purr_world_tick(&world);
        (*tick)++;
    }
}

static bool near1(const char *what, const int tick, const float v, const float want, const float within)
{
    if (fabsf(v - want) <= within) return true;
    printf("    %s at tick %d is %.7g, not %g\n", what, tick, (double)v, (double)want);
    return false;
}

static void say(const char *what, const int tick, const Box2D_Body b)
{
    printf("    %s at tick %d: at (%.5f, %.5f), going (%g, %g)\n", what, tick, (double)b.position.x, (double)b.position.y,
           (double)b.velocity.x, (double)b.velocity.y);
}

// At rest to the ninth tick (at 0.49988, within Box2D's slop of the floor), reading false of its pair; on the tenth it
// reads true and parts from the floor in that tick's step, which it hears once, as a touch that ended; by the thirtieth, 21 steps on, it is going 4.2 m/s down and
// has fallen 0.02 * -0.2 * (0 + 1 + ... + 20) - 21 * 0.0025 = -0.8925 meters, to -0.3926, as through nothing, and still
// reads true. Parted a step later, it would go 4 m/s
PURR_TEST(identity_ignore2d_run_an_ignored_pair_falls_through)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 9);
    const purr_entity faller = find_Faller2D();
    PURR_REQUIRE(purr_has_Faller2D(&world, faller));
    Faller2D f = purr_get_Faller2D(&world, faller);
    Box2D_Body b = purr_get_Box2D_Body(&world, faller);
    say("the faller", tick, b);
    PURR_CHECK(f.ticks == 9 && !f.ignoring && f.exits == 0);
    PURR_CHECK(b.position.y > 0.49f && b.position.y < 0.51f);
    tick_to(&tick, 10);
    f = purr_get_Faller2D(&world, faller);
    PURR_CHECK(f.ticks == 10 && f.ignoring);
    PURR_CHECK(f.exits == 1);
    tick_to(&tick, 30);
    f = purr_get_Faller2D(&world, faller);
    b = purr_get_Box2D_Body(&world, faller);
    say("the faller", tick, b);
    PURR_CHECK(f.ignoring && f.exits == 1);
    PURR_CHECK(near1("the faller's velocity", tick, b.velocity.y, -4.2f, 1e-3f));
    PURR_CHECK(near1("the faller's height", tick, b.position.y, -0.3926f, 1e-3f));
    purr_world_free(&world);
}

// Ignored on its tenth tick, it sinks from that tick's step: 0.6 m/s down by the twelfth, three steps on, and 0.0195
// meters lower, at 0.4804; said to meet again on its thirteenth, while it is in the floor, it is pushed back out and
// rests on the floor again by the sixtieth. The pairs of its collider with itself and with none, said on its
// twentieth, are none, so the list has nothing in it after the thirteenth
PURR_TEST(identity_ignore2d_run_a_pair_meets_again)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 12);
    const purr_entity sinker = find_Sinker2D();
    PURR_REQUIRE(purr_has_Sinker2D(&world, sinker));
    Box2D_Body b = purr_get_Box2D_Body(&world, sinker);
    say("the sinker", tick, b);
    PURR_CHECK(near1("the sinker's velocity", tick, b.velocity.y, -0.6f, 1e-3f));
    PURR_CHECK(near1("the sinker's height", tick, b.position.y, 0.4804f, 1e-3f));
    PURR_CHECK(purr_list_count(world.UnityEngine_Physics2DStatics.ignored) == 2);
    tick_to(&tick, 13);
    PURR_CHECK(purr_list_count(world.UnityEngine_Physics2DStatics.ignored) == 1);
    tick_to(&tick, 21);
    PURR_CHECK(purr_list_count(world.UnityEngine_Physics2DStatics.ignored) == 1);
    tick_to(&tick, 60);
    b = purr_get_Box2D_Body(&world, sinker);
    say("the sinker", tick, b);
    PURR_CHECK(b.position.y > 0.48f && b.position.y < 0.52f && fabsf(b.velocity.y) < 0.05f);
    purr_world_free(&world);
}

FIND(Vaulter2D)

// A speed set by a method of the game's ordered after another alone (Vaulter2D's Jump, after its Look), which asks the
// physics, is in its own tick's step in a game that ignores pairs: thrown up at 2 m/s on its fifth tick, the step of
// that tick takes it up 0.02 * 2 - 0.0025 = 0.0375 meters, and it leaves the tick going 1.8 m/s. Until 2026-12-18 the
// lowering dropped the method's place before the step for its [After], and wrote the glue's IgnoredPairs2D (inside the
// stage, writing Physics) below the game's systems, which ordered Jump before it, after Box2D's Enter: Leave wrote over
// the speed, and the box never rose. With the glue above alone, Jump ran after the step and the box rose a tick late
PURR_TEST(identity_ignore2d_run_an_ordered_push_is_in_its_ticks_step)
{
    purr_world_init(&world, 1.0f / 50.0f);
    int tick = 0;
    tick_to(&tick, 4);
    const purr_entity vaulter = find_Vaulter2D();
    PURR_REQUIRE(purr_has_Vaulter2D(&world, vaulter));
    Box2D_Body b = purr_get_Box2D_Body(&world, vaulter);
    const float before = b.position.y;
    tick_to(&tick, 5);
    const Vaulter2D v = purr_get_Vaulter2D(&world, vaulter);
    PURR_CHECK(v.ticks == 5 && v.grounded);
    b = purr_get_Box2D_Body(&world, vaulter);
    say("the vaulter", tick, b);
    PURR_CHECK(near1("the vaulter's velocity", tick, b.velocity.y, 1.8f, 1e-3f));
    PURR_CHECK(near1("the vaulter's rise", tick, b.position.y - before, 0.0375f, 1e-3f));
    purr_world_free(&world);
}
