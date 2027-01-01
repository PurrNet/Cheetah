#include "purr/store.h"
#include "purr/debug.h"
#include "purr/text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FIRST_ROOM 4u

PURR_THREAD_LOCAL purr_store *purr_active_stores;
PURR_THREAD_LOCAL const purr_store *purr_confirmed_stores;
PURR_THREAD_LOCAL purr_gliding *purr_glides;
PURR_THREAD_LOCAL const purr_objects_code *purr_objects_runs;

void purr_object_refs_add(purr_object_refs *refs, const uint32_t store, const uint32_t id)
{
    if (refs->count == refs->room) {
        const uint32_t room = refs->room ? refs->room * 2u : 16u;
        purr_object_ref *items = purr_scratch_memory((size_t)room * sizeof *items);
        if (refs->count) memcpy(items, refs->items, (size_t)refs->count * sizeof *items);
        refs->items = items;
        refs->room = room;
    }
    refs->items[refs->count++] = (purr_object_ref){store, id};
}

static uint32_t ref_place(const uint32_t store, const uint32_t id)
{
    const uint64_t n = ((uint64_t)store << 32 | purr_objects_itself(id)) * UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(n >> 32);
}

uint32_t purr_object_refs_number(purr_object_refs *refs, const uint32_t store, const uint32_t id)
{
    if (!refs->places || refs->count * 2u > refs->mask) {
        const uint32_t mask = refs->places ? refs->mask * 2u + 1u : 31u;
        uint32_t *places = purr_scratch_memory(((size_t)mask + 1u) * sizeof *places);
        memset(places, 0, ((size_t)mask + 1u) * sizeof *places);
        for (uint32_t i = 0; i < refs->count; i++) {
            uint32_t at = ref_place(refs->items[i].store, refs->items[i].id) & mask;
            while (places[at]) at = (at + 1u) & mask;
            places[at] = i + 1u;
        }
        refs->places = places;
        refs->mask = mask;
    }
    uint32_t at = ref_place(store, id) & refs->mask;
    for (; refs->places[at]; at = (at + 1u) & refs->mask) {
        const purr_object_ref had = refs->items[refs->places[at] - 1u];
        if (had.store == store && purr_objects_itself(had.id) == purr_objects_itself(id)) return refs->places[at];
    }
    purr_object_refs_add(refs, store, id);
    refs->places[at] = refs->count;
    return refs->count;
}

uint32_t purr_object_noted(purr_object_notes *notes, const uint32_t store, const uint32_t id, bool *fresh)
{
    const uint32_t met = notes->met.count, n = purr_object_refs_number(&notes->met, store, id) - 1u;
    *fresh = notes->met.count != met;
    if (!*fresh) return n;
    if (n >= notes->room) {
        const uint32_t room = notes->room ? notes->room * 2u : 16u;
        uint32_t *const more = purr_scratch_memory((size_t)room * sizeof *more);
        if (n) memcpy(more, notes->notes, (size_t)n * sizeof *more);
        notes->notes = more;
        notes->room = room;
    }
    notes->notes[n] = 0u;
    return n;
}

void purr_object_endless(const char *name, const char *file, const int line)
{
    char text[512];
    snprintf(text, sizeof text, "%s is handed on as a plain value, and its objects hold each other in a ring, or more than %u in a row, so that "
             "value would never end: it's empty there. Hand on what's needed of it, or keep the index of an object where it holds the one before it",
             name, PURR_OBJECT_DEPTH);
    purr_debug_error_at(text, file, line);
}

static uint32_t bytes_of(const uint64_t n)
{
    if (n > UINT32_MAX) purr_out_of_memory();
    return (uint32_t)n;
}

static uint32_t room_for(const uint32_t count)
{
    if (count > PURR_STORE_CHUNK) return PURR_STORE_CHUNK;
    uint32_t room = FIRST_ROOM;
    while (room < count) room *= 2u;
    return room;
}

static uint32_t col_page_bytes(const purr_objects_desc *desc, const uint32_t col, const uint32_t cap)
{
    if (col < desc->data_cols) return bytes_of((uint64_t)cap * desc->col_sizes[col]);
    if (col == desc->data_cols) return purr_objects_bitmap_bytes(cap);
    return bytes_of((uint64_t)cap * 4u);
}

static uint32_t col_used_bytes(const purr_objects_desc *desc, const uint32_t col, const uint32_t rows)
{
    if (col < desc->data_cols) return bytes_of((uint64_t)rows * desc->col_sizes[col]);
    if (col == desc->data_cols) return purr_objects_bitmap_bytes(rows);
    return bytes_of((uint64_t)rows * 4u);
}

static void make_room(purr_store *st, const purr_objects_desc *desc, const uint32_t chunks)
{
    if (chunks <= st->room) return;
    const uint32_t old_room = st->room;
    uint32_t room = old_room ? old_room * 2u : 4u;
    while (room < chunks) room *= 2u;
    const uint32_t tc = desc->total_cols;

    st->pages = purr_realloc(st->pages, (size_t)old_room * tc * sizeof *st->pages,
                             (size_t)room * tc * sizeof *st->pages);
    if (room > old_room) {
        memset(st->pages + (size_t)old_room * tc, 0, (size_t)(room - old_room) * tc * sizeof *st->pages);
    }

    uint8_t **new_rslab = purr_alloc_zeroed((size_t)tc * room, sizeof *new_rslab);
    uint8_t **new_wslab = purr_alloc_zeroed((size_t)tc * room, sizeof *new_wslab);
    if (!st->rcols) st->rcols = purr_alloc(tc * sizeof *st->rcols);
    if (!st->wcols) st->wcols = purr_alloc(tc * sizeof *st->wcols);
    if (old_room) {
        for (uint32_t k = 0; k < tc; k++) {
            memcpy(new_rslab + (size_t)k * room, st->rslab + (size_t)k * old_room, old_room * sizeof *new_rslab);
            memcpy(new_wslab + (size_t)k * room, st->wslab + (size_t)k * old_room, old_room * sizeof *new_wslab);
        }
        free(st->rslab);
        free(st->wslab);
    }
    st->rslab = new_rslab;
    st->wslab = new_wslab;
    for (uint32_t k = 0; k < tc; k++) {
        st->rcols[k] = st->rslab + (size_t)k * room;
        st->wcols[k] = st->wslab + (size_t)k * room;
    }

    st->chunk_free_mask = purr_realloc(st->chunk_free_mask, old_room * sizeof *st->chunk_free_mask,
                                       room * sizeof *st->chunk_free_mask);
    memset(st->chunk_free_mask + old_room, 0, (room - old_room) * sizeof *st->chunk_free_mask);

    const uint32_t old_words = (old_room + 63u) >> 6;
    const uint32_t new_words = (room + 63u) >> 6;
    if (new_words > old_words) {
        st->has_free = purr_realloc(st->has_free, old_words * sizeof *st->has_free,
                                    new_words * sizeof *st->has_free);
        memset(st->has_free + old_words, 0, (new_words - old_words) * sizeof *st->has_free);
    }

    st->room = room;
}

static void rebuild_free_index(purr_store *st, const purr_objects_desc *desc)
{
    const uint32_t groups = (st->room + 63u) >> 6;
    if (groups) memset(st->has_free, 0, groups * sizeof *st->has_free);
    st->first_free_chunk = st->chunks;
    st->live_count = 0u;
    const uint32_t alive_col = desc->data_cols;
    for (uint32_t c = 0; c < st->chunks; c++) {
        const uint32_t cap = purr_objects_chunk_cap(st, c);
        const uint32_t words = (cap + 63u) >> 6;
        const uint64_t *bits = (const uint64_t *)(const void *)st->rcols[alive_col][c];
        uint16_t mask = 0u;
        for (uint32_t w = 0; w < words; w++) {
            const uint32_t wcap = cap - (w << 6);
            const uint64_t full = wcap >= 64u ? UINT64_MAX : (UINT64_C(1) << wcap) - 1u;
            const uint64_t v = bits[w] & full;
            st->live_count += (uint32_t)__builtin_popcountll(v);
            if (v != full) mask |= (uint16_t)(1u << w);
        }
        st->chunk_free_mask[c] = mask;
        if (mask) {
            st->has_free[c >> 6] |= UINT64_C(1) << (c & 63u);
            if (st->first_free_chunk == st->chunks) st->first_free_chunk = c;
        }
    }
}

uint8_t *purr_objects_own_page(purr_page **page_slot, uint8_t **rcol_slot, uint8_t **wcol_slot)
{
    purr_page *p = *page_slot;
    purr_page *own = purr_page_own(p, 1u, p->size);
    *page_slot = own;
    uint8_t *data = (uint8_t *)purr_page_data(own);
    *rcol_slot = data;
    *wcol_slot = data;
    return data;
}

void purr_objects_zct_push_slow(purr_store *st, const uint32_t slot)
{
    const uint32_t old_room = st->zct_room;
    const uint32_t room = old_room ? old_room * 2u : 64u;
    st->zct = purr_realloc(st->zct, old_room * sizeof *st->zct, room * sizeof *st->zct);
    st->zct_room = room;
    st->zct[st->zct_count++] = slot;
}

void purr_objects_keep_slow(purr_store *st, const uint32_t slot)
{
    const uint32_t old_room = st->kept_room;
    const uint32_t room = old_room ? old_room * 2u : 64u;
    st->kept = purr_realloc(st->kept, old_room * sizeof *st->kept, room * sizeof *st->kept);
    st->kept_room = room;
    st->kept[st->kept_count++] = slot;
}

// Room for `new_cap` objects in the store's only chunk, in pages of that size: every column's address changes
static void grow_first(purr_store *st, const purr_objects_desc *desc, const uint32_t new_cap)
{
    const uint32_t tc = desc->total_cols, old_cap = st->last_room;
    for (uint32_t k = 0; k < tc; k++) {
        purr_page *old_p = st->pages[k];
        const uint32_t new_bytes = col_page_bytes(desc, k, new_cap);
        purr_page *new_p = purr_page_new(new_bytes);
        const uint32_t keep = col_page_bytes(desc, k, old_cap);
        memcpy(purr_page_data(new_p), purr_page_data(old_p), keep);
        purr_page_release(old_p, 1u);
        st->pages[k] = new_p;
        uint8_t *data = (uint8_t *)purr_page_data(new_p);
        st->rcols[k][0] = data;
        st->wcols[k][0] = data;
    }
    st->last_room = new_cap;
    const uint32_t words = (new_cap + 63u) >> 6;
    const uint64_t *bits = (const uint64_t *)(const void *)st->rcols[desc->data_cols][0];
    uint16_t mask = 0u;
    for (uint32_t w = 0; w < words; w++) {
        const uint32_t wcap = new_cap - (w << 6);
        const uint64_t full = wcap >= 64u ? UINT64_MAX : (UINT64_C(1) << wcap) - 1u;
        if ((bits[w] & full) != full) mask |= (uint16_t)(1u << w);
    }
    st->chunk_free_mask[0] = mask;
    st->has_free[0] |= 1u;
    st->first_free_chunk = 0u;
}

