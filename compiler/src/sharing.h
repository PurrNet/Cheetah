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
// The forms it takes, all of them. tests/sharing/*.purr has each beside the nearest program that isn't one.
//
//  1. Made where it's stored: `[1, 2]`, `Item { ... }`, `default`, a call of the engine's that makes one.
//  2. Said to be a copy: `b = a.Copy();`. Its elements, where those are objects, are then in both (15).
//  3. Made by a function that gives one nobody else has: one of its own locals, or one of these forms again.
//  4. Handed on by a local: `var x = []; x.Add(1); a = x;`. From there on `x` is the place's own name (6). Where the line
//     can't say which place that is, one of several or by a call, nothing may use `x` after, on any way through the code, a
//     loop's next round among them. The same of a parameter, which is then the caller's to have let go of.
//  5. Read on the spot: `bag[i].count`, `Find(bag).count`.
//  6. A passing name: `var x = bag[i];`, used in order within the function. It's the place's own name for as long as
//     nothing puts another object there or moves what's in the list (an assignment, Insert, RemoveAt, Clear, Sort...),
//     itself or through a call, and until the code waits. Used after that, the place it names counts as kept twice.
//     A name for one of several places can be read, and changed only if all but one are objects just made (`a ?? Item { }`).
//  7. An argument is a passing name for as long as the call takes, a component and a method's own value too. One that is only
//     read is handed as a value: used after another name changed it, or what it's in was replaced, it counts as kept twice.
//  8. Put back where it came from: `var x = bag[i]; x.n++; bag[i] = x;`, where nothing the place is said with has changed.
//  9. Taken out: `var x = bag[i]; bag.RemoveAt(i);`, Clear, Remove, or something else put there. `x` has it alone after, if it
//     is the one name for it.
// 10. Gone from one place to another: `b = a; a = c;`, `other.Add(bag[i]); bag.RemoveAt(i);`, where the very next line fills or
//     empties the place it was in.
// 11. A component handed as a value, which nobody's entity has: the objects in it are its own.
// 12. Sent with an event nothing in the match hears: what the match shows is told things as they are then.
// 13. Of a class nothing changes once it's kept somewhere, nor asks whether two are the same one: waves, recipes, a map's
//     data. Two copies of it can't be told apart, so it is a plain value wherever it goes.
// 14. A copy of what a call gave: `var s = Find(bag);`. No line says where that is, so it's read as it was: changed through
//     `s`, or read there after it changed, it counts as kept twice.
// 15. A copy of what other places have, in a list of this code's own (`bag.Where(...)`, `bag.Copy()`), as long as that is
//     read as it was too, and goes nowhere.
// 16. Made from what it takes the place of: `deck = deck.Where(...);`, each of its elements once and nothing else.
// 17. What purrc writes for RemoveAll, which moves down the elements that stay.
//
// A copy of a component or a plain value that holds objects (`var c = world.Get<Bag>(e);`) names the objects in it, and
// those are read as they were too.
//
// What a function does to what it's handed, and to what it reaches itself, is worked out first and used at its calls
// (its parameters' places are its own until a call says whose they are), until nothing new is found.
//
// Purr's own code, a package's and what a front end writes that no developer did, is taken at its word: what it makes is
// nobody else's.
//
// Nothing of it changes what is compiled: `purrc --sharing <file>` writes what it found, and no game.

// What the pass is asked for: where to write, and which structs are plain values in the language the game is written in
// (C#'s structs and tuples), by name with commas between them. Every other struct of the game's is an object.
typedef struct sharing_options {
    const char *out;
    const char *values;
} sharing_options;

void settle_sharing(program *prog);
