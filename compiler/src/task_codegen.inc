// First-class task identities are world values. Only indices/generations enter
// frames, snapshots or network bytes; result tables retain ordinary owned values.
static const char *task_side_name(const bool local) { return local ? "local" : "match"; }

static const char *task_store_name(const gen *g, const bool local)
{
    return type_cname(g->prog->task_slots[local]);
}

static const char *task_slot_name(const gen *g, const bool local)
{
    return c_type(list_elem(g->prog->task_slots[local]->fields.items[0].type.decl));
}

static uint64_t task_code(const decl *fn)
{
    const char *name = task_id(fn);
    uint64_t h = UINT64_C(14695981039346656037);
    for (const char *p = name; *p; p++) h = (h ^ (uint8_t)*p) * UINT64_C(1099511628211);
    return (h & INT64_MAX) | 1u;
}

static void gen_task_waiting(gen *g, const task_info *ti)
{
    if ((!g->prog->task_slots[0] && !g->prog->task_slots[1]) || task_is_completion(ti->fn)) return;
    sb *o = &g->c;
    sb_printf(o, "PURR_HELPER bool purr_task_waiting_%s(const %s *f, int64_t *id, int32_t *slot)\n{\n"
                 "    if (f->purr_waiting_id) { *id = f->purr_waiting_id; *slot = f->purr_waiting_slot; return true; }\n",
              type_cname(ti->frame), type_cname(ti->frame));
    for (int i = 0; i < ti->fn->awaits.count; i++) {
        const task_info *child = task_of(g, ti->fn->awaits.items[i]);
        sb_printf(o, "    if (purr_task_waiting_%s(&f->purr_await_%s, id, slot)) return true;\n",
                  type_cname(child->frame), task_id(child->fn));
    }
    sb_put(o, "    return false;\n}\n\n");
}

