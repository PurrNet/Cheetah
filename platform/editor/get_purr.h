#pragma once

// The purr that a release of an engine's plugin names, fetched once a machine, for the engines whose plugin has C of its
// own before purr is there: Godot's extension and Unreal's native library.
//
// A fetch runs on a thread of its own. Everything here answers at once; a stop waits for that thread, a second at most.

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum purr_get_phase {
    PURR_GET_NONE,     // The release names no purr (a checkout's)
    PURR_GET_MISSING,  // ...or none for this system, or can't be read: `words` says what to do
    PURR_GET_IDLE,     // It isn't on the machine, and nothing fetches it
    PURR_GET_FETCHING,
    PURR_GET_READY,
    PURR_GET_FAILED,   // `words` says why, and what to do
} purr_get_phase;

typedef struct purr_get_state {
    purr_get_phase phase;
    uint64_t got, bytes; // Of the archive
    char words[4096];
} purr_get_state;

typedef struct purr_get_release {
    const char *engine;   // "godot" or "unreal": a row of frontends/purr-fetch.json
    const char *text;     // The plugin's purr.json, "" for none
    const char *version;  // The plugin's
    uint32_t wait_ms;     // A test's first wait before asking again, which the others and the silence go by; 0 is the table's
} purr_get_release;

typedef struct purr_get purr_get;

purr_get *purr_get_new(const purr_get_release *release);
// Fetches it where it isn't there and nothing does yet. One that failed is made again.
void purr_get_begin(purr_get *g);
// Ends the fetch: what came stays, and the next goes on from there.
void purr_get_stop(purr_get *g);
void purr_get_free(purr_get *g);

void purr_get_read(purr_get *g, purr_get_state *out);
// "" where the release names none. Paths are UTF-8, with `/` between their parts.
const char *purr_get_url(const purr_get *g);
const char *purr_get_folder(const purr_get *g);
const char *purr_get_command(const purr_get *g);

// What to say of a purr the developer named in place of the release's, where `purr --for <the plugin's version>` didn't
// end with 0: `variable` is the environment variable that names it, NULL for the engine's setting, and `answer` what it
// printed, NULL where there's no such file.
void purr_get_other(const purr_get *g, const char *variable, const char *purr, const char *answer, char *out, size_t size);
