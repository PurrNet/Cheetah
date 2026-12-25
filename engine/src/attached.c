#include "purr/attached.h"

#include <stdlib.h>
#include <string.h>

#include "purr/jobs.h"
#include "purr/page.h"

// Derived local index. Entity bits never determine allocation sizes.
static uint32_t index_slot(const purr_attached *a, const purr_entity e)
{
    return purr_attached_hash(e) & (a->indexed - 1u);
}

static void mark(purr_attached *a, const purr_entity e)
{
    const uint32_t at = purr_attached_hash(e) & (a->marked - 1u);
    a->marks[at >> 6] |= UINT64_C(1) << (at & 63u);
}

// An entity's row by the index alone: only rows the index holds.
static uint32_t find_indexed(const purr_attached *a, const purr_columns *c, const purr_entity e)
{
    if (!a->indexed) return PURR_ATTACHED_NONE;
    for (uint32_t at = index_slot(a, e);; at = (at + 1u) & (a->indexed - 1u)) {
        const uint32_t row = a->index[at];
        if (!row) return PURR_ATTACHED_NONE;
        if (purr_entity_equal(purr_attached_entity(a, c, row - 1u), e)) return row - 1u;
    }
}

// The row this thread last found, in whichever table. Views go through a
// table's entities in order, and what's kept for them was first written in
// that order too, so the next entity's row is most often the next row; and a
// loop that makes rows ready and then runs them asks for the same one twice.
// A row that holds the entity is its row (an entity has one), so the guess is
// checked against the row, never trusted: a wrong one costs two reads.
static PURR_THREAD_LOCAL uint32_t row_hint;

uint32_t purr_attached_find(const purr_attached *a, const purr_columns *c, const purr_entity e)
{
    if (!a->indexed) return PURR_ATTACHED_NONE;
    const uint32_t hint = row_hint;
    for (uint32_t k = 0; k < 2u; k++) {
        const uint32_t row = hint + k;
        if (row >= hint && row < a->rows.count && purr_entity_equal(purr_attached_entity(a, c, row), e)) {
            row_hint = row;
            return row;
        }
    }
    const uint32_t row = find_indexed(a, c, e);
    if (row != PURR_ATTACHED_NONE) row_hint = row;
    return row;
}

static void insert_row(purr_attached *a, const purr_columns *c, const uint32_t row)
{
    uint32_t at = index_slot(a, purr_attached_entity(a, c, row));
    while (a->index[at]) at = (at + 1u) & (a->indexed - 1u);
    a->index[at] = row + 1u;
}

// Marks for the index's size, 16 a place of it, so of the entities with no row one in 32 or fewer reads as having one
static void mark_rows(purr_attached *a, const purr_columns *c, const uint32_t rows)
{
    const uint32_t wanted = a->indexed < (1u << 27) ? a->indexed * 16u : 1u << 31;
    if (wanted != a->marked) {
        free(a->marks);
        a->marks = purr_alloc_zeroed(wanted / 64u, sizeof *a->marks);
        a->marked = wanted;
    } else {
        memset(a->marks, 0, wanted / 64u * sizeof *a->marks);
    }
    a->gone = 0;
    for (uint32_t i = 0; i < rows; i++) mark(a, purr_attached_entity(a, c, i));
}

static void index_row(purr_attached *a, const purr_columns *c, const uint32_t row)
{
    if (((uint64_t)row + 1u) * 2u > a->indexed) {
        const uint32_t old = a->indexed;
        if (old > UINT32_MAX / 2u) purr_out_of_memory();
        a->indexed = old ? old * 2u : 16u;
        free(a->index);
        a->index = purr_alloc_zeroed(a->indexed, sizeof *a->index);
        for (uint32_t i = 0; i < row; i++) insert_row(a, c, i);
        mark_rows(a, c, row);
    }
    insert_row(a, c, row);
    mark(a, purr_attached_entity(a, c, row));
}

uint32_t purr_attached_add(purr_attached *a, const purr_columns *c, const purr_entity e)
{
    const uint32_t row = purr_table_add(&a->rows, c);
    *(purr_entity *)purr_table_cell(&a->rows, c, row, 0) = e;
    index_row(a, c, row);
    return row;
}

