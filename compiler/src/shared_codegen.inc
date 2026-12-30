// Code generation for `shared struct` stores (purr/store.h).
// Zero effect on programs that declare no `shared struct` (prog->uses_shared == false).

// Emits a pointer to shared store `sidx`: works in systems/handlers (`purr_w`) AND functions/methods (`purr_stores`), which
// local handlers have too, as the objects of what they hear are in stores of its own (gen_heard_stores).
static void gen_store_ptr(const gen *g, sb *o, const int sidx)
{
    if ((own_routine(g) && !g->task) || !has_world(g)) sb_printf(o, "&purr_stores[%du]", sidx); // (A function's code copied into a system's is the system's)
    else sb_printf(o, "&purr_w->purr_stores[%du]", sidx);
}

// The columns of `d`'s store: one for each field, so a field's place has an address code can work through. One of its own
// where there's none
static int shared_columns(const decl *d) { return d->fields.count ? d->fields.count : 1; }

// What the column of a field of type `t` has in each row
static const char *shared_column_type(const type t) { return t.kind == TY_STRING ? "purr_text" : c_type(t); }

// Whether an object of `d` lets go of something as it goes: what it keeps in the match's heap, other objects, or a task
static bool shared_drops(const gen *g, const decl *d)
{
    if (decl_needs_own(d)) return true;
    for (int i = 0; i < d->fields.count; i++) if (holds_match_task(g, d->fields.items[i].type)) return true;
    return false;
}

// What takes hold of, lets go of, or replaces (`op` own, release or assign) what a place of type `t` keeps in the match
static void gen_shared_keep(sb *o, const type t, const char *op, const char *place, const char *value)
{
    if (t.kind == TY_STRING) sb_printf(o, "purr_text_%s(%s", strcmp(op, "assign") == 0 ? "set" : op, place);
    else if (t.kind == TY_LIST) sb_printf(o, "purr_list%d_%s(%s", t.decl->index, op, place);
    else if (t.kind == TY_MAP || t.kind == TY_SET) sb_printf(o, "purr_map%d_%s(%s", t.decl->index, op, place);
    else if (t.kind == TY_ARRAY) sb_printf(o, "purr_array%d_%s(%s", t.decl->index, op, place);
    else sb_printf(o, "purr_%s_%s(%s", op, type_cname(t.decl), place);
    sb_printf(o, "%s%s, PURR_IN_MATCH);", value ? ", " : "", value ? value : "");
}

// Emits store descriptors, get/mut/set/new/own/release/assign/drop/reclaim helpers for all `shared struct`s.
static void gen_shared_store_helpers(gen *g)
{
    const program *prog = g->prog;
    if (!prog->uses_shared) return;
    sb *o = &g->c;
    sb_put(o, "// Shared object stores (purr/store.h)\n\n");

    // 1. Store descriptors and handle ownership helpers (declared first so cross-references work).
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        const char *name = type_cname(d);
        const int cols = shared_columns(d);
        sb_printf(o, "static const uint32_t purr_store_sizes_%s[%d] = {", name, cols);
        for (int k = 0; k < cols; k++) sb_printf(o, "%s%du", k ? ", " : "", d->fields.count ? type_layout(d->fields.items[k].type).size : 4);
        sb_printf(o, "};\nstatic const purr_store_desc purr_store_desc_%s = {%du, purr_store_sizes_%s, %du};\n\n",
                  name, cols, name, cols + 2);

        sb_printf(o, "PURR_INLINE_HELPER void purr_own_%s(%s *v, const uint32_t where)\n{\n"
                     "    if (where != PURR_IN_SCRATCH && v->id) purr_store_retain(purr_store_active(%du), &purr_store_desc_%s, v->id);\n}\n\n",
                  name, name, s, name);
        sb_printf(o, "PURR_INLINE_HELPER void purr_release_%s(%s *v, const uint32_t where)\n{\n"
                     "    if (where != PURR_IN_SCRATCH && v->id) { purr_store_release(purr_store_active(%du), &purr_store_desc_%s, v->id); v->id = 0u; }\n}\n\n",
                  name, name, s, name);
        sb_printf(o, "PURR_INLINE_HELPER void purr_assign_%s(%s *to, const %s value, const uint32_t where)\n{\n"
                     "    if (where == PURR_IN_SCRATCH) { *to = value; return; }\n"
                     "    purr_store_assign(purr_store_active(%du), &purr_store_desc_%s, &to->id, value.id);\n}\n\n",
                  name, name, name, s, name);
        if (!decl_needs_own(d)) {
            sb_printf(o, "PURR_INLINE_HELPER void purr_assign_now_%s(purr_store *st, %s *to, const %s value, const uint32_t where)\n{\n"
                         "    if (where == PURR_IN_SCRATCH) { *to = value; return; }\n"
                         "    purr_store_assign_now(st, &purr_store_desc_%s, &to->id, value.id);\n}\n\n",
                      name, name, name, name);
            sb_printf(o, "PURR_INLINE_HELPER void purr_take_owned_%s(purr_store *st, %s *to, const %s value, const uint32_t where, const bool immediate)\n{\n"
                         "    if (where == PURR_IN_SCRATCH) { *to = value; return; }\n"
                         "    purr_store_take_owned(st, &purr_store_desc_%s, &to->id, value.id, immediate);\n}\n\n",
                      name, name, name, name);
        }
    }

    sb_printf(o, "static const purr_store_desc *const purr_store_descs[%d] = {", prog->shared_structs.count);
    for (int s = 0; s < prog->shared_structs.count; s++) {
        sb_printf(o, "%s&purr_store_desc_%s", s ? ", " : "", type_cname(prog->shared_structs.items[s]));
    }
    sb_put(o, "};\n\n");
}

// Returns true iff type `t` contains any `shared struct` belonging to cycle SCC `scc`.
static bool type_has_scc_in(const type t, const int scc, const int depth)
{
    if (depth > 32 || scc < 0) return false;
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) {
        return t.decl->can_cycle && t.decl->cycle_scc == scc;
    }
    if (t.kind == TY_LIST || t.kind == TY_ARRAY || t.kind == TY_SET || t.kind == TY_OPTIONAL) {
        return t.decl && t.decl->fields.count > 0 && type_has_scc_in(t.decl->fields.items[0].type, scc, depth + 1);
    }
    if (t.kind == TY_MAP && t.decl && t.decl->fields.count >= 2) {
        return type_has_scc_in(t.decl->fields.items[0].type, scc, depth + 1)
            || type_has_scc_in(t.decl->fields.items[1].type, scc, depth + 1);
    }
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT) {
        if (!t.decl) return false;
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (type_has_scc_in(t.decl->fields.items[i].type, scc, depth + 1)) return true;
        }
    }
    return false;
}

