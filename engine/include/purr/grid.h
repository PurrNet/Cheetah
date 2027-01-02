#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/heap.h"
#include "purr/list.h"
#include "purr/text.h"

// Purr's `Grid2<T>` and `Grid3<T>`: cells at int2 or int3 positions, in a
// world's heap. Generated code calls the functions below with its grid type's
// shape (purr_grid_shape), which it knows when it compiles.
//
// A grid keeps its cells in chunks, a heap block each, as many cells along
// each axis as a power of two: 4096 of them (64 by 64, or 16 by 16 by 16), or
// fewer for cells bigger than 4 bytes, so a chunk is never more than a page.
// A chunk only exists once a cell in it is set to something other than zero:
// reading anywhere else gives zero, so an open grid (no size on an axis)
// costs what's in it, not the space it spans. A world and its snapshots share
// pages until one of them changes one (see purr/page.h), so changing a cell
// copies and hashes its chunk's page, never the whole grid.
//
// The grid's own block, its directory, says where each chunk is: a table by
// chunk position (by its index, for a grid with a size on every axis that
// isn't too big, or else hashed), and each chunk's record: its position and
// its block.
//
// A grid's directory and chunks are in one heap, its handle's: the heap of the
// run it was made in, for an owner a system changes in runs (purr/heap.h, A
// heap in runs). Any run's rows read and change its cells where they are; a
// row that adds a chunk to a grid in another run's heap moves the grid whole
// into its own run's heap first, as a run hands out blocks of its own heap
// alone, and a directory names its chunks by their offsets in its heap.
//
// Nothing fails: outside a grid's size, reads give zero and writes do
// nothing.

typedef struct purr_grid {
    purr_handle at; // 0: an open grid with nothing in it. Otherwise its directory's offset, and where in the top two bits
} purr_grid;

// A grid type's cells, as generated code describes them.
typedef struct purr_grid_shape {
    uint32_t cell;     // Bytes each
    uint32_t dims;     // 2 or 3
    uint32_t shift[3]; // A chunk is 1 << shift[i] cells along axis i (shift[2] is 0 in 2D)
    // Cells with objects of a store in them (purr/store.h): a world's grid at `where` takes hold of those in `count` cells
    // side by side, or lets go of them, where `on` is false. NULL: they have none.
    void (*holds)(void *cells, uint32_t count, bool on, uint32_t where);
} purr_grid_shape;

// A chunk's cells, in bytes: its whole block (its block's header is cells
// too, while it's a chunk: see grid.c).
static inline uint32_t purr_grid_chunk_bytes(const purr_grid_shape *s)
{
    return s->cell << (s->shift[0] + s->shift[1] + s->shift[2]);
}

typedef struct purr_grid_record {
    int32_t chunk[3]; // Its position, in chunks
    uint32_t unused;  // Zero
    uint64_t block;   // Its cells
} purr_grid_record;

// The most chunks a directory's table lists by chunk index (grid.c, pack.c), as one slot each: a grid with a size
// on every axis and more chunks than this has a hashed table. So a table by index has at most this many slots, and
// a chunk's slot, worked out 32 bits wide (purr_grid_find), never wraps. The intake holds a directory to it
// (intake.c, purr_intake_grid).
#define PURR_GRID_FLAT_MOST (1u << 16)

typedef struct purr_grid_dir {
    int32_t size[3];   // Cells along each axis, 0 where it's open
    uint32_t dims;
    uint32_t records;  // Chunks it has, in `record`
    uint32_t room;     // ...and room for
    uint32_t slots;    // In its table
    uint32_t flat;     // Its table is by chunk index: it has a size on every axis, and PURR_GRID_FLAT_MOST chunks at most
    int32_t chunks[3]; // flat: chunks along each axis
    uint32_t unused;
    // Then purr_grid_record record[room], and uint32_t table[slots]: a
    // record's index plus one, 0 for none
} purr_grid_dir;

static inline purr_grid_record *purr_grid_records(const purr_grid_dir *d)
{
    return (purr_grid_record *)(uintptr_t)(d + 1);
}

static inline uint32_t *purr_grid_table(const purr_grid_dir *d)
{
    return (uint32_t *)(uintptr_t)(purr_grid_records(d) + d->room);
}

static inline uint32_t purr_grid_hash(const int32_t cx, const int32_t cy, const int32_t cz)
{
    uint32_t h = (uint32_t)cx * 0x9E3779B1u ^ (uint32_t)cy * 0x85EBCA77u ^ (uint32_t)cz * 0xC2B2AE3Du;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    return h ^ (h >> 12);
}

// Whether a cell is within the grid's size, on the axes it has one.
static inline bool purr_grid_inside(const purr_grid_dir *d, const int32_t x, const int32_t y, const int32_t z)
{
    return (!d->size[0] || (x >= 0 && x < d->size[0])) && (!d->size[1] || (y >= 0 && y < d->size[1]))
        && (!d->size[2] || (z >= 0 && z < d->size[2]));
}

