#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

// Indexes for indexed loops: a loop whose guard bounds a few numbers of each
// row (a position near a point, a cell equal to one) visits only the rows that
// can pass, and generated code finds those here. An index holds entries of 1
// to 3 keys (doubles), each with an ordinal: the entry's place in the loop's
// order, which the code adding entries gives in ascending order.
//
// A search gives every entry whose keys may lie within a box, as ordinals in
// ascending order, so the loop visits its candidates in its own order. It may
// give more than the box holds (the game's own check runs on each candidate),
// never fewer:
// - Each bound is widened by (|lo| + |hi|) * 2^-16 and 1e-30 more, so bounds
//   worked out exactly are never narrower than a float guard working them out
//   with its own rounding.
// - Entries with a key that is NaN or infinite are candidates for every search.
// - A NaN bound gives every entry. An infinite bound leaves that side open.
//   lo > hi on an axis gives only the entries with a key that's no number.
//
// With 1 key, the entries are sorted by key; with 2 or 3, they're in a uniform
// grid of about one entry a cell, each with its keys beside it to check
// against the box. A
// built index is only read by a search, so several threads can search one at
// once, each with its own purr_index_hits.

typedef struct purr_index purr_index;

// One slot in a followed index's per-ordinal table (32 bytes: single cache line per put/drop/search in hash mode).
typedef struct purr_index_followed_entry {
    uint64_t ordinal, hash;
    uint32_t next, prev;
    uint8_t state;
} purr_index_followed_entry;

// Compact 16-byte slot for dense direct-addressed 1-key followed indexes (fits 4 entries per 64B cache line,
// halves working set and copy-on-write thaw bytes, and touches 1 cache line per put/drop).
typedef struct purr_index_dense_entry {
    uint64_t ordinal;
    uint16_t key_off; // key - dense_base (< PURR_IX_DENSE_MAX_SPAN)
    uint16_t next;    // place (< PURR_IX_DENSE_MAX_PLACES)
    uint16_t prev;
    uint8_t state;
    uint8_t pad;
} purr_index_dense_entry;
_Static_assert(sizeof(purr_index_dense_entry) == 16, "dense followed entry is 16 bytes");

// Prefix of purr_index, kept in layout for inline 1-key/2-key followed-index fast paths.
typedef struct purr_index_fast {
    const uint32_t *heads;                   // Hash-mode bucket heads (place + 1 | PURR_IX_HEAD_UNSORTED)
    const uint16_t *dense_heads;             // Non-NULL iff dense 1-key mode is active (place + 1 | PURR_IX_DENSE_UNSORTED)
    const purr_index_followed_entry *places; // Hash-mode 32-byte per-place entries
    const purr_index_dense_entry *dense_places; // Dense-mode 16-byte per-place entries
    const int64_t *place_whole;              // Multi-key values (NULL when exact == 1)
    int64_t dense_base;                      // First key in dense_heads
    uint32_t dense_span;                     // Bucket count in dense_heads (<= PURR_IX_DENSE_MAX_SPAN)
    uint32_t mask;                           // Hash-mode slot mask
    uint32_t live;                           // Live entry count
    uint8_t fast_one;                        // followed && built && exact == 1 && dims == 0
    uint8_t fast_two;                        // followed && built && exact == 2 && dims == 0
} purr_index_fast;

// High bit of a followed-index head marks a multi-entry bucket whose ring is not sorted by ascending ordinal;
// searches mask it off and sort lazily only when that bucket is actually queried.
#define PURR_IX_HEAD_UNSORTED    (1u << 31)
#define PURR_IX_HEAD_MASK        0x7FFFFFFFu
#define PURR_IX_DENSE_UNSORTED   ((uint16_t)0x8000u)
#define PURR_IX_DENSE_MASK       ((uint16_t)0x7FFFu)
#define PURR_IX_DENSE_MAX_PLACES 32766u
#define PURR_IX_DENSE_MAX_SPAN   16384u

#define PURR_INDEX_INLINE 64

// What a search found: `count` ordinals at `items`, ascending. The room inside
// it lets a small search allocate nothing. It points into itself, so it stays
// where purr_index_hits_init put it while in use. `work` is the search's own.
typedef struct purr_index_hits {
    uint64_t *items;
    uint32_t count, room;
    uint32_t *work;
    uint32_t work_room;
    uint64_t inline_items[PURR_INDEX_INLINE];
    uint32_t inline_work[PURR_INDEX_INLINE * 2];
} purr_index_hits;

