#pragma once

#include "ast.h"
#include "objects.h"

// Which places have to keep objects, for a game in which something is really kept twice.
//
// The proof (sharing.h) says which objects are in two places at once. Those go in a store, and what keeps one has its
// number. So does everything one of them comes through on its way: the local it was made in, the list it's handed to a
// function in, what that function gives back. This pass finds those. All else stays the plain value it is and costs what it
// did.
//
// Each type written in the code is one place, or several: `List<Row>` is one for the list and one for the rows in it. Two
// places are of one set where an object can go from one to the other: an assignment, an argument, a `return`, a foreach's
// variable. A set in which one place is kept twice keeps objects, all of it, and no other set does.
//
// A function isn't one of a set with everything that calls it. What it does to its parameters' places among themselves
// (`to.Add(from[0])` makes one set of what both lists hold) is done again at each call, to what that call hands it. So a call
// that hands it shared objects runs a version of it that keeps them (object_marks), and every other call the plain one.
//
// It says too little or too much only in cost: an object can't get from a place that keeps numbers to one that keeps
// values, as the types differ, so a way this file doesn't know is an error where the game is compiled again, and not
// another answer.

// The places of `prog`, which is checked and proved (program.found). NULL where no object is kept twice
object_marks *objects_flow(program *prog);

// In the game compiled again, each line that puts an object of a store where a plain value is kept, which would quietly be
// another object from there on: an error. objects_flow says such a place keeps objects too, so this finds its faults
void objects_lost(const program *prog);
