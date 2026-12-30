#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "purr/delta.h"
#include "purr/jobs.h"
#include "purr/net.h"
#include "purr/page.h"

// Shared object store: columnar (SoA), paged, copy-on-write storage for
// `shared struct` instances, laid out like an archetype's purr_table.
//
// Each object is addressed by a 1-based uint32_t handle (0 = null). Slot
// `idx = id - 1` lives in chunk `idx >> PURR_STORE_SHIFT` at row
// `idx & PURR_STORE_MASK`.
//
// Columns in `pages` (stride `total_cols = data_cols + 2`):
//   0 .. data_cols - 1 : data lanes (4-byte lanes, or purr_lane_width; hashed, packed, delta'd, COW)
//   data_cols          : alive bitmap (1 bit/slot, 64-bit words; hashed, packed, delta'd, COW)
//   data_cols + 1      : refcounts (uint32_t/slot; COW-shared on snapshot copy, NOT hashed/packed/delta'd,
//                        rebuilt deterministically on unpack from all live references)
//   data_cols + 2, + 3 : in a `marked` store, when each object was made or last jumped, and the object it took the place of
//                        (uint32_t/slot; as the refcounts, never hashed/packed/delta'd: only what a frame shows goes by
//                        them, purr_store_rows_between)
//
// Free-slot allocation always takes the lowest free slot (from `alive` via
// per-chunk word masks and a chunk bitmap), so slot placement is 100%
// deterministic from `alive` alone with no free-list order to serialize.
//
// Deferred reclamation (DRC): newly allocated slots and slots whose refcount
// reaches 0 are recorded in `zct` and only reclaimed in `purr_store_reclaim`
// at system/handler end, after all local references are gone. Therefore local
// variables never need refcount traffic and can never observe a reused slot.

#define PURR_STORE_SHIFT 10u
#define PURR_STORE_CHUNK (1u << PURR_STORE_SHIFT)
#define PURR_STORE_MASK (PURR_STORE_CHUNK - 1u)
#define PURR_STORE_BITMAP_WORDS (PURR_STORE_CHUNK / 64u)

typedef struct purr_store_desc {
    uint32_t data_cols;
    const uint32_t *col_sizes;
    uint32_t total_cols; // data_cols + 2 (alive bitmap, refcounts), + 2 in a marked one
    bool marked;         // Frames show its objects between the match's last two ticks
} purr_store_desc;

typedef struct purr_store {
    uint32_t count;            // 1 + highest alive slot (0 when empty)
    uint32_t chunks;           // Allocated chunks
    uint32_t last_room;        // Capacity of the last chunk (4..1024 when chunks == 1, else 1024)
    uint32_t room;             // Allocated chunk slots in `pages`, `rcols`, `wcols`, `chunk_free_mask`
    uint32_t live_count;       // Number of alive objects
    uint32_t first_free_chunk; // Lowest chunk with a free slot, or `chunks` when all are full
    purr_page **pages;         // [chunk * total_cols + col]
    uint8_t ***rcols;          // [col][chunk] -> purr_page_data(page), always valid for reading
    uint8_t ***wcols;          // [col][chunk] -> purr_page_data(page) when owned & dirty (refs==1), else NULL
    uint8_t **rslab;           // Backing array for rcols (total_cols * room)
    uint8_t **wslab;           // Backing array for wcols (total_cols * room)
    uint16_t *chunk_free_mask; // [chunk] bit w (0..15) set iff alive word w has a free slot
    uint64_t *has_free;        // [(room + 63) / 64] bit c set iff chunk_free_mask[c] != 0
    uint32_t *zct;             // Zero-count / newly-allocated candidate slots awaiting reclaim
    uint32_t zct_count;
    uint32_t zct_room;
    uint32_t collect_at;       // Live objects past which rings are looked for again (store.c). Hashed, packed, delta'd
    uint32_t stamp;            // The mark of what's made now: counted up as a tick starts and as it ends
} purr_store;

// Thread-local active world's stores array, for generated own/release/list helpers that don't take `purr_world *`.
extern PURR_THREAD_LOCAL purr_store *purr_active_stores;

