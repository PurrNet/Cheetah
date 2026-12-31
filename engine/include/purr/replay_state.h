#pragma once

// The state of a match as its replay file says it (purr replay, purr/consensus_replay.h): each singleton's, each
// player's input and each component's of an entity as a row of plain columns, then what isn't one (text, lists, maps...)
// as tagged values. Only the replay's WebAssembly has any of it: no game does, and nothing here writes to the match.
//
// A tick's state is entries one after another, each a header, then its bytes to a multiple of 8: `size` of them are the
// row's (the schema's rowSize), and for each of its tagged values, in the schema's order, a u32 length and as many bytes.
// They're in the order of purr_replay_state_order, so what changed since the tick before is found by going through both once.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "purr/entity.h"
#include "purr/text.h"

#define PURR_REPLAY_ITEMS 64        // A list's elements that are said, before "936 more"
#define PURR_REPLAY_VALUE 8192u     // The bytes a tagged value has at most: one past them says so instead
#define PURR_REPLAY_DEEP 32u        // ...and the objects in objects: one past them isn't said
#define PURR_REPLAY_STATE_MOST (256u << 20)

typedef enum purr_replay_state_kind {
    PURR_REPLAY_SINGLETON = 0, // `entity` is zeros
    PURR_REPLAY_INPUT = 1,     // ...or its birth is the player's seat
    PURR_REPLAY_COMPONENT = 2,
} purr_replay_state_kind;

typedef struct purr_replay_state_entry {
    uint32_t type; // Its place in the schema
    uint32_t kind;
    uint32_t gone; // 1: the entity, or the player, has it no more
    uint32_t size;
    purr_entity entity;
} purr_replay_state_entry;
_Static_assert(sizeof(purr_replay_state_entry) == 32, "Unexpected replay state layout");

typedef struct purr_replay_writer {
    uint8_t *bytes;
    uint32_t size, capacity;
    uint32_t entry;      // Where the entry being written begins
    uint32_t value;      // ...and its tagged value
    uint64_t in[PURR_REPLAY_DEEP]; // The objects the value being written is in, of the match's stores
    uint32_t deep;
    bool full;           // The value is past PURR_REPLAY_VALUE: nothing more of it is written
    bool failed;         // No room: nothing of the tick counts
} purr_replay_writer;

// Room for `size` more bytes: where they go, until the next. NULL: there's none
static inline uint8_t *purr_replay_take(purr_replay_writer *o, const uint32_t size)
{
    if (o->failed) return NULL;
    if (size > o->capacity - o->size) {
        uint32_t grown = o->capacity ? o->capacity : 1u << 16;
        while (grown < PURR_REPLAY_STATE_MOST && grown - o->size < size) grown *= 2u;
        uint8_t *bytes = grown - o->size < size ? NULL : realloc(o->bytes, grown);
        if (!bytes) {
            o->failed = true;
            return NULL;
        }
        o->bytes = bytes;
        o->capacity = grown;
    }
    uint8_t *at = o->bytes + o->size;
    o->size += size;
    return at;
}

static inline void purr_replay_put(purr_replay_writer *o, const void *bytes, const uint32_t size)
{
    uint8_t *at = purr_replay_take(o, size);
    if (at && size) memcpy(at, bytes, size);
}

// An entry, whose row the caller fills whole: NULL when there's no room
static inline uint8_t *purr_replay_entry(purr_replay_writer *o, const purr_replay_state_kind kind, const uint32_t type,
                                         const purr_entity entity, const uint32_t row)
{
    const purr_replay_state_entry e = {.type = type, .kind = kind, .entity = entity};
    o->entry = o->size;
    purr_replay_put(o, &e, sizeof e);
    return purr_replay_take(o, row);
}

static inline void purr_replay_entry_end(purr_replay_writer *o)
{
    if (o->failed) return;
    const uint32_t size = o->size - o->entry - (uint32_t)sizeof(purr_replay_state_entry);
    static const uint8_t zeros[8];
    purr_replay_put(o, zeros, (0u - size) & 7u);
    if (!o->failed) memcpy(o->bytes + o->entry + offsetof(purr_replay_state_entry, size), &size, sizeof size);
}

// Tagged values, as a recording has them (RECORDING_FORMAT.md, "Tagged values"): a tag, then what it says

static inline void purr_replay_tag(purr_replay_writer *o, const uint8_t tag, const void *bytes, const uint32_t size)
{
    if (o->full || o->failed) return;
    if (o->size - o->value + size + 16u > PURR_REPLAY_VALUE) {
        o->full = true;
        return;
    }
    purr_replay_put(o, &tag, 1u);
    purr_replay_put(o, bytes, size);
}

// Before an object of the match's stores is said, and after: false, with nothing to be written of it, where the value is in
// it already, as a ring's is
static inline bool purr_replay_into(purr_replay_writer *o, const uint32_t store, const uint32_t id)
{
    const uint64_t object = (uint64_t)store << 32 | id;
    bool in = o->deep >= PURR_REPLAY_DEEP;
    for (uint32_t i = 0; id && i < o->deep; i++) in |= o->in[i] == object;
    if (in) purr_replay_tag(o, 12u, NULL, 0u);
    else o->in[o->deep++] = object;
    return !in;
}
static inline void purr_replay_out(purr_replay_writer *o) { o->deep--; }

static inline uint32_t purr_replay_varint(uint8_t out[10], uint64_t n)
{
    uint32_t size = 0;
    for (; n > 127u; n >>= 7) out[size++] = (uint8_t)(n | 128u);
    out[size++] = (uint8_t)n;
    return size;
}

