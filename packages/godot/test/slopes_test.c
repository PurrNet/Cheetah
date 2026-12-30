// Characters on slopes (slopes.purr), as Godot 4.7.2 has them after four seconds: move_and_slide with the settings a new
// CharacterBody2D or 3D has, Floor Max Angle 45 degrees, Stop On Slope and Block On Wall on.

#include <math.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>

#include "slopes.h"
#include "purr_test.h"

static purr_world w;

static const char *const names[22] = {"walk 10", "walk 20", "walk 30", "walk 40", "walk 50", "walk 70", "walk 80", "stand 10", "stand 40", "drop 30",
    "drop 50", "drop 70", "jump 30", "jump 50", "jump 70", "across 30", "across 50", "across 70", "kerb", "down 20", "down 40", "hop 25"};

// Where Godot has the middle of each, across and up from the foot, on how many of its 240 ticks it's on a floor, and its speed
// across at the end. Its 2D boxes catch on the slope's first corner, so those are held to the 3D ones. A jump at a slope too
// steep to climb comes down where the last bounce has it, so only that it's still at the foot is asked of one
typedef struct answer { float x, y; int floors; float speed; } answer;
static const answer boxes[22] = {{9.69f, 2.58f, 237, 3}, {8.78f, 4.14f, 237, 3}, {7.40f, 5.30f, 237, 3}, {5.70f, 5.92f, 237, 3}, {-0.40f, 0.80f, 237, 0},
    {-0.40f, 0.80f, 237, 0}, {-0.40f, 0.80f, 237, 0}, {3.00f, 1.40f, 237, 0}, {3.00f, 3.65f, 237, 0}, {3.00f, 2.76f, 208, 0}, {-0.40f, 0.80f, 162, 0},
    {-0.40f, 0.80f, 147, 0}, {9.89f, 7.07f, 19, 3}, {0}, {0}, {7.58f, 5.41f, 237, 3}, {-0.40f, 0.80f, 237, 0}, {-0.40f, 0.80f, 237, 0}, {-0.40f, 0.80f, 237, 0},
    {-6.19f, 0.80f, 237, -3}, {-6.92f, 0.80f, 237, -3}, {1.95f, 1.97f, 12, -3}};
static const answer capsules[22] = {{9.70f, 2.52f, 237, 3}, {8.82f, 4.04f, 237, 3}, {7.48f, 5.18f, 237, 3}, {5.81f, 5.80f, 237, 3}, {-0.20f, 0.80f, 237, 0},
    {-0.28f, 0.80f, 237, 0}, {-0.35f, 0.80f, 237, 0}, {3.00f, 1.34f, 237, 0}, {3.00f, 3.44f, 237, 0}, {3.00f, 2.59f, 208, 0}, {-0.19f, 0.80f, 164, 0},
    {-0.28f, 0.80f, 148, 0}, {9.90f, 6.82f, 19, 3}, {0}, {0}, {7.68f, 5.30f, 237, 3}, {-0.20f, 0.80f, 237, 0}, {-0.28f, 0.80f, 237, 0}, {-0.40f, 0.80f, 237, 0},
    {-6.16f, 0.80f, 237, -3}, {-6.82f, 0.80f, 237, -3}, {1.95f, 1.83f, 12, -3}};

PURR_TEST(godot_characters_climb_slopes_as_godots_do)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 245; i++) purr_world_tick(&w);
    int wrong = 0;
    for (int flat = 1; flat >= 0; flat--)
        for (int i = 0; i < 44; i++)
        {
            const int mode = i % 22;
            if (flat && mode >= 15 && mode <= 17) continue; // Across is 3D's
            const Ended *const e = purr_list_at(flat ? w.Slopes.flat : w.Slopes.solid, i, sizeof(Ended));
            const answer *const want = i < 22 ? &boxes[mode] : &capsules[mode];
            const bool down = mode == 19 || mode == 20;    // Off its slope sooner or later in 2D, as Godot's is
            const bool jumped = mode == 12;
            const bool hops = mode == 21 && !flat && i >= 22; // 3D's capsule says it's on the floor for a tick longer, each time
            bool good = fabsf(e->x - want->x) < (down || jumped || mode == 15 ? 0.3f : 0.12f) && fabsf(e->y - want->y) < (jumped ? 0.4f : 0.12f)
                && abs(e->floors - want->floors) <= (down && flat ? 45 : hops ? 12 : 4) && fabsf(e->velocity.x - want->speed) < 0.01f;
            if (mode == 13 || mode == 14) good = e->x < 0.4f && e->y < 2.3f;
            // Along a slope that's a wall nothing holds it, and up a floor it keeps its heading, so it's slower both ways
            if (!flat && mode >= 15 && mode <= 17) good = good && fabsf(e->z - (mode == 15 ? 3.27f : 4.0f)) < (mode == 15 ? 0.1f : 0.05f);
            if (good) continue;
            wrong += 1;
            printf("    %s %-7s %-9s: x %.2f y %.2f z %.2f, %d ticks on the floor, %.2f m/s; Godot x %.2f y %.2f, %d ticks, %.2f m/s\n", flat ? "2D" : "3D",
                i < 22 ? "box" : "capsule", names[mode], (double)e->x, (double)e->y, (double)e->z, e->floors, (double)e->velocity.x, (double)want->x,
                (double)want->y, want->floors, (double)want->speed);
        }
    PURR_CHECK(wrong == 0);
    purr_world_free(&w);
}