static inline void purr_stores_use(purr_store *stores)
{
    purr_active_stores = stores;
}

static inline purr_store *purr_store_active(const uint32_t index)
{
    return purr_active_stores ? &purr_active_stores[index] : NULL;
}

// An object of the world the server has confirmed, beside the one a frame shows: what a view takes `verified` is a copy
// whose references say so in their top bit, as its text and lists do (purr/text.h, PURR_IN_VERIFIED), and reading one
// goes to that world's stores. No store has that many objects, so nothing else is taken for one, and none of the
// functions below changes or counts it.
#define PURR_STORE_CONFIRMED 0x80000000u
extern PURR_THREAD_LOCAL const purr_store *purr_confirmed_stores;

static inline void purr_stores_use_confirmed(const purr_store *stores)
{
    purr_confirmed_stores = stores;
}

static inline uint32_t purr_store_confirmed(const uint32_t id)
{
    return id ? id | PURR_STORE_CONFIRMED : 0u;
}

// Whether two references are to one object, whichever of the two worlds each reads it in.
static inline bool purr_store_same(const uint32_t a, const uint32_t b)
{
    return ((a ^ b) & ~PURR_STORE_CONFIRMED) == 0u;
}

// The objects a value going into bytes refers to, or one read back from them: each once, in the order it's first met, so
// a value says one by its number there (1 and up) and two names for one object stay that. `done` is how many of them had
// their own fields written or read, which can add more. In the scratch area, for as long as the value takes.
typedef struct purr_object_ref {
    uint32_t store, id;
} purr_object_ref;

typedef struct purr_object_refs {
    purr_object_ref *items;
    uint32_t count, room, done;
    uint32_t *places, mask; // Which number an object has, by its hash: 0 where there's none
} purr_object_refs;

// Adds one that's new, as reading does.
void purr_object_refs_add(purr_object_refs *refs, uint32_t store, uint32_t id);
// The number of object `id` of `store`, added if it's new.
uint32_t purr_object_refs_number(purr_object_refs *refs, uint32_t store, uint32_t id);

// Active rows in chunk `c`.
static inline uint32_t purr_store_chunk_rows(const purr_store *st, const uint32_t chunk)
{
    const uint32_t base = chunk << PURR_STORE_SHIFT;
    if (base >= st->count) return 0u;
    const uint32_t left = st->count - base;
    return left < PURR_STORE_CHUNK ? left : PURR_STORE_CHUNK;
}

// Alive bitmap bytes in use for `rows` rows.
static inline uint32_t purr_store_bitmap_bytes(const uint32_t rows)
{
    return ((rows + 63u) >> 6) * 8u;
}

// Capacity of chunk `chunk` in slots.
static inline uint32_t purr_store_chunk_cap(const purr_store *st, const uint32_t chunk)
{
    return chunk + 1u == st->chunks ? st->last_room : PURR_STORE_CHUNK;
}

// Makes chunk `chunk`'s column `col` owned by this store (COW if shared) and dirty, returning its data pointer.
// Safe to call concurrently from multiple threads as long as each thread owns a disjoint set of chunks!
// Taking only the three per-chunk pointers lets the compiler keep `st->count`, `st->rcols`, and `st->wcols`
// loop-invariant in registers across hot loops.
#if defined(__GNUC__) || defined(__clang__)
#define PURR_STORE_COLD __attribute__((noinline, cold))
#else
#define PURR_STORE_COLD
#endif

PURR_STORE_COLD uint8_t *purr_store_own_page(purr_page **page_slot, uint8_t **rcol_slot, uint8_t **wcol_slot);

static inline uint8_t *purr_store_own_col(purr_store *st, const purr_store_desc *desc, const uint32_t col,
                                          const uint32_t chunk)
{
    return purr_store_own_page(&st->pages[(size_t)chunk * desc->total_cols + col],
                               &st->rcols[col][chunk], &st->wcols[col][chunk]);
}

