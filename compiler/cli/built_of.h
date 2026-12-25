#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "files.h"

// What a build that an editor plays was made of, which purr leaves beside it for `purr edits` (edits.c):
// each source's text as the compile read it. The project's files say it only until the next save.
// In the folder BUILT_OF of the one that's built into:
//   builds              The builds that are kept, a line each, the newest first: its simulation, key, layout, pack,
//                       library and assets (built), with a tab between. An empty line where it isn't known what the
//                       newest was made of.
//   <name>.files        Its sources (pack_files)...
//   <name>.rest         ...and what else is in the folder it was built from, as an asset: a line each, which of `rest` it
//                       is, a tab, and its name. No such file for none.
//   <name>.nodes        What Godot's editor says of its scenes' nodes (godot.json), where there is such a file
//   rest/               Those files, once each however many builds have them
// <name> is the first BUILT_NAME digits of its simulation: Windows has no room for more in a path.
#define BUILT_OF ".built-of"
#define BUILT_NAME 16
enum { BUILT_OF_MOST = 8 }; // Builds kept: `purr edits` can read its first line that many after the one a match runs

// ---- The build that's under way ----

typedef struct built_of built_of;

// Before anything of the game is read. `from`: the folder it's built from, or the project's where that is Unity's.
built_of *built_of_start(const char *out, const char *from, bool unity);
// A source's text as the compile read it: the last one of a name counts, where it reads them again
void built_of_read(built_of *of, const char *name, const char *text, size_t size);
// The compile is done with them, and this is the simulation. They're written on a thread while the rest is built. `key`:
// what a build that needn't compile again is known by (built_of_newest), "" for none.
void built_of_compiled(built_of *of, const char *identity, const char *key);
// The build is whole. False where it isn't known what it was made of, as an asset was saved while it ran or nothing can be
// written. `pack`: what says whether two packs are the same, NULL for what `assets` says. `left` hears of each file that
// says what it was made of, where it's given.
typedef void (*built_of_file)(void *user, const char *path);
bool built_of_end(built_of *of, const char *layout, const char *pack, const char *library, const char *assets,
                  built_of_file left, void *user);
void built_of_free(built_of *of); // Alone, for a build that failed: the one before stays the newest

// Whether the newest build in `out` is `identity`'s, made with `key`: NULL for whichever
bool built_of_newest(const char *out, const char *identity, const char *key);
// It stands, and what Godot's editor says of its scenes' nodes can be another by now
void built_of_stands(const char *out);

// ---- Whoever reads it ----

typedef struct built {
    char identity[65];      // Its simulation's, as lowercase hex: what a match says it runs
    char *layout, *pack;    // What has to be as the match has it: how its data lies, and the assets
    char *library, *assets; // The game's library and pack, in the folder: "" for none
    text *nodes;            // godot.json, NULL for none
    files files;            // What it was built from...
    files rest;             // ...and what of that is no source, by its name in the folder of those
} built;

// The build of `identity` in `out`, or with NULL the newest: false where it isn't known. What `had` one has the same of is
// one text for both: NULL for none.
bool built_of_load(const char *out, const char *identity, const files *had, const files *had_rest, built *b);
// The same in another folder, where its library is `library` and its assets aren't
bool built_of_save(const built *b, const char *out, const char *library);
void built_drop(built *b);
