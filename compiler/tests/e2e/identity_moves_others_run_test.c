// Another object's PurrRigidbody sent to a place (MovePosition, Move) and held by its constraints, and the code's own
// looked up in the middle of a method, in a game written in C# (compiler/csharp/tests/identity-moves-others, whose
// lowered Purr this is), run with the Box3D package: each lands in the tick that sets it, as the body's own code's does,
// and a target is spent by the step. 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The entity that has the component `type`, and none where none has
#define FIND(type)                                                         \
    static purr_entity find_##type(void)                                   \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
FIND(Slab)
FIND(Ball)
FIND(Crate)
FIND(Lever)

static Box3D_Body body(const purr_entity e)
{
    return purr_get_Box3D_Body(&world, e);
}

static void tick_to(const int to)
{
    while (purr_get_Lever(&world, find_Lever()).ticks < to) purr_world_tick(&world);
}

static bool near1(const float v, const float want)
{
    if (fabsf(v - want) <= 1e-5f) return true;
    printf("    %.9g, not %.9g\n", (double)v, (double)want);
    return false;
}

PURR_TEST(identity_moves_others_run_a_lift_raised_through_a_kept_reference)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(9);
    PURR_CHECK(body(find_Slab()).position.y == 1.0f);
    for (int tick = 10; tick < 20; tick++) {
        const float y = body(find_Slab()).position.y + 0.05f;
        tick_to(tick);
        const Box3D_Body slab = body(find_Slab());
        PURR_REQUIRE(slab.position.x == -4.0f && slab.position.y == y);
        PURR_REQUIRE(fabsf(slab.velocity.y - 2.5f) <= 1e-4f && !purr_get_Box3D_Target(&world, find_Slab()).moves);
    }
    const float y = body(find_Slab()).position.y;
    tick_to(60);
    PURR_CHECK(body(find_Slab()).position.y == y && near1(y, 1.5f) && body(find_Slab()).velocity.y == 0);
    purr_world_free(&world);
}

// The ball turns itself on its fifth tick, is moved and turned by the Lever on its thirtieth, and sends itself back on
// its fiftieth, held on Y
PURR_TEST(identity_moves_others_run_a_ball_moved_by_itself_and_by_another)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    while (purr_get_Ball(&world, find_Ball()).ticks < 5) purr_world_tick(&world);
    Box3D_Body ball = body(find_Ball());
    PURR_CHECK(ball.position.y == 0.25f && near1(ball.rotation.value.y, sinf(0.314159265f)));
    tick_to(30);
    ball = body(find_Ball());
    PURR_CHECK(ball.position.x == 4.0f && ball.position.y == 1.25f && near1(ball.rotation.value.y, 0.70710678f));
    PURR_CHECK(!purr_get_Box3D_BodySettings(&world, find_Ball()).lockPositionY);
    while (purr_get_Ball(&world, find_Ball()).ticks < 50) purr_world_tick(&world);
    PURR_CHECK(purr_get_Box3D_BodySettings(&world, find_Ball()).lockPositionY);
    PURR_CHECK(body(find_Ball()).position.x == 4.0f);
    purr_world_free(&world);
}

// The crate held in the air from the second tick to the fortieth, by constraints another object's code sets, and falling
// after, its turn locked; the Lever read none of them, then the ones it set (freeze position, 14, and rotation X, 16)
PURR_TEST(identity_moves_others_run_a_crate_held_by_another)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(39);
    const float y = body(find_Crate()).position.y; // (a tick's fall under 5: nothing finds it in its first)
    PURR_CHECK(y > 4.98f && y < 5.0f);
    tick_to(45);
    PURR_CHECK(body(find_Crate()).position.y < y - 0.02f);
    const Lever lever = purr_get_Lever(&world, find_Lever());
    printf("    was %d, now %d, frozen %d\n", (int)lever.was, (int)lever.now, (int)lever.frozen);
    PURR_CHECK(lever.was == 0 && lever.now == 30 && lever.frozen);
    purr_world_free(&world);
}
