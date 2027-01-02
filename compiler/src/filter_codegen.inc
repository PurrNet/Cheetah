// The game's own filters (`predict ChasesMe(Enemy enemy, PlayerID player) { ... }`): whether a client predicts an entity,
// asked of a world of the match. Included by predict_far_codegen.inc.

static bool match_asks(const gen *g); // task_wait_codegen.inc

// Each filter's code, as purr_filter_<Name>: a system's for one row, which answers with a bool.
static void gen_filter_bodies(gen *g)
{
    if (match_asks(g)) // Task.Count is asked of the world it's given: nothing of what has its code is needed before it
        sb_put(&g->c, "PURR_HELPER int32_t purr_tasks_count(purr_world *w, purr_entity owner, const uint32_t *kinds, uint32_t count);\n\n");
    for (int i = 0; i < g->prog->filters.count; i++) gen_system_body_variant(g, g->prog->filters.items[i], BODY_FILTER);
}

// Whether a filter can match anything at all
static bool filter_runs(const gen *g, const decl *f)
{
    for (int a = 0; a < g->prog->archetypes.count; a++) if (!arch_local(g, a) && runs_on(g, f, a)) return true;
    return false;
}

// Whether some filter can match rows of an archetype
static bool filter_runs_on(const gen *g, const int a)
{
    if (arch_local(g, a)) return false;
    for (int i = 0; i < g->prog->filters.count; i++) if (runs_on(g, g->prog->filters.items[i], a)) return true;
    return false;
}

// A filter's rows of a chunk, as a system's: purr_asks_rows_<Name> has `says` 1 or 0 for each row it matches that none before it
// said yes to. `plain`: it's the first that matches any, and the chunk has no holes
static void gen_filter_rows(gen *g, const decl *f, const bool scenes)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *name = decl_cname(f);
    sb_printf(o, "PURR_INLINE_HELPER void purr_asks_each_%s(const purr_world *w, const uint32_t a, const uint32_t c, const uint32_t n, const purr_player_id player, const bool plain, uint8_t *restrict says)\n{\n"
                 "    const purr_table *const t = purr_arch_table_c(w, a);\n"
                 "    const purr_columns *const cols = purr_arches[a].columns;\n"
                 "    const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n    (void)player;\n", name);
    sb has = {0}, load = {0}, args = {0};
    for (int c = 0; c < prog->components.count; c++) {
        const bool need = mask_has(f->need_mask, c);
        if (!comp_sparse(g, c) || !comp_stored_count(g, c) || (!need && !mask_has(f->without_mask, c))) continue;
        const char *comp = type_cname(prog->components.items[c]);
        sb_printf(o, "    const uint8_t *const has%d = purr_comp_col_%s[a] == UINT16_MAX ? NULL : purr_table_column(t, cols, c, purr_comp_col_%s[a] - 1u);\n", c, comp, comp);
        sb_printf(&has, need ? "        if (!has%d[i]) continue;\n" : "        if (has%d && has%d[i]) continue;\n", c, c);
    }
    if (scenes) {
        sb pass = {0};
        row_scene_pass(&f->scenes, "w", "scenes[i]", &pass);
        sb_put(o, "    const purr_entity *const scenes = purr_table_column(t, cols, c, 1u);\n");
        sb_printf(&has, "        if (!(%s)) continue;\n", pass.data);
    }
    for (int i = 0; i < f->params.count; i++) {
        const param *p = &f->params.items[i];
        if (p->mode == PARAM_WITH || p->mode == PARAM_WITHOUT) continue;
        if (p->mode == PARAM_SENDER) sb_put(&args, ", &player");
        else if (p->type.kind == TY_SINGLETON) sb_printf(&args, ", &w->%s", singleton_place(g, f, p));
        else if (p->type.kind == TY_COMPONENT) {
            const char *comp = type_cname(p->type.decl);
            const int lanes = comp_lanes(p->type.decl);
            if (lanes) {
                sb_printf(o, "    const uint8_t *of%d[%d];\n"
                             "    for (uint32_t k = 0u; k < %du; k++) of%d[k] = purr_table_column(t, cols, c, purr_comp_col_%s[a] + k);\n", i, lanes, lanes, i, comp);
                sb_printf(&load, "        %s v%d;\n        purr_gather_%s(&v%d, of%d, i);\n", comp, i, comp, i, i);
            } else sb_printf(&load, "        const %s v%d = {0};\n", comp, i);
            sb_printf(&args, ", &v%d", i);
        }
    }
    sb_printf(o, "    for (uint32_t i = 0u; i < n; i++) {\n        if (!plain && (says[i] == 1u || purr_row_gone(&ent[i]))) continue;\n%s%s"
                 "        says[i] = purr_filter_%s((purr_world *)(uintptr_t)w, ent[i]%s%s);\n    }\n}\n\n",
              has.len ? has.data : "", load.len ? load.data : "", name, args.len ? args.data : "", has_scenes(prog, false) ? ", (purr_entity){0}" : "");
    sb_printf(o, "PURR_ROWS void purr_asks_rows_%s(const purr_world *w, const uint32_t a, const uint32_t c, const uint32_t n, const purr_player_id player, const bool plain, uint8_t *restrict says)\n{\n"
                 "    if (plain) purr_asks_each_%s(w, a, c, n, player, true, says);\n"
                 "    else purr_asks_each_%s(w, a, c, n, player, false, says);\n}\n\n", name, name, name);
}

