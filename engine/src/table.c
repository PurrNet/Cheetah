#include "purr/table.h"

#include <stdlib.h>
#include <string.h>

#define FIRST_ROOM 4u // Rows the first chunk starts with room for

static uint32_t full_room(const purr_columns *c)
{
    return 1u << c->shift;
}

static void make_room(purr_table *t, const purr_columns *c, const uint32_t chunks)
{
    if (chunks <= t->room) return;
    uint32_t room = t->room ? t->room * 2u : 4u;
    while (room < chunks) room *= 2u;
    t->pages = purr_realloc(t->pages, (size_t)t->room * c->count * sizeof *t->pages, (size_t)room * c->count * sizeof *t->pages);
    t->chunk_holes = purr_realloc(t->chunk_holes, (size_t)t->room * sizeof *t->chunk_holes, (size_t)room * sizeof *t->chunk_holes);
    memset(t->chunk_holes + t->room, 0, (size_t)(room - t->room) * sizeof *t->chunk_holes);
    t->room = room;
}

static const purr_entity *row_entity(const purr_table *t, const purr_columns *c, const uint32_t row)
{
    return purr_table_get(t, c, row, 0);
}

// The last row goes, and a chunk left empty with it.
static void drop_last(purr_table *t, const purr_columns *c)
{
    t->count--;
    if (t->count == (t->chunks - 1u) << c->shift) {
        t->chunks--;
        for (uint32_t k = 0; k < c->count; k++) purr_page_release(t->pages[t->chunks * c->count + k], 1);
        t->chunk_holes[t->chunks] = 0;
        t->last_room = t->chunks ? full_room(c) : 0u;
    }
}

// Holes at the end aren't rows: they go.
static void drop_trailing_holes(purr_table *t, const purr_columns *c)
{
    while (t->holes && t->count && purr_row_gone(row_entity(t, c, t->count - 1u))) {
        t->chunk_holes[(t->count - 1u) >> c->shift]--;
        t->holes--;
        drop_last(t, c);
    }
    if (t->hole_from > t->count) t->hole_from = t->count;
}

// The lowest hole, no longer one.
static uint32_t take_hole(purr_table *t, const purr_columns *c)
{
    uint32_t chunk = t->hole_from >> c->shift;
    while (!t->chunk_holes[chunk]) chunk++;
    const uint32_t start = chunk == t->hole_from >> c->shift ? t->hole_from & (full_room(c) - 1u) : 0u;
    const uint32_t rows = purr_table_rows(t, c->shift, chunk);
    const purr_entity *e = purr_table_column(t, c, chunk, 0);
    uint32_t i = start;
    while (i < rows && !purr_row_gone(&e[i])) i++;
    const uint32_t row = (chunk << c->shift) + i;
    t->chunk_holes[chunk]--;
    t->holes--;
    t->hole_from = row + 1u;
    return row;
}

// Fills `row` with the last row, telling the entity table where that one went.
static void fill_from_last(purr_table *t, const purr_columns *c, const uint32_t row, purr_entities *entities, const uint32_t archetype)
{
    const uint32_t last = t->count - 1u;
    const uint32_t shift = c->shift, mask = full_room(c) - 1u;
    const uint32_t dst_chunk = row >> shift, dst_in = row & mask;
    const uint32_t src_chunk = last >> shift, src_in = last & mask;
    purr_page *const *const src_pages = &t->pages[(size_t)src_chunk * c->count];
    purr_page *const *const dst_pages = &t->pages[(size_t)dst_chunk * c->count];
    for (uint32_t k = 0; k < c->count; k++) {
        const uint32_t size = c->sizes[k];
        const uint8_t *const src = (const uint8_t *)purr_page_data(src_pages[k]) + (size_t)src_in * size;
        purr_page *const dp = dst_pages[k];
        uint8_t *const dst = (uint8_t *)purr_page_data(dp) + (size_t)dst_in * size;
        if (__builtin_expect(purr_page_refs(dp) == 1u && dp->hashed == UINT32_MAX && dp->written == PURR_PAGE_ALL_LINES, 1)) {
            if (size == 4u) memcpy(dst, src, 4u);
            else memcpy(dst, src, size);
            continue;
        }
        if (size == 4u) {
            uint32_t a, b;
            memcpy(&a, dst, 4u);
            memcpy(&b, src, 4u);
            if (a == b) continue;
            memcpy((uint8_t *)purr_table_column_mut(t, c, dst_chunk, k) + (size_t)dst_in * 4u, &b, 4u);
        } else {
            if (memcmp(dst, src, size) == 0) continue;
            memcpy((uint8_t *)purr_table_column_mut(t, c, dst_chunk, k) + (size_t)dst_in * size, src, size);
        }
    }
    purr_entity moved;
    memcpy(&moved, (const uint8_t *)purr_page_data(dst_pages[0]) + (size_t)dst_in * sizeof moved, sizeof moved);
    purr_entity_set_location_direct(entities, moved, (purr_location){archetype, row});
    drop_last(t, c);
}