void purr_objects_settle_slow(purr_store *st, const purr_objects_desc *desc)
{
    grow_first(st, desc, PURR_STORE_CHUNK);
}

static void grow_store(purr_store *st, const purr_objects_desc *desc)
{
    const uint32_t tc = desc->total_cols;
    // Grow the sole small chunk before adding a second chunk.
    if (st->chunks == 1u && st->last_room < PURR_STORE_CHUNK) {
        grow_first(st, desc, st->last_room * 2u);
        return;
    }

    const uint32_t c = st->chunks;
    make_room(st, desc, c + 1u);
    const uint32_t cap = c == 0u ? FIRST_ROOM : PURR_STORE_CHUNK;
    for (uint32_t k = 0; k < tc; k++) {
        purr_page *p = purr_page_new(col_page_bytes(desc, k, cap));
        st->pages[(size_t)c * tc + k] = p;
        uint8_t *data = (uint8_t *)purr_page_data(p);
        st->rcols[k][c] = data;
        st->wcols[k][c] = data;
    }
    st->chunks = c + 1u;
    st->last_room = cap;
    const uint32_t words = (cap + 63u) >> 6;
    st->chunk_free_mask[c] = (uint16_t)((1u << words) - 1u);
    st->has_free[c >> 6] |= UINT64_C(1) << (c & 63u);
    if (st->first_free_chunk > c) st->first_free_chunk = c;
}

uint32_t purr_objects_alloc_slow(purr_store *st, const purr_objects_desc *desc, const bool push_zct)
{
    if (st->first_free_chunk >= st->chunks) {
        grow_store(st, desc);
    } else {
        (void)purr_objects_own_col(st, desc, desc->data_cols, st->first_free_chunk);
    }
    return purr_objects_alloc_raw(st, desc, push_zct);
}

void purr_objects_trim_slow(purr_store *st, const purr_objects_desc *desc)
{
    const uint32_t alive_col = desc->data_cols;
    const uint32_t tc = desc->total_cols;
    while (st->count > 0u) {
        const uint32_t last = st->count - 1u;
        const uint32_t c = last >> PURR_STORE_SHIFT;
        const uint32_t in = last & PURR_STORE_MASK;
        const uint64_t *bits = (const uint64_t *)(const void *)st->rcols[alive_col][c];
        const uint32_t w = in >> 6;
        const uint32_t b = in & 63u;
        const uint64_t mask = b == 63u ? UINT64_MAX : (UINT64_C(1) << (b + 1u)) - 1u;
        const uint64_t v = bits[w] & mask;
        if (v) {
            const uint32_t hi = 63u - (uint32_t)__builtin_clzll(v);
            st->count = (c << PURR_STORE_SHIFT) | (w << 6) | hi;
            st->count++;
            break;
        }
        // All bits 0..b in word w are 0; scan earlier words in chunk c.
        uint32_t ww = w;
        bool found = false;
        while (ww > 0u) {
            ww--;
            if (bits[ww]) {
                const uint32_t hi = 63u - (uint32_t)__builtin_clzll(bits[ww]);
                st->count = (c << PURR_STORE_SHIFT) | (ww << 6) | hi;
                st->count++;
                found = true;
                break;
            }
        }
        if (found) break;
        // Entire chunk c is empty: drop it and continue.
        st->count = c << PURR_STORE_SHIFT;
        while (st->chunks > c) {
            const uint32_t drop = st->chunks - 1u;
            for (uint32_t k = 0; k < tc; k++) {
                purr_page_release(st->pages[(size_t)drop * tc + k], 1u);
                st->pages[(size_t)drop * tc + k] = NULL;
                st->rcols[k][drop] = NULL;
                st->wcols[k][drop] = NULL;
            }
            st->chunk_free_mask[drop] = 0u;
            st->has_free[drop >> 6] &= ~(UINT64_C(1) << (drop & 63u));
            st->chunks--;
        }
        st->last_room = st->chunks ? PURR_STORE_CHUNK : 0u;
    }
    if (st->first_free_chunk > st->chunks) st->first_free_chunk = st->chunks;
}

void purr_objects_reclaim_slow(purr_store *st, const purr_objects_desc *desc,
                             void (*drop_fields)(void *ctx, uint32_t id), void *ctx)
{
    const uint32_t alive_col = desc->data_cols;
    const uint32_t rc_col = desc->data_cols + 1u;
    bool freed_any = false;
    for (uint32_t i = 0; i < st->zct_count; i++) {
        const uint32_t slot = st->zct[i];
        if (slot >= st->count) continue;
        const uint32_t c = slot >> PURR_STORE_SHIFT;
        const uint32_t in = slot & PURR_STORE_MASK;
        const uint32_t rc = ((const uint32_t *)(const void *)st->rcols[rc_col][c])[in];
        const bool fresh = rc == PURR_STORE_FRESH; // Its row's own to its end: it has nothing to let go of
        if (rc != 0u && !fresh) continue;
        const uint64_t *rbits = (const uint64_t *)(const void *)st->rcols[alive_col][c];
        const uint32_t w = in >> 6;
        const uint64_t bit = UINT64_C(1) << (in & 63u);
        if (!(rbits[w] & bit)) continue; // Already freed earlier in this pass

        // Mark dead first so recursive drops cannot double-free.
        uint8_t *abase = st->wcols[alive_col][c];
        if (!abase) abase = purr_objects_own_col(st, desc, alive_col, c);
        ((uint64_t *)(void *)abase)[w] &= ~bit;
        st->live_count--;
        st->chunk_free_mask[c] |= (uint16_t)(1u << w);
        st->has_free[c >> 6] |= UINT64_C(1) << (c & 63u);
        if (c < st->first_free_chunk) st->first_free_chunk = c;
        freed_any = true;

        if (fresh) ((uint32_t *)(void *)st->wcols[rc_col][c])[in] = 0u; // (Written as it was made, so this store's own)
        else if (drop_fields) drop_fields(ctx, slot + 1u);

        // Zero data lanes so freed slots stay canonical for hash/pack/delta.
        for (uint32_t k = 0; k < desc->data_cols; k++) {
            const uint32_t sz = desc->col_sizes[k];
            uint8_t *dbase = st->wcols[k][c];
            if (!dbase) dbase = purr_objects_own_col(st, desc, k, c);
            if (sz == 4u) memset(dbase + (size_t)in * 4u, 0, 4u);
            else memset(dbase + (size_t)in * sz, 0, sz);
        }
    }
    st->zct_count = 0u;
    if (freed_any) purr_objects_trim_slow(st, desc);
}

void purr_stores_reclaim(purr_store *stores, const purr_objects_cycle_hooks *hooks, const uint16_t *which, const uint32_t count, void *ctx)
{
    for (bool again = true; again;) {
        again = false;
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t s = which ? which[i] : i;
            if (!stores[s].zct_count) continue;
            again = true;
            purr_objects_reclaim_slow(&stores[s], hooks[s].desc, hooks[s].drop_fields, ctx);
        }
    }
}


void purr_stores_rows(purr_store *stores, const uint16_t *rows, const uint32_t row_count, const uint16_t *later, const uint32_t later_count,
                      const bool on)
{
    for (uint32_t i = 0; i < row_count; i++) stores[rows[i]].rows = on;
    for (uint32_t i = 0; i < later_count; i++) stores[later[i]].later = on;
    purr_scratch_rows = on;
}

void purr_stores_land(purr_store *stores, const purr_objects_cycle_hooks *hooks, const uint16_t *rows, const uint32_t count, void *ctx)
{
    for (bool again = true; again;) {
        again = false;
        for (uint32_t i = 0; i < count; i++) {
            purr_store *const st = &stores[rows[i]];
            const purr_objects_cycle_hooks *const h = &hooks[rows[i]];
            // (Taking one in can have others kept, of its own type too)
            for (uint32_t k = 0; k < st->kept_count; k++) {
                const uint32_t idx = st->kept[k], c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;
                uint32_t *const r = &((uint32_t *)(void *)st->wcols[h->desc->data_cols + 1u][c])[in];
                if (*r <= PURR_STORE_FRESH) continue; // Taken in already, or let go of again
                *r &= ~PURR_STORE_FRESH;
                if (*r > 1u) st->twice++;
                h->land_fields(ctx, idx + 1u);
                again = true;
            }
            st->kept_count = 0u;
        }
    }
}

void purr_stores_apart(purr_store *stores, const purr_objects_desc *const *descs, const purr_objects_lane *lanes, const uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t k = lanes[i].col;
        const purr_objects_desc *const desc = descs[lanes[i].store];
        purr_store *const st = &stores[lanes[i].store];
        purr_page **const was = purr_alloc((size_t)st->chunks * sizeof *was);
        if (st->was_room <= k) {
            st->was = purr_realloc(st->was, st->was_room * sizeof *st->was, desc->total_cols * sizeof *st->was);
            memset(st->was + st->was_room, 0, (desc->total_cols - st->was_room) * sizeof *st->was);
            st->was_room = desc->total_cols;
        }
        st->was[k] = was;
        for (uint32_t c = 0; c < st->chunks; c++) {
            purr_page *const p = st->pages[(size_t)c * desc->total_cols + k];
            was[c] = NULL;
            if (st->wcols[k][c]) continue;
            if (purr_page_refs(p) != 1u) {
                purr_page_retain(p); // The one that others have: kept until it's known whether this one is any other
                was[c] = p;
            }
            (void)purr_objects_own_col(st, desc, k, c);
        }
    }
}

