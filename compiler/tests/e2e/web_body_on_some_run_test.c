// One class on an entity with a body, on one without and spawned alone (web/tests/lower/body-on-some, whose lowered Purr
// this is), run with the Box3D package: each turns and rises a meter a tick from its own place

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(web_body_on_some_runs)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 10; i++) purr_world_tick(&world);
    int spinning = 0, risen = 0;
    float x = 0;
    Finder f = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Finder(&world, e)) f = purr_get_Finder(&world, e);
        if (!purr_has_Spin(&world, e)) continue;
        const Spin s = purr_get_Spin(&world, e);
        printf("    turns %d, was (%.6g, %.6g)\n", s.turns, (double)s.was.x, (double)s.was.y);
        spinning += s.turns >= 8;
        risen += fabsf(s.was.y - (float)(s.turns - 1)) < 0.001f; // Where it was before its last turn
        x += s.was.x;
    }
    PURR_CHECK(spinning == 3 && risen == 3 && fabsf(x - 111) < 0.001f);
    PURR_CHECK(fabsf(f.sum.x - 111) < 0.001f && f.sum.y > 20); // Read of each through a reference
    purr_world_free(&world);
}
