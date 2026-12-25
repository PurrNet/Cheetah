// What a blast does to a body (explosions.purr): Physics's Explosion gives, in each case Unity 6000.0.85f2 was measured
// in, the push Unity gave a body of a kilogram and the point Unity gave it at, to a ten-thousandth; and the package's
// center of mass and box of a body are where Box3D's shapes put them, or code. The same asked of a world set back to a
// snapshot of a tick before, whose Box3D world the question rebuilds, says the same.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "explosions.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
int32_t b3t_rebuilds(void);

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    purr_world_init(w, 1.0f / 50.0f);
}

static bool near(const purr_float3 a, const purr_float3 b, const float within)
{
    return fabsf(a.x - b.x) <= within && fabsf(a.y - b.y) <= within && fabsf(a.z - b.z) <= within;
}

// Each case's answer against Unity's, said where it differs; how many differ
static int wrong_cases(purr_world *w)
{
    int wrong = 0, asked = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Case(w, e)) continue;
        const Case c = purr_get_Case(w, e);
        asked += c.asked;
        const bool right = c.asked && c.gotReaches == c.reaches &&
                           (!c.reaches || (near(c.gotPush, c.push, 1e-4f) && near(c.gotPoint, c.point, 1e-4f)));
        if (!right) {
            printf("    case %d: %s, push (%.6f, %.6f, %.6f) at (%.6f, %.6f, %.6f); Unity's %s, (%.6f, %.6f, %.6f) at (%.6f, %.6f, %.6f)\n",
                   c.number, c.gotReaches ? "reaches" : "doesn't reach", (double)c.gotPush.x, (double)c.gotPush.y, (double)c.gotPush.z,
                   (double)c.gotPoint.x, (double)c.gotPoint.y, (double)c.gotPoint.z, c.reaches ? "reaches" : "doesn't",
                   (double)c.push.x, (double)c.push.y, (double)c.push.z, (double)c.point.x, (double)c.point.y, (double)c.point.z);
            wrong++;
        }
    }
    PURR_CHECK(asked == 21);
    return wrong;
}

static Probe probe(purr_world *w, const purr_entity body)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Probe(w, e) && purr_entity_equal(purr_get_Probe(w, e).body, body)) return purr_get_Probe(w, e);
    }
    return (Probe){0};
}

static void say(const char *name, const Probe p)
{
    printf("    %s: center (%.6f, %.6f, %.6f), in the world (%.6f, %.6f, %.6f), from (%.6f, %.6f, %.6f) to (%.6f, %.6f, %.6f)\n", name,
           (double)p.center.x, (double)p.center.y, (double)p.center.z, (double)p.worldCenter.x, (double)p.worldCenter.y,
           (double)p.worldCenter.z, (double)p.low.x, (double)p.low.y, (double)p.low.z, (double)p.high.x, (double)p.high.y,
           (double)p.high.z);
}

// Every case as Unity gave it
PURR_TEST(box3d_explosions_as_unitys)
{
    purr_world w = {0};
    start(&w);
    while (w.Blasts.tick < 3) purr_world_tick(&w);
    PURR_CHECK(wrong_cases(&w) == 0);
    purr_world_free(&w);
}

// A box's weight is centered at its middle, by Box3D, or where code put it; a box and a ball 2 m over it, at
// 2 * 0.5236 / 1.5236 of the way, by their volumes (the same density); each one's box is its shapes' own, a turned
// box's the corners' reach
PURR_TEST(box3d_explosions_centers_and_boxes)
{
    purr_world w = {0};
    start(&w);
    while (w.Blasts.tick < 3) purr_world_tick(&w);
    const purr_float3 zero = {0, 0, 0}, half = {0.5f, 0.5f, 0.5f}, low = {-0.5f, -0.5f, -0.5f};
    const Probe unit = probe(&w, w.Blasts.unit), heavier = probe(&w, w.Blasts.heavier), turned = probe(&w, w.Blasts.turned),
                pair = probe(&w, w.Blasts.pair);
    say("unit", unit);
    say("heavier", heavier);
    say("turned", turned);
    say("pair", pair);
    PURR_CHECK(near(unit.center, zero, 1e-6f) && near(unit.worldCenter, zero, 1e-6f));
    PURR_CHECK(near(unit.low, low, 1e-6f) && near(unit.high, half, 1e-6f));
    PURR_CHECK(heavier.center.x == 0.3f && heavier.center.y == 0 && heavier.center.z == 0);
    PURR_CHECK(near(heavier.worldCenter, (purr_float3){0.3f, 0, 0}, 1e-6f));
    PURR_CHECK(near(turned.center, zero, 1e-6f));
    PURR_CHECK(near(turned.low, (purr_float3){-0.70710678f, -0.70710678f, -0.5f}, 1e-5f));
    PURR_CHECK(near(turned.high, (purr_float3){0.70710678f, 0.70710678f, 0.5f}, 1e-5f));
    const float ball = 4.0f / 3.0f * 3.14159265f * 0.125f;
    PURR_CHECK(near(pair.center, (purr_float3){0, 2 * ball / (1 + ball), 0}, 1e-4f));
    PURR_CHECK(near(pair.low, low, 1e-6f) && near(pair.high, (purr_float3){0.5f, 2.5f, 0.5f}, 1e-6f));
    purr_world_free(&w);
}

// The same asked of a world set back to a snapshot of the second tick, after the match went on five more: C's Box3D
// world is at the seventh when the third asks, before its step, and the question rebuilds the second's
PURR_TEST(box3d_explosions_after_a_snapshot)
{
    purr_world w = {0}, back = {0};
    start(&w);
    while (w.Blasts.tick < 2) purr_world_tick(&w);
    purr_world_copy(&back, &w);
    for (int i = 0; i < 5; i++) purr_world_tick(&w);
    const int32_t rebuilt = b3t_rebuilds();
    purr_world_tick(&back);
    PURR_CHECK(back.Blasts.tick == 3);
    PURR_CHECK(b3t_rebuilds() == rebuilt + 1);
    PURR_CHECK(wrong_cases(&back) == 0);
    purr_world_free(&back);
    purr_world_free(&w);
}
