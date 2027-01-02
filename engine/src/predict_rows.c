#include "purr/predict_rows.h"

#include <stdlib.h>
#include <string.h>

#include "purr/filtered.h"
#include "purr/text.h"

// See purr/predict_rows.h.

const uint8_t purr_zero_bytes[4096] = {0};

uint32_t purr_bytes_select(const uint8_t *const bytes, const uint32_t n, const bool nonzero, uint16_t *const out,
                           const uint32_t cap)
{
    const bool any_only = !out && cap == 1u;
    uint32_t pass = 0u, i = 0u;
#if defined(__SSE2__) || defined(__wasm_simd128__)
    typedef unsigned char purr_b16 __attribute__((vector_size(16)));
    typedef signed char purr_s16 __attribute__((vector_size(16)));
    for (; i + 16u <= n; i += 16u) {
        purr_b16 v;
        memcpy(&v, bytes + i, 16u);
        const purr_s16 m = nonzero ? (purr_s16)(v != (purr_b16){0}) : (purr_s16)(v == (purr_b16){0});
#if defined(__SSE2__)
        uint32_t bits = (uint32_t)__builtin_ia32_pmovmskb128(m);
#else
        uint32_t bits = (uint32_t)__builtin_wasm_bitmask_i8x16(m);
#endif
        if (!bits) continue;
        if (any_only) return 1u;
        if (!out) {
            pass += (uint32_t)__builtin_popcount(bits);
            continue;
        }
        if (bits == 0xFFFFu) {
            if (pass + 16u <= cap) {
                for (uint32_t k = 0u; k < 16u; k++) out[pass + k] = (uint16_t)(i + k);
            } else if (pass < cap) {
                for (uint32_t k = 0u; pass + k < cap; k++) out[pass + k] = (uint16_t)(i + k);
            }
            pass += 16u;
            continue;
        }
        while (bits && pass < cap) {
            out[pass++] = (uint16_t)(i + (uint32_t)__builtin_ctz(bits));
            bits &= bits - 1u;
        }
        if (bits) pass += (uint32_t)__builtin_popcount(bits);
    }
#else
    // Eight at a time past those that have none, which is most of them where little is near
    for (; i + 8u <= n; i += 8u) {
        uint64_t v;
        memcpy(&v, bytes + i, 8u);
        if (nonzero ? !v : !((v - UINT64_C(0x0101010101010101)) & ~v & UINT64_C(0x8080808080808080))) continue;
        if (any_only) return 1u;
        for (uint32_t k = i; k < i + 8u; k++) {
            if ((bytes[k] != 0u) != nonzero) continue;
            if (out && pass < cap) out[pass] = (uint16_t)k;
            pass++;
        }
    }
#endif
    for (; i < n; i++) {
        if ((bytes[i] != 0u) == nonzero) {
            if (any_only) return 1u;
            if (out && pass < cap) out[pass] = (uint16_t)i;
            pass++;
        }
    }
    return pass;
}

void purr_rows_plan_free(purr_rows_plan *p)
{
    for (size_t i = 0; i < (size_t)p->chunks * p->filters; i++) purr_page_release(p->pages[i], 1u);
    free(p->filter);
    free(p->pages);
    free(p->chunk);
    memset(p, 0, sizeof *p);
}

void purr_rows_cache_free(struct purr_rows_cache *cache)
{
    if (!cache) return;
    if (__atomic_sub_fetch(&cache->holders, 1u, __ATOMIC_ACQ_REL) != 0u) return;
    for (uint32_t i = 0u; i < cache->plans; i++) purr_rows_plan_free(&cache->plan[i]);
    free(cache->plan);
    free(cache);
}

void purr_rows_cache_share(struct purr_rows_cache **to, struct purr_rows_cache *from)
{
    if (*to == from) return;
    if (from && from->abi == PURR_NEAR_ROWS_CACHE_ABI
        && __atomic_load_n(&from->holders, __ATOMIC_RELAXED) != UINT32_MAX) {
        __atomic_fetch_add(&from->holders, 1u, __ATOMIC_RELAXED);
        purr_rows_cache_free(*to);
        *to = from;
        return;
    }
    purr_rows_cache_free(*to);
    *to = NULL;
}

struct purr_rows_cache *purr_rows_cache_clone(const struct purr_rows_cache *src)
{
    struct purr_rows_cache *dst = purr_alloc_zeroed(1u, sizeof *dst);
    dst->abi = PURR_NEAR_ROWS_CACHE_ABI;
    dst->plans = src->plans;
    dst->holders = 1u;
    dst->plan = purr_alloc_zeroed(src->plans, sizeof *dst->plan);
    for (uint32_t i = 0u; i < src->plans; i++) {
        const purr_rows_plan *sp = &src->plan[i];
        purr_rows_plan *dp = &dst->plan[i];
        if (!sp->filters && !sp->chunks) continue;
        dp->archetype = sp->archetype;
        dp->shift = sp->shift;
        dp->filters = sp->filters;
        dp->chunks = sp->chunks;
        dp->total_pass = sp->total_pass;
        dp->active_chunks = sp->active_chunks;
        dp->all_ready = sp->all_ready;
        if (sp->filters) {
            dp->filter = purr_alloc_zeroed(sp->filters, sizeof *dp->filter);
            memcpy(dp->filter, sp->filter, (size_t)sp->filters * sizeof *dp->filter);
        }
        if (sp->chunks) {
            dp->chunk = purr_alloc_zeroed(sp->chunks, sizeof *dp->chunk);
            memcpy(dp->chunk, sp->chunk, (size_t)sp->chunks * sizeof *dp->chunk);
            dp->pages = purr_alloc_zeroed((size_t)sp->chunks * sp->filters, sizeof *dp->pages);
            for (uint32_t c = 0u; c < sp->chunks; c++) {
                purr_page *const *sh = sp->pages + (size_t)c * sp->filters;
                purr_page **dh = dp->pages + (size_t)c * sp->filters;
                bool ok = true;
                for (uint32_t f = 0u; f < sp->filters; f++) {
                    if (!sh[f]) continue;
                    if (purr_page_refs(sh[f]) == UINT32_MAX) {
                        ok = false;
                        break;
                    }
                    purr_page_retain(sh[f]);
                    dh[f] = sh[f];
                }
                if (!ok) {
                    for (uint32_t f = 0u; f < sp->filters; f++) {
                        purr_page_release(dh[f], 1u);
                        dh[f] = NULL;
                    }
                    dp->chunk[c].ready = false;
                    dp->chunk[c].pass = 0u;
                    dp->all_ready = false;
                }
            }
        }
    }
    return dst;
}

void purr_rows_plan_prepare(purr_rows_plan *p, const uint32_t archetype, const purr_table *t, const purr_columns *c,
                            const purr_rows_filter *filter, const uint32_t filters)
{
    if (p->archetype != archetype || p->shift != c->shift || p->filters != filters
        || memcmp(p->filter, filter, (size_t)filters * sizeof *filter)) {
        purr_rows_plan_free(p);
        p->archetype = archetype;
        p->shift = c->shift;
        p->filters = filters;
        p->filter = purr_alloc_zeroed(filters, sizeof *p->filter);
        memcpy(p->filter, filter, (size_t)filters * sizeof *p->filter);
    }
    if (p->chunks == t->chunks) return;
    if (filters && (size_t)t->chunks > SIZE_MAX / sizeof *p->pages / filters) purr_out_of_memory();
    purr_rows_chunk *chunk = t->chunks ? purr_alloc_zeroed(t->chunks, sizeof *chunk) : NULL;
    purr_page **pages = t->chunks ? purr_alloc_zeroed((size_t)t->chunks * filters, sizeof *pages) : NULL;
    const uint32_t keep = p->chunks < t->chunks ? p->chunks : t->chunks;
    if (keep) {
        memcpy(chunk, p->chunk, (size_t)keep * sizeof *chunk);
        memcpy(pages, p->pages, (size_t)keep * filters * sizeof *pages);
    }
    for (size_t i = (size_t)keep * filters; i < (size_t)p->chunks * filters; i++) purr_page_release(p->pages[i], 1u);
    free(p->chunk);
    free(p->pages);
    p->chunk = chunk;
    p->pages = pages;
    p->chunks = t->chunks;
}

bool purr_rows_chunk_hold(purr_rows_plan *p, const purr_table *t, const purr_columns *c, const uint32_t chunk)
{
    purr_rows_chunk *entry = &p->chunk[chunk];
    purr_page **held = p->pages + (size_t)chunk * p->filters;
    const uint32_t rows = purr_table_rows(t, c->shift, chunk);
    bool same = entry->ready && entry->rows == rows;
    for (uint32_t f = 0u; same && f < p->filters; f++)
        same = held[f] == t->pages[(size_t)chunk * c->count + p->filter[f].column];
    if (same) return false;
    for (uint32_t f = 0u; f < p->filters; f++) {
        purr_page_release(held[f], 1u);
        held[f] = NULL;
    }
    entry->ready = false;
    entry->rows = rows;
    entry->pass = 0u;
    for (uint32_t f = 0u; f < p->filters; f++) {
        purr_page *page = t->pages[(size_t)chunk * c->count + p->filter[f].column];
        if (purr_page_refs(page) == UINT32_MAX) {
            for (uint32_t k = 0u; k < f; k++) {
                purr_page_release(held[k], 1u);
                held[k] = NULL;
            }
            return false; // A cache must never wrap a page's reference count.
        }
        purr_page_retain(page);
        held[f] = page;
    }
    return true;
}

