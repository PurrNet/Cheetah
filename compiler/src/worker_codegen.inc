static bool program_workers(const program *p)
{
    for (int i = 0; i < p->decls.count; i++) if (p->decls.items[i]->is_worker) return true;
    return false;
}

static bool worker_has_storage(const type t)
{
    if (t.kind == TY_STRING || t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) return true;
    if (t.kind != TY_STRUCT && t.kind != TY_EVENT && t.kind != TY_ARRAY
        && t.kind != TY_OPTIONAL && t.kind != TY_FAILABLE) return false;
    if (t.kind == TY_STRUCT && t.decl->is_shared) return false; // Which object: what it holds is in its store
    for (int i = 0; i < t.decl->fields.count; i++)
        if (worker_has_storage(t.decl->fields.items[i].type)) return true;
    return false;
}

// Fully materialize even packed/immutable lists. Worker captures may outlive a
// pack replacement, the current scratch arena and every source world.
static void gen_worker_list_copy(gen *g, const char *place, const char *element, const int depth)
{
    sb *o = &g->c;
    sb_printf(o, "    { bool purr_copied%d; const purr_list purr_source%d = %s;\n", depth, depth, place);
    sb_printf(o, "      void *purr_flat%d = purr_list_flatten(purr_source%d, sizeof(%s), false, &purr_copied%d);\n", depth, depth, element, depth);
    sb_printf(o, "      %s = purr_list_from(purr_flat%d, purr_list_count(purr_source%d), sizeof(%s));\n", place, depth, depth, element);
    sb_printf(o, "      purr_list_unflatten(purr_source%d, purr_flat%d, sizeof(%s), false, purr_copied%d); }\n", depth, depth, element, depth);
}

static void gen_worker_snapshot(gen *g, const type t, const char *place, const int depth)
{
    sb *o = &g->c;
    if (!worker_has_storage(t)) return;
    if (t.kind == TY_STRING) {
        sb_printf(o, "    %s = purr_text_temp(purr_text_view(%s));\n", place, place);
    } else if (t.kind == TY_ARRAY) {
        sb_printf(o, "    for (int32_t purr_a%d = 0; purr_a%d < %d; purr_a%d++) {\n", depth, depth, t.decl->array_length, depth);
        sb child = {0}; sb_printf(&child, "%s.at[purr_a%d]", place, depth);
        gen_worker_snapshot(g, t.decl->fields.items[0].type, child.data, depth + 1);
        sb_put(o, "    }\n");
    } else if (t.kind == TY_STRUCT || t.kind == TY_EVENT || t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            sb child = {0}; sb_printf(&child, "%s.%s", place, field_cname(f));
            if ((t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE) && f->type.kind == TY_STRING)
                sb_printf(o, "    %s = purr_text_view(purr_text_temp(%s));\n", child.data, child.data);
            else gen_worker_snapshot(g, f->type, child.data, depth + 1);
        }
    } else if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) {
        const bool list = t.kind == TY_LIST;
        sb entry = {0};
        if (list) sb_put(&entry, elem_ctype(list_elem(t.decl)));
        else sb_printf(&entry, "purr_map%d_entry", t.decl->index);
        sb entries = {0}; sb_printf(&entries, "%s%s", place, list ? "" : ".entries");
        gen_worker_list_copy(g, entries.data, entry.data, depth);
        if (!list) {
            sb index = {0}; sb_printf(&index, "%s.index", place);
            gen_worker_list_copy(g, index.data, "int32_t", depth);
        }
        if (list ? !worker_has_storage(list_elem(t.decl)) :
            (!worker_has_storage(t.decl->fields.items[0].type) &&
             (t.decl->is_set || !worker_has_storage(t.decl->fields.items[1].type)))) return;
        sb_printf(o, "    for (int32_t purr_i%d = 0; purr_i%d < purr_list_count(%s); purr_i%d++) {\n", depth, depth, entries.data, depth);
        sb_printf(o, "        %s *purr_e%d = purr_list_at(%s, purr_i%d, sizeof(%s));\n", entry.data, depth, entries.data, depth, entry.data);
        if (!list) sb_printf(o, "        if (!purr_map_live(purr_e%d)) continue;\n", depth);
        sb child = {0}; sb_printf(&child, list ? "(*purr_e%d)" : "purr_e%d->key", depth);
        gen_worker_snapshot(g, t.decl->fields.items[0].type, child.data, depth + 1);
        if (!list && !t.decl->is_set) {
            child = (sb){0}; sb_printf(&child, "purr_e%d->value", depth);
            gen_worker_snapshot(g, t.decl->fields.items[1].type, child.data, depth + 1);
        }
        sb_put(o, "    }\n");
    }
}

