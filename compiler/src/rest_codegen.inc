// ---------------------------------------------------------------------------
// Chunks at rest: what a [Rests] system's task writes around each chunk it runs (purr/rest.h)
//
// A system that goes through every entity to find nothing to do (does this wall's Transform still say where its body
// is?) costs a tick as much for a level that stands still as for one that moves. Where the code says so ([Rests], on a
// package's or a front end's own system), a chunk whose run came to nothing is left alone while the pages it went by
// are the same writing. A run comes to nothing in two ways, and each has a number of its own:
//
// - quiet: the tests the code starts with (row_lanes_codegen.inc) turned every row away. They read lanes of the row's
//   own, so those lanes' pages say it all, whatever the rest of the code does;
// - still: the code ran and left every lane as it was. That is said by every lane it reads or writes, for code whose
//   rows go by nothing else (decl.rests_still; purity.c, infer_rests), and by what is above the rows where it asks
//   that (decl.rests_above, purr_rest_above).
//
// Which chunks are left alone is no part of a match: a run that would change nothing isn't made, and that's all.

enum { REST_QUIET = 1, REST_STILL = 2 };

static bool guard_reads_singleton(const expr *e)
{
    if (!e) return false;
    if (e->kind == E_NAME && e->bind == BIND_PARAM && e->param && e->param->type.kind != TY_COMPONENT) return true;
    return guard_reads_singleton(e->object) || guard_reads_singleton(e->lhs) || guard_reads_singleton(e->rhs);
}

// Whether the tests a [Rests] system's code starts with read its entity's own components alone
static bool rest_quiet_code(const decl *sys)
{
    const expr *terms[GUARD_TERMS_MOST];
    const int n = system_guard_terms(sys, terms);
    for (int k = 0; k < n; k++) {
        if (guard_reads_singleton(terms[k])) return false;
    }
    return n > 0;
}

// How chunks of system `sys` come to rest in this build, as REST_ bits. None where its rows don't go chunk by chunk
// (system_splits), nor in a debugger's build, where a breakpoint in it stops for every entity
static unsigned system_rests(const gen *g, const decl *sys)
{
    if (!sys->rests || !system_rows_plain(g, sys) || !system_splits(sys) || sys->gathers || batch_event(sys) || batch_destroy(sys)) return 0;
    for (int i = 0; i < sys->params.count; i++) {
        if (sys->params.items[i].type.kind == TY_COMPONENT && joined(sys, &sys->params.items[i])) return 0;
    }
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (runs_on(g, sys, a) && (scene_filtered(g, sys, a) || reads_owner(g, sys, a) || filters_owner(g, sys, a))) return 0;
    }
    return (rest_quiet_code(sys) && system_guarded(g, sys) && !system_guard_singleton_only(g, sys) ? REST_QUIET : 0u)
         | (sys->rests_still ? REST_STILL : 0u);
}

// One that would never be left alone says [Rests] for nothing
static void check_rests(const decl *sys)
{
    if (!sys->rests || sys->rests_still || rest_quiet_code(sys)) return;
    diag_error_purr(sys->rests_at, "'" STR_FMT "' says [Rests], but a chunk of its entities could never be left alone: it %s", STR_ARG(sys->name),
               sys->rests_why ? sys->rests_why : "goes by more than its entity's components");
    diag_note("start its code with 'if (...) return;' on its entity's own components, or remove [Rests]");
}

// Whether what is above its rows says something of them, for archetype `a`: not of rows that are never under a
// Transform, which run the root form, unless the code asks for the parent itself
static bool rests_by_above(const gen *g, const decl *sys, const int a)
{
    return sys->rests_above && ((sys->rests_above & ABOVE_LINK) || !uses_root_rows(g, sys, a));
}

// ...as C, in the task
static const char *rests_by_above_c(const gen *g, const decl *sys, const int a, const sys_arch_table *sat)
{
    if (sat && sat->rooted && sys->rests_above && !(sys->rests_above & ABOVE_LINK)) return "!purr_sa->rooted";
    return rests_by_above(g, sys, a) ? "true" : "false";
}

static bool rests_ask_above(const gen *g, const decl *sys)
{
    if (!(system_rests(g, sys) & REST_STILL)) return false;
    for (int a = 0; a < g->prog->archetypes.count; a++) {
        if (runs_on(g, sys, a) && rests_by_above(g, sys, a)) return true;
    }
    return false;
}

