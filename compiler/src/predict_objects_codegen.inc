// The objects of `shared struct` stores (shared_codegen.inc) in what near_same compares. A component keeps an object's number,
// and the two worlds needn't give one the same: what's far makes and lets go of objects too. So two references are the same
// where what each leads to is, and where the same places lead to the same one. Both worlds' objects are numbered as they're
// met, in step: those of a pair have one number in both, or something has another object than it had. What a pair holds is
// compared once all that's near has been gone through (purr_near_same_objects), which can lead to more of them. So an object
// only what's far has is never looked at, one in a ring is met once, and a long chain takes no more of the stack than one.

// Whether near_same can meet an object at all
static bool near_objects(const gen *g)
{
    const program *p = g->prog;
    if (!p->uses_shared) return false;
    for (int i = 0; i < p->components.count; i++) {
        if (!p->components.items[i]->is_local && comp_stored_count(g, i) && decl_has_shared(p->components.items[i])) return true;
    }
    for (int i = 0; i < p->singletons.count; i++) if (!p->singletons.items[i]->is_local && decl_has_shared(p->singletons.items[i])) return true;
    for (int i = 0; i < g->tasks.count; i++) {
        if (task_table_in(g->tasks.items[i].fn, false) && decl_has_shared(g->tasks.items[i].frame)) return true;
    }
    return false;
}

// The functions that compare what objects hold are those of any value (client_codec_type with `whole`)
static void near_object_types(const gen *g, client_codec *types)
{
    if (!near_objects(g)) return;
    types->whole = true;
    for (int i = 0; i < g->prog->shared_structs.count; i++) near_types(types, g->prog->shared_structs.items[i]);
}

// purr_near_object(store, a, b): whether the predicted world's object `a` may be the confirmed one's `b`, by what is met so far
static void gen_near_object(gen *g)
{
    if (!near_objects(g)) return;
    sb_printf(&g->c, "static _Thread_local purr_object_refs purr_near_had, purr_near_has; // The objects met in the predicted world, and in the confirmed one\n"
                     "static _Thread_local bool purr_near_still[%d]; // The two worlds have the same of a type, and of all those lead to\n"
                     "static _Thread_local bool purr_near_all_still __attribute__((unused));\n\n"
                     "PURR_HELPER bool purr_near_object(const uint32_t store, const uint32_t a, const uint32_t b)\n{\n"
                     "    if (!a || !b || purr_near_still[store]) return a == b;\n"
                     "    return purr_object_refs_number(&purr_near_had, store, a) == purr_object_refs_number(&purr_near_has, store, b);\n}\n\n",
              g->prog->shared_structs.count);
}

// The stores of the objects in a value of type `t`, but not of those these lead to
static void near_stores_of(const type t, type_walk *been, bool *of)
{
    if (!t.decl) return;
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        of[t.decl->shared_index] = true;
        return;
    }
    if (!type_has_shared(t) || !type_walk_new(been, t.decl)) return;
    for (int i = 0; i < t.decl->fields.count; i++) near_stores_of(t.decl->fields.items[i].type, been, of);
}

// Whether all that objects of store `s` hold, and those they lead to, is in the stores' own pages, none of it in the heap
static bool near_objects_plain(const program *p, const int s, bool *of)
{
    if (of[s]) return true;
    of[s] = true;
    const decl *d = p->shared_structs.items[s];
    for (int i = 0; i < d->fields.count; i++) {
        const type t = d->fields.items[i].type;
        if (type_has_text(t)) return false;
        type_walk been = {0};
        bool *const in = arena_alloc((size_t)p->shared_structs.count * sizeof *in);
        memset(in, 0, (size_t)p->shared_structs.count * sizeof *in);
        near_stores_of(t, &been, in);
        for (int k = 0; k < p->shared_structs.count; k++) if (in[k] && !near_objects_plain(p, k, of)) return false;
    }
    return true;
}