// Emits same-SCC child edge visitor calls for value `val` of type `t`.
static void gen_visit_scc_type(sb *o, const type t, const char *val, const int scc, const char *pad, const int depth)
{
    if (depth > 32 || !type_has_scc_in(t, scc, 0)) return;
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) {
        if (t.decl->can_cycle && t.decl->cycle_scc == scc) {
            sb_printf(o, "%sif ((%s).id) edge(cc, %du, (%s).id);\n", pad, val, t.decl->shared_index, val);
        }
        return;
    }
    char deeper[64];
    snprintf(deeper, sizeof deeper, "%s    ", pad);
    if (t.kind == TY_LIST) {
        const type elem = list_elem(t.decl);
        const char *ec = elem_ctype(elem);
        sb_printf(o, "%sfor (int32_t purr_vi%d = 0; purr_vi%d < purr_list_count(%s); purr_vi%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const %s *purr_ve%d = purr_list_at(%s, purr_vi%d, sizeof(%s));\n"
                     "%s    if (purr_ve%d) {\n", pad, ec, depth, val, depth, ec, pad, depth);
        char inner[64];
        snprintf(inner, sizeof inner, "(*purr_ve%d)", depth);
        gen_visit_scc_type(o, elem, inner, scc, deeper, depth + 1);
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int k = t.decl->index;
        const bool is_set = t.decl->is_set;
        const type kt = t.decl->fields.items[0].type;
        const type vt = is_set ? (type){TY_VOID, NULL} : t.decl->fields.items[1].type;
        sb_printf(o, "%sfor (int32_t purr_vi%d = 0; purr_vi%d < purr_map_entries(%s); purr_vi%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const purr_map%d_entry *purr_vm%d = purr_list_at((%s).entries, purr_vi%d, sizeof(purr_map%d_entry));\n"
                     "%s    if (purr_vm%d && purr_map_live(purr_vm%d)) {\n",
                  pad, k, depth, val, depth, k, pad, depth, depth);
        if (type_has_scc_in(kt, scc, 0)) {
            char inner[64];
            snprintf(inner, sizeof inner, "(purr_vm%d->key)", depth);
            gen_visit_scc_type(o, kt, inner, scc, deeper, depth + 1);
        }
        if (!is_set && type_has_scc_in(vt, scc, 0)) {
            char inner[64];
            snprintf(inner, sizeof inner, "(purr_vm%d->value)", depth);
            gen_visit_scc_type(o, vt, inner, scc, deeper, depth + 1);
        }
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_ARRAY) {
        const type elem = t.decl->fields.items[0].type;
        sb_printf(o, "%sfor (int32_t purr_vi%d = 0; purr_vi%d < %d; purr_vi%d++) {\n",
                  pad, depth, depth, t.decl->array_length, depth);
        char inner[256];
        snprintf(inner, sizeof inner, "(%s).at[purr_vi%d]", val, depth);
        gen_visit_scc_type(o, elem, inner, scc, deeper, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_STRUCT && t.decl && t.decl->optional_of) {
        const field *vf = &t.decl->fields.items[0];
        const field *okf = &t.decl->fields.items[1];
        if (type_has_scc_in(vf->type, scc, 0)) {
            sb_printf(o, "%sif ((%s).%s) {\n", pad, val, field_cname(okf));
            char inner[256];
            snprintf(inner, sizeof inner, "(%s).%s", val, field_cname(vf));
            gen_visit_scc_type(o, vf->type, inner, scc, deeper, depth + 1);
            sb_printf(o, "%s}\n", pad);
        }
        return;
    }
    if (t.kind == TY_STRUCT) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (!type_has_scc_in(f->type, scc, 0)) continue;
            char inner[256];
            snprintf(inner, sizeof inner, "(%s).%s", val, field_cname(f));
            gen_visit_scc_type(o, f->type, inner, scc, pad, depth + 1);
        }
    }
}

// Whether a frame's code reads objects of the confirmed world, beside those of the one it shows (gen_confirm_value)
static bool confirms_objects(const gen *g)
{
    if (!g->prog->uses_shared) return false;
    for (int i = 0; i < g->prog->views.count; i++) if (g->prog->views.items[i]->takes_verified) return true;
    return predicts_near(g);
}

// The stores a frame's code reads objects in: the shown world's, for the functions it calls (purr_stores), and the confirmed
// one's
static void gen_frame_stores(gen *g, const char *pad)
{
    if (!g->prog->uses_shared) return;
    sb_printf(&g->c, "%spurr_stores_use(w ? (purr_store *)(uintptr_t)w->purr_stores : purr_no_stores);\n", pad);
    if (confirms_objects(g)) sb_printf(&g->c, "%spurr_stores_use_confirmed(verified ? verified->purr_stores : w ? w->purr_stores : NULL);\n", pad);
}

// purr_sfar_<Type>_<field>: where the field of an object no place of the shown world has is to read, one of the confirmed
// world's (PURR_STORE_CONFIRMED) or none. What the field has in that world's heap or stores says it's that world's too
static void gen_confirmed_field(sb *o, const decl *d, const int fi)
{
    const field *f = &d->fields.items[fi];
    const char *name = type_cname(d), *fn = field_cname(f), *ct = shared_column_type(f->type);
    sb_printf(o, "PURR_STORE_COLD static const %s *purr_sfar_%s_%s(const %s h)\n{\n"
                 "    const uint32_t idx = (h.id & ~PURR_STORE_CONFIRMED) - 1u;\n"
                 "    const purr_store *const st = h.id & PURR_STORE_CONFIRMED && purr_confirmed_stores ? &purr_confirmed_stores[%du] : NULL;\n"
                 "    if (!st || idx >= st->count) return &purr_snone_%s_%s;\n"
                 "    const %s *const at = &((const %s *)(const void *)st->rcols[%du][idx >> PURR_STORE_SHIFT])[idx & PURR_STORE_MASK];\n",
              ct, name, fn, name, d->shared_index, name, fn, ct, ct, fi);
    if (!type_needs_own(f->type)) {
        sb_put(o, "    return at;\n}\n\n");
        return;
    }
    sb_printf(o, "    %s *const v = purr_scratch_memory(sizeof *v);\n    *v = *at;\n", ct);
    gen_confirm_value(o, f->type, "(*v)", "    ", 0);
    sb_put(o, "    return v;\n}\n\n");
}

