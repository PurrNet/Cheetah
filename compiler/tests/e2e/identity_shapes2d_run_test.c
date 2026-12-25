// Unity's 2D questions of a collider's shape from simulated code, in a game written in C#
// (compiler/csharp/tests/identity-shapes2d, whose lowered Purr this is), run with the Box2D package: OverlapPoint,
// ClosestPoint and Distance of a PurrRigidbody2D, of a Collider2D and of Physics2D, asked on the second tick of a box held
// still over a floor, beside a ball. What each says is what Unity's 2D said of the same (measured):
// no skin in OverlapPoint, Unity's Default Contact Offset (0.01) on polygons in the rest.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity the_Prober(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Prober(&world, e)) return e;
    }
    return (purr_entity){0};
}

static bool near(const float x, const float y)
{
    return fabsf(x - y) < 1e-4f;
}

static bool at(const purr_float2 p, const float x, const float y)
{
    return near(p.x, x) && near(p.y, y);
}

PURR_TEST(identity_shapes2d_run_the_box_asks)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Prober(&world, the_Prober()));
    while (purr_get_Prober(&world, the_Prober()).ticks < 2) purr_world_tick(&world);
    const Prober p = purr_get_Prober(&world, the_Prober());
    printf("    on the edge %d, 5 mm out %d, the body has %d\n", p.onEdge, p.outBy5mm, p.bodyHas);
    printf("    closest: above (%.6g, %.6g), own (%.6g, %.6g), below (%.6g, %.6g), the body's below (%.6g, %.6g)\n", (double)p.above.x,
           (double)p.above.y, (double)p.own.x, (double)p.own.y, (double)p.below.x, (double)p.below.y, (double)p.bodyBelow.x,
           (double)p.bodyBelow.y);
    printf("    to the floor %.6g (asked %.6g), normal (%.6g, %.6g), a (%.6g, %.6g), b (%.6g, %.6g), valid %d overlapped %d\n",
           (double)p.toFloor, (double)p.askedToFloor, (double)p.floorNormal.x, (double)p.floorNormal.y, (double)p.floorPointA.x,
           (double)p.floorPointA.y, (double)p.floorPointB.x, (double)p.floorPointB.y, p.floorValid, p.overlapped);
    printf("    to the ball %.6g, normal (%.6g, %.6g); made with nothing valid %d\n", (double)p.toBall, (double)p.ballNormal.x,
           (double)p.ballNormal.y, p.emptyValid);
    // A point on the edge is in it, one 5 mm out isn't; the body has a point in its box
    PURR_CHECK(p.onEdge && !p.outBy5mm && p.bodyHas);
    // Closest: the top's skin over it, a point in it its own, the bottom's skin under it, by the collider and the body
    PURR_CHECK(at(p.above, 0, 3.51f));
    PURR_CHECK(at(p.own, 0, 3));
    PURR_CHECK(at(p.below, 0, 2.49f));
    PURR_CHECK(at(p.bodyBelow, 0.2f, 2.49f));
    // 2.5 apart less both skins, from the floor up to the box, at the middle of where the faces are across
    PURR_CHECK(near(p.toFloor, 2.48f) && near(p.askedToFloor, 2.48f));
    PURR_CHECK(at(p.floorNormal, 0, 1) && at(p.floorPointA, 0, 2.49f) && at(p.floorPointB, 0, 0.01f));
    PURR_CHECK(p.floorValid && !p.overlapped);
    // To the ball: 2 less the box's skin alone, from the ball back to the box
    PURR_CHECK(near(p.toBall, 1.99f) && at(p.ballNormal, -1, 0));
    PURR_CHECK(!p.emptyValid);
    purr_world_free(&world);
}