void purr_rows_plan_scan_chunk(purr_rows_plan *p, const purr_table *t, const purr_columns *c, const uint32_t chunk)
{
    purr_rows_chunk *const entry = &p->chunk[chunk];
    if (p->filters == 1u) {
        const uint8_t *const first = purr_table_column(t, c, chunk, p->filter[0].column);
        entry->pass = purr_bytes_select(first, entry->rows, p->filter[0].need != 0u, entry->selected,
                                        PURR_ROWS_CACHE_CAP);
    } else {
        const uint8_t *pres_stack[32];
        const uint8_t **pres = p->filters <= 32u ? pres_stack : purr_alloc_zeroed(p->filters, sizeof *pres);
        for (uint32_t f = 0u; f < p->filters; f++) pres[f] = purr_table_column(t, c, chunk, p->filter[f].column);
        const uint8_t *const first = pres[0];
        const bool need = p->filter[0].need != 0u;
        uint32_t pass = 0u;
        for (uint32_t i = 0u; i < entry->rows; i++) {
            bool in = (first[i] != 0u) == need;
            for (uint32_t f = 1u; f < p->filters; f++) in &= (pres[f][i] != 0u) == (p->filter[f].need != 0u);
            if (pass < PURR_ROWS_CACHE_CAP) entry->selected[pass] = (uint16_t)i;
            pass += in;
        }
        if (pres != pres_stack) free((void *)pres);
        entry->pass = pass;
    }
    entry->ready = true;
}

const purr_rows_chunk *purr_rows_cache_find(const struct purr_rows_cache *cache, const uint32_t id,
                                            const uint32_t archetype, const purr_table *t, const purr_columns *c,
                                            const uint32_t chunk, const purr_rows_filter *filter,
                                            const uint32_t filters)
{
    if (!cache || cache->abi != PURR_NEAR_ROWS_CACHE_ABI || id >= cache->plans) return NULL;
    const purr_rows_plan *p = &cache->plan[id];
    if (p->archetype != archetype || p->shift != c->shift || p->filters != filters || chunk >= p->chunks
        || chunk >= t->chunks || memcmp(p->filter, filter, (size_t)filters * sizeof *filter))
        return NULL;
    const purr_rows_chunk *entry = &p->chunk[chunk];
    if (!entry->ready || entry->rows != purr_table_rows(t, c->shift, chunk)) return NULL;
    for (uint32_t f = 0u; f < filters; f++)
        if (p->pages[(size_t)chunk * filters + f] != t->pages[(size_t)chunk * c->count + filter[f].column])
            return NULL;
    return entry;
}

uint32_t purr_rows_cache_work(const struct purr_rows_cache *cache, const uint32_t id, const purr_table *t)
{
    if (cache && cache->abi == PURR_NEAR_ROWS_CACHE_ABI && id < cache->plans && cache->plan[id].chunks == t->chunks
        && cache->plan[id].all_ready)
        return cache->plan[id].total_pass;
    return t->count;
}

uint32_t purr_rows_cache_lower(const purr_rows_chunk *entry, const uint32_t row)
{
    uint32_t lo = 0u, hi = entry->pass;
    while (lo < hi) {
        const uint32_t mid = lo + (hi - lo) / 2u;
        if (entry->selected[mid] < row) lo = mid + 1u;
        else hi = mid;
    }
    return lo;
}

void purr_lane_cow_own(purr_page **slot, const uint32_t bytes, const uint8_t **in, uint8_t **out, const uint32_t row,
                       const void *val, const uint32_t width)
{
    purr_page *own = purr_page_own(*slot, 1u, bytes);
    *slot = own;
    uint8_t *dst = purr_page_data(own);
    *in = dst;
    *out = dst;
    memcpy(dst + (size_t)row * width, val, width);
}

void purr_predict_arch_flags(const purr_table *t, const purr_columns *cols, const uint32_t far_col,
                             const bool need_far, bool *has_near, bool *has_far)
{
    bool near = false, far = !need_far;
    for (uint32_t chunk = 0u; !(near && far) && chunk < t->chunks; chunk++) {
        const uint32_t n = purr_table_rows(t, cols->shift, chunk);
        const uint8_t *f = purr_table_column(t, cols, chunk, far_col);
        if (purr_table_whole(t, chunk)) {
            if (!near && purr_bytes_select(f, n, false, NULL, 1u)) near = true;
            if (!far && purr_bytes_select(f, n, true, NULL, 1u)) far = true;
        } else {
            const purr_entity *e = purr_table_column(t, cols, chunk, 0u);
            for (uint32_t row = 0u; row < n && !(near && far); row++) {
                if (purr_row_gone(&e[row])) continue;
                if (f[row]) far = true;
                else near = true;
            }
        }
    }
    *has_near = near;
    *has_far = need_far && far;
}

bool purr_predict_far_all(purr_table *const t, const purr_columns *const cols, const uint32_t far_col)
{
    for (uint32_t c = 0u; c < t->chunks; c++) {
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        if (purr_table_whole(t, c)) {
            if (!purr_bytes_all_nonzero(tags, n)) memset(purr_table_column_mut(t, cols, c, far_col), 1, n);
            continue;
        }
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        uint8_t *tags_rw = NULL;
        for (uint32_t i = 0u; i < n; i++) {
            if (purr_row_gone(&ent[i]) || tags[i]) continue;
            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
            tags_rw[i] = 1u;
        }
    }
    return t->count > t->holes;
}

bool purr_predict_far_owned_col(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                                const uint32_t own_col, const uint32_t own_sp, const purr_player_id player,
                                purr_player_set *const near)
{
    bool any = false;
    for (uint32_t c = 0u; c < t->chunks; c++) {
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        const purr_player_id *const own = purr_table_column(t, cols, c, own_col);
        const uint8_t *const sp = own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        uint8_t *tags_rw = NULL;
        for (uint32_t i = 0u; i < n; i++) {
            if (purr_row_gone(&ent[i])) continue;
            const bool has_own = !sp || sp[i] != 0u;
            const bool is_far = !(has_own && purr_player_equal(own[i], player));
            any |= is_far;
            if (!is_far && near && has_own) {
                const int32_t who = purr_player_index(own[i]);
                if (who >= 0) purr_players_add(near, (uint32_t)who);
            }
            if ((tags[i] != 0u) == is_far) continue;
            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
            tags_rw[i] = is_far ? 1u : 0u;
        }
    }
    return any;
}

typedef struct purr_far_box_ctx {
    purr_table *t;
    const purr_columns *cols;
    uint32_t far_col, col_x, dims;
    double lo[3], hi[3];
    uint64_t since, clock;
    uint32_t any;
} purr_far_box_ctx;