void purr_table_settle(purr_table *t, const purr_columns *c, purr_entities *entities, const uint32_t archetype)
{
    if ((uint64_t)t->holes * 32u <= t->count) return;
    while (t->holes) {
        drop_trailing_holes(t, c);
        if (!t->holes) break;
        const uint32_t row = take_hole(t, c);
        fill_from_last(t, c, row, entities, archetype);
    }
    t->hole_from = t->count;
}

void purr_table_count_holes(purr_table *t, const purr_columns *c)
{
    t->holes = 0;
    t->hole_from = t->count;
    for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
        const uint32_t rows = purr_table_rows(t, c->shift, chunk);
        const purr_entity *e = purr_table_column(t, c, chunk, 0);
        uint32_t holes = 0;
        for (uint32_t i = 0; i < rows; i++) {
            if (!purr_row_gone(&e[i])) continue;
            if (!holes && t->hole_from == t->count) t->hole_from = (chunk << c->shift) + i;
            holes++;
        }
        t->chunk_holes[chunk] = holes;
        t->holes += holes;
    }
}

// A byte count that has to fit in 32 bits: a world's packed size, and what's in a page.
static uint32_t bytes_of(const uint64_t n)
{
    if (n > UINT32_MAX) purr_out_of_memory();
    return (uint32_t)n;
}

// Dispatch once per component so each lane copy has a constant size for
// purr_lane_width's three widths. Raw tables can have wider columns.
static inline __attribute__((always_inline)) void gather_width(purr_page *const *pages, const uint32_t row, const uint32_t lanes,
                                                               const uint32_t width, uint8_t *out)
{
    const size_t at = (size_t)row * width;
    for (uint32_t k = 0; k < lanes; k++) memcpy(out + (size_t)k * width, (const uint8_t *)purr_page_data(pages[k]) + at, width);
}

void purr_table_gather(const purr_table *t, const purr_columns *c, const uint32_t row, const uint32_t first, const uint32_t lanes,
                       const uint32_t width, void *value)
{
    purr_page *const *pages = &t->pages[(row >> c->shift) * c->count + first];
    const uint32_t in = row & (full_room(c) - 1u);
    switch (width) {
        case 4: gather_width(pages, in, lanes, 4, value); break;
        case 2: gather_width(pages, in, lanes, 2, value); break;
        case 1: gather_width(pages, in, lanes, 1, value); break;
        default: gather_width(pages, in, lanes, width, value); break;
    }
}

static inline __attribute__((always_inline)) void scatter_width(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t row,
                                                                const uint32_t first, const uint32_t lanes, const uint32_t width,
                                                                const uint8_t *in)
{
    purr_page *const *pages = &t->pages[chunk * c->count + first];
    const size_t at = (size_t)row * width;
    for (uint32_t k = 0; k < lanes; k++) {
        // A lane that's that already stays as it is: its page isn't made the
        // table's own for it, nor hashed again, and code that puts back a
        // component it changed a field of writes that field's lanes. Once the
        // page is already owned and fully dirty, skip the unpredictable compare.
        purr_page *const page = pages[k];
        const uint8_t *next = in + (size_t)k * width;
        uint8_t *const data = (uint8_t *)purr_page_data(page) + at;
        if (__builtin_expect(purr_page_refs(page) == 1u && page->hashed == UINT32_MAX && page->written == PURR_PAGE_ALL_LINES, 1)) {
            memcpy(data, next, width);
            continue;
        }
        if (memcmp(data, next, width) == 0) continue;
        memcpy((uint8_t *)purr_table_column_mut(t, c, chunk, first + k) + at, next, width);
    }
}

void purr_table_scatter(purr_table *t, const purr_columns *c, const uint32_t row, const uint32_t first, const uint32_t lanes,
                        const uint32_t width, const void *value)
{
    const uint32_t chunk = row >> c->shift, in = row & (full_room(c) - 1u);
    switch (width) {
        case 4: scatter_width(t, c, chunk, in, first, lanes, 4, value); break;
        case 2: scatter_width(t, c, chunk, in, first, lanes, 2, value); break;
        case 1: scatter_width(t, c, chunk, in, first, lanes, 1, value); break;
        default: scatter_width(t, c, chunk, in, first, lanes, width, value); break;
    }
}

