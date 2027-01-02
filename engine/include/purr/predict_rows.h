#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "purr/jobs.h"
#include "purr/list.h"
#include "purr/player.h"
#include "purr/table.h"
#include "purr/tasks.h"

// Engine helpers shared by generated code for partial prediction
// (predictionRange and Prediction.Owned): byte-wise SIMD selection,
// reference-counted sparse row caches, lazy per-lane COW, far tagging,
// tag carry-over checks, and lane-wise near_same comparisons.

#define PURR_ROWS_CACHE_CAP 256u
#define PURR_NEAR_ROWS_CACHE_ABI 2u

// Read-only zero bytes for archetypes without purr_far in a shared system archetype table.
extern const uint8_t purr_zero_bytes[4096];

typedef struct purr_rows_filter {
    uint32_t column, need;
} purr_rows_filter;

typedef struct purr_rows_chunk {
    uint32_t rows, pass;
    bool ready;
    uint16_t selected[PURR_ROWS_CACHE_CAP];
} purr_rows_chunk;

typedef struct purr_rows_plan {
    uint32_t archetype, shift, filters, chunks, total_pass, active_chunks;
    bool all_ready;
    purr_rows_filter *filter;
    purr_page **pages;
    purr_rows_chunk *chunk;
} purr_rows_plan;

struct purr_rows_cache {
    uint32_t abi, plans, holders;
    purr_rows_plan *plan;
};

// Scans `bytes[0..n-1]` for entries with `(bytes[i] != 0) == nonzero`.
// - If `out != NULL`, writes up to `cap` matching indices into `out` and
//   returns the total number of matches in `[0..n)`.
// - If `out == NULL && cap == 1u`, stops at the first match and returns 1 (or 0).
// - If `out == NULL && cap == 0u`, returns the total match count.
uint32_t purr_bytes_select(const uint8_t *bytes, uint32_t n, bool nonzero, uint16_t *out, uint32_t cap);

static inline bool purr_bytes_all_nonzero(const uint8_t *const p, const uint32_t n)
{
    return purr_bytes_select(p, n, false, NULL, 1u) == 0u;
}

static inline bool purr_bytes_all_zero(const uint8_t *const p, const uint32_t n)
{
    return purr_bytes_select(p, n, true, NULL, 1u) == 0u;
}

// Sparse row-index cache helpers for partial prediction.
void purr_rows_plan_free(purr_rows_plan *p);
void purr_rows_cache_free(struct purr_rows_cache *cache);
void purr_rows_cache_share(struct purr_rows_cache **to, struct purr_rows_cache *from);
struct purr_rows_cache *purr_rows_cache_clone(const struct purr_rows_cache *src);
void purr_rows_plan_prepare(purr_rows_plan *p, uint32_t archetype, const purr_table *t, const purr_columns *c,
                            const purr_rows_filter *filter, uint32_t filters);
bool purr_rows_chunk_hold(purr_rows_plan *p, const purr_table *t, const purr_columns *c, uint32_t chunk);
void purr_rows_plan_scan_chunk(purr_rows_plan *p, const purr_table *t, const purr_columns *c, uint32_t chunk);
const purr_rows_chunk *purr_rows_cache_find(const struct purr_rows_cache *cache, uint32_t id, uint32_t archetype,
                                            const purr_table *t, const purr_columns *c, uint32_t chunk,
                                            const purr_rows_filter *filter, uint32_t filters);
uint32_t purr_rows_cache_work(const struct purr_rows_cache *cache, uint32_t id, const purr_table *t);
uint32_t purr_rows_cache_lower(const purr_rows_chunk *entry, uint32_t row);

// Lazy per-lane COW for rare cached chunks: only allocates a private page when
// a written lane value actually differs from the shared page.
void purr_lane_cow_own(purr_page **slot, uint32_t bytes, const uint8_t **in, uint8_t **out, uint32_t row,
                       const void *val, uint32_t width);