// purr_matches_<Name>(w, at) is whether the filter matches the row, and purr_asks_<Name>(w, e, at, player, yes) that too, and if
// so what it says of the entity in *yes. The world's heap and stores are the ones in use.
static void gen_filter_ask(gen *g, const decl *f)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *name = decl_cname(f);
    const int words = (prog->archetypes.count + 63) / 64;
    sb_printf(o, "static const uint64_t purr_filter_on_%s[%d] = {", name, words ? words : 1);
    bool scenes = false, any = false;
    for (int k = 0; k < words; k++) {
        uint64_t bits = 0;
        for (int a = k * 64; a < (k + 1) * 64 && a < prog->archetypes.count; a++) {
            if (arch_local(g, a) || !runs_on(g, f, a)) continue;
            bits |= UINT64_C(1) << (a & 63);
            any = true;
            scenes |= scene_filtered(g, f, a);
        }
        sb_printf(o, "%sUINT64_C(0x%llx)", k ? ", " : "", (unsigned long long)bits);
    }
    if (!words) sb_put(o, "0");
    sb_printf(o, "};\n\nPURR_HELPER bool purr_matches_%s(const purr_world *w, const purr_location at)\n{\n    (void)w;\n"
                 "    if (!(purr_filter_on_%s[at.archetype >> 6] >> (at.archetype & 63u) & 1u)) return false;\n", name, name);
    for (int c = 0; c < prog->components.count; c++) {
        if (!comp_sparse(g, c) || !comp_stored_count(g, c)) continue;
        const char *comp = type_cname(prog->components.items[c]);
        if (mask_has(f->need_mask, c)) sb_printf(o, "    if (!purr_has_%s_at(w, at)) return false;\n", comp);
        else if (mask_has(f->without_mask, c)) sb_printf(o, "    if (purr_has_%s_at(w, at)) return false;\n", comp);
    }
    if (scenes) {
        sb pass = {0};
        row_scene_pass(&f->scenes, "w", "scene", &pass);
        sb_printf(o, "    const purr_entity scene = *(const purr_entity *)purr_table_get(purr_arch_table_c(w, at.archetype), purr_arches[at.archetype].columns, at.row, 1u);\n"
                     "    if (!(%s)) return false;\n", pass.data);
    }
    sb_printf(o, "    return true;\n}\n\n"
                 "PURR_HELPER bool purr_asks_%s(const purr_world *w, const purr_entity e, const purr_location at, const purr_player_id player, bool *yes)\n{\n"
                 "    (void)e; (void)player; (void)yes;\n", name);
    if (!any) {
        sb_put(o, "    (void)w; (void)at;\n    return false;\n}\n\n");
        return;
    }
    sb_printf(o, "    if (!purr_matches_%s(w, at)) return false;\n", name);
    sb args = {0};
    for (int i = 0; i < f->params.count; i++) {
        const param *p = &f->params.items[i];
        if (p->mode == PARAM_WITH || p->mode == PARAM_WITHOUT) continue;
        if (p->mode == PARAM_SENDER) sb_put(&args, ", &player");
        else if (p->type.kind == TY_SINGLETON) sb_printf(&args, ", &w->%s", singleton_place(g, f, p));
        else if (p->type.kind == TY_COMPONENT) {
            const char *comp = type_cname(p->type.decl);
            sb_printf(o, "    %s v%d = {0};\n", comp, i);
            if (comp_lanes(p->type.decl)) sb_printf(o, "    if (!purr_load_%s_at(w, at, &v%d)) return false;\n", comp, i);
            sb_printf(&args, ", &v%d", i);
        }
    }
    sb_printf(o, "    *yes = purr_filter_%s((purr_world *)(uintptr_t)w, e%s%s);\n    return true;\n}\n\n", name, args.len ? args.data : "",
              has_scenes(prog, false) ? ", (purr_entity){0}" : "");
    gen_filter_rows(g, f, scenes);
}

