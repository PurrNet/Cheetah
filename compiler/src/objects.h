#pragma once

#include "ast.h"

// Lists, maps and the instances of classes as the objects they are in C#, GDScript and TypeScript (objects_check.inc).
//
// Which types' objects are in a store is found by compiling the game once, with all of them plain values (mentions.h). Where
// some are, it's compiled again, and each place of one of those types keeps an object's number. Every other place keeps the
// plain value it always did.

// program.objects: every object is a value; every one is in a store (for comparisons); those of program.stored_types are; or
// which are is to be found, and the game compiled again where some are
enum { OBJECTS_VALUES, OBJECTS_STORED, OBJECTS_TYPES, OBJECTS_PROVED };

// Whether each of the match's objects says which one it is, alike on every machine (decl.key_field): in a match that hides
// things from players, where a player's machine has some of them alone, at other numbers
static inline bool objects_keyed(const program *prog) { return prog->uses_shared && prog->visibility_state; }

// ...or those of some types: the ones this machine's state may keep one of (decl.lent). What makes an object says which it is, as
// it does of an entity, so one that a tick makes again as it's played again is the same one, and one that another line makes, or
// another player's part of it, isn't
static inline bool objects_caused(const program *prog) { return objects_keyed(prog) || prog->objects_lent; }

// Whether field `i` of `d`, a struct whose objects are in a store, is one the store keeps for itself
static inline bool store_field(const decl *d, const int i) { return i + 1 == d->key_field; }

// Whether the places of `t`, a list, a map, an array or a class of the game's, keep objects
bool object_stored(const program *prog, type t);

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
bool object_plain_list(const program *prog, type t);

// The structs that are plain values in the language a file was written in, which its front end says on the file's last
// line, `// plain values: Row,Cell`, and `length` is then what's before it; NULL where it says nothing, and the file is
// Purr
const char *objects_said(const char *text, size_t *length);
