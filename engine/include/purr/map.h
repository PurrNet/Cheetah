#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/list.h"

// Purr's `Map<K, V>` and `Set<K>`: values keyed by a value, as a value, in
// the order they were added. Generated code calls the functions below with a
// description of its entries (purr_map_kind) and handles the text in keys and
// values itself, as it does for lists (see purr/list.h).
//
// A map is two lists where the map is (a world's heap, or the scratch area;
// see purr/text.h for `where`), so it's chunked, shared with snapshots, hashed,
// packed and carried over as lists are:
//
// - `entries`: each entry is an int64_t insertion order, then its key and
//   its value, with the padding purrc writes out. A positive order is live;
//   removing an entry negates its order and zeroes the rest, still in its
//   place, so the others keep theirs. Going through a map is going through its
//   entries in order, skipping the dead ones, which is the order keys were added
//   in. Once more than half the entries are dead (and at least 8), adding a key
//   packs the live ones together first.
// - `index`: a power of two of slots, each 0 or an entry's number plus one, by
//   the key's hash with linear probing, kept under half full. Removing a key
//   shifts the slots after it back, so there are no tombstones to probe past.
//
// Nothing fails: a key that isn't there reads as the value type's zero, and
// removing it does nothing. Every machine does the same adds and removes in
// the same order, so the entries, the index and their offsets come out the same.

typedef struct purr_map {
    purr_list entries;
    purr_list index;
    uint32_t live; // Entries that are live: the count
    uint32_t reserved; // Explicit padding, kept zero
    int64_t last_order; // Last insertion's order; clearing retains it
} purr_map;

// How generated code lays an entry out, and compares and hashes its keys. A
// key as code has it (`probe`) is the key's C type, but text, which code has
// as a purr_str while an entry stores a purr_text: so a probe's hash and the
// comparison take it as the probe is, and both hash the same bytes.
typedef struct purr_map_kind {
    uint32_t entry_size;
    uint32_t key_offset;
    uint32_t (*hash)(const void *key);         // Of a key as an entry stores it
    uint32_t (*hash_probe)(const void *probe); // Of a key as code has it
    bool (*equal)(const void *key, const void *probe);
} purr_map_kind;

static inline int32_t purr_map_count(const purr_map m)
{
    return (int32_t)m.live;
}

// Entries in all, live and dead: what a loop over the map goes through.
static inline int32_t purr_map_entries(const purr_map m)
{
    return purr_list_count(m.entries);
}

// Entry `i`, to read, or NULL past the end; its first word is its signed
// insertion order. purr_map_entry_mut is to change its key or value in place.
static inline const void *purr_map_entry(const purr_map m, const int32_t i, const purr_map_kind *k)
{
    return purr_list_at(m.entries, i, k->entry_size);
}

static inline void *purr_map_entry_mut(const purr_map m, const int32_t i, const purr_map_kind *k)
{
    return purr_list_at_mut(m.entries, i, k->entry_size);
}

static inline bool purr_map_live(const void *entry)
{
    return entry && *(const int64_t *)entry > 0;
}

// The next live entry after `*order`, or -1. Begin with both locals zero.
// `*next` is a hint checked against the previous entry's retained order, so
// compaction, removals and clearing never skip a later insertion. Both locals
// are updated before returning an entry and can be kept across a task's wait.
// Reading through this cursor changes no map and allocates nothing.
int32_t purr_map_next(purr_map m, const purr_map_kind *k, int64_t *order, int32_t *next);

// A well-mixed hash of a key's bytes, the same on every machine. Here, so the
// pack's builder (purr/pack.h) hashes a map's keys as the game's lookups do.
// It's purr_hash's: for keys of up to 16 bytes, the most maps have, its steps
// are written out here, so a lookup with a key of a size the compiler knows
// makes no call (tests/test_map.c checks the two agree).
static inline uint64_t purr_map_hash_word(uint64_t h, const uint64_t word)
{
    h ^= word * 0xBF58476D1CE4E5B9ull;
    return (h << 27 | h >> 37) * 0x94D049BB133111EBull;
}