// Whether a filter makes lists, maps or objects of its own
static bool filters_make(const gen *g)
{
    if (!g->prog->uses_shared) return false;
    for (int i = 0; i < g->prog->filters.count; i++) {
        const decl *const f = g->prog->filters.items[i];
        if (mask_any(f->shared_allocs) || mask_any(f->shared_writes) || mask_any(f->shared_rcs) || f->heap_owners.count) return true;
    }
    return false;
}

// Whether the filters may be asked of several chunks at once: none prints, reaches C or makes anything
static bool filters_split(const gen *g)
{
    if (filters_make(g)) return false;
    for (int i = 0; i < g->prog->filters.count; i++) {
        const decl *const f = g->prog->filters.items[i];
        if (f->logs || f->calls_c || f->reaches_extern || f->borrows_asset_collections) return false;
    }
    return true;
}

// What filters make is in the stores and the heap of the world they're asked of, so that's a copy of it, to throw away: of
// those alone, and the rest of it is the world's own, which they only read
static void gen_filters_apart(gen *g)
{
    if (!filters_make(g)) return;
    const program *prog = g->prog;
    sb *o = &g->c;
    sb_put(o, "static purr_world *purr_filters_apart(const purr_world *w)\n{\n"
              "    purr_world *const asked = purr_scratch_memory(sizeof *asked);\n    memcpy(asked, w, sizeof *asked);\n"
              "    memset(asked->purr_stores, 0, sizeof asked->purr_stores);\n");
    if (prog->uses_heap) sb_put(o, "    memset(&asked->heap, 0, sizeof asked->heap);\n    purr_heaps_copy(&asked->heap, &w->heap);\n");
    sb_printf(o, "    for (uint32_t i = 0u; i < %du; i++) purr_objects_copy(&asked->purr_stores[i], &w->purr_stores[i], purr_objects_descs[i]);\n"
                 "    return asked;\n}\n\n"
                 "static void purr_filters_apart_free(purr_world *asked)\n{\n"
                 "    for (uint32_t i = 0u; i < %du; i++) purr_objects_free(&asked->purr_stores[i], purr_objects_descs[i]);\n%s}\n\n",
              prog->shared_structs.count, prog->shared_structs.count, prog->uses_heap ? "    purr_heaps_free(&asked->heap);\n" : "");
}

// The filters' code reads a world, `asked`, with its heap and stores in use, whatever the thread was on
static void gen_filter_reads(gen *g, const char *pad, const bool begin)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    if (begin) {
        sb_printf(o, "%sconst uint64_t mark = purr_scratch_mark();\n", pad);
        if (filters_make(g)) sb_printf(o, "%spurr_world *const asked = purr_filters_apart(w);\n", pad);
        else sb_printf(o, "%sconst purr_world *const asked = w;\n", pad);
        if (prog->uses_heap) sb_printf(o, "%spurr_heaps *kept[PURR_WORLD_HEAPS];\n%spurr_text_keep(kept);\n"
                                          "%spurr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&asked->heap;\n", pad, pad, pad);
        if (prog->uses_shared) sb_printf(o, "%spurr_store *const stores = purr_active_stores;\n%spurr_stores_use((purr_store *)(uintptr_t)asked->purr_stores);\n", pad, pad);
        return;
    }
    if (filters_make(g)) sb_printf(o, "%spurr_filters_apart_free(asked);\n", pad);
    if (prog->uses_shared) sb_printf(o, "%spurr_stores_use(stores);\n", pad);
    if (prog->uses_heap) sb_printf(o, "%spurr_text_put_back(kept);\n", pad);
    sb_printf(o, "%spurr_scratch_reset(mark);\n", pad);
}

