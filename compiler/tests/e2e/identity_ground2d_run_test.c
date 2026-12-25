// Unity's 2D touch questions from simulated code, in a game written in C# (compiler/csharp/tests/identity-ground2d,
// whose lowered Purr this is), run with the Box2D package: IsTouching, IsTouchingLayers and GetContacts of a
// PurrRigidbody2D, of a Collider2D and of Physics2D, asked on the tenth tick of a crate at rest on a floor with a trigger on
// the Water layer over its side, and of the trigger. What each says is what Unity's 2D said of the same (measured):
// a trigger counts from both sides and by its layer, GetContacts' points are where solids
// touch, its colliders each once, an array filled up to its length.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define THE(type)                                                          \
    static purr_entity the_##type(void)                                    \
    {                                                                      \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {        \
            const purr_entity e = purr_entity_in_slot(&world.entities, i); \
            if (purr_has_##type(&world, e)) return e;                      \
        }                                                                  \
        return (purr_entity){0};                                           \
    }
THE(Grounder)
THE(Pool)

static void tick_to(const int ticks)
{
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Grounder(&world, the_Grounder()) && purr_has_Pool(&world, the_Pool()));
    while (purr_get_Grounder(&world, the_Grounder()).ticks < ticks) purr_world_tick(&world);
}

// The crate's questions: on the floor by its layer and by the floor's collider, in the trigger's water, on nothing of
// layer 8; the floor's two points under it, pushing it up; the floor and the trigger, each once
PURR_TEST(identity_ground2d_run_the_crate_asks)
{
    purr_world_init(&world, 1.0f / 50.0f);
    tick_to(10);
    const Grounder g = purr_get_Grounder(&world, the_Grounder());
    printf("    grounded %d wet %d anything %d nowhere %d; on the floor %d %d %d; asked wet %d\n", g.grounded, g.wet, g.anything, g.nowhere, g.onFloor,
           g.colliderOnFloor, g.askedOnFloor, g.askedWet);
    printf("    points %d (listed %d), normal (%.6g, %.6g), the floor's first %d; colliders %d, in an array of one %d\n", (int)g.points,
           (int)g.listedPoints, (double)g.normal.x, (double)g.normal.y, g.floorFirst, (int)g.colliders, (int)g.fitted);
    PURR_CHECK(g.grounded && g.wet && g.anything && !g.nowhere);
    PURR_CHECK(g.onFloor && g.colliderOnFloor && g.askedOnFloor && g.askedWet);
    PURR_CHECK(g.points == 2 && g.listedPoints == 2);
    PURR_CHECK(fabsf(g.normal.x) < 1e-5f && g.normal.y > 0.99999f);
    PURR_CHECK(g.floorFirst);
    PURR_CHECK(g.colliders == 2 && g.fitted == 1);
    purr_world_free(&world);
}

// The trigger's: the crate is in it, once, and it touches the crate's collider; not the floor under it, though it
// touches the Default layer, which is the crate's too
PURR_TEST(identity_ground2d_run_the_trigger_asks)
{
    purr_world_init(&world, 1.0f / 50.0f);
    tick_to(10);
    const Pool p = purr_get_Pool(&world, the_Pool());
    printf("    held %d, the crate %d, touches it %d, the floor %d, the Default layer %d\n", (int)p.held, p.holdsCrate, p.touchesCrate,
           p.touchesFloor, p.onDefault);
    PURR_CHECK(p.ticks == 10);
    PURR_CHECK(p.held == 1 && p.holdsCrate && p.touchesCrate);
    PURR_CHECK(!p.touchesFloor && p.onDefault);
    purr_world_free(&world);
}