// The match's slots as a table looked up by the handle's number: open-addressed, each as near after its own place as the
// ones that came before it leave. `free` is how many are used, and `serial` and `next` nothing
static void gen_task_slots_by_start(gen *g, const char *store, const char *slot)
{
    sb *o = &g->c;
    sb_printf(o, "PURR_HELPER void purr_task_match_room(purr_world *w, const int32_t least)\n{\n"
                 "    int32_t room = 8;\n"
                 "    while (room < least) room *= 2;\n"
                 "    const int32_t had = purr_list_count(w->%s.slots);\n"
                 "    %s *kept = purr_alloc((size_t)(had ? had : 1) * sizeof *kept);\n"
                 "    for (int32_t i = 0; i < had; i++) kept[i] = *(const %s *)purr_list_at(w->%s.slots, i, sizeof *kept);\n"
                 "    purr_list_release(&w->%s.slots, PURR_IN_MATCH); // (A new one's are zeros)\n"
                 "    purr_list_resize(&w->%s.slots, room, sizeof *kept, PURR_IN_MATCH);\n"
                 "    w->%s.free = 0;\n"
                 "    for (int32_t i = 0; i < had; i++) {\n"
                 "        if (!kept[i].id) continue;\n"
                 "        int32_t at = (int32_t)(uint64_t)kept[i].id & (room - 1);\n"
                 "        while (((const %s *)purr_list_at(w->%s.slots, at, sizeof *kept))->id) at = (at + 1) & (room - 1);\n"
                 "        *(%s *)purr_list_at_mut(w->%s.slots, at, sizeof *kept) = kept[i];\n"
                 "        w->%s.free++;\n"
                 "    }\n"
                 "    free(kept);\n}\n\n",
              store, slot, slot, store, store, store, store, slot, store, slot, store, store);
    // (A handle this world has already is one it's told of again, or a tick run again over what's left of it)
    sb_printf(o, "PURR_HELPER void purr_task_match_new(purr_world *w, const int64_t code, const int32_t flags, const int64_t id)\n{\n"
                 "    if (purr_task_match_at(w, id, 0) < 0) {\n"
                 "        const int32_t had = purr_list_count(w->%s.slots), used = w->%s.free;\n"
                 "        if (had > INT32_MAX / 8) purr_out_of_memory();\n"
                 "        if ((had & (had - 1)) || used < 0 || used >= had - had / 4) purr_task_match_room(w, had * 2);\n"
                 "        w->%s.free++;\n"
                 "    }\n"
                 "    const int32_t mask = purr_list_count(w->%s.slots) - 1;\n"
                 "    int32_t at = (int32_t)(uint64_t)id & mask;\n"
                 "    for (int32_t tried = 0;; tried++, at = (at + 1) & mask) {\n"
                 "        const %s *v = purr_list_at(w->%s.slots, at, sizeof *v);\n"
                 "        if (!v->id || v->id == id) break;\n"
                 "        if (tried == mask) purr_out_of_memory();\n"
                 "    }\n"
                 "    *(%s *)purr_list_at_mut(w->%s.slots, at, sizeof(%s)) = (%s){.id = id, .code = code, .row = -1, .state = 1, .flags = flags | 2};\n"
                 "    purr_task_touch();\n}\n\n",
              store, store, store, store, slot, store, slot, store, slot, slot);
    sb_printf(o, "// Gives a slot back: those after it that would be nearer their own place move up\n"
                 "PURR_HELPER void purr_task_match_drop(purr_world *w, const int64_t id)\n{\n"
                 "    int32_t hole = purr_task_match_at(w, id, 0);\n"
                 "    if (hole < 0) return;\n"
                 "    const int32_t mask = purr_list_count(w->%s.slots) - 1;\n"
                 "    for (int32_t i = 0, at = (hole + 1) & mask; i < mask; i++, at = (at + 1) & mask) {\n"
                 "        const %s *v = purr_list_at(w->%s.slots, at, sizeof *v);\n"
                 "        if (!v->id) break;\n"
                 "        if ((((uint32_t)at - (uint32_t)v->id) & (uint32_t)mask) < (((uint32_t)at - (uint32_t)hole) & (uint32_t)mask)) continue;\n"
                 "        const %s moved = *v;\n"
                 "        *(%s *)purr_list_at_mut(w->%s.slots, hole, sizeof moved) = moved;\n"
                 "        hole = at;\n"
                 "    }\n"
                 "    *(%s *)purr_list_at_mut(w->%s.slots, hole, sizeof(%s)) = (%s){0};\n"
                 "    w->%s.free--;\n}\n\n",
              store, slot, store, slot, slot, store, slot, store, slot, slot, store);
}

