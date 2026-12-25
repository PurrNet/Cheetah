// One-way platforms that let a body through as one (one_way_grouped.purr; OneWay.group, which Unity's Use One Way
// Grouping is baked into), as Unity 6000.0.85f2 has it (measured): a body whose upper collider comes to land while its
// lower one is still passing falls back through where the platform's colliders are a group, and stands on it where they
// aren't; two colliders of one group count as one platform, and two groups don't; a body that stands on one shape and
// jumps its head into another of the group falls through it (and hangs by its head from it, in Unity too). A box beside it on the same platform rests on. The same
// from a snapshot of any tick, and where C's world is made again from the match's image before every tick.

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "grouped.h"
#include "purr/math.h"
#include "purr_test.h"

// bridge.c
void b2t_forget(void);
void b2t_check(bool on, bool whenever);

enum { TICKS = 150 };

// The match after its ticks, on every platform and in every configuration
#define GROUPED_HASH UINT64_C(0x21a27523cf6b0447)

static Box2D_Body lane(const purr_world *w, const int number)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (number < 0 ? purr_has_Bystander(w, e) : purr_has_Lane(w, e) && purr_get_Lane(w, e).number == number)
            return purr_get_Box2D_Body(w, e);
    }
    return (Box2D_Body){0};
}

PURR_TEST(box2d_one_way_grouped)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    b2t_forget();
    b2t_check(true, true);
    purr_world_init(&w, 1.0f / 50.0f);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        if (i % 10 == 9) purr_world_copy(&saved[i], &w);
    }
    // Where each ends: standing with its upper box (or for the last two its lower) on the platform, or fallen through
    static const float stands[8] = {-0.15f, 0, -0.15f, 0, -0.15f, -0.15f, 0.45f, 0};
    for (int n = 0; n < 8; n++) {
        const Box2D_Body body = lane(&w, n);
        printf("    lane %d: at %g\n", n, (double)body.position.y);
        if (stands[n] != 0) PURR_CHECK(purr_abs_f(body.position.y - stands[n]) < 0.01f);
        else PURR_CHECK(body.position.y < -1.8f);
    }
    PURR_CHECK(purr_abs_f(lane(&w, -1).position.y - 0.45f) < 0.01f);
    printf("    the match's hash after %d ticks: 0x%016llx\n", TICKS, (unsigned long long)went[TICKS - 1]);
    PURR_CHECK(went[TICKS - 1] == GROUPED_HASH);

    for (int way = 0; way < 2; way++) {
        for (int from = 9; from < TICKS - 1; from += 10) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 1) b2t_forget();
                purr_world_tick(&w);
                if (purr_world_hash(&w) != went[i]) printf("    way %d from %d: tick %d came out different\n", way, from + 1, i + 1);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    for (int i = 9; i < TICKS; i += 10) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