void purr_stores_together(purr_store *stores, const purr_objects_desc *const *descs, const purr_objects_lane *lanes, const uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t k = lanes[i].col;
        const purr_objects_desc *const desc = descs[lanes[i].store];
        purr_store *const st = &stores[lanes[i].store];
        purr_page **const was = st->was[k];
        st->was[k] = NULL;
        for (uint32_t c = 0; c < st->chunks; c++) {
            purr_page *const p = was[c];
            if (!p) continue;
            purr_page **const at = &st->pages[(size_t)c * desc->total_cols + k];
            if (memcmp(purr_page_data(p), purr_page_data(*at), col_used_bytes(desc, k, purr_objects_chunk_rows(st, c))) != 0) {
                purr_page_release(p, 1u);
                continue;
            }
            purr_page_release(*at, 1u);
            *at = p;
            st->rcols[k][c] = (uint8_t *)purr_page_data(p);
            st->wcols[k][c] = NULL;
        }
        free(was);
    }
}

// Columns with no chunk of its own to write, for a store nothing changes: `cols` of them, all of one row of `chunks`
typedef struct purr_objects_blank {
    struct purr_objects_blank *before; // Smaller ones, which stores in use may still have
    uint32_t cols, chunks;
    uint8_t **rows[];
} purr_objects_blank;

void purr_objects_free(purr_store *st, const purr_objects_desc *desc)
{
    if (st->chunks) purr_page_release_many(st->pages, st->chunks * desc->total_cols);
    free(st->pages);
    free(st->rcols);
    free(st->wcols);
    free(st->rslab);
    free(st->wslab);
    free(st->chunk_free_mask);
    free(st->has_free);
    free(st->zct);
    free(st->kept);
    free(st->was);
    free(st->lent);
    free(st->origins);
    while (st->blank) {
        purr_objects_blank *const before = st->blank->before;
        free(st->blank);
        st->blank = before;
    }
    memset(st, 0, sizeof *st);
}

void purr_objects_copy(purr_store *to, const purr_store *from, const purr_objects_desc *desc)
{
    if (to == from) return;
    const uint32_t tc = desc->total_cols;
    const uint32_t old_chunks = to->chunks;
    const uint32_t new_chunks = from->chunks;
    to->collect_at = from->collect_at;
    to->now = from->now;
    to->twice = from->twice;
    if (!(old_chunks | new_chunks | from->zct_count)) { // No object in either, as most types' stores are between two ticks
        to->zct_count = 0u;
        return;
    }
    if (old_chunks > new_chunks) {
        purr_page_release_many(to->pages + (size_t)new_chunks * tc, (old_chunks - new_chunks) * tc);
        for (uint32_t c = new_chunks; c < old_chunks; c++) {
            for (uint32_t k = 0; k < tc; k++) {
                to->pages[(size_t)c * tc + k] = NULL;
                to->rcols[k][c] = NULL;
                to->wcols[k][c] = NULL;
            }
        }
    }
    make_room(to, desc, new_chunks);
    const uint32_t shared = old_chunks < new_chunks ? old_chunks : new_chunks;
    purr_page *drop[64];
    uint32_t dropped = 0u;
    bool lives = old_chunks != new_chunks; // Whether any was made or died: the free slots are what the alive bits say
    for (uint32_t c = 0; c < shared; c++) {
        purr_page *const *const has = from->pages + (size_t)c * tc, **const at = to->pages + (size_t)c * tc;
        for (uint32_t k = 0; k < tc; k++) {
            purr_page *const p = has[k];
            if (at[k] == p) continue; // (Two have it, so neither writes to it where it is)
            purr_page_retain(p);
            if (dropped == 64u) {
                purr_page_release_many(drop, dropped);
                dropped = 0u;
            }
            drop[dropped++] = at[k];
            at[k] = p;
            lives |= k == desc->data_cols;
            to->rcols[k][c] = (uint8_t *)purr_page_data(p);
            to->wcols[k][c] = NULL;
            if (from->wcols[k][c]) from->wcols[k][c] = NULL;
        }
    }
    if (dropped) purr_page_release_many(drop, dropped);
    for (uint32_t c = shared; c < new_chunks; c++) {
        for (uint32_t k = 0; k < tc; k++) {
            purr_page *p = from->pages[(size_t)c * tc + k];
            purr_page_retain(p);
            to->pages[(size_t)c * tc + k] = p;
            to->rcols[k][c] = (uint8_t *)purr_page_data(p);
            to->wcols[k][c] = NULL;
            if (from->wcols[k][c]) from->wcols[k][c] = NULL;
        }
    }
    if (lives && new_chunks) {
        memcpy(to->chunk_free_mask, from->chunk_free_mask, new_chunks * sizeof *to->chunk_free_mask);
        const uint32_t words = (new_chunks + 63u) >> 6;
        memcpy(to->has_free, from->has_free, words * sizeof *to->has_free);
        const uint32_t to_words = (to->room + 63u) >> 6;
        if (to_words > words) memset(to->has_free + words, 0, (to_words - words) * sizeof *to->has_free);
    } else if (lives && to->has_free) {
        memset(to->has_free, 0, ((to->room + 63u) >> 6) * sizeof *to->has_free);
    }
    to->count = from->count;
    to->chunks = new_chunks;
    to->last_room = from->last_room;
    to->live_count = from->live_count;
    to->first_free_chunk = from->first_free_chunk;
    if (from->zct_count) {
        if (to->zct_room < from->zct_count) {
            to->zct = purr_realloc(to->zct, to->zct_room * sizeof *to->zct, from->zct_count * sizeof *to->zct);
            to->zct_room = from->zct_count;
        }
        memcpy(to->zct, from->zct, from->zct_count * sizeof *to->zct);
        to->zct_count = from->zct_count;
    } else {
        to->zct_count = 0u;
    }
}

uint64_t purr_objects_hash(uint64_t h, const purr_store *st, const purr_objects_desc *desc)
{
    h = purr_hash_u64(h, st->count);
    h = purr_hash_u64(h, st->collect_at);
    const uint32_t hashed_cols = desc->data_cols + 1u; // data columns + alive bitmap (refs rebuilt on unpack)
    const uint32_t tc = desc->total_cols;
    for (uint32_t c = 0; c < st->chunks; c++) {
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        for (uint32_t k = 0; k < hashed_cols; k++) {
            purr_page *p = st->pages[(size_t)c * tc + k];
            const uint32_t used = col_used_bytes(desc, k, rows);
            if (st->wcols[k][c]) st->wcols[k][c] = NULL;
            h = purr_hash_u64(h, purr_page_hash(p, used));
        }
    }
    return h;
}

void purr_objects_stale(const purr_store *st, const purr_objects_desc *desc, purr_stale_pages *s)
{
    const uint32_t hashed_cols = desc->data_cols + 1u;
    const uint32_t tc = desc->total_cols;
    for (uint32_t c = 0; c < st->chunks; c++) {
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        for (uint32_t k = 0; k < hashed_cols; k++) {
            purr_page *p = st->pages[(size_t)c * tc + k];
            const uint32_t used = col_used_bytes(desc, k, rows);
            if (st->wcols[k][c]) st->wcols[k][c] = NULL;
            purr_page_stale(s, p, used);
        }
    }
}

void purr_objects_unnamed(purr_store *st, const purr_objects_desc *desc)
{
    for (uint32_t id = 1; id <= st->count; id++) {
        const uint32_t c = (id - 1u) >> PURR_STORE_SHIFT, in = (id - 1u) & PURR_STORE_MASK;
        const uint32_t *counts = (const uint32_t *)(const void *)st->rcols[desc->data_cols + 1u][c];
        if (purr_objects_is_alive(st, desc, id) && counts[in] == 0u) purr_objects_zct_push(st, id - 1u);
    }
}

uint32_t purr_objects_packed_size(const purr_store *st, const purr_objects_desc *desc)
{
    uint64_t total = 8u; // count, collect_at
    for (uint32_t c = 0; c < st->chunks; c++) {
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        total += purr_objects_bitmap_bytes(rows);
        for (uint32_t k = 0; k < desc->data_cols; k++) {
            total += (uint64_t)rows * desc->col_sizes[k];
        }
    }
    return bytes_of(total);
}

// What a chunk of `cap` rows takes beside what's read of it: its references, and its marks. An object with no fields is
// a bit in what's read
static uint64_t made_bytes(const purr_objects_desc *desc, const uint32_t cap)
{
    return (uint64_t)(desc->total_cols - desc->data_cols - 1u) * (sizeof(purr_page) + col_page_bytes(desc, desc->data_cols + 1u, cap));
}

void purr_objects_pack(const purr_store *st, const purr_objects_desc *desc, purr_writer *w)
{
    purr_write_u32(w, st->count);
    purr_write_u32(w, st->collect_at);
    const uint32_t alive_col = desc->data_cols;
    for (uint32_t c = 0; c < st->chunks; c++) {
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        purr_write_bytes(w, st->rcols[alive_col][c], purr_objects_bitmap_bytes(rows));
    }
    for (uint32_t k = 0; k < desc->data_cols; k++) {
        for (uint32_t c = 0; c < st->chunks; c++) {
            const uint32_t rows = purr_objects_chunk_rows(st, c);
            purr_write_bytes(w, st->rcols[k][c], rows * desc->col_sizes[k]);
        }
    }
}

bool purr_objects_unpack(purr_store *st, const purr_objects_desc *desc, purr_reader *r)
{
    const uint32_t count = purr_read_u32(r);
    const uint32_t collect_at = purr_read_u32(r);
    if (r->failed) return false;
    const uint32_t chunks = (uint32_t)(((uint64_t)count + PURR_STORE_CHUNK - 1u) >> PURR_STORE_SHIFT);
    uint64_t need = 0u;
    for (uint32_t c = 0; c < chunks; c++) {
        const uint32_t base = c << PURR_STORE_SHIFT;
        const uint32_t rows = count - base < PURR_STORE_CHUNK ? count - base : PURR_STORE_CHUNK;
        need += purr_objects_bitmap_bytes(rows);
        for (uint32_t k = 0; k < desc->data_cols; k++) need += (uint64_t)rows * desc->col_sizes[k];
    }
    if (need > r->size - r->at) return false;
    const uint32_t tc = desc->total_cols;
    const uint32_t room = chunks ? room_for(count) : 0u;
    if (chunks && !purr_budget_take((uint64_t)(chunks - 1u) * made_bytes(desc, PURR_STORE_CHUNK) + made_bytes(desc, room))) return false;
    make_room(st, desc, chunks);
    for (uint32_t c = 0; c < chunks; c++) {
        const uint32_t cap = c + 1u == chunks ? room : PURR_STORE_CHUNK;
        for (uint32_t k = 0; k < tc; k++) {
            purr_page *p = purr_page_new(col_page_bytes(desc, k, cap));
            st->pages[(size_t)c * tc + k] = p;
            st->rcols[k][c] = (uint8_t *)purr_page_data(p);
            st->wcols[k][c] = NULL;
        }
    }
    st->count = count;
    st->collect_at = collect_at;
    st->chunks = chunks;
    st->last_room = room;
    const uint32_t alive_col = desc->data_cols;
    for (uint32_t c = 0; c < chunks; c++) {
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        const uint32_t bytes = purr_objects_bitmap_bytes(rows);
        memcpy(st->rcols[alive_col][c], purr_read_bytes(r, bytes), bytes);
    }
    for (uint32_t k = 0; k < desc->data_cols; k++) {
        for (uint32_t c = 0; c < chunks; c++) {
            const uint32_t rows = purr_objects_chunk_rows(st, c);
            const uint32_t bytes = rows * desc->col_sizes[k];
            memcpy(st->rcols[k][c], purr_read_bytes(r, bytes), bytes);
        }
    }
    if (r->failed) return false;
    rebuild_free_index(st, desc);
    return true;
}

