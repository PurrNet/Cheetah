// Code generation for `shared struct` stores (purr/store.h).
// Zero effect on programs that declare no `shared struct` (prog->uses_shared == false).

// Emits a pointer to shared store `sidx`: works in systems/handlers (`purr_w`) AND functions/methods (`purr_stores`).
static void gen_store_ptr(const gen *g, sb *o, const int sidx)
{
    if (g->routine && !g->task) sb_printf(o, "&purr_stores[%du]", sidx);
    else sb_printf(o, "&purr_w->purr_stores[%du]", sidx);
}

// Compute byte offset of field `fi` inside `d` (matching gen_fields / decl_layout_padded).
static int shared_field_offset(const decl *d, const int fi)
{
    const int *pad = field_padding(d);
    int off = 0;
    for (int i = 0; i <= fi; i++) {
        off += pad[i];
        if (i < fi) off += type_layout(d->fields.items[i].type).size;
    }
    return off;
}

static bool shared_is_scalar4(const type t)
{
    return t.kind == TY_INT || t.kind == TY_FLOAT || t.kind == TY_CHAR || t.kind == TY_PLAYER
        || (t.kind == TY_ENUM && (t.decl->width != 1 && t.decl->width != 2))
        || (t.kind == TY_STRUCT && t.decl && t.decl->is_shared);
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
        const int sz = decl_layout(d).size;
        const int w = comp_width(d);
        const int cols = sz / w;
        sb_printf(o, "static const uint32_t purr_store_sizes_%s[%d] = {", name, cols);
        for (int k = 0; k < cols; k++) sb_printf(o, "%s%du", k ? ", " : "", w);
        sb_printf(o, "};\nstatic const purr_store_desc purr_store_desc_%s = {%du, purr_store_sizes_%s, %du};\n\n",
                  name, cols, name, cols + 2);

        sb_printf(o, "PURR_INLINE_HELPER void purr_own_%s(%s *v, const uint32_t where)\n{\n"
                     "    if (where != PURR_IN_SCRATCH && v->id) purr_store_retain(purr_store_active(%du), &purr_store_desc_%s, v->id);\n}\n\n",
                  name, name, s, name);
        sb_printf(o, "PURR_INLINE_HELPER void purr_release_%s(%s *v, const uint32_t where)\n{\n"
                     "    if (where != PURR_IN_SCRATCH && v->id) purr_store_release(purr_store_active(%du), &purr_store_desc_%s, v->id);\n}\n\n",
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

// Emitted AFTER purr_own_*/purr_list*_own/etc. so nested lists/structs in shared structs can use them.
static void gen_shared_store_accessors(gen *g)
{
    const program *prog = g->prog;
    if (!prog->uses_shared) return;
    sb *o = &g->c;

    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        const char *name = type_cname(d);
        const int sz = decl_layout(d).size;
        const int w = comp_width(d);
        const int cols = sz / w;

        // Per-field getters, mutable pointers (for 4-byte plain scalars), and setters.
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            const char *fn = field_cname(f);
            const type ft = f->type;
            const char *ct = ft.kind == TY_STRING ? "purr_text" : c_type(ft);
            const char *vt = ft.kind == TY_STRING ? "purr_str" : c_type(ft);
            const int off = shared_field_offset(d, fi);
            const int fsz = type_layout(ft).size;
            const int fl = off / w;
            const int nl = fsz / w;

            // Getter: purr_sget_<Type>_<field>(const purr_store *st, <Type> h)
            sb_printf(o, "PURR_INLINE_HELPER %s purr_sget_%s_%s(const purr_store *st, const %s h)\n{\n",
                      vt, name, fn, name);
            sb_put(o, "    const uint32_t idx = h.id - 1u;\n");
            if (ft.kind == TY_STRING) {
                sb_put(o, "    if (__builtin_expect(idx >= st->count, 0)) return PURR_STR_EMPTY;\n");
            } else {
                sb_printf(o, "    if (__builtin_expect(idx >= st->count, 0)) return (%s){0};\n", vt);
            }
            sb_put(o, "    const uint32_t c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n");
            if (w == 4 && nl == 1 && shared_is_scalar4(ft)) {
                sb_printf(o, "    return ((const %s *)(const void *)st->rcols[%du][c])[in];\n}\n\n", ct, fl);
            } else if (w == 4 && (ft.kind == TY_FLOAT2 || ft.kind == TY_FLOAT3 || ft.kind == TY_FLOAT4
                                  || ft.kind == TY_INT2 || ft.kind == TY_INT3 || ft.kind == TY_INT4)) {
                const int dim = type_dim(ft);
                const char *elem = type_is_float_based(ft) ? "float" : "int32_t";
                sb_printf(o, "    return (%s){", ct);
                for (int k = 0; k < dim; k++) {
                    sb_printf(o, "%s((const %s *)(const void *)st->rcols[%du][c])[in]", k ? ", " : "", elem, fl + k);
                }
                sb_put(o, "};\n}\n\n");
                sb_printf(o, "PURR_INLINE_HELPER %s purr_sget_at_%s_%s(const purr_store *st, const uint32_t c, const uint32_t in)\n{\n    return (%s){",
                          ct, name, fn, ct);
                for (int k = 0; k < dim; k++) {
                    sb_printf(o, "%s((const %s *)(const void *)st->rcols[%du][c])[in]", k ? ", " : "", elem, fl + k);
                }
                sb_put(o, "};\n}\n\n");
            } else {
                sb_printf(o, "    %s v;\n", ct);
                for (int k = 0; k < nl; k++) {
                    sb_printf(o, "    memcpy((uint8_t *)&v + %d, st->rcols[%du][c] + (size_t)in * %du, %du);\n",
                              k * w, fl + k, w, w);
                }
                if (ft.kind == TY_STRING) sb_put(o, "    return purr_text_view(v);\n}\n\n");
                else sb_put(o, "    return v;\n}\n\n");
            }

            // Fast mutable pointer for single-lane 4-byte plain non-shared scalars (int, float, enum, PlayerID)
            if (w == 4 && nl == 1 && shared_is_scalar4(ft) && !(ft.kind == TY_STRUCT && ft.decl && ft.decl->is_shared)) {
                sb_printf(o, "PURR_INLINE_HELPER %s *purr_smut_%s_%s(purr_store *st, const %s h)\n{\n"
                             "    const uint32_t idx = h.id - 1u;\n"
                             "    if (__builtin_expect(idx >= st->count, 0)) return NULL;\n"
                             "    const uint32_t c = idx >> PURR_STORE_SHIFT;\n"
                             "    uint8_t *base = st->wcols[%du][c];\n"
                             "    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                             "    return &((%s *)(void *)base)[idx & PURR_STORE_MASK];\n}\n\n",
                          ct, name, fn, name, fl, name, fl, ct);
            }

            // Raw bit-setter for owned/container fields mutated in-place via a temporary (no assign/release).
            if (type_needs_own(ft)) {
                sb_printf(o, "PURR_INLINE_HELPER void purr_sput_%s_%s(purr_store *st, const %s h, const %s v)\n{\n"
                             "    const uint32_t idx = h.id - 1u;\n"
                             "    if (__builtin_expect(idx >= st->count, 0)) return;\n"
                             "    const uint32_t c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                          name, fn, name, ct);
                for (int k = 0; k < nl; k++) {
                    sb_printf(o, "    { uint8_t *b = st->wcols[%du][c]; if (__builtin_expect(!b, 0)) b = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                                 "      memcpy(b + (size_t)in * %du, (const uint8_t *)&v + %d, %du); }\n",
                              fl + k, name, fl + k, w, k * w, w);
                }
                sb_put(o, "}\n\n");
            }

            // Setter: purr_sset_<Type>_<field>(purr_store *st, <Type> h, <ValType> v)
            sb_printf(o, "PURR_INLINE_HELPER void purr_sset_%s_%s(purr_store *st, const %s h, const %s v)\n{\n",
                      name, fn, name, vt);
            sb_put(o, "    const uint32_t idx = h.id - 1u;\n"
                      "    if (__builtin_expect(idx >= st->count, 0)) return;\n"
                      "    const uint32_t c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n");
            if (w == 4 && nl == 1 && ft.kind == TY_STRUCT && ft.decl && ft.decl->is_shared) {
                sb_printf(o, "    uint8_t *base = st->wcols[%du][c];\n"
                             "    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                             "    purr_assign_%s(&((%s *)(void *)base)[in], v, PURR_IN_MATCH);\n}\n\n",
                          fl, name, fl, type_cname(ft.decl), ct);
            } else if (type_needs_own(ft)) {
                sb_printf(o, "    %s cur;\n", ct);
                for (int k = 0; k < nl; k++) {
                    sb_printf(o, "    memcpy((uint8_t *)&cur + %d, st->rcols[%du][c] + (size_t)in * %du, %du);\n",
                              k * w, fl + k, w, w);
                }
                if (ft.kind == TY_STRING) sb_put(o, "    purr_text_set(&cur, v, PURR_IN_MATCH);\n");
                else if (ft.kind == TY_LIST) sb_printf(o, "    purr_list%d_assign(&cur, v, PURR_IN_MATCH);\n", ft.decl->index);
                else if (ft.kind == TY_MAP || ft.kind == TY_SET) sb_printf(o, "    purr_map%d_assign(&cur, v, PURR_IN_MATCH);\n", ft.decl->index);
                else if (ft.kind == TY_ARRAY) sb_printf(o, "    purr_array%d_assign(&cur, v, PURR_IN_MATCH);\n", ft.decl->index);
                else if (ft.kind == TY_STRUCT) sb_printf(o, "    purr_assign_%s(&cur, v, PURR_IN_MATCH);\n", type_cname(ft.decl));
                else sb_put(o, "    cur = v;\n");
                for (int k = 0; k < nl; k++) {
                    sb_printf(o, "    { uint8_t *b = st->wcols[%du][c]; if (__builtin_expect(!b, 0)) b = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                                 "      memcpy(b + (size_t)in * %du, (const uint8_t *)&cur + %d, %du); }\n",
                              fl + k, name, fl + k, w, k * w, w);
                }
                sb_put(o, "}\n\n");
            } else if (w == 4 && nl == 1 && shared_is_scalar4(ft)) {
                sb_printf(o, "    uint8_t *base = st->wcols[%du][c];\n"
                             "    if (__builtin_expect(!base, 0)) base = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                             "    ((%s *)(void *)base)[in] = v;\n}\n\n",
                          fl, name, fl, ct);
            } else if (w == 4 && (ft.kind == TY_FLOAT2 || ft.kind == TY_FLOAT3 || ft.kind == TY_FLOAT4
                                  || ft.kind == TY_INT2 || ft.kind == TY_INT3 || ft.kind == TY_INT4)) {
                const int dim = type_dim(ft);
                const char *elem = type_is_float_based(ft) ? "float" : "int32_t";
                static const char *const comps[4] = {"x", "y", "z", "w"};
                for (int k = 0; k < dim; k++) {
                    sb_printf(o, "    { uint8_t *b = st->wcols[%du][c]; if (__builtin_expect(!b, 0)) b = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                                 "      ((%s *)(void *)b)[in] = v.%s; }\n",
                              fl + k, name, fl + k, elem, comps[k]);
                }
                sb_put(o, "}\n\n");
            } else {
                for (int k = 0; k < nl; k++) {
                    sb_printf(o, "    { uint8_t *b = st->wcols[%du][c]; if (__builtin_expect(!b, 0)) b = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                                 "      memcpy(b + (size_t)in * %du, (const uint8_t *)&v + %d, %du); }\n",
                              fl + k, name, fl + k, w, k * w, w);
                }
                sb_put(o, "}\n\n");
            }
        }

        // Constructor: purr_snew_<Type>(purr_store *st, purr_shared_data_<Type> init)
        sb_printf(o, "PURR_INLINE_HELPER %s purr_snew_%s(purr_store *st, purr_shared_data_%s init)\n{\n"
                     "    const uint32_t id = purr_store_alloc(st, &purr_store_desc_%s);\n"
                     "    const uint32_t idx = id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                  name, name, name, name);
        // Own any shared/heap fields inside `init` before storing into the store.
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            const type ft = f->type;
            if (!type_needs_own(ft)) continue;
            const char *fn = field_cname(f);
            if (ft.kind == TY_STRING) sb_printf(o, "    purr_text_own(&init.%s, PURR_IN_MATCH);\n", fn);
            else if (ft.kind == TY_LIST) sb_printf(o, "    purr_list%d_own(&init.%s, PURR_IN_MATCH);\n", ft.decl->index, fn);
            else if (ft.kind == TY_MAP || ft.kind == TY_SET) sb_printf(o, "    purr_map%d_own(&init.%s, PURR_IN_MATCH);\n", ft.decl->index, fn);
            else if (ft.kind == TY_ARRAY) sb_printf(o, "    purr_array%d_own(&init.%s, PURR_IN_MATCH);\n", ft.decl->index, fn);
            else if (ft.kind == TY_STRUCT) sb_printf(o, "    purr_own_%s(&init.%s, PURR_IN_MATCH);\n", type_cname(ft.decl), fn);
        }
        for (int k = 0; k < cols; k++) {
            sb_printf(o, "    { uint8_t *b = st->wcols[%du][c]; if (__builtin_expect(!b, 0)) b = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                         "      memcpy(b + (size_t)in * %du, (const uint8_t *)&init + %d, %du); }\n",
                      k, name, k, w, k * w, w);
        }
        sb_printf(o, "    return (%s){id};\n}\n\n", name);

        if (!decl_needs_own(d)) {
            sb_printf(o, "PURR_INLINE_HELPER %s purr_snew_owned_%s(purr_store *st, purr_shared_data_%s init)\n{\n"
                         "    const uint32_t id = purr_store_alloc_owned(st, &purr_store_desc_%s);\n"
                         "    const uint32_t idx = id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                      name, name, name, name);
            for (int k = 0; k < cols; k++) {
                sb_printf(o, "    { uint8_t *b = st->wcols[%du][c]; if (__builtin_expect(!b, 0)) b = purr_store_own_col(st, &purr_store_desc_%s, %du, c);\n"
                             "      memcpy(b + (size_t)in * %du, (const uint8_t *)&init + %d, %du); }\n",
                          k, name, k, w, k * w, w);
            }
            sb_printf(o, "    return (%s){id};\n}\n\n", name);
        }

        // Field dropper for reclaim (only if `d` owns any shared/heap fields).
        if (decl_needs_own(d)) {
            sb_printf(o, "static void purr_sdrop_%s(void *ctx, const uint32_t id)\n{\n"
                         "    purr_world *purr_w = ctx;\n"
                         "    const purr_store *st = &purr_w->purr_stores[%du];\n"
                         "    const uint32_t idx = id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                      name, s);
            for (int fi = 0; fi < d->fields.count; fi++) {
                const field *f = &d->fields.items[fi];
                const type ft = f->type;
                if (!type_needs_own(ft)) continue;
                const char *ct = ft.kind == TY_STRING ? "purr_text" : c_type(ft);
                const int off = shared_field_offset(d, fi);
                const int fsz = type_layout(ft).size;
                const int fl = off / w;
                const int nl = fsz / w;
                sb_printf(o, "    { %s v;\n", ct);
                for (int k = 0; k < nl; k++) {
                    sb_printf(o, "      memcpy((uint8_t *)&v + %d, st->rcols[%du][c] + (size_t)in * %du, %du);\n",
                              k * w, fl + k, w, w);
                }
                if (ft.kind == TY_STRING) sb_put(o, "      purr_text_release(&v, PURR_IN_MATCH);\n");
                else if (ft.kind == TY_LIST) sb_printf(o, "      purr_list%d_release(&v, PURR_IN_MATCH);\n", ft.decl->index);
                else if (ft.kind == TY_MAP || ft.kind == TY_SET) sb_printf(o, "      purr_map%d_release(&v, PURR_IN_MATCH);\n", ft.decl->index);
                else if (ft.kind == TY_ARRAY) sb_printf(o, "      purr_array%d_release(&v, PURR_IN_MATCH);\n", ft.decl->index);
                else if (ft.kind == TY_STRUCT) sb_printf(o, "      purr_release_%s(&v, PURR_IN_MATCH);\n", type_cname(ft.decl));
                sb_put(o, "    }\n");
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
                const char *ct = c_type(ft);
                const int off = shared_field_offset(d, fi);
                const int fsz = type_layout(ft).size;
                const int fl = off / w;
                const int nl = fsz / w;
                if (w == 4 && nl == 1 && ft.kind == TY_STRUCT && ft.decl && ft.decl->is_shared) {
                    sb_printf(o, "    { const uint32_t purr_cid = ((const uint32_t *)(const void *)st->rcols[%du][c])[in];\n"
                                 "      if (purr_cid) edge(cc, %du, purr_cid); }\n",
                              fl, ft.decl->shared_index);
                } else {
                    sb_printf(o, "    { %s v;\n", ct);
                    for (int k = 0; k < nl; k++) {
                        sb_printf(o, "      memcpy((uint8_t *)&v + %d, st->rcols[%du][c] + (size_t)in * %du, %du);\n",
                                  k * w, fl + k, w, w);
                    }
                    gen_visit_scc_type(o, ft, "v", d->cycle_scc, "      ", 0);
                    sb_put(o, "    }\n");
                }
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
            if (decl_needs_own(d)) sb_printf(&drop_fn, "purr_sdrop_%s", name);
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
        if (decl_needs_own(d)) sb_printf(&drop_fn, "purr_sdrop_%s", name);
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
        const int w = comp_width(d);
        sb_printf(o, "    { const purr_store *st = &w->purr_stores[%du];\n"
                     "      for (uint32_t purr_id = 1u; purr_id <= st->count; purr_id++) {\n"
                     "          if (!purr_store_is_alive(st, &purr_store_desc_%s, purr_id)) continue;\n"
                     "          const uint32_t idx = purr_id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                  s, name);
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            if (!type_has_shared(f->type)) continue;
            const char *ct = c_type(f->type);
            const int off = shared_field_offset(d, fi);
            const int fsz = type_layout(f->type).size;
            const int fl = off / w;
            const int nl = fsz / w;
            sb_printf(o, "          { %s purr_v;\n", ct);
            for (int k = 0; k < nl; k++) {
                sb_printf(o, "            memcpy((uint8_t *)&purr_v + %d, st->rcols[%du][c] + (size_t)in * %du, %du);\n",
                          k * w, fl + k, w, w);
            }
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
        const int w = comp_width(d);
        sb_printf(o, "    { const purr_store *st = &w->purr_stores[%du];\n"
                     "      for (uint32_t purr_id = 1u; purr_id <= st->count && in->ok; purr_id++) {\n"
                     "          if (!purr_store_is_alive(st, &purr_store_desc_%s, purr_id)) continue;\n"
                     "          const uint32_t idx = purr_id - 1u, c = idx >> PURR_STORE_SHIFT, in_row = idx & PURR_STORE_MASK;\n",
                  s, name);
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            if (!type_has_text(f->type)) continue;
            const char *ct = f->type.kind == TY_STRING ? "purr_text" : c_type(f->type);
            const int off = shared_field_offset(d, fi);
            const int fsz = type_layout(f->type).size;
            const int fl = off / w;
            const int nl = fsz / w;
            sb step = {0};
            if (!gen_intake_value(&step, g, f->type, "&purr_iv", "PURR_IN_MATCH")) continue;
            sb_printf(o, "          { %s purr_iv;\n", ct);
            for (int k = 0; k < nl; k++) {
                sb_printf(o, "            memcpy((uint8_t *)&purr_iv + %d, st->rcols[%du][c] + (size_t)in_row * %du, %du);\n",
                          k * w, fl + k, w, w);
            }
            sb_printf(o, "            %s\n          }\n", step.data);
        }
        sb_put(o, "      }\n    }\n");
    }
}

static void gen_shared_handle_of(gen *g, sb *o, const expr *sm)
{
    if (sm->kind == E_NAME && sm->bind == BIND_FIELD && g->routine && g->routine->owner && g->routine->owner->is_shared) {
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

// The field of an object in a store that the place `e` is in or is, whose columns have no address: NULL for other places
static expr *stored_field_of(const gen *g, const expr *e)
{
    for (; e->kind == E_MEMBER || e->kind == E_INDEX; e = e->object) {
        if (e->hoisted) return NULL;
        if (e->kind == E_MEMBER && e->field && e->object->type.kind == TY_STRUCT && e->object->type.decl->is_shared) return (expr *)(uintptr_t)e;
    }
    const decl *owner = g->routine ? g->routine->owner : NULL;
    return e->kind == E_NAME && !e->hoisted && e->bind == BIND_FIELD && owner && owner->is_shared ? (expr *)(uintptr_t)e : NULL;
}

// What the call `e` changes of objects in a store: handed to it as a copy, which goes back once it has run. The checker
// lets it reach the same field no other way. Whether there was any; gen_stored_args_back ends it
static bool gen_stored_args(gen *g, sb *o, const expr *e, stored_args *out)
{
    const decl *m = e->method;
    if (!g->prog->uses_shared) return false;
    for (int i = -1; i < e->args.count && i < m->params.count; i++) {
        const expr *place = i >= 0 ? e->args.items[i] : e->kind == E_METHOD && m->owner && !m->owner->is_shared && m->is_mut_method ? e->object : NULL;
        if (!place || (i >= 0 && m->params.items[i].mode != PARAM_MUT && !m->params.items[i].is_out)) continue;
        expr *sm = stored_field_of(g, place);
        if (!sm) continue;
        stored_arg one = {.member = sm};
        for (int k = 0; k < out->count && !one.value; k++) { // Two parts of one field: the same copy
            if (shared_cg_expr_equal(out->items[k].member, sm)) one = (stored_arg){sm, out->items[k].object, out->items[k].value, true};
        }
        if (!one.value) {
            if (!out->count) sb_put(o, "__extension__({ ");
            const decl *d = sm->kind == E_NAME ? g->routine->owner : sm->object->type.decl;
            const char *object = made_up(g, "sh"), *value = made_up(g, "sv");
            sb_printf(o, "const %s %s = ", type_cname(d), object);
            gen_shared_handle_of(g, o, sm);
            sb_printf(o, "; %s %s = purr_sget_%s_%s(", sm->field->type.kind == TY_STRING ? "purr_str" : c_type(sm->field->type), value,
                      type_cname(d), field_cname(sm->field));
            gen_store_ptr(g, o, d->shared_index);
            sb_printf(o, ", %s); ", object);
            one.object = object;
            one.value = value;
        }
        vec_push(*out, one);
    }
    for (int i = 0; i < out->count; i++) out->items[i].member->hoisted = out->items[i].value;
    if (out->count && e->type.kind != TY_VOID) sb_put(o, "__auto_type purr_sr = ");
    return out->count > 0;
}

static void gen_stored_args_back(gen *g, sb *o, const expr *e, const stored_args *of)
{
    sb_put(o, "; ");
    for (int i = 0; i < of->count; i++) {
        const stored_arg *a = &of->items[i];
        a->member->hoisted = NULL;
        if (a->again) continue;
        const decl *d = a->member->kind == E_NAME ? g->routine->owner : a->member->object->type.decl;
        const type ft = a->member->field->type;
        sb_printf(o, "purr_s%s_%s_%s(", type_needs_own(ft) && ft.kind != TY_STRING ? "put" : "set", type_cname(d), field_cname(a->member->field));
        gen_store_ptr(g, o, d->shared_index);
        sb_printf(o, ", %s, %s); ", a->object, a->value);
    }
    sb_put(o, e->type.kind != TY_VOID ? "purr_sr; })" : "})");
}

// Emits an assignment whose target traverses a `shared struct` field (e.g. `s.count += 1`, `m.at += m.speed * 0.016`).
static void gen_shared_assign(gen *g, sb *o, const stmt *s, expr *left, const expr *sm_const)
{
    expr *sm = (expr *)(uintptr_t)sm_const;
    const bool self_field = sm->kind == E_NAME && sm->bind == BIND_FIELD && g->routine && g->routine->owner && g->routine->owner->is_shared;
    const decl *d = self_field ? g->routine->owner : sm->object->type.decl;
    const field *f = sm->field;
    const char *name = type_cname(d);
    const char *fn = field_cname(f);
    const int sidx = d->shared_index;
    const int w = comp_width(d);
    const type ft = f->type;
    const bool scalar4 = w == 4 && type_layout(ft).size == 4 && shared_is_scalar4(ft)
                      && !(ft.kind == TY_STRUCT && ft.decl && ft.decl->is_shared);

    indent(g, o);
    sb_printf(o, "{ const %s purr_sh = ", name);
    gen_shared_handle_of(g, o, sm);
    sb_put(o, "; ");

    if (s->target == sm) {
        if (s->op == T_ASSIGN) {
            sb_printf(o, "purr_sset_%s_%s(", name, fn);
            gen_store_ptr(g, o, sidx);
            sb_put(o, ", purr_sh, ");
            gen_as(g, o, s->value, ft);
            sb_put(o, "); }\n");
            return;
        }
        if (scalar4) {
            const char *ct = c_type(ft);
            sb_printf(o, "%s *purr_sp = purr_smut_%s_%s(", ct, name, fn);
            gen_store_ptr(g, o, sidx);
            sb_put(o, ", purr_sh); if (purr_sp) { *purr_sp = ");
            expr cur = *left;
            cur.hoisted = "(*purr_sp)";
            gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, s->operator_decl);
            sb_put(o, "; } }\n");
            return;
        }
        const char *vt = ft.kind == TY_STRING ? "purr_str" : c_type(ft);
        sb_printf(o, "const %s purr_scur = purr_sget_%s_%s(", vt, name, fn);
        gen_store_ptr(g, o, sidx);
        sb_printf(o, ", purr_sh); purr_sset_%s_%s(", name, fn);
        gen_store_ptr(g, o, sidx);
        sb_put(o, ", purr_sh, ");
        expr cur = *left;
        cur.hoisted = "purr_scur";
        gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, s->operator_decl);
        sb_put(o, "); }\n");
        return;
    }

    // Nested subfield or container element inside a shared struct field (e.g. `m.at.x = 1.0;` or `o.inner[i] = x;`).
    const char *ct = ft.kind == TY_STRING ? "purr_text" : c_type(ft);
    const bool use_put = type_needs_own(ft) && !(ft.kind == TY_STRUCT && ft.decl && ft.decl->is_shared);
    if (s->target->kind == E_INDEX && s->target->object == sm
        && (sm->type.kind == TY_LIST || sm->type.kind == TY_MAP)) {
        sb_printf(o, "if (purr_sh.id) { %s purr_sv = purr_sget_%s_%s(", ct, name, fn);
        gen_store_ptr(g, o, sidx);
        sb_put(o, ", purr_sh); ");
        if (sm->type.kind == TY_LIST) {
            sb_printf(o, "purr_list%d_set(&purr_sv, ", sm->type.decl->index);
        } else {
            sb_printf(o, "purr_map%d_set(&purr_sv, ", sm->type.decl->index);
        }
        gen_expr(g, o, s->target->lhs);
        sb_put(o, ", ");
        if (s->op == T_ASSIGN && type_has_list(s->target->type)) gen_value_of(g, o, s->value, s->target->type);
        else if (s->op == T_ASSIGN) gen_as(g, o, s->value, s->target->type);
        else {
            const char *prev_hoist = sm->hoisted;
            sm->hoisted = "purr_sv";
            gen_binary(g, o, compound_op(s->op), left, s->value, s->target->type, s->operator_decl);
            sm->hoisted = prev_hoist;
        }
        sb_printf(o, ", PURR_IN_MATCH); purr_sput_%s_%s(", name, fn);
        gen_store_ptr(g, o, sidx);
        sb_put(o, ", purr_sh, purr_sv); } }\n");
        return;
    }
    sb_printf(o, "if (purr_sh.id) { %s purr_sv = purr_sget_%s_%s(", ct, name, fn);
    gen_store_ptr(g, o, sidx);
    sb_put(o, ", purr_sh); ");
    const char *prev_hoist = sm->hoisted;
    sm->hoisted = "purr_sv";
    if (s->target->kind == E_INDEX && s->target->object == sm && sm->type.kind == TY_ARRAY && array_needs_own(sm->type.decl)) {
        sb_printf(o, "purr_array%d_put(&purr_sv, ", sm->type.decl->index);
        gen_expr(g, o, s->target->lhs);
        sb_put(o, ", ");
        if (s->op == T_ASSIGN) gen_as(g, o, s->value, s->target->type);
        else gen_binary(g, o, compound_op(s->op), s->target, s->value, s->target->type, s->operator_decl);
        sb_put(o, ", PURR_IN_MATCH)");
    } else {
        gen_expr(g, o, s->target);
        sb_put(o, " = ");
        if (s->op == T_ASSIGN) gen_as(g, o, s->value, s->target->type);
        else gen_binary(g, o, compound_op(s->op), s->target, s->value, s->target->type, s->operator_decl);
    }
    sm->hoisted = prev_hoist;
    sb_printf(o, "; purr_%s_%s_%s(", use_put ? "sput" : "sset", name, fn);
    gen_store_ptr(g, o, sidx);
    sb_put(o, ", purr_sh, purr_sv); } }\n");
}

// Emits a mutating CALL_LIST or CALL_MAP on a container stored inside a `shared struct` (e.g. `h.one.inner.Add(x)`).
static void gen_shared_container_method(gen *g, sb *o, const expr *e, const expr *sm_const, const bool is_map)
{
    expr *sm = (expr *)(uintptr_t)sm_const;
    const bool self_field = sm->kind == E_NAME && sm->bind == BIND_FIELD && g->routine && g->routine->owner && g->routine->owner->is_shared;
    const decl *d = self_field ? g->routine->owner : sm->object->type.decl;
    const field *f = sm->field;
    const char *name = type_cname(d);
    const char *fn = field_cname(f);
    const int sidx = d->shared_index;
    const type ft = f->type;
    const char *ct = ft.kind == TY_STRING ? "purr_text" : c_type(ft);
    const bool has_ret = e->type.kind != TY_VOID;
    const int k = e->type_decl->index;

    sb_printf(o, "({ const %s purr_sh = ", name);
    gen_shared_handle_of(g, o, sm);
    sb_put(o, "; ");
    if (has_ret) sb_printf(o, "%s purr_sr = (%s){0}; ", c_type(e->type), c_type(e->type));
    sb_printf(o, "if (purr_sh.id) { %s purr_sv = purr_sget_%s_%s(", ct, name, fn);
    gen_store_ptr(g, o, sidx);
    sb_put(o, ", purr_sh); ");
    if (has_ret) sb_put(o, "purr_sr = ");
    const char *prev_hoist = sm->hoisted;
    sm->hoisted = "purr_sv";
    if (!is_map) {
        char lower[32];
        snprintf(lower, sizeof lower, "%s", str_eq_c(e->name, "RemoveAt") ? "remove_at" : str_eq_c(e->name, "IndexOf") ? "index_of"
                                                                                                        : str_to_cstr(e->name));
        for (char *c = lower; *c; c++) *c = (char)(*c >= 'A' && *c <= 'Z' ? *c - 'A' + 'a' : *c);
        sb_printf(o, "purr_list%d_%s(&(", k, lower);
        gen_expr(g, o, e->object);
        sb_put(o, ")");
        const type element = list_elem(e->type_decl);
        for (int i = 0; i < e->args.count; i++) {
            sb_put(o, ", ");
            const bool is_element = i == e->args.count - 1 && !str_eq_c(e->name, "RemoveAt") && !str_eq_c(e->name, "Resize");
            if (is_element && type_has_list(element)) gen_value_of(g, o, e->args.items[i], element);
            else gen_as(g, o, e->args.items[i], is_element ? element : (type){TY_INT, NULL});
        }
        sb_put(o, ", PURR_IN_MATCH); ");
    } else {
        const char *lower = str_eq_c(e->name, "Add") ? "add" : str_eq_c(e->name, "Remove") ? "remove" : "clear";
        sb_printf(o, "purr_map%d_%s(&(", k, lower);
        gen_expr(g, o, e->object);
        sb_put(o, ")");
        for (int i = 0; i < e->args.count; i++) {
            sb_put(o, ", ");
            gen_as(g, o, e->args.items[i], e->type_decl->fields.items[0].type);
        }
        sb_put(o, ", PURR_IN_MATCH); ");
    }
    sm->hoisted = prev_hoist;
    sb_printf(o, "purr_sput_%s_%s(", name, fn);
    gen_store_ptr(g, o, sidx);
    sb_put(o, ", purr_sh, purr_sv); } ");
    if (has_ret) sb_put(o, "purr_sr; ");
    sb_put(o, "})");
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
    const field *f = s->target->field;
    const char *name = type_cname(d);
    const char *fn = field_cname(f);
    const int sidx = d->shared_index;
    const int w = comp_width(d);
    const type ft = f->type;
    const bool scalar4 = w == 4 && type_layout(ft).size == 4 && shared_is_scalar4(ft)
                      && !(ft.kind == TY_STRUCT && ft.decl && ft.decl->is_shared);

    indent(g, o);
    if (s->op == T_ASSIGN) {
        sb_printf(o, "purr_sset_%s_%s(", name, fn);
        gen_store_ptr(g, o, sidx);
        sb_put(o, ", purr_sh, ");
        gen_as(g, o, s->value, ft);
        sb_put(o, ");\n");
        return;
    }
    if (scalar4) {
        const char *ct = c_type(ft);
        sb_printf(o, "{ %s *purr_sp = purr_smut_%s_%s(", ct, name, fn);
        gen_store_ptr(g, o, sidx);
        sb_put(o, ", purr_sh); if (purr_sp) { *purr_sp = ");
        expr cur = *s->target;
        cur.hoisted = "(*purr_sp)";
        gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, s->operator_decl);
        sb_put(o, "; } }\n");
        return;
    }
    if (w == 4 && (ft.kind == TY_FLOAT2 || ft.kind == TY_FLOAT3 || ft.kind == TY_FLOAT4
                   || ft.kind == TY_INT2 || ft.kind == TY_INT3 || ft.kind == TY_INT4)) {
        const int dim = type_dim(ft);
        const char *ct = c_type(ft);
        const char *elem = type_is_float_based(ft) ? "float" : "int32_t";
        static const char *const comps[4] = {"x", "y", "z", "w"};
        const int fl = shared_field_offset(d, (int)(f - d->fields.items)) / w;
        sb_put(o, "{ purr_store *const purr_st = ");
        gen_store_ptr(g, o, sidx);
        sb_put(o, "; const uint32_t purr_idx = purr_sh.id - 1u; "
                  "if (__builtin_expect(purr_idx < purr_st->count, 1)) { "
                  "const uint32_t purr_c = purr_idx >> PURR_STORE_SHIFT, purr_in = purr_idx & PURR_STORE_MASK; ");
        for (int k = 0; k < dim; k++) {
            sb_printf(o, "uint8_t *purr_b%d = purr_st->wcols[%du][purr_c]; "
                         "if (__builtin_expect(!purr_b%d, 0)) purr_b%d = purr_store_own_col(purr_st, &purr_store_desc_%s, %du, purr_c); ",
                      k, fl + k, k, k, name, fl + k);
        }
        sb_printf(o, "const %s purr_scur = {", ct);
        for (int k = 0; k < dim; k++) {
            sb_printf(o, "%s((const %s *)(const void *)purr_b%d)[purr_in]", k ? ", " : "", elem, k);
        }
        sb_printf(o, "}; const %s purr_sres = ", ct);
        expr cur = *s->target;
        cur.hoisted = "purr_scur";
        const expr *prev_chk = g->shared_checked_handle;
        const decl *prev_d = g->shared_checked_decl;
        g->shared_checked_handle = s->target->object;
        g->shared_checked_decl = d;
        gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, s->operator_decl);
        g->shared_checked_handle = prev_chk;
        g->shared_checked_decl = prev_d;
        sb_put(o, "; ");
        for (int k = 0; k < dim; k++) {
            sb_printf(o, "((%s *)(void *)purr_b%d)[purr_in] = purr_sres.%s; ", elem, k, comps[k]);
        }
        sb_put(o, "} }\n");
        return;
    }
    const char *vt = ft.kind == TY_STRING ? "purr_str" : c_type(ft);
    sb_printf(o, "{ const %s purr_scur = purr_sget_%s_%s(", vt, name, fn);
    gen_store_ptr(g, o, sidx);
    sb_printf(o, ", purr_sh); purr_sset_%s_%s(", name, fn);
    gen_store_ptr(g, o, sidx);
    sb_put(o, ", purr_sh, ");
    expr cur = *s->target;
    cur.hoisted = "purr_scur";
    gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, s->operator_decl);
    sb_put(o, "); }\n");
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
