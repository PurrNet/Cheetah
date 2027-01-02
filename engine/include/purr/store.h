#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include "purr/delta.h"
#include "purr/jobs.h"
#include "purr/net.h"
#include "purr/page.h"
#include "purr/text.h"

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
//
// Free-slot allocation always takes the lowest free slot (from `alive` via
// per-chunk word masks and a chunk bitmap), so slot placement is 100%
// deterministic from `alive` alone with no free-list order to serialize.
// Where a system's runs on several threads make objects, each run has places of
// its own, and takes the lowest of those (below, A system's runs on threads).
// Some chunks in between have no object then: they all have the store's empty
// pages (`none`), which are written to as any shared page is.
//
// Deferred reclamation (DRC): newly allocated slots and slots whose refcount
// reaches 0 are recorded in `zct` and only reclaimed in `purr_objects_reclaim`
// at system/handler end, after all local references are gone. Therefore local
// variables never need refcount traffic and can never observe a reused slot.
//
// What a system's row makes often goes as the row does: a list it fills, goes through and lets go of. So an object with
// text, lists or other objects in it can start with those as a variable has them (PURR_STORE_FRESH): text and lists in
// the scratch area, where nothing is freed, and objects it doesn't count. Once its row is done they're the match's, if
// something has the object by then (purr_stores_land): nothing moves while the code that made it runs, so an address
// it found holds.

#define PURR_STORE_SHIFT 10u
#define PURR_STORE_CHUNK (1u << PURR_STORE_SHIFT)
#define PURR_STORE_MASK (PURR_STORE_CHUNK - 1u)
#define PURR_STORE_BITMAP_WORDS (PURR_STORE_CHUNK / 64u)

#if defined(__GNUC__) || defined(__clang__)
#define PURR_STORE_COLD __attribute__((noinline, cold))
#define PURR_STORE_AWAY __attribute__((noinline)) // (Cold ones are made small, not quick)
#else
#define PURR_STORE_COLD
#define PURR_STORE_AWAY
#endif

typedef struct purr_objects_desc {
    uint32_t data_cols;
    const uint32_t *col_sizes;
    uint32_t total_cols; // data_cols + 2 (alive bitmap, refcounts)
    const char *name;    // The type's, as the game calls it: for what's said of one
    uint32_t key;        // 1 + the lane that says which each is, by what made it (8 bytes): alike in a tick that's played again and on
                         // every machine, wherever it is there. In a match that hides things, and where this machine keeps some; or 0
    bool rows;           // Whether some start as their row's own (PURR_STORE_FRESH)
    uint32_t index;      // Which of a world's stores is the type's
} purr_objects_desc;

// So many of a world's stores one of them speaks for (purr_store.told): the first for the first 16, the second for the next.
// For each: whether it has any in `zct`, and whether anything purr_objects_copy takes may be other than 0 in it
#define PURR_STORES_TOLD 16u
#define PURR_STORE_TOLD_GONE 1u
#define PURR_STORE_TOLD_USED 2u
#define PURR_STORES_EACH UINT64_C(0x0101010101010101) // (One of them, in each of 8)

// An object of the match's that places of this machine's own refer to: how many, and which it is
typedef struct purr_objects_lent {
    uint32_t id, refs;
    uint64_t key;  // (purr_objects_desc.key)
    uint32_t to;   // What its places are to say instead, once `gone`
    uint32_t was;  // What its places said of one the match has none of now (PURR_STORE_PAST), and say again once it has
    uint32_t over; // ...and which of those that are over that match was: it never comes back. 0 while it may
    bool unread;   // `key` isn't known yet: the places came from bytes, or code that had no match moved them
    uint8_t sought; // 1 + the world it's looked for in, wherever it is there: the match's, the confirmed one's
    bool gone;     // The places that say `id` are to say something else (purr_objects_let_go)
    uint32_t come;      // ...and how many that said another are to say this one, with its key (purr_objects_lent_end)
    uint64_t come_key;
} purr_objects_lent;

// Which of the match's objects one of an event's is a copy of, or one that's gone was: the number it had, which match's it was
// where that is over (purr_objects_lent.over), and its key
typedef struct purr_objects_origin {
    uint32_t id, over;
    uint64_t key;
} purr_objects_origin;

typedef struct purr_store {
    uint32_t count;            // 1 + highest alive slot (0 when empty)
    uint32_t chunks;           // Allocated chunks
    uint32_t last_room;        // Capacity of the last chunk (4..1024 when chunks == 1, else 1024)
    uint32_t room;             // Allocated chunk slots in `pages`, `rcols`, `wcols`, `chunk_free_mask`
    uint32_t live_count;       // Number of alive objects
    uint32_t twice;            // ...and of those that more than one place has, by their counts
    uint32_t first_free_chunk; // Lowest chunk with a free slot, or `chunks` when all are full
    uint32_t zct_count;        // How many are in `zct`
    uint32_t collect_at;       // Live objects past which rings are looked for again (store.c). Hashed, packed, delta'd
    uint32_t stores_clock;     // The match's clock, in a world's first store for all of them (purr_objects_clock). 0 in the others
    uint32_t zct_room;
    purr_page **pages;         // [chunk * total_cols + col]
    purr_page **none;          // [col] What a chunk no object is in has for pages, beside others; NULL until there's one.
                               // (So far what a copy of a store that's as it was reads: one cache line)
    uint8_t ***rcols;          // [col][chunk] -> purr_page_data(page), always valid for reading
    uint8_t ***wcols;          // [col][chunk] -> purr_page_data(page) when owned & dirty (refs==1), else NULL
    uint8_t **rslab;           // Backing array for rcols (total_cols * room)
    uint8_t **wslab;           // Backing array for wcols (total_cols * room)
    uint16_t *chunk_free_mask; // [chunk] bit w (0..15) set iff alive word w has a free slot
    uint64_t *has_free;        // [(room + 63) / 64] bit c set iff chunk_free_mask[c] != 0
    uint32_t *zct;             // Zero-count / newly-allocated candidate slots awaiting reclaim
    uint32_t *kept;            // The row's own objects (PURR_STORE_FRESH) that something came to have, for purr_stores_land
    uint32_t kept_count;
    uint32_t kept_room;
    purr_page ***was;          // [col][chunk] The pages a system's tasks on several threads write copies of (purr_stores_apart)
    uint32_t was_room, was_chunks;
    struct purr_store *local;  // In what this machine's own code is given for the match's (purr_stores_beside): its own store
    const struct purr_store *heard; // ...and the one with the objects of the events being delivered
    const purr_objects_desc *between; // ...and in what's read between two frames, the type: some it keeps may be gone since the last
    // In this machine's own: the match's objects its places refer to, by their hash, and how many there are
    purr_objects_lent *lent;
    uint32_t lent_count, lent_room;
    uint32_t past;             // ...and the last number given to one the match has no more
    uint32_t origin_room;
    purr_objects_origin *origins; // In one with an event's objects: what each is a copy of
    struct purr_objects_blank *blank; // ...and what the one beside it has for `wcols`, as it changes none
    struct purr_store_runs *runs;      // In what a task of a system in runs is given for the match's: what its runs make and count
    struct purr_store_runs *runs_kept; // ...and in the match's own, the memory of that for the next such system
    bool in_runs;                        // ...while one is in them (purr_stores_runs_begin)
    uint32_t row_made;         // How many it made, whose places aren't counted yet (only where the game asks: purr_land_objects_<Name>)
    uint64_t told[PURR_STORES_TOLD / 8u]; // Of 16 of the world's stores (not of this one): a byte for each (PURR_STORE_TOLD_*),
                                         // so that looking for some in all of them is looking at few. Systems on
                                         // several threads change them, each its own types'
} purr_store;

