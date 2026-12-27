// What a web game's queries meet (web/tests/lower/queries2d, whose lowered Purr this is), run with the Box2D package: a wall
// on layer 2 that meets only layer 2

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(web_queries2d_run_answers)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 5; i++) purr_world_tick(&world);
    Asker a = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Asker(&world, e)) a = purr_get_Asker(&world, e);
    }
    printf("    any %d, its layer %d, another %d, as layer 1 %d\n", a.any, a.itsLayer, a.another, a.asLayer1);
    PURR_CHECK(a.any == 6 && a.itsLayer == 5); // Each kind of query finds it
    PURR_CHECK(a.another == 0 && a.asLayer1 == 0);
    purr_world_free(&world);
}
