#include "purr/index.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "purr/page.h"
#include "purr/time.h"

// Cells on an axis of a grid at most, so the cells of a box can be counted in
// 64 bits.
#define MAX_CELLS (1u << 21)
// Results a search orders by inserting each in turn.
#define FEW 32u

struct purr_index {
    purr_index_fast fast;
    uint32_t dims;
    uint32_t count;  // Entries added
    uint32_t finite; // Of them, those with every key a number
    uint32_t always; // And those with a key that's no number
    uint32_t room;   // Entries the arrays below have room for
    bool built;
    uint64_t *ordinals;        // Every entry's, as added
    uint64_t *finite_ordinals; // The finite entries', as added: an entry's number is its place here
    uint64_t *always_ordinals; // The others', as added
    double *keys;              // The finite entries' keys, `dims` each, as added

    uint32_t built_room; // Finite entries the arrays below have room for
    // 1 key: the finite entries' keys in ascending order (-0 as 0), and their numbers, ascending among equal keys
    // 2 or 3: by cell, and in the order added in a cell, their keys, `dims` each, and their numbers
    double *built_keys;
    uint32_t *built_entries;

    // The grid: an axis's cell of x is (x / 2 - low) * scale, rounded down, and within 0 .. cells - 1. A cell's
    // number is x + cells[0] * (y + cells[1] * z), so a row of cells along x is a run of the built arrays.
    double low[3], scale[3];
    uint32_t cells[3];
    uint32_t total; // Cells, at most twice the finite entries (exact keys: slots)
    uint32_t starts_room;
    uint32_t *starts; // Where each cell's entries start in the built arrays, and where the last one's end

    // Exact keys (purr_index_begin_exact): `exact` whole numbers an entry, every entry's as added in `whole`, and
    // its `dims` doubles (0 to 3) in `keys`, every entry's too (an entry's number is its place in `ordinals`).
    // Built: the entries by the slot their whole numbers' hash is in (`mask`: slots - 1), each slot's in the order
    // added, with their hashes, whole numbers, doubles (built_keys) and numbers (built_entries); `starts` as above
    uint32_t exact; // 0: an index of doubles
    uint32_t mask;
    size_t whole_room, built_whole_room; // In whole numbers
    uint32_t hashes_room;
    int64_t *whole;
    int64_t *built_whole;
    uint64_t *built_hashes;

    uint32_t holders; // Whoever holds it (purr_index_share): the last to free it does

    // A followed index (purr_index_begin_followed): entries that are put, moved and dropped one at a time. Each
    // group of ordinals has a run of places, one an ordinal, so an entry is found by its ordinal with no search;
    // the entries of a slot (their hash's, as above) are a ring through `next` and `prev`, kept ascending by
    // ordinal for small buckets and monotone puts, and marked PURR_IX_HEAD_UNSORTED in `heads[slot]` on deep
    // middle inserts into large buckets so searches sort lazily only when that bucket is actually queried.
    bool followed;
    uint64_t changes;
    uint32_t live;                               // Entries it has
    struct followed_group *groups;               // As made
    uint32_t group_count, group_room, current;   // `current`: the group last named, plus one; 0 none
    uint32_t *group_order;                       // The groups by `first`, ascending
    uint32_t *directory, directory_slots;        // A group's number plus one by its `first`'s hash: open addressing
    purr_index_followed_entry *places; // Hash-mode 32-byte per-place entries (ordinal, hash, next, prev, state)
    purr_index_dense_entry *dense_places; // Dense-mode 16-byte per-place entries
    uint32_t place_count, place_room, dense_place_room;
    int64_t *place_whole; // `exact` a place (only when exact > 1)
    double *place_keys;   // `dims` a place
    size_t place_whole_room, place_keys_room;
    uint32_t *heads, head_room;      // Hash-mode bucket heads (place + 1 | PURR_IX_HEAD_UNSORTED)
    uint16_t *dense_heads;           // Dense 1-key direct-addressed heads (place + 1 | PURR_IX_DENSE_UNSORTED)
    int64_t dense_base;
    uint32_t dense_span, dense_room;
    bool dense, dense_failed;
};

struct followed_group {
    uint64_t first;
    uint32_t span, base; // Its ordinals' places: base .. base + span - 1
};

enum { PLACE_EMPTY, PLACE_LINKED };

_Static_assert(PLACE_EMPTY == 0 && PLACE_LINKED == 1, "dense place states match inline header");
_Static_assert(offsetof(struct purr_index, fast) == 0, "purr_index_fast must be at offset 0");

static void sync_fast(purr_index *ix)
{
    ix->fast.heads = ix->heads;
    ix->fast.dense_heads = ix->dense ? ix->dense_heads : NULL;
    ix->fast.places = ix->places;
    ix->fast.dense_places = ix->dense ? ix->dense_places : NULL;
    ix->fast.place_whole = ix->exact > 1u ? ix->place_whole : NULL;
    ix->fast.dense_base = ix->dense_base;
    ix->fast.dense_span = ix->dense ? ix->dense_span : 0u;
    ix->fast.mask = ix->mask;
    ix->fast.live = ix->live;
    ix->fast.fast_one = (uint8_t)(ix->followed && ix->built && ix->exact == 1u && ix->dims == 0u);
    ix->fast.fast_two = (uint8_t)(ix->followed && ix->built && ix->exact == 2u && ix->dims == 0u);
}

// A followed index has a power of two of slots, at least this many an entry: four bytes each, so that most searches
// of what isn't there end at an empty one, and few entries share theirs with another number's.
#define SLOTS_EACH 8u

static size_t bytes(const size_t count, const size_t size)
{
    if (size && count > SIZE_MAX / size) purr_out_of_memory();
    return count * size;
}

static bool finite(const double x)
{
    return __builtin_isfinite(x);
}

static double magnitude(const double x)
{
    return x < 0 ? -x : x;
}

purr_index *purr_index_make(void)
{
    purr_index *ix = purr_alloc_zeroed(1, sizeof *ix);
    ix->dims = 1;
    ix->holders = 1;
    return ix;
}

void purr_index_share(purr_index *ix)
{
    __atomic_add_fetch(&ix->holders, 1u, __ATOMIC_ACQ_REL);
}

bool purr_index_shared(const purr_index *ix)
{
    return __atomic_load_n(&ix->holders, __ATOMIC_ACQUIRE) > 1u;
}

void purr_index_free(purr_index *ix)
{
    if (!ix) return;
    if (__atomic_sub_fetch(&ix->holders, 1u, __ATOMIC_ACQ_REL) != 0u) return;
    free(ix->groups);
    free(ix->group_order);
    free(ix->directory);
    free(ix->places);
    free(ix->dense_places);
    free(ix->place_whole);
    free(ix->place_keys);
    free(ix->heads);
    free(ix->dense_heads);
    free(ix->ordinals);
    free(ix->finite_ordinals);
    free(ix->always_ordinals);
    free(ix->keys);
    free(ix->built_keys);
    free(ix->built_entries);
    free(ix->starts);
    free(ix->whole);
    free(ix->built_whole);
    free(ix->built_hashes);
    free(ix);
}

void purr_index_begin(purr_index *ix, const uint32_t dims)
{
    ix->dims = dims < 1 ? 1 : dims > 3 ? 3 : dims;
    ix->exact = 0;
    ix->count = ix->finite = ix->always = 0;
    ix->built = false;
    ix->followed = false;
    ix->dense = false;
    ix->dense_failed = false;
    ix->dense_base = 0;
    ix->dense_span = 0;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
    ix->fast.dense_heads = NULL;
    ix->fast.dense_places = NULL;
    ix->fast.dense_span = 0u;
}

void purr_index_begin_exact(purr_index *ix, const uint32_t exact, const uint32_t dims)
{
    ix->exact = exact < 1 ? 1 : exact > PURR_INDEX_EXACT ? PURR_INDEX_EXACT : exact;
    ix->dims = dims > 3 ? 3 : dims;
    ix->count = ix->finite = ix->always = 0;
    ix->built = false;
    ix->followed = false;
    ix->dense = false;
    ix->dense_failed = false;
    ix->dense_base = 0;
    ix->dense_span = 0;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
    ix->fast.dense_heads = NULL;
    ix->fast.dense_places = NULL;
    ix->fast.dense_span = 0u;
}

static void grow_entries(purr_index *ix)
{
    if (ix->room == UINT32_MAX) purr_out_of_memory();
    const uint32_t room = ix->room == 0 ? 64u : ix->room > UINT32_MAX / 2 ? UINT32_MAX : ix->room * 2;
    const size_t old = ix->room, now = room;
    ix->ordinals = purr_realloc(ix->ordinals, bytes(old, 8), bytes(now, 8));
    ix->finite_ordinals = purr_realloc(ix->finite_ordinals, bytes(old, 8), bytes(now, 8));
    ix->always_ordinals = purr_realloc(ix->always_ordinals, bytes(old, 8), bytes(now, 8));
    ix->keys = purr_realloc(ix->keys, bytes(old, 3 * sizeof(double)), bytes(now, 3 * sizeof(double)));
    ix->room = room;
}

void purr_index_add(purr_index *ix, const double *keys, const uint64_t ordinal)
{
    if (ix->followed) {
        const int64_t none[PURR_INDEX_EXACT] = {0};
        purr_index_put(ix, none, keys, ordinal);
        return;
    }
    if (ix->exact) {
        const int64_t none[PURR_INDEX_EXACT] = {0};
        purr_index_add_exact(ix, none, keys, ordinal);
        return;
    }
    if (ix->count == ix->room) grow_entries(ix);
    const uint32_t dims = ix->dims;
    ix->ordinals[ix->count++] = ordinal;
    bool all_finite = true;
    for (uint32_t d = 0; d < dims; d++) all_finite &= finite(keys[d]);
    if (all_finite) {
        memcpy(ix->keys + (size_t)ix->finite * dims, keys, dims * sizeof(double));
        ix->finite_ordinals[ix->finite++] = ordinal;
    } else {
        ix->always_ordinals[ix->always++] = ordinal;
    }
    ix->built = false;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
}