void purr_table_scatter_raw(purr_table *t, const purr_columns *c, const uint32_t row, const uint32_t first, const uint32_t lanes,
                            const uint32_t width, const void *value)
{
    // Reused holes and newly zeroed chunks hold valid initialized bytes: skipping unchanged lanes avoids
    // copy-on-write copies and re-hashing of constant or zero lanes on every spawn.
    const uint32_t chunk = row >> c->shift, in = row & (full_room(c) - 1u);
    switch (width) {
        case 4: scatter_width(t, c, chunk, in, first, lanes, 4, value); break;
        case 2: scatter_width(t, c, chunk, in, first, lanes, 2, value); break;
        case 1: scatter_width(t, c, chunk, in, first, lanes, 1, value); break;
        default: scatter_width(t, c, chunk, in, first, lanes, width, value); break;
    }
}

typedef uint32_t four_lanes __attribute__((vector_size(16)));

static inline four_lanes four_of(const uint8_t *at)
{
    four_lanes v;
    memcpy(&v, at, sizeof v);
    return v;
}

void purr_lanes_scatter_rows(uint8_t *const *restrict lanes, const uint32_t row, const void *restrict rows, const uint32_t n, const uint32_t size,
                             uint64_t some)
{
    const size_t at = (size_t)row * 4u;
    while (some) {
        const uint32_t k = (uint32_t)__builtin_ctzll(some);
        const uint8_t *from = (const uint8_t *)rows + k * 4u;
        if ((some >> k & 15u) != 15u) { // A lane alone
            some &= some - 1u;
            uint8_t *const to = lanes[k] + at;
            for (uint32_t i = 0; i < n; i++, from += size) memcpy(to + (size_t)i * 4u, from, 4);
            continue;
        }
        some &= ~(UINT64_C(15) << k);
        uint8_t *const to[4] = {lanes[k] + at, lanes[k + 1u] + at, lanes[k + 2u] + at, lanes[k + 3u] + at};
        uint32_t i = 0;
        for (; i + 4u <= n; i += 4u, from += (size_t)size * 4u) { // Four rows of four lanes, turned
            const four_lanes a = four_of(from), b = four_of(from + size), c = four_of(from + (size_t)size * 2u), d = four_of(from + (size_t)size * 3u);
            const four_lanes ab = __builtin_shufflevector(a, b, 0, 4, 1, 5), cd = __builtin_shufflevector(c, d, 0, 4, 1, 5);
            const four_lanes ab_on = __builtin_shufflevector(a, b, 2, 6, 3, 7), cd_on = __builtin_shufflevector(c, d, 2, 6, 3, 7);
            const four_lanes turned[4] = {__builtin_shufflevector(ab, cd, 0, 1, 4, 5), __builtin_shufflevector(ab, cd, 2, 3, 6, 7),
                                          __builtin_shufflevector(ab_on, cd_on, 0, 1, 4, 5), __builtin_shufflevector(ab_on, cd_on, 2, 3, 6, 7)};
            for (uint32_t j = 0; j < 4u; j++) memcpy(to[j] + (size_t)i * 4u, &turned[j], 16);
        }
        for (; i < n; i++, from += size) {
            for (uint32_t j = 0; j < 4u; j++) memcpy(to[j] + (size_t)i * 4u, from + j * 4u, 4);
        }
    }
}

// In pieces: the page a lane is written into is in the table from the start,
// where every piece finds it, and says which page it's read from (purr_page.was).
// With PURR_PAGE_COPIED set in `was`, the new page already holds a copy of the old
// one so each piece reads and writes it in place, and purr_table_lanes_end_pieces
// restores the shared page if no row changed.
#define PURR_PAGE_COPIED UINT64_C(1)

void purr_table_lanes_begin_pieces(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                                   const uint32_t lanes, const bool apart)
{
    const uint32_t rows = purr_table_rows(t, c->shift, chunk);
    for (uint32_t k = 0; k < lanes; k++) {
        purr_page **p = &t->pages[chunk * c->count + first + k];
        if (!apart) { // The table's alone, or else a copy that is
            *p = purr_page_own(*p, 1, rows * c->sizes[first + k]);
            continue;
        }
        purr_page *own = purr_page_take((*p)->size);
        purr_page_start(own, 1, (*p)->size, (*p)->first, (uint64_t)(uintptr_t)*p);
        *p = own; // Its reference to the page it was goes with `was`
    }
}

void purr_table_lanes_begin_pieces_copied(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                                          const uint32_t lanes, const bool apart)
{
    const uint32_t rows = purr_table_rows(t, c->shift, chunk);
    for (uint32_t k = 0; k < lanes; k++) {
        purr_page **p = &t->pages[chunk * c->count + first + k];
        if (!apart && purr_page_refs(*p) == 1u) {
            purr_page_dirty(*p);
            continue;
        }
        purr_page *own = purr_page_take((*p)->size);
        purr_page_start(own, 1, (*p)->size, (*p)->first, (uint64_t)(uintptr_t)*p | (apart ? 0u : PURR_PAGE_COPIED));
        if (!apart) memcpy(purr_page_data(own), purr_page_data(*p), (size_t)rows * c->sizes[first + k]);
        *p = own; // Its reference to the page it was goes with `was`
    }
}