// The record of the chunk at (cx, cy, cz), in chunks, or 0; otherwise its index plus one.
static inline uint32_t purr_grid_find(const purr_grid_dir *d, const int32_t cx, const int32_t cy, const int32_t cz)
{
    const uint32_t *table = purr_grid_table(d);
    if (d->flat) {
        if ((uint32_t)cx >= (uint32_t)d->chunks[0] || (uint32_t)cy >= (uint32_t)d->chunks[1] || (uint32_t)cz >= (uint32_t)d->chunks[2]) {
            return 0;
        }
        return table[((uint32_t)cz * (uint32_t)d->chunks[1] + (uint32_t)cy) * (uint32_t)d->chunks[0] + (uint32_t)cx];
    }
    const purr_grid_record *record = purr_grid_records(d);
    for (uint32_t s = purr_grid_hash(cx, cy, cz) & (d->slots - 1u);; s = (s + 1u) & (d->slots - 1u)) {
        const uint32_t i = table[s];
        if (!i) return 0;
        const purr_grid_record *r = &record[i - 1u];
        if (r->chunk[0] == cx && r->chunk[1] == cy && r->chunk[2] == cz) return i;
    }
}

// A cell's place in its chunk, in bytes.
static inline uint32_t purr_grid_place(const purr_grid_shape *s, const int32_t x, const int32_t y, const int32_t z)
{
    const uint32_t lx = (uint32_t)x & ((1u << s->shift[0]) - 1u);
    const uint32_t ly = (uint32_t)y & ((1u << s->shift[1]) - 1u);
    const uint32_t lz = (uint32_t)z & ((1u << s->shift[2]) - 1u);
    return (lx | ly << s->shift[0] | lz << (s->shift[0] + s->shift[1])) * s->cell;
}

// A grid's directory, to read, or NULL for an empty one.
static inline const purr_grid_dir *purr_grid_dir_of(const purr_grid g)
{
    if (!g.at) return NULL;
    const purr_block *b = purr_block_at(g.at);
    return b ? (const purr_grid_dir *)(const void *)(b + 1) : NULL;
}

// About how many cells a grid has: those of its chunks, since a chunk only
// exists once a cell in it was set. For reckoning a loop's work.
static inline uint64_t purr_grid_cells_about(const purr_grid g, const purr_grid_shape *s)
{
    const purr_grid_dir *d = purr_grid_dir_of(g);
    return d ? (uint64_t)d->records << (s->shift[0] + s->shift[1] + s->shift[2]) : 0u;
}

// A chunk's cells, to read: they start where its block does. With no heap,
// the grid is the pack's (purr/pack.h), whose chunks are in the scratch
// area's offsets.
static inline const uint8_t *purr_grid_chunk_at(const purr_heap *heap, const uint64_t block)
{
    return heap ? (const uint8_t *)purr_heap_block(heap, block) : (const uint8_t *)purr_scratch_at(block);
}

// How many chunks a grid has, and the cells of one of them, to read: for what goes through every cell it keeps.
static inline uint32_t purr_grid_chunks(const purr_grid g)
{
    const purr_grid_dir *d = purr_grid_dir_of(g);
    return d ? d->records : 0u;
}

static inline const void *purr_grid_chunk_cells(const purr_grid g, const uint32_t i)
{
    const purr_grid_record *r = &purr_grid_records(purr_grid_dir_of(g))[i];
    return purr_grid_chunk_at(purr_heap_read(purr_handle_where(g.at)), r->block);
}

// ...and to change, for a world's grid.
static inline void *purr_grid_chunk_cells_mut(const purr_grid g, const uint32_t i)
{
    const purr_grid_record *r = &purr_grid_records(purr_grid_dir_of(g))[i];
    return purr_heap_write(purr_heap_of(purr_handle_where(g.at)), r->block);
}

// A cell, to read, or NULL where the grid has none (zero).
static inline const void *purr_grid_peek(const purr_grid g, const int32_t x, const int32_t y, const int32_t z,
                                         const purr_grid_shape *s)
{
    const purr_grid_dir *d = purr_grid_dir_of(g);
    if (!d || !d->records || !purr_grid_inside(d, x, y, z)) return NULL;
    const uint32_t i = purr_grid_find(d, x >> s->shift[0], y >> s->shift[1], z >> s->shift[2]);
    if (!i) return NULL;
    return purr_grid_chunk_at(purr_heap_read(purr_handle_where(g.at)), purr_grid_records(d)[i - 1u].block) + purr_grid_place(s, x, y, z);
}

// A cell, to change, made if `make` (a value that isn't zero) and its chunk
// isn't there yet; NULL outside the grid, in the pack or another world, or for
// zero where there's no chunk. `g` is a field of the world at `where`, which an
// empty grid's first chunk gives a directory, or a grid code made as it runs
// (PURR_IN_SCRATCH: a local's, or what a function returned), written in the
// scratch area wherever `where` says. A field's grid may be in another run's
// heap than `where` says (purr_handle_in): changed where it is, and moved into
// `where`'s run's heap when it needs a chunk while runs are on threads.
void *purr_grid_poke_slow(purr_grid *g, int32_t x, int32_t y, int32_t z, const purr_grid_shape *s, bool make, uint32_t where);