// Emitted AFTER purr_own_*/purr_list*_own/etc. so nested lists/structs in shared structs can use them.
static void gen_shared_store_accessors(gen *g)
{
    const program *prog = g->prog;
    if (!prog->uses_shared) return;
    sb *o = &g->c;
    if (prog->task_slots[0]) sb_put(o, "PURR_HELPER void purr_task_touch(void); // (Its handles' collector is after these: task_trace_codegen.inc)\n\n");

    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        const char *name = type_cname(d);

        // Each field: what it holds (sget), where that is to read (sref) or to change (smut, NULL for no object), and a new
        // value for it (sset). A place stays where it is until the world is next copied, whatever else is made or freed.
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            const char *fn = field_cname(f);
            const type ft = f->type;
            const char *ct = shared_column_type(ft);
            const char *vt = ft.kind == TY_STRING ? "purr_str" : c_type(ft);

            sb none = {0};
            sb_printf(&none, "&purr_snone_%s_%s", name, fn);
            sb_printf(o, "static const %s purr_snone_%s_%s = {0};\n", ct, name, fn);
            if (confirms_objects(g)) {
                gen_confirmed_field(o, d, fi);
                none = (sb){0};
                sb_printf(&none, "purr_sfar_%s_%s(h)", name, fn);
            }
            sb_printf(o, "PURR_INLINE_HELPER const %s *purr_sref_%s_%s(const purr_store *st, const %s h)\n{\n"
                         "    const uint32_t idx = h.id - 1u;\n"
                         "    if (__builtin_expect(idx >= st->count, 0)) return %s;\n"
                         "    return &((const %s *)(const void *)st->rcols[%du][idx >> PURR_STORE_SHIFT])[idx & PURR_STORE_MASK];\n}\n\n",
                      ct, name, fn, name, none.data, ct, fi);
            sb_printf(o, "PURR_INLINE_HELPER %s purr_sget_%s_%s(const purr_store *st, const %s h)\n{\n"
                         "    return %s(*purr_sref_%s_%s(st, h));\n}\n\n",
                      vt, name, fn, name, ft.kind == TY_STRING ? "purr_text_view" : "", name, fn);
            sb_printf(o, "PURR_INLINE_HELPER %s *purr_smut_%s_%s(purr_store *st, const %s h)\n{\n"
                         "    const uint32_t idx = h.id - 1u;\n"
                         "    if (__builtin_expect(idx >= st->count, 0)) return NULL;\n"
                         "    const uint32_t c = idx >> PURR_STORE_SHIFT;\n"
                         "    uint8_t *base = st->wcols[%du][c];\n"
                         "    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                         "    return &((%s *)(void *)base)[idx & PURR_STORE_MASK];\n}\n\n",
                      ct, name, fn, name, fi, name, fi, ct);
            sb_printf(o, "PURR_INLINE_HELPER void purr_sset_%s_%s(purr_store *st, const %s h, const %s v)\n{\n"
                         "    %s *const at = purr_smut_%s_%s(st, h);\n    if (__builtin_expect(at != NULL, 1)) ",
                      name, fn, name, vt, ct, name, fn);
            if (type_needs_own(ft)) gen_shared_keep(o, ft, "assign", "at", "v");
            else sb_put(o, "*at = v;");
            sb_put(o, "\n}\n\n");
        }

        // A new object, with what `init` says in its fields, held by nothing yet: purr_snew_<Type>. purr_snew_owned_<Type>
        // makes one its maker holds
        for (int owned = 0; owned < (decl_needs_own(d) ? 1 : 2); owned++) {
            sb_printf(o, "PURR_INLINE_HELPER %s purr_snew_%s%s(purr_store *st, purr_shared_data_%s init)\n{\n"
                         "    const uint32_t id = purr_store_alloc%s(st, &purr_store_desc_%s);\n",
                      name, owned ? "owned_" : "", name, name, owned ? "_owned" : "", name);
            for (int fi = 0; fi < d->fields.count; fi++) {
                const type ft = d->fields.items[fi].type;
                const char *fn = field_cname(&d->fields.items[fi]);
                if (type_needs_own(ft)) {
                    sb place = {0};
                    sb_printf(&place, "&init.%s", fn);
                    sb_put(o, "    ");
                    gen_shared_keep(o, ft, "own", place.data, NULL);
                    sb_put(o, "\n");
                }
                sb_printf(o, "    *purr_smut_%s_%s(st, (%s){id}) = init.%s;\n", name, fn, name, fn);
            }
            sb_printf(o, "%s    return (%s){id};\n}\n\n", d->fields.count ? "" : "    (void)init;\n", name);
        }

        // Field dropper for reclaim (only if `d` owns any shared/heap fields).
        if (shared_drops(g, d)) {
            sb_printf(o, "static void purr_sdrop_%s(void *ctx, const uint32_t id)\n{\n"
                         "    purr_world *purr_w = ctx;\n"
                         "    const purr_store *st = &purr_w->purr_stores[%du];\n"
                         "    const uint32_t idx = id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                      name, s);
            for (int fi = 0; fi < d->fields.count; fi++) {
                const field *f = &d->fields.items[fi];
                const type ft = f->type;
                if (holds_match_task(g, ft)) sb_put(o, "    purr_task_touch();\n");
                if (!type_needs_own(ft)) continue;
                const char *ct = shared_column_type(ft);
                sb_printf(o, "    { %s v = ((const %s *)(const void *)st->rcols[%du][c])[in];\n      ", ct, ct, fi);
                gen_shared_keep(o, ft, "release", "&v", NULL);
                sb_put(o, "\n    }\n");
            }
            sb_put(o, "}\n\n");
        }

        // Same-SCC child visitor for cycle collection (emitted ONLY for `can_cycle == true` types).
        if (d->can_cycle) {
            sb_printf(o, "static void purr_svisit_%s(void *ctx, const uint32_t id, const purr_store_edge_fn edge, void *cc)\n{\n"
                         "    const purr_world *purr_w = ctx;\n"
                         "    const purr_store *st = &purr_w->purr_stores[%du];\n"
                         "    const uint32_t idx = id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                      name, s);
            for (int fi = 0; fi < d->fields.count; fi++) {
                const field *f = &d->fields.items[fi];
                const type ft = f->type;
                if (!type_has_scc_in(ft, d->cycle_scc, 0)) continue;
                sb_printf(o, "    { const %s v = ((const %s *)(const void *)st->rcols[%du][c])[in];\n", c_type(ft), c_type(ft), fi);
                gen_visit_scc_type(o, ft, "v", d->cycle_scc, "      ", 0);
                sb_put(o, "    }\n");
            }
            sb_put(o, "}\n\n");
        }
    }

    if (prog->uses_cycles) {
        sb_printf(o, "static const purr_store_cycle_hooks purr_store_cycles[%d] = {\n", prog->shared_structs.count);
        for (int s = 0; s < prog->shared_structs.count; s++) {
            const decl *d = prog->shared_structs.items[s];
            const char *name = type_cname(d);
            sb drop_fn = {0}, visit_fn = {0};
            if (shared_drops(g, d)) sb_printf(&drop_fn, "purr_sdrop_%s", name);
            else sb_put(&drop_fn, "NULL");
            if (d->can_cycle) sb_printf(&visit_fn, "purr_svisit_%s", name);
            else sb_put(&visit_fn, "NULL");
            sb_printf(o, "    {&purr_store_desc_%s, %s, %s, %d},\n", name, visit_fn.data, drop_fn.data, d->cycle_scc);
        }
        sb_put(o, "};\n\n");
    }

    // Reclaim helper across all stores (drains ZCT iteratively, then frees rings once the `can_cycle` types' live objects have grown enough).
    sb_put(o, "PURR_HELPER void purr_reclaim_all_stores(purr_world *purr_w)\n{\n"
              "    bool again = true;\n"
              "    while (again) {\n"
              "        again = false;\n");
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        const char *name = type_cname(d);
        sb drop_fn = {0};
        if (shared_drops(g, d)) sb_printf(&drop_fn, "purr_sdrop_%s", name);
        else sb_put(&drop_fn, "NULL");
        sb_printf(o, "        if (purr_w->purr_stores[%du].zct_count) { again = true; purr_store_reclaim_slow(&purr_w->purr_stores[%du], &purr_store_desc_%s, %s, purr_w); }\n",
                  s, s, name, drop_fn.data);
    }
    if (prog->uses_cycles) {
        sb_put(o, "#ifndef PURR_DISABLE_CYCLE_COLLECT\n"
                  "        if (!again) {\n");
        sb cond = {0};
        int first = -1;
        for (int s = 0; s < prog->shared_structs.count; s++) {
            if (!prog->shared_structs.items[s]->can_cycle) continue;
            if (first < 0) first = s;
            sb_printf(&cond, "%spurr_w->purr_stores[%du].live_count", cond.len ? " + " : "", s);
        }
        sb_printf(o, "            if (purr_store_collect_due(&purr_w->purr_stores[%du].collect_at, %s)) {\n"
                     "                if (purr_store_collect_cycles(purr_w->purr_stores, %du, purr_store_cycles, purr_w)) again = true;\n"
                     "            }\n"
                     "        }\n"
                     "#endif\n",
                  first, cond.data, prog->shared_structs.count);
    }
    sb_put(o, "    }\n}\n\n");
}

