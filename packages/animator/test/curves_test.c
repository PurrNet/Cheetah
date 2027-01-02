#include <math.h>
#include <stdio.h>
#include <string.h>

#include "curves.h"
#include "purr_test.h"

// What clips set of the match beside bones (animator/curves.purr): by the keys of each, blended as Unity does, and put back
// as the scene has it, or left, where a state's clips have none.

enum { IDLE, JAB, SPIN, OVER_IDLE, OVER_JAB, ADDED, EMPTY, OVER_EMPTY };
enum { WRITING = 3, LEFT_EMPTY, LEFT_OVER, LEFT_OVER_JAB, LEFT_OVER_IDLE, LEFT_TREE }; // ...of the one that leaves
enum { TURN = 2, BACK }; // ...of those whose clips that play say what it is
enum { WRITES, LEAVES, PLAYS, FORCED };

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

static bool is(const purr_world *w, const int who, const bool on, const float size, const int stance, const float power, const int bonus)
{
    const Looked *h = who == WRITES ? &w->Seen.writes : who == LEAVES ? &w->Seen.leaves : who == PLAYS ? &w->Seen.plays : &w->Seen.forced;
    if (h->on == on && fabsf(h->size - size) < 1e-4f && h->stance == stance && fabsf(h->power - power) < 1e-4f && h->bonus == bonus) return true;
    printf("    %d, %g, %d, %g, %d, not %d, %g, %d, %g, %d\n", h->on, (double)h->size, h->stance, (double)h->power, h->bonus, on, (double)size, stance, (double)power, bonus);
    return false;
}

PURR_TEST(a_clip_sets_it_by_its_keys_and_the_scene_has_it_else)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(is(&w, WRITES, true, 1, 1, 4, 2));
    go(&w, WRITES, JAB, 0);
    PURR_CHECK(is(&w, WRITES, false, 1, 3, 0.625f, 7));
    for (int i = 2; i < 20; i++) {
        purr_world_tick(&w);
        PURR_CHECK(is(&w, WRITES, i >= 4 && i < 8, i < 4 ? 1 : 2, 3, i < 16 ? (float)i * 0.625f : 10, 7));
    }
    go(&w, WRITES, IDLE, 0);
    PURR_CHECK(is(&w, WRITES, true, 1, 1, 4, 2));
    purr_world_free(&w);
}

PURR_TEST(a_loop_has_it_each_time_around)
{
    static purr_world w;
    start(&w);
    go(&w, WRITES, SPIN, 0);
    for (int i = 1; i < 200; i++, purr_world_tick(&w)) PURR_CHECK(is(&w, WRITES, i % 8 >= 4, 1, 1, 4, 2));
    purr_world_free(&w);
}

// On while anything of it is, a number evenly, a whole one rounded, and one of several as the state that sets it has it
PURR_TEST(a_blend_has_it_as_Unity_does)
{
    static purr_world w;
    start(&w);
    go(&w, WRITES, JAB, 0.25f);
    PURR_CHECK(is(&w, WRITES, true, 1, 3, 3 + 0.25f * 0.625f, 3));
    ticks(&w, 1);
    PURR_CHECK(is(&w, WRITES, true, 1, 3, 2 + 0.5f * 1.25f, 5));
    ticks(&w, 1);
    PURR_CHECK(is(&w, WRITES, true, 1, 3, 1 + 0.75f * 1.875f, 6));
    ticks(&w, 1);
    PURR_CHECK(is(&w, WRITES, true, 2, 3, 2.5f, 7));
    ticks(&w, 4);
    PURR_CHECK(is(&w, WRITES, false, 2, 3, 5, 7));
    go(&w, WRITES, IDLE, 0.25f);
    PURR_CHECK(is(&w, WRITES, true, 1.75f, 3, 0.75f * 5.625f + 1, 6));
    purr_world_free(&w);
}

// A state with nothing in it has no part in a blend, and the scene's shows once nothing else does
PURR_TEST(an_empty_state_has_no_part)
{
    static purr_world w;
    start(&w);
    go(&w, WRITES, EMPTY, 0);
    PURR_CHECK(is(&w, WRITES, true, 1, 1, 4, 2));
    go(&w, WRITES, JAB, 0.25f);
    PURR_CHECK(is(&w, WRITES, false, 1, 3, 0.625f, 7));
    ticks(&w, 5);
    PURR_CHECK(is(&w, WRITES, true, 2, 3, 3.75f, 7));
    go(&w, WRITES, EMPTY, 0.25f);
    PURR_CHECK(is(&w, WRITES, true, 2, 3, 4.375f, 7));
    ticks(&w, 2);
    PURR_CHECK(is(&w, WRITES, false, 2, 3, 5.625f, 7));
    ticks(&w, 1);
    PURR_CHECK(is(&w, WRITES, true, 1, 1, 4, 2));
    // A layer over it thins as it goes to one, and one of several goes at half
    w.Asked.layer = 1;
    w.Asked.weight = 1;
    go(&w, WRITES, OVER_JAB, 0);
    ticks(&w, 5);
    PURR_CHECK(is(&w, WRITES, true, 2, 3, 3.75f, 7));
    go(&w, WRITES, OVER_EMPTY, 0.25f);
    PURR_CHECK(is(&w, WRITES, true, 1.75f, 3, 1 + 0.75f * 4.375f, 6));
    ticks(&w, 2);
    PURR_CHECK(is(&w, WRITES, true, 1.25f, 1, 3 + 0.25f * 5.625f, 3));
    ticks(&w, 1);
    PURR_CHECK(is(&w, WRITES, true, 1, 1, 4, 2));
    purr_world_free(&w);
}

