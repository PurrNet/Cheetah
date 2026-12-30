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
//     read is handed as a value, a list's elements with it: used after another name changed what is used, or what it's in was
//     replaced, that counts as kept twice.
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
// another. So a local that one line gives what's in a place kept twice has the store's number on all of its lines, whatever
// sharing_is says: that is how it is where the object isn't in the store. The same of what a call hands a function, for
// that call.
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
    // The object as it is on this line, for reading: what a call gave, what's in a copy of a component or a plain
    // value, or one of a class nothing changes
    SHARING_COPY,
    // The one or the other, as the value goes: `a ?? Item { }`. Where it's a place, its name; where it's made, its own
    SHARING_EITHER,
} sharing_is;

// What a line does to a local or a parameter besides, in the order it happens. The value and what the target is in are
// worked out before any of it. Only of those that follow (sharing_follows): any other is a plain copy all along
typedef enum sharing_turn_kind {
    // Before the line puts something else there, or takes out what's there: the object of the place it names moves into
    // the local, which has it itself from here on. No other name for it is used after
    SHARING_TAKES,
    // The object the local has itself moves to where the line puts it, and it's a name for that place from here on. Only
    // where that is what the line puts: not where the local is a name by then, by another way through the code, nor where
    // it's the other one of `early ? x : y`
    SHARING_PUTS,
    // It's a name for what the line moves, or for something in that: its chain starts from the new place now. Only where it
    // is, as above: a name for one of two may be the other's
    SHARING_GOES,
} sharing_turn_kind;

typedef struct sharing_turn {
    sharing_turn_kind kind;
    loc local; // Where the local or the parameter is declared
    str name;  // `this` for a method's own value, which has no declaration
} sharing_turn;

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

// Whether a local has to be the name for a place it is at some line (SHARING_NAME, SHARING_EITHER, or after a turn):
// something is changed through it, it's read after what it names was changed another way, or what it was goes to a second
// place. Where not, a plain copy made on the line it's bound on says the same, and one that is no name at all needs none.
// It's true where the proof can't tell
bool sharing_follows(const sharing_found *found, const decl *code, const stmt *local);

// ...and a parameter, by its index as sharing_param has it: `c.bag.Add(it); it.n += 1;`. Each one with a turn does
bool sharing_param_follows(const sharing_found *found, const decl *code, int index);

// Whether the function changes nothing by what it's handed there, `index` being the number of parameters for a method's own
// value: a call that hands a copy of what a place has puts nothing back then, as the function may have changed the place by
// another way. (An element changed both ways is kept twice. A field changed so isn't, and is changed where it is, by
// either: `state.Update(this)`.) False where it isn't known
bool sharing_only_reads(const sharing_found *found, const decl *code, int index);

// What the assignment or the call at `at` does to locals and parameters, or NULL with a count of 0
const sharing_turn *sharing_turns(const sharing_found *found, const decl *code, loc at, int *count);
