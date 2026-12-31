// Task results are retained by reachable handles, including handles in another
// task's result. Both the value walk and the task graph use explicit worklists:
// recursive value types and result cycles never recurse on the C stack.
typedef struct task_trace_type { type value; bool live; } task_trace_type;
typedef VEC(task_trace_type) task_trace_types;

static int task_trace_index(task_trace_types *types, const type t)
{
    if (!t.decl) return -1;
    switch (t.kind) {
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: case TY_INPUT:
    case TY_ARRAY: case TY_LIST: case TY_MAP: case TY_SET: case TY_GRID: case TY_OPTIONAL: case TY_FAILABLE: break;
    default: return -1;
    }
    if (t.kind == TY_STRUCT && t.decl->is_shared) return -1; // Each object is a root of its own, however many places have it
    for (int i = 0; i < types->count; i++)
        if (types->items[i].value.kind == t.kind && types->items[i].value.decl == t.decl) return i;
    const int i = types->count;
    const task_trace_type item = {t, t.decl->task_handle};
    vec_push(*types, item);
    if (!t.decl->task_handle)
        for (int k = 0; k < t.decl->fields.count; k++) task_trace_index(types, t.decl->fields.items[k].type);
    return i;
}

static int task_trace_live(task_trace_types *types, const type t)
{
    const int i = task_trace_index(types, t);
    return i >= 0 && types->items[i].live ? i : -1;
}

static void gen_task_trace_push(gen *g, task_trace_types *types, const type t, const char *address)
{
    const int i = task_trace_live(types, t);
    if (i >= 0) sb_printf(&g->c, "        purr_task_trace_push(trace, %s, %du);\n", address, i);
}

static void gen_task_trace_root(gen *g, task_trace_types *types, const type t, const char *address, const char *side)
{
    const int i = task_trace_live(types, t);
    if (i >= 0) sb_printf(&g->c, "    purr_task_%s_trace(w, &trace, %s, %du);\n", side, address, i);
}

// Whether a value of type `t` holds a match task's handle (Task<T>) anywhere in it: a field, an element, a key, a
// value, a cell, through any depth of them. The collector traces exactly these (task_trace_live), from both worlds'
// types; the match's handles are what its collector frees.
typedef VEC(const decl *) task_held_seen;

static bool task_held_walk(const type t, task_held_seen *seen)
{
    const decl *d = t.decl;
    if (!d) return false;
    switch (t.kind) {
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: case TY_INPUT:
    case TY_ARRAY: case TY_LIST: case TY_MAP: case TY_SET: case TY_GRID: case TY_OPTIONAL: case TY_FAILABLE: break;
    default: return false;
    }
    if (d->task_handle) return !d->task_local || (d->task_origin && d->task_origin->task_side == TASK_EITHER);
    for (int i = 0; i < seen->count; i++) {
        if (seen->items[i] == d) return false;
    }
    vec_push(*seen, d);
    for (int k = 0; k < d->fields.count; k++) {
        if (task_held_walk(d->fields.items[k].type, seen)) return true;
    }
    return false;
}

static bool holds_match_task(const gen *g, const type t)
{
    if (!g->prog->task_slots[0]) return false;
    task_held_seen seen = {0}; // (In the compiler's arena, as every VEC is)
    return task_held_walk(t, &seen);
}

// Whether any archetype of the match stores a component that holds a match task's handle: a destroy of any entity
// can then take one away
static bool match_stores_tasks(const gen *g)
{
    for (int c = 0; c < g->prog->components.count; c++) {
        const decl *d = g->prog->components.items[c];
        if (!d->is_local && holds_match_task(g, (type){TY_COMPONENT, (decl *)d})) return true;
    }
    return false;
}

