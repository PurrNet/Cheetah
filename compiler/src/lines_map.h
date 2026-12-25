// The map a front end writes beside the Purr it lowers (`<file>.purr.map`), read: where each line of the Purr came
// from, and what the developer calls each declaration. The one reader of it, for purrc's messages, its schedule
// (schedule_text.h) and purr.
#ifndef PURR_LINES_MAP_H
#define PURR_LINES_MAP_H

#include "common.h"

// A place in the developer's own file, by the path the front end wrote: `file` "" where no code of theirs wrote it
typedef struct lines_place {
    const char *file;
    int line, col;
} lines_place;

// A declaration the front end named, as the developer has it: `at.file` "" where the map gives no place for it
typedef struct lines_name {
    const char *purr, *host;
    const char *tail; // `purr` after its last '.'
    lines_place at;
} lines_name;

typedef struct lines_entry {
    int at; // The Purr's line
    lines_place from;
} lines_entry;

typedef struct lines_map {
    char *text; // The file's, its fields cut in place
    lines_entry *entries; // By the Purr's line
    int count;
    lines_name *names; // By `tail`, then `purr`
    int name_count;
    diag_host host;  // The front end (diag_host_of, common.h)
    bool in_project; // A Unity project's, whose paths are from its folder
    char *project;   // ...that folder, with its '/'; "" for the working directory
} lines_map;

// The map of the Purr at `purr_path`, or NULL: it has none, or one that says nothing
lines_map *lines_map_read(const char *purr_path);
// ...and of any file, by the one beside it (`<path>.map`): a .purrbake's has an entry for each place it numbers (bake.h),
// not for its lines
lines_map *lines_map_beside(const char *path);
void lines_map_free(lines_map *map);
// Where the Purr's line came from: its own entry, or the nearest before it. NULL where no code of the developer's
// wrote the line (the front end's own, after an entry with no file)
const lines_place *lines_map_at(const lines_map *map, int line);
// A .purrbake's place, by its number: NULL for one the map doesn't have, which is no place near another's
const lines_place *lines_map_numbered(const lines_map *map, int number);
// What the map calls the declaration `purr`, a whole name (`Game.Walker_Walk`) or the part after its namespace where one
// declaration alone has it: then `*host` has that namespace cut too, where the developer's name begins with it. NULL
// for none; `host` may be NULL
const lines_name *lines_map_name(const lines_map *map, str purr, const char **host);
// The front end that wrote the Purr at `purr_path`, whose map is `map` (NULL for none)
diag_host lines_map_host(const lines_map *map, const char *purr_path);
// ...and the one a file of the developer's is of, by its ending alone (.cs is Unity's; Godot's C# has it too)
diag_host lines_path_host(const char *path);
// Whether a file of `host`'s is a package's or an addon's, not the game's own: a game may use only part of one. Unity's
// Library/PackageCache/ and Cheetah's own package wherever it is, Godot's addons/. (The web lowers nothing of node_modules)
bool lines_path_packaged(const char *path, diag_host host);
// A place's whole path, malloc'd
char *lines_map_path(const lines_map *map, const lines_place *at);

// A front end's id in frontends/registry.json, and the host it names (DIAG_HOST_PURR for another word)
const char *diag_host_id(diag_host host);

// A file's bytes with a NUL after them, malloc'd; NULL where it can't be read
char *lines_read_whole(const char *path);

#endif