static inline void *purr_grid_poke(purr_grid *g, const int32_t x, const int32_t y, const int32_t z, const purr_grid_shape *s,
                                   const bool make, const uint32_t where)
{
    const purr_grid_dir *d = purr_grid_dir_of(*g);
    if (!d || !d->records || !purr_grid_inside(d, x, y, z) || !purr_handle_in(g->at, where) || where == PURR_IN_SCRATCH) {
        return purr_grid_poke_slow(g, x, y, z, s, make, where);
    }
    const uint32_t i = purr_grid_find(d, x >> s->shift[0], y >> s->shift[1], z >> s->shift[2]);
    if (!i) return purr_grid_poke_slow(g, x, y, z, s, make, where);
    purr_heap *heap = purr_heap_of(purr_handle_where(g->at));
    return (uint8_t *)purr_heap_write(heap, purr_grid_records(d)[i - 1u].block) + purr_grid_place(s, x, y, z);
}

// The chunks code last used in a grid, so it looks each one up once, not at
// every cell: generated code keeps a cache for each grid type in each function.
// It holds two chunks along each axis, those side by side, so code that reads
// the cells around a cell goes back and forth over a chunk's edge without
// looking one up again. It holds while the grid's heap hasn't moved or released
// a block since (purr_heap.moves), so whatever else the code calls, changing
// the grid too, it never reads or writes where it shouldn't.
#define PURR_GRID_HELD 8u

typedef struct purr_grid_held {
    int32_t chunk[3];     // Which chunk, in chunks
    uint32_t written;     // A write made it this world's own: it's written where it is
    const uint8_t *cells; // Its cells, or NULL where the grid has none there (zeros)
} purr_grid_held;

typedef struct purr_grid_cache {
    purr_handle at;           // The grid (its purr_grid.at), 0 for none
    const purr_heap *heap;    // Its heap, which stays the same while a function runs
    const purr_grid_dir *dir; // Its directory
    uint32_t moves;           // The heap's moves when the two were looked up, and every chunk held
    uint32_t holds;           // Which of `held` are chunks, a bit each: the others are whatever was in memory
    int32_t size[3];          // Cached directory size, 0 where open (avoids pointer chase into `dir`)
    uint32_t bounded;         // Non-zero when any axis has a size bound
    purr_grid_held held[PURR_GRID_HELD];
} purr_grid_cache;

// `count` caches with nothing in them. What's in `held` stays unset, as a
// function that runs for each row of a system has no time to clear it.
static inline void purr_grid_caches_none(purr_grid_cache *c, const uint32_t count)
{
    for (uint32_t i = 0; i < count; i++) {
        c[i].at = 0;
        c[i].holds = 0u;
    }
}

// Where a cache holds the chunk at (cx, cy, cz)
static inline uint32_t purr_grid_cache_slot(const int32_t cx, const int32_t cy, const int32_t cz)
{
    return ((uint32_t)cx & 1u) | ((uint32_t)cy & 1u) << 1 | ((uint32_t)cz & 1u) << 2;
}

// Whether what the cache holds is of the grid at `at`, all of it still where it was.
static inline bool purr_grid_cache_fresh(const purr_grid_cache *c, const purr_handle at)
{
    return c->at == at && at && __atomic_load_n(&c->heap->moves, __ATOMIC_RELAXED) == c->moves;
}

// Whether the cache holds the chunk of the grid at `at` that's at (cx, cy, cz), still where it was.
static inline bool purr_grid_cache_holds(const purr_grid_cache *c, const purr_handle at, const int32_t cx, const int32_t cy,
                                         const int32_t cz)
{
    const uint32_t k = purr_grid_cache_slot(cx, cy, cz);
    const purr_grid_held *h = &c->held[k];
    return (c->holds >> k & 1u) && h->chunk[0] == cx && h->chunk[1] == cy && h->chunk[2] == cz && purr_grid_cache_fresh(c, at);
}

// purr_grid_cached_peek and purr_grid_cached_poke, for a chunk the cache
// doesn't hold, or not to write: it does from there on.
const void *purr_grid_cached_peek_slow(purr_grid_cache *c, purr_grid g, int32_t x, int32_t y, int32_t z, const purr_grid_shape *s);
void *purr_grid_cached_poke_slow(purr_grid_cache *c, purr_grid *g, int32_t x, int32_t y, int32_t z, const purr_grid_shape *s,
                                 bool make, uint32_t where);

// Bounds check using the size cached in `c`.
static inline bool purr_grid_cache_inside(const purr_grid_cache *c, const int32_t x, const int32_t y, const int32_t z)
{
    if (__builtin_expect(!c->bounded, 1)) return true;
    return (!c->size[0] || (x >= 0 && x < c->size[0])) && (!c->size[1] || (y >= 0 && y < c->size[1]))
        && (!c->size[2] || (z >= 0 && z < c->size[2]));
}

// purr_grid_peek, through a cache.
static inline const void *purr_grid_cached_peek(purr_grid_cache *c, const purr_grid g, const int32_t x, const int32_t y,
                                                const int32_t z, const purr_grid_shape *s)
{
    const int32_t cx = x >> s->shift[0], cy = y >> s->shift[1], cz = z >> s->shift[2];
    if (__builtin_expect(!purr_grid_cache_holds(c, g.at, cx, cy, cz), 0)) return purr_grid_cached_peek_slow(c, g, x, y, z, s);
    const uint8_t *cells = c->held[purr_grid_cache_slot(cx, cy, cz)].cells;
    if (!cells || !purr_grid_cache_inside(c, x, y, z)) return NULL;
    return cells + purr_grid_place(s, x, y, z);
}