// Recursive helper emitter for purr_rebuild_store_refs: increments refcount for every shared handle in `val` of type `t`.
static void gen_rebuild_refs_type(sb *o, const type t, const char *val, const char *pad, const int depth)
{
    if (depth > 32) return;
    if (!type_has_shared(t)) return;
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) {
        sb_printf(o, "%sif (!purr_store_add_ref_checked(&w->purr_stores[%du], &purr_store_desc_%s, (%s).id)) return false;\n",
                  pad, t.decl->shared_index, type_cname(t.decl), val);
        return;
    }
    char deeper[64];
    snprintf(deeper, sizeof deeper, "%s    ", pad);
    if (t.kind == TY_LIST) {
        const type elem = list_elem(t.decl);
        const char *ec = elem_ctype(elem);
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < purr_list_count(%s); purr_ri%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const %s *purr_re%d = purr_list_at(%s, purr_ri%d, sizeof(%s));\n"
                     "%s    if (purr_re%d) {\n", pad, ec, depth, val, depth, ec, pad, depth);
        char inner[64];
        snprintf(inner, sizeof inner, "(*purr_re%d)", depth);
        gen_rebuild_refs_type(o, elem, inner, deeper, depth + 1);
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int k = t.decl->index;
        const bool is_set = t.decl->is_set;
        const type kt = t.decl->fields.items[0].type;
        const type vt = is_set ? (type){TY_VOID, NULL} : t.decl->fields.items[1].type;
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < purr_map_entries(%s); purr_ri%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const purr_map%d_entry *purr_me%d = purr_list_at((%s).entries, purr_ri%d, sizeof(purr_map%d_entry));\n"
                     "%s    if (purr_me%d && purr_map_live(purr_me%d)) {\n",
                  pad, k, depth, val, depth, k, pad, depth, depth);
        if (type_has_shared(kt)) {
            char inner[64];
            snprintf(inner, sizeof inner, "(purr_me%d->key)", depth);
            gen_rebuild_refs_type(o, kt, inner, deeper, depth + 1);
        }
        if (!is_set && type_has_shared(vt)) {
            char inner[64];
            snprintf(inner, sizeof inner, "(purr_me%d->value)", depth);
            gen_rebuild_refs_type(o, vt, inner, deeper, depth + 1);
        }
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_ARRAY) {
        const type elem = t.decl->fields.items[0].type;
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < %d; purr_ri%d++) {\n",
                  pad, depth, depth, t.decl->array_length, depth);
        char inner[256];
        snprintf(inner, sizeof inner, "(%s).at[purr_ri%d]", val, depth);
        gen_rebuild_refs_type(o, elem, inner, deeper, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE) {
        const type vt = t.decl->fields.items[0].type;
        if (vt.kind != TY_VOID && type_has_shared(vt)) {
            sb_printf(o, "%sif ((%s).ok) {\n", pad, val);
            char inner[256];
            snprintf(inner, sizeof inner, "(%s).value", val);
            gen_rebuild_refs_type(o, vt, inner, deeper, depth + 1);
            sb_printf(o, "%s}\n", pad);
        }
        return;
    }
    if (t.kind == TY_STRUCT && t.decl && t.decl->optional_of) {
        const field *vf = &t.decl->fields.items[0];
        const field *okf = &t.decl->fields.items[1];
        if (type_has_shared(vf->type)) {
            sb_printf(o, "%sif ((%s).%s) {\n", pad, val, field_cname(okf));
            char inner[256];
            snprintf(inner, sizeof inner, "(%s).%s", val, field_cname(vf));
            gen_rebuild_refs_type(o, vf->type, inner, deeper, depth + 1);
            sb_printf(o, "%s}\n", pad);
        }
        return;
    }
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            if (!type_has_shared(f->type)) continue;
            char inner[256];
            snprintf(inner, sizeof inner, "(%s).%s", val, field_cname(f));
            gen_rebuild_refs_type(o, f->type, inner, pad, depth + 1);
        }
    }
}

