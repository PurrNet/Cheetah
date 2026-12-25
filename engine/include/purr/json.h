#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/list.h"
#include "purr/player.h"
#include "purr/text.h"

// Purr's `Json.Read<T>` and `Json.Write`: JSON to and from a game's own
// types. Nothing here knows a type: purrc writes a reader and a writer for
// each type a game reads or writes, which call the functions below for the
// values in it, so there's no registry and no value of any shape at run time.
//
// A reader goes through its text once, from the start, and makes what it
// reads in the scratch area (see purr/text.h). The text is whatever bytes a
// game was handed, so nothing of it is trusted: every read is checked against
// its end, containers nest PURR_JSON_DEPTH deep at the most, text of
// PURR_JSON_LIMIT bytes or more isn't read, and what a read makes is counted
// (PURR_JSON_ROOM), so a small text can't ask for all the memory there is.
// Once anything is wrong the reader has failed, and every function says so
// from then on: a loop over an array or an object ends, and generated code
// gives nothing.
//
// Everything is deterministic: numbers are read with exact integer
// arithmetic, never strtod, so the same text gives the same bits on every
// platform (see purr_str_parse_float in purr/text.h).

// How deep arrays and objects nest: one inside another past this fails.
#define PURR_JSON_DEPTH 32u
// The most text a reader takes: what a fetch gives at the most (purr/io.h).
#define PURR_JSON_LIMIT (64u << 20)
// The most a read makes, in bytes of elements, entries and text: 128 MiB.
#define PURR_JSON_ROOM (128u << 20)

typedef struct purr_json {
    const uint8_t *at;  // What's read next
    const uint8_t *end; // Past the text's last byte
    uint64_t made;      // Bytes of what the read has made
    uint32_t depth;     // Arrays and objects open
    bool failed;
    bool first[PURR_JSON_DEPTH]; // For each one open: nothing of it is read yet
} purr_json;

// A reader at the start of `text`, or of `bytes`, a List<byte> of UTF-8.
void purr_json_begin(purr_json *j, purr_str text);
void purr_json_begin_bytes(purr_json *j, purr_list bytes);
// Whether the text was one value and nothing after it but spaces.
bool purr_json_end(purr_json *j);

// `null`, read if it's what comes next.
bool purr_json_null(purr_json *j);

// One value of each kind, into `*v`; false, with the reader failed, when what
// comes next isn't one. An int is a number that's whole (`3`, `3.0`, `3e2`)
// from `least` to `most`. A float is any number a float holds, rounded to the
// nearest one; one past its range fails. Text and a char are a string, the
// char one of exactly one character, or '\0' for "". A name is a string
// that's one of `names`, whose index goes to `*v`.
bool purr_json_bool(purr_json *j, bool *v);
bool purr_json_int(purr_json *j, int64_t least, int64_t most, int64_t *v);
bool purr_json_float(purr_json *j, float *v);
bool purr_json_double(purr_json *j, double *v);
bool purr_json_text(purr_json *j, purr_text *v);
bool purr_json_char(purr_json *j, int32_t *v);
bool purr_json_name(purr_json *j, const char *const *names, int32_t count, int32_t *v);
// Whether a number comes next, which nothing is read of.
bool purr_json_number_next(purr_json *j);

// An array: purr_json_array reads its `[`, then purr_json_item says whether
// an element comes next, until it has read the `]`. `bytes` is what the
// caller makes for an element, which counts against PURR_JSON_ROOM.
bool purr_json_array(purr_json *j);
bool purr_json_item(purr_json *j, uint32_t bytes);

// An object: purr_json_object reads its `{`, then one of the two below reads
// each key and its `:`, until it has read the `}`. purr_json_field gives the
// index in `names` of the key, PURR_JSON_UNKNOWN for a key that's none of
// them (the caller skips its value), and PURR_JSON_DONE once the object ends
// or the reader fails. purr_json_key gives the key as text.
#define PURR_JSON_UNKNOWN (-1)
#define PURR_JSON_DONE (-2)
bool purr_json_object(purr_json *j);
int32_t purr_json_field(purr_json *j, const char *const *names, int32_t count);
bool purr_json_key(purr_json *j, purr_text *key, uint32_t bytes);

// Reads a value of any kind and keeps nothing of it. It still has to be JSON.
bool purr_json_skip(purr_json *j);

// Writing: `a` followed by the value. Text is in quotes with what JSON
// escapes escaped, and bytes that are no character's UTF-8 as U+FFFD, so what
// comes out is always JSON. A char is the text of that character, "" for
// '\0'. A float is the shortest text that reads back as the same float (see
// purr_str_add_float), `-0` for a negative zero, and `null` for NaN and the
// infinities, which JSON has no number for.
purr_str purr_json_add_text(purr_str a, purr_str text);
purr_str purr_json_add_char(purr_str a, int32_t c);
purr_str purr_json_add_float(purr_str a, float v);
purr_str purr_json_add_double(purr_str a, double v);
// A player in the match's result (purr_game.match_result), which no Json.Write takes: ["$player",2], and null for no
// player. Who reads the result puts what it calls that player in its place. No value of a game's own is an array of
// a text and a number, so no text a player wrote can pass for one
purr_str purr_json_add_player(purr_str a, purr_player_id player);