// Thread-local active world's stores array, for generated own/release/list helpers that don't take `purr_world *`.
extern PURR_THREAD_LOCAL purr_store *purr_active_stores;

static inline void purr_stores_use(purr_store *stores)
{
    purr_active_stores = stores;
}

static inline purr_store *purr_objects_active(const uint32_t index)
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

static inline uint32_t purr_objects_confirmed(const uint32_t id)
{
    return id ? id | PURR_STORE_CONFIRMED : 0u;
}

// An object a frame shows between the match's last two ticks, in either world. Blending what a view has of a component or a
// singleton says so of those its own fields hold (codegen.c, gen_blend_value), and reading one that says it goes to what was
// made for that (purr_gliding), as what its own fields hold does: a field's decimals are on their way from what it showed the
// tick before, as those of a value there are. That's of the same object by its number (PURR_STORE_GLIDES), and where the field
// had another, or none, of the two together (PURR_STORE_SWAPPED: the rest is which of the frame's `swaps`). What's read out of
// a list, an array, a map or a set says neither, so it is as the last tick left it, whatever else has the same object.
#define PURR_STORE_GLIDES 0x08000000u
#define PURR_STORE_SWAPPED 0x04000000u // Only ever with the one above, and in no place that lasts longer than a frame (purr_objects_kept)
#define PURR_STORE_KEPT 0x02000000u    // ...nor this one, which says a place of this machine's own that does has it: it's of that object alone,
                                       // so it never glides from what another one had, which had its number the tick before (purr_objects_anew)

// purr_between_<Type>: the values objects of a type have `t` of the way from one tick to the next, in `to`, each tick's text
// being in `had` and `has`. Text that's made on the way is the thread's that makes it, so only one that's reading it asks for
// it (`texts`, purr_objects_text_between).
typedef void (*purr_between_fn)(struct purr_store *to, const purr_store *before, const purr_store *now, float t, purr_heaps *had,
                                purr_heaps *has, bool texts);

// The world a frame shows, or the confirmed one: its objects as they were and are, and between those by their numbers.
// `before` is NULL where there's no tick before to come from, and `stores` is `now` then
typedef struct purr_gliding_world {
    const purr_store *stores, *before, *now;
    purr_heaps *had, *has;
    float t;
} purr_gliding_world;

// What a frame reads the objects that glide in, for as long as it runs, on all of its threads
typedef struct purr_gliding {
    purr_gliding_world worlds[2]; // The shown world and the confirmed one
    const purr_objects_desc *const *descs;
    const purr_between_fn *between; // By type; NULL for one that doesn't glide
    struct purr_objects_swaps *swaps;
    struct purr_gliding *was;       // What was in use before
    uint32_t lock;
} purr_gliding;

extern PURR_THREAD_LOCAL purr_gliding *purr_glides; // The one in use, or NULL

void purr_gliding_begin(purr_gliding *g, const purr_objects_desc *const *descs, const purr_between_fn *between);
void purr_gliding_end(purr_gliding *g);

// (The rest of what's below, for a field that has another object than it had)
PURR_STORE_COLD uint32_t purr_objects_swap(uint32_t was, uint32_t now, uint32_t store);
PURR_STORE_COLD uint32_t purr_objects_swapped_to(uint32_t id);
PURR_STORE_COLD const purr_store *purr_objects_swapped(uint32_t *id, uint32_t store);
PURR_STORE_COLD bool purr_objects_anew(uint32_t said, uint32_t store);

static inline uint32_t purr_objects_gliding(const uint32_t id)
{
    return id ? id | PURR_STORE_GLIDES : 0u;
}

// What a field of store `store`'s says of the object it has, `now`, where it had `was` the tick before.
static inline uint32_t purr_objects_glide(const uint32_t was, const uint32_t now, const uint32_t store)
{
    return __builtin_expect(was == now, 1) ? purr_objects_gliding(now) : purr_objects_swap(was, now, store);
}

// The object itself, without how a frame shows it; and as a place that lasts longer than the frame has it.
static inline uint32_t purr_objects_itself(const uint32_t id)
{
    if (__builtin_expect(!(id & PURR_STORE_GLIDES), 1)) return id;
    return id & PURR_STORE_SWAPPED ? purr_objects_swapped_to(id) : id & ~(PURR_STORE_GLIDES | PURR_STORE_KEPT);
}

// (`told`: whether its type says when each was made, as those that can last there do)
static inline uint32_t purr_objects_kept(const uint32_t id, const bool told)
{
    if (__builtin_expect(!(id & PURR_STORE_GLIDES), 1)) return id;
    const uint32_t itself = purr_objects_itself(id);
    return itself ? itself | PURR_STORE_GLIDES | (told ? PURR_STORE_KEPT : 0u) : 0u;
}

// Where a frame reads object `*id` of store `s` that says either: `*id` is its number there from here on. NULL: in none.
// One that glides is as it is where no frame runs, for this machine's own code that kept it.
static inline const purr_store *purr_objects_far(uint32_t *id, const uint32_t s)
{
    const bool confirmed = (*id & PURR_STORE_CONFIRMED) != 0u, glides = (*id & PURR_STORE_GLIDES) != 0u;
    if (!confirmed && !glides) return NULL;
    if (glides && *id & PURR_STORE_SWAPPED) return purr_objects_swapped(id, s);
    const purr_store *stores = glides && purr_glides ? purr_glides->worlds[confirmed].stores : NULL;
    if (stores && __builtin_expect(*id & PURR_STORE_KEPT, 0) && purr_objects_anew(*id, s)) stores = purr_glides->worlds[confirmed].now;
    if (!stores) stores = confirmed ? purr_confirmed_stores : purr_active_stores;
    *id &= ~(PURR_STORE_CONFIRMED | PURR_STORE_GLIDES | PURR_STORE_KEPT);
    return stores ? &stores[s] : NULL;
}

// Whether what an object that says it glides, `said`, has in column `col` of chunk `c` of `st` (purr_objects_far) is what it had
// the tick before, so the objects there glide by their numbers. Otherwise they say what they do.
static inline bool purr_objects_still(const purr_store *st, const uint32_t said, const uint32_t s, const uint32_t col, const uint32_t c)
{
    const purr_store *const now = purr_glides ? purr_glides->worlds[(said & PURR_STORE_CONFIRMED) != 0u].now : NULL;
    return !now || st->rcols[col][c] == now[s].rcols[col][c];
}