void purr_objects_pack_delta(const purr_store *st, const purr_store *base, const purr_objects_desc *desc,
                           purr_delta_writer *d)
{
    purr_delta_number(d, st->count);
    purr_delta_number(d, st->collect_at);
    const uint32_t hashed_cols = desc->data_cols + 1u;
    const uint32_t tc = desc->total_cols;
    for (uint32_t c = 0; c < st->chunks; c++) {
        const bool based = base && c < base->chunks;
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        const uint32_t brows = based ? purr_objects_chunk_rows(base, c) : 0u;
        for (uint32_t k = 0; k < hashed_cols; k++) {
            const purr_page *p = st->pages[(size_t)c * tc + k];
            const purr_page *b = based ? base->pages[(size_t)c * tc + k] : NULL;
            const uint32_t stride = k < desc->data_cols ? desc->col_sizes[k] : 8u;
            purr_delta_region(d, purr_page_data(p), col_used_bytes(desc, k, rows),
                              b ? purr_page_data(b) : NULL, b ? col_used_bytes(desc, k, brows) : 0u,
                              b == p, stride);
        }
    }
    purr_delta_close(d);
}

bool purr_objects_unpack_delta(purr_store *st, const purr_store *base, const purr_objects_desc *desc,
                             purr_delta_reader *d)
{
    const uint32_t count = purr_delta_get_number(d);
    const uint32_t collect_at = purr_delta_get_number(d);
    if (d->bytes.failed) return false;
    const uint32_t chunks = (uint32_t)(((uint64_t)count + PURR_STORE_CHUNK - 1u) >> PURR_STORE_SHIFT);
    const uint32_t hashed_cols = desc->data_cols + 1u;
    const uint32_t tc = desc->total_cols;
    const uint64_t pages = (uint64_t)chunks * hashed_cols;
    if (pages > (uint64_t)(base ? base->chunks * hashed_cols : 0u) + (d->bytes.size - d->bytes.at)) return false;
    if (!purr_budget_take((uint64_t)chunks * tc * sizeof *st->pages * 2u)) return false;
    make_room(st, desc, chunks);
    const uint32_t room = chunks ? room_for(count) : 0u;
    st->count = count;
    st->collect_at = collect_at;
    st->last_room = room;
    for (uint32_t c = 0; c < chunks; c++) {
        const bool based = base && c < base->chunks;
        const uint32_t cap = c + 1u == chunks ? room : PURR_STORE_CHUNK;
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        const uint32_t brows = based ? purr_objects_chunk_rows(base, c) : 0u;
        if (!purr_budget_take(made_bytes(desc, cap))) return false;
        for (uint32_t k = 0; k < hashed_cols; k++) {
            purr_page *b = based ? base->pages[(size_t)c * tc + k] : NULL;
            const uint32_t page_size = col_page_bytes(desc, k, cap);
            purr_page *p = purr_delta_page(d, col_used_bytes(desc, k, rows), page_size, 1u, b,
                                           b ? col_used_bytes(desc, k, brows) : 0u,
                                           b && b->size == page_size);
            if (!p) {
                for (uint32_t m = 0; m < k; m++) purr_page_release(st->pages[(size_t)c * tc + m], 1u);
                return false;
            }
            if (p == b) base->wcols[k][c] = NULL; // Two have it now, so the base's next write is to a page of its own
            st->pages[(size_t)c * tc + k] = p;
            st->rcols[k][c] = (uint8_t *)purr_page_data(p);
            st->wcols[k][c] = NULL;
        }
        // Allocate fresh zeroed refs page (rebuilt from references right after unpack), and marks, which start over.
        for (uint32_t k = hashed_cols; k < tc; k++) {
            purr_page *rp = purr_page_new(col_page_bytes(desc, k, cap));
            st->pages[(size_t)c * tc + k] = rp;
            st->rcols[k][c] = (uint8_t *)purr_page_data(rp);
            st->wcols[k][c] = (uint8_t *)purr_page_data(rp);
        }
        st->chunks = c + 1u;
    }
    if (!purr_delta_closed(d)) return false;
    rebuild_free_index(st, desc);
    return true;
}

void purr_objects_hash_pages(const purr_store *st, const purr_objects_desc *desc, purr_writer *w)
{
    const uint32_t hashed_cols = desc->data_cols + 1u;
    const uint32_t tc = desc->total_cols;
    purr_write_varint(w, st->chunks * hashed_cols);
    for (uint32_t c = 0; c < st->chunks; c++) {
        const uint32_t rows = purr_objects_chunk_rows(st, c);
        for (uint32_t k = 0; k < hashed_cols; k++) {
            purr_page *p = st->pages[(size_t)c * tc + k];
            if (st->wcols[k][c]) st->wcols[k][c] = NULL;
            purr_write_u64(w, purr_page_hash(p, col_used_bytes(desc, k, rows)));
        }
    }
}

void purr_objects_need_pages(const purr_store *base, const purr_objects_desc *desc, purr_needs *n)
{
    const uint32_t hashed_cols = desc->data_cols + 1u;
    const uint32_t tc = desc->total_cols;
    const uint32_t count = purr_needs_count(n);
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t c = i / hashed_cols;
        const uint32_t k = i % hashed_cols;
        const bool have = c < base->chunks;
        const uint32_t used = have ? col_used_bytes(desc, k, purr_objects_chunk_rows(base, c)) : 0u;
        if (have) base->wcols[k][c] = NULL; // Its hash is kept with the page until the next write asks for the page again
        purr_needs_put(n, have, have ? purr_page_hash(base->pages[(size_t)c * tc + k], used) : 0u);
    }
}

bool purr_objects_rows_between(purr_objects_rows *rows, const purr_store *before, const purr_store *now, const purr_objects_desc *desc,
                             const uint32_t c)
{
    memset(rows, 0, sizeof *rows);
    const uint32_t alive = desc->data_cols;
    const uint32_t are = purr_objects_chunk_rows(now, c), were = c < before->chunks ? purr_objects_chunk_rows(before, c) : 0u;
    if (!were) return false;
    const uint64_t *const had = (const uint64_t *)(const void *)before->rcols[alive][c];
    const uint64_t *const has = (const uint64_t *)(const void *)now->rcols[alive][c];
    uint64_t any = 0u;
    for (uint32_t w = 0; w < (are + 63u) >> 6 && w < (were + 63u) >> 6; w++) any |= rows->at[w] = had[w] & has[w];
    return any != 0u;
}

uint8_t *purr_objects_between_col(purr_store *to, const purr_store *now, const purr_objects_desc *desc, const uint32_t col,
                                const uint32_t c)
{
    if (to->rcols == now->rcols) {
        uint8_t ***cols = purr_scratch_memory(desc->total_cols * sizeof *cols);
        memcpy(cols, now->rcols, desc->total_cols * sizeof *cols);
        to->rcols = cols;
    }
    if (to->rcols[col] == now->rcols[col]) {
        uint8_t **chunks = purr_scratch_memory(now->chunks * sizeof *chunks);
        memcpy(chunks, now->rcols[col], now->chunks * sizeof *chunks);
        to->rcols[col] = chunks;
    }
    if (to->rcols[col][c] != now->rcols[col][c]) return to->rcols[col][c];
    const uint32_t bytes = col_used_bytes(desc, col, purr_objects_chunk_rows(now, c));
    uint8_t *own = purr_scratch_memory(bytes);
    memcpy(own, now->rcols[col][c], bytes);
    to->rcols[col][c] = own;
    return own;
}

// A field that has another object than the tick before (purr_objects_glide): both, or 0 for none. Each is told of once, by
// whichever of the frame's threads comes first, and what it shows is made when some code first reads it, as an object's own
// fields can lead to more of them, in a ring even.
typedef struct store_swap {
    uint32_t store, was, now;
    const purr_store *shown[2]; // In each world (purr_gliding.worlds): its one row, made with row_between
} store_swap;

#define SWAP_PAGE 64u
struct purr_objects_swaps {
    store_swap *pages[27]; // Page n has SWAP_PAGE << n of them. None moves, so one that's told of is read without the lock
    uint32_t count, mask, *places;
};

static store_swap *swap_at(const struct purr_objects_swaps *all, const uint32_t i)
{
    const uint32_t page = 31u - (uint32_t)__builtin_clz(i / SWAP_PAGE + 1u);
    return &all->pages[page][i - SWAP_PAGE * ((1u << page) - 1u)];
}

static const store_swap *swap_of(const uint32_t id)
{
    return purr_glides && purr_glides->swaps ? swap_at(purr_glides->swaps, (id & (PURR_STORE_SWAPPED - 1u)) - 1u) : NULL;
}

static uint32_t swap_place(const struct purr_objects_swaps *all, const uint32_t was, const uint32_t now, const uint32_t store)
{
    const uint64_t n = (((uint64_t)was << 32 | now) + store) * UINT64_C(0x9E3779B97F4A7C15);
    uint32_t at = (uint32_t)(n >> 32) & all->mask;
    for (; all->places[at]; at = (at + 1u) & all->mask) {
        const store_swap *const had = swap_at(all, all->places[at] - 1u);
        if (had->was == was && had->now == now && had->store == store) break;
    }
    return at;
}

