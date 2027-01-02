#include "purr/grid.h"
#include "purr/internal/count_text.h"
#include "purr/jobs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// See purr/grid.h.
//
// A chunk is a heap block whose header is cells too while it's a chunk: the
// heap only reads a header to free a block, so a chunk gets its header back
// just before it's released.

#define OFFSET(at) purr_handle_offset(at)

// The heap's class for a chunk's block: 16 << class bytes, as many as its cells or more.
static uint32_t chunk_class(const purr_grid_shape *s)
{
    uint32_t c = 0;
    while ((16u << c) < purr_grid_chunk_bytes(s)) c++;
    return c;
}

// A chunk's cells
static uint32_t chunk_cells_count(const purr_grid_shape *s)
{
    return 1u << (s->shift[0] + s->shift[1] + s->shift[2]);
}

static purr_grid_dir *dir_at(purr_heap *heap, const uint64_t block)
{
    return (purr_grid_dir *)(void *)(purr_heap_write(heap, block) + 1);
}

// A world's grid's directory, to read, in `heap`: its own.
static const purr_grid_dir *dir_of(const purr_heap *heap, const purr_grid g)
{
    return (const purr_grid_dir *)(const void *)(purr_heap_block(heap, OFFSET(g.at)) + 1);
}

static uint32_t dir_bytes(const uint32_t room, const uint32_t slots)
{
    return (uint32_t)(sizeof(purr_grid_dir) + room * sizeof(purr_grid_record) + slots * sizeof(uint32_t));
}

// Products and sums of counts that can pass what 64 bits hold (three axes of up to 2^31 cells, chunks or
// blocks), saturated: a count that big is refused or taken as too many where it's used, never wrapped to a
// small one that a table or a list is then made for
static uint64_t sat_mul(const uint64_t a, const uint64_t b)
{
    return a && b > UINT64_MAX / a ? UINT64_MAX : a * b;
}

static uint64_t sat_add(const uint64_t a, const uint64_t b)
{
    return b > UINT64_MAX - a ? UINT64_MAX : a + b;
}

static int32_t chunks_along(const int32_t size, const uint32_t shift)
{
    return (int32_t)(((uint32_t)size + (1u << shift) - 1u) >> shift);
}

// A directory's head with its size and no chunks: room for 8, and its table.
static purr_grid_dir dir_head(const int32_t size[3], const purr_grid_shape *s)
{
    purr_grid_dir head = {{size[0], size[1], s->dims == 3 ? size[2] : 0}, s->dims, 0, 8u, 16u, 0, {1, 1, 1}, 0};
    const bool sized = size[0] > 0 && size[1] > 0 && (s->dims == 2 || size[2] > 0);
    if (sized) {
        for (uint32_t i = 0; i < s->dims; i++) head.chunks[i] = chunks_along(size[i], s->shift[i]);
        const uint64_t total = sat_mul(sat_mul((uint64_t)head.chunks[0], (uint64_t)head.chunks[1]), (uint64_t)head.chunks[2]);
        if (total <= PURR_GRID_FLAT_MOST) {
            head.flat = 1;
            head.slots = (uint32_t)total;
        }
    }
    return head;
}

// A grid's directory in `heap`, with its size and no chunks: its block.
static uint64_t new_dir(purr_heap *heap, const int32_t size[3], const purr_grid_shape *s)
{
    const purr_grid_dir head = dir_head(size, s);
    const uint64_t block = purr_heap_alloc(heap, dir_bytes(head.room, head.slots));
    purr_grid_dir *d = dir_at(heap, block);
    *d = head;
    return block;
}

static void insert(purr_grid_dir *d, const uint32_t index)
{
    uint32_t *table = purr_grid_table(d);
    const purr_grid_record *r = &purr_grid_records(d)[index];
    if (d->flat) {
        table[((uint32_t)r->chunk[2] * (uint32_t)d->chunks[1] + (uint32_t)r->chunk[1]) * (uint32_t)d->chunks[0]
              + (uint32_t)r->chunk[0]] = index + 1u;
        return;
    }
    uint32_t s = purr_grid_hash(r->chunk[0], r->chunk[1], r->chunk[2]) & (d->slots - 1u);
    while (table[s]) s = (s + 1u) & (d->slots - 1u);
    table[s] = index + 1u;
}

// Room for one more chunk: the directory grows into a new block, its old
// one released. Returns the directory's block.
static uint64_t make_room(purr_grid *g, purr_heap *heap)
{
    const uint64_t block = OFFSET(g->at);
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(purr_heap_block(heap, block) + 1);
    if (d->records < d->room) return block;
    const uint32_t room = d->room * 2u;
    uint32_t slots = d->slots;
    if (!d->flat) {
        while (slots < room * 2u) slots *= 2u;
    }
    const uint64_t grown = purr_heap_alloc(heap, dir_bytes(room, slots));
    purr_grid_dir *to = dir_at(heap, grown);
    d = (const purr_grid_dir *)(const void *)(purr_heap_block(heap, block) + 1); // The heap may have moved on to another page
    *to = *d;
    to->room = room;
    to->slots = slots;
    memcpy(purr_grid_records(to), purr_grid_records(d), d->records * sizeof(purr_grid_record));
    for (uint32_t i = 0; i < to->records; i++) insert(to, i);
    purr_heap_release(heap, block);
    g->at = purr_handle_of(purr_handle_where(g->at), grown);
    return grown;
}

// A new chunk at (cx, cy, cz), in chunks: its block. `unset`: its cells are whatever was in memory, for a caller
// that writes them all.
static uint64_t chunk_block(purr_grid *g, purr_heap *heap, const int32_t cx, const int32_t cy, const int32_t cz,
                            const purr_grid_shape *s, const bool unset)
{
    const uint32_t bytes = purr_grid_chunk_bytes(s) - (uint32_t)sizeof(purr_block);
    const uint64_t chunk = purr_heap_alloc_unzeroed(heap, bytes, unset ? bytes : 0u);
    const uint64_t block = make_room(g, heap);
    purr_grid_dir *d = dir_at(heap, block);
    purr_grid_records(d)[d->records] = (purr_grid_record){{cx, cy, cz}, 0u, chunk};
    insert(d, d->records++);
    __atomic_add_fetch(&heap->moves, 1u, __ATOMIC_RELAXED); // A cache that found no chunk here is out of date
    return chunk;
}

// ...with `cells` in it (NULL: zero). Returns its cells.
static uint8_t *add_chunk(purr_grid *g, purr_heap *heap, const int32_t cx, const int32_t cy, const int32_t cz,
                          const void *cells, const purr_grid_shape *s)
{
    const uint64_t chunk = chunk_block(g, heap, cx, cy, cz, s, cells != NULL);
    uint8_t *to = (uint8_t *)purr_heap_write(heap, chunk);
    if (cells) memcpy(to, cells, purr_grid_chunk_bytes(s));
    else memset(to, 0, sizeof(purr_block)); // Its header is cells now; the rest was zero
    return to;
}

// The heap a world's grid gets new blocks from (chunks, and a directory with more room): its own, where this
// thread may hand blocks out. While a system's runs are on threads (purr/heap.h, A heap in runs), a run's rows
// hand out blocks of their own run's heap alone, and a directory names its chunks by their offsets in its heap,
// so a grid in another run's heap (its entity was in that run when the grid was made, or it was made outside
// runs) moves into this run's whole first: its directory as it is, then each chunk, in its records' order. Its
// old blocks go back to their heap as any of another run's do, through the runs' join. Outside runs a grid stays
// where it is, whichever run's heap that is.
static purr_heap *grid_home(purr_grid *g, const purr_grid_shape *s)
{
    const uint32_t was = purr_handle_where(g->at);
    purr_heap *heap = purr_heap_of(was);
    if (!purr_heap_away(heap)) return heap;
    const uint32_t mine = (was & PURR_WHERE_OWNER) | purr_heap_run_where;
    purr_heap *to = purr_heap_of(mine);
    const purr_grid_dir *d = dir_of(heap, *g);
    const uint32_t bytes = dir_bytes(d->room, d->slots), records = d->records;
    const uint64_t moved = purr_heap_alloc(to, bytes);
    memcpy(dir_at(to, moved), dir_of(heap, *g), bytes); // Read again: another run's thread may have given its page a copy
    const uint32_t chunk_bytes = purr_grid_chunk_bytes(s);
    for (uint32_t i = 0; i < records; i++) {
        const uint64_t chunk = purr_heap_alloc(to, chunk_bytes - (uint32_t)sizeof(purr_block));
        memcpy(purr_heap_write(to, chunk), purr_grid_chunk_at(heap, purr_grid_records(dir_of(heap, *g))[i].block), chunk_bytes);
        purr_grid_records(dir_at(to, moved))[i].block = chunk; // Making a block can give the heap another page
    }
    // The old ones, each chunk with its header back for the heap to take it
    const uint32_t c = chunk_class(s);
    for (uint32_t i = 0; i < records; i++) {
        const uint64_t chunk = purr_grid_records(dir_of(heap, *g))[i].block;
        *purr_heap_write(heap, chunk) = (purr_block){purr_block_link(c, 0), 0, 0};
        purr_heap_release(heap, chunk);
    }
    purr_heap_release(heap, OFFSET(g->at));
    g->at = purr_handle_of(mine, moved);
    return to;
}

// ---------------------------------------------------------------------------
// Grids in the scratch area: what code makes as it runs (a local's, a function's result, a copy), written there
// and never shared with a world, which copies one's cells when a field takes it (purr_grid_own). A directory that
// runs out of room grows into a new block, the old one left for the area's mark; a chunk is a block of the area
// whose header is cells too, as in a heap, and is read as the pack's are (purr_grid_chunk_at with no heap).

static bool in_scratch(const purr_grid g)
{
    return g.at && purr_handle_where(g.at) == PURR_IN_SCRATCH && !purr_pack_holds(g.at);
}

static purr_grid_dir *scratch_dir(const purr_grid g)
{
    return (purr_grid_dir *)(void *)(purr_block_write(g.at) + 1);
}

// The directory of `g`, a scratch grid, with room for `more` records: grown into a new block if it has to.
static purr_grid_dir *scratch_room(purr_grid *g, const purr_grid_shape *s, const uint32_t more)
{
    const purr_grid_dir *d = scratch_dir(*g);
    if (d->records + more <= d->room) return (purr_grid_dir *)(uintptr_t)d;
    purr_grid_dir head = dir_head(d->size, s); // purr_grid_new's directory has no room or table yet
    while (head.room < d->records + more) head.room *= 2u;
    if (!head.flat) {
        while (head.slots < head.room * 2u) head.slots *= 2u;
    }
    head.records = d->records;
    purr_handle at = 0;
    purr_block *b = purr_scratch_block(dir_bytes(head.room, head.slots), "a grid", &at);
    purr_grid_dir *to = (purr_grid_dir *)(void *)(b + 1);
    d = scratch_dir(*g); // The area adds pieces as it grows, and never moves one
    *to = head;
    memset(purr_grid_records(to), 0, head.room * sizeof(purr_grid_record) + head.slots * sizeof(uint32_t));
    memcpy(purr_grid_records(to), purr_grid_records(d), d->records * sizeof(purr_grid_record));
    for (uint32_t i = 0; i < to->records; i++) insert(to, i);
    g->at = at;
    return to;
}