// purr_grid_cached_peek with compile-time shape constants (and optional `moves` skip in heap-read-only systems).
static inline __attribute__((always_inline)) const void *purr_grid_cached_peek_shape(
    purr_grid_cache *c, const purr_grid g, const int32_t x, const int32_t y, const int32_t z,
    const purr_grid_shape *s, const uint32_t sx, const uint32_t sy, const uint32_t sz, const uint32_t cell,
    const bool check_moves)
{
    const int32_t cx = x >> sx, cy = y >> sy, cz = sz ? (z >> sz) : 0;
    const uint32_t k = purr_grid_cache_slot(cx, cy, cz);
    const purr_grid_held *h = &c->held[k];
    const bool fresh = c->at == g.at && g.at && (!check_moves || __atomic_load_n(&c->heap->moves, __ATOMIC_RELAXED) == c->moves);
    if (__builtin_expect(!((c->holds >> k & 1u) && h->chunk[0] == cx && h->chunk[1] == cy && h->chunk[2] == cz && fresh), 0)) {
        return purr_grid_cached_peek_slow(c, g, x, y, z, s);
    }
    const uint8_t *cells = h->cells;
    if (!cells || !purr_grid_cache_inside(c, x, y, z)) return NULL;
    const uint32_t lx = (uint32_t)x & ((1u << sx) - 1u);
    const uint32_t ly = (uint32_t)y & ((1u << sy) - 1u);
    const uint32_t lz = sz ? ((uint32_t)z & ((1u << sz) - 1u)) : 0u;
    return cells + (lx | (ly << sx) | (lz << (sx + sy))) * cell;
}

// purr_grid_poke, through a cache.
static inline void *purr_grid_cached_poke(purr_grid_cache *c, purr_grid *g, const int32_t x, const int32_t y,
                                          const int32_t z, const purr_grid_shape *s, const bool make, const uint32_t where)
{
    const int32_t cx = x >> s->shift[0], cy = y >> s->shift[1], cz = z >> s->shift[2];
    const purr_grid_held *h = &c->held[purr_grid_cache_slot(cx, cy, cz)];
    if (purr_grid_cache_holds(c, g->at, cx, cy, cz) && h->written && purr_grid_cache_inside(c, x, y, z)) {
        return (uint8_t *)(uintptr_t)h->cells + purr_grid_place(s, x, y, z);
    }
    return purr_grid_cached_poke_slow(c, g, x, y, z, s, make, where);
}

static inline __attribute__((always_inline)) void *purr_grid_cached_poke_shape(
    purr_grid_cache *c, purr_grid *g, const int32_t x, const int32_t y, const int32_t z,
    const purr_grid_shape *s, const uint32_t sx, const uint32_t sy, const uint32_t sz, const uint32_t cell,
    const bool make, const uint32_t where)
{
    const int32_t cx = x >> sx, cy = y >> sy, cz = sz ? (z >> sz) : 0;
    const uint32_t k = purr_grid_cache_slot(cx, cy, cz);
    const purr_grid_held *h = &c->held[k];
    if ((c->holds >> k & 1u) && h->written && h->chunk[0] == cx && h->chunk[1] == cy && h->chunk[2] == cz
        && purr_grid_cache_fresh(c, g->at) && purr_grid_cache_inside(c, x, y, z)) {
        const uint32_t lx = (uint32_t)x & ((1u << sx) - 1u);
        const uint32_t ly = (uint32_t)y & ((1u << sy) - 1u);
        const uint32_t lz = sz ? ((uint32_t)z & ((1u << sz) - 1u)) : 0u;
        return (uint8_t *)(uintptr_t)h->cells + (lx | (ly << sx) | (lz << (sx + sy))) * cell;
    }
    return purr_grid_cached_poke_slow(c, g, x, y, z, s, make, where);
}

// ---------------------------------------------------------------------------
// Loops over a grid's cells
//
// A grid with a size on every axis has every cell within it. A grid with an
// open axis goes on forever, so a loop takes in the chunks it has: their
// cells, or with blocks, every block that takes in part of one.
//
// Parallel loops: `parallel (var at in cells by 2 offset o)`, and a foreach
// whose steps touch only their own cell. Their steps run at once, on threads
// (purr_parallel_for): each reads the grid as the loop found it, and writes
// only its own cell or block, into a buffer for its chunk, made from the chunk
// as it was. The loop's end puts the buffers into the grid, chunk by chunk in
// order, so the result is the same however the steps were shared out, and the
// grid itself doesn't change while they run. Along a sized axis, its blocks
// are those wholly inside the size, as the grid ends there.
//
// Along an open axis the grid ends where the ints do: its blocks are those
// wholly inside what an int can say, so no block's cells wrap around.
//
// Its tasks are tiles: the blocks that start in a chunk's cells, each tile a
// chunk's place, whether the grid has that chunk or not.
//
// A game's offset is any int, and its cells are anywhere an int can say, so
// nothing here is worked out in 32 bits that could go past them: places are
// 64 bits wide until they're known to be a cell's.

