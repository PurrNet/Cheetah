#pragma once

#include "ast.h"

// Which types of objects stay plain values.
//
// In C#, GDScript and TypeScript a list, a map or an instance of a class is an object: storing it a second time gives it a
// second name, and a change through one shows through the other. Purr's own are values, which a field holds inline. The two
// are the same for as long as nothing has an object but the one place it was put in. This says of which types that is so.
// The objects of every other type are in a store, and what has one has its number: that is right whatever a game does.
//
// It's worked out a type at a time, from all of the game's code, gone through once. A type of objects, each class and each
// `List<Unit>`, `List<int>`, `Map<int, Unit>` for itself, stays plain if every mention of a value of it in the game is one
// of these:
//
//   1. It's made on the spot, as what a place is given: `c.best = Unit { ... };`, `c.units.Add(Unit { ... });`, an element of
//      a list or a field of an object that is written there, and what a component is spawned or sent with. A null, a
//      default and a new grid are made on the spot too. What a function gives isn't.
//   2. It's a step of a path that starts at a component or a singleton, which goes on to something in it or gives it another
//      object made on the spot: `c.units[i].hp += 1`, `c.best.mods[0]`. Or it's the list or the map a path leads to, and
//      one of these is called on it: Add, Insert, Remove, RemoveAt, Clear, Resize, Contains, IndexOf, Has, Get, TryGet. A path
//      can end at an object of a type that is in the store: that is a number.
//   3. And while a statement with such a path runs, nothing is called but what is built in, and nothing changes but by the
//      statement itself. A call of a function, a method, an operator or a property, an `await`, or `c.units.Remove(x)` and
//      `i++` in the middle of it, and each type its paths go through is in the store.
//
// All else puts the type in the store: a local, a parameter, what a function gives, an argument, a foreach over it, a
// comparison with null, `.Copy()`, a path from a constant, a data row, an event, an input or a local, and whatever this
// doesn't know. So does a copy of a plain value with such an object in it. A component is copied where a function or a
// method can't change it, as it's handed a copy there. (A package's component has no objects in it, only Purr's values.)
//
// A `List<Entity<Unit>>` goes where a `List<Entity>` does, so the two are one type here.
//
// It is this blunt on purpose. Three passes before it followed objects through the code, to keep more of them inline, and
// each time a review of a day found programs they gave a wrong answer for, which thousands of random ones hadn't:
//
//   - one that knew seventeen forms, by who could reach what, was wrong of 25 kinds of programs;
//   - one of a few rules, by which a local was a name for a place until something might have changed that, of 13;
//   - one in which no local was a name, but a call's arguments and what's made for it still were, of about 40 programs: an
//     object by two arguments (`F(x, x)`), a parameter that goes on in a local, arguments worked out in another order.
//
// A wrong "plain" is a wrong answer in a match, that nobody is told of. A wrong "in the store" only costs time. So nothing
// here follows an object: there's no order of lines, no name that is one for a while, and nothing that is found of one line
// is used for another. Don't add to the list for a test's sake, or to keep a type inline that a game shares in one line. In
// 31 games and 45 real projects, letting any one more kind of mention be took no game out of the store.
//
// Which files are of a language with objects they say themselves, on their last line, with the structs that are plain values
// in it (C#'s own structs and its tuples; GDScript and TypeScript have none):
//
//     // plain values: Row,Cell
//
// Their lists, maps and other structs are objects, every one, and each copy the language makes has to be written as one:
// `sorted = c.units.Copy();`. A list in any other file, a package's or Purr's own, is a value, as Purr has it: that code
// isn't gone through. A game no file of which says anything is taken for one of objects, for the tests.

typedef enum mention {
    M_FINE,      // On the list
    M_LOCAL,     // A local has it
    M_LOOP,      // A foreach goes over it, or its variable has it
    M_PARAMETER,
    M_RESULT,
    M_ARGUMENT,
    M_METHOD,    // A method is called on it
    M_KEPT,      // It's put in a place, and wasn't made there
    M_COMPARED,  // `c.best == null`
    M_COPIED,    // It's in something that is copied, `c.units.Copy()`
    M_ELSEWHERE, // It's on a path that doesn't start at a component
    M_CALL,      // Something runs in the middle of a statement with a path through it
    M_OTHER,     // Something this doesn't know has it
    M_COUNT,
} mention;

typedef struct stored_type {
    const decl *decl;
    const char *name; // As type_name writes it
    loc at;           // The first line that puts it in the store
    unsigned ways;    // A bit for each mention that does
} stored_type;

// The types in the store, in the order they were found
typedef struct stored_types {
    VEC(stored_type) types;
    VEC(const decl *) plain; // What the files say is a plain value
} stored_types;

// purrc --sharing <file> writes them, a line each: the type, the line that puts it there and each kind of mention that
// does. `values`: more structs that are plain values, by name with commas between them
typedef struct sharing_options {
    const char *out;
    const char *values;
} sharing_options;

// Goes through a game that's checked, and leaves what it found in `prog->stored`
void settle_mentions(program *prog);

// Whether the objects of type `t`, or of the T of a `T?`, are in the store. It's asked by name, so the game may have been
// parsed and checked again since. Of a type that is no object it's false
bool type_stored(const stored_types *found, type t);