static inline __attribute__((always_inline)) void purr_lane_cow_4(purr_page **slot, const uint32_t bytes,
                                                                  const uint8_t **in, uint8_t **out, const uint32_t row,
                                                                  const void *val)
{
    uint8_t *dst = *out;
    if (__builtin_expect(dst != NULL, 1)) {
        memcpy(dst + (size_t)row * 4u, val, 4u);
        return;
    }
    uint32_t a, b;
    memcpy(&a, *in + (size_t)row * 4u, 4u);
    memcpy(&b, val, 4u);
    if (a == b) return;
    purr_lane_cow_own(slot, bytes, in, out, row, val, 4u);
}

static inline __attribute__((always_inline)) void purr_lane_cow_2(purr_page **slot, const uint32_t bytes,
                                                                  const uint8_t **in, uint8_t **out, const uint32_t row,
                                                                  const void *val)
{
    uint8_t *dst = *out;
    if (__builtin_expect(dst != NULL, 1)) {
        memcpy(dst + (size_t)row * 2u, val, 2u);
        return;
    }
    uint16_t a, b;
    memcpy(&a, *in + (size_t)row * 2u, 2u);
    memcpy(&b, val, 2u);
    if (a == b) return;
    purr_lane_cow_own(slot, bytes, in, out, row, val, 2u);
}

static inline __attribute__((always_inline)) void purr_lane_cow_1(purr_page **slot, const uint32_t bytes,
                                                                  const uint8_t **in, uint8_t **out, const uint32_t row,
                                                                  const void *val)
{
    uint8_t *dst = *out;
    if (__builtin_expect(dst != NULL, 1)) {
        dst[row] = *(const uint8_t *)val;
        return;
    }
    if ((*in)[row] == *(const uint8_t *)val) return;
    purr_lane_cow_own(slot, bytes, in, out, row, val, 1u);
}

// Per-table near/far eligibility scan for purr_predict_select (Range and Owned).
// When `need_far` is false, stops as soon as any near row is found.
void purr_predict_arch_flags(const purr_table *t, const purr_columns *cols, uint32_t far_col, bool need_far,
                             bool *has_near, bool *has_far);

// Parented row entry collected once per predict_far pass for hierarchy games.
typedef struct purr_far_kid {
    uint32_t arch, row, next;
    purr_entity e, parent;
} purr_far_kid;

// Builds a scratch-allocated row bitset marking every parented row in an archetype's
// intrusive `kids` list (head == UINT32_MAX when empty).
uint64_t *purr_predict_far_skip_bits(uint32_t row_count, uint32_t head, const purr_far_kid *kids);

// Chunk-wise far tagging helpers for Prediction.Owned and predictionRange.
// Each computes the exact same answer per row as generated `purr_predict_row`
// (box bounds for Range, direct Owner column or unowned archetype for Owned)
// and is only emitted when no custom per-object filter overrides `purr_predict_row`.
bool purr_predict_far_all(purr_table *t, const purr_columns *cols, uint32_t far_col);
// By what a game's own filters say of each row (`says`, purr/filtered.h), and the rows none matches as they are: `rest` is how
// many of those there are, for the loops here, which purr_predict_far_skip_said has leave the others out
bool purr_predict_far_said(purr_table *t, const purr_columns *cols, uint32_t far_col, const uint8_t *says, uint32_t own_col,
                           uint32_t own_sp, purr_player_set *near, uint32_t *rest);
void purr_predict_far_skip_said(uint64_t *skip_bits, const uint8_t *says, uint32_t rows);
bool purr_predict_far_all_skip(purr_table *t, const purr_columns *cols, uint32_t far_col, const uint64_t *skip_bits);
bool purr_predict_far_owned_col(purr_table *t, const purr_columns *cols, uint32_t far_col, uint32_t own_col,
                                uint32_t own_sp, purr_player_id player, purr_player_set *near);
bool purr_predict_far_owned_col_skip(purr_table *t, const purr_columns *cols, uint32_t far_col, uint32_t own_col,
                                     uint32_t own_sp, purr_player_id player, purr_player_set *near,
                                     const uint64_t *skip_bits);
