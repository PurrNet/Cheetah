#pragma once

#include "ast.h"

// What code works out more than once, made one.
//
//     unit.aim = world.Get<Enemy>(unit.target).at;
//     unit.lead = world.Get<Enemy>(unit.target).speed * 2;
//
// Each `world.Get<Enemy>(unit.target)` finds the entity and its component: three such lines cost more than twice what
// one look costs. Here the look is made once, into a local just before the first, which the ones after it read; and a
// test and the reads it guards, `world.Has<Enemy>(unit.target) && world.Get<Enemy>(unit.target).hp > 0`, are one look
// too, a TryGet's. So is a call of a pure function (purity.h) with the same arguments. Only where nothing between the
// two can change what the second gives (changes.h): what can't be told stays as it's written, which is right too, only
// slower, so a front end writes each read where the developer did and never makes two one itself.
//
// And so is a grid's cell a loop asks of each time round, `for (var slot = 0; slot < crowd.count[x, z]; slot++)`, where
// nothing in the loop changes it: it's read once, before the loop.

// A call this moved: into a local's value, or for one of those after it, away
typedef struct moved_call {
    const expr *from;
    expr *to; // The local's value: the call as it's made now
} moved_call;
typedef VEC(moved_call) moved_calls;

// Changes the tree in place, once (program.calls_merged), for code the CPU runs alone. Returns how many calls it
// replaced, and in `moved` where each went, for what keeps a call by its place in the tree.
int merge_repeats(program *prog, moved_calls *moved);
