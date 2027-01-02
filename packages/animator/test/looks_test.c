#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "looks.h"
#include "purr_test.h"

// What a machine is told to show of the looks (animator/looks.purr): of a state left for one that doesn't set what it did,
// with Write Defaults off as Unity has it and not Deterministic as Godot does.

enum { BOTH, SPRITE, COLOUR, NOTHING, PUTS_BACK, TREE, OVER_NOTHING, OVER_COLOUR, ADDED, UNUSED, BOTH_ENDS };
enum { UNITYS, GODOTS };

static void start(purr_world *w)
{
    purr_world_init(w, 1.0f / 16.0f);
    purr_world_tick(w); // Both from its start
}

static void ticks(purr_world *w, const int n)
{
    for (int i = 0; i < n; i++) purr_world_tick(w);
}

static void go(purr_world *w, const int who, const int state, const float fade)
{
    w->Asked.who = who;
    w->Asked.state = state;
    w->Asked.fade = fade;
    purr_world_tick(w);
}

// The clips told, each as its layer, its group where that isn't 0, its first letter, its weight and its time in ticks
static const char *shown(const purr_world *w, const int who)
{
    static purr_local local;
    static purr_views views;
    static char text[512];
    purr_local_init(&local);
    memset(&views, 0, sizeof views);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const purr_list clips = who == UNITYS ? local.Screen.unitys : local.Screen.godots;
    size_t at = 0;
    text[0] = 0;
    for (int i = 0; i < purr_list_count(clips) && at < sizeof text - 64; i++) {
        const Animator_ShownClip *c = purr_list_at(clips, i, sizeof *c);
        at += (size_t)snprintf(text + at, sizeof text - at, "%s%d", i ? " " : "", c->layer);
        if (c->group) at += (size_t)snprintf(text + at, sizeof text - at, ".%d", c->group);
        at += (size_t)snprintf(text + at, sizeof text - at, "%c %g@%g", " BSCN"[c->hash], round((double)c->weight * 1000) / 1000,
                               round((double)c->time * 1600) / 100);
    }
    return text;
}

// How much one of the colour's clips shows
static float weight(const purr_world *w, const int who, const char clip)
{
    const char *at = strstr(shown(w, who), (char[]){'1', clip, 0});
    return at ? strtof(at + 2, NULL) : 0;
}

static bool shows(const purr_world *w, const int who, const char *wanted)
{
    const char *is = shown(w, who);
    if (!strcmp(is, wanted)) return true;
    printf("    shown  %s\n    wanted %s\n", is, wanted);
    return false;
}

PURR_TEST(what_a_state_left_stays_as_it_was)
{
    static purr_world w;
    start(&w);
    ticks(&w, 3);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@4 1B 1@4"));
    go(&w, UNITYS, NOTHING, 0);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@4 1B 1@4"));
    ticks(&w, 5);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@4 1B 1@4"));
    // One that sets the sprite: the colour alone stays
    go(&w, UNITYS, SPRITE, 0);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@1 1B 1@4"));
    ticks(&w, 2);
    go(&w, UNITYS, COLOUR, 0);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@3 1C 1@1"));
    // One that writes defaults puts them back
    go(&w, UNITYS, PUTS_BACK, 0);
    PURR_CHECK(shows(&w, UNITYS, ""));
    purr_world_free(&w);
}

PURR_TEST(a_blend_to_a_state_that_leaves_a_value_be)
{
    static purr_world w;
    start(&w);
    go(&w, UNITYS, COLOUR, 0.5f);
    ticks(&w, 1);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@3 1B 0.75@3 1C 0.25@2"));
    // The sprite goes by what shows more: none is swapped in, so the last one seen is that of the middle
    ticks(&w, 2);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@5 1B 0.5@5 1C 0.5@4"));
    ticks(&w, 2);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@5 1B 0.25@7 1C 0.75@6"));
    ticks(&w, 2);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@5 1C 1@8"));
    // To one that sets nothing, the colour goes on to the blend's end
    go(&w, UNITYS, NOTHING, 0.25f);
    ticks(&w, 1);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@5 1C 1@10"));
    ticks(&w, 4);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@5 1C 1@12"));
    // To one that does, its own comes in over what was left: the colour as each frame of Unity's goes a part of the way there
    go(&w, UNITYS, BOTH, 0.25f);
    PURR_CHECK(shows(&w, UNITYS, "0B 0.25@1 0B 0.75@5 1C 0.518@12 1B 0.482@1"));
    for (int i = 2; i < 4; i++) {
        float stays = 1;
        for (int k = 1; k <= 15 * i / 4; k++) stays *= 1 - (float)k / 15; // (a quarter of a second has 15 of them)
        const float next = 1 - (15 * i / 4 + 1) / 15.0f, since = (float)(15 * i % 4) / 4;
        purr_world_tick(&w);
        PURR_CHECK(fabsf(weight(&w, UNITYS, 'C') - stays * (1 - since * (1 - next))) < 0.02f);
    }
    ticks(&w, 5);
    // To one that writes defaults, they come in
    go(&w, UNITYS, PUTS_BACK, 0.25f);
    PURR_CHECK(shows(&w, UNITYS, "0B 0.75@9 1B 0.75@9"));
    ticks(&w, 5);
    PURR_CHECK(shows(&w, UNITYS, ""));
    // ...and out of it evenly, over what the scene has
    go(&w, UNITYS, COLOUR, 0.25f);
    PURR_CHECK(shows(&w, UNITYS, "1C 0.25@1"));
    ticks(&w, 1);
    PURR_CHECK(shows(&w, UNITYS, "1C 0.5@2"));
    purr_world_free(&w);
}

