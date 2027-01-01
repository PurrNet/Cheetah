// Types that need a field-by-field or heap-walking comparator instead of memcmp:
// heap-bearing types, those with an object in them, and structs/arrays with padding, empty layout, or [Native] fields.
static bool near_value_needs_fn(const type t)
{
    if (type_needs_own(t)) return true;
    if (t.kind == TY_STRUCT || t.kind == TY_ARRAY) return near_plain_bytes(t) <= 0;
    return false;
}

// Heap offsets are private to a snapshot. Walk values from near fields,
// including shared handles whose blocks changed in only one of the worlds.
static void near_types(client_codec *types, const decl *d)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!f->native && near_value_needs_fn(f->type)) client_codec_type(types, f->type);
    }
}

static void gen_near_field(sb *o, const client_codec *types, type t, const char *x, const char *y, const char *pad)
{
    if (near_value_needs_fn(t)) sb_printf(o, "%sif (!purr_near_value%d(p, q, &%s, &%s)) return false;\n", pad, client_codec_id(types, t), x, y);
    else sb_printf(o, "%sif (memcmp(&%s, &%s, sizeof %s)) return false;\n", pad, x, y, x);
}

// All of a value's fields, or only those with an object in them, or only the others
enum { NEAR_ALL, NEAR_OBJECTS, NEAR_VALUES };

static void gen_near_same_fields(gen *g, const client_codec *types, const decl *d, const char *a, const char *b, const char *pad, const int which)
{
    for (int k = 0; k < d->fields.count; k++) {
        const field *f = &d->fields.items[k];
        if (f->native || (which != NEAR_ALL && type_has_shared(f->type) != (which == NEAR_OBJECTS))) continue;
        // Checked separately against the handovers and receipts in purr_near_shard.
        if (d == g->prog->shard_state && carries_shard(g) && (str_eq_c(f->name, "moves") || str_eq_c(f->name, "heard") || str_eq_c(f->name, "sent")
                                         || str_eq_c(f->name, "acked") || str_eq_c(f->name, "outbox"))) continue;
        if (d == g->prog->visibility_state && k == 3 && comp_stored_count(g, g->prog->predict_far->index)) {
            sb_put(&g->c, "    if (!purr_near_anchors(p, p, q) || !purr_near_anchors(p, q, p)) return false;\n");
            continue;
        }
        sb x = {0}, y = {0};
        sb_printf(&x, "%s.%s", a, field_cname(f));
        sb_printf(&y, "%s.%s", b, field_cname(f));
        gen_near_field(&g->c, types, f->type, x.data, y.data, pad);
    }
}

static void gen_near_same_value(gen *g, const client_codec *types, const decl *d, const char *a, const char *b, const char *pad)
{
    gen_near_same_fields(g, types, d, a, b, pad, NEAR_ALL);
}

#include "predict_objects_codegen.inc"