// What the objects that one has say of how they're shown: they glide too, and those of one that's new there by what they are, as
// it does, since the field that holds each held another object's.
static inline uint32_t purr_objects_along(const uint32_t said, const uint32_t s)
{
    return PURR_STORE_GLIDES | (__builtin_expect(said & PURR_STORE_KEPT, 0) && purr_objects_anew(said, s) ? PURR_STORE_KEPT : 0u);
}

// ...and what it has there with the text made on its way, in the scratch area. NULL: as it is.
PURR_STORE_COLD const void *purr_objects_text_between(uint32_t said, uint32_t s, uint32_t col);

// Whether two references are to one object, whichever of the worlds and ways each reads it in.
static inline bool purr_objects_same(const uint32_t a, const uint32_t b)
{
    return ((purr_objects_itself(a) ^ purr_objects_itself(b)) & ~PURR_STORE_CONFIRMED) == 0u;
}

// An object of this machine's own, which the match knows nothing of, is in the stores of the local state, and a reference to
// it says so in the bit below that one. The code that runs for this machine alone (a frame's views and handlers, an input's)
// has the match's stores with those beside them, in `local`: what it makes goes there, and a function the match has too
// reads and changes either by what a reference says. No store of a match's own has a `local`.
//
// That code reads the match's objects, and can keep a reference to one, but not change it. A place of this machine's own that
// has one counts for nothing in the match, which may let it go: `lent` says which ones there are, and as a frame starts,
// the places that had one the match has no more say PURR_STORE_PAST instead. Once the match has it again, as after a tick
// that was guessed wrong, or where a player sees it again, they say it as before. The objects of an event are as they were
// when it was sent for as long as its handlers run (PURR_STORE_HEARD), and one that's kept is the match's own from then on,
// as it is now. What can't be told while the game is compiled is said as it runs: an error, once for each line it's of
// (purr_debug_error_at), and the code goes on with an empty object.
#define PURR_STORE_LOCAL 0x40000000u
#define PURR_STORE_HEARD 0x20000000u // One of the objects of an event being delivered, in `heard`
#define PURR_STORE_PAST 0x10000000u  // One the match hasn't got: its number among those (purr_store.past)
// ...what a place that lasts says of one of the match's it has, beside its number
#define PURR_STORE_LASTS (PURR_STORE_CONFIRMED | PURR_STORE_GLIDES | PURR_STORE_KEPT)
#define PURR_STORE_ELSEWHERE (PURR_STORE_CONFIRMED | PURR_STORE_LOCAL | PURR_STORE_HEARD | PURR_STORE_PAST | PURR_STORE_GLIDES | PURR_STORE_KEPT)

// The code of this machine's own that runs, for what's said of it
typedef struct purr_objects_code {
    const char *what, *file;
    int line;
    const int32_t *from; // What `line` is counted from, where the build has that apart; or NULL
} purr_objects_code;

extern PURR_THREAD_LOCAL const purr_objects_code *purr_objects_runs;

// `count` stores for that code: `from`, the match's or a frame's, or none where it's NULL, beside `local`. `local` keeps
// something for them for as long as it lasts.
void purr_stores_beside(purr_store *to, const purr_store *from, purr_store *local, const purr_objects_desc *const *descs, uint32_t count);

// The store object `*id` is in, where `st` is the one in use: `*id` is its number there from here on.
static inline purr_store *purr_objects_of(purr_store *st, uint32_t *id)
{
    if (__builtin_expect(!(*id & PURR_STORE_LOCAL), 1)) return st;
    if (!st->local) {
        *id = 0u;
        return st;
    }
    *id &= ~PURR_STORE_LOCAL;
    return st->local;
}

// (The rest of purr_objects_beside, and what's said where this machine's own code can't do what it does)
PURR_STORE_COLD purr_store *purr_objects_elsewhere(const purr_store *st, uint32_t *idx, const purr_objects_desc *desc, bool change);
PURR_STORE_COLD void purr_objects_refused(const purr_objects_desc *desc);

// ...for one the store in use has no place for: the store beside it, `*idx`, the number less one, being its place there from
// here on. NULL where it's in none, or where `change` and it's not this machine's to change.
static inline purr_store *purr_objects_beside(const purr_store *st, uint32_t *idx, const purr_objects_desc *desc, const bool change)
{
    const uint32_t id = *idx + 1u;
    if (!st->local || !id) return NULL;
    if (!(id & PURR_STORE_LOCAL)) return purr_objects_elsewhere(st, idx, desc, change);
    *idx = (id & ~PURR_STORE_LOCAL) - 1u;
    return *idx < st->local->count ? st->local : NULL;
}

// `id` where reading that object is an error of this machine's own code, or 0: for what's found before a loop, which may
// never read it. purr_objects_said says it, where the loop does.
static inline uint32_t purr_objects_missing(const purr_store *st, const uint32_t id)
{
    if (id - 1u < st->count || !st->local || !id) return 0u;
    return id & PURR_STORE_PAST || !(id & (PURR_STORE_LOCAL | PURR_STORE_CONFIRMED | PURR_STORE_GLIDES | PURR_STORE_HEARD)) ? id : 0u;
}

// ...for a bound that's worked out before a loop: `missing` isn't 0 from here on where there is one like that, and the
// object is none
static inline uint32_t purr_objects_there(const purr_store *st, const uint32_t id, uint32_t *missing)
{
    const uint32_t none = purr_objects_missing(st, id);
    *missing |= none;
    return none ? 0u : id;
}

PURR_STORE_COLD void purr_objects_missed(uint32_t id, const purr_objects_desc *desc);
static inline void purr_objects_said(const uint32_t missing, const purr_objects_desc *desc)
{
    if (__builtin_expect(missing != 0u, 0)) purr_objects_missed(missing, desc);
}

// Where an object keeps its text and lists (purr/text.h).
static inline uint32_t purr_objects_where(const uint32_t id)
{
    return id & PURR_STORE_LOCAL ? PURR_IN_LOCAL : PURR_IN_MATCH;
}

// Whether a place in `where` counts as one that holds `id`: the match's do of the match's, and this machine's of its own.
static inline bool purr_objects_holds(const uint32_t where, const uint32_t id)
{
    return id && where != PURR_IN_SCRATCH && ((where & PURR_WHERE_WORLD) == PURR_IN_LOCAL) == ((id & PURR_STORE_LOCAL) != 0u);
}

// ...and whether it's this machine's with one of the match's.
static inline bool purr_objects_borrows(const uint32_t where, const uint32_t id)
{
    return id && (where & PURR_WHERE_WORLD) == PURR_IN_LOCAL && where != PURR_IN_SCRATCH && !(id & PURR_STORE_LOCAL);
}

// A place of this machine's has object `id` of the match's from here on, or has it no more. `st` is the store in use; and
// `own`, this machine's, for places that came from bytes.
void purr_objects_lend(purr_store *st, const purr_objects_desc *desc, uint32_t id);
void purr_objects_lend_again(purr_store *own, uint32_t id);
void purr_objects_give_back(purr_store *st, uint32_t id);
// Object `id` of the match's has that key, for stores in use that have none of the match's own, beside `own` (purr/carry.h)
void purr_objects_told(purr_store *own, uint32_t id, uint64_t key);

