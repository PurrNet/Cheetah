// What a level of 1,000 tiles costs a tick in each form Unity's 2D physics gives it (packages/box2d/test/tilemaps.purr):
// a TilemapCollider2D alone, each tile a polygon of one static body (the first the
// body's, the rest parts, as purr unity bakes one), or merged by a CompositeCollider2D into Polygons or Outlines, as
// Unity 6000.3's editor exported them. 300 crates fall onto its terraces: the ticks while they fall and land ("moving",
// ticks 20 to 140) and once every crate is asleep ("at rest", 300 ticks) are timed, and the first tick, which makes the
// level. Printed are the least, the quarter and the median tick of each. The test checks that every crate comes to
// rest on the level in each form; nothing is checked of the times, which are the machine's.
//
// TILEMAPS_FORM=0, 1 or 2 in the environment runs that form alone and prints one line of it, for a process a run
// pinned to one core at high priority by whoever measures.

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

#define DT (1.0f / 60.0f)
#define MOVING_FROM 20
#define MOVING_TO 140
#define REST_TICKS 300
#define MOST_TICKS 3000

static const char *const forms[] = {"tiles", "polygons", "outlines"};

static int by_size(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

// How many crates are asleep, and the lowest of them
static int asleep(purr_world *w, float *lowest)
{
    int count = 0;
    *lowest = 1e9f;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Crate(w, e)) continue;
        const Box2D_Body body = purr_get_Box2D_Body(w, e);
        count += body.asleep;
        if (body.position.y < *lowest) *lowest = body.position.y;
    }
    return count;
}

// Ticks the level in `form`, timing each tick: what each part took, least / quarter / median in ms, into `out`
// (first tick, moving, at rest). False where the crates didn't all come to rest on the level
static bool run(const int form, double out[3][3])
{
    static purr_world w; // (Too big for the stack)
    static uint64_t moving[MOVING_TO - MOVING_FROM], rest[REST_TICKS];
    purr_world_init(&w, DT);
    w.Level.form = form;
    uint64_t began = purr_time_now_ns();
    purr_world_tick(&w);
    const uint64_t first = purr_time_now_ns() - began;
    int tick = 1;
    for (; tick < MOVING_TO; tick++) {
        began = purr_time_now_ns();
        purr_world_tick(&w);
        if (tick >= MOVING_FROM) moving[tick - MOVING_FROM] = purr_time_now_ns() - began;
    }
    float lowest;
    while (asleep(&w, &lowest) < w.Level.crates && tick < MOST_TICKS) purr_world_tick(&w), tick++;
    const bool resting = asleep(&w, &lowest) == w.Level.crates && lowest > 6;
    if (!resting) printf("    %s: %d of %d crates asleep after %d ticks, the lowest at y %.2f\n", forms[form], asleep(&w, &lowest), w.Level.crates, tick, lowest);
    for (int i = 0; i < REST_TICKS; i++) {
        began = purr_time_now_ns();
        purr_world_tick(&w);
        rest[i] = purr_time_now_ns() - began;
    }
    purr_world_free(&w);
    qsort(moving, MOVING_TO - MOVING_FROM, sizeof moving[0], by_size);
    qsort(rest, REST_TICKS, sizeof rest[0], by_size);
    for (int k = 0; k < 3; k++) out[0][k] = first / 1e6;
    const int m = MOVING_TO - MOVING_FROM;
    out[1][0] = moving[0] / 1e6, out[1][1] = moving[m / 4] / 1e6, out[1][2] = moving[m / 2] / 1e6;
    out[2][0] = rest[0] / 1e6, out[2][1] = rest[REST_TICKS / 4] / 1e6, out[2][2] = rest[REST_TICKS / 2] / 1e6;
    return resting;
}

PURR_TEST(box2d_tilemap_level_costs)
{
    const char *only = getenv("TILEMAPS_FORM");
    for (int form = 0; form < 3; form++) {
        if (only && atoi(only) != form) continue;
        double t[3][3];
        PURR_CHECK(run(form, t));
        printf("    %-8s first tick %.3f ms; moving %.4f / %.4f / %.4f ms; at rest %.4f / %.4f / %.4f ms (least / quarter / median)\n",
               forms[form], t[0][0], t[1][0], t[1][1], t[1][2], t[2][0], t[2][1], t[2][2]);
    }
}