purr_index *purr_index_make(void);
// NULL does nothing. An index others hold too (purr_index_share) lives on for them.
void purr_index_free(purr_index *ix);

// Starts the index again, empty, with `dims` keys an entry (1 to 3; others are
// taken as the nearest). Its memory is kept for the entries to come.
void purr_index_begin(purr_index *ix, uint32_t dims);
// An entry: `dims` keys and its ordinal, greater than the last one's. On an
// index of exact keys, its doubles, with whole numbers of 0.
void purr_index_add(purr_index *ix, const double *keys, uint64_t ordinal);
// Builds the index from the entries added. Until then, a search gives every entry.
void purr_index_end(purr_index *ix);

// The entries added since purr_index_begin (a followed index's: the entries it has).
uint32_t purr_index_count(const purr_index *ix);
// Every entry's ordinal, ascending: `count` of them. A followed index (below)
// keeps no such list: NULL and 0, and a search gives them.
const uint64_t *purr_index_ordinals(const purr_index *ix, uint32_t *count);

static inline void purr_index_hits_init(purr_index_hits *h)
{
    h->items = h->inline_items;
    h->count = 0;
    h->room = PURR_INDEX_INLINE;
    h->work = h->inline_work;
    h->work_room = PURR_INDEX_INLINE * 2;
}

static inline void purr_index_hits_release(purr_index_hits *h)
{
    if (__builtin_expect(h->items != h->inline_items, 0)) free(h->items);
    if (__builtin_expect(h->work != h->inline_work, 0)) free(h->work);
}

static inline void purr_index_hits_free(purr_index_hits *h)
{
    purr_index_hits_release(h);
    purr_index_hits_init(h);
}

// The entries whose keys may lie within lo[d] .. hi[d] (inclusive) on each
// axis, as above, into `out`. An index of exact keys (below) gives every entry.
void purr_index_find(const purr_index *ix, const double *lo, const double *hi, purr_index_hits *out);

// Exact keys: an index of entries of 1 to PURR_INDEX_EXACT whole numbers (a
// chunk's place and its dimension, a team, a long packed from several), found
// by being equal to every one of them, with 0 to 3 doubles beside them that a
// search bounds as purr_index_find bounds its keys (a range the loop's guard
// also puts on the row). The entries are kept by a hash of their whole
// numbers, so a search goes through the few that share a slot with the ones it
// looks for. Its hits are exactly the entries whose whole numbers equal those
// searched for and whose doubles are each within the widened bounds or no
// number, ascending; a NaN bound leaves its double open. Which slot an entry
// is in changes the cost only. A search of an index of doubles gives every
// entry.
#define PURR_INDEX_EXACT 8

// Starts the index again, empty, with `exact` whole numbers an entry (1 to
// PURR_INDEX_EXACT; others are taken as the nearest) and `dims` doubles (0 to 3).
void purr_index_begin_exact(purr_index *ix, uint32_t exact, uint32_t dims);
// An entry: its whole numbers, its doubles and its ordinal, greater than the
// last one's. On an index of doubles, its doubles alone.
void purr_index_add_exact(purr_index *ix, const int64_t *whole, const double *keys, uint64_t ordinal);
// The entries whose whole numbers are `whole` and whose doubles may lie within
// lo[d] .. hi[d], as above, into `out`.
void purr_index_find_exact(const purr_index *ix, const int64_t *whole, const double *lo, const double *hi,
                           purr_index_hits *out);

// A key's number, and the slot it is in. One whole number is its own: equal hashes are equal numbers. Its slot is its low
// bits, turned by what is above them, so numbers in a row (a grid's tiles, the players), up to as many as there are
// slots, are each in one of their own, beside the ones before and after them; and numbers far apart, whatever is
// between them, are spread as by any hash.
static inline uint64_t purr_index_hash_one(const int64_t whole)
{
    return (uint64_t)whole;
}

// Of two, two pairs can have the same: a search compares the numbers too.
static inline uint64_t purr_index_hash_two(const int64_t k0, const int64_t k1)
{
    return (uint64_t)k0 * 0xBF58476D1CE4E5B9ull + (uint64_t)k1;
}

static inline uint32_t purr_index_slot(const uint64_t hash, const uint32_t mask)
{
    return ((uint32_t)hash ^ (uint32_t)(((hash & ~(uint64_t)mask) * 0x9E3779B97F4A7C15ull) >> 32)) & mask;
}