// purr_filters_say(w, e, box): what the filters say of an entity, by the nearest thing at or above it that one matches: 1 for a
// yes, 0 for a no, and -1 where none matches anything there. A confirmed world of a client has the answers beside it, asked
// once (purr_game_ask_filters), and one that has none is asked here. In a predicted world they're those its run started with,
// which are its tags: only what was born in the tick just run, or came from another shard, is asked there.
static void gen_filter_asks(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    int tables = 0;
    for (int a = 0; a < prog->archetypes.count; a++) tables += filter_runs_on(g, a);
    sb_printf(o, "#define PURR_FILTERED_TABLES %du\nstatic const uint16_t purr_filtered_arches[%d] = {", tables, tables ? tables : 1);
    for (int a = 0, n = 0; a < prog->archetypes.count; a++) if (filter_runs_on(g, a)) sb_printf(o, "%s%d", n++ ? ", " : "", a);
    if (!tables) sb_put(o, "0");
    sb_printf(o, "};\n// ...and each archetype's place among them\nstatic const uint16_t purr_filtered_at[%d] = {", prog->archetypes.count ? prog->archetypes.count : 1);
    for (int a = 0, n = 0; a < prog->archetypes.count; a++) {
        if (filter_runs_on(g, a)) sb_printf(o, "%s%d", a ? ", " : "", n++);
        else sb_printf(o, "%sUINT16_MAX", a ? ", " : "");
    }
    if (!prog->archetypes.count) sb_put(o, "UINT16_MAX");
    sb_put(o, "};\n\n");
    for (int i = 0; i < prog->filters.count; i++) gen_filter_ask(g, prog->filters.items[i]);
    gen_filters_apart(g);
    sb_put(o, "PURR_HELPER bool purr_filters_match(const purr_world *w, const purr_location at)\n{\n    return ");
    for (int i = 0; i < prog->filters.count; i++) sb_printf(o, "%spurr_matches_%s(w, at)", i ? "\n        || " : "", decl_cname(prog->filters.items[i]));
    sb_put(o, ";\n}\n\n"
              "PURR_HELPER int purr_filters_ask_at(const purr_world *w, const purr_entity e, const purr_location at, const purr_player_id player)\n{\n"
              "    int says = -1;\n    bool yes = false;\n");
    for (int i = 0; i < prog->filters.count; i++) {
        sb_printf(o, "    if (says < 1 && purr_asks_%s(w, e, at, player, &yes)) says = yes ? 1 : 0;\n", decl_cname(prog->filters.items[i]));
    }
    sb_put(o, "    return says;\n}\n\n"
              "static __attribute__((noinline)) int purr_filters_ask(const purr_world *w, const purr_entity e, const purr_location at, const purr_player_id player)\n{\n");
    gen_filter_reads(g, "    ", true);
    sb_put(o, "    const int says = purr_filters_ask_at(asked, e, at, player);\n");
    gen_filter_reads(g, "    ", false);
    sb_put(o, "    return says;\n}\n\n"
              "PURR_HELPER int purr_filters_kept(const purr_world *w, const purr_location at)\n{\n"
              "    if (at.archetype >= PURR_ARCHETYPE_COUNT || purr_filtered_at[at.archetype] == UINT16_MAX) return -1;\n"
              "    const uint8_t says = purr_filtered_of(w->purr_filtered, purr_filtered_at[at.archetype], at.row);\n"
              "    return says == PURR_FILTERED_NONE ? -1 : says != PURR_FILTERED_NO;\n}\n\n"
              "PURR_HELPER int purr_filters_here(const purr_world *w, const purr_entity e, const purr_far_bounds *box)\n{\n"
              "    const purr_location at = purr_entity_location(&w->entities, e);\n"
              "    if (at.archetype >= PURR_ARCHETYPE_COUNT || purr_filtered_at[at.archetype] == UINT16_MAX) return -1;\n"
              "    if (w->purr_filtered) return purr_filters_kept(w, at);\n"
              "    if (!box->tagged || e.birth + 1u >= w->purr_identity_clock) return purr_filters_ask(w, e, at, box->player);\n"
              "    if (!purr_filters_match(w, at)) return -1;\n");
    if (!prog->owned_prediction) sb_put(o,
              "    if (box->known) { // Nothing is tagged yet: a no of the last confirmed world counts from here on\n"
              "        const purr_location was = purr_entity_location(&box->known->entities, e);\n"
              "        if (was.archetype == PURR_ARCHETYPE_NONE) {\n"
              "            if (e.birth < box->known->purr_identity_clock) return purr_filters_ask(w, e, at, box->player); // Another shard's until now\n"
              "        } else if (box->known->purr_filtered) {\n"
              "            const int says = purr_filters_kept(box->known, was);\n"
              "            if (says >= 0) return says;\n        }\n    }\n");
    const char *const walk = prog->owned_prediction ? "purr_filters_above" : "purr_filters_say";
    sb_printf(o, "    return !purr_has_purr_far_at(w, at);\n}\n\n"
              "PURR_HELPER int %s(const purr_world *w, purr_entity e, const purr_far_bounds *box)\n{\n", walk);
    if (far_over(g)) {
        // ...and so does what it was under there, and not what a predicted tick put it under
        if (!prog->owned_prediction) sb_put(o, "    const purr_far_bounds then = {.player = box->player};\n");
        sb_put(o, "    for (uint32_t depth = 0; depth < 4096u; depth++) { // A hierarchy is never deeper, but nothing loops forever\n");
        if (!prog->owned_prediction) sb_put(o, "        if (box->known && box->known->purr_filtered && purr_entity_alive(&box->known->entities, e)) {\n"
                                               "            w = box->known;\n            box = &then;\n        }\n");
        sb_printf(o, "        const int says = purr_filters_here(w, e, box);\n"
                     "        if (says >= 0) return says;\n"
                     "        e = %s(w, e);\n"
                     "        if (purr_entity_is_null(e)) break;\n"
                     "    }\n    return -1;\n}\n\n", far_over(g));
    } else sb_put(o, "    return purr_filters_here(w, e, box);\n}\n\n");
    if (prog->owned_prediction) {
        // Who owns what is looked at again in each predicted tick, and what a filter had a say in stays as its run started, also
        // where that tick had none match it any more or put it under something else. Nor does what a tick put it under take it
        // out of its run: what's far is as of a confirmed tick
        sb_put(o, "PURR_HELPER int purr_filters_say(const purr_world *w, const purr_entity e, const purr_far_bounds *box)\n{\n"
                  "    if (box->known && purr_entity_alive(&box->known->entities, e)) {\n"
                  "        const purr_far_bounds then = {.player = box->player};\n"
                  "        if (purr_filters_above(box->known, e, &then) >= 0) return !purr_has_purr_far(w, e);\n"
                  "        const int says = purr_filters_above(w, e, box);\n"
                  "        return says == 0 && !purr_has_purr_far(w, e) ? -1 : says;\n    }\n"
                  "    return purr_filters_above(w, e, box);\n}\n\n");
    }
    if (sharded(g) || !prog->owned_prediction) {
        sb_put(o, "// The answers beside `q` for the rows of a world that came from it: by entity, where those aren't the same any more\n"
                  "static purr_filtered *purr_filters_carried(const purr_world *w, const purr_world *q)\n{\n"
                  "    bool same = true;\n"
                  "    for (uint32_t k = 0u; same && k < PURR_FILTERED_TABLES; k++) {\n"
                  "        const uint32_t a = purr_filtered_arches[k];\n"
                  "        const purr_table *const t = purr_arch_table_c(w, a), *const had = purr_arch_table_c(q, a);\n"
                  "        same = t->chunks == had->chunks;\n"
                  "        for (uint32_t c = 0u; same && c < t->chunks; c++) same = purr_predict_same_chunk(t, had, purr_arches[a].columns, c, UINT32_MAX, 0u, 0u);\n"
                  "    }\n"
                  "    purr_filtered *now = NULL;\n"
                  "    if (same) {\n        purr_filtered_share(&now, q->purr_filtered);\n        return now;\n    }\n"
                  "    now = purr_filtered_make(PURR_FILTERED_TABLES);\n"
                  "    for (uint32_t k = 0u; k < PURR_FILTERED_TABLES; k++) {\n"
                  "        const uint32_t a = purr_filtered_arches[k];\n"
                  "        const purr_table *const t = purr_arch_table_c(w, a);\n"
                  "        const purr_columns *const cols = purr_arches[a].columns;\n"
                  "        uint8_t *const room = purr_filtered_room(now, k, t->chunks << cols->shift);\n"
                  "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
                  "            const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
                  "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
                  "            uint8_t *const own = room + ((size_t)c << cols->shift);\n"
                  "            const uint8_t *const was = purr_filtered_before(q->purr_filtered, &q->entities, purr_arch_table_c(q, a), cols, k, c, ent, n, purr_filtered_at, own);\n"
                  "            if (was != own) memcpy(own, was, n);\n"
                  "            for (uint32_t i = 0u; i < n; i++) {\n"
                  "                if (own[i] == PURR_FILTERED_NEW && purr_row_gone(&ent[i])) own[i] = PURR_FILTERED_NONE;\n"
                  "                now->arrived += own[i] == PURR_FILTERED_NEW;\n"
                  "                now->left_out += own[i] == PURR_FILTERED_NO;\n"
                  "            }\n        }\n    }\n    return now;\n}\n\n"
                  "// ...and what wasn't in `q`, asked of `w`\n"
                  "PURR_HELPER void purr_filters_arrived(purr_world *w, const purr_far_bounds *box)\n{\n"
                  "    purr_filtered *const f = w->purr_filtered; // No other world's, where anything did\n"
                  "    if (!f || !f->arrived) return;\n"
                  "    w->purr_filtered = NULL;\n"
                  "    for (uint32_t k = 0u; f->arrived && k < PURR_FILTERED_TABLES; k++) {\n"
                  "        const uint32_t a = purr_filtered_arches[k];\n"
                  "        for (uint32_t row = 0u; f->arrived && row < f->of[k].rows; row++) {\n"
                  "            if (row >= purr_arch_table_c(w, a)->count) break;\n"
                  "            if (f->of[k].says[row] != PURR_FILTERED_NEW) continue;\n"
                  "            const int says = purr_filters_here(w, *(const purr_entity *)purr_table_get(purr_arch_table_c(w, a), purr_arches[a].columns, row, 0u), box);\n"
                  "            f->of[k].says[row] = says < 0 ? PURR_FILTERED_NONE : says ? 1u : PURR_FILTERED_NO;\n"
                  "            f->left_out += says == 0;\n"
                  "            f->arrived--;\n"
                  "        }\n    }\n    w->purr_filtered = f;\n}\n\n");
    }
    // A player's own that a filter says no to stays left out, where the settings would have it predicted
    sb_put(o, "PURR_HELPER bool purr_filters_leave(const purr_world *q, purr_entity e, const purr_player_id player)\n{\n"
              "    const purr_far_bounds box = {.player = player};\n    return purr_filters_say(q, e, &box) == 0;\n}\n\n");
}