static void gen_near_values(gen *g, const client_codec *types)
{
    sb *o = &g->c;
    gen_near_object(g);
    if (g->prog->visibility_state && comp_stored_count(g, g->prog->predict_far->index)) {
        const int map = g->prog->visibility_state->fields.items[3].type.decl->index;
        sb_printf(o, "PURR_HELPER bool purr_near_anchors(const purr_world *p, const purr_world *from, const purr_world *to)\n{\n"
                     "    const purr_map a = from->purr_visibility_state.anchors, b = to->purr_visibility_state.anchors;\n"
                     "    if (!a.live) return true;\n"
                     "    const int32_t n = purr_list_read_count(&from->heap, a.entries);\n"
                     "    for (int32_t i = 0; i < n; i++) {\n"
                     "        const purr_map%d_entry *e = purr_list_read(&from->heap, a.entries, i, sizeof *e);\n"
                     "        if (e->purr_order <= 0 || !purr_entity_alive(&p->entities, e->key) || purr_has_purr_far(p, e->key)) continue;\n"
                     "        purr_heaps *heap = purr_world_heaps[PURR_IN_MATCH];\n"
                     "        purr_world_heaps[PURR_IN_MATCH] = (purr_heaps *)(uintptr_t)&to->heap;\n"
                     "        const int32_t j = purr_map_find(b, &purr_map%d_kind, &e->key);\n"
                     "        purr_world_heaps[PURR_IN_MATCH] = heap;\n"
                     "        if (j < 0) return false;\n"
                     "        const purr_map%d_entry *other = purr_list_read(&to->heap, b.entries, j, sizeof *other);\n"
                     "        if (memcmp(&e->value, &other->value, sizeof e->value)) return false;\n"
                     "    }\n    return true;\n}\n\n", map, map, map);
    }
    for (int i = 0; i < types->count; i++) {
        const type t = types->items[i];
        if (!near_value_needs_fn(t)) continue;
        const char *ct = elem_ctype(t);
        sb_printf(o, "PURR_HELPER bool purr_near_value%d(const purr_world *, const purr_world *, const %s *, const %s *);\n", i, ct, ct);
    }
    for (int i = 0; i < types->count; i++) {
        const type t = types->items[i];
        if (!near_value_needs_fn(t)) continue;
        const char *ct = elem_ctype(t);
        sb_printf(o, "PURR_HELPER bool purr_near_value%d(const purr_world *p, const purr_world *q, const %s *a, const %s *b)\n{\n"
                     "    (void)p; (void)q; (void)a; (void)b;\n", i, ct, ct);
        if (t.kind == TY_STRING) {
            sb_put(o, "    const purr_str x = purr_text_read(&p->heap, *a), y = purr_text_read(&q->heap, *b);\n"
                      "    return x.bytes == y.bytes && (!x.bytes || !memcmp(x.ptr, y.ptr, x.bytes));\n}\n\n");
            continue;
        }
        if (t.kind == TY_STRUCT && t.decl->is_shared) {
            sb_printf(o, "    return purr_near_object(%du, a->id, b->id);\n}\n\n", t.decl->shared_index);
            continue;
        }
        if (type_has_shared(t) && (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || (t.kind == TY_STRUCT && t.decl->optional_of))) {
            // (Where there's none, what it has in its place counts for nothing)
            const bool kept = t.kind == TY_STRUCT;
            const char *const has = kept ? field_cname(&t.decl->fields.items[1]) : "ok";
            sb x = {0}, y = {0};
            sb_printf(&x, "a->%s", kept ? field_cname(&t.decl->fields.items[0]) : "value");
            sb_printf(&y, "b->%s", kept ? field_cname(&t.decl->fields.items[0]) : "value");
            sb_printf(o, "    if (a->%s != b->%s) return false;\n    if (!a->%s) return true;\n", has, has, has);
            gen_near_field(o, types, t.decl->fields.items[0].type, x.data, y.data, "    ");
            sb_put(o, "    return true;\n}\n\n");
            continue;
        }
        if (t.kind == TY_STRUCT) {
            gen_near_same_value(g, types, t.decl, "(*a)", "(*b)", "    ");
            sb_put(o, "    return true;\n}\n\n");
            continue;
        }
        const type et = t.decl->fields.items[0].type;
        if (t.kind == TY_ARRAY) {
            sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) {\n", t.decl->array_length);
            gen_near_field(o, types, et, "a->at[i]", "b->at[i]", "        ");
            sb_put(o, "    }\n");
        } else if (t.kind == TY_LIST) {
            if (near_plain_bytes(et) > 0) { // With nothing between its fields
                sb_printf(o, "    return purr_near_same_list_bytes(&p->heap, *a, &q->heap, *b, (uint32_t)sizeof(%s));\n}\n\n", elem_ctype(et));
                continue;
            }
            sb_printf(o, "    const int32_t n = purr_list_read_count(&p->heap, *a);\n"
                         "    if (n != purr_list_read_count(&q->heap, *b)) return false;\n"
                         "    for (int32_t i = 0; i < n; i++) {\n"
                         "        const %s *x = purr_list_read(&p->heap, *a, i, sizeof *x), *y = purr_list_read(&q->heap, *b, i, sizeof *y);\n"
                         "        if (!x || !y) return false;\n", elem_ctype(et));
            gen_near_field(o, types, et, "*x", "*y", "        ");
            sb_put(o, "    }\n");
        } else if (t.kind == TY_MAP || t.kind == TY_SET) {
            // (A page both share can have an object's number that stands for something else in each)
            const bool plain_entries = !type_needs_own(et) && (t.kind == TY_SET || !type_needs_own(t.decl->fields.items[1].type));
            if (plain_entries) {
                sb_printf(o, "    if (a->live != b->live || a->last_order != b->last_order) return false;\n"
                             "    if (!a->live) return true;\n"
                             "    purr_heaps *const saved_match = purr_world_heaps[PURR_IN_MATCH];\n"
                             "    purr_heaps *const saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                             "    purr_list_view va, vb;\n"
                             "    purr_text_use((purr_heaps *)(uintptr_t)&p->heap, saved_local);\n"
                             "    purr_list_view_find(&va, a->entries, sizeof(purr_map%d_entry));\n"
                             "    purr_text_use((purr_heaps *)(uintptr_t)&q->heap, saved_local);\n"
                             "    purr_list_view_find(&vb, b->entries, sizeof(purr_map%d_entry));\n"
                             "    purr_text_use(saved_match, saved_local);\n"
                             "    uint32_t j = 0u, k = 0u;\n"
                             "    while (j < va.count || k < vb.count) {\n"
                             "        if (j == k) {\n"
                             "            const uint32_t run = purr_list_view_shared(&va, &vb, j, sizeof(purr_map%d_entry));\n"
                             "            if (run) { j += run; k += run; continue; }\n"
                             "        }\n"
                             "        const purr_map%d_entry *x = NULL, *y = NULL;\n"
                             "        while (j < va.count) {\n"
                             "            const purr_map%d_entry *e = purr_list_view_at(&va, j++, sizeof *e);\n"
                             "            if (e && e->purr_order > 0) { x = e; break; }\n"
                             "        }\n"
                             "        while (k < vb.count) {\n"
                             "            const purr_map%d_entry *e = purr_list_view_at(&vb, k++, sizeof *e);\n"
                             "            if (e && e->purr_order > 0) { y = e; break; }\n"
                             "        }\n"
                             "        if (!x && !y) break;\n"
                             "        if (!x || !y || x->purr_order != y->purr_order) return false;\n",
                          t.decl->index, t.decl->index, t.decl->index, t.decl->index, t.decl->index, t.decl->index);
                gen_near_field(o, types, et, "x->key", "y->key", "        ");
                if (t.kind == TY_MAP) gen_near_field(o, types, t.decl->fields.items[1].type, "x->value", "y->value", "        ");
                sb_put(o, "    }\n");
            } else {
                sb_printf(o, "    if (a->live != b->live || a->last_order != b->last_order) return false;\n"
                             "    int32_t j = 0, k = 0;\n"
                             "    for (uint32_t i = 0; i < a->live; i++) {\n"
                             "        const purr_map%d_entry *x, *y;\n"
                             "        do x = purr_list_read(&p->heap, a->entries, j++, sizeof *x); while (x && x->purr_order <= 0);\n"
                             "        do y = purr_list_read(&q->heap, b->entries, k++, sizeof *y); while (y && y->purr_order <= 0);\n"
                             "        if (!x || !y || x->purr_order != y->purr_order) return false;\n", t.decl->index);
                gen_near_field(o, types, et, "x->key", "y->key", "        ");
                if (t.kind == TY_MAP) gen_near_field(o, types, t.decl->fields.items[1].type, "x->value", "y->value", "        ");
                sb_put(o, "    }\n");
            }
        } else if (t.kind == TY_GRID) {
            sb_printf(o, "    if (!a->at || !b->at) return a->at == b->at;\n"
                         "    const purr_heap *u = purr_heaps_read(&p->heap, a->at), *v = purr_heaps_read(&q->heap, b->at);\n"
                         "    const purr_grid_dir *s = (const void *)(purr_heap_block(u, purr_handle_offset(a->at)) + 1);\n"
                         "    const purr_grid_dir *t = (const void *)(purr_heap_block(v, purr_handle_offset(b->at)) + 1);\n"
                         "    if (s->records != t->records || memcmp(s->size, t->size, sizeof s->size)) return false;\n"
                         "    for (uint32_t i = 0; i < s->records; i++) {\n"
                         "        const purr_grid_record *r = purr_grid_records(s) + i;\n"
                         "        const uint32_t j = purr_grid_find(t, r->chunk[0], r->chunk[1], r->chunk[2]);\n"
                         "        if (!j) return false;\n"
                         "        const %s *x = (const void *)purr_grid_chunk_at(u, r->block), *y = (const void *)purr_grid_chunk_at(v, purr_grid_records(t)[j - 1u].block);\n"
                         "        for (size_t k = 0; k < purr_grid_chunk_bytes(&%s) / sizeof *x; k++) {\n", elem_ctype(et), grid_shape_name(t.decl));
            gen_near_field(o, types, et, "x[k]", "y[k]", "            ");
            sb_put(o, "        }\n    }\n");
        }
        sb_put(o, "    return true;\n}\n\n");
    }
}

