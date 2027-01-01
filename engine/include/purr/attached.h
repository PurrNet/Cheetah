#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/entity.h"
#include "purr/net.h"
#include "purr/table.h"

// State one world keeps for another world's entities: the local fields of the
// match's components, which are this machine's.
// Generated code calls these with each one's purr_columns.
//
// It's a table with two columns: the entity each row is of, and its value,
// which is one column, so code reads and writes a value where it is. A row is
// found from its entity's handle. Only entities something was kept for have a
// row, so what's kept costs nothing for the others.
//
// The entities are another world's, so nothing here says whether they're
// alive: whoever keeps the rows takes out the ones whose entities are gone.
// Distinct logical entities can both have rows, even when their worlds use
// different private storage slots.

typedef struct purr_attached {
    purr_table rows;     // Column 0: the entity each row is of. Column 1: its value
    uint32_t *index;     // Open-addressed exact logical keys, storing row + 1
    uint32_t indexed;    // Power-of-two index capacity
    uint32_t marked;     // `marks` has a bit less than this many, a power of two
    uint64_t *marks;     // A bit by each row's hash, left where a row went until they're made again
    uint32_t gone;       // How many rows went since
} purr_attached;

#define PURR_ATTACHED_NONE 0xFFFFFFFFu

// Not purr_entity_hash, which goes byte by byte: views ask this of every entity they draw, and most have no row
static inline uint32_t purr_attached_hash(const purr_entity e)
{
    const uint64_t mixed = (e.birth ^ (e.lineage >> 32 | e.lineage << 32)) * UINT64_C(0x9E3779B97F4A7C15);
    return (uint32_t)(((mixed ^ mixed >> 32 ^ e.lineage) * UINT64_C(0xD6E8FEB86659FD93)) >> 32);
}

// Whether an entity may have a row: false only where it has none. For a loop
// over entities of which few have one, before it asks purr_attached_find.
static inline bool purr_attached_may_have(const purr_attached *a, const purr_entity e)
{
    if (!a->marked) return false;
    const uint32_t at = purr_attached_hash(e) & (a->marked - 1u);
    return a->marks[at >> 6] >> (at & 63u) & 1u;
}

// The entity a row is of.
static inline purr_entity purr_attached_entity(const purr_attached *a, const purr_columns *c, const uint32_t row)
{
    return *(const purr_entity *)purr_table_get(&a->rows, c, row, 0);
}

// An entity's row, or PURR_ATTACHED_NONE when nothing is kept for it.
uint32_t purr_attached_find(const purr_attached *a, const purr_columns *c, purr_entity e);

// A row's value, to read, and to change.
static inline const void *purr_attached_get(const purr_attached *a, const purr_columns *c, const uint32_t row)
{
    return purr_table_get(&a->rows, c, row, 1);
}

static inline void *purr_attached_cell(purr_attached *a, const purr_columns *c, const uint32_t row)
{
    return purr_table_cell(&a->rows, c, row, 1);
}

// A new row for `e`, which has none, its value zeroed: its number.
uint32_t purr_attached_add(purr_attached *a, const purr_columns *c, purr_entity e);

// The same where code holds a cell while it adds rows (purr_table_stay): a view goes on with its own local fields, or
// with a row's, while a loop inside makes those of entities that have none yet.
static inline uint32_t purr_attached_add_still(purr_attached *a, const purr_columns *c, const purr_entity e)
{
    const uint32_t row = purr_attached_add(a, c, e);
    purr_table_stay(&a->rows, c);
    return row;
}

// Whether each of `count` rows of a view's query (at `rows`, `stride` bytes
// apart, the entity at `entity_at` in each) has a row here, so that none need
// be made: asked on the frame's threads (purr_parallel_for, purr/jobs.h).
// A view's parallel loop asks it before making its rows' local fields ready
// one at a time, as nothing of this machine's is made on a thread, and does
// that only where it's false: from a frame after the first, it's true.
bool purr_attached_kept_all(const purr_attached *a, const purr_columns *c, const void *rows, size_t stride, size_t entity_at,
                            uint32_t count);

// Takes a row out, moving the last row into its place. Release what its value
// holds first.
void purr_attached_remove(purr_attached *a, const purr_columns *c, uint32_t row);

// Lets go of its rows, leaving it empty.
void purr_attached_free(purr_attached *a, const purr_columns *c);

// Its rows as bytes, as a table's (purr_table_pack), to carry local state
// over to another build. Reading them back into an empty one is false when
// the bytes aren't its rows, or two rows are of one entity.
uint32_t purr_attached_packed_size(const purr_attached *a, const purr_columns *c);
void purr_attached_pack(const purr_attached *a, const purr_columns *c, purr_writer *w);
bool purr_attached_unpack(purr_attached *a, const purr_columns *c, purr_reader *r);
