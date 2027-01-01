#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "purr/grid.h"
#include "purr/heap.h"
#include "purr/list.h"
#include "purr/map.h"
#include "purr/text.h"

// The intake check: every handle a
// world taken in as bytes holds, whole or as a delta, checked once it's in and
// before anything reads it. A handle a field holds names a block of its
// world's heap of the field's owner (any run's) that's handed out, whose
// header fits the field's kind, and that nothing else in the world names; or
// a value of the pack, inside it. A world that holds anything else is refused,
// as one whose places don't hold together is.
//
// purrc generates the walk (purr_world_intake, purr_local_intake): every field
// of the world that can hold a handle, and what lists, maps and grids hold,
// through the functions below. It runs at the end of the world's unpack,
// whole or delta, and tests call it on a world as it is.
//
// Its marks, a bit for each 16 bytes of every heap of the world, are made as
// the walk begins and freed as it ends (purr_intake_end), whether the world is
// taken in or not. No world keeps any: nothing that runs in a tick, and no
// world that never comes from bytes, pays for them.

typedef struct purr_intake {
    const purr_heaps *heaps;
    bool ok;             // False from the first refusal on
    const char *refused; // Why (a constant), for messages and tests
    uint64_t refused_at; // ...and the handle or offset
    // By heap number (its slot times PURR_HEAP_RUNS, plus its run): a bit for each 16 bytes of its places, set
    // where a block is free, waiting to be freed, or named by what the walk has been through; and where an asset
    // list's block is one its heap's assets know (NULL for a heap with none). NULL for a heap that isn't made.
    uint64_t **marks;
    uint64_t **leases;
    uint32_t numbers;
    uint64_t named; // Blocks named: by fields, elements, entries, a list's chunks, a grid's directory and chunks
    // With `keeps`, each mark a name set, in order, for purr_intake_forget
    bool keeps;
    struct purr_intake_name *names;
    uint32_t names_count, names_room;
} purr_intake;

typedef struct purr_intake_name {
    uint64_t offset;
    uint32_t number;
} purr_intake_name;

// What a world's heaps hold, as an intake leaves them: the blocks handed out (those waiting to be freed among
// them), those waiting to be freed, and those the walk named. Handed out, not waiting and named by nothing is the
// rest: taken in, as nothing reads it.
typedef struct purr_intake_counts {
    uint64_t out;
    uint64_t waiting;
    uint64_t named;
} purr_intake_counts;

// Begins the walk of a world's heaps (NULL: a world with none): its marks made, and each heap's free blocks
// checked to be zeros, as what the heap hands out again (a delta's pages are as their bytes say).
void purr_intake_begin(purr_intake *in, const purr_heaps *heaps);
// After a complete successful walk of a private migrated world only. Release every block with no
// remaining owner and rewrite the heap suffix of its packed bytes. Always finish with purr_intake_end.
bool purr_intake_reclaim(purr_intake *in, uint8_t *bytes, uint32_t *size, uint32_t heap_at);
// With `keeps`: no block it went through since it had named `kept` of them (names_count) is named any more, so a value it
// read can be read again.
void purr_intake_forget(purr_intake *in, uint32_t kept);
// Ends it, the marks freed: whether nothing was refused. `counts` (or NULL) gets what the heaps hold.
bool purr_intake_end(purr_intake *in, purr_intake_counts *counts);
void purr_intake_refuse(purr_intake *in, const char *why, uint64_t at);

// Where a list's elements are, for the walk to go through them with purr_intake_at: side by side, or in
// chunks of `heap`, and the `where` their own handles must say: the list's, or PURR_IN_SCRATCH for those of
// the pack's and an asset's, whose elements can name the pack alone.
typedef struct purr_intake_list_at {
    const uint8_t *elements;
    const uint64_t *chunks;
    const purr_heap *heap;
    uint32_t per;
    uint32_t where;
} purr_intake_list_at;

static inline const void *purr_intake_at(const purr_intake_list_at *v, const uint32_t i, const uint32_t size)
{
    if (v->elements) return v->elements + (size_t)i * size;
    const uint64_t chunk = v->chunks[i / v->per];
    const purr_page *p = v->heap->page[chunk >> PURR_HEAP_PAGE_SHIFT];
    return (const uint8_t *)purr_page_data(p) + (size_t)(chunk - ((uint64_t)p->first << PURR_HEAP_PAGE_SHIFT))
         + sizeof(purr_block) + (size_t)(i % v->per) * size;
}

// A field's text, list, map or grid, at `where` (its owner's: PURR_WHERE(world, id), any run): checked, and its
// blocks named. A list's and a map's return how many elements, or entries, `v` has for the walk to go through:
// none once anything is refused.
void purr_intake_text(purr_intake *in, purr_handle at, uint32_t where);
uint32_t purr_intake_list(purr_intake *in, purr_handle at, uint32_t where, uint32_t size, purr_intake_list_at *v);
uint32_t purr_intake_map(purr_intake *in, const purr_map *m, uint32_t where, uint32_t entry_size, purr_intake_list_at *v);
void purr_intake_grid(purr_intake *in, purr_handle at, uint32_t where, const purr_grid_shape *s);

// For intake.c (heap.c has the heaps' insides): a world's handle's block, checked to be one handed out that the
// walk hasn't named yet, then named; and a block of the same heap by its offset, as a list's chunks and a grid's
// are. With `header`, its header's class is its place's, as every block's but a grid's chunk's is while it's out.
typedef struct purr_intake_block {
    const purr_block *b;
    const purr_heap *heap;
    uint64_t offset;
    uint32_t number;
    uint32_t size_class; // Its place's
    uint64_t room;       // Its bytes after its header
} purr_intake_block;
bool purr_intake_take(purr_intake *in, purr_handle at, uint32_t where, purr_intake_block *out);
bool purr_intake_take_in(purr_intake *in, const purr_heap *heap, uint32_t number, uint64_t offset, bool header,
                         purr_intake_block *out);
// Whether an asset list's block is one its heap's assets know (purr_asset_validate_heap checked each they know).
bool purr_intake_leased(const purr_intake *in, const purr_intake_block *k);

// For tests: the world the last intake of this process refused, and why (NULL: none since the last ask), so a
// test of a forged world can say what refused it. Then cleared.
const char *purr_intake_last_refusal(uint64_t *at);