// Slow paths for allocation, ZCT push, trim, and reclamation.
PURR_STORE_COLD uint32_t purr_store_alloc_slow(purr_store *st, const purr_store_desc *desc, bool push_zct);
PURR_STORE_COLD void purr_store_zct_push_slow(purr_store *st, uint32_t slot);
PURR_STORE_COLD void purr_store_trim_slow(purr_store *st, const purr_store_desc *desc);
PURR_STORE_COLD void purr_store_reclaim_slow(purr_store *st, const purr_store_desc *desc,
                                             void (*drop_fields)(void *ctx, uint32_t id), void *ctx);

// Fast inline ZCT push.
static inline void purr_store_zct_push(purr_store *st, const uint32_t slot)
{
    if (__builtin_expect(st->zct_count < st->zct_room, 1)) {
        st->zct[st->zct_count++] = slot;
        return;
    }
    purr_store_zct_push_slow(st, slot);
}

// Fast inline check whether `id` is currently alive.
static inline bool purr_store_is_alive(const purr_store *st, const purr_store_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (idx >= st->count) return false;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t in = idx & PURR_STORE_MASK;
    const uint64_t *bits = (const uint64_t *)(const void *)st->rcols[desc->data_cols][c];
    return (bits[in >> 6] >> (in & 63u)) & 1u;
}

// Fast inline column read pointer (NULL if id == 0 or out of bounds).
static inline const uint8_t *purr_store_read_at(const purr_store *st, const uint32_t col, const uint32_t size,
                                                const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return NULL;
    return st->rcols[col][idx >> PURR_STORE_SHIFT] + (size_t)(idx & PURR_STORE_MASK) * size;
}

// Fast inline column write pointer (NULL if id == 0 or out of bounds).
static inline uint8_t *purr_store_write_at(purr_store *st, const purr_store_desc *desc, const uint32_t col,
                                           const uint32_t size, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return NULL;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    uint8_t *base = st->wcols[col][c];
    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, desc, col, c);
    return base + (size_t)(idx & PURR_STORE_MASK) * size;
}

// Marks object `id` of a marked store as made now (`from` 0), or as having jumped (`from` PURR_STORE_JUMPED): a frame doesn't
// show it between where it was and where it is (purr_store_rows_between).
#define PURR_STORE_JUMPED UINT32_MAX

static inline void purr_store_mark(purr_store *st, const purr_store_desc *desc, const uint32_t id, const uint32_t from)
{
    const uint32_t col = desc->data_cols + 2u;
    uint32_t *const at = (uint32_t *)(void *)purr_store_write_at(st, desc, col, 4u, id);
    if (__builtin_expect(at == NULL, 0)) return;
    *at = st->stamp;
    *(uint32_t *)(void *)purr_store_write_at(st, desc, col + 1u, 4u, id) = from;
}

// Object `id`, of a marked store, takes the place that `was` has: one made this tick is shown on its way from there, as the
// place's value is where nothing is shared. Whether it is, so what the two hold in the same fields is too.
static inline bool purr_store_follow(purr_store *st, const purr_store_desc *desc, const uint32_t id, const uint32_t was)
{
    const uint32_t col = desc->data_cols + 2u;
    if (id == was) return false;
    const uint32_t *const made = (const uint32_t *)(const void *)purr_store_read_at(st, col, 4u, id);
    const uint32_t *const had = (const uint32_t *)(const void *)purr_store_read_at(st, col, 4u, was);
    if (!made || !had || *made != st->stamp) return false;
    if (*(const uint32_t *)(const void *)purr_store_read_at(st, col + 1u, 4u, id)) return false; // It has one, or jumped
    const uint32_t from = *had == st->stamp ? *(const uint32_t *)(const void *)purr_store_read_at(st, col + 1u, 4u, was) : was;
    if (!from) return false;
    *(uint32_t *)(void *)purr_store_write_at(st, desc, col + 1u, 4u, id) = from;
    return true;
}

// Fast inline refcount retain/release/assign.
static inline void purr_store_retain(purr_store *st, const purr_store_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, desc, rc_col, c);
    ((uint32_t *)(void *)base)[idx & PURR_STORE_MASK]++;
}

static inline void purr_store_release(purr_store *st, const purr_store_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, desc, rc_col, c);
    uint32_t *r = &((uint32_t *)(void *)base)[idx & PURR_STORE_MASK];
    if (__builtin_expect(*r > 0u && --(*r) == 0u, 0)) purr_store_zct_push(st, idx);
}