// Which of the objects `own`'s places have of the match's are gone, or are back: as a frame starts, those `match` hasn't, or
// `confirmed`, for one of the world the server has confirmed. A build that never reads that one gives none for it, and those the
// build before it left are `match`'s own from then on. And once events are delivered, with the stores their handlers had, theirs,
// which are the match's own from then on. Whether there are any: every place that has one says so then (purr_objects_let_go),
// before purr_objects_lent_end.
bool purr_objects_lent_check(purr_store *own, const purr_store *match, const purr_store *confirmed, const purr_objects_desc *desc);
bool purr_objects_lent_heard(purr_store *st, const purr_objects_desc *desc);
uint32_t purr_objects_lent_to(const purr_store *own, uint32_t id);
void purr_objects_lent_end(purr_store *own);

static inline bool purr_objects_let_go(const purr_store *own, uint32_t *id)
{
    const uint32_t to = !*id || *id & PURR_STORE_LOCAL ? 0u : purr_objects_lent_to(own, *id);
    if (to) *id = to;
    return to != 0u;
}

// Another program that's given values where the game has objects (purrc's plain.h). What a place that says `id` shows it: 0,
// an empty object, for one of the match's that isn't there to read. A frame's places were checked as it started; for what
// that program reads or writes between two frames, purr_stores_between says so of the stores in use.
uint32_t purr_objects_shown_elsewhere(const purr_store *st, uint32_t id);
void purr_stores_between(purr_store *stores, const purr_objects_desc *const *descs, uint32_t count);

static inline uint32_t purr_objects_shown(const purr_store *st, const uint32_t id)
{
    if (__builtin_expect(!(id & PURR_STORE_ELSEWHERE) && !st->between, 1)) return id <= st->count ? id : 0u;
    return purr_objects_shown_elsewhere(st, id);
}

// Whether what that program says of the object is put in the object itself: in the match, any; in this machine's own state,
// those of its own that aren't its copies of the game's constants, which say they were made at PURR_STORE_FIXED. Another
// place's is another object from then on.
#define PURR_STORE_FIXED 0xFFFFFFFFu
bool purr_objects_writes(const purr_store *st, const purr_objects_desc *desc, uint32_t id);

// Object `id` of a store with an event's is a copy of the match's `of`, with that key.
void purr_objects_copy_of(purr_store *st, uint32_t id, uint32_t of, uint64_t key);

// Whether two references are to one object, whatever each says it is in: for the types this machine keeps some of
// (which have keys). `st` is the store in use, or NULL.
PURR_STORE_COLD bool purr_objects_alike_slow(const purr_store *st, const purr_objects_desc *desc, uint32_t a, uint32_t b);
PURR_STORE_COLD uint32_t purr_objects_key_slow(const purr_store *st, const purr_objects_desc *desc, uint32_t id);

static inline bool purr_objects_alike(const purr_store *st, const purr_objects_desc *desc, const uint32_t a, const uint32_t b)
{
    return a == b || (__builtin_expect(((a | b) & PURR_STORE_ELSEWHERE) != 0u, 0) && purr_objects_alike_slow(st, desc, a, b));
}

// What a map's or a set's key that is `id` is hashed by: the same for all that are alike, and as a place comes to say one
// some other way.
static inline uint32_t purr_objects_key(const purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    return __builtin_expect((id & PURR_STORE_ELSEWHERE) != 0u || desc->key, 0) ? purr_objects_key_slow(st, desc, id) : id;
}

// In a match that hides things, a player's machine has the objects its player may have alone, at places of its own, so a
// number there says nothing of the server's: each has a key (purr_objects_desc.key), which every machine gives it alike, as it's
// of what made it. Which object goes by each: of `count` stores, by its store and its number there.
typedef struct purr_object_keys {
    uint64_t *keys;
    struct purr_object_ref *refs;
    uint32_t count, mask;
} purr_object_keys;

void purr_object_keys_add(purr_object_keys *k, uint64_t key, uint32_t store, uint32_t id);
void purr_object_keys_of(purr_object_keys *k, const purr_store *stores, const purr_objects_desc *const *descs, uint32_t count);
uint32_t purr_object_keys_find(const purr_object_keys *k, uint64_t key, uint32_t store); // 0: none
void purr_object_keys_free(purr_object_keys *k);

// Stores for an input's code where there's no local state to run beside (its Sanitize runs in the match's tick, on the server
// too), and for a value's defaults with no world to make them in: this machine's own, with a heap, gone at the end. `beside`:
// they're beside the match's, which has none, as the game's code tells the two apart. Otherwise it has one kind, and they're it.
typedef struct purr_stores_alone {
    purr_store *stores, *local, *was;
    purr_heaps heap, *was_heaps[2];
    const purr_objects_desc *const *descs;
    uint32_t count;
} purr_stores_alone;

void purr_stores_alone_begin(purr_stores_alone *alone, uint32_t count, const purr_objects_desc *const *descs, bool beside);
void purr_stores_alone_end(purr_stores_alone *alone);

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
// The number of object `id` of `store`, added if it's new: the same whether it says it glides or not.
uint32_t purr_object_refs_number(purr_object_refs *refs, uint32_t store, uint32_t id);

// What a walk through objects that hold others knows of each it has met, which it goes through once whatever leads to it: the
// copy made of it, or how many values it comes to, itself with all it holds.
typedef struct purr_object_notes {
    purr_object_refs met;
    uint32_t *notes, room; // One for each of `met`
    uint32_t all, deep;    // ...values so far, and how far in the walk is
    uint64_t by;           // What the copies are told apart by, in a match whose objects say which each is
} purr_object_notes;

// Which of `met` object `id` of `store` is, from 0. `*fresh`: it's met now, and its note is 0.
uint32_t purr_object_noted(purr_object_notes *notes, uint32_t store, uint32_t id, bool *fresh);

// An object's plain value has the plain value of each object it holds in it, so one in a ring would never end. Nor is one of
// more than this many values, or of a list a thousand objects long, each in the one before, a value to hand on.
#define PURR_OBJECT_VALUES 1048576u
#define PURR_OBJECT_DEPTH 1000u

static inline bool purr_object_opened(purr_object_notes *notes)
{
    return ++notes->all <= PURR_OBJECT_VALUES && ++notes->deep <= PURR_OBJECT_DEPTH;
}

static inline void purr_object_closed(purr_object_notes *notes, const uint32_t n, const uint32_t before)
{
    notes->deep--;
    notes->notes[n] = notes->all - before;
}

static inline bool purr_object_again(purr_object_notes *notes, const uint32_t n)
{
    notes->all += notes->notes[n];
    return notes->notes[n] && notes->all <= PURR_OBJECT_VALUES;
}

// Says that a value of the type `name` was one of those, at a line of the game's.
PURR_STORE_COLD void purr_object_endless(const char *name, const char *file, int line);