typedef struct purr_par_loop {
    purr_grid *grid;
    const purr_grid_shape *shape;
    uint32_t where;
    int32_t block[3];  // Each step's block, in cells: 1 for a cell
    int32_t offset[3]; // Where the blocks start, from 0 up to a block: any offset's blocks are one of these's
    int64_t first[3];  // Where the first block within its range starts, along each axis,
    int64_t last[3];   // ...and the last
    uint32_t tasks;    // Tiles
    int32_t *tiles;    // Each tile's chunk place, 3 each, in order (by z, then y, then x)
    uint32_t chunks;   // The chunks its blocks can write in...
    int32_t *chunk;    // ...their places, 3 each, in order
    uint8_t **buffers; // ...and each one's buffer, once a step writes it
    uint64_t steps;    // Blocks in all, about: how much work it is
    bool open;         // The grid has an open axis
} purr_par_loop;

// The chunk a task last wrote in, and its buffer.
typedef struct purr_par_cache {
    int32_t chunk[3];
    uint8_t *buffer; // NULL for none yet
} purr_par_cache;

// Sets `l` up to go over `g`'s blocks of `block` cells starting at `offset`
// (on the axes the grid has).
void purr_par_begin(purr_par_loop *l, purr_grid *g, const purr_grid_shape *s, uint32_t where, const int32_t block[3],
                    const int32_t offset[3]);

// Task `task`'s blocks: `origin` is where its first one starts, and they're
// numbered from it on each axis, from[i] (0) up to to[i], so block k along
// axis i starts at origin[i] + k * block[i], which is a cell's place and never
// past an int. True when the grid has no chunk at its tile's place, so a block
// there runs only if it takes in part of a chunk the grid has (purr_par_live).
bool purr_par_tile(const purr_par_loop *l, uint32_t task, int32_t origin[3], int32_t from[3], int32_t to[3]);

// Whether the block at `at` takes in part of a chunk the grid has.
bool purr_par_live(const purr_par_loop *l, int32_t x, int32_t y, int32_t z);

// The buffer of the chunk at (cx, cy, cz), made as the chunk was.
uint8_t *purr_par_buffer(purr_par_loop *l, int32_t cx, int32_t cy, int32_t cz);

// The cell at (x, y, z), to write: in its chunk's buffer.
static inline void *purr_par_cell(purr_par_loop *l, purr_par_cache *c, const int32_t x, const int32_t y, const int32_t z)
{
    const purr_grid_shape *s = l->shape;
    const int32_t cx = x >> s->shift[0], cy = y >> s->shift[1], cz = z >> s->shift[2];
    if (!c->buffer || c->chunk[0] != cx || c->chunk[1] != cy || c->chunk[2] != cz) {
        c->chunk[0] = cx;
        c->chunk[1] = cy;
        c->chunk[2] = cz;
        c->buffer = purr_par_buffer(l, cx, cy, cz);
    }
    return c->buffer + purr_grid_place(s, x, y, z);
}

// A task's window, which generated code reads and writes as plain memory:
// `extent` cells along each axis from `lo`, row by row (x fastest, then y,
// then z), as the loop found them. Zero where the grid has no chunk and
// outside its size. The cells around a block at the ints' edge are the ones
// their places wrap to, as `at + int2(1, 0)` wraps in the step's own code: `lo`
// is any int, and a cell's place is `lo` plus its number, in 32 bits.
void purr_par_window(const purr_par_loop *l, const int32_t lo[3], const uint32_t extent[3], void *cells);

// Puts the cells a task's steps wrote in its window into their chunks'
// buffers: from `from` to `to` (both included), its blocks' cells, wherever
// `cells` differs from `was`, the window as the loop found it. Rows that
// didn't change make no buffer, so their chunks stay as they are.
void purr_par_window_put(purr_par_loop *l, const int32_t lo[3], const uint32_t extent[3], const int32_t from[3],
                         const int32_t to[3], const void *cells, const void *was);

// Puts what the steps wrote into the grid and lets the buffers go.
void purr_par_end(purr_par_loop *l);

// ---------------------------------------------------------------------------
// Loops over rows that write grids at a cell each row works out
//
// `foreach (var e in enemies) { var slot = count[x, z]; ids[x, z, slot] = e; count[x, z] = slot + 1; }`: rows of one
// cell depend on each other, as each takes the next place in it, and rows of two cells don't. purrc finds the loops
// whose rows change nothing but such grids, each row all of them at one (x, y) (check.c, settle_grid_scatters). Their
// rows are put in shares by where that is, each share's in the loop's order, and the shares run at once
// (purr_parallel_for). They read the grids as the loop found them and write in buffers, one for each chunk they
// write in. The end puts those in the grids. A chunk a grid hasn't is made in the order the loop's rows would have
// made it one after another, so the world's heap comes out as theirs does, byte for byte, on any number of threads.

#define PURR_GRID_SCATTER_SHARES 64u
#define PURR_GRID_SCATTER_CHAINS 256u // Of the buffers a loop has for a grid, by their chunk's hash
#define PURR_GRID_SCATTER_HELD 128u   // The chunks a share keeps at hand

