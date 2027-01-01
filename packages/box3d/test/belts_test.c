// What lies on a body whose surface goes (belts.purr) goes as Godot's on one with a Constant Linear or Angular Velocity: along
// with it, round with it, and up from one that goes up. Again with nothing kept between ticks, from every tick's image, and
// rolled back.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "belts.h"
#include "purr_test.h"

// bridge.c
void b3t_forget(void);
void b3t_keep(bool on);

enum { RATE = 50, TICKS = 400, BELTS = 10 };

// How far each belt's rider is from where it began, how fast it goes, and whether it sleeps
typedef struct ride {
    Box3D_Body body;
    float x, y, z;
} ride;

static void look(const purr_world *w, ride *out)
{
    int seen = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Rider(w, e)) continue;
        const Rider r = purr_get_Rider(w, e);
        ride *of = &out[r.on];
        of->body = purr_get_Box3D_Body(w, e);
        of->x = of->body.position.x - r.from.x;
        of->y = of->body.position.y - r.from.y;
        of->z = of->body.position.z - r.from.z;
        seen++;
    }
    PURR_CHECK(seen == BELTS);
}

static bool near(const float a, const float b, const float by)
{
    if (fabsf(a - b) <= by) return true;
    printf("    %g, not %g\n", (double)a, (double)b);
    return false;
}

static void rides(const int tick, const ride *on, float *highest)
{
    if (on[2].y > *highest && tick > 40) *highest = on[2].y;
    if (tick == 100) {
        // Rubbed along at 0.6 g till it goes as fast, which takes a third of a second, and then with it
        PURR_CHECK(near(on[0].x, 2 * 2 - 2 * 2 / (2 * 6.0f), 0.1f) && near(on[0].body.velocity.x, 2, 0.02f));
        PURR_CHECK(near(on[6].x, on[0].x, 0.05f) && near(on[1].x, 0, 0.01f) && near(on[4].x, 0, 0.01f));
        PURR_CHECK(near(on[5].body.velocity.x, 1.5f, 0.02f)); // Its own speed taken from its belt's
        PURR_CHECK(near(on[8].x, on[0].x, 0.05f) && near(on[9].body.velocity.x, -1, 0.02f));
        const float along = on[7].x / cosf(0.2f); // Friction has the slope to hold against as well
        PURR_CHECK(near(on[7].body.velocity.x, 2 * cosf(0.2f), 0.03f) && along > 3 && along < 4);
        // Round, 2 m from the middle: a radian a second, and turned as far itself
        const float angle = atan2f(-on[3].z, on[3].x + 2), out = hypotf(on[3].z, on[3].x + 2);
        PURR_CHECK(near(out, 2, 0.35f) && angle > 1.3f && angle < 2.1f && near(on[3].body.angularVelocity.y, 1, 0.1f));
    }
    if (tick == 99) PURR_CHECK(on[4].body.asleep && near(on[4].x, 0, 0.01f)); // Its belt starts then, and wakes it
    if (tick == 299) PURR_CHECK(near(on[4].body.velocity.x, 2, 0.02f) && on[4].x > 7);
    if (tick == 399) {
        PURR_CHECK(on[4].body.asleep && near(on[4].body.velocity.x, 0, 0.001f)); // ...and gone, it holds what's on it
        PURR_CHECK(*highest > -0.8f); // Thrown up over and over, from a metre below where it began
        PURR_CHECK(near(on[0].body.velocity.x, 2, 0.02f) && !on[0].body.asleep && on[1].body.asleep);
    }
}

PURR_TEST(box3d_belts_carry_what_is_on_them)
{
    static purr_world w, kept[2];
    static uint64_t went[TICKS];
    static const int from[2] = {90, 195};
    for (int run = 0; run < 3; run++) { // Again with nothing kept between ticks, and with every tick's world made from its image
        b3t_keep(run != 1);
        purr_world_init(&w, 1.0f / RATE);
        float highest = -9;
        for (int tick = 1; tick < TICKS; tick++) {
            if (run == 2) b3t_forget();
            purr_world_tick(&w);
            if (run == 0) went[tick] = purr_world_hash(&w);
            else PURR_CHECK(purr_world_hash(&w) == went[tick]);
            for (int k = 0; k < 2; k++) if (run == 0 && tick == from[k]) purr_world_copy(&kept[k], &w);
            ride on[BELTS];
            look(&w, on);
            rides(tick, on, &highest);
        }
        purr_world_free(&w);
    }
    b3t_keep(true);
    for (int k = 0; k < 2; k++) { // ...and rolled back over a start
        for (int tick = from[k] + 1; tick < from[k] + 60; tick++) {
            purr_world_tick(&kept[k]);
            PURR_CHECK(purr_world_hash(&kept[k]) == went[tick]);
        }
        purr_world_free(&kept[k]);
    }
}
