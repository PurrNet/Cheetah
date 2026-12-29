#pragma once

// .purrbake files: what was authored in an engine's editor (an animator's states and transitions, a NavMesh), as that engine's
// front end hands it over, which purrc reads as the Purr it stands for. An engine
// reads its own graph, samples its own poses and writes this file. The rows, the names the game's code uses held to
// them, and the systems they need are made here, the same for every engine.
//
//   { "purrbake": 1, "host": "godot", "<kind of content>": { ... } }
//
// `host` is the front end by its id in frontends/registry.json, whose words a message is in. Each kind of content
// is a key with a reader of its own (bake_kinds in bake.c).
//
// What a message is about has the number of its place in the developer's files in `at`, a line of the file's map
// (<file>.map), which is as a lowered game's: "number<TAB>path<TAB>line<TAB>column", line 0 for a file that has none to
// show (a scene). Purr reads the map for a message alone, so a line added above an animator's code makes nothing again,
// and the file is the same on every machine that has the project.

#include "common.h"
#include "graph.h"
#include "lines_map.h"

// Whether a path is one's, by its name: ends with .purrbake.
bool bake_is_path(const char *path);
// Reads `src`, whose text is the file's JSON and which diag_add_source has registered, and makes its text the Purr it
// stands for. False after saying what's wrong: a fault in the file at its place in it, and what the developer is to
// change at the place of theirs the file gives, whose file is registered then; with no `placed`, in this file too.
bool bake_lower(source *src, bool placed);
// The Purr a file stands for, as purrc reads it, added to `out`; false after saying what's wrong.
bool bake_text_of(const char *path, sb *out);
// Whether a file's JSON holds content that is made with the package of this namespace ("Animator"), which its game has
// then (compiler/lsp/packages.c)
bool bake_is_with(const char *json, const char *package);

// ---- For a kind of content's reader

typedef struct baker {
    const char *path; // The file's
    diag_host host;
    sb out; // The Purr
    bool failed;
    bool placed;          // A message is said where the file's map has it, not in the file
    VEC(source *) places; // The files messages are said in
    lines_map *map;       // The file's map, read for its first message: NULL for none
} baker;

// A fault in the file itself, which what wrote it made: said at `at` in it
void bake_fault(baker *b, const graph_json *at, const char *fmt, ...);
// Where in the developer's files `object` is from, by its `at`; where it's in the file itself for one that has none
loc bake_place(baker *b, const graph_json *object);

// The hash code has for a name: Unity's Animator.StringToHash (CRC-32 of its UTF-8), of the name in small letters where
// a name is the same in any case (Unreal's FName)
int bake_name_hash(str name, bool folds);
bool bake_name_is(str a, str b, bool folds);

// A field's text, or `fallback`; a fault where it's there and not a string
str bake_text(baker *b, const graph_json *object, const char *key, const char *fallback);
bool bake_flag(baker *b, const graph_json *object, const char *key, bool fallback);
double bake_number(baker *b, const graph_json *object, const char *key, double fallback);
// A field that's a list, or NULL for none
const graph_json *bake_list(baker *b, const graph_json *object, const char *key);
// Faults each key of `object` that isn't one of `known` ("name kind value"), `what` it's of
void bake_known(baker *b, const graph_json *object, const char *what, const char *known);

// Purr's text for a value
void bake_put_float(sb *out, double value); // As a float: what's no number is 0
void bake_put_int(sb *out, int value);
void bake_put_string(sb *out, str text);

// ---- The kinds of content

void bake_animators(baker *b, const graph_json *is); // "animators" (bake_animators.c)
void bake_navmeshes(baker *b, const graph_json *is); // "navmeshes" (bake_navmeshes.c)
