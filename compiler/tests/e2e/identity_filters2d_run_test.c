// Unity's ContactFilter2D from simulated code, in a game written in C# (compiler/csharp/tests/identity-filters2d, whose
// lowered Purr this is), run with the Box2D package: IsTouching and GetContacts of a body, a collider and Physics2D, and
// a body's and a collider's casts, each with a filter, asked on the tenth tick of a crate at rest on a floor with a wall
// on layer 9 against its right side and water on layer 4 over its left, and of a kinematic box with a trigger and walls
// on layers 2 and 9 to its left. What each keeps is what Unity's 2D keeps (measured on 6000.0.85f2):
// a trigger's touch where the filter keeps triggers, by the other's layer, by the normal of
// a touch's points (a trigger's has none) or of a cast's hit, the normal's angle as Unity's.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static purr_entity sifter(const int kind)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Sifter(&world, e) && purr_get_Sifter(&world, e).kind == kind) return e;
    }
    return (purr_entity){0};
}

static void tick_to(const int ticks)
{
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Sifter(&world, sifter(0)) && purr_has_Sifter(&world, sifter(1)));
    while (purr_get_Sifter(&world, sifter(0)).ticks < ticks) purr_world_tick(&world);
}

// The crate's: on the ground and against the wall by their normals, under no roof; in the water as a trigger by its
// layer, not with triggers left out, and whatever a normal's range says (a trigger's touch has no points, and Unity's
// keeps it so); the wall by its layer. The floor's two points are the ground's, four with the wall's; three colliders,
// two with no trigger. The floor is ground, the wall isn't; Physics2D asks the same. A filter with a normal's range
// filters; one that keeps everything doesn't
PURR_TEST(identity_filters2d_run_the_crate_asks)
{
    purr_world_init(&world, 1.0f / 50.0f);
    tick_to(10);
    const Sifter s = purr_get_Sifter(&world, sifter(0));
    printf("    grounded %d walled %d roofed %d; wet %d dry %d on nine %d wet up %d\n", s.grounded, s.walled, s.roofed, s.wet, s.dry, s.onNine, s.wetUp);
    printf("    points: ground %d all %d floor %d; colliders: all %d solid %d; floor ground %d wall ground %d statics %d\n", (int)s.groundPoints,
           (int)s.allPoints, (int)s.floorPoints, (int)s.allColliders, (int)s.solidColliders, s.floorGround, s.wallGround, s.statics);
    printf("    filtering %d %d; up %d down %d angle %d; round 0x%x\n", s.groundFilters, s.everythingFilters, s.upKept, s.downKept, s.angleKept,
           (unsigned)s.angles);
    PURR_CHECK(s.grounded && s.walled && !s.roofed);
    PURR_CHECK(s.wet && !s.dry && s.onNine && s.wetUp);
    PURR_CHECK(s.groundPoints == 2 && s.allPoints == 4 && s.floorPoints == 2);
    PURR_CHECK(s.allColliders == 3 && s.solidColliders == 2);
    PURR_CHECK(s.floorGround && !s.wallGround && s.statics);
    PURR_CHECK(s.groundFilters && !s.everythingFilters);
    PURR_CHECK(s.upKept && !s.downKept && s.angleKept);
    // 315 and 45 set the other way round keep what is between 45 and 315: of 7, 37, 67 ... 337 degrees, 67 to 307, the
    // third to the eleventh
    PURR_CHECK(s.angles == 0x7fc);
    purr_world_free(&world);
}

// What overlaps the crate where it is, with Unity's skin: the floor under it, the wall against it and the water over
// it; the two with no triggers, the wall on layer 9; one in an array of one; the body's and Physics2D's the same
PURR_TEST(identity_filters2d_run_the_crate_overlaps)
{
    purr_world_init(&world, 1.0f / 50.0f);
    tick_to(10);
    const Sifter s = purr_get_Sifter(&world, sifter(0));
    printf("    overlaps: all %d list %d solid %d nine %d one %d body %d physics %d\n", (int)s.overlapAll, (int)s.overlapList, (int)s.overlapSolid,
           (int)s.overlapNine, (int)s.overlapOne, (int)s.bodyOverlap, (int)s.physicsOverlap);
    PURR_CHECK(s.overlapAll == 3 && s.overlapList == 3 && s.physicsOverlap == 3);
    PURR_CHECK(s.overlapSolid == 2 && s.bodyOverlap == 2);
    PURR_CHECK(s.overlapNine == 1 && s.overlapOne == 1);
    purr_world_free(&world);
}

// The box's casts to its left: the trigger and the two walls with no filter; the walls with triggers left out; the one
// on layer 9 alone, 3.4 away less the slop; the walls, whose faces' normals point right (0 degrees), between -45 and 45,
// and none outside it; the collider's ray the walls
PURR_TEST(identity_filters2d_run_the_box_casts)
{
    purr_world_init(&world, 1.0f / 50.0f);
    tick_to(10);
    const Sifter s = purr_get_Sifter(&world, sifter(1));
    printf("    everything %d solids %d nines %d (%.6g away) rightward %d leftward %d rays %d\n", (int)s.everything, (int)s.solids, (int)s.nines,
           (double)s.nineDistance, (int)s.rightward, (int)s.leftward, (int)s.rays);
    PURR_CHECK(s.ticks == 10);
    PURR_CHECK(s.everything == 3 && s.solids == 2 && s.nines == 1);
    PURR_CHECK(fabsf(s.nineDistance - 3.4f) < 0.02f);
    PURR_CHECK(s.rightward == 2 && s.leftward == 0);
    PURR_CHECK(s.rays == 2);
    purr_world_free(&world);
}