// A chunk the loop writes in. Its cells follow it.
typedef struct purr_grid_scatter_chunk {
    struct purr_grid_scatter_chunk *next; // In its chain
    int32_t chunk[3];
    bool there;     // The grid had it
    uint64_t first; // Else the first write that makes it, lowest first: its row's place in the loop, then its own in the code
} purr_grid_scatter_chunk;

typedef struct purr_grid_scatter_table {
    purr_grid *grid;
    const purr_grid_shape *shape;
    const purr_heap *heap;    // The grid's, and its directory, as the loop found them: NULL for a grid with none yet
    const purr_grid_dir *dir;
    uint32_t where;
    purr_grid_scatter_chunk **chains;
} purr_grid_scatter_table;

typedef struct purr_grid_scatter_held {
    int32_t chunk[3];
    bool holds;
    const uint8_t *read; // NULL where there's none (zeros)
    uint8_t *write;      // Its buffer, once a write of this share's has asked for it
} purr_grid_scatter_held;

typedef struct purr_grid_scatter_cache {
    purr_grid_scatter_held held[PURR_GRID_SCATTER_HELD];
} purr_grid_scatter_cache;

// A row: its place in the loop, where it is, and its share (UINT32_MAX for none, as a hole's or one the query leaves out)
typedef struct purr_scatter_item {
    uint32_t order, row, arch, bucket;
} purr_scatter_item;

typedef struct purr_scatter_buckets {
    uint32_t tasks, total;
    uint32_t *counts; // Each task's rows in each share
    uint32_t bucket_start[PURR_GRID_SCATTER_SHARES + 1u]; // Where each share starts in `sorted`
    purr_scatter_item *raw, *sorted; // The rows in the loop's order, and share after share
} purr_scatter_buckets;

// Sets `t` up to write in `g`, a world's: false for one that isn't. What it, and the rows, take is in the scratch
// area, which the loop's code puts back.
bool purr_grid_scatter_begin(purr_grid_scatter_table *t, purr_grid *g, const purr_grid_shape *s, uint32_t where);
// Puts what the shares wrote in the grids, in the order said above, and lets the buffers go.
void purr_grid_scatter_commit(purr_grid_scatter_table *tables, uint32_t count);

void purr_scatter_buckets_begin(purr_scatter_buckets *b, uint32_t total, uint32_t tasks);
// Once `raw` and `counts` are filled in: the rows, share after share.
void purr_scatter_buckets_sort(purr_scatter_buckets *b);

const void *purr_grid_scatter_peek_slow(purr_grid_scatter_cache *c, const purr_grid_scatter_table *t, int32_t x, int32_t y, int32_t z);
void *purr_grid_scatter_poke_slow(purr_grid_scatter_cache *c, const purr_grid_scatter_table *t, int32_t x, int32_t y, int32_t z,
                                  bool make, uint64_t write);

static inline purr_grid_scatter_held *purr_grid_scatter_at(purr_grid_scatter_cache *c, const int32_t cx, const int32_t cy, const int32_t cz)
{
    return &c->held[purr_grid_hash(cx, cy, cz) & (PURR_GRID_SCATTER_HELD - 1u)];
}

static inline bool purr_grid_scatter_holds(const purr_grid_scatter_held *h, const int32_t cx, const int32_t cy, const int32_t cz)
{
    return h->holds && h->chunk[0] == cx && h->chunk[1] == cy && h->chunk[2] == cz;
}

// purr_grid_peek and purr_grid_poke, for a share's rows. `write` is which write of the loop's this is (`first`, above).
static inline const void *purr_grid_scatter_peek(purr_grid_scatter_cache *c, const purr_grid_scatter_table *t, const int32_t x,
                                                 const int32_t y, const int32_t z)
{
    if (t->dir && !purr_grid_inside(t->dir, x, y, z)) return NULL;
    const purr_grid_shape *s = t->shape;
    const int32_t cx = x >> s->shift[0], cy = y >> s->shift[1], cz = z >> s->shift[2];
    const purr_grid_scatter_held *h = purr_grid_scatter_at(c, cx, cy, cz);
    if (!purr_grid_scatter_holds(h, cx, cy, cz)) return purr_grid_scatter_peek_slow(c, t, x, y, z);
    return h->read ? h->read + purr_grid_place(s, x, y, z) : NULL;
}

static inline void *purr_grid_scatter_poke(purr_grid_scatter_cache *c, const purr_grid_scatter_table *t, const int32_t x,
                                           const int32_t y, const int32_t z, const bool make, const uint64_t write)
{
    if (t->dir && !purr_grid_inside(t->dir, x, y, z)) return NULL;
    const purr_grid_shape *s = t->shape;
    const int32_t cx = x >> s->shift[0], cy = y >> s->shift[1], cz = z >> s->shift[2];
    const purr_grid_scatter_held *h = purr_grid_scatter_at(c, cx, cy, cz);
    if (h->write && purr_grid_scatter_holds(h, cx, cy, cz)) return h->write + purr_grid_place(s, x, y, z);
    return purr_grid_scatter_poke_slow(c, t, x, y, z, make, write);
}