static void gen_worker_own(gen *g, const type t, const char *place, const char *where)
{
    if (!worker_has_storage(t)) return;
    sb *o = &g->c;
    if (t.kind == TY_STRING) sb_printf(o, "    purr_text_own(&%s, %s);\n", place, where);
    else if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) {
        const bool list = t.kind == TY_LIST;
        sb element = {0}, entries = {0};
        if (list) {
            sb_put(&element, elem_ctype(list_elem(t.decl)));
            sb_printf(o, "    purr_list_own(&%s, sizeof(%s), %s);\n", place, element.data, where);
        } else {
            sb_printf(&element, "purr_map%d_entry", t.decl->index);
            sb_printf(o, "    purr_map_own(&%s, &purr_map%d_kind, %s);\n", place, t.decl->index, where);
        }
        sb_printf(&entries, "%s%s", place, list ? "" : ".entries");
        if (list ? !worker_has_storage(list_elem(t.decl)) :
            (!worker_has_storage(t.decl->fields.items[0].type) &&
             (t.decl->is_set || !worker_has_storage(t.decl->fields.items[1].type)))) return;
        const char *index = made_up(g, "worker_i"), *entry = made_up(g, "worker_e");
        sb_printf(o, "    for (int32_t %s = 0; %s < purr_list_count(%s); %s++) {\n", index, index, entries.data, index);
        sb_printf(o, "        %s *%s = purr_list_at(%s, %s, sizeof(%s));\n", element.data, entry, entries.data, index, element.data);
        if (!list) sb_printf(o, "        if (!purr_map_live(%s)) continue;\n", entry);
        sb child = {0}; sb_printf(&child, list ? "(*%s)" : "%s->key", entry);
        gen_worker_own(g, t.decl->fields.items[0].type, child.data, where);
        if (!list && !t.decl->is_set) {
            child = (sb){0}; sb_printf(&child, "%s->value", entry);
            gen_worker_own(g, t.decl->fields.items[1].type, child.data, where);
        }
        sb_put(o, "    }\n");
    }
    else if (t.kind == TY_ARRAY) {
        sb_put(o, "    {\n");
        const char *index = made_up(g, "worker_i");
        sb_printf(o, "    for (int32_t %s = 0; %s < %d; %s++) {\n", index, index, t.decl->array_length, index);
        sb child = {0}; sb_printf(&child, "%s.at[%s]", place, index);
        gen_worker_own(g, t.decl->fields.items[0].type, child.data, where);
        sb_put(o, "    }\n");
        sb_put(o, "    }\n");
    } else if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || t.kind == TY_STRUCT || t.kind == TY_EVENT) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            sb child = {0}; sb_printf(&child, "%s.%s", place, field_cname(f));
            if ((t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE) && f->type.kind == TY_STRING) {
                sb_printf(o, "    { purr_text owned = purr_text_temp(%s);\n", child.data);
                sb_printf(o, "      purr_text_own(&owned, %s);\n      %s = purr_text_view(owned); }\n", where, child.data);
            } else gen_worker_own(g, f->type, child.data, where);
        }
    }
    else sb_printf(o, "    purr_own_%s(&%s, %s);\n", type_cname(t.decl), place, where);
}

