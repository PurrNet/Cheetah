// Going through all the objects a value has, at any depth, for the two things Purr's own code does with a whole one: a copy of
// it (objects_copied.inc), and the plain value of it that a worker, a command or the match's result has (objects_values.inc).
//
// Objects can hold each other: a room its doors, and each door its room. So both note each object they meet
// (purr_object_noted) and go through it once. In a copy, what was one object in two places is one in the copy too, and a ring
// is a ring. A plain value has no such thing: where one would never end, that's said as the game runs, and it's empty there.

// Whether a value of `t` leads to an object that can be in a ring, by any way
static bool leads_to_ring(const type t, type_walk *been)
{
    if (!t.decl || t.kind == TY_ENTITY) return false;
    if (t.kind == TY_STRUCT && t.decl->is_shared && t.decl->can_cycle) return true;
    if (!type_has_shared(t) || !type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) if (leads_to_ring(t.decl->fields.items[i].type, been)) return true;
    return false;
}

// What `fn`, a PurrRemade that makes plain values of objects, has to be asked first: whether they end
static bool may_not_end(const program *prog, const decl *fn)
{
    if (!fn->generic_of || (fn->generic_of != prog->object_remake && fn->generic_of != prog->object_remake_or) || fn->params.count != 1) return false;
    const type from = fn->params.items[0].type, to = fn->return_type;
    type_walk been = {0};
    return !type_has_shared(to) && leads_to_ring(from, &been);
}

// Whether `t` is gone through: for a copy (`copies`) or for its end
static bool goes_through(const type t, const bool copies)
{
    if (copies) return type_has_shared(t);
    type_walk been = {0};
    return leads_to_ring(t, &been);
}

static void gen_into(sb *o, type t, const char *val, bool copies, const char *pad, int depth);

static void gen_into_fields(sb *o, const decl *d, const char *val, const bool copies, const char *pad, const int depth)
{
    for (int i = 0; i < d->fields.count; i++) {
        sb inner = {0};
        sb_printf(&inner, "%s.%s", val, field_cname(&d->fields.items[i]));
        gen_into(o, d->fields.items[i].type, inner.data, copies, pad, depth);
    }
}

