#pragma once

#include "ast.h"

// In a match that hides state, a player's machine is told the waits of the objects it sees.
// What a waiting task holds is in no component, so nothing says who may see it. This says where each value it
// holds can come from, worked out from the code, and which of them it reads again once it goes on.

// Where a value comes from, of what some player's world may lack. None of it: every player may have the value
typedef struct value_from {
    comp_mask own; // Hidden components of the entity the code runs for: who sees those may have it
    bool row;      // An entity that may be hidden whole: which ones there are, and what all who see one see of it
    bool other;    // Anything else some player may lack: another entity's hidden component, a player's input
    bool args;     // (While a function's code is gone through: what its caller hands it)
} value_from;

typedef struct wait_values wait_values;

// Of all the match's code, once every body is checked. NULL in a match that hides nothing
wait_values *wait_values_of(const program *prog);

// What a variable of an async function or handler can hold: a local's S_VAR or foreach, or a parameter
value_from wait_value_variable(const wait_values *values, const void *variable);
// What the event an async handler heard can hold
value_from wait_value_event(const wait_values *values, const decl *event);
// What anything the statement works out itself can hold, the statements inside it apart
value_from wait_value_within(const wait_values *values, const stmt *s);
// What the number of seconds or ticks an await waits for can come from, or the handle of the task it waits for
value_from wait_value_amount(const wait_values *values, const expr *await);
// What an async function gives back can come from, to whoever sees the entity it ran for
value_from wait_value_result(const wait_values *values, const decl *fn);
// Whether the task can read `variable` (as above) after `await` before it's given another value. True where this
// doesn't know the await or its code
bool wait_value_read(const wait_values *values, const expr *await, const void *variable);
