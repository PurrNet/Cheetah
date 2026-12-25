// A cache belongs to one world, but none of its derived bytes is simulation
// state. Retaining presence pages makes pointer identity an exact proof of
// unchanged membership. Only the tick's caller changes references or plans.
static bool rows_cache_fits(const gen *g, const decl *sys, const int a)
{
    return sys->per_entity && !sys->extern_system && !arch_local(g, a) && runs_on(g, sys, a)
        && !rows_batched(g, sys, a) && rows_selectable(g, sys, a) && !scene_filtered(g, sys, a)
        && arch_shift(g, a) <= 11;
}

// Numbers the plans, before anything is generated: each lookup names its own, and counting to it again was
// systems times archetypes for each one. A build's ordinals are lookup hints, never cache validity: a same-layout
// reload can change either a system's filters or its place in this list.
static void rows_cache_number(gen *g)
{
    const int systems = g->prog->systems.count, archetypes = g->prog->archetypes.count;
    g->rows_cache_ids = arena_alloc(sizeof *g->rows_cache_ids * (size_t)(systems * archetypes + 1));
    g->rows_cache_plans = 0;
    for (int s = 0; s < systems; s++) {
        for (int a = 0; a < archetypes; a++) {
            const bool fits = rows_cache_fits(g, g->prog->systems.items[s], a);
            g->rows_cache_ids[s * archetypes + a] = fits ? g->rows_cache_plans++ : -1;
        }
    }
}

// The plan of `sys`'s rows of archetype `a`, or -1 (a handler or a view is no system, and keeps none).
static int rows_cache_id(const gen *g, const decl *sys, const int a)
{
    const int at = sys->index;
    if (at < 0 || at >= g->prog->systems.count || g->prog->systems.items[at] != sys) return -1;
    return g->rows_cache_ids[at * g->prog->archetypes.count + a];
}

static bool rows_cacheable(const gen *g, const decl *sys, const int a)
{
    return rows_cache_id(g, sys, a) >= 0;
}

static int rows_cache_count(const gen *g)
{
    return g->rows_cache_plans;
}

static bool gen_rows_cache_prefetchable(const gen *g, const decl *sys, const int a)
{
    int bytes = 0;
    bool writes = false;
    for (int c = 0; c < g->prog->components.count; c++) {
        if (!rows_take(g, sys, a, c)) continue;
        const int size = decl_layout(g->prog->components.items[c]).size;
        if (size > 128 - bytes) return false;
        bytes += size;
        writes |= changes_component(sys, c, false);
    }
    return writes && bytes >= 32;
}

static void gen_rows_cache_prefetch(gen *g, const decl *sys, const int a, const bool warm)
{
    sb *o = &g->c;
    sb_put(o, "#if !defined(__wasm__)\n");
    if (warm) sb_put(o, "    const bool purr_prefetch = purr_selection->pass < (purr_selection->rows + 63u) / 64u;\n"
                       "    for (uint32_t purr_warm = purr_from; purr_prefetch && purr_warm < purr_to && purr_warm - purr_from < 4u; purr_warm++) {\n"
                       "        const uint32_t purr_prefetch_i = purr_selected[purr_warm];\n");
    else sb_put(o, "        if (purr_prefetch && purr_to - purr_pick > 4u) {\n"
                   "            const uint32_t purr_prefetch_i = purr_selected[purr_pick + 4u];\n");
    for (int c = 0; c < g->prog->components.count; c++) {
        if (!rows_take(g, sys, a, c)) continue;
        const decl *d = g->prog->components.items[c];
        const lane_mask used = system_comp_lanes(g, sys, a, c); // (row_lanes_codegen.inc)
        // Where the loop finds each (gen_rows_columns): of a component it changes, purr_col_ has those written alone,
        // and purr_in_ the ones its rows only read
        const bool changed = changes_component(sys, c, false), apart = changed && !world_reads_own_writes(sys);
        const lane_mask written = changed ? written_lanes(g, sys, c) : (lane_mask){{0}};
        for (int k = 0; k < comp_lanes(d); k++) {
            if (!lane_has(&used, k)) continue;
            const bool read = apart && !lane_has(&written, k);
            sb_printf(o, "%s__builtin_prefetch(purr_%s_%s[%d] + (size_t)purr_prefetch_i * %du, %d, 3);\n",
                      warm ? "        " : "            ", read ? "in" : "col", type_cname(d), k, comp_width(d), changed && !read ? 1 : 0);
        }
    }
    sb_printf(o, "%s}\n#endif\n", warm ? "    " : "        ");
}