// What a call that takes something away from a place that may hold a match task's handle runs first:
// a list's, a map's or a grid's method that changes it, a World's
// Set or TryGet, an `out` argument, and a C function handed such a value `mut` or `out`. A function of the game's own
// says so itself, where its own statements write.
static bool task_touch_call(const gen *g, const expr *e)
{
    if (!g->prog->task_slots[0] || !e || (e->kind != E_METHOD && e->kind != E_CALL)) return false;
    switch (e->call) {
    case CALL_LIST:
        if (str_eq_c(e->name, "Contains") || str_eq_c(e->name, "IndexOf")) return false;
        return e->type_decl && holds_match_task(g, (type){TY_LIST, e->type_decl});
    case CALL_MAP:
        if (str_eq_c(e->name, "Has") || str_eq_c(e->name, "Get")) return false;
        return e->type_decl && holds_match_task(g, (type){e->type_decl->is_set ? TY_SET : TY_MAP, e->type_decl});
    case CALL_GRID:
        if (str_eq_c(e->name, "Copy")) return false;
        return e->type_decl && holds_match_task(g, (type){TY_GRID, e->type_decl});
    case CALL_WORLD:
        return (str_eq_c(e->name, "Set") || str_eq_c(e->name, "TryGet")) && e->type_decl
            && holds_match_task(g, (type){TY_COMPONENT, e->type_decl});
    default: break;
    }
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        if ((arg->is_out || (i < 32 && (e->arg_out & (1u << i)))) && holds_match_task(g, arg->type)) return true;
    }
    if ((e->call == CALL_FUNCTION || e->call == CALL_METHOD) && e->method && e->method->is_extern) {
        for (int i = 0; i < e->args.count && i < e->method->params.count; i++) {
            const param *p = &e->method->params.items[i];
            if ((p->mode == PARAM_MUT || p->is_out) && holds_match_task(g, p->type)) return true;
        }
    }
    return false;
}

// The collector of the match's handles runs every tick where something it can't follow may hold one: a C system
// that writes such a component or singleton, an input that holds one (the host writes inputs), a sharded game (it has
// no match handles), a worker of the match's whose last handle going cancels it
static bool task_collect_every_tick(const gen *g)
{
    const program *p = g->prog;
    if (sharded(g) || (p->input && holds_match_task(g, (type){TY_INPUT, p->input}))) return true;
    for (int i = 0; i < p->systems.count; i++) {
        const decl *sys = p->systems.items[i];
        if (!sys->extern_system) continue;
        for (int k = 0; k < sys->params.count; k++) {
            if (sys->params.items[k].mode == PARAM_MUT && holds_match_task(g, sys->params.items[k].type)) return true;
        }
    }
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (fn->is_async && fn->worker_adapter && task_table_in(fn, false)) return true;
    }
    return false;
}

// The match's collector runs only in a tick after which it can have something to free, which is what one of a
// short list of events leaves; each runs purr_task_touch. The
// world keeps which count of them its collector last saw (purr_task_seen, in no hash and no bytes), and the
// count is the process's, so a write in any world, or one a function makes without knowing which world it's
// in, runs every world's collector once more. Bit 0 is set by a touch and taken in by the next collector to
// look, which counts it in the bits above in the same atomic step: a world that touched then sees a count it
// hasn't seen, whichever collector took it in.
static void gen_task_touch(gen *g)
{
    if (!g->prog->task_slots[0]) return;
    sb_put(&g->c, "// Something that can leave the match's handles' collector something to free was done (bit 0), and how many\n"
                  "// times that was taken in (above it): purr_task_match_collect\n"
                  "static uint64_t purr_task_touches = 2;\n"
                  "PURR_HELPER void purr_task_touch(void)\n{\n"
                  "    if (!(__atomic_load_n(&purr_task_touches, __ATOMIC_RELAXED) & 1u)) __atomic_fetch_or(&purr_task_touches, 1u, __ATOMIC_RELAXED);\n}\n\n"
                  "PURR_HELPER uint64_t purr_task_fold(void)\n{\n"
                  "    uint64_t v = __atomic_load_n(&purr_task_touches, __ATOMIC_RELAXED);\n"
                  "    while ((v & 1u) && !__atomic_compare_exchange_n(&purr_task_touches, &v, v + 1u, false, __ATOMIC_RELAXED, __ATOMIC_RELAXED)) {}\n"
                  "    return (v & 1u) ? v + 1u : v;\n}\n\n"
                  "bool purr_tasks_checking(void); // (purr/tasks.h)\n\n"
                  "#ifdef PURR_TASKS_COUNTS\n"
                  "// A measure's (compiler/tests/e2e/task_costs_test.c): how many times the collector went through the handles,\n"
                  "// and how many slots it looked at; set, it goes through them every tick, as it did before it knew when\n"
                  "uint64_t purr_task_sweeps, purr_task_swept;\nbool purr_task_sweep_every;\n"
                  "#endif\n\n");
}