bool purr_table_lanes_piece(const purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                            const uint32_t lanes, const uint8_t **in, uint8_t **out)
{
    bool apart = false;
    for (uint32_t k = 0; k < lanes; k++) {
        const purr_page *p = t->pages[chunk * c->count + first + k];
        out[k] = purr_page_data(p);
        in[k] = out[k];
        if (!p->was || (p->was & PURR_PAGE_COPIED)) continue;
        in[k] = purr_page_data((const purr_page *)(uintptr_t)p->was);
        apart = true;
    }
    return apart;
}

void purr_table_lanes_end_pieces(purr_table *t, const purr_columns *c, const uint32_t chunk, const uint32_t first,
                                 const uint32_t lanes)
{
    const uint32_t rows = purr_table_rows(t, c->shift, chunk);
    for (uint32_t k = lanes; k-- > 0;) {
        purr_page **p = &t->pages[chunk * c->count + first + k];
        purr_page *own = *p;
        if (!own->was) continue; // Written in place
        purr_page *was = (purr_page *)(uintptr_t)(own->was & ~PURR_PAGE_COPIED);
        own->was = 0;
        const size_t bytes = (size_t)rows * c->sizes[first + k];
        if (purr_same_bytes(purr_page_data(own), purr_page_data(was), bytes)) { // No row changed: still shared, still hashed
            *p = was;
            purr_page_give(own);
            continue;
        }
        memset((uint8_t *)purr_page_data(own) + bytes, 0, own->size - bytes); // Past its rows a page is zeros
        purr_page_release(was, 1);
    }
}

static void zero_row(purr_table *t, const purr_columns *c, const uint32_t row)
{
    const uint32_t rows = purr_table_rows(t, c->shift, row >> c->shift);
    const uint32_t at = row & (full_room(c) - 1u);
    purr_page **pages = &t->pages[(row >> c->shift) * c->count];
    for (uint32_t k = 0; k < c->count; k++) {
        const uint32_t size = c->sizes[k];
        pages[k] = purr_page_own(pages[k], 1, rows * size);
        uint8_t *cell = (uint8_t *)purr_page_data(pages[k]) + (size_t)at * size;
        if (size == 4u) memset(cell, 0, 4u); // (Nearly every lane)
        else memset(cell, 0, size);
    }
}

static void grow_first(purr_table *t, const purr_columns *c, const uint32_t room)
{
    for (uint32_t k = 0; k < c->count; k++) {
        purr_page *old = t->pages[k];
        purr_page *grown = purr_page_new(bytes_of((uint64_t)room * c->sizes[k]));
        memcpy(purr_page_data(grown), purr_page_data(old), (size_t)t->count * c->sizes[k]);
        purr_page_release(old, 1);
        t->pages[k] = grown;
    }
    t->last_room = room;
}

void purr_table_stay(purr_table *t, const purr_columns *c)
{
    if (t->chunks == 1u && t->last_room < full_room(c)) grow_first(t, c, full_room(c));
}

static uint32_t table_add_slot(purr_table *t, const purr_columns *c)
{
    // A hole in the last chunk, which an append would write too, is filled; holes
    // further in wait for purr_table_settle, as filling one writes its chunk
    if (t->holes && t->chunk_holes[t->chunks - 1u]) {
        const uint32_t chunk = t->chunks - 1u;
        const purr_entity *e = purr_table_column(t, c, chunk, 0);
        const bool here = t->hole_from >> c->shift == chunk; // Every hole there is, is in this chunk
        uint32_t i = here ? t->hole_from & (full_room(c) - 1u) : 0u;
        while (!purr_row_gone(&e[i])) i++;
        const uint32_t hole = (chunk << c->shift) + i;
        t->chunk_holes[chunk]--;
        t->holes--;
        if (here) t->hole_from = hole + 1u;
        return hole;
    }
    if (t->count == UINT32_MAX) purr_out_of_memory();
    const uint32_t row = t->count;
    const uint32_t chunk = row >> c->shift;
    const uint32_t at = row & (full_room(c) - 1u);
    if (chunk == t->chunks) { // A new chunk: the first starts small
        make_room(t, c, chunk + 1u);
        const uint32_t room = chunk == 0 && FIRST_ROOM < full_room(c) ? FIRST_ROOM : full_room(c);
        for (uint32_t k = 0; k < c->count; k++) t->pages[chunk * c->count + k] = purr_page_new(bytes_of((uint64_t)room * c->sizes[k]));
        t->chunk_holes[chunk] = 0;
        t->chunks++;
        t->last_room = room;
    } else if (at == t->last_room) { // The first chunk, full but not as big as the others: twice the room
        grow_first(t, c, t->last_room * 2u);
    }
    t->count++;
    return row;
}

