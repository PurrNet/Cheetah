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
    int kind;         // OBJECT_SHARED, OBJECT_AS_RECEIVER, or a group's number, from 1 to OBJECT_GROUPS
} object_mark;

typedef struct object_marks {
    VEC(object_mark) places;
    VEC(const char *) types; // Every place of these types, as they're written: for comparisons (purrc --objects-marks)
} object_marks;

// Puts them in the order object_marked looks them up in. Each place is there once
void object_marks_sort(object_marks *marks);

// Whether the place written at `at` is one of them, and which kind
bool object_marked(const object_marks *marks, loc at, int *kind);

// The marks a file lists, for comparisons: `<path>\t<line>\t<column>\t<kind>` or `type\t<name>`, a line each. NULL with
// the error said where it can't be read
object_marks *object_marks_read(const char *path);