// The lanes of component `c` its tests read
static lane_mask rest_guard_lanes(const gen *g, const decl *sys, const int c)
{
    lane_mask read = {{0}};
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind != TY_COMPONENT || p->type.decl->index != c || (p->mode != PARAM_READ && p->mode != PARAM_MUT)) continue;
        read = lane_or(read, system_guard_lanes(g, sys, i));
    }
    return read;
}

// Whether a run that only finds nothing to do writes over what says so: a lane its tests read, in place
static bool rest_quiet_writes(const gen *g, const decl *sys)
{
    for (int c = 0; c < g->prog->components.count; c++) {
        if (!changes_component(sys, c, false)) continue;
        if (comp_lanes(g->prog->components.items[c]) > LANE_MASK_MOST) return true;
        const lane_mask read = rest_guard_lanes(g, sys, c), written = written_lanes(g, sys, c);
        for (int i = 0; i < LANE_MASK_WORDS; i++) {
            if (read.w[i] & written.w[i]) return true;
        }
    }
    return false;
}

// The pages of component `c`'s lanes `mask` into the number purr_r (every lane of one with more than a mask tells apart)
static void gen_rest_lanes(gen *g, const int a, const int c, const lane_mask *mask, const sys_arch_table *sat)
{
    const int lanes = comp_lanes(g->prog->components.items[c]);
    for (int k = 0; k < lanes;) {
        const bool every = lanes > LANE_MASK_MOST;
        if (!every && !lane_has(mask, k)) {
            k++;
            continue;
        }
        const int first = k;
        while (k < lanes && (every || lane_has(mask, k))) k++;
        char ce[64];
        sat_col_expr(ce, sizeof ce, g, sat, a, c, first);
        sb_printf(&g->c, "    purr_rest_lanes(&purr_r, purr_t, %s, purr_c, %s, %du);\n", sat_cols(g, sat, a), ce, k - first);
    }
}

// The same as spans, of which `*spans` were written, for what is kept of its rows (purr_rest_span)
static void gen_rest_spans(gen *g, const int a, const int c, const lane_mask *mask, const bool written, const sys_arch_table *sat, int *spans)
{
    const int lanes = comp_lanes(g->prog->components.items[c]);
    for (int k = 0; k < lanes;) {
        const bool every = lanes > LANE_MASK_MOST;
        if (!every && !lane_has(mask, k)) {
            k++;
            continue;
        }
        const int first = k;
        while (k < lanes && (every || lane_has(mask, k))) k++;
        char ce[64];
        sat_col_expr(ce, sizeof ce, g, sat, a, c, first);
        sb_printf(&g->c, "%s{%s, %du, %s}", (*spans)++ ? ", " : "", ce, k - first, written ? "true" : "false");
    }
}

// Every lane a still system's rows go by or change, as purr_spans
static int gen_rest_rows_spans(gen *g, const decl *sys, const int a, const char *pad, const sys_arch_table *sat)
{
    const program *prog = g->prog;
    int spans = 1;
    sb_printf(&g->c, "%sconst purr_rest_span purr_spans[] = {{0u, 1u, false}", pad);
    for (int c = 0; c < prog->components.count; c++) {
        if (!comp_sparse(g, c) || !arch_stores(g, a, c) || (!mask_has(sys->need_mask, c) && !mask_has(sys->without_mask, c))) continue;
        char pe[64];
        sat_pres_expr(pe, sizeof pe, g, sat, a, c);
        sb_printf(&g->c, ", {%s, 1u, false}", pe);
        spans++;
    }
    for (int c = 0; c < prog->components.count; c++) {
        const bool changed = arch_stores(g, a, c) && changes_component(sys, c, false);
        if (!rows_take(g, sys, a, c) && !changed) continue;
        const bool every = comp_lanes(prog->components.items[c]) > LANE_MASK_MOST;
        const lane_mask written = changed ? written_lanes(g, sys, c) : (lane_mask){{0}}, all = system_comp_lanes(g, sys, a, c);
        if (every || !lane_none(&written)) gen_rest_spans(g, a, c, &written, changed, sat, &spans);
        const lane_mask read = lane_without(all, written);
        if (!every) gen_rest_spans(g, a, c, &read, false, sat, &spans);
    }
    sb_put(&g->c, "};\n");
    return spans;
}

