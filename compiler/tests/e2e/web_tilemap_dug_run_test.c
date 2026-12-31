// Tiles dug and built by TypeScript's code (web/tests/lower/tilemap-dug, whose lowered Purr this is), run with the Box2D and
// Tiles packages: what stood on one falls, one that was built holds, and a trigger's and a moving body's are changed too

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static float ys[8];
static int marbles, left, entered, outside;
static float angle;

// Marbles in the order they were spawned
static void look(void)
{
    marbles = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Ball(&world, e) && marbles < 8) ys[marbles++] = purr_get_Ball(&world, e).y;
        if (purr_has_Digger(&world, e)) left = purr_get_Digger(&world, e).left, outside = purr_get_Digger(&world, e).outside;
        if (purr_has_Pool(&world, e)) entered = purr_get_Pool(&world, e).entered;
        if (purr_has_Raft(&world, e)) angle = purr_get_Raft(&world, e).angle;
    }
    printf("    marbles at %.2f %.2f %.2f %.2f %.2f %.2f %.2f; %d tiles, %d in the water, the raft at %.2f\n", (double)ys[0], (double)ys[1], (double)ys[2],
        (double)ys[3], (double)ys[4], (double)ys[5], (double)ys[6], left, entered, (double)angle);
}

static int rests(float y, float at) { return fabsf(y - at) < 0.05f; }

PURR_TEST(web_tilemap_dug_runs)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 29; i++) purr_world_tick(&world);
    look();
    PURR_CHECK(marbles == 7 && left == 38 && rests(angle, 0));   // One hole, and one dug before the first tick
    for (int i = 29; i < 59; i++) purr_world_tick(&world);
    look();
    PURR_CHECK(rests(ys[0], 2.4f) && rests(ys[1], 2.4f) && ys[3] < 0);
    for (int i = 59; i < 99; i++) purr_world_tick(&world);
    look();
    PURR_CHECK(left == 36 && !outside);
    PURR_CHECK(ys[0] < 1 && rests(ys[1], 2.4f) && ys[3] < 0);
    PURR_CHECK(rests(ys[4], 11.4f));   // On the roof, which had no tile
    PURR_CHECK(entered == 1);
    PURR_CHECK(fabsf(angle) > 0.2f);
    for (int i = 99; i < 100; i++) purr_world_tick(&world);
    for (int i = 100; i < 160; i++) purr_world_tick(&world);
    look();
    PURR_CHECK(ys[1] < 1);   // The whole of it off
    PURR_CHECK(rests(ys[4], 11.4f));
    purr_world_free(&world);
}
