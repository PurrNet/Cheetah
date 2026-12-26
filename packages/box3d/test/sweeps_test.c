// What a body would meet moved along a way (sweeps.purr): Physics's Cast and CastAll of a Body, each case against what
// Unity 6000.0.85f2's Rigidbody.SweepTest and SweepTestAll gave, whose boxes stop 0.0025 short of a face. Unity gives
// SweepTestAll's in no order it says; the package's are nearest first. The same after a snapshot, whose Box3D world the
// question rebuilds, to the bit.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "sweeps.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
int32_t b3t_rebuilds(void);

enum { CASES = 14 };

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    purr_world_init(w, 1.0f / 50.0f);
}

static void answers(purr_world *w, Answer *out)
{
    int seen = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_has_Answer(w, e)) continue;
        out[purr_get_Case(w, e).number] = purr_get_Answer(w, e);
        seen++;
    }
    PURR_CHECK(seen == CASES);
}

static bool near(const float a, const float b)
{
    return fabsf(a - b) <= 0.006f; // Box3D's slop, and Unity's 0.0025
}

PURR_TEST(box3d_sweeps_as_unitys)
{
    purr_world w = {0};
    start(&w);
    while (w.Clock.tick < 3) purr_world_tick(&w);
    Answer a[CASES + 1];
    memset(a, 0, sizeof a);
    answers(&w, a);
    for (int i = 1; i <= CASES; i++) {
        printf("    %2d: %d met, %d at %.5f, %d at %.5f; first %d %d at %.5f; solid %d, every %d; point (%.4f, %.4f, %.4f)\n", i, a[i].count, a[i].kind,
               (double)a[i].distance, a[i].secondKind, (double)a[i].second, a[i].any, a[i].firstKind, (double)a[i].first, a[i].solidCount, (int)a[i].started,
               (double)a[i].point.x, (double)a[i].point.y, (double)a[i].point.z);
        // One answer is the first of all of them
        PURR_CHECK(a[i].any == (a[i].count > 0) && a[i].firstKind == a[i].kind && a[i].first == a[i].distance);
    }
    PURR_CHECK(a[1].count == 2 && a[1].kind == 1 && near(a[1].distance, 4) && a[1].secondKind == 2 && near(a[1].second, 7));
    PURR_CHECK(near(a[1].point.x, 4.5f) && a[1].normal.x < -0.999f);
    PURR_CHECK(a[2].count == 0);
    PURR_CHECK(a[3].count == 1 && near(a[3].distance, 4) && near(a[3].point.x, 4.5f) && near(a[3].point.y, 0));
    PURR_CHECK(a[4].count == 1 && a[4].kind == 2 && near(a[4].distance, 2.8f) && a[4].solidCount == 2); // The package's own meets what it starts in
    PURR_CHECK(a[5].count == 2 && a[5].kind == 1 && near(a[5].distance, 4) && a[5].solidCount == 1);
    PURR_CHECK(a[6].count == 2 && near(a[6].distance, 2.5f) && near(a[6].second, 4) && a[6].solidCount == 1);
    PURR_CHECK(a[7].count == 2 && a[7].kind == 1 && a[7].secondKind == 1 && near(a[7].distance, 3) && near(a[7].second, 4));
    PURR_CHECK(a[8].count == 1 && near(a[8].distance, 4));
    PURR_CHECK(a[9].count == 1 && a[9].kind == 2 && near(a[9].distance, 7) && a[9].started == 2);
    PURR_CHECK(a[10].count == 1 && near(a[10].distance, 4.5f - 0.70710678f));
    PURR_CHECK(a[11].count == 0);
    PURR_CHECK(a[12].count == 1 && near(a[12].distance, 3));
    PURR_CHECK(a[13].count == 1 && near(a[13].distance, 4));
    PURR_CHECK(a[14].count == 2 && a[14].distance == a[14].second && a[14].point.y < 0); // Two as near, by where they touch
    purr_world_free(&w);
}

PURR_TEST(box3d_sweeps_after_a_snapshot)
{
    purr_world w = {0}, back = {0};
    start(&w);
    while (w.Clock.tick < 2) purr_world_tick(&w);
    purr_world_copy(&back, &w);
    for (int i = 0; i < 5; i++) purr_world_tick(&w);
    const int32_t rebuilt = b3t_rebuilds();
    purr_world_tick(&back);
    PURR_CHECK(back.Clock.tick == 3);
    PURR_CHECK(b3t_rebuilds() == rebuilt + 1);
    Answer a[CASES + 1], b[CASES + 1];
    memset(a, 0, sizeof a);
    memset(b, 0, sizeof b);
    answers(&w, a);
    answers(&back, b);
    PURR_CHECK(memcmp(a, b, sizeof a) == 0);
    purr_world_free(&back);
    purr_world_free(&w);
}