// purr_rest_<System>: what says that a chunk is the one it came to nothing with. One for the archetypes of `sat`, or
// one for each it runs on
static void gen_rest_number(gen *g, const decl *sys, const int a, const sys_arch_table *sat)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const unsigned rests = system_rests(g, sys);
    sb_printf(o, "// Which writing of its pages a chunk of " STR_FMT "'s entities is (purr/rest.h)%s\n"
                 "PURR_HELPER purr_rest purr_rest_%s", STR_ARG(tool_name(sys)),
              !(rests & REST_QUIET) ? "" : !(rests & REST_STILL) ? ": those its first tests read"
              : ": those its first tests read, `quiet`, and all it reads or writes", decl_cname(sys));
    if (sat) sb_printf(o, "(const purr_table *purr_t, const purr_columns *purr_cols, const %s *purr_sa, ", sat->struct_name);
    else sb_printf(o, "_%d(const purr_table *purr_t, ", a);
    sb_put(o, "const uint32_t purr_c, const uint32_t purr_n, purr_rest *quiet)\n{\n");
    if (sat) sb_printf(o, "    purr_rest purr_r = purr_rest_start(%du, purr_sa->arch, purr_c, purr_n);\n", sys->index);
    else sb_printf(o, "    purr_rest purr_r = purr_rest_start(%du, %du, purr_c, purr_n);\n", sys->index, a);
    // Which entities, and which of them it's for
    sb_printf(o, "    purr_rest_lanes(&purr_r, purr_t, %s, purr_c, 0u, 1u);\n", sat_cols(g, sat, a));
    for (int c = 0; c < prog->components.count; c++) {
        if (!comp_sparse(g, c) || !arch_stores(g, a, c) || (!mask_has(sys->need_mask, c) && !mask_has(sys->without_mask, c))) continue;
        char pe[64];
        sat_pres_expr(pe, sizeof pe, g, sat, a, c);
        if (c == (prog->predict_far ? prog->predict_far->index : -1)) sb_printf(o, "    purr_rest_marks(&purr_r, purr_t, %s, purr_c, %s, purr_n);\n", sat_cols(g, sat, a), pe);
        else sb_printf(o, "    purr_rest_lanes(&purr_r, purr_t, %s, purr_c, %s, 1u);\n", sat_cols(g, sat, a), pe);
    }
    lane_mask *asked = arena_alloc(sizeof(lane_mask) * (size_t)(prog->components.count + 1));
    memset(asked, 0, sizeof(lane_mask) * (size_t)(prog->components.count + 1));
    bool *every = arena_alloc(sizeof(bool) * (size_t)(prog->components.count + 1)); // ...of one with more than a mask tells apart
    memset(every, 0, sizeof(bool) * (size_t)(prog->components.count + 1));
    if (rests & REST_QUIET) {
        for (int c = 0; c < prog->components.count; c++) {
            if (!rows_take(g, sys, a, c)) continue;
            asked[c] = rest_guard_lanes(g, sys, c);
            if (lane_none(&asked[c])) continue;
            every[c] = comp_lanes(prog->components.items[c]) > LANE_MASK_MOST;
            gen_rest_lanes(g, a, c, &asked[c], sat);
        }
        sb_put(o, "    *quiet = purr_r;\n");
    } else sb_put(o, "    *quiet = (purr_rest){0};\n");
    if (rests & REST_STILL) {
        sb_put(o, "    purr_rest_more(&purr_r);\n");
        for (int c = 0; c < prog->components.count; c++) {
            const bool changed = arch_stores(g, a, c) && changes_component(sys, c, false);
            if (every[c] || (!rows_take(g, sys, a, c) && !changed)) continue;
            lane_mask all = system_comp_lanes(g, sys, a, c);
            if (changed) all = lane_or(all, written_lanes(g, sys, c));
            const lane_mask more = lane_without(all, asked[c]);
            gen_rest_lanes(g, a, c, &more, sat);
        }
        sb_put(o, "    return purr_r;\n}\n\n");
    } else sb_put(o, "    return (purr_rest){0};\n}\n\n");
}