uint32_t purr_objects_swap(const uint32_t was, const uint32_t now, const uint32_t store)
{
    purr_gliding *const g = purr_glides;
    if (!g) return now;
    while (__atomic_exchange_n(&g->lock, 1u, __ATOMIC_ACQUIRE)) while (__atomic_load_n(&g->lock, __ATOMIC_RELAXED)) {}
    if (!g->swaps) g->swaps = purr_alloc_zeroed(1, sizeof *g->swaps);
    struct purr_objects_swaps *const all = g->swaps;
    if ((all->count + 1u) * 2u > all->mask) {
        free(all->places);
        all->mask = all->mask ? all->mask * 2u + 1u : SWAP_PAGE * 2u - 1u;
        all->places = purr_alloc_zeroed((size_t)all->mask + 1u, sizeof *all->places);
        for (uint32_t i = 0; i < all->count; i++) {
            const store_swap *const one = swap_at(all, i);
            all->places[swap_place(all, one->was, one->now, one->store)] = i + 1u;
        }
    }
    uint32_t *const place = &all->places[swap_place(all, was, now, store)];
    if (!*place) {
        const uint32_t i = all->count++, page = 31u - (uint32_t)__builtin_clz(i / SWAP_PAGE + 1u);
        if (!all->pages[page]) all->pages[page] = purr_alloc_zeroed((size_t)SWAP_PAGE << page, sizeof **all->pages);
        *swap_at(all, i) = (store_swap){.store = store, .was = was, .now = now};
        *place = i + 1u;
    }
    const uint32_t number = *place;
    __atomic_store_n(&g->lock, 0u, __ATOMIC_RELEASE);
    return number | PURR_STORE_SWAPPED | PURR_STORE_GLIDES;
}

uint32_t purr_objects_swapped_to(const uint32_t id)
{
    const store_swap *const swap = swap_of(id);
    return swap && swap->now ? swap->now | (id & PURR_STORE_CONFIRMED) : 0u;
}

static size_t up_to_16(const size_t bytes) { return (bytes + 15u) & ~(size_t)15u; }

static size_t row_head(const purr_objects_desc *desc)
{
    return up_to_16(3u * (sizeof(purr_store) + desc->total_cols * (sizeof(uint8_t **) + sizeof(uint8_t *))));
}

static size_t row_bytes(const purr_objects_desc *desc)
{
    size_t bytes = 0u, widest = 8u;
    for (uint32_t k = 0; k < desc->data_cols; k++) {
        bytes += up_to_16(desc->col_sizes[k]);
        if (desc->col_sizes[k] > widest) widest = desc->col_sizes[k];
    }
    return row_head(desc) + bytes + up_to_16(widest);
}

// What a field shows on its way from object `was` to `now` (0: an empty one), as a store with that one row, in `memory`, which
// has row_bytes
static const purr_store *row_between(const purr_gliding *g, const purr_gliding_world *world, const uint32_t store, const uint32_t was,
                                     const uint32_t now, void *memory, const bool texts)
{
    static const uint64_t alive = 1u;
    const purr_objects_desc *const desc = g->descs[store];
    const uint32_t cols = desc->total_cols, data = desc->data_cols;
    memset(memory, 0, row_bytes(desc));
    purr_store *const rows = memory; // As it was, as it is, and as it's shown
    uint8_t ***const columns = (uint8_t ***)(void *)(rows + 3), **const at = (uint8_t **)(void *)(columns + 3u * cols);
    uint8_t *own = (uint8_t *)memory + row_head(desc), *empty = own;
    for (uint32_t k = 0; k < data; k++) empty += up_to_16(desc->col_sizes[k]);
    for (uint32_t r = 0; r < 3u; r++) {
        rows[r] = (purr_store){.count = 1u, .chunks = 1u, .last_room = FIRST_ROOM, .rcols = columns + r * cols};
        for (uint32_t k = 0; k < cols; k++) {
            columns[r * cols + k] = &at[r * cols + k];
            at[r * cols + k] = k == data ? (uint8_t *)(uintptr_t)&alive : empty;
        }
    }
    for (uint32_t k = 0; k < data; k++) {
        const uint32_t size = desc->col_sizes[k];
        const uint8_t *const old = purr_objects_read_at(&world->before[store], k, size, was), *const new = purr_objects_read_at(&world->now[store], k, size, now);
        if (old) at[k] = (uint8_t *)(uintptr_t)old;
        if (new) memcpy(own, at[cols + k] = (uint8_t *)(uintptr_t)new, size);
        at[2u * cols + k] = own;
        own += up_to_16(size);
    }
    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];
    if (g->between[store]) g->between[store](&rows[2], &rows[0], &rows[1], world->t, world->had, world->has, texts);
    purr_text_use(match, local);
    return &rows[2];
}

