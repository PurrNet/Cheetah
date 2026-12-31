// A web game's tilemaps, each one collider of several shapes (web/tests/lower/tilemap-once, whose lowered Purr this is), run
// with the Box2D package: a ray and a cast across one's arms meet it once, at the nearest, what slides along it or goes
// through it hears one touch and one parting, and what is in a trigger is in all of it

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(web_tilemap_once_runs)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 240; i++) purr_world_tick(&world);
    int askers = 0, slid = 0, within = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Asker(&world, e)) {
            const Asker a = purr_get_Asker(&world, e);
            printf("    level %d: a ray meets %d, a cast %d, the first at %.3f, a box over it %d\n", a.row, a.rays, a.casts, (double)a.first, a.around);
            askers++;
            const int lamp = a.row == 2; // The circle beside that one is another collider of its entity's
            PURR_CHECK(a.rays == 1 + lamp && a.casts == 1 + lamp);
            PURR_CHECK(fabsf(a.first - 1.9f / 14.0f) < 1e-2f); // The nearest arm's side, at x 0
            PURR_CHECK(a.around == 1);
        }
        if (purr_has_Rolls(&world, e)) {
            const Rolls r = purr_get_Rolls(&world, e);
            printf("    along level %d: touched %d, parted %d\n", r.on, r.touches, r.parts);
            slid += r.touches == 1 && r.parts == 1;
        }
        if (purr_has_Zoned(&world, e)) within = purr_get_Zoned(&world, e).within;
    }
    PURR_CHECK(askers == 4);
    PURR_CHECK(slid == 4);
    PURR_CHECK(within == 1);
    purr_world_free(&world);
}
