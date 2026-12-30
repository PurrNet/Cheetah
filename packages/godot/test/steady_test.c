// Characters pressed against what stops them (steady.purr): none of them swings from tick to tick, as none does in Godot
// 4.7.2, and is_on_wall says on every tick that it's there.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "steady.h"
#include "purr_test.h"

static purr_world w;

static const char *const shapes[3] = {"box", "ball", "capsule"};
static const char *const modes[8] = {"slides along a wall", "speeds up along a wall", "goes into a corner", "goes into a bend", "goes into another",
    "goes into a steep slope", "floats along a wall", "collides along a wall"};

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