void purr_index_add_exact(purr_index *ix, const int64_t *whole, const double *keys, const uint64_t ordinal)
{
    if (ix->followed) {
        purr_index_put(ix, whole, keys, ordinal);
        return;
    }
    if (!ix->exact) {
        purr_index_add(ix, keys, ordinal);
        return;
    }
    if (ix->count == ix->room) grow_entries(ix);
    const uint32_t exact = ix->exact, dims = ix->dims;
    const size_t at = (size_t)ix->count * exact;
    if (at + exact > ix->whole_room) {
        const size_t twice = ix->whole_room * 2, least = (size_t)64 * exact;
        const size_t room = twice > at + exact ? twice : at + exact > least ? at + exact : least;
        ix->whole = purr_realloc(ix->whole, bytes(ix->whole_room, sizeof(int64_t)), bytes(room, sizeof(int64_t)));
        ix->whole_room = room;
    }
    memcpy(ix->whole + at, whole, exact * sizeof(int64_t));
    if (dims) memcpy(ix->keys + (size_t)ix->count * dims, keys, dims * sizeof(double)); // Room for 3 an entry
    ix->ordinals[ix->count++] = ordinal;
    ix->built = false;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
}

uint32_t purr_index_count(const purr_index *ix)
{
    return ix->followed ? ix->live : ix->count;
}

const uint64_t *purr_index_ordinals(const purr_index *ix, uint32_t *count)
{
    *count = ix->followed ? 0 : ix->count;
    return ix->followed ? NULL : ix->ordinals;
}

// ---------------------------------------------------------------------------
// Building

// A double's bits as a number that sorts as the double does, with -0 as 0.
static uint64_t sortable(const double x)
{
    const double y = x + 0.0; // -0 becomes 0
    uint64_t b;
    memcpy(&b, &y, sizeof b);
    return b >> 63 ? ~b : b | 1ull << 63;
}

// Sorts the finite entries' numbers by key, keeping the order they were added
// in among equal keys: a radix sort, 11 bits at a time, skipping the digits
// every key shares.
static void build_sorted(purr_index *ix)
{
    const uint32_t n = ix->finite;
    uint32_t *entries = ix->built_entries;
    if (n <= FEW) {
        for (uint32_t i = 0; i < n; i++) {
            uint32_t j = i;
            const uint64_t key = sortable(ix->keys[i]);
            while (j > 0 && sortable(ix->keys[entries[j - 1]]) > key) {
                entries[j] = entries[j - 1];
                j--;
            }
            entries[j] = i;
        }
    } else {
        uint64_t *key = purr_alloc(bytes(n, 2 * sizeof(uint64_t)));
        uint64_t *key_to = key + n;
        uint32_t *to = purr_alloc(bytes(n, sizeof(uint32_t)));
        for (uint32_t i = 0; i < n; i++) {
            key[i] = sortable(ix->keys[i]);
            entries[i] = i;
        }
        uint32_t counts[2048];
        for (uint32_t shift = 0; shift < 64; shift += 11) {
            memset(counts, 0, sizeof counts);
            for (uint32_t i = 0; i < n; i++) counts[key[i] >> shift & 2047u]++;
            if (counts[key[0] >> shift & 2047u] == n) continue; // Every key has this digit
            uint32_t at = 0;
            for (uint32_t c = 0; c < 2048; c++) {
                const uint32_t many = counts[c];
                counts[c] = at;
                at += many;
            }
            for (uint32_t i = 0; i < n; i++) {
                const uint32_t place = counts[key[i] >> shift & 2047u]++;
                key_to[place] = key[i];
                to[place] = entries[i];
            }
            uint64_t *const k = key;
            key = key_to;
            key_to = k;
            memcpy(entries, to, n * sizeof(uint32_t));
        }
        free(key < key_to ? key : key_to);
        free(to);
    }
    for (uint32_t i = 0; i < n; i++) ix->built_keys[i] = ix->keys[entries[i]] + 0.0;
}

// The cube root of x, in 0 .. 1, closely enough to size cells by: Newton's
// steps from a power of two, in IEEE operations only.
static double cube_root(const double x)
{
    if (!(x > 0)) return 0;
    uint64_t b;
    memcpy(&b, &x, sizeof b);
    const int e = (int)(b >> 52 & 0x7ff) - 1023;
    const int third = e >= 0 ? e / 3 : -((2 - e) / 3);
    const uint64_t yb = (uint64_t)(third + 1023) << 52;
    double y;
    memcpy(&y, &yb, sizeof y);
    for (int i = 0; i < 12; i++) y = (2.0 * y + x / (y * y)) / 3.0;
    return y;
}

// Sizes the grid's cells from the finite entries' bounding box and count, for
// about one entry a cell: an axis thinner than a cell has one cell.
static void plan_grid(purr_index *ix)
{
    const uint32_t dims = ix->dims, n = ix->finite;
    double low[3] = {0, 0, 0}, high[3] = {0, 0, 0}, half[3] = {0, 0, 0};
    for (uint32_t d = 0; d < dims; d++) low[d] = high[d] = ix->keys[d];
    for (uint32_t i = 1; i < n; i++) {
        const double *k = ix->keys + (size_t)i * dims;
        for (uint32_t d = 0; d < dims; d++) {
            if (k[d] < low[d]) low[d] = k[d];
            if (k[d] > high[d]) high[d] = k[d];
        }
    }
    // Halves, so the widest box (-DBL_MAX .. DBL_MAX) has a finite width
    bool active[3] = {false, false, false};
    double widest = 0;
    for (uint32_t d = 0; d < 3; d++) {
        ix->cells[d] = 1;
        ix->scale[d] = 0;
        ix->low[d] = 0;
        if (d >= dims) continue;
        ix->low[d] = low[d] * 0.5;
        half[d] = high[d] * 0.5 - ix->low[d];
        active[d] = half[d] > 0;
        if (half[d] > widest) widest = half[d];
    }
    for (;;) {
        uint32_t axes = 0;
        double share = 1;
        for (uint32_t d = 0; d < dims; d++) {
            if (!active[d]) continue;
            share *= half[d] / widest;
            axes++;
        }
        if (axes == 0) break;
        const double each = share / (double)n;
        const double side = widest * (axes == 1 ? each : axes == 2 ? __builtin_sqrt(each) : cube_root(each));
        bool thin = false;
        for (uint32_t d = 0; d < dims; d++) {
            if (active[d] && half[d] < side) {
                active[d] = false;
                thin = true;
            }
        }
        if (thin) continue;
        for (uint32_t d = 0; d < dims; d++) {
            if (!active[d]) continue;
            const double cells = half[d] / side; // At least 1; infinite when `side` came to 0
            ix->cells[d] = cells >= (double)MAX_CELLS ? MAX_CELLS : cells >= 1 ? (uint32_t)cells : 1u;
        }
        break;
    }
    // At most twice as many cells as entries, whatever the keys: halving the
    // axis with the most cells, when rounding or a `side` that came to 0 gave
    // more
    const uint64_t most = (uint64_t)n * 2 < UINT32_MAX - 1u ? (uint64_t)n * 2 : UINT32_MAX - 1u;
    for (;;) {
        const uint64_t total = (uint64_t)ix->cells[0] * ix->cells[1] * ix->cells[2];
        if (total <= most) {
            ix->total = (uint32_t)total;
            break;
        }
        uint32_t widest_axis = 0;
        for (uint32_t d = 1; d < dims; d++) {
            if (ix->cells[d] > ix->cells[widest_axis]) widest_axis = d;
        }
        ix->cells[widest_axis] = (ix->cells[widest_axis] + 1) / 2;
    }
    for (uint32_t d = 0; d < dims; d++) ix->scale[d] = ix->cells[d] > 1 ? (double)ix->cells[d] / half[d] : 0;
}

static uint32_t cell_of(const purr_index *ix, const uint32_t d, const double x)
{
    const uint32_t cells = ix->cells[d];
    if (cells <= 1) return 0;
    const double t = (x * 0.5 - ix->low[d]) * ix->scale[d];
    if (!(t > 0)) return 0; // Below the box, or NaN
    if (t >= (double)(cells - 1)) return cells - 1;
    return (uint32_t)t;
}

static uint32_t entry_cell(const purr_index *ix, const double *k)
{
    const uint32_t z = ix->dims > 2 ? cell_of(ix, 2, k[2]) : 0;
    return cell_of(ix, 0, k[0]) + ix->cells[0] * (cell_of(ix, 1, k[1]) + ix->cells[1] * z);
}

// The finite entries by cell, each cell's in the order added: a counting sort.
static void build_grid(purr_index *ix)
{
    const uint32_t dims = ix->dims, n = ix->finite;
    plan_grid(ix);
    const uint32_t total = ix->total;
    if (total + 1 > ix->starts_room) {
        free(ix->starts);
        ix->starts_room = total + 1;
        ix->starts = purr_alloc(bytes(ix->starts_room, sizeof(uint32_t)));
    }
    uint32_t *starts = ix->starts;
    memset(starts, 0, bytes((size_t)total + 1, sizeof(uint32_t)));
    uint32_t *cell = purr_alloc(bytes(n, sizeof(uint32_t)));
    for (uint32_t i = 0; i < n; i++) {
        cell[i] = entry_cell(ix, ix->keys + (size_t)i * dims);
        starts[cell[i] + 1]++;
    }
    for (uint32_t c = 0; c < total; c++) starts[c + 1] += starts[c];
    // Placing each entry moves its cell's start on; they're put back after
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t place = starts[cell[i]]++;
        ix->built_entries[place] = i;
        memcpy(ix->built_keys + (size_t)place * dims, ix->keys + (size_t)i * dims, dims * sizeof(double));
    }
    for (uint32_t c = total; c > 0; c--) starts[c] = starts[c - 1];
    starts[0] = 0;
    free(cell);
}

