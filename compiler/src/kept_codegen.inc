// `cached` functions that go through a query's rows (decl.keeps): a list of the players, asked for by every enemy.
//
// Each form of one (borrow_variant) is generated under another name (purr_kept_run_<name>), and its own name is a
// wrapper: it gives the result the world kept, or runs the code and keeps what it gives.
//
// What says a result still holds is what says an index does (index_codegen.inc): each admitted table's chunks, each
// chunk's rows, and the pages the code can have read of it (the entity column, the presence bytes the query's filters
// read, the lanes of the components it binds). The kept result holds a reference to each page, so whoever writes one
// copies it first, and a page that's the same page holds the same bytes. It's kept at a site of the world's own cache,
// never copied, hashed or packed, which a copy of the world takes: a world set back to a snapshot keeps its results.
//
// Every row of a system may ask at once, on many threads, so finding one kept takes no lock and writes nothing: a
// result never changes once it's at its site, and one that's replaced stays until the world next runs, when no code
// of its own is reading (purr_index_cache_prepare). Where the rows change over and over within one run of the tick,
// only the first few results are kept (PURR_KEPT_MOST), so what they hold on to is bounded.

static type kept_element(const decl *m)
{
    return m->result.kind == TY_LIST ? list_elem(m->result.decl) : m->result;
}

// Whether this form of a function gives what was kept: it's handed the match's own rows as they are, by code that
// runs in the match. Any other (a view's rows, another shard's) runs its code.
static bool kept_variant(const gen *g, const borrow_variant *v)
{
    const decl *m = v->routine;
    if (!m->is_cached || !m->keeps || g->opts->no_cached || g->opts->no_loop_indexes || sharded(g)) return false;
    for (int i = 0; i < m->params.count; i++) {
        const param *q = source_query(v->sources[i]);
        const decl *owner = v->sources[i].owner;
        if (q->query_local || q->query_rows || q->owner_world || m->params.items[i].owner_world || owner->is_view || owner->is_local) return false;
        if (q->query_scenes.in.count || q->query_scenes.out.count) return false;
        for (int k = 0; k < q->query.count; k++) {
            if (q->query.items[k].previous || q->query.items[k].verified) return false;
        }
        // ...or code that writes what it reads: a system's rows are written where they are, their pages taken once
        // for all of them, so there one that's the same page needn't hold the same bytes
        for (int k = 0; k < m->params.items[i].query.count; k++) {
            const param *of = &m->params.items[i].query.items[k];
            if (param_binding(of) && borrow_owner_writes(owner, of->type.decl)) return false;
        }
    }
    return true;
}

static bool kept_any(const gen *g)
{
    for (int i = 0; i < g->borrows.count; i++) if (kept_variant(g, g->borrows.items[i])) return true;
    return false;
}

static const char *kept_name(const borrow_variant *v, const char *what)
{
    sb b = {0};
    sb_printf(&b, "purr_kept_%s_%s", what, borrow_cname(v) + strlen("purr_"));
    return b.data;
}

// What a site's own result is, before the sites (gen_index_helpers)
static void gen_kept_types(gen *g)
{
    sb_put(&g->c,
        "// A result kept of the rows it was worked out from (cached functions that go through a query)\n"
        "#define PURR_KEPT_MOST 8u // Results a site keeps in one run of the tick\n"
        "typedef struct purr_kept {\n"
        "    struct purr_kept *next; // One that was replaced: the next of them\n"
        "    uint32_t refs;          // The sites it's at, of this world and its copies\n"
        "    uint32_t facts, holds;  // What it was made from: numbers and pages as numbers, and the pages, held\n"
        "    int32_t count;          // Its elements\n"
        "    uint64_t fact[];        // ...the facts, the pages, the elements\n"
        "} purr_kept;\n"
        "#define PURR_KEPT_PAGES(k) ((purr_page **)((k)->fact + (k)->facts))\n"
        "#define PURR_KEPT_ITEMS(k) ((void *)(PURR_KEPT_PAGES(k) + (k)->holds))\n"
        "#ifdef PURR_INDEX_STATS\n"
        "uint64_t purr_kept_stats[2]; // For tests: results given as they were kept, and results kept\n"
        "#define PURR_KEPT_STAT(i) __atomic_add_fetch(&purr_kept_stats[i], 1u, __ATOMIC_RELAXED)\n"
        "#else\n#define PURR_KEPT_STAT(i) ((void)0)\n#endif\n"
        "// This program's own number among its process's: an address that's never let go of. A world outlives the code a\n"
        "// hot reload replaces, and what that gave is no result of the new code's\n"
        "PURR_HELPER uint64_t purr_kept_build(void)\n{\n"
        "    static void *own;\n"
        "    void *is = __atomic_load_n(&own, __ATOMIC_ACQUIRE);\n"
        "    if (is) return (uint64_t)(uintptr_t)is;\n"
        "    void *const made = purr_alloc(8u);\n"
        "    if (__atomic_compare_exchange_n(&own, &is, made, false, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return (uint64_t)(uintptr_t)made;\n"
        "    free(made);\n    return (uint64_t)(uintptr_t)is;\n}\n"
        "PURR_HELPER void purr_kept_release(purr_kept *k)\n{\n"
        "    if (!k || __atomic_sub_fetch(&k->refs, 1u, __ATOMIC_ACQ_REL)) return;\n"
        "    for (uint32_t i = 0; i < k->holds; i++) purr_page_release(PURR_KEPT_PAGES(k)[i], 1u);\n"
        "    free(k);\n}\n\n"
        "PURR_HELPER void purr_kept_let_go(purr_kept **gone)\n{\n"
        "    for (purr_kept *k = *gone, *next; k; k = next) {\n"
        "        next = k->next;\n        purr_kept_release(k);\n    }\n"
        "    *gone = NULL;\n}\n\n");
}

