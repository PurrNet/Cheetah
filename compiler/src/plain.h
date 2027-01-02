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
// (field.plain_left). With `lists`, every one has: what's given has each list that can be in itself once, and where it's in
// itself, or there again, which of them it is (purr_packet_hold). An object that can be in itself with no list between
// (`class Node { Node next; }`) is a list of none or one wherever there is such: of none where the place has no object
void plain_settle(program *prog, bool engine, bool lists);

// The one of `d` that has the functions of its plain value: a component's, for the same one on this machine alone
static inline const decl *plain_owner(const decl *d) { return d->placement_of ? d->placement_of : d; }

// `d` as another program has it
static inline const decl *plain_decl(const decl *d) { return d->plain ? d->plain : d; }
type plain_type(type t);

// What another program has for a place of an object that can be in itself (decl.plain_one), or NULL for another type: for
// `Node` and for `Node?`. The list it has is as long as an array of one says, which tells it from a list (purr_embed_shape.count)
const decl *plain_one(type t);
static inline bool plain_is_one(const type t) { return t.kind == TY_LIST && t.decl->array_length == 1; }

// Whether that's another type than the match's own
static inline bool plain_differs(const type t) { return t.decl && (t.decl->is_object || t.decl->plain); }