// Of a state that leaves it, a blend goes each tick from what the last one had
PURR_TEST(a_blend_goes_on_from_the_last_tick)
{
    static purr_world w;
    start(&w);
    go(&w, LEAVES, JAB, 0.25f);
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 3.15625f, 3)); // 0.25 of the way from 4 to 0.625, and from 2 to 7
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 1, 3, 2.203125f, 5)); // ...half from there
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 1, 3, 1.95703125f, 7));
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 2.5f, 7));
    // The scene's that one shows where nothing sets one of several isn't what the next goes on from
    go(&w, LEAVES, WRITING, 0);
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 4, 2));
    go(&w, LEAVES, SPIN, 0.5f);
    PURR_CHECK(is(&w, LEAVES, true, 1, 3, 4, 2));
    purr_world_free(&w);
}

// ...and out of one with nothing in it, all through from what was there
PURR_TEST(an_empty_state_that_leaves_it_be)
{
    static purr_world w;
    start(&w);
    go(&w, LEAVES, LEFT_OVER_IDLE, 0);
    go(&w, LEAVES, LEFT_EMPTY, 0);
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 4, 2));
    go(&w, LEAVES, JAB, 0.25f);
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 3.15625f, 3));
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 1, 3, 2 + 0.5f * 1.25f, 5));
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 1, 3, 1 + 0.75f * 1.875f, 6));
    ticks(&w, 3);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 3.75f, 7));
    go(&w, LEAVES, LEFT_EMPTY, 0.25f);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 0.75f * 4.375f + 0.25f * 3.75f, 7));
    ticks(&w, 30);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 0.25f * 5.625f + 0.75f * 4.609375f, 7));
    purr_world_free(&w);
}

// ...but from what it was at the last tick while another layer, at any weight, has nothing in it either
PURR_TEST(two_empty_states_that_leave_it_be)
{
    static purr_world w;
    start(&w);
    go(&w, LEAVES, LEFT_EMPTY, 0);
    go(&w, LEAVES, JAB, 0.25f);
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 3.15625f, 3));
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 1, 3, 0.5f * 3.15625f + 0.5f * 1.25f, 5));
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 1, 3, 0.25f * 2.203125f + 0.75f * 1.875f, 7));
    purr_world_free(&w);
}

// A tree's clip without it has the scene's, or what it was where the state leaves that
PURR_TEST(a_tree_some_of_whose_clips_have_it)
{
    static purr_world w;
    start(&w);
    go(&w, LEAVES, LEFT_TREE, 0);
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 3.15625f, 3));
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 0.75f * 3.15625f + 0.25f * 1.25f, 4));
    purr_world_free(&w);
}

// What a layer's state leaves is what's under it, and one of several is the scene's under a layer that hardly shows
PURR_TEST(a_layer_that_leaves_it_be)
{
    static purr_world w;
    start(&w);
    w.Asked.layer = 1;
    w.Asked.weight = 1;
    go(&w, LEAVES, LEFT_OVER_JAB, 0);
    ticks(&w, 5);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 3.75f, 7));
    go(&w, LEAVES, LEFT_OVER, 0);
    ticks(&w, 20);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 3.75f, 7)); // the hitbox stays on
    go(&w, LEAVES, LEFT_OVER_IDLE, 0);
    go(&w, LEAVES, JAB, 0);
    PURR_CHECK(is(&w, LEAVES, false, 1, 3, 0.625f, 7));
    w.Asked.weight = 0.25f;
    ticks(&w, 1);
    PURR_CHECK(is(&w, LEAVES, false, 1, 1, 1.25f, 7));
    purr_world_free(&w);
}

PURR_TEST(a_state_that_leaves_it_be)
{
    static purr_world w;
    start(&w);
    go(&w, LEAVES, JAB, 0);
    ticks(&w, 4);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 3.125f, 7));
    go(&w, LEAVES, IDLE, 0);
    ticks(&w, 30);
    PURR_CHECK(is(&w, LEAVES, true, 2, 3, 3.125f, 7));
    // The hitbox alone is this one's
    go(&w, LEAVES, SPIN, 0);
    PURR_CHECK(is(&w, LEAVES, false, 2, 3, 3.125f, 7));
    go(&w, LEAVES, OVER_IDLE, 0); // writes defaults
    PURR_CHECK(is(&w, LEAVES, true, 1, 1, 4, 2));
    purr_world_free(&w);
}

