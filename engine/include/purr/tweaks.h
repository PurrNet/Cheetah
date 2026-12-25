#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// A dev build's tweaks (`tweak float KickUp = 0.00012;`), which .tweaks files give other values than the code does:
// what a host needs to take the values purr run works out again as a file changes, to show them and to write one
// back. purrc makes the table (purr_game_tweaks(), NULL for a build without dev or with no tweaks); the values are a
// struct of the game's, PurrTweakValues, of which each tweak says where its value is.

typedef enum purr_tweak_kind {
    PURR_TWEAK_BOOL,   // bool
    PURR_TWEAK_INT,    // int32_t: int, int2, int3, int4
    PURR_TWEAK_LONG,   // int64_t
    PURR_TWEAK_BYTE,   // uint8_t
    PURR_TWEAK_FLOAT,  // float: float, float2, float3, float4, Color (r, g, b, a)
    PURR_TWEAK_DOUBLE, // double: double and its vectors
    PURR_TWEAK_ENUM,   // An enum's value, of `size` bytes: one of `members`
} purr_tweak_kind;

typedef struct purr_tweak {
    const char *name;              // Its qualified name, as a .tweaks file names it: "KickUp", "Gun.kick"
    uint32_t kind;                 // purr_tweak_kind
    uint32_t count;                // Its components: 1, or a vector's 2 to 4
    uint32_t offset;               // Where in the values it is
    uint32_t size;                 // A component's bytes: an enum's are 1, 2 or 4
    bool color;                    // A Color: four floats
    const char *const *members;    // An enum's members' names, their values, and how many
    const int32_t *member_values;
    uint32_t member_count;
    const char *type;              // Its type as a value names it there: "float3", "Color", "Combat.Pace"
    const char *file;              // The .tweaks file its value is written to, absolute
    bool plain;                    // Its value is written plainly there, so it can be written over: not worked out
} purr_tweak;

// What purrc writes the values it works out to, before them: so a host takes only values of its build's layout
#define PURR_TWEAKS_MAGIC "PURRTWK1"

typedef struct purr_tweaks_api {
    const purr_tweak *tweaks;
    uint32_t count;
    uint32_t size;      // sizeof the values
    uint64_t layout;    // Which values these are: the tweaks' names, types and places, hashed
    // The file purrc writes the values it worked out to (absolute), which purr run makes again as a .tweaks file
    // changes, without building the game's C; "" where there's none to read
    const char *values;
    // This machine's copy of the values (local state's PurrTweaksHere), which local code reads
    void *(*here)(void *local);
    // Sends this machine's copy to the match, whose code reads it once the server applied it (PurrSetTweaks)
    void (*send)(void *local);
} purr_tweaks_api;

// The values file's bytes (PURR_TWEAKS_MAGIC, the layout, the size, then the values) into `values`: false, with
// nothing changed, when they're another build's or cut short.
bool purr_tweaks_load(const purr_tweaks_api *api, void *values, const void *bytes, size_t length);

// One tweak's value as a .tweaks file writes it: `0.25`, `true`, `float3(1, 0, 2)`, `Color(1, 0.5, 0, 1)`,
// `Combat.Pace.Fast`. Writes up to `capacity` bytes and a NUL; returns the whole text's length.
size_t purr_tweaks_format(const purr_tweak *t, const void *values, char *out, size_t capacity);

// Writes one tweak's value into its file: over the value on the line that sets it, keeping the rest of the line and
// of the file as it is, or as a line of its own at the end (the file made if it isn't there). False when it can't.
bool purr_tweaks_save(const purr_tweak *t, const void *values);

// The same for a value already written as text: `name = value;` in `file`. What purr run --web does for a page,
// which has no files of this machine to write.
bool purr_tweaks_write(const char *file, const char *name, const char *value);