static bool predict_far_box_chunk(purr_table *const t, const purr_columns *const cols, const uint32_t c,
                                  const uint32_t far_col, const uint32_t col_x, const uint32_t dims,
                                  const double lo[3], const double hi[3], const uint64_t since, const uint64_t clock,
                                  const uint32_t own_col, const uint32_t own_sp, purr_player_set *const near)
{
    const uint32_t n = purr_table_rows(t, cols->shift, c);
    const float *const px = purr_table_column(t, cols, c, col_x);
    const float *const py = purr_table_column(t, cols, c, col_x + 1u);
    const float *const pz = dims >= 3u ? purr_table_column(t, cols, c, col_x + 2u) : NULL;
    const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
    const purr_player_id *const own = own_col != UINT32_MAX && near ? purr_table_column(t, cols, c, own_col) : NULL;
    const uint8_t *const sp = own && own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
    const double lo0 = lo[0], hi0 = hi[0], lo1 = lo[1], hi1 = hi[1], lo2 = lo[2], hi2 = hi[2];
    const bool z_far = !pz && !(0.0 >= lo2 && 0.0 <= hi2);
    const bool keep_born = since && clock > 1u;
    bool any = false;
    uint8_t *tags_rw = NULL;
    if (purr_table_whole(t, c)) {
        const purr_entity *const ent = keep_born ? purr_table_column(t, cols, c, 0u) : NULL;
        uint8_t want[256];
        for (uint32_t base = 0u; base < n; base += 256u) {
            const uint32_t m = n - base < 256u ? n - base : 256u;
            uint8_t acc = 0u;
            if (pz) {
                for (uint32_t j = 0u; j < m; j++) {
                    const double x = (double)px[base + j], y = (double)py[base + j], z = (double)pz[base + j];
                    const uint8_t f = !(x >= lo0 && x <= hi0 && y >= lo1 && y <= hi1 && z >= lo2 && z <= hi2);
                    want[j] = f;
                    acc |= f;
                }
            } else {
                for (uint32_t j = 0u; j < m; j++) {
                    const double x = (double)px[base + j], y = (double)py[base + j];
                    const uint8_t f = z_far || !(x >= lo0 && x <= hi0 && y >= lo1 && y <= hi1);
                    want[j] = f;
                    acc |= f;
                }
            }
            if (keep_born && acc) {
                acc = 0u;
                for (uint32_t j = 0u; j < m; j++) {
                    if (want[j] && !tags[base + j] && ent[base + j].birth >= since && ent[base + j].birth + 1u < clock)
                        want[j] = 0u;
                    acc |= want[j];
                }
            }
            any |= acc != 0u;
            if (own) {
                for (uint32_t j = 0u; j < m; j++) {
                    if (want[j] || (sp && !sp[base + j])) continue;
                    const int32_t who = purr_player_index(own[base + j]);
                    if (who >= 0) purr_players_add(near, (uint32_t)who);
                }
            }
            if (memcmp(tags + base, want, m) != 0) {
                if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
                memcpy(tags_rw + base, want, m);
            }
        }
        return any;
    }
    const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
    for (uint32_t i = 0u; i < n; i++) {
        if (purr_row_gone(&ent[i])) continue;
        const double x = (double)px[i], y = (double)py[i], z = pz ? (double)pz[i] : 0.0;
        bool is_far = !(x >= lo0 && x <= hi0 && y >= lo1 && y <= hi1 && z >= lo2 && z <= hi2);
        if (is_far && keep_born && !tags[i] && ent[i].birth >= since && ent[i].birth + 1u < clock) is_far = false;
        any |= is_far;
        if (!is_far && own && (!sp || sp[i])) {
            const int32_t who = purr_player_index(own[i]);
            if (who >= 0) purr_players_add(near, (uint32_t)who);
        }
        if ((tags[i] != 0u) == is_far) continue;
        if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
        tags_rw[i] = is_far ? 1u : 0u;
    }
    return any;
}

static void predict_far_box_task(void *const ctx_v, const uint32_t c)
{
    purr_far_box_ctx *const ctx = ctx_v;
    if (predict_far_box_chunk(ctx->t, ctx->cols, c, ctx->far_col, ctx->col_x, ctx->dims, ctx->lo, ctx->hi, ctx->since,
                              ctx->clock, UINT32_MAX, UINT32_MAX, NULL))
        __atomic_store_n(&ctx->any, 1u, __ATOMIC_RELAXED);
}

bool purr_predict_far_box_f32(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                              const uint32_t col_x, const uint32_t dims, const uint32_t owned, const double lo[3],
                              const double hi[3], const uint64_t since, const uint64_t clock, const uint32_t own_col,
                              const uint32_t own_sp, purr_player_set *const near)
{
    if (!t->chunks) return false;
    if (!owned) {
        for (uint32_t c = 0u; c < t->chunks; c++) {
            const uint32_t n = purr_table_rows(t, cols->shift, c);
            const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
            if (purr_table_whole(t, c)) {
                if (!purr_bytes_all_zero(tags, n)) memset(purr_table_column_mut(t, cols, c, far_col), 0, n);
            } else {
                const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
                uint8_t *tags_rw = NULL;
                for (uint32_t i = 0u; i < n; i++) {
                    if (purr_row_gone(&ent[i]) || !tags[i]) continue;
                    if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
                    tags_rw[i] = 0u;
                }
            }
            if (own_col != UINT32_MAX && near) {
                const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
                const purr_player_id *const own = purr_table_column(t, cols, c, own_col);
                const uint8_t *const sp = own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
                for (uint32_t i = 0u; i < n; i++) {
                    if (purr_row_gone(&ent[i]) || (sp && !sp[i])) continue;
                    const int32_t who = purr_player_index(own[i]);
                    if (who >= 0) purr_players_add(near, (uint32_t)who);
                }
            }
        }
        return false;
    }
    if ((own_col == UINT32_MAX || !near) && t->chunks >= 2u && t->count >= 4096u) {
        purr_far_box_ctx ctx = {t, cols, far_col, col_x, dims, {lo[0], lo[1], lo[2]}, {hi[0], hi[1], hi[2]}, since,
                                clock, 0u};
        purr_parallel_for(t->chunks, predict_far_box_task, &ctx, (uint64_t)t->count * 16u);
        return ctx.any != 0u;
    }
    bool any = false;
    for (uint32_t c = 0u; c < t->chunks; c++)
        any |= predict_far_box_chunk(t, cols, c, far_col, col_x, dims, lo, hi, since, clock, own_col, own_sp, near);
    return any;
}

bool purr_predict_far_said(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                           const uint8_t *const says, const uint32_t own_col, const uint32_t own_sp,
                           purr_player_set *const near, uint32_t *const rest)
{
    uint32_t known = 0u;
    bool any = false;
    for (uint32_t c = 0u; c < t->chunks; c++) {
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const uint8_t *const s = says + ((size_t)c << cols->shift);
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        uint8_t other = 0u, far = 0u;
        for (uint32_t from = 0u; from < n; from += 128u) { // A count of a byte: clang runs it 16 rows at a time
            const uint32_t to = n - from < 128u ? n : from + 128u;
            uint8_t has = 0u;
            for (uint32_t i = from; i < to; i++) {
                const uint8_t said = s[i] != PURR_FILTERED_NONE, no = s[i] == PURR_FILTERED_NO;
                has = (uint8_t)(has + said);
                far |= no;
                other |= (uint8_t)(said & ((tags[i] != 0u) ^ no));
            }
            known += has;
        }
        any |= far != 0u;
        if (other) {
            uint8_t *restrict const rw = purr_table_column_mut(t, cols, c, far_col);
            for (uint32_t i = 0u; i < n; i++) rw[i] = s[i] == PURR_FILTERED_NONE ? rw[i] : s[i] == PURR_FILTERED_NO;
        }
        if (own_col == UINT32_MAX || !near) continue;
        const purr_player_id *const own = purr_table_column(t, cols, c, own_col);
        const uint8_t *const sp = own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
        for (uint32_t i = 0u; i < n; i++) {
            if (s[i] == PURR_FILTERED_NO || s[i] == PURR_FILTERED_NONE || (sp && !sp[i])) continue;
            const int32_t who = purr_player_index(own[i]);
            if (who >= 0) purr_players_add(near, (uint32_t)who);
        }
    }
    *rest = purr_table_live(t) - known;
    return any;
}

void purr_predict_far_skip_said(uint64_t *const skip_bits, const uint8_t *const says, const uint32_t rows)
{
    for (uint32_t i = 0u; i < rows; i++) skip_bits[i >> 6] |= (uint64_t)(says[i] != PURR_FILTERED_NONE) << (i & 63u);
}

uint64_t *purr_predict_far_skip_bits(const uint32_t row_count, const uint32_t head, const purr_far_kid *const kids)
{
    const size_t words = ((size_t)row_count + 63u) >> 6;
    uint64_t *const skip = purr_scratch_memory(words * sizeof *skip);
    memset(skip, 0, words * sizeof *skip);
    for (uint32_t ki = head; ki != UINT32_MAX; ki = kids[ki].next) {
        if (kids[ki].row < row_count) skip[kids[ki].row >> 6] |= UINT64_C(1) << (kids[ki].row & 63u);
    }
    return skip;
}

static inline bool skip_row(const uint64_t *const skip_bits, const uint32_t row)
{
    return (skip_bits[row >> 6] >> (row & 63u) & 1u) != 0u;
}

bool purr_predict_far_all_skip(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                               const uint64_t *const skip_bits)
{
    if (!skip_bits) return purr_predict_far_all(t, cols, far_col);
    bool any = false;
    for (uint32_t c = 0u; c < t->chunks; c++) {
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        if (!purr_rows_marked(skip_bits, t->count, cols->shift, c)) {
            if (purr_table_whole(t, c)) {
                if (!purr_bytes_all_nonzero(tags, n)) memset(purr_table_column_mut(t, cols, c, far_col), 1, n);
                any |= n != 0u;
                continue;
            }
            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
            uint8_t *tags_rw = NULL;
            for (uint32_t i = 0u; i < n; i++) {
                if (purr_row_gone(&ent[i])) continue;
                any = true;
                if (tags[i]) continue;
                if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
                tags_rw[i] = 1u;
            }
            continue;
        }
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        const uint32_t base = c << cols->shift;
        uint8_t *tags_rw = NULL;
        for (uint32_t i = 0u; i < n; i++) {
            if (purr_row_gone(&ent[i]) || skip_row(skip_bits, base + i)) continue;
            any = true;
            if (tags[i]) continue;
            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
            tags_rw[i] = 1u;
        }
    }
    return any;
}