// A form's facts, in one order: compared with `is` (UINT32_MAX at the first that differs), or written to `to` and
// `held`, or only counted
static void gen_kept_facts(gen *g, const borrow_variant *v)
{
    sb *o = &g->c;
    const decl *m = v->routine;
    sb_printf(o, "PURR_HELPER uint32_t %s(", kept_name(v, "facts"));
    for (int i = 0; i < m->params.count; i++) sb_printf(o, "const purr_world *const purr_k%d, ", i);
    sb_put(o, "const uint64_t *const is, const uint32_t count, uint64_t *const to, purr_page **const held, uint32_t *const holds)\n{\n"
              "    uint32_t at = 0, pages = 0;\n"
              "#define PURR_KEPT_FACT(v) do { const uint64_t purr_v = (v); if (is && (at >= count || is[at] != purr_v)) return UINT32_MAX; "
              "if (to) to[at] = purr_v; at++; } while (0)\n"
              "    PURR_KEPT_FACT(purr_kept_build());\n");
    for (int i = 0; i < m->params.count; i++) {
        const param *q = &m->params.items[i], *selection = source_query(v->sources[i]);
        for (int a = 0; a < g->prog->archetypes.count; a++) {
            if (!query_admits(g, selection, a)) continue;
            VEC(int) columns = {0};
            vec_push(columns, 0);
            for (int c = 0; c < g->prog->components.count; c++) {
                if (!arch_stores(g, a, c)) continue;
                if (comp_sparse(g, c) && (mask_has(selection->query_need_mask, c) || mask_has(selection->query_without_mask, c))) {
                    vec_push(columns, arch_presence(g, a, c));
                }
                bool binds = false;
                for (int k = 0; k < q->query.count; k++) binds |= param_binding(&q->query.items[k]) && q->query.items[k].type.decl == g->prog->components.items[c];
                for (int l = 0; binds && l < comp_lanes(g->prog->components.items[c]); l++) vec_push(columns, arch_column(g, a, c) + l);
            }
            sb_printf(o, "    {\n        const purr_table *const t = &purr_k%d->%s;\n", i, arch_name(g, a));
            sb_printf(o, "        PURR_KEPT_FACT(t->chunks);\n        for (uint32_t c = 0; c < t->chunks; c++) {\n"
                         "            purr_page *const *const p = t->pages + (size_t)c * (%s)->count;\n"
                         "            PURR_KEPT_FACT((uint64_t)purr_table_rows(t, %d, c) | ((uint64_t)(t->holes != 0u && t->chunk_holes[c] != 0u) << 32));\n",
                      arch_columns(g, a), arch_shift(g, a));
            sb_put(o, "            static const uint16_t columns[] = {");
            for (int k = 0; k < columns.count; k++) sb_printf(o, "%s%d", k ? ", " : "", columns.items[k]);
            sb_printf(o, "};\n            for (uint32_t k = 0; k < %du; k++) {\n"
                         "                PURR_KEPT_FACT((uint64_t)(uintptr_t)p[columns[k]]);\n"
                         "                if (held) held[pages] = p[columns[k]];\n                pages++;\n            }\n        }\n    }\n", columns.count);
        }
    }
    sb_put(o, "#undef PURR_KEPT_FACT\n    if (holds) *holds = pages;\n    return is && at != count ? UINT32_MAX : at;\n}\n\n");
}