static void gen_task_collect(gen *g, const char *store, const char *slot);

static void gen_task_trace(gen *g)
{
    program *p = g->prog;
    if (!p->task_slots[0] && !p->task_slots[1]) return;
    task_trace_types types = {0};
    for (int i = 0; i < p->singletons.count; i++) {
        decl *d = p->singletons.items[i];
        if (d != p->task_slots[0] && d != p->task_slots[1]) task_trace_index(&types, (type){TY_SINGLETON, d});
    }
    for (int i = 0; i < p->components.count; i++) task_trace_index(&types, (type){TY_COMPONENT, p->components.items[i]});
    for (int i = 0; i < p->local_parts.count; i++) task_trace_index(&types, (type){TY_STRUCT, p->local_parts.items[i]});
    if (p->input) task_trace_index(&types, (type){TY_INPUT, p->input});
    for (int i = 0; i < p->shared_structs.count; i++) {
        for (int k = 0; k < p->shared_structs.items[i]->fields.count; k++) task_trace_index(&types, p->shared_structs.items[i]->fields.items[k].type);
    }
    for (int i = 0; i < g->tasks.count; i++) task_trace_index(&types, (type){TY_STRUCT, g->tasks.items[i].frame});
    for (bool changed = true; changed;) {
        changed = false;
        for (int i = 0; i < types.count; i++) {
            if (types.items[i].live) continue;
            const decl *d = types.items[i].value.decl;
            for (int k = 0; k < d->fields.count; k++) {
                const int child = task_trace_index(&types, d->fields.items[k].type);
                if (child >= 0 && types.items[child].live) types.items[i].live = changed = true;
            }
        }
    }
    sb *o = &g->c;
    sb_put(o, "typedef struct purr_task_trace_node { const void *value; uint32_t type; } purr_task_trace_node;\n"
              "typedef struct purr_task_trace {\n"
              "    purr_task_trace_node *nodes; size_t count, room;\n"
              "    uint8_t *marked; int32_t *pending; int32_t slots, used;\n"
              "} purr_task_trace;\n"
              "PURR_HELPER void purr_task_trace_push(purr_task_trace *trace, const void *value, uint32_t type)\n{\n"
              "    if (trace->count == trace->room) {\n"
              "        size_t room = trace->room ? trace->room * 2u : 32u;\n"
              "        if (room <= trace->room || room > SIZE_MAX / sizeof *trace->nodes) purr_out_of_memory();\n"
              "        void *nodes = realloc(trace->nodes, room * sizeof *trace->nodes);\n"
              "        if (!nodes) purr_out_of_memory();\n"
              "        trace->nodes = nodes; trace->room = room;\n"
              "    }\n"
              "    trace->nodes[trace->count++] = (purr_task_trace_node){value, type};\n}\n\n");
    for (int side = 0; side < 2; side++) {
        const bool local = side != 0;
        if (!p->task_slots[side]) continue;
        const char *s = task_side_name(local), *w = world_type(local), *store = task_store_name(g, local);
        const char *slot = task_slot_name(g, local), *where = world_where(local);
        const bool by_start = handles_by_start(g, local);
        sb_printf(o, "PURR_HELPER void purr_task_%s_mark(const %s *w, purr_task_trace *trace, int64_t id, int32_t slot)\n{\n"
                     "    const int32_t index = purr_task_%s_at(w, id, slot);\n"
                     "    if (index < 0 || index >= trace->slots || trace->marked[index]) return;\n"
                     "    trace->marked[index] = 1; trace->pending[trace->used++] = index;\n}\n\n", s, w, s);
        sb_printf(o, "PURR_HELPER void purr_task_%s_trace(const %s *w, purr_task_trace *trace, const void *root, uint32_t type)\n{\n"
                     "    (void)w;\n"
                     "    purr_task_trace_push(trace, root, type);\n"
                     "    while (trace->count) {\n"
                     "        const purr_task_trace_node node = trace->nodes[--trace->count];\n"
                     "        switch (node.type) {\n", s, w);
        for (int i = 0; i < types.count; i++) {
            const type t = types.items[i].value;
            if (!types.items[i].live) continue;
            sb_printf(o, "        case %du: {\n        const %s *v = node.value; (void)v;\n", i, c_type(t));
            if (t.decl->task_handle) {
                if (t.decl->task_local == local || (t.decl->task_origin && t.decl->task_origin->task_side == TASK_EITHER))
                    sb_printf(o, "        purr_task_%s_mark(w, trace, v->purr_id, v->purr_slot);\n", s);
            } else if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) {
                const bool list = t.kind == TY_LIST;
                sb entry_name = {0}; sb_printf(&entry_name, "purr_map%d_entry", t.decl->index);
                const char *entry = list ? elem_ctype(list_elem(t.decl)) : entry_name.data;
                sb_printf(o, "        for (int32_t i = 0; i < purr_list_count(%s); i++) {\n"
                             "            const %s *entry = purr_list_at(%s, i, sizeof *entry);\n", list ? "*v" : "v->entries", entry, list ? "*v" : "v->entries");
                if (list) gen_task_trace_push(g, &types, list_elem(t.decl), "entry");
                else {
                    sb_put(o, "            if (!purr_map_live(entry)) continue;\n");
                    gen_task_trace_push(g, &types, t.decl->fields.items[0].type, "&entry->key");
                    if (!t.decl->is_set) gen_task_trace_push(g, &types, t.decl->fields.items[1].type, "&entry->value");
                }
                sb_put(o, "        }\n");
            } else if (t.kind == TY_ARRAY) {
                sb_printf(o, "        for (int32_t i = 0; i < %d; i++) {\n", t.decl->array_length);
                gen_task_trace_push(g, &types, t.decl->fields.items[0].type, "&v->at[i]");
                sb_put(o, "        }\n");
            } else if (t.kind == TY_GRID) {
                sb_printf(o, "        const purr_grid_dir *dir = purr_grid_dir_of(*v);\n"
                             "        if (dir) for (uint32_t i = 0; i < dir->records; i++) {\n"
                             "            const uint8_t *cells = purr_grid_chunk_at(purr_heap_read(purr_handle_where(v->at)), purr_grid_records(dir)[i].block);\n"
                             "            for (uint32_t j = 0; j < purr_grid_chunk_bytes(&%s); j += sizeof(%s)) {\n", grid_shape_name(t.decl), elem_ctype(t.decl->fields.items[0].type));
                gen_task_trace_push(g, &types, t.decl->fields.items[0].type, "cells + j");
                sb_put(o, "            }\n        }\n");
            } else {
                for (int k = 0; k < t.decl->fields.count; k++) {
                    const field *f = &t.decl->fields.items[k];
                    sb address = {0}; sb_printf(&address, "&v->%s", field_cname(f));
                    gen_task_trace_push(g, &types, f->type, address.data);
                }
            }
            sb_put(o, "        break;\n        }\n");
        }
        sb_put(o, "        default: break;\n        }\n    }\n}\n\n");
        // The match's is the sweep its collect runs when it must (below); the local world's runs every frame
        sb_printf(o, "static void purr_task_%s_%s(%s *w)\n{\n"
                     "    const int32_t slots = purr_list_count(w->%s.slots);\n"
                     "%s"
                     "    if (!slots) return;\n"
                     "    if ((uint64_t)(uint32_t)slots > SIZE_MAX / sizeof(int32_t)) purr_out_of_memory();\n"
                     "    purr_task_trace trace = {.slots = slots};\n"
                     "    trace.marked = calloc((size_t)slots, 1); trace.pending = malloc((size_t)slots * sizeof(int32_t));\n"
                     "    if (!trace.marked || !trace.pending) purr_out_of_memory();\n"
                     "    for (int32_t i = 0; i < slots; i++) {\n"
                     "        const %s *slot = purr_list_at(w->%s.slots, i, sizeof *slot);\n"
                     "        if (slot->id && slot->state != 3 && !purr_task_%s_valid(w, slot, i)) {\n"
                     "            %s *dead = purr_list_at_mut(w->%s.slots, i, sizeof *dead);\n"
                     "            dead->state = 3; dead->row = -1;\n"
                     "%s"
                     "        }\n"
                     "    }\n", s, local ? "collect" : "sweep", w, store,
                  local ? "" : "#ifdef PURR_TASKS_COUNTS\n    purr_task_sweeps++;\n    purr_task_swept += (uint64_t)(uint32_t)slots;\n#endif\n",
                  slot, store, s, slot, store,
                  // Whichever task was its is cancelled now, and nothing says which: the next pass asks each
                  !local && match_waits(g) ? "            purr_waits_free(&w->purr_waiting);\n" : "");
        for (int i = 0; i < p->singletons.count; i++) {
            const decl *d = p->singletons.items[i];
            if (d->is_local != local || d == p->task_slots[side]) continue;
            sb address = {0}; sb_printf(&address, "&w->%s", type_cname(d));
            gen_task_trace_root(g, &types, (type){TY_SINGLETON, (decl *)d}, address.data, s);
        }
        for (int a = 0; a < p->archetypes.count; a++) {
            if (arch_local(g, a) != local) continue;
            for (int c = 0; c < p->components.count; c++) {
                const decl *d = p->components.items[c];
                const type t = {TY_COMPONENT, (decl *)d};
                if (!arch_stores(g, a, c) || task_trace_live(&types, t) < 0) continue;
                sb_printf(o, "    for (uint32_t row = 0; row < w->%s.count; row++) {\n", arch_name(g, a));
                sb_printf(o, "        if (purr_row_gone(%s)) continue; // A hole (purr_table_remove)\n", arch_cell(g, "w", a, 0, "purr_entity", "row", false));
                if (comp_sparse(g, c)) sb_printf(o, "        if (!%s) continue;\n", presence_cell(g, "w", a, c, "row", false));
                sb_printf(o, "        %s value; %s;\n", type_cname(d), comp_take(g, "w", a, c, "row", "value"));
                gen_task_trace_root(g, &types, t, "&value", s);
                sb_put(o, "    }\n");
            }
        }
        for (int i = 0; (!local || p->local_objects) && i < p->shared_structs.count; i++) { // (This machine's has its own of them)
            const decl *d = p->shared_structs.items[i];
            const char *name = type_cname(d);
            bool any = false;
            for (int k = 0; k < d->fields.count; k++) any |= task_trace_live(&types, d->fields.items[k].type) >= 0;
            if (!any) continue;
            sb_printf(o, "    for (uint32_t id = 1; id <= w->purr_stores[%du].count; id++) {\n"
                         "        if (!purr_objects_is_alive(&w->purr_stores[%du], &purr_objects_desc_%s, id)) continue;\n", i, i, name);
            for (int k = 0; k < d->fields.count; k++) {
                sb address = {0};
                sb_printf(&address, "purr_sref_%s_%s(&w->purr_stores[%du], (%s){id})", name, field_cname(&d->fields.items[k]), i, name);
                gen_task_trace_root(g, &types, d->fields.items[k].type, address.data, s);
            }
            sb_put(o, "    }\n");
        }
        for (int i = 0; local && i < p->local_parts.count; i++) {
            const decl *d = p->local_parts.items[i];
            const type t = {TY_STRUCT, (decl *)d};
            if (d->kind != DECL_COMPONENT || task_trace_live(&types, t) < 0) continue;
            sb_printf(o, "    for (uint32_t row = 0; row < w->%s.rows.count; row++) {\n", fields_table(d));
            sb address = {0}; sb_printf(&address, "purr_attached_get(&w->%s, %s, row)", fields_table(d), fields_columns(d));
            gen_task_trace_root(g, &types, t, address.data, s);
            sb_put(o, "    }\n");
        }
        if (!local && p->input && task_trace_live(&types, (type){TY_INPUT, p->input}) >= 0) {
            sb_put(o, "    for (size_t i = 0; i < sizeof w->inputs / sizeof w->inputs[0]; i++) {\n");
            gen_task_trace_root(g, &types, (type){TY_INPUT, p->input}, "&w->inputs[i]", s);
            gen_task_trace_root(g, &types, (type){TY_INPUT, p->input}, "&w->previous_inputs[i]", s);
            sb_put(o, "    }\n");
        }
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            const decl *fn = ti->fn;
            if (task_is_completion(fn) || !task_table_in(fn, local)) continue;
            const char *id = task_id(fn);
            sb_printf(o, "    for (uint32_t row = 0; row < w->purr_tasks_%s.count; row++) {\n"
                         "        const purr_task_%s *value = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                         "        if (value->task.wake < 0) continue;\n", id, id, id, id);
            if (fn->worker_adapter) sb_put(o, "        continue; // A worker's consumers root its input frame.\n");
            else {
                if (fn->handles_tasks) sb_printf(o, "        purr_task_%s_mark(w, &trace, value->frame.purr_handle_id, value->frame.purr_handle_slot);\n", s);
                gen_task_trace_root(g, &types, (type){TY_STRUCT, ti->frame}, "&value->frame", s);
            }
            sb_put(o, "    }\n");
        }
        sb_put(o, "    for (int32_t head = 0; head < trace.used; head++) {\n");
        sb_printf(o, "        const %s *slot = purr_list_at(w->%s.slots, trace.pending[head], sizeof *slot);\n"
                     "        if (slot->row < 0) continue;\n        switch (slot->code) {\n", slot, store);
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            const decl *fn = ti->fn;
            if (!fn->is_async || !fn->handles_tasks || !task_table_in(fn, local)) continue;
            sb_printf(o, "        case INT64_C(%llu): {\n", (unsigned long long)task_code(fn));
            for (int completed = 0; completed < 2; completed++) {
                const task_info *target = completed ? task_of(g, fn->task_result_store) : ti;
                const char *id = task_id(target->fn);
                sb_printf(o, "            if (slot->state == %d && (uint32_t)slot->row < w->purr_tasks_%s.count) {\n"
                             "                const purr_task_%s *value = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, (uint32_t)slot->row, 0);\n"
                             "                if (value->frame.purr_handle_id == slot->id%s) {\n", completed ? 2 : 1, id, id, id, id,
                          by_start ? "" : " && value->frame.purr_handle_slot == trace.pending[head]");
                gen_task_trace_root(g, &types, (type){TY_STRUCT, target->frame}, "&value->frame", s);
                sb_put(o, "                }\n            }\n");
            }
            sb_put(o, "            break;\n        }\n");
        }
        sb_put(o, "        default: break;\n        }\n    }\n");
        // Typed completion tables are compacted from the end, then their slot
        // is recycled with a new generation at the next start.
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            if (!task_is_completion(ti->fn) || !task_table_in(ti->fn, local)) continue;
            const char *id = task_id(ti->fn);
            sb_printf(o, "    for (uint32_t row = w->purr_tasks_%s.count; row-- > 0;) {\n"
                         "        purr_task_%s *value = purr_table_cell(&w->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n"
                         "        const int32_t index = purr_task_%s_at(w, value->frame.purr_handle_id, value->frame.purr_handle_slot);\n"
                         "        %s *slot = purr_task_%s_mut(w, value->frame.purr_handle_id, value->frame.purr_handle_slot);\n"
                         "        const bool owns = slot && slot->state == 2 && slot->code == INT64_C(%llu) && slot->row == (int32_t)row;\n"
                         "        if (owns && index >= 0 && index < slots && trace.marked[index]) continue;\n"
                         "        if (owns) { slot->state = 3; slot->row = -1; }\n"
                         "        purr_release_%s(&value->frame, %s);\n"
                         "        if (row + 1u < w->purr_tasks_%s.count) {\n"
                         "            const purr_task_%s *last = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, w->purr_tasks_%s.count - 1u, 0);\n"
                         "            purr_task_%s_bind(w, last->frame.purr_handle_id, last->frame.purr_handle_slot, (int32_t)row);\n"
                         "        }\n"
                         "        purr_table_remove_row(&w->purr_tasks_%s, &purr_columns_tasks_%s, row);\n    }\n",
                      id, id, id, id, s, slot, s, (unsigned long long)task_code(ti->fn->task_result_store),
                      type_cname(ti->frame), where, id, id, id, id, id, s, id, id);
        }
        if (by_start) {
            // (A slot given back moves others, so which ones go is settled first)
            sb_printf(o, "    int64_t *gone = purr_alloc((size_t)slots * sizeof *gone);\n    int32_t count = 0;\n"
                         "    for (int32_t i = 0; i < slots; i++) {\n"
                         "        const %s *slot = purr_list_at(w->%s.slots, i, sizeof *slot);\n"
                         "        if (slot->id && !trace.marked[i] && slot->state == 3 && slot->row < 0) gone[count++] = slot->id;\n    }\n"
                         "    for (int32_t i = 0; i < count; i++) purr_task_match_drop(w, gone[i]);\n"
                         "    free(gone);\n"
                         "    if (count && !w->%s.free) purr_list_release(&w->%s.slots, PURR_IN_MATCH);\n"
                         "    else if (count && slots > 8 && w->%s.free <= slots / 8) purr_task_match_room(w, slots / 2);\n"
                         "    free(trace.nodes); free(trace.marked); free(trace.pending);\n}\n\n",
                      slot, store, store, store, store);
            gen_task_collect(g, store, slot);
            continue;
        }
        sb_printf(o, "    for (int32_t i = 0; i < slots; i++) {\n"
                     "        const %s *slot = purr_list_at(w->%s.slots, i, sizeof *slot);\n"
                     "        if (trace.marked[i] || !slot->id) continue;\n", slot, store);
        // Only worker adapter starts can be abandoned merely because their
        // last handle vanished. Ordinary async calls retain fire-and-forget.
        for (int i = 0; i < g->tasks.count; i++) {
            const decl *fn = g->tasks.items[i].fn;
            if (fn->is_async && fn->worker_adapter && task_table_in(fn, local))
                sb_printf(o, "        if (slot->state == 1 && slot->code == INT64_C(%llu)) purr_task_%s_cancel(w, slot->id, i);\n", (unsigned long long)task_code(fn), s);
        }
        sb_printf(o, "        slot = purr_list_at(w->%s.slots, i, sizeof *slot);\n"
                     "        if (slot->state != 3 || slot->row >= 0) continue;\n"
                     "        %s *dead = purr_list_at_mut(w->%s.slots, i, sizeof *dead);\n"
                     "        *dead = (%s){.row = -1, .next = w->%s.free};\n"
                     "        w->%s.free = i + 1;\n    }\n"
                     "    int32_t kept = slots;\n"
                     "    while (kept) {\n"
                     "        const %s *slot = purr_list_at(w->%s.slots, kept - 1, sizeof *slot);\n"
                     "        if (slot->id) break;\n"
                     "        kept--;\n"
                     "    }\n"
                     "    if (kept != slots) {\n"
                     "        purr_list_resize(&w->%s.slots, kept, sizeof(%s), %s);\n"
                     "        w->%s.free = 0;\n"
                     "        for (int32_t i = kept; i-- > 0;) {\n"
                     "            const %s *slot = purr_list_at(w->%s.slots, i, sizeof *slot);\n"
                     "            if (slot->id) continue;\n"
                     "            %s *dead = purr_list_at_mut(w->%s.slots, i, sizeof *dead);\n"
                     "            dead->next = w->%s.free; w->%s.free = i + 1;\n"
                     "        }\n"
                     "    }\n"
                     "    free(trace.nodes); free(trace.marked); free(trace.pending);\n}\n\n",
                  store, slot, store, slot, store, store, slot, store, store, slot, where,
                  store, slot, store, slot, store, store, store);
        if (!local) gen_task_collect(g, store, slot);
    }
}