// A task of purr_attached_kept_all: KEPT_PER rows, each found as purr_attached_find finds it (its own thread's hint)
#define KEPT_PER 4096u
typedef struct kept_all {
    const purr_attached *a;
    const purr_columns *c;
    const uint8_t *rows;
    size_t stride, entity_at;
    uint32_t count;
    bool missing; // Written by any task that met a row with none here, read after the loop
} kept_all;

static void kept_task(void *context, const uint32_t task)
{
    kept_all *k = context;
    const uint32_t from = task * KEPT_PER, to = k->count - from < KEPT_PER ? k->count : from + KEPT_PER;
    for (uint32_t i = from; i < to; i++) {
        const uint8_t *row = k->rows + (size_t)i * k->stride;
        purr_entity e;
        memcpy(&e, row + k->entity_at, sizeof e);
        if (purr_attached_find(k->a, k->c, e) == PURR_ATTACHED_NONE) {
            __atomic_store_n(&k->missing, true, __ATOMIC_RELAXED);
            return;
        }
    }
}

bool purr_attached_kept_all(const purr_attached *a, const purr_columns *c, const void *rows, const size_t stride, const size_t entity_at,
                            const uint32_t count)
{
    if (!count) return true;
    if (a->rows.count < count) return false; // Fewer rows here than entities asked of: some have none
    kept_all k = {a, c, rows, stride, entity_at, count, false};
    // A row costs a find, which its hint makes a few reads (purr_parallel_for weighs that against the threads)
    purr_parallel_for((count + KEPT_PER - 1u) / KEPT_PER, kept_task, &k, (uint64_t)count * 8u);
    return !__atomic_load_n(&k.missing, __ATOMIC_ACQUIRE);
}

void purr_attached_remove(purr_attached *a, const purr_columns *c, const uint32_t row)
{
    const purr_entity e = purr_attached_entity(a, c, row);
    uint32_t at = index_slot(a, e);
    while (a->index[at] != row + 1u) at = (at + 1u) & (a->indexed - 1u);
    a->index[at] = 0;
    // Reinsert the following cluster after deletion; keys remain exact.
    for (uint32_t next = (at + 1u) & (a->indexed - 1u); a->index[next]; next = (next + 1u) & (a->indexed - 1u)) {
        const uint32_t moved = a->index[next] - 1u;
        a->index[next] = 0;
        insert_row(a, c, moved);
    }
    const uint32_t last = a->rows.count - 1u;
    if (row != last) {
        at = index_slot(a, purr_attached_entity(a, c, last));
        while (a->index[at] != last + 1u) at = (at + 1u) & (a->indexed - 1u);
        a->index[at] = row + 1u;
    }
    purr_table_remove_row(&a->rows, c, row);
    if (++a->gone > a->indexed / 2u) mark_rows(a, c, a->rows.count);
}

void purr_attached_free(purr_attached *a, const purr_columns *c)
{
    purr_table_free(&a->rows, c);
    free(a->index);
    free(a->marks);
    memset(a, 0, sizeof *a);
}

uint32_t purr_attached_packed_size(const purr_attached *a, const purr_columns *c)
{
    return purr_table_packed_size(&a->rows, c);
}

void purr_attached_pack(const purr_attached *a, const purr_columns *c, purr_writer *w)
{
    purr_table_pack(&a->rows, c, w);
}

bool purr_attached_unpack(purr_attached *a, const purr_columns *c, purr_reader *r)
{
    if (!purr_table_unpack(&a->rows, c, r)) return false;
    for (uint32_t row = 0; row < a->rows.count; row++) {
        const purr_entity e = purr_attached_entity(a, c, row);
        // (By the index, which holds the rows before this one: a guessed row would be this row itself)
        if (purr_entity_is_null(e) || find_indexed(a, c, e) != PURR_ATTACHED_NONE) {
            purr_attached_free(a, c);
            return false;
        }
        index_row(a, c, row);
    }
    return true;
}