static void gen_worker_capture(gen *g, const type t, const char *place, const char *heaps, const char *where)
{
    if (!worker_has_storage(t)) return;
    sb *o = &g->c;
    if (t.kind == TY_STRING) sb_printf(o, "    purr_text_capture(&%s, %s, %s);\n", place, heaps, where);
    else if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) {
        const bool list = t.kind == TY_LIST;
        sb element = {0}, entries = {0};
        if (list) {
            sb_put(&element, elem_ctype(list_elem(t.decl)));
            sb_printf(o, "    purr_list_capture(&%s, sizeof(%s), %s, %s);\n", place, element.data, heaps, where);
        } else {
            sb_printf(&element, "purr_map%d_entry", t.decl->index);
            sb_printf(o, "    purr_map_capture(&%s, &purr_map%d_kind, %s, %s);\n", place, t.decl->index, heaps, where);
        }
        sb_printf(&entries, "%s%s", place, list ? "" : ".entries");
        if (list ? !worker_has_storage(list_elem(t.decl)) :
            (!worker_has_storage(t.decl->fields.items[0].type) &&
             (t.decl->is_set || !worker_has_storage(t.decl->fields.items[1].type)))) return;
        const char *index = made_up(g, "worker_i"), *entry = made_up(g, "worker_e");
        sb_printf(o, "    for (int32_t %s = 0; %s < purr_list_read_count(%s, %s); %s++) {\n", index, index, heaps, entries.data, index);
        sb_printf(o, "        %s *%s = purr_list_at_in(%s, %s, %s, sizeof(%s));\n", element.data, entry, heaps, entries.data, index, element.data);
        sb_printf(o, "        if (!%s) continue;\n", entry);
        if (!list) sb_printf(o, "        if (!purr_map_live(%s)) continue;\n", entry);
        sb child = {0}; sb_printf(&child, list ? "(*%s)" : "%s->key", entry);
        gen_worker_capture(g, t.decl->fields.items[0].type, child.data, heaps, where);
        if (!list && !t.decl->is_set) {
            child = (sb){0}; sb_printf(&child, "%s->value", entry);
            gen_worker_capture(g, t.decl->fields.items[1].type, child.data, heaps, where);
        }
        sb_put(o, "    }\n");
    }
    else if (t.kind == TY_ARRAY) {
        sb_put(o, "    {\n");
        const char *index = made_up(g, "worker_i");
        sb_printf(o, "    for (int32_t %s = 0; %s < %d; %s++) {\n", index, index, t.decl->array_length, index);
        sb child = {0}; sb_printf(&child, "%s.at[%s]", place, index);
        gen_worker_capture(g, t.decl->fields.items[0].type, child.data, heaps, where);
        sb_put(o, "    }\n");
        sb_put(o, "    }\n");
    } else if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || t.kind == TY_STRUCT || t.kind == TY_EVENT) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            sb child = {0}; sb_printf(&child, "%s.%s", place, field_cname(f));
            if ((t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE) && f->type.kind == TY_STRING)
                sb_printf(o, "    purr_str_capture(&%s, %s, %s);\n", child.data, heaps, where);
            else gen_worker_capture(g, f->type, child.data, heaps, where);
        }
    }
}