// Active rows in chunk `c`.
static inline uint32_t purr_objects_chunk_rows(const purr_store *st, const uint32_t chunk)
{
    const uint32_t base = chunk << PURR_STORE_SHIFT;
    if (base >= st->count) return 0u;
    const uint32_t left = st->count - base;
    return left < PURR_STORE_CHUNK ? left : PURR_STORE_CHUNK;
}

// Alive bitmap bytes in use for `rows` rows.
static inline uint32_t purr_objects_bitmap_bytes(const uint32_t rows)
{
    return ((rows + 63u) >> 6) * 8u;
}

// Capacity of chunk `chunk` in slots.
static inline uint32_t purr_objects_chunk_cap(const purr_store *st, const uint32_t chunk)
{
    return chunk + 1u == st->chunks ? st->last_room : PURR_STORE_CHUNK;
}

PURR_STORE_COLD void purr_objects_settle_slow(purr_store *st, const purr_objects_desc *desc);

// From here on the addresses of an object's fields stay as the store grows: its first chunk, which starts small and moves as
// it grows, is made as large as all others. For code that holds one while it runs what makes objects.
static inline void purr_objects_settle(purr_store *st, const purr_objects_desc *desc)
{
    if (st && st->local) st = st->local; // This machine's own code makes and changes only its own
    if (st && st->chunks == 1u && st->last_room < PURR_STORE_CHUNK) purr_objects_settle_slow(st, desc);
}

// Makes chunk `chunk`'s column `col` owned by this store (COW if shared) and dirty, returning its data pointer.
// Safe to call concurrently from multiple threads as long as each thread owns a disjoint set of chunks!
// Taking only the three per-chunk pointers lets the compiler keep `st->count`, `st->rcols`, and `st->wcols`
// loop-invariant in registers across hot loops.
PURR_STORE_COLD uint8_t *purr_objects_own_page(purr_page **page_slot, uint8_t **rcol_slot, uint8_t **wcol_slot);

static inline uint8_t *purr_objects_own_col(purr_store *st, const purr_objects_desc *desc, const uint32_t col,
                                          const uint32_t chunk)
{
    return purr_objects_own_page(&st->pages[(size_t)chunk * desc->total_cols + col],
                               &st->rcols[col][chunk], &st->wcols[col][chunk]);
}

// Slow paths for allocation, ZCT push, trim, and reclamation.
PURR_STORE_COLD uint32_t purr_objects_alloc_slow(purr_store *st, const purr_objects_desc *desc, bool push_zct);
PURR_STORE_COLD void purr_objects_zct_push_slow(purr_store *st, uint32_t slot);
PURR_STORE_COLD void purr_objects_trim_slow(purr_store *st, const purr_objects_desc *desc);
PURR_STORE_COLD void purr_objects_reclaim_slow(purr_store *st, const purr_objects_desc *desc,
                                             void (*drop_fields)(void *ctx, uint32_t id), void *ctx);

// What's said of the store for the whole world's (purr_store.told)
static inline void purr_objects_say(purr_store *st, const purr_objects_desc *desc, const uint32_t what)
{
    uint8_t *const of = (uint8_t *)(st - desc->index)[desc->index / PURR_STORES_TOLD].told;
    __atomic_store_n(&of[desc->index % PURR_STORES_TOLD], (uint8_t)what, __ATOMIC_RELAXED);
}

// The store has the first in its `zct`, or has none any more: it's said where purr_stores_any_gone looks
static inline void purr_objects_tell(purr_store *st, const purr_objects_desc *desc, const bool some)
{
    purr_objects_say(st, desc, PURR_STORE_TOLD_USED | (some ? PURR_STORE_TOLD_GONE : 0u));
}
PURR_STORE_COLD void purr_stores_untold(uint32_t store);

// What a key says of when an object of the store was made: the match's clock
PURR_STORE_COLD void purr_stores_two_clocks(uint32_t store);
static inline uint32_t purr_objects_clock(const purr_store *st, const purr_objects_desc *desc)
{
#ifdef PURR_HEAP_CHECKS // Builds that check: no other store than the first was given one
    if (desc->index && st->stores_clock) purr_stores_two_clocks(desc->index);
#endif
    return (st - desc->index)->stores_clock;
}

// Whether any of a world's `count` stores may have an object that goes
static inline bool purr_stores_any_gone(const purr_store *stores, const uint32_t count)
{
#ifdef PURR_HEAP_CHECKS // Builds that check: it's said of each that has one
    for (uint32_t s = 0; s < count; s++) {
        if (stores[s].zct_count && !(((const uint8_t *)stores[s / PURR_STORES_TOLD].told)[s % PURR_STORES_TOLD] & PURR_STORE_TOLD_GONE)) purr_stores_untold(s);
    }
#endif
    uint64_t any = 0u;
    for (uint32_t r = 0; r * PURR_STORES_TOLD < count; r++) {
        any |= __atomic_load_n(&stores[r].told[0], __ATOMIC_RELAXED) | __atomic_load_n(&stores[r].told[1], __ATOMIC_RELAXED);
    }
    return any & PURR_STORES_EACH * PURR_STORE_TOLD_GONE;
}

// Fast inline ZCT push.
static inline void purr_objects_zct_put(purr_store *st, const uint32_t slot)
{
    if (__builtin_expect(st->zct_count < st->zct_room, 1)) {
        st->zct[st->zct_count++] = slot;
        return;
    }
    purr_objects_zct_push_slow(st, slot);
}
static inline void purr_objects_zct_push(purr_store *st, const purr_objects_desc *desc, const uint32_t slot)
{
    if (!st->zct_count) purr_objects_tell(st, desc, true);
    purr_objects_zct_put(st, slot);
}

// Fast inline check whether `id` is currently alive.
static inline bool purr_objects_is_alive(const purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (idx >= st->count) return false;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t in = idx & PURR_STORE_MASK;
    const uint64_t *bits = (const uint64_t *)(const void *)st->rcols[desc->data_cols][c];
    return (bits[in >> 6] >> (in & 63u)) & 1u;
}

// Fast inline column read pointer (NULL if id == 0 or out of bounds).
static inline const uint8_t *purr_objects_read_at(const purr_store *st, const uint32_t col, const uint32_t size,
                                                const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return NULL;
    return st->rcols[col][idx >> PURR_STORE_SHIFT] + (size_t)(idx & PURR_STORE_MASK) * size;
}

// Fast inline column write pointer (NULL if id == 0 or out of bounds).
static inline uint8_t *purr_objects_write_at(purr_store *st, const purr_objects_desc *desc, const uint32_t col,
                                           const uint32_t size, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return NULL;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    uint8_t *base = st->wcols[col][c];
    if (__builtin_expect(!base, 0)) base = purr_objects_own_col(st, desc, col, c);
    return base + (size_t)(idx & PURR_STORE_MASK) * size;
}

// In place of an object's count, or beside it: its text and lists are in the scratch area of the row that made it, and what
// its fields have of other objects isn't counted. From then on it's as any other, whether anything has it or not.
#define PURR_STORE_FRESH 0x80000000u

PURR_STORE_COLD void purr_objects_keep_slow(purr_store *st, uint32_t slot);

