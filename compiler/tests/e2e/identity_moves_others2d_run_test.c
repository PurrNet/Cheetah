// Another object's PurrRigidbody2D sent to a place (MovePosition, MoveRotation, MovePositionAndRotation), and the
// code's own looked up in the middle of a method, in a game written in C# (compiler/csharp/tests/identity-moves-others2d,
// whose lowered Purr this is), run with the Box2D package: each lands in the tick that sends it. 50 ticks a second.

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

static Box2D_Body body(const purr_entity e)
{
    return purr_get_Box2D_Body(&world, e);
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

PURR_TEST(identity_moves_others2d_run_a_lift_raised_through_a_kept_reference)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(9);
    PURR_CHECK(body(find_Slab()).position.y == 1.0f);
    for (int tick = 10; tick < 20; tick++) {
        const float y = body(find_Slab()).position.y + 0.05f;
        tick_to(tick);
        PURR_REQUIRE(body(find_Slab()).position.y == y && !purr_get_Box2D_Target(&world, find_Slab()).moves);
    }
    const float y = body(find_Slab()).position.y;
    tick_to(60);
    PURR_CHECK(body(find_Slab()).position.y == y && near1(y, 1.5f));
    purr_world_free(&world);
}

PURR_TEST(identity_moves_others2d_run_turned_by_another_and_moved_by_itself)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    while (purr_get_Ball(&world, find_Ball()).ticks < 5) purr_world_tick(&world);
    PURR_CHECK(body(find_Ball()).position.x == 4.0f && body(find_Ball()).position.y == 1.25f);
    tick_to(30);
    PURR_CHECK(near1(body(find_Crate()).angle, 1.57079633f) && body(find_Crate()).position.y == 5.0f);
    tick_to(40);
    const Box2D_Body crate = body(find_Crate());
    PURR_CHECK(crate.position.x == 1.0f && crate.position.y == 6.0f && near1(crate.angle, 0));
    purr_world_free(&world);
}
