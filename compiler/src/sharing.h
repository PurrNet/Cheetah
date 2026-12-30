#pragma once

#include "ast.h"

// Which places keep objects nobody else keeps.
//
// In C#, GDScript and TypeScript a list, a map or an instance of a class is an object: storing it a second time gives it
// a second name, and a change through one shows through the other. Purr's own are values, which a field holds inline.
// The two are the same thing for as long as no object is kept in two places, and that is what this pass proves, a place
// at a time: a place is a field of a component, a struct, an event..., or what a list or a map in one holds.
//
// Two rules, and all of a place is by them.
//
// 1. What goes into a place is an object that nothing else has. It is
//
//     - made on the spot: `[1, 2]`, `Item { ... }`, a null, or what a call gives, as what a function gives is put in a place
//       of its own, by this same rule;
//     - or handed on by a local or a parameter that is mentioned nowhere after, on any way through the code, a loop's next
//       round among them, and once only by the call that hands it on: `Both(x, x)` gives it two names. What a local or a
//       parameter has is as much a place as a field is, so what it was given is by this rule too, and so is what each call
//       hands a parameter that hands it on.
//
// 2. What is in a place is used by saying the place, there and then: `c.bag[0].count += 1`, `Debug.Log(c.name)`. No local is
//    ever a name for it, nor is a foreach's variable or an `out`: `x = c.bag[0]`, `foreach (var x in c.bag)` and
//    `c.by.TryGet(1, out var x)` keep it twice, whatever is done with `x`. Only a parameter is one, for as long as the call
//    runs. If what the function does meanwhile, or what it calls, comes to the same place by another way than that
//    parameter, and one of the two writes there, it's kept twice: `Pour(c.a, c.a)`, or `c.state.Update(c)` where that changes `c.state`.
//
// It's about places, and a place is a field of a type, whichever entity's or object's, or all that a list holds, whichever
// index: no two are told apart. And what is worked out first in a line, and used once the rest is (`c.bag` in
// `c.bag[Next(c)].count += 1`), has to be the same then: where `Next` changes `c.bag` it is kept twice.
//
// An object that goes from one place to another makes them one place, for all of the game: what is found of the one is found
// of the other. One of two places (`early ? c.a : c.b`) keeps both twice, unless both are made on the spot. Purr's own code,
// a package's, is gone through as the game's is, but for what never has an object of the game's: the lists in that are
// values. Whatever this file doesn't know is kept twice. The code is gone through until nothing new is found, however often
// that is: what is found is only ever added to.
//
// What is written beside a place kept twice says which rule it met:
//
//   kept      it went into a place, and stayed in the one it was in
//   after     it went into a place, and the local or the parameter that had it is mentioned after, or a second time there
//   named     a local, a foreach's variable or an `out` was given what is in a place
//   crossed   it was come to by two ways at once, and one of them writes
//   one of    it's one of two places, and nothing says which
//   unknown   something this file doesn't know has it
//
// It says "kept twice" of much that isn't. That costs the place its inline storage; a wrong "alone" is a wrong answer in a
// match, that nobody is told of. There were seventeen forms here once, each for something programs do with an object that
// is kept once all along, and a small rule after them by which a local was a name for a place until something might have made
// that untrue. Four reviews found programs they were wrong of, 25 kinds and then 13, that thousands of random ones hadn't. What
// is gone, and is kept twice now:
//
//   a name of any kind: `x = bag[i]; x.count++;`, `foreach (var x in bag) x.count++;`, `if (by.TryGet(k, out var x))`
//   put back where it came from: `x = bag[i]; x.n++; bag[i] = x;`
//   taken out: `x = bag[i]; bag.RemoveAt(i); a = x;`
//   a class that nothing changes once it's kept, which is a value then
//   an event only the match's looks hear
//   a call that gives a name back: `x = Find(bag);`
//   a local that goes on as the name of the place it was stored in: `a = x; x.Add(1);`
//   gone from one place to another: `b = a; a = c;`
//
// Don't add one for a test's sake. It has to be worth it in games, and to be seen to be right by reading it alone and
// beside every line above.
//
// Which files are of a language with objects they say themselves, on their last line, with the structs that are plain values
// in it (C#'s own structs and its tuples; GDScript and TypeScript have none):
//
//     // plain values: Row,Cell
//
// Their lists, maps and other structs are objects, every one, and every copy the language makes has to be written as one:
// `mut var sorted = c.units.Copy();`, as `sorted` is `c.units` itself without. In the other files of the game a list
// is a value, as Purr has it. A game no file of which says anything is taken for one of objects, for the tests.
//
// `purrc --sharing <file>` writes what it found, and no game.

