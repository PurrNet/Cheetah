// This target compiles generated game.c only through this include, keeping
// implementation checks private without a testing API in generated headers.
#include "game.h" // (With the columns' names, which game.c leaves out)
#include "game.c"
#include "purr_test.h"

static void init_small(purr_world *w)
{
    purr_world_init(w, 1.0f / 64.0f);
    w->Rules.count = 129;
    purr_world_tick(w);
    purr_rows_cache_prepare(w);
    PURR_REQUIRE(w->purr_rows_cache && w->purr_rows_cache->plans > 0);
}

static const purr_rows_chunk *find_first(const purr_world *w, const purr_rows_filter *filter, const uint32_t filters)
{
    return purr_rows_cache_find(w->purr_rows_cache, 0u, 0u, &w->arch0_Item,
                                &purr_columns_arch0_Item, 0u, filter, filters);
}

PURR_TEST(sparse_cache_private_keys_reject_same_layout_filter_changes)
{
    purr_world w = {0};
    init_small(&w);
    purr_rows_plan *p = &w.purr_rows_cache->plan[0];
    PURR_REQUIRE(p->filters == 2u && p->chunks == 1u);
    purr_rows_filter original[2];
    memcpy(original, p->filter, sizeof original);
    const purr_rows_chunk *entry = find_first(&w, original, 2u);
    PURR_REQUIRE(entry && entry->ready && entry->pass < (entry->rows + 15u) / 16u);
    // A same-layout reload can reuse the ordinal and every presence page
    // while reversing with/without. The owned descriptor must still differ.
    purr_rows_filter flipped[2];
    memcpy(flipped, original, sizeof flipped);
    flipped[0].need ^= 1u;
    PURR_REQUIRE(find_first(&w, flipped, 2u) == NULL);
    flipped[0] = original[0];
    flipped[1].need ^= 1u;
    PURR_REQUIRE(find_first(&w, flipped, 2u) == NULL);
    flipped[1] = original[1];
    flipped[0].column = original[1].column;
    PURR_REQUIRE(find_first(&w, flipped, 2u) == NULL);
    PURR_REQUIRE(find_first(&w, original, 1u) == NULL);
    PURR_REQUIRE(purr_rows_cache_find(w.purr_rows_cache, w.purr_rows_cache->plans, 0u, &w.arch0_Item,
                                    &purr_columns_arch0_Item, 0u, original, 2u) == NULL);
    PURR_REQUIRE(purr_rows_cache_find(w.purr_rows_cache, 0u, 1u, &w.arch0_Item,
                                    &purr_columns_arch0_Item, 0u, original, 2u) == NULL);
    const uint32_t abi = w.purr_rows_cache->abi;
    w.purr_rows_cache->abi++;
    PURR_REQUIRE(find_first(&w, original, 2u) == NULL);
    w.purr_rows_cache->abi = abi;

    // Re-preparing with a changed descriptor releases the old tuple and
    // records an owned copy, without retaining a module's static pointer.
    memcpy(flipped, original, sizeof flipped);
    flipped[1].need ^= 1u;
    purr_rows_plan_prepare(p, 0u, &w.arch0_Item, &purr_columns_arch0_Item, flipped, 2u);
    PURR_REQUIRE(p->filter != flipped && p->filter[1].need == flipped[1].need);
    PURR_REQUIRE(find_first(&w, original, 2u) == NULL && find_first(&w, flipped, 2u) == NULL);
    purr_rows_cache_prepare(&w);
    PURR_REQUIRE(find_first(&w, original, 2u) != NULL);
    purr_world_free(&w);
}

PURR_TEST(sparse_cache_private_lookup_rejects_replaced_pages_and_row_counts)
{
    purr_world w = {0};
    init_small(&w);
    purr_rows_filter filter[2];
    memcpy(filter, w.purr_rows_cache->plan[0].filter, sizeof filter);
    PURR_REQUIRE(find_first(&w, filter, 2u) != NULL);
    const uint32_t rows = w.arch0_Item.count;
    w.arch0_Item.count--;
    PURR_REQUIRE(find_first(&w, filter, 2u) == NULL);
    w.arch0_Item.count = rows;
    PURR_REQUIRE(find_first(&w, filter, 2u) != NULL);
    purr_page *const held = w.arch0_Item.pages[filter[0].column];
    // The cache's retained reference forces this existing mutation path to
    // replace the page, even though its bytes need not change for this probe.
    (void)purr_table_column_mut(&w.arch0_Item, &purr_columns_arch0_Item, 0u, filter[0].column);
    PURR_REQUIRE(w.arch0_Item.pages[filter[0].column] != held);
    PURR_REQUIRE(find_first(&w, filter, 2u) == NULL);
    purr_rows_cache_prepare(&w);
    PURR_REQUIRE(find_first(&w, filter, 2u) != NULL);
    purr_world_free(&w);
}