bool purr_predict_far_owned_col_skip(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                                     const uint32_t own_col, const uint32_t own_sp, const purr_player_id player,
                                     purr_player_set *const near, const uint64_t *const skip_bits)
{
    if (!skip_bits) return purr_predict_far_owned_col(t, cols, far_col, own_col, own_sp, player, near);
    bool any = false;
    for (uint32_t c = 0u; c < t->chunks; c++) {
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        const purr_player_id *const own = purr_table_column(t, cols, c, own_col);
        const uint8_t *const sp = own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        const bool has_skip = purr_rows_marked(skip_bits, t->count, cols->shift, c);
        const uint32_t base = c << cols->shift;
        uint8_t *tags_rw = NULL;
        for (uint32_t i = 0u; i < n; i++) {
            if (purr_row_gone(&ent[i]) || (has_skip && skip_row(skip_bits, base + i))) continue;
            const bool has_own = !sp || sp[i] != 0u;
            const bool is_far = !(has_own && purr_player_equal(own[i], player));
            any |= is_far;
            if (!is_far && near && has_own) {
                const int32_t who = purr_player_index(own[i]);
                if (who >= 0) purr_players_add(near, (uint32_t)who);
            }
            if ((tags[i] != 0u) == is_far) continue;
            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
            tags_rw[i] = is_far ? 1u : 0u;
        }
    }
    return any;
}

bool purr_predict_far_none_skip(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                                const uint32_t own_col, const uint32_t own_sp, purr_player_set *const near,
                                const uint64_t *const skip_bits)
{
    for (uint32_t c = 0u; c < t->chunks; c++) {
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        const bool has_skip = skip_bits && purr_rows_marked(skip_bits, t->count, cols->shift, c);
        if (!has_skip) {
            if (purr_table_whole(t, c)) {
                if (!purr_bytes_all_zero(tags, n)) memset(purr_table_column_mut(t, cols, c, far_col), 0, n);
            } else {
                const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
                uint8_t *tags_rw = NULL;
                for (uint32_t i = 0u; i < n; i++) {
                    if (purr_row_gone(&ent[i]) || !tags[i]) continue;
                    if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
                    tags_rw[i] = 0u;
                }
            }
            if (own_col != UINT32_MAX && near) {
                const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
                const purr_player_id *const own = purr_table_column(t, cols, c, own_col);
                const uint8_t *const sp = own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
                for (uint32_t i = 0u; i < n; i++) {
                    if (purr_row_gone(&ent[i]) || (sp && !sp[i])) continue;
                    const int32_t who = purr_player_index(own[i]);
                    if (who >= 0) purr_players_add(near, (uint32_t)who);
                }
            }
            continue;
        }
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        const purr_player_id *const own = own_col != UINT32_MAX && near ? purr_table_column(t, cols, c, own_col) : NULL;
        const uint8_t *const sp = own && own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
        const uint32_t base = c << cols->shift;
        uint8_t *tags_rw = NULL;
        for (uint32_t i = 0u; i < n; i++) {
            if (purr_row_gone(&ent[i]) || skip_row(skip_bits, base + i)) continue;
            if (own && (!sp || sp[i])) {
                const int32_t who = purr_player_index(own[i]);
                if (who >= 0) purr_players_add(near, (uint32_t)who);
            }
            if (!tags[i]) continue;
            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
            tags_rw[i] = 0u;
        }
    }
    return false;
}

bool purr_predict_far_box_f32_skip(purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                                   const uint32_t col_x, const uint32_t dims, const uint32_t owned, const double lo[3],
                                   const double hi[3], const uint64_t since, const uint64_t clock,
                                   const uint32_t own_col, const uint32_t own_sp, purr_player_set *const near,
                                   const uint64_t *const skip_bits)
{
    if (!skip_bits)
        return purr_predict_far_box_f32(t, cols, far_col, col_x, dims, owned, lo, hi, since, clock, own_col, own_sp,
                                        near);
    if (!t->chunks) return false;
    if (!owned) return purr_predict_far_none_skip(t, cols, far_col, own_col, own_sp, near, skip_bits);
    const double lo0 = lo[0], hi0 = hi[0], lo1 = lo[1], hi1 = hi[1], lo2 = lo[2], hi2 = hi[2];
    const bool keep_born = since && clock > 1u;
    bool any = false;
    for (uint32_t c = 0u; c < t->chunks; c++) {
        if (!purr_rows_marked(skip_bits, t->count, cols->shift, c)) {
            any |= predict_far_box_chunk(t, cols, c, far_col, col_x, dims, lo, hi, since, clock, own_col, own_sp, near);
            continue;
        }
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        const float *const px = purr_table_column(t, cols, c, col_x);
        const float *const py = purr_table_column(t, cols, c, col_x + 1u);
        const float *const pz = dims >= 3u ? purr_table_column(t, cols, c, col_x + 2u) : NULL;
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        const purr_player_id *const own = own_col != UINT32_MAX && near ? purr_table_column(t, cols, c, own_col) : NULL;
        const uint8_t *const sp = own && own_sp != UINT32_MAX ? purr_table_column(t, cols, c, own_sp) : NULL;
        const uint32_t base = c << cols->shift;
        uint8_t *tags_rw = NULL;
        for (uint32_t i = 0u; i < n; i++) {
            if (purr_row_gone(&ent[i]) || skip_row(skip_bits, base + i)) continue;
            const double x = (double)px[i], y = (double)py[i], z = pz ? (double)pz[i] : 0.0;
            bool is_far = !(x >= lo0 && x <= hi0 && y >= lo1 && y <= hi1 && z >= lo2 && z <= hi2);
            if (is_far && keep_born && !tags[i] && ent[i].birth >= since && ent[i].birth + 1u < clock) is_far = false;
            any |= is_far;
            if (!is_far && own && (!sp || sp[i])) {
                const int32_t who = purr_player_index(own[i]);
                if (who >= 0) purr_players_add(near, (uint32_t)who);
            }
            if ((tags[i] != 0u) == is_far) continue;
            if (!tags_rw) tags_rw = purr_table_column_mut(t, cols, c, far_col);
            tags_rw[i] = is_far ? 1u : 0u;
        }
    }
    return any;
}

bool purr_predict_same_cols(const purr_table *const a, const purr_table *const b, const purr_columns *const cols,
                            const uint32_t pres_col, const uint32_t first_col, const uint32_t lane_count)
{
    if (a->count != b->count || a->chunks != b->chunks || a->holes != b->holes) return false;
    for (uint32_t c = 0u; c < a->chunks; c++) {
        const size_t base = (size_t)c * cols->count;
        if (a->pages[base] != b->pages[base]) return false;
        if (pres_col != UINT32_MAX && a->pages[base + pres_col] != b->pages[base + pres_col]) return false;
        for (uint32_t k = 0u; k < lane_count; k++)
            if (a->pages[base + first_col + k] != b->pages[base + first_col + k]) return false;
    }
    return true;
}

void purr_predict_far_near(const purr_table *const t, const purr_columns *const cols, const uint32_t far_col, purr_far_set *const set)
{
    for (uint32_t c = 0u; c < t->chunks; c++) {
        const uint32_t n = purr_table_rows(t, cols->shift, c);
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col), *const near = memchr(tags, 0, n);
        for (uint32_t i = near ? (uint32_t)(near - tags) : n; i < n; i++) {
            if (!tags[i] && !purr_row_gone(&ent[i])) purr_far_set_add(set, ent[i]);
        }
    }
}

uint32_t purr_predict_far_part(const purr_table *const t, const purr_columns *const cols, const uint32_t far_col,
                               const uint32_t first, const purr_far_set *const set, const bool both, uint32_t row)
{
    while (row < t->count) {
        const uint32_t c = row >> cols->shift, n = purr_table_rows(t, cols->shift, c);
        const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
        const uint8_t *const tags = purr_table_column(t, cols, c, far_col);
        const uint32_t *const of = purr_table_column(t, cols, c, first + 2u); // Its lineage's low half
        for (uint32_t i = row & ((1u << cols->shift) - 1u); i < n; i++) {
            const bool asked = tags[i] ? set->bits[of[i] >> 6 & 1023u] >> (of[i] & 63u) & 1u : both;
            if (asked && !purr_row_gone(&ent[i])) return (c << cols->shift) + i;
        }
        row = (c + 1u) << cols->shift;
    }
    return t->count;
}

// Whether `count` rows from `row` on are the same in both, by their entities and those columns
static bool same_rows(const purr_table *const a, const purr_table *const b, const purr_columns *const cols, const uint32_t c,
                      const uint32_t row, const uint32_t count, const uint32_t pres_col, const uint32_t first_col,
                      const uint32_t lane_count)
{
    const size_t base = (size_t)c * cols->count;
    for (uint32_t k = 0u; k < lane_count + 2u; k++) {
        const uint32_t col = k == 0u ? 0u : k == 1u ? pres_col : first_col + k - 2u;
        if (col == UINT32_MAX || a->pages[base + col] == b->pages[base + col]) continue;
        const uint8_t *const x = purr_table_column(a, cols, c, col), *const y = purr_table_column(b, cols, c, col);
        const size_t size = cols->sizes[col];
        if (memcmp(x + row * size, y + row * size, count * size) != 0) return false;
    }
    return true;
}