const purr_store *purr_objects_swapped(uint32_t *id, const uint32_t store)
{
    store_swap *const swap = (store_swap *)(uintptr_t)swap_of(*id);
    const bool confirmed = (*id & PURR_STORE_CONFIRMED) != 0u;
    *id = 1u;
    if (!swap || swap->store != store) return NULL;
    const purr_gliding_world *const world = &purr_glides->worlds[confirmed];
    if (!world->before) {
        *id = swap->now;
        return &world->stores[store];
    }
    const purr_store *shown = __atomic_load_n(&swap->shown[confirmed], __ATOMIC_ACQUIRE);
    if (shown) return shown;
    const purr_store *const made = row_between(purr_glides, world, store, swap->was, swap->now, purr_alloc(row_bytes(purr_glides->descs[store])), false);
    if (__atomic_compare_exchange_n(&swap->shown[confirmed], &shown, made, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return made;
    free((purr_store *)(uintptr_t)made - 2); // Another thread has made it since
    return shown;
}

const void *purr_objects_text_between(const uint32_t said, const uint32_t store, const uint32_t col)
{
    if (!(said & PURR_STORE_GLIDES) || !purr_glides) return NULL;
    const purr_gliding_world *const world = &purr_glides->worlds[(said & PURR_STORE_CONFIRMED) != 0u];
    if (!world->before || purr_objects_anew(said, store)) return NULL;
    const purr_objects_desc *const desc = purr_glides->descs[store];
    const store_swap *const swap = said & PURR_STORE_SWAPPED ? swap_of(said) : NULL;
    const uint32_t now = swap ? swap->now : said & ~PURR_STORE_ELSEWHERE, was = swap ? swap->was : now;
    if (!swap && !(purr_objects_is_alive(&world->before[store], desc, was) && purr_objects_is_alive(&world->now[store], desc, now))) return NULL;
    return row_between(purr_glides, world, store, was, now, purr_scratch_memory(row_bytes(desc)), true)->rcols[col][0];
}

void purr_gliding_begin(purr_gliding *g, const purr_objects_desc *const *descs, const purr_between_fn *between)
{
    *g = (purr_gliding){.descs = descs, .between = between, .was = purr_glides};
    purr_glides = g;
}

void purr_gliding_end(purr_gliding *g)
{
    struct purr_objects_swaps *const all = g->swaps;
    purr_glides = g->was;
    g->swaps = NULL;
    if (!all) return;
    for (uint32_t i = 0; i < all->count; i++) {
        const store_swap *const one = swap_at(all, i);
        for (uint32_t k = 0; k < 2u; k++) if (one->shown[k]) free((purr_store *)(uintptr_t)one->shown[k] - 2);
    }
    for (uint32_t p = 0; p < sizeof all->pages / sizeof *all->pages; p++) free(all->pages[p]);
    free(all->places);
    free(all);
}

static uint8_t ***blank_columns(purr_store *local, const uint32_t cols, const uint32_t chunks)
{
    if (!local->blank || local->blank->cols < cols || local->blank->chunks < chunks) {
        uint32_t room = local->blank ? local->blank->chunks * 2u : 16u;
        while (room < chunks) room *= 2u;
        purr_objects_blank *const made = purr_alloc_zeroed(1, sizeof *made + cols * sizeof *made->rows + room * sizeof(uint8_t *));
        uint8_t **const none = (uint8_t **)(made->rows + cols);
        for (uint32_t k = 0; k < cols; k++) made->rows[k] = none;
        made->cols = cols;
        made->chunks = room;
        made->before = local->blank;
        local->blank = made;
    }
    return local->blank->rows;
}

void purr_stores_beside(purr_store *to, const purr_store *from, purr_store *local, const purr_objects_desc *const *descs, const uint32_t count)
{
    if (from) memcpy(to, from, count * sizeof *to);
    else memset(to, 0, count * sizeof *to);
    for (uint32_t s = 0; s < count; s++) {
        to[s].local = &local[s];
        to[s].heard = NULL;
        to[s].between = NULL;
        if (to[s].chunks) to[s].wcols = blank_columns(&local[s], descs[s]->total_cols, to[s].chunks);
    }
}

typedef enum { WRONG_GONE, WRONG_NOWHERE, WRONG_CHANGE } wrong_use;

// What this machine's own code did with an object of the match's that it can't, once for each code and type
static void said_wrong(const wrong_use what, const purr_objects_desc *desc)
{
    const purr_objects_code *const code = purr_objects_runs;
    const char *who = code ? code->what : "This machine's code", *name = desc->name ? desc->name : "object";
    const bool you = !strncmp(name, "Uni", 3) || !strncmp(name, "Use", 3); // (A Unit, a User)
    const char *const a = name[0] && strchr("AEIOUaeiou", name[0]) && !you ? "an" : "a";
    char text[640];
    if (what == WRONG_GONE) {
        snprintf(text, sizeof text, "%s kept %s %s that the match no longer has. Keep a copy instead.", who, a, name);
    } else if (what == WRONG_NOWHERE) {
        snprintf(text, sizeof text, "%s read %s %s where there's no match. Read it in a view.", who, a, name);
    } else {
        snprintf(text, sizeof text, "%s changed %s %s of the match's. Do it in a system.", who, a, name);
    }
    purr_debug_error_at(text, code ? code->file : NULL, code ? code->line + (code->from ? *code->from : 0) : 0);
}

void purr_objects_refused(const purr_objects_desc *desc) { said_wrong(WRONG_CHANGE, desc); }
void purr_objects_missed(const uint32_t id, const purr_objects_desc *desc) { said_wrong(id & PURR_STORE_PAST ? WRONG_GONE : WRONG_NOWHERE, desc); }

purr_store *purr_objects_elsewhere(const purr_store *st, uint32_t *idx, const purr_objects_desc *desc, const bool change)
{
    const uint32_t id = *idx + 1u;
    if (id & PURR_STORE_PAST) {
        said_wrong(WRONG_GONE, desc);
        return NULL;
    }
    if (change) {
        said_wrong(WRONG_CHANGE, desc);
        return NULL;
    }
    if (id & (PURR_STORE_CONFIRMED | PURR_STORE_GLIDES)) return NULL; // (What asks goes to purr_objects_far next)
    if (!(id & PURR_STORE_HEARD)) {
        said_wrong(WRONG_NOWHERE, desc);
        return NULL;
    }
    *idx = (id & ~PURR_STORE_HEARD) - 1u;
    return st->heard && *idx < st->heard->count ? (purr_store *)(uintptr_t)st->heard : NULL;
}

// Where `id` is among those lent, or the free place it would have
static uint32_t lent_at(const purr_store *own, const uint32_t id)
{
    uint32_t at = (id * 0x9E3779B1u) >> 7 & (own->lent_room - 1u);
    while (own->lent[at].id && own->lent[at].id != id) at = (at + 1u) & (own->lent_room - 1u);
    return at;
}

// Moves them to a table with room for `more`, `all` of them or those some place has. (As code runs, a local can have one no
// place does and put it back in one, so none goes until it's done.)
static void lent_again(purr_store *own, const uint32_t more, const bool all)
{
    purr_objects_lent *const had = own->lent;
    const uint32_t had_room = own->lent_room;
    uint32_t live = more;
    for (uint32_t i = 0; i < had_room; i++) live += had[i].id && (all || (had[i].refs && !had[i].gone));
    uint32_t room = 16u;
    while (room < live * 3u) room *= 2u;
    own->lent = purr_alloc_zeroed(room, sizeof *own->lent);
    own->lent_room = room;
    own->lent_count = 0u;
    for (uint32_t i = 0; i < had_room; i++) {
        if (!had[i].id || !(all || (had[i].refs && !had[i].gone))) continue;
        own->lent[lent_at(own, had[i].id)] = had[i];
        own->lent_count++;
    }
    free(had);
}

static bool lent_full(const purr_store *own, const uint32_t more) { return !own->lent_room || (own->lent_count + more) * 2u > own->lent_room; }

static purr_objects_lent *lent_one(purr_store *own, const uint32_t id)
{
    if (lent_full(own, 1u)) lent_again(own, 1u, true);
    purr_objects_lent *const one = &own->lent[lent_at(own, id)];
    if (!one->id) {
        *one = (purr_objects_lent){.id = id};
        own->lent_count++;
    }
    return one;
}

// Which object `id` is, whatever world its place says it's in: 0 for one of a type that doesn't say
static uint64_t key_of(const purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    const uint8_t *const at = desc->key ? purr_objects_read_at(st, desc->key - 1u, 8u, id & ~PURR_STORE_ELSEWHERE) : NULL;
    uint64_t key = 0u;
    if (at) memcpy(&key, at, sizeof key);
    return key;
}

// Whether one that a place of this machine's own keeps, `said`, has a number that was another object's the tick before
bool purr_objects_anew(const uint32_t said, const uint32_t store)
{
    if (!(said & PURR_STORE_KEPT) || !purr_glides) return false;
    const purr_gliding_world *const world = &purr_glides->worlds[(said & PURR_STORE_CONFIRMED) != 0u];
    const purr_objects_desc *const desc = purr_glides->descs[store];
    const uint32_t id = said & ~PURR_STORE_ELSEWHERE;
    if (!world->before || !purr_objects_is_alive(&world->before[store], desc, id)) return false;
    return !desc->key || key_of(&world->before[store], desc, id) != key_of(&world->now[store], desc, id); // (One with none is in one that's anew: purr_objects_along)
}

static uint32_t key_place(const purr_object_keys *k, const uint64_t key)
{
    uint32_t at = (uint32_t)(key ^ key >> 32) & k->mask;
    while (k->keys[at] && k->keys[at] != key) at = (at + 1u) & k->mask;
    return at;
}

void purr_object_keys_add(purr_object_keys *k, const uint64_t key, const uint32_t store, const uint32_t id)
{
    if (!k->keys || (k->count + 1u) * 2u > k->mask) {
        const purr_object_keys had = *k;
        k->mask = had.keys ? had.mask * 2u + 1u : 63u;
        k->keys = purr_alloc_zeroed((size_t)k->mask + 1u, sizeof *k->keys);
        k->refs = purr_alloc_zeroed((size_t)k->mask + 1u, sizeof *k->refs);
        for (uint32_t i = 0; had.keys && i <= had.mask; i++) {
            if (!had.keys[i]) continue;
            const uint32_t at = key_place(k, had.keys[i]);
            k->keys[at] = had.keys[i];
            k->refs[at] = had.refs[i];
        }
        free(had.keys);
        free(had.refs);
    }
    const uint32_t at = key_place(k, key);
    k->count += !k->keys[at];
    k->keys[at] = key;
    k->refs[at] = (purr_object_ref){store, id};
}

void purr_object_keys_of(purr_object_keys *k, const purr_store *stores, const purr_objects_desc *const *descs, const uint32_t count)
{
    for (uint32_t s = 0; s < count; s++) {
        for (uint32_t id = 1; id <= stores[s].count; id++) {
            if (purr_objects_is_alive(&stores[s], descs[s], id)) purr_object_keys_add(k, key_of(&stores[s], descs[s], id), s, id);
        }
    }
}

uint32_t purr_object_keys_find(const purr_object_keys *k, const uint64_t key, const uint32_t store)
{
    if (!k->keys || !key) return 0u;
    const uint32_t at = key_place(k, key);
    return k->keys[at] && k->refs[at].store == store ? k->refs[at].id : 0u;
}

void purr_object_keys_free(purr_object_keys *k)
{
    free(k->keys);
    free(k->refs);
    *k = (purr_object_keys){0};
}

// The world the server has confirmed's, where `st` is of the stores in use
static const purr_store *confirmed_beside(const purr_store *st)
{
    return purr_confirmed_stores ? &purr_confirmed_stores[st - purr_active_stores] : NULL;
}

void purr_objects_lend(purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    if (!st || !st->local) return;
    purr_objects_lent *const one = lent_one(st->local, id);
    if (one->refs++ || id & (PURR_STORE_HEARD | PURR_STORE_PAST)) return;
    const purr_store *const from = id & PURR_STORE_CONFIRMED ? confirmed_beside(st) : st;
    one->key = from ? key_of(from, desc, id) : 0u;
    one->unread = !one->key; // (Code that has no match can move one from place to place)
}

void purr_objects_lend_again(purr_store *own, const uint32_t id)
{
    purr_objects_lent *const one = lent_one(own, id);
    if (one->refs++) return;
    if (!(id & PURR_STORE_PAST)) one->unread = !one->key;
    else if (own->past < (id & ~PURR_STORE_PAST)) own->past = id & ~PURR_STORE_PAST;
    if (own->past < one->over) own->past = one->over;
}

void purr_objects_told(purr_store *own, const uint32_t id, const uint64_t key) { lent_one(own, id)->key = key; }

void purr_objects_give_back(purr_store *st, const uint32_t id)
{
    if (!st || !st->local || !st->local->lent_count) return;
    purr_objects_lent *const one = &st->local->lent[lent_at(st->local, id)];
    if (one->id && one->refs) one->refs--;
}

// The places that have one of the `gone` ones say another from here on: its `to`, or that the match has it no more
static bool lent_move(purr_store *own, const uint32_t gone)
{
    if (!gone) return false;
    if (lent_full(own, gone)) lent_again(own, gone, true); // (What's added below moves none)
    for (uint32_t i = 0; i < own->lent_room; i++) {
        purr_objects_lent *const one = &own->lent[i];
        if (!one->gone) continue;
        if (!one->to) one->to = PURR_STORE_PAST | ++own->past;
        purr_objects_lent *const to = lent_one(own, one->to); // (Which can be gone itself: two that have each other's places)
        to->come += one->refs;
        to->come_key = one->key;
        if (one->to & PURR_STORE_PAST) to->was = one->was, to->over = one->over;
    }
    return true;
}

// Those that are sought in `from` (world - 1), where that has one with their key: it can be at any number there, as in a player's
// world that's repaired, or a tick in which more were made before it. The keys are gone through once, however many are sought
static void lent_find(purr_store *own, const purr_store *from, const purr_objects_desc *desc, const uint8_t world)
{
    purr_object_keys sought = {0};
    uint64_t some = 0u; // A bit for each of them, by the end of its key: most of the others' have none
    for (uint32_t i = 0; i < own->lent_room; i++) {
        if (own->lent[i].sought != world) continue;
        purr_object_keys_add(&sought, own->lent[i].key, 0u, 0u);
        some |= UINT64_C(1) << (own->lent[i].key & 63u);
    }
    for (uint32_t c = 0; c < from->chunks; c++) {
        const uint64_t *const alive = (const uint64_t *)(const void *)from->rcols[desc->data_cols][c];
        const uint8_t *const keys = from->rcols[desc->key - 1u][c];
        for (uint32_t row = 0, rows = purr_objects_chunk_rows(from, c); row < rows; row++) {
            uint64_t key;
            memcpy(&key, keys + (size_t)row * 8u, sizeof key);
            if (!(some >> (key & 63u) & 1u) || !key || !(alive[row >> 6] >> (row & 63u) & 1u)) continue;
            const uint32_t at = key_place(&sought, key);
            if (sought.keys[at]) sought.refs[at].id = (c << PURR_STORE_SHIFT | row) + 1u;
        }
    }
    for (uint32_t i = 0; i < own->lent_room; i++) {
        purr_objects_lent *const one = &own->lent[i];
        if (one->sought != world) continue;
        one->to = purr_object_keys_find(&sought, one->key, 0u);
        if (one->to) one->to |= one->was & PURR_STORE_LASTS;
    }
    purr_object_keys_free(&sought);
}

// Those whose places are to say something else, now that what was sought has been: the number it has now, or that it's gone. One
// that was gone and still is goes on as it is
static uint32_t lent_found(purr_store *own)
{
    uint32_t gone = 0u;
    for (uint32_t i = 0; i < own->lent_room; i++) {
        purr_objects_lent *const one = &own->lent[i];
        if (!one->sought) continue;
        one->sought = 0u;
        one->gone = one->to || !(one->id & PURR_STORE_PAST);
        gone += one->gone;
    }
    return gone;
}

bool purr_objects_lent_check(purr_store *own, const purr_store *match, const purr_store *confirmed, const purr_objects_desc *desc)
{
    if (!own->lent_count) return false;
    uint32_t gone = 0u, idle = 0u, over = 0u, sought[2] = {0u, 0u};
    for (uint32_t i = 0; i < own->lent_room; i++) {
        purr_objects_lent *const one = &own->lent[i];
        if (!one->id) continue;
        idle += !one->refs;
        if (!one->refs || one->over) continue;
        const bool past = one->id & PURR_STORE_PAST;
        const uint32_t said = past ? one->was : one->id, id = said & ~PURR_STORE_ELSEWHERE;
        const uint32_t says = confirmed || !match ? said : said & ~PURR_STORE_CONFIRMED; // What its place is to say of it here
        const uint8_t world = says & PURR_STORE_CONFIRMED ? 1u : 0u;
        const purr_store *const from = world ? confirmed : match;
        const uint64_t key = from && id && purr_objects_is_alive(from, desc, id) ? key_of(from, desc, id) : 0u;
        if (one->unread) one->key = key;
        one->unread = false;
        const bool there = key && key == one->key;
        if (there && !past && says == said) continue;
        one->was = says;
        if (!from) one->over = over = over ? over : ++own->past; // (Each match that ends has one of its own)
        one->to = there ? says : 0u;
        one->gone = there || !past;
        if (from && !there && one->key) {
            one->sought = world + 1u;
            one->gone = false;
            sought[world]++;
        }
        gone += one->gone;
    }
    if (sought[0]) lent_find(own, match, desc, 1u);
    if (sought[1]) lent_find(own, confirmed, desc, 2u);
    if (sought[0] || sought[1]) gone += lent_found(own);
    if (!gone && idle * 2u > own->lent_count) lent_again(own, 1u, false); // (Those of lists that were made and went as a frame ran)
    return lent_move(own, gone);
}

void purr_stores_between(purr_store *stores, const purr_objects_desc *const *descs, const uint32_t count)
{
    for (uint32_t s = 0; s < count; s++) stores[s].between = descs[s];
}

uint32_t purr_objects_shown_elsewhere(const purr_store *st, const uint32_t id)
{
    if (id & PURR_STORE_PAST) return 0u;
    if (id & PURR_STORE_LOCAL) return st->local ? id : 0u;
    if (id & PURR_STORE_HEARD) return st->heard ? id : 0u;
    const purr_objects_desc *const desc = st->between;
    if (!desc) return !(id & PURR_STORE_CONFIRMED) || purr_confirmed_stores ? id : 0u;
    const purr_store *const from = id & PURR_STORE_CONFIRMED ? confirmed_beside(st) : st;
    const uint32_t at = purr_objects_itself(id) & ~PURR_STORE_ELSEWHERE;
    if (!from || !purr_objects_is_alive(from, desc, at)) return 0u;
    if (!st->local || !st->local->lent_count) return id;
    const purr_objects_lent *const one = &st->local->lent[lent_at(st->local, id)]; // (Its place may have another by now)
    return !one->id || one->unread || one->key == key_of(from, desc, at) ? id : 0u;
}

bool purr_objects_writes(const purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    if (!st->local) return id && !(id & PURR_STORE_ELSEWHERE);
    return id & PURR_STORE_LOCAL && key_of(st->local, desc, id) != PURR_STORE_FIXED;
}

bool purr_objects_lent_heard(purr_store *st, const purr_objects_desc *desc)
{
    purr_store *const own = st->local;
    if (!own->lent_count) return false;
    uint32_t gone = 0u, sought = 0u;
    for (uint32_t i = 0; i < own->lent_room; i++) {
        purr_objects_lent *const one = &own->lent[i];
        if (!(one->id & PURR_STORE_HEARD)) continue;
        const uint32_t at = (one->id & ~PURR_STORE_ELSEWHERE) - 1u;
        const purr_objects_origin of = at < st->heard->origin_room ? st->heard->origins[at] : (purr_objects_origin){0};
        const bool there = of.key && purr_objects_is_alive(st, desc, of.id) && key_of(st, desc, of.id) == of.key;
        one->was = of.id;
        one->key = of.key;
        one->to = there ? of.id : 0u;
        one->gone = there || !of.key;
        one->sought = !one->gone;
        gone += one->gone;
        sought += one->sought;
    }
    if (sought) lent_find(own, st, desc, 1u);
    if (sought) gone += lent_found(own);
    return lent_move(own, gone);
}

uint32_t purr_objects_lent_to(const purr_store *own, const uint32_t id)
{
    const purr_objects_lent *const one = own->lent_count ? &own->lent[lent_at(own, id)] : NULL;
    return one && one->gone ? one->to : 0u;
}

void purr_objects_lent_end(purr_store *own)
{
    if (!own->lent_count) return;
    for (uint32_t i = 0; i < own->lent_room; i++) {
        purr_objects_lent *const one = &own->lent[i];
        if (one->gone) one->refs = 0u;
        one->gone = false;
        if (!one->come) continue;
        one->refs += one->come;
        one->key = one->come_key;
        one->unread = false;
        one->come = 0u;
    }
    lent_again(own, 1u, false);
}

static bool lent_packs(const purr_objects_lent *one) { return one->refs && (one->key || one->id & PURR_STORE_PAST); }

static uint32_t lent_packed(const purr_store *own)
{
    uint32_t count = 0u;
    for (uint32_t i = 0; own->lent_count && i < own->lent_room; i++) count += lent_packs(&own->lent[i]);
    return count;
}

uint32_t purr_objects_lent_packed_size(const purr_store *own) { return bytes_of(4u + (uint64_t)lent_packed(own) * PURR_LENT_BYTES); }

static int by_id(const void *a, const void *b)
{
    const uint32_t one = ((const purr_objects_lent *)a)->id, other = ((const purr_objects_lent *)b)->id;
    return (one > other) - (one < other);
}

void purr_objects_lent_pack(const purr_store *own, purr_writer *w)
{
    const uint32_t count = lent_packed(own);
    purr_write_u32(w, count);
    if (!count) return;
    purr_objects_lent *const all = purr_alloc_zeroed(count, sizeof *all);
    for (uint32_t i = 0, n = 0; i < own->lent_room; i++) if (lent_packs(&own->lent[i])) all[n++] = own->lent[i];
    qsort(all, count, sizeof *all, by_id);
    for (uint32_t i = 0; i < count; i++) {
        purr_write_u32(w, all[i].id);
        purr_write_u32(w, all[i].id & PURR_STORE_PAST ? all[i].was : 0u);
        purr_write_u32(w, all[i].over);
        purr_write_u64(w, all[i].key);
    }
    free(all);
}

bool purr_objects_lent_unpack(purr_store *own, purr_reader *r)
{
    const uint32_t count = purr_read_u32(r);
    if (r->failed || (uint64_t)count * PURR_LENT_BYTES > r->size - r->at) return false;
    if (count && !purr_budget_take((uint64_t)count * 6u * sizeof *own->lent)) return false;
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t id = purr_read_u32(r), was = purr_read_u32(r), over = purr_read_u32(r);
        const uint64_t key = purr_read_u64(r);
        const uint32_t may = id & PURR_STORE_PAST ? PURR_STORE_PAST : PURR_STORE_LASTS;
        if (!(id & ~PURR_STORE_ELSEWHERE) || id & PURR_STORE_ELSEWHERE & ~may) return false;
        if (was & PURR_STORE_ELSEWHERE & ~PURR_STORE_LASTS || ((was || over) && !(id & PURR_STORE_PAST)) || over & PURR_STORE_ELSEWHERE) return false;
        purr_objects_lent *const one = lent_one(own, id);
        one->was = was;
        one->over = over;
        one->key = key;
    }
    return !r->failed;
}

void purr_objects_copy_of(purr_store *st, const uint32_t id, const uint32_t of, const uint64_t key)
{
    if (id > st->origin_room) {
        uint32_t room = st->origin_room ? st->origin_room * 2u : 16u;
        while (room < id) room *= 2u;
        purr_objects_origin *const more = purr_alloc_zeroed(room, sizeof *more);
        if (st->origins) memcpy(more, st->origins, st->origin_room * sizeof *more);
        free(st->origins);
        st->origins = more;
        st->origin_room = room;
    }
    st->origins[id - 1u] = (purr_objects_origin){.id = of, .key = key};
}

// Which of the match's objects `id` is or was
static purr_objects_origin origin_of(const purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    const uint32_t in = purr_objects_itself(id) & ~PURR_STORE_ELSEWHERE;
    if (id & PURR_STORE_PAST) {
        const purr_objects_lent *const one = st->local && st->local->lent_count ? &st->local->lent[lent_at(st->local, id)] : NULL;
        return one && one->id ? (purr_objects_origin){one->was & ~PURR_STORE_ELSEWHERE, one->over, one->key} : (purr_objects_origin){0};
    }
    if (id & PURR_STORE_HEARD) return st->heard && in <= st->heard->origin_room ? st->heard->origins[in - 1u] : (purr_objects_origin){0};
    const purr_store *const from = id & PURR_STORE_CONFIRMED ? confirmed_beside(st) : st;
    const purr_objects_lent *const told = !st->rcols && st->local && st->local->lent_count ? &st->local->lent[lent_at(st->local, id)] : NULL;
    return (purr_objects_origin){.id = in, .key = told ? told->key : from ? key_of(from, desc, in) : 0u};
}

bool purr_objects_alike_slow(const purr_store *st, const purr_objects_desc *desc, const uint32_t a, const uint32_t b)
{
    if (!st || !a || !b || (a | b) & PURR_STORE_LOCAL) return false;
    const purr_objects_origin one = origin_of(st, desc, a), other = origin_of(st, desc, b);
    return one.id && one.key && one.key == other.key && one.over == other.over;
}

uint32_t purr_objects_key_slow(const purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    if (!st || !id || id & PURR_STORE_LOCAL) return id;
    const uint64_t key = origin_of(st, desc, id).key;
    return (uint32_t)(key ^ key >> 32);
}

void purr_stores_alone_begin(purr_stores_alone *alone, const uint32_t count, const purr_objects_desc *const *descs, const bool beside)
{
    purr_store *const stores = purr_alloc_zeroed((size_t)count * 2u, sizeof *stores);
    *alone = (purr_stores_alone){.stores = stores, .local = stores + count, .was = purr_active_stores,
                                 .was_heaps = {purr_world_heaps[PURR_IN_MATCH], purr_world_heaps[PURR_IN_LOCAL]}, .descs = descs, .count = count};
    if (beside) purr_stores_beside(stores, NULL, alone->local, descs, count);
    purr_stores_use(beside ? stores : alone->local);
    purr_text_use(beside ? alone->was_heaps[0] : &alone->heap, &alone->heap);
}

void purr_stores_alone_end(purr_stores_alone *alone)
{
    purr_stores_use(alone->was);
    purr_text_use(alone->was_heaps[0], alone->was_heaps[1]);
    for (uint32_t s = 0; s < alone->count; s++) purr_objects_free(&alone->local[s], alone->descs[s]);
    free(alone->stores);
    purr_heaps_free(&alone->heap);
    *alone = (purr_stores_alone){0};
}

void purr_objects_reset_refs(purr_store *st, const purr_objects_desc *desc)
{
    const uint32_t rc_col = desc->data_cols + 1u;
    const uint32_t tc = desc->total_cols;
    st->twice = 0u;
    for (uint32_t c = 0; c < st->chunks; c++) {
        const uint32_t cap = purr_objects_chunk_cap(st, c);
        const uint32_t bytes = col_page_bytes(desc, rc_col, cap);
        purr_page *p = st->pages[(size_t)c * tc + rc_col];
        if (purr_page_refs(p) != 1u) {
            purr_page *own = purr_page_new(bytes);
            purr_page_release(p, 1u);
            st->pages[(size_t)c * tc + rc_col] = own;
            p = own;
        } else {
            memset(purr_page_data(p), 0, bytes);
        }
        st->rcols[rc_col][c] = (uint8_t *)purr_page_data(p);
        st->wcols[rc_col][c] = (uint8_t *)purr_page_data(p);
    }
}

bool purr_objects_add_ref_checked(purr_store *st, const purr_objects_desc *desc, const uint32_t id)
{
    if (!id) return true;
    const uint32_t idx = id - 1u;
    if (idx >= st->count) return false;
    const uint32_t c = idx >> PURR_STORE_SHIFT;
    const uint32_t in = idx & PURR_STORE_MASK;
    const uint64_t *bits = (const uint64_t *)(const void *)st->rcols[desc->data_cols][c];
    if (!((bits[in >> 6] >> (in & 63u)) & 1u)) return false;
    const uint32_t rc_col = desc->data_cols + 1u;
    uint8_t *base = st->wcols[rc_col][c];
    if (!base) base = purr_objects_own_col(st, desc, rc_col, c);
    if (((uint32_t *)(void *)base)[in]++ == 1u) st->twice++;
    return true;
}

// ---------------------------------------------------------------------------
// Collection of rings: groups of objects that hold each other and that nothing else holds, which counting alone never
// frees. One pass over every live object whose type can reach itself: what is left of an object's count once the
// references from the others are taken off comes from outside them, and everything such an object reaches is in use.
// It goes by kind of ring (types that reach each other), what holds another kind first: what only its dead ones held is
// dead by the time the pass comes to it. So each object is still looked at once.
//
// When a pass runs is part of the match's state (purr_store.collect_at, in the first of the stores that can hold a ring):
// once the live objects have grown by half since the last pass. So its cost is a fixed share of what making those objects
// cost, a game that only moves references between objects pays nothing, and every machine runs it on the same tick.

typedef struct ring_pass {
    const uint32_t *base; // Where each store's slots start in `held`
    uint32_t *held;       // Each slot's count, less the references from other objects. RING_USED once found in use
    uint64_t *stack;      // Objects in use whose references are still to be followed, as store << 32 | id
    size_t top;
    uint32_t used;        // Objects found in use, of every kind so far
} ring_pass;

#define RING_USED UINT32_MAX

static void ring_take_off(void *pass, const uint32_t child_store, const uint32_t child_id)
{
    const ring_pass *p = pass;
    uint32_t *held = &p->held[p->base[child_store] + (child_id - 1u)];
    if (*held) (*held)--;
}

static void ring_use(void *pass, const uint32_t child_store, const uint32_t child_id)
{
    ring_pass *p = pass;
    uint32_t *held = &p->held[p->base[child_store] + (child_id - 1u)];
    if (*held == RING_USED) return;
    *held = RING_USED;
    p->stack[p->top++] = ((uint64_t)child_store << 32) | child_id;
}

static uint64_t alive_word(const purr_store *st, const purr_objects_desc *desc, const uint32_t c, const uint32_t word)
{
    return ((const uint64_t *)(const void *)st->rcols[desc->data_cols][c])[word];
}

uint32_t purr_objects_collect_limit(const uint32_t live)
{
    const uint64_t limit = (uint64_t)live + live / 2u;
    if (limit < PURR_STORE_COLLECT_FIRST) return PURR_STORE_COLLECT_FIRST;
    return limit > UINT32_MAX ? UINT32_MAX : (uint32_t)limit;
}

// One kind of ring: its dead ones go. Whether there were any
static bool collect_kind(purr_store *stores, const uint32_t store_count, const purr_objects_cycle_hooks *hooks, const int32_t kind,
                         ring_pass *pass, void *ctx)
{
    uint32_t live = 0u;
    for (uint32_t s = 0; s < store_count; s++) {
        if (hooks[s].scc == kind) live += stores[s].live_count;
    }
    if (!live) return false;

#define EACH_LIVE(ID)                                                                                                  \
    for (uint32_t s = 0; s < store_count; s++)                                                                         \
        if (hooks[s].scc == kind)                                                                                      \
            for (uint32_t c = 0; c < stores[s].chunks; c++)                                                            \
                for (uint32_t word = 0; word << 6 < purr_objects_chunk_rows(&stores[s], c); word++)                      \
                    for (uint64_t left = alive_word(&stores[s], hooks[s].desc, c, word); left; left &= left - 1u)      \
                        for (uint32_t ID = (c << PURR_STORE_SHIFT | word << 6 | (uint32_t)__builtin_ctzll(left)) + 1u; \
                             ID; ID = 0u)

    for (uint32_t s = 0; s < store_count; s++) {
        if (hooks[s].scc != kind) continue;
        for (uint32_t c = 0; c < stores[s].chunks; c++) {
            memcpy(&pass->held[pass->base[s] + (c << PURR_STORE_SHIFT)], stores[s].rcols[hooks[s].desc->data_cols + 1u][c],
                   (size_t)purr_objects_chunk_rows(&stores[s], c) * sizeof *pass->held);
        }
    }
    EACH_LIVE(id) hooks[s].visit_same_scc(ctx, id, ring_take_off, pass);
    uint32_t used = 0u;
    EACH_LIVE(id) {
        const uint32_t held = pass->held[pass->base[s] + (id - 1u)];
        if (!held || held == RING_USED) continue;
        ring_use(pass, s, id);
        while (pass->top) {
            const uint64_t next = pass->stack[--pass->top];
            used++;
            hooks[next >> 32].visit_same_scc(ctx, (uint32_t)next, ring_use, pass);
        }
    }
    pass->used += used;
    if (used == live) return false;

    // What wasn't found, in the order of the stores and their slots
    uint64_t *dead = pass->stack;
    uint32_t n = 0u;
    EACH_LIVE(id) {
        if (pass->held[pass->base[s] + (id - 1u)] != RING_USED) dead[n++] = ((uint64_t)s << 32) | id;
    }
#undef EACH_LIVE
    // All dead with a count of 0 first, so what they release of each other does nothing
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t s = (uint32_t)(dead[i] >> 32), idx = (uint32_t)dead[i] - 1u;
        purr_store *st = &stores[s];
        const purr_objects_desc *desc = hooks[s].desc;
        const uint32_t c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK, w = in >> 6;
        uint8_t *alive = st->wcols[desc->data_cols][c];
        if (!alive) alive = purr_objects_own_col(st, desc, desc->data_cols, c);
        ((uint64_t *)(void *)alive)[w] &= ~(UINT64_C(1) << (in & 63u));
        st->live_count--;
        st->chunk_free_mask[c] |= (uint16_t)(1u << w);
        st->has_free[c >> 6] |= UINT64_C(1) << (c & 63u);
        if (c < st->first_free_chunk) st->first_free_chunk = c;
        uint8_t *refs = st->wcols[desc->data_cols + 1u][c];
        if (!refs) refs = purr_objects_own_col(st, desc, desc->data_cols + 1u, c);
        if (((uint32_t *)(void *)refs)[in] > 1u) st->twice--;
        ((uint32_t *)(void *)refs)[in] = 0u;
    }
    for (uint32_t i = 0; i < n; i++) {
        const purr_objects_cycle_hooks *h = &hooks[dead[i] >> 32];
        if (h->drop_fields) h->drop_fields(ctx, (uint32_t)dead[i]);
    }
    // A free slot is all zeros, so states hash the same whatever was in it
    for (uint32_t i = 0; i < n; i++) {
        const uint32_t s = (uint32_t)(dead[i] >> 32), idx = (uint32_t)dead[i] - 1u;
        purr_store *st = &stores[s];
        const purr_objects_desc *desc = hooks[s].desc;
        const uint32_t c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;
        for (uint32_t k = 0; k < desc->data_cols; k++) {
            const uint32_t size = desc->col_sizes[k];
            uint8_t *data = st->wcols[k][c];
            if (!data) data = purr_objects_own_col(st, desc, k, c);
            memset(data + (size_t)in * size, 0, size);
        }
    }
    for (uint32_t s = 0; s < store_count; s++) {
        if (hooks[s].scc == kind) purr_objects_trim_slow(&stores[s], hooks[s].desc);
    }
    return true;
}

