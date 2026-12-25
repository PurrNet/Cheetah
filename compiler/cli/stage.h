#pragma once

#include <stdbool.h>

#include "../src/common.h"

// A host's project shares .purr files with its own code, and the match is built in a folder of purr's, from what that
// code was lowered to. The files are put there as they lie in the project, once they are checked: Godot's and the web's
// by `purr schedule --stage`, and Unreal's by `purr unreal --project`.

typedef VEC(const char *) stage_paths;

// The project's shared files under `folder` (ending in '/'), by path: not in hidden folders, those whose name ends with
// '~', links, packages of their own (a purr.packages), what purr generated (.purr-generated), or one of `leave_out`: a
// folder's name, wherever it is, or its path.
stage_paths stage_find(const char *folder, const char *const *leave_out, int leave_out_count);

// Puts `paths`, files under `folder`, under `to` where each lies in `folder`, with the text they were last compiled from.
// Only what changed is written, and what is there of others is deleted. False after saying what's wrong.
bool stage_put(const char *folder, const stage_paths *paths, const char *to);

// Whether what's at `path` is this text, however its lines end: git may have written the file again
bool stage_same_text(const char *a, const char *b);
// Writes the file whole, so whoever reads it meanwhile has it as it was or as it is; not one that has the same text
bool stage_write(const char *path, const char *text, size_t len);