uint32_t purr_predict_row_changed(const purr_table *const a, const purr_table *const b, const purr_columns *const cols,
                                  const uint32_t c, const uint32_t from, const uint32_t pres_col,
                                  const uint32_t first_col, const uint32_t lane_count)
{
    const uint32_t n = purr_table_rows(a, cols->shift, c);
    const uint32_t had = c < b->chunks ? purr_table_rows(b, cols->shift, c) : 0u;
    const uint32_t both = n < had ? n : had;
    uint32_t row = from;
    while (row < both) {
        const uint32_t run = both - row < 64u ? both - row : 64u; // Most are the same
        if (!same_rows(a, b, cols, c, row, run, pres_col, first_col, lane_count)) {
            while (same_rows(a, b, cols, c, row, 1u, pres_col, first_col, lane_count)) row++;
            return row;
        }
        row += run;
    }
    return row < n ? row : n;
}

bool purr_predict_same_list(const purr_heaps *const ha, const purr_list a, const purr_heaps *const hb,
                            const purr_list b, const uint32_t elem_size)
{
    if (!a.at && !b.at) return true;
    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];
    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];
    purr_list_view va, vb;
    purr_text_use((purr_heaps *)(uintptr_t)ha, saved_local);
    purr_list_view_find(&va, a, elem_size);
    purr_text_use((purr_heaps *)(uintptr_t)hb, saved_local);
    purr_list_view_find(&vb, b, elem_size);
    purr_text_use(saved_match, saved_local);
    if (va.count != vb.count) return false;
    for (uint32_t i = 0u; i < va.count;) {
        const uint32_t run = purr_list_view_shared(&va, &vb, i, elem_size);
        if (!run) return false;
        i += run;
    }
    return true;
}

bool purr_near_same_list_bytes(const purr_heaps *const ha, const purr_list a, const purr_heaps *const hb,
                               const purr_list b, const uint32_t size)
{
    if (!a.at && !b.at) return true;
    if (a.at && b.at && !purr_pack_holds(a.at) && !purr_pack_holds(b.at)) {
        const purr_heap *const heap_a = purr_heaps_read(ha, a.at);
        const purr_heap *const heap_b = purr_heaps_read(hb, b.at);
        const uint64_t off_a = purr_handle_offset(a.at), off_b = purr_handle_offset(b.at);
        const purr_page *const pa = heap_a->page[off_a >> PURR_HEAP_PAGE_SHIFT];
        const purr_page *const pb = heap_b->page[off_b >> PURR_HEAP_PAGE_SHIFT];
        const purr_block *const ba =
            (const purr_block *)(const void *)((const uint8_t *)purr_page_data(pa)
                                               + (size_t)(off_a - ((uint64_t)pa->first << PURR_HEAP_PAGE_SHIFT)));
        const purr_block *const bb =
            (const purr_block *)(const void *)((const uint8_t *)purr_page_data(pb)
                                               + (size_t)(off_b - ((uint64_t)pb->first << PURR_HEAP_PAGE_SHIFT)));
        const uint32_t n = ba->a;
        if (n != bb->a) return false;
        if (!n) return true;
        if (ba->b != PURR_LIST_ASSET && bb->b != PURR_LIST_ASSET) {
            const bool ca = (ba->b & PURR_LIST_CHUNKED) != 0u;
            const bool cb = (bb->b & PURR_LIST_CHUNKED) != 0u;
            if (!ca && !cb) {
                if (pa == pb && off_a == off_b) return true;
                return memcmp(ba + 1, bb + 1, (size_t)n * size) == 0;
            }
            if (ca && cb) {
                const uint32_t per = PURR_LIST_CHUNK / size;
                const uint64_t *const da = (const uint64_t *)(const void *)(ba + 1);
                const uint64_t *const db = (const uint64_t *)(const void *)(bb + 1);
                for (uint32_t i = 0u, ch = 0u; i < n; i += per, ch++) {
                    const uint32_t take = n - i < per ? n - i : per;
                    const uint64_t oa = da[ch], ob = db[ch];
                    const purr_page *const cpa = heap_a->page[oa >> PURR_HEAP_PAGE_SHIFT];
                    const purr_page *const cpb = heap_b->page[ob >> PURR_HEAP_PAGE_SHIFT];
                    if (cpa == cpb && oa == ob) continue;
                    const uint8_t *const ua = (const uint8_t *)purr_page_data(cpa) + sizeof(purr_block);
                    const uint8_t *const ub = (const uint8_t *)purr_page_data(cpb) + sizeof(purr_block);
                    if (memcmp(ua, ub, (size_t)take * size) != 0) return false;
                }
                return true;
            }
        }
    }
    const int32_t n = purr_list_read_count(ha, a);
    if (n != purr_list_read_count(hb, b)) return false;
    for (int32_t i = 0; i < n; i++) {
        const void *const x = purr_list_read(ha, a, i, size);
        const void *const y = purr_list_read(hb, b, i, size);
        if (!x || !y || memcmp(x, y, size) != 0) return false;
    }
    return true;
}

uint32_t purr_near_collect(const purr_entity *const ent, const uint8_t *const tags, const uint32_t n, const bool whole,
                           uint16_t *const out, const uint32_t cap)
{
    if (whole) return purr_bytes_select(tags, n, false, out, cap);
    uint32_t count = 0u;
    for (uint32_t i = 0u; i < n; i++) {
        if (!purr_row_gone(&ent[i]) && !tags[i]) {
            if (count < cap) out[count] = (uint16_t)i;
            count++;
        }
    }
    return count;
}

bool purr_table_chunk_diff(const purr_table *const s, const purr_table *const t, const purr_columns *const cols,
                           const uint32_t chunk, const uint32_t skip_col)
{
    const size_t base = (size_t)chunk * cols->count;
    purr_page *const *const sp = s->pages + base;
    purr_page *const *const tp = t->pages + base;
    for (uint32_t col = 1u; col < cols->count; col++) {
        if (col != skip_col && sp[col] != tp[col]) return true;
    }
    return false;
}

uint32_t purr_near_filter_same_ent(const purr_entity *const ent, const purr_entity *const ent2, const uint32_t n2,
                                   const uint8_t *const tags, const uint16_t *const idx, const uint32_t count,
                                   const bool whole, uint16_t *const out, const uint32_t cap)
{
    uint32_t m = 0u;
    if (idx) {
        for (uint32_t k = 0u; k < count; k++) {
            const uint32_t r = idx[k];
            if (!whole && purr_row_gone(&ent[r])) continue;
            if (r < n2 && purr_entity_equal(ent[r], ent2[r])) {
                if (m < cap) out[m] = (uint16_t)r;
                m++;
            }
        }
        return m;
    }
    for (uint32_t r = 0u; r < count; r++) {
        if ((!whole && purr_row_gone(&ent[r])) || (tags && tags[r])) continue;
        if (r < n2 && purr_entity_equal(ent[r], ent2[r])) {
            if (m < cap) out[m] = (uint16_t)r;
            m++;
        }
    }
    return m;
}

uint32_t purr_near_union(const uint16_t *const a, const uint32_t na, const uint16_t *const b, const uint32_t nb,
                         uint16_t *const out)
{
    uint32_t i = 0u, j = 0u, n = 0u;
    while (i < na && j < nb) {
        if (a[i] < b[j]) out[n++] = a[i++];
        else if (b[j] < a[i]) out[n++] = b[j++];
        else { out[n++] = a[i++]; j++; }
    }
    while (i < na) out[n++] = a[i++];
    while (j < nb) out[n++] = b[j++];
    return n;
}

uint32_t purr_bytes_either_zero(const uint8_t *const a, const uint8_t *const b, const uint32_t n, uint16_t *const out,
                                const uint32_t cap)
{
    uint32_t count = 0u, i = 0u;
#if defined(__SSE2__) || defined(__wasm_simd128__)
    typedef unsigned char purr_b16 __attribute__((vector_size(16)));
    typedef signed char purr_s16 __attribute__((vector_size(16)));
    for (; i + 16u <= n; i += 16u) {
        purr_b16 va, vb;
        memcpy(&va, a + i, 16u);
        memcpy(&vb, b + i, 16u);
        const purr_s16 m = (purr_s16)((va == (purr_b16){0}) | (vb == (purr_b16){0}));
#if defined(__SSE2__)
        uint32_t bits = (uint32_t)__builtin_ia32_pmovmskb128(m);
#else
        uint32_t bits = (uint32_t)__builtin_wasm_bitmask_i8x16(m);
#endif
        if (!bits) continue;
        while (bits && count < cap) {
            out[count++] = (uint16_t)(i + (uint32_t)__builtin_ctz(bits));
            bits &= bits - 1u;
        }
        if (bits) count += (uint32_t)__builtin_popcount(bits);
    }
#endif
    for (; i < n; i++) {
        if (!a[i] || !b[i]) {
            if (count < cap) out[count] = (uint16_t)i;
            count++;
        }
    }
    return count;
}

