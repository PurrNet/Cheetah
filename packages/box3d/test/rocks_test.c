// Round ground too steep to walk on stops a character as a ramp does (rocks.purr), whatever its size: it went up a rock a step at
// a time. What's under the step offset, or no steeper than the slope limit, it walks over still.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include "rocks.h"
#include "purr_test.h"

PURR_TEST(box3d_rocks_too_steep_stop_a_character)
{
    static const char *const names[] = {"a rock 1 m high", "a rock 2 m high", "a rock 3 m high", "a log", "a stone", "a dome"};
    static const float from[] = {4, 3, 2, 4}; // Where each begins, at the floor
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    float highest[6] = {0};
    for (int tick = 0; tick < 180; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < 6; i++) {
            const float y = purr_get_Box3D_Body(&w, *(const purr_entity *)purr_list_at(w.Rocks.walkers, i, sizeof(purr_entity))).position.y;
            if (y > highest[i]) highest[i] = y;
        }
    }
    for (int i = 0; i < 6; i++) {
        const purr_float3 p = purr_get_Box3D_Body(&w, *(const purr_entity *)purr_list_at(w.Rocks.walkers, i, sizeof(purr_entity))).position;
        printf("    %s: at x %.3f, %.3f m up at most\n", names[i], (double)p.x, (double)highest[i]);
        if (i < 4) PURR_CHECK(p.x > from[i] - 1 && p.x < from[i] + 0.2f && highest[i] < 0.2f);
        else PURR_CHECK(p.x > 17.9f && highest[i] > (i == 4 ? 0.2f : 1.0f));
    }
    purr_world_free(&w);
}