static void gen_task_store_helpers(gen *g)
{
    sb *o = &g->c;
    // A running task asks around what it awaits whether its handle was cancelled (task_told_to_end), and a handle is
    // cancelled by code on the thread that has its store: so a task that was not cancelled when its step began asks the
    // store again only once this thread has cancelled something since (purr_task_stopping)
    if (g->prog->task_slots[0] || g->prog->task_slots[1])
        sb_put(o, "static _Thread_local uint32_t purr_task_cancels; // Times this thread cancelled a task through its handle\n");
    for (int side = 0; side < 2; side++) {
        const bool local = side != 0;
        if (!g->prog->task_slots[side]) continue;
        const char *s = task_side_name(local), *w = world_type(local), *store = task_store_name(g, local);
        const char *slot = task_slot_name(g, local), *where = world_where(local);
        // A slot made, bound to a row, cancelled or completed is what the match's collector can free next
        // (purr_task_touch, task_trace_codegen.inc); the local world's collects every frame
        const char *touch = local ? "" : "    purr_task_touch();\n";
        sb_printf(o, "PURR_HELPER void purr_task_%s_cancel_work(%s *w, int64_t id, int32_t slot);\n", s, w);
        sb_printf(o, "PURR_HELPER bool purr_task_%s_valid(const %s *w, const %s *v, int32_t slot);\n", s, w, slot);
        sb_put(o, "// Which of the world's slots a handle's is, or -1\n");
        if (handles_by_start(g, local)) {
            sb_printf(o, "PURR_HELPER int32_t purr_task_%s_at(const %s *w, const int64_t id, const int32_t slot)\n{\n"
                         "    (void)slot;\n"
                         "    const int32_t room = w ? purr_list_count(w->%s.slots) : 0; // A power of two\n"
                         "    if (id <= 0) return -1;\n"
                         "    for (int32_t i = 0; i < room; i++) {\n"
                         "        const int32_t at = (int32_t)((uint64_t)id + (uint32_t)i) & (room - 1);\n"
                         "        const %s *v = purr_list_at(w->%s.slots, at, sizeof *v);\n"
                         "        if (v->id == id) return at;\n"
                         "        if (!v->id) return -1;\n"
                         "    }\n"
                         "    return -1;\n}\n\n", s, w, store, slot, store);
        } else {
            sb_printf(o, "PURR_HELPER int32_t purr_task_%s_at(const %s *w, const int64_t id, const int32_t slot)\n{\n"
                         "    if (!w || id <= 0 || slot < 0 || slot >= purr_list_count(w->%s.slots)) return -1;\n"
                         "    const %s *v = purr_list_at(w->%s.slots, slot, sizeof *v);\n"
                         "    return v->id == id ? slot : -1;\n}\n\n", s, w, store, slot, store);
        }
        sb_printf(o, "PURR_HELPER const %s *purr_task_%s_read(const %s *w, const int64_t id, const int32_t slot)\n{\n"
                     "    const int32_t at = purr_task_%s_at(w, id, slot);\n"
                     "    return at < 0 ? NULL : purr_list_at(w->%s.slots, at, sizeof(%s));\n}\n\n", slot, s, w, s, store, slot);
        sb_printf(o, "PURR_HELPER %s *purr_task_%s_mut(%s *w, const int64_t id, const int32_t slot)\n{\n"
                     "    const int32_t at = purr_task_%s_at(w, id, slot);\n"
                     "    return at < 0 ? NULL : purr_list_at_mut(w->%s.slots, at, sizeof(%s));\n}\n\n", slot, s, w, s, store, slot);
        sb_printf(o, "PURR_HELPER int32_t purr_task_%s_status(const %s *w, const int64_t id, const int32_t slot)\n{\n"
                     "    const %s *v = purr_task_%s_read(w, id, slot);\n"
                     "    return v && purr_task_%s_valid(w, v, slot) ? v->state : 3; // A default/stale handle is cancelled.\n}\n\n", s, w, slot, s, s);
        if (handles_by_start(g, local)) gen_task_slots_by_start(g, store, slot);
        else sb_printf(o, "PURR_HELPER void purr_task_%s_new(%s *w, const int64_t code, const int32_t flags, int64_t *id, int32_t *slot)\n{\n"
                     "    %s *store = &w->%s;\n"
                     "    if (store->serial < 0 || store->serial == INT64_MAX) purr_out_of_memory();\n"
                     "    const int64_t serial = ++store->serial;\n"
                     "    %s *v;\n"
                     "    if (store->free) {\n"
                     "        if (store->free < 0 || store->free > purr_list_count(store->slots)) purr_out_of_memory();\n"
                     "        *slot = store->free - 1;\n"
                     "        v = purr_list_at_mut(store->slots, *slot, sizeof *v);\n"
                     "        if (v->id || v->next < 0 || v->next > purr_list_count(store->slots)) purr_out_of_memory();\n"
                     "        store->free = v->next;\n"
                     "    } else {\n"
                     "        *slot = purr_list_count(store->slots);\n"
                     "        if (*slot == INT32_MAX) purr_out_of_memory();\n"
                     "        v = purr_list_add(&store->slots, sizeof *v, %s);\n"
                     "    }\n"
                     "    *v = (%s){.id = serial, .code = code, .row = -1, .state = 1, .flags = flags | 2};\n"
                     "    *id = serial;\n%s}\n\n", s, w, store, store, slot, where, slot, touch);
        sb_printf(o, "PURR_HELPER void purr_task_%s_bind(%s *w, const int64_t id, const int32_t slot, const int32_t row)\n{\n"
                     "    %s *v = purr_task_%s_mut(w, id, slot);\n    if (v) { v->row = row; v->flags &= ~2; }\n%s}\n\n", s, w, slot, s, touch);
        sb_printf(o, "PURR_HELPER void purr_task_%s_cancel(%s *w, const int64_t id, const int32_t slot)\n{\n"
                     "    %s *v = purr_task_%s_mut(w, id, slot);\n"
                     "    if (!v || v->state != 1) return;\n"
                     "    v->state = 3;\n%s"
                     "    purr_task_cancels++;\n"
                     "    purr_task_%s_cancel_work(w, id, slot);\n}\n\n", s, w, slot, s, touch, s);
    }
    if (g->prog->task_slots[0] || g->prog->task_slots[1]) {
        sb_put(o, "typedef struct purr_task_running {\n"
                  "    const purr_world *match; const purr_local *local; int64_t id; int32_t slot;\n"
                  "    uint32_t cancels; // purr_task_cancels as its step began, when its handle was not cancelled\n"
                  "    const void *frame; // Its own, which none of a function it awaits is\n"
                  "} purr_task_running;\n"
                  "static _Thread_local purr_task_running purr_task_running_now;\n"
                  "PURR_HELPER bool purr_task_stopping(void)\n{\n"
                  "    const purr_task_running run = purr_task_running_now;\n"
                  "    if (!run.id || run.cancels == purr_task_cancels) return false;\n");
        if (g->prog->task_slots[1]) sb_put(o, "    if (run.local) return purr_task_local_status(run.local, run.id, run.slot) == 3;\n");
        if (g->prog->task_slots[0]) sb_put(o, "    if (run.match) return purr_task_match_status(run.match, run.id, run.slot) == 3;\n");
        sb_put(o, "    return false;\n}\n\n");
    }
}