bool purr_objects_collect_cycles(purr_store *stores, const uint32_t store_count,
                               const purr_objects_cycle_hooks *hooks, void *ctx)
{
    uint32_t *base = purr_alloc((size_t)store_count * sizeof *base);
    uint32_t slots = 0u, live = 0u, first = store_count;
    int32_t kinds = 0;
    for (uint32_t s = 0; s < store_count; s++) {
        base[s] = slots;
        if (hooks[s].scc < 0) continue;
        if (first == store_count) first = s;
        if (hooks[s].scc >= kinds) kinds = hooks[s].scc + 1;
        slots = bytes_of((uint64_t)slots + stores[s].count);
        live += stores[s].live_count;
    }
    bool freed = false;
    ring_pass pass = {.base = base};
    if (live) {
        pass.held = purr_alloc((size_t)slots * sizeof *pass.held);
        pass.stack = purr_alloc((size_t)live * sizeof *pass.stack);
        for (int32_t kind = 0; kind < kinds; kind++) {
            if (!collect_kind(stores, store_count, hooks, kind, &pass, ctx)) continue;
            freed = true;
            if (kind + 1 < kinds) purr_stores_reclaim(stores, hooks, NULL, store_count, ctx);
        }
        free(pass.held);
        free(pass.stack);
    }
    free(base);
    if (first < store_count) stores[first].collect_at = purr_objects_collect_limit(pass.used);
    return freed;
}
