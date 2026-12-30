#pragma once

#include "ast.h"

// Code that may never end, which a development build watches as it runs (purr/endless.h).

// Marks the functions and methods that can come back to themselves through what they call (decl.comes_back)
void find_coming_back(const program *prog);

// Whether a for ends whatever its body does: it counts an int up or down by 1 to a bound, and nothing in it changes either.
// `still`: whether the loop keeps a list as long as it is, for a bound that is its count
typedef bool list_still(const expr *list, const void *with);
bool loop_ends(const stmt *s, list_still *still, const void *with);