// Code that makes each object in `val`, a value of type `t` of this code's own, the copy of it. Or that returns false where
// one of them doesn't end
static void gen_into(sb *o, const type t, const char *val, const bool copies, const char *pad, const int depth)
{
    if (!goes_through(t, copies)) return;
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        const char *name = type_cname(t.decl);
        if (copies) sb_printf(o, "%s%s = purr_whole_%s(purr_stores, %s, noted);\n", pad, val, name, val);
        else sb_printf(o, "%sif (!purr_ends_%s(purr_stores, %s, noted)) return false;\n", pad, name, val);
        return;
    }
    sb inner = {0}, deeper = {0};
    sb_printf(&deeper, "%s    ", pad);
    if (t.kind == TY_LIST) {
        const type of = list_elem(t.decl);
        if (copies) sb_printf(o, "%s%s = purr_list%d_copy(%s);\n", pad, val, t.decl->index, val);
        sb_printf(o, "%sfor (int32_t purr_i%d = 0; purr_i%d < purr_list_count(%s); purr_i%d++) {\n%s    %s purr_e%d = *(const %s *)purr_list_at(%s, purr_i%d, sizeof(%s));\n",
                  pad, depth, depth, val, depth, pad, elem_ctype(of), depth, elem_ctype(of), val, depth, elem_ctype(of));
        sb_printf(&inner, "purr_e%d", depth);
        gen_into(o, of, inner.data, copies, deeper.data, depth + 1);
        if (copies) sb_printf(o, "%s    *(%s *)purr_list_at_mut(%s, purr_i%d, sizeof(%s)) = purr_e%d;\n", pad, elem_ctype(of), val, depth, elem_ctype(of), depth);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_MAP || t.kind == TY_SET) { // (What a key is stays: no key keeps an object two places have)
        const int k = t.decl->index;
        if (copies) sb_printf(o, "%s%s = purr_map%d_copy(%s);\n", pad, val, k, val);
        sb_printf(o, "%sfor (int32_t purr_i%d = 0; purr_i%d < purr_map_entries(%s); purr_i%d++) {\n"
                     "%s    purr_map%d_entry purr_e%d = *(const purr_map%d_entry *)purr_list_at((%s).entries, purr_i%d, sizeof(purr_map%d_entry));\n"
                     "%s    if (!purr_map_live(&purr_e%d)) continue;\n",
                  pad, depth, depth, val, depth, pad, k, depth, k, val, depth, k, pad, depth);
        if (t.kind == TY_MAP) {
            sb_printf(&inner, "purr_e%d.value", depth);
            gen_into(o, t.decl->fields.items[1].type, inner.data, copies, deeper.data, depth + 1);
        }
        if (copies) sb_printf(o, "%s    *(purr_map%d_entry *)purr_map_entry_mut(%s, purr_i%d, &purr_map%d_kind) = purr_e%d;\n", pad, k, val, depth, k, depth);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_ARRAY) {
        sb_printf(o, "%sfor (int32_t purr_i%d = 0; purr_i%d < %d; purr_i%d++) {\n", pad, depth, depth, t.decl->array_length, depth);
        sb_printf(&inner, "%s.at[purr_i%d]", val, depth);
        gen_into(o, t.decl->fields.items[0].type, inner.data, copies, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_GRID) { // (A copy's chunks are this code's own, in the scratch area)
        const type cell = t.decl->fields.items[0].type;
        if (copies) sb_printf(o, "%s%s = purr_grid_copy(%s, &%s);\n", pad, val, val, grid_shape_name(t.decl));
        sb_printf(o, "%sfor (uint32_t purr_c%d = 0; purr_c%d < purr_grid_chunks(%s); purr_c%d++) {\n"
                     "%s    %s *const purr_g%d = (%s *)(uintptr_t)purr_grid_chunk_cells(%s, purr_c%d);\n"
                     "%s    for (uint32_t purr_i%d = 0; purr_i%d < %uu; purr_i%d++) {\n",
                  pad, depth, depth, val, depth, pad, c_type(cell), depth, c_type(cell), val, depth, pad, depth, depth, grid_chunk_cells(t.decl), depth);
        sb_printf(&inner, "purr_g%d[purr_i%d]", depth, depth);
        sb_put(&deeper, "    ");
        gen_into(o, cell, inner.data, copies, deeper.data, depth + 1);
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || (t.kind == TY_STRUCT && t.decl->optional_of)) {
        const bool plain = t.kind != TY_STRUCT;
        sb_printf(o, "%sif (%s.%s) {\n", pad, val, plain ? "ok" : field_cname(&t.decl->fields.items[1]));
        sb_printf(&inner, "%s.%s", val, plain ? "value" : field_cname(&t.decl->fields.items[0]));
        gen_into(o, t.decl->fields.items[0].type, inner.data, copies, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_STRUCT && holds_itself(t.decl)) {
        const char *name = type_cname(t.decl);
        if (copies) sb_printf(o, "%spurr_whole_in_%s(purr_stores, &%s, noted);\n", pad, name, val);
        else sb_printf(o, "%sif (!purr_ends_in_%s(purr_stores, &%s, noted)) return false;\n", pad, name, val);
        return;
    }
    gen_into_fields(o, t.decl, val, copies, pad, depth);
}

// purr_whole_<Type>(stores, from, noted), the copy of object `from`, made where there's none yet. One whose own objects can
// lead back to it is made empty first, and gets its fields by purr_whole_rest, one after another, however long the way round is
static void gen_whole_object(sb *o, const decl *d)
{
    const char *name = type_cname(d);
    sb_printf(o, "PURR_HELPER %s purr_whole_%s(purr_store *purr_stores, const %s from, purr_object_notes *const noted)\n{\n"
                 "    if (!from.id) return from;\n    bool fresh;\n    const uint32_t n = purr_object_noted(noted, %du, from.id, &fresh);\n"
                 "    if (!fresh) return (%s){noted->notes[n]};\n    purr_shared_data_%s init = {0};\n", name, name, name, d->shared_index, name, name);
    for (int i = 0; i < d->fields.count && !d->can_cycle; i++) {
        if (store_field(d, i)) continue;
        const char *fn = field_cname(&d->fields.items[i]);
        sb val = {0};
        sb_printf(o, "    init.%s = *purr_sref_%s_%s(&purr_stores[%du], from);\n", fn, name, fn, d->shared_index);
        sb_printf(&val, "init.%s", fn);
        gen_into(o, d->fields.items[i].type, val.data, true, "    ", 0);
    }
    sb_printf(o, "    const %s made = purr_snew_%s(&purr_stores[%du], init%s);\n    noted->notes[n] = made.id;\n    return made;\n}\n\n", name, name, d->shared_index,
              causal_keyed ? ", purr_causal_mix(noted->by, n)" : "");
    if (!d->can_cycle) return;
    sb_printf(o, "PURR_HELPER void purr_whole_fields_%s(purr_store *purr_stores, const %s from, const %s made, purr_object_notes *const noted)\n{\n    (void)noted;\n",
              name, name, name);
    for (int i = 0; i < d->fields.count; i++) {
        if (store_field(d, i)) continue;
        const char *fn = field_cname(&d->fields.items[i]);
        const type ft = d->fields.items[i].type;
        sb_printf(o, "    {\n        %s v = purr_sget_%s_%s(&purr_stores[%du], from);\n", ft.kind == TY_STRING ? "purr_str" : c_type(ft), name, fn, d->shared_index);
        gen_into(o, ft, "v", true, "        ", 0);
        sb_printf(o, "        purr_sset_%s_%s(&purr_stores[%du], made, v);\n    }\n", name, fn, d->shared_index);
    }
    sb_put(o, "}\n\n");
}

// purr_ends_<Type>(stores, from, noted): whether the plain value of object `from` ends, and isn't too long to be one
static void gen_ends_object(sb *o, const decl *d)
{
    const char *name = type_cname(d);
    sb_printf(o, "PURR_HELPER bool purr_ends_%s(purr_store *purr_stores, const %s from, purr_object_notes *const noted)\n{\n"
                 "    (void)purr_stores;\n    if (!from.id) return true;\n    bool fresh;\n    const uint32_t n = purr_object_noted(noted, %du, from.id, &fresh);\n"
                 "    if (!fresh) return purr_object_again(noted, n);\n    const uint32_t before = noted->all;\n    if (!purr_object_opened(noted)) return false;\n",
              name, name, d->shared_index);
    for (int i = 0; i < d->fields.count; i++) {
        const char *fn = field_cname(&d->fields.items[i]);
        if (!goes_through(d->fields.items[i].type, false)) continue;
        sb_printf(o, "    {\n        const %s v = purr_sget_%s_%s(&purr_stores[%du], from);\n", c_type(d->fields.items[i].type), name, fn, d->shared_index);
        gen_into(o, d->fields.items[i].type, "v", false, "        ", 0);
        sb_put(o, "    }\n");
    }
    sb_put(o, "    purr_object_closed(noted, n, before);\n    return true;\n}\n\n");
}

// Every function of the game's that copies a whole object or a component, or makes plain values of objects that may not end
static bool whole_routine(const gen *g, const decl *d, const bool copies)
{
    if (d->kind != DECL_FUNCTION || !d->generic_of || !generated_routine(d)) return false;
    return copies ? d->generic_of == g->prog->object_whole || d->generic_of == g->prog->object_parts : may_not_end(g->prog, d);
}

static const char *whole_cname(const decl *fn, const bool copies)
{
    sb name = {0};
    sb_printf(&name, "%s_%s", routine_cname(fn), copies ? "whole" : "ends");
    return name.data;
}

static void gen_whole(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int copies = 0; prog->uses_shared && copies < 2; copies++) {
        bool any = false;
        for (int i = 0; i < prog->decls.count && !any; i++) any = whole_routine(g, prog->decls.items[i], copies);
        if (!any) continue;
        const char *word = copies ? "whole" : "ends", *gives = copies ? "void" : "bool";
        for (int pass = 0; pass < 2; pass++) {
            for (int i = 0; i < prog->shared_structs.count; i++) {
                const decl *d = prog->shared_structs.items[i];
                if (!goes_through((type){TY_STRUCT, (decl *)d}, copies)) continue;
                if (pass) (copies ? gen_whole_object : gen_ends_object)(o, d);
                else sb_printf(o, "PURR_HELPER %s purr_%s_%s(purr_store *purr_stores, %s from, purr_object_notes *noted);\n", copies ? type_cname(d) : "bool", word,
                               type_cname(d), type_cname(d));
            }
            for (int i = 0; i < prog->structs.count; i++) { // What holds others of itself, by functions that call themselves
                const decl *d = prog->structs.items[i];
                if (d->is_shared || !goes_through((type){TY_STRUCT, (decl *)d}, copies) || !holds_itself(d)) continue;
                sb_printf(o, "PURR_HELPER %s purr_%s_in_%s(purr_store *purr_stores, %s%s *v, purr_object_notes *noted)%s\n", gives, word, type_cname(d),
                          copies ? "" : "const ", type_cname(d), pass ? "\n{" : ";");
                if (!pass) continue;
                gen_into_fields(o, d, "(*v)", copies, "    ", 0);
                sb_put(o, copies ? "}\n\n" : "    return true;\n}\n\n");
            }
            if (!pass) sb_put(o, "\n");
        }
        if (copies) {
            sb_put(o, "// The fields of the copies there are so far, which can lead to more\n"
                      "PURR_HELPER void purr_whole_rest(purr_store *purr_stores, purr_object_notes *const noted)\n{\n    (void)purr_stores;\n"
                      "    for (uint32_t i = 0; i < noted->met.count; i++) {\n        switch (noted->met.items[i].store) {\n");
            for (int i = 0; i < prog->shared_structs.count; i++) {
                const decl *d = prog->shared_structs.items[i];
                if (d->can_cycle) sb_printf(o, "        case %d: purr_whole_fields_%s(purr_stores, (%s){noted->met.items[i].id}, (%s){noted->notes[i]}, noted); break;\n",
                                            i, type_cname(d), type_cname(d), type_cname(d));
            }
            sb_put(o, "        default: break;\n        }\n    }\n}\n\n");
        }
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *fn = prog->decls.items[i];
            if (!whole_routine(g, fn, copies)) continue;
            const type t = fn->params.items[0].type;
            const char *ct = c_type(t), *name = whole_cname(fn, copies);
            if (copies) {
                sb_printf(o, "PURR_HELPER %s %s(%s v%s)\n{\n    purr_store *const purr_stores = purr_active_stores;\n    purr_object_notes notes = {%s}, *const noted = &notes;\n",
                          ct, name, ct, by_param(true), causal_keyed ? ".by = purr_by" : "0");
                gen_into(o, t, "v", true, "    ", 0);
                sb_put(o, "    purr_whole_rest(purr_stores, noted);\n    return v;\n}\n\n");
                continue;
            }
            sb_printf(o, "PURR_HELPER bool %s_all(purr_store *purr_stores, const %s *v, purr_object_notes *noted)\n{\n", name, ct);
            gen_into(o, t, "(*v)", false, "    ", 0);
            sb_printf(o, "    return true;\n}\n\n"
                         "// `v`, or an empty one where its objects' plain values would never end, said of `file` and `line`\n"
                         "PURR_HELPER const %s *%s(const %s *v, const char *file, int line)\n{\n    static const %s none = {0};\n"
                         "    purr_object_notes notes = {0};\n    const uint64_t mark = purr_scratch_mark();\n    const bool ends = %s_all(purr_active_stores, v, &notes);\n"
                         "    purr_scratch_reset(mark);\n    if (ends) return v;\n    purr_object_endless(", ct, name, ct, ct, name);
            gen_c_raw_literal(o, str_from(g->opts->strip_names ? "a class" : type_name(t)));
            sb_put(o, ", file, line);\n    return &none;\n}\n\n");
        }
    }
}

