#pragma once

#include "ast.h"

// Locals that are names for places.
//
//     mut var row = bag.rows[i];
//     row.n += 1;                 // bag.rows[i] has it, in C#, GDScript and TypeScript
//
// In Purr `row` is a copy. Where the proof (sharing.h) says it has to follow the place, the game is compiled again with
// each use of it written as that place: `bag.rows[purr_in0].n += 1;`, where `purr_in0` is `i` as it was on the line that
// made it a name. So the object stays where it is, inline, and nothing is in a store for it.
//
// What a local is can change on the way: `row = Row { };` has an object of its own, and after `bag.rows.Add(row);` it's a
// name for the last of them. Which it is at each use is worked out here, both ways through an `if` and a loop's rounds
// among it. A local that is one thing by one way and another by the other, or whose place can't be said so, is refused
// here (names_refused): its place then keeps objects in the store (objects_flow.h), which costs, and says the same.

typedef struct name_step {
    str field; // `rows`, or empty for what's at an index or a key
    int temp;  // ...the temporary that has it as it was, by number
} name_step;

// `bag.rows[_]`: where it starts, and from there on
typedef struct name_path {
    const expr *root; // A name or `this`, as the first compile has it
    VEC(name_step) steps;
    int handle; // The temporary that has an object on the way, where the game compiled again keeps it in the store
} name_path;

typedef struct name_local {
    loc at; // Where it's declared: a statement, or a parameter's name
    str name;
    int param;     // Which parameter it is, or -1
    bool entry;    // A foreach's over a map: `name.value` is what's under its key
    bool own;      // It has an object of its own somewhere, so there's a variable
    const char *no; // Why it can't be written as its places, or NULL
    VEC(name_path) paths;
} name_local;

enum { NAME_NONE = 0, NAME_OWN = 1, NAME_MIXED = -1, NAME_PATHS = 2 }; // What a local is: those, or NAME_PATHS + a path's number

typedef struct name_use {
    loc at;
    int local;
    int is;
} name_use;

typedef enum name_act_kind {
    NAME_BINDS, // `x = bag.rows[i]`, a foreach's variable, `TryGet(k, out var x)`: a name from here on
    NAME_TAKES, // Before the line: the object of its place is the local's own from here on
    NAME_PUTS,  // `bag.rows.Add(x)`: its own object is there from here on
    NAME_GOES,  // It's a name for what the line moves, or for something in that
} name_act_kind;

typedef struct name_act {
    name_act_kind kind;
    loc at;         // The statement's
    stmt_kind of;
    int local;
    int path;       // The path it is a name by after, or before for NAME_TAKES
    int was;        // NAME_GOES: ...before
    int by;         // ...and the local whose object it's in, which the line puts there; or -1, where it is what the line moves
    bool late;      // NAME_TAKES: what the line puts there is worked out first
    loc call;       // NAME_BINDS by an `out` argument: the call's, or no line
} name_act;

typedef struct names_code {
    loc at;             // The function's, the system's...
    const char *args;   // An instance's type arguments, as text
    VEC(name_local) locals;
    VEC(name_use) uses;
    VEC(name_act) acts;
    VEC(type) temps;    // As the first compile has them
} names_code;

typedef struct names {
    VEC(names_code *) codes;
    bool any; // Some line makes one a name, so the game is to be compiled again
} names;

// The locals of `prog`, which is checked and proved (program.found), or NULL where none is a name that has to follow
names *names_find(program *prog);

// Whether the local or the parameter declared at `at` in `code` can't be written as its places
bool names_refused(const names *all, const decl *code, loc at, str name);

// Whether the local is one of them, somewhere
bool names_has(const names *all, const stmt *local);

// What was found of the code of `d`, of the program or of the same one parsed again; or NULL
const names_code *names_of(const names *all, const decl *d);

// `t`, a type of the program as it was compiled first, in `prog`. TY_ERROR where there's none
type name_type_again(const program *prog, type t);