bool purr_near_same_lane(const uint8_t *const x, const uint8_t *const y, const uint32_t width,
                         const purr_entity *const ent, const uint8_t *const tags, const uint16_t *const idx,
                         const uint32_t count, const bool whole)
{
    if (idx) {
        if (!whole) {
            for (uint32_t k = 0u; k < count; k++) {
                const uint32_t i = idx[k];
                if (purr_row_gone(&ent[i])) continue;
                if (memcmp(x + (size_t)i * width, y + (size_t)i * width, width) != 0) return false;
            }
            return true;
        }
        if (width == 4u) {
            for (uint32_t k = 0u; k < count; k++) {
                const size_t at = (size_t)idx[k] * 4u;
                uint32_t a, b;
                memcpy(&a, x + at, 4u);
                memcpy(&b, y + at, 4u);
                if (a != b) return false;
            }
            return true;
        }
        if (width == 2u) {
            for (uint32_t k = 0u; k < count; k++) {
                const size_t at = (size_t)idx[k] * 2u;
                uint16_t a, b;
                memcpy(&a, x + at, 2u);
                memcpy(&b, y + at, 2u);
                if (a != b) return false;
            }
            return true;
        }
        if (width == 1u) {
            for (uint32_t k = 0u; k < count; k++)
                if (x[idx[k]] != y[idx[k]]) return false;
            return true;
        }
        for (uint32_t k = 0u; k < count; k++) {
            const size_t at = (size_t)idx[k] * width;
            if (memcmp(x + at, y + at, width) != 0) return false;
        }
        return true;
    }
    if (!tags) {
        if (whole) return memcmp(x, y, (size_t)count * width) == 0;
        for (uint32_t i = 0u; i < count; i++) {
            if (purr_row_gone(&ent[i])) continue;
            if (memcmp(x + (size_t)i * width, y + (size_t)i * width, width) != 0) return false;
        }
        return true;
    }
    for (uint32_t i = 0u; i < count; i++) {
        if ((!whole && purr_row_gone(&ent[i])) || tags[i]) continue;
        if (memcmp(x + (size_t)i * width, y + (size_t)i * width, width) != 0) return false;
    }
    return true;
}

bool purr_near_same_range(const purr_table *const s, const purr_table *const t, const purr_columns *const cols,
                          const uint32_t chunk, const uint32_t first, const uint32_t cols_n,
                          const purr_entity *const ent, const uint8_t *const tags, const uint16_t *const idx,
                          const uint32_t count, const bool whole)
{
    const size_t base = (size_t)chunk * cols->count;
    for (uint32_t col = first; col < first + cols_n; col++) {
        const purr_page *const px = s->pages[base + col], *const py = t->pages[base + col];
        if (px == py) continue;
        if (!purr_near_same_lane(purr_page_data(px), purr_page_data(py), cols->sizes[col], ent, tags, idx, count,
                                 whole))
            return false;
    }
    return true;
}

static bool lane_waits(const uint8_t *const x, const uint8_t *const y, const uint32_t width, const purr_entity *const ent,
                       const uint8_t *const tags, const uint16_t *const idx, const uint32_t count, const bool whole,
                       bool (*const waits)(void *context, purr_entity e), void *const context)
{
    for (uint32_t k = 0u; k < count; k++) {
        const uint32_t i = idx ? idx[k] : k;
        if (memcmp(x + (size_t)i * width, y + (size_t)i * width, width) == 0) continue;
        if ((!whole && purr_row_gone(&ent[i])) || (!idx && tags && tags[i])) continue;
        if (!waits(context, ent[i])) return false;
    }
    return true;
}

bool purr_near_same_range_but(const purr_table *const s, const purr_table *const t, const purr_columns *const cols,
                              const uint32_t chunk, const uint32_t first, const uint32_t cols_n,
                              const purr_entity *const ent, const uint8_t *const tags, const uint16_t *const idx,
                              const uint32_t count, const bool whole,
                              bool (*const waits)(void *context, purr_entity e), void *const context)
{
    const size_t base = (size_t)chunk * cols->count;
    for (uint32_t col = first; col < first + cols_n; col++) {
        const purr_page *const px = s->pages[base + col], *const py = t->pages[base + col];
        if (px == py) continue;
        const uint8_t *const x = purr_page_data(px), *const y = purr_page_data(py);
        const uint32_t width = cols->sizes[col];
        if (!purr_near_same_lane(x, y, width, ent, tags, idx, count, whole)
            && !lane_waits(x, y, width, ent, tags, idx, count, whole, waits, context))
            return false;
    }
    return true;
}

bool purr_near_same_presence(const uint8_t *const here, const uint8_t *const there, const purr_entity *const ent,
                             const uint8_t *const tags, const uint16_t *const idx, const uint32_t count,
                             const bool whole)
{
    if (here == there) return true;
    if (idx) {
        for (uint32_t k = 0u; k < count; k++) {
            const uint32_t i = idx[k];
            if (!whole && purr_row_gone(&ent[i])) continue;
            if (here[i] != there[i]) return false;
        }
        return true;
    }
    for (uint32_t i = 0u; i < count; i++) {
        if ((!whole && purr_row_gone(&ent[i])) || (tags && tags[i])) continue;
        if (here[i] != there[i]) return false;
    }
    return true;
}

bool purr_same_row_plain(const purr_table *const x, const purr_table *const y, const purr_columns *const cols,
                         const uint32_t far_col, const uint32_t row_x, const uint32_t row_y)
{
    const uint32_t shift = cols->shift, mask = (1u << shift) - 1u;
    const uint32_t r = row_x & mask, z = row_y & mask;
    purr_page *const *const px = x->pages + (size_t)(row_x >> shift) * cols->count;
    purr_page *const *const py = y->pages + (size_t)(row_y >> shift) * cols->count;
    for (uint32_t k = 1u; k < cols->count; k++) {
        if (k == far_col || (r == z && px[k] == py[k])) continue;
        const uint32_t n = cols->sizes[k];
        const uint8_t *const u = purr_page_data(px[k]);
        const uint8_t *const v = purr_page_data(py[k]);
        if (n == 4u) {
            uint32_t a, b;
            memcpy(&a, u + (size_t)r * 4u, 4u);
            memcpy(&b, v + (size_t)z * 4u, 4u);
            if (a != b) return false;
        } else if (n == 16u) {
            uint64_t a0, a1, b0, b1;
            memcpy(&a0, u + (size_t)r * 16u, 8u);
            memcpy(&a1, u + (size_t)r * 16u + 8u, 8u);
            memcpy(&b0, v + (size_t)z * 16u, 8u);
            memcpy(&b1, v + (size_t)z * 16u + 8u, 8u);
            if ((a0 ^ b0) | (a1 ^ b1)) return false;
        } else if (n == 8u) {
            uint64_t a, b;
            memcpy(&a, u + (size_t)r * 8u, 8u);
            memcpy(&b, v + (size_t)z * 8u, 8u);
            if (a != b) return false;
        } else if (n == 1u) {
            if (u[r] != v[z]) return false;
        } else if (n == 2u) {
            uint16_t a, b;
            memcpy(&a, u + (size_t)r * 2u, 2u);
            memcpy(&b, v + (size_t)z * 2u, 2u);
            if (a != b) return false;
        } else {
            if (memcmp(u + (size_t)r * n, v + (size_t)z * n, n) != 0) return false;
        }
    }
    return true;
}

