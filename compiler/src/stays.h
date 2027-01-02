#pragma once

#include "ast.h"

// Which lists, maps and sets stay in the code that made them, and are no objects of the match.
//
// Where lists, maps and classes are objects (objects.h), `List<int> near = [];` is one: another name could be given to it, and a
// place of the match could come to have it. Most such locals never do. One that's made here, filled, gone through and let go of
// has no other name at any time, so nothing can tell it from a plain value, and a plain one costs the match nothing: no place in
// a store, no count, and a system that makes none can go on all threads.
//
// This goes through the code as it was written, before any type is known, by names: two locals of one function that share a name
// are one here. A local stays if all it is ever given is new:
//
//   - a list written out, `[1, 2]`, a copy, `other.Copy()`, a `Where` or a `Select`
//   - what a function gives whose every `return` gives a new one, or a local of its own that stays
//   - one of two of these, `many ? [1, 2] : []`
//
// and every mention of it is one of these:
//
//   - a step into it, `near[i]`, and `near.count`
//   - what one of its own methods is called on, which gives an element or nothing (`near.Add(1)`), and is no name of it
//   - what a foreach goes over, whose steps don't name it but for its count
//   - being given something new, `near = [];`
//   - `return near;`, as the function is done with it then
//   - a function's argument, where that parameter's every mention is one of these too, but for the `return`, and is the only one
//     of its call
//
// Anything else makes it an object, and so does whatever this doesn't know: a block or a lambda that names it, async code, a
// function that's virtual, generic or a value somewhere. What's in the list is as it always is: a `List<Row>` that stays has
// objects in it. A parameter stays only where some call hands it one that does; where another hands it an object, that call has a
// version of the function of its own (version_called), as a function of a package's has.
//
// A wrong "stays" is two lists where the game's language has one. So each name the checker binds to one of these is looked for
// among the mentions this came by, and what it's given is looked at once its type is known (stays_bound, stays_given): if either
// isn't as this had it, the game is compiled again with none (program.stays_off). So it is where the checker refuses it, as
// what's said of a game is what's said of it with every list an object.

// What of one piece of code's own stays
typedef struct code_stays {
    VEC(str) locals;
    uint64_t params; // A function's own parameters, not what it's given, a bit each
    bool result;
} code_stays;

// Goes through the game's code and leaves what stays in each `decl.stays`. Before the signatures, and before what functions are
// given is written into them (given.inc)
void stays_find(program *prog);

bool stays_local(const decl *code, str name);
bool stays_param(const decl *code, int own);
bool stays_result(const decl *code);

// The checker has bound a name at `at` to one of them
void stays_bound(program *prog, loc at);

// What a list that stays is given at `at` is an object that something else has too
void stays_given(program *prog, loc at);

// purrc --stays <file>: `right`, or `wrong` and where, and a line for each, `<code>\t<local, parameter or result>\t<name>`
void stays_write(const program *prog, const char *to);

// ...and instead, where the game was refused and isn't with none of them
void stays_refused(const char *to);