// A new chunk of a scratch grid at (cx, cy, cz), in chunks, with `cells` in it (NULL: zero). Returns its cells.
static uint8_t *scratch_chunk(purr_grid *g, const int32_t cx, const int32_t cy, const int32_t cz, const void *cells,
                              const purr_grid_shape *s)
{
    (void)scratch_room(g, s, 1u);
    const uint32_t bytes = purr_grid_chunk_bytes(s);
    purr_handle at = 0;
    uint8_t *to = (uint8_t *)purr_scratch_block(bytes - (uint32_t)sizeof(purr_block), "a grid", &at);
    if (cells) memcpy(to, cells, bytes);
    else memset(to, 0, bytes);
    purr_grid_dir *d = scratch_dir(*g);
    purr_grid_records(d)[d->records] = (purr_grid_record){{cx, cy, cz}, 0u, purr_handle_offset(at)};
    insert(d, d->records++);
    return to;
}

static void *scratch_poke(purr_grid *g, const int32_t x, const int32_t y, const int32_t z, const purr_grid_shape *s,
                          const bool make)
{
    if (!g->at) {
        if (!make) return NULL;
        *g = purr_grid_new(s->dims, 0, 0, 0);
    }
    const int32_t zz = s->dims == 3 ? z : 0;
    const purr_grid_dir *d = scratch_dir(*g);
    if (!purr_grid_inside(d, x, y, zz)) return NULL;
    const int32_t cx = x >> s->shift[0];
    const int32_t cy = y >> s->shift[1];
    const int32_t cz = s->dims == 3 ? z >> s->shift[2] : 0;
    const uint32_t i = d->records ? purr_grid_find(d, cx, cy, cz) : 0u;
    if (i) return (uint8_t *)purr_scratch_at(purr_grid_records(d)[i - 1u].block) + purr_grid_place(s, x, y, zz);
    if (!make) return NULL;
    return scratch_chunk(g, cx, cy, cz, NULL, s) + purr_grid_place(s, x, y, zz);
}

purr_grid purr_grid_copy(const purr_grid g, const purr_grid_shape *s)
{
    const purr_grid_dir *d = purr_grid_dir_of(g);
    if (!d) return (purr_grid){0};
    purr_grid out = purr_grid_new(s->dims, d->size[0], d->size[1], d->size[2]);
    const purr_heap *heap = purr_heap_read(purr_handle_where(g.at));
    d = purr_grid_dir_of(g);
    for (uint32_t i = 0; i < d->records; i++) {
        const purr_grid_record r = purr_grid_records(d)[i];
        (void)scratch_chunk(&out, r.chunk[0], r.chunk[1], r.chunk[2], purr_grid_chunk_at(heap, r.block), s);
    }
    return out;
}

void *purr_grid_poke_slow(purr_grid *g, const int32_t x, const int32_t y, const int32_t z, const purr_grid_shape *s,
                          const bool make, const uint32_t where)
{
    if (in_scratch(*g) || (!g->at && where == PURR_IN_SCRATCH)) return scratch_poke(g, x, y, z, s, make);
    if (!purr_heap_of(where) || (g->at && !purr_handle_in(g->at, where))) return NULL; // The scratch area's, or another world's
    if (!g->at) {
        if (!make) return NULL;
        const int32_t open[3] = {0, 0, 0};
        g->at = purr_handle_of(where, new_dir(purr_heap_of(where), open, s));
    }
    purr_heap *heap = purr_heap_of(purr_handle_where(g->at)); // Its own: the heap of the run it was made in
    const purr_grid_dir *d = dir_of(heap, *g);
    if (!purr_grid_inside(d, x, y, s->dims == 3 ? z : 0)) return NULL;
    const int32_t cx = x >> s->shift[0];
    const int32_t cy = y >> s->shift[1];
    const int32_t cz = s->dims == 3 ? z >> s->shift[2] : 0;
    const uint32_t i = d->records ? purr_grid_find(d, cx, cy, cz) : 0u;
    if (i) return (uint8_t *)purr_heap_write(heap, purr_grid_records(d)[i - 1u].block) + purr_grid_place(s, x, y, z);
    if (!make) return NULL;
    return add_chunk(g, grid_home(g, s), cx, cy, cz, NULL, s) + purr_grid_place(s, x, y, z);
}

// The cache is of `g`, with what it holds of it where it still was, else with nothing held. False for a grid none
// is of: an empty one, or the scratch area's.
static bool cache_of(purr_grid_cache *c, const purr_grid g)
{
    if (purr_grid_cache_fresh(c, g.at)) return true;
    const purr_heap *heap = purr_heap_read(purr_handle_where(g.at));
    // A grid of the pack (purr/pack.h) is cached too, against a heap that never moves
    if (!heap && purr_pack_holds(g.at)) heap = &purr_pack_still;
    if (!heap || !g.at) return false;
    const uint32_t moves = __atomic_load_n(&heap->moves, __ATOMIC_RELAXED); // Before anything of it is looked up
    const purr_grid_dir *d = purr_grid_dir_of(g);
    if (!d) return false;
    c->at = g.at;
    c->heap = heap;
    c->dir = d;
    c->moves = moves;
    c->holds = 0u;
    c->size[0] = d->size[0];
    c->size[1] = d->size[1];
    c->size[2] = d->size[2];
    c->bounded = (uint32_t)(d->size[0] | d->size[1] | d->size[2]);
    return true;
}

static void cache_hold(purr_grid_cache *c, const int32_t cx, const int32_t cy, const int32_t cz, const uint8_t *cells, const bool written)
{
    const uint32_t k = purr_grid_cache_slot(cx, cy, cz);
    c->held[k] = (purr_grid_held){{cx, cy, cz}, written, cells};
    c->holds |= 1u << k;
}

// A chunk's cells, to read, as purr_grid_chunk_at finds them, but without its page's header, which is seldom in the
// CPU's caches where code goes over a big grid in no order. That says which place the page starts at, and a block
// starts at its page's first place, or in a page of one.
static const uint8_t *chunk_cells(const purr_heap *heap, const uint64_t block)
{
    if (heap == &purr_pack_still) return purr_grid_chunk_at(NULL, block);
    purr_page *const *pages = __atomic_load_n(&heap->page, __ATOMIC_ACQUIRE);
    const purr_page *p = __atomic_load_n(&pages[block >> PURR_HEAP_PAGE_SHIFT], __ATOMIC_ACQUIRE);
    return (const uint8_t *)purr_page_data(p) + (size_t)(block & ((1u << PURR_HEAP_PAGE_SHIFT) - 1u));
}

const void *purr_grid_cached_peek_slow(purr_grid_cache *c, const purr_grid g, const int32_t x, const int32_t y, const int32_t z,
                                       const purr_grid_shape *s)
{
    if (!cache_of(c, g)) return purr_grid_peek(g, x, y, z, s);
    const int32_t cx = x >> s->shift[0], cy = y >> s->shift[1], cz = z >> s->shift[2];
    const uint32_t i = purr_grid_find(c->dir, cx, cy, cz);
    const uint8_t *cells = i ? chunk_cells(c->heap, purr_grid_records(c->dir)[i - 1u].block) : NULL;
    cache_hold(c, cx, cy, cz, cells, false);
    return cells && purr_grid_inside(c->dir, x, y, z) ? cells + purr_grid_place(s, x, y, z) : NULL;
}

void *purr_grid_cached_poke_slow(purr_grid_cache *c, purr_grid *g, const int32_t x, const int32_t y, const int32_t z,
                                 const purr_grid_shape *s, const bool make, const uint32_t where)
{
    const int32_t cx = x >> s->shift[0], cy = y >> s->shift[1], cz = z >> s->shift[2];
    // The grid's own heap may be another run's than `where`'s (purr/heap.h, A heap in runs)
    const bool ours = where != PURR_IN_SCRATCH && g->at && purr_handle_in(g->at, where);
    uint8_t *cell = NULL;
    if (ours && cache_of(c, *g)) {
        if (!purr_grid_inside(c->dir, x, y, z)) return NULL;
        const uint32_t i = purr_grid_find(c->dir, cx, cy, cz);
        if (!i && !make) return NULL;
        if (i) {
            purr_heap *heap = purr_heap_of(purr_handle_where(g->at));
            cell = (uint8_t *)purr_heap_write(heap, purr_grid_records(c->dir)[i - 1u].block) + purr_grid_place(s, x, y, z);
        }
    }
    if (!cell) cell = purr_grid_poke_slow(g, x, y, z, s, make, where);
    // The chunk is this world's own now. Making it so, or making it, moved blocks: what the cache held is looked up again
    if (cell && where != PURR_IN_SCRATCH && purr_handle_in(g->at, where) && cache_of(c, *g)) {
        cache_hold(c, cx, cy, cz, cell - purr_grid_place(s, x, y, z), true);
    }
    return cell;
}

purr_grid purr_grid_new(const uint32_t dims, const int32_t x, const int32_t y, const int32_t z)
{
    purr_handle at = 0;
    purr_block *b = purr_scratch_block((uint32_t)sizeof(purr_grid_dir), "a grid", &at);
    purr_grid_dir *d = (purr_grid_dir *)(void *)(b + 1);
    *d = (purr_grid_dir){{x > 0 ? x : 0, y > 0 ? y : 0, dims == 3 && z > 0 ? z : 0}, dims, 0, 0, 0, 0, {1, 1, 1}, 0};
    return (purr_grid){at};
}

void purr_grid_own(purr_grid *g, const purr_grid_shape *s, const uint32_t where)
{
    purr_heap *heap = purr_heap_of(where);
    if (!heap || !g->at) return;
    if (purr_handle_where(g->at) != PURR_IN_SCRATCH) { // Only made grids are copied in; anything else starts over, empty
        g->at = 0;
        return;
    }
    const purr_grid made = *g;
    int32_t size[3];
    purr_grid_size(made, size);
    g->at = purr_handle_of(where, new_dir(heap, size, s));
    if (!in_scratch(made)) return; // The pack's: its size alone
    const purr_grid_dir *d = purr_grid_dir_of(made); // Code's own cells, copied in
    for (uint32_t i = 0; i < d->records; i++) {
        const purr_grid_record r = purr_grid_records(d)[i];
        uint8_t *cells = add_chunk(g, heap, r.chunk[0], r.chunk[1], r.chunk[2], purr_scratch_at(r.block), s);
        if (s->holds) s->holds(cells, chunk_cells_count(s), true, where);
    }
}

void purr_grid_release(purr_grid *g, const purr_grid_shape *s, const uint32_t where)
{
    if (purr_heap_of(where) && g->at && purr_handle_in(g->at, where)) {
        purr_grid_clear(g, s, where);
        purr_heap_release(purr_heap_of(purr_handle_where(g->at)), OFFSET(g->at)); // Through its own heap, whichever run's
    }
    g->at = 0;
}

void purr_grid_set(purr_grid *to, const purr_grid value, const purr_grid_shape *s, const uint32_t where)
{
    if (!purr_heap_of(where)) {
        *to = value;
        return;
    }
    purr_grid_release(to, s, where);
    *to = value;
    purr_grid_own(to, s, where);
}

