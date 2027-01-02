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
// `List<Unit>`, `List<int>`, `Map<int, Unit>` for itself, stays plain if every expression of it in the game is one of these:
//
//   1. It's made there: `Unit { ... }`, `[a, b]`, `[k: v]`, null, `default`, a new grid. Nothing else has it yet, and
//      whatever has it then is an expression of its own. What a function gives isn't made there, but for a list by 5.
//   2. It's a step of a path that starts at a component or a singleton, which goes on to something in it or gives it another
//      object: `c.units[i].hp += 1`, `c.best.mods[0]`, `c.best = Unit { ... };`. Or it's the list or the map a path leads
//      to, and one of these is called on it: Add, Insert, Remove, RemoveAt, Clear, Resize, Contains, IndexOf, Has, Get,
//      TryGet. A path can go through an object of a type that is in the store: there's a number there.
//   3. And while a statement with such a path runs, none of the game's code does, and nothing changes but by the statement's
//      own last step. Which expressions are known to do neither is a list in mentions.c (`runs`): what isn't on it,
//      a call of the game's, a look at something just spawned, an `await`, `c.units.Remove(x)` or `i++` in the middle, an
//      `out` into something the game has, puts each type the statement's paths go through in the store.
//   4. It's a list or a map in `x = x.Copy();`: a plain value has no other name to part from, and the checker leaves the line out.
//   5. It's a list, a map or a set that a local has, `List<int> near = [];`, and it's given another one made there, `near = [];`,
//      or it's a step to something in it, `near[i].hp += 1`, or one of the calls of 2 is made on it, or Sort: one that changes it
//      as a line of its own or an `if`'s condition. Or a foreach goes over it, whose block doesn't change it, or it's what the
//      function returns. So no other place ever has it: not another local, a field, a list, a parameter, a lambda. Nothing that
//      runs in the middle of a line can change it, so 3 isn't asked of it. A name of it in a lambda, in a Sort's comparison, in
//      an Edit, in an async function, as an `out`, or of a place in it that's handed on to be changed doesn't count, nor does
//      one in a block that stands in the middle of a line and changes it.
//      And what a function of the game gives is made there then: each `return` in it is an expression too, of one made there
//      or of a local's own, or it puts the type in the store.
//   6. It's the list, the map or the set a path leads to, and a foreach goes over it, `foreach (var u in c.units)`, whose block
//      leaves every list the game has as it is. It may give a local a value, change a local's own list (5), and set what has no
//      object in it, a number, a text, a position, in a component or in an object: `c.total += 1`, `u.hp -= 1`. And it may
//      call pure functions, where the path goes through no other object. All else in it puts the type in the store, as does a
//      foreach in async code: a call that can change something, another list for a field, `c.seen.Add(u)`, World.Set. What the
//      foreach calls each item, `u`, is a local, and puts the items' own type there where they're objects.
//
// All else puts the type in the store: another local, a parameter, what a function gives, any other foreach, a comparison with
// null, `.Copy()`, a path from a constant, a data row, an event, an input or a local, and whatever this doesn't know. So does
// `.Copy()` with the objects in what it copies, and a copy of a plain value or a component with those in that. A function or
// a method that can't change the component it's given has a copy too. That one doesn't count if the call is all that runs in
// its statement, by 3, and the function can't change the component by another way: a `mut World`, a second parameter, a block
// of its caller's, a look at something just spawned, or by going on after the call, as an `async` one does.
//
// Two objects of a class that are compared, `a == b`, and a list that is searched for one, by Contains, IndexOf or Remove, put
// the class in the store as well: those languages ask whether it's the same object, which only its number says.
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
// 31 games and 45 real projects, letting any one more kind of mention be took no game out of the store. 5 and 6 are here for
// time: lists that a function fills and goes over are most of those a game makes, and making one in the store took three times
// as long; and where such a function goes over a list of a component's, of the same type, all of those are in the store too,
// which took a script of a few such four times as long. Neither follows an object: 5 is asked of a local's every mention,
// wherever that is, and 6 of all that a loop does. objects_own_random.mjs has each way to give one a second name.
//
// Whose `=` it is
//
// A file's own language says what `=` means in it, and what giving something to a function does. In C#, GDScript and
// TypeScript both share an object. In Purr's own files, a game's or a package's, they copy it, all of it. Which files are of a
// language with objects they say themselves, on their last line, with the structs that are plain values in it (C#'s own
// structs and its tuples; GDScript and TypeScript have none), each by a name that means it in that file:
//
//     // plain values: Row,Combat.Cell,List<Heard>
//
// Their lists, maps and other structs are objects, every one, and each copy the language makes has to be written as one:
// `sorted = c.units.Copy();`. Any other file is one of values, and its code isn't gone through: nothing in it shares. So a
// package's `void Twin(mut C c) { c.b = c.a; }` leaves c two objects, whoever calls it and whatever language the class is of.
//
// Where the two meet: whatever goes from a file of objects into a function of a file of values, or back, is a copy of the
// whole object, with all that's in it, in both directions: an argument, what the function gives, a component it reads. A
// `mut` component or parameter is the thing itself. So a package's `int Read(C c, mut C other) { other.a.Add(1); return
// c.a.count; }`, called as `Read(c, c)`, gives the count from before, as it does with no store. That asks two things of the
// store, for the types in it: those copies, and that the `=` of a file of values copies the whole object, or is refused with
// an error that says so. A package's component is copied like any other in a file of objects.

typedef enum mention {
    M_USED,   // An expression has it that isn't on the list
    M_COPIED, // It's in something that is copied, `c.units.Copy()`
    M_HANDED, // It's in a component that is copied for a function or a method
    M_CALL,   // Something runs in the middle of a statement with a path through it
    M_COUNT,
} mention;

typedef struct stored_type {
    const decl *decl;
    const char *name; // As type_name writes it
    loc at;           // The first line that puts it in the store
    unsigned ways;    // A bit for each mention that does
} stored_type;

// Some nodes of the tree, by their address or a mark of them
typedef struct address_set {
    const void **at;
    int count, room;
} address_set;

// The types in the store, in the order they were found
typedef struct stored_types {
    VEC(stored_type) types;
    VEC(const decl *) plain; // What the files say is a plain value
    bool *says;              // Which files are of a language with objects
    address_set seen;        // Under --sharing: every expression it went to
} stored_types;

// purrc --sharing <file> writes them, a line each: the type, the line that puts it there and each kind of mention that
// does. `values`: more structs that are plain values, by whole names with commas between them. It writes the game's C too,
// and stops at an expression in that which this never went to
typedef struct sharing_options {
    const char *out;
    const char *values;
} sharing_options;

// Goes through a game that's checked, and leaves what it found in `prog->stored`
void settle_mentions(program *prog);

// The generator is about to write `e`, under --sharing: it's an error of purrc's if this never went to it, as whatever it does
// with an object was never looked at. A review found an input's Sample left out that way, which no test of the list can show
void check_mentioned(const program *prog, const expr *e);
// ...and before the first of them: it goes through the game once more, as the C is written from it, with what was made since
void mention_all(program *prog);

// Whether the objects of type `t`, or of the T of a `T?`, are in the store. It's asked by name, so the game may have been
// parsed and checked again since. Of a type that is no object it's false
bool type_stored(const stored_types *found, type t);
