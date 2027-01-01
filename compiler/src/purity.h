#pragma once

#include "ast.h"

// Pure functions.
//
// A function or method is pure when its result comes from its arguments alone
// and running it leaves nothing changed: it takes nothing `mut` or `out`, sends,
// spawns and changes nothing, rolls nothing, reads no Time, Session, Devices or
// frame, starts no task, reaches no C, and calls only pure functions. Nothing
// is written for it: the checker works it out (decl.pure), and says why not
// (decl.impure_why, impure_at, impure_through).

// Works every function's and method's purity out, once all bodies are checked
// and what each one does is known through its calls (after mark_c_callers and
// the passes before it), and reports the `cached` functions that can't be.
void infer_purity(program *prog);

// Whether the rows of each [Rests] system go by nothing but their own components and what is above them
// (decl.rests_still), once what is above an entity is settled (check.c, settle_position_walks).
void infer_rests(program *prog);

// What's said of code that calls Task.Count (decl.acts_what, starts_what): it keeps its order among what starts and ends
// tasks, and changes nothing
#define COUNTS_TASKS "counts an entity's tasks"

// An error for each filter (`predict Name(...)`) that does more than read the match, itself or through what it calls.
void check_filters(const program *prog);

// Standalone calls, once attributes have been checked.
void check_native_entries(const program *prog);

// Whether an expression's value is the same wherever in `code`'s body it is
// worked out, while the names it reads are in scope: constants, read-only
// parameters and locals, fields and elements of those, arithmetic, and pure
// calls of them. Never one that reads what the code can change.
bool pure_stable_expr(const decl *code, const expr *e);

// Whether an expression is made only of names (of any kind, whatever changes them), what's in them, arithmetic, pure
// calls and looks: what can change its value is then a change of something it names or reads.
bool pure_followed_expr(const expr *e);

// Whether a call is of a pure function or method of the game's, one whose value can stand in for another call's with the
// same arguments.
bool pure_call(const expr *e);

// Whether a value is all in itself: a number, a vector, an enum, an entity, a player. Not text, a list or a struct.
bool pure_plain_value(type t);

// ...or of Math's or a numeric type's that works out a rotation or a matrix, tens of multiplications: Math.Mul(a, b), a * b
bool pure_turn(const expr *e);

// ...or does no more than read entities through a World: Get, Has, Exists, a Transform's place and what's above and
// under it, and a function that's pure but for such reads (decl.looks)
bool pure_look(const expr *e);

// Whether `e` is a name that's no variable: Math, a type, a namespace. And whether what's called on such a name only
// works a value out of its arguments: Math's, Path's, the numeric types' own (quaternion.AxisAngle).
bool names_no_value(const expr *e);
bool pure_owner_name(str name);

// Whether the code can change the world it reads while it runs
bool code_changes_world(const decl *code);

// Whether two expressions are the same code: they name the same things and do
// the same with them.
bool pure_same_expr(const expr *a, const expr *b);
// ...or name the same entity, whatever component each says it has: Entity<Enemy>(unit.target) is unit.target
bool pure_same_entity(const expr *a, const expr *b);

// A Sort's comparison by a key: `return a.hp < b.hp;`, whose two sides are the same pure code of one element each, or one
// that begins by such a key and goes on where two are equal.
typedef struct sort_by_key {
    const expr *key; // Of the comparison's first element, by the variables the block declares first, or NULL: none
    bool down;       // The greatest first
    bool ties;       // Elements of equal keys are the comparison's to order
} sort_by_key;

sort_by_key pure_sort_key(const expr *sort);

// Whether `e` reads `local`, through the variables the sort's block declares first
bool pure_sort_reads(const expr *sort, const expr *e, const stmt *local);

// One line for editors: "pure: its result comes from its arguments alone", or
// "not pure: it rolls with Random (line 12)". NULL for a declaration with no
// code of its own.
const char *purity_summary(const decl *d);
