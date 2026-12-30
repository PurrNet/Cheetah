// A curb higher than a character's step offset stops it, as Unity's (curbs.purr), also where its round bottom would slide up
// the edge: with a step offset of 0 it climbed one of 10 cm. What's no higher than its feet, which are the skin above the
// floor, what's under the step offset and a ramp it walks up still.

#include <stdbool.h>
#include <stdio.h>
#include "curbs.h"
#include "purr_test.h"

PURR_TEST(box3d_curbs_over_the_step_offset_stop_a_character)
{
    enum { LANES = 5 };
    static const char *const names[LANES] = {"0.10 m, no step", "0.20 m, a step of 0.10", "0.05 m, no step", "0.10 m, a step of 0.30", "a ramp, no step"};
    static const float tops[LANES] = {0, 0, 0.05f, 0.1f, 1};
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 50.0f);
    float highest[LANES] = {0};
    purr_float3 at[LANES];
    for (int tick = 0; tick < 150; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < LANES; i++) {
            at[i] = purr_get_Box3D_Body(&w, *(const purr_entity *)purr_list_at(w.Curbs.walkers, i, sizeof(purr_entity))).position;
            if (at[i].y > highest[i]) highest[i] = at[i].y;
        }
    }
    for (int i = 0; i < LANES; i++) {
        printf("    %s: at x %.3f, %.3f up, %.3f at most\n", names[i], (double)at[i].x, (double)at[i].y - 1.08, (double)highest[i] - 1.08);
        if (tops[i] == 0) PURR_CHECK(at[i].x > 1.4f && at[i].x < 1.85f && highest[i] < 1.09f); // Unity's stands at 1.78 before the first
        else PURR_CHECK(at[i].x > 7.5f && at[i].y > 1.07f + tops[i] && at[i].y < 1.09f + tops[i]);
    }
    purr_world_free(&w);
}