// Exact keys: a hash of an entry's whole numbers. Only which slot an entry is
// in comes of it, so only the cost of a search.
static uint64_t hash_whole(const int64_t *whole, const uint32_t exact)
{
    if (exact == 1) return purr_index_hash_one(whole[0]);
    if (exact == 2) return purr_index_hash_two(whole[0], whole[1]);
    uint64_t h = 0x9E3779B97F4A7C15ull * (exact + 1u);
    for (uint32_t i = 0; i < exact; i++) {
        h = (h ^ (uint64_t)whole[i]) * 0xBF58476D1CE4E5B9ull;
        h ^= h >> 31;
    }
    h = (h ^ (h >> 30)) * 0x94D049BB133111EBull;
    return h ^ (h >> 31);
}

// The entries by the slot of their whole numbers' hash, each slot's in the
// order added: a counting sort, as the grid's.
static void build_exact(purr_index *ix)
{
    const uint32_t n = ix->count, exact = ix->exact, dims = ix->dims;
    uint32_t slots = 1; // A power of two, at least one an entry
    while (slots < n && slots < (1u << 31)) slots <<= 1;
    ix->total = slots;
    ix->mask = slots - 1u;
    if ((size_t)slots + 1 > ix->starts_room) {
        free(ix->starts);
        ix->starts_room = slots + 1u;
        ix->starts = purr_alloc(bytes(ix->starts_room, sizeof(uint32_t)));
    }
    if (n > ix->hashes_room) {
        free(ix->built_hashes);
        ix->built_hashes = purr_alloc(bytes(n, sizeof(uint64_t)));
        ix->hashes_room = n;
    }
    if ((size_t)n * exact > ix->built_whole_room) {
        free(ix->built_whole);
        ix->built_whole_room = (size_t)n * exact;
        ix->built_whole = purr_alloc(bytes(ix->built_whole_room, sizeof(int64_t)));
    }
    uint32_t *starts = ix->starts;
    memset(starts, 0, bytes((size_t)slots + 1, sizeof(uint32_t)));
    uint64_t *hash = purr_alloc(bytes(n, sizeof(uint64_t)));
    for (uint32_t i = 0; i < n; i++) {
        hash[i] = hash_whole(ix->whole + (size_t)i * exact, exact);
        starts[(purr_index_slot(hash[i], ix->mask)) + 1]++;
    }
    for (uint32_t c = 0; c < slots; c++) starts[c + 1] += starts[c];
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t place = starts[purr_index_slot(hash[i], ix->mask)]++;
        ix->built_entries[place] = i;
        ix->built_hashes[place] = hash[i];
        memcpy(ix->built_whole + (size_t)place * exact, ix->whole + (size_t)i * exact, exact * sizeof(int64_t));
        if (dims) memcpy(ix->built_keys + (size_t)place * dims, ix->keys + (size_t)i * dims, dims * sizeof(double));
    }
    for (uint32_t c = slots; c > 0; c--) starts[c] = starts[c - 1];
    starts[0] = 0;
    free(hash);
}

// ---------------------------------------------------------------------------
// Followed indexes

static uint64_t hash_first(const uint64_t first)
{
    uint64_t h = (first ^ (first >> 29)) * 0xBF58476D1CE4E5B9ull;
    return h ^ (h >> 32);
}

void purr_index_begin_followed(purr_index *ix, const uint32_t exact, const uint32_t dims, const uint32_t room)
{
    ix->exact = exact < 1 ? 1 : exact > PURR_INDEX_EXACT ? PURR_INDEX_EXACT : exact;
    ix->dims = dims > 3 ? 3 : dims;
    ix->count = ix->finite = ix->always = 0;
    ix->built = false;
    ix->followed = true;
    ix->dense = false;
    ix->dense_failed = false;
    ix->dense_base = 0;
    ix->dense_span = 0;
    ix->live = ix->group_count = ix->current = ix->place_count = 0;
    if (ix->directory) memset(ix->directory, 0, bytes(ix->directory_slots, sizeof(uint32_t)));
    uint32_t slots = 64; // More are made as entries come (purr_index_end)
    while (slots / SLOTS_EACH < room && slots < (1u << 30)) slots <<= 1;
    if (slots > ix->head_room) {
        free(ix->heads);
        ix->heads = purr_alloc(bytes(slots, sizeof(uint32_t)));
        ix->head_room = slots;
    }
    memset(ix->heads, 0, bytes(slots, sizeof(uint32_t)));
    ix->total = slots;
    ix->mask = slots - 1u;
    sync_fast(ix);
}

bool purr_index_followed(const purr_index *ix, const uint32_t exact, const uint32_t dims)
{
    return ix->followed && ix->built && ix->exact == exact && ix->dims == dims;
}

uint64_t purr_index_changes(const purr_index *ix)
{
    return ix->changes;
}

static void *copied_into(void *dst, size_t *room, const void *from, const size_t count, const size_t size)
{
    if (!count) return dst;
    if (count > *room) {
        free(dst);
        dst = purr_alloc(bytes(count, size));
        *room = count;
    }
    memcpy(dst, from, count * size);
    return dst;
}

static void copy_groups_into(purr_index *to, const purr_index *ix, const bool was_followed)
{
    const bool same_groups = was_followed && ix->group_count > 0u
        && to->group_count == ix->group_count && to->directory_slots == ix->directory_slots
        && to->groups && ix->groups && to->group_order && ix->group_order && to->directory && ix->directory
        && memcmp(to->groups, ix->groups, (size_t)ix->group_count * sizeof *ix->groups) == 0;
    if (!same_groups) {
        size_t gr = to->group_room;
        to->groups = copied_into(to->groups, &gr, ix->groups, ix->group_count, sizeof *ix->groups);
        size_t gor = to->group_room;
        to->group_order = copied_into(to->group_order, &gor, ix->group_order, ix->group_count, sizeof(uint32_t));
        to->group_room = (uint32_t)(gr < gor ? gr : gor);
        to->group_count = ix->group_count;
        size_t dr = to->directory_slots;
        to->directory = copied_into(to->directory, &dr, ix->directory, ix->directory_slots, sizeof(uint32_t));
        to->directory_slots = ix->directory_slots;
    }
    to->place_count = ix->place_count;
}

purr_index *purr_index_copy_into(purr_index *to, const purr_index *ix)
{
    if (!to) to = purr_index_make();
    const bool was_followed = to->followed;
    to->holders = 1;
    to->current = 0;
    to->changes = 0;
    if (!ix->followed) {
        to->followed = false;
        to->built = false;
        to->dense = false;
        to->dense_failed = false;
        to->dense_base = 0;
        to->dense_span = 0;
        to->fast.fast_one = 0u;
        to->fast.fast_two = 0u;
        to->fast.dense_heads = NULL;
        to->fast.dense_places = NULL;
        to->fast.dense_span = 0u;
        return to;
    }
    const bool sparse = to->followed && to->built && ix->built && !to->dense && !ix->dense
        && to->places && to->heads && ix->heads
        && to->exact == ix->exact && to->dims == ix->dims && ix->place_count >= 64u
        && (((size_t)to->mask + 1u + (size_t)ix->mask + 1u) / 8u + to->live + ix->live) < ix->place_count / 4u;
    if (sparse) {
        if (ix->place_count > to->place_room) {
            free(to->places);
            to->places = purr_alloc_zeroed(ix->place_count, sizeof *to->places);
            to->place_room = ix->place_count;
        } else {
            if (to->live) {
                for (uint32_t s = 0; s <= to->mask; s++) {
                    const uint32_t first = to->heads[s] & PURR_IX_HEAD_MASK;
                    if (!first) continue;
                    uint32_t place = first - 1u;
                    do {
                        const uint32_t next = to->places[place].next;
                        to->places[place].state = PLACE_EMPTY;
                        place = next;
                    } while (place != first - 1u);
                }
            }
            if (ix->place_count > to->place_count) {
                memset(to->places + to->place_count, 0, bytes(ix->place_count - to->place_count, sizeof *to->places));
            }
        }
        const size_t whole_n = ix->exact > 1u ? (size_t)ix->place_count * ix->exact : 0u;
        const size_t keys_n = (size_t)ix->place_count * ix->dims;
        if (whole_n > to->place_whole_room) {
            free(to->place_whole);
            to->place_whole = purr_alloc(bytes(whole_n, sizeof(int64_t)));
            to->place_whole_room = whole_n;
        }
        if (keys_n > to->place_keys_room) {
            free(to->place_keys);
            to->place_keys = purr_alloc(bytes(keys_n, sizeof(double)));
            to->place_keys_room = keys_n;
        }
        if (ix->live) {
            for (uint32_t s = 0; s <= ix->mask; s++) {
                const uint32_t first = ix->heads[s] & PURR_IX_HEAD_MASK;
                if (!first) continue;
                uint32_t place = first - 1u;
                do {
                    to->places[place] = ix->places[place];
                    if (ix->exact > 1u) {
                        memcpy(to->place_whole + (size_t)place * ix->exact,
                               ix->place_whole + (size_t)place * ix->exact,
                               (size_t)ix->exact * sizeof(int64_t));
                    }
                    if (ix->dims) {
                        memcpy(to->place_keys + (size_t)place * ix->dims,
                               ix->place_keys + (size_t)place * ix->dims,
                               (size_t)ix->dims * sizeof(double));
                    }
                    place = ix->places[place].next;
                } while (place != first - 1u);
            }
        }
        to->followed = true;
        to->built = true;
        to->dense = false;
        to->dense_failed = ix->dense_failed;
        to->dense_base = 0;
        to->dense_span = 0;
        to->exact = ix->exact;
        to->dims = ix->dims;
        to->live = ix->live;
        to->total = ix->total;
        to->mask = ix->mask;
        copy_groups_into(to, ix, was_followed);
        size_t hr = to->head_room;
        to->heads = copied_into(to->heads, &hr, ix->heads, (size_t)ix->mask + 1u, sizeof(uint32_t));
        to->head_room = (uint32_t)hr;
        sync_fast(to);
        return to;
    }
    to->followed = true;
    to->built = ix->built;
    to->exact = ix->exact;
    to->dims = ix->dims;
    to->live = ix->live;
    to->total = ix->total;
    to->mask = ix->mask;
    copy_groups_into(to, ix, was_followed);
    if (ix->dense) {
        to->dense = true;
        to->dense_failed = false;
        to->dense_base = ix->dense_base;
        to->dense_span = ix->dense_span;
        size_t dpr = to->dense_place_room;
        to->dense_places = copied_into(to->dense_places, &dpr, ix->dense_places, ix->place_count, sizeof *ix->dense_places);
        to->dense_place_room = (uint32_t)dpr;
        size_t dhr = to->dense_room;
        to->dense_heads = copied_into(to->dense_heads, &dhr, ix->dense_heads, ix->dense_span, sizeof(uint16_t));
        to->dense_room = (uint32_t)dhr;
    } else {
        to->dense = false;
        to->dense_failed = ix->dense_failed;
        to->dense_base = 0;
        to->dense_span = 0;
        size_t pr = to->place_room;
        to->places = copied_into(to->places, &pr, ix->places, ix->place_count, sizeof *ix->places);
        to->place_room = (uint32_t)pr;
        const size_t whole_n = ix->exact > 1u ? (size_t)ix->place_count * ix->exact : 0u;
        const size_t keys_n = (size_t)ix->place_count * ix->dims;
        to->place_whole = copied_into(to->place_whole, &to->place_whole_room, ix->place_whole, whole_n, sizeof(int64_t));
        to->place_keys = copied_into(to->place_keys, &to->place_keys_room, ix->place_keys, keys_n, sizeof(double));
        size_t hr = to->head_room;
        to->heads = copied_into(to->heads, &hr, ix->heads, (size_t)ix->mask + 1u, sizeof(uint32_t));
        to->head_room = (uint32_t)hr;
    }
    sync_fast(to);
    return to;
}