uint32_t purr_table_add(purr_table *t, const purr_columns *c)
{
    const uint32_t row = table_add_slot(t, c);
    zero_row(t, c, row);
    return row;
}

uint32_t purr_table_add_raw(purr_table *t, const purr_columns *c)
{
    return table_add_slot(t, c);
}

void purr_table_remove(purr_table *t, const purr_columns *c, const uint32_t row, purr_entities *entities,
                       const uint32_t archetype)
{
    (void)entities;
    (void)archetype;
    if (row == t->count - 1u) {
        drop_last(t, c);
        drop_trailing_holes(t, c);
        return;
    }
    memset(purr_table_cell(t, c, row, 0), 0, sizeof(purr_entity));
    t->chunk_holes[row >> c->shift]++;
    t->holes++;
    if (t->holes == 1u || row < t->hole_from) t->hole_from = row;
}

void purr_table_remove_row(purr_table *t, const purr_columns *c, const uint32_t row)
{
    const uint32_t last = t->count - 1u;
    if (row != last) {
        for (uint32_t k = 0; k < c->count; k++) memcpy(purr_table_cell(t, c, row, k), purr_table_get(t, c, last, k), c->sizes[k]);
    }
    t->count = last;
    // A last chunk left empty goes
    if (t->count == (t->chunks - 1u) << c->shift) {
        t->chunks--;
        for (uint32_t k = 0; k < c->count; k++) purr_page_release(t->pages[t->chunks * c->count + k], 1);
        t->last_room = t->chunks ? full_room(c) : 0u;
    }
}

uint32_t purr_table_move(purr_table *from, const purr_columns *from_columns, const uint32_t row,
                         const uint32_t from_archetype, purr_table *to, const purr_columns *to_columns,
                         const uint32_t to_archetype, const int32_t *map, purr_entities *entities)
{
    const uint32_t dst = purr_table_add(to, to_columns);
    for (uint32_t k = 0; k < to_columns->count; k++) {
        if (map[k] < 0) continue;
        memcpy(purr_table_cell(to, to_columns, dst, k), purr_table_get(from, from_columns, row, (uint32_t)map[k]),
               to_columns->sizes[k]);
    }
    purr_entity e;
    memcpy(&e, purr_table_get(from, from_columns, row, 0), sizeof e);
    purr_entity_set_location(entities, e, (purr_location){to_archetype, dst});
    purr_table_remove(from, from_columns, row, entities, from_archetype);
    return dst;
}

void purr_table_copy_pages(purr_table *to, const purr_table *from, const purr_columns *c)
{
    if (to == from) return;
    // Skip refcount traffic for identical page pointers (safe because `from` holds its own refs).
    const uint32_t pages = from->chunks * c->count;
    const uint32_t had = to->chunks * c->count;
    const uint32_t shared = pages < had ? pages : had;
    const bool fits = from->chunks <= to->room;
    purr_page *drop[64];
    uint32_t dropped = 0;
    for (uint32_t i = 0; i < shared; i++) {
        purr_page *const src = from->pages[i], *const dst = to->pages[i];
        if (dst == src) continue;
        purr_page_retain(src);
        if (fits) to->pages[i] = src;
        if (dropped == 64u) {
            purr_page_release_many(drop, dropped);
            dropped = 0;
        }
        drop[dropped++] = dst;
    }
    if (dropped) purr_page_release_many(drop, dropped);
    for (uint32_t i = shared; i < pages; i++) purr_page_retain(from->pages[i]);
    if (had > shared) purr_page_release_many(to->pages + shared, had - shared);
    if (!fits) {
        make_room(to, c, from->chunks);
        if (pages) memcpy(to->pages, from->pages, pages * sizeof *to->pages);
    } else if (pages > shared) {
        memcpy(to->pages + shared, from->pages + shared, (pages - shared) * sizeof *to->pages);
    }
    if (from->chunks) memcpy(to->chunk_holes, from->chunk_holes, from->chunks * sizeof *to->chunk_holes);
    to->holes = from->holes;
    to->hole_from = from->hole_from;
    to->count = from->count;
    to->chunks = from->chunks;
    to->last_room = from->last_room;
}

uint64_t purr_table_hash(uint64_t h, const purr_table *t, const purr_columns *c)
{
    h = purr_hash_more(h, &t->count, sizeof t->count);
    for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
        const uint32_t rows = purr_table_rows(t, c->shift, chunk);
        for (uint32_t k = 0; k < c->count; k++) {
            const uint64_t page = purr_page_hash(t->pages[chunk * c->count + k], rows * c->sizes[k]);
            h = purr_hash_more(h, &page, sizeof page);
        }
    }
    return h;
}

