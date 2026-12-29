// Runners at eight speeds over flat floors of tiles with holes under them, and one that slides down a wall of them
// (web/tests/lower/tilemap-seams, whose lowered Purr this is), run with the Box2D package: none is stopped or thrown

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(web_tilemap_seams_runs)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 160; i++) purr_world_tick(&world);
    int runners = 0, ran = 0, level = 0, heard = 0, slid = 0, solid = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Runner(&world, e)) {
            const Runner r = purr_get_Runner(&world, e);
            const float x = fmodf(r.x, 100.0f), meant = 0.5f + r.speed * (float)(r.ticks - 1) / 60.0f;
            printf("    speed %g: x %.3f of %.3f, up %.4f, touched %d, hit %d\n", (double)r.speed, (double)x, (double)meant, (double)r.top, r.touches, r.hits);
            runners++;
            ran += fabsf(x - meant) < 0.5f;
            level += r.top < 0.02f;
            heard += r.touches >= 1 && r.hits >= 1;
        }
        if (purr_has_Slider(&world, e)) slid += purr_get_Slider(&world, e).y < 2.0f;
        if (purr_has_Probe(&world, e)) {
            const Probe p = purr_get_Probe(&world, e);
            printf("    inside a tile %d, in a hole %d\n", p.inside, p.hole);
            solid += p.inside >= 1 && p.hole == 0;
        }
    }
    printf("    %d runners: %d ran, %d level, %d heard; slid %d\n", runners, ran, level, heard, slid);
    PURR_CHECK(runners == 24 && ran == 24 && level == 24 && heard == 24);
    PURR_CHECK(slid == 1);
    PURR_CHECK(solid == 1);
    purr_world_free(&world);
}