purr_index *purr_index_copy(const purr_index *ix)
{
    return purr_index_copy_into(NULL, ix);
}

// A group's number plus one, or where in the directory it would go (0 there)
static uint32_t *group_slot(const purr_index *ix, const uint64_t first)
{
    const uint32_t mask = ix->directory_slots - 1u;
    uint32_t at = (uint32_t)hash_first(first) & mask;
    while (ix->directory[at] && ix->groups[ix->directory[at] - 1u].first != first) at = (at + 1u) & mask;
    return &ix->directory[at];
}

static void link_all(purr_index *ix);

static uint32_t dense_limit(const uint32_t live)
{
    const uint64_t by_live = (uint64_t)live * 16u;
    if (by_live <= 2048u) return 2048u;
    return by_live < PURR_IX_DENSE_MAX_SPAN ? (uint32_t)by_live : PURR_IX_DENSE_MAX_SPAN;
}

static bool dense_choose_range(const int64_t min_k, const int64_t max_k, const uint32_t limit,
                               const uint32_t min_span, int64_t *base_out, uint32_t *span_out)
{
    const uint64_t diff = (uint64_t)max_k - (uint64_t)min_k;
    if (diff >= limit) return false;
    int64_t base = min_k;
    if (min_k >= 0 && min_k <= 256 && diff + (uint64_t)min_k + 1u < limit) base = -1;
    const uint64_t need = (uint64_t)max_k - (uint64_t)base + 1u;
    if (need > limit) return false;
    uint64_t span = need + (need >> 5) + 16u;
    if (span < 128u) span = 128u;
    if (span < min_span) span = min_span;
    if (span > limit) span = limit;
    const uint64_t max_off = (uint64_t)INT64_MAX - (uint64_t)base;
    if (span - 1u > max_off) span = max_off + 1u;
    if (span < need) return false;
    *base_out = base;
    *span_out = (uint32_t)span;
    return true;
}

static void switch_to_hash(purr_index *ix)
{
    const int64_t old_base = ix->dense_base;
    if (ix->place_count > ix->place_room) {
        uint32_t room = ix->place_room ? ix->place_room : 64u;
        while (room < ix->place_count) {
            if (room > (1u << 30)) {
                room = ix->place_count;
                break;
            }
            room *= 2u;
        }
        free(ix->places);
        ix->places = purr_alloc(bytes(room, sizeof *ix->places));
        ix->place_room = room;
    }
    for (uint32_t i = 0; i < ix->place_count; i++) {
        const purr_index_dense_entry de = ix->dense_places[i];
        if (de.state == PLACE_EMPTY) {
            ix->places[i].state = PLACE_EMPTY;
        } else {
            ix->places[i] = (purr_index_followed_entry){
                .ordinal = de.ordinal,
                .hash = (uint64_t)(old_base + (int64_t)de.key_off),
                .next = 0u,
                .prev = 0u,
                .state = PLACE_LINKED,
            };
        }
    }
    ix->dense = false;
    ix->dense_failed = true;
    ix->dense_base = 0;
    ix->dense_span = 0;
    uint32_t slots = ix->total >= 64u ? ix->total : 64u;
    while (slots / SLOTS_EACH < ix->live && slots < (1u << 30)) slots <<= 1;
    if (slots > ix->head_room) {
        free(ix->heads);
        ix->heads = purr_alloc(bytes(slots, sizeof(uint32_t)));
        ix->head_room = slots;
    }
    ix->total = slots;
    ix->mask = slots - 1u;
    link_all(ix);
    ix->fast.heads = ix->heads;
    ix->fast.dense_heads = NULL;
    ix->fast.places = ix->places;
    ix->fast.dense_places = NULL;
    ix->fast.dense_span = 0u;
    ix->fast.mask = ix->mask;
}

static void dense_expand_for(purr_index *ix, const int64_t key)
{
    const int64_t old_base = ix->dense_base;
    const int64_t old_hi = old_base + (int64_t)(ix->dense_span - 1u);
    const int64_t min_k = key < old_base ? key : old_base;
    const int64_t max_k = key > old_hi ? key : old_hi;
    int64_t new_base = 0;
    uint32_t new_span = 0;
    const uint32_t min_span = ix->dense_span + (ix->dense_span >> 2) + 64u < PURR_IX_DENSE_MAX_SPAN
        ? ix->dense_span + (ix->dense_span >> 2) + 64u : PURR_IX_DENSE_MAX_SPAN;
    if (!dense_choose_range(min_k, max_k, dense_limit(ix->live), min_span, &new_base, &new_span)) {
        switch_to_hash(ix);
        return;
    }
    if (new_base != old_base) {
        const uint64_t shift = (uint64_t)old_base - (uint64_t)new_base;
        for (uint32_t i = 0; i < ix->place_count; i++) {
            if (ix->dense_places[i].state != PLACE_EMPTY) {
                ix->dense_places[i].key_off = (uint16_t)((uint64_t)ix->dense_places[i].key_off + shift);
            }
        }
    }
    if (new_span > ix->dense_room) {
        free(ix->dense_heads);
        ix->dense_heads = purr_alloc(bytes(new_span, sizeof(uint16_t)));
        ix->dense_room = new_span;
    }
    ix->dense_base = new_base;
    ix->dense_span = new_span;
    link_all(ix);
    ix->fast.dense_heads = ix->dense_heads;
    ix->fast.dense_base = ix->dense_base;
    ix->fast.dense_span = ix->dense_span;
}

static void ensure_place_room(purr_index *ix, const uint32_t places)
{
    if (ix->dense) {
        if (places > ix->dense_place_room) {
            uint32_t room = ix->dense_place_room ? ix->dense_place_room : 64u;
            while (room < places) room *= 2u;
            if (room > PURR_IX_DENSE_MAX_PLACES) room = PURR_IX_DENSE_MAX_PLACES;
            ix->dense_places = purr_realloc(ix->dense_places, bytes(ix->dense_place_room, sizeof *ix->dense_places),
                                            bytes(room, sizeof *ix->dense_places));
            ix->dense_place_room = room;
            ix->fast.dense_places = ix->dense_places;
        }
        return;
    }
    if (places > ix->place_room) {
        uint32_t room = ix->place_room ? ix->place_room : 64u;
        while (room < places) {
            if (room > (1u << 30)) {
                room = places;
                break;
            }
            room *= 2u;
        }
        ix->places = purr_realloc(ix->places, bytes(ix->place_room, sizeof *ix->places), bytes(room, sizeof *ix->places));
        ix->place_room = room;
        ix->fast.places = ix->places;
    }
    const size_t whole = ix->exact > 1u ? (size_t)ix->place_room * ix->exact : 0u;
    const size_t keys = (size_t)ix->place_room * ix->dims;
    if (whole > ix->place_whole_room) {
        ix->place_whole = purr_realloc(ix->place_whole, bytes(ix->place_whole_room, sizeof(int64_t)), bytes(whole, sizeof(int64_t)));
        ix->place_whole_room = whole;
        ix->fast.place_whole = ix->place_whole;
    }
    if (keys > ix->place_keys_room) {
        ix->place_keys = purr_realloc(ix->place_keys, bytes(ix->place_keys_room, sizeof(double)), bytes(keys, sizeof(double)));
        ix->place_keys_room = keys;
    }
}