// What is above the rows of a chunk (purr_rest_above), which every such system asks the same: once in the program
static void gen_rest_above(gen *g)
{
    if (g->rest_above_made) return;
    g->rest_above_made = true;
    const program *prog = g->prog;
    sb *o = &g->c;
    const int c = prog->transform->index;
    const bool anchors = prog->visibility_state != NULL;
    const int lanes = comp_lanes(prog->transform);
    sb map = {0};
    sb_printf(&map, "%d", prog->hierarchy[0]->fields.items[0].type.decl->index);
    sb_put(o, "#include \"purr/rows.h\"\n\n"
              "// Which writing the world's links are, or UINT64_MAX where one was made since it was last hashed\n"
              "PURR_HELPER uint64_t purr_rest_links(const purr_world *w)\n{\n"
              "    uint64_t links = 1u;\n"
              "    if (!purr_rows_list_same(w->purr_hierarchy.nodes.entries, &links)");
    if (anchors) sb_put(o, "\n        || !purr_rows_list_same(w->purr_visibility_state.anchors.entries, &links)");
    sb_put(o, ") return UINT64_MAX;\n"
              "    return links ? links : 1u;\n}\n\n");
    sb_put(o, "// What is held up there now: 0 where nothing can be said\n"
              "PURR_HELPER uint64_t purr_rest_held(const purr_world *w, const purr_rest_above *above)\n{\n"
              "    if (above->many) return 0;\n"
              "    uint64_t held = 1u;\n"
              "    for (uint32_t k = 0; k < above->entities; k++) {\n"
              "        const purr_location at = purr_entity_location(&w->entities, above->slots[k].entity);\n"
              "        Transform t;\n"
              "        memset(&t, 0, sizeof t);\n"
              "        const uint64_t is = at.archetype >= PURR_ARCHETYPE_COUNT ? 0u : purr_load_Transform_at(w, at, &t) ? 2u : 1u;\n"
              "        held = purr_rest_mix(purr_rest_mix(held, &is, sizeof is), &t, sizeof t);\n"
              "    }\n"
              "    for (uint32_t k = above->entities; k < above->entities + above->chunks; k++) {\n"
              "        const uint32_t a = above->slots[k].of.archetype, chunk = above->slots[k].of.chunk;\n"
              "        const purr_table *const t = purr_arch_table_c(w, a);\n"
              "        if (chunk >= t->chunks) return 0;\n"
              "        const purr_columns *const cols = purr_arches[a].columns;\n"
              "        purr_rest r = purr_rest_start(UINT32_MAX, a, chunk, purr_table_rows(t, cols->shift, chunk));\n"
              "        purr_rest_lanes(&r, t, cols, chunk, 0u, 1u);\n"
              "        const uint32_t col = purr_comp_col_Transform[a];\n");
    if (comp_sparse(g, c)) sb_printf(o, "        if (col != UINT16_MAX) purr_rest_lanes(&r, t, cols, chunk, col - 1u, %du); // Whether each has one, and it\n", lanes + 1);
    else sb_printf(o, "        if (col != UINT16_MAX) purr_rest_lanes(&r, t, cols, chunk, col, %du);\n", lanes);
    sb_put(o, "        if (!r.key) return 0;\n"
              "        held = purr_rest_mix(held, &r.key, sizeof r.key);\n"
              "    }\n"
              "    return held;\n}\n\n");
    // Each link is found through the map as it is now, as a row's walk finds it (purr_row_chain)
    const bool view = row_walks(prog);
    sb link = {0};
    if (view) sb_printf(&link, "purr_map%s_cget(&run.nodes, w->purr_hierarchy.nodes, %%s).parent", map.data);
    else sb_put(&link, "purr_hierarchy_get(w, %s).parent");
    sb of_row = {0}, of_above = {0};
    sb_printf(&of_row, link.data, "rows[i]");
    sb_printf(&of_above, link.data, "at");
    sb_put(o, "// What is above `count` rows, found by going up from each: every link on the way, in the rows' order, and which\n"
              "// entities those come to\n"
              "PURR_HELPER void purr_rest_above_make(const purr_world *w, const purr_entity *rows, const uint32_t count, purr_rest_above *to)\n{\n"
              "    const uint64_t mark = purr_scratch_mark();\n"
              "    purr_rest_found *const found = purr_scratch_memory(sizeof *found);\n"
              "    purr_rest_found_start(found);\n");
    if (view) sb_put(o, "    purr_above_run run;\n    purr_above_run_start(&run, false);\n");
    sb_printf(o, "    memset(to, 0, sizeof *to);\n"
                 "    to->parents = 1u;\n"
                 "    purr_entity last = {0};\n"
                 "    for (uint32_t i = 0; i < count && !to->many; i++) {\n"
                 "        if (purr_row_gone(&rows[i])) continue;\n"
                 "        purr_entity at = %s;\n"
                 "        to->parents = purr_rest_mix(to->parents, &at, sizeof at);\n"
                 "        if (purr_entity_equal(at, last)) continue;\n"
                 "        last = at;\n"
                 "        while (!purr_entity_is_null(at)) {\n"
                 "            const purr_location is = purr_entity_location(&w->entities, at);\n"
                 "            const bool there = is.archetype < PURR_ARCHETYPE_COUNT;\n"
                 "            const int added = purr_rest_found_add(found, at, there ? is.archetype : UINT32_MAX,\n"
                 "                                                  there ? is.row >> purr_arches[is.archetype].shift : 0u);\n"
                 "            to->many = added < 0;\n"
                 "            if (added <= 0) break;\n"
                 "            at = %s;\n"
                 "            to->parents = purr_rest_mix(to->parents, &at, sizeof at);\n"
                 "        }\n"
                 "    }\n"
                 "    to->many = to->many || !purr_rest_found_slots(found, to);\n"
                 "    purr_scratch_reset(mark);\n}\n\n", of_row.data, of_above.data);
    sb_printf(o, "// The number of what is above a chunk's rows, 0 where nothing can be said. `links`: which writing the links are, 0 until\n"
                 "// it's asked. What was found above is kept by its entities and those, for every system that asks\n"
                 "PURR_HELPER uint64_t purr_rest_over(const purr_world *w, const purr_table *t, const purr_columns *cols, const uint32_t archetype,\n"
                 "                                    const uint32_t chunk, const uint32_t rows, uint64_t *links)\n{\n"
                 "    if (!*links) *links = purr_rest_links(w);\n"
                 "    if (*links == UINT64_MAX) return 0;\n"
                 "    purr_rest r = purr_rest_start(UINT32_MAX - 1u, archetype, chunk, rows);\n"
                 "    purr_rest_lanes(&r, t, cols, chunk, 0u, 1u);\n"
                 "    if (!r.key) return 0;\n"
                 "    const uint64_t key = purr_rest_mix(r.key, links, sizeof *links);\n"
                 "    purr_rest_above above;\n"
                 "    if (!purr_rest_above_of(key, &above)) {\n"
                 "        purr_rest_above_make(w, (const purr_entity *)(const void *)purr_table_column(t, cols, chunk, 0u), rows, &above);\n"
                 "        purr_rest_above_keep(key, &above);\n"
                 "    }\n"
                 "    const uint64_t held[] = {purr_rest_held(w, &above), above.parents%s};\n"
                 "    if (!held[0]) return 0;\n"
                 "    const uint64_t over = purr_rest_mix(1u, held, sizeof held);\n"
                 "    return over == PURR_REST_NO_ABOVE ? 2u : over;\n}\n\n",
              anchors ? ", *links /* (An entity whose parent isn't here goes by its anchor, which the rest says nothing of) */" : "");
}