static inline void purr_store_free_now(purr_store *st, const purr_store_desc *desc, const uint32_t idx)
{
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t in = idx & PURR_STORE_MASK;
    const uint32_t alive_col = desc->data_cols;
    const uint32_t w = in >> 6;
    const uint64_t bit = UINT64_C(1) << (in & 63u);
    uint8_t *abase = st->wcols[alive_col][c];
    if (__builtin_expect(!abase, 0)) abase = purr_store_own_col(st, desc, alive_col, c);
    uint64_t *bits = (uint64_t *)(void *)abase;
    if (__builtin_expect(!(bits[w] & bit), 0)) return;
    bits[w] &= ~bit;
    st->live_count--;
    st->chunk_free_mask[c] |= (uint16_t)(1u << w);
    st->has_free[c >> 6] |= UINT64_C(1) << (c & 63u);
    if (c < st->first_free_chunk) st->first_free_chunk = c;
    for (uint32_t k = 0; k < desc->data_cols; k++) {
        const uint32_t sz = desc->col_sizes[k];
        uint8_t *dbase = st->wcols[k][c];
        if (__builtin_expect(!dbase, 0)) dbase = purr_store_own_col(st, desc, k, c);
        if (sz == 4u) ((uint32_t *)(void *)dbase)[in] = 0u;
        else memset(dbase + (size_t)in * sz, 0, sz);
    }
    if (__builtin_expect(idx + 1u == st->count, 0)) purr_store_trim_slow(st, desc);
}

static inline void purr_store_release_now(purr_store *st, const purr_store_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, desc, rc_col, c);
    uint32_t *r = &((uint32_t *)(void *)base)[idx & PURR_STORE_MASK];
    if (__builtin_expect(*r > 0u && --(*r) == 0u, 0)) purr_store_free_now(st, desc, idx);
}

static inline void purr_store_assign(purr_store *st, const purr_store_desc *desc, uint32_t *slot_id,
                                     const uint32_t new_id)
{
    const uint32_t old_id = *slot_id;
    if (old_id == new_id) return;
    *slot_id = new_id;
    if (new_id) purr_store_retain(st, desc, new_id);
    if (old_id) purr_store_release(st, desc, old_id);
}

static inline void purr_store_assign_now(purr_store *st, const purr_store_desc *desc, uint32_t *slot_id,
                                         const uint32_t new_id)
{
    const uint32_t old_id = *slot_id;
    if (old_id == new_id) return;
    *slot_id = new_id;
    if (new_id) purr_store_retain(st, desc, new_id);
    if (old_id) purr_store_release_now(st, desc, old_id);
}

// Takes ownership of a freshly allocated object (which already has refs == 1), replacing `*slot_id`.
static inline void purr_store_take_owned(purr_store *st, const purr_store_desc *desc, uint32_t *slot_id,
                                         const uint32_t new_id, const bool immediate)
{
    const uint32_t old_id = *slot_id;
    *slot_id = new_id;
    if (old_id) {
        if (immediate) purr_store_release_now(st, desc, old_id);
        else purr_store_release(st, desc, old_id);
    }
}

