#pragma once

#include "ast.h"

// A row's own tests before its reads of other entities.
//
//     if (!world.Has<Health>(turret.target) || turret.cooldown > 0) return;
//     if (world.Get<Health>(turret.target).hp > 0 && turret.cooldown <= 0) { ... }
//
// A read through the World finds an entity anywhere in memory, and one of what the system also writes puts the whole
// statement off to the tasks' log. A turret that isn't about to fire needs neither, and `cooldown`, which its row has at
// hand, says so. So `cooldown` is asked first, by a statement of its own, wherever it was written:
//
//     if (turret.cooldown > 0) return;
//     if (!world.Has<Health>(turret.target)) return;
//
// And whether an entity is there is asked before what it holds, which is what puts a statement off. What is moved can't
// fail and no part changes what another finds, so the order can't be told. A front end writes the parts in the
// developer's order and never needs to do this itself.

// Changes the tree in place, once (program.tests_ordered). Returns how many conditions it ordered.
int order_own_tests(program *prog);