void purr_index_group(purr_index *ix, const uint64_t first, const uint32_t span)
{
    if (!ix->followed) return;
    ix->current = 0;
    if (span == 0) return;
    if (ix->directory_slots) {
        const uint32_t have = *group_slot(ix, first);
        if (have) {
            struct followed_group *g = &ix->groups[have - 1u];
            if (span > g->span) {
                const uint32_t extra = span - g->span;
                if ((uint64_t)ix->place_count + extra > (1u << 30)) purr_out_of_memory();
                const uint32_t places = ix->place_count + extra;
                if (ix->dense && places > PURR_IX_DENSE_MAX_PLACES) switch_to_hash(ix);
                if (g->base + g->span == ix->place_count) {
                    ensure_place_room(ix, places);
                    if (ix->dense) memset(ix->dense_places + ix->place_count, 0, bytes(extra, sizeof *ix->dense_places));
                    else memset(ix->places + ix->place_count, 0, bytes(extra, sizeof *ix->places));
                    g->span = span;
                    ix->place_count = places;
                } else if (ix->dense) {
                    uint32_t room = ix->dense_place_room ? ix->dense_place_room : 64u;
                    while (room < places) room *= 2u;
                    if (room > PURR_IX_DENSE_MAX_PLACES) room = PURR_IX_DENSE_MAX_PLACES;
                    purr_index_dense_entry *const np = purr_alloc(bytes(room, sizeof *ix->dense_places));
                    for (uint32_t i = 0, base = 0; i < ix->group_count; i++) {
                        struct followed_group *const gr = &ix->groups[i];
                        const uint32_t old_span = gr->span, new_span = i == have - 1u ? span : old_span;
                        memcpy(np + base, ix->dense_places + gr->base, bytes(old_span, sizeof *np));
                        if (new_span > old_span) memset(np + base + old_span, 0, bytes(new_span - old_span, sizeof *np));
                        gr->base = base;
                        gr->span = new_span;
                        base += new_span;
                    }
                    free(ix->dense_places);
                    ix->dense_places = np;
                    ix->dense_place_room = room;
                    ix->place_count = places;
                    ix->fast.dense_places = np;
                    ix->built = false;
                    ix->fast.fast_one = 0u;
                    ix->fast.fast_two = 0u;
                    link_all(ix);
                } else {
                    uint32_t room = ix->place_room ? ix->place_room : 64u;
                    while (room < places) {
                        if (room > (1u << 30)) {
                            room = places;
                            break;
                        }
                        room *= 2u;
                    }
                    purr_index_followed_entry *const np = purr_alloc(bytes(room, sizeof *ix->places));
                    const size_t whole_room = ix->exact > 1u ? (size_t)room * ix->exact : 0u;
                    const size_t keys_room = (size_t)room * ix->dims;
                    int64_t *const nw = whole_room ? purr_alloc(bytes(whole_room, sizeof(int64_t))) : NULL;
                    double *const nk = keys_room ? purr_alloc(bytes(keys_room, sizeof(double))) : NULL;
                    for (uint32_t i = 0, base = 0; i < ix->group_count; i++) {
                        struct followed_group *const gr = &ix->groups[i];
                        const uint32_t old_span = gr->span, new_span = i == have - 1u ? span : old_span;
                        memcpy(np + base, ix->places + gr->base, bytes(old_span, sizeof *np));
                        if (new_span > old_span) memset(np + base + old_span, 0, bytes(new_span - old_span, sizeof *np));
                        if (nw) memcpy(nw + (size_t)base * ix->exact, ix->place_whole + (size_t)gr->base * ix->exact,
                                       bytes((size_t)old_span * ix->exact, sizeof(int64_t)));
                        if (nk) memcpy(nk + (size_t)base * ix->dims, ix->place_keys + (size_t)gr->base * ix->dims,
                                       bytes((size_t)old_span * ix->dims, sizeof(double)));
                        gr->base = base;
                        gr->span = new_span;
                        base += new_span;
                    }
                    free(ix->places);
                    ix->places = np;
                    ix->place_room = room;
                    ix->place_count = places;
                    ix->fast.places = np;
                    if (nw) {
                        free(ix->place_whole);
                        ix->place_whole = nw;
                        ix->place_whole_room = whole_room;
                        ix->fast.place_whole = nw;
                    }
                    if (nk) {
                        free(ix->place_keys);
                        ix->place_keys = nk;
                        ix->place_keys_room = keys_room;
                    }
                    ix->built = false;
                    ix->fast.fast_one = 0u;
                    ix->fast.fast_two = 0u;
                    link_all(ix);
                }
            }
            ix->current = have;
            return;
        }
    }
    // A new group: its places after the others', and its number in the directory and the order
    if ((uint64_t)ix->place_count + span > (1u << 30)) purr_out_of_memory();
    if (ix->dense && ix->place_count + span > PURR_IX_DENSE_MAX_PLACES) switch_to_hash(ix);
    if (ix->group_count == ix->group_room) {
        const uint32_t room = ix->group_room ? ix->group_room * 2u : 16u;
        if (room <= ix->group_room) purr_out_of_memory();
        ix->groups = purr_realloc(ix->groups, bytes(ix->group_room, sizeof *ix->groups), bytes(room, sizeof *ix->groups));
        ix->group_order = purr_realloc(ix->group_order, bytes(ix->group_room, sizeof(uint32_t)), bytes(room, sizeof(uint32_t)));
        ix->group_room = room;
    }
    if ((uint64_t)(ix->group_count + 1u) * 2u > ix->directory_slots) { // At most half full
        const uint32_t slots = ix->directory_slots ? ix->directory_slots * 2u : 32u;
        if (slots <= ix->directory_slots) purr_out_of_memory();
        free(ix->directory);
        ix->directory = purr_alloc_zeroed(slots, sizeof(uint32_t));
        ix->directory_slots = slots;
        for (uint32_t g = 0; g < ix->group_count; g++) *group_slot(ix, ix->groups[g].first) = g + 1u;
    }
    const uint32_t g = ix->group_count++;
    ix->groups[g] = (struct followed_group){first, span, ix->place_count};
    *group_slot(ix, first) = g + 1u;
    uint32_t at = g; // In the order: after the groups that start below it
    while (at > 0 && ix->groups[ix->group_order[at - 1u]].first > first) {
        ix->group_order[at] = ix->group_order[at - 1u];
        at--;
    }
    ix->group_order[at] = g;
    const uint32_t places = ix->place_count + span;
    ensure_place_room(ix, places);
    if (ix->dense) memset(ix->dense_places + ix->place_count, 0, bytes(span, sizeof *ix->dense_places));
    else memset(ix->places + ix->place_count, 0, bytes(span, sizeof *ix->places));
    ix->place_count = places;
    ix->current = g + 1u;
}

// The place of an ordinal in the group last named, or false
static bool place_of(const purr_index *ix, const uint64_t ordinal, uint32_t *place)
{
    if (!ix->followed || !ix->current) return false;
    const struct followed_group *g = &ix->groups[ix->current - 1u];
    if (ordinal < g->first || ordinal - g->first >= g->span) return false;
    *place = g->base + (uint32_t)(ordinal - g->first);
    return true;
}

static void ring_take_dense(purr_index *ix, const uint32_t place)
{
    purr_index_dense_ring_take(ix->dense_places, ix->dense_heads, place);
}

static void ring_put_dense(purr_index *ix, const uint32_t place, const uint32_t before)
{
    purr_index_dense_ring_put(ix->dense_places, place, before);
}

static void ring_insert_dense(purr_index *ix, const uint32_t place)
{
    purr_index_dense_ring_insert(ix->dense_places, ix->dense_heads, place);
}

purr_index_dense_edit purr_index_group_edit(purr_index *ix, const uint64_t first, const uint32_t span)
{
    purr_index_group(ix, first, span);
    if (!ix->followed || !ix->dense || !ix->current) return (purr_index_dense_edit){0};
    const struct followed_group g = ix->groups[ix->current - 1u];
    return (purr_index_dense_edit){
        .places = ix->dense_places,
        .heads = ix->dense_heads,
        .base = ix->dense_base,
        .span = ix->dense_span,
        .group_base = g.base,
        .group_span = g.span,
    };
}

void purr_index_dense_note(purr_index *ix, const int32_t live_delta, const uint64_t changes)
{
    if (!changes) return;
    ix->live = (uint32_t)((int64_t)ix->live + live_delta);
    ix->changes += changes;
    ix->built = false;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
    ix->fast.live = ix->live;
}

// An entry out of its slot's ring (hash mode)
static void ring_take(purr_index *ix, const uint32_t place)
{
    purr_index_followed_entry *e = &ix->places[place];
    uint32_t *head = &ix->heads[purr_index_slot(e->hash, ix->mask)];
    if (e->next == place) {
        *head = 0u;
        return;
    }
    const uint32_t raw = *head;
    const uint32_t first = (raw & PURR_IX_HEAD_MASK) - 1u;
    const uint32_t flags = e->prev == e->next ? 0u : (raw & PURR_IX_HEAD_UNSORTED);
    ix->places[e->prev].next = e->next;
    ix->places[e->next].prev = e->prev;
    *head = ((first == place ? e->next : first) + 1u) | flags;
}

// ...and into it, before the entry at `before` (the ring's first: at its end)
static void ring_put(purr_index *ix, const uint32_t place, const uint32_t before)
{
    purr_index_followed_entry *e = &ix->places[place];
    e->next = before;
    e->prev = ix->places[before].prev;
    ix->places[e->prev].next = place;
    ix->places[before].prev = place;
}

// O(1) insertion into a slot's ring (hash mode)
static void ring_insert(purr_index *ix, const uint32_t place)
{
    purr_index_followed_entry *e = &ix->places[place];
    uint32_t *head = &ix->heads[purr_index_slot(e->hash, ix->mask)];
    const uint32_t raw = *head;
    if (!raw) {
        e->next = e->prev = place;
        *head = place + 1u;
        e->state = PLACE_LINKED;
        return;
    }
    const uint32_t first = (raw & PURR_IX_HEAD_MASK) - 1u;
    if (raw & PURR_IX_HEAD_UNSORTED) {
        ring_put(ix, place, first);
        e->state = PLACE_LINKED;
        return;
    }
    const uint64_t ord = e->ordinal;
    const uint32_t tail = ix->places[first].prev;
    if (ord > ix->places[tail].ordinal) {
        ring_put(ix, place, first);
    } else if (ord < ix->places[first].ordinal) {
        ring_put(ix, place, first);
        *head = place + 1u;
    } else {
        uint32_t cur = tail;
        bool placed = false;
        for (uint32_t step = 0; step < 4u && cur != first; step++) {
            const uint32_t prev = ix->places[cur].prev;
            if (ix->places[prev].ordinal < ord) {
                ring_put(ix, place, cur);
                placed = true;
                break;
            }
            cur = prev;
        }
        if (!placed) {
            ring_put(ix, place, first);
            *head = (first + 1u) | PURR_IX_HEAD_UNSORTED;
        }
    }
    e->state = PLACE_LINKED;
}

