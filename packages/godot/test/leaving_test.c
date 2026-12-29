// Characters that jump off a lift (leaving.purr), as Godot 4.7.2 has them: Platform On Leave's Add Velocity, Add Upward
// Velocity and Do Nothing, of one going up at 1 m/s and one going down, both across at 2 m/s.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "leaving.h"
#include "purr_test.h"

static purr_world w;

// How far it goes in the 19 ticks from the one after it jumped, and its speed then
static const float godots[6][4] = {{0.633f, 1.331f, 2, 2.733f}, {0.633f, 0.698f, 2, 0.733f}, {0.633f, 1.331f, 2, 2.733f}, {0.633f, 1.015f, 2, 1.733f},
    {0, 1.015f, 0, 1.733f}, {0, 1.015f, 0, 1.733f}};

PURR_TEST(godot_characters_leave_platforms_as_godots_do)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 55; i++) purr_world_tick(&w);
    int wrong = 0;
    for (int i = 0; i < 12; i++)
    {
        const Left *const l = purr_list_at(w.Leaving.lanes, i, sizeof(Left));
        const float *const want = godots[i % 6];
        if (l->stood && fabsf(l->went.x - want[0]) < 0.01f && fabsf(l->went.y - want[1]) < 0.02f && fabsf(l->velocity.x - want[2]) < 0.01f
            && fabsf(l->velocity.y - want[3]) < 0.02f)
            continue;
        wrong += 1;
        printf("    %s mode %d %s: went %.3f %.3f at %.3f %.3f; Godot %.3f %.3f at %.3f %.3f%s\n", i < 6 ? "2D" : "3D", i / 2 % 3, i % 2 ? "down" : "up",
            (double)l->went.x, (double)l->went.y, (double)l->velocity.x, (double)l->velocity.y, (double)want[0], (double)want[1], (double)want[2],
            (double)want[3], l->stood ? "" : " (never stood on it)");
    }
    PURR_CHECK(wrong == 0);
    purr_world_free(&w);
}