// As Unity has it: what the layer showed stays, until the first one's state writes defaults
PURR_TEST(a_layer_turned_down)
{
    static purr_world w;
    start(&w);
    go(&w, UNITYS, SPRITE, 0);
    w.Asked.layer = 1;
    w.Asked.weight = 0.5f;
    go(&w, UNITYS, OVER_COLOUR, 0);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@2 1C 1@1"));
    w.Asked.weight = 0;
    ticks(&w, 3);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@5 1C 1@1"));
    go(&w, UNITYS, PUTS_BACK, 0);
    PURR_CHECK(shows(&w, UNITYS, ""));
    w.Asked.weight = 0.5f;
    go(&w, UNITYS, OVER_COLOUR, 0);
    PURR_CHECK(shows(&w, UNITYS, "1C 0.5@1"));
    w.Asked.weight = 0;
    ticks(&w, 1);
    PURR_CHECK(shows(&w, UNITYS, ""));
    // ...also as it blends to another
    go(&w, UNITYS, NOTHING, 0);
    w.Asked.weight = 1;
    go(&w, UNITYS, OVER_COLOUR, 0);
    ticks(&w, 3);
    w.Asked.weight = 0;
    go(&w, UNITYS, OVER_NOTHING, 0.25f);
    PURR_CHECK(shows(&w, UNITYS, "1C 1@4"));
    ticks(&w, 6);
    PURR_CHECK(shows(&w, UNITYS, "1C 1@4"));
    purr_world_free(&w);
}

// Of a loop that's left at its end, the last of it, and not its start
PURR_TEST(a_state_left_as_it_ends)
{
    static purr_world w;
    start(&w);
    go(&w, UNITYS, BOTH_ENDS, 0);
    ticks(&w, 14);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@15 1B 1@15"));
    ticks(&w, 5);
    PURR_CHECK(w.Seen.kept == 2 && w.Seen.last < 1 && w.Seen.last > 0.999f);
    purr_world_free(&w);
}

PURR_TEST(a_tree_has_what_its_clips_do)
{
    static purr_world w;
    start(&w);
    go(&w, UNITYS, TREE, 0);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@1 1C 1@1"));
    w.Asked.x = 1;
    ticks(&w, 1);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@1 1C 1@2"));
    purr_world_free(&w);
}

PURR_TEST(layers_over_one_another)
{
    static purr_world w;
    start(&w);
    w.Asked.layer = 1;
    w.Asked.weight = 0.5f;
    go(&w, UNITYS, OVER_COLOUR, 0);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@2 1B 0.5@2 1C 0.5@1"));
    // Over nothing that has it, all of it; and off, what it left stays
    go(&w, UNITYS, SPRITE, 0);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@1 1C 1@2"));
    go(&w, UNITYS, OVER_NOTHING, 0);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@2 1C 1@2"));
    // One that adds is told by itself
    w.Asked.layer = 2;
    ticks(&w, 1);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@3 1C 1@2 2B 0.5@5 3B 0.5@5"));
    purr_world_free(&w);
}

PURR_TEST(a_tree_that_mixes_them_itself_is_told_what_was_left)
{
    static purr_world w;
    start(&w);
    go(&w, GODOTS, COLOUR, 0.25f);
    ticks(&w, 2);
    PURR_CHECK(shows(&w, GODOTS, "0B 0.25@4 0.1C 0.75@3"));
    ticks(&w, 1);
    PURR_CHECK(shows(&w, GODOTS, "-1B 1@5 0C 1@4"));
    go(&w, GODOTS, NOTHING, 0);
    PURR_CHECK(shows(&w, GODOTS, "-1B 1@5 -1.1C 1@4 0N 1@1"));
    purr_world_free(&w);
}

// A machine that guessed a state, and is told it never was
PURR_TEST(what_was_left_is_taken_back)
{
    static purr_world w, before;
    start(&w);
    go(&w, UNITYS, NOTHING, 0);
    purr_world_copy(&before, &w);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@1 1B 1@1"));
    go(&w, UNITYS, SPRITE, 0);
    go(&w, UNITYS, NOTHING, 0);
    PURR_CHECK(shows(&w, UNITYS, "0S 1@1 1B 1@1"));
    purr_world_copy(&w, &before);
    PURR_CHECK(shows(&w, UNITYS, "0B 1@1 1B 1@1"));
    purr_world_free(&w);
    purr_world_free(&before);
}

// States played over one another in the middle of their blends leave no more than a few clips
PURR_TEST(what_was_left_stays_small)
{
    static purr_world w;
    start(&w);
    for (int i = 0; i < 200; i++) {
        go(&w, UNITYS, i % 2 ? COLOUR : BOTH, 0.5f);
        go(&w, UNITYS, NOTHING, 0);
    }
    PURR_CHECK(w.Seen.kept > 1 && w.Seen.kept < 40);
    printf("    %d kept\n", w.Seen.kept);
    purr_world_free(&w);
}