// purr_near_tasks_match(p, q, edge): whether the tasks that are predicted came out the same (purr_near_same_tasks)
static void gen_near_tasks(gen *g, const client_codec *types, const bool stored_far, const bool waits)
{
    if (!match_waits(g)) return;
    sb *o = &g->c;
    const prediction_plan *plan = prediction_plan_of(g);
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (!task_waits(fn)) continue;
        sb_printf(o, "PURR_HELPER bool purr_near_same_frame_%s(const purr_world *p, const purr_world *q, const purr_task_%s *a, const purr_task_%s *b)\n{\n    (void)p; (void)q; (void)a; (void)b;\n",
                  task_id(fn), task_id(fn), task_id(fn));
        gen_near_same_value(g, types, g->tasks.items[i].frame, "a->frame", "b->frame", "    ");
        sb_put(o, "    return true;\n}\n\n");
    }
    sb_printf(o, "typedef struct purr_near_tasks_of { const purr_world *p, *q; uint32_t hint;%s } purr_near_tasks_of;\n\n"
                 "static bool purr_near_task_far(void *context, const purr_entity owner)\n{\n"
                 "    purr_near_tasks_of *const of = context;\n    (void)of; (void)owner;\n    return %s;\n}\n\n"
                 "static bool purr_near_task_same(void *context, const uint32_t kind, const purr_task *a, const purr_task *b, const bool same)\n{\n"
                 "    const purr_near_tasks_of *const of = context;\n    const purr_world *const p = of->p, *const q = of->q;\n    switch (kind) {\n",
              waits ? " purr_far_edge *edge;" : "", stored_far ? "purr_has_purr_far_hinted(of->p, owner, &of->hint)" : "false");
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (!task_waits(fn)) continue;
        const char *id = task_id(fn);
        sb_printf(o, "    case %du: ", i);
        // One that is in both but came out otherwise may wait as its owner's values may
        if (waits && plan->private_tasks[i] && !decl_has_shared(g->tasks.items[i].frame))
            sb_printf(o, "return (same && purr_near_same_frame_%s(p, q, (const void *)a, (const void *)b))\n"
                         "        || (purr_entity_equal(a->owner, b->owner) && purr_entity_alive(&p->entities, a->owner) && purr_row_waits(of->edge, a->owner));\n", id);
        else sb_printf(o, "return same && purr_near_same_frame_%s(p, q, (const void *)a, (const void *)b);\n", id);
    }
    sb_put(o, "    default: return same;\n    }\n}\n\nstatic const uint8_t purr_near_task_kinds[] = {");
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn, *frame = g->tasks.items[i].frame;
        bool bytes = task_waits(fn);
        for (int k = 0; bytes && k < frame->fields.count; k++)
            bytes = frame->fields.items[k].native || !near_value_needs_fn(frame->fields.items[k].type);
        sb_printf(o, "%s%s%s", i ? ", " : "", stored_far && plan->private_tasks[i] ? "PURR_NEAR_TASK_OWN | " : "", bytes ? "PURR_NEAR_TASK_BYTES" : "0");
    }
    sb_printf(o, "};\n\nPURR_HELPER bool purr_near_tasks_match(const purr_world *p, const purr_world *q%s)\n{\n"
                 "    purr_near_tasks_of of = {.p = p, .q = q%s};\n"
                 "    return purr_near_same_tasks(&(purr_near_tasks){p, q, &purr_match_tasks, purr_near_task_kinds, %s, purr_near_task_far, purr_near_task_same, &of});\n}\n\n",
              waits ? ", purr_far_edge *edge" : "", waits ? ", .edge = edge" : "",
              sharded(g) ? "true" : "false"); // (A message a shard's task sends the others goes by when it started)
}