void purr_index_put(purr_index *ix, const int64_t *whole, const double *keys, const uint64_t ordinal)
{
    uint32_t place;
    if (!place_of(ix, ordinal, &place)) return;
    if (ix->dense) {
        purr_index_dense_entry *e = &ix->dense_places[place];
        const uint64_t diff = (uint64_t)whole[0] - (uint64_t)ix->dense_base;
        if (e->state != PLACE_EMPTY) {
            if (diff < ix->dense_span && (uint16_t)diff == e->key_off) return;
            ring_take_dense(ix, place);
            e->state = PLACE_EMPTY;
        } else {
            ix->live++;
        }
        e->ordinal = ordinal;
        ix->changes++;
        ix->built = false;
        ix->fast.fast_one = 0u;
        ix->fast.fast_two = 0u;
        if (__builtin_expect(diff >= ix->dense_span, 0)) {
            dense_expand_for(ix, whole[0]);
            if (!ix->dense) {
                purr_index_followed_entry *he = &ix->places[place];
                he->ordinal = ordinal;
                he->hash = (uint64_t)whole[0];
                ring_insert(ix, place);
                return;
            }
            e = &ix->dense_places[place];
            e->key_off = (uint16_t)((uint64_t)whole[0] - (uint64_t)ix->dense_base);
        } else {
            e->key_off = (uint16_t)diff;
        }
        ring_insert_dense(ix, place);
        return;
    }
    const uint32_t exact = ix->exact, dims = ix->dims;
    purr_index_followed_entry *e = &ix->places[place];
    int64_t *const w = exact > 1u ? ix->place_whole + (size_t)place * exact : NULL;
    double *const k = dims ? ix->place_keys + (size_t)place * dims : NULL;
    const uint64_t hash = hash_whole(whole, exact);
    if (e->state != PLACE_EMPTY) {
        if (e->hash == hash && (exact == 1u || memcmp(w, whole, exact * sizeof(int64_t)) == 0)
            && (!dims || memcmp(k, keys, dims * sizeof(double)) == 0)) {
            return; // As it was
        }
        ring_take(ix, place);
        e->state = PLACE_EMPTY;
    } else {
        ix->live++;
    }
    if (exact > 1u) memcpy(w, whole, exact * sizeof(int64_t));
    if (dims) memcpy(k, keys, dims * sizeof(double));
    e->hash = hash;
    e->ordinal = ordinal;
    ix->changes++;
    ix->built = false;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
    ring_insert(ix, place);
}

static void drop_place(purr_index *ix, const uint32_t place)
{
    if (ix->dense) {
        purr_index_dense_entry *e = &ix->dense_places[place];
        if (e->state == PLACE_EMPTY) return;
        ring_take_dense(ix, place);
        e->state = PLACE_EMPTY;
    } else {
        purr_index_followed_entry *e = &ix->places[place];
        if (e->state == PLACE_EMPTY) return;
        ring_take(ix, place);
        e->state = PLACE_EMPTY;
    }
    ix->live--;
    ix->changes++;
    ix->built = false;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
}

void purr_index_drop(purr_index *ix, const uint64_t ordinal)
{
    uint32_t place;
    if (place_of(ix, ordinal, &place)) drop_place(ix, place);
}

bool purr_index_has(const purr_index *ix, const uint64_t first, const uint32_t offset)
{
    if (!ix->followed || !ix->live || !ix->directory_slots) return false;
    const uint32_t have = *group_slot(ix, first);
    if (!have) return false;
    const struct followed_group *g = &ix->groups[have - 1u];
    if (offset >= g->span) return false;
    return ix->dense ? ix->dense_places[g->base + offset].state != PLACE_EMPTY
                     : ix->places[g->base + offset].state != PLACE_EMPTY;
}

void purr_index_clear(purr_index *ix)
{
    if (!ix->followed || !ix->current) return;
    const struct followed_group g = ix->groups[ix->current - 1u];
    for (uint32_t i = 0; i < g.span; i++) drop_place(ix, g.base + i);
}

// Every entry into its slot's ring again, in ordinal order: the groups in theirs, each one's places in turn
static void link_all(purr_index *ix)
{
    if (ix->dense) {
        memset(ix->dense_heads, 0, bytes(ix->dense_span, sizeof(uint16_t)));
        purr_index_dense_entry *const dp = ix->dense_places;
        for (uint32_t o = 0; o < ix->group_count; o++) {
            const struct followed_group g = ix->groups[ix->group_order[o]];
            for (uint32_t place = g.base; place < g.base + g.span; place++) {
                purr_index_dense_entry *e = &dp[place];
                if (e->state == PLACE_EMPTY) continue;
                uint16_t *head = &ix->dense_heads[e->key_off];
                if (*head) {
                    ring_put_dense(ix, place, (uint32_t)(*head) - 1u);
                } else {
                    e->next = e->prev = (uint16_t)place;
                    *head = (uint16_t)(place + 1u);
                }
                e->state = PLACE_LINKED;
            }
        }
        return;
    }
    memset(ix->heads, 0, bytes((size_t)ix->mask + 1u, sizeof(uint32_t)));
    for (uint32_t o = 0; o < ix->group_count; o++) {
        const struct followed_group g = ix->groups[ix->group_order[o]];
        for (uint32_t place = g.base; place < g.base + g.span; place++) {
            purr_index_followed_entry *e = &ix->places[place];
            if (e->state == PLACE_EMPTY) continue;
            uint32_t *head = &ix->heads[purr_index_slot(e->hash, ix->mask)];
            if (*head) {
                ring_put(ix, place, *head - 1u);
            } else {
                e->next = e->prev = place;
                *head = place + 1u;
            }
            e->state = PLACE_LINKED;
        }
    }
}

static void end_followed(purr_index *ix)
{
    if (!ix->dense && ix->exact == 1u && ix->dims == 0u && !ix->dense_failed
        && ix->live >= 25u && ix->place_count <= PURR_IX_DENSE_MAX_PLACES) {
        int64_t min_k = INT64_MAX, max_k = INT64_MIN;
        for (uint32_t o = 0; o < ix->group_count; o++) {
            const struct followed_group g = ix->groups[ix->group_order[o]];
            for (uint32_t place = g.base; place < g.base + g.span; place++) {
                if (ix->places[place].state == PLACE_EMPTY) continue;
                const int64_t k = (int64_t)ix->places[place].hash;
                if (k < min_k) min_k = k;
                if (k > max_k) max_k = k;
            }
        }
        int64_t base = 0;
        uint32_t span = 0;
        if (min_k <= max_k && dense_choose_range(min_k, max_k, dense_limit(ix->live), 0u, &base, &span)) {
            if (span > ix->dense_room) {
                free(ix->dense_heads);
                ix->dense_heads = purr_alloc(bytes(span, sizeof(uint16_t)));
                ix->dense_room = span;
            }
            if (ix->place_count > ix->dense_place_room) {
                uint32_t room = ix->dense_place_room ? ix->dense_place_room : 64u;
                while (room < ix->place_count) room *= 2u;
                if (room > PURR_IX_DENSE_MAX_PLACES) room = PURR_IX_DENSE_MAX_PLACES;
                free(ix->dense_places);
                ix->dense_places = purr_alloc(bytes(room, sizeof *ix->dense_places));
                ix->dense_place_room = room;
            }
            for (uint32_t i = 0; i < ix->place_count; i++) {
                const purr_index_followed_entry fe = ix->places[i];
                if (fe.state == PLACE_EMPTY) {
                    ix->dense_places[i].state = PLACE_EMPTY;
                } else {
                    ix->dense_places[i] = (purr_index_dense_entry){
                        .ordinal = fe.ordinal,
                        .key_off = (uint16_t)(fe.hash - (uint64_t)base),
                        .next = 0u,
                        .prev = 0u,
                        .state = PLACE_LINKED,
                        .pad = 0u,
                    };
                }
            }
            ix->dense = true;
            ix->dense_base = base;
            ix->dense_span = span;
            link_all(ix);
        } else {
            ix->dense_failed = true;
        }
    }
    // Hash mode with too few slots: twice as many until there aren't, and every entry again
    if (!ix->dense && ix->live > ix->total / SLOTS_EACH && ix->total < (1u << 30)) {
        uint32_t slots = ix->total;
        while (slots / SLOTS_EACH < ix->live && slots < (1u << 30)) slots <<= 1;
        if (slots > ix->head_room) {
            free(ix->heads);
            ix->heads = purr_alloc(bytes(slots, sizeof(uint32_t)));
            ix->head_room = slots;
        }
        ix->total = slots;
        ix->mask = slots - 1u;
        link_all(ix);
    } else if (!ix->dense && ix->total > 64u && (uint64_t)ix->live * (SLOTS_EACH * 4u) < ix->total) {
        // Shrink over-provisioned hash tables (e.g. filtered queries sized from table rows) with 4x hysteresis
        // so heads stay cache-compact and sparse COW copies trigger on thaw.
        uint32_t slots = 64u;
        while (slots < ix->total && slots / SLOTS_EACH < (uint64_t)ix->live * 2u) slots <<= 1;
        if (slots < ix->total) {
            ix->total = slots;
            ix->mask = slots - 1u;
            link_all(ix);
        }
    }
    ix->built = true;
    sync_fast(ix);
}