// The code of `m`, a PurrWhole or a PurrParts: true where it is one
static bool gen_whole_body(gen *g, const decl *m)
{
    if (!m->generic_of || !whole_routine(g, m, true)) return false;
    const param *const p = &m->params.items[0];
    expr from = {.kind = E_NAME, .name = p->name, .bind = BIND_PARAM, .param = (param *)p, .type = p->type, .spawn_archetype = -1};
    // Its one statement, whose code isn't the body's, so it has no place of its own (causal_stmt)
    indent(g, &g->c);
    sb_printf(&g->c, "return %s(", whole_cname(m, true));
    gen_expr(g, &g->c, &from);
    if (causal_keyed) sb_put(&g->c, has_cause(g) ? ", purr_causal_object(&purr_causal, 0u)" : ", PURR_BY_THIS_MACHINE");
    sb_put(&g->c, ");\n");
    return true;
}

// Around the argument of a call of `m`, from code that isn't one of those itself, whose objects may not end: whether it's one
static bool gen_ends_open(gen *g, sb *o, const expr *e, const bool by_address)
{
    const decl *m = e->method;
    if (!g->prog->uses_shared || !may_not_end(g->prog, m) || (g->routine && may_not_end(g->prog, g->routine))) return false;
    if (by_address) sb_printf(o, "%s(", whole_cname(m, false));
    else sb_printf(o, "*%s((%s[1]){", whole_cname(m, false), c_type(m->params.items[0].type));
    return true;
}

static void gen_ends_close(gen *g, sb *o, const expr *e, const bool by_address)
{
    sb_put(o, by_address ? ", " : "}, ");
    if (g->opts->strip_names) sb_put(o, "NULL, 0");
    else gen_said_at(g, o, e->at);
    sb_put(o, ")");
}