// Fast empty-bucket check for 1-key and 2-key followed exact-equality searches:
// returns true ONLY when the search is guaranteed to yield 0 hits, avoiding hits init/release.
static inline bool purr_index_one_empty(const purr_index *ix, const int64_t whole)
{
    const purr_index_fast *f = (const purr_index_fast *)ix;
    if (__builtin_expect(!f->fast_one, 0)) return false;
    if (!f->live) return true;
    if (__builtin_expect(f->dense_heads != NULL, 1)) {
        const uint64_t d = (uint64_t)whole - (uint64_t)f->dense_base;
        return d >= f->dense_span || f->dense_heads[d] == 0u;
    }
    const uint64_t h = purr_index_hash_one(whole);
    return f->heads[purr_index_slot(h, f->mask)] == 0u;
}

static inline bool purr_index_two_empty(const purr_index *ix, const int64_t k0, const int64_t k1)
{
    const purr_index_fast *f = (const purr_index_fast *)ix;
    if (__builtin_expect(!f->fast_two, 0)) return false;
    if (!f->live) return true;
    const uint64_t h = purr_index_hash_two(k0, k1);
    return f->heads[purr_index_slot(h, f->mask)] == 0u;
}

// Inline fast path for the common 1-key followed exact-equality search (e.g. a tile,
// owner, or team): empty buckets return without leaving the caller or touching `work`.
static inline void purr_index_find_one(const purr_index *ix, const int64_t whole, purr_index_hits *out)
{
    out->count = 0;
    const purr_index_fast *f = (const purr_index_fast *)ix;
    if (__builtin_expect(f->fast_one, 1)) {
        if (!f->live) return;
        if (__builtin_expect(f->dense_heads != NULL, 1)) {
            const uint64_t d = (uint64_t)whole - (uint64_t)f->dense_base;
            if (d >= f->dense_span) return;
            const uint16_t first = f->dense_heads[d];
            if (!first) return;
            if (__builtin_expect((first & PURR_IX_DENSE_UNSORTED) != 0u, 0)) {
                purr_index_find_exact(ix, &whole, NULL, NULL, out);
                return;
            }
            uint64_t *items = out->items;
            uint32_t k = 0, place = (uint32_t)first - 1u;
            do {
                const purr_index_dense_entry *e = &f->dense_places[place];
                if (__builtin_expect(k == out->room, 0)) {
                    purr_index_find_exact(ix, &whole, NULL, NULL, out);
                    return;
                }
                items[k++] = e->ordinal;
                place = e->next;
            } while (place != (uint32_t)first - 1u);
            out->count = k;
            return;
        }
        const uint64_t h = purr_index_hash_one(whole);
        const uint32_t first = f->heads[purr_index_slot(h, f->mask)];
        if (!first) return;
        if (__builtin_expect((first & PURR_IX_HEAD_UNSORTED) != 0u, 0)) {
            purr_index_find_exact(ix, &whole, NULL, NULL, out);
            return;
        }
        uint64_t *items = out->items;
        uint32_t k = 0, place = first - 1u;
        do {
            const purr_index_followed_entry *e = &f->places[place];
            if (e->hash == h) {
                if (__builtin_expect(k == out->room, 0)) {
                    purr_index_find_exact(ix, &whole, NULL, NULL, out);
                    return;
                }
                items[k++] = e->ordinal;
            }
            place = e->next;
        } while (place != first - 1u);
        out->count = k;
        return;
    }
    purr_index_find_exact(ix, &whole, NULL, NULL, out);
}

// Inline fast path for 2-key followed exact-equality searches (e.g. (killed, owner) or (cx, cz)).
static inline void purr_index_find_two(const purr_index *ix, const int64_t k0, const int64_t k1, purr_index_hits *out)
{
    out->count = 0;
    const purr_index_fast *f = (const purr_index_fast *)ix;
    if (__builtin_expect(f->fast_two, 1)) {
        if (!f->live) return;
        const uint64_t h = purr_index_hash_two(k0, k1);
        const uint32_t first = f->heads[purr_index_slot(h, f->mask)];
        if (!first) return;
        if (__builtin_expect((first & PURR_IX_HEAD_UNSORTED) != 0u, 0)) {
            const int64_t pair[2] = {k0, k1};
            purr_index_find_exact(ix, pair, NULL, NULL, out);
            return;
        }
        uint64_t *items = out->items;
        const int64_t *const pw = f->place_whole;
        uint32_t k = 0, place = first - 1u;
        do {
            const purr_index_followed_entry *e = &f->places[place];
            if (e->hash == h && pw[(size_t)place * 2u] == k0 && pw[(size_t)place * 2u + 1u] == k1) {
                if (__builtin_expect(k == out->room, 0)) {
                    const int64_t pair[2] = {k0, k1};
                    purr_index_find_exact(ix, pair, NULL, NULL, out);
                    return;
                }
                items[k++] = e->ordinal;
            }
            place = e->next;
        } while (place != first - 1u);
        out->count = k;
        return;
    }
    const int64_t pair[2] = {k0, k1};
    purr_index_find_exact(ix, pair, NULL, NULL, out);
}