static void gen_shared_rebuild_refs(gen *g)
{
    const program *prog = g->prog;
    if (!prog->uses_shared) return;
    sb *o = &g->c;
    sb_put(o, "static bool purr_rebuild_store_refs(purr_world *w)\n{\n");
    if (prog->uses_heap) sb_put(o, "    purr_text_use(&w->heap, NULL);\n");
    sb_put(o, "    purr_stores_use(w->purr_stores);\n");
    for (int s = 0; s < prog->shared_structs.count; s++) {
        sb_printf(o, "    purr_store_reset_refs(&w->purr_stores[%du], &purr_store_desc_%s);\n",
                  s, type_cname(prog->shared_structs.items[s]));
    }
    // Singletons
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (d->is_local || !decl_has_shared(d)) continue;
        char root[128];
        snprintf(root, sizeof root, "w->%s", type_cname(d));
        gen_rebuild_refs_type(o, (type){TY_SINGLETON, (decl *)d}, root, "    ", 0);
    }
    // Archetype tables (skipping holes and absent sparse components!)
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (prog->archetype_local.items[a]) continue;
        bool any = false;
        for (int c = 0; c < prog->components.count; c++) {
            any |= arch_stores(g, a, c) && decl_has_shared(prog->components.items[c]);
        }
        if (!any) continue;
        const int shift = arch_shift(g, a);
        sb_printf(o, "    { const purr_table *purr_t = &w->%s;\n"
                     "      for (uint32_t purr_c = 0; purr_c < purr_t->chunks; purr_c++) {\n"
                     "          const uint32_t purr_n = purr_table_rows(purr_t, %d, purr_c);\n"
                     "          const purr_entity *purr_ent = purr_table_column(purr_t, &purr_columns_%s, purr_c, 0);\n"
                     "          for (uint32_t purr_i = 0; purr_i < purr_n; purr_i++) {\n"
                     "              if (purr_row_gone(&purr_ent[purr_i])) continue;\n",
                  arch_name(g, a), shift, arch_name(g, a));
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c) || !decl_has_shared(comp)) continue;
            const int col = arch_column(g, a, c);
            const char *cname = type_cname(comp);
            if (comp_sparse(g, c)) {
                sb_printf(o, "              if (*(const uint8_t *)purr_table_get(purr_t, &purr_columns_%s, (purr_c << %d) | purr_i, %d))\n",
                          arch_name(g, a), shift, col - 1);
            }
            sb_printf(o, "              { %s purr_v; purr_table_gather(purr_t, &purr_columns_%s, (purr_c << %d) | purr_i, %d, %d, %d, &purr_v);\n",
                      cname, arch_name(g, a), shift, col, comp_lanes(comp), comp_width(comp));
            gen_rebuild_refs_type(o, (type){TY_COMPONENT, (decl *)comp}, "purr_v", "                ", 0);
            sb_put(o, "              }\n");
        }
        sb_put(o, "          }\n      }\n    }\n");
    }
    // Queued commands (if unpacked mid-tick with commands still in queue)
    sb spawns = {0}, adds = {0}, events = {0};
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!prog->spawn_target.items[a] || arch_local(g, a)) continue;
        sb each = {0};
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c) || !decl_has_shared(comp)) continue;
            char val[256];
            snprintf(val, sizeof val, "c->data.spawn%d.values.%s", a, type_cname(comp));
            gen_rebuild_refs_type(&each, (type){TY_COMPONENT, (decl *)comp}, val, "                ", 0);
        }
        if (each.data) sb_printf(&spawns, "            case %d:\n%s                break;\n", a, each.data);
    }
    for (int c = 0; c < prog->components.count; c++) {
        const decl *comp = prog->components.items[c];
        if (!has_component(prog->added_mask, c) || comp->is_local || !decl_has_shared(comp)) continue;
        sb each = {0};
        char val[256];
        snprintf(val, sizeof val, "c->data.%s", type_cname(comp));
        gen_rebuild_refs_type(&each, (type){TY_COMPONENT, (decl *)comp}, val, "                ", 0);
        if (each.data) sb_printf(&adds, "            case %d:\n%s                break;\n", c, each.data);
    }
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!is_queued(prog, d) || d->is_local || !decl_has_shared(d)) continue;
        sb each = {0};
        char val[256];
        snprintf(val, sizeof val, "c->data.event_%s", type_cname(d));
        gen_rebuild_refs_type(&each, (type){TY_EVENT, (decl *)d}, val, "                ", 0);
        if (each.data) sb_printf(&events, "            case %d:\n%s                break;\n", d->index, each.data);
    }
    if (spawns.data || adds.data || events.data) {
        sb_put(o, "    { purr_queue_place purr_qa = {0, 0};\n"
                  "      for (const purr_command *c; (c = purr_queue_next(&w->commands, &purr_qa)) != NULL;) {\n"
                  "          switch (c->kind) {\n");
        if (spawns.data) sb_printf(o, "          case PURR_CMD_SPAWN:\n              switch (c->id) {\n%s              default: break;\n              }\n              break;\n", spawns.data);
        if (adds.data) sb_printf(o, "          case PURR_CMD_ADD:\n              switch (c->id) {\n%s              default: break;\n              }\n              break;\n", adds.data);
        if (events.data) sb_printf(o, "          case PURR_CMD_EVENT:\n              switch (c->id) {\n%s              default: break;\n              }\n              break;\n", events.data);
        sb_put(o, "          default: break;\n          }\n      }\n    }\n");
    }
    // Waiting match task frames
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, false) || !decl_has_shared(ti->frame)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    for (uint32_t purr_ti = 0; purr_ti < w->purr_tasks_%s.count; purr_ti++) {\n"
                     "        const purr_task_%s *purr_t = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, purr_ti, 0);\n",
                  id, id, id, id);
        gen_rebuild_refs_type(o, (type){TY_STRUCT, ti->frame}, "purr_t->frame", "        ", 0);
        sb_put(o, "    }\n");
    }
    // Alive objects inside shared stores that hold references to shared objects
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        if (!decl_has_shared(d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    { const purr_store *st = &w->purr_stores[%du];\n"
                     "      for (uint32_t purr_id = 1u; purr_id <= st->count; purr_id++) {\n"
                     "          if (!purr_store_is_alive(st, &purr_store_desc_%s, purr_id)) continue;\n"
                     "          const uint32_t idx = purr_id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                  s, name);
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            if (!type_has_shared(f->type)) continue;
            sb_printf(o, "          { const %s purr_v = ((const %s *)(const void *)st->rcols[%du][c])[in];\n", c_type(f->type), c_type(f->type), fi);
            gen_rebuild_refs_type(o, f->type, "purr_v", "            ", 0);
            sb_put(o, "          }\n");
        }
        sb_put(o, "      }\n    }\n");
    }
    sb_put(o, "    return true;\n}\n\n");
}

static void gen_shared_intake_walk(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        if (!decl_has_text(d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    { const purr_store *st = &w->purr_stores[%du];\n"
                     "      for (uint32_t purr_id = 1u; purr_id <= st->count && in->ok; purr_id++) {\n"
                     "          if (!purr_store_is_alive(st, &purr_store_desc_%s, purr_id)) continue;\n"
                     "          const uint32_t idx = purr_id - 1u, c = idx >> PURR_STORE_SHIFT, in_row = idx & PURR_STORE_MASK;\n",
                  s, name);
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            if (!type_has_text(f->type)) continue;
            const char *ct = shared_column_type(f->type);
            sb step = {0};
            if (!gen_intake_value(&step, g, f->type, "&purr_iv", "PURR_IN_MATCH")) continue;
            sb_printf(o, "          { %s purr_iv = ((const %s *)(const void *)st->rcols[%du][c])[in_row];\n", ct, ct, fi);
            sb_printf(o, "            %s\n          }\n", step.data);
        }
        sb_put(o, "      }\n    }\n");
    }
}

static void gen_shared_handle_of(gen *g, sb *o, const expr *sm)
{
    if (sm->kind == E_NAME) {
        const bool by_address = g->routine->is_mut_method || g->routine->c_self_indirect;
        sb_put(o, by_address ? "(*purr_self)" : "purr_self");
    } else {
        gen_expr(g, o, sm->object);
    }
}

static bool shared_cg_expr_equal(const expr *a, const expr *b)
{
    if (a == b) return true;
    if (!a || !b || a->kind != b->kind) return false;
    switch (a->kind) {
    case E_NAME:
        return a->bind == b->bind
            && (a->bind == BIND_LOCAL ? a->local == b->local
                : a->bind == BIND_PARAM ? a->param == b->param
                : a->bind == BIND_CONST ? a->constant == b->constant
                : str_eq(a->name, b->name));
    case E_MEMBER:
        return a->field == b->field && a->property == b->property && a->local_field == b->local_field
            && a->swizzle_len == b->swizzle_len && str_eq(a->member, b->member)
            && shared_cg_expr_equal(a->object, b->object);
    case E_INDEX:
        return shared_cg_expr_equal(a->object, b->object) && shared_cg_expr_equal(a->lhs, b->lhs);
    case E_INT: return a->int_value == b->int_value;
    case E_FLOAT: return a->float_value == b->float_value;
    case E_BOOL: return a->bool_value == b->bool_value;
    case E_BINARY: return a->op == b->op && shared_cg_expr_equal(a->lhs, b->lhs) && shared_cg_expr_equal(a->rhs, b->rhs);
    case E_UNARY: return a->op == b->op && shared_cg_expr_equal(a->lhs, b->lhs);
    default: return false;
    }
}

