// copied_sites.purr: what code makes has the identity its own places give it, however often a function copied into
// it has sent or spawned from places of its own. Two worlds that differ in nothing but how often the functions do:
// everything a caller makes is the same entity in both, and so is what a second call of a function makes after a
// first that made more. Before the function's places were numbered on from the caller's at each call, every one
// held here differed.

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

#define TICKS 6

static void run(purr_world *world, int sends)
{
    purr_world_init(world, 1.0f);
    world->Tune.sends = sends;
    for (int i = 0; i < TICKS; i++) purr_world_tick(world);
}

// The entities whose Made says `n`: how many, and the last met
static int made(purr_world *world, int n, purr_entity *found)
{
    int count = 0;
    for (uint32_t i = 0; i < world->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world->entities, i);
        if (!purr_has_Made(world, e) || purr_get_Made(world, e).n != n) continue;
        *found = e;
        count++;
    }
    return count;
}

static bool same(const char *what, purr_world *once, purr_world *often, purr_entity a, purr_entity b, int n)
{
    const bool there = purr_has_Made(once, a) && purr_get_Made(once, a).n == n && purr_has_Made(often, b) && purr_get_Made(often, b).n == n;
    const bool equal = purr_entity_equal(a, b);
    if (!there || !equal) printf("    %s: %s\n", what, !there ? "not made" : "one identity where the function sends once, another where it sends three times");
    return there && equal;
}

PURR_TEST(what_code_makes_is_the_same_however_often_a_function_copied_into_it_sends)
{
    static purr_world once, often;
    run(&once, 1);
    run(&often, 3);
    // The functions did as they were told, so the worlds differ: three sends a call of Noisy (four calls), five of
    // Twice, one a row of EachNoisy, and the block's one in the handler; and as many of the first Leaves' entities
    if (!(once.Kept.pokes == 18 * 1 + 1 && often.Kept.pokes == 18 * 3 + 1)) printf("    pokes %d and %d\n", (int)once.Kept.pokes, (int)often.Kept.pokes);
    PURR_CHECK(once.Kept.pokes == 18 * 1 + 1 && often.Kept.pokes == 18 * 3 + 1);
    PURR_CHECK(once.Kept.blocks == 4 && often.Kept.blocks == 4);
    purr_entity first_once = {0}, first_often = {0}, second_once = {0}, second_often = {0}, inner_once = {0}, inner_often = {0};
    PURR_CHECK(made(&once, 7, &first_once) == 1 && made(&often, 7, &first_often) == 3);
    PURR_CHECK(made(&once, 8, &second_once) == 1 && made(&often, 8, &second_often) == 1);
    PURR_CHECK(made(&once, 12, &inner_once) == 1 && made(&often, 12, &inner_often) == 1);
    // What each caller makes from a place of its own
    bool right = true;
    right &= same("the block's spawn, in a system", &once, &often, once.Kept.inBlock, often.Kept.inBlock, 1);
    right &= same("the spawn after the call, in a system", &once, &often, once.Kept.after, often.Kept.after, 2);
    right &= same("the block's spawn, through two functions", &once, &often, once.Kept.nested, often.Kept.nested, 3);
    right &= same("the spawn after a call of two functions", &once, &often, once.Kept.afterNested, often.Kept.afterNested, 4);
    right &= same("the block's spawn, before the block calls a function", &once, &often, once.Kept.inInner, often.Kept.inInner, 11);
    right &= same("the spawn of a function a block calls", &once, &often, inner_once, inner_often, 12);
    right &= same("the spawn after the call, in a row of a loop", &once, &often, once.Kept.inRow, often.Kept.inRow, 5);
    right &= same("the block's spawn, in a row of a loop of the function's", &once, &often, once.Kept.inItsRow, often.Kept.inItsRow, 6);
    right &= same("the spawn after the call, in a handler that waited", &once, &often, once.Kept.waited, often.Kept.waited, 9);
    // ...and what a second call of a function makes, after a first that made one entity or three
    right &= same("a function's spawn in its second call", &once, &often, second_once, second_often, 8);
    PURR_CHECK(right);
    purr_world_free(&often);
    purr_world_free(&once);
}
