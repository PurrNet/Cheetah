#pragma once

#include "ast.h"

// Which constants the game only reads.
//
// Where lists, maps and classes are objects, the match has an object of its own of each constant that is one or has one in it,
// and of each such field of a data type's rows (objects_constants.inc): `c.bag = START;` gives START a second name, and what the
// component adds to it START has as well. A table that is only read needs none of that. As the build's own constant it's read
// faster, is no part of the match's state, and an input's code or a worker can read it too.
//
// So the game is compiled with an object for each of them, and gone through once. One that every mention only reads is a
// constant, and the game is compiled again with those so. A mention only reads it if it's one of these:
//
//   - a step of a path: `TABLE[i]`, `ROWS[i].at.x`, `TABLE.count`, `ROW.gem!.power`. What the whole path gives is a mention as well,
//     so it has to be a number, text or a struct with no object in it: `var row = ROWS[i];` isn't one where a Row is an object
//   - whether it's `null`
//   - what Contains, IndexOf, Has, Get or TryGet is called on, where nothing in it is an object
//   - what a foreach goes over that changes nothing of it, where nothing in it is an object
//   - a copy of it, `TABLE.Copy()`, where nothing in it is an object
//   - what a function of Purr's own code is handed, a front end's helper or a package's: that has a copy while it runs. Not where
//     it could give an object of it back, or hand one on to code of its caller's
//
// Everything else makes it an object, and so does whatever this doesn't know. Two constants of which one has the other in it are
// both objects or neither is. A wrong "only read" is a wrong answer in a match, that nobody is told of; the other way it only
// costs time. So each mention the checker has bound to a constant is noted where it's bound (constant_mentioned), and one this
// never came by makes it an object too.

// What was found of one
typedef struct constant_said {
    str name;
    int bound, met; // How many places in the code name it, as the checker bound them, and how many of them this came by
    bool object;
    loc why;        // The first mention that made it one
} constant_said;

// Constants that are only read, `Combat.START`, and rows' fields, `Item.drops`, and what was found of each there is
typedef struct constant_names {
    VEC(str) all;
    VEC(constant_said) said;
} constant_names;

// The checker has bound a name in the code at `at` to the constant or the field `name`
void constant_mentioned(program *prog, str name, loc at);

// Whether that one is a constant (program.constants_read), as the first compile found
bool constant_only_read(const program *prog, str name);

// Goes through a checked game whose constants are all objects, and leaves those it only reads in program.constants_found
void find_constant_reads(program *prog);

// purrc --constants <file>: a line for each, `<name>\t<constant or object>\t<mentions bound>\t<mentions gone by>\t<where it was
// made one>`. The places are of names in the code, each once
void write_constant_reads(const program *prog, const char *to);