static inline void purr_replay_count(purr_replay_writer *o, const uint8_t tag, const uint64_t n)
{
    uint8_t bytes[10];
    const uint32_t size = purr_replay_varint(bytes, n);
    purr_replay_tag(o, tag, bytes, size);
}

static inline void purr_replay_bool(purr_replay_writer *o, const bool v) { purr_replay_tag(o, v ? 2u : 1u, NULL, 0u); }
static inline void purr_replay_int(purr_replay_writer *o, const int64_t v)
{
    purr_replay_count(o, 3u, (uint64_t)v << 1 ^ (uint64_t)(v >> 63));
}
static inline void purr_replay_float(purr_replay_writer *o, const float v) { purr_replay_tag(o, 5u, &v, sizeof v); }
static inline void purr_replay_double(purr_replay_writer *o, const double v) { purr_replay_tag(o, 6u, &v, sizeof v); }
static inline void purr_replay_list(purr_replay_writer *o, const int32_t count) { purr_replay_count(o, 8u, (uint32_t)count); }
static inline void purr_replay_map(purr_replay_writer *o, const int32_t count) { purr_replay_count(o, 11u, (uint32_t)count); }

// Text, cut on a character's end where it's long
static inline void purr_replay_text(purr_replay_writer *o, const char *text, int32_t bytes)
{
    if (o->full || o->failed) return;
    if (bytes > 1024) {
        bytes = 1024;
        while (bytes > 0 && ((uint8_t)text[bytes] & 0xC0u) == 0x80u) bytes--;
    }
    if (bytes < 0) bytes = 0;
    purr_replay_count(o, 7u, (uint32_t)bytes);
    if (o->full) return;
    if (o->size - o->value + (uint32_t)bytes > PURR_REPLAY_VALUE) o->full = true;
    else purr_replay_put(o, text, (uint32_t)bytes);
}
static inline void purr_replay_said(purr_replay_writer *o, const char *text) { purr_replay_text(o, text, (int32_t)strlen(text)); }

static inline char *purr_replay_digits(char *end, uint64_t n)
{
    do *--end = (char)('0' + n % 10u);
    while (n /= 10u);
    return end;
}

// An entity in a tagged value, as purr says one: "12/3"
static inline void purr_replay_entity(purr_replay_writer *o, const purr_entity e)
{
    if (purr_entity_is_null(e)) {
        purr_replay_tag(o, 0u, NULL, 0u);
        return;
    }
    char text[48], *end = text + sizeof text, *at = purr_replay_digits(end, e.lineage);
    *--at = '/';
    at = purr_replay_digits(at, e.birth);
    purr_replay_text(o, at, (int32_t)(end - at));
}

// What stands for the elements past PURR_REPLAY_ITEMS
static inline void purr_replay_more(purr_replay_writer *o, const int32_t count)
{
    char text[32], *end = text + sizeof text, *at = end - 5;
    memcpy(at, " more", 5);
    at = purr_replay_digits(at, (uint32_t)count);
    purr_replay_text(o, at, (int32_t)(end - at));
}

static inline void purr_replay_value(purr_replay_writer *o)
{
    const uint32_t size = 0;
    purr_replay_put(o, &size, sizeof size);
    o->value = o->size;
    o->full = false;
}

static inline void purr_replay_value_end(purr_replay_writer *o)
{
    if (o->failed) return;
    if (o->full) {
        o->size = o->value;
        o->full = false;
        purr_replay_said(o, "(too large to show)");
    }
    const uint32_t size = o->size - o->value;
    if (!o->failed) memcpy(o->bytes + o->value - sizeof size, &size, sizeof size);
}

static inline int purr_replay_state_order(const purr_replay_state_entry *a, const purr_replay_state_entry *b)
{
    if (a->kind != b->kind) return a->kind < b->kind ? -1 : 1;
    const int entity = purr_entity_compare(a->entity, b->entity);
    if (entity) return entity;
    return a->type == b->type ? 0 : a->type < b->type ? -1 : 1;
}

// `out` gets the entries of `now` that aren't as `before` has them, and one that's gone for each it hasn't got.
static inline void purr_replay_state_changes(const purr_replay_writer *before, const purr_replay_writer *now, purr_replay_writer *out)
{
    for (uint32_t a = 0, b = 0; a < before->size || b < now->size;) {
        const purr_replay_state_entry *was = a < before->size ? (const purr_replay_state_entry *)(const void *)(before->bytes + a) : NULL;
        const purr_replay_state_entry *is = b < now->size ? (const purr_replay_state_entry *)(const void *)(now->bytes + b) : NULL;
        const uint32_t was_size = was ? (uint32_t)sizeof *was + ((was->size + 7u) & ~7u) : 0u;
        const uint32_t is_size = is ? (uint32_t)sizeof *is + ((is->size + 7u) & ~7u) : 0u;
        const int order = !was ? 1 : !is ? -1 : purr_replay_state_order(was, is);
        if (order < 0) {
            purr_replay_state_entry gone = *was;
            gone.gone = 1u;
            gone.size = 0u;
            purr_replay_put(out, &gone, sizeof gone);
        } else if (order > 0 || was_size != is_size || memcmp(was, is, is_size) != 0) {
            purr_replay_put(out, is, is_size);
        }
        if (order <= 0) a += was_size;
        if (order >= 0) b += is_size;
    }
}