// What the system or handler that runs on this thread makes as its rows' own, a bit for each store (purr_objects_desc.index):
// its objects, and what those can have. They don't count that, so none of it is freed before the system ends. NULL while none
// does
extern PURR_THREAD_LOCAL const uint64_t *purr_objects_rows_own, *purr_objects_rows_later;
extern PURR_THREAD_LOCAL bool purr_objects_rows_kept; // Whether something has any of them by now (purr_store.kept)

static inline bool purr_objects_rows_made(const uint32_t index)
{
    return purr_objects_rows_own && (purr_objects_rows_own[index >> 6] >> (index & 63u) & 1u);
}

// Object `idx`, which was its row's own, is something's from here on.
static inline void purr_objects_keep(purr_store *st, const uint32_t idx)
{
    purr_objects_rows_kept = true;
    if (__builtin_expect(st->kept_count < st->kept_room, 1)) {
        st->kept[st->kept_count++] = idx;
        return;
    }
    purr_objects_keep_slow(st, idx);
}

// Whether object `id` is its row's own. (No count is looked at while no system makes such ones: the threads of one that
// runs on several may be changing them.)
static inline bool purr_objects_fresh(const purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (!purr_objects_rows_own || __builtin_expect(idx >= st->count, 0)) return false;
    return (((const uint32_t *)(const void *)st->rcols[desc->data_cols + 1u][idx >> PURR_STORE_SHIFT])[idx & PURR_STORE_MASK] & PURR_STORE_FRESH) != 0u;
}

// (In what a task of a system in runs has. What another run gave an object that was there isn't known before they all end)
PURR_STORE_AWAY bool purr_objects_others_run(const purr_store *view, const purr_objects_desc *desc, uint32_t idx, uint32_t own);
// Whether more than `own` places have object `id`, or it's none
static inline bool purr_objects_others(const purr_store *st, const purr_objects_desc *desc, const uint32_t id, const uint32_t own)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return true;
    if (__builtin_expect(st->runs != NULL, 0)) return purr_objects_others_run(st, desc, idx, own);
    return (((const uint32_t *)(const void *)st->rcols[desc->data_cols + 1u][idx >> PURR_STORE_SHIFT])[idx & PURR_STORE_MASK] & ~PURR_STORE_FRESH) != own;
}

// (The rest of the functions below, where the page of counts isn't this store's to write: it's shared, or this is what a
// task of a system in runs has, whose runs keep what they change of objects that were there for later. `count`: a new one's)
PURR_STORE_AWAY void purr_objects_retain_slow(purr_store *st, const purr_objects_desc *desc, uint32_t idx);
PURR_STORE_AWAY void purr_objects_release_slow(purr_store *st, const purr_objects_desc *desc, uint32_t idx, bool now);
PURR_STORE_COLD void purr_objects_count_slow(purr_store *st, const purr_objects_desc *desc, uint32_t idx, uint32_t count);
// A new object in what such a task has, with that count
PURR_STORE_AWAY uint32_t purr_objects_alloc_run(purr_store *view, const purr_objects_desc *desc, uint32_t count);

// Fast inline refcount retain/release/assign. (One that's still its row's own isn't in `twice` until it's the match's.)
static inline void purr_objects_retain(purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *const base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) {
        purr_objects_retain_slow(st, desc, idx);
        return;
    }
    const uint32_t had = ((uint32_t *)(void *)base)[idx & PURR_STORE_MASK]++;
    if (had == 1u) st->twice++;
    else if (desc->rows && had == PURR_STORE_FRESH) purr_objects_keep(st, idx);
}

static inline void purr_objects_release(purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *const base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) {
        purr_objects_release_slow(st, desc, idx, false);
        return;
    }
    uint32_t *r = &((uint32_t *)(void *)base)[idx & PURR_STORE_MASK];
    if (desc->rows && *r == PURR_STORE_FRESH) return;
    if (*r == 2u) st->twice--;
    // (One that's its row's own is in `zct` since it was made)
    if (__builtin_expect(*r > 0u && --(*r) == 0u, 0)) purr_objects_zct_push(st, desc, idx);
}

static inline void purr_objects_free_now(purr_store *st, const purr_objects_desc *desc, const uint32_t idx)
{
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t in = idx & PURR_STORE_MASK;
    const uint32_t alive_col = desc->data_cols;
    const uint32_t w = in >> 6;
    const uint64_t bit = UINT64_C(1) << (in & 63u);
    uint8_t *abase = st->wcols[alive_col][c];
    if (__builtin_expect(!abase, 0)) abase = purr_objects_own_col(st, desc, alive_col, c);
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
        if (__builtin_expect(!dbase, 0)) dbase = purr_objects_own_col(st, desc, k, c);
        if (sz == 4u) ((uint32_t *)(void *)dbase)[in] = 0u;
        else memset(dbase + (size_t)in * sz, 0, sz);
    }
    if (__builtin_expect(idx + 1u == st->count, 0)) purr_objects_trim_slow(st, desc);
}

static inline void purr_objects_release_now(purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    const uint32_t idx = id - 1u;
    if (__builtin_expect(idx >= st->count, 0)) return;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *const base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) {
        purr_objects_release_slow(st, desc, idx, true);
        return;
    }
    uint32_t *r = &((uint32_t *)(void *)base)[idx & PURR_STORE_MASK];
    if (*r == 2u) st->twice--;
    if (__builtin_expect(*r > 0u && --(*r) == 0u, 0)) {
        if (__builtin_expect(purr_objects_rows_later && (purr_objects_rows_later[desc->index >> 6] >> (desc->index & 63u) & 1u), 0)) purr_objects_zct_push(st, desc, idx);
        else purr_objects_free_now(st, desc, idx);
    }
}

static inline void purr_objects_assign(purr_store *st, const purr_objects_desc *desc, uint32_t *slot_id,
                                     const uint32_t new_id)
{
    const uint32_t old_id = *slot_id;
    if (old_id == new_id) return;
    *slot_id = new_id;
    if (new_id) purr_objects_retain(st, desc, new_id);
    if (old_id) purr_objects_release(st, desc, old_id);
}

static inline void purr_objects_assign_now(purr_store *st, const purr_objects_desc *desc, uint32_t *slot_id,
                                         const uint32_t new_id)
{
    const uint32_t old_id = *slot_id;
    if (old_id == new_id) return;
    *slot_id = new_id;
    if (new_id) purr_objects_retain(st, desc, new_id);
    if (old_id) purr_objects_release_now(st, desc, old_id);
}

// Takes ownership of a freshly allocated object (which already has refs == 1), replacing `*slot_id`.
static inline void purr_objects_take_owned(purr_store *st, const purr_objects_desc *desc, uint32_t *slot_id,
                                         const uint32_t new_id, const bool immediate)
{
    const uint32_t old_id = *slot_id;
    *slot_id = new_id;
    if (old_id) {
        if (immediate) purr_objects_release_now(st, desc, old_id);
        else purr_objects_release(st, desc, old_id);
    }
}

