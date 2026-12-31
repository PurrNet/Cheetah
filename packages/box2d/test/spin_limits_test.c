// How fast a body spins where its engine's project says how fast it may (spin_limits.purr), as Unity's Max Rotation Speed does. Told of
// no limit it's Box2D's own, an eighth of a turn a step, and told of a higher one no more than a quarter.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "spin_limits.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);

enum { RATE = 50 };
#define PI 3.14159265f
#define EIGHTH (0.25f * PI * RATE)

static bool spins_right(const purr_world *w, const float limit, const bool first)
{
    bool right = true;
    int seen = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Spun(w, e)) continue;
        seen++;
        const Spun spun = purr_get_Spun(w, e);
        const Box2D_Body body = purr_get_Box2D_Body(w, e);
        const float most = limit >= 0 ? fminf(limit, 2 * EIGHTH) : EIGHTH, want = fminf(spun.told, most);
        float by = body.angle - spun.before;
        if (by < 0) by += 2 * PI;
        // Each of its four substeps turns it by the arc whose tangent it would go: 5% less of a quarter
        const float turns = 4 * atanf(want / (4 * RATE)) * RATE;
        if (fabsf(body.spin - want) < 0.001f * want + 0.0001f && (first || fabsf(by * RATE - turns) < 0.001f * turns + 0.01f)) continue;
        printf("    limit %g, told %g: it spins at %g and turned by %g a second, not %g and %g\n", (double)limit, (double)spun.told, (double)body.spin, (double)by * RATE,
               (double)want, (double)turns);
        right = false;
    }
    return right && seen == 4;
}

PURR_TEST(box2d_a_body_spins_no_faster_than_it_may)
{
    static purr_world w;
    static const float limits[] = {-1, 7, 0, 50, 314.16f, 100000, NAN};
    for (size_t i = 0; i < sizeof limits / sizeof *limits; i++) {
        purr_world_init(&w, 1.0f / RATE);
        w.Box2D_Physics.engineSpinLimit = limits[i];
        for (int tick = 0; tick < 5; tick++) {
            purr_world_tick(&w);
            PURR_CHECK(spins_right(&w, limits[i], false));
        }
        purr_world_free(&w);
    }
}

// A limit code writes holds from the next step, and again after a rollback, whatever C's world was doing meanwhile
PURR_TEST(box2d_a_limit_written_as_it_plays_is_rolled_back)
{
    static purr_world w, kept, other;
    purr_world_init(&w, 1.0f / RATE);
    for (int tick = 0; tick < 5; tick++) purr_world_tick(&w);
    PURR_CHECK(spins_right(&w, -1, false));
    purr_world_copy(&kept, &w);
    w.Box2D_Physics.engineSpinLimit = 4;
    uint64_t went[5];
    for (int tick = 0; tick < 5; tick++) {
        purr_world_tick(&w);
        PURR_CHECK(spins_right(&w, 4, false));
        went[tick] = purr_world_hash(&w);
    }
    for (int run = 0; run < 2; run++) {
        purr_world_copy(&w, &kept);
        purr_world_copy(&other, &kept);
        w.Box2D_Physics.engineSpinLimit = 4;
        for (int tick = 0; tick < 5; tick++) {
            if (run) b2t_forget();
            purr_world_tick(&other);
            purr_world_tick(&w);
            PURR_CHECK(purr_world_hash(&w) == went[tick]);
        }
        PURR_CHECK(spins_right(&other, -1, false));
    }
    purr_world_free(&w);
    purr_world_free(&kept);
    purr_world_free(&other);
}

// One that never spins that fast is where it would have been, to the bit
PURR_TEST(box2d_a_limit_a_body_never_reaches_changes_nothing)
{
    static purr_world none, high;
    purr_world_init(&none, 1.0f / RATE);
    purr_world_init(&high, 1.0f / RATE);
    high.Box2D_Physics.engineSpinLimit = 314.16f;
    int seen = 0;
    for (int tick = 0; tick < 200; tick++) {
        purr_world_tick(&none);
        purr_world_tick(&high);
        for (uint32_t i = 0; i < none.entities.next_unused; i++) {
            const purr_entity e = purr_entity_in_slot(&none.entities, i);
            if (!purr_has_Fallen(&none, e)) continue;
            const Box2D_Body a = purr_get_Box2D_Body(&none, e), b = purr_get_Box2D_Body(&high, e);
            PURR_CHECK(memcmp(&a, &b, sizeof a) == 0);
            seen++;
        }
    }
    PURR_CHECK(seen == 200 * 20);
    purr_world_free(&none);
    purr_world_free(&high);
}
