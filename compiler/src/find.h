#pragma once

#include "ast.h"

// Whether a test holds of an expression or of anything in it, or of any in a statement or in what is in it: the first
// such expression, or NULL. What's in a call's block, a lambda, a sort's comparison and what an `out` or an `is` declares
// is in the call.
typedef bool find_test(const expr *e, const void *with);
const expr *find_in_expr(const expr *e, find_test *test, const void *with);
const expr *find_in_stmt(const stmt *s, find_test *test, const void *with);

// Goes through all of it the same way: each expression and each statement, itself first and then what's in it
typedef struct each_in {
    void (*expr)(const expr *e, void *with);
    void (*stmt)(const stmt *s, void *with);
    void *with;
    bool line; // Only what's of the line itself: the ones in a call's block are lines of their own
} each_in;
void each_in_expr(const expr *e, const each_in *each);
void each_in_stmt(const stmt *s, const each_in *each);
// ...or only what's right in it, for a walk of one's own
void each_part_of_expr(const expr *e, const each_in *each);
void each_part_of_stmt(const stmt *s, const each_in *each);

// An expression of its own that says what `e` does. What only a line of code has, a block or a local it declares, is the same one
expr *copied_expr(const expr *e);

// Whether what the call `e` wrote as its argument `i` is one of `e->args` too, as the checker settled them (expr.settled).
// Code that goes through both `args` and `written` goes through such a one once: calls in calls, 24 deep, took 13 seconds
// when each level went through its own twice
bool written_in_args(const expr *e, int i);
// ...and whether the function that `f(1)` calls, where f is a value, is the first of them
bool receiver_in_args(const expr *e);