static inline uint32_t purr_map_hash_bytes(const void *data, const uint32_t size)
{
    uint64_t h;
    if (size <= 16u) {
        const uint8_t *p = data;
        h = purr_map_hash_word(PURR_HASH_START, (uint64_t)size);
        uint32_t i = 0;
        for (; i + 8u <= size; i += 8u) {
            uint64_t word = 0;
            for (uint32_t k = 0; k < 8u; k++) word |= (uint64_t)p[i + k] << (8u * k);
            h = purr_map_hash_word(h, word);
        }
        if (i < size) {
            uint64_t tail = 0;
            for (uint32_t k = 0; i + k < size; k++) tail |= (uint64_t)p[i + k] << (8u * k);
            h = purr_map_hash_word(h, tail);
        }
        h ^= h >> 33; // purr_hash_end
        h *= 0xFF51AFD7ED558CCDull;
        h ^= h >> 33;
        h *= 0xC4CEB9FE1A85EC53ull;
        h ^= h >> 33;
    } else {
        h = purr_hash(data, size);
    }
    return (uint32_t)(h ^ h >> 32);
}

// A map's two lists found once (purr_list_view), not again at every slot and
// entry a probe reads: for one lookup (purr_map_find), or kept by generated
// code for each map a function looks keys up in, across the function, so
// lookup after lookup finds them again only when they may have changed
// (purr_list_view_hold). One with neither list found is purr_map_view_none's.
typedef struct purr_map_view {
    purr_list_view index;
    purr_list_view entries;
} purr_map_view;

static inline void purr_map_view_none(purr_map_view *v)
{
    v->index.at = 0u;
    v->entries.at = 0u;
}

// ...each of `count` of them.
static inline void purr_map_views_none(purr_map_view *v, const uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) purr_map_view_none(&v[i]);
}

// The entry whose key is `probe`, or -1, through `v`, which then has the
// map's lists (purr_map_view_entry reads the entry found).
// Inline even at large call sites so fixed generated kinds specialize entry
// addressing and hash/equality calls. The probe order and stored hash stay
// identical to the generic path used inside insert.
static inline __attribute__((always_inline)) int32_t purr_map_find_in(purr_map_view *v, const purr_map m, const purr_map_kind *k,
                                                                      const void *probe)
{
    if (!m.live) return -1;
    purr_list_view_hold(&v->index, m.index, sizeof(uint32_t));
    if (!v->index.count) return -1;
    purr_list_view_hold(&v->entries, m.entries, k->entry_size);
    const uint32_t mask = v->index.count - 1u;
    for (uint32_t s = k->hash_probe(probe) & mask;; s = (s + 1u) & mask) {
        const uint32_t *slot = purr_list_view_at(&v->index, s, sizeof *slot);
        const uint32_t number = slot ? *slot : 0u;
        if (!number) return -1;
        const void *e = purr_list_view_at(&v->entries, number - 1u, k->entry_size);
        if (purr_map_live(e) && k->equal((const uint8_t *)e + k->key_offset, probe)) return (int32_t)(number - 1u);
    }
}

static inline __attribute__((always_inline)) int32_t purr_map_find(const purr_map m, const purr_map_kind *k, const void *probe)
{
    purr_map_view v;
    purr_map_view_none(&v);
    return purr_map_find_in(&v, m, k, probe);
}

// Entry `i` of the map `v` last found a key in, to read: as purr_map_entry.
static inline const void *purr_map_view_entry(purr_map_view *v, const int32_t i, const purr_map_kind *k)
{
    return purr_list_view_at(&v->entries, (uint32_t)i, k->entry_size);
}

// The entry for `probe`: the one that has it, or a new live one at the end,
// zeroed but for being live, whose key the caller writes (`*added` says
// which). NULL when the map is as big as one gets.
void *purr_map_insert(purr_map *m, const purr_map_kind *k, const void *probe, uint32_t where, bool *added);

// Removes entry `i`: out of the index, then zeroed but for its negated order.
// Release its text first.
void purr_map_erase(purr_map *m, const purr_map_kind *k, int32_t i, uint32_t where);

// Removes every entry. Release their text first.
void purr_map_clear(purr_map *m, const purr_map_kind *k);

// A copy in the scratch area: a map taken out of a field or variable.
purr_map purr_map_copy(purr_map m, const purr_map_kind *k);

// Assigning: `value`'s entries and index, copied if `to` is part of a world,
// or `value` itself otherwise. Release the old entries' text first, and own
// the new ones' after.
void purr_map_set(purr_map *to, purr_map value, const purr_map_kind *k, uint32_t where);

// A map just copied into a world: its lists in blocks of the world's own. Own
// its entries' text after.
void purr_map_own(purr_map *m, const purr_map_kind *k, uint32_t where);
void purr_map_capture(purr_map *m, const purr_map_kind *k, purr_heaps *dst, uint32_t where);

// A world's map leaving it. Release its entries' text first.
void purr_map_release(purr_map *m, uint32_t where);
