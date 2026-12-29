// A game's own Hit, Part and Box beside the physics package's (web/tests/lower/physics-names, whose lowered Purr this
// is), run with the Box3D package: the ball that lands hears the package's Hit, and sends the game's

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(web_physics_names_runs)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 120; i++) purr_world_tick(&world);
    int balls = 0, parts = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Part(&world, e)) parts += purr_get_Part(&world, e).a > 100; // The game's, not the tower's two shapes
        if (!purr_has_Ball(&world, e)) continue;
        const Ball b = purr_get_Ball(&world, e);
        printf("    bumps %d, hurt %d, fast %g, near %d, far %g\n", b.bumps, b.hurt, (double)b.fast, b.near, (double)b.last.far);
        balls++;
        PURR_CHECK(b.bumps >= 1 && b.hurt == 2 * b.bumps && b.fast > 0);
        PURR_CHECK(b.near >= 1 && b.last.far > 0);
    }
    PURR_CHECK(balls == 1 && parts == 1);
    purr_world_free(&world);
}
