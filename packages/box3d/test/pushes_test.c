// A push given in the tick that changes what a body is (pushes.purr): by the mass the body has once the tick's changes are made, and
// once it's in the world again, as Unity divides one by the mass the line before it set. One that's pushed while it's off and stays
// off has nothing of it. What code reads of a body's weight in that tick is what the push counts by. Set back to a snapshot, it plays
// the same.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "pushes.h"
#include "purr_test.h"

// bridge.c
void b3t_check(bool on, bool whenever);
void b3t_forget(void);
void b3t_keep(bool on);

static const char *const names[] = {"plain", "let go", "freed", "heavier", "back on", "enabled", "left off", "left out", "pushed often", "asleep", "aside"};
enum { BODIES = sizeof names / sizeof *names, TICKS = 10 };

static void start(purr_world *w)
{
    b3t_check(true, true);
    b3t_forget();
    b3t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

PURR_TEST(box3d_a_push_is_by_the_mass_and_place_a_tick_leaves_a_body_with)
{
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    PURR_REQUIRE(purr_list_count(w.Pushes.bodies) == BODIES);
    float turn = 0;
    for (int i = 0; i < BODIES; i++) {
        const Box3D_Body b = purr_get_Box3D_Body(&w, *(const purr_entity *)purr_list_at(w.Pushes.bodies, i, sizeof(purr_entity)));
        const bool none = i == 6 || i == 7;
        if (i == 0) turn = b.angularVelocity.y;
        const bool right = fabsf(b.velocity.x - (none ? 0 : 3)) < 1e-4f && fabsf(b.angularVelocity.y - (none ? 0 : turn)) < 1e-3f
                           && b.impulse.x == 0 && b.angularImpulse.y == 0;
        if (!right) printf("    %s: %g m/s, turning %g (plain %g), %g left\n", names[i], (double)b.velocity.x, (double)b.angularVelocity.y, (double)turn, (double)b.impulse.x);
        PURR_CHECK(right);
    }
    PURR_CHECK(turn > 1);
    const float weighs[3] = {20, 200, 20};
    for (int i = 0; i < 3; i++) {
        if (fabsf(w.Pushes.masses.at[i] - weighs[i]) > 1e-4f) printf("    it weighs %g as it's pushed, not %g\n", (double)w.Pushes.masses.at[i], (double)weighs[i]);
        PURR_CHECK(fabsf(w.Pushes.masses.at[i] - weighs[i]) <= 1e-4f);
    }
    PURR_CHECK(fabsf(w.Pushes.center.x - 1) < 1e-5f && w.Pushes.center.y == 0 && w.Pushes.center.z == 0);
    purr_world_free(&w);
}

PURR_TEST(box3d_pushes_replay)
{
    static uint64_t went[TICKS];
    static purr_world saved[TICKS];
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) {
        purr_world_tick(&w);
        went[i] = purr_world_hash(&w);
        purr_world_copy(&saved[i], &w);
    }
    for (int way = 0; way < 3; way++) {
        b3t_keep(way != 1);
        for (int from = 0; from < TICKS - 1; from++) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 2) b3t_forget();
                purr_world_tick(&w);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    b3t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
