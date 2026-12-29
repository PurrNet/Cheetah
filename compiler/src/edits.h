#pragma once

#include "ast.h"

// Neighbouring Edits of one entity's component.
//
//     world.Edit<Health>(hunter.target, target) { target.hp -= 1; }
//     world.Edit<Health>(hunter.target, target) { target.hits += 1; }
//
// Every front end writes a line of the developer's that changes another entity as an Edit of its own, in the order of
// the lines, which is always right. Each finds the entity, takes its component's lanes and puts back those that differ,
// so six lines in a row cost seven times what one Edit of the six does. Here such neighbours become one Edit, whose
// block runs theirs in turn, where nothing can tell the difference. What can't be told stays as it's written: that is
// right too, only slower, so a front end never joins them itself. An Edit that is all a loop does goes around the loop
// the same way.

// Changes the tree in place, once (program.edits_merged). Returns how many Edits it took into the one before them.
int merge_edits(program *prog);

// And a test of the component an Edit changes, of an entity known to have it, goes into the Edit: the entity is found once.
//
//     if (!world.Has<Health>(hunter.target)) return;
//     if (world.Get<Health>(hunter.target).hp <= 0) return;
//     world.Edit<Health>(hunter.target, target) { target.hp -= 1; }
//
// After order_own_tests (own_tests.h), which writes a condition's parts apart so. Returns how many it put in.
int merge_edit_tests(program *prog);