void purr_table_stale(const purr_table *t, const purr_columns *c, purr_stale_pages *s)
{
    for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
        const uint32_t rows = purr_table_rows(t, c->shift, chunk);
        for (uint32_t k = 0; k < c->count; k++) purr_page_stale(s, t->pages[chunk * c->count + k], rows * c->sizes[k]);
    }
}

void purr_table_free(purr_table *t, const purr_columns *c)
{
    if (t->chunks) purr_page_release_many(t->pages, t->chunks * c->count);
    free(t->pages);
    free(t->chunk_holes);
    memset(t, 0, sizeof *t);
}

void purr_table_unkeep(purr_table *to, const purr_columns *c, const bool all)
{
    if (to->chunks) purr_page_release_many(to->pages, to->chunks * c->count);
    to->count = to->chunks = to->last_room = to->holes = to->hole_from = 0;
    if (!all) return;
    free(to->pages);
    free(to->chunk_holes);
    memset(to, 0, sizeof *to);
}

void purr_table_keep(purr_table *to, const purr_table *from, const purr_columns *c, const uint32_t *columns, const uint32_t count)
{
    purr_table_unkeep(to, c, false);
    make_room(to, c, from->chunks);
    if (from->chunks) memset(to->pages, 0, (size_t)from->chunks * c->count * sizeof *to->pages);
    for (uint32_t chunk = 0; chunk < from->chunks; chunk++) {
        for (uint32_t i = 0; i < count; i++) {
            if (columns[i] >= c->count) continue;
            purr_page *p = from->pages[(size_t)chunk * c->count + columns[i]];
            purr_page **kept = &to->pages[(size_t)chunk * c->count + columns[i]];
            if (*kept) continue; // Named twice
            purr_page_retain(p);
            *kept = p;
        }
    }
    if (from->chunks) memcpy(to->chunk_holes, from->chunk_holes, from->chunks * sizeof *to->chunk_holes);
    to->holes = from->holes;
    to->hole_from = from->hole_from;
    to->count = from->count;
    to->chunks = from->chunks;
    to->last_room = from->last_room;
}

uint32_t purr_table_packed_size(const purr_table *t, const purr_columns *c)
{
    uint64_t row = 0;
    for (uint32_t k = 0; k < c->count; k++) row += c->sizes[k];
    return bytes_of(4u + row * t->count);
}

void purr_table_pack(const purr_table *t, const purr_columns *c, purr_writer *w)
{
    purr_write_u32(w, t->count);
    for (uint32_t k = 0; k < c->count; k++) {
        for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
            purr_write_bytes(w, purr_table_column(t, c, chunk, k), purr_table_rows(t, c->shift, chunk) * c->sizes[k]);
        }
    }
}

// The room `count` rows' chunks have, as adding them one by one would have
// made: all but the first, alone, have room for 1 << shift.
static uint32_t room_for(const purr_columns *c, const uint32_t count)
{
    if (count > full_room(c)) return full_room(c);
    uint32_t room = FIRST_ROOM < full_room(c) ? FIRST_ROOM : full_room(c);
    while (room < count) room *= 2u;
    return room;
}

bool purr_table_unpack(purr_table *t, const purr_columns *c, purr_reader *r)
{
    const uint32_t count = purr_read_u32(r);
    uint64_t row = 0;
    for (uint32_t k = 0; k < c->count; k++) row += c->sizes[k];
    if (r->failed || (uint64_t)count * row > r->size - r->at) return false;
    const uint32_t chunks = (uint32_t)(((uint64_t)count + full_room(c) - 1u) >> c->shift);
    make_room(t, c, chunks);
    const uint32_t room = room_for(c, count);
    for (uint32_t chunk = 0; chunk < chunks; chunk++) {
        for (uint32_t k = 0; k < c->count; k++) {
            t->pages[chunk * c->count + k] = purr_page_new(bytes_of((uint64_t)room * c->sizes[k]));
        }
    }
    t->count = count;
    t->chunks = chunks;
    t->holes = 0; // Until the world counts its archetypes' (purr_table_count_holes)
    t->hole_from = count;
    t->last_room = chunks ? room : 0u;
    for (uint32_t k = 0; k < c->count; k++) {
        for (uint32_t chunk = 0; chunk < chunks; chunk++) {
            const uint32_t bytes = purr_table_rows(t, c->shift, chunk) * c->sizes[k];
            memcpy(purr_page_data(t->pages[chunk * c->count + k]), purr_read_bytes(r, bytes), bytes);
        }
    }
    return !r->failed;
}

// Packed as part of a delta: its count, then each chunk's columns as regions,
// in the order of `pages`.