bool purr_same_rows_plain(const purr_table *const x, const purr_table *const y, const purr_columns *const cols,
                          const uint32_t far_col, const purr_row_pair *const pairs, const uint32_t count)
{
    if (!count) return true;
    if (count == 1u) return purr_same_row_plain(x, y, cols, far_col, pairs[0].rx, pairs[0].ry);
    const uint32_t shift = cols->shift, mask = (1u << shift) - 1u;
    const uint32_t xc = x->chunks, yc = y->chunks, ncols = cols->count;
    const bool cache_ptrs = xc <= 64u && yc <= 64u && count >= xc + yc;
    const uint8_t *xp[64], *yp[64];
    for (uint32_t k = 1u; k < ncols; k++) {
        if (k == far_col) continue;
        const uint32_t width = cols->sizes[k];
        if (cache_ptrs) {
            for (uint32_t c = 0u; c < xc; c++) xp[c] = purr_page_data(x->pages[(size_t)c * ncols + k]);
            for (uint32_t c = 0u; c < yc; c++) yp[c] = purr_page_data(y->pages[(size_t)c * ncols + k]);
            if (width == 4u) {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    uint32_t a, b;
                    memcpy(&a, xp[rx >> shift] + (size_t)(rx & mask) * 4u, 4u);
                    memcpy(&b, yp[ry >> shift] + (size_t)(ry & mask) * 4u, 4u);
                    if (a != b) return false;
                }
            } else if (width == 16u) {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    const uint8_t *const ux = xp[rx >> shift] + (size_t)(rx & mask) * 16u;
                    const uint8_t *const uy = yp[ry >> shift] + (size_t)(ry & mask) * 16u;
                    uint64_t a0, a1, b0, b1;
                    memcpy(&a0, ux, 8u);
                    memcpy(&a1, ux + 8u, 8u);
                    memcpy(&b0, uy, 8u);
                    memcpy(&b1, uy + 8u, 8u);
                    if ((a0 ^ b0) | (a1 ^ b1)) return false;
                }
            } else if (width == 8u) {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    uint64_t a, b;
                    memcpy(&a, xp[rx >> shift] + (size_t)(rx & mask) * 8u, 8u);
                    memcpy(&b, yp[ry >> shift] + (size_t)(ry & mask) * 8u, 8u);
                    if (a != b) return false;
                }
            } else if (width == 1u) {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    if (xp[rx >> shift][rx & mask] != yp[ry >> shift][ry & mask]) return false;
                }
            } else if (width == 2u) {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    uint16_t a, b;
                    memcpy(&a, xp[rx >> shift] + (size_t)(rx & mask) * 2u, 2u);
                    memcpy(&b, yp[ry >> shift] + (size_t)(ry & mask) * 2u, 2u);
                    if (a != b) return false;
                }
            } else {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    if (memcmp(xp[rx >> shift] + (size_t)(rx & mask) * width,
                               yp[ry >> shift] + (size_t)(ry & mask) * width, width) != 0)
                        return false;
                }
            }
        } else {
            if (width == 4u) {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    const uint8_t *const ux = purr_page_data(x->pages[(size_t)(rx >> shift) * ncols + k]);
                    const uint8_t *const uy = purr_page_data(y->pages[(size_t)(ry >> shift) * ncols + k]);
                    uint32_t a, b;
                    memcpy(&a, ux + (size_t)(rx & mask) * 4u, 4u);
                    memcpy(&b, uy + (size_t)(ry & mask) * 4u, 4u);
                    if (a != b) return false;
                }
            } else if (width == 16u) {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    const uint8_t *const ux =
                        (const uint8_t *)purr_page_data(x->pages[(size_t)(rx >> shift) * ncols + k])
                        + (size_t)(rx & mask) * 16u;
                    const uint8_t *const uy =
                        (const uint8_t *)purr_page_data(y->pages[(size_t)(ry >> shift) * ncols + k])
                        + (size_t)(ry & mask) * 16u;
                    uint64_t a0, a1, b0, b1;
                    memcpy(&a0, ux, 8u);
                    memcpy(&a1, ux + 8u, 8u);
                    memcpy(&b0, uy, 8u);
                    memcpy(&b1, uy + 8u, 8u);
                    if ((a0 ^ b0) | (a1 ^ b1)) return false;
                }
            } else {
                for (uint32_t i = 0u; i < count; i++) {
                    const uint32_t rx = pairs[i].rx, ry = pairs[i].ry;
                    const uint8_t *const ux = purr_page_data(x->pages[(size_t)(rx >> shift) * ncols + k]);
                    const uint8_t *const uy = purr_page_data(y->pages[(size_t)(ry >> shift) * ncols + k]);
                    if (memcmp(ux + (size_t)(rx & mask) * width, uy + (size_t)(ry & mask) * width, width) != 0)
                        return false;
                }
            }
        }
    }
    return true;
}

static bool chunk_all_live_far(const purr_table *const t, const purr_columns *const cols, const uint32_t c,
                               const uint8_t *const far, const uint32_t n)
{
    if (purr_bytes_all_nonzero(far, n)) return true;
    if (purr_table_whole(t, c)) return false;
    const purr_entity *const ent = purr_table_column(t, cols, c, 0u);
    for (uint32_t r = 0u; r < n; r++) {
        if (!purr_row_gone(ent + r) && !far[r]) return false;
    }
    return true;
}

static void share_table_page(purr_table *const dt, const purr_table *const qt, const size_t pi)
{
    purr_page *const qp = qt->pages[pi];
    if (dt->pages[pi] == qp) return;
    purr_page_retain(qp);
    purr_page_release(dt->pages[pi], 1u);
    dt->pages[pi] = qp;
}

bool purr_draw_far_presence(purr_table *const dt, const purr_table *const st, const purr_table *const qt,
                            const purr_columns *const cols, const uint32_t far_col, const uint32_t pres_col)
{
    const uint32_t chunks = st->chunks < qt->chunks ? st->chunks : qt->chunks;
    const uint32_t C = cols->count;
    for (uint32_t c = 0u; c < chunks; c++) {
        const size_t base = (size_t)c * C;
        const size_t pi = base + pres_col;
        if (st->pages[pi] == qt->pages[pi]) continue;
        const uint32_t n = purr_table_rows(st, cols->shift, c);
        const uint8_t *const far = purr_table_column(st, cols, c, far_col);
        if (purr_bytes_all_zero(far, n)) continue;
        if (!dt) return false;
        const uint32_t m = purr_table_rows(qt, cols->shift, c);
        const bool same_ent = n == m && st->pages[base] == qt->pages[base];
        if (same_ent && chunk_all_live_far(st, cols, c, far, n)) {
            share_table_page(dt, qt, pi);
            continue;
        }
        const purr_entity *const a = purr_table_column(st, cols, c, 0u);
        const purr_entity *const b = purr_table_column(qt, cols, c, 0u);
        const uint8_t *const x = purr_table_column(st, cols, c, pres_col);
        const uint8_t *const y = purr_table_column(qt, cols, c, pres_col);
        uint8_t *dst = NULL;
        const uint32_t lim = n < m ? n : m;
        for (uint32_t r = 0u; r < lim; r++) {
            if (x[r] == y[r] || !far[r] || purr_row_gone(a + r) || (!same_ent && !purr_entity_equal(a[r], b[r])))
                continue;
            if (!dst) dst = purr_table_column_mut(dt, cols, c, pres_col);
            dst[r] = y[r];
        }
    }
    return true;
}

bool purr_draw_far_component_differs(const purr_table *const wt, const purr_table *const qt,
                                     const purr_columns *const cols, const uint32_t far_col, const uint32_t comp_col,
                                     const uint32_t lanes)
{
    const uint32_t C = cols->count;
    for (uint32_t c = 0u; c < wt->chunks; c++) {
        const size_t base = (size_t)c * C;
        bool diff = c >= qt->chunks || wt->pages[base] != qt->pages[base];
        for (uint32_t k = 0u; !diff && k < lanes; k++) {
            if (wt->pages[base + comp_col + k] != qt->pages[base + comp_col + k]) diff = true;
        }
        if (!diff) continue;
        const uint32_t n = purr_table_rows(wt, cols->shift, c);
        if (!purr_bytes_all_zero(purr_table_column(wt, cols, c, far_col), n)) return true;
    }
    return false;
}

static void copy_far_lane_same_ent(uint8_t *const dst, const uint8_t *const src, const uint32_t width,
                                   const uint8_t *const far, const purr_entity *const ent, const uint8_t *const q_pres,
                                   const uint32_t n)
{
    if (!ent && !q_pres) {
        if (width == 4u) {
            uint32_t *const d = (uint32_t *)(void *)dst;
            const uint32_t *const s = (const uint32_t *)(const void *)src;
            for (uint32_t r = 0u; r < n; r++) if (far[r]) d[r] = s[r];
            return;
        }
        if (width == 8u) {
            uint64_t *const d = (uint64_t *)(void *)dst;
            const uint64_t *const s = (const uint64_t *)(const void *)src;
            for (uint32_t r = 0u; r < n; r++) if (far[r]) d[r] = s[r];
            return;
        }
        if (width == 1u) {
            for (uint32_t r = 0u; r < n; r++) if (far[r]) dst[r] = src[r];
            return;
        }
        for (uint32_t r = 0u; r < n; r++) {
            if (far[r]) memcpy(dst + (size_t)r * width, src + (size_t)r * width, width);
        }
        return;
    }
    for (uint32_t r = 0u; r < n; r++) {
        if (!far[r] || (ent && purr_row_gone(ent + r)) || (q_pres && !q_pres[r])) continue;
        memcpy(dst + (size_t)r * width, src + (size_t)r * width, width);
    }
}