PURR_TEST(a_layer_over_it_and_one_that_adds)
{
    static purr_world w;
    start(&w);
    w.Asked.layer = 1;
    w.Asked.weight = 0.5f;
    go(&w, WRITES, OVER_IDLE, 0);
    PURR_CHECK(is(&w, WRITES, true, 1, 1, 4, 2));
    go(&w, WRITES, OVER_JAB, 0);
    PURR_CHECK(is(&w, WRITES, true, 1, 3, 2 + 0.5f * 0.625f, 5));
    ticks(&w, 9);
    PURR_CHECK(is(&w, WRITES, true, 1.5f, 3, 2 + 0.5f * 6.25f, 5));
    w.Asked.weight = 1;
    ticks(&w, 1);
    PURR_CHECK(is(&w, WRITES, false, 2, 3, 6.875f, 7));
    w.Asked.weight = 0;
    ticks(&w, 1);
    PURR_CHECK(is(&w, WRITES, true, 1, 1, 4, 2));
    // How far each is from its first key, over what's there
    w.Asked.layer = 2;
    w.Asked.weight = 0.5f;
    go(&w, WRITES, ADDED, 0);
    ticks(&w, 4);
    PURR_CHECK(is(&w, WRITES, true, 1.5f, 3, 4 + 0.5f * 3.125f, 2));
    purr_world_free(&w);
}

// As Godot's AnimationTree has it: by what plays alone, and what none of it has stays, or goes back where the tree is Deterministic
PURR_TEST(what_plays_says_what_it_is)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(is(&w, PLAYS, true, 1, 1, 4, 2));
    PURR_CHECK(is(&w, FORCED, false, 0, 0, 0, 0));
    for (int who = PLAYS; who <= FORCED; who++) {
        go(&w, who, JAB, 0);
        PURR_CHECK(is(&w, who, false, 1, 3, 0.625f, 7));
        ticks(&w, 4);
        PURR_CHECK(is(&w, who, true, 2, 3, 3.125f, 7));
        go(&w, who, IDLE, 0);
    }
    PURR_CHECK(is(&w, PLAYS, true, 2, 3, 3.125f, 7));
    PURR_CHECK(is(&w, FORCED, false, 0, 0, 0, 0));
    purr_world_free(&w);
}

// A state that comes in says it all of what it alone has, and its share of it where the other says nothing. On from half on
PURR_TEST(a_blend_has_it_as_Godot_does)
{
    static purr_world w;
    start(&w);
    go(&w, PLAYS, JAB, 0.5f);
    PURR_CHECK(is(&w, PLAYS, false, 1, 3, 0.625f, 7));
    go(&w, FORCED, JAB, 0.5f);
    PURR_CHECK(is(&w, FORCED, false, 0.125f, 0, 0.125f * 0.625f, 1));
    ticks(&w, 2);
    PURR_CHECK(is(&w, FORCED, false, 0.375f, 1, 0.375f * 1.875f, 3));
    ticks(&w, 1);
    PURR_CHECK(is(&w, FORCED, true, 1, 2, 0.5f * 2.5f, 4));
    purr_world_free(&w);
}

// The short way around
PURR_TEST(an_angle_goes_over_the_whole_turn)
{
    static purr_world w;
    start(&w);
    for (int who = PLAYS; who <= FORCED; who++) {
        const Looked *h = who == PLAYS ? &w.Seen.plays : &w.Seen.forced;
        go(&w, who, TURN, 0);
        PURR_CHECK(fabsf(h->angle - 6.03125f) < 1e-4f);
        go(&w, who, BACK, 0.25f);
        PURR_CHECK(fabsf(h->angle - (0.75f * (6.0625f - 6.2831853f) + 0.25f * 0.3f + 6.2831853f)) < 1e-4f);
        ticks(&w, 4);
        PURR_CHECK(fabsf(h->angle - 0.3f) < 1e-4f);
    }
    purr_world_free(&w);
}

// What is set key by key is set as it comes to each, with the one it starts at, and by nothing else
PURR_TEST(a_key_is_set_as_it_is_passed)
{
    static purr_world w;
    start(&w);
    PURR_CHECK(w.Seen.plays.times == 0 && w.Seen.plays.keyed == 9);
    go(&w, PLAYS, JAB, 0);
    for (int i = 1; i < 30; i++, purr_world_tick(&w))
        PURR_CHECK(w.Seen.plays.times == (i < 4 ? 1 : i < 8 ? 2 : 3) && w.Seen.plays.keyed == (i >= 4 && i < 8));
    go(&w, PLAYS, IDLE, 0);
    PURR_CHECK(w.Seen.plays.times == 3 && w.Seen.plays.keyed == 0);
    purr_world_free(&w);
}
