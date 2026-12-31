// No session, heap or thread-local state at a native entry. A second form of the
// checked body sees each host buffer as a flat view for the whole call. Ordinary
// calls in lowered code still use the normal routine and its normal list ABI.
static uint32_t native_id(const decl *d)
{
    uint32_t id = 2166136261u;
    for (const char *s = str_to_cstr(d->qualified); *s; s++) id = (id ^ (uint8_t)*s) * 16777619u;
    return id;
}

// Scalar kinds, or a hash of the field types and offsets in declaration order.
// A vector and a struct of the same lanes have the same representation.
static uint32_t native_shape(const type t)
{
    switch (t.kind) {
    case TY_BOOL: return 1;
    case TY_BYTE: return 2;
    case TY_INT: return 3;
    case TY_LONG: return 4;
    case TY_FLOAT: return 5;
    case TY_DOUBLE: return 6;
    case TY_ENUM: return type_layout(t).size == 1 ? 2 : type_layout(t).size == 2 ? 7 : 3;
    default: break;
    }
    const bool structure = t.kind == TY_STRUCT;
    const int count = structure ? t.decl->fields.count : t.kind == TY_QUATERNION || t.kind == TY_RECT || t.kind == TY_COLOR ? 4 : type_dim(t);
    const type lane = {type_is_double_based(t) ? TY_DOUBLE : t.kind >= TY_INT2 && t.kind <= TY_INT4 ? TY_INT : TY_FLOAT, NULL};
    uint32_t h = 2166136261u, offset = 0;
    for (int i = 0; i < count; i++) {
        const type f = structure ? t.decl->fields.items[i].type : lane;
        const layout l = type_layout(f);
        offset = (offset + l.align - 1) & ~(uint32_t)(l.align - 1);
        h = ((h ^ offset) * 16777619u ^ native_shape(f)) * 16777619u;
        offset += l.size;
    }
    return h;
}

static void gen_native_body(gen *g, const decl *d)
{
    sb *o = &g->c;
    code_start(g, d->at);
    sb_printf(o, "PURR_HELPER %s purr_direct_%s(const purr_native_arg *purr_args)\n{\n",
              d->result.kind == TY_VOID ? "void" : c_type(d->result), decl_cname(d));
    g->indent = 1;
    g->routine = d;
    names_start(g);
    line(g, o, "(void)purr_args;");
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        const char *name = local_cname(g, p->name);
        const char *slot = made_up(g, "arg");
        line(g, o, "const purr_native_arg %s = purr_args[%d];", slot, i + 1);
        if (p->type.kind == TY_LIST) {
            const char *ec = elem_ctype(list_elem(p->type.decl));
            line(g, o, "%s *const %s_m = (%s *)(uintptr_t)%s.address;", ec, slot, ec, slot);
            line(g, o, "const %s *const %s_f = %s_m; const uint32_t %s_c = (uint32_t)%s.count;", ec, slot, slot, slot, slot);
            line(g, o, "(void)%s_f; (void)%s_c;", slot, slot);
            // Flat accessors ignore the handle and the storage region entirely.
            if (p->mode == PARAM_MUT) {
                line(g, o, "purr_list *const %s = &(purr_list){0}; const uint32_t %s = 0; (void)%s;", name, where_name(g, p->name), where_name(g, p->name));
            } else if (typed_list_param(g, d, p)) line(g, o, "const %s %s = {0};", typed_list_cname(p->type), name);
            else line(g, o, "const purr_list %s = {0};", name);
            vec_push(g->lv_keys, str_to_cstr(p->name));
            vec_push(g->lv_names, slot);
            vec_push(g->lv_writes, p->mode == PARAM_MUT);
        } else {
            const char *ct = c_type(p->type);
            if (p->c_indirect) line(g, o, "const %s *const %s = (const %s *)(uintptr_t)%s.address;", ct, name, ct, slot);
            else line(g, o, "const %s %s = *(const %s *)(uintptr_t)%s.address;", ct, name, ct, slot);
        }
        line(g, o, "(void)%s;", name);
    }
    // Use the ordinary nested-call convention so helpers stay inlineable in split builds.
    declare_list_caches(g, o);
    g->lv_flat_count = g->lv_keys.count;
    g->lv_native_equal = true; // Eligible for equal-length loop versioning.
    for (int i = 0; i < d->body->stmts.count; i++) gen_stmt(g, d->body->stmts.items[i]);
    g->lv_keys.count = g->lv_names.count = g->lv_writes.count = g->lv_flat_count = 0;
    g->lv_native_equal = false;
    close_list_caches(g);
    g->routine = NULL;
    g->indent = 0;
    sb_put(o, "}\n\n");
    line_reset(g);
}

static void gen_native_entries(gen *g)
{
    if (generating_build) return;
    sb *o = &g->c;
    VEC(const decl *) entries = {0};
    for (int i = 0; i < g->prog->decls.count; i++) {
        const decl *d = g->prog->decls.items[i];
        if (!d->native_entry) continue;
        for (int k = 0; k < entries.count; k++) {
            if (native_id(entries.items[k]) == native_id(d))
                diag_error_rule(d->at, "[Native] name collision with '" STR_FMT "'. Rename one of them", STR_ARG(entries.items[k]->qualified));
        }
        vec_push(entries, d);
    }
    if (!entries.count) return;
    sb_put(o, "#include \"purr/native.h\"\n\n");
    for (int i = 0; i < entries.count; i++) gen_native_body(g, entries.items[i]);
    code_start(g, entries.items[0]->at);
    sb_put(o, "PURR_NATIVE_EXPORT int32_t purr_native_call(uint32_t id, const purr_native_arg *a, uint32_t count)\n{\n"
              "    switch (id) {\n");
    for (int i = 0; i < entries.count; i++) {
        const decl *d = entries.items[i];
        sb_printf(o, "    case %uu: // " STR_FMT "\n        if (!a || count != %du", native_id(d), STR_ARG(d->qualified), d->params.count + 1);
        for (int k = 0; k <= d->params.count; k++) {
            const type t = k ? d->params.items[k - 1].type : d->result;
            if (t.kind == TY_VOID) {
                sb_put(o, " || a[0].stride || a[0].count");
                continue;
            }
            const type v = t.kind == TY_LIST ? list_elem(t.decl) : t;
            sb_printf(o, "\n            || !purr_native_valid(a[%d], sizeof(%s), _Alignof(%s), %uu, %d)",
                      k, c_type(v), c_type(v), native_shape(v), t.kind == TY_LIST);
        }
        sb_put(o, ") return -1;\n        ");
        if (d->result.kind != TY_VOID) sb_printf(o, "*(%s *)(uintptr_t)a[0].address = ", c_type(d->result));
        sb_printf(o, "purr_direct_%s(a);\n        return 1;\n", decl_cname(d));
    }
    sb_put(o, "    default: return 0;\n    }\n}\n\n");
    line_reset(g);
}