// Followed indexes: an index of exact keys that takes in what changed instead
// of being made again, for entries that mostly stay from one use to the next
// (a world's rows, of which a tick changes a few). Its ordinals are in groups,
// each a run of them `span` long from `first` (a chunk of a table's rows),
// which the caller keeps to: groups never overlap, and an entry is put or
// dropped within the group last named. A search of one (purr_index_find_exact)
// gives what one of an index built with purr_index_add_exact from the same
// entries gives, ascending whatever order they were put in. It is changed by
// one thread with no search running, and searched by many once
// purr_index_end has been called; between a change and purr_index_end a search
// gives every entry.

// Starts the index again, empty, as a followed one, with room for about
// `room` entries before it grows.
void purr_index_begin_followed(purr_index *ix, uint32_t exact, uint32_t dims, uint32_t room);
// Whether the index is a followed one with these numbers an entry, built: one
// whose groups can be changed as they are. Otherwise it's begun again.
bool purr_index_followed(const purr_index *ix, uint32_t exact, uint32_t dims);
// The group the entries put and dropped next are in: ordinals `first` to
// `first + span - 1`. One not seen before is made, empty; an existing group
// grows if `span` exceeds its current span. On an index that isn't followed, nothing.
void purr_index_group(purr_index *ix, uint64_t first, uint32_t span);

// Writable view of a followed dense 1-key index's named group, for inline follow updates without a TU call per row.
typedef struct purr_index_dense_edit {
    purr_index_dense_entry *places; // Non-NULL iff dense 1-key mode is active and the group is ready
    uint16_t *heads;
    int64_t base;
    uint32_t span;       // Dense bucket span (<= PURR_IX_DENSE_MAX_SPAN)
    uint32_t group_base; // First place of the named group
    uint32_t group_span; // Place count of the named group
} purr_index_dense_edit;

// Prepares group `(first, span)` (like purr_index_group) and returns a direct writable handle if `ix` is in dense
// 1-key mode; otherwise returns `.places == NULL` and the caller uses purr_index_put / purr_index_drop.
purr_index_dense_edit purr_index_group_edit(purr_index *ix, uint64_t first, uint32_t span);
// Commits accumulated inline dense live delta and change count, marking `ix` unbuilt until purr_index_end.
void purr_index_dense_note(purr_index *ix, int32_t live_delta, uint64_t changes);

static inline void purr_index_dense_ring_take(purr_index_dense_entry *dp, uint16_t *heads, const uint32_t place)
{
    purr_index_dense_entry *const e = &dp[place];
    uint16_t *const head = &heads[e->key_off];
    if (e->next == (uint16_t)place) {
        *head = 0u;
        return;
    }
    const uint16_t raw = *head;
    const uint32_t first = (uint32_t)(raw & PURR_IX_DENSE_MASK) - 1u;
    const uint16_t flags = e->prev == e->next ? 0u : (uint16_t)(raw & PURR_IX_DENSE_UNSORTED);
    dp[e->prev].next = e->next;
    dp[e->next].prev = e->prev;
    *head = (uint16_t)(((first == place ? (uint32_t)e->next : first) + 1u) | flags);
}

static inline void purr_index_dense_ring_put(purr_index_dense_entry *dp, const uint32_t place, const uint32_t before)
{
    purr_index_dense_entry *const e = &dp[place];
    e->next = (uint16_t)before;
    e->prev = dp[before].prev;
    dp[e->prev].next = (uint16_t)place;
    dp[before].prev = (uint16_t)place;
}