bool purr_predict_far_box_f32(purr_table *t, const purr_columns *cols, uint32_t far_col, uint32_t col_x, uint32_t dims,
                              uint32_t owned, const double lo[3], const double hi[3], uint64_t since, uint64_t clock,
                              uint32_t own_col, uint32_t own_sp, purr_player_set *near);
bool purr_predict_far_box_f32_skip(purr_table *t, const purr_columns *cols, uint32_t far_col, uint32_t col_x,
                                   uint32_t dims, uint32_t owned, const double lo[3], const double hi[3],
                                   uint64_t since, uint64_t clock, uint32_t own_col, uint32_t own_sp,
                                   purr_player_set *near, const uint64_t *skip_bits);
bool purr_predict_far_none_skip(purr_table *t, const purr_columns *cols, uint32_t far_col, uint32_t own_col,
                                uint32_t own_sp, purr_player_set *near, const uint64_t *skip_bits);

// Entities, by the low bits of their lineage: one may seem to be in the set that isn't, and never the other way round
typedef struct purr_far_set {
    uint64_t bits[1024];
} purr_far_set;
static inline void purr_far_set_add(purr_far_set *set, const purr_entity e)
{
    set->bits[e.lineage >> 6 & 1023u] |= 1ull << (e.lineage & 63u);
}
// A table's entities that aren't tagged
void purr_predict_far_near(const purr_table *t, const purr_columns *cols, uint32_t far_col, purr_far_set *set);
// The table's first row from `row` on that's tagged and has one of the set in the Entity field whose four lanes begin at
// `first`, or with `both` one that isn't tagged. The table's count after the last
uint32_t purr_predict_far_part(const purr_table *t, const purr_columns *cols, uint32_t far_col, uint32_t first,
                               const purr_far_set *set, bool both, uint32_t row);

// Tag carry-over page identity checks for Prediction.Owned.
bool purr_predict_same_cols(const purr_table *a, const purr_table *b, const purr_columns *cols, uint32_t pres_col,
                            uint32_t first_col, uint32_t lane_count);
// The first row from `from` on in chunk `c` of `a` that `b` hasn't the same in the same place, by its entity and those columns,
// or as many as the chunk has
uint32_t purr_predict_row_changed(const purr_table *a, const purr_table *b, const purr_columns *cols, uint32_t c, uint32_t from,
                                  uint32_t pres_col, uint32_t first_col, uint32_t lane_count);
// Whether chunk `c` of both has the very same rows, and pages of those columns
static inline bool purr_predict_same_chunk(const purr_table *a, const purr_table *b, const purr_columns *cols, const uint32_t c,
                                           const uint32_t pres_col, const uint32_t first_col, const uint32_t lane_count)
{
    if (c >= b->chunks || purr_table_rows(a, cols->shift, c) != purr_table_rows(b, cols->shift, c)) return false;
    const size_t base = (size_t)c * cols->count;
    if (a->pages[base] != b->pages[base]) return false;
    if (pres_col != UINT32_MAX && a->pages[base + pres_col] != b->pages[base + pres_col]) return false;
    for (uint32_t k = 0u; k < lane_count; k++) if (a->pages[base + first_col + k] != b->pages[base + first_col + k]) return false;
    return true;
}
bool purr_predict_same_list(const purr_heaps *ha, purr_list a, const purr_heaps *hb, purr_list b, uint32_t elem_size);
bool purr_near_same_list_bytes(const purr_heaps *ha, purr_list a, const purr_heaps *hb, purr_list b, uint32_t size);

// Row collection and lane-wise comparisons for near_same and purr_local_correct.
uint32_t purr_near_collect(const purr_entity *ent, const uint8_t *tags, uint32_t n, bool whole, uint16_t *out,
                           uint32_t cap);
bool purr_table_chunk_diff(const purr_table *s, const purr_table *t, const purr_columns *cols, uint32_t chunk,
                           uint32_t skip_col);
uint32_t purr_near_filter_same_ent(const purr_entity *ent, const purr_entity *ent2, uint32_t n2, const uint8_t *tags,
                                   const uint16_t *idx, uint32_t count, bool whole, uint16_t *out, uint32_t cap);
