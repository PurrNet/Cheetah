// A character goes where it fits (tight.purr), as in Unity: the skin width it's kept from what it meets is room it needn't have on
// both sides. It was stuck at a corridor narrower than itself and two skins, and at a door that much too low. Where it's stopped it
// stands still, whatever holds it: it went a skin's width back and forth each tick.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include "tight.h"
#include "purr_test.h"

static purr_float3 place(const purr_world *w, const int i)
{
    return purr_get_Box3D_Body(w, *(const purr_entity *)purr_list_at(w->Tight.walkers, i, sizeof(purr_entity))).position;
}

PURR_TEST(box3d_characters_go_where_they_fit)
{
    enum { LANES = 28, NARROW = 14, LOW = 15, STOPS = 22 };
    static const struct { const char *name; float width, height, radius; } lanes[LANES] = {
        {"a corridor 1.02 m wide", 1.02f, 0, 0.5f}, {"1.10 m", 1.1f, 0, 0.5f}, {"1.14 m", 1.14f, 0, 0.5f}, {"1.16 m", 1.16f, 0, 0.5f},
        {"1.02 m, not from the middle", 1.02f, 0, 0.5f}, {"1.10 m, from farther aside", 1.1f, 0, 0.5f}, {"1.10 m, along a wall", 1.1f, 0, 0.5f},
        {"1.02 m, over a curb", 1.02f, 0, 0.5f}, {"0.90 m, a thinner one", 0.9f, 0, 0.4f}, {"a door 2.02 m high", 0, 2.02f, 0.5f},
        {"2.10 m", 0, 2.1f, 0.5f}, {"2.14 m", 0, 2.14f, 0.5f}, {"2.16 m", 0, 2.16f, 0.5f}, {"1.04 m wide and 2.05 m high", 1.04f, 2.05f, 0.5f},
        {"too narrow", 0.98f, 0, 0.5f}, {"too low", 0, 1.98f, 0.5f},
        {"2.44 m high, the step 0.45 m", 0, 2.44f, 0.5f}, {"2.30 m", 0, 2.3f, 0.5f}, {"2.20 m", 0, 2.2f, 0.5f},
        {"2.04 m", 0, 2.04f, 0.5f}, {"0.98 m, crouched", 0, 0.98f, 0.34f}, {"2.40 m, over a curb", 0, 2.4f, 0.5f},
        {"0.95 m wide, too narrow", 0.95f, 0, 0.5f}, {"a slope too steep", 0, 0, 0.5f}, {"a corner", 0, 0, 0.5f}, {"a wall that leans", 0, 0, 0.5f},
        {"a ramp under a beam", 0, 0, 0.5f}, {"too low, under a beam that could move", 0, 1.98f, 0.5f}};
    static const int by[LANES] = {[16] = 158, 158, 158, 158, 158, 158}; // Open ground takes 157 ticks: these cost none
    enum { CROUCHED = 20 };
    purr_world w = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    int through[LANES] = {0};
    float deepest[LANES] = {0}, wandered[LANES] = {0}, before[LANES] = {0}, fastest[LANES] = {0}, shaken[LANES] = {0};
    purr_float3 stood[LANES] = {0}, last[LANES] = {0};
    for (int tick = 0; tick < 420; tick++) {
        purr_world_tick(&w);
        for (int i = 0; i < LANES; i++) {
            const purr_float3 p = place(&w, i);
            if (getenv("TIGHT") && atoi(getenv("TIGHT")) == i) printf("      %d: %.4f %.4f %.4f\n", tick, (double)p.x, (double)p.y, (double)(p.z - 20.0f * (float)i));
            if (p.x - before[i] > fastest[i]) fastest[i] = p.x - before[i];
            before[i] = p.x;
            if (!through[i] && p.x > 8) through[i] = tick + 1;
            if (p.x > 3 && p.x < 7) {
                const float side = lanes[i].width > 0 ? fabsf(p.z - 20.0f * (float)i) + lanes[i].radius - lanes[i].width / 2 : 0;
                const float head = lanes[i].height > 0 ? p.y + (i == CROUCHED ? 0.8f : 2) - lanes[i].height : 0;
                if (side > deepest[i]) deepest[i] = side;
                if (head > deepest[i]) deepest[i] = head;
            }
            if (-p.y > deepest[i]) deepest[i] = -p.y;
            if (tick >= 360) shaken[i] = fmaxf(shaken[i], fmaxf(fabsf(p.x - last[i].x), fmaxf(fabsf(p.y - last[i].y), fabsf(p.z - last[i].z))));
            last[i] = p;
            if (tick == 80) stood[i] = p;
            if (tick > 80 && tick < 119) wandered[i] = fmaxf(wandered[i], fmaxf(fabsf(p.x - stood[i].x), fmaxf(fabsf(p.y - stood[i].y), fabsf(p.z - stood[i].z))));
        }
    }
    for (int i = 0; i < LANES; i++) {
        const purr_float3 p = place(&w, i);
        printf("    %s: past it at tick %d, %.4f m into what's around it at most, %.4f m gone standing, %.4f m in a tick at most and %.4f at the end, ends at x %.4f, y %.4f\n", lanes[i].name, through[i],
               (double)deepest[i], (double)wandered[i], (double)fastest[i], (double)shaken[i], (double)p.x, (double)p.y);
        PURR_CHECK(deepest[i] < 0.001f && wandered[i] < 0.001f && fastest[i] < 0.09f); // 5 m/s are 0.083 m a tick
        PURR_CHECK(shaken[i] < 0.001f);
        if (i == NARROW || i == LOW || i >= STOPS) {
            PURR_CHECK(p.x < (i > STOPS ? 7 : 3));
            continue;
        }
        // 8 m at 5 m/s are 96 ticks, and it stood for 60, wherever the step
        // would take its head; in the open again it keeps its skin from the wall and the floor
        PURR_CHECK(through[i] > 0 && through[i] < (by[i] ? by[i] : 180));
        PURR_CHECK(fabsf(p.x - (12 - lanes[i].radius - 0.085f)) < 0.01f && fabsf(p.y - 0.085f) < 0.01f);
    }
    purr_world_free(&w);
}