static void gen_workers(gen *g)
{
    sb *o = &g->c;
    if (program_workers(g->prog) && g->prog->grids.count) {
        sb_put(o, "PURR_HELPER purr_grid purr_worker_grid_capture(purr_grid value, const purr_grid_shape *shape, purr_heap *target, uint32_t where)\n{\n"
                  "    const purr_grid_dir *source = purr_grid_dir_of(value);\n"
                  "    if (!source) return (purr_grid){0};\n"
                  "    const purr_heap *heap = purr_heap_read(purr_handle_where(value.at));\n"
                  "    const uint64_t bytes = sizeof(*source) + (uint64_t)source->room * sizeof(purr_grid_record) + (uint64_t)source->slots * sizeof(uint32_t);\n"
                  "    if (bytes > UINT32_MAX - sizeof(purr_block)) purr_out_of_memory();\n"
                  "    const uint64_t at = purr_heap_alloc(target, (uint32_t)bytes);\n"
                  "    void *directory = purr_heap_write(target, at) + 1;\n"
                  "    source = purr_grid_dir_of(value);\n"
                  "    memcpy(directory, source, (size_t)bytes);\n"
                  "    const uint32_t chunk_bytes = purr_grid_chunk_bytes(shape);\n"
                  "    const uint32_t records = source->records;\n"
                  "    for (uint32_t i = 0; i < records; i++) {\n"
                  "        const uint64_t original = purr_grid_records(purr_grid_dir_of(value))[i].block;\n"
                  "        const uint64_t cells = purr_heap_alloc(target, chunk_bytes - (uint32_t)sizeof(purr_block));\n"
                  "        void *data = purr_heap_write(target, cells);\n"
                  "        memcpy(data, purr_grid_chunk_at(heap, original), chunk_bytes);\n"
                  "        purr_grid_dir *copy = (purr_grid_dir *)(void *)(purr_heap_write(target, at) + 1);\n"
                  "        purr_grid_records(copy)[i].block = cells;\n"
                  "    }\n"
                  "    return (purr_grid){purr_handle_of(where, at)};\n}\n\n");
    }
    for (int i = 0; i < g->prog->decls.count; i++) {
        const decl *fn = g->prog->decls.items[i];
        if (!fn->is_worker) continue;
        const char *id = routine_cname(fn);
        sb_printf(o, "typedef struct purr_worker_%s {\n    purr_heaps input_heap, output_heap;\n    const purr_jobs *jobs;\n", id);
        for (int k = 0; k < fn->params.count; k++) sb_printf(o, "    %s input%d;\n", elem_ctype(fn->params.items[k].type), k);
        if (fn->result.kind != TY_VOID) sb_printf(o, "    %s result;\n", elem_ctype(fn->result));
        sb_printf(o, "} purr_worker_%s;\n\n", id);
        sb_printf(o, "static void purr_worker_release_%s(void *context)\n{\n    purr_worker_%s *v = context;\n    purr_heaps_free(&v->input_heap);\n    purr_heaps_free(&v->output_heap);\n    free(v);\n}\n\n", id, id);
        sb_printf(o, "static void purr_worker_run_%s(void *context)\n{\n    purr_worker_%s *v = context;\n", id, id);
        sb_put(o, "    purr_heaps *saved_match = purr_world_heaps[PURR_IN_MATCH], *saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                  "    const uint64_t mark = purr_scratch_mark();\n    purr_text_use(&v->input_heap, &v->output_heap);\n"
                  "    const purr_jobs *previous = purr_worker_enter(v->jobs);\n");
        // The objects its code makes are in stores of its own, as the match's code has them in the match's, for as long as it runs
        const bool objects = mask_any(fn->shared_reads) || mask_any(fn->shared_writes) || mask_any(fn->shared_allocs) || mask_any(fn->shared_rcs);
        const int stores = g->prog->shared_structs.count;
        if (objects) sb_printf(o, "    purr_store *const saved_stores = purr_active_stores;\n    purr_store own_stores[%d] = {0};\n"
                                  "    purr_stores_use(own_stores);\n", stores);
        // Built constant lists use packed handles, including in workers with no inputs.
        if (g->prog->assets.count) sb_put(o, "    purr_pack_use();\n");
        if (fn->result.kind == TY_STRING) sb_put(o, "    v->result = purr_text_temp(");
        else if (fn->result.kind != TY_VOID) sb_put(o, "    v->result = ");
        else sb_put(o, "    ");
        sb_printf(o, "%s(", id);
        for (int k = 0; k < fn->params.count; k++) {
            if (k) sb_put(o, ", ");
            if (fn->params.items[k].type.kind == TY_STRING) sb_printf(o, "purr_text_view(v->input%d)", k);
            else sb_printf(o, "v->input%d", k);
        }
        sb_put(o, fn->result.kind == TY_STRING ? "));\n" : ");\n");
        if (fn->result.kind != TY_VOID) {
            sb_put(o, "    if (!purr_worker_cancelled()) {\n");
            gen_worker_capture(g, fn->result, "v->result", "&v->output_heap", "PURR_IN_LOCAL");
            sb_put(o, "    }\n");
        }
        if (objects) sb_printf(o, "    for (uint32_t i = 0; i < %du; i++) purr_objects_free(&own_stores[i], purr_objects_descs[i]);\n"
                                  "    purr_stores_use(saved_stores);\n", stores);
        sb_put(o, "    purr_worker_leave(previous);\n    purr_scratch_reset(mark);\n    purr_text_use(saved_match, saved_local);\n}\n\n");
        sb_printf(o, "PURR_HELPER void purr_worker_begin_%s(purr_local *local, uint32_t ticket", id);
        for (int k = 0; k < fn->params.count; k++) sb_printf(o, ", %s input%d", c_type(fn->params.items[k].type), k);
        sb_printf(o, ")\n{\n    const uint64_t began = purr_worker_transfer_begin(local->purr_workers);\n    purr_worker_%s *v = purr_alloc_zeroed(1, sizeof *v);\n", id);
        sb_put(o, "    const uint64_t mark = purr_scratch_mark();\n    v->jobs = local->purr_worker_jobs;\n");
        for (int k = 0; k < fn->params.count; k++) {
            const type t = fn->params.items[k].type;
            if (t.kind == TY_GRID) {
                sb_printf(o, "    v->input%d = purr_worker_grid_capture(input%d, &%s, purr_heaps_of(&v->input_heap, 0u), PURR_IN_MATCH);\n", k, k, grid_shape_name(t.decl));
                continue;
            }
            if (t.kind == TY_STRING) {
                sb_printf(o, "    v->input%d = purr_text_temp(input%d);\n    purr_text_capture(&v->input%d, &v->input_heap, PURR_IN_MATCH);\n", k, k, k);
                continue;
            }
            sb_printf(o, "    v->input%d = input%d;\n", k, k);
            sb place = {0}; sb_printf(&place, "v->input%d", k);
            gen_worker_capture(g, t, place.data, "&v->input_heap", "PURR_IN_MATCH");
        }
        sb_put(o, "    purr_scratch_reset(mark);\n");
        sb_printf(o, "    purr_worker_transferred(local->purr_workers, sizeof *v + purr_heaps_used(&v->input_heap), began, false);\n    purr_worker_submit(local->purr_workers, ticket, purr_worker_run_%s, purr_worker_release_%s, v, sizeof *v + purr_heaps_used(&v->input_heap));\n}\n\n", id, id);
        sb_printf(o, "PURR_HELPER bool purr_worker_take_%s(purr_local *local, uint32_t ticket", id);
        if (fn->result.kind != TY_VOID) sb_printf(o, ", %s *out", c_type(fn->result));
        sb_printf(o, ")\n{\n    if (!purr_worker_transfer_ready(local->purr_workers)) return false;\n    purr_worker_%s *v = purr_worker_poll(local->purr_workers, ticket);\n    if (!v) return false;\n    const uint64_t began = purr_worker_transfer_begin(local->purr_workers);\n", id);
        if (fn->result.kind != TY_VOID) {
            sb_put(o, "    purr_heaps *saved_match = purr_world_heaps[PURR_IN_MATCH], *saved_local = purr_world_heaps[PURR_IN_LOCAL];\n"
                      "    purr_text_use(&v->input_heap, &v->output_heap);\n");
            sb_printf(o, "    %s result = v->result;\n", elem_ctype(fn->result));
            gen_worker_snapshot(g, fn->result, "result", 0);
            sb_put(o, fn->result.kind == TY_STRING ? "    *out = purr_text_view(result);\n" : "    *out = result;\n");
            sb_put(o, "    purr_text_use(saved_match, saved_local);\n");
        }
        sb_put(o, "    purr_worker_transferred(local->purr_workers, purr_heaps_used(&v->output_heap), began, true);\n    purr_worker_forget(local->purr_workers, ticket);\n    return true;\n}\n\n");
    }
}