void purr_grid_clear(purr_grid *g, const purr_grid_shape *s, const uint32_t where)
{
    if (in_scratch(*g)) { // Code's own: its records forgotten, their blocks left for the area's mark
        purr_grid_dir *d = scratch_dir(*g);
        memset(purr_grid_records(d), 0, d->room * sizeof(purr_grid_record) + d->slots * sizeof(uint32_t));
        d->records = 0;
        return;
    }
    if (!purr_heap_of(where) || !g->at || !purr_handle_in(g->at, where)) return;
    // Its own heap, which may be another run's: its blocks are changed and let go of there (purr/heap.h)
    purr_heap *heap = purr_heap_of(purr_handle_where(g->at));
    purr_grid_dir *d = dir_at(heap, OFFSET(g->at));
    const uint32_t c = chunk_class(s);
    for (uint32_t i = 0; i < d->records; i++) {
        const uint64_t chunk = purr_grid_records(d)[i].block;
        purr_block *b = purr_heap_write(heap, chunk);
        if (s->holds) s->holds(b, chunk_cells_count(s), false, where);
        *b = (purr_block){purr_block_link(c, 0), 0, 0}; // Its header back, for the heap to free it
        purr_heap_release(heap, chunk);
        d = dir_at(heap, OFFSET(g->at));
    }
    memset(purr_grid_records(d), 0, d->records * sizeof(purr_grid_record));
    memset(purr_grid_table(d), 0, d->slots * sizeof(uint32_t));
    d->records = 0;
}

purr_grid purr_grid_copy_from(const purr_heaps *heaps, const purr_grid g, const purr_grid_shape *s, const uint32_t where)
{
    purr_heap *to = purr_heap_of(where);
    if (!to || !heaps || !g.at || purr_handle_where(g.at) == PURR_IN_SCRATCH) return (purr_grid){0};
    const purr_heap *heap = purr_heaps_read(heaps, g.at);
    if (to == heap) return (purr_grid){0};
    // The source's directory stays put: what's made goes in the other heap
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(purr_heap_block(heap, OFFSET(g.at)) + 1);
    purr_grid out = {purr_handle_of(where, new_dir(to, d->size, s))};
    for (uint32_t i = 0; i < d->records; i++) {
        const purr_grid_record r = purr_grid_records(d)[i];
        uint8_t *cells = add_chunk(&out, to, r.chunk[0], r.chunk[1], r.chunk[2], purr_grid_chunk_at(heap, r.block), s);
        if (s->holds) s->holds(cells, chunk_cells_count(s), true, where);
    }
    return out;
}

const void *purr_grid_read(const purr_heaps *heaps, const purr_grid g, const int32_t x, const int32_t y, const int32_t z,
                           const purr_grid_shape *s)
{
    if (!g.at || purr_handle_where(g.at) == PURR_IN_SCRATCH) return NULL;
    const purr_heap *heap = purr_heaps_read(heaps, g.at);
    const purr_grid_dir *d = (const purr_grid_dir *)(const void *)(purr_heap_block(heap, OFFSET(g.at)) + 1);
    if (!d->records || !purr_grid_inside(d, x, y, s->dims == 3 ? z : 0)) return NULL;
    const uint32_t i = purr_grid_find(d, x >> s->shift[0], y >> s->shift[1], s->dims == 3 ? z >> s->shift[2] : 0);
    if (!i) return NULL;
    return purr_grid_chunk_at(heap, purr_grid_records(d)[i - 1u].block) + purr_grid_place(s, x, y, z);
}

// ---------------------------------------------------------------------------
// Loops over a grid's cells (see purr/grid.h)

// Places are worked out 64 bits wide: a game's offsets are any int and its
// cells anywhere an int can say, so their sums and products go past 32 bits.
// `b` is above 0.
static int64_t floor_div(const int64_t a, const int64_t b)
{
    // By a power of two, as chunks' sides are and blocks mostly are (1, 2):
    // a shift, as a task works this out each tick and 64-bit division is slow
    if ((b & (b - 1)) == 0) return a >> __builtin_ctzll((uint64_t)b);
    return a / b - (a % b != 0 && a < 0 ? 1 : 0);
}

// Chunk places, 3 ints each, in order: by z, then y, then x.
static int compare_places(const void *a, const void *b)
{
    const int32_t *p = a;
    const int32_t *q = b;
    for (int i = 2; i >= 0; i--) {
        if (p[i] != q[i]) return p[i] < q[i] ? -1 : 1;
    }
    return 0;
}

// Puts `count` places in order and drops the repeats: how many are left.
static uint32_t order_places(int32_t *places, const uint32_t count)
{
    if (!count) return 0;
    qsort(places, count, 3 * sizeof(int32_t), compare_places);
    uint32_t kept = 1;
    for (uint32_t i = 1; i < count; i++) {
        if (compare_places(&places[3u * i], &places[3u * (kept - 1u)]) == 0) continue;
        memcpy(&places[3u * kept++], &places[3u * i], 3 * sizeof(int32_t));
    }
    return kept;
}

// Chunks past a tile its blocks get into: as many tiles before a chunk have
// blocks that get into it.
static int32_t block_reach(const int32_t side, const int32_t block)
{
    return (int32_t)(((int64_t)side + block - 2) / side); // A block of up to INT32_MAX cells: no int's overflow
}

// The blocks that start in the tile at chunk place `t` along axis `a`, within
// the loop's range: how many, and where the first starts (`origin`).
static int32_t tile_blocks(const purr_par_loop *l, const uint32_t a, const int64_t t, int32_t *origin)
{
    const int64_t side = (int64_t)1 << l->shape->shift[a];
    const int64_t start = t * side, end = start + side - 1; // Its cells
    const int64_t o = l->offset[a], b = l->block[a];
    int64_t from = o - floor_div(o - start, b) * b; // The first block that starts in it...
    int64_t to = o + floor_div(end - o, b) * b;     // ...and the last
    if (from < l->first[a]) from = l->first[a];
    if (to > l->last[a]) to = l->last[a];
    *origin = 0;
    if (from > to) return 0;
    *origin = (int32_t)from;
    return (int32_t)((to - from) / b) + 1;
}

// Memory for `count` places, 3 ints each. More of them than a count holds, or
// than memory can, is more than there's memory for.
static int32_t *places_room(const uint64_t count)
{
    if (count > UINT32_MAX || count > SIZE_MAX / (3u * sizeof(int32_t))) purr_out_of_memory();
    return purr_alloc((size_t)count * 3u * sizeof(int32_t));
}

void purr_par_begin(purr_par_loop *l, purr_grid *g, const purr_grid_shape *s, const uint32_t where, const int32_t block[3],
                    const int32_t offset[3])
{
    *l = (purr_par_loop){.grid = g, .shape = s, .where = where};
    if (!g->at || !purr_handle_in(g->at, where) || !purr_heap_of(where)) return; // Not a world's: nothing to go through
    // The grid's own heap from here on, which may be another run's than `where`'s (purr/heap.h, A heap in runs)
    l->where = purr_handle_where(g->at);
    const purr_heap *heap = purr_heap_of(l->where);
    const purr_grid_dir *d = dir_of(heap, *g);
    int64_t side[3];
    int32_t reach[3];
    uint64_t per_tile = 1; // Blocks in a tile, about
    for (uint32_t a = 0; a < 3; a++) {
        const bool axis = a < s->dims;
        const int32_t b = axis && block[a] > 0 ? block[a] : 1;
        // Blocks start at the offset plus any multiple of their size, so the
        // offset is as good as what's left of it by that size
        const int64_t o = axis ? offset[a] - floor_div(offset[a], b) * b : 0;
        l->block[a] = b;
        l->offset[a] = (int32_t)o;
        side[a] = (int64_t)1 << s->shift[a];
        reach[a] = block_reach((int32_t)side[a], b);
        per_tile *= (uint64_t)((side[a] + b - 1) / b);
        // Its range: its size, or along an open axis, what an int can say
        const bool open = axis && !d->size[a];
        const int64_t least = open ? INT32_MIN : 0;
        const int64_t most = open ? INT32_MAX : axis ? (int64_t)d->size[a] - 1 : 0;
        l->open |= open;
        l->first[a] = o - floor_div(o - least, b) * b;      // The first block wholly inside...
        l->last[a] = o + floor_div(most - (b - 1) - o, b) * b; // ...and the last
        if (l->first[a] > l->last[a]) {
            l->open = false;
            return;
        }
    }

    // Its tiles: every chunk place that sized blocks start in, or with an
    // open axis, the places of chunks the grid has and of those before them
    // whose blocks get into them
    const uint64_t around = sat_mul(sat_mul((uint64_t)reach[0] + 1u, (uint64_t)reach[1] + 1u), (uint64_t)reach[2] + 1u);
    uint32_t count = 0;
    if (!l->open) {
        int64_t first[3], last[3];
        uint64_t total = 1;
        for (uint32_t a = 0; a < 3; a++) {
            first[a] = floor_div(l->first[a], side[a]);
            last[a] = floor_div(l->last[a], side[a]);
            total *= (uint64_t)(last[a] - first[a] + 1);
            if (total > UINT32_MAX) purr_out_of_memory(); // More tiles than there's a count for
        }
        l->tiles = places_room(total);
        for (int64_t z = first[2]; z <= last[2]; z++) {
            for (int64_t y = first[1]; y <= last[1]; y++) {
                for (int64_t x = first[0]; x <= last[0]; x++) {
                    int32_t *t = &l->tiles[3u * count++];
                    t[0] = (int32_t)x;
                    t[1] = (int32_t)y;
                    t[2] = (int32_t)z;
                }
            }
        }
    } else {
        l->tiles = places_room(sat_add(sat_mul(d->records, around), 1u));
        for (uint32_t i = 0; i < d->records; i++) {
            const int32_t *c = purr_grid_records(d)[i].chunk;
            for (int32_t dz = 0; dz <= reach[2]; dz++) {
                for (int32_t dy = 0; dy <= reach[1]; dy++) {
                    for (int32_t dx = 0; dx <= reach[0]; dx++) {
                        const int64_t place[3] = {(int64_t)c[0] - dx, (int64_t)c[1] - dy, (int64_t)c[2] - dz};
                        bool starts = true; // Blocks within its range start there
                        for (uint32_t a = 0; a < 3 && starts; a++) {
                            int32_t origin;
                            starts = tile_blocks(l, a, place[a], &origin) > 0;
                        }
                        if (!starts) continue; // A place with blocks is one an int can say: it has cells
                        int32_t *t = &l->tiles[3u * count++];
                        for (uint32_t a = 0; a < 3; a++) t[a] = (int32_t)place[a];
                    }
                }
            }
        }
        count = order_places(l->tiles, count);
    }
    l->tasks = count;
    l->steps = per_tile * count;

    // The chunks its blocks can write in: each tile's, and those its reach
    // gets into, as far as the loop's last cells go
    l->chunk = places_room(sat_add(sat_mul(count, around), 1u));
    uint32_t chunks = 0;
    for (uint32_t i = 0; i < count; i++) {
        const int32_t *t = &l->tiles[3u * i];
        for (int32_t dz = 0; dz <= reach[2]; dz++) {
            for (int32_t dy = 0; dy <= reach[1]; dy++) {
                for (int32_t dx = 0; dx <= reach[0]; dx++) {
                    const int64_t place[3] = {(int64_t)t[0] + dx, (int64_t)t[1] + dy, (int64_t)t[2] + dz};
                    bool reached = true;
                    for (uint32_t a = 0; a < 3 && reached; a++) reached = place[a] * side[a] <= l->last[a] + l->block[a] - 1;
                    if (!reached) continue;
                    int32_t *c = &l->chunk[3u * chunks++];
                    for (uint32_t a = 0; a < 3; a++) c[a] = (int32_t)place[a];
                }
            }
        }
    }
    l->chunks = order_places(l->chunk, chunks);
    l->buffers = purr_alloc_zeroed((size_t)l->chunks + 1u, sizeof(uint8_t *));
}

bool purr_par_tile(const purr_par_loop *l, const uint32_t task, int32_t origin[3], int32_t from[3], int32_t to[3])
{
    const int32_t *t = &l->tiles[3u * task];
    for (uint32_t a = 0; a < 3; a++) {
        from[a] = 0;
        to[a] = tile_blocks(l, a, t[a], &origin[a]);
    }
    if (!l->open) return false;
    const purr_grid_dir *d = dir_of(purr_heap_of(l->where), *l->grid);
    return !purr_grid_find(d, t[0], t[1], t[2]);
}

