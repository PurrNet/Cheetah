// Characters pressed against what stops them (steady.purr): none of them swings from tick to tick, as none does in Godot
// 4.7.2, and is_on_wall says on every tick that it's there.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "steady.h"
#include "purr_test.h"

// The packages' bridge.c
void b2t_forget(void);
void b3t_forget(void);

static purr_world w;

static const char *const shapes[3] = {"box", "ball", "capsule"};
static const char *const modes[8] = {"slides along a wall", "speeds up along a wall", "goes into a corner", "goes into a bend", "goes into another",
    "goes into a steep slope", "floats along a wall", "collides along a wall"};

// A program that joins a match has its state and nothing of what C keeps: a move it makes before its first step goes by the
// match's own length of a meter (100 pixels here), as the server's does
PURR_TEST(godot_characters_move_the_same_in_a_program_that_just_joined)
{
    enum { TICKS = 40 };
    static uint64_t hashes[TICKS];
    int wrong = 0;
    for (int joins = 0; joins < 2; joins++) {
        purr_world_init(&w, 1.0f / 60.0f);
        for (int i = 0; i < TICKS; i++) {
            if (joins) b2t_forget(), b3t_forget();
            purr_world_tick(&w);
            const uint64_t hash = purr_world_hash(&w);
            if (joins && hash != hashes[i] && !wrong++) printf("    tick %d goes another way in a program that starts there\n", i);
            hashes[i] = hash;
        }
        purr_world_free(&w);
    }
    PURR_CHECK(wrong == 0);
}

PURR_TEST(godot_characters_that_press_against_something_stand_still)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 205; i++) purr_world_tick(&w);
    int wrong = 0;
    for (int flat = 1; flat >= 0; flat--)
        for (int i = 0; i < w.Steady.lanes; i++)
        {
            const Swing *const s = purr_list_at(flat ? w.Steady.flat : w.Steady.solid, i, sizeof(Swing));
            const float swing = (s->high - s->low) * 1000.0f;
            if (swing < 0.05f && s->walls == s->ticks) continue;
            wrong += 1;
            printf("    %s %-7s %s, %.1f degrees at %.2f m/s: swings %.3f mm, on a wall on %d of %d ticks\n", flat ? "2D" : "3D", shapes[s->shape],
                modes[s->mode], (double)s->degrees, (double)s->speed, (double)swing, s->walls, s->ticks);
        }
    PURR_CHECK(w.Steady.lanes == 135);
    PURR_CHECK(wrong == 0);
    purr_world_free(&w);
}