static inline __attribute__((always_inline)) const void *purr_grid_scatter_peek_shape(
    purr_grid_scatter_cache *c, const purr_grid_scatter_table *t, const int32_t x, const int32_t y, const int32_t z,
    const uint32_t sx, const uint32_t sy, const uint32_t sz, const uint32_t cell)
{
    if (t->dir && !purr_grid_inside(t->dir, x, y, z)) return NULL;
    const int32_t cx = x >> sx, cy = y >> sy, cz = sz ? (z >> sz) : 0;
    const purr_grid_scatter_held *h = purr_grid_scatter_at(c, cx, cy, cz);
    if (!purr_grid_scatter_holds(h, cx, cy, cz)) return purr_grid_scatter_peek_slow(c, t, x, y, z);
    const uint32_t lx = (uint32_t)x & ((1u << sx) - 1u);
    const uint32_t ly = (uint32_t)y & ((1u << sy) - 1u);
    const uint32_t lz = sz ? ((uint32_t)z & ((1u << sz) - 1u)) : 0u;
    return h->read ? h->read + (lx | (ly << sx) | (lz << (sx + sy))) * cell : NULL;
}

static inline __attribute__((always_inline)) void *purr_grid_scatter_poke_shape(
    purr_grid_scatter_cache *c, const purr_grid_scatter_table *t, const int32_t x, const int32_t y, const int32_t z,
    const uint32_t sx, const uint32_t sy, const uint32_t sz, const uint32_t cell, const bool make, const uint64_t write)
{
    if (t->dir && !purr_grid_inside(t->dir, x, y, z)) return NULL;
    const int32_t cx = x >> sx, cy = y >> sy, cz = sz ? (z >> sz) : 0;
    const purr_grid_scatter_held *h = purr_grid_scatter_at(c, cx, cy, cz);
    if (h->write && purr_grid_scatter_holds(h, cx, cy, cz)) {
        const uint32_t lx = (uint32_t)x & ((1u << sx) - 1u);
        const uint32_t ly = (uint32_t)y & ((1u << sy) - 1u);
        const uint32_t lz = sz ? ((uint32_t)z & ((1u << sz) - 1u)) : 0u;
        return h->write + (lx | (ly << sx) | (lz << (sx + sy))) * cell;
    }
    return purr_grid_scatter_poke_slow(c, t, x, y, z, make, write);
}

// Going through a grid's cells in order, as a foreach that isn't a parallel
// loop does: rows from the first (by z, then y), and each from its lowest x.
// Its memory is the scratch area's (purr/text.h).
typedef struct purr_grid_rows {
    int32_t size[3];      // The grid's, 0 where it's open
    int32_t side[3];      // A chunk's cells along each axis
    const int32_t *chunk; // Open: the chunks it has, 3 each, in order (by z, then y, then x)
    uint32_t count;
    uint32_t layer;       // Open: the chunks of the current layer (one cz) from here...
    uint32_t layer_end;   // ...to here
    uint32_t row;         // ...of the current row of chunks (one cy) from here...
    uint32_t row_end;     // ...to here
    uint32_t next;        // ...and the next of them along the current row of cells
    // The current row of cells, and past the last in its chunks: 64 bits wide,
    // as past the last cell an int can say is one more than an int holds
    int64_t y, y_end;
    int64_t z, z_end;
    bool done;
} purr_grid_rows;

void purr_grid_rows_begin(purr_grid_rows *r, purr_grid g, const purr_grid_shape *s);

// The next run of cells along a row: x from *x0 up to *x1, at (*y, *z). False
// once there are none. A run's end is past its last cell, which can be the
// last an int says, so it and what counts up to it are 64 bits wide.
bool purr_grid_rows_next(purr_grid_rows *r, int64_t *x0, int64_t *x1, int32_t *y, int32_t *z);

// A grid in the scratch area, as Grid2(...) and Grid3(...) make it: its size
// (0 where it's open), which a world's field takes when it owns it.
purr_grid purr_grid_new(uint32_t dims, int32_t x, int32_t y, int32_t z);

// A grid just copied into a world, like a spawn's component into the command
// queue: a directory of the world's own, with the same size, and the cells of
// one code made (a scratch grid's chunks; the pack's grids give their size alone).
void purr_grid_own(purr_grid *g, const purr_grid_shape *s, uint32_t where);

// Assigning a new grid (Grid2(...), or one code made and returned) to a world's
// field: the old one's chunks released, and the new one's size and cells.
void purr_grid_set(purr_grid *to, purr_grid value, const purr_grid_shape *s, uint32_t where);

// A world's grid leaving it, its chunks and directory released.
void purr_grid_release(purr_grid *g, const purr_grid_shape *s, uint32_t where);

// Every cell back to zero: the chunks released, the size kept.
void purr_grid_clear(purr_grid *g, const purr_grid_shape *s, uint32_t where);

// The grid's size, 0 on axes where it's open.
static inline void purr_grid_size(const purr_grid g, int32_t size[3])
{
    const purr_grid_dir *d = purr_grid_dir_of(g);
    for (int i = 0; i < 3; i++) size[i] = d ? d->size[i] : 0;
}

// `grid.Copy()`: a copy of any grid (a world's, the pack's or one code made)
// in the scratch area, its size and cells, which code then writes as its own.
purr_grid purr_grid_copy(purr_grid g, const purr_grid_shape *s);