PURR_TEST(sparse_cache_private_empty_plan_releases_retained_pages)
{
    purr_world w = {0};
    init_small(&w);
    purr_rows_plan *const p = &w.purr_rows_cache->plan[0];
    purr_rows_filter filter[2];
    memcpy(filter, p->filter, sizeof filter);
    purr_page *const held = w.arch0_Item.pages[filter[0].column];
    const uint32_t refs = held->refs;
    const purr_table empty = {0};
    purr_rows_plan_prepare(p, 0u, &empty, &purr_columns_arch0_Item, filter, 2u);
    PURR_REQUIRE(p->chunks == 0u && !p->chunk && !p->pages);
    PURR_REQUIRE(held->refs == refs - 1u);
    purr_world_free(&w);
}

PURR_TEST(sparse_cache_private_saturated_references_keep_the_fallback_safe)
{
    purr_world source = {0}, cold = {0};
    init_small(&source);
    purr_rows_filter filter[2];
    memcpy(filter, source.purr_rows_cache->plan[0].filter, sizeof filter);
    purr_world_copy(&cold, &source);
    PURR_REQUIRE(cold.purr_rows_cache == NULL);
    purr_page *const page = cold.arch0_Item.pages[filter[0].column];
    const uint32_t refs = page->refs;
    page->refs = UINT32_MAX;
    // There are no structural changes in this tick. Update changes only its
    // ordinary component lanes; cache preparation must not wrap this count.
    purr_world_tick(&cold);
    PURR_REQUIRE(page->refs == UINT32_MAX);
    PURR_REQUIRE(find_first(&cold, filter, 2u) == NULL);
    page->refs = refs;
    purr_world_tick(&source);
    PURR_REQUIRE(purr_world_hash(&cold) == purr_world_hash(&source));
    purr_rows_cache_prepare(&cold);
    PURR_REQUIRE(find_first(&cold, filter, 2u) != NULL);
    purr_world_free(&cold);
    purr_world_free(&source);
}

typedef struct private_arch {
    purr_table *table;
    const purr_columns *columns;
    uint32_t item, extra, gauge, needed, blocked;
} private_arch;

static private_arch private_arch_at(purr_world *w, const uint32_t archetype)
{
    if (archetype == 0u) {
        return (private_arch){&w->arch0_Item, &purr_columns_arch0_Item,
            purr_column_arch0_Item_Item, 0u, 0u,
            purr_column_arch0_Item_Needed - 1u, purr_column_arch0_Item_Blocked - 1u};
    }
    return (private_arch){&w->arch1_Item_Extra_Gauge, &purr_columns_arch1_Item_Extra_Gauge,
        purr_column_arch1_Item_Extra_Gauge_Item, purr_column_arch1_Item_Extra_Gauge_Extra,
        purr_column_arch1_Item_Extra_Gauge_Gauge,
        purr_column_arch1_Item_Extra_Gauge_Needed - 1u, purr_column_arch1_Item_Extra_Gauge_Blocked - 1u};
}

static purr_page *private_page(private_arch a, const uint32_t chunk, const uint32_t column)
{
    return a.table->pages[(size_t)chunk * a.columns->count + column];
}

static void private_init_large(purr_world *w)
{
    purr_world_init(w, 1.0f / 64.0f);
    w->Rules.count = 4163;
    w->Rules.extras = true;
    purr_world_tick(w);
    PURR_REQUIRE(w->arch0_Item.count == 2081u && w->arch1_Item_Extra_Gauge.count == 2082u);
    for (uint32_t a = 0u; a < 2u; a++) {
        const private_arch at = private_arch_at(w, a);
        const uint32_t capacity = 1u << at.columns->shift;
        PURR_REQUIRE(at.table->chunks == (at.table->count + capacity - 1u) / capacity);
        PURR_REQUIRE(at.table->chunks > 1u && at.table->count % capacity != 0u);
        for (uint32_t c = 0u; c < at.table->chunks; c++) {
            const uint32_t rows = purr_table_rows(at.table, at.columns->shift, c);
            uint8_t *needed = purr_table_column_mut(at.table, at.columns, c, at.needed);
            uint8_t *blocked = purr_table_column_mut(at.table, at.columns, c, at.blocked);
            // Every full chunk and both short tails have a rare positive
            // selection, independently of chunk capacity, spawn ordering or IDs.
            for (uint32_t i = 0u; i < rows; i++) {
                needed[i] = (uint8_t)(i % 97u == 0u);
                blocked[i] = (uint8_t)((i + 53u) % 191u == 0u);
            }
        }
    }
    purr_rows_cache_prepare(w);
}

