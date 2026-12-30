// A Godot 2D level in the match (packages/box2d/test/godot2d.purr): Box2D in pixels, told a
// meter is 100 of them, with 300 crates dropped onto a level of 1,000 tiles of 64 pixels in four forms: a TileMapLayer
// as the Godot addon builds it (its outline and 14 boxes inside it, of one static body), the boxes alone, the same layer
// a box a tile, and a StaticBody2D a tile. Checked: Box2D took the units, every crate comes to rest on the level in each form, the
// merged form's world hash after 600 ticks is the pinned one (and the same on a second run), and a crate's fall is
// Godot's free fall where it falls freely. Printed: what a tick costs in each form, the ticks while the crates fall
// and land ("moving", ticks 20 to 140) and once every one is asleep ("at rest", 300 ticks), least / quarter / median. Nothing is checked of the times, which are the machine's.
//
// GODOT2D_FORM=0, 1, 2 or 3 in the environment runs that form alone (its times; the hash is checked with form 0).

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/time.h"
#include "purr_test.h"

float b2GetLengthUnitsPerMeter(void);

#define DT (1.0f / 60.0f)
#define MOVING_FROM 20
#define MOVING_TO 140
#define REST_TICKS 300
#define MOST_TICKS 3000
#define HASH_TICKS 600
// The merged level's world after HASH_TICKS ticks (on one thread and many, native and web alike)
#define MERGED_HASH 0x612ef5f72b25840bull

static const char *const forms[] = {"merged", "tiles", "bodies", "outline"};

static int by_size(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return x < y ? -1 : x > y;
}

// How many crates are asleep, and the lowest of them (the greatest y: Godot's y is down)
static int asleep(purr_world *w, float *lowest)
{
    int count = 0;
    *lowest = -1e9f;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Crate(w, e)) continue;
        const Box2D_Body body = purr_get_Box2D_Body(w, e);
        count += body.asleep;
        if (body.position.y > *lowest) *lowest = body.position.y;
    }
    return count;
}

// The first crate's body, as it falls
static Box2D_Body first_crate(purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Crate(w, e)) return purr_get_Box2D_Body(w, e);
    }
    return (Box2D_Body){0};
}

// Ticks the level in `form`, timing each tick (least / quarter / median in ms into `out`: first tick, moving, at rest).
// False where the crates didn't all come to rest on it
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
    // On the level: the lowest crate on the 6 tiles of the lowest columns, its middle 32 pixels over their top
    const bool resting = asleep(&w, &lowest) == w.Level.crates && lowest < -6 * 64.0f - 31.0f;
    printf("    %s: %d of %d crates asleep after %d ticks, the lowest at y %.2f\n", forms[form], asleep(&w, &lowest), w.Level.crates, tick, lowest);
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

static uint64_t merged_hash(void)
{
    static purr_world w;
    purr_world_init(&w, DT);
    w.Level.form = 0;
    for (int i = 0; i < HASH_TICKS; i++) purr_world_tick(&w);
    const uint64_t hash = purr_world_hash(&w);
    purr_world_free(&w);
    return hash;
}

// Box2D in pixels: told 100 a meter, its crates fall as Godot's do (980 pixels a second squared, less Godot's linear
// damping of 0.1) and not at a meter's greatest speed. A crate's next 30 ticks from where the first left it: Box2D's
// integration over its 4 substeps (v += g h, v /= 1 + c h, y += v h) worked out here, to a tenth of a pixel
PURR_TEST(box2d_godot_units)
{
    static purr_world w;
    purr_world_init(&w, DT);
    purr_world_tick(&w);
    PURR_CHECK(b2GetLengthUnitsPerMeter() == 100.0f);
    const Box2D_Body start = first_crate(&w);
    double v = start.velocity.y, y = start.position.y;
    const double h = DT / 4.0;
    for (int i = 0; i < 30; i++) {
        purr_world_tick(&w);
        for (int k = 0; k < 4; k++) {
            v = (v + 980.0 * h) / (1.0 + 0.1 * h);
            y += v * h;
        }
    }
    const float fell = first_crate(&w).position.y - start.position.y;
    const double free = y - start.position.y;
    printf("    a crate fell %.3f pixels in 30 ticks (from %.3f pixels a second); free fall with Godot's gravity and damping says %.3f\n",
           fell, start.velocity.y, free);
    PURR_CHECK(fell > free - 0.1 && fell < free + 0.1);
    purr_world_free(&w);
}

PURR_TEST(box2d_godot_level_hash)
{
    const uint64_t a = merged_hash(), b = merged_hash();
    printf("    the merged level's world after %d ticks: %016llx, again %016llx\n", HASH_TICKS, (unsigned long long)a, (unsigned long long)b);
    PURR_CHECK(a == b);
    PURR_CHECK(a == MERGED_HASH);
}

PURR_TEST(box2d_godot_level_costs)
{
    const char *only = getenv("GODOT2D_FORM");
    for (int form = 0; form < 4; form++) {
        if (only && atoi(only) != form) continue;
        double t[3][3];
        PURR_CHECK(run(form, t));
        printf("    %-7s first tick %.3f ms; moving %.4f / %.4f / %.4f ms; at rest %.4f / %.4f / %.4f ms (least / quarter / median)\n",
               forms[form], t[0][0], t[1][0], t[1][1], t[1][2], t[2][0], t[2][1], t[2][2]);
    }
}