void purr_draw_far_component(purr_table *const dt, const purr_table *const qt, const purr_columns *const cols,
                             const purr_entities *const q_ents, const uint32_t arch, const uint32_t far_col,
                             const uint32_t comp_col, const uint32_t lanes, const bool sparse)
{
    if (!dt->chunks || !qt->chunks) return;
    const uint32_t C = cols->count;
    const uint8_t shift = cols->shift;
    for (uint32_t c = 0u; c < dt->chunks; c++) {
        const size_t base = (size_t)c * C;
        const uint32_t n = purr_table_rows(dt, shift, c);
        const bool same_ent =
            c < qt->chunks && dt->pages[base] == qt->pages[base] && purr_table_rows(qt, shift, c) == n;
        if (same_ent) {
            bool same_lanes = true;
            for (uint32_t k = 0u; k < lanes; k++) {
                if (dt->pages[base + comp_col + k] != qt->pages[base + comp_col + k]) {
                    same_lanes = false;
                    break;
                }
            }
            if (same_lanes) continue;
        }
        const uint8_t *const far = purr_table_column(dt, cols, c, far_col);
        if (purr_bytes_all_zero(far, n)) continue;
        if (same_ent && chunk_all_live_far(dt, cols, c, far, n)) {
            for (uint32_t k = 0u; k < lanes; k++) share_table_page(dt, qt, base + comp_col + k);
            continue;
        }
        if (same_ent) {
            const purr_entity *const ent = purr_table_whole(dt, c) ? NULL : purr_table_column(dt, cols, c, 0u);
            const uint8_t *const q_pres = sparse ? purr_table_column(qt, cols, c, comp_col - 1u) : NULL;
            for (uint32_t k = 0u; k < lanes; k++) {
                const size_t pi = base + comp_col + k;
                if (dt->pages[pi] == qt->pages[pi]) continue;
                uint8_t *const dst = purr_table_column_mut(dt, cols, c, comp_col + k);
                const uint8_t *const src = purr_table_column(qt, cols, c, comp_col + k);
                copy_far_lane_same_ent(dst, src, cols->sizes[comp_col + k], far, ent, q_pres, n);
            }
            continue;
        }
        // Entity pages differ: fall back per far row in this chunk with a same-row fast hint.
        const purr_entity *const ent = purr_table_column(dt, cols, c, 0u);
        const purr_entity *const q_ent = c < qt->chunks ? purr_table_column(qt, cols, c, 0u) : NULL;
        const uint32_t q_n = q_ent ? purr_table_rows(qt, shift, c) : 0u;
        const uint32_t row_base = c << shift;
        for (uint32_t r = 0u; r < n; r++) {
            if (purr_row_gone(ent + r) || !far[r]) continue;
            const purr_entity e = ent[r];
            uint32_t qrow;
            if (q_ent && r < q_n && purr_entity_equal(q_ent[r], e)) {
                qrow = row_base + r;
            } else {
                const purr_location qloc = purr_entity_location(q_ents, e);
                if (qloc.archetype != arch) continue;
                qrow = qloc.row;
            }
            if (sparse && !*(const uint8_t *)purr_table_get(qt, cols, qrow, comp_col - 1u)) continue;
            for (uint32_t k = 0u; k < lanes; k++) {
                const uint32_t col = comp_col + k;
                memcpy(purr_table_cell(dt, cols, row_base + r, col), purr_table_get(qt, cols, qrow, col),
                       cols->sizes[col]);
            }
        }
    }
}

typedef struct near_task {
    uint32_t order, kind, row;
} near_task;

typedef struct near_task_list {
    near_task *at;
    uint32_t count, room;
} near_task_list;

static void near_task_add(near_task_list *const to, const near_task task)
{
    if (to->count == to->room) {
        const uint32_t room = to->room ? 2u * to->room : 64u;
        near_task *const at = purr_scratch_memory((size_t)room * sizeof *at);
        if (to->count) memcpy(at, to->at, (size_t)to->count * sizeof *at);
        to->at = at;
        to->room = room;
    }
    to->at[to->count++] = task;
}

static int near_task_compare(const void *const a, const void *const b)
{
    const uint32_t x = ((const near_task *)a)->order, y = ((const near_task *)b)->order;
    return (x > y) - (x < y);
}

static void near_task_sort(const near_task_list *const l)
{
    for (uint32_t i = 1u; i < l->count; i++) {
        if (l->at[i - 1u].order <= l->at[i].order) continue;
        qsort(l->at, l->count, sizeof *l->at, near_task_compare);
        return;
    }
}

static const purr_table *near_task_table(const void *const world, const purr_task_kind *const kind)
{
    return (const purr_table *)(const void *)((const uint8_t *)world + kind->table);
}

// A chunk's rows of tasks, each with its frame; NULL past the last
static const uint8_t *near_task_rows(const purr_table *const t, const purr_columns *const cols, const uint32_t chunk,
                                     uint32_t *const count)
{
    *count = (chunk << cols->shift) < t->count ? purr_table_rows(t, cols->shift, chunk) : 0u;
    return *count ? purr_table_column(t, cols, chunk, 0u) : NULL;
}

// Whether every task in the chunks both worlds share started before `order`
static bool near_tasks_shared_before(const purr_near_tasks *const of, const uint32_t order)
{
    for (uint32_t k = 0u; k < of->tables->count; k++) {
        const purr_task_kind *const kind = of->tables->kinds + k;
        if (!kind->columns || !(of->kinds[k] & PURR_NEAR_TASK_BYTES)) continue;
        const purr_table *const x = near_task_table(of->predicted, kind), *const y = near_task_table(of->confirmed, kind);
        const uint32_t size = kind->columns->sizes[0];
        for (uint32_t c = 0u;; c++) {
            uint32_t nx, ny;
            const uint8_t *const a = near_task_rows(x, kind->columns, c, &nx), *const b = near_task_rows(y, kind->columns, c, &ny);
            if (!a || !b) break;
            for (uint32_t r = 0u; a == b && nx == ny && r < nx; r++)
                if (((const purr_task *)(const void *)(a + (size_t)r * size))->order >= order) return false;
        }
    }
    return true;
}

static bool near_tasks_same(const purr_near_tasks *const of)
{
    const purr_entities *const alive = (const purr_entities *)(const void *)((const uint8_t *)of->predicted + of->tables->entities);
    const purr_entities *const confirmed = (const purr_entities *)(const void *)((const uint8_t *)of->confirmed + of->tables->entities);
    near_task_list mine = {0}, theirs = {0};
    for (uint32_t k = 0u; k < of->tables->count; k++) {
        const purr_task_kind *const kind = of->tables->kinds + k;
        if (!kind->columns) continue;
        const purr_table *const x = near_task_table(of->predicted, kind), *const y = near_task_table(of->confirmed, kind);
        const uint32_t size = kind->columns->sizes[0], shift = kind->columns->shift;
        const bool own = of->kinds[k] & PURR_NEAR_TASK_OWN;
        for (uint32_t c = 0u;; c++) {
            uint32_t nx, ny;
            const uint8_t *const a = near_task_rows(x, kind->columns, c, &nx), *const b = near_task_rows(y, kind->columns, c, &ny);
            if (!a && !b) break;
            if (a == b && nx == ny && (of->kinds[k] & PURR_NEAR_TASK_BYTES)) continue;
            for (uint32_t r = 0u; r < nx || r < ny; r++) {
                const purr_task *const s = r < nx ? (const void *)(a + (size_t)r * size) : NULL;
                const purr_task *const t = r < ny ? (const void *)(b + (size_t)r * size) : NULL;
                const bool far = s && own && of->far(of->context, s->owner);
                if (s && !far) near_task_add(&mine, (near_task){s->order, k, (c << shift) + r});
                if (!t) continue;
                // One that only the confirmed world has isn't predicted, or the comparison of what lives refuses it
                const bool skip = !own ? false : s && purr_entity_equal(s->owner, t->owner) ? far
                    : of->far(of->context, t->owner) || (!purr_entity_alive(alive, t->owner) && purr_entity_alive(confirmed, t->owner));
                if (!skip) near_task_add(&theirs, (near_task){t->order, k, (c << shift) + r});
            }
        }
    }
    if (mine.count != theirs.count) return false;
    near_task_sort(&mine);
    near_task_sort(&theirs);
    uint32_t first = UINT32_MAX; // The first that started at another count in the two
    for (uint32_t i = 0u; i < mine.count; i++) {
        const near_task *const s = mine.at + i, *const t = theirs.at + i;
        if (s->kind != t->kind) return false;
        if (s->order != t->order) {
            if (of->counted) return false;
            const uint32_t sooner = s->order < t->order ? s->order : t->order;
            if (sooner < first) first = sooner;
        }
        const purr_task_kind *const kind = of->tables->kinds + s->kind;
        const purr_task *const a = purr_table_get(near_task_table(of->predicted, kind), kind->columns, s->row, 0u);
        const purr_task *const b = purr_table_get(near_task_table(of->confirmed, kind), kind->columns, t->row, 0u);
        purr_task task = *a;
        task.order = b->order;
        if (!of->same(of->context, s->kind, a, b, !memcmp(&task, b, sizeof task))) return false;
    }
    return first == UINT32_MAX || near_tasks_shared_before(of, first);
}

bool purr_near_same_tasks(const purr_near_tasks *const of)
{
    const uint64_t mark = purr_scratch_mark();
    const bool same = near_tasks_same(of);
    purr_scratch_reset(mark);
    return same;
}
