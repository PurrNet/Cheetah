// What stays of the nodes code adds to the tree's root, to the scene the match has and to an `owner` when the scene changes
// (scenes.purr)

#include <math.h>
#include <stdbool.h>
#include <stdio.h>

#include "kept.h"
#include "purr_test.h"

static purr_world w;

static bool there(const purr_entity e) { return purr_entity_alive(&w.entities, e); }

static void until(const int step)
{
    for (int i = 0; i < 20 && w.Seen.step < step; i++) purr_world_tick(&w);
}

PURR_TEST(godot_a_node_added_to_the_root_stays)
{
    purr_world_init(&w, 1.0f / 60.0f);
    const Seen *const s = &w.Seen;
    until(1);
    purr_world_tick(&w);
    PURR_CHECK(s->step == 2 && s->turrets == 12 && s->marks == 36 && s->extras == 7);
    PURR_CHECK(s->joinedTop);
    const Yard *const yard = &w.Yard; // Three cranes: one kept, one whose arm was just freed, and one that was
    PURR_CHECK(yard->arms == 3 && yard->balls == 3 && yard->sides == 3 && yard->posts == 3);
    PURR_CHECK(s->underRoom);
    PURR_CHECK(s->partUnder);
    PURR_CHECK(s->aloneTop);
    PURR_CHECK(fabsf(s->underAt.x - 100) < 0.001f);
    PURR_CHECK(s->besideUnder && s->besideTop && s->aboveNone);
    PURR_CHECK(fabsf(s->besideAt.x) < 0.001f && fabsf(s->besideAt.y - 50) < 0.001f);

    until(3); // The arm took its ball along, and that its further shape. The post stays with its root
    PURR_CHECK(there(yard->kept) && !there(yard->freed));
    PURR_CHECK(yard->arms == 1 && yard->balls == 1 && yard->sides == 1 && yard->posts == 2);

    until(4); // The next scene: what the root has stays, its body too, and the rest goes, with its bodies
    PURR_CHECK(s->step == 4);
    PURR_CHECK(there(s->kept) && there(s->plain));
    PURR_CHECK(!there(s->joined) && !there(s->under) && !there(s->part) && !there(s->alone));
    PURR_CHECK(there(s->besideRoot) && there(s->besideNone) && there(s->besideParts)); // Beside the scene's root is outside the scene
    PURR_CHECK(!there(s->beside) && !there(s->besidePart) && !there(s->besideAlone));
    purr_world_tick(&w);
    PURR_CHECK(s->turrets == 5 && s->marks == 15);
    PURR_CHECK(there(yard->kept) && !there(yard->armless));
    PURR_CHECK(yard->arms == 1 && yard->balls == 1 && yard->sides == 1 && yard->posts == 1);
    // A kept body's further shape, the body under a kept node with its own, the body under that, and the one kept from under a node that's freed
    PURR_CHECK(s->extras == 5);

    until(6); // The kept node makes one in that scene, which goes with it
    PURR_CHECK(there(s->later));
    PURR_CHECK(s->turrets == 6 && s->marks == 18);
    until(9);
    PURR_CHECK(there(s->kept) && there(s->plain) && !there(s->later));
    purr_world_tick(&w);
    PURR_CHECK(s->turrets == 5 && s->marks == 15);
    purr_world_free(&w);
}