// The field of an object in a store that the place `e` is or is in, unless its address is taken already: NULL for others
static expr *stored_field_of(const gen *g, const expr *e)
{
    if (!g->prog->uses_shared) return NULL;
    for (; !e->hoisted; e = e->object) {
        if (stored_field(e)) return (expr *)(uintptr_t)e;
        if (e->kind != E_MEMBER && e->kind != E_INDEX) return NULL;
    }
    return NULL;
}

// The object whose field `sm` is
static const decl *stored_owner(const gen *g, const expr *sm) { return sm->kind == E_NAME ? g->routine->owner : sm->object->type.decl; }

// `place` is about to be changed where it is. Where that's in an object of a store, the address of its field is taken
// first, in a name of its own, which `place` is written through from here on: true, until stored_place_done. Where there
// is no such object (past a list's end), it's a value nothing keeps.
static bool stored_place(gen *g, sb *o, const expr *place, stored_places *out)
{
    expr *sm = stored_field_of(g, place);
    if (!sm) return false;
    const decl *d = stored_owner(g, sm);
    const char *at = made_up(g, "sp"), *none = made_up(g, "sn"), *where = made_up(g, "sw");
    const char *ct = shared_column_type(sm->field->type);
    sb_printf(o, "%s *%s = purr_smut_%s_%s(", ct, at, type_cname(d), field_cname(sm->field));
    gen_store_ptr(g, o, d->shared_index);
    sb_put(o, ", ");
    gen_shared_handle_of(g, o, sm);
    sb_printf(o, "); %s %s; const uint32_t %s = %s ? PURR_IN_MATCH : PURR_IN_SCRATCH; (void)%s; if (!%s) { memset(&%s, 0, sizeof %s); %s = &%s; } ",
              ct, none, where, at, where, at, none, none, at, none);
    sb through = {0};
    sb_printf(&through, "(*%s)", at);
    sm->hoisted = through.data;
    sm->hoisted_where = where;
    vec_push(*out, sm);
    return true;
}

static void stored_place_done(const stored_places *of)
{
    for (int i = 0; i < of->count; i++) of->items[i]->hoisted = of->items[i]->hoisted_where = NULL;
}

// What the call `e` changes of objects in a store, each taken by its address before it runs. Whether there was any;
// gen_stored_call_done ends it
static bool gen_stored_call(gen *g, sb *o, const expr *e, stored_places *out)
{
    if (!g->prog->uses_shared) return false;
    sb taken = {0};
    const decl *m = e->call == CALL_FUNCTION || e->call == CALL_METHOD ? e->method : NULL;
    if (e->kind == E_METHOD && e->object) {
        const bool changes = m ? m->is_mut_method && m->owner && !m->owner->is_shared
                               : e->call == CALL_MAP ? map_changes(e) : e->call == CALL_LIST || e->call == CALL_GRID || e->call == CALL_RANDOM ? writes(e)
                               : e->call == CALL_VISIBILITY ? (e->visibility_operation & (VISIBILITY_RECEIVER | VISIBILITY_MUT)) == (VISIBILITY_RECEIVER | VISIBILITY_MUT)
                               : e->call == CALL_SKINNED && !skinned_static(e->skin_operation) && skinned_changes_pose(e->skin_operation);
        if (changes) stored_place(g, &taken, e->object, out);
    }
    for (int i = 0; i < e->args.count; i++) {
        const param *p = m && i < m->params.count ? &m->params.items[i] : NULL;
        if (p ? p->mode == PARAM_MUT || p->is_out : e->args.items[i]->is_out || (i < 32 && ((e->arg_mut | e->arg_out) >> i & 1u))) {
            stored_place(g, &taken, e->args.items[i], out);
        }
    }
    if (!out->count) return false;
    sb_printf(o, "__extension__({ %s", taken.data);
    if (e->type.kind != TY_VOID) sb_put(o, "__auto_type purr_sr = ");
    return true;
}

static void gen_stored_call_done(sb *o, const expr *e, const stored_places *of)
{
    sb_put(o, e->type.kind != TY_VOID ? "; purr_sr; })" : "; })");
    stored_place_done(of);
}

static void gen_shared_assign_direct(gen *g, sb *o, const stmt *s, const decl *d);

// An assignment through an object in a store, `item.count += 1` or `bag.items[0].at = here`: `sm` is the object's field,
// `left` what a compound one reads
static void gen_shared_assign(gen *g, sb *o, const stmt *s, expr *left, const expr *sm)
{
    const decl *d = stored_owner(g, sm);
    if (s->target == sm && !type_needs_own(sm->field->type) && !is_optional_field(sm)) { // Plain values, straight in
        indent(g, o);
        sb_printf(o, "{ const %s purr_sh = ", type_cname(d));
        gen_shared_handle_of(g, o, sm);
        sb_put(o, ";\n");
        g->indent++;
        stmt whole = *s;
        whole.target = left;
        gen_shared_assign_direct(g, o, &whole, d);
        g->indent--;
        line(g, o, "}");
        return;
    }
    stored_places places = {0};
    indent(g, o);
    sb_put(o, "{ ");
    stored_place(g, o, s->target, &places);
    sb_put(o, "\n");
    if (left != s->target) { // Read before, as the caller found it
        s->target->hoisted = left->hoisted;
        s->target->kept = true;
    }
    g->indent++;
    const stmt *outer = g->bare;
    g->bare = s; // What it runs is in temporaries already
    gen_stmt(g, s);
    g->bare = outer;
    g->indent--;
    line(g, o, "}");
    stored_place_done(&places);
}

static bool shared_can_free_now(const decl *code, const stmt *s, const decl *d)
{
    if (!code || !s || !d || !d->is_shared || d->shared_index < 0) return false;
    if (decl_needs_own(d) || d->can_cycle) return false;
    return s->shared_free_now;
}

