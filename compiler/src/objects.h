#pragma once

#include "ast.h"

// Lists, maps and the instances of classes as the objects they are in C#, GDScript and TypeScript (objects_check.inc).
//
// In those languages a list, a map or an instance of a class is an object: storing it a second time gives it a second name, and
// a change through one shows through the other. So each is in a store, and what has one keeps its number (program.objects).
// Nothing is worked out of which ones a game shares: four outside reviews each found programs that a proof of that got wrong,
// which thousands of random ones hadn't, and a wrong answer there is one in a match, that nobody is told of. Only a constant
// that the game does nothing but read has none (constant_reads.h).
//
// Whose `=` it is
//
// A file's own language says what `=` means in it, and what giving something to a function does. In C#, GDScript and TypeScript
// both share an object. In Purr's own files, a game's or a package's, they copy it, all of it. Which files are of a language with
// objects they say themselves, on their last line, with the structs that are plain values in it (C#'s own structs and its tuples;
// GDScript and TypeScript have none), each by a name that means it in that file:
//
//     // plain values: Row,Combat.Cell,List<Heard>
//
// What a front end adds of its own, its helpers, is Purr's own code, and stands in the same file after the line
// `// plain code:`. From there on it's a file of values, with what it declares: a struct there is no object.
//
// Their lists, maps and other structs are objects, every one, and each copy the language makes has to be written as one:
// `sorted = c.units.Copy();`. Any other file is one of values: nothing in it shares. So a package's
// `void Twin(mut C c) { c.b = c.a; }` leaves c two objects, whoever calls it and whatever language the class is of.
//
// Where the two meet: whatever goes from a file of objects into a function of a file of values, or back, is a copy of the whole
// object, with all that's in it, in both directions: an argument, what the function gives, a component it reads. A `mut`
// component or parameter is the thing itself. So a package's `int Read(C c, mut C other) { other.a.Add(1); return c.a.count; }`,
// called as `Read(c, c)`, gives the count from before. A package's component is copied like any other in a file of objects.

// Whether each of the match's objects says which one it is, alike on every machine (decl.key_field): in a match that hides
// things from players, where a player's machine has some of them alone, at other numbers
static inline bool objects_keyed(const program *prog) { return prog->uses_shared && prog->visibility_state; }

// ...or those of some types: the ones this machine's state may keep one of (decl.lent). What makes an object says which it is, as
// it does of an entity, so one that a tick makes again as it's played again is the same one, and one that another line makes, or
// another player's part of it, isn't
static inline bool objects_caused(const program *prog) { return objects_keyed(prog) || prog->objects_lent; }

// Whether field `i` of `d`, a struct whose objects are in a store, is one the store keeps for itself
static inline bool store_field(const decl *d, const int i) { return i + 1 == d->key_field; }

// Whether the code `d` is this machine's own, or an input's, and none of the match's. (A worker has a match of its own, for its
// objects)
static inline bool local_side(const decl *d)
{
    return !d->is_worker && (d->is_local || d->is_view || d->listens || d->kind == DECL_INPUT || (d->is_async && d->task_side == TASK_LOCAL));
}

// ...and whether the state `d` is, a component say, or the local part of one
static inline bool local_state(const decl *d) { return d->is_local || d->part_of; }

// Whether the instances of the struct are objects in the language it's written in
bool object_class(const program *prog, const decl *d);

// Whether the code of `u` is of a language with objects: the game's own, and not a package's or Purr's
bool objects_unit(const program *prog, const unit *u);
bool objects_source(const program *prog, const source *src);

// Whether `t` is a list its language has as a plain value: who a C# event tells (`// plain values: List<PurrHeard>`)
bool object_plain_list(type t);

// ...or such a list, or a struct that is a plain value in its language
bool object_plain(type t);

// Once the files are read: what each of them says is a plain value (source.plain), noted at its declaration
void objects_plain(const program *prog);

// The structs that are plain values in the language a file was written in, which its front end says on the file's last
// line, `// plain values: Row,Cell`, and `length` is then what's before it; NULL where it says nothing, and the file is
// Purr
const char *objects_said(const char *text, size_t *length);

// The line `// plain code:` of such a file: what a front end writes after it, its own helpers, is Purr's own code, where a
// value is copied wherever it's put, as in a package. 0 where it has none
int objects_values_at(const char *text, size_t length);
