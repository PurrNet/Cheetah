#include <stdio.h>

#include "game.h"
#include "purr/math.h"
#include "purr_test.h"

static purr_world w;

#include "godot_bar_test.h"

PURR_TEST(godot_character_recovers_inside_stopped_lift)
{
    const float depths[] = {0.03f, 0.18f};
    for (int i = 0; i < 2; ++i) {
        purr_world_init(&w, 1.0f / 60.0f);
        w.Trial.depth = depths[i];
        purr_world_tick(&w);
        purr_world_tick(&w);
        purr_world_tick(&w); // Read the position after the physics step.
        const Trial t = w.Trial;
        purr_world_free(&w);
        printf("    depth %g, rider (%g, %g), vy %g, grounded %d\n", (double)t.depth, (double)t.at.x,
               (double)t.at.y, (double)t.vertical, t.grounded);
        PURR_CHECK(t.grounded && t.at.y > 6.69f && t.at.y < 6.71f);
        PURR_CHECK(t.at.x > 0.04f && t.at.x < 0.043f && t.vertical == 0.0f);
    }
}

// As Godot 4.7.2: a move that ends in the air leaves no floor normal, and in 3D no wall normal, and nothing under it to ride
PURR_TEST(godot_character_has_no_floor_or_wall_in_the_air)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 80; ++i) purr_world_tick(&w);
    const Hops hops = w.Hops;
    purr_world_free(&w);
    printf("    stood %d ticks, flew %d; in the air a floor normal of %g, a wall's of %g, riding %d\n", hops.stood, hops.flew,
           (double)hops.floorInAir, (double)hops.wallInAir, hops.ridesInAir);
    PURR_CHECK(hops.flew > 20 && hops.floorInAir == 0.0f && hops.wallInAir == 0.0f && !hops.ridesInAir);
}

PURR_TEST(godot_character_walks_from_lift_to_turning_bridge)
{
    // One facet spans pi/8 radians. Vary only the starting angle, keeping the input and tick rate fixed.
    for (int i = 0; i < 80; ++i) {
        purr_world_init(&w, 1.0f / 60.0f);
        const float angle = (float)i * 0.005f;
        w.Trial.angle = angle;
        for (int j = 0; j < 80 && w.Trial.at.x <= 2.6f; ++j) purr_world_tick(&w);
        const Trial t = w.Trial;
        const bool crossed = t.at.x > 2.6f && t.grounded && t.at.y > 6.69f && t.at.y < 6.71f;
        if (!crossed)
            printf("    angle %g, rider (%g, %g, %g), grounded %d\n", (double)angle, (double)t.at.x, (double)t.at.y,
                   (double)t.at.z, t.grounded);
        purr_world_free(&w);
        PURR_CHECK(crossed);
    }
}

PURR_TEST(godot_character_keeps_support_over_turning_facets)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 80; ++i) purr_world_tick(&w);
    const Walk walk = w.Walk;
    printf("    drum walker at %g, supported %d ticks, lost %d\n", (double)walk.x, walk.supported, walk.lost);
    purr_world_free(&w);
    PURR_CHECK(walk.supported > 60 && walk.lost == 0);
    PURR_CHECK(walk.x > 0.1f && walk.x < 1.2f);
}

// Signed clearance of the lower cap from the octagon. Outside a facet use the distance to its endpoint.
static float drum_clearance(float x, float y, float angle)
{
    const float sector = PURR_TAU_F / 8.0f;
    const float t = (purr_frac_f((purr_atan2_f(y, x) - angle) / sector) - 0.5f) * sector;
    const float r = purr_sqrt_f(x * x + y * y);
    const float dx = r * purr_cos_f(t) - 3.0f * purr_cos_f(sector * 0.5f);
    const float dy = r * purr_abs_f(purr_sin_f(t)) - 3.0f * purr_sin_f(sector * 0.5f);
    return (dy > 0 && dx > 0 ? purr_sqrt_f(dx * dx + dy * dy) : dx) - 0.25f;
}

PURR_TEST(godot_character_stays_outside_turning_drum)
{
    // Approach from the fixed deck, then release movement. The turn is set for the landing
    // phase, independently of frame timing. Sample the preceding step before the next rotation.
    const struct { float degrees; int landing; int stop; float speed; bool steady; } cases[] = {
        {20.44f, 32, 46, 0.5f, true},
        {40.86f, 26, 53, -0.5f, false},
        {24.62f, 26, 31, 0.5f, false},
    };
    for (int i = 0; i < 3; ++i) {
        purr_world_init(&w, 1.0f / 60.0f);
        w.Walk.speed = cases[i].speed;
        w.Walk.turn = cases[i].degrees * (PURR_TAU_F / 360.0f) - cases[i].landing * cases[i].speed / 60.0f;
        w.Walk.stop = cases[i].stop;
        w.Walk.steady = cases[i].steady;
        float deepest = 0;
        int landed = 0;
        int loose = 0;
        for (int j = 0; j < cases[i].stop + 49; ++j) {
            const float turn = w.Walk.turn;
            purr_world_tick(&w);
            const Walk a = w.Walk;
            if (j < 2) continue;
            if (a.x > -0.7f && a.x < 1.2f && a.y > 2.5f) {
                if (!landed && a.grounded) landed = j;
                if (landed && !a.grounded) ++loose;
            }
            const float depth = -drum_clearance(a.x, a.y - 0.25f, turn);
            if (depth > deepest) deepest = depth;
        }
        purr_world_free(&w);
        printf("    phase %.2f, landed %d, loose %d, depth %.2f mm\n", (double)cases[i].degrees, landed,
               loose, 1000.0 * deepest);
        PURR_CHECK(landed == cases[i].landing && loose == 0 && deepest <= 0.03f);
    }
}
