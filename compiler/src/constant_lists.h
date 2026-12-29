#pragma once

#include "ast.h"

// A component's big lists that are written out as numbers, as assets.
//
// A level's collision comes to the compiler as its text: Godot's and Unreal's bakes write a mesh's points and triangles
// in the scene's code, and so may a developer. Nothing in the match changes them, and every build has them, so they're
// the pack's: the match holds which list it is and not its elements, which aren't hashed page by page, copied with a
// world, or sent to who joins, and nothing builds them on the stack. Code that writes to such a field gets the match's
// own copy, as of any asset's list (purr_list_prepare), so what the program means is what it was. The lists of a struct
// that a data row holds are too: a baked nav mesh's.
//
void constant_lists_kept(program *prog);

// A `const List<T>` of more values than a constant can be read by, all numbers: makes it the pack's too, `k->asset`,
// so it's written once wherever it's read. False, and nothing done, for one that has something else in it.
bool constant_list_packed(decl *k, const expr *list);

// What a field is written with, where that's numbers: a number; `count` of them, a vector's or a quaternion's; and a list's
// elements as the match keeps them, `size` bytes in all, whether they're written there, a constant's or an asset's. False
// and NULL for anything else.
bool constant_number(const expr *e, float *out);
bool constant_vector(const expr *e, int count, float *out);
const uint8_t *constant_list_bytes(const expr *e, size_t *size);
