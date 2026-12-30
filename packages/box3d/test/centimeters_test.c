// Characters as Unreal's (centimeters.purr): one walks over a pipe on the floor that's no higher than its step, though the side it
// meets is too steep to stand on, as Unreal's looks at the hull's next sides too, and no faster than it walks. A wedge as steep
// stops it.

#include <stdbool.h>
#include <stdio.h>
#include "centimeters.h"
#include "purr_test.h"

static purr_entity walker(const purr_world *w, const int i)
{
    return *(const purr_entity *)purr_list_at(w->Yard.walkers, i, sizeof(purr_entity));
}

PURR_TEST(box3d_a_character_in_centimeters_walks_over_a_pipe)
{
    enum { PIPES = 5, WEDGE = 5, LANES = 6 };
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    float highest[LANES] = {0}, fastest[LANES] = {0};
    for (int tick = 0; tick < 90; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < LANES; i++) {
            const float z = purr_get_Box3D_Body(&w, walker(&w, i)).position.z;
            const float speed = purr_get_Walker(&w, walker(&w, i)).speed.x;
            if (z > highest[i]) highest[i] = z;
            if (speed > fastest[i]) fastest[i] = speed;
        }
    }
    for (int i = 0; i < LANES; i++) {
        const purr_float3 p = purr_get_Box3D_Body(&w, walker(&w, i)).position;
        printf("    %s %d: at x %.1f, %.1f up, %.1f at most, %.0f a second\n", i < PIPES ? "pipe" : "wedge", i, (double)p.x, (double)p.z, (double)highest[i],
               (double)fastest[i]);
        if (i < PIPES) PURR_CHECK(p.x > 300 && p.z < 91 && highest[i] > 125 && highest[i] < 135 && fastest[i] < 601); // 88 and 2 above the pipe's top
        else PURR_CHECK(p.x < 0 && highest[i] < 100);
    }
    purr_world_free(&w);
}