// purr_near_objects_begin and purr_near_same_objects, around what compares two worlds
static void gen_near_same_objects(gen *g, const client_codec *types)
{
    if (!near_objects(g)) return;
    const program *p = g->prog;
    sb *o = &g->c;
    const int count = p->shared_structs.count;
    sb_printf(o, "PURR_HELPER bool purr_near_store_still(const purr_store *x, const purr_store *y, const uint32_t cols)\n{\n"
                 "    if (x->count != y->count) return false;\n"
                 "    for (uint32_t c = 0; c < x->chunks && c < y->chunks; c++) {\n"
                 "        for (uint32_t k = 0; k < cols; k++) if (x->rcols[k][c] != y->rcols[k][c]) return false;\n    }\n"
                 "    return true;\n}\n\n"
                 "PURR_HELPER void purr_near_objects_begin(const purr_world *p, const purr_world *q)\n{\n"
                 "    purr_near_had = purr_near_has = (purr_object_refs){0};\n    bool still[%d];\n", count);
    sb all = {0};
    for (int s = 0; s < count; s++) {
        sb_printf(o, "    still[%d] = purr_near_store_still(&p->purr_stores[%d], &q->purr_stores[%d], %du);\n", s, s, s, p->shared_structs.items[s]->fields.count);
    }
    for (int s = 0; s < count; s++) {
        bool *const of = arena_alloc((size_t)count * sizeof *of);
        memset(of, 0, (size_t)count * sizeof *of);
        sb_printf(o, "    purr_near_still[%d] = ", s);
        if (near_objects_plain(p, s, of)) {
            bool first = true;
            for (int k = 0; k < count; k++) if (of[k]) { sb_printf(o, "%sstill[%d]", first ? "" : " && ", k); first = false; }
        } else sb_put(o, "false");
        sb_put(o, ";\n");
        sb_printf(&all, "%spurr_near_still[%d]", s ? " && " : "", s);
    }
    sb_printf(o, "    purr_near_all_still = %s;\n}\n\n", all.data);
    sb_put(o, "PURR_HELPER bool purr_near_same_objects(const purr_world *p, const purr_world *q)\n{\n"
              "    for (uint32_t i = 0; i < purr_near_had.count; i++) {\n"
              "        const purr_object_ref a = purr_near_had.items[i], b = purr_near_has.items[i];\n"
              "        if (a.store != b.store) return false;\n        switch (a.store) {\n");
    for (int s = 0; s < count; s++) {
        const decl *d = p->shared_structs.items[s];
        sb_printf(o, "        case %du: { // %s\n", s, type_cname(d));
        for (int i = 0; i < d->fields.count; i++) {
            if (d->fields.items[i].native) continue; // (As a component's are)
            const char *ct = shared_column_type(d->fields.items[i].type);
            sb_printf(o, "            const %s *const x%d = (const void *)purr_objects_read_at(&p->purr_stores[%d], %du, sizeof *x%d, a.id);\n"
                         "            const %s *const y%d = (const void *)purr_objects_read_at(&q->purr_stores[%d], %du, sizeof *y%d, b.id);\n"
                         "            if (!x%d || !y%d) return false;\n", ct, i, s, i, i, ct, i, s, i, i, i, i);
            sb x = {0}, y = {0};
            sb_printf(&x, "(*x%d)", i);
            sb_printf(&y, "(*y%d)", i);
            gen_near_field(o, types, d->fields.items[i].type, x.data, y.data, "            ");
        }
        sb_put(o, "            break;\n        }\n");
    }
    sb_put(o, "        default: return false;\n        }\n    }\n    return purr_near_had.count == purr_near_has.count;\n}\n\n");
}

// purr_near_held(p, q, at, to): whether an entity has the same objects in both worlds. Only values wait at the edge of the
// range (purr_row_waits): an object can be anything's, so what it holds counts at once, and so does which one it is
static void gen_near_held(gen *g, const client_codec *types)
{
    const program *p = g->prog;
    if (!near_objects(g)) return;
    sb *o = &g->c;
    sb_put(o, "PURR_HELPER bool purr_near_held(const purr_world *p, const purr_world *q, const purr_location at, const purr_location to)\n{\n"
              "    (void)p; (void)q; (void)at; (void)to;\n");
    for (int i = 0; i < p->components.count; i++) {
        const decl *d = p->components.items[i];
        if (d->is_local || !comp_stored_count(g, i) || !decl_has_shared(d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    {\n        %s u, v;\n        const bool has = purr_load_%s_at(p, at, &u);\n"
                     "        if (has != purr_load_%s_at(q, to, &v)) return false;\n        if (has) {\n", name, name, name);
        gen_near_same_fields(g, types, d, "u", "v", "            ", NEAR_OBJECTS);
        sb_put(o, "        }\n    }\n");
    }
    sb_put(o, "    return true;\n}\n\n");
}

// A singleton's value taken from the confirmed world for a predicted tick after: the objects it has there are its own ones
static void gen_near_keep_objects(sb *o, const decl *d, const char *name)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (type_has_shared(f->type)) sb_printf(o, "        v.%s = w->%s.%s;\n", field_cname(f), name, field_cname(f));
    }
}