// The wrapper that has the form's name, after its code (gen_routine)
static void gen_kept_wrapper(gen *g, const decl *m)
{
    const borrow_variant *v = g->borrow;
    sb *o = &g->c;
    const int site = ix_site(g, m->body);
    const bool list = m->result.kind == TY_LIST;
    const char *result = c_type(m->result), *element = list ? elem_ctype(kept_element(m)) : result;
    // (What a caller holds a changed copy of is something this form doesn't read: kept_variant)
    const bool bindings = takes_world_bindings(m);
    sb args = {0}, handed = {0};
    if (bindings) sb_put(&handed, "purr_bindings, ");
    for (int i = 0; i < m->params.count; i++) sb_printf(&args, "%s%s", i ? ", " : "", local_cname(g, m->params.items[i].name));
    sb_put(&handed, args.data);
    const char *facts = kept_name(v, "facts"), *run = kept_name(v, "run");
    gen_kept_facts(g, v);
    sb_printf(o, "// " STR_FMT ", cached: what it gave while the rows it goes through are the ones it was given\n", STR_ARG(m->qualified));
    gen_routine_signature(g, o, m);
    sb_printf(o, "\n{\n    purr_ix_site *const purr_s = purr_ix_site_at(%s->purr_index_cache, %du);\n"
                 "    if (!purr_s) return %s(%s);\n"
                 "    const purr_kept *const purr_k = __atomic_load_n(&purr_s->kept, __ATOMIC_ACQUIRE);\n"
                 "    if (purr_k && %s(%s, purr_k->fact, purr_k->facts, NULL, NULL, NULL) != UINT32_MAX) {\n        PURR_KEPT_STAT(0);\n",
              local_cname(g, m->params.items[0].name), site, run, handed.data, facts, args.data);
    if (list) sb_printf(o, "        return purr_list_from(PURR_KEPT_ITEMS(purr_k), purr_k->count, sizeof(%s));\n    }\n", element);
    else sb_printf(o, "        %s purr_value;\n        memcpy(&purr_value, PURR_KEPT_ITEMS(purr_k), sizeof purr_value);\n        return purr_value;\n    }\n", result);
    sb_printf(o, "    const %s purr_value = %s(%s);\n"
                 "    if (__atomic_load_n(&purr_s->kept_made, __ATOMIC_RELAXED) >= PURR_KEPT_MOST) return purr_value;\n"
                 "    uint32_t purr_pages = 0;\n"
                 "    const uint32_t purr_facts = %s(%s, NULL, 0u, NULL, NULL, &purr_pages);\n", result, run, handed.data, facts, args.data);
    sb_printf(o, "    const int32_t purr_count = %s;\n"
                 "    purr_kept *const purr_n = purr_alloc(sizeof *purr_n + ((size_t)purr_facts + purr_pages) * 8u + (size_t)purr_count * sizeof(%s));\n"
                 "    *purr_n = (purr_kept){.refs = 1u, .facts = purr_facts, .holds = purr_pages, .count = purr_count};\n"
                 "    (void)%s(%s, NULL, 0u, purr_n->fact, PURR_KEPT_PAGES(purr_n), NULL);\n",
              list ? "purr_list_count(purr_value)" : "1", element, facts, args.data);
    if (list) {
        sb_printf(o, "    bool purr_copied;\n    void *const purr_flat = purr_list_flatten(purr_value, sizeof(%s), false, &purr_copied);\n"
                     "    if (purr_count) memcpy(PURR_KEPT_ITEMS(purr_n), purr_flat, (size_t)purr_count * sizeof(%s));\n"
                     "    purr_list_unflatten(purr_value, purr_flat, sizeof(%s), false, purr_copied);\n", element, element, element);
    } else sb_put(o, "    memcpy(PURR_KEPT_ITEMS(purr_n), &purr_value, sizeof purr_value);\n");
    // A page that can take no more references isn't held, so nothing is kept. Another thread may have kept one meanwhile
    sb_printf(o, "    for (uint32_t i = 0; i < purr_pages; i++) {\n"
                 "        if (purr_page_try_retain(PURR_KEPT_PAGES(purr_n)[i])) continue;\n"
                 "        while (i > 0u) purr_page_release(PURR_KEPT_PAGES(purr_n)[--i], 1u);\n"
                 "        free(purr_n);\n        return purr_value;\n    }\n"
                 "    purr_index_lock(&purr_s->lock);\n"
                 "    purr_kept *const purr_was = purr_s->kept;\n"
                 "    const bool purr_done = purr_was && purr_was->facts == purr_facts && memcmp(purr_was->fact, purr_n->fact, (size_t)purr_facts * 8u) == 0;\n"
                 "    if (!purr_done) {\n"
                 "        if (purr_was) {\n            purr_was->next = purr_s->kept_gone;\n            purr_s->kept_gone = purr_was;\n        }\n"
                 "        __atomic_store_n(&purr_s->kept, purr_n, __ATOMIC_RELEASE);\n"
                 "        __atomic_add_fetch(&purr_s->kept_made, 1u, __ATOMIC_RELAXED);\n        PURR_KEPT_STAT(1);\n    }\n"
                 "    purr_index_unlock(&purr_s->lock);\n"
                 "    if (purr_done) purr_kept_release(purr_n);\n    return purr_value;\n}\n\n");
}