// Fast inline allocation of the lowest free slot (returns 1-based id).
static inline uint32_t purr_store_alloc_raw(purr_store *st, const purr_store_desc *desc, const bool push_zct)
{
    const uint32_t c = st->first_free_chunk;
    if (__builtin_expect(c < st->chunks, 1)) {
        uint8_t *alive_base = st->wcols[desc->data_cols][c];
        if (__builtin_expect(alive_base != NULL, 1)) {
            const uint32_t cap = purr_store_chunk_cap(st, c);
            const uint32_t w = (uint32_t)__builtin_ctz((unsigned)st->chunk_free_mask[c]);
            uint64_t *bits = (uint64_t *)(void *)alive_base;
            const uint64_t word = bits[w];
            const uint32_t bit = (uint32_t)__builtin_ctzll(~word);
            const uint64_t next = word | (UINT64_C(1) << bit);
            bits[w] = next;
            const uint32_t word_cap = cap - (w << 6);
            const uint64_t full = word_cap >= 64u ? UINT64_MAX : (UINT64_C(1) << word_cap) - 1u;
            if ((next & full) == full) {
                st->chunk_free_mask[c] &= (uint16_t)~(1u << w);
                if (st->chunk_free_mask[c] == 0u) {
                    st->has_free[c >> 6] &= ~(UINT64_C(1) << (c & 63u));
                    // Advance first_free_chunk
                    uint32_t g = c >> 6;
                    const uint32_t groups = (st->chunks + 63u) >> 6;
                    uint32_t fc = st->chunks;
                    for (; g < groups; g++) {
                        if (st->has_free[g]) {
                            fc = (g << 6) | (uint32_t)__builtin_ctzll(st->has_free[g]);
                            break;
                        }
                    }
                    st->first_free_chunk = fc;
                }
            }
            const uint32_t slot = (c << PURR_STORE_SHIFT) | (w << 6) | bit;
            if (slot >= st->count) st->count = slot + 1u;
            st->live_count++;
            if (push_zct) purr_store_zct_push(st, slot);
            if (desc->marked) purr_store_mark(st, desc, slot + 1u, 0u);
            return slot + 1u;
        }
    }
    return purr_store_alloc_slow(st, desc, push_zct);
}

static inline uint32_t purr_store_alloc(purr_store *st, const purr_store_desc *desc)
{
    return purr_store_alloc_raw(st, desc, true);
}

static inline uint32_t purr_store_alloc_owned(purr_store *st, const purr_store_desc *desc)
{
    const uint32_t id = purr_store_alloc_raw(st, desc, false);
    const uint32_t idx = id - 1u;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, desc, rc_col, c);
    ((uint32_t *)(void *)base)[idx & PURR_STORE_MASK] = 1u;
    return id;
}

// Reclaims all dead slots in `zct`. Fast inline check when nothing is pending.
static inline void purr_store_reclaim(purr_store *st, const purr_store_desc *desc,
                                      void (*drop_fields)(void *ctx, uint32_t id), void *ctx)
{
    if (__builtin_expect(st->zct_count != 0u, 0)) purr_store_reclaim_slow(st, desc, drop_fields, ctx);
}

// Gather share for a shared object handle: chunks map 1-to-1 to shares mod 64,
// so two threads processing different shares never touch the same chunk or page.
static inline uint32_t purr_store_gather_share(const uint32_t id)
{
    if (!id) return PURR_GATHER_NOWHERE;
    return ((id - 1u) >> PURR_STORE_SHIFT) & (PURR_GATHER_SHARES - 1u);
}

// World lifecycle operations.
void purr_store_free(purr_store *st, const purr_store_desc *desc);
void purr_store_copy(purr_store *to, const purr_store *from, const purr_store_desc *desc);
uint64_t purr_store_hash(uint64_t h, const purr_store *st, const purr_store_desc *desc);
void purr_store_stale(const purr_store *st, const purr_store_desc *desc, purr_stale_pages *s);

// Every object nothing refers to is up for reclaim, for a world made from bytes that can have some (platform's
// purr/migrate.h): in a match's own each is told as its last reference goes.
void purr_store_unnamed(purr_store *st, const purr_store_desc *desc);
uint32_t purr_store_packed_size(const purr_store *st, const purr_store_desc *desc);
void purr_store_pack(const purr_store *st, const purr_store_desc *desc, purr_writer *w);
bool purr_store_unpack(purr_store *st, const purr_store_desc *desc, purr_reader *r);

void purr_store_pack_delta(const purr_store *st, const purr_store *base, const purr_store_desc *desc,
                           purr_delta_writer *d);
bool purr_store_unpack_delta(purr_store *st, const purr_store *base, const purr_store_desc *desc,
                             purr_delta_reader *d);
void purr_store_hash_pages(const purr_store *st, const purr_store_desc *desc, purr_writer *w);
void purr_store_need_pages(const purr_store *base, const purr_store_desc *desc, purr_needs *n);