// The match's collect: the sweep, in a tick after which it can have something to free (gen_task_touch). With
// PURR_TASKS_CHECK set, a tick that would skip it sweeps all the same, and the program stops where that changed
// the store: a slot freed, a result let go, the slots' list cut short. A write the list of events misses shows so.
static void gen_task_collect(gen *g, const char *store, const char *slot)
{
    sb *o = &g->c;
    if (task_collect_every_tick(g)) {
        sb_put(o, "static void purr_task_match_collect(purr_world *w)\n{\n    purr_task_match_sweep(w);\n}\n\n");
        return;
    }
    sb_printf(o, "static void purr_task_match_check(purr_world *w)\n{\n"
                 "    const int32_t count = purr_list_count(w->%s.slots);\n"
                 "    const int64_t serial = w->%s.serial;\n    const int32_t free_at = w->%s.free;\n"
                 "    %s *was = malloc((size_t)(count ? count : 1) * sizeof *was);\n"
                 "    if (!was) purr_out_of_memory();\n"
                 "    for (int32_t i = 0; i < count; i++) was[i] = *(const %s *)purr_list_at(w->%s.slots, i, sizeof *was);\n",
              store, store, store, slot, slot, store);
    int results = 0;
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (task_is_completion(ti->fn) && task_table_in(ti->fn, false)) results++;
    }
    if (results) {
        sb_printf(o, "    const uint32_t rows[%d] = {", results);
        int k = 0;
        for (int i = 0; i < g->tasks.count; i++) {
            const task_info *ti = &g->tasks.items[i];
            if (task_is_completion(ti->fn) && task_table_in(ti->fn, false)) sb_printf(o, "%sw->purr_tasks_%s.count", k++ ? ", " : "", task_id(ti->fn));
        }
        sb_put(o, "};\n");
    }
    sb_printf(o, "#ifdef PURR_TASKS_COUNTS\n" // The check's sweep isn't one the collector made: the counts leave it out
                 "    const uint64_t sweeps = purr_task_sweeps, swept = purr_task_swept;\n"
                 "    purr_task_match_sweep(w);\n"
                 "    purr_task_sweeps = sweeps; purr_task_swept = swept;\n"
                 "#else\n"
                 "    purr_task_match_sweep(w);\n"
                 "#endif\n"
                 "    bool same =purr_list_count(w->%s.slots) == count && w->%s.serial == serial && w->%s.free == free_at;\n"
                 "    for (int32_t i = 0; same && i < count; i++) {\n"
                 "        const %s *now = purr_list_at(w->%s.slots, i, sizeof *now);\n"
                 "        same = now->id == was[i].id && now->code == was[i].code && now->row == was[i].row && now->state == was[i].state\n"
                 "            && now->next == was[i].next && now->flags == was[i].flags;\n"
                 "    }\n", store, store, store, slot, store);
    for (int i = 0, k = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (task_is_completion(ti->fn) && task_table_in(ti->fn, false)) sb_printf(o, "    same = same && w->purr_tasks_%s.count == rows[%d];\n", task_id(ti->fn), k++);
    }
    sb_put(o, "    free(was);\n"
              "    if (same) return;\n"
              "    fprintf(stderr, \"purr: the task collector freed something it wasn't told to (PURR_TASKS_CHECK); a write of a \"\n"
              "                    \"task's handle skipped purr_task_touch; report this as a purrc bug\\n\");\n"
              "    abort();\n}\n\n");
    sb_put(o, "static void purr_task_match_collect(purr_world *w)\n{\n"
              "    const uint64_t now = purr_task_fold();\n"
              "#ifdef PURR_TASKS_COUNTS\n    if (purr_task_sweep_every) w->purr_task_seen = 0;\n#endif\n"
              "    if (w->purr_task_seen == now) { // Nothing that can free a slot was done since this world's last sweep\n"
              "        if (purr_tasks_checking()) purr_task_match_check(w);\n"
              "        return;\n    }\n"
              "    purr_task_match_sweep(w);\n"
              "    w->purr_task_seen = purr_task_fold(); // (What the sweep itself did, a row moved, is taken in with it)\n}\n\n");
}
