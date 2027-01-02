#include "purr/rest.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/net.h"
#include "purr/page.h"
#include "purr/predict_rows.h"

// Chunks are run by several threads at once, so each word here is read and written whole, and what was read is taken
// only with a number made of all of it: what two threads' writes made together isn't found.
//
// The tables are made when first used, so a program with no such system has none of them.

enum { KEPT = 16384, SEEN = 8192, ABOVE = 2048, NEAR = 4, ABOVE_WORDS = sizeof(purr_rest_above) / sizeof(uint64_t) };
_Static_assert(sizeof(purr_rest_above) % sizeof(uint64_t) == 0, "it's kept as words");
_Static_assert(sizeof(purr_entity) == 16u, "an entity is two words here");

typedef struct above_kept {
    uint64_t key, check;
    uint64_t words[ABOVE_WORDS];
} above_kept;

// What a chunk's rows held, each lane's after the other's
struct purr_rest_rows {
    uint32_t system, archetype, chunk;
    uint32_t count; // Rows of which it says something
    uint32_t lanes;
    uint32_t life;        // How often another chunk may ask for its place before it goes there
    uint32_t wait, skips; // Runs it isn't asked for after two that left few rows alone, and how many of them are left
    bool tried, all;      // It was asked in the run before. It runs every row, to see that those left alone come to nothing
    size_t bytes;         // Of memory
    uint64_t above;
    uint64_t nothing[PURR_REST_ROWS_MOST / 64u]; // The rows that came to nothing as they are here
    uint64_t alone[PURR_REST_ROWS_MOST / 64u];   // ...and those of them left alone in this run
    uint64_t passed[PURR_REST_ROWS_MOST / 64u];  // The rows this run passes over: those, and the holes
    uint64_t which[]; // For each lane which writing of which page is here, 0 and 0 where that can't be said, then the lanes
};

enum { ROWS = 256, RUNS = 1024, LIFE = 8, WAIT = 64, ROWS_BYTES = 16 * 1024 * 1024 };

typedef struct rest_tables {
    uint64_t kept[KEPT];
    uint64_t seen[SEEN];
    above_kept above[ABOVE];
    purr_rest_rows *rows[ROWS]; // NULL where a thread has it
    uint8_t runs[RUNS];         // How often a chunk was run with nothing kept of its rows
    size_t rows_bytes;
} rest_tables;

static rest_tables *made;
static bool off;

// Nothing of these numbers is hashed or sent: whatever mixes fastest
static inline uint64_t mixed(uint64_t h, const uint64_t word)
{
    h = (h ^ word) * UINT64_C(0x9E3779B97F4A7C15);
    return h ^ h >> 29;
}

static inline uint64_t number(const uint64_t h)
{
    return h ? h : 1u;
}

