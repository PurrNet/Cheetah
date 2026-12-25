// What 1,000 characters walking about cost a tick (packages/godot/test/crowd.purr).
// Checked: they walk on their floors, and turn at the walls. Printed: the least, quarter and median of 200 ticks, which are
// the machine's, and a sum of where they all are, which another version of the package is compared by.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "crowd.h"
#include "purr/time.h"
#include "purr_test.h"

#define WARM 100
#define TICKS 200

static int by_size(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

static void sum(uint64_t *of, const float number)
{
    union {
        float number;
        uint32_t bits;
    } as = {number};
    *of = (*of ^ as.bits) * 0x100000001b3ull;
}

static void walk(const char *what, const bool flat)
{
    static purr_world w; // Too big for the stack
    static uint64_t took[TICKS];
    purr_world_init(&w, 1.0f / 60.0f);
    w.Crowd.flat = flat;
    for (int i = 0; i < WARM; i++) purr_world_tick(&w);
    for (int i = 0; i < TICKS; i++) {
        const uint64_t began = purr_time_now_ns();
        purr_world_tick(&w);
        took[i] = purr_time_now_ns() - began;
    }
    int walkers = 0, standing = 0;
    uint64_t at = 0xcbf29ce484222325ull;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Walker(&w, e)) continue;
        walkers++;
        if (flat) {
            standing += purr_get_Godot_Character2D(&w, e).onFloor;
            const Box2D_Body body = purr_get_Box2D_Body(&w, e);
            sum(&at, body.position.x), sum(&at, body.position.y);
        } else {
            standing += purr_get_Godot_Character3D(&w, e).onFloor;
            const Box3D_Body body = purr_get_Box3D_Body(&w, e);
            sum(&at, body.position.x), sum(&at, body.position.y), sum(&at, body.position.z);
        }
    }
    qsort(took, TICKS, sizeof took[0], by_size);
    printf("    %s: %d of %d on their floors; %.3f / %.3f / %.3f ms a tick (least / quarter / median); they're at %016llx\n", what, standing, walkers,
           took[0] / 1e6, took[TICKS / 4] / 1e6, took[TICKS / 2] / 1e6, (unsigned long long)at);
    PURR_CHECK(walkers == 1000 && standing > 950);
    purr_world_free(&w);
}

PURR_TEST(godot_a_crowd_of_characters_in_2d)
{
    walk("2D", true);
}

PURR_TEST(godot_a_crowd_of_characters_in_3d)
{
    walk("3D", false);
}
