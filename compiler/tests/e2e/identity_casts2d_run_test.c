// Unity's casts of a collider's own shape from simulated code, in a game written in C#
// (compiler/csharp/tests/identity-casts2d, whose lowered Purr this is), run with the Box2D package: Cast of a Collider2D
// and a PurrRigidbody2D, Raycast of a Collider2D, asked on the second tick of a box held still with a circle beside it on
// its body, before a trigger, a wall on layer 2, water on layer 4 and a wall. What each says is what Unity's 2D said of
// the same (measured).

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity the_Caster(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Caster(&world, e)) return e;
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

PURR_TEST(identity_casts2d_run_the_box_casts)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Caster(&world, the_Caster()));
    while (purr_get_Caster(&world, the_Caster()).ticks < 4) purr_world_tick(&world);
    const Caster c = purr_get_Caster(&world, the_Caster());
    printf("    cast %d: %.6g (%.6g) at (%.6g, %.6g) normal (%.6g, %.6g) centroid (%.6g, %.6g) the trigger %d\n", c.casts,
           (double)c.castDistance, (double)c.castFraction, (double)c.castPoint.x, (double)c.castPoint.y, (double)c.castNormal.x,
           (double)c.castNormal.y, (double)c.castCentroid.x, (double)c.castCentroid.y, c.triggerFirst);
    printf("    siblings %d: %.6g; left %d; the body's %d: %.6g to %.6g; listed %d: %.6g, last fraction %.6g\n", c.siblings,
           (double)c.siblingDistance, c.left, c.bodyCasts, (double)c.bodyFirst, (double)c.bodyLast, c.listedCasts, (double)c.listedFirst,
           (double)c.listedLast);
    printf("    rays %d: %.6g (%.6g) at (%.6g, %.6g) normal (%.6g, %.6g) the circle %d; wet %d: %.6g (%.6g)\n", c.rays,
           (double)c.rayDistance, (double)c.rayFraction, (double)c.rayPoint.x, (double)c.rayPoint.y, (double)c.rayNormal.x,
           (double)c.rayNormal.y, c.knobFirst, c.wet, (double)c.wetDistance, (double)c.wetFraction);
    printf("    the circle's %d: %.6g the box %d; down %d; fitted %d; kept %d: %.6g\n", c.knobRays, (double)c.knobDistance, c.boxMet, c.down,
           c.fitted, c.kept, (double)c.keptFirst);
    printf("    in the wall %d: %.6g normal (%.6g, %.6g); a box in its foot %.6g normal (%.6g, %.6g)\n", c.deepCasts, (double)c.deepDistance,
           (double)c.deepNormal.x, (double)c.deepNormal.y, (double)c.deepBoxDistance, (double)c.deepBoxNormal.x, (double)c.deepBoxNormal.y);
    // The box meets the trigger, the wall on 2, the water, the wall, its circle passed over: the first 0.005 short of
    // its face, at the middle of where the faces meet, the box's body moved along to it
    PURR_CHECK(c.casts == 4);
    PURR_CHECK(near(c.castDistance, 2.895f) && near(c.castFraction, 0.2895f));
    PURR_CHECK(at(c.castPoint, 3.3975f, 0.3f) && at(c.castNormal, -1, 0) && at(c.castCentroid, 2.895f, 0));
    PURR_CHECK(c.triggerFirst);
    // ...the circle too where siblings are met, its radius less the slop short; nothing to the left
    PURR_CHECK(c.siblings == 5 && near(c.siblingDistance, 1.255f));
    PURR_CHECK(c.left == 0);
    // The body's: each collider's, nearest first, the circle's first
    PURR_CHECK(c.bodyCasts == 8 && near(c.bodyFirst, 1.155f) && near(c.bodyLast, 3.995f));
    // A list is made what was found; with no distance the fraction is the distance
    PURR_CHECK(c.listedCasts == 5 && near(c.listedFirst, 1.255f) && near(c.listedLast, 3.995f));
    // The ray from the box's middle meets the circle first, then the rest
    PURR_CHECK(c.rays == 5 && near(c.rayDistance, 1.75f) && near(c.rayFraction, 0.175f));
    PURR_CHECK(at(c.rayPoint, 1.75f, 0.3f) && at(c.rayNormal, -1, 0) && c.knobFirst);
    // ...on layer 4 alone the water, with no distance its fraction the distance
    PURR_CHECK(c.wet == 1 && near(c.wetDistance, 4.15f) && near(c.wetFraction, 4.15f));
    // The circle's to the left meets the box; the box's down nothing; an array of one holds one
    PURR_CHECK(c.knobRays == 1 && near(c.knobDistance, 1.5f) && c.boxMet);
    PURR_CHECK(c.down == 0);
    PURR_CHECK(c.fitted == 1);
    // An array kept in a field is filled as one made there: the body's first two
    PURR_CHECK(c.kept == 2 && near(c.keptFirst, 1.655f));
    // Sunk in the wall's top, it meets the wall where it starts, its normal up out of it and not against the way, and a box in its foot down
    PURR_CHECK(c.deepCasts == 1 && c.deepDistance == 0.0f && at(c.deepNormal, 0, 1));
    PURR_CHECK(c.deepBoxDistance == 0.0f && at(c.deepBoxNormal, 0, -1));
    purr_world_free(&world);
}
