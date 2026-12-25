// Another object's 2D colliders turned off, made triggers, moved and given a material from code, and its platform turned
// (compiler/csharp/tests/identity-colliders-others2d, whose lowered Purr this is), run with the Box2D package on the
// scene the build would write (yard.tprefab). 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static Keeper2D keeper(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Keeper2D(&world, e)) return purr_get_Keeper2D(&world, e);
    }
    return (Keeper2D){0};
}

static float crate(const int over)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Crate(&world, e) && purr_get_Crate(&world, e).over == over) return purr_get_Box2D_Body(&world, e).position.y;
    }
    return NAN;
}

static void tick_to(const int to)
{
    while (keeper().ticks < to) purr_world_tick(&world);
}

static bool rests(const int over, const float at)
{
    if (fabsf(crate(over) - at) < 0.03f) return true;
    printf("    crate %d at %.9g on tick %d, not %.9g\n", over, (double)crate(over), (int)keeper().ticks, (double)at);
    return false;
}

// The polygon's two pieces are one collider: both crates over it fall as it goes, and the box's stays
PURR_TEST(identity_colliders_others2d_run_a_polygon_whole)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(2);
    PURR_CHECK(keeper().polyOn && !keeper().boxTrigger && keeper().isPoly && keeper().noEdge);
    PURR_CHECK(rests(0, 0.7f) && rests(1, 0.7f) && rests(2, 0.7f));
    tick_to(9);
    PURR_CHECK(!keeper().polyOn);
    PURR_CHECK(rests(0, 0.7f) && crate(1) < 0.65f && crate(2) < 0.65f);
    tick_to(10);
    PURR_CHECK(keeper().boxTrigger);
    tick_to(29);
    PURR_CHECK(crate(0) < 0.5f);
    tick_to(30);
    PURR_CHECK(keeper().found == 3 && keeper().polyOn && !keeper().boxTrigger);
    purr_world_free(&world);
}

// The child's circle a half meter up, and slippery: its offset read, its shape's friction Ice's; the Wall's box as it was
PURR_TEST(identity_colliders_others2d_run_moved)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(39);
    PURR_CHECK(keeper().place.y == 0.0f);
    tick_to(41);
    PURR_CHECK(keeper().place.y == 0.5f);
    int circles = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Box2D_Circle(&world, e)) continue;
        const Box2D_Circle c = purr_get_Box2D_Circle(&world, e);
        circles++;
        PURR_CHECK(c.offset.x == 6.0f && c.offset.y == 0.5f && c.friction == 0.0f && c.bounce == 0.5f);
    }
    PURR_CHECK(circles == 1);
    purr_world_free(&world);
}

// The Ledge's effector turned over: the crates over both of its boxes, one a part, fall through
PURR_TEST(identity_colliders_others2d_run_a_platform_dropped)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(49);
    PURR_CHECK(rests(3, 0.45f) && rests(4, 0.45f) && keeper().turned == 0.0f);
    tick_to(75);
    PURR_CHECK(keeper().turned == 180.0f);
    PURR_CHECK(crate(3) < 0.0f && crate(4) < 0.0f);
    purr_world_free(&world);
}