// Fast inline allocation of the lowest free slot (returns 1-based id).
static inline uint32_t purr_objects_alloc_raw(purr_store *st, const purr_objects_desc *desc, const bool push_zct)
{
    const uint32_t c = st->first_free_chunk;
    if (__builtin_expect(c < st->chunks, 1)) {
        uint8_t *alive_base = st->wcols[desc->data_cols][c];
        if (__builtin_expect(alive_base != NULL, 1)) {
            const uint32_t cap = purr_objects_chunk_cap(st, c);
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
            if (push_zct) purr_objects_zct_push(st, desc, slot);
            return slot + 1u;
        }
    }
    return purr_objects_alloc_slow(st, desc, push_zct);
}

static inline uint32_t purr_objects_alloc(purr_store *st, const purr_objects_desc *desc)
{
    return purr_objects_alloc_raw(st, desc, true);
}

// ...as its row's own, where the system that runs makes them so (purr_objects_rows_made): what's put in its fields stays in the
// scratch area, and counts for nothing.
static inline uint32_t purr_objects_alloc_row(purr_store *st, const purr_objects_desc *desc)
{
    if (__builtin_expect(st->runs != NULL, 0)) {
        st->row_made++;
        return purr_objects_alloc_run(st, desc, PURR_STORE_FRESH);
    }
    const uint32_t id = purr_objects_alloc_raw(st, desc, true), idx = id - 1u;
    const uint32_t c = idx >> PURR_STORE_SHIFT, rc_col = desc->data_cols + 1u;
    uint8_t *const base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) purr_objects_count_slow(st, desc, idx, PURR_STORE_FRESH);
    else ((uint32_t *)(void *)base)[idx & PURR_STORE_MASK] = PURR_STORE_FRESH;
    st->row_made++;
    return id;
}

static inline uint32_t purr_objects_alloc_owned(purr_store *st, const purr_objects_desc *desc)
{
    const uint32_t id = purr_objects_alloc_raw(st, desc, false);
    const uint32_t idx = id - 1u;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *const base = st->wcols[rc_col][c];
    if (__builtin_expect(!base, 0)) purr_objects_count_slow(st, desc, idx, 1u);
    else ((uint32_t *)(void *)base)[idx & PURR_STORE_MASK] = 1u;
    return id;
}

// Reclaims all dead slots in `zct`. Fast inline check when nothing is pending.
static inline void purr_objects_reclaim(purr_store *st, const purr_objects_desc *desc,
                                      void (*drop_fields)(void *ctx, uint32_t id), void *ctx)
{
    if (__builtin_expect(st->zct_count != 0u, 0)) purr_objects_reclaim_slow(st, desc, drop_fields, ctx);
}

// A per-entity system that changes objects only its own entity has can go through its entities on several threads, as long as
// no two places have one of them (purr_store.twice): each entity's are then its own. What it writes is made this world's
// before its tasks start, on one thread, so that no page is copied while others read it: `lanes` are the columns, each a
// store's. Once they're done, a page that came out as it was is the one the world's snapshots have again.
typedef struct purr_objects_lane {
    uint16_t store, col;
} purr_objects_lane;

void purr_stores_apart(purr_store *stores, const purr_objects_desc *const *descs, const purr_objects_lane *lanes, uint32_t count);
void purr_stores_together(purr_store *stores, const purr_objects_desc *const *descs, const purr_objects_lane *lanes, uint32_t count);

// Gather share for a shared object handle: chunks map 1-to-1 to shares mod 64,
// so two threads processing different shares never touch the same chunk or page.
static inline uint32_t purr_objects_gather_share(const uint32_t id)
{
    if (!id) return PURR_GATHER_NOWHERE;
    return ((id - 1u) >> PURR_STORE_SHIFT) & (PURR_GATHER_SHARES - 1u);
}

// World lifecycle operations.
void purr_objects_free(purr_store *st, const purr_objects_desc *desc);
void purr_objects_copy(purr_store *to, const purr_store *from, const purr_objects_desc *desc);
// All `count` of a world's, whose clock goes with them. Of most types a game has no object, and never had: it looks at no such store
void purr_stores_copy(purr_store *to, const purr_store *from, const purr_objects_desc *const *descs, uint32_t count);
uint64_t purr_objects_hash(uint64_t h, const purr_store *st, const purr_objects_desc *desc);
void purr_objects_stale(const purr_store *st, const purr_objects_desc *desc, purr_stale_pages *s);

// Every object nothing refers to is up for reclaim, for a world made from bytes that can have some (platform's
// purr/migrate.h): in a match's own each is told as its last reference goes.
void purr_objects_unnamed(purr_store *st, const purr_objects_desc *desc);
uint32_t purr_objects_packed_size(const purr_store *st, const purr_objects_desc *desc);
void purr_objects_pack(const purr_store *st, const purr_objects_desc *desc, purr_writer *w);
bool purr_objects_unpack(purr_store *st, const purr_objects_desc *desc, purr_reader *r);
// ...and with this machine's own, after its stores, which of the match's its places have: how many (4 bytes), then each one's
// number, what it was where it's gone (purr_objects_lent: was, over), and its key (8 bytes), by their numbers
#define PURR_LENT_BYTES 20u
uint32_t purr_objects_lent_packed_size(const purr_store *own);
void purr_objects_lent_pack(const purr_store *own, purr_writer *w);
bool purr_objects_lent_unpack(purr_store *own, purr_reader *r);

void purr_objects_pack_delta(const purr_store *st, const purr_store *base, const purr_objects_desc *desc,
                           purr_delta_writer *d);
bool purr_objects_unpack_delta(purr_store *st, const purr_store *base, const purr_objects_desc *desc,
                             purr_delta_reader *d);
void purr_objects_hash_pages(const purr_store *st, const purr_objects_desc *desc, purr_writer *w);
void purr_objects_need_pages(const purr_store *base, const purr_objects_desc *desc, purr_needs *n);

// Unpack helper: resets all refcounts to 0 (fresh owned pages) before rebuilding, and
// validates that a referenced `id` is alive while incrementing its refcount.
void purr_objects_reset_refs(purr_store *st, const purr_objects_desc *desc);
bool purr_objects_add_ref_checked(purr_store *st, const purr_objects_desc *desc, uint32_t id);

// What a frame reads objects in while it shows the match between its last two ticks: a store that is `now`'s, but for the
// columns of a chunk that changed since `before` and that blend, which are the frame's own, in the scratch area. It's a
// copy of `now`'s struct, and code purrc writes for the type sets the values (purr_between_<Type>).
//
// The rows of a chunk to blend, a bit each: those that are an object's in both. (Where it's another's now, what a field that
// had the one and has the other shows is on its way between them all the same.)
typedef struct purr_objects_rows {
    uint64_t at[PURR_STORE_BITMAP_WORDS];
} purr_objects_rows;

// ...of chunk `c`; false when there's none.
bool purr_objects_rows_between(purr_objects_rows *rows, const purr_store *before, const purr_store *now, const purr_objects_desc *desc,
                             uint32_t c);
