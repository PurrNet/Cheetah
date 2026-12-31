// Heap offsets are private to a snapshot. Walk values from near fields,
// including shared handles whose blocks changed in only one of the worlds.
static void near_types(client_codec *types, const decl *d)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!f->native && type_has_text(f->type)) client_codec_type(types, f->type);
    }
}

static void gen_near_field(sb *o, const client_codec *types, type t, const char *x, const char *y, const char *pad)
{
    if (type_has_text(t)) sb_printf(o, "%sif (!purr_near_value%d(p, q, &%s, &%s)) return false;\n", pad, client_codec_id(types, t), x, y);
    else sb_printf(o, "%sif (memcmp(&%s, &%s, sizeof %s)) return false;\n", pad, x, y, x);
}

static void gen_near_same_value(gen *g, const client_codec *types, const decl *d, const char *a, const char *b, const char *pad)
{
    for (int k = 0; k < d->fields.count; k++) {
        const field *f = &d->fields.items[k];
        if (f->native) continue;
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

static void gen_near_values(gen *g, const client_codec *types)
{
    sb *o = &g->c;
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
        if (!type_has_text(t)) continue;
        const char *ct = elem_ctype(t);
        sb_printf(o, "PURR_HELPER bool purr_near_value%d(const purr_world *, const purr_world *, const %s *, const %s *);\n", i, ct, ct);
    }
    for (int i = 0; i < types->count; i++) {
        const type t = types->items[i];
        if (!type_has_text(t)) continue;
        const char *ct = elem_ctype(t);
        sb_printf(o, "PURR_HELPER bool purr_near_value%d(const purr_world *p, const purr_world *q, const %s *a, const %s *b)\n{\n", i, ct, ct);
        if (t.kind == TY_STRING) {
            sb_put(o, "    const purr_str x = purr_text_read(&p->heap, *a), y = purr_text_read(&q->heap, *b);\n"
                      "    return x.bytes == y.bytes && (!x.bytes || !memcmp(x.ptr, y.ptr, x.bytes));\n}\n\n");
            continue;
        }
        const type et = t.decl->fields.items[0].type;
        if (t.kind == TY_STRUCT) {
            gen_near_same_value(g, types, t.decl, "(*a)", "(*b)", "    ");
        } else if (t.kind == TY_ARRAY) {
            sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) {\n", t.decl->array_length);
            gen_near_field(o, types, et, "a->at[i]", "b->at[i]", "        ");
            sb_put(o, "    }\n");
        } else if (t.kind == TY_LIST) {
            sb_printf(o, "    const int32_t n = purr_list_read_count(&p->heap, *a);\n"
                         "    if (n != purr_list_read_count(&q->heap, *b)) return false;\n"
                         "    for (int32_t i = 0; i < n; i++) {\n"
                         "        const %s *x = purr_list_read(&p->heap, *a, i, sizeof *x), *y = purr_list_read(&q->heap, *b, i, sizeof *y);\n"
                         "        if (!x || !y) return false;\n", elem_ctype(et));
            gen_near_field(o, types, et, "*x", "*y", "        ");
            sb_put(o, "    }\n");
        } else if (t.kind == TY_MAP || t.kind == TY_SET) {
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

// An entity's own task is local to it only if its code cannot write
// elsewhere. The scheduler still runs tasks in predicted ticks.
static bool near_task_local(const program *p, const decl *fn)
{
    owned_uses uses = {0};
    owned_code(p, &uses, fn);
    if (uses.writes_all || uses.reaches_others || p->task_slots[0]) return false;
    for (int i = 0; i < uses.writes.count; i++) if (uses.writes.items[i]->kind == DECL_SINGLETON) return false;
    for (int i = 0; i < uses.visited.count; i++) {
        const decl *d = uses.visited.items[i];
        if (d->world_uses.count || d->event) return false;
    }
    return true;
}

static void gen_near_tasks(gen *g, const client_codec *types, bool stored_far)
{
    sb *o = &g->c;
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn, *frame = g->tasks.items[i].frame;
        if (!task_table_in(fn, false)) continue;
        const char *id = task_id(fn);
        const bool local = stored_far && near_task_local(g->prog, fn);
        sb_printf(o, "    {\n        const purr_table *x = &p->purr_tasks_%s, *y = &q->purr_tasks_%s;\n"
                     "        const purr_columns *cols = &purr_columns_tasks_%s;\n"
                     "        uint32_t i = 0, j = 0;\n"
                     "        while (i < x->count || j < y->count) {\n"
                     "            const purr_task_%s *a = i < x->count ? purr_table_get(x, cols, i, 0) : NULL;\n"
                     "            const purr_task_%s *b = j < y->count ? purr_table_get(y, cols, j, 0) : NULL;\n",
                  id, id, id, id, id);
        if (local) {
            sb_put(o, "            if (a && purr_has_purr_far(p, a->task.owner)) { i++; continue; }\n"
                      "            if (b && purr_has_purr_far(p, b->task.owner)) { j++; continue; }\n");
        }
        sb_put(o, "            if (!a || !b || memcmp(&a->task, &b->task, sizeof a->task)) return false;\n");
        gen_near_same_value(g, types, frame, "a->frame", "b->frame", "            ");
        sb_put(o, "            i++; j++;\n        }\n    }\n");
    }
    // A task handle or the order in which tasks resume can be observed.
    if (world_has_tasks(g, false)) sb_put(o, "    if (p->purr_task_order != q->purr_task_order) return false;\n");
}