void purr_table_pack_delta(const purr_table *t, const purr_table *base, const purr_columns *c, purr_delta_writer *d)
{
    purr_delta_number(d, t->count);
    for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
        const bool based = base && chunk < base->chunks;
        for (uint32_t k = 0; k < c->count; k++) {
            const purr_page *p = t->pages[chunk * c->count + k];
            const purr_page *b = based ? base->pages[chunk * c->count + k] : NULL;
            purr_delta_region(d, purr_page_data(p), purr_table_rows(t, c->shift, chunk) * c->sizes[k],
                              b ? purr_page_data(b) : NULL, b ? purr_table_rows(base, c->shift, chunk) * c->sizes[k] : 0u,
                              b == p, c->sizes[k]);
        }
    }
    purr_delta_close(d);
}

bool purr_table_unpack_delta(purr_table *t, const purr_table *base, const purr_columns *c, purr_delta_reader *d)
{
    const uint32_t count = purr_delta_get_number(d);
    if (d->bytes.failed) return false;
    // Each page is the base's, or bytes of the delta
    const uint32_t chunks = (uint32_t)(((uint64_t)count + full_room(c) - 1u) >> c->shift);
    const uint64_t pages = (uint64_t)chunks * c->count;
    if (pages > (uint64_t)(base ? base->chunks * c->count : 0u) + (d->bytes.size - d->bytes.at)) return false;
    if (!purr_budget_take(pages * sizeof *t->pages * 2u)) return false; // Room is made for twice as many at most
    make_room(t, c, chunks);
    const uint32_t room = room_for(c, count);
    t->count = count; // For purr_table_rows: its chunks follow
    t->holes = 0; // Until the world counts its archetypes' (purr_table_count_holes)
    t->hole_from = count;
    t->last_room = chunks ? room : 0u;
    for (uint32_t chunk = 0; chunk < chunks; chunk++) {
        const bool based = base && chunk < base->chunks;
        for (uint32_t k = 0; k < c->count; k++) {
            purr_page *b = based ? base->pages[chunk * c->count + k] : NULL;
            const uint32_t page_size = bytes_of((uint64_t)room * c->sizes[k]);
            purr_page *p = purr_delta_page(d, purr_table_rows(t, c->shift, chunk) * c->sizes[k], page_size, 1, b,
                                           b ? purr_table_rows(base, c->shift, chunk) * c->sizes[k] : 0u,
                                           b && b->size == page_size);
            if (!p) { // Its chunks so far stay, for purr_table_free
                for (uint32_t m = 0; m < k; m++) purr_page_release(t->pages[chunk * c->count + m], 1);
                return false;
            }
            t->pages[chunk * c->count + k] = p;
        }
        t->chunks = chunk + 1u;
    }
    return purr_delta_closed(d);
}

void purr_table_hash_pages(const purr_table *t, const purr_columns *c, purr_writer *w)
{
    purr_write_varint(w, t->chunks * c->count);
    for (uint32_t chunk = 0; chunk < t->chunks; chunk++) {
        const uint32_t rows = purr_table_rows(t, c->shift, chunk);
        for (uint32_t k = 0; k < c->count; k++) {
            purr_write_u64(w, purr_page_hash(t->pages[chunk * c->count + k], rows * c->sizes[k]));
        }
    }
}

void purr_table_need_pages(const purr_table *base, const purr_columns *c, purr_needs *n)
{
    const uint32_t count = purr_needs_count(n);
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t chunk = i / c->count;
        const uint32_t k = i % c->count;
        const bool have = chunk < base->chunks;
        const uint32_t bytes = have ? purr_table_rows(base, c->shift, chunk) * c->sizes[k] : 0u;
        purr_needs_put(n, have, have ? purr_page_hash(base->pages[chunk * c->count + k], bytes) : 0u);
    }
}

// ---------------------------------------------------------------------------
// The queue

// Room in its table of pages for one more: the table has room for as many
// pages as the next power of two, and grows to twice that when it's full.
static void queue_room(purr_queue *q)
{
    if (q->kept == 0 || (q->kept & (q->kept - 1u)) == 0) {
        q->page = purr_realloc(q->page, q->kept * sizeof *q->page, (q->kept ? 2u * q->kept : 1u) * sizeof *q->page);
    }
}

static uint8_t *queue_items(purr_queue_page *page)
{
    return (uint8_t *)(page + 1);
}

void *purr_queue_push_page(purr_queue *q, const uint32_t size)
{
    if (q->count == UINT32_MAX) purr_out_of_memory(); // More items than it counts
    purr_queue_page *page = q->pages < q->kept ? q->page[q->pages] : NULL;
    if (!page || page->room < size) {
        // A page of its own for an item bigger than a page. It goes before
        // the empty ones it kept.
        const uint32_t room = size > PURR_QUEUE_PAGE ? size : PURR_QUEUE_PAGE;
        page = purr_alloc(sizeof *page + room);
        page->room = room;
        queue_room(q);
        memmove(&q->page[q->pages + 1u], &q->page[q->pages], (q->kept - q->pages) * sizeof *q->page);
        q->page[q->pages] = page;
        q->kept++;
    }
    page->used = size;
    q->pages++;
    q->count++;
    void *item = queue_items(page);
    memset(item, 0, size);
    memcpy(item, &size, sizeof size);
    return item;
}