// What a [Rests] system's tasks call, before them
static void gen_rest_functions(gen *g, const decl *sys, const sys_arch_table *sat)
{
    check_rests(sys);
    if (!system_rests(g, sys)) return;
    bool any = false;
    for (int a = 0; a < g->prog->archetypes.count; a++) any |= runs_on(g, sys, a);
    if (!any) return;
    if (!g->rest_made) sb_put(&g->c, "#include \"purr/rest.h\"\n\n");
    g->rest_made = true;
    if (rests_ask_above(g, sys)) gen_rest_above(g);
    if (sat) gen_rest_number(g, sys, sat->rep, sat);
    for (int a = 0; !sat && a < g->prog->archetypes.count; a++) {
        if (runs_on(g, sys, a)) gen_rest_number(g, sys, a, NULL);
    }
}

// purr_rest_<System> of the chunk at hand, as C
static void gen_rest_call(gen *g, const decl *sys, const int a, const sys_arch_table *sat, const char *quiet)
{
    if (sat) sb_printf(&g->c, "purr_rest_%s(purr_t, purr_cols, purr_sa, purr_c, purr_n, &%s);\n", decl_cname(sys), quiet);
    else sb_printf(&g->c, "purr_rest_%s_%d(purr_t, purr_c, purr_n, &%s);\n", decl_cname(sys), a, quiet);
}