static bool worker_argument_waits(const expr *e)
{
    if (!e) return false;
    if (e->kind == E_AWAIT) return true;
    if (worker_argument_waits(e->object) || worker_argument_waits(e->lhs)
        || worker_argument_waits(e->rhs) || worker_argument_waits(e->cond)) return true;
    for (int i = 0; i < e->args.count; i++) if (worker_argument_waits(e->args.items[i])) return true;
    for (int i = 0; i < e->inits.count; i++) if (worker_argument_waits(e->inits.items[i].value)) return true;
    return false;
}

static void gen_worker_await(gen *g, expr *e, const char *name)
{
    sb *o = &g->c;
    gen_task *t = g->task;
    const expr *call = e->lhs;
    const decl *fn = call->method;
    bool grids = false, ordered = false, waits = false;
    for (int i = 0; i < call->args.count; i++) {
        grids |= fn->params.items[i].type.kind == TY_GRID;
        waits |= worker_argument_waits(call->args.items[i]);
        ordered |= holds_writer(call->args.items[i]) || waits;
    }
    const int k = ++t->points;
    sb ticket_name = {0};
    sb_printf(&ticket_name, "purr_worker_ticket%d", k);
    const char *ticket = task_slot_for(g, ticket_name.data, (type){TY_INT, NULL});
    // Its `priority:`, read once as the call begins: before it waits for room, which is by priority, and before
    // its arguments. Kept in the frame, for each frame it waits. A call that says none is as it was.
    sb can_reserve = {0}, reserve = {0};
    if (call->priority_arg) {
        sb priority_name = {0};
        sb_printf(&priority_name, "purr_worker_level%d", k);
        const char *priority = task_slot_for(g, priority_name.data, (type){TY_INT, NULL});
        hoist_spawns(g, call->priority_arg);
        indent(g, o);
        sb_printf(o, "purr_f->%s = (int32_t)(", priority);
        gen_as(g, o, call->priority_arg, (type){TY_ENUM, g->prog->worker_priority});
        sb_put(o, ");\n");
        sb_printf(&can_reserve, "purr_worker_can_reserve_at(purr_l->purr_workers, (uint32_t)purr_f->%s)", priority);
        sb_printf(&reserve, "purr_worker_reserve_at(&purr_l->purr_workers, purr_l->purr_worker_jobs, (uint32_t)purr_f->%s)", priority);
    } else {
        sb_put(&can_reserve, "purr_worker_can_reserve(purr_l->purr_workers)");
        sb_put(&reserve, "purr_worker_reserve(&purr_l->purr_workers, purr_l->purr_worker_jobs)");
    }
    line(g, o, "purr_f->%s = 0;", ticket);
    line(g, o, "purr_worker_resume%d:;", k);
    line(g, o, "if (!purr_f->%s) {", ticket);
    g->indent++;
    if (waits) line(g, o, "if (!%s) {", can_reserve.data);
    else {
        line(g, o, "purr_f->%s = (int32_t)%s;", ticket, reserve.data);
        line(g, o, "if (!purr_f->%s) {", ticket);
    }
    g->indent++;
    gen_spill_live(g);
    line(g, o, "purr_f->purr_state = %d;", k);
    line(g, o, "return purr_l->purr_frames + 1;");
    g->indent--;
    line(g, o, "}");
    const int mark = task_mark(g);
    const char **inputs = NULL;
    if ((grids && ordered) || waits) {
        // Freeze each argument in written order. A grid captured before a later
        // await belongs to a hidden frame slot until the invocation is ready.
        inputs = arena_alloc(sizeof *inputs * (size_t)call->args.count);
        for (int turn = 0; turn < call->args.count; turn++) {
            const int i = arg_in_turn(call, turn);
            expr *arg = call->args.items[i];
            const type input = fn->params.items[i].type;
            const char *temp = made_up(g, "worker_input");
            inputs[i] = temp;
            hoist_spawns(g, arg);
            indent(g, o);
            sb_printf(o, "%s %s = ", c_type(input), temp);
            if (input.kind == TY_GRID) {
                sb_put(o, "purr_worker_grid_capture(");
                gen_as(g, o, arg, input);
                sb_printf(o, ", &%s, purr_heaps_of(&purr_l->heap, 0u), PURR_IN_LOCAL);\n", grid_shape_name(input.decl));
                line(g, o, "purr_f->%s = %s;", task_slot_for(g, temp, input), temp);
            } else {
                gen_value_of(g, o, arg, input);
                sb_put(o, ";\n");
            }
            task_declare(g, temp, input);
        }
    } else hoist_arguments(g, call);
    if (waits) {
        // Restoring a frame abandons transient reservations. Arguments already
        // evaluated before a later await stay in its frame and are not replayed.
        const int r = ++t->points;
        line(g, o, "purr_worker_submit%d:;", r);
        line(g, o, "if (!purr_f->%s) {", ticket);
        g->indent++;
        line(g, o, "purr_f->%s = (int32_t)%s;", ticket, reserve.data);
        line(g, o, "if (!purr_f->%s) {", ticket);
        g->indent++;
        gen_spill_live(g);
        line(g, o, "purr_f->purr_state = %d;", r);
        line(g, o, "return purr_l->purr_frames + 1;");
        g->indent--;
        line(g, o, "}");
        g->indent--;
        line(g, o, "}");
        line(g, o, "if (0) {");
        line(g, o, "purr_resume%d:;", r);
        g->indent++;
        gen_reload_live(g);
        line(g, o, "goto purr_worker_submit%d;", r);
        g->indent--;
        line(g, o, "}");
    }
    indent(g, o);
    sb_printf(o, "purr_worker_begin_%s(purr_l, (uint32_t)purr_f->%s", routine_cname(fn), ticket);
    for (int i = 0; i < call->args.count; i++) {
        sb_put(o, ", ");
        if (inputs) sb_put(o, inputs[i]);
        else gen_as(g, o, call->args.items[i], call->arg_want.items[i]);
    }
    sb_put(o, ");\n");
    if (inputs) {
        for (int i = 0; i < call->args.count; i++) {
            const type input = fn->params.items[i].type;
            if (input.kind != TY_GRID) continue;
            line(g, o, "purr_grid_release(&purr_f->%s, &%s, PURR_IN_LOCAL);",
                 task_slot_for(g, inputs[i], input), grid_shape_name(input.decl));
        }
    }
    task_pop(g, mark);
    g->indent--;
    line(g, o, "}");
    if (e->type.kind != TY_VOID) line(g, o, "%s %s;", c_type(e->type), name);
    line(g, o, "if (!purr_worker_take_%s(purr_l, (uint32_t)purr_f->%s%s%s)) {", routine_cname(fn), ticket,
         e->type.kind == TY_VOID ? "" : ", &", e->type.kind == TY_VOID ? "" : name);
    g->indent++;
    gen_spill_live(g);
    line(g, o, "purr_f->purr_state = %d;", k);
    line(g, o, "return purr_l->purr_frames + 1;");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_f->%s = 0;", ticket);
    e->hoisted = e->type.kind == TY_VOID ? "0" : name;
    line(g, o, "if (0) {");
    line(g, o, "purr_resume%d:;", k);
    g->indent++;
    gen_reload_live(g);
    line(g, o, "goto purr_worker_resume%d;", k);
    g->indent--;
    line(g, o, "}");
    if (e->type.kind != TY_VOID) task_declare(g, name, e->type);
}