bool purr_par_live(const purr_par_loop *l, const int32_t x, const int32_t y, const int32_t z)
{
    const purr_grid_shape *s = l->shape;
    const purr_grid_dir *d = dir_of(purr_heap_of(l->where), *l->grid);
    const int32_t at[3] = {x, y, z};
    int32_t first[3], last[3];
    for (uint32_t a = 0; a < 3; a++) {
        first[a] = at[a] >> s->shift[a];
        last[a] = (int32_t)(((int64_t)at[a] + l->block[a] - 1) >> s->shift[a]);
    }
    for (int32_t cz = first[2]; cz <= last[2]; cz++) {
        for (int32_t cy = first[1]; cy <= last[1]; cy++) {
            for (int32_t cx = first[0]; cx <= last[0]; cx++) {
                if (purr_grid_find(d, cx, cy, cz)) return true;
            }
        }
    }
    return false;
}

// The chunk at (cx, cy, cz) as it is, or NULL for none.
static const uint8_t *chunk_now(const purr_par_loop *l, const int32_t cx, const int32_t cy, const int32_t cz)
{
    const purr_heap *heap = purr_heap_of(l->where);
    const purr_grid_dir *d = dir_of(heap, *l->grid);
    if (!d->records) return NULL;
    const uint32_t i = purr_grid_find(d, cx, cy, cz);
    return i ? purr_grid_chunk_at(heap, purr_grid_records(d)[i - 1u].block) : NULL;
}

// Buffers for parallel loops' chunks, kept for the next loop rather than
// freed, as allocating and freeing a block this size takes about as long as a
// step through all its cells. A loop's tasks take one for each chunk they
// write in, on any thread, and its end gives them back.
#define POOL_SIZES 8          // Chunk sizes it keeps buffers of
#define POOL_MOST (32u << 20) // Bytes it keeps, at most

typedef struct pooled {
    struct pooled *next;
} pooled;

static struct {
    uint32_t bytes; // 0 for a size not taken yet
    pooled *first;
} pools[POOL_SIZES];
static uint32_t pool_kept; // Bytes
static uint32_t pool_lock;

// The pool's lock: held for a few instructions, so waiting spins (as the web's
// main thread has to).
static void pool_enter(void)
{
    while (__atomic_exchange_n(&pool_lock, 1u, __ATOMIC_ACQUIRE)) {
    }
}

static void pool_leave(void)
{
    __atomic_store_n(&pool_lock, 0u, __ATOMIC_RELEASE);
}

static uint8_t *pool_take(const uint32_t bytes)
{
    pooled *got = NULL;
    pool_enter();
    for (uint32_t i = 0; i < POOL_SIZES && !got; i++) {
        if (pools[i].bytes != bytes || !pools[i].first) continue;
        got = pools[i].first;
        pools[i].first = got->next;
        pool_kept -= bytes;
    }
    pool_leave();
    if (!got) return purr_alloc(bytes);
    purr_memory_sync(); // Given back by another thread, maybe
    return (uint8_t *)got;
}

static void pool_give(uint8_t *buffer, const uint32_t bytes)
{
    bool kept = false;
    pool_enter();
    for (uint32_t i = 0; i < POOL_SIZES && !kept && pool_kept + bytes <= POOL_MOST; i++) {
        if (pools[i].bytes && pools[i].bytes != bytes) continue;
        pools[i].bytes = bytes;
        ((pooled *)(void *)buffer)->next = pools[i].first;
        pools[i].first = (pooled *)(void *)buffer;
        pool_kept += bytes;
        kept = true;
    }
    pool_leave();
    if (!kept) free(buffer);
}

