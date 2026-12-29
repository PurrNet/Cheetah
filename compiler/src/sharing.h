#pragma once

#include "ast.h"

// Which places keep objects nobody else keeps.
//
// In C#, GDScript and TypeScript a list, a map or an instance of a class is an object: storing it a second time gives it
// a second name, and a change through one shows through the other. Purr's own are values, which a field holds inline.
// The two are the same thing for as long as no object is kept in two places, and that is what this pass proves, a place
// at a time: a place is a field of a component, a struct, an event..., or what a list or a map in one holds.
//
// It is a whitelist. An object that is stored is proved to be nobody else's by one of the forms below, and anything
// this file doesn't know counts as kept twice: a construct added to the language later is that until it's listed here.
// "Don't know" costs an object's place its inline storage; a wrong "nobody else's" would be a wrong answer in a match.
//
// The forms it takes, all of them:
//
//  1. Made where it's stored: `[1, 2]`, `Item { ... }`, `default`, a call of the engine's that makes one.
//  2. Said to be a copy: `b = a.Copy();`. Its elements, where those are objects, are then in both, and count as kept twice.
//  3. Made by a function that gives one nobody else has: one of its own locals, or one of these forms again.
//  4. Handed on by a local: `var x = []; x.Add(1); a = x;`, where nothing uses `x` after, on any way through the code,
//     a loop's next round among them. The same of a parameter, which is then the caller's to have let go of.
//  5. Read on the spot: `bag[i].count`, `Find(bag).count`, an argument its function only reads.
//  6. A passing name: `var x = bag[i];`, used in order within the function. It's the place's own name for as long as
//     nothing puts another object there or moves what's in the list (an assignment, Insert, RemoveAt, Clear, Sort...),
//     itself or through a call, and until the code waits. Used after that, the place it names counts as kept twice.
//     A name for one of several places can be read, and no more. So can one that a call gave.
//  7. An argument its function changes, where the function reaches the same place no other way: not through another
//     argument, nor a component it's given, nor the World.
//
// A copy of a component or a plain value that holds objects (`var c = world.Get<Bag>(e);`) names the objects in it, and
// those are read as they were: once one of them changes elsewhere, reading it through the copy counts as kept twice.
//
// What a function does to what it's handed, and to what it reaches itself, is worked out first and used at its calls
// (its parameters' places are its own until a call says whose they are), until nothing new is found.
//
// Nothing of it changes what is compiled: `purrc --sharing <file>` writes what it found, and no game.

// What the pass is asked for: where to write, and which structs are plain values in the language the game is written in
// (C#'s structs and tuples), by name with commas between them. Every other struct of the game's is an object.
typedef struct sharing_options {
    const char *out;
    const char *values;
} sharing_options;

void settle_sharing(program *prog);