// The async function a task's own code is, and in `frame` (where the task's is, or NULL) that one's frame. A function that
// does nothing but await another (`async void ByName() { await Flash(); }`) is that other one by another name: what is
// said of its task is said of the one it awaits.
static const task_info *task_own(const gen *g, const task_info *ti, sb *frame)
{
    for (;;) {
        const decl *fn = ti->fn;
        if (fn->kind != DECL_FUNCTION || fn->waits_each || !fn->body || fn->body->stmts.count != 1) return ti;
        const stmt *only = fn->body->stmts.items[0];
        const expr *call = only->kind == S_EXPR && only->value && only->value->kind == E_AWAIT ? only->value->lhs : NULL;
        if (!call || (call->kind != E_CALL && call->kind != E_METHOD) || call->call != CALL_FUNCTION || !call->method || !call->method->is_async
            || call->method->is_worker || (call->type.kind == TY_STRUCT && call->type.decl->task_handle)) return ti;
        const task_info *next = task_of((gen *)g, call->method);
        if (!next) return ti;
        ti = next;
        if (frame) sb_printf(frame, ".purr_await_%s", task_id(ti->fn));
    }
}

// "its state isn't below zero && ", where a [Coroutine] told to end may first go on to the end of what it awaits
// (task_told_to_end). Nothing for any other task: it ends where it next waits.
static const char *task_ends_where_it_waits(const gen *g, const task_info *ti, const char *frame)
{
    sb own = {0};
    sb_put(&own, frame);
    if (!task_own(g, ti, &own)->fn->waits_each) return "";
    sb_put(&own, ".purr_state >= 0 && ");
    return own.data;
}

static void gen_task_running_enter(gen *g, const task_info *ti, const bool local, const char *frame, const char *pad)
{
    const decl *fn = ti->fn;
    if (!g->prog->task_slots[0] && !g->prog->task_slots[1]) return;
    sb_printf(&g->c, "%sconst purr_task_running purr_running_saved = purr_task_running_now;\n"
                    "%spurr_task_running_now = (purr_task_running){.%s = %s",
              pad, pad, local ? "local" : "match", local ? "purr_l" : "purr_w");
    if (fn->handles_tasks) {
        sb own = {0};
        sb_put(&own, frame);
        task_own(g, ti, &own);
        sb_printf(&g->c, ", .id = %s.purr_handle_id, .slot = %s.purr_handle_slot, .cancels = purr_task_cancels, .frame = &%s", frame, frame, own.data);
    }
    sb_put(&g->c, "};\n");
}