// The buffer of a chunk, as purr_par_buffer, or with `whole` uninitialized,
// for a task that writes every byte of it before it's read: one whose own
// cells are the whole chunk, which no other task's are then.
static uint8_t *buffer_for(purr_par_loop *l, const int32_t cx, const int32_t cy, const int32_t cz, const bool whole)
{
    // Where it is among the chunks the loop's blocks can write in, which is
    // every chunk its steps write in
    const int32_t place[3] = {cx, cy, cz};
    uint32_t low = 0, high = l->chunks;
    while (low + 1u < high) {
        const uint32_t middle = (low + high) / 2u;
        if (compare_places(&l->chunk[3u * middle], place) <= 0) low = middle;
        else high = middle;
    }
    uint8_t *made = __atomic_load_n(&l->buffers[low], __ATOMIC_ACQUIRE);
    if (made) {
        purr_memory_sync(); // Made on another thread, maybe
        return made;
    }
    const uint32_t bytes = purr_grid_chunk_bytes(l->shape);
    uint8_t *buffer = pool_take(bytes);
    const uint8_t *now = whole ? NULL : chunk_now(l, cx, cy, cz);
    if (now) memcpy(buffer, now, bytes);
    else if (!whole) memset(buffer, 0, bytes);
    if (__atomic_compare_exchange_n(&l->buffers[low], &made, buffer, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
        return buffer;
    }
    pool_give(buffer, bytes); // Another task's got there first: `made` is that one
    purr_memory_sync();
    return made;
}

uint8_t *purr_par_buffer(purr_par_loop *l, const int32_t cx, const int32_t cy, const int32_t cz)
{
    return buffer_for(l, cx, cy, cz, false);
}

// The chunks a window takes in, each looked up once: a few around a tile, or
// one at a time for a window too big for that.
#define WINDOW_CHUNKS 27

typedef struct window_chunks {
    int32_t first[3]; // The first chunk, in chunks
    int32_t count[3]; // Chunks along each axis
    bool listed;      // count fits in `cells`: each looked up already
    const uint8_t *cells[WINDOW_CHUNKS]; // By z, then y, then x; NULL where the grid has none
} window_chunks;

static void window_chunks_find(const purr_par_loop *l, window_chunks *w, const int32_t lo[3], const uint32_t extent[3])
{
    const purr_grid_shape *s = l->shape;
    uint64_t total = 1;
    bool wraps = false; // A window past the ints' edge has cells from both ends of them: each chunk is looked up as it comes
    for (uint32_t a = 0; a < 3; a++) {
        const int64_t hi = (int64_t)lo[a] + extent[a] - 1;
        wraps |= hi > INT32_MAX;
        w->first[a] = lo[a] >> s->shift[a];
        w->count[a] = wraps ? 1 : (int32_t)(hi >> s->shift[a]) - w->first[a] + 1;
        total = sat_mul(total, (uint64_t)w->count[a]); // Three axes of 2^28 chunks pass 64 bits
    }
    w->listed = !wraps && total <= WINDOW_CHUNKS;
    for (int32_t i = 0; w->listed && i < (int32_t)total; i++) {
        const int32_t cx = w->first[0] + i % w->count[0];
        const int32_t cy = w->first[1] + i / w->count[0] % w->count[1];
        const int32_t cz = w->first[2] + i / (w->count[0] * w->count[1]);
        w->cells[i] = chunk_now(l, cx, cy, cz);
    }
}

static const uint8_t *window_chunk(const purr_par_loop *l, const window_chunks *w, const int32_t cx, const int32_t cy,
                                   const int32_t cz)
{
    if (!w->listed) return chunk_now(l, cx, cy, cz);
    return w->cells[((cz - w->first[2]) * w->count[1] + (cy - w->first[1])) * w->count[0] + (cx - w->first[0])];
}

// memcpy and memset for the runs of a window's rows, a chunk's row or less,
// which a call to them costs more than: moves of a fixed size, the last of
// which overlaps the one before as it needs. A window takes a call or two a
// row, many thousands a tick.
#define INLINE_RUN 256u

static void copy_cells(uint8_t *to, const uint8_t *from, const size_t bytes)
{
    if (bytes > INLINE_RUN) {
        memcpy(to, from, bytes);
    } else if (bytes >= 16u) {
        size_t i = 0;
        for (; i + 16u <= bytes; i += 16u) memcpy(to + i, from + i, 16u);
        if (i < bytes) memcpy(to + bytes - 16u, from + bytes - 16u, 16u);
    } else if (bytes >= 8u) {
        memcpy(to, from, 8u);
        memcpy(to + bytes - 8u, from + bytes - 8u, 8u);
    } else if (bytes >= 4u) {
        memcpy(to, from, 4u);
        memcpy(to + bytes - 4u, from + bytes - 4u, 4u);
    } else if (bytes >= 2u) {
        memcpy(to, from, 2u);
        memcpy(to + bytes - 2u, from + bytes - 2u, 2u);
    } else if (bytes) {
        *to = *from;
    }
}

static void zero_cells(uint8_t *to, const size_t bytes)
{
    static const uint8_t zeros[16];
    if (bytes > INLINE_RUN) {
        memset(to, 0, bytes);
    } else if (bytes > 16u) {
        size_t i = 0;
        for (; i + 16u <= bytes; i += 16u) memcpy(to + i, zeros, 16u);
        if (i < bytes) memcpy(to + bytes - 16u, zeros, 16u);
    } else {
        copy_cells(to, zeros, bytes);
    }
}

// Whether two runs of a window's rows are the same, as purr_same_bytes says,
// 16 bytes at a time for the short ones, as for copy_cells.
static bool same_cells(const uint8_t *a, const uint8_t *b, const size_t bytes)
{
    if (bytes > INLINE_RUN || bytes < 16u) return purr_same_bytes(a, b, bytes);
    size_t i = 0;
    for (; i + 16u <= bytes; i += 16u) {
        if (memcmp(a + i, b + i, 16u) != 0) return false;
    }
    return i == bytes || memcmp(a + bytes - 16u, b + bytes - 16u, 16u) == 0;
}

// A window row's runs within the grid, which are the same for every row of a
// window that doesn't go past the last int: a run a chunk's cells along x (or
// fewer), where it goes in the window's row, and where it starts in its
// chunk's row, so a row is a few lookups and copies.
#define ROW_RUNS 16

typedef struct row_run {
    size_t to, bytes; // In the window's row
    uint32_t from;    // Where it starts in a row of its chunk (purr_grid_place's x part)
    int32_t cx;       // Its chunk's x
} row_run;

// The place `steps` past `from`, in 32 bits: past the last int it's the first
// again, as a step's own `at + 1` is.
static int32_t place_past(const int32_t from, const uint32_t steps)
{
    return (int32_t)((uint32_t)from + steps);
}

void purr_par_window(const purr_par_loop *l, const int32_t lo[3], const uint32_t extent[3], void *cells)
{
    const purr_grid_shape *s = l->shape;
    const purr_grid_dir *d = dir_of(purr_heap_of(l->where), *l->grid);
    const size_t cell = s->cell;
    const size_t row = (size_t)extent[0] * cell;
    const int64_t x_last = (int64_t)lo[0] + extent[0] - 1; // Past the last int for a row that wraps
    const bool wraps = x_last > INT32_MAX;
    uint8_t *out = cells;
    window_chunks cache;
    window_chunks_find(l, &cache, lo, extent);
    // The cells of a row within the grid's size, from x0 to x1 (nothing for
    // x0 > x1), zero around them, and the runs they take, chunk by chunk
    int64_t x0 = lo[0], x1 = x_last;
    if (d->size[0]) {
        if (x0 < 0) x0 = 0;
        if (x1 > (int64_t)d->size[0] - 1) x1 = (int64_t)d->size[0] - 1;
    }
    row_run runs[ROW_RUNS];
    uint32_t run_count = 0;
    bool planned = !wraps && x0 <= x1;
    for (int64_t x = x0; planned && x <= x1;) {
        if (run_count == ROW_RUNS) {
            planned = false;
            break;
        }
        const int32_t cx = (int32_t)(x >> s->shift[0]);
        const int64_t last = ((int64_t)cx + 1) * ((int64_t)1 << s->shift[0]) - 1;
        const int64_t end = last < x1 ? last : x1;
        runs[run_count++] = (row_run){(size_t)(x - lo[0]) * cell, (size_t)(end - x + 1) * cell,
                                      purr_grid_place(s, (int32_t)x, 0, 0), cx};
        x = end + 1;
    }
    for (uint32_t k = 0; k < extent[2]; k++) {
        const int32_t z = place_past(lo[2], k);
        for (uint32_t j = 0; j < extent[1]; j++, out += row) {
            const int32_t y = place_past(lo[1], j);
            const bool inside = (!d->size[1] || (y >= 0 && y < d->size[1])) && (!d->size[2] || (z >= 0 && z < d->size[2]));
            if (!inside || !d->records) {
                zero_cells(out, row);
                continue;
            }
            if (!wraps) {
                if (x0 > x1) {
                    zero_cells(out, row);
                    continue;
                }
                if (x0 > lo[0]) zero_cells(out, (size_t)(x0 - lo[0]) * cell);
                if (x1 < x_last) zero_cells(out + (size_t)(x1 + 1 - lo[0]) * cell, (size_t)(x_last - x1) * cell);
                if (planned) { // Where the row is in its chunks, then each run from its chunk
                    const uint32_t across = purr_grid_place(s, 0, y, z);
                    const int32_t cy = y >> s->shift[1], cz = z >> s->shift[2];
                    for (uint32_t r = 0; r < run_count; r++) {
                        const uint8_t *chunk = window_chunk(l, &cache, runs[r].cx, cy, cz);
                        if (chunk) copy_cells(out + runs[r].to, chunk + runs[r].from + across, runs[r].bytes);
                        else zero_cells(out + runs[r].to, runs[r].bytes);
                    }
                    continue;
                }
                for (int64_t x = x0; x <= x1;) { // Chunk by chunk
                    const int32_t cx = (int32_t)(x >> s->shift[0]);
                    const int64_t last = ((int64_t)cx + 1) * ((int64_t)1 << s->shift[0]) - 1;
                    const int64_t end = last < x1 ? last : x1;
                    const size_t bytes = (size_t)(end - x + 1) * cell;
                    uint8_t *to = out + (size_t)(x - lo[0]) * cell;
                    const uint8_t *chunk = window_chunk(l, &cache, cx, y >> s->shift[1], z >> s->shift[2]);
                    if (chunk) copy_cells(to, chunk + purr_grid_place(s, (int32_t)x, y, z), bytes);
                    else zero_cells(to, bytes);
                    x = end + 1;
                }
                continue;
            }
            // A row that goes past the last int and on from the first: in
            // runs, each as far as a chunk goes, which is no further than
            // the ints do, and as far as the grid's size does
            for (uint32_t i = 0; i < extent[0];) {
                const int64_t x = place_past(lo[0], i);
                const int64_t chunk_end = ((x >> s->shift[0]) + 1) * ((int64_t)1 << s->shift[0]); // Past its last cell
                int64_t run = (int64_t)extent[0] - i;
                if (run > chunk_end - x) run = chunk_end - x;
                bool outside = false; // The grid's size, where it has one: zero around it
                if (d->size[0] && x < 0) {
                    outside = true;
                    if (run > -x) run = -x;
                } else if (d->size[0] && x >= d->size[0]) {
                    outside = true;
                } else if (d->size[0] && run > d->size[0] - x) {
                    run = d->size[0] - x;
                }
                uint8_t *to = out + (size_t)i * cell;
                const size_t bytes = (size_t)run * cell;
                const uint8_t *chunk = outside ? NULL : window_chunk(l, &cache, (int32_t)(x >> s->shift[0]), y >> s->shift[1],
                                                                     z >> s->shift[2]);
                if (chunk) copy_cells(to, chunk + purr_grid_place(s, (int32_t)x, y, z), bytes);
                else zero_cells(to, bytes);
                i += (uint32_t)run;
            }
        }
    }
}

void purr_par_window_put(purr_par_loop *l, const int32_t lo[3], const uint32_t extent[3], const int32_t from[3],
                         const int32_t to[3], const void *cells, const void *was)
{
    const purr_grid_shape *s = l->shape;
    const size_t cell = s->cell;
    const size_t width = extent[0], height = extent[1];
    const uint8_t *now = cells, *before = was;
    purr_par_cache cache = {{0, 0, 0}, NULL};
    // A task whose own cells are a whole chunk, as with blocks of a cell: if
    // any row changed, its buffer is made from the window alone, every row of
    // it, as those that didn't change are the chunk's as it is
    bool whole = true;
    for (uint32_t a = 0; a < 3; a++) {
        const int64_t side = (int64_t)1 << s->shift[a];
        whole &= ((uint32_t)from[a] & (uint32_t)(side - 1)) == 0 && (int64_t)to[a] - from[a] == side - 1;
    }
    if (whole) {
        const size_t bytes = ((size_t)1 << s->shift[0]) * cell;
        bool changed = false;
        for (int64_t z = from[2]; z <= to[2] && !changed; z++) {
            for (int64_t y = from[1]; y <= to[1] && !changed; y++) {
                const size_t row = ((size_t)((uint32_t)z - (uint32_t)lo[2]) * height + (size_t)((uint32_t)y - (uint32_t)lo[1])) * width;
                const size_t at = (row + (size_t)((uint32_t)from[0] - (uint32_t)lo[0])) * cell;
                changed = !same_cells(now + at, before + at, bytes);
            }
        }
        if (!changed) return;
        uint8_t *buffer = buffer_for(l, from[0] >> s->shift[0], from[1] >> s->shift[1], from[2] >> s->shift[2], true);
        for (int64_t z = from[2]; z <= to[2]; z++) {
            for (int64_t y = from[1]; y <= to[1]; y++) {
                const size_t row = ((size_t)((uint32_t)z - (uint32_t)lo[2]) * height + (size_t)((uint32_t)y - (uint32_t)lo[1])) * width;
                const size_t at = (row + (size_t)((uint32_t)from[0] - (uint32_t)lo[0])) * cell;
                copy_cells(buffer + purr_grid_place(s, from[0], (int32_t)y, (int32_t)z), now + at, bytes);
            }
        }
        return;
    }
    // The task's own cells are cells: none of their places is past an int.
    // Where each is in the window is how far it is from `lo`, which may be
    // from the ints' other end, so in 32 bits that wrap.
    for (int64_t z = from[2]; z <= to[2]; z++) {
        for (int64_t y = from[1]; y <= to[1]; y++) {
            const size_t row = ((size_t)((uint32_t)z - (uint32_t)lo[2]) * height + (size_t)((uint32_t)y - (uint32_t)lo[1])) * width;
            for (int64_t x = from[0]; x <= to[0];) { // Chunk by chunk
                const int64_t last = ((x >> s->shift[0]) + 1) * ((int64_t)1 << s->shift[0]) - 1;
                const int64_t end = last < to[0] ? last : to[0];
                const size_t at = (row + (size_t)((uint32_t)x - (uint32_t)lo[0])) * cell, bytes = (size_t)(end - x + 1) * cell;
                if (!same_cells(now + at, before + at, bytes)) {
                    copy_cells(purr_par_cell(l, &cache, (int32_t)x, (int32_t)y, (int32_t)z), now + at, bytes);
                }
                x = end + 1;
            }
        }
    }
}

void purr_par_end(purr_par_loop *l)
{
    purr_memory_sync(); // What the steps made on other threads
    const purr_grid_shape *s = l->shape;
    purr_heap *heap = l->buffers ? purr_heap_of(l->where) : NULL;
    for (uint32_t i = 0; i < l->chunks && l->buffers; i++) {
        uint8_t *buffer = l->buffers[i];
        if (!buffer) continue;
        const uint32_t bytes = purr_grid_chunk_bytes(s);
        const int32_t *c = &l->chunk[3u * i];
        const uint8_t *now = chunk_now(l, c[0], c[1], c[2]);
        bool same = now && purr_same_bytes(now, buffer, bytes);
        if (!now) { // Nothing there before: only a chunk if something isn't zero
            same = true;
            for (uint32_t k = 0; k < bytes && same; k++) same = buffer[k] == 0;
        }
        if (!same) {
            const purr_grid_dir *d = dir_of(heap, *l->grid);
            const uint32_t found = d->records ? purr_grid_find(d, c[0], c[1], c[2]) : 0u;
            if (s->holds) s->holds(buffer, chunk_cells_count(s), true, l->where);
            if (found) {
                uint8_t *cells = (uint8_t *)purr_heap_write(heap, purr_grid_records(d)[found - 1u].block);
                if (s->holds) s->holds(cells, chunk_cells_count(s), false, l->where);
                memcpy(cells, buffer, bytes);
            } else { // Made where this thread makes blocks: the grid may move there whole first
                heap = grid_home(l->grid, s);
                l->where = purr_handle_where(l->grid->at);
                add_chunk(l->grid, heap, c[0], c[1], c[2], buffer, s);
            }
        }
        pool_give(buffer, bytes);
    }
    free(l->buffers);
    free(l->chunk);
    free(l->tiles);
    l->buffers = NULL;
    l->chunk = NULL;
    l->tiles = NULL;
}

// ---------------------------------------------------------------------------
// Loops over rows that write grids at a cell each row works out (see purr/grid.h)

// A chunk's cells in its buffer, past its place in the chain
#define SCATTER_HEAD ((uint32_t)((sizeof(purr_grid_scatter_chunk) + 63u) & ~(size_t)63u))
#define SCATTER_NEVER UINT64_MAX // No write has made the chunk yet

static uint8_t *scatter_cells(purr_grid_scatter_chunk *c)
{
    return (uint8_t *)c + SCATTER_HEAD;
}

bool purr_grid_scatter_begin(purr_grid_scatter_table *t, purr_grid *g, const purr_grid_shape *s, const uint32_t where)
{
    *t = (purr_grid_scatter_table){.grid = g, .shape = s, .where = where};
    if (!purr_heap_of(where) || (g->at && !purr_handle_in(g->at, where))) return false;
    if (g->at) {
        t->heap = purr_heap_of(purr_handle_where(g->at));
        t->dir = dir_of(t->heap, *g);
    }
    t->chains = purr_scratch_memory(PURR_GRID_SCATTER_CHAINS * sizeof *t->chains);
    memset(t->chains, 0, PURR_GRID_SCATTER_CHAINS * sizeof *t->chains);
    return true;
}

static purr_grid_scatter_chunk **scatter_chain(const purr_grid_scatter_table *t, const int32_t c[3])
{
    return &t->chains[purr_grid_hash(c[0], c[1], c[2]) & (PURR_GRID_SCATTER_CHAINS - 1u)];
}

// The buffer of the chunk at `c` among those from `from` up to `end` in its chain, or NULL
static purr_grid_scatter_chunk *scatter_find(purr_grid_scatter_chunk *from, const purr_grid_scatter_chunk *end, const int32_t c[3])
{
    for (; from != end; from = from->next) {
        if (from->chunk[0] == c[0] && from->chunk[1] == c[1] && from->chunk[2] == c[2]) return from;
    }
    return NULL;
}

// The chunk at `c` as the loop found it, or NULL for none
static const uint8_t *scatter_was(const purr_grid_scatter_table *t, const int32_t c[3])
{
    const uint32_t i = t->dir && t->dir->records ? purr_grid_find(t->dir, c[0], c[1], c[2]) : 0u;
    return i ? purr_grid_chunk_at(t->heap, purr_grid_records(t->dir)[i - 1u].block) : NULL;
}

const void *purr_grid_scatter_peek_slow(purr_grid_scatter_cache *cache, const purr_grid_scatter_table *t, const int32_t x,
                                        const int32_t y, const int32_t z)
{
    const purr_grid_shape *s = t->shape;
    const int32_t c[3] = {x >> s->shift[0], y >> s->shift[1], z >> s->shift[2]};
    purr_grid_scatter_chunk *made = scatter_find(__atomic_load_n(scatter_chain(t, c), __ATOMIC_ACQUIRE), NULL, c);
    if (made) purr_memory_sync(); // On another thread, maybe
    // (Its buffer isn't this share's to write in until a write has said it makes the chunk: poke_slow. And where another
    // share makes one meanwhile, this one's cells of the chunk are still as the loop found them)
    const uint8_t *cells = made ? scatter_cells(made) : scatter_was(t, c);
    *purr_grid_scatter_at(cache, c[0], c[1], c[2]) = (purr_grid_scatter_held){{c[0], c[1], c[2]}, true, cells, NULL};
    return cells ? cells + purr_grid_place(s, x, y, z) : NULL;
}

void *purr_grid_scatter_poke_slow(purr_grid_scatter_cache *cache, const purr_grid_scatter_table *t, const int32_t x, const int32_t y,
                                  const int32_t z, const bool make, const uint64_t write)
{
    const purr_grid_shape *s = t->shape;
    const int32_t c[3] = {x >> s->shift[0], y >> s->shift[1], z >> s->shift[2]};
    purr_grid_scatter_chunk **chain = scatter_chain(t, c);
    purr_grid_scatter_chunk *head = __atomic_load_n(chain, __ATOMIC_ACQUIRE);
    purr_grid_scatter_chunk *made = scatter_find(head, NULL, c);
    if (!made) {
        const uint8_t *was = scatter_was(t, c);
        if (!was && !make) return NULL;
        const uint32_t bytes = purr_grid_chunk_bytes(s);
        purr_grid_scatter_chunk *mine = (purr_grid_scatter_chunk *)(void *)pool_take(SCATTER_HEAD + bytes);
        *mine = (purr_grid_scatter_chunk){.chunk = {c[0], c[1], c[2]}, .there = was != NULL, .first = SCATTER_NEVER};
        if (was) memcpy(scatter_cells(mine), was, bytes);
        else memset(scatter_cells(mine), 0, bytes);
        while (!made) {
            mine->next = head;
            if (__atomic_compare_exchange_n(chain, &head, mine, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) made = mine;
            else made = scatter_find(head, mine->next, c); // Another share's got there first, with this chunk or another
        }
        if (made != mine) pool_give((uint8_t *)mine, SCATTER_HEAD + bytes);
    }
    purr_memory_sync(); // On another thread, maybe
    if (!made->there) {
        if (make) {
            uint64_t first = __atomic_load_n(&made->first, __ATOMIC_RELAXED);
            while (write < first && !__atomic_compare_exchange_n(&made->first, &first, write, true, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {
            }
        } else {
            return scatter_cells(made) + purr_grid_place(s, x, y, z); // Not held: a write to come may be the first that makes it
        }
    }
    uint8_t *cells = scatter_cells(made);
    *purr_grid_scatter_at(cache, c[0], c[1], c[2]) = (purr_grid_scatter_held){{c[0], c[1], c[2]}, true, cells, cells};
    return cells + purr_grid_place(s, x, y, z);
}

// A chunk to make, and once it is, the block it's in
typedef struct scatter_new {
    purr_grid_scatter_table *table;
    purr_grid_scatter_chunk *chunk;
    purr_heap *heap;
    uint64_t block;
    uint8_t *to;
} scatter_new;

static int compare_first(const void *a, const void *b)
{
    const uint64_t p = ((const scatter_new *)a)->chunk->first, q = ((const scatter_new *)b)->chunk->first;
    return p < q ? -1 : p > q;
}

#define SCATTER_COPIES 16u // Chunks a task copies

typedef struct scatter_copies {
    const scatter_new *made;
    uint32_t count;
} scatter_copies;

static void copy_chunks(void *context, const uint32_t task)
{
    const scatter_copies *c = context;
    const uint32_t from = task * SCATTER_COPIES, to = c->count - from > SCATTER_COPIES ? from + SCATTER_COPIES : c->count;
    for (uint32_t i = from; i < to; i++) {
        memcpy(c->made[i].to, scatter_cells(c->made[i].chunk), purr_grid_chunk_bytes(c->made[i].table->shape));
    }
}

void purr_grid_scatter_commit(purr_grid_scatter_table *tables, const uint32_t count)
{
    purr_memory_sync(); // What the shares made on other threads
    uint32_t news = 0;
    uint64_t bytes = 0;
    for (uint32_t i = 0; i < count; i++) {
        purr_grid_scatter_table *t = &tables[i];
        for (uint32_t k = 0; k < PURR_GRID_SCATTER_CHAINS; k++) {
            for (purr_grid_scatter_chunk *c = t->chains[k]; c; c = c->next) {
                if (c->there) { // Where it was: writing in it moves nothing
                    purr_heap *heap = grid_home(t->grid, t->shape);
                    const purr_grid_dir *d = dir_of(heap, *t->grid);
                    const uint64_t block = purr_grid_records(d)[purr_grid_find(d, c->chunk[0], c->chunk[1], c->chunk[2]) - 1u].block;
                    const uint32_t size = purr_grid_chunk_bytes(t->shape);
                    if (!purr_same_bytes(purr_grid_chunk_at(heap, block), scatter_cells(c), size)) {
                        memcpy(purr_heap_write(heap, block), scatter_cells(c), size);
                    }
                } else if (c->first != SCATTER_NEVER) {
                    news++;
                    bytes += purr_grid_chunk_bytes(t->shape);
                }
            }
        }
    }
    if (news) {
        scatter_new *made = purr_scratch_memory(news * sizeof *made);
        uint32_t n = 0;
        for (uint32_t i = 0; i < count; i++) {
            for (uint32_t k = 0; k < PURR_GRID_SCATTER_CHAINS; k++) {
                for (purr_grid_scatter_chunk *c = tables[i].chains[k]; c; c = c->next) {
                    if (!c->there && c->first != SCATTER_NEVER) made[n++] = (scatter_new){.table = &tables[i], .chunk = c};
                }
            }
        }
        qsort(made, news, sizeof *made, compare_first);
        for (uint32_t i = 0; i < news; i++) { // As purr_grid_poke_slow makes one
            purr_grid *g = made[i].table->grid;
            const purr_grid_shape *s = made[i].table->shape;
            const int32_t *c = made[i].chunk->chunk;
            if (!g->at) {
                const int32_t open[3] = {0, 0, 0};
                g->at = purr_handle_of(made[i].table->where, new_dir(purr_heap_of(made[i].table->where), open, s));
            }
            made[i].heap = grid_home(g, s);
            made[i].block = chunk_block(g, made[i].heap, c[0], c[1], c[2], s, true);
        }
        for (uint32_t i = 0; i < news; i++) made[i].to = (uint8_t *)purr_heap_write(made[i].heap, made[i].block);
        scatter_copies copies = {made, news};
        purr_parallel_for((news + SCATTER_COPIES - 1u) / SCATTER_COPIES, copy_chunks, &copies, bytes / 2u);
    }
    for (uint32_t i = 0; i < count; i++) {
        for (uint32_t k = 0; k < PURR_GRID_SCATTER_CHAINS; k++) {
            for (purr_grid_scatter_chunk *c = tables[i].chains[k], *next; c; c = next) {
                next = c->next;
                pool_give((uint8_t *)c, SCATTER_HEAD + purr_grid_chunk_bytes(tables[i].shape));
            }
        }
    }
}

void purr_scatter_buckets_begin(purr_scatter_buckets *b, const uint32_t total, const uint32_t tasks)
{
    b->total = total;
    b->tasks = tasks;
    b->counts = purr_scratch_memory((size_t)tasks * PURR_GRID_SCATTER_SHARES * sizeof *b->counts);
    memset(b->counts, 0, (size_t)tasks * PURR_GRID_SCATTER_SHARES * sizeof *b->counts);
    b->raw = purr_scratch_memory((size_t)total * sizeof *b->raw);
    b->sorted = purr_scratch_memory((size_t)total * sizeof *b->sorted);
}

// A task's rows, each to the next place of its share that's the task's
static void sort_rows(void *context, const uint32_t task)
{
    purr_scatter_buckets *b = context;
    const uint32_t each = (b->total + b->tasks - 1u) / b->tasks;
    const uint32_t from = task * each, to = from + each < b->total ? from + each : b->total;
    uint32_t *next = &b->counts[task * PURR_GRID_SCATTER_SHARES];
    for (uint32_t i = from; i < to; i++) {
        if (b->raw[i].bucket != UINT32_MAX) b->sorted[next[b->raw[i].bucket]++] = b->raw[i];
    }
}

void purr_scatter_buckets_sort(purr_scatter_buckets *b)
{
    uint32_t sum = 0;
    for (uint32_t share = 0; share < PURR_GRID_SCATTER_SHARES; share++) {
        b->bucket_start[share] = sum;
        for (uint32_t task = 0; task < b->tasks; task++) {
            uint32_t *here = &b->counts[task * PURR_GRID_SCATTER_SHARES + share];
            const uint32_t rows = *here;
            *here = sum;
            sum += rows;
        }
    }
    b->bucket_start[PURR_GRID_SCATTER_SHARES] = sum;
    purr_parallel_for(b->tasks, sort_rows, b, (uint64_t)b->total * 20u);
}

// ---------------------------------------------------------------------------
// In order, a row at a time

// The cells of chunk place `c` along axis `a`, within the grid's size there:
// false when there are none.
static bool cells_along(const purr_grid_rows *r, const uint32_t a, const int32_t c, int64_t *from, int64_t *to)
{
    // 64 bits wide: past the cells of the last chunk an int can say is one more than an int holds
    *from = (int64_t)c * r->side[a];
    *to = *from + r->side[a];
    if (r->size[a]) {
        if (*from < 0) *from = 0;
        if (*to > r->size[a]) *to = r->size[a];
    }
    return *from < *to;
}

// Past the chunks from `i` on that share its place on axes `a` and up.
static uint32_t same_until(const purr_grid_rows *r, const uint32_t i, const uint32_t a)
{
    uint32_t k = i + 1u;
    while (k < r->count && memcmp(&r->chunk[3u * k + a], &r->chunk[3u * i + a], (3u - a) * sizeof(int32_t)) == 0) k++;
    return k;
}

// The first row of chunks from `i` on in the current layer that has cells
// within the size, from its first row of cells. False when there's none.
static bool enter_row(purr_grid_rows *r, uint32_t i)
{
    for (; i < r->layer_end; i = r->row_end) {
        r->row = i;
        r->row_end = same_until(r, i, 1);
        r->next = i;
        if (cells_along(r, 1, r->chunk[3u * i + 1u], &r->y, &r->y_end)) return true;
    }
    return false;
}

// The first layer of chunks from `i` on that has cells within the size, from
// its first row. False when there's none.
static bool enter_layer(purr_grid_rows *r, uint32_t i)
{
    for (; i < r->count; i = r->layer_end) {
        r->layer = i;
        r->layer_end = same_until(r, i, 2);
        if (cells_along(r, 2, r->chunk[3u * i + 2u], &r->z, &r->z_end) && enter_row(r, i)) return true;
    }
    return false;
}

void purr_grid_rows_begin(purr_grid_rows *r, const purr_grid g, const purr_grid_shape *s)
{
    *r = (purr_grid_rows){.done = true};
    const purr_grid_dir *d = purr_grid_dir_of(g); // A world's, the pack's (purr/pack.h) or code's own, in the scratch area
    if (!d) return;
    bool open = false;
    for (uint32_t a = 0; a < 3; a++) {
        r->size[a] = a < s->dims ? d->size[a] : 1;
        r->side[a] = (int32_t)(1u << s->shift[a]);
        open |= r->size[a] == 0;
    }
    if (!open) { // Every cell within its size
        r->y_end = r->size[1];
        r->z_end = r->size[2];
        r->done = false;
        return;
    }
    if (!d->records) return;
    int32_t *places = purr_scratch_memory((size_t)d->records * 3u * sizeof(int32_t));
    for (uint32_t i = 0; i < d->records; i++) memcpy(&places[3u * i], purr_grid_records(d)[i].chunk, 3 * sizeof(int32_t));
    r->count = order_places(places, d->records);
    r->chunk = places;
    r->done = !enter_layer(r, 0);
}

bool purr_grid_rows_next(purr_grid_rows *r, int64_t *x0, int64_t *x1, int32_t *y, int32_t *z)
{
    if (r->done) return false;
    if (!r->chunk) { // Sized: a row at a time, each whole
        if (r->y >= r->y_end) {
            r->y = 0;
            if (++r->z >= r->z_end || r->y_end == 0) {
                r->done = true;
                return false;
            }
        }
        *x0 = 0;
        *x1 = r->size[0];
        *y = (int32_t)r->y++;
        *z = (int32_t)r->z;
        return true;
    }
    for (;;) {
        if (r->next < r->row_end) { // Along the row: the chunks side by side from the next, as one run
            const uint32_t first = r->next++;
            while (r->next < r->row_end && (int64_t)r->chunk[3u * r->next] == (int64_t)r->chunk[3u * (r->next - 1u)] + 1) r->next++;
            int64_t from, to, unused;
            const bool starts = cells_along(r, 0, r->chunk[3u * first], &from, &unused);
            const bool ends = cells_along(r, 0, r->chunk[3u * (r->next - 1u)], &unused, &to);
            if (!starts || !ends || from >= to) continue;
            *x0 = from;
            *x1 = to;
            *y = (int32_t)r->y;
            *z = (int32_t)r->z;
            return true;
        }
        if (r->y + 1 < r->y_end) { // The next row of cells in these chunks
            r->y++;
            r->next = r->row;
            continue;
        }
        if (enter_row(r, r->row_end)) continue; // The next row of chunks in the layer
        if (r->z + 1 < r->z_end && enter_row(r, r->layer)) { // The layer's next z, from its first row of chunks
            r->z++;
            continue;
        }
        if (enter_layer(r, r->layer_end)) continue;
        r->done = true;
        return false;
    }
}

// ---------------------------------------------------------------------------
// Grids as bytes (see purr/grid.h): what ToBytes writes is a function of the
// cells alone, as FromBytes reads them, so the same cells are the same bytes
// on every machine, however the grid came to have them.

#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ != __ORDER_LITTLE_ENDIAN__
#error "A grid's bytes are its cells' as a little-endian machine keeps them"
#endif

#define BYTES_TAG 0x47u    // 'G'
#define BYTES_FORMAT 0x10u // Format 1, | dims

// A chunk's geometry in format 1: the one purrc gives a cell of these bytes (grid_shape in compiler/src/codegen.c).
static void format_shift(const uint32_t dims, const uint32_t cell, uint32_t shift[3])
{
    uint32_t k = 0; // 1 << k cells
    while (k < 12u && ((uint64_t)2u << k) * cell <= (1u << 14)) k++;
    shift[0] = dims == 3 ? (k + 2u) / 3u : (k + 1u) / 2u;
    shift[1] = dims == 3 ? (k + 1u) / 3u : k / 2u;
    shift[2] = dims == 3 ? k / 3u : 0u;
}

// Bytes being written: on the stack while they fit, then the heap's.
typedef struct bytes_out {
    uint8_t *data;
    size_t size, room;
    bool heap;
} bytes_out;

static void out_room(bytes_out *o, const size_t more)
{
    if (o->room - o->size >= more) return;
    if (more > (size_t)INT32_MAX - o->size) purr_memory_ran_out("a grid's bytes are more than a List<byte> holds", 0);
    size_t room = o->room * 2u;
    while (room - o->size < more) room *= 2u;
    if (room > (size_t)INT32_MAX) room = (size_t)INT32_MAX;
    uint8_t *grown = purr_alloc(room);
    memcpy(grown, o->data, o->size);
    if (o->heap) free(o->data);
    o->data = grown;
    o->room = room;
    o->heap = true;
}

static void out_varint(bytes_out *o, uint64_t v)
{
    out_room(o, 10u);
    do {
        const uint8_t low = (uint8_t)(v & 0x7Fu);
        v >>= 7;
        o->data[o->size++] = (uint8_t)(low | (v ? 0x80u : 0u));
    } while (v);
}

static uint64_t zigzag(const int64_t v)
{
    return ((uint64_t)v << 1) ^ (uint64_t)(v >> 63);
}

// Whether two cells of `cell` bytes are the same.
static inline bool same_cell(const uint8_t *a, const uint8_t *b, const uint32_t cell)
{
    switch (cell) {
    case 1: return *a == *b;
    case 2: { uint16_t x, y; memcpy(&x, a, 2); memcpy(&y, b, 2); return x == y; }
    case 4: { uint32_t x, y; memcpy(&x, a, 4); memcpy(&y, b, 4); return x == y; }
    case 8: { uint64_t x, y; memcpy(&x, a, 8); memcpy(&y, b, 8); return x == y; }
    default: return memcmp(a, b, cell) == 0;
    }
}

// A token's varint, of a chunk's at most 4,096 cells: two bytes at the most.
static inline uint8_t *put_token(uint8_t *at, const uint32_t t)
{
    if (t < 0x80u) {
        *at++ = (uint8_t)t;
        return at;
    }
    *at++ = (uint8_t)(t | 0x80u);
    *at++ = (uint8_t)(t >> 7);
    return at;
}

static inline uint8_t *put_literal(uint8_t *at, const uint8_t *cells, const uint32_t from, const uint32_t to, const uint32_t cell)
{
    if (from == to) return at;
    at = put_token(at, (to - from - 1u) << 1);
    memcpy(at, cells + (size_t)from * cell, (size_t)(to - from) * cell);
    return at + (size_t)(to - from) * cell;
}

// A chunk's `count` cells as tokens: runs of one cell (three or more of a byte,
// two or more of anything bigger, which then cost no more than the cells), the
// rest as they are. Room for the most they can take is made first: every cell,
// and a token for each of them.
static void out_cells(bytes_out *o, const uint8_t *cells, const uint32_t count, const uint32_t cell)
{
    out_room(o, (size_t)count * cell + 2u * (size_t)count);
    uint8_t *at = o->data + o->size;
    const uint32_t run_least = cell == 1u ? 3u : 2u;
    uint32_t literal = 0; // Where the cells not yet written start
    for (uint32_t i = 0; i < count;) {
        const uint8_t *first = cells + (size_t)i * cell;
        uint32_t run = 1;
        if (cell == 1u) {
            while (i + run < count && first[run] == *first) run++;
        } else {
            while (i + run < count && same_cell(first, first + (size_t)run * cell, cell)) run++;
        }
        if (run < run_least) {
            i += run;
            continue;
        }
        at = put_literal(at, cells, literal, i, cell);
        at = put_token(at, (run - 1u) << 1 | 1u);
        memcpy(at, first, cell);
        at += cell;
        i += run;
        literal = i;
    }
    at = put_literal(at, cells, literal, count, cell);
    o->size = (size_t)(at - o->data);
}

static bool all_zero(const uint8_t *p, const size_t bytes)
{
    size_t i = 0;
    for (; i + 8u <= bytes; i += 8u) {
        uint64_t v;
        memcpy(&v, p + i, 8u);
        if (v) return false;
    }
    for (; i < bytes; i++) {
        if (p[i]) return false;
    }
    return true;
}

// How many of a chunk's cells along each axis are inside the grid's size: all
// of them on an open axis. `chunk` is a place a sized axis has, so its first
// cell is 0 or past it.
static void inside_chunk(const purr_grid_shape *s, const int32_t size[3], const int32_t chunk[3], uint32_t in[3])
{
    for (uint32_t a = 0; a < 3; a++) {
        const int64_t side = (int64_t)1 << s->shift[a];
        if (a >= s->dims || !size[a]) {
            in[a] = (uint32_t)side;
            continue;
        }
        const int64_t left = (int64_t)size[a] - (int64_t)chunk[a] * side;
        in[a] = (uint32_t)(left < 0 ? 0 : left > side ? side : left);
    }
}

// Zeros where a chunk's cells are past the grid's size: writes there do nothing, so its cells there are zero.
static void clear_outside(uint8_t *cells, const purr_grid_shape *s, const uint32_t in[3])
{
    const uint32_t side[3] = {1u << s->shift[0], 1u << s->shift[1], 1u << s->shift[2]};
    if (in[0] == side[0] && in[1] == side[1] && in[2] == side[2]) return;
    const size_t row = (size_t)side[0] * s->cell;
    for (uint32_t z = 0; z < side[2]; z++) {
        for (uint32_t y = 0; y < side[1]; y++) {
            uint8_t *at = cells + ((size_t)z * side[1] + y) * row;
            if (z >= in[2] || y >= in[1]) memset(at, 0, row);
            else if (in[0] < side[0]) memset(at + (size_t)in[0] * s->cell, 0, (size_t)(side[0] - in[0]) * s->cell);
        }
    }
}

// Chunk places, 3 each, put in order (by z, then y, then x) by a merge sort of
// their indices: a grid from bytes has whatever places they chose, which some
// quicksorts take quadratic time over.
static void order_records(const purr_grid_record *records, uint32_t *index, const uint32_t count)
{
    uint32_t *temp = purr_alloc((size_t)count * sizeof *temp + 1u);
    uint32_t *src = index, *dst = temp;
    for (uint32_t width = 1; width < count; width *= 2u) {
        for (uint32_t lo = 0; lo < count; lo += 2u * width) {
            const uint32_t mid = lo + width < count ? lo + width : count;
            const uint32_t hi = mid + width < count ? mid + width : count;
            uint32_t i = lo, j = mid, k = lo;
            while (i < mid && j < hi) {
                const bool right = compare_places(records[src[j]].chunk, records[src[i]].chunk) < 0;
                dst[k++] = src[right ? j++ : i++];
            }
            while (i < mid) dst[k++] = src[i++];
            while (j < hi) dst[k++] = src[j++];
        }
        uint32_t *swap = src;
        src = dst;
        dst = swap;
    }
    if (src != index) memcpy(index, src, (size_t)count * sizeof *index);
    free(temp);
}

purr_list purr_grid_to_bytes(const purr_grid g, const purr_grid_shape *s, const purr_grid_repair_fn repair)
{
    uint8_t first[4096];
    bytes_out o = {first, 0, sizeof first, false};
    const purr_grid_dir *d = purr_grid_dir_of(g);
    int32_t size[3] = {0, 0, 0};
    for (uint32_t a = 0; a < s->dims && d; a++) size[a] = d->size[a];
    o.data[o.size++] = BYTES_TAG;
    o.data[o.size++] = (uint8_t)(BYTES_FORMAT | s->dims);
    out_varint(&o, s->cell);
    for (uint32_t a = 0; a < s->dims; a++) out_varint(&o, (uint32_t)size[a]);
    const uint32_t records = d ? d->records : 0u;
    // The count goes before the chunks, and is known once they're written: room for the most it can take
    const size_t count_at = o.size;
    out_room(&o, 5u);
    o.size += 5u;
    uint32_t kept = 0;
    if (records) {
        const purr_heap *heap = purr_heap_read(purr_handle_where(g.at)); // NULL: the scratch area's or the pack's
        const uint32_t chunk_bytes = purr_grid_chunk_bytes(s);
        const uint32_t cells = 1u << (s->shift[0] + s->shift[1] + s->shift[2]);
        uint32_t *index = purr_alloc((size_t)records * sizeof *index);
        for (uint32_t i = 0; i < records; i++) index[i] = i;
        order_records(purr_grid_records(d), index, records);
        uint8_t *buffer = purr_alloc(chunk_bytes);
        int64_t before[3] = {0, 0, 0};
        for (uint32_t i = 0; i < records; i++) {
            const purr_grid_record r = purr_grid_records(d)[index[i]];
            const uint8_t *chunk = purr_grid_chunk_at(heap, r.block);
            uint32_t in[3];
            inside_chunk(s, size, r.chunk, in);
            const bool whole = in[0] == 1u << s->shift[0] && in[1] == 1u << s->shift[1] && in[2] == 1u << s->shift[2];
            if (repair || !whole) { // As FromBytes would read it
                memcpy(buffer, chunk, chunk_bytes);
                if (repair) repair(buffer, cells);
                clear_outside(buffer, s, in);
                chunk = buffer;
            }
            if (all_zero(chunk, chunk_bytes)) continue;
            for (uint32_t a = 0; a < s->dims; a++) {
                out_varint(&o, zigzag((int64_t)r.chunk[a] - before[a]));
                before[a] = r.chunk[a];
            }
            out_cells(&o, chunk, cells, s->cell);
            kept++;
        }
        free(buffer);
        free(index);
    }
    // The count, and the chunks moved back to just after it
    uint8_t count[5];
    uint32_t count_bytes = 0;
    for (uint32_t v = kept;; v >>= 7) {
        count[count_bytes++] = (uint8_t)((v & 0x7Fu) | (v >> 7 ? 0x80u : 0u));
        if (!(v >> 7)) break;
    }
    memcpy(o.data + count_at, count, count_bytes);
    memmove(o.data + count_at + count_bytes, o.data + count_at + 5u, o.size - count_at - 5u);
    o.size -= 5u - count_bytes;
    const purr_list out = purr_list_from(o.data, (int32_t)o.size, 1u);
    if (o.heap) free(o.data);
    return out;
}

// Bytes being read: nothing is read past `end`.
typedef struct bytes_in {
    const uint8_t *at, *end;
} bytes_in;

// A varint of `most_bytes` bytes at the most (10 for 64 bits), with nothing past 64 bits.
static bool in_varint(bytes_in *r, const uint32_t most_bytes, uint64_t *v)
{
    uint64_t value = 0;
    for (uint32_t i = 0; i < most_bytes; i++) {
        if (r->at == r->end) return false;
        const uint8_t b = *r->at++;
        const uint64_t part = b & 0x7Fu;
        if (7u * i == 63u && part > 1u) return false;
        value |= part << (7u * i);
        if (!(b & 0x80u)) {
            *v = value;
            return true;
        }
    }
    return false;
}

static bool in_u32(bytes_in *r, uint32_t *v)
{
    uint64_t wide;
    if (!in_varint(r, 5u, &wide) || wide > UINT32_MAX) return false;
    *v = (uint32_t)wide;
    return true;
}

// A chunk's record into a directory, as insert does, for a chunk read from
// bytes: false where its slot would be more than BYTES_PROBES_MOST past the one
// its place's hash gives. The directory is at most half full, so places that
// don't collide on purpose come nowhere near that; bytes that chose them to
// would make each insert walk all those before it.
#define BYTES_PROBES_MOST 256u

static bool insert_read(purr_grid_dir *d, const uint32_t index)
{
    if (d->flat) {
        insert(d, index);
        return true;
    }
    uint32_t *table = purr_grid_table(d);
    const purr_grid_record *r = &purr_grid_records(d)[index];
    uint32_t s = purr_grid_hash(r->chunk[0], r->chunk[1], r->chunk[2]) & (d->slots - 1u);
    for (uint32_t probes = 0; table[s]; probes++) {
        if (probes == BYTES_PROBES_MOST) return false;
        s = (s + 1u) & (d->slots - 1u);
    }
    table[s] = index + 1u;
    return true;
}

// A chunk's `count` cells from its tokens, into `cells`.
static bool in_cells(bytes_in *r, uint8_t *cells, const uint32_t count, const uint32_t cell)
{
    for (uint32_t filled = 0; filled < count;) {
        uint32_t t;
        if (!in_u32(r, &t)) return false;
        const uint32_t run = (t >> 1) + 1u;
        if (run > count - filled) return false;
        uint8_t *to = cells + (size_t)filled * cell;
        const size_t left = (size_t)(r->end - r->at);
        if (t & 1u) { // One cell, `run` times
            if (left < cell) return false;
            if (cell == 1u) memset(to, *r->at, run);
            else {
                memcpy(to, r->at, cell);
                for (size_t done = cell, all = (size_t)run * cell; done < all;) { // Doubling what's there
                    const size_t n = done < all - done ? done : all - done;
                    memcpy(to + done, to, n);
                    done += n;
                }
            }
            r->at += cell;
        } else {
            const size_t bytes = (size_t)run * cell;
            if (left < bytes) return false;
            memcpy(to, r->at, bytes);
            r->at += bytes;
        }
        filled += run;
    }
    return true;
}

static bool from_bytes(bytes_in *r, const purr_grid_shape *s, const purr_grid_repair_fn repair, purr_grid *out)
{
    if ((size_t)(r->end - r->at) < 2u || r->at[0] != BYTES_TAG || r->at[1] != (BYTES_FORMAT | s->dims)) return false;
    r->at += 2;
    uint32_t cell, shift[3];
    if (!in_u32(r, &cell) || cell != s->cell) return false;
    format_shift(s->dims, cell, shift);
    if (shift[0] != s->shift[0] || shift[1] != s->shift[1] || shift[2] != s->shift[2]) return false;
    int32_t size[3] = {0, 0, 0};
    int64_t chunks_along_axis[3] = {1, 1, 1}; // A sized axis's chunks; 0 on an open one
    for (uint32_t a = 0; a < s->dims; a++) {
        uint32_t v;
        if (!in_u32(r, &v) || v > INT32_MAX) return false;
        size[a] = (int32_t)v;
        chunks_along_axis[a] = v ? chunks_along((int32_t)v, s->shift[a]) : 0;
    }
    uint32_t count;
    if (!in_u32(r, &count)) return false;
    // Each chunk takes a byte a place and a token and a cell at the least, and a sized grid has no more than its size
    const uint64_t least = s->dims + 1u + (uint64_t)cell;
    if ((uint64_t)count > (uint64_t)(r->end - r->at) / least) return false;
    const bool sized = chunks_along_axis[0] && chunks_along_axis[1] && (s->dims == 2 || chunks_along_axis[2]);
    if (sized && (uint64_t)count > sat_mul(sat_mul((uint64_t)chunks_along_axis[0], (uint64_t)chunks_along_axis[1]),
                                           (uint64_t)chunks_along_axis[2])) {
        return false;
    }
    const uint32_t chunk_bytes = purr_grid_chunk_bytes(s);
    if ((uint64_t)count * chunk_bytes > PURR_GRID_BYTES_MOST) {
        char has[32], bytes[32], most[32];
        fprintf(stderr, "purr: Grid%u.FromBytes failed: the data has %s chunks and %s bytes of cells, over the limit of %s "
                        "bytes (PURR_GRID_BYTES_MOST)\n", s->dims, purr_count_text(count, has),
                purr_count_text((uint64_t)count * chunk_bytes, bytes), purr_count_text(PURR_GRID_BYTES_MOST, most));
        return false;
    }
    *out = purr_grid_new(s->dims, size[0], size[1], size[2]);
    if (!count) return r->at == r->end;
    (void)scratch_room(out, s, count);
    const uint32_t cells = 1u << (s->shift[0] + s->shift[1] + s->shift[2]);
    int64_t place[3] = {0, 0, 0};
    int32_t before[3] = {0, 0, 0};
    for (uint32_t i = 0; i < count; i++) {
        int32_t chunk[3] = {0, 0, 0};
        for (uint32_t a = 0; a < s->dims; a++) {
            uint64_t z;
            if (!in_varint(r, 10u, &z)) return false;
            const int64_t delta = (int64_t)(z >> 1) ^ -(int64_t)(z & 1u);
            // A place a chunk's cells can have: within a sized axis's chunks, or what an int can say
            const int64_t least_place = chunks_along_axis[a] ? 0 : (int64_t)INT32_MIN >> s->shift[a];
            const int64_t most_place = chunks_along_axis[a] ? chunks_along_axis[a] - 1 : (int64_t)INT32_MAX >> s->shift[a];
            if (delta < least_place - place[a] || delta > most_place - place[a]) return false;
            place[a] += delta;
            chunk[a] = (int32_t)place[a];
        }
        if (i && compare_places(chunk, before) <= 0) return false; // Each after the one before, so no place twice
        memcpy(before, chunk, sizeof before);
        purr_handle at = 0;
        uint8_t *to = (uint8_t *)purr_scratch_block(chunk_bytes - (uint32_t)sizeof(purr_block), "a grid", &at);
        if (!in_cells(r, to, cells, cell)) return false;
        if (repair) repair(to, cells);
        uint32_t in[3];
        inside_chunk(s, size, chunk, in);
        clear_outside(to, s, in);
        if (all_zero(to, chunk_bytes)) continue; // Not a chunk ToBytes writes, and not one the grid needs
        purr_grid_dir *d = scratch_dir(*out);
        purr_grid_records(d)[d->records] = (purr_grid_record){{chunk[0], chunk[1], chunk[2]}, 0u, purr_handle_offset(at)};
        if (!insert_read(d, d->records)) return false;
        d->records++;
    }
    return r->at == r->end;
}

bool purr_grid_from_memory(const uint8_t *bytes, const size_t size, const purr_grid_shape *s, const purr_grid_repair_fn repair,
                           purr_grid *out)
{
    *out = (purr_grid){0};
    bytes_in r = {bytes, bytes + size};
    const bool ok = size && from_bytes(&r, s, repair, out);
    if (!ok) *out = (purr_grid){0}; // What it made is the scratch area's, gone at its mark
    return ok;
}

bool purr_grid_from_bytes(const purr_list bytes, const purr_grid_shape *s, const purr_grid_repair_fn repair, purr_grid *out)
{
    *out = (purr_grid){0};
    const int32_t count = purr_list_count(bytes);
    if (count <= 0) return false;
    bool copied = false;
    const uint8_t *data = purr_list_flatten(bytes, 1u, false, &copied);
    const bool ok = purr_grid_from_memory(data, (size_t)count, s, repair, out);
    purr_list_unflatten(bytes, (void *)(uintptr_t)data, 1u, false, copied);
    return ok;
}
