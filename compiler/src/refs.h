#pragma once

#include "ast.h"

// A front end's `purr_ref`: another name of a place, to read.
//
//     void Heal(purr_ref int by) given (mut Hero self) { self.hp += by; self.hp += by; }     Heal(self.hp);
//     purr_ref Item best = self.items[i];
//     foreach (purr_ref var item in self.items) { ... }
//     Item Best(Backpack self) purr_ref { return self.items[self.best]; }
//
// C++'s const T& and C#'s in: what is read by it is what's in the place by then, whoever changed it meanwhile. Nearly
// always nothing did, and then it's a copy, as any parameter and local of Purr's is. Which it is, is settled here, once
// what every function changes is known: where the name can be read after the place changed, a parameter is handed the place
// itself, as a `mut` one is, and a local's or a loop's name becomes the place, whose indexes are worked out where it was
// named. After this none is another name but such a parameter. What a function gives is always a copy, so a name of that
// which is read after a change is an error.
void settle_refs(program *prog);
