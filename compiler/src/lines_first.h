#pragma once

#include "ast.h"

// A front end's own lines, before the line they stand in.
//
//     hp -= purr_value { mut int count = 0; foreach (var u in units) { count += 1; } return count; };
//
// A front end writes a query's lines where the query stands and never asks what the line works out before it. Where that
// can't be told from running them first, they are statements like any other:
//
//     mut int count = 0;
//     foreach (var u in units) { count += 1; }
//     hp -= count;
//
// so everything that looks for loops in statements finds them: a loop whose rows can go at once, a read of one field, a
// system that writes in place. The lines stay where they are where the line may not come to them (`a && ...`), where
// what it works out first does something, and where they change what it has read by then.

// Changes the tree in place, once each function's effects are known and which ones are pure (infer_purity).
void lines_first(program *prog);
