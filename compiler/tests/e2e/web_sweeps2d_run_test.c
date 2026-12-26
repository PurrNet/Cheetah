// What a body would hit if it moved, in a web game's simulated TypeScript (web/tests/lower/sweeps2d, whose lowered Purr this is),
// run with the Box2D package: a crate at rest on a floor, 4 from a wall, asks about itself and about a lift over it

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool near(const float x, const float y)
{
    return fabsf(x - y) < 0.02f;
}

PURR_TEST(web_sweeps2d_run_answers)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 60; i++) purr_world_tick(&world);
    CrateState c = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_CrateState(&world, e)) c = purr_get_CrateState(&world, e);
    }
    printf("    ahead %.6g normal (%.6g, %.6g); along %d left %d by mask %.6g; sensor %.6g; all %d, with the start %d; over %d; turned %.6g; the lift's %.6g\n",
           (double)c.ahead, (double)c.wall.x, (double)c.wall.y, c.along, c.left, (double)c.leftByMask, (double)c.sensor, c.all, c.started, c.over,
           (double)c.turned, (double)c.others);
    // The wall, and not the floor it stands on; its own mask leaves the left wall out, and one given for the question doesn't
    PURR_CHECK(near(c.ahead, 4) && c.wall.x < -0.99f && !c.along && !c.left && near(c.leftByMask, 4));
    PURR_CHECK(near(c.sensor, 2.25f) && c.all == 2 && c.started == 2); // The trigger where asked for, and the floor
    PURR_CHECK(!c.over && near(c.turned, 4.5f - 0.70710678f)); // From another place, and turned there
    PURR_CHECK(near(c.others, 3.5f)); // The lift, down to the crate
    purr_world_free(&world);
}