void purr_index_end(purr_index *ix)
{
    if (ix->followed) {
        if (!ix->built) end_followed(ix); // One nothing changed is left alone: others may be searching it
        return;
    }
    const uint32_t n = ix->exact ? ix->count : ix->finite;
    if (n > ix->built_room) {
        free(ix->built_keys);
        free(ix->built_entries);
        ix->built_keys = purr_alloc(bytes(n, 3 * sizeof(double)));
        ix->built_entries = purr_alloc(bytes(n, sizeof(uint32_t)));
        ix->built_room = n;
    }
    if (n > 0) {
        if (ix->exact) build_exact(ix);
        else if (ix->dims == 1) build_sorted(ix);
        else build_grid(ix);
    }
    ix->built = true;
    ix->fast.fast_one = 0u;
    ix->fast.fast_two = 0u;
}

// ---------------------------------------------------------------------------
// Searching

static uint32_t grown(const uint32_t room, const uint64_t need)
{
    if (need > UINT32_MAX) purr_out_of_memory();
    const uint64_t twice = (uint64_t)room * 2;
    return (uint32_t)(twice > need ? (twice > UINT32_MAX ? UINT32_MAX : twice) : need);
}

// Room for `need` numbers of work, keeping the first `keep`.
static uint32_t *reserve_work(purr_index_hits *h, const uint64_t need, const uint32_t keep)
{
    if (need <= h->work_room) return h->work;
    const uint32_t room = grown(h->work_room, need);
    uint32_t *work = purr_alloc(bytes(room, sizeof(uint32_t)));
    memcpy(work, h->work, (size_t)keep * sizeof(uint32_t));
    if (h->work != h->inline_work) free(h->work);
    h->work = work;
    h->work_room = room;
    return work;
}

static uint64_t *reserve_items(purr_index_hits *h, const uint64_t need)
{
    if (need <= h->room) return h->items;
    const uint32_t room = grown(h->room, need);
    if (h->items != h->inline_items) free(h->items);
    h->items = purr_alloc(bytes(room, sizeof(uint64_t)));
    h->room = room;
    return h->items;
}

// Every entry
static void give_all(const purr_index *ix, purr_index_hits *h)
{
    if (ix->followed) { // The groups in their order, each one's places in turn
        uint64_t *items = reserve_items(h, ix->live);
        uint32_t out = 0;
        for (uint32_t o = 0; o < ix->group_count; o++) {
            const struct followed_group g = ix->groups[ix->group_order[o]];
            for (uint32_t place = g.base; place < g.base + g.span; place++) {
                if (ix->dense) {
                    if (ix->dense_places[place].state != PLACE_EMPTY) items[out++] = ix->dense_places[place].ordinal;
                } else {
                    if (ix->places[place].state != PLACE_EMPTY) items[out++] = ix->places[place].ordinal;
                }
            }
        }
        h->count = out;
        return;
    }
    uint64_t *items = reserve_items(h, ix->count);
    memcpy(items, ix->ordinals, (size_t)ix->count * sizeof(uint64_t));
    h->count = ix->count;
}

// The finite entries numbered entries[0 .. k), ascending, with the others.
static void give(const purr_index *ix, purr_index_hits *h, const uint32_t *entries, const uint32_t k)
{
    const uint32_t always = ix->always;
    uint64_t *items = reserve_items(h, (uint64_t)k + always);
    const uint64_t *fo = ix->finite_ordinals, *ao = ix->always_ordinals;
    uint32_t i = 0, j = 0, out = 0;
    while (i < k && j < always) {
        const uint64_t a = fo[entries[i]], b = ao[j];
        if (a < b) {
            items[out++] = a;
            i++;
        } else {
            items[out++] = b;
            j++;
        }
    }
    for (; i < k; i++) items[out++] = fo[entries[i]];
    for (; j < always; j++) items[out++] = ao[j];
    h->count = out;
}

// Puts h->work[0 .. k), distinct finite entries' numbers, in ascending order.
static void order(purr_index_hits *h, const uint32_t k, const uint32_t finite_count)
{
    uint32_t *e = h->work;
    uint32_t i = 1;
    while (i < k && e[i - 1] < e[i]) i++;
    if (i >= k) return; // Already
    if (k <= FEW) {
        for (; i < k; i++) {
            const uint32_t v = e[i];
            uint32_t j = i;
            while (j > 0 && e[j - 1] > v) {
                e[j] = e[j - 1];
                j--;
            }
            e[j] = v;
        }
        return;
    }
    const uint32_t words = finite_count / 32u + 1u;
    if ((uint64_t)k * 16 >= finite_count) {
        // Many of them: a bit for each finite entry, read back in order
        e = reserve_work(h, (uint64_t)k + words, k);
        uint32_t *set = e + k;
        memset(set, 0, (size_t)words * sizeof(uint32_t));
        for (uint32_t a = 0; a < k; a++) set[e[a] >> 5] |= 1u << (e[a] & 31u);
        uint32_t out = 0;
        for (uint32_t w = 0; w < words; w++) {
            uint32_t bits = set[w];
            while (bits) {
                e[out++] = w << 5 | (uint32_t)__builtin_ctz(bits);
                bits &= bits - 1;
            }
        }
        return;
    }
    // A radix sort, 11 bits at a time, over the bits an entry's number has
    e = reserve_work(h, (uint64_t)k * 2, k);
    uint32_t *from = e, *to = e + k;
    uint32_t top = 0;
    while (top < 32 && (finite_count - 1) >> top) top++;
    uint32_t counts[2048];
    for (uint32_t shift = 0; shift < top; shift += 11) {
        memset(counts, 0, sizeof counts);
        for (uint32_t a = 0; a < k; a++) counts[from[a] >> shift & 2047u]++;
        uint32_t at = 0;
        for (uint32_t c = 0; c < 2048; c++) {
            const uint32_t many = counts[c];
            counts[c] = at;
            at += many;
        }
        for (uint32_t a = 0; a < k; a++) to[counts[from[a] >> shift & 2047u]++] = from[a];
        uint32_t *const t = from;
        from = to;
        to = t;
    }
    if (from != e) memcpy(e, from, (size_t)k * sizeof(uint32_t));
}

static uint32_t first_at_least(const double *keys, const uint32_t n, const double x)
{
    uint32_t a = 0, b = n;
    while (a < b) {
        const uint32_t m = a + (b - a) / 2;
        if (keys[m] < x) a = m + 1;
        else b = m;
    }
    return a;
}

static uint32_t first_above(const double *keys, const uint32_t n, const double x)
{
    uint32_t a = 0, b = n;
    while (a < b) {
        const uint32_t m = a + (b - a) / 2;
        if (keys[m] <= x) a = m + 1;
        else b = m;
    }
    return a;
}

static void find_sorted(const purr_index *ix, const double lo, const double hi, purr_index_hits *h)
{
    const uint32_t n = ix->finite;
    const uint32_t a = first_at_least(ix->built_keys, n, lo);
    const uint32_t b = first_above(ix->built_keys, n, hi);
    if (a >= b) {
        give(ix, h, NULL, 0);
        return;
    }
    const uint32_t k = b - a;
    if (k == n && ix->always == 0) {
        give_all(ix, h);
        return;
    }
    uint32_t *e = reserve_work(h, k, 0);
    memcpy(e, ix->built_entries + a, (size_t)k * sizeof(uint32_t));
    order(h, k, n);
    give(ix, h, h->work, k);
}

static inline __attribute__((always_inline)) bool inside(const double *k, const double *lo, const double *hi,
                                                         const uint32_t dims)
{
    bool in = true;
    for (uint32_t d = 0; d < dims; d++) in &= (k[d] >= lo[d]) & (k[d] <= hi[d]);
    return in;
}

// Every finite entry, checked against the box: in the order added already.
static inline __attribute__((always_inline)) uint32_t scan(const purr_index *ix, const double *lo, const double *hi,
                                                           purr_index_hits *h, const uint32_t dims)
{
    const uint32_t n = ix->finite;
    uint32_t *e = h->work;
    uint32_t k = 0, room = h->work_room;
    for (uint32_t i = 0; i < n; i++) {
        if (!inside(ix->keys + (size_t)i * dims, lo, hi, dims)) continue;
        if (k == room) {
            e = reserve_work(h, (uint64_t)k + 1, k);
            room = h->work_room;
        }
        e[k++] = i;
    }
    return k;
}

// The entries of the box's cells that are inside the box: a run of the built
// arrays for each row of cells along x.
static inline __attribute__((always_inline)) uint32_t visit(const purr_index *ix, const uint32_t *c0,
                                                            const uint32_t *c1, const double *lo, const double *hi,
                                                            purr_index_hits *h, const uint32_t dims)
{
    uint32_t *e = h->work;
    uint32_t k = 0, room = h->work_room;
    for (uint32_t z = c0[2]; z <= c1[2]; z++) {
        for (uint32_t y = c0[1]; y <= c1[1]; y++) {
            const uint32_t row = ix->cells[0] * (y + ix->cells[1] * z);
            for (uint32_t j = ix->starts[row + c0[0]], end = ix->starts[row + c1[0] + 1]; j < end; j++) {
                if (!inside(ix->built_keys + (size_t)j * dims, lo, hi, dims)) continue;
                if (k == room) {
                    e = reserve_work(h, (uint64_t)k + 1, k);
                    room = h->work_room;
                }
                e[k++] = ix->built_entries[j];
            }
        }
    }
    return k;
}

