#pragma once

#include "ast.h"

// What a World look gives, `world.Get<Bag>(e)`, is a copy of the entity's row whose lists are the world's own. Code
// that keeps it (`var bag = world.Get<Bag>(e);`, and the local repeats.h makes of two such reads) needs lists of its
// own only where it reads one after something may have changed it: a number in it is in the copy already.
//
// What changes it is asked of changes.h, which says a change where it can't tell. What's come to through an object it has,
// `world.Get<Bag>(e).pile.cards`, is changed by a write to that field of any object of the type: it may be the same one.

// Whether `local`, which has what `look` gives, or a part of it, can have the world's lists as they are: nothing in the
// `count` statements of `run`, all that can name it, reads one of them after a change of the component or in the same
// expression as one. `look` is the Get, and `value` the part of it the local has, or a TryGet, with no part, which makes the
// local in the first of them.
bool looked_lists_stay(const expr *look, const expr *value, const stmt *local, stmt *const *run, int count);

// Whether nothing in a foreach's body changes what it goes through, a list of the component `look` gives. (What the
// body keeps of an element past its round is a copy)
bool looked_unchanged(const expr *look, const stmt *loop);