// Unpack helper: resets all refcounts to 0 (fresh owned pages) before rebuilding, and
// validates that a referenced `id` is alive while incrementing its refcount.
void purr_store_reset_refs(purr_store *st, const purr_store_desc *desc);
bool purr_store_add_ref_checked(purr_store *st, const purr_store_desc *desc, uint32_t id);

// What a frame reads objects in while it shows the match between its last two ticks: a store that is `now`'s, but for the
// columns of a chunk that changed since `before` and that blend, which are the frame's own, in the scratch area. It's a
// copy of `now`'s struct, and code purrc writes for the type sets the values (purr_between_<Type>).
//
// The rows of a chunk to blend, a bit each: those that are one object in both, which didn't jump, and those that took the
// place of one there was (`others`, which `from` has the ids of, by row).
typedef struct purr_store_rows {
    uint64_t at[PURR_STORE_BITMAP_WORDS], others[PURR_STORE_BITMAP_WORDS];
    const uint32_t *from; // NULL where there are no others
} purr_store_rows;

// ...of chunk `c`; false when there's none.
bool purr_store_rows_between(purr_store_rows *rows, const purr_store *before, const purr_store *now, const purr_store_desc *desc,
                             uint32_t c);
// What column `col` had before for each of `rows`, by the row it has now.
const uint8_t *purr_store_before_col(const purr_store_rows *rows, const purr_store *before, const purr_store *now,
                                     const purr_store_desc *desc, uint32_t col, uint32_t c);
// Column `col` of chunk `c` of `to` as the frame's own, with what `now` has there.
uint8_t *purr_store_between_col(purr_store *to, const purr_store *now, const purr_store_desc *desc, uint32_t col, uint32_t c);

// Whether column `col` of chunk `c` may have other values in it than before.
static inline bool purr_store_col_changed(const purr_store *before, const purr_store *now, const uint32_t col, const uint32_t c)
{
    return c >= before->chunks || before->rcols[col][c] != now->rcols[col][c];
}

// Goes through `rows`: `i` is each one's.
#define PURR_STORE_EACH_ROW(rows, i)                                                                    \
    for (uint32_t purr_word = 0u; purr_word < PURR_STORE_BITMAP_WORDS; purr_word++)                     \
        for (uint64_t purr_bits = (rows).at[purr_word]; purr_bits; purr_bits &= purr_bits - 1u)         \
            for (uint32_t i = purr_word << 6 | (uint32_t)__builtin_ctzll(purr_bits), purr_once = 1u;    \
                 purr_once; purr_once = 0u)

// Frees the rings of the `can_cycle` stores: objects held only by each other (store.c says how and when).
#define PURR_STORE_COLLECT_FIRST 256u // Live objects no game with fewer is ever looked through for

// How many objects may live before rings are looked for again, with `live` of them in use now
uint32_t purr_store_collect_limit(uint32_t live);

// Whether `live` objects are enough to look for rings. Also brings the limit down once most of them were freed by their
// counts, so a match that shrank doesn't keep rings up to its old size.
static inline bool purr_store_collect_due(uint32_t *collect_at, const uint32_t live)
{
    if (__builtin_expect(live < *collect_at / 3u && *collect_at > PURR_STORE_COLLECT_FIRST, 0)) {
        *collect_at = purr_store_collect_limit(live);
    }
    return live > (*collect_at ? *collect_at : PURR_STORE_COLLECT_FIRST);
}

typedef void (*purr_store_edge_fn)(void *cc, uint32_t child_store, uint32_t child_id);
typedef void (*purr_store_visit_fn)(void *ctx, uint32_t id, purr_store_edge_fn edge, void *cc);
typedef void (*purr_store_drop_fn)(void *ctx, uint32_t id);

typedef struct purr_store_cycle_hooks {
    const purr_store_desc *desc;
    purr_store_visit_fn visit_same_scc; // Visits outgoing references within the same SCC (NULL if !can_cycle)
    purr_store_drop_fn drop_fields;     // Releases all owned fields of object `id`
    int32_t scc;                        // SCC id, or -1 if !can_cycle
} purr_store_cycle_hooks;

bool purr_store_collect_cycles(purr_store *stores, uint32_t store_count,
                               const purr_store_cycle_hooks *hooks, void *ctx);