// Emits a single direct shared-store assignment or helper call where the target handle is already in C variable `purr_sh`.
static void gen_shared_assign_direct(gen *g, sb *o, const stmt *s, const decl *d)
{
    if (s->kind == S_EXPR) {
        indent(g, o);
        gen_expr(g, o, s->value);
        sb_put(o, ";\n");
        return;
    }
    const type ft = s->target->field->type;
    const char *name = type_cname(d);
    const char *fn = field_cname(s->target->field);
    expr cur = *s->target;
    indent(g, o);
    if (s->op != T_ASSIGN && !type_needs_own(ft)) {
        sb_printf(o, "{ %s *purr_sp = purr_smut_%s_%s(", c_type(ft), name, fn);
        gen_store_ptr(g, o, d->shared_index);
        sb_put(o, ", purr_sh); if (purr_sp) *purr_sp = ");
        if (!cur.kept) cur.hoisted = "(*purr_sp)";
        gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, s->operator_decl);
        sb_put(o, "; }\n");
        return;
    }
    if (s->op != T_ASSIGN) {
        sb_printf(o, "{ const %s purr_scur = purr_sget_%s_%s(", ft.kind == TY_STRING ? "purr_str" : c_type(ft), name, fn);
        gen_store_ptr(g, o, d->shared_index);
        sb_put(o, ", purr_sh); ");
        if (!cur.kept) cur.hoisted = "purr_scur";
    }
    sb_printf(o, "purr_sset_%s_%s(", name, fn);
    gen_store_ptr(g, o, d->shared_index);
    sb_put(o, ", purr_sh, ");
    if (s->op == T_ASSIGN) gen_value_of(g, o, s->value, ft);
    else gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, s->operator_decl);
    sb_put(o, s->op == T_ASSIGN ? ");\n" : "); }\n");
}

// Entry struct definitions for a `gathers_shared_store` system.
static void gen_shared_gather_types(gen *g, const decl *sys)
{
    if (!sys || !sys->gathers_shared_store || !sys->shared_gather) return;
    sb *o = &g->c;
    const char *sname = decl_cname(sys);
    const shared_gather_plan *plan = sys->shared_gather;
    for (int i = 0; i < plan->groups.count; i++) {
        const shared_gather_group *grp = &plan->groups.items[i];
        sb_printf(o, "typedef struct purr_sg_%s_%d {\n    %s h;\n", sname, grp->tag, type_cname(grp->store_decl));
        for (int k = 0; k < grp->caps.count; k++) {
            sb_printf(o, "    %s c%d;\n", c_type(grp->caps.items[k].value->type), k);
        }
        sb_printf(o, "} purr_sg_%s_%d;\n", sname, grp->tag);
    }
    sb_put(o, "\n");
}

// Checks if `s` belongs to `sys->shared_gather`: returns true if `s` was handled (emitted or skipped as non-first).
static bool gen_shared_gather_stmt(gen *g, const stmt *s)
{
    if (!g->code || !g->code->gathers_shared_store || !g->code->shared_gather || g->shared_replay) return false;
    const shared_gather_plan *plan = g->code->shared_gather;
    const shared_gather_group *grp = NULL;
    int pos = -1;
    for (int i = 0; i < plan->groups.count; i++) {
        const shared_gather_group *cand = &plan->groups.items[i];
        for (int k = 0; k < cand->stmts.count; k++) {
            if (cand->stmts.items[k] == s) { grp = cand; pos = k; break; }
        }
        if (grp) break;
    }
    if (!grp) return false;
    if (pos > 0) return true; // Already emitted as part of the coalesced group at pos == 0

    sb *o = &g->c;
    const char *sname = decl_cname(g->code);
    const char *tname = type_cname(grp->store_decl);
    line_directive(g, s->at);
    indent(g, o);
    sb_printf(o, "{ const %s purr_sh = ", tname);
    gen_expr(g, o, grp->handle);
    sb_put(o, ";\n");
    g->indent++;
    indent(g, o);
    sb_put(o, "if (__builtin_expect(purr_log != NULL, 0)) {\n");
    g->indent++;
    indent(g, o);
    sb_put(o, "if (purr_sh.id) {\n");
    g->indent++;
    indent(g, o);
    sb_printf(o, "const purr_sg_%s_%d purr_ge = {purr_sh", sname, grp->tag);
    for (int k = 0; k < grp->caps.count; k++) {
        sb_put(o, ", ");
        gen_expr(g, o, grp->caps.items[k].value);
    }
    sb_put(o, "};\n");
    indent(g, o);
    sb_printf(o, "purr_gather_push_to(purr_log, %du, &purr_ge, (uint32_t)sizeof purr_ge, purr_store_gather_share(purr_sh.id));\n",
              grp->tag);
    g->indent--;
    indent(g, o);
    sb_put(o, "}\n");
    g->indent--;
    indent(g, o);
    sb_put(o, "} else if (purr_sh.id) {\n");
    g->indent++;
    g->shared_inline_handle = grp->handle;
    for (int k = 0; k < grp->stmts.count; k++) {
        gen_shared_assign_direct(g, o, grp->stmts.items[k], grp->store_decl);
    }
    g->shared_inline_handle = NULL;
    g->indent--;
    indent(g, o);
    sb_put(o, "}\n");
    g->indent--;
    indent(g, o);
    sb_put(o, "}\n");
    return true;
}

// Emits `purr_replay_some_<Sys>`, `purr_replay_share_<Sys>`, and `purr_replay_<Sys>` for a `gathers_shared_store` system.
static void gen_shared_gather_replay_fn(gen *g, const decl *sys)
{
    if (!sys || !sys->gathers_shared_store || !sys->shared_gather) return;
    sb *o = &g->c;
    const char *name = decl_cname(sys);
    const shared_gather_plan *plan = sys->shared_gather;
    sb_printf(o, "// system " STR_FMT ": sharded replay of shared-object field writes in entity order\n", STR_ARG(sys->qualified));
    sb_printf(o, "static void purr_replay_some_%s(purr_world *purr_w, const purr_gather *const purr_gs, const uint32_t purr_gn,\n"
                 "                                const uint32_t purr_gto)\n{\n", name);
    g->indent = 1;
    names_start(g);
    g->routine = NULL;
    g->code = sys;
    g->has_scene = false;
    line(g, o, "purr_stores_use(purr_w->purr_stores);");
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->type.kind != TY_SINGLETON || p->mode != PARAM_READ || p->type.decl->is_local) continue;
        line(g, o, "const %s *restrict %s = &purr_w->%s;", c_type(p->type), local_cname(g, p->name),
             singleton_place(g, sys, p));
        line(g, o, "(void)%s;", local_cname(g, p->name));
    }
    line(g, o, "for (uint32_t purr_gt = 0; purr_gt < purr_gn; purr_gt++) {");
    g->indent++;
    line(g, o, "purr_gather_walk purr_gk = purr_gather_begin(&purr_gs[purr_gt], purr_gto);");
    line(g, o, "for (const uint8_t *purr_gat; (purr_gat = purr_gather_next(&purr_gk));) {");
    g->indent++;
    line(g, o, "uint32_t purr_gtag;");
    line(g, o, "memcpy(&purr_gtag, purr_gat, sizeof purr_gtag);");
    line(g, o, "const uint8_t *const purr_gv = purr_gat + 8u;");
    line(g, o, "switch (purr_gtag) {");
    for (int i = 0; i < plan->groups.count; i++) {
        const shared_gather_group *grp = &plan->groups.items[i];
        line(g, o, "case %du: {", grp->tag);
        g->indent++;
        line(g, o, "purr_sg_%s_%d purr_ge;", name, grp->tag);
        line(g, o, "memcpy(&purr_ge, purr_gv, sizeof purr_ge);");
        line(g, o, "const %s purr_sh = purr_ge.h;", type_cname(grp->store_decl));
        g->shared_replay = grp;
        for (int k = 0; k < grp->stmts.count; k++) {
            gen_shared_assign_direct(g, o, grp->stmts.items[k], grp->store_decl);
        }
        g->shared_replay = NULL;
        line(g, o, "break;");
        g->indent--;
        line(g, o, "}");
    }
    line(g, o, "default: break;");
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
    g->indent--;
    line(g, o, "}");
    g->indent = 0;
    sb_put(o, "}\n\n");
    g->code = NULL;
    sb_printf(o, "static void purr_replay_share_%s(void *purr_context, const uint32_t purr_task)\n{\n"
                 "    const purr_gather_run *const purr_run = purr_context;\n"
                 "    purr_replay_some_%s(purr_run->world, purr_run->logs, purr_run->tasks, purr_run->share[purr_task]);\n}\n\n",
              name, name);
    sb_printf(o, "static void purr_replay_%s(purr_world *purr_w)\n{\n"
                 "    purr_gather_run purr_run;\n"
                 "    purr_run.world = purr_w;\n"
                 "    purr_run.logs = purr_gathered(&purr_run.tasks);\n"
                 "    if (purr_gather_shared(&purr_run, 40u)) purr_parallel_for(purr_run.count, purr_replay_share_%s, &purr_run, purr_run.cost);\n"
                 "    else purr_replay_some_%s(purr_w, purr_run.logs, purr_run.tasks, PURR_GATHER_ALL);\n}\n\n",
              name, name, name);
}

