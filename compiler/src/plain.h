#pragma once

#include "ast.h"

// What another program is given of the match's objects.
//
// Where an object is in two places, a place that has it keeps its number in the match's store (objects.h). That number
// says nothing to the program that runs the game (purr/embed_game.h) or to an inspector, so what they're given is the
// value the place was declared with: `List<Row> rows` is a list of rows there too, each with its fields as they are now,
// whichever other places have the same rows. They read it as they read any list, and can't tell.
//
// So a component, a singleton, an event or a struct that holds such a place somewhere has another type there: the same
// fields by the same names, with values in the objects' places (decl.plain). A type with none in it is its own.

// Makes them (program.plains), of what the game keeps in its match and sends. An object that can come to hold itself has
// no value that says it whole: for an `engine` that's said where the field is, and an inspector shows the others
// (field.plain_left)
void plain_settle(program *prog, bool engine);

// `d` as another program has it
static inline const decl *plain_decl(const decl *d) { return d->plain ? d->plain : d; }
type plain_type(type t);

// Whether that's another type than the match's own
static inline bool plain_differs(const type t) { return t.decl && (t.decl->is_object || t.decl->plain); }
