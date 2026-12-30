#pragma once

#include "ast.h"

// Which places keep objects nobody else keeps.
//
// In C#, GDScript and TypeScript a list, a map or an instance of a class is an object: storing it a second time gives it
// a second name, and a change through one shows through the other. Purr's own are values, which a field holds inline.
// The two are the same thing for as long as no object is kept in two places, and that is what this pass proves, a place
// at a time: a place is a field of a component, a struct, an event..., or what a list or a map in one holds.
//
// One rule. A place keeps its object alone if everything ever put into it is an object that nothing else has:
//
//  - made on the spot: `[1, 2]`, `Item { ... }`, what a call gives, as what a function gives is held to this rule too;
//  - or handed on by a local or a parameter that nothing uses after, on any way through the code, a loop's next round
//    among them. For a parameter, what the calls hand there has to be such an object again.
//
// and if no name for what is in it is used once that may be untrue. A local that is given `bag[i]`, and a parameter, is a
// name: it can be read and changed. It ends with the first of these, and used after that it makes the place kept twice:
//
//  - something is put into that place, or taken out of it, or out of what that is in: `bag[0] = x`, any Insert, RemoveAt or
//    Sort of `bag`, `c.bag = []`, by this code or by what it calls. A place is a field of a type, whichever entity's or
//    object's, and all of a list, whichever index: no two are told apart;
//  - the code waits, or runs code that isn't known;
//  - the object it is in was stored, or is no more.
//
// What is only read, a plain value with objects in it or what a call hands to be read, is as it was then: read after what
// is in it changed, it makes the place kept twice too, as does a change through it. And a name for one of two places can
// only be read, and that before either changes, as nothing says which it is: `early ? a : b`, and as well a local that is
// aimed again on some way to where it's used: `x = a; if (early) x = b;`, `x = y; y = b;` in a loop, `x = null;` before.
//
// After an `if`, a `switch`, a loop, what holds is all that holds after any way through it. An object that goes from one
// place to another makes them one place, for all of the game: what is found of the one is found of the other. A function's
// parameters are places like any. Purr's own code, a package's, is gone through as the game's is, but for what never has
// an object of the game's: the lists in that are values. Whatever this file doesn't know is kept twice.
// The code is gone through until nothing new is found, however often that is: what is found is only ever added to.
//
// It says "kept twice" of much that isn't. That costs the place its inline storage; a wrong "alone" is a wrong answer in a
// match, that nobody is told of. There were seventeen forms here once, each for something programs do with an object that
// is kept once all along. Three reviews found programs they were wrong of, 25 the last of them, that thousands of random
// ones hadn't, and hardly a game needed them: of 31 games 8 have objects at all, and 1 has a place kept twice, with the forms
// and without. What is gone, and how many of the 1,257 places in 1,059 programs were kept twice for want of it alone (38 were
// with all of them, and 182 are by this rule):
//
//   put back where it came from: `x = bag[i]; x.n++; bag[i] = x;`                                     43
//   taken out: `x = bag[i]; bag.RemoveAt(i); a = x;`                                                  15
//   a class that nothing changes once it's kept, which is a value then                                12
//   an event only the match's looks hear                                                              12
//   a call that gives a name back: `x = Find(bag);`                                                    6
//   a local that goes on as the name of the place it was stored in: `a = x; x.Add(1);`                 4
//   gone from one place to another: `b = a; a = c;`                                                    1
//   a copy of what a call gave, and RemoveAll, which moves down those that stay                    1 each
//   a list of one's own with what another has, and one made from what it takes the place of        0 each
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
// `mut var sorted = c.units.Copy();`, as `sorted` is a name for `c.units` without. In the other files of the game a list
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
// What a local is. A name is never one for a place kept twice on one way through the code and for one that isn't on
// another, and what a function's parameter is handed is the same for all its calls.
typedef struct sharing_found sharing_found;

typedef enum sharing_is {
    SHARING_PLAIN,  // Nothing with an object in it, or Purr's own code
    // It has the object itself, and nothing else does: what the line makes, or a call gives that has kept it nowhere
    SHARING_OWN,
    // It's the own name of the place the line says (`bag[i]`, `row.items`), or of what the local there is or has. That is a
    // chain: what it starts at (a component, a parameter, an object some local has itself), then each field and each
    // index AS IT WAS ON THAT LINE (`i` may change after). It isn't the memory that was there: a list on the way may
    // grow. Where nothing is there on that line, a key the map hasn't, it's a default object of its own. A foreach's
    // variable is one of the element, a map's TryGet one of what's under the key
    SHARING_NAME,
    // The object as it is on this line, for reading: a plain value with objects in it, or one of two places
    SHARING_COPY,
} sharing_is;

// The first line that keeps an object twice there. `at` is of the sources as they were then, or no line
typedef struct sharing_why {
    loc at;
    const char *form; // As `purrc --sharing` writes it
} sharing_why;

// Whether no object is kept twice. Then there's no store to compile, and only the locals that follow a place are new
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

// Whether a local has to be the name for a place it is at some line (SHARING_NAME): something is changed through it, or it's
// read after what it names was changed another way. Where not, a plain copy made on the line it's bound on says the same.
// Where it's used just one of its lines can have said what it is, on every way there, and that line says one place; or none
// has, and it has an object itself. So whoever compiles the game needs no more than which line comes before which. What is
// left to find out there is whether that place can be written, and whether it can be so at that line: one that can't be is
// for the store too, and of that this says nothing.
// A local that has an object itself puts it where a line stores it, and isn't used after
bool sharing_follows(const sharing_found *found, const decl *code, const stmt *local);

// Whether the function changes nothing by what it's handed there, `index` being the number of parameters for a method's own
// value: a call that hands a copy of what a place has puts nothing back then, as the function may have changed the place by
// another way. (An element changed both ways is kept twice. A field changed so isn't, and is changed where it is, by
// either: `state.Update(this)`.) False where it isn't known
bool sharing_only_reads(const sharing_found *found, const decl *code, int index);