static void private_same_worlds(purr_world *a, purr_world *b)
{
    // Compare validity metadata before world_hash can fill a wrongly dirtied
    // unchanged page. In particular, a late shared lane must not let a fast
    // probe invalidate earlier private lanes before entering the slow path.
    for (uint32_t arch = 0u; arch < 2u; arch++) {
        const private_arch aa = private_arch_at(a, arch), bb = private_arch_at(b, arch);
        PURR_REQUIRE(aa.table->count == bb.table->count && aa.table->chunks == bb.table->chunks);
        for (uint32_t c = 0u; c < aa.table->chunks; c++) {
            const uint32_t rows = purr_table_rows(aa.table, aa.columns->shift, c);
            for (uint32_t column = 0u; column < aa.columns->count; column++) {
                const purr_page *pa = private_page(aa, c, column), *pb = private_page(bb, c, column);
                PURR_REQUIRE(pa->refs == pb->refs && pa->hashed == pb->hashed && pa->was == pb->was);
                if (pa->hashed != UINT32_MAX) PURR_REQUIRE(pa->hash == pb->hash);
                PURR_REQUIRE(memcmp(purr_page_data(pa), purr_page_data(pb), (size_t)rows * aa.columns->sizes[column]) == 0);
            }
        }
    }
    PURR_REQUIRE(purr_world_hash(a) == purr_world_hash(b));
    const uint32_t size = purr_world_pack(a, NULL, 0u);
    PURR_REQUIRE(size == purr_world_pack(b, NULL, 0u));
    uint8_t *const left = purr_alloc(size), *const right = purr_alloc(size);
    PURR_REQUIRE(purr_world_pack(a, left, size) == size && purr_world_pack(b, right, size) == size);
    PURR_CHECK(memcmp(left, right, size) == 0);
    free(right);
    free(left);
}

typedef struct private_holds {
    purr_page **pages;
    uint32_t count, room;
} private_holds;

static void private_hold(private_holds *holds, purr_page *page)
{
    if (holds->count == holds->room) {
        const uint32_t room = holds->room ? holds->room * 2u : 16u;
        purr_page **const pages = realloc(holds->pages, (size_t)room * sizeof *pages);
        PURR_REQUIRE(pages != NULL);
        holds->pages = pages;
        holds->room = room;
    }
    purr_page_retain(page);
    holds->pages[holds->count++] = page;
}

static void private_release(private_holds *holds)
{
    for (uint32_t i = 0u; i < holds->count; i++) purr_page_release(holds->pages[i], 1u);
    free(holds->pages);
    *holds = (private_holds){0};
}

static void private_share_gauges(purr_world *w, private_holds *holds)
{
    const private_arch a = private_arch_at(w, 1u);
    for (uint32_t c = 0u; c < a.table->chunks; c++) {
        for (uint32_t k = 0u; k < 4u; k++) {
            purr_page *const page = private_page(a, c, a.gauge + k);
            while (page->refs < 3u) private_hold(holds, page);
        }
    }
}

static void private_mixed_refs(purr_world *w, private_holds *holds)
{
    static const uint32_t mixed[] = {1u, 2u, 3u, 1u, 2u, 1u, 1u, 3u};
    for (uint32_t arch = 0u; arch < 2u; arch++) {
        const private_arch a = private_arch_at(w, arch);
        for (uint32_t c = 0u; c < a.table->chunks; c++) {
            for (uint32_t k = 0u; k < 8u; k++) {
                // A late shared Item lane in arch0 and a late shared Extra
                // lane in arch1 check all-page proof before hash mutation.
                const uint32_t wanted = c ? mixed[k] : arch == 0u && k == 7u ? 2u : 1u;
                if (wanted == 1u) (void)purr_table_column_mut(a.table, a.columns, c, a.item + k);
                purr_page *const page = private_page(a, c, a.item + k);
                while (page->refs < wanted) private_hold(holds, page);
                PURR_REQUIRE(page->refs == wanted);
            }
            for (uint32_t k = 0u; arch == 1u && k < 5u; k++) {
                const uint32_t wanted = c ? mixed[k] : k == 4u ? 3u : 1u;
                if (wanted == 1u) (void)purr_table_column_mut(a.table, a.columns, c, a.extra + k);
                purr_page *const page = private_page(a, c, a.extra + k);
                while (page->refs < wanted) private_hold(holds, page);
                PURR_REQUIRE(page->refs == wanted);
            }
        }
    }
    private_share_gauges(w, holds);
}