// The sparse components a system's rows of an archetype pass by: each one's presence column, and whether it's needed or
// left out
static int rows_cache_filter_count(const gen *g, const decl *sys, const int a)
{
    int count = 0;
    for (int c = 0; c < g->prog->components.count; c++) {
        count += comp_sparse(g, c) && arch_stores(g, a, c) && (mask_has(sys->need_mask, c) || mask_has(sys->without_mask, c));
    }
    return count;
}

static void gen_rows_cache_filters(gen *g, const decl *sys, const int a)
{
    for (int c = 0, count = 0; c < g->prog->components.count; c++) {
        if (!comp_sparse(g, c) || !arch_stores(g, a, c)) continue;
        if (!mask_has(sys->need_mask, c) && !mask_has(sys->without_mask, c)) continue;
        sb_printf(&g->c, "%s{%du, %du}", count++ ? ", " : "", arch_presence(g, a, c), mask_has(sys->need_mask, c) ? 1 : 0);
    }
}

// Generic owned payloads contain neither executable addresses nor pointers to
// static descriptors. Keep this layout stable within PURR_ROWS_CACHE_ABI.
static void gen_rows_cache_helpers(gen *g)
{
    const int plans = rows_cache_count(g);
    if (!plans) return;
    sb *o = &g->c;
    sb_put(o,
        "typedef struct purr_rows_filter { uint32_t column, need; } purr_rows_filter;\n"
        "typedef struct purr_rows_chunk {\n"
        "    uint32_t rows, pass;\n"
        "    bool ready;\n"
        "    uint16_t selected[128];\n"
        "} purr_rows_chunk;\n"
        "typedef struct purr_rows_plan {\n"
        "    uint32_t archetype, shift, filters, chunks;\n"
        "    purr_rows_filter *filter;\n"
        "    purr_page **pages;\n"
        "    purr_rows_chunk *chunk;\n"
        "} purr_rows_plan;\n"
        "struct purr_rows_cache {\n"
        "    uint32_t abi, plans;\n"
        "    purr_rows_plan *plan;\n"
        "};\n\n"
        "PURR_HELPER void purr_rows_plan_free(purr_rows_plan *p)\n{\n"
        "    for (size_t i = 0; i < (size_t)p->chunks * p->filters; i++) purr_page_release(p->pages[i], 1u);\n"
        "    free(p->filter);\n    free(p->pages);\n    free(p->chunk);\n    memset(p, 0, sizeof *p);\n}\n\n"
        "PURR_HELPER void purr_rows_cache_free(struct purr_rows_cache *cache)\n{\n"
        "    if (!cache) return;\n"
        "    for (uint32_t i = 0; i < cache->plans; i++) purr_rows_plan_free(&cache->plan[i]);\n"
        "    free(cache->plan);\n    free(cache);\n}\n\n"
        "PURR_HELPER void purr_rows_plan_prepare(purr_rows_plan *p, const uint32_t archetype,\n"
        "    const purr_table *t, const purr_columns *c, const purr_rows_filter *filter, const uint32_t filters)\n{\n"
        "    if (p->archetype != archetype || p->shift != c->shift || p->filters != filters\n"
        "        || memcmp(p->filter, filter, (size_t)filters * sizeof *filter)) {\n"
        "        purr_rows_plan_free(p);\n"
        "        p->archetype = archetype;\n        p->shift = c->shift;\n        p->filters = filters;\n"
        "        p->filter = purr_alloc_zeroed(filters, sizeof *p->filter);\n"
        "        memcpy(p->filter, filter, (size_t)filters * sizeof *filter);\n    }\n"
        "    if (p->chunks == t->chunks) return;\n"
        "    if (filters && (size_t)t->chunks > SIZE_MAX / sizeof *p->pages / filters) purr_out_of_memory();\n"
        "    purr_rows_chunk *chunk = t->chunks ? purr_alloc_zeroed(t->chunks, sizeof *chunk) : NULL;\n"
        "    purr_page **pages = t->chunks ? purr_alloc_zeroed((size_t)t->chunks * filters, sizeof *pages) : NULL;\n"
        "    const uint32_t keep = p->chunks < t->chunks ? p->chunks : t->chunks;\n"
        "    if (keep) {\n        memcpy(chunk, p->chunk, (size_t)keep * sizeof *chunk);\n"
        "        memcpy(pages, p->pages, (size_t)keep * filters * sizeof *pages);\n    }\n"
        "    for (size_t i = (size_t)keep * filters; i < (size_t)p->chunks * filters; i++) purr_page_release(p->pages[i], 1u);\n"
        "    free(p->chunk);\n    free(p->pages);\n    p->chunk = chunk;\n    p->pages = pages;\n    p->chunks = t->chunks;\n}\n\n");
    sb_put(o,
        "PURR_HELPER bool purr_rows_chunk_hold(purr_rows_plan *p, const purr_table *t, const purr_columns *c, const uint32_t chunk)\n{\n"
        "    purr_rows_chunk *entry = &p->chunk[chunk];\n"
        "    purr_page **held = p->pages + (size_t)chunk * p->filters;\n"
        "    const uint32_t rows = purr_table_rows(t, c->shift, chunk);\n"
        "    bool same = entry->ready && entry->rows == rows;\n"
        "    for (uint32_t f = 0; same && f < p->filters; f++)\n"
        "        same = held[f] == t->pages[(size_t)chunk * c->count + p->filter[f].column];\n"
        "    if (same) return false;\n"
        "    for (uint32_t f = 0; f < p->filters; f++) { purr_page_release(held[f], 1u); held[f] = NULL; }\n"
        "    entry->ready = false;\n    entry->rows = rows;\n    entry->pass = 0u;\n"
        "    for (uint32_t f = 0; f < p->filters; f++) {\n"
        "        purr_page *page = t->pages[(size_t)chunk * c->count + p->filter[f].column];\n"
        "        if (purr_page_refs(page) == UINT32_MAX) {\n"
        "            for (uint32_t k = 0; k < f; k++) { purr_page_release(held[k], 1u); held[k] = NULL; }\n"
        "            return false; // A cache must never wrap a page's reference count.\n        }\n"
        "        purr_page_retain(page);\n        held[f] = page;\n    }\n    return true;\n}\n\n"
        "PURR_HELPER const purr_rows_chunk *purr_rows_cache_find(const struct purr_rows_cache *cache, const uint32_t id,\n"
        "    const uint32_t archetype, const purr_table *t, const purr_columns *c, const uint32_t chunk,\n"
        "    const purr_rows_filter *filter, const uint32_t filters)\n{\n"
        "    if (!cache || cache->abi != PURR_ROWS_CACHE_ABI || id >= cache->plans) return NULL;\n"
        "    const purr_rows_plan *p = &cache->plan[id];\n"
        "    if (p->archetype != archetype || p->shift != c->shift || p->filters != filters\n"
        "        || chunk >= p->chunks || chunk >= t->chunks || memcmp(p->filter, filter, (size_t)filters * sizeof *filter)) return NULL;\n"
        "    const purr_rows_chunk *entry = &p->chunk[chunk];\n"
        "    if (!entry->ready || entry->rows != purr_table_rows(t, c->shift, chunk)) return NULL;\n"
        "    for (uint32_t f = 0; f < filters; f++)\n"
        "        if (p->pages[(size_t)chunk * filters + f] != t->pages[(size_t)chunk * c->count + filter[f].column]) return NULL;\n"
        "    return entry;\n}\n\n"
        "PURR_HELPER uint32_t purr_rows_cache_lower(const purr_rows_chunk *entry, const uint32_t row)\n{\n"
        "    uint32_t lo = 0u, hi = entry->pass;\n"
        "    while (lo < hi) {\n        const uint32_t mid = lo + (hi - lo) / 2u;\n"
        "        if (entry->selected[mid] < row) lo = mid + 1u;\n        else hi = mid;\n    }\n    return lo;\n}\n\n");

    sb_put(o, "static void purr_rows_cache_prepare(purr_world *w)\n{\n");
    sb_printf(o, "    if (w->purr_rows_cache && w->purr_rows_cache->plans != %du) {\n"
                 "        purr_rows_cache_free(w->purr_rows_cache);\n        w->purr_rows_cache = NULL;\n    }\n"
                 "    if (!w->purr_rows_cache) {\n        w->purr_rows_cache = purr_alloc_zeroed(1u, sizeof *w->purr_rows_cache);\n"
                 "        w->purr_rows_cache->abi = PURR_ROWS_CACHE_ABI;\n        w->purr_rows_cache->plans = %du;\n"
                 "        w->purr_rows_cache->plan = purr_alloc_zeroed(%du, sizeof *w->purr_rows_cache->plan);\n    }\n",
              plans, plans, plans);
    // Every plan's table and filters, in the plans' order, and one loop over them: few of a big game's tables have rows
    sb_put(o, "    static const struct { uint16_t arch, filters; } purr_plans[] = {\n");
    int most = 1;
    for (int s = 0, id = 0; s < g->prog->systems.count; s++) {
        const decl *sys = g->prog->systems.items[s];
        for (int a = 0; a < g->prog->archetypes.count; a++) {
            if (!rows_cacheable(g, sys, a)) continue;
            const int filters = rows_cache_filter_count(g, sys, a);
            if (filters > most) most = filters;
            sb_printf(o, "%s{%d, %d},%s", id % 16 ? " " : "        ", a, filters, id % 16 == 15 ? "\n" : "");
            id++;
        }
    }
    sb_put(o, "\n    };\n    static const purr_rows_filter purr_filters[] = { // ...one plan's after another's\n");
    for (int s = 0; s < g->prog->systems.count; s++) {
        const decl *sys = g->prog->systems.items[s];
        for (int a = 0; a < g->prog->archetypes.count; a++) {
            if (!rows_cacheable(g, sys, a)) continue;
            sb_put(o, "        ");
            gen_rows_cache_filters(g, sys, a);
            sb_put(o, ",\n");
        }
    }
    sb_printf(o, "    };\n"
                 "    const purr_rows_filter *purr_filter = purr_filters;\n"
                 "    for (uint32_t purr_id = 0u; purr_id < %du; purr_filter += purr_plans[purr_id++].filters) {\n"
                 "        const uint32_t purr_a = purr_plans[purr_id].arch, purr_count = purr_plans[purr_id].filters;\n"
                 "        const purr_table *const purr_t = purr_arch_table_c(w, purr_a);\n"
                 "        purr_rows_plan *const purr_plan = &w->purr_rows_cache->plan[purr_id];\n"
                 "        if (!purr_t->chunks && !purr_plan->chunks) continue;\n"
                 "        const purr_columns *const purr_cols = purr_arches[purr_a].columns;\n"
                 "        purr_rows_plan_prepare(purr_plan, purr_a, purr_t, purr_cols, purr_filter, purr_count);\n"
                 "        for (uint32_t purr_c = 0u; purr_c < purr_t->chunks; purr_c++) {\n"
                 "            if (!purr_rows_chunk_hold(purr_plan, purr_t, purr_cols, purr_c)) continue;\n"
                 "            purr_rows_chunk *const purr_entry = &purr_plan->chunk[purr_c];\n"
                 "            const uint8_t *purr_pres[%d];\n"
                 "            for (uint32_t f = 0u; f < purr_count; f++) purr_pres[f] = purr_table_column(purr_t, purr_cols, purr_c, purr_filter[f].column);\n"
                 "            const uint8_t *const purr_first = purr_pres[0];\n"
                 "            const bool purr_need = purr_filter[0].need != 0u;\n"
                 "            uint32_t purr_pass = 0u;\n"
                 "            for (uint32_t purr_i = 0u; purr_i < purr_entry->rows; purr_i++) {\n"
                 "                bool purr_in = (purr_first[purr_i] != 0u) == purr_need;\n"
                 "                for (uint32_t f = 1u; f < purr_count; f++) purr_in &= (purr_pres[f][purr_i] != 0u) == (purr_filter[f].need != 0u);\n"
                 "                if (purr_pass < 128u) purr_entry->selected[purr_pass] = (uint16_t)purr_i;\n"
                 "                purr_pass += purr_in;\n            }\n"
                 "            purr_entry->pass = purr_pass;\n            purr_entry->ready = true;\n        }\n    }\n}\n\n",
              plans, most);
}

// A chunk with holes has none: what's kept is of all of its rows, and its loops go through runs of entities. With `sat`,
// the archetype's plan and its filters are the table's (sys_arch_table).
static void gen_rows_cache_lookup(gen *g, const decl *sys, const int a, const char *pad, const sys_arch_table *sat)
{
    sb *o = &g->c;
    sb_printf(o, "%sconst purr_rows_chunk *purr_cached = !purr_table_whole(purr_t, purr_c) ? NULL : purr_rows_cache_find(purr_w->purr_rows_cache, ", pad);
    if (sat) {
        sb_printf(o, "purr_sa->plan, purr_sa->arch, purr_t, purr_cols, purr_c, purr_sa->pres, %du);\n", sat->pres_count);
        return;
    }
    sb_printf(o, "%du, %du, purr_t, %s, purr_c, (const purr_rows_filter[]){", rows_cache_id(g, sys, a), a, arch_columns(g, a));
    gen_rows_cache_filters(g, sys, a);
    sb_printf(o, "}, %du);\n", rows_cache_filter_count(g, sys, a));
}