// A world's grid, read from outside, like a host reading a component.
const void *purr_grid_read(const purr_heaps *heaps, purr_grid g, int32_t x, int32_t y, int32_t z, const purr_grid_shape *s);

// A copy of `g`, a grid in `heap` (another world's, which a `where` can't
// name), in `where`'s heap: its size and every chunk it has. An empty grid
// for one that isn't a world's. Release it as any of that heap's.
purr_grid purr_grid_copy_from(const purr_heaps *heaps, purr_grid g, const purr_grid_shape *s, uint32_t where);

// ---------------------------------------------------------------------------
// Grids as bytes: `cells.ToBytes()` and `Grid3<T>.FromBytes(bytes)`,
// for the server's store, commands and files. The bytes
// are the same on every machine for the same cells, and read back as them:
//
//   'G', then 0x10 | dims (format 1, a Grid2 or a Grid3)
//   varint   a cell's bytes, which the reader's cell has to have
//   varint   the size along each axis, 0 where it's open
//   varint   how many chunks follow, then each:
//     zigzag varint  its place in chunks, along each axis, less the one before's (the first's less 0), in order:
//                    by z, then y, then x, each after the one before
//     its cells, in the order a chunk keeps them (x fastest), as tokens until the chunk's are all there:
//       varint t     (t >> 1) + 1 cells: with t & 1, the one cell that follows that many times, else that many cells
//
// Varints are unsigned LEB128, 7 bits a byte, the low ones first; cells are
// their bytes as every machine Purr runs on keeps them (little-endian), and a
// chunk's geometry is the one purr_grid_shape gives its cell (format 1).
// ToBytes writes each cell as FromBytes would read it (`repair`, below), only
// the chunks with a cell that isn't zero, each cell outside a sized grid's
// size as zero, and runs of three cells or more of one byte (two or more of
// bigger ones) as one: a chunk of one block is about six bytes, and an empty
// grid its header alone.
//
// `repair` is generated code's, for the grid's cell type (NULL where every
// byte of every cell is some value of it: ints, bytes, entities, players):
// over `count` cells side by side, it makes what's no value of its type that
// type's zero, so whatever bytes come in, the cells are values the language
// has: a float or a double that isn't finite, a bool's byte that's neither 0
// nor 1, a char that's no character, an enum that's none of its members, and
// padding. A T? field whose `ok` is false is all zeros.
typedef void (*purr_grid_repair_fn)(uint8_t *cells, uint32_t count);

// Bytes of chunks one purr_grid_from_bytes makes at the most: what the chunks
// it says it has would take, refused before any is made. As
// PURR_GRID_DECODE_MAX_PIXELS is for grid.Decode: bytes can come from anyone,
// and a run packs a chunk of thousands of cells into a few bytes.
#define PURR_GRID_BYTES_MOST (256u << 20)

// `cells.ToBytes()`: a List<byte> in the scratch area. Any grid: a world's, a
// grid code made, or the pack's.
purr_list purr_grid_to_bytes(purr_grid g, const purr_grid_shape *s, purr_grid_repair_fn repair);

// `Grid3<T>.FromBytes(bytes)`: the grid the bytes are, made in the scratch
// area as Grid3(...) makes one, which a field then takes as its own; false for
// bytes that aren't one of `s`'s cells (any byte of them wrong, too few, or
// more after its last), with `*out` empty. It never reads past the bytes nor
// writes past what it made, whatever they say: places are checked against the
// grid's size and the ints, chunks have to come in order, and what they'd make
// against PURR_GRID_BYTES_MOST, which the log names when it refuses them. On an
// open axis, places chosen to collide in the directory's hash are refused too,
// so the work is the bytes' and the cells'.
bool purr_grid_from_bytes(purr_list bytes, const purr_grid_shape *s, purr_grid_repair_fn repair, purr_grid *out);

// The same, of `size` bytes at `bytes` in C's memory: for C that has a grid's
// bytes as a file's or a packet's, and for the tests, whose bytes end where
// their allocation does.
bool purr_grid_from_memory(const uint8_t *bytes, size_t size, const purr_grid_shape *s, purr_grid_repair_fn repair,
                           purr_grid *out);

// For `repair`s: each part of a cell, at `b`, made its type's zero where it's
// no value of that type.
static inline void purr_cell_bool(uint8_t *b)
{
    if (*b > 1u) *b = 0u;
}

static inline void purr_cell_float(uint8_t *b)
{
    uint32_t v;
    __builtin_memcpy(&v, b, sizeof v);
    if ((v & 0x7F800000u) == 0x7F800000u) __builtin_memset(b, 0, sizeof v);
}

static inline void purr_cell_double(uint8_t *b)
{
    uint64_t v;
    __builtin_memcpy(&v, b, sizeof v);
    if ((v & 0x7FF0000000000000u) == 0x7FF0000000000000u) __builtin_memset(b, 0, sizeof v);
}

static inline void purr_cell_char(uint8_t *b)
{
    uint32_t v;
    __builtin_memcpy(&v, b, sizeof v);
    if (v > 0x10FFFFu || (v >= 0xD800u && v <= 0xDFFFu)) __builtin_memset(b, 0, sizeof v);
}