void purr_queue_clear(purr_queue *q)
{
    // It keeps the pages this tick used, for the next, and lets go of the
    // rest: what a burst of changes needed goes once it's over.
    const uint32_t keep = q->pages ? q->pages : 1u;
    for (uint32_t p = keep; p < q->kept; p++) free(q->page[p]);
    if (q->kept > keep) q->kept = keep;
    for (uint32_t p = 0; p < q->pages; p++) q->page[p]->used = 0;
    q->pages = 0;
    q->count = 0;
}

// Pages with this little in them are copied onto the end of `to`'s last
// rather than given to it: a task that recorded a change or two keeps its
// page, and `to` doesn't fill up with pages that are nearly empty.
#define QUEUE_COPY_MOST 512u

void purr_queue_append(purr_queue *to, purr_queue *from)
{
    for (uint32_t p = 0; p < from->pages; p++) {
        purr_queue_page *page = from->page[p];
        purr_queue_page *last = to->pages ? to->page[to->pages - 1u] : NULL;
        if (page->used <= QUEUE_COPY_MOST && last && last->room - last->used >= page->used) {
            memcpy(queue_items(last) + last->used, queue_items(page), page->used); // Whole items, so they stay whole
            last->used += page->used;
            page->used = 0;
            continue;
        }
        // The page itself, for an empty one of `to`'s if it has one
        purr_queue_page *spare = NULL;
        if (to->pages < to->kept) {
            spare = to->page[to->pages];
        } else {
            queue_room(to);
            to->kept++;
        }
        to->page[to->pages++] = page;
        from->page[p] = spare;
    }
    to->count += from->count;
    // What `from` has left: the pages it kept and the ones it got back, as
    // many as it used this time (as clearing keeps them)
    const uint32_t keep = from->pages ? from->pages : 1u;
    uint32_t kept = 0;
    for (uint32_t p = 0; p < from->kept; p++) {
        if (!from->page[p]) continue;
        if (kept < keep) from->page[kept++] = from->page[p];
        else free(from->page[p]);
    }
    from->kept = kept;
    from->pages = 0;
    from->count = 0;
}

void purr_queue_copy_items(purr_queue *to, const purr_queue *from)
{
    if (to == from) return;
    purr_queue_clear(to);
    purr_queue_place at = {0, 0};
    for (const uint8_t *item; (item = purr_queue_next(from, &at));) {
        uint32_t size;
        memcpy(&size, item, sizeof size);
        memcpy(purr_queue_push(to, size), item, size);
    }
}

uint64_t purr_queue_hash(uint64_t h, const purr_queue *q)
{
    // Item by item: the same whatever pages they're in, which depends on how
    // they got there
    h = purr_hash_more(h, &q->count, sizeof q->count);
    purr_queue_place at = {0, 0};
    for (const uint8_t *item; (item = purr_queue_next(q, &at));) {
        uint32_t size;
        memcpy(&size, item, sizeof size);
        h = purr_hash_more(h, item, size);
    }
    return h;
}

void purr_queue_free(purr_queue *q)
{
    for (uint32_t p = 0; p < q->kept; p++) free(q->page[p]);
    free(q->page);
    memset(q, 0, sizeof *q);
}

uint32_t purr_queue_packed_size(const purr_queue *q)
{
    uint64_t size = 4u;
    for (uint32_t p = 0; p < q->pages; p++) size += q->page[p]->used;
    return bytes_of(size);
}

void purr_queue_pack(const purr_queue *q, purr_writer *w)
{
    purr_write_u32(w, q->count);
    for (uint32_t p = 0; p < q->pages; p++) purr_write_bytes(w, queue_items(q->page[p]), q->page[p]->used);
}

bool purr_queue_unpack(purr_queue *q, purr_reader *r, bool (*fits)(const void *item))
{
    const uint32_t count = purr_read_u32(r);
    for (uint32_t i = 0; i < count; i++) {
        // Each says its size first: a multiple of 8, and no more than what's left
        const uint8_t *head = purr_read_bytes(r, 4u);
        if (r->failed) return false;
        uint32_t size;
        memcpy(&size, head, sizeof size);
        if (size < 8u || (size & 7u) || size - 4u > r->size - r->at) return false;
        uint8_t *item = purr_queue_push(q, size);
        memcpy(item + 4u, purr_read_bytes(r, size - 4u), size - 4u);
        if (r->failed || (fits && !fits(item))) return false;
    }
    return !r->failed;
}