static rest_tables *tables(void)
{
    rest_tables *t = __atomic_load_n(&made, __ATOMIC_ACQUIRE);
    if (t) return t;
    rest_tables *own = purr_alloc_zeroed(1, sizeof *own);
    if (__atomic_compare_exchange_n(&made, &t, own, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return own;
    free(own); // Another thread's was first
    return t;
}

purr_rest purr_rest_start(const uint32_t what, const uint32_t archetype, const uint32_t chunk, const uint32_t rows)
{
    if (__atomic_load_n(&off, __ATOMIC_RELAXED)) return (purr_rest){0};
    const uint64_t from = mixed(mixed(UINT64_C(0x5EED), (uint64_t)what << 32 | archetype), (uint64_t)chunk << 32 | rows);
    return (purr_rest){number(from), from};
}

void purr_rest_lanes(purr_rest *r, const purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                     const uint32_t lanes)
{
    if (!r->key) return;
    uint64_t key = r->key, holds = r->holds;
    purr_page *const *pages = &t->pages[chunk * c->count + first];
    for (uint32_t k = 0; k < lanes; k++) {
        const purr_page *p = pages[k];
        const uint32_t hashed = __atomic_load_n(&p->hashed, __ATOMIC_ACQUIRE);
        if (hashed == UINT32_MAX) {
            *r = (purr_rest){0};
            return;
        }
        holds = mixed(mixed(holds, __atomic_load_n(&p->hash, __ATOMIC_RELAXED)), hashed);
        key = mixed(mixed(key, purr_page_version(p)), (uint64_t)(uintptr_t)p);
    }
    *r = (purr_rest){number(key), holds};
}

void purr_rest_marks(purr_rest *r, const purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t column,
                     const uint32_t rows)
{
    if (!r->key || column == UINT16_MAX) return;
    const uint8_t *const marks = purr_table_column(t, c, chunk, column);
    const uint64_t as = purr_bytes_all_zero(marks, rows) ? 0u : purr_hash_wide(marks, rows);
    *r = (purr_rest){number(mixed(r->key, as)), mixed(r->holds, as)};
}

void purr_rest_more(purr_rest *r)
{
    if (r->key) *r = (purr_rest){number(mixed(r->key, 2u)), mixed(r->holds, 2u)};
}

bool purr_rest_kept(const uint64_t key)
{
    if (!key) return false;
    const rest_tables *t = tables();
    for (uint64_t k = 0; k < NEAR; k++) {
        if (__atomic_load_n(&t->kept[(key + k) % KEPT], __ATOMIC_RELAXED) == key) return true;
    }
    return false;
}

void purr_rest_keep(const uint64_t key)
{
    if (!key) return;
    rest_tables *t = tables();
    uint64_t *at = &t->kept[(key + (key >> 32) % NEAR) % KEPT];
    for (uint64_t k = 0; k < NEAR; k++) {
        uint64_t *near = &t->kept[(key + k) % KEPT];
        const uint64_t was = __atomic_load_n(near, __ATOMIC_RELAXED);
        if (was && was != key) continue;
        at = near;
        break;
    }
    __atomic_store_n(at, key, __ATOMIC_RELAXED);
}

bool purr_rest_seen(const uint64_t holds)
{
    if (!holds) return false;
    uint64_t *at = &tables()->seen[holds % SEEN];
    if (__atomic_load_n(at, __ATOMIC_RELAXED) == holds) return true;
    __atomic_store_n(at, holds, __ATOMIC_RELAXED);
    return false;
}

void purr_rest_lanes_begin(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first, const uint32_t lanes,
                           const uint8_t **in, uint8_t **out)
{
    for (uint32_t k = 0; k < lanes; k++) purr_table_lane_apart(t, c, chunk, first + k, false, &in[k], &out[k]);
}

// ---------------------------------------------------------------------------
// What is above

void purr_rest_found_start(purr_rest_found *f)
{
    f->count = 0;
    memset(f->at, 0, sizeof f->at);
}

int purr_rest_found_add(purr_rest_found *f, const purr_entity e, const uint32_t archetype, const uint32_t chunk)
{
    enum { PLACES = 2 * PURR_REST_FOUND };
    uint32_t place = (uint32_t)(mixed(e.birth, e.lineage) >> 32) % PLACES;
    for (; f->at[place]; place = (place + 1u) % PLACES) {
        if (purr_entity_equal(f->entity[f->at[place] - 1u], e)) return 0;
    }
    if (f->count == PURR_REST_FOUND) return -1;
    f->entity[f->count] = e;
    f->archetype[f->count] = archetype;
    f->chunk[f->count] = chunk;
    f->at[place] = (uint16_t)++f->count;
    return 1;
}

bool purr_rest_found_slots(const purr_rest_found *f, purr_rest_above *to)
{
    // How many of them are in each chunk, while those are few
    enum { MOST = 2 * PURR_REST_SLOTS, ALONE = 4 };
    uint32_t archetype[MOST], chunk[MOST], count[MOST], chunks = 0u, entities = 0u, whole = 0u;
    const bool few = f->count <= PURR_REST_SLOTS; // Each asked what it holds
    for (uint32_t i = 0; !few && i < f->count; i++) {
        uint32_t k = 0;
        while (k < chunks && (archetype[k] != f->archetype[i] || chunk[k] != f->chunk[i])) k++;
        if (k == MOST) return false;
        if (k == chunks) {
            archetype[k] = f->archetype[i];
            chunk[k] = f->chunk[i];
            count[k] = 0;
            chunks++;
        }
        count[k]++;
    }
    // A few alone in a chunk are asked themselves: what else is there may move (a level's root beside a player's camera)
    memset(to->slots, 0, sizeof to->slots);
    for (uint32_t i = 0; i < f->count; i++) {
        uint32_t k = 0;
        while (k < chunks && (archetype[k] != f->archetype[i] || chunk[k] != f->chunk[i])) k++;
        if (!few && count[k] > ALONE && f->archetype[i] != UINT32_MAX) continue;
        if (entities == PURR_REST_SLOTS) return false;
        to->slots[entities++].entity = f->entity[i];
    }
    for (uint32_t k = 0; k < chunks; k++) {
        if (count[k] <= ALONE || archetype[k] == UINT32_MAX) continue;
        if (entities + whole == PURR_REST_SLOTS) return false;
        to->slots[entities + whole].of.archetype = archetype[k];
        to->slots[entities + whole].of.chunk = chunk[k];
        whole++;
    }
    to->entities = (uint16_t)entities;
    to->chunks = (uint16_t)whole;
    return true;
}

uint64_t purr_rest_mix(uint64_t from, const void *of, const size_t bytes)
{
    const uint8_t *at = of;
    for (size_t k = 0; k < bytes; k += sizeof(uint64_t)) {
        uint64_t word = 0;
        memcpy(&word, at + k, bytes - k < sizeof word ? bytes - k : sizeof word);
        from = mixed(from, word);
    }
    return number(from);
}

static uint64_t check_of(const uint64_t key, const uint64_t *words)
{
    return purr_rest_mix(mixed(UINT64_C(0xAB0FE), key), words, ABOVE_WORDS * sizeof *words);
}

bool purr_rest_above_of(const uint64_t key, purr_rest_above *to)
{
    if (!key) return false;
    const rest_tables *t = tables();
    for (uint64_t k = 0; k < NEAR; k++) {
        const above_kept *a = &t->above[(key + k) % ABOVE];
        if (__atomic_load_n(&a->key, __ATOMIC_RELAXED) != key) continue;
        uint64_t words[ABOVE_WORDS];
        for (uint32_t i = 0; i < ABOVE_WORDS; i++) words[i] = __atomic_load_n(&a->words[i], __ATOMIC_RELAXED);
        if (__atomic_load_n(&a->check, __ATOMIC_RELAXED) != check_of(key, words)) return false;
        memcpy(to, words, sizeof *to);
        return true;
    }
    return false;
}

void purr_rest_above_keep(const uint64_t key, const purr_rest_above *above)
{
    if (!key) return;
    rest_tables *t = tables();
    above_kept *at = &t->above[(key + (key >> 32) % NEAR) % ABOVE];
    for (uint64_t k = 0; k < NEAR; k++) {
        above_kept *near = &t->above[(key + k) % ABOVE];
        const uint64_t was = __atomic_load_n(&near->key, __ATOMIC_RELAXED);
        if (was && was != key) continue;
        at = near;
        break;
    }
    uint64_t words[ABOVE_WORDS];
    memcpy(words, above, sizeof *above);
    __atomic_store_n(&at->key, key, __ATOMIC_RELAXED);
    for (uint32_t i = 0; i < ABOVE_WORDS; i++) __atomic_store_n(&at->words[i], words[i], __ATOMIC_RELAXED);
    __atomic_store_n(&at->check, check_of(key, words), __ATOMIC_RELAXED);
}

uint64_t purr_rest_under(const uint64_t key, const uint64_t above)
{
    if (!key || !above) return 0;
    return above == PURR_REST_NO_ABOVE ? key : number(mixed(key, above));
}

// ---------------------------------------------------------------------------
// Rows

static void let_go(purr_rest_rows *r)
{
    __atomic_fetch_sub(&tables()->rows_bytes, r->bytes, __ATOMIC_RELAXED);
    free(r);
}

static uint64_t place_of(const uint32_t system, const uint32_t archetype, const uint32_t chunk)
{
    const uint64_t h = mixed(mixed(UINT64_C(0x20A5), (uint64_t)system << 32 | archetype), chunk);
    return h >> 32;
}

static bool put(purr_rest_rows **at, purr_rest_rows *r)
{
    purr_rest_rows *none = NULL;
    return __atomic_compare_exchange_n(at, &none, r, false, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED);
}

static void give_back(purr_rest_rows *r)
{
    rest_tables *all = tables();
    const uint64_t place = place_of(r->system, r->archetype, r->chunk);
    for (uint64_t k = 0; k < NEAR; k++) {
        if (put(&all->rows[(place + k) % ROWS], r)) return;
    }
    // Every place near is another's. One that wasn't asked for in a while makes room
    for (uint64_t k = 0; k < NEAR; k++) {
        purr_rest_rows **at = &all->rows[(place + k) % ROWS];
        purr_rest_rows *its = __atomic_exchange_n(at, NULL, __ATOMIC_ACQ_REL);
        const bool goes = its && !its->life;
        if (its && its->life) its->life--;
        if (goes || !its) {
            if (its) let_go(its);
            if (put(at, r)) return;
        } else if (!put(at, its)) let_go(its);
    }
    let_go(r);
}

purr_rest_rows *purr_rest_rows_take(const uint32_t system, const uint32_t archetype, const purr_table *t, const purr_columns *c,
                                    const uint32_t chunk, const purr_rest_span *spans, const uint32_t count)
{
    if (__atomic_load_n(&off, __ATOMIC_RELAXED) || purr_table_rows(t, c->shift, chunk) < PURR_REST_ROWS_FEWEST
        || (1u << c->shift) > PURR_REST_ROWS_MOST) return NULL;
    rest_tables *all = tables();
    const uint64_t place = place_of(system, archetype, chunk);
    for (uint64_t k = 0; k < NEAR; k++) {
        purr_rest_rows **at = &all->rows[(place + k) % ROWS];
        purr_rest_rows *r = __atomic_exchange_n(at, NULL, __ATOMIC_ACQ_REL);
        if (!r) continue;
        if (r->system != system || r->archetype != archetype || r->chunk != chunk) {
            if (!put(at, r)) let_go(r);
            continue;
        }
        r->life = LIFE;
        if (!r->skips) return r;
        r->skips--;
        if (!put(at, r)) let_go(r);
        return NULL;
    }
    uint8_t *runs = &all->runs[place % RUNS];
    const uint8_t before = __atomic_load_n(runs, __ATOMIC_RELAXED);
    if (before < PURR_REST_RUNS) {
        __atomic_store_n(runs, (uint8_t)(before + 1u), __ATOMIC_RELAXED);
        return NULL;
    }
    size_t held = 0;
    uint32_t lanes = 0;
    for (uint32_t s = 0; s < count; s++) {
        if (spans[s].first == UINT16_MAX) continue;
        for (uint32_t k = 0; k < spans[s].lanes; k++) held += (size_t)c->sizes[spans[s].first + k] << c->shift;
        lanes += spans[s].lanes;
    }
    const size_t bytes = sizeof(purr_rest_rows) + 2u * lanes * sizeof(uint64_t) + held;
    if (__atomic_add_fetch(&all->rows_bytes, bytes, __ATOMIC_RELAXED) > ROWS_BYTES) {
        __atomic_fetch_sub(&all->rows_bytes, bytes, __ATOMIC_RELAXED);
        return NULL;
    }
    purr_rest_rows *r = purr_alloc_zeroed(1, bytes);
    r->system = system;
    r->archetype = archetype;
    r->chunk = chunk;
    r->lanes = lanes;
    r->life = LIFE;
    r->bytes = bytes;
    return r;
}

// Where a lane's rows hold something else than the kept ones, marked in `other`, and the kept ones hold that now
static void lane_other(const uint8_t *is, uint8_t *was, const uint32_t size, const uint32_t rows, uint32_t *restrict other)
{
    if (size == 4u) {
        const uint32_t *restrict now = (const uint32_t *)(const void *)is;
        uint32_t *restrict kept = (uint32_t *)(void *)was;
        for (uint32_t i = 0; i < rows; i++) {
            other[i] |= now[i] ^ kept[i];
            kept[i] = now[i];
        }
        return;
    }
    for (uint32_t i = 0; i < rows; i++) other[i] |= memcmp(is + (size_t)i * size, was + (size_t)i * size, size) != 0;
    memcpy(was, is, (size_t)rows * size);
}

// The rows that hold something else than the kept ones in any lane of the spans, or in those `written`. False: none does
static bool rows_other(purr_rest_rows *r, const purr_table *t, const purr_columns *c, const uint32_t chunk, const purr_rest_span *spans,
                       const uint32_t count, const bool written, const uint32_t rows, uint32_t *other)
{
    bool any = false;
    uint64_t *which = r->which;
    uint8_t *held = (uint8_t *)(r->which + 2u * r->lanes);
    for (uint32_t s = 0; s < count; s++) {
        if (spans[s].first == UINT16_MAX) continue;
        for (uint32_t k = 0; k < spans[s].lanes; k++, which += 2) {
            const uint32_t column = spans[s].first + k, size = c->sizes[column];
            uint8_t *was = held;
            held += (size_t)size << c->shift;
            if (written && !spans[s].written) continue;
            const purr_page *p = t->pages[chunk * c->count + column];
            const bool known = __atomic_load_n(&p->hashed, __ATOMIC_ACQUIRE) != UINT32_MAX;
            const uint64_t version = known ? purr_page_version(p) : 0u, page = known ? (uint64_t)(uintptr_t)p : 0u;
            if (known && which[0] == version && which[1] == page) continue;
            which[0] = version;
            which[1] = page;
            const uint8_t *is = purr_table_column(t, c, chunk, column);
            if (memcmp(is, was, (size_t)rows * size) == 0) continue;
            if (!any) memset(other, 0, rows * sizeof *other);
            any = true;
            lane_other(is, was, size, rows, other);
        }
    }
    return any;
}

static bool bit_of(const uint64_t *bits, const uint32_t i)
{
    return bits[i / 64u] >> (i % 64u) & 1u;
}

purr_rest_rows *purr_rest_rows_ask(purr_rest_rows *r, const purr_table *t, const purr_columns *c, const uint32_t chunk,
                                   const purr_rest_span *spans, const uint32_t count, const uint64_t above, const bool runs_all)
{
    if (!above) {
        give_back(r);
        return NULL;
    }
    const uint32_t rows = purr_table_rows(t, c->shift, chunk);
    if (r->count != rows) { // Nothing is kept of a row it didn't have
        const uint32_t both = r->count < rows ? r->count : rows;
        for (uint32_t i = both; i < PURR_REST_ROWS_MOST; i++) r->nothing[i / 64u] &= ~(UINT64_C(1) << (i % 64u));
        memset(r->which, 0, 2u * r->lanes * sizeof *r->which);
        r->count = rows;
    }
    uint32_t other[PURR_REST_ROWS_MOST];
    if (rows_other(r, t, c, chunk, spans, count, false, rows, other)) {
        for (uint32_t i = 0; i < rows; i++) r->nothing[i / 64u] &= ~((uint64_t)(other[i] != 0u) << (i % 64u));
    }
    if (r->above != above) memset(r->nothing, 0, sizeof r->nothing);
    r->above = above;
    uint32_t alone = 0;
    for (uint32_t w = 0; w < PURR_REST_ROWS_MOST / 64u; w++) alone += (uint32_t)__builtin_popcountll(r->nothing[w]);
    memcpy(r->alone, r->nothing, sizeof r->alone);
    memcpy(r->passed, r->nothing, sizeof r->passed);
    if (runs_all) memset(r->passed, 0, sizeof r->passed);
    r->all = runs_all;
    if (!purr_table_whole(t, chunk)) {
        const purr_entity *entities = (const purr_entity *)(const void *)purr_table_column(t, c, chunk, 0);
        for (uint32_t i = 0; i < rows; i++) r->passed[i / 64u] |= (uint64_t)purr_row_gone(&entities[i]) << (i % 64u);
    }
    // What it takes to ask is little beside a run of the rows, and wasted where they all move: from the second time in a
    // row on, it isn't asked for a while. (Once, it's what is above them that moved, or the first look after a while)
    if (r->tried && alone < rows / 4u) r->wait = !r->wait ? 1u : r->wait == 1u ? 4u : r->wait < WAIT ? 2u * r->wait : WAIT;
    else if (r->tried) r->wait = 0;
    r->skips = r->tried && r->wait > 1u ? r->wait : 0u;
    r->tried = !r->skips;
    return r;
}

uint32_t purr_rest_rows_run(const purr_rest_rows *r, uint32_t *at, const uint32_t to)
{
    uint32_t from = *at;
    while (from < to) {
        const uint64_t left = ~r->passed[from / 64u] >> (from % 64u);
        if (left) {
            from += (uint32_t)__builtin_ctzll(left);
            break;
        }
        from = (from / 64u + 1u) * 64u;
    }
    if (from >= to) return *at = to;
    *at = from;
    uint32_t end = from;
    while (end < to) {
        const uint64_t passed = r->passed[end / 64u] >> (end % 64u);
        if (passed) {
            end += (uint32_t)__builtin_ctzll(passed);
            break;
        }
        end = (end / 64u + 1u) * 64u;
    }
    return end < to ? end : to;
}

bool purr_rest_rows_none(purr_rest_rows *r)
{
    uint32_t at = 0;
    if (r->all || purr_rest_rows_run(r, &at, r->count) != at) return false;
    give_back(r);
    return true;
}

bool purr_rest_rows_ran(purr_rest_rows *r, const purr_table *t, const purr_columns *c, const uint32_t chunk, const purr_rest_span *spans,
                        const uint32_t count)
{
    bool kept = true;
    uint32_t other[PURR_REST_ROWS_MOST];
    const bool any = rows_other(r, t, c, chunk, spans, count, true, r->count, other);
    memset(r->nothing, 0, sizeof r->nothing);
    for (uint32_t i = 0; i < r->count; i++) {
        const bool changed = any && other[i] != 0u;
        if (changed && bit_of(r->alone, i)) kept = false;
        r->nothing[i / 64u] |= (uint64_t)!changed << (i % 64u);
    }
    give_back(r);
    return kept;
}

// ---------------------------------------------------------------------------

void purr_rest_forget(void)
{
    rest_tables *t = __atomic_load_n(&made, __ATOMIC_ACQUIRE);
    if (!t) return;
    for (uint32_t k = 0; k < ROWS; k++) free(t->rows[k]);
    memset(t, 0, sizeof *t);
}

void purr_rest_set(const bool on)
{
    __atomic_store_n(&off, !on, __ATOMIC_RELAXED);
    purr_rest_forget();
}

_Noreturn void purr_rest_broken(const char *system, const uint32_t archetype, const uint32_t chunk)
{
    fprintf(stderr, "purr: Unexpected change: system %s changed chunk %u of archetype %u, which it would have left alone "
                    "(PURR_REST_CHECKS): report it with the game's code\n", system, (unsigned)chunk, (unsigned)archetype);
    abort();
}