static void gen_task_running_leave(gen *g, const char *pad)
{
    if (g->prog->task_slots[0] || g->prog->task_slots[1])
        sb_printf(&g->c, "%spurr_task_running_now = purr_running_saved;\n", pad);
}

static void gen_task_result_helpers(gen *g)
{
    sb *o = &g->c;
    for (int side = 0; side < 2; side++) {
        const bool local = side != 0;
        if (!g->prog->task_slots[side]) continue;
        const char *s = task_side_name(local), *w = world_type(local), *slot = task_slot_name(g, local);
        const char *same_slot = handles_by_start(g, local) ? "" : " && r->frame.purr_handle_slot == slot";
        sb_printf(o, "PURR_HELPER bool purr_task_%s_valid(const %s *w, const %s *v, const int32_t slot)\n{\n"
                     "    (void)w; (void)slot;\n"
                     "    if (v->state == 3) return false;\n"
                     "    switch (v->code) {\n", s, w, slot);
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            const decl *fn = ti->fn;
            if (!fn->is_async || !fn->handles_tasks || !task_table_in(fn, local)) continue;
            sb_printf(o, "    case INT64_C(%llu): {\n"
                         "        if (v->state == 1 && v->row == -1 && (v->flags & 2)) return true;\n",
                      (unsigned long long)task_code(fn));
            for (int done = 0; done < 2; done++) {
                const char *id = task_id(done ? fn->task_result_store : fn);
                sb_printf(o, "        if (v->state == %d && v->row >= 0 && (uint32_t)v->row < w->purr_tasks_%s.count) {\n"
                             "            const purr_task_%s *r = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, (uint32_t)v->row, 0);\n"
                             "            return r->frame.purr_handle_id == v->id%s%s;\n"
                             "        }\n", done ? 2 : 1, id, id, id, id, same_slot, done ? "" : " && r->task.wake >= 0");
            }
            sb_put(o, "        return false;\n    }\n");
        }
        sb_put(o, "    default: return false;\n    }\n}\n\n");
    }
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        const decl *fn = ti->fn;
        if (!fn->is_async || !fn->handles_tasks || !fn->task_result_store) continue;
        const task_info *completed = task_of(g, fn->task_result_store);
        const char *result_id = task_id(completed->fn);
        for (int side = 0; side < 2; side++) {
            const bool local = side != 0;
            if (!task_table_in(fn, local) || !g->prog->task_slots[side]) continue;
            const char *s = task_side_name(local), *w = world_type(local), *slot = task_slot_name(g, local);
            const char *where = world_where(local);
            const bool owned = handles_by_start(g, local); // Who may be told its result goes by its object (client_waits_codegen.inc)
            sb_printf(o, "PURR_HELPER void purr_task_%s_complete_%s(%s *w, %s *f, const int32_t status%s)\n{\n"
                         "    if (!f->purr_handle_id) return;\n"
                         "    %s *v = purr_task_%s_mut(w, f->purr_handle_id, f->purr_handle_slot);\n"
                         "    if (!v) return;\n%s"
                         "    if (status == PURR_TASK_GONE || v->state == 3) { v->state = 3; v->row = -1; return; }\n"
                         "    %s result = {0};\n"
                         "    result.purr_handle_id = f->purr_handle_id;\n"
                         "    result.purr_handle_slot = f->purr_handle_slot;\n%s",
                      s, task_id(fn), w, type_cname(ti->frame), owned ? ", const purr_entity owner" : "", slot, s, local ? "" : "    purr_task_touch(); // Its task ended: the collector can free it next\n",
                      type_cname(completed->frame), owned ? "    result.purr_owner = owner;\n" : "");
            if (fn->result.kind != TY_VOID) {
                const int indent_before = g->indent;
                g->indent = 1;
                line(g, o, "%s value;", c_type(fn->result));
                gen_reload(g, "value", "f->purr_result", fn->result);
                gen_spill(g, "result.purr_result", "value", fn->result, where);
                g->indent = indent_before;
            }
            sb_printf(o, "    if (w->purr_tasks_%s.count >= INT32_MAX) purr_out_of_memory();\n"
                         "    const uint32_t row = purr_table_add(&w->purr_tasks_%s, &purr_columns_tasks_%s);\n"
                         "    purr_task_%s *out = purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                         "    out->task = (purr_task){.wake = PURR_TASK_DONE};\n    out->frame = result;\n"
                         "    v = purr_task_%s_mut(w, f->purr_handle_id, f->purr_handle_slot);\n"
                         "    v->state = 2; v->row = (int32_t)row;\n}\n\n",
                      result_id, result_id, result_id, result_id, result_id, result_id, s);
        }
    }
    for (int t = 0; t < g->prog->task_handles.count; t++) {
        const decl *handle = g->prog->task_handles.items[t];
        for (int side = 0; side < 2; side++) {
        const bool local = side != 0;
        const bool either = handle->task_origin && handle->task_origin->task_side == TASK_EITHER;
        if (!either && local != handle->task_local) continue;
        if (!g->prog->task_slots[local]) continue;
        const char *s = task_side_name(local), *w = world_type(local), *slot = task_slot_name(g, local);
        const type value = handle->task_value;
        sb_printf(o, "PURR_HELPER int32_t purr_task_take_%s_%s(const %s *w, const int64_t id, const int32_t slot",
                  type_cname(handle), s, w);
        if (value.kind != TY_VOID) sb_printf(o, ", %s *out", c_type(value));
        sb_put(o, ")\n{\n");
        if (value.kind != TY_VOID) sb_put(o, "    (void)out;\n");
        sb_printf(o, "    const %s *v = purr_task_%s_read(w, id, slot);\n"
                     "    if (!v || !purr_task_%s_valid(w, v, slot)) return -1;\n    if (v->state != 2) return 0;\n"
                     "    switch (v->code) {\n", slot, s, s);
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            const decl *fn = ti->fn;
            if (!fn->is_async || !fn->handles_tasks || !fn->task_result_store || !task_table_in(fn, local)
                || fn->result.kind != value.kind || fn->result.decl != value.decl) continue;
            const task_info *completed = task_of(g, fn->task_result_store);
            const char *id = task_id(completed->fn);
            sb_printf(o, "    case INT64_C(%llu): {\n"
                         "        if (v->row < 0 || (uint32_t)v->row >= w->purr_tasks_%s.count) return -1;\n"
                         "        const purr_task_%s *r = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, (uint32_t)v->row, 0);\n"
                         "        if (r->frame.purr_handle_id != id || r->frame.purr_handle_slot != slot) return -1;\n",
                      (unsigned long long)task_code(fn), id, id, id, id);
            if (value.kind != TY_VOID) {
                const int indent_before = g->indent;
                g->indent = 2;
                gen_reload(g, "(*out)", "r->frame.purr_result", value);
                g->indent = indent_before;
            }
            sb_put(o, "        return 1;\n    }\n");
        }
        sb_put(o, "    default: return -1;\n    }\n}\n\n");
        }
    }
    for (int side = 0; side < 2; side++) {
        const bool local = side != 0;
        if (!g->prog->task_slots[side]) continue;
        const char *s = task_side_name(local), *w = world_type(local), *slot = task_slot_name(g, local);
        sb_printf(o, "PURR_HELPER void purr_task_%s_cancel_work(%s *w, const int64_t id, const int32_t slot)\n{\n"
                     "    const %s *v = purr_task_%s_read(w, id, slot);\n"
                     "    if (!v || v->row < 0) return;\n    switch (v->code) {\n", s, w, slot, s);
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            const decl *fn = ti->fn;
            if (!fn->is_async || !fn->handles_tasks || !task_table_in(fn, local)) continue;
            const char *id = task_id(fn);
            sb_printf(o, "    case INT64_C(%llu): {\n"
                         "        if ((uint32_t)v->row >= w->purr_tasks_%s.count) return;\n"
                         "        purr_task_%s *r = purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, (uint32_t)v->row, 0);\n"
                         "        if (r->frame.purr_handle_id != id || r->frame.purr_handle_slot != slot) return;\n",
                      (unsigned long long)task_code(fn), id, id, id, id);
            if (local && fn->uses_workers)
                sb_printf(o, "        purr_forget_workers_%s(&r->frame, w->purr_workers);\n", type_cname(ti->frame));
            if (local && fn->uses_io)
                sb_printf(o, "        purr_forget_io_%s(&r->frame, w->purr_io);\n", type_cname(ti->frame));
            if (!local) sb_printf(o, "        purr_waits_stop(w, &purr_match_tasks, %du, (uint32_t)v->row); // The next pass ends it\n", i);
            sb_put(o, "        return;\n    }\n");
        }
        sb_put(o, "    default: return;\n    }\n}\n\n");
    }
}