// Column `col` of chunk `c` of `to` as the frame's own, with what `now` has there where it wasn't yet.
uint8_t *purr_objects_between_col(purr_store *to, const purr_store *now, const purr_objects_desc *desc, uint32_t col, uint32_t c);

// Whether column `col` of chunk `c` may have other values in it than before.
static inline bool purr_objects_col_changed(const purr_store *before, const purr_store *now, const uint32_t col, const uint32_t c)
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
uint32_t purr_objects_collect_limit(uint32_t live);

// Whether `live` objects are enough to look for rings. Also brings the limit down once most of them were freed by their
// counts, so a match that shrank doesn't keep rings up to its old size.
static inline bool purr_objects_collect_due(uint32_t *collect_at, const uint32_t live)
{
    if (__builtin_expect(live < *collect_at / 3u && *collect_at > PURR_STORE_COLLECT_FIRST, 0)) {
        *collect_at = purr_objects_collect_limit(live);
    }
    return live > (*collect_at ? *collect_at : PURR_STORE_COLLECT_FIRST);
}

typedef void (*purr_objects_edge_fn)(void *cc, uint32_t child_store, uint32_t child_id);
typedef void (*purr_objects_visit_fn)(void *ctx, uint32_t id, purr_objects_edge_fn edge, void *cc);
typedef void (*purr_objects_drop_fn)(void *ctx, uint32_t id);

typedef struct purr_objects_cycle_hooks {
    const purr_objects_desc *desc;
    purr_objects_visit_fn visit_same_scc; // Visits outgoing references within the same SCC (NULL if !can_cycle)
    purr_objects_drop_fn drop_fields;     // Releases all owned fields of object `id`
    int32_t scc;                        // SCC id from 0 up, lower than that of any other it can hold. -1 if !can_cycle
    purr_objects_drop_fn land_fields;   // Takes what object `id` has from the scratch area into the match, which counts it. NULL for
                                        // a type none of which is ever a row's own
} purr_objects_cycle_hooks;

// A system or a handler that makes objects as its rows' own begins on this thread, or is done (NULL).
static inline void purr_stores_rows(const uint64_t *rows, const uint64_t *later)
{
    purr_objects_rows_own = rows;
    purr_objects_rows_later = later;
    purr_scratch_rows = rows != NULL;
}

// Those its row made and something has by its end are the match's, with what only they have: before the row's scratch
// memory goes. The rest stays as it is, for purr_stores_reclaim: nothing reads it.
void purr_stores_land(purr_store *stores, const purr_objects_cycle_hooks *hooks, const uint16_t *rows, uint32_t count, void *ctx);

// Every object that nothing has any more goes, of the stores `which` has a bit for (NULL: all `count` there are), with what
// only those had, which is in them too. A system does it as it ends, for the ones it can have let go of: others can be
// running on other threads, with their own.
void purr_stores_reclaim(purr_store *stores, const purr_objects_cycle_hooks *hooks, const uint64_t *which, uint32_t count, void *ctx);

// ---- A system's runs on threads
//
// A per-entity system that makes objects, or changes which places have one, can go through its entities on several threads
// too, where no row reads what another changes (purrc's objects_alone.inc). A number an object gets is part of the match, and
// so are its count and the order in which objects nothing has any more go. So such a system goes in PURR_HEAP_RUNS runs, as
// one that changes text and lists does (purr/heap.h, A heap in runs), which are the same however many threads there are:
//
// - a run has places of its own in a store: 32 side by side in each of the first 16 chunks, then every 32nd chunk whole. It
//   gives an object the lowest of them that's free. So numbers depend on the run's own rows and the match, no two runs write
//   the same bytes, and the store of a small match stays in one chunk. All runs' objects are at most this many places from
//   the first: 16 chunks, and one in 32 more for each 1,024 objects of the run that has the most. Chunks in between that no
//   run reached take no memory (purr_store.none);
// - what a row makes and nothing has by its end is gone then, and its place free for the next row of the run;
// - an object that was there as the system began stays to its end, whatever a row lets go of: another run may have read it
//   from a place this system doesn't change, and have given it to one more. Each run keeps what its rows give to places and
//   take from them of such objects, and once all are done, their counts are changed by that, in the runs' order, and those
//   nothing has any more go.
//
// A task has the match's stores as it sees them (purr_stores_run_enter): the tables of those its system makes objects in are
// its own, and the first task to make one in a chunk gives it pages for all of them, which the match has once all are done.
typedef struct purr_objects_part {
    const uint16_t *makes, *counts, *reads; // The stores it makes objects in, those of which it gives objects to places or takes
                                            // them alone, and the others its code reads or changes. None it doesn't say is
                                            // looked at: another system can be changing that at the same time
    uint32_t make_count, count_count, read_count;
    uint32_t stores; // The match's
} purr_objects_part;

// How much its rows have to do for a system to go in runs (in purrc's units: its rows, times what it reckons one costs), for
// what that takes beside them. With less it goes through them in their order on one thread, and each object has the lowest
// free place of all. What decides is the match alone.
#ifndef PURR_OBJECT_RUNS_WORK
#define PURR_OBJECT_RUNS_WORK 100000u
#endif

// What a system in runs changes of the match's heaps: each of them, for the run the thread is on, and all runs together
// (purr_heap_flush, purr_heap_runs_join).
typedef struct purr_objects_heaps {
    void *world;
    void (*flush)(void *world), (*join)(void *world);
} purr_objects_heaps;

// From so many objects on that go at the end of such a system, what they had goes in runs too, on threads: each object's in
// the run its place is one of. (A test's few go that way too, with their cost, as purrc reckons work, more than it is)
#ifndef PURR_OBJECTS_GONE_RUNS
#define PURR_OBJECTS_GONE_RUNS 512u
#define PURR_OBJECTS_GONE_COST 130u
#endif

// Before the system's tasks, on one thread; and after them, when what its runs made is the match's.
void purr_stores_runs_begin(purr_store *stores, const purr_objects_cycle_hooks *hooks, const purr_objects_part *part);
void purr_stores_runs_end(purr_store *stores, const purr_objects_cycle_hooks *hooks, const purr_objects_part *part);
// ...and then those of the stores `which` that nothing has any more go, with what only they had (purr_stores_reclaim).
void purr_stores_runs_reclaim(purr_store *stores, const purr_objects_cycle_hooks *hooks, const purr_objects_part *part,
                              const purr_objects_heaps *heaps, const uint64_t *which, uint32_t count);
// The stores as one of its tasks has them, to use from here on (purr_stores_use), and to let go of at its end.
purr_store *purr_stores_run_enter(purr_store *stores, const purr_objects_cycle_hooks *hooks, const purr_objects_part *part);
void purr_stores_run_leave(purr_store *views, const purr_objects_part *part);
// At the end of each row, before its scratch memory goes, on the run its thread is on (purr_heap_run_enter).
void purr_stores_run_row(purr_store *views, const purr_objects_cycle_hooks *hooks, const purr_objects_part *part);

bool purr_objects_collect_cycles(purr_store *stores, uint32_t store_count,
                               const purr_objects_cycle_hooks *hooks, void *ctx);
