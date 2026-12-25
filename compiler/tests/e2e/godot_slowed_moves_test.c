// Godot's move_and_collide in a match whose code slows it (godot_slowed_moves.purr, and in 3D from C#
// godot_slowed_moves3d.purr): 120 a second along x by it and 60 along y by move_and_slide, wherever in the tick each is
// called. At half the scale the physics steps every other tick, and each goes half as far; at none it stays.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world w;

static bool near(const purr_float2 got, const float x, const float y)
{
    return got.x > x - 0.05f && got.x < x + 0.05f && got.y > y - 0.05f && got.y < y + 0.05f;
}

// What 60 ticks at a scale add to where each was
static void went(const float scale, const float x, const float y)
{
    const Went from = w.Went;
    w.Time_Scale.value = scale;
    for (int i = 0; i < 60; i++) purr_world_tick(&w);
    const Went to = w.Went;
    printf("    at %g, %d steps: alone (%g, %g), before (%g, %g), after (%g, %g), walled %g\n", (double)scale, to.steps - from.steps,
           (double)(to.alone.x - from.alone.x), (double)(to.alone.y - from.alone.y), (double)(to.before.x - from.before.x),
           (double)(to.before.y - from.before.y), (double)(to.after.x - from.after.x), (double)(to.after.y - from.after.y),
           (double)to.walled.x);
    PURR_CHECK(near(to.alone, from.alone.x + x, from.alone.y));
    PURR_CHECK(near(to.before, from.before.x + x, from.before.y + y));
    PURR_CHECK(near(to.after, from.after.x + x, from.after.y + y));
    PURR_CHECK(to.walled.x < 200.05f); // The wall, and the little a cast is let into it
}

PURR_TEST(godot_move_and_collide_goes_by_the_matchs_scale)
{
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_tick(&w);
    went(1.0f, 120.0f, 60.0f);
    went(0.5f, 60.0f, 30.0f);
    went(0.0f, 0.0f, 0.0f);
    went(0.5f, 60.0f, 30.0f);
    PURR_CHECK(w.Went.walled.x > 198.9f); // ...by the pixel that 2D keeps from it
    went(1.0f, 120.0f, 60.0f);
    PURR_CHECK(w.Went.walled.x > 198.9f);
    purr_world_free(&w);
}