// What is above the chunk's rows into purr_over, as C
static void gen_rest_over(gen *g, const char *pad, const char *above, const sys_arch_table *sat, const int a)
{
    sb_printf(&g->c, "%spurr_over = ", pad);
    if (strcmp(above, "true") != 0) sb_printf(&g->c, "!(%s) ? PURR_REST_NO_ABOVE : ", above);
    if (sat) sb_put(&g->c, "purr_rest_over(purr_w, purr_t, purr_cols, purr_sa->arch, purr_c, purr_n, &purr_links);\n");
    else sb_printf(&g->c, "purr_rest_over(purr_w, purr_t, purr_arches[%d].columns, %du, purr_c, purr_n, &purr_links);\n", a, a);
}

// Before a chunk's rows: `skip` where it's at rest, and purr_some where some of its rows are. A build that checks runs
// them all the same, and holds them to that (gen_rest_after)
static void gen_rest_before(gen *g, const decl *sys, const int a, const char *pad, const bool pieced, const char *skip, const sys_arch_table *sat)
{
    const unsigned rests = system_rests(g, sys);
    if (!rests) return;
    sb *o = &g->c;
    const bool still = rests & REST_STILL;
    const char *above = still ? rests_by_above_c(g, sys, a, sat) : "false";
    const bool never = !strcmp(above, "false");
    sb deep = {0}, arch = {0};
    sb_printf(&deep, "%s        ", pad);
    if (sat) sb_put(&arch, "purr_sa->arch");
    else sb_printf(&arch, "%du", a);
    sb_printf(o, "%sconst bool purr_asks = purr_n >= PURR_REST_FEWEST%s;\n"
                 "%spurr_rest purr_quiet = {0}%s;\n"
                 "%suint32_t purr_left = 0u; // 1: its tests turned every row away. 2: it ran, and every row was left as it was\n",
              pad, pieced ? " && purr_pieces <= 1u" : "", pad, still ? ", purr_still = {0}" : "", pad);
    if (still) sb_printf(o, "%suint64_t purr_over = %s; // The number of what is above its rows%s\n", pad, never ? "PURR_REST_NO_ABOVE" : "0u",
                         never ? "" : ", once it's asked");
    if (rests & REST_QUIET) sb_printf(o, "%sbool purr_ran = false;\n", pad);
    sb_printf(o, "%sif (purr_asks) {\n%s    %s", pad, pad, still ? "purr_still = " : "(void)");
    gen_rest_call(g, sys, a, sat, "purr_quiet");
    if (rests & REST_QUIET) sb_printf(o, "%s    if (purr_rest_kept(purr_quiet.key)) purr_left = 1u;\n", pad);
    if (still) {
        sb_printf(o, "%s    %sif (purr_rest_kept(purr_still.key)) ", pad, rests & REST_QUIET ? "else " : "");
        if (never) sb_put(o, "purr_left = 2u;\n");
        else {
            sb_put(o, "{\n");
            gen_rest_over(g, deep.data, above, sat, a);
            sb_printf(o, "%sif (purr_rest_kept(purr_rest_under(purr_still.key, purr_over))) purr_left = 2u;\n%s    }\n", deep.data, pad);
        }
    }
    sb_printf(o, "%s}\n"
                 "#ifndef PURR_REST_CHECKS\n"
                 "%sif (purr_left) %s;\n"
                 "#endif\n", pad, pad, skip);
    if (!still) return;
    const int spans = gen_rest_rows_spans(g, sys, a, pad, sat);
    sb_printf(o, "%spurr_rest_rows *purr_some = purr_asks && !purr_left ? purr_rest_rows_take(%du, %s, purr_t, %s, purr_c, purr_spans, %du) : NULL;\n"
                 "%sif (purr_some) {\n", pad, sys->index, arch.data, sat_cols(g, sat, a), spans, pad);
    if (!never) {
        sb_printf(o, "%s    if (!purr_over) ", pad);
        gen_rest_over(g, "", above, sat, a);
    }
    sb_printf(o, "%s    purr_some = purr_rest_rows_ask(purr_some, purr_t, %s, purr_c, purr_spans, %du, purr_over, PURR_REST_RUNS_ALL);\n"
                 "%s    if (purr_some && purr_rest_rows_none(purr_some)) {\n"
                 "%spurr_rest_keep(purr_still.key);\n", pad, sat_cols(g, sat, a), spans, pad, deep.data);
    if (!never) sb_printf(o, "%spurr_rest_keep(purr_rest_under(purr_still.key, purr_over));\n", deep.data);
    sb_printf(o, "%s%s;\n%s    }\n%s}\n", deep.data, skip, pad, pad);
}