uint32_t purr_near_union(const uint16_t *a, uint32_t na, const uint16_t *b, uint32_t nb, uint16_t *out);
uint32_t purr_bytes_either_zero(const uint8_t *a, const uint8_t *b, uint32_t n, uint16_t *out, uint32_t cap);
bool purr_near_same_lane(const uint8_t *x, const uint8_t *y, uint32_t width, const purr_entity *ent,
                         const uint8_t *tags, const uint16_t *idx, uint32_t count, bool whole);
bool purr_near_same_range(const purr_table *s, const purr_table *t, const purr_columns *cols, uint32_t chunk,
                          uint32_t first, uint32_t cols_n, const purr_entity *ent, const uint8_t *tags,
                          const uint16_t *idx, uint32_t count, bool whole);

// Chunk-level far component and sparse presence merging for purr_draw_reads.
// Shares confirmed pages directly on all-far chunks and copies only far rows in mixed chunks.
bool purr_draw_far_presence(purr_table *dt, const purr_table *st, const purr_table *qt, const purr_columns *cols,
                            uint32_t far_col, uint32_t pres_col);
bool purr_draw_far_component_differs(const purr_table *wt, const purr_table *qt, const purr_columns *cols,
                                     uint32_t far_col, uint32_t comp_col, uint32_t lanes);
void purr_draw_far_component(purr_table *dt, const purr_table *qt, const purr_columns *cols,
                             const purr_entities *q_ents, uint32_t arch, uint32_t far_col, uint32_t comp_col,
                             uint32_t lanes, bool sparse);
// ...but for the rows that differ and `waits` says may
bool purr_near_same_range_but(const purr_table *s, const purr_table *t, const purr_columns *cols, uint32_t chunk,
                              uint32_t first, uint32_t cols_n, const purr_entity *ent, const uint8_t *tags,
                              const uint16_t *idx, uint32_t count, bool whole,
                              bool (*waits)(void *context, purr_entity e), void *context);
bool purr_near_same_presence(const uint8_t *here, const uint8_t *there, const purr_entity *ent, const uint8_t *tags,
                             const uint16_t *idx, uint32_t count, bool whole);
typedef struct purr_row_pair {
    uint32_t rx, ry;
} purr_row_pair;

bool purr_same_row_plain(const purr_table *x, const purr_table *y, const purr_columns *cols, uint32_t far_col,
                         uint32_t row_x, uint32_t row_y);
bool purr_same_rows_plain(const purr_table *x, const purr_table *y, const purr_columns *cols, uint32_t far_col,
                          const purr_row_pair *pairs, uint32_t count);

// Whether what waits in two worlds is the same but for what isn't predicted, and goes on in the same order. When a task
// started is its world's own count of them: one of something far that started in the confirmed world alone moves those
// after it on, which says nothing of what is near.
#define PURR_NEAR_TASK_OWN 1u   // Changes its owner alone: one of something far went on in the confirmed world only
#define PURR_NEAR_TASK_BYTES 2u // Its frame is the same where its bytes are
typedef struct purr_near_tasks {
    const void *predicted, *confirmed;
    const purr_task_tables *tables;
    const uint8_t *kinds; // PURR_NEAR_TASK_* of each
    bool counted;         // When it started is used for more than the order: it has to be the same
    bool (*far)(void *context, purr_entity owner); // Whether the predicted world has it, and far
    // Whether the two tasks are the same, where `same` says so of all but their frames and when they started
    bool (*same)(void *context, uint32_t kind, const purr_task *a, const purr_task *b, bool same);
    void *context;
} purr_near_tasks;
bool purr_near_same_tasks(const purr_near_tasks *of);

// Pieced-lane begin variant for near-filtered systems: when `!apart` and the
// page is shared, keeps `was` so `purr_table_lanes_end_pieces` restores the
// shared page if no near row changed it. Plain systems keep using
// `purr_table_lanes_begin_pieces`.
void purr_table_lanes_begin_pieces_copied(purr_table *t, const purr_columns *c, uint32_t chunk, uint32_t first,
                                          uint32_t lanes, bool apart);