// What no filter matches goes by what it's under, so a new parent turns it as an answer does: what has another than in the
// world before, by the parts of the links the two don't share. Called where the filters' own answers of `w` are known
static void gen_filters_moved(gen *g)
{
    const bool owned = g->prog->owned_prediction, parts = far_parts(g);
    if (!g->prog->hierarchy[0] && !parts) return;
    const char *const named = owned ? "            now->named += purr_filters_above(b, e, &box) < 0 && purr_filters_above(w, e, &box) > 0;\n" : "";
    sb_printf(&g->c, "PURR_HELPER void purr_filters_moved(purr_filtered *now, const purr_world *b, const purr_world *w, const purr_player_id player)\n{\n%s",
              owned ? "    const purr_far_bounds box = {.player = player};\n" : "    (void)player;\n");
    if (g->prog->hierarchy[0]) {
        const int nodes = g->prog->hierarchy[0]->fields.items[0].type.decl->index;
        sb_printf(&g->c, "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH];\n"
                  "    purr_list_view had, has;\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&b->heap;\n"
                  "    purr_list_view_find(&had, b->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry));\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&w->heap;\n"
                  "    purr_list_view_find(&has, w->purr_hierarchy.nodes.entries, sizeof(purr_map%d_entry));\n"
                  "    purr_world_heaps[PURR_IN_MATCH] = match;\n"
                  "    for (uint32_t i = 0u; i < had.count || i < has.count; i++) {\n"
                  "        const uint32_t run = i < had.count && i < has.count ? purr_list_view_shared(&had, &has, i, sizeof(purr_map%d_entry)) : 0u;\n"
                  "        if (run) {\n            i += run - 1u;\n            continue;\n        }\n"
                  "        const purr_map%d_entry *const of[2] = {i < had.count ? purr_list_view_at(&had, i, sizeof **of) : NULL,\n"
                  "                                              i < has.count ? purr_list_view_at(&has, i, sizeof **of) : NULL};\n"
                  "        if (of[0] && of[1] && memcmp(of[0], of[1], sizeof **of) == 0) continue;\n"
                  "        for (uint32_t k = 0u; k < 2u; k++) {\n"
                  "            if (!of[k] || !purr_map_live(of[k])) continue;\n"
                  "            const purr_entity e = of[k]->key;\n"
                  "            if (!purr_entity_alive(&b->entities, e) || !purr_entity_alive(&w->entities, e)) continue;\n"
                  "            if (purr_entity_equal(purr_far_parent(b, e), purr_far_parent(w, e))) continue;\n"
                  "            purr_filtered_turn(now, e);\n%s"
                  "        }\n    }\n", nodes, nodes, nodes, nodes, named);
    }
    if (parts) sb_printf(&g->c, "    for (uint32_t k = 0u; k < 2u; k++) { // ...and what's part of something else\n"
                                "        purr_far_moves at = {0};\n"
                                "        for (purr_entity e; !purr_entity_is_null(e = k ? purr_far_moved(w, b, &at) : purr_far_moved(b, w, &at));) {\n"
                                "            if (!purr_entity_alive(&b->entities, e) || !purr_entity_alive(&w->entities, e)) continue;\n"
                                "            purr_filtered_turn(now, e);\n%s"
                                "        }\n    }\n", named);
    sb_put(&g->c, "}\n\n");
}