// Where its lanes are begun: whether they're all copies, so that what it leaves as it was stays the writing it is
static void gen_rest_copies(gen *g, const decl *sys, const char *pad)
{
    const unsigned rests = system_rests(g, sys);
    const char *of = rests & REST_STILL ? "purr_still" : rest_quiet_writes(g, sys) ? "purr_quiet" : NULL;
    sb_printf(&g->c, "%sconst bool purr_copies = purr_asks && !purr_apart && (purr_left%s", pad, rests & REST_STILL ? " || purr_some" : "");
    if (of) sb_printf(&g->c, " || purr_rest_seen(%s.holds)", of);
    sb_put(&g->c, ");\n");
}

// After a chunk's rows
static void gen_rest_after(gen *g, const decl *sys, const int a, const char *pad, const sys_arch_table *sat)
{
    const unsigned rests = system_rests(g, sys);
    if (!rests) return;
    sb *o = &g->c;
    const bool still = rests & REST_STILL;
    const bool never = !still || !strcmp(rests_by_above_c(g, sys, a, sat), "false");
    sb arch = {0};
    if (sat) sb_put(&arch, "purr_sa->arch");
    else sb_printf(&arch, "%du", a);
    if (still) {
        // (A row left alone changes only in a build that runs it all the same)
        sb_printf(o, "%sconst bool purr_held = !purr_some || purr_rest_rows_ran(purr_some, purr_t, %s, purr_c, purr_spans, sizeof purr_spans / sizeof *purr_spans);\n"
                     "%s(void)purr_held;\n"
                     "#ifdef PURR_REST_CHECKS\n%sif (!purr_held) purr_rest_broken(\"" STR_FMT "\", %s, purr_c);\n#endif\n",
                  pad, sat_cols(g, sat, a), pad, pad, STR_ARG(tool_name(sys)), arch.data);
    }
    if (rests & REST_QUIET) {
        // (Not where some rows were left alone: those may be ones its tests let through)
        sb_printf(o, "#ifdef PURR_REST_CHECKS\n%sif (purr_left == 1u && purr_ran) purr_rest_broken(\"" STR_FMT "\", %s, purr_c);\n#endif\n"
                     "%sif (purr_asks && !purr_ran%s) purr_rest_keep(purr_quiet.key);\n",
                  pad, STR_ARG(tool_name(sys)), arch.data, pad, still ? " && !purr_some" : "");
        if (!still) return;
        sb_printf(o, "%selse if (purr_asks) {\n", pad);
    } else sb_printf(o, "%sif (purr_asks) {\n", pad);
    sb_printf(o, "%s    purr_rest purr_none;\n%s    const purr_rest purr_now = ", pad, pad);
    gen_rest_call(g, sys, a, sat, "purr_none");
    sb_printf(o, "#ifdef PURR_REST_CHECKS\n%s    if (purr_left == 2u && purr_now.key != purr_still.key) purr_rest_broken(\"" STR_FMT "\", %s, purr_c);\n#endif\n"
                 "%s    if (purr_now.key && purr_now.key == purr_still.key) {\n"
                 "%s        purr_rest_keep(purr_now.key);\n",
              pad, STR_ARG(tool_name(sys)), arch.data, pad, pad);
    if (!never) sb_printf(o, "%s        purr_rest_keep(purr_rest_under(purr_now.key, purr_over)); // (Of the first run that came to nothing, what is above isn't asked)\n", pad);
    sb_printf(o, "%s    }\n%s}\n", pad, pad);
}
