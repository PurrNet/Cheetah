// Speeds a game's system writes into a body that has a Weight (weight_speeds.purr). Until 2026-12-18 the Weight's
// system was the game's own, declared below the game's systems at PhysicsStages.Step 19: it read Body, so a system of
// the game's above it that wrote Body was ordered before it, inside the stage, after Enter had given Box2D what the
// bodies said, and Leave wrote over what it set with what the step left. A velocity set on a body with a Weight was lost,
// every time. The package's own system (box2d.purr, Weigh) pulls nothing of the game's into the stage: the speed set in
// a tick is the body's from the next step on, with a Weight or without.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include "weight_speeds.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

static bool goes(const char *what, const int tick, const purr_float2 v, const float y)
{
    if (v.x == 0 && fabsf(v.y - y) <= 1e-6f) return true;
    printf("    %s at tick %d goes (%g, %g), not (0, %g)\n", what, tick, (double)v.x, (double)v.y, (double)y);
    return false;
}

// Set at tick 3, each goes (0, 3) as the tick ends (Read is below Script) and the steps after keep it; set again at 6,
// (0, -2). The weighed one weighs 5 all along
PURR_TEST(box2d_a_speed_set_on_a_weighed_body_is_its)
{
    purr_world w = {0};
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(&w, 1.0f / 60.0f);
    static const float want[] = {0, 0, 3, 3, 3, -2, -2, -2, -2, -2};
    for (int t = 1; t <= 10; t++) {
        purr_world_tick(&w);
        (void)purr_world_hash(&w);
        PURR_REQUIRE(w.Driven.tick == t);
        PURR_CHECK(goes("the weighed box", t, w.Driven.weighedVelocity, want[t - 1]));
        PURR_CHECK(goes("the bare box", t, w.Driven.bareVelocity, want[t - 1]));
    }
    PURR_CHECK(fabsf(w.Driven.weighedWeight.x - 5) <= 1e-5f);
    purr_world_free(&w);
}