static void find_grid(const purr_index *ix, const double *lo, const double *hi, purr_index_hits *h)
{
    const uint32_t dims = ix->dims, n = ix->finite;
    uint32_t c0[3] = {0, 0, 0}, c1[3] = {0, 0, 0};
    uint64_t cells = 1;
    for (uint32_t d = 0; d < dims; d++) {
        c0[d] = cell_of(ix, d, lo[d]);
        c1[d] = cell_of(ix, d, hi[d]);
        cells *= (uint64_t)(c1[d] - c0[d]) + 1; // At most the grid's
    }
    uint32_t k;
    if (cells * 2 >= n) {
        k = dims == 2 ? scan(ix, lo, hi, h, 2) : scan(ix, lo, hi, h, 3);
    } else {
        k = dims == 2 ? visit(ix, c0, c1, lo, hi, h, 2) : visit(ix, c0, c1, lo, hi, h, 3);
        order(h, k, n);
    }
    give(ix, h, h->work, k);
}

void purr_index_find(const purr_index *ix, const double *lo, const double *hi, purr_index_hits *out)
{
    out->count = 0;
    if (purr_index_count(ix) == 0) return;
    if (!ix->built || ix->exact) {
        give_all(ix, out);
        return;
    }
    const uint32_t dims = ix->dims;
    double wlo[3], whi[3];
    bool empty = false;
    for (uint32_t d = 0; d < dims; d++) {
        const double l = lo[d], u = hi[d];
        if (l != l || u != u) {
            give_all(ix, out);
            return;
        }
        // Widened, but an infinite side stays as it is
        const double w = ((finite(l) ? magnitude(l) : 0) + (finite(u) ? magnitude(u) : 0)) * (1.0 / 65536.0) + 1e-30;
        wlo[d] = finite(l) ? l - w : l;
        whi[d] = finite(u) ? u + w : u;
        empty |= !(wlo[d] <= whi[d]);
    }
    if (empty || ix->finite == 0) {
        give(ix, out, NULL, 0);
        return;
    }
    if (dims == 1) find_sorted(ix, wlo[0], whi[0], out);
    else find_grid(ix, wlo, whi, out);
}

// Room for one more than `k`, keeping what's found.
__attribute__((noinline)) static uint64_t *one_more(purr_index_hits *out, const uint32_t k)
{
    const uint32_t room = grown(out->room, (uint64_t)k + 1u);
    uint64_t *more = purr_alloc(bytes(room, sizeof(uint64_t)));
    memcpy(more, out->items, (size_t)k * sizeof(uint64_t));
    if (out->items != out->inline_items) free(out->items);
    out->items = more;
    out->room = room;
    return more;
}

// Sorts distinct ordinals in ascending order when a lazily-unordered bucket is queried (thread-safe, no heap allocation).
static void sort_ordinals(uint64_t *a, const uint32_t n)
{
    uint32_t i = 1u;
    while (i < n && a[i - 1u] < a[i]) i++;
    if (i >= n) return;
    if (n <= FEW) {
        for (; i < n; i++) {
            const uint64_t v = a[i];
            uint32_t j = i;
            while (j > 0u && a[j - 1u] > v) {
                a[j] = a[j - 1u];
                j--;
            }
            a[j] = v;
        }
        return;
    }
    for (uint32_t start = n / 2u; start-- > 0u;) {
        uint32_t root = start;
        const uint64_t v = a[root];
        for (;;) {
            uint32_t child = root * 2u + 1u;
            if (child >= n) break;
            if (child + 1u < n && a[child] < a[child + 1u]) child++;
            if (!(v < a[child])) break;
            a[root] = a[child];
            root = child;
        }
        a[root] = v;
    }
    for (uint32_t end = n; --end > 0u;) {
        const uint64_t v = a[end];
        a[end] = a[0];
        uint32_t root = 0u;
        for (;;) {
            uint32_t child = root * 2u + 1u;
            if (child >= end) break;
            if (child + 1u < end && a[child] < a[child + 1u]) child++;
            if (!(v < a[child])) break;
            a[root] = a[child];
            root = child;
        }
        a[root] = v;
    }
}

// A search of a followed index of one whole number and nothing else, which most are (a tile, an owner, a team).
// Each step of one number's hash can be undone, so two numbers never have the same: the hash alone says an entry
// is the number looked for.
static void find_one(const purr_index *ix, const int64_t whole, purr_index_hits *out)
{
    if (ix->dense) {
        const purr_index_dense_entry *const dp = ix->dense_places;
        const uint64_t d = (uint64_t)whole - (uint64_t)ix->dense_base;
        if (d >= ix->dense_span) return;
        const uint16_t raw = ix->dense_heads[d];
        if (!raw) return;
        const uint32_t first = (uint32_t)(raw & PURR_IX_DENSE_MASK);
        uint64_t *items = out->items;
        uint32_t k = 0, place = first - 1u;
        do {
            const purr_index_dense_entry *e = &dp[place];
            if (k == out->room) items = one_more(out, k);
            items[k++] = e->ordinal;
            place = e->next;
        } while (place != first - 1u);
        if (__builtin_expect((raw & PURR_IX_DENSE_UNSORTED) != 0u && k > 1u, 0)) sort_ordinals(items, k);
        out->count = k;
        return;
    }
    const purr_index_followed_entry *const places = ix->places;
    const uint64_t h = hash_whole(&whole, 1u);
    const uint32_t raw = ix->heads[(uint32_t)(purr_index_slot(h, ix->mask))];
    if (!raw) return;
    const uint32_t first = raw & PURR_IX_HEAD_MASK;
    uint64_t *items = out->items;
    uint32_t k = 0, place = first - 1u;
    do {
        const purr_index_followed_entry *e = &places[place];
        if (e->hash == h) {
            if (k == out->room) items = one_more(out, k);
            items[k++] = e->ordinal;
        }
        place = e->next;
    } while (place != first - 1u);
    if (__builtin_expect((raw & PURR_IX_HEAD_UNSORTED) != 0u && k > 1u, 0)) sort_ordinals(items, k);
    out->count = k;
}

// Any other search. Apart, so that the one above costs none of what this one needs.
__attribute__((noinline)) static void find_whole(const purr_index *ix, const int64_t *whole, const double *lo,
                                                 const double *hi, purr_index_hits *out)
{
    if (!ix->built || !ix->exact) {
        give_all(ix, out);
        return;
    }
    const uint32_t exact = ix->exact, dims = ix->dims;
    double wlo[3] = {0, 0, 0}, whi[3] = {0, 0, 0};
    for (uint32_t d = 0; d < dims; d++) {
        const double l = lo[d], u = hi[d];
        if (l != l || u != u) { // A NaN bound: this double is open
            wlo[d] = -__builtin_inf();
            whi[d] = __builtin_inf();
            continue;
        }
        const double w = ((finite(l) ? magnitude(l) : 0) + (finite(u) ? magnitude(u) : 0)) * (1.0 / 65536.0) + 1e-30;
        wlo[d] = finite(l) ? l - w : l;
        whi[d] = finite(u) ? u + w : u;
    }
    const uint64_t h = hash_whole(whole, exact);
    const uint32_t slot = (uint32_t)(purr_index_slot(h, ix->mask));
    if (ix->followed) { // The slot's ring (sorted lazily if marked UNSORTED)
        const uint32_t raw = ix->heads[slot];
        if (!raw) return;
        const uint32_t first = (raw & PURR_IX_HEAD_MASK) - 1u;
        uint64_t *items = out->items;
        uint32_t k = 0, place = first;
        do {
            const purr_index_followed_entry *e = &ix->places[place];
            bool in = e->hash == h;
            if (in) {
                if (exact > 1u) {
                    const int64_t *w = ix->place_whole + (size_t)place * exact;
                    for (uint32_t x = 0; x < exact; x++) in &= w[x] == whole[x];
                }
                if (dims) {
                    const double *keys = ix->place_keys + (size_t)place * dims;
                    for (uint32_t d = 0; d < dims; d++) in &= !finite(keys[d]) || ((keys[d] >= wlo[d]) & (keys[d] <= whi[d]));
                }
            }
            if (in) {
                if (k == out->room) items = one_more(out, k);
                items[k++] = e->ordinal;
            }
            place = e->next;
        } while (place != first);
        if (__builtin_expect((raw & PURR_IX_HEAD_UNSORTED) != 0u && k > 1u, 0)) sort_ordinals(items, k);
        out->count = k;
        return;
    }
    const uint32_t from = ix->starts[slot], to = ix->starts[slot + 1];
    uint64_t *items = reserve_items(out, to - from);
    uint32_t k = 0;
    // A slot's entries are in the order added, so the hits ascend
    for (uint32_t j = from; j < to; j++) {
        if (ix->built_hashes[j] != h) continue;
        const int64_t *w = ix->built_whole + (size_t)j * exact;
        bool same = true;
        for (uint32_t e = 0; e < exact; e++) same &= w[e] == whole[e];
        if (!same) continue;
        const double *keys = ix->built_keys + (size_t)j * dims;
        bool in = true;
        for (uint32_t d = 0; d < dims; d++) in &= !finite(keys[d]) || ((keys[d] >= wlo[d]) & (keys[d] <= whi[d]));
        if (in) items[k++] = ix->ordinals[ix->built_entries[j]];
    }
    out->count = k;
}

void purr_index_find_exact(const purr_index *ix, const int64_t *whole, const double *lo, const double *hi,
                           purr_index_hits *out)
{
    out->count = 0;
    if (purr_index_count(ix) == 0) return;
    if (ix->followed && ix->built && ix->exact == 1u && !ix->dims) find_one(ix, whole[0], out);
    else find_whole(ix, whole, lo, hi, out);
}

void purr_index_lock(uint32_t *lock)
{
#if defined(__wasm__) && !defined(__wasm_atomics__)
    (void)lock; // One thread
#else
    while (__atomic_exchange_n(lock, 1u, __ATOMIC_ACQUIRE)) {
        while (__atomic_load_n(lock, __ATOMIC_RELAXED)) purr_yield();
    }
#endif
}

void purr_index_unlock(uint32_t *lock)
{
#if defined(__wasm__) && !defined(__wasm_atomics__)
    (void)lock;
#else
    __atomic_store_n(lock, 0u, __ATOMIC_RELEASE);
#endif
}
