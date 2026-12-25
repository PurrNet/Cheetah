#pragma once

#include "ast.h"

// Uses of a reference the developer didn't test.
//
// A read, a change or a call through a reference that names nothing gives zeros and changes nothing, and the match goes
// on. An engine would throw there, so in code a front end lowered it is said once a place, as an error, in the engine's
// words and at the developer's line. This marks each such use whose reference nothing on its path tested: a World
// call's `expr.expected`, or that of the entity handed to a helper no developer wrote.
//
// Tested, for every front end alike: a Has, TryGet or Exists of it, a comparison with no entity, on the path that says
// it is there (an if, a loop, a ?:, &&, ||, an early leave, a bool that holds the test); `this`, a query's row and what
// a Spawn gave. By value, not by name: a local given the reference, a parameter handed it (every call must have tested
// it) and a function that gives it back are the one tested. An assignment and an await undo it.
//
// Purr with no map (a game or a library written in Purr) is never marked: an unmarked call that misses says nothing.

// Marks `prog`, checked, before its schedule is printed or its C written. `release`: a build whose names are stripped,
// which says what C#'s has always said and pays for nothing else.
void mark_untested(program *prog, bool release);