// Entry struct definitions for a `gathers_shared_alloc` system.
static void gen_shared_alloc_gather_types(gen *g, const decl *sys)
{
    if (!sys || !sys->gathers_shared_alloc) return;
    sb *o = &g->c;
    const char *name = decl_cname(sys);
    sb_printf(o, "typedef struct purr_sa_%s_asg { uint32_t old_id, new_id; } purr_sa_%s_asg;\n", name, name);
    for (int s = 0; s < g->prog->shared_structs.count; s++) {
        if (!mask_has(sys->shared_allocs, s)) continue;
        const char *sn = type_cname(g->prog->shared_structs.items[s]);
        sb_printf(o, "typedef struct purr_sa_%s_new_%d { %s *dst; uint32_t old_id; purr_shared_data_%s data; } purr_sa_%s_new_%d;\n",
                  name, s, sn, sn, name, s);
    }
    sb_put(o, "\n");
}

// Sequential entity-order replay for a `gathers_shared_alloc` system: executes all deferred
// retains, releases, immediate frees, and allocations in exact 1T entity order.
static void gen_shared_alloc_replay_fn(gen *g, const decl *sys)
{
    if (!sys || !sys->gathers_shared_alloc) return;
    sb *o = &g->c;
    const char *name = decl_cname(sys);
    sb_printf(o, "// system " STR_FMT ": deterministic entity-order replay of shared-object allocs and refcounts\n",
              STR_ARG(sys->qualified));
    sb_printf(o, "static void purr_replay_%s(purr_world *purr_w)\n{\n"
                 "    uint32_t purr_gn = 0u;\n"
                 "    const purr_gather *const purr_gs = purr_gathered(&purr_gn);\n"
                 "    purr_stores_use(purr_w->purr_stores);\n"
                 "    for (uint32_t purr_gt = 0; purr_gt < purr_gn; purr_gt++) {\n"
                 "        purr_gather_walk purr_gk = purr_gather_begin(&purr_gs[purr_gt], PURR_GATHER_ALL);\n"
                 "        for (const uint8_t *purr_gat; (purr_gat = purr_gather_next(&purr_gk));) {\n"
                 "            uint32_t purr_gtag;\n"
                 "            memcpy(&purr_gtag, purr_gat, sizeof purr_gtag);\n"
                 "            const uint8_t *const purr_gv = purr_gat + 8u;\n"
                 "            switch (purr_gtag) {\n",
              name);
    for (int s = 0; s < g->prog->shared_structs.count; s++) {
        const decl *sd = g->prog->shared_structs.items[s];
        const char *sn = type_cname(sd);
        if (mask_has(sys->shared_rcs, s) && !decl_needs_own(sd) && !sd->can_cycle) {
            sb_printf(o, "            case %du: {\n"
                         "                purr_sa_%s_asg purr_e; memcpy(&purr_e, purr_gv, sizeof purr_e);\n"
                         "                if (purr_e.new_id) purr_store_retain(&purr_w->purr_stores[%du], &purr_store_desc_%s, purr_e.new_id);\n"
                         "                if (purr_e.old_id) purr_store_release(&purr_w->purr_stores[%du], &purr_store_desc_%s, purr_e.old_id);\n"
                         "                break;\n            }\n",
                      1 + s * 4 + 0, name, s, sn, s, sn);
            sb_printf(o, "            case %du: {\n"
                         "                purr_sa_%s_asg purr_e; memcpy(&purr_e, purr_gv, sizeof purr_e);\n"
                         "                if (purr_e.new_id) purr_store_retain(&purr_w->purr_stores[%du], &purr_store_desc_%s, purr_e.new_id);\n"
                         "                if (purr_e.old_id) purr_store_release_now(&purr_w->purr_stores[%du], &purr_store_desc_%s, purr_e.old_id);\n"
                         "                break;\n            }\n",
                      1 + s * 4 + 1, name, s, sn, s, sn);
        }
        if (mask_has(sys->shared_allocs, s) && !decl_needs_own(sd) && !sd->can_cycle) {
            sb_printf(o, "            case %du: {\n"
                         "                purr_sa_%s_new_%d purr_e; memcpy(&purr_e, purr_gv, sizeof purr_e);\n"
                         "                const %s purr_ns = purr_snew_owned_%s(&purr_w->purr_stores[%du], purr_e.data);\n"
                         "                purr_e.dst->id = purr_ns.id;\n"
                         "                if (purr_e.old_id) purr_store_release(&purr_w->purr_stores[%du], &purr_store_desc_%s, purr_e.old_id);\n"
                         "                break;\n            }\n",
                      1 + s * 4 + 2, name, s, sn, sn, s, s, sn);
            sb_printf(o, "            case %du: {\n"
                         "                purr_sa_%s_new_%d purr_e; memcpy(&purr_e, purr_gv, sizeof purr_e);\n"
                         "                const %s purr_ns = purr_snew_owned_%s(&purr_w->purr_stores[%du], purr_e.data);\n"
                         "                purr_e.dst->id = purr_ns.id;\n"
                         "                if (purr_e.old_id) purr_store_release_now(&purr_w->purr_stores[%du], &purr_store_desc_%s, purr_e.old_id);\n"
                         "                break;\n            }\n",
                      1 + s * 4 + 3, name, s, sn, sn, s, s, sn);
        }
    }
    sb_put(o, "            default: break;\n"
              "            }\n"
              "        }\n"
              "    }\n"
              "}\n\n");
}