static inline void purr_index_dense_ring_insert(purr_index_dense_entry *dp, uint16_t *heads, const uint32_t place)
{
    purr_index_dense_entry *const e = &dp[place];
    uint16_t *const head = &heads[e->key_off];
    const uint16_t raw = *head;
    if (!raw) {
        e->next = e->prev = (uint16_t)place;
        *head = (uint16_t)(place + 1u);
        e->state = 1u;
        return;
    }
    const uint32_t first = (uint32_t)(raw & PURR_IX_DENSE_MASK) - 1u;
    if (raw & PURR_IX_DENSE_UNSORTED) {
        purr_index_dense_ring_put(dp, place, first);
        e->state = 1u;
        return;
    }
    const uint64_t ord = e->ordinal;
    const uint32_t tail = dp[first].prev;
    if (ord > dp[tail].ordinal) {
        purr_index_dense_ring_put(dp, place, first);
    } else if (ord < dp[first].ordinal) {
        purr_index_dense_ring_put(dp, place, first);
        *head = (uint16_t)(place + 1u);
    } else {
        uint32_t cur = tail;
        bool placed = false;
        for (uint32_t step = 0; step < 4u && cur != first; step++) {
            const uint32_t prev = dp[cur].prev;
            if (dp[prev].ordinal < ord) {
                purr_index_dense_ring_put(dp, place, cur);
                placed = true;
                break;
            }
            cur = prev;
        }
        if (!placed) {
            purr_index_dense_ring_put(dp, place, first);
            *head = (uint16_t)((first + 1u) | PURR_IX_DENSE_UNSORTED);
        }
    }
    e->state = 1u;
}

// Inline dense 1-key put within an already-prepared group (`edit->places != NULL`).
// Returns true if handled inline, or false if `key` lies outside `[base, base + span)` (or `offset >= group_span`)
// without mutating `edit`, `live_delta`, or `changes`.
static inline bool purr_index_dense_put_in(const purr_index_dense_edit *edit, const uint32_t offset,
                                           const uint64_t ordinal, const int64_t key,
                                           int32_t *live_delta, uint64_t *changes)
{
    if (__builtin_expect(offset >= edit->group_span, 0)) return false;
    const uint64_t diff = (uint64_t)key - (uint64_t)edit->base;
    if (__builtin_expect(diff >= edit->span, 0)) return false;
    const uint32_t place = edit->group_base + offset;
    purr_index_dense_entry *const e = &edit->places[place];
    if (e->state != 0u) {
        if ((uint16_t)diff == e->key_off) return true;
        purr_index_dense_ring_take(edit->places, edit->heads, place);
        e->state = 0u;
    } else {
        (*live_delta)++;
    }
    e->ordinal = ordinal;
    e->key_off = (uint16_t)diff;
    (*changes)++;
    purr_index_dense_ring_insert(edit->places, edit->heads, place);
    return true;
}

// Inline dense 1-key drop within an already-prepared group (`edit->places != NULL`).
static inline void purr_index_dense_drop_in(const purr_index_dense_edit *edit, const uint32_t offset,
                                            int32_t *live_delta, uint64_t *changes)
{
    if (__builtin_expect(offset >= edit->group_span, 0)) return;
    const uint32_t place = edit->group_base + offset;
    purr_index_dense_entry *const e = &edit->places[place];
    if (e->state == 0u) return;
    purr_index_dense_ring_take(edit->places, edit->heads, place);
    e->state = 0u;
    (*live_delta)--;
    (*changes)++;
}
// The entry of this ordinal is one of these numbers: made if there was none,
// moved if its numbers were others, left if they're the same. An ordinal
// outside the group last named isn't taken.
void purr_index_put(purr_index *ix, const int64_t *whole, const double *keys, uint64_t ordinal);
// There is no entry of this ordinal (in the group last named) any more.
void purr_index_drop(purr_index *ix, uint64_t ordinal);
// Whether a followed index currently holds an entry at `first + offset`, without mutating `ix`.
bool purr_index_has(const purr_index *ix, uint64_t first, uint32_t offset);
// ...nor any of the group last named.
void purr_index_clear(purr_index *ix);
// Entries made, moved and dropped since the index was made: what following
// it has cost, for tests and counts.
uint64_t purr_index_changes(const purr_index *ix);
// Another index with a followed index's groups and entries as they are, for
// whoever has to change one others hold: only read, so it can be searched
// meanwhile. Of an index that isn't followed, an empty one.
purr_index *purr_index_copy(const purr_index *ix);
// Like purr_index_copy, reusing an unshared spare index's buffers when `dst` is non-NULL.
purr_index *purr_index_copy_into(purr_index *dst, const purr_index *ix);

// An index several hold (a world's and its copies'): purr_index_share counts
// another holder, each of which calls purr_index_free once, and the last
// frees it. One that purr_index_shared says others hold is only searched,
// never begun again or changed: its holders make their own instead.
void purr_index_share(purr_index *ix);
bool purr_index_shared(const purr_index *ix);

// A lock for building an index the first thread to need it builds: 0 is open.
// A waiting thread yields its core, as a build can take a while.
void purr_index_lock(uint32_t *lock);
void purr_index_unlock(uint32_t *lock);
