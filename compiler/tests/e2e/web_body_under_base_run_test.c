// A base class's own methods on an object of a class under it that has a body (web/tests/lower/body-under-base, whose
// lowered Purr this is), run with the Box3D package: a coin that turns, and rises half a meter in each of its first four ticks

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(web_body_under_base_runs)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 30; i++) purr_world_tick(&world);
    Pickup p = {0};
    Finder f = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Pickup(&world, e)) p = purr_get_Pickup(&world, e);
        if (purr_has_Finder(&world, e)) f = purr_get_Finder(&world, e);
    }
    printf("    spins %d; found (%.6g, %.6g)\n", p.spins, (double)f.found.x, (double)f.found.y);
    PURR_CHECK(p.spins >= 28);
    PURR_CHECK(fabsf(f.found.x - 3) < 0.001f && fabsf(f.found.y - 2) < 0.001f);
    purr_world_free(&world);
}