static void gen_task_handle_await(gen *g, expr *e, const char *name)
{
    sb *o = &g->c;
    const decl *handle = e->lhs->type.decl;
    const bool local = task_handle_local(g, handle);
    const int mark = task_mark(g);
    const char *value = made_up(g, "awaiting_task");
    hoist_spawns(g, e->lhs);
    indent(g, o);
    sb_printf(o, "%s %s = ", c_type(e->lhs->type), value);
    gen_expr(g, o, e->lhs);
    sb_put(o, ";\n");
    task_declare(g, value, e->lhs->type);
    const int k = ++g->task->points;
    const bool tick = g->task->info->fn->waits_each;
    if (tick) line(g, o, "bool purr_at_once%d = true;", k);
    line(g, o, "purr_task_handle_resume%d:;", k);
    line(g, o, "purr_f->purr_waiting_id = %s.purr_id;", value);
    line(g, o, "purr_f->purr_waiting_slot = %s.purr_slot;", value);
    if (e->type.kind != TY_VOID) line(g, o, "%s %s;", c_type(e->type), name);
    const char *status = made_up(g, "task_status");
    line(g, o, "const int32_t %s = purr_task_take_%s_%s(%s, %s.purr_id, %s.purr_slot%s%s);", status,
         type_cname(handle), task_side_name(local), local ? "purr_l" : "purr_w", value, value,
         e->type.kind == TY_VOID ? "" : ", &", e->type.kind == TY_VOID ? "" : name);
    line(g, o, "if (%s < 0) return PURR_TASK_GONE;", status);
    line(g, o, "if (!%s) {", status);
    g->indent++;
    gen_spill_live(g);
    if (g->wait_values && !g->task->local) g->task->info->points.items[k - 1].waits_for = task_slot_for(g, value, e->lhs->type);
    line(g, o, "purr_f->purr_state = %d;", k);
    line(g, o, "return %s;", g->task->local ? "purr_l->purr_frames" : "purr_w->Time.tick");
    g->indent--;
    line(g, o, "}");
    line(g, o, "purr_f->purr_waiting_id = 0;");
    line(g, o, "purr_f->%s = (%s){0};", task_slot_for(g, value, e->lhs->type), c_type(e->lhs->type));
    line(g, o, "if (0) {");
    line(g, o, "purr_resume%d:;", k);
    g->indent++;
    gen_reload_live(g);
    if (tick) line(g, o, "purr_at_once%d = false;", k);
    line(g, o, "goto purr_task_handle_resume%d;", k);
    g->indent--;
    line(g, o, "}");
    task_pop(g, mark);
    if (tick) { // Done before this waited for it
        const int after = ++g->task->points;
        line(g, o, "if (purr_at_once%d) {", k);
        g->indent++;
        gen_wait_a_tick(g, after);
        g->indent--;
        line(g, o, "}");
        gen_waited_a_tick(g, after);
    }
    e->hoisted = e->type.kind == TY_VOID ? "0" : name;
    if (e->type.kind != TY_VOID) task_declare(g, name, e->type);
}