// What the pass is asked for: where to write, and more structs that are plain values, by name with commas between them
typedef struct sharing_options {
    const char *out;
    const char *values;
} sharing_options;

// Goes through a game that's checked, and leaves what it found in `prog->found`
void settle_sharing(program *prog);

// What it found, to compile the game by.
//
// It's asked by names and by where things are written, so the game may have been parsed and checked again since. `code`
// is the function, system or method a line is in, a generic's own instance; `at` is that of the statement or the
// expression. Purr's own code isn't gone through: of its locals this says SHARING_PLAIN, and they are the values they
// always were. The answers hold together only: a place that isn't kept twice is right for as long as every local is
// compiled as what this says it is, and nothing else decides that a second time.
//
// Which places. A place that's kept twice is so in all the game. An object goes from one that is to one that isn't only by
// a copy (`.Copy()`, SHARING_COPY), and the other way only where nothing else has it: the store takes it in at that line.
// Two lists one of which went to the other's place keep what's in them the same way.
//
// What a local is. It has an object itself, or it's given one that another place has too, which is kept twice then. What a
// function's parameter is handed is the same for all its calls.
typedef struct sharing_found sharing_found;

typedef enum sharing_is {
    SHARING_PLAIN,  // Nothing with an object in it, or Purr's own code
    // It has the object itself, and nothing else does: what the line makes, or a call gives that has kept it nowhere
    SHARING_OWN,
    // A name for the place the line says. No local is one (sharing_follows)
    SHARING_NAME,
    // What the line says is in a place that is kept twice, or it's a plain value with such objects in it
    SHARING_COPY,
} sharing_is;

// The first line that keeps an object twice there. `at` is of the sources as they were then, or no line
typedef struct sharing_why {
    loc at;
    const char *form; // As `purrc --sharing` writes it
} sharing_why;

// Whether no object is kept twice. Then there's no store to compile
bool sharing_none(const sharing_found *found);

// Whether a field keeps its objects twice, and why; NULL where it doesn't. `depth` 0 is the object in the field, 1 those in
// the list or the map there, and so on
const sharing_why *sharing_field(const sharing_found *found, const decl *owner, const field *f, int depth);

// ...a local, of an object it has itself
const sharing_why *sharing_local(const sharing_found *found, const decl *code, const stmt *local, int depth);

// ...a parameter, whatever a call hands it: an object with one name before the call has two after the function's own lines
// (`c.chest.Add(it); return it;`), so what's made for the call goes into the store there.
// `index` is -1 for what the function gives, and the number of parameters for a method's own value
const sharing_why *sharing_param(const sharing_found *found, const decl *code, int index, int depth);

// ...a constant, an asset's value, and a field of the data's rows
const sharing_why *sharing_fixed(const sharing_found *found, const decl *constant, int depth);
const sharing_why *sharing_data(const sharing_found *found, const field *f, int depth);

// What `local` is from the line at `at` on: its declaration (a foreach, an `out var` and an `is var` are theirs), an
// assignment to it, or the argument where it's one `out` already declared
sharing_is sharing_binds(const sharing_found *found, const decl *code, const stmt *local, loc at);

// Whether a local has to be a name for the place it was given (SHARING_NAME). None is: it's false of all
bool sharing_follows(const sharing_found *found, const decl *code, const stmt *local);

// Whether the function changes nothing by what it's handed there, `index` being the number of parameters for a method's own
// value: a call that hands a copy of what a place has puts nothing back then. False where it isn't known
bool sharing_only_reads(const sharing_found *found, const decl *code, int index);