static void private_run_task_pairs(purr_world *fast, purr_world *slow)
{
    uint64_t work = 0u;
    const uint32_t update_tasks = purr_tasks_Update(fast, &work);
    const uint32_t expected_update = fast->arch0_Item.chunks + fast->arch1_Item_Extra_Gauge.chunks;
    PURR_REQUIRE(update_tasks == expected_update && update_tasks == purr_tasks_Update(slow, &work));
    for (uint32_t task = 0u; task < update_tasks; task++) {
        purr_task_Update(fast, task, 1u);
        purr_task_Update_slow(slow, task, 1u);
        private_same_worlds(fast, slow);
    }
    const uint32_t extra_tasks = purr_tasks_UpdateExtra(fast, &work);
    PURR_REQUIRE(extra_tasks == fast->arch1_Item_Extra_Gauge.chunks &&
                 extra_tasks == purr_tasks_UpdateExtra(slow, &work));
    for (uint32_t task = 0u; task < extra_tasks; task++) {
        purr_task_UpdateExtra(fast, task, 1u);
        purr_task_UpdateExtra_slow(slow, task, 1u);
        private_same_worlds(fast, slow);
    }
}

PURR_TEST(sparse_cache_private_task_fast_paths_match_slow_across_archetypes_and_tails)
{
    purr_world fast = {0}, slow = {0};
    private_holds fast_holds = {0}, slow_holds = {0};
    private_init_large(&fast);
    private_init_large(&slow);
    private_share_gauges(&fast, &fast_holds);
    private_share_gauges(&slow, &slow_holds);
    private_same_worlds(&fast, &slow);
    private_run_task_pairs(&fast, &slow);
    private_release(&fast_holds);
    private_release(&slow_holds);
    purr_world_free(&fast);
    purr_world_free(&slow);
}

PURR_TEST(sparse_cache_private_task_fallback_keeps_mixed_reference_snapshots_and_hashes)
{
    purr_world fast = {0}, slow = {0}, fast_kept = {0}, slow_kept = {0};
    private_holds fast_holds = {0}, slow_holds = {0};
    private_init_large(&fast);
    private_init_large(&slow);
    purr_world_copy(&fast_kept, &fast);
    purr_world_copy(&slow_kept, &slow);
    private_mixed_refs(&fast, &fast_holds);
    private_mixed_refs(&slow, &slow_holds);
    private_same_worlds(&fast, &slow);
    const uint64_t fast_before = purr_world_hash(&fast_kept), slow_before = purr_world_hash(&slow_kept);
    private_run_task_pairs(&fast, &slow);
    PURR_REQUIRE(purr_world_hash(&fast_kept) == fast_before && purr_world_hash(&slow_kept) == slow_before);
    private_same_worlds(&fast_kept, &slow_kept);
    private_release(&fast_holds);
    private_release(&slow_holds);
    purr_world_free(&fast_kept);
    purr_world_free(&slow_kept);
    purr_world_free(&fast);
    purr_world_free(&slow);
}

PURR_TEST(sparse_cache_private_task_stale_keys_and_zero_matches_use_the_correct_offsets)
{
    purr_world fast = {0}, slow = {0};
    private_init_large(&fast);
    private_init_large(&slow);
    const private_arch fa = private_arch_at(&fast, 1u), sa = private_arch_at(&slow, 1u);
    // Retained presence references force replacement without changing bytes;
    // neither cache may be prepared again before these direct task calls.
    purr_page *const was = private_page(fa, 1u, fa.needed);
    PURR_REQUIRE(was->refs > 1u); // A published cache really retains this presence page.
    (void)purr_table_column_mut(fa.table, fa.columns, 1u, fa.needed);
    (void)purr_table_column_mut(sa.table, sa.columns, 1u, sa.needed);
    PURR_REQUIRE(private_page(fa, 1u, fa.needed) != was);
    private_same_worlds(&fast, &slow);
    private_run_task_pairs(&fast, &slow);

    for (uint32_t a = 0u; a < 2u; a++) {
        const private_arch ff = private_arch_at(&fast, a), ss = private_arch_at(&slow, a);
        // All chunks become zero-pass, including both tails and the second
        // archetype's nonzero task offset. No changed lane should be dirtied.
        for (uint32_t c = 0u; c < ff.table->chunks; c++) {
            const uint32_t rows = purr_table_rows(ff.table, ff.columns->shift, c);
            memset(purr_table_column_mut(ff.table, ff.columns, c, ff.needed), 0, rows);
            memset(purr_table_column_mut(ss.table, ss.columns, c, ss.needed), 0, rows);
        }
    }
    purr_rows_cache_prepare(&fast);
    purr_rows_cache_prepare(&slow);
    private_same_worlds(&fast, &slow);
    const uint64_t before = purr_world_hash(&fast);
    private_run_task_pairs(&fast, &slow);
    PURR_REQUIRE(purr_world_hash(&fast) == before);
    purr_world_free(&fast);
    purr_world_free(&slow);
}
