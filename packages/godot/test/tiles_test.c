// Characters on a tilemap's outline (tiles.purr): it's one collider, and the floor they stand on hides neither its wall nor
// its step

#include <math.h>
#include <stdio.h>

#include "tiles.h"
#include "purr_test.h"

static purr_world w;

PURR_TEST(godot_characters_on_one_outline_meet_all_of_it)
{
    static const char *const shapes[3] = {"box", "ball", "capsule"};
    static const char *const ways[4] = {"into the wall", "down the wall", "into the step", "in the corner"};
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 200; i++) purr_world_tick(&w);
    int seen = 0, wrong = 0;
    for (uint32_t i = 0; i < w.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w.entities, i);
        if (!purr_has_Walker(&w, e)) continue;
        const Walker t = purr_get_Walker(&w, e);
        seen++;
        const float x = t.way == 2 ? -482.0f : 610.0f, y = t.shape == 1 ? -30.0f : -60.0f;
        const bool right = fabsf(t.at.x - x) < 1.5f && fabsf(t.at.y - y) < 1.5f && t.floors == t.ticks && t.walls == t.ticks;
        if (right) continue;
        wrong++;
        printf("    %s %s: at (%.3f, %.3f), not (%.0f, %.0f), on the floor %d and on a wall %d of %d ticks\n", shapes[t.shape], ways[t.way],
               (double)t.at.x, (double)t.at.y, (double)x, (double)y, t.floors, t.walls, t.ticks);
    }
    PURR_CHECK(seen == 12);
    PURR_CHECK(wrong == 0);
    purr_world_free(&w);
}
