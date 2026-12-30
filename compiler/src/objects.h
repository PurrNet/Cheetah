#pragma once

#include "ast.h"

// Which written places keep objects that are really in two places at once: what the proof finds (sharing.h) and the checker
// reads as it compiles the game again (objects_check.inc). A place that isn't here keeps the plain value it always did.
//
// A place is where its type is written: a field's, a parameter's, a local's, what a list holds (`Row` in `List<Row>`). An
// array is written at its length. A `var`, which has no type written, is its name.
//
// A function's parameters, what it gives and its locals can go with what a call hands it. Those have a group: a number of
// the function's own, the same for places one object goes through. A call that hands such a place an object that is in
// two places runs a version of the function in which every place of the group keeps objects. The others run the one there
// is, on plain values. Places of a method that go with the object it's called on are OBJECT_AS_RECEIVER.
enum { OBJECT_SHARED = -1, OBJECT_AS_RECEIVER = 0, OBJECT_GROUPS = 63 };

typedef struct object_mark {
    const char *path; // The file's, as its source has it
    int line;
    int col;
    int part;         // 0 for the type written there. For one the text only names, `var` or an alias: which part of it (object_part)
    int kind;         // OBJECT_SHARED, OBJECT_AS_RECEIVER, or a group's number, from 1 to OBJECT_GROUPS
} object_mark;

typedef struct object_marks {
    VEC(object_mark) places;
    VEC(const char *) types; // Every place of these types, as they're written: for comparisons (purrc --objects-marks)
} object_marks;

// A list's elements, a map's values and a struct's type arguments, by number, of the part `part`
static inline int object_part(const int part, const int inner) { return part * 5 + 1 + inner; }

// program.objects: every object is a value; every one that can be is in a store (for comparisons); those are whose places
// are marked (program.marks); or that's to be found out, and the game compiled again where some are
enum { OBJECTS_VALUES, OBJECTS_STORED, OBJECTS_MARKED, OBJECTS_PROVED };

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

// Puts them in the order object_marked looks them up in. Each place is there once
void object_marks_sort(object_marks *marks);

// Whether the place written at `at` is one of them, and which kind
bool object_marked(const object_marks *marks, loc at, int part, int *kind);

// ...or whether some part of the type named there is
bool object_part_marked(const object_marks *marks, loc at);

// The marks a file lists, for comparisons: `<path>\t<line>\t<column>\t<kind>[\t<part>]` or `type\t<name>`, a line each. NULL
// with the error said where it can't be read
object_marks *object_marks_read(const char *path);

// Writes them as such a file, "-" for standard output
void object_marks_write(const object_marks *marks, const char *path);
