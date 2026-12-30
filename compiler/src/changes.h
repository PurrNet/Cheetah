#pragma once

#include "ast.h"

// What code changes, for a pass that makes two reads one (repeats.c): it needs to know whether anything between the two
// can change what the read gives.
//
// It's a whitelist. What isn't known to change nothing, or one place alone, is said to change anything: a construct
// added to the language later is that until it's listed here.

typedef struct change {
    bool anything;     // Any value the code can reach
    const decl *of;    // Or a component or singleton, whoever's: two names can be one entity's
    const decl *object; // Or an object of this type, whichever: other names can be the same one's
    const field *in;   // ...and its field that was written, or was written in: NULL for the whole of it
    const stmt *local; // Or a local
    const struct param *param; // `anything`: what a caller handed the code to change, by this parameter
} change;

typedef void change_seen(const change *c, void *with);

// What an expression or a statement changes itself, not what the ones in it do
void changes_of_expr(const expr *e, change_seen *seen, void *with);
void changes_of_stmt(const stmt *s, change_seen *seen, void *with);

// ...and with all that's in it, a call's block among it
void changes_in_expr(const expr *e, change_seen *seen, void *with);
void changes_in_stmt(const stmt *s, change_seen *seen, void *with);

// Whether a change can be to something an expression reads, one pure_followed_expr (purity.h) lets
bool change_meets(const change *c, const expr *e);