static void gen_frame_workers(gen *g, const task_info *ti)
{
    if (!ti->fn->uses_workers) return;
    const char *name = type_cname(ti->frame);
    sb *o = &g->c;
    for (int forget = 0; forget < 2; forget++) {
        sb_printf(o, "PURR_HELPER void purr_%s_workers_%s(%s *v%s)\n{\n",
                  forget ? "forget" : "reset", name, name, forget ? ", purr_workers *workers" : "");
        for (int k = 0; k < ti->frame->fields.count; k++) {
            const field *f = &ti->frame->fields.items[k];
            if (f->name.len < 18 || memcmp(f->name.ptr, "purr_worker_ticket", 18) != 0) continue;
            if (forget) sb_printf(o, "    purr_worker_forget(workers, (uint32_t)v->%s);\n", field_cname(f));
            sb_printf(o, "    v->%s = 0;\n", field_cname(f));
        }
        for (int i = 0; i < ti->fn->awaits.count; i++) {
            const task_info *child = task_of(g, ti->fn->awaits.items[i]);
            if (!child->fn->uses_workers) continue;
            sb_printf(o, "    purr_%s_workers_%s(&v->purr_await_%s%s);\n",
                      forget ? "forget" : "reset", type_cname(child->frame), task_id(child->fn), forget ? ", workers" : "");
        }
        sb_put(o, "}\n\n");
    }
}

static void gen_reset_worker_tables(gen *g, const char *local, const char *pad, const bool forget)
{
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, true) || !ti->fn->uses_workers) continue;
        const char *id = task_id(ti->fn);
        sb *o = &g->c;
        sb_printf(o, "%sfor (uint32_t i = 0; i < %s->purr_tasks_%s.count; i++) {\n", pad, local, id);
        sb_printf(o, "%s    purr_task_%s *task = purr_table_cell(&%s->purr_tasks_%s, &purr_columns_tasks_%s, i, 0);\n", pad, id, local, id, id);
        if (forget) sb_printf(o, "%s    purr_forget_workers_%s(&task->frame, %s->purr_workers);\n", pad, type_cname(ti->frame), local);
        else sb_printf(o, "%s    purr_reset_workers_%s(&task->frame);\n", pad, type_cname(ti->frame));
        sb_printf(o, "%s}\n", pad);
    }
}