// purr_game.ask_filters, share_filters and filters_turned: what the filters say of each row of a confirmed world, kept beside it
static void gen_filters_kept(gen *g)
{
    if (!filters_on(g)) return;
    sb *o = &g->c;
    gen_filters_moved(g);
    sb_put(o, "// What they say of a chunk's rows: 1, 0 or PURR_FILTERED_NONE\n"
              "PURR_HELPER void purr_filters_ask_rows(const purr_world *w, const purr_table *t, const uint32_t a, const uint32_t c, const purr_player_id player, uint8_t *restrict says)\n{\n"
              "    const uint32_t n = purr_table_rows(t, purr_arches[a].shift, c);\n"
              "    memset(says, (int)PURR_FILTERED_NONE, n);\n    bool plain = purr_table_whole(t, c);\n");
    for (int i = 0; i < g->prog->filters.count; i++) {
        if (!filter_runs(g, g->prog->filters.items[i])) continue;
        const char *name = decl_cname(g->prog->filters.items[i]);
        sb_printf(o, "    if (purr_filter_on_%s[a >> 6] >> (a & 63u) & 1u) {\n        purr_asks_rows_%s(w, a, c, n, player, plain, says);\n        plain = false;\n    }\n", name, name);
    }
    sb_put(o, "    (void)w; (void)player; (void)plain;\n}\n\n");
    const bool split = filters_split(g);
    if (split) {
        sb_put(o, "typedef struct purr_filters_asking { const purr_world *w; const purr_table *t; uint32_t a; purr_player_id player; uint8_t *says; } purr_filters_asking;\n\n"
                  "static void purr_filters_ask_task(void *context, const uint32_t c)\n{\n"
                  "    const purr_filters_asking *const x = context;\n    const purr_world *const w = x->w;\n");
        gen_filter_reads(g, "    ", true);
        sb_put(o, "    purr_filters_ask_rows(asked, x->t, x->a, c, x->player, x->says + ((size_t)c << purr_arches[x->a].shift));\n");
        gen_filter_reads(g, "    ", false);
        sb_put(o, "}\n\n");
    }
    uint64_t cost = 4u; // Of a row, as a system's loop has it
    for (int i = 0; i < g->prog->filters.count; i++) cost += stmt_cost(g->prog->filters.items[i]->body);
    sb_put(o, "static void purr_game_ask_filters(void *confirmed, const void *before, const purr_player_id player, uint32_t hold, const uint32_t ticks)\n{\n"
              "    purr_world *const w = confirmed;\n"
              "    if (w->purr_filtered) return; // Asked already\n"
              "    const purr_world *const b = before && ((const purr_world *)before)->purr_filtered ? before : NULL;\n"
              "    purr_filtered *const now = purr_filtered_make(PURR_FILTERED_TABLES);\n"
              "    if (hold > PURR_FILTERED_MOST) hold = PURR_FILTERED_MOST;\n"
              "    purr_far_bounds box = {0};\n    bool ready = false;\n");
    if (split) sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n");
    else gen_filter_reads(g, "    ", true);
    sb_put(o, "    for (uint32_t k = 0u; k < PURR_FILTERED_TABLES; k++) {\n"
              "        const uint32_t a = purr_filtered_arches[k];\n"
              "        const purr_table *const t = purr_arch_table_c(w, a);\n"
              "        if (!t->chunks) continue;\n"
              "        const purr_columns *const cols = purr_arches[a].columns;\n"
              "        uint8_t *const room = purr_filtered_room(now, k, t->chunks << cols->shift);\n");
    if (split) sb_printf(o, "        purr_filters_asking of = {w, t, a, player, room};\n"
                            "        purr_parallel_for(t->chunks, purr_filters_ask_task, &of, (uint64_t)t->count * %lluu);\n", (unsigned long long)cost);
    sb_put(o, "        for (uint32_t c = 0u; c < t->chunks; c++) {\n"
              "            const uint32_t n = purr_table_rows(t, cols->shift, c);\n"
              "            const purr_entity *const ent = purr_table_column(t, cols, c, 0u);\n"
              "            uint8_t *const says = room + ((size_t)c << cols->shift);\n");
    if (!split) sb_put(o, "            purr_filters_ask_rows(asked, t, a, c, player, says);\n");
    if (filters_make(g)) sb_put(o, "            purr_reclaim_all_stores(asked); // What they made goes as it's done with\n");
    sb_put(o, "            const uint64_t at = purr_scratch_mark();\n"
              "            uint8_t *const own = purr_scratch_memory(n);\n"
              "            const uint8_t *was = purr_filtered_before(b ? b->purr_filtered : NULL, b ? &b->entities : NULL, b ? purr_arch_table_c(b, a) : NULL, cols, k, c, ent, n,\n"
              "                                                      purr_filtered_at, own);\n"
              "            for (uint32_t i = 0u; b && i < n; i++) { // None matched it, and now one says no: that waits where it was predicted\n"
              "                if (says[i] != PURR_FILTERED_NO || was[i] != PURR_FILTERED_NONE) continue;\n"
              "                if (was != own) {\n                    memcpy(own, was, n);\n                    was = own;\n                }\n"
              "                if (!ready) {\n                    box = purr_far_bounds_of(b, player);\n                    ready = true;\n                }\n"
              "                own[i] = purr_beyond(b, ent[i], &box) ? (uint8_t)PURR_FILTERED_NO : (uint8_t)hold;\n            }\n"
              "            purr_filtered_settle(now, ent, was, says, n, hold, ticks);\n"
              "            purr_scratch_reset(at);\n"
              "        }\n    }\n");
    if (split) sb_put(o, "    purr_scratch_reset(mark);\n");
    else gen_filter_reads(g, "    ", false);
    sb_printf(o, "    if (!b) now->turned = 0u; // No tick ran by an answer yet\n    w->purr_filtered = now;\n%s}\n\n",
              g->prog->hierarchy[0] || far_parts(g) ? "    if (b) purr_filters_moved(now, b, w, player);\n" : "");
    sb_put(o, "static void purr_game_share_filters(void *copy, const void *confirmed)\n{\n"
              "    purr_world *const w = copy;\n    const purr_world *const q = confirmed;\n");
    if (sharded(g)) { // What came from its neighbours since can be in the copy already
        sb_put(o, "    purr_filtered *const now = q && q->purr_filtered ? purr_filters_carried(w, q) : NULL;\n"
                  "    purr_filtered_free(w->purr_filtered);\n    w->purr_filtered = now;\n}\n\n");
    } else sb_put(o, "    purr_filtered_share(&w->purr_filtered, q ? q->purr_filtered : NULL);\n}\n\n");
    sb_put(o,
              "// What an answer that turned to yes brings in isn't in the predicted ticks that left it out\n"
              "PURR_HELPER bool purr_filters_turned(const purr_world *p, const purr_world *q, const purr_player_id player)\n{\n"
              "    const purr_filtered *const f = q->purr_filtered;\n"
              "    if (!f || !f->turned) return false;\n");
    // Who owns what is looked at again in each predicted tick of a run but where a filter had a say as it started, so one that
    // says yes only now leaves ticks that would be others, also of what's near
    if (g->prog->owned_prediction) sb_put(o, "    if (f->named) return true;\n");
    sb_put(o,
              "    const purr_far_bounds box = purr_far_bounds_of(q, player);\n"
              "    for (uint32_t i = 0u; i < f->turned; i++) {\n"
              "        if (purr_has_purr_far(p, f->turned_to[i]) && !purr_beyond(q, f->turned_to[i], &box)) return true;\n"
              "    }\n    return false;\n}\n\n"
              "static bool purr_game_filters_turned(const void *predicted, const void *confirmed, const purr_player_id player)\n{\n"
              "    return purr_filters_turned(predicted, confirmed, player);\n}\n\n");
}
