// Characters as Unreal's (centimeters.purr): one walks over a pipe on the floor that's no higher than its step, though the side it
// meets is too steep to stand on, as Unreal's looks at the hull's next sides too, and no faster than it walks. A wedge as steep
// stops it. Where a doorway too
// narrow or a corner stops one, it stands still: its skin threw it back out in every other tick.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include "centimeters.h"
#include "purr_test.h"

static purr_entity walker(const purr_world *w, const int i)
{
    return *(const purr_entity *)purr_list_at(w->Yard.walkers, i, sizeof(purr_entity));
}

PURR_TEST(box3d_characters_in_centimeters)
{
    enum { PIPES = 5, WEDGE = 5, LANES = 13 };
    static const char *const names[LANES] = {"pipe", "pipe", "pipe", "pipe", "pipe", "wedge", "doorway of 60", "doorway of 60, aslant",
        "doorway of 67", "doorway of 67, aslant", "corner of 90", "corner of 90, aslant", "corner of 50"};
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    float highest[LANES] = {0}, fastest[LANES] = {0}, shaken[LANES] = {0};
    purr_float3 before[LANES] = {0};
    for (int tick = 0; tick < 200; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < LANES; i++) {
            const purr_float3 p = purr_get_Box3D_Body(&w, walker(&w, i)).position;
            fastest[i] = fmaxf(fastest[i], purr_get_Walker(&w, walker(&w, i)).speed.x);
            if (p.z > highest[i]) highest[i] = p.z;
            if (tick >= 150) shaken[i] = fmaxf(shaken[i], fmaxf(fabsf(p.x - before[i].x), fmaxf(fabsf(p.y - before[i].y), fabsf(p.z - before[i].z))));
            before[i] = p;
        }
    }
    for (int i = 0; i < LANES; i++) {
        const purr_float3 p = purr_get_Box3D_Body(&w, walker(&w, i)).position;
        printf("    %s: at x %.1f, %.1f up, %.1f at most, %.0f a second, %.3f in a tick at the end\n", names[i], (double)p.x, (double)p.z, (double)highest[i],
               (double)fastest[i], (double)shaken[i]);
        if (i < PIPES) PURR_CHECK(p.x > 300 && p.z < 91 && highest[i] > 125 && highest[i] < 135 && fastest[i] < 601); // 88 and 2 above the pipe's top
        else PURR_CHECK(p.x < 0 && highest[i] < 100 && shaken[i] < 0.01f);
    }
    purr_world_free(&w);
}
