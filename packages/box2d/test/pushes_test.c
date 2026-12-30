// A push given in the tick that changes what a body is (pushes.purr): by the mass the body has once the tick's changes are made, and
// once it's in the world again, as Unity divides one by the mass the line before it set. One that's pushed while it's off and stays
// off has nothing of it. A speed given in the tick that turns one on is what it comes back with. Set back to a snapshot, it plays the
// same.

#include <math.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include "pushes.h"
#include "purr_test.h"

// bridge.c
void b2t_check(bool on, bool whenever);
void b2t_forget(void);
void b2t_keep(bool on);

static const char *const names[] = {"plain", "let go", "freed", "plain too", "back on", "enabled", "left off", "left out", "pushed often", "asleep", "aside", "sped", "sped, left off"};
enum { BODIES = sizeof names / sizeof *names, TICKS = 10 };

static void start(purr_world *w)
{
    b2t_check(true, true);
    b2t_forget();
    b2t_keep(true);
    purr_world_init(w, 1.0f / 60.0f);
}

PURR_TEST(box2d_a_push_is_by_the_mass_and_place_a_tick_leaves_a_body_with)
{
    purr_world w = {0};
    start(&w);
    for (int i = 0; i < TICKS; i++) purr_world_tick(&w);
    PURR_REQUIRE(purr_list_count(w.Pushes.bodies) == BODIES);
    float turn = 0;
    for (int i = 0; i < BODIES; i++) {
        const Box2D_Body b = purr_get_Box2D_Body(&w, *(const purr_entity *)purr_list_at(w.Pushes.bodies, i, sizeof(purr_entity)));
        const bool none = i == 6 || i == 7 || i == 12;
        if (i == 0) turn = b.spin;
        const bool right = fabsf(b.velocity.x - (none ? 0 : 3)) < 1e-4f && fabsf(b.spin - (none ? 0 : turn)) < 1e-3f
                           && b.impulse.x == 0 && b.turn == 0;
        if (!right) printf("    %s: %g m/s, turning %g (plain %g), %g left\n", names[i], (double)b.velocity.x, (double)b.spin, (double)turn, (double)b.impulse.x);
        PURR_CHECK(right);
    }
    PURR_CHECK(turn > 1);
    PURR_CHECK(fabsf(w.Pushes.center.x - 1) < 1e-5f && w.Pushes.center.y == 0); // Where code finds the one aside's weight
    purr_world_free(&w);
}

PURR_TEST(box2d_pushes_replay)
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
        b2t_keep(way != 1);
        for (int from = 0; from < TICKS - 1; from++) {
            purr_world_copy(&w, &saved[from]);
            for (int i = from + 1; i < TICKS; i++) {
                if (way == 2) b2t_forget();
                purr_world_tick(&w);
                PURR_REQUIRE(purr_world_hash(&w) == went[i]);
            }
        }
    }
    b2t_keep(true);
    for (int i = 0; i < TICKS; i++) purr_world_free(&saved[i]);
    purr_world_free(&w);
}
