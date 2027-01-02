// Code generation for `shared struct` stores (purr/store.h).
// Zero effect on programs that declare no `shared struct` (prog->uses_shared == false).

// Whether the code being generated is this machine's own, and no function it calls, which the match can run too
static bool in_own_code(const gen *g)
{
    if (g->task) return g->task->local;
    return !own_routine(g) && g->code && local_side(g->code);
}

// Whether two references to objects of `d` are to one is asked of the store, where this machine keeps some of the match's, or
// a frame has some of the confirmed world's or some that glide: `purr_objects_alike(..., ` and the like, before the two and a `)`. NULL where the
// same number says it
static const char *same_objects(const gen *g, const decl *d)
{
    sb b = {0};
    if (d->lent) sb_printf(&b, "purr_objects_alike(purr_objects_active(%du), &purr_objects_desc_%s, ", d->shared_index, type_cname(d));
    else if (confirms_objects(g) || previous_objects(g) || d->leads_to_gliding) sb_put(&b, "purr_objects_same(");
    return b.data;
}

// Whether the code being written is that of a system that makes objects in runs, whose stores are its task's
// (purr_stores_run_enter): `purr_stores` there, as in a function
static bool stores_by_task(const gen *g)
{
    return !g->task && g->code && g->code->kind == DECL_SYSTEM && system_object_runs(g->code);
}

// Emits a pointer to shared store `sidx`: works in systems/handlers (`purr_w`) AND functions/methods (`purr_stores`), which
// local handlers have too, as the objects of what they hear are in stores of its own (gen_heard_stores). This machine's own
// code has the stores in use: the match's, with its own beside them (purr_stores_beside).
static void gen_store_ptr(const gen *g, sb *o, const int sidx)
{
    stores_named = true;
    if (g->stores_active) sb_printf(o, "purr_objects_active(%du)", sidx);
    else if (g->in_input || (g->prog->local_objects && has_world(g) && in_own_code(g))) sb_printf(o, "&purr_active_stores[%du]", sidx);
    else if ((own_routine(g) && !g->task) || !has_world(g) || stores_by_task(g)) sb_printf(o, "&purr_stores[%du]", sidx); // (A function's code copied into a system's is the system's)
    else sb_printf(o, "&purr_w->purr_stores[%du]", sidx);
}

// ---- A row's own objects (purr/store.h, PURR_STORE_FRESH)

static bool holds_itself(const decl *d);
static void gen_objects_land(gen *g, const decl *sys, const char *stores);
static void gen_objects_twice(gen *g, const decl *sys);

// Whether a value of type `t` has a grid in its own fields. One in the scratch area is written cell by cell, with no chunk
// kept found, so an object with one starts with it in the match's heap.
static bool type_has_cells(const type t)
{
    if (t.kind == TY_GRID) return true;
    if (!t.decl || (t.kind == TY_STRUCT && t.decl->is_shared)) return false;
    if (t.kind != TY_STRUCT && t.kind != TY_ARRAY && t.kind != TY_LIST && t.kind != TY_MAP && t.kind != TY_OPTIONAL) return false;
    if (t.kind == TY_STRUCT && holds_itself(t.decl)) return true; // (Looked no further)
    for (int i = 0; i < t.decl->fields.count; i++) if (type_has_cells(t.decl->fields.items[i].type)) return true;
    return false;
}

// Whether `s`, code of `code`, has a loop whose steps may go to threads: each has a scratch area of its own there, and
// what this one's has is nothing to it
static bool steps_apart(const gen *g, const decl *code, const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_PARALLEL || (s->kind == S_FOREACH && (s->parallel || s->scatter))) return true;
    if (s->kind == S_FOREACH && s->row_loop) {
        loc at;
        if (code->kind == DECL_SYSTEM ? rows_at_once(g, code, s) : !row_loop_why(g->prog, code, s, &at, NULL)) return true;
    }
    for (int i = 0; i < s->stmts.count; i++) if (steps_apart(g, code, s->stmts.items[i])) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) if (steps_apart(g, code, s->cases.items[i].body.items[k])) return true;
    }
    return steps_apart(g, code, s->init) || steps_apart(g, code, s->step) || steps_apart(g, code, s->then_stmt) || steps_apart(g, code, s->else_stmt);
}

// Which systems and handlers of events make objects as their rows' own: those that go through their rows on one thread, or in
// runs that have places of their own for what they make, with all they call, and the objects with something in them that the match's heap would have, or its stores. Everything else, a
// task's steps too, makes them the match's at once.
static void settle_row_objects(gen *g, program *prog)
{
    if (!prog->uses_shared) return;
    for (int i = 0; i < prog->systems.count + prog->handlers.count; i++) {
        decl *const sys = i < prog->systems.count ? prog->systems.items[i] : prog->handlers.items[i - prog->systems.count];
        if (sys->is_view || sys->is_local || sys->is_async || sys->extern_system || !sys->body || !mask_any(sys->shared_allocs)) continue;
        if (sys->kind == DECL_SYSTEM && sys->per_entity && (system_splits(sys) || system_splits_in_order(sys)) && !system_object_runs(sys)) continue;
        VEC(const decl *) code = {0};
        vec_push(code, sys);
        bool apart = false, all = false;
        for (int k = 0; k < code.count && !apart; k++) {
            const decl *const fn = code.items[k];
            apart = steps_apart(g, fn, fn->body);
            for (int n = 0; n < fn->shared_calls.count; n++) {
                const decl *const to = fn->shared_calls.items[n];
                bool had = to->is_worker; // (It has copies of what it's given, and its objects are its own)
                for (int j = 0; j < code.count && !had; j++) had = code.items[j] == to;
                if (!had) vec_push(code, to);
            }
            if (!fn->shared_unknown || all) continue;
            all = true; // Any code may run
            for (int n = 0; n < prog->decls.count; n++) {
                const decl *const d = prog->decls.items[n];
                if (d->kind == DECL_FUNCTION && !d->is_worker) vec_push(code, d);
                for (int j = 0; j < d->methods.count; j++) if (!d->methods.items[j]->is_worker) vec_push(code, d->methods.items[j]);
            }
        }
        for (int k = 0; k < prog->shared_structs.count && !apart; k++) {
            decl *const d = prog->shared_structs.items[k];
            if (!mask_has(sys->shared_allocs, k) || !decl_needs_own(d)) continue;
            bool cells = false;
            for (int n = 0; n < d->fields.count; n++) cells |= type_has_cells(d->fields.items[n].type);
            if (cells) continue;
            sys->row_objects = mask_or(sys->row_objects, mask_bit(k));
            d->starts_rows = true;
        }
    }
}

// Whether the code being written can meet an object of `d` that's its row's own: a system's that makes some, or what such a
// one may call
static bool rows_own_met(const gen *g, const decl *d)
{
    if (!d->starts_rows) return false;
    return g->routine || g->task || (g->code && mask_has(g->code->row_objects, d->shared_index));
}

static int store_words(const gen *g) { return (g->prog->shared_structs.count + 63) / 64; }

// The stores of `m`, a bit for each in words of 64 as the engine takes them
static const char *store_bits(const gen *g, const comp_mask m)
{
    sb b = {0};
    for (int w = 0; w < store_words(g); w++) {
        uint64_t bits = 0;
        for (int i = 0; i < 64; i++) if (w * 64 + i < g->prog->shared_structs.count && mask_has(m, w * 64 + i)) bits |= UINT64_C(1) << i;
        sb_printf(&b, "%s0x%llxu", w ? ", " : "", (unsigned long long)bits);
    }
    return b.data;
}

// ...and what system or handler `sys` says of them: purr_own_objects_<Name>, as it begins and ends, and purr_land_objects_<Name>,
// as each of its rows does (row_objects_land)
static void gen_row_objects(gen *g, const decl *sys)
{
    if (!mask_any(sys->row_objects)) return;
    sb *o = &g->c;
    comp_mask held = mask_none(), later = mask_none();
    for (int s = 0; s < g->prog->shared_structs.count; s++) {
        if (mask_has(sys->row_objects, s)) held = mask_or(held, shared_decl_fields_mask(g->prog->shared_structs.items[s]));
    }
    for (int s = 0; s < g->prog->shared_structs.count; s++) {
        if (mask_has(held, s) && !decl_needs_own(g->prog->shared_structs.items[s])) later = mask_or(later, mask_bit(s));
    }
    const char *name = decl_cname(sys);
    sb_printf(o, "// The objects it makes are its row's own until that's done (purr/store.h, PURR_STORE_FRESH)\n"
                 "PURR_HELPER void purr_own_objects_%s(const bool on)\n{\n    static const uint64_t rows[] = {%s};\n", name, store_bits(g, sys->row_objects));
    if (mask_any(later)) sb_printf(o, "    static const uint64_t later[] = {%s};\n", store_bits(g, later));
    sb_printf(o, "    purr_stores_rows(on ? rows : NULL, %s);\n}\n\n", mask_any(later) ? "on ? later : NULL" : "NULL");
    if (sys->kind == DECL_SYSTEM && system_object_runs(sys)) return; // (Its rows' end: gen_object_runs)
    sb_printf(o, "PURR_HELPER void purr_land_objects_%s(purr_world *purr_w)\n{\n", name);
    gen_objects_land(g, sys, "purr_w->purr_stores");
    sb_put(o, "}\n\n");
}

// Where a row of `sys` is done: what the match has of its own objects is the match's, in `stores`
static void gen_objects_land(gen *g, const decl *sys, const char *stores)
{
    sb *o = &g->c;
    sb rows = {0};
    int count = 0;
    for (int s = 0; s < g->prog->shared_structs.count; s++) if (mask_has(sys->row_objects, s)) sb_printf(&rows, "%s%du", count++ ? ", " : "", s);
    sb_printf(o, "    static const uint16_t rows[] = {%s};\n    if (purr_objects_rows_kept) purr_stores_land(%s, purr_objects_cycles, rows, %du, %s);\n", rows.data,
              stores, count, stores);
    for (int s = 0; g->prog->renews && s < g->prog->shared_structs.count; s++) {
        if (mask_has(sys->row_objects, s)) sb_printf(o, "    %s[%du].row_made = 0u;\n", stores, s);
    }
}

// Whether anything else has the object `e->lhs` names (copy_if_shared). What its row made so far has places that aren't
// counted, which is asked of any object that could have one of its type: purr_land_objects_<Name> starts that again.
static void gen_others(gen *g, sb *o, const expr *e)
{
    const decl *const d = e->lhs->type.decl;
    sb_put(o, "(purr_objects_others(");
    gen_store_ptr(g, o, d->shared_index);
    sb_printf(o, ", &purr_objects_desc_%s, (", type_cname(d));
    gen_expr(g, o, e->lhs);
    sb_printf(o, ").id, %du)", e->others - 1);
    for (int i = 0; i < g->prog->shared_structs.count; i++) {
        const decl *const has = g->prog->shared_structs.items[i];
        if (!rows_own_met(g, has) || !mask_has(shared_decl_fields_mask(has), d->shared_index)) continue;
        sb_put(o, " || (");
        gen_store_ptr(g, o, i);
        sb_put(o, ")->row_made != 0u");
    }
    sb_put(o, ")");
}

// What system `sys`, which makes objects, goes in runs with (purr/store.h, A system's runs on threads): which stores it does
// what in, and what ends each of its rows
static void gen_object_runs(gen *g, const decl *sys)
{
    sb *o = &g->c;
    const char *name = decl_cname(sys);
    const int stores = g->prog->shared_structs.count;
    const comp_mask counted = shared_goes_of(sys);
    // (Of no other: another system can change those at the same time)
    const comp_mask touched = mask_or(sys->shared_reads, mask_or(sys->shared_writes, sys->shared_rcs));
    sb makes = {0}, counts = {0}, reads = {0}, made = {0};
    int make_count = 0, count_count = 0, read_count = 0, first = -1;
    for (int s = 0; s < stores; s++) {
        if (mask_has(sys->shared_allocs, s)) {
            if (first < 0) first = s;
            sb_printf(&made, "%spurr_stores[%du].zct_count", make_count ? " | " : "", s);
            sb_printf(&makes, "%s%du", make_count++ ? ", " : "", s);
        } else if (mask_has(counted, s)) sb_printf(&counts, "%s%du", count_count++ ? ", " : "", s);
        else if (mask_has(touched, s)) sb_printf(&reads, "%s%du", read_count++ ? ", " : "", s);
    }
    sb_printf(o, "// Its rows in runs on threads, each with places of its own for the objects it makes (purr/store.h)\n"
                 "PURR_HELPER const purr_objects_part *purr_objects_part_%s(void)\n{\n    static const uint16_t makes[] = {%s};\n", name, makes.data);
    if (count_count) sb_printf(o, "    static const uint16_t counts[] = {%s};\n", counts.data);
    if (read_count) sb_printf(o, "    static const uint16_t reads[] = {%s};\n", reads.data);
    sb_printf(o, "    static const purr_objects_part part = {makes, %s, %s, %du, %du, %du, %du};\n    return &part;\n}\n\n",
              count_count ? "counts" : "NULL", read_count ? "reads" : "NULL", make_count, count_count, read_count, stores);
    sb_printf(o, "PURR_HELPER void purr_land_objects_%s(purr_world *purr_w)\n{\n    (void)purr_w;\n    purr_store *const purr_stores = purr_active_stores;\n"
                 "    if (purr_stores[%du].runs) {\n"
                 "        if (%s) purr_stores_run_row(purr_stores, purr_objects_cycles, purr_objects_part_%s());\n        return;\n    }\n",
              name, first, made.data, name);
    if (mask_any(sys->row_objects)) gen_objects_land(g, sys, "purr_stores");
    sb_put(o, "}\n\n");
}

// The stores of the objects system `sys` can have let go of, as purr_stores_reclaim takes them
static const char *objects_gone(const gen *g, const decl *sys)
{
    sb which = {0};
    sb_printf(&which, "(const uint64_t[]){%s}, %du", store_bits(g, mask_or(sys->shared_allocs, sys->shared_rcs)), g->prog->shared_structs.count);
    return which.data;
}

// ...whether its rows go in runs this tick, which those with little to do don't, as the match says (purr_tasks_<System>, written
// before this); and those runs' end
static void gen_object_runs_around(gen *g, const decl *sys)
{
    sb *o = &g->c;
    const char *name = decl_cname(sys);
    const bool apart = mask_any(sys->objects_apart);
    sb_printf(o, "PURR_HELPER bool purr_runs_begin_%s(purr_world *purr_w)\n{\n    uint64_t purr_work = 0u;\n    (void)purr_tasks_%s(purr_w, &purr_work);\n"
                 "    if (purr_work < PURR_OBJECT_RUNS_WORK) return false;\n", name, name);
    if (apart) {
        gen_objects_twice(g, sys);
        sb_put(o, "    if (purr_twice) return false;\n");
    }
    sb_printf(o, "    purr_stores_runs_begin(purr_w->purr_stores, purr_objects_cycles, purr_objects_part_%s());\n", name);
    if (apart) gen_objects_lanes(g, sys, false);
    sb_put(o, "    return true;\n}\n\n");
    sb_printf(o, "PURR_HELPER void purr_runs_end_%s(purr_world *purr_w)\n{\n"
                 "    purr_stores_runs_end(purr_w->purr_stores, purr_objects_cycles, purr_objects_part_%s());\n", name, name);
    if (apart) gen_objects_lanes(g, sys, true);
    sb_put(o, "}\n\n");
    // What nothing has any more goes, in runs of their own where that's many (purr_stores_runs_reclaim): for those, what ends a
    // run of the heaps the objects' text and lists are in, and all of them
    for (int join = 0; join < 2; join++) {
        bool done[PURR_HEAP_IDS] = {false};
        sb_printf(o, "static void purr_runs_%s_%s(void *purr_world_v)\n{\n    purr_world *purr_w = purr_world_v;\n    (void)purr_w;\n", join ? "join" : "flush", name);
        for (int i = 0; i < sys->heap_owners.count; i++) {
            const decl *const owner = sys->heap_owners.items[i];
            if (!owner || !owner->heap_runs || done[owner->heap_id]) continue;
            done[owner->heap_id] = true;
            if (join) sb_printf(o, "    purr_heap_runs_join(purr_heaps_of(&purr_w->heap, %uu));\n", owner->heap_id);
            else sb_printf(o, "    purr_heap_flush(purr_heaps_of(&purr_w->heap, %uu | purr_heap_run_where >> PURR_WHERE_HEAP_SHIFT));\n", owner->heap_id);
        }
        sb_put(o, "}\n");
    }
    sb_printf(o, "PURR_HELPER void purr_runs_gone_%s(purr_world *purr_w)\n{\n"
                 "    const purr_objects_heaps heaps = {purr_w, purr_runs_flush_%s, purr_runs_join_%s};\n"
                 "    purr_stores_runs_reclaim(purr_w->purr_stores, purr_objects_cycles, purr_objects_part_%s(), &heaps, %s);\n}\n\n",
              name, name, name, name, objects_gone(g, sys));
}

// The store that says whether those runs are on: the first it makes objects in
static int object_runs_first(const gen *g, const decl *sys)
{
    int s = 0;
    while (s + 1 < g->prog->shared_structs.count && !mask_has(sys->shared_allocs, s)) s++;
    return s;
}

// What ends each of its rows, before its scratch memory goes
static const char *row_objects_land(const decl *sys)
{
    sb b = {0};
    sb_printf(&b, " purr_land_objects_%s(purr_w);", decl_cname(sys));
    return b.data;
}

// The columns of `d`'s store: one for each field, so a field's place has an address code can work through. An object with no
// fields is only there or not, as a new build that reads the store takes it (read_store, platform/src/migrate.c)
static int shared_columns(const decl *d) { return d->fields.count; }

// What the column of a field of type `t` has in each row
static const char *shared_column_type(const type t) { return t.kind == TY_STRING ? "purr_text" : c_type(t); }

// Whether an object of `d` lets go of something as it goes: what it keeps in the match's heap, other objects, or a task
static bool shared_drops(const gen *g, const decl *d)
{
    if (decl_needs_own(d)) return true;
    for (int i = 0; i < d->fields.count; i++) if (holds_match_task(g, d->fields.items[i].type)) return true;
    return false;
}

// What takes hold of, lets go of, or replaces (`op` own, release or assign) what a place of type `t` keeps, in `where`
static void gen_shared_keep(sb *o, const type t, const char *op, const char *place, const char *value, const char *where)
{
    if (t.kind == TY_STRING) sb_printf(o, "purr_text_%s(%s", strcmp(op, "assign") == 0 ? "set" : op, place);
    else if (t.kind == TY_LIST) sb_printf(o, "purr_list%d_%s(%s", t.decl->index, op, place);
    else if (t.kind == TY_MAP || t.kind == TY_SET) sb_printf(o, "purr_map%d_%s(%s", t.decl->index, op, place);
    else if (t.kind == TY_ARRAY) sb_printf(o, "purr_array%d_%s(%s", t.decl->index, op, place);
    else sb_printf(o, "purr_%s_%s(%s", op, type_cname(t.decl), place);
    sb_printf(o, "%s%s, %s);", value ? ", " : "", value ? value : "", where);
}

// What a place does with the object in it, in the match, where this machine has none of its own: purr_own_<Type> and so on.
// `where` is where the place is, PURR_IN_SCRATCH for one that counts for nothing
static void gen_store_keeps(sb *o, const decl *d)
{
    const char *name = type_cname(d);
    const int s = d->shared_index;
    sb_printf(o, "PURR_INLINE_HELPER void purr_own_%s(%s *v, const uint32_t where)\n{\n"
                 "    if (where != PURR_IN_SCRATCH && v->id) purr_objects_retain(purr_objects_active(%du), &purr_objects_desc_%s, v->id);\n}\n\n",
              name, name, s, name);
    sb_printf(o, "PURR_INLINE_HELPER void purr_release_%s(%s *v, const uint32_t where)\n{\n"
                 "    if (where != PURR_IN_SCRATCH && v->id) { purr_objects_release(purr_objects_active(%du), &purr_objects_desc_%s, v->id); v->id = 0u; }\n}\n\n",
              name, name, s, name);
    sb_printf(o, "PURR_INLINE_HELPER void purr_assign_%s(%s *to, const %s value, const uint32_t where)\n{\n"
                 "    if (where == PURR_IN_SCRATCH) { *to = value; return; }\n"
                 "    purr_objects_assign(purr_objects_active(%du), &purr_objects_desc_%s, &to->id, value.id);\n}\n\n",
              name, name, name, s, name);
    if (decl_needs_own(d)) return;
    sb_printf(o, "PURR_INLINE_HELPER void purr_assign_now_%s(purr_store *st, %s *to, const %s value, const uint32_t where)\n{\n"
                 "    if (where == PURR_IN_SCRATCH) { *to = value; return; }\n"
                 "    purr_objects_assign_now(st, &purr_objects_desc_%s, &to->id, value.id);\n}\n\n",
              name, name, name, name);
    sb_printf(o, "PURR_INLINE_HELPER void purr_take_owned_%s(purr_store *st, %s *to, const %s value, const uint32_t where, const bool immediate)\n{\n"
                 "    if (where == PURR_IN_SCRATCH) { // Nothing holds it by that\n        *to = value;\n"
                 "        purr_objects_release(st, &purr_objects_desc_%s, value.id);\n        return;\n    }\n"
                 "    purr_objects_take_owned(st, &purr_objects_desc_%s, &to->id, value.id, immediate);\n}\n\n",
              name, name, name, name, name);
}

// ...and where it has: a place counts the objects of its own world, which is where each is counted (purr_objects_holds). Those
// of the match's in this machine's state are told of too, where some may last there (purr_objects_lent)
static void gen_store_holds(sb *o, const decl *d)
{
    const char *name = type_cname(d);
    const int s = d->shared_index;
    sb lent[4] = {{0}, {0}, {0}, {0}}; // Of what a place takes hold of, and lets go of; and of both, where one takes the other's place
    for (int i = 0; i < 4; i++) {
        static const char *const of[] = {"v->id", "v->id", "value.id", "was"};
        sb_put(&lent[i], "");
        if (!d->lent) continue;
        sb_printf(&lent[i], "    else if (purr_objects_borrows(where, %s)) purr_objects_%s(purr_objects_active(%du), ", of[i], i % 2 ? "give_back" : "lend", s);
        if (i % 2 == 0) sb_printf(&lent[i], "&purr_objects_desc_%s, ", name);
        sb_printf(&lent[i], "%s);\n", of[i]);
    }
    // (One that lasts longer than the frame says which object it has, and not on its way from which)
    const bool glides = d->leads_to_gliding;
    sb kept[2] = {{0}, {0}};
    for (int i = 0; i < 2; i++) {
        const char *const at = i ? "value.id" : "v->id";
        sb_put(&kept[i], "");
        if (glides) sb_printf(&kept[i], "    if (where != PURR_IN_SCRATCH) %s = purr_objects_kept(%s, %s);\n", at, at, d->key_field ? "true" : "false");
    }
    for (int k = 0; k < (decl_needs_own(d) ? 2 : 3); k++) {
        static const char *const ops[] = {"retain", "release", "release_now"};
        sb_printf(o, "PURR_INLINE_HELPER void purr_id_%s_%s(uint32_t id)\n{\n"
                     "    purr_store *const st = purr_objects_of(purr_objects_active(%du), &id);\n"
                     "    purr_objects_%s(st, &purr_objects_desc_%s, id);\n}\n\n",
                  ops[k], name, s, ops[k], name);
    }
    sb_printf(o, "PURR_INLINE_HELPER void purr_own_%s(%s *v, const uint32_t where)\n{\n%s"
                 "    if (purr_objects_holds(where, v->id)) purr_id_retain_%s(v->id);\n%s}\n\n", name, name,
              kept[0].data, name, lent[0].data);
    sb_printf(o, "PURR_INLINE_HELPER void purr_release_%s(%s *v, const uint32_t where)\n{\n"
                 "    if (where == PURR_IN_SCRATCH) return;\n"
                 "    if (purr_objects_holds(where, v->id)) purr_id_release_%s(v->id);\n%s    v->id = 0u;\n}\n\n", name, name, name, lent[1].data);
    for (int now = 0; now < (decl_needs_own(d) ? 1 : 2); now++) {
        sb_printf(o, "PURR_INLINE_HELPER void purr_assign_%s%s(%s%s *to, %s%s value, const uint32_t where)\n{\n%s"
                     "    const uint32_t was = to->id;\n    to->id = value.id;\n    if (was == value.id) return;\n"
                     "    if (purr_objects_holds(where, value.id)) purr_id_retain_%s(value.id);\n%s"
                     "    if (purr_objects_holds(where, was)) purr_id_release_%s%s(was);\n%s%s}\n\n",
                  now ? "now_" : "", name, now ? "purr_store *st, " : "", name, glides ? "" : "const ", name,
                  kept[1].data, name, lent[2].data, now ? "now_" : "", name, lent[3].data,
                  now ? "    (void)st;\n" : "");
    }
    if (decl_needs_own(d)) return;
    sb_printf(o, "PURR_INLINE_HELPER void purr_take_owned_%s(purr_store *st, %s *to, const %s value, const uint32_t where, const bool immediate)\n{\n"
                 "    const uint32_t was = to->id;\n    to->id = value.id;\n    (void)st;\n"
                 "    if (where == PURR_IN_SCRATCH) purr_id_release_%s(value.id); // Nothing holds it by that\n"
                 "    if (purr_objects_holds(where, was)) {\n"
                 "        if (immediate) purr_id_release_now_%s(was);\n        else purr_id_release_%s(was);\n    }\n%s}\n\n",
              name, name, name, name, name, name, lent[3].data);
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
        sb_printf(o, "static const uint32_t purr_objects_sizes_%s[%d] = {", name, cols ? cols : 1);
        for (int k = 0; k < cols; k++) sb_printf(o, "%s%du", k ? ", " : "", type_layout(d->fields.items[k].type).size);
        if (!cols) sb_put(o, "0u"); // (C has no array of none)
        sb_printf(o, "};\nstatic const purr_objects_desc purr_objects_desc_%s = {%du, purr_objects_sizes_%s, %du, ",
                  name, cols, name, cols + 2);
        if (prog->local_objects && !g->opts->strip_names) gen_c_raw_literal(o, str_from(type_name((type){TY_STRUCT, (decl *)(uintptr_t)d})));
        else sb_put(o, "NULL");
        sb_printf(o, ", %du, %s, %du};\n\n", d->key_field, d->starts_rows ? "true" : "false", s);
        if (d->starts_rows) {
            sb_printf(o, "// Whose memory object `id`'s text and lists are in: the scratch area's, for one that's its row's own\n"
                         "PURR_INLINE_HELPER uint32_t purr_swhere_%s(const purr_store *st, const uint32_t id)\n{\n%s"
                         "    return purr_objects_fresh(st, &purr_objects_desc_%s, id) ? PURR_IN_SCRATCH : %s;\n}\n\n",
                      name, prog->local_objects ? "    if (id & PURR_STORE_LOCAL) return PURR_IN_LOCAL;\n" : "", name, decl_where(d));
        }

        if (prog->local_objects) gen_store_holds(o, d);
        else gen_store_keeps(o, d);
    }

    // Where a list or a map gets a place of its own for each element (gen_filled), before what makes them
    bool places = false;
    for (int i = 0; i < prog->lists.count; i++) places |= prog->lists.items[i]->resized && filled_makes(prog->lists.items[i]->fields.items[0].type);
    for (int i = 0; i < prog->maps.count; i++) places |= !prog->maps.items[i]->is_set && filled_makes(prog->maps.items[i]->fields.items[1].type);
    for (int i = 0; places && i < prog->shared_structs.count; i++) {
        const char *name = type_cname(prog->shared_structs.items[i]);
        sb_printf(o, "PURR_INLINE_HELPER %s purr_snew_%s(purr_store *st, purr_shared_data_%s init%s);\n", name, name, name, by_param(true));
    }
    sb_printf(o, "static const purr_objects_desc *const purr_objects_descs[%d] = {", prog->shared_structs.count);
    for (int s = 0; s < prog->shared_structs.count; s++) {
        sb_printf(o, "%s&purr_objects_desc_%s", s ? ", " : "", type_cname(prog->shared_structs.items[s]));
    }
    sb_put(o, "};\n\n");
}

// In place of an SCC's number: the types of which this machine's state may keep one of the match's
#define SCC_KEPT (-2)

static bool type_has_scc_of(const type t, const int scc, type_walk *been)
{
    if (!t.decl) return false;
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        if (scc == SCC_KEPT) return t.decl->lent;
        return t.decl->can_cycle && t.decl->cycle_scc == scc;
    }
    switch (t.kind) {
    case TY_LIST: case TY_ARRAY: case TY_SET: case TY_OPTIONAL: case TY_MAP: case TY_GRID:
    case TY_STRUCT: case TY_COMPONENT: case TY_SINGLETON: case TY_EVENT: break;
    case TY_FAILABLE: if (scc == SCC_KEPT) break; return false; // (A task's frame has some)
    default: return false;
    }
    if (!type_walk_new(been, t.decl)) return false;
    const int count = t.kind == TY_LIST || t.kind == TY_ARRAY || t.kind == TY_SET || t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE ? 1 : INT_MAX;
    for (int i = 0; i < t.decl->fields.count && i < count; i++) if (type_has_scc_of(t.decl->fields.items[i].type, scc, been)) return true;
    return false;
}

// Returns true iff type `t` contains any `shared struct` belonging to cycle SCC `scc`.
static bool type_has_scc(const type t, const int scc)
{
    type_walk been = {0};
    return scc != -1 && type_has_scc_of(t, scc, &been);
}

static bool type_comes_to(const type t, const decl *d, type_walk *been)
{
    if (!t.decl || (t.kind == TY_STRUCT && t.decl->is_shared)) return false;
    if (t.decl == d) return true;
    if (!type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) if (type_comes_to(t.decl->fields.items[i].type, d, been)) return true;
    return false;
}

// Whether a plain struct holds others of itself, in a list say: what goes through one is a function that calls itself
static bool holds_itself(const decl *d)
{
    type_walk been = {0};
    for (int i = 0; i < d->fields.count; i++) if (type_comes_to(d->fields.items[i].type, d, &been)) return true;
    return false;
}

// `local` in these: what goes through this machine's own objects, for the others among them, and not the match's
static const char *visit_name(const decl *d, const int scc, const bool local)
{
    sb name = {0};
    sb_printf(&name, "purr_visit%s_%s_%d", local ? "_local" : "", type_cname(d), scc);
    return name.data;
}

static void gen_visit_scc_type(sb *o, type t, const char *val, int scc, bool local, const char *pad, int depth);

// ...each of its fields, at `val`
static void gen_visit_fields(sb *o, const decl *d, const char *val, const int scc, const bool local, const char *pad, const int depth)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!type_has_scc(f->type, scc)) continue;
        sb inner = {0};
        sb_printf(&inner, "(%s).%s", val, field_cname(f));
        gen_visit_scc_type(o, f->type, inner.data, scc, local, pad, depth);
    }
}

// Emits same-SCC child edge visitor calls for value `val` of type `t`.
static void gen_visit_scc_type(sb *o, const type t, const char *val, const int scc, const bool local, const char *pad, const int depth)
{
    if (!type_has_scc(t, scc)) return;
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        if (local) {
            sb_printf(o, "%sif ((%s).id & PURR_STORE_LOCAL) edge(cc, %du, (%s).id & ~PURR_STORE_LOCAL);\n", pad, val, t.decl->shared_index, val);
            return;
        }
        sb_printf(o, "%sif ((%s).id) edge(cc, %du, (%s).id);\n", pad, val, t.decl->shared_index, val);
        return;
    }
    sb deeper = {0}, inner = {0};
    sb_printf(&deeper, "%s    ", pad);
    if (t.kind == TY_LIST) {
        const type elem = list_elem(t.decl);
        const char *ec = elem_ctype(elem);
        sb_printf(o, "%sfor (int32_t purr_vi%d = 0; purr_vi%d < purr_list_count(%s); purr_vi%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const %s *purr_ve%d = purr_list_at(%s, purr_vi%d, sizeof(%s));\n"
                     "%s    if (purr_ve%d) {\n", pad, ec, depth, val, depth, ec, pad, depth);
        sb_printf(&inner, "(*purr_ve%d)", depth);
        gen_visit_scc_type(o, elem, inner.data, scc, local, deeper.data, depth + 1);
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int k = t.decl->index;
        sb_printf(o, "%sfor (int32_t purr_vi%d = 0; purr_vi%d < purr_map_entries(%s); purr_vi%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const purr_map%d_entry *purr_vm%d = purr_list_at((%s).entries, purr_vi%d, sizeof(purr_map%d_entry));\n"
                     "%s    if (purr_vm%d && purr_map_live(purr_vm%d)) {\n",
                  pad, k, depth, val, depth, k, pad, depth, depth);
        for (int i = 0; i < (t.decl->is_set ? 1 : 2); i++) {
            sb part = {0};
            sb_printf(&part, "(purr_vm%d->%s)", depth, i ? "value" : "key");
            gen_visit_scc_type(o, t.decl->fields.items[i].type, part.data, scc, local, deeper.data, depth + 1);
        }
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_ARRAY) {
        sb_printf(o, "%sfor (int32_t purr_vi%d = 0; purr_vi%d < %d; purr_vi%d++) {\n",
                  pad, depth, depth, t.decl->array_length, depth);
        sb_printf(&inner, "(%s).at[purr_vi%d]", val, depth);
        gen_visit_scc_type(o, t.decl->fields.items[0].type, inner.data, scc, local, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_GRID) {
        const type cell = t.decl->fields.items[0].type;
        sb_printf(o, "%sfor (uint32_t purr_vc%d = 0; purr_vc%d < purr_grid_chunks(%s); purr_vc%d++) {\n"
                     "%s    const %s *const purr_vg%d = purr_grid_chunk_cells(%s, purr_vc%d);\n"
                     "%s    for (uint32_t purr_vi%d = 0; purr_vi%d < %uu; purr_vi%d++) {\n",
                  pad, depth, depth, val, depth, pad, c_type(cell), depth, val, depth, pad, depth, depth, grid_chunk_cells(t.decl), depth);
        sb_printf(&inner, "(purr_vg%d[purr_vi%d])", depth, depth);
        sb_put(&deeper, "    ");
        gen_visit_scc_type(o, cell, inner.data, scc, local, deeper.data, depth + 1);
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_STRUCT && t.decl->optional_of) {
        const field *vf = &t.decl->fields.items[0];
        sb_printf(o, "%sif ((%s).%s) {\n", pad, val, field_cname(&t.decl->fields.items[1]));
        sb_printf(&inner, "(%s).%s", val, field_cname(vf));
        gen_visit_scc_type(o, vf->type, inner.data, scc, local, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_STRUCT && holds_itself(t.decl)) {
        sb_printf(o, "%s%s(&%s, edge, cc);\n", pad, visit_name(t.decl, scc, local), val);
        return;
    }
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON) gen_visit_fields(o, t.decl, val, scc, local, pad, depth + 1);
}

// The same as functions, for the structs that hold others of themselves
static void gen_visit_functions(gen *g)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < prog->structs.count; i++) {
            const decl *d = prog->structs.items[i];
            if (d->is_shared || !holds_itself(d)) continue;
            for (int k = 0; k < prog->shared_structs.count; k++) {
                const int scc = prog->shared_structs.items[k]->can_cycle ? prog->shared_structs.items[k]->cycle_scc : -1;
                bool before = !type_has_scc((type){TY_STRUCT, (decl *)d}, scc);
                for (int n = 0; n < k; n++) before |= prog->shared_structs.items[n]->can_cycle && prog->shared_structs.items[n]->cycle_scc == scc;
                if (before) continue;
                for (int local = 0; local < (prog->local_objects ? 2 : 1); local++) {
                    sb_printf(o, "static __attribute__((unused)) void %s(const %s *v, purr_objects_edge_fn edge, void *cc)%s\n", visit_name(d, scc, local),
                              type_cname(d), pass ? "\n{" : ";");
                    if (!pass) continue;
                    gen_visit_fields(o, d, "*v", scc, local, "    ", 0);
                    sb_put(o, "}\n\n");
                }
            }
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

// Whether a reference can say that its object is to read elsewhere than in the match's stores (purr_objects_far): this machine's
// state keeps those that say so, too
static bool far_objects(const gen *g)
{
    return confirms_objects(g) || previous_objects(g) || g->prog->objects_glide || g->prog->local_objects;
}

// The stores a frame's code reads objects in: the shown world's, for the functions it calls (purr_stores), and the confirmed
// one's
static void gen_frame_stores(gen *g, const char *pad)
{
    if (!g->prog->uses_shared) return;
    if (g->prog->local_objects) sb_printf(&g->c, "%spurr_stores_with(purr_beside, w ? w->purr_stores : NULL, local);\n", pad);
    else sb_printf(&g->c, "%spurr_stores_use(w ? (purr_store *)(uintptr_t)w->purr_stores : purr_no_stores);\n", pad);
    if (confirms_objects(g)) sb_printf(&g->c, "%spurr_stores_use_confirmed(verified ? verified->purr_stores : w ? w->purr_stores : NULL);\n", pad);
}

// ...and around all a frame runs, where this machine has objects of its own: those nothing has any more go at its end
static void gen_frame_beside(gen *g, const bool begin)
{
    if (!g->prog->local_objects) return;
    if (begin) sb_printf(&g->c, "    purr_store purr_beside[%d]; // The match's, with this machine's own beside them\n", g->prog->shared_structs.count);
    else sb_put(&g->c, "    purr_reclaim_local_stores(local);\n    purr_stores_use(w ? (purr_store *)(uintptr_t)w->purr_stores : NULL);\n");
}

// purr_stores_with(to, from, l): the stores this machine's own code runs with, in `to` from here on: `from`, the match's or
// what a frame shows of them, or NULL where there's none, with its own beside them (purr/store.h)
static void gen_stores_with(gen *g)
{
    const program *prog = g->prog;
    if (prog->object_constants) sb_put(&g->c, "PURR_HELPER void purr_constants_alone(purr_stores_alone *alone);\n");
    if (!prog->local_objects) return;
    if (prog->object_constants) sb_put(&g->c, "PURR_HELPER void purr_local_constants_start(purr_local *l);\n");
    if (keeps_theirs(prog)) sb_put(&g->c, "static void purr_local_let_go(purr_local *l);\n");
    sb_printf(&g->c, "PURR_HELPER void purr_stores_with(purr_store *to, const purr_store *from, purr_local *l)\n{\n"
                     "    purr_stores_beside(to, from, l->purr_stores, purr_objects_descs, %du);\n", prog->shared_structs.count);
    if (prog->object_constants) {
        const int s = prog->object_constants->shared_index;
        sb_printf(&g->c, "    if (!from) to[%d] = l->purr_stores[%d]; // The game's constants: its own, as no match has them\n", s, s);
    }
    sb_put(&g->c, "    purr_stores_use(to);\n}\n\n");
}

// This machine's own code `d` starts, which has objects: what the engine says of one it can't use is said of it (purr_objects_runs)
static void gen_store_runs(gen *g, sb *o, const decl *d)
{
    if (!g->prog->local_objects || !local_side(d) || !mask_any(mask_or(d->shared_reads, mask_or(d->shared_writes, mask_or(d->shared_allocs, d->shared_rcs))))) return;
    sb what = {0}, file = {0};
    int from = diag_file_loc(d->at).line;
    if (g->opts->strip_names) {
        sb_printf(&what, "this machine's own code (site %d:%d)", d->at.file, from);
        from = 0;
    } else {
        sb_printf(&what, "%s '" STR_FMT "'", d->is_view ? "view" : d->kind == DECL_INPUT ? "input" : d->is_handler ? "local handler" : d->is_async ? "local task" : "local code",
                  STR_ARG(d->name));
        const char *named = NULL;
        if (!lines_apart(g)) (void)lowered_from(d->at, &from, NULL, &named);
        gen_c_raw_literal(&file, diagnostic_name(g, str_from(named ? named : source_named(g, d->at.file)), "source", d->at.file));
    }
    said_from *const at = !g->opts->strip_names && lines_apart(g) && !diag_source(d->at.file)->graph ? said_in(g, d->at) : NULL;
    indent(g, o);
    sb_put(o, "{ ");
    if (at) {
        at->named = true;
        sb_printf(o, "extern const int32_t %s; ", said_name(at->code));
        from = d->at.line - at->at.line;
    }
    sb_put(o, "static const purr_objects_code purr_runs = {");
    gen_c_raw_literal(o, str_from(what.data));
    sb_printf(o, ", %s, %d, %s%s}; purr_objects_runs = &purr_runs; }\n", file.data ? file.data : "NULL", from, at ? "&" : "NULL", at ? said_name(at->code) : "");
}

// Around what runs an input's code (`sample`, its Sample, which can have the local state), where that has objects: what it
// makes is this machine's own, in the local state for as long as it takes, or alone where there's none
static void gen_input_stores(gen *g, const decl *input, const bool sample, const bool begin)
{
    if (!g->prog->local_objects || !mask_any(mask_or(input->shared_reads, mask_or(input->shared_writes, mask_or(input->shared_allocs, input->shared_rcs))))) return;
    sb *o = &g->c;
    const decl *const fixed = g->prog->object_constants;
    const int stores = g->prog->shared_structs.count;
    if (begin) {
        sb_put(o, "    purr_stores_alone purr_alone;\n");
        if (sample) sb_printf(o, "    purr_store *const purr_stores_were = purr_active_stores;\n    purr_store purr_beside[%d];\n"
                                 "    if (purr_l) purr_stores_with(purr_beside, NULL, (purr_local *)(uintptr_t)purr_l);\n    else ", stores);
        else sb_put(o, "    ");
        sb_printf(o, "purr_stores_alone_begin(&purr_alone, %du, purr_objects_descs, true);\n", stores);
        if (fixed) sb_printf(o, "    %spurr_constants_alone(&purr_alone);\n", sample ? "if (!purr_l) " : "");
        const int indent = g->indent;
        g->indent = 1;
        gen_store_runs(g, o, input);
        g->indent = indent;
        return;
    }
    if (sample) sb_put(o, "    if (purr_l) {\n        purr_reclaim_local_stores((purr_local *)(uintptr_t)purr_l);\n        purr_stores_use(purr_stores_were);\n    } else ");
    else sb_put(o, "    ");
    sb_put(o, "purr_stores_alone_end(&purr_alone);\n");
}

// Whether a frame's objects of `d` have field `f` between the match's last two ticks: it blends, or has objects that do
static bool field_between(const field *f)
{
    return f->glides || (!f->hidden && !field_snaps(f) && type_leads_to_gliding(f->type));
}

// Whether what it is then is given by an Interpolate that makes text, or lists: the object's own, or the field's
static bool text_between(const decl *d, const field *f)
{
    if (d->value_of && d->value_of->interpolate) return type_has_text(f->type);
    return f->glides && f->type.kind == TY_STRUCT && blend_reads_heap(f->type.decl);
}

// Whether blending objects of `d` reads what they keep in the match's heap, which each tick has its own of
static bool between_reads_heap(const decl *d)
{
    if (d->value_of && d->value_of->interpolate) return decl_has_text(d->value_of);
    for (int i = 0; i < d->fields.count; i++) if (text_between(d, &d->fields.items[i])) return true;
    return false;
}

// purr_between_<Type> (purr_between_fn): each object blends as a component does (gen_blend_fields_of), only in the chunks some
// value of changed in. And purr_gliding_worlds, what a frame that shows `w`, and `verified` (NULL: the same), reads them in.
static void gen_between_helpers(gen *g)
{
    const program *prog = g->prog;
    if (!prog->objects_glide) return;
    sb *o = &g->c;
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        if (!d->leads_to_gliding) continue;
        const char *name = type_cname(d);
        const decl *own = d->value_of ? d->value_of->interpolate : NULL;
        const bool text = between_reads_heap(d);
        sb_printf(o, "PURR_HELPER void purr_between_%s(purr_store *to, const purr_store *before, const purr_store *now, const float t, "
                     "purr_heaps *had, purr_heaps *has, const bool texts)\n{\n    (void)t;\n%s"
                     "    for (uint32_t c = 0; c < now->chunks; c++) {\n        purr_objects_rows rows;\n", name,
                  text ? "" : "    (void)had;\n    (void)has;\n    (void)texts;\n");
        sb any = {0};
        for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            if (!field_between(f)) continue;
            sb_printf(o, "        const bool go%d = %spurr_objects_col_changed(before, now, %du, c)", i, !own && text_between(d, f) ? "texts && " : "", i);
            // (One of another kind than it was has its objects as they are, the same ones too)
            if (d->kind_field && type_leads_to_gliding(f->type)) sb_printf(o, " || purr_objects_col_changed(before, now, %du, c)", d->kind_field - 1);
            sb_put(o, ";\n");
            sb_printf(&any, "%sgo%d", any.len ? " || " : "", i);
        }
        sb_printf(o, "        if (!(%s) || !purr_objects_rows_between(&rows, before, now, &purr_objects_desc_%s, c)) continue;\n", any.data, name);
        const field *kind = d->kind_field && !own ? &d->fields.items[d->kind_field - 1] : NULL;
        if (kind) { // Of another kind than it was: what it has is of something else
            const char *ct = shared_column_type(kind->type);
            sb_printf(o, "        const %s *const was_kind = (const %s *)(const void *)before->rcols[%d][c];\n"
                         "        const %s *const is_kind = (const %s *)(const void *)now->rcols[%d][c];\n",
                      ct, ct, d->kind_field - 1, ct, ct, d->kind_field - 1);
        }
        g->indent = 4;
        if (own) { // Its own way, given all it was and all it is
            const char *value = type_cname(d->value_of);
            for (int i = 0; i < d->fields.count; i++) {
                if (store_field(d, i)) continue; // (Its value hasn't those)
                const char *ct = shared_column_type(d->fields.items[i].type);
                sb as_is = {0}; // (Its text is made for who reads it)
                sb_put(&as_is, "");
                if (text_between(d, &d->fields.items[i])) sb_printf(&as_is, "!texts ? now->rcols[%d][c] : ", i);
                sb_printf(o, "        const %s *const was%d = (const %s *)(const void *)before->rcols[%d][c];\n"
                             "        %s *const is%d = (%s *)(void *)(%spurr_objects_between_col(to, now, &purr_objects_desc_%s, %du, c));\n",
                          ct, i, ct, i, ct, i, ct, as_is.data, name, i);
            }
            sb_printf(o, "        PURR_STORE_EACH_ROW(rows, i) {\n            %s old = {0}, v = {0};\n", value);
            for (int i = 0; i < d->fields.count; i++) {
                if (store_field(d, i)) continue;
                const char *f = field_cname(&d->fields.items[i]);
                sb_printf(o, "            old.%s = was%d[i];\n            v.%s = is%d[i];\n", f, i, f, i);
            }
            if (text) {
                const type t = {TY_STRUCT, (decl *)d->value_of};
                sb_put(o, "            purr_text_use(had, purr_world_heaps[PURR_IN_LOCAL]);\n");
                gen_blend_snapshot(g, t, "old", 0);
                sb_put(o, "            purr_text_use(has, purr_world_heaps[PURR_IN_LOCAL]);\n");
                gen_blend_snapshot(g, t, "v", 0);
            }
            sb_printf(o, "            v = %s(%sold, v, t);\n", routine_cname(own), takes_cause(own) ? "PURR_BY_THIS_MACHINE, " : "");
            for (int i = 0; i < d->fields.count; i++) {
                if (!store_field(d, i)) sb_printf(o, "            %sis%d[i] = v.%s;\n", text_between(d, &d->fields.items[i]) ? "if (texts) " : "", i, field_cname(&d->fields.items[i]));
            }
            sb_put(o, "        }\n");
        } else {
            for (int i = 0; i < d->fields.count; i++) {
                const field *f = &d->fields.items[i];
                if (!field_between(f)) continue;
                const char *ct = shared_column_type(f->type);
                sb_printf(o, "        if (go%d) { // " STR_FMT "\n            const %s *const was = (const %s *)(const void *)before->rcols[%d][c];\n"
                             "            %s *const is = (%s *)(void *)purr_objects_between_col(to, now, &purr_objects_desc_%s, %du, c);\n"
                             "            PURR_STORE_EACH_ROW(rows, i) {\n",
                          i, STR_ARG(f->name), ct, ct, i, ct, ct, name, i);
                if (kind) sb_put(o, "                if (was_kind[i] != is_kind[i]) continue;\n");
                if (f->view_correction == 2 && f->type.kind == TY_FLOAT) {
                    line(g, o, "is[i] = purr_correction_wrap(was[i]) + purr_correction_wrap(purr_correction_wrap(is[i]) - purr_correction_wrap(was[i])) * t;");
                } else if (text_between(d, f)) { // An Interpolate in it reads each tick's own text
                    sb_printf(o, "                %s old = was[i], v = is[i];\n                purr_text_use(had, purr_world_heaps[PURR_IN_LOCAL]);\n", ct);
                    gen_blend_snapshot(g, f->type, "old", 0);
                    sb_put(o, "                purr_text_use(has, purr_world_heaps[PURR_IN_LOCAL]);\n");
                    gen_blend_snapshot(g, f->type, "v", 0);
                    gen_blend_value(g, "v", "old", f->type);
                    sb_put(o, "                is[i] = v;\n");
                } else gen_blend_value(g, "is[i]", "was[i]", f->type);
                sb_put(o, "            }\n        }\n");
            }
        }
        g->indent = 0;
        sb_put(o, "    }\n}\n\n");
    }
    bool texts = false;
    sb each = {0}, table = {0};
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        texts |= d->leads_to_gliding && between_reads_heap(d);
        if (d->leads_to_gliding) {
            sb_printf(&each, "    purr_between_%s(&to[%d], &at.before[%d], &at.now[%d], t, at.had, at.has, false);\n", type_cname(d), s, s, s);
        }
        sb_printf(&table, "%s%s%s", s ? ", " : "", d->leads_to_gliding ? "purr_between_" : "NULL", d->leads_to_gliding ? type_cname(d) : "");
    }
    sb_put(o, "PURR_HELPER purr_gliding_world purr_between_ticks(const purr_world *w, const purr_world *previous, const float t)\n{\n"
              "    purr_gliding_world at = {.stores = w->purr_stores, .now = w->purr_stores, .t = t};\n"
              "    if (!previous || !(t < 1.0f)) return at;\n    at.before = previous->purr_stores;\n");
    if (texts) {
        sb_put(o, "    at.had = (purr_heaps *)(uintptr_t)&previous->heap;\n    at.has = (purr_heaps *)(uintptr_t)&w->heap;\n"
                  "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];\n");
    }
    sb_printf(o, "    purr_store *const to = purr_scratch_memory(sizeof w->purr_stores);\n    memcpy(to, w->purr_stores, sizeof w->purr_stores);\n%s%s"
                 "    at.stores = to;\n    return at;\n}\n\n", each.data, texts ? "    purr_text_use(match, local);\n" : "");
    sb_printf(o, "PURR_HELPER void purr_gliding_worlds(purr_gliding *g, const purr_world *w, const purr_world *previous, const float t,\n"
                 "                                     const purr_world *verified, const purr_world *before, const float at)\n{\n"
                 "    static const purr_between_fn between[%d] = {%s};\n"
                 "    purr_gliding_begin(g, purr_objects_descs, between);\n    if (!w) return;\n"
                 "    g->worlds[0] = purr_between_ticks(w, previous, t);\n"
                 "    g->worlds[1] = verified ? purr_between_ticks(verified, before, at) : g->worlds[0];\n}\n\n",
              prog->shared_structs.count, table.data);
}

// What a frame reads the objects that glide in, `name`, from here to its purr_gliding_end, for the shown world `w`, `previous`
// and `alpha` and the confirmed one `verified`, `before` and `at` (NULL: the shown one's too)
static void gen_gliding_stores(gen *g, const char *pad, const char *name, const char *w, const char *previous, const char *alpha,
                               const char *verified, const char *before, const char *at)
{
    if (!g->prog->objects_glide) return;
    const bool both = verified && confirms_objects(g);
    sb_printf(&g->c, "%spurr_gliding %s;\n%spurr_gliding_worlds(&%s, %s, %s, %s, %s, %s, %s);\n", pad, name, pad, name, w, previous, alpha,
              both ? verified : "NULL", both ? before : "NULL", both ? at : "1.0f");
}

// Around what a frame shows: the objects that glide are between the ticks its worlds are, in stores of its own for as long as
// it runs (gen_between_helpers). `w`, `previous` and `alpha` are in scope there, and the confirmed world's
static void gen_frame_between(gen *g, const char *pad, const bool begin)
{
    if (!g->prog->objects_glide) return;
    sb *o = &g->c;
    if (!begin) {
        sb_printf(o, "%spurr_gliding_end(&purr_shown);\n%spurr_scratch_reset(purr_shown_mark);\n", pad, pad);
        return;
    }
    sb_printf(o, "%sconst uint64_t purr_shown_mark = purr_scratch_mark();\n", pad);
    gen_gliding_stores(g, pad, "purr_shown", "w", "previous", "alpha", "verified", "verified_previous", "verified_alpha");
}

// ...and around a view that runs for another shard's world, `purr_o`; and once it has for all of them (not `begin`)
static bool shard_between(const gen *g, const decl *view) { return g->prog->uses_shared && mask_any(view->shared_reads); }

static void gen_shard_between(gen *g, const decl *view, const char *pad, const bool begin)
{
    if (!shard_between(g, view)) return;
    if (!begin) {
        gen_frame_stores(g, pad);
        return;
    }
    sb *o = &g->c;
    sb_printf(o, "%sconst purr_world *const purr_ow = purr_o->current%s;\n", pad, confirms_objects(g) ? ", *const purr_ov = purr_o->verified" : "");
    if (g->prog->local_objects) sb_printf(o, "%spurr_stores_with(purr_beside, purr_ow->purr_stores, local);\n", pad);
    else sb_printf(o, "%spurr_stores_use((purr_store *)(uintptr_t)purr_ow->purr_stores);\n", pad);
    if (confirms_objects(g)) sb_printf(o, "%spurr_stores_use_confirmed(purr_ov ? purr_ov->purr_stores : purr_ow->purr_stores);\n", pad);
    gen_gliding_stores(g, pad, "purr_there", "purr_o->current", "purr_o->previous", "purr_o->alpha", "purr_o->verified", "purr_o->verified_previous",
                       "purr_o->verified_alpha");
}

// The objects that fields of `d`, at `place`, hold glide from here on (`glide`: what they say then is `along`), or are what the match says they are, for
// another program: a class's are values there (plain.h), but a shared struct's is its number
static void gen_glide_fields(sb *o, const decl *d, const char *place, const bool glide, const char *pad)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->hidden || field_snaps(f) || !type_leads_to_gliding(f->type)) continue;
        sb inner = {0};
        sb_printf(&inner, "%s.%s", place, field_cname(f));
        gen_glide_value(o, f->type, inner.data, glide, pad);
    }
}

static void gen_glide_value(sb *o, const type t, const char *place, const bool glide, const char *pad)
{
    if (!type_leads_to_gliding(t)) return;
    if (!t.decl->is_shared) gen_glide_fields(o, t.decl, place, glide, pad);
    else if (glide) sb_printf(o, "%sif (%s.id) %s.id |= along;\n", pad, place, place);
    else sb_printf(o, "%s%s.id = purr_objects_itself(%s.id);\n", pad, place, place);
}

// purr_sfar_<Type>_<field>: where the field of an object no place of the shown world has is to read, one of the confirmed
// world's, or of the tick's start (PURR_STORE_CONFIRMED, previous_codegen.inc), one that glides (PURR_STORE_GLIDES), or none. What the field has in that world's heap or
// stores says it's that world's too, and what glides along says so, where the frame's own (purr_between_<Type>) doesn't yet
static void gen_far_field(const gen *g, sb *o, const decl *d, const int fi)
{
    const field *f = &d->fields.items[fi];
    const char *name = type_cname(d), *fn = field_cname(f), *ct = shared_column_type(f->type);
    const bool confirms = (confirms_objects(g) || previous_objects(g)) && type_needs_own(f->type), glides = !f->hidden && !field_snaps(f) && type_leads_to_gliding(f->type);
    const bool made = d->leads_to_gliding && field_between(f) && text_between(d, f);
    sb_printf(o, "PURR_STORE_COLD static __attribute__((unused)) const %s *purr_sfar_%s_%s(%s h)\n{\n", ct, name, fn, name);
    if (confirms || glides || made) sb_put(o, "    const uint32_t said = h.id;\n");
    sb_printf(o, "    const purr_store *const st = purr_objects_far(&h.id, %du);\n    const uint32_t idx = h.id - 1u;\n"
                 "    if (!st || idx >= st->count) return &purr_snone_%s_%s;\n"
                 "    const %s *%sat = &((const %s *)(const void *)st->rcols[%du][idx >> PURR_STORE_SHIFT])[idx & PURR_STORE_MASK];\n",
              d->shared_index, name, fn, ct, made ? "" : "const ", ct, fi);
    if (made) sb_printf(o, "    const void *const own = purr_objects_text_between(said, %du, %du);\n    if (own) at = own;\n", d->shared_index, fi);
    if (confirms || glides) {
        sb_printf(o, "    if (!(said & %s)) return at;\n    %s *const v = purr_scratch_memory(sizeof *v);\n    *v = *at;\n",
                  !glides ? "PURR_STORE_CONFIRMED" : !confirms ? "PURR_STORE_GLIDES" : "(PURR_STORE_CONFIRMED | PURR_STORE_GLIDES)", ct);
        if (confirms) {
            sb_put(o, "    if (said & PURR_STORE_CONFIRMED) {\n");
            gen_confirm_value(o, f->type, "(*v)", "        ", 0);
            sb_put(o, "    }\n");
        }
        if (glides) {
            sb_printf(o, "    if (said & PURR_STORE_GLIDES && purr_objects_still(st, said, %du, %du, idx >> PURR_STORE_SHIFT)) {\n", d->shared_index, fi);
            sb_printf(o, "        const uint32_t along = purr_objects_along(said, %du);\n", d->shared_index);
            gen_glide_value(o, f->type, "(*v)", true, "        ");
            sb_put(o, "    }\n");
        }
    }
    sb_printf(o, "    return %s;\n}\n\n", confirms || glides ? "v" : "at");
}

// purr_sdrop_<Type>: what an object of `d` keeps is let go of as it goes (only if it keeps any). `local`: one of this machine's
static void gen_store_drop(gen *g, const decl *d, const bool local)
{
    sb *o = &g->c;
    sb_printf(o, "static void purr_sdrop_%s%s(void *stores, const uint32_t id)\n{\n"
                 "    const purr_store *st = &((const purr_store *)stores)[%du];\n"
                 "    const uint32_t idx = id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
              local ? "local_" : "", type_cname(d), d->shared_index);
    for (int fi = 0; fi < d->fields.count; fi++) {
        const type ft = d->fields.items[fi].type;
        if (!local && holds_match_task(g, ft)) sb_put(o, "    purr_task_touch();\n");
        if (!type_needs_own(ft)) continue;
        const char *ct = shared_column_type(ft);
        sb_printf(o, "    { %s v = ((const %s *)(const void *)st->rcols[%du][c])[in];\n      ", ct, ct, fi);
        gen_shared_keep(o, ft, "release", "&v", NULL, local ? "PURR_IN_LOCAL" : decl_where(d));
        sb_put(o, "\n    }\n");
    }
    sb_put(o, "}\n\n");
}

// purr_snew_row_<Type>, one that's its row's own where the system that runs makes them so: what `init` has is in the scratch
// area, and nothing else's. And purr_sland_<Type>, which takes what one has into the match (purr_stores_land)
static void gen_store_row(sb *o, const decl *d)
{
    const char *name = type_cname(d);
    sb_printf(o, "PURR_INLINE_HELPER %s purr_snew_row_%s(purr_store *st, purr_shared_data_%s init%s)\n{\n"
                 "    if (!purr_objects_rows_made(%du)) return purr_snew_%s(st, init%s);\n"
                 "    const uint32_t id = purr_objects_alloc_row(st, &purr_objects_desc_%s);\n",
              name, name, name, by_param(true), d->shared_index, name, causal_keyed ? ", purr_by" : "", name);
    for (int fi = 0; fi < d->fields.count; fi++) {
        const char *fn = field_cname(&d->fields.items[fi]);
        if (fi + 1 == d->key_field) sb_printf(o, "    *purr_smut_%s_%s(st, (%s){id}) = purr_object_key(purr_by, st, &purr_objects_desc_%s);\n", name, fn, name, name);
        else sb_printf(o, "    *purr_smut_%s_%s(st, (%s){id}) = init.%s;\n", name, fn, name, fn);
    }
    sb_printf(o, "    return (%s){id};\n}\n\n", name);
    sb_printf(o, "static void purr_sland_%s(void *stores, const uint32_t id)\n{\n    purr_store *const st = &((purr_store *)stores)[%du];\n",
              name, d->shared_index);
    for (int fi = 0; fi < d->fields.count; fi++) {
        const type ft = d->fields.items[fi].type;
        if (!type_needs_own(ft)) continue;
        const char *fn = field_cname(&d->fields.items[fi]);
        sb_printf(o, "    {\n        %s *const at = purr_smut_%s_%s(st, (%s){id});\n        ", shared_column_type(ft), name, fn, name);
        gen_shared_keep(o, ft, "own", "at", NULL, decl_where(d));
        sb_put(o, "\n    }\n");
    }
    sb_put(o, "}\n\n");
}

// purr_svisit_<Type>: the objects one of `d`, which can be in a ring, holds that can be in it too
static void gen_store_visit(sb *o, const decl *d, const bool local)
{
    sb_printf(o, "static void purr_svisit_%s%s(void *stores, const uint32_t id, const purr_objects_edge_fn edge, void *cc)\n{\n"
                 "    const purr_store *st = &((const purr_store *)stores)[%du];\n"
                 "    const uint32_t idx = id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
              local ? "local_" : "", type_cname(d), d->shared_index);
    for (int fi = 0; fi < d->fields.count; fi++) {
        const type ft = d->fields.items[fi].type;
        if (!type_has_scc(ft, d->cycle_scc)) continue;
        sb_printf(o, "    { const %s v = ((const %s *)(const void *)st->rcols[%du][c])[in];\n", c_type(ft), c_type(ft), fi);
        gen_visit_scc_type(o, ft, "v", d->cycle_scc, local, "      ", 0);
        sb_put(o, "    }\n");
    }
    sb_put(o, "}\n\n");
}

// The match's clock changed: what its objects made from here on say (purr_objects_clock)
static void gen_store_clock(const gen *g, sb *o, const char *pad, const char *w)
{
    bool keyed = false;
    for (int s = 0; s < g->prog->shared_structs.count; s++) keyed |= g->prog->shared_structs.items[s]->key_field != 0;
    if (keyed) sb_printf(o, "%s%s->purr_stores[0].stores_clock = (uint32_t)%s->purr_identity_clock;\n", pad, w, w);
}

// The objects system `sys` can have let go of, with nothing that has them any more, go as it ends
static void gen_objects_go(gen *g, const decl *sys, const char *pad)
{
    sb_printf(&g->c, "%spurr_stores_reclaim(purr_w->purr_stores, purr_objects_cycles, %s, purr_w->purr_stores);\n", pad, objects_gone(g, sys));
}

// Whether two places have one of the objects that have to be system `sys`'s entities' own, for it to go to threads
// (decl.objects_alone): purr_twice
static void gen_objects_twice(gen *g, const decl *sys)
{
    sb *o = &g->c;
    sb_put(o, "    const bool purr_twice = (");
    bool any = false;
    for (int s = 0; s < g->prog->shared_structs.count; s++) {
        if (!mask_has(sys->objects_apart, s)) continue;
        sb_printf(o, "%spurr_w->purr_stores[%du].twice", any ? " | " : "", s);
        any = true;
    }
    sb_put(o, ") != 0u;\n");
}

// The columns of the stores that system `sys` writes, by its own code and all it calls: made this world's before its tasks,
// and looked at again after them (purr_stores_apart)
static void gen_objects_lanes(gen *g, const decl *sys, const bool done)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    VEC(const decl *) code = {0};
    vec_push(code, sys);
    for (int i = 0; i < code.count; i++) {
        for (int k = 0; k < code.items[i]->shared_calls.count; k++) {
            const decl *const to = code.items[i]->shared_calls.items[k];
            bool had = false;
            for (int j = 0; j < code.count && !had; j++) had = code.items[j] == to;
            if (!had) vec_push(code, to);
        }
    }
    sb_put(o, "    static const purr_objects_lane purr_lanes[] = {");
    int count = 0;
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *const d = prog->shared_structs.items[s];
        for (int fi = 0; fi < d->fields.count; fi++) {
            bool writes = false;
            for (int i = 0; i < code.count && !writes; i++) {
                for (int k = 0; k < code.items[i]->shared_changes.count && !writes; k++) {
                    const shared_read one = code.items[i]->shared_changes.items[k];
                    writes = one.of == d && (!one.field || one.field == &d->fields.items[fi]);
                }
            }
            if (writes) sb_printf(o, "%s{%d, %d}", count++ ? ", " : "", s, fi);
        }
    }
    sb_printf(o, "};\n    purr_stores_%s(purr_w->purr_stores, purr_objects_descs, purr_lanes, %du);\n", done ? "together" : "apart", count);
}

// purr_reclaim_all_stores(w): the match's objects nothing has any more go, with what only they had, and rings of them once
// there are enough live objects that can be in one. And purr_reclaim_local_stores(l), this machine's own
static void gen_store_reclaim(gen *g, const bool local)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const char *side = local ? "local_" : "", *w = local ? "purr_l" : "purr_w";
    if (prog->uses_cycles || !local) {
        sb_printf(o, "static const purr_objects_cycle_hooks purr_%sobjects_cycles[%d] __attribute__((unused)) = {\n", side, prog->shared_structs.count);
        for (int s = 0; s < prog->shared_structs.count; s++) {
            const decl *d = prog->shared_structs.items[s];
            const char *name = type_cname(d);
            sb drop_fn = {0}, visit_fn = {0};
            if (shared_drops(g, d)) sb_printf(&drop_fn, "purr_sdrop_%s%s", side, name);
            else sb_put(&drop_fn, "NULL");
            if (d->can_cycle) sb_printf(&visit_fn, "purr_svisit_%s%s", side, name);
            else sb_put(&visit_fn, "NULL");
            sb_printf(o, "    {&purr_objects_desc_%s, %s, %s, %d, ", name, visit_fn.data, drop_fn.data, d->cycle_scc);
            if (d->starts_rows && !local) sb_printf(o, "purr_sland_%s},\n", name);
            else sb_put(o, "NULL},\n");
        }
        sb_put(o, "};\n\n");
    }
    if (!local) sb_put(o, "PURR_HELPER void purr_reclaim_all_stores(purr_world *purr_w)\n{\n    bool again = true;\n");
    else {
        sb_printf(o, "PURR_HELPER void purr_reclaim_local_stores(purr_local *purr_l)\n{\n    bool again = false;\n"
                     "    if (!purr_stores_any_gone(purr_l->purr_stores, %du)) return;\n    again = true;\n"
                     "    purr_store *const stores = purr_active_stores;\n    purr_store own[%d];\n"
                     "    purr_stores_beside(own, NULL, purr_l->purr_stores, purr_objects_descs, %du);\n    purr_stores_use(own);\n",
                  prog->shared_structs.count, prog->shared_structs.count, prog->shared_structs.count);
        if (world_heap(prog, true)) sb_put(o, "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];\n"
                                              "    purr_text_use(match, &purr_l->heap);\n");
    }
    sb_printf(o, "    while (again) {\n        again = false;\n        if (purr_stores_any_gone(%s->purr_stores, %du)) {\n", w, prog->shared_structs.count);
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        const char *name = type_cname(d);
        sb drop_fn = {0};
        if (shared_drops(g, d)) sb_printf(&drop_fn, "purr_sdrop_%s%s", side, name);
        else sb_put(&drop_fn, "NULL");
        sb_printf(o, "        if (%s->purr_stores[%du].zct_count) { again = true; purr_objects_reclaim_slow(&%s->purr_stores[%du], &purr_objects_desc_%s, %s, %s->purr_stores); }\n",
                  w, s, w, s, name, drop_fn.data, w);
    }
    sb_put(o, "        }\n");
    if (prog->uses_cycles) {
        sb_put(o, "#ifndef PURR_DISABLE_CYCLE_COLLECT\n"
                  "        if (!again) {\n");
        sb cond = {0};
        int first = -1;
        for (int s = 0; s < prog->shared_structs.count; s++) {
            if (!prog->shared_structs.items[s]->can_cycle) continue;
            if (first < 0) first = s;
            sb_printf(&cond, "%s%s->purr_stores[%du].live_count", cond.len ? " + " : "", w, s);
        }
        sb_printf(o, "            if (purr_objects_collect_due(&%s->purr_stores[%du].collect_at, %s)) {\n"
                     "                if (purr_objects_collect_cycles(%s->purr_stores, %du, purr_%sobjects_cycles, %s->purr_stores)) again = true;\n"
                     "            }\n"
                     "        }\n"
                     "#endif\n",
                  w, first, cond.data, w, prog->shared_structs.count, side, w);
    }
    sb_put(o, "    }\n");
    if (local && world_heap(prog, true)) sb_put(o, "    purr_text_use(match, local);\n");
    if (local) sb_put(o, "    purr_stores_use(stores);\n");
    sb_put(o, "}\n\n");
}

// Emitted AFTER purr_own_*/purr_list*_own/etc. so nested lists/structs in shared structs can use them.
static void gen_shared_store_accessors(gen *g)
{
    const program *prog = g->prog;
    if (!prog->uses_shared) return;
    sb *o = &g->c;
    if (prog->task_slots[0]) sb_put(o, "PURR_HELPER void purr_task_touch(void); // (Its handles' collector is after these: task_trace_codegen.inc)\n\n");

    gen_visit_functions(g);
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
            if (far_objects(g)) {
                gen_far_field(g, o, d, fi);
                none = (sb){0};
                sb_printf(&none, "purr_sfar_%s_%s(h)", name, fn);
            }
            sb outside[2] = {{0}, {0}}; // To read, and to change
            for (int k = 0; k < 2; k++) {
                if (prog->local_objects) sb_printf(&outside[k], "    uint32_t idx = h.id - 1u;\n    if (__builtin_expect(idx >= st->count, 0) && !(st = purr_objects_beside(st, &idx, &purr_objects_desc_%s, %s))) return ",
                                                   name, k ? "true" : "false");
                else sb_put(&outside[k], "    const uint32_t idx = h.id - 1u;\n    if (__builtin_expect(idx >= st->count, 0)) return ");
            }
            sb_printf(o, "PURR_INLINE_HELPER const %s *purr_sref_%s_%s(const purr_store *st, const %s h)\n{\n"
                         "%s%s;\n"
                         "    return &((const %s *)(const void *)st->rcols[%du][idx >> PURR_STORE_SHIFT])[idx & PURR_STORE_MASK];\n}\n\n",
                      ct, name, fn, name, outside[0].data, none.data, ct, fi);
            sb_printf(o, "PURR_INLINE_HELPER %s purr_sget_%s_%s(const purr_store *st, const %s h)\n{\n"
                         "    return %s(*purr_sref_%s_%s(st, h));\n}\n\n",
                      vt, name, fn, name, ft.kind == TY_STRING ? "purr_text_view" : "", name, fn);
            sb refused = {0}; // One of the match's, in this machine's own code
            if (prog->local_objects) sb_printf(&refused, "        if (st->local) {\n            purr_objects_refused(&purr_objects_desc_%s);\n            return NULL;\n        }\n", name);
            sb_printf(o, "PURR_INLINE_HELPER %s *purr_smut_%s_%s(purr_store *st, const %s h)\n{\n"
                         "%sNULL;\n"
                         "    const uint32_t c = idx >> PURR_STORE_SHIFT;\n"
                         "    uint8_t *base = st->wcols[%du][c];\n"
                         "    if (__builtin_expect(!base, 0)) {\n%s        base = purr_objects_own_col(st, &purr_objects_desc_%s, %du, c);\n    }\n"
                         "    return &((%s *)(void *)base)[idx & PURR_STORE_MASK];\n}\n\n",
                      ct, name, fn, name, outside[1].data, fi, refused.data ? refused.data : "", name, fi, ct);
            sb_printf(o, "PURR_INLINE_HELPER void purr_sset_%s_%s(purr_store *st, const %s h, const %s v)\n{\n"
                         "    %s *const at = purr_smut_%s_%s(st, h);\n    if (__builtin_expect(at != NULL, 1)) ",
                      name, fn, name, vt, ct, name, fn);
            if (type_needs_own(ft)) gen_shared_keep(o, ft, "assign", "at", "v", shared_where(prog, d, "st", "h.id"));
            else sb_put(o, "*at = v;");
            sb_put(o, "\n}\n\n");
        }

        // A new object, with what `init` says in its fields, held by nothing yet: purr_snew_<Type>. purr_snew_owned_<Type>
        // makes one its maker holds
        for (int owned = 0; owned < (decl_needs_own(d) ? 1 : 2); owned++) {
            sb_printf(o, "PURR_INLINE_HELPER %s purr_snew_%s%s(purr_store *st, purr_shared_data_%s init%s)\n{\n%s"
                         "    const uint32_t id = purr_objects_alloc%s(st, &purr_objects_desc_%s);\n",
                      name, owned ? "owned_" : "", name, name, by_param(true), prog->local_objects ? "    const uint32_t own = st->local ? PURR_STORE_LOCAL : 0u;\n    if (own) st = st->local;\n" : "",
                      owned ? "_owned" : "", name);
            for (int fi = 0; fi < d->fields.count; fi++) {
                const type ft = d->fields.items[fi].type;
                const char *fn = field_cname(&d->fields.items[fi]);
                if (type_needs_own(ft)) {
                    sb place = {0};
                    sb_printf(&place, "&init.%s", fn);
                    sb_put(o, "    ");
                    gen_shared_keep(o, ft, "own", place.data, NULL, shared_where(prog, d, NULL, "own"));
                    sb_put(o, "\n");
                }
                if (fi + 1 == d->key_field) sb_printf(o, "    *purr_smut_%s_%s(st, (%s){id}) = purr_object_key(purr_by, st, &purr_objects_desc_%s);\n", name, fn, name, name);
                else sb_printf(o, "    *purr_smut_%s_%s(st, (%s){id}) = init.%s;\n", name, fn, name, fn);
            }
            bool said = false; // Whether it takes anything of `init`
            for (int fi = 0; fi < d->fields.count; fi++) said |= !store_field(d, fi);
            if (causal_keyed && !d->key_field) sb_put(o, "    (void)purr_by; // (This machine keeps none of them)\n");
            sb_printf(o, "%s    return (%s){id%s};\n}\n\n", said ? "" : "    (void)init;\n", name, prog->local_objects ? " | own" : "");
        }

        if (d->starts_rows) gen_store_row(o, d);
        for (int local = 0; local < (prog->local_objects ? 2 : 1); local++) {
            if (shared_drops(g, d)) gen_store_drop(g, d, local);
            if (d->can_cycle) gen_store_visit(o, d, local);
        }
    }

    for (int local = 0; local < (prog->local_objects ? 2 : 1); local++) gen_store_reclaim(g, local);
    gen_stores_with(g);
    if (g->prog->input_objects) gen_input_objects_start(g);
    gen_whole(g);
}

// `local` in these: in the local state, whose objects are its own
static void gen_rebuild_refs_type(sb *o, type t, const char *val, bool local, const char *pad, int depth);

static void gen_rebuild_refs_fields(sb *o, const decl *d, const char *val, const bool local, const char *pad, const int depth)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!type_has_shared(f->type)) continue;
        sb inner = {0};
        sb_printf(&inner, "(%s).%s", val, field_cname(f));
        gen_rebuild_refs_type(o, f->type, inner.data, local, pad, depth);
    }
}

// Recursive helper emitter for purr_rebuild_store_refs: increments refcount for every shared handle in `val` of type `t`.
static void gen_rebuild_refs_type(sb *o, const type t, const char *val, const bool local, const char *pad, const int depth)
{
    if (!t.decl || t.kind == TY_VOID) return;
    if (t.kind == TY_FAILABLE) { // (Its error, where it failed, is no match's object)
        const type vt = t.decl->fields.items[0].type;
        if (vt.kind == TY_VOID || !type_has_shared(vt)) return;
    } else if (!type_has_shared(t)) return;
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        if (local) { // One of the match's, where some may be kept, is looked for as the next frame starts
            const int s = t.decl->shared_index;
            if (t.decl->lent) {
                sb_printf(o, "%sif (purr_objects_borrows(PURR_IN_LOCAL, (%s).id)) purr_objects_lend_again(&w->purr_stores[%du], (%s).id);\n%selse if (", pad, val, s, val, pad);
            } else sb_printf(o, "%sif (", pad);
            sb_printf(o, "(%s).id && (!((%s).id & PURR_STORE_LOCAL) || !purr_objects_add_ref_checked(&w->purr_stores[%du], &purr_objects_desc_%s, (%s).id & ~PURR_STORE_LOCAL))) return false;\n",
                      val, val, s, type_cname(t.decl), val);
            return;
        }
        sb_printf(o, "%sif (!purr_objects_add_ref_checked(&w->purr_stores[%du], &purr_objects_desc_%s, (%s).id)) return false;\n",
                  pad, t.decl->shared_index, type_cname(t.decl), val);
        return;
    }
    sb deeper = {0}, inner = {0};
    sb_printf(&deeper, "%s    ", pad);
    if (t.kind == TY_LIST) {
        const type elem = list_elem(t.decl);
        const char *ec = elem_ctype(elem);
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < purr_list_count(%s); purr_ri%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const %s *purr_re%d = purr_list_at(%s, purr_ri%d, sizeof(%s));\n"
                     "%s    if (purr_re%d) {\n", pad, ec, depth, val, depth, ec, pad, depth);
        sb_printf(&inner, "(*purr_re%d)", depth);
        gen_rebuild_refs_type(o, elem, inner.data, local, deeper.data, depth + 1);
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_MAP || t.kind == TY_SET) {
        const int k = t.decl->index;
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < purr_map_entries(%s); purr_ri%d++) {\n",
                  pad, depth, depth, val, depth);
        sb_printf(o, "%s    const purr_map%d_entry *purr_me%d = purr_list_at((%s).entries, purr_ri%d, sizeof(purr_map%d_entry));\n"
                     "%s    if (purr_me%d && purr_map_live(purr_me%d)) {\n",
                  pad, k, depth, val, depth, k, pad, depth, depth);
        for (int i = 0; i < (t.decl->is_set ? 1 : 2); i++) {
            sb part = {0};
            sb_printf(&part, "(purr_me%d->%s)", depth, i ? "value" : "key");
            gen_rebuild_refs_type(o, t.decl->fields.items[i].type, part.data, local, deeper.data, depth + 1);
        }
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_ARRAY) {
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < %d; purr_ri%d++) {\n",
                  pad, depth, depth, t.decl->array_length, depth);
        sb_printf(&inner, "(%s).at[purr_ri%d]", val, depth);
        gen_rebuild_refs_type(o, t.decl->fields.items[0].type, inner.data, local, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_GRID) {
        const type cell = t.decl->fields.items[0].type;
        sb_printf(o, "%sfor (uint32_t purr_rc%d = 0; purr_rc%d < purr_grid_chunks(%s); purr_rc%d++) {\n"
                     "%s    const %s *const purr_rg%d = purr_grid_chunk_cells(%s, purr_rc%d);\n"
                     "%s    for (uint32_t purr_ri%d = 0; purr_ri%d < %uu; purr_ri%d++) {\n",
                  pad, depth, depth, val, depth, pad, c_type(cell), depth, val, depth, pad, depth, depth, grid_chunk_cells(t.decl), depth);
        sb_printf(&inner, "(purr_rg%d[purr_ri%d])", depth, depth);
        sb_put(&deeper, "    ");
        gen_rebuild_refs_type(o, cell, inner.data, local, deeper.data, depth + 1);
        sb_printf(o, "%s    }\n%s}\n", pad, pad);
        return;
    }
    if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || (t.kind == TY_STRUCT && t.decl->optional_of)) {
        const field *vf = &t.decl->fields.items[0];
        const bool plain = t.kind != TY_STRUCT;
        sb_printf(o, "%sif ((%s).%s) {\n", pad, val, plain ? "ok" : field_cname(&t.decl->fields.items[1]));
        sb_printf(&inner, "(%s).%s", val, plain ? "value" : field_cname(vf));
        gen_rebuild_refs_type(o, vf->type, inner.data, local, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_STRUCT && holds_itself(t.decl)) {
        sb_printf(o, "%sif (!purr_count_%srefs_%s(w, &%s)) return false;\n", pad, local ? "local_" : "", type_cname(t.decl), val);
        return;
    }
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT) gen_rebuild_refs_fields(o, t.decl, val, local, pad, depth + 1);
}

// The places in `val`, a value of the type `t` that can be changed where it is, let go of those of the match's objects that
// are gone (purr_objects_let_go): `any` is set where one did
static void gen_let_go_type(sb *o, const type t, const char *val, const char *any, const char *pad, const int depth)
{
    if (!type_has_scc(t, SCC_KEPT)) return;
    sb inner = {0}, deeper = {0}, changed = {0};
    sb_printf(&deeper, "%s    ", pad);
    sb_printf(&changed, "purr_go%d", depth);
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        sb_printf(o, "%s%s |= purr_objects_let_go(&l->purr_stores[%du], &(%s).id);\n", pad, any, t.decl->shared_index, val);
        return;
    }
    if (t.kind == TY_LIST) { // Its elements as values, put back where one changed: other lists can share its pages
        const char *ec = elem_ctype(list_elem(t.decl));
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < purr_list_count(%s); purr_ri%d++) {\n"
                     "%s    %s purr_re%d = *(const %s *)purr_list_at(%s, purr_ri%d, sizeof(%s));\n%s    bool %s = false;\n",
                  pad, depth, depth, val, depth, pad, ec, depth, ec, val, depth, ec, pad, changed.data);
        sb_printf(&inner, "purr_re%d", depth);
        gen_let_go_type(o, list_elem(t.decl), inner.data, changed.data, deeper.data, depth + 1);
        sb_printf(o, "%s    if (%s) {\n%s        purr_list_prepare(&(%s), sizeof(%s), PURR_IN_LOCAL);\n"
                     "%s        *(%s *)purr_list_at_mut(%s, purr_ri%d, sizeof(%s)) = purr_re%d;\n%s        %s = true;\n%s    }\n%s}\n",
                  pad, changed.data, pad, val, ec, pad, ec, val, depth, ec, depth, pad, any, pad, pad);
        return;
    }
    if (t.kind == TY_MAP || t.kind == TY_SET) { // (A key stays where it is: purr_objects_key)
        const int k = t.decl->index;
        sb_printf(o, "%sfor (int32_t purr_ri%d = purr_map_entries(%s); purr_ri%d-- > 0;) {\n"
                     "%s    purr_map%d_entry purr_re%d = *(const purr_map%d_entry *)purr_list_at((%s).entries, purr_ri%d, sizeof(purr_map%d_entry));\n"
                     "%s    if (!purr_map_live(&purr_re%d)) continue;\n%s    bool %s = false;\n",
                  pad, depth, val, depth, pad, k, depth, k, val, depth, k, pad, depth, pad, changed.data);
        for (int i = 0; i < (t.decl->is_set ? 1 : 2); i++) {
            inner = (sb){0};
            sb_printf(&inner, "purr_re%d.%s", depth, i ? "value" : "key");
            gen_let_go_type(o, t.decl->fields.items[i].type, inner.data, changed.data, deeper.data, depth + 1);
        }
        sb_printf(o, "%s    if (%s) {\n%s        purr_list_prepare(&(%s).entries, sizeof(purr_map%d_entry), PURR_IN_LOCAL);\n"
                     "%s        *(purr_map%d_entry *)purr_map_entry_mut(%s, purr_ri%d, &purr_map%d_kind) = purr_re%d;\n%s        %s = true;\n%s    }\n%s}\n",
                  pad, changed.data, pad, val, k, pad, k, val, depth, k, depth, pad, any, pad, pad);
        return;
    }
    if (t.kind == TY_ARRAY) {
        sb_printf(o, "%sfor (int32_t purr_ri%d = 0; purr_ri%d < %d; purr_ri%d++) {\n", pad, depth, depth, t.decl->array_length, depth);
        sb_printf(&inner, "(%s).at[purr_ri%d]", val, depth);
        gen_let_go_type(o, t.decl->fields.items[0].type, inner.data, any, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_GRID) { // Its cells as values, put back where one changed, as a list's
        const type cell = t.decl->fields.items[0].type;
        const char *cc = c_type(cell);
        sb_printf(o, "%sfor (uint32_t purr_rc%d = 0; purr_rc%d < purr_grid_chunks(%s); purr_rc%d++) {\n"
                     "%s    for (uint32_t purr_ri%d = 0; purr_ri%d < %uu; purr_ri%d++) {\n"
                     "%s        %s purr_re%d = ((const %s *)purr_grid_chunk_cells(%s, purr_rc%d))[purr_ri%d];\n%s        bool %s = false;\n",
                  pad, depth, depth, val, depth, pad, depth, depth, grid_chunk_cells(t.decl), depth, pad, cc, depth, cc, val, depth, depth, pad, changed.data);
        sb_printf(&inner, "purr_re%d", depth);
        sb_put(&deeper, "    ");
        gen_let_go_type(o, cell, inner.data, changed.data, deeper.data, depth + 1);
        sb_printf(o, "%s        if (%s) {\n%s            ((%s *)purr_grid_chunk_cells_mut(%s, purr_rc%d))[purr_ri%d] = purr_re%d;\n%s            %s = true;\n%s        }\n%s    }\n%s}\n",
                  pad, changed.data, pad, cc, val, depth, depth, depth, pad, any, pad, pad, pad);
        return;
    }
    if (t.kind == TY_OPTIONAL || t.kind == TY_FAILABLE || (t.kind == TY_STRUCT && t.decl->optional_of)) {
        const field *vf = &t.decl->fields.items[0];
        const bool plain = t.kind != TY_STRUCT;
        sb_printf(o, "%sif ((%s).%s) {\n", pad, val, plain ? "ok" : field_cname(&t.decl->fields.items[1]));
        sb_printf(&inner, "(%s).%s", val, plain ? "value" : field_cname(vf));
        gen_let_go_type(o, vf->type, inner.data, any, deeper.data, depth + 1);
        sb_printf(o, "%s}\n", pad);
        return;
    }
    if (t.kind == TY_STRUCT && holds_itself(t.decl)) {
        sb_printf(o, "%s%s |= purr_let_go_%s(l, &%s);\n", pad, any, type_cname(t.decl), val);
        return;
    }
    for (int i = 0; i < t.decl->fields.count; i++) {
        inner = (sb){0};
        sb_printf(&inner, "(%s).%s", val, field_cname(&t.decl->fields.items[i]));
        gen_let_go_type(o, t.decl->fields.items[i].type, inner.data, any, pad, depth + 1);
    }
}

// Whether this machine's state may keep one of the match's objects, so each frame starts with a look at those it has
static bool keeps_theirs(const program *prog)
{
    for (int s = 0; prog->local_objects && s < prog->shared_structs.count; s++) if (prog->shared_structs.items[s]->lent) return true;
    return false;
}

// purr_local_let_go(l): every place of this machine's own that had one of the match's objects that are gone has it no more
static void gen_let_go(gen *g)
{
    const program *prog = g->prog;
    if (!keeps_theirs(prog)) return;
    sb *o = &g->c;
    for (int pass = 0; pass < 2; pass++) { // What holds others of itself, by functions that call themselves
        for (int i = 0; i < prog->structs.count; i++) {
            const decl *d = prog->structs.items[i];
            if (d->is_shared || !type_has_scc((type){TY_STRUCT, (decl *)d}, SCC_KEPT) || !holds_itself(d)) continue;
            sb_printf(o, "static __attribute__((unused)) bool purr_let_go_%s(purr_local *l, %s *v)%s\n", type_cname(d), type_cname(d), pass ? "\n{\n    bool any = false;" : ";");
            if (!pass) continue;
            for (int k = 0; k < d->fields.count; k++) {
                sb inner = {0};
                sb_printf(&inner, "v->%s", field_cname(&d->fields.items[k]));
                gen_let_go_type(o, d->fields.items[k].type, inner.data, "any", "    ", 0);
            }
            sb_put(o, "    return any;\n}\n\n");
        }
    }
    sb_put(o, "static void purr_local_let_go(purr_local *l)\n{\n    bool any = false;\n    (void)l;\n");
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (!d->is_local) continue;
        sb root = {0};
        sb_printf(&root, "l->%s", type_cname(d));
        gen_let_go_type(o, (type){TY_SINGLETON, (decl *)d}, root.data, "any", "    ", 0);
    }
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!arch_local(g, a)) continue;
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            const type t = {TY_COMPONENT, (decl *)comp};
            if (!arch_stores(g, a, c) || !type_has_scc(t, SCC_KEPT)) continue;
            const int shift = arch_shift(g, a), col = arch_column(g, a, c);
            const char *arch = arch_name(g, a);
            sb_printf(o, "    for (uint32_t c = 0; c < l->%s.chunks; c++) {\n        const uint32_t rows = purr_table_rows(&l->%s, %d, c);\n"
                         "        const purr_entity *const ent = purr_table_column(&l->%s, &purr_columns_%s, c, 0);\n"
                         "        for (uint32_t i = 0; i < rows; i++) {\n            const uint32_t row = c << %d | i;\n            if (purr_row_gone(&ent[i])) continue;\n",
                      arch, arch, shift, arch, arch, shift);
            if (comp_sparse(g, c)) sb_printf(o, "            if (!*(const uint8_t *)purr_table_get(&l->%s, &purr_columns_%s, row, %d)) continue;\n", arch, arch, col - 1);
            sb_printf(o, "            %s v;\n            bool changed = false;\n            purr_table_gather(&l->%s, &purr_columns_%s, row, %d, %d, %d, &v);\n",
                      type_cname(comp), arch, arch, col, comp_lanes(comp), comp_width(comp));
            gen_let_go_type(o, t, "v", "changed", "            ", 0);
            sb_printf(o, "            if (changed) purr_table_scatter(&l->%s, &purr_columns_%s, row, %d, %d, %d, &v);\n        }\n    }\n",
                      arch, arch, col, comp_lanes(comp), comp_width(comp));
        }
    }
    for (int i = 0; i < prog->local_parts.count; i++) {
        const decl *d = prog->local_parts.items[i];
        const type t = {TY_STRUCT, (decl *)d};
        if (d->kind != DECL_COMPONENT || !type_has_scc(t, SCC_KEPT)) continue; // (A singleton's is one of the singletons above)
        const char *name = type_cname(d);
        sb_printf(o, "    for (uint32_t row = 0; row < l->%s.rows.count; row++) {\n"
                     "        %s *const v = purr_attached_cell(&l->%s, %s, row);\n", fields_table(d), name, fields_table(d), fields_columns(d));
        gen_let_go_type(o, t, "*v", "any", "        ", 0);
        sb_put(o, "    }\n");
    }
    sb queued[3] = {{0}, {0}, {0}}; // What waits in the queue: a spawn's components, one that's added, an event
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!prog->spawn_target.items[a] || !arch_local(g, a)) continue;
        sb each = {0};
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c)) continue;
            sb val = {0};
            sb_printf(&val, "c->data.spawn%d.values.%s", a, type_cname(comp));
            gen_let_go_type(&each, (type){TY_COMPONENT, (decl *)comp}, val.data, "any", "                ", 0);
        }
        if (each.data) sb_printf(&queued[0], "            case %d:\n%s                break;\n", a, each.data);
    }
    for (int c = 0; c < prog->components.count; c++) {
        const decl *comp = prog->components.items[c];
        if (!has_component(prog->added_mask, c) || !comp->is_local) continue;
        sb each = {0}, val = {0};
        sb_printf(&val, "c->data.%s", type_cname(comp));
        gen_let_go_type(&each, (type){TY_COMPONENT, (decl *)comp}, val.data, "any", "                ", 0);
        if (each.data) sb_printf(&queued[1], "            case %d:\n%s                break;\n", c, each.data);
    }
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!is_queued(prog, d) || !d->is_local) continue;
        sb each = {0}, val = {0};
        sb_printf(&val, "c->data.event_%s", type_cname(d));
        gen_let_go_type(&each, (type){TY_EVENT, (decl *)d}, val.data, "any", "                ", 0);
        if (each.data) sb_printf(&queued[2], "            case %d:\n%s                break;\n", d->index, each.data);
    }
    if (queued[0].data || queued[1].data || queued[2].data) {
        static const char *const kinds[] = {"PURR_CMD_SPAWN", "PURR_CMD_ADD", "PURR_CMD_EVENT"};
        sb_put(o, "    purr_queue_place at = {0, 0};\n    for (purr_command *c; (c = purr_queue_next(&l->commands, &at)) != NULL;) {\n        switch (c->kind) {\n");
        for (int k = 0; k < 3; k++) {
            if (queued[k].data) sb_printf(o, "        case %s:\n            switch (c->id) {\n%s            default: break;\n            }\n            break;\n", kinds[k], queued[k].data);
        }
        sb_put(o, "        default: break;\n        }\n    }\n");
    }
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        const type t = {TY_STRUCT, ti->frame};
        if (!task_table_in(ti->fn, true) || !type_has_scc(t, SCC_KEPT)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    for (uint32_t row = 0; row < l->purr_tasks_%s.count; row++) {\n"
                     "        purr_task_%s *const task = purr_table_cell(&l->purr_tasks_%s, &purr_columns_tasks_%s, row, 0);\n", id, id, id, id);
        gen_let_go_type(o, t, "task->frame", "any", "        ", 0);
        sb_put(o, "    }\n");
    }
    for (int s = 0; s < prog->shared_structs.count; s++) { // And this machine's own objects
        const decl *d = prog->shared_structs.items[s];
        const char *name = type_cname(d);
        sb each = {0};
        for (int i = 0; i < d->fields.count; i++) {
            const field *f = &d->fields.items[i];
            if (!type_has_scc(f->type, SCC_KEPT)) continue;
            const char *fn = field_cname(f);
            sb_printf(&each, "        {\n            %s v = *purr_sref_%s_%s(&l->purr_stores[%du], (%s){id});\n            bool changed = false;\n",
                      c_type(f->type), name, fn, s, name);
            gen_let_go_type(&each, f->type, "v", "changed", "            ", 0);
            sb_printf(&each, "            if (changed) *purr_smut_%s_%s(&l->purr_stores[%du], (%s){id}) = v;\n        }\n", name, fn, s, name);
        }
        if (!each.data) continue;
        sb_printf(o, "    for (uint32_t id = 1u; id <= l->purr_stores[%du].count; id++) {\n        if (!purr_objects_is_alive(&l->purr_stores[%du], &purr_objects_desc_%s, id)) continue;\n%s    }\n",
                  s, s, name, each.data);
    }
    sb_put(o, "    (void)any;\n}\n\n");
}

// Those of the match's objects this machine keeps that are gone: as a frame starts, where `w` and `verified` are the worlds it
// shows; a build that reads nothing of the confirmed one gives none for it. Or, with `heard`, the ones of the events that were
// delivered, which are the match's own from here on
static void gen_let_go_check(const gen *g, sb *o, const bool heard, const char *l, const char *pad)
{
    if (!keeps_theirs(g->prog)) return;
    sb_printf(o, "%s{\n%s    bool gone = false;\n", pad, pad);
    for (int pass = 0; pass < 2; pass++) {
        for (int s = 0; s < g->prog->shared_structs.count; s++) {
            const decl *d = g->prog->shared_structs.items[s];
            if (!d->lent) continue;
            if (pass) sb_printf(o, "%s        purr_objects_lent_end(&%s->purr_stores[%d]);\n", pad, l, s);
            else if (heard) sb_printf(o, "%s    gone |= purr_objects_lent_heard(&saved_stores[%d], &purr_objects_desc_%s);\n", pad, s, type_cname(d));
            else {
                sb_printf(o, "%s    gone |= purr_objects_lent_check(&%s->purr_stores[%d], w ? &w->purr_stores[%d] : NULL, ", pad, l, s, s);
                if (confirms_objects(g)) sb_printf(o, "verified ? &verified->purr_stores[%d] : w ? &w->purr_stores[%d] : NULL", s, s);
                else sb_put(o, "NULL");
                sb_printf(o, ", &purr_objects_desc_%s);\n", type_cname(d));
            }
        }
        if (!pass) sb_printf(o, "%s    if (gone) {\n%s        purr_local_let_go(%s);\n", pad, pad, l);
    }
    sb_printf(o, "%s    }\n%s}\n", pad, pad);
}

static void gen_local_lent(gen *g)
{
    if (!keeps_theirs(g->prog)) return;
    sb *o = &g->c;
    const bool heap = world_heap(g->prog, true);
    sb_put(o, "void purr_local_lent(purr_local *local, const purr_world *w, const purr_world *verified)\n{\n");
    if (heap) sb_put(o, "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const own = purr_world_heaps[PURR_IN_LOCAL];\n"
                        "    purr_text_use(NULL, &local->heap);\n");
    if (!confirms_objects(g)) sb_put(o, "    (void)verified;\n");
    gen_let_go_check(g, o, false, "local", "    ");
    if (heap) sb_put(o, "    purr_text_use(match, own);\n");
    sb_put(o, "}\n\n");
}

// Which field of the constants' object each constant or data type's field has, and what the build says of its value: `said`, 0
// for one that nothing has (`const List<int> SAME = STEPS;` is STEPS's)
static void constants_said(program *prog)
{
    decl *const d = prog->object_constants;
    if (!d) return;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *k = prog->decls.items[i];
        if (k->kind == DECL_CONST && k->kept_as) d->fields.items[k->kept_as - 1].kept_said = 1u;
    }
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *shape = prog->data_types.items[i]->data_shape;
        for (int n = 0; n < shape->fields.count; n++) if (shape->fields.items[n].kept_as) d->fields.items[shape->fields.items[n].kept_as - 1].kept_said = 1u;
    }
    for (int i = 0; i < d->fields.count; i++) {
        field *f = &d->fields.items[i];
        if (!f->kept_said) continue;
        const decl *made = NULL;
        for (int n = 0; n < prog->constants_made.count; n++) if (prog->constants_made.items[n]->kept_as == i + 1) made = prog->constants_made.items[n]->match_fn;
        f->kept_said = program_value_said(prog, f->default_value, made);
        f->kept_said += !f->kept_said;
        // The world's layout calls it that, so another build's world has the objects of each constant of which the two say the
        // same, and none of any other's (platform's migrate.c)
        sb name = {0};
        sb_printf(&name, STR_FMT "#%016llx", STR_ARG(f->kept_name), (unsigned long long)f->kept_said);
        f->kept_name = str_from(name.data);
    }
}

// The places of a constant's value `at` that say an object, or what holds some, with ` || ` between them
static void gen_constant_places(sb *o, const type t, const char *at)
{
    const char *held = t.kind == TY_LIST || t.kind == TY_GRID ? "at" : t.kind == TY_MAP || t.kind == TY_SET ? "entries.at"
                       : t.kind == TY_STRUCT && t.decl->is_shared ? "id" : NULL;
    if (held) sb_printf(o, "%s%s.%s", o->len ? " || " : "", at, held);
    else if (t.kind == TY_ARRAY || t.kind == TY_STRUCT) {
        const bool array = t.kind == TY_ARRAY;
        for (int i = 0; i < (array ? t.decl->array_length : t.decl->fields.count); i++) {
            const field *f = &t.decl->fields.items[array ? 0 : i];
            if (!type_has_shared(f->type)) continue;
            sb place = {0};
            if (array) sb_printf(&place, "%s.at[%d]", at, i);
            else sb_printf(&place, "%s.%s", at, field_cname(f));
            gen_constant_places(o, f->type, place.data);
        }
    }
}

// The code that makes the constants that aren't there: every one as a match starts, and in a world of another build's, those of
// which that one said something else. `own`: this machine's own, in the stores in use
static void gen_constants_fill(gen *g, const bool own)
{
    const program *prog = g->prog;
    const decl *d = prog->object_constants;
    sb *o = &g->c;
    const char *name = type_cname(d), *row = own && prog->local_objects ? "1u | PURR_STORE_LOCAL" : "1u";
    const made_by by = g->by;
    const bool active = g->stores_active, was = g->constants_own;
    const int indent = g->indent;
    g->stores_active = own;
    g->constants_own = own && prog->local_objects;
    sb_put(o, "    const uint64_t purr_mark = purr_scratch_mark();\n    purr_store *const purr_constants = ");
    gen_store_ptr(g, o, d->shared_index);
    sb_printf(o, "%s;\n    if (!purr_objects_is_alive(purr_constants, &purr_objects_desc_%s, 1u)) {\n        %s purr_made = purr_snew_%s(",
              g->constants_own ? "->local" : "", name, name, name);
    gen_store_ptr(g, o, d->shared_index);
    sb_printf(o, ", (purr_shared_data_%s){0}", name);
    gen_by_given(g, "UINT64_C(0x9c2e4d17b3f8a601)");
    gen_by_arg(g, o, true);
    sb_printf(o, ");\n        purr_own_%s(&purr_made, %s);\n    }\n", name, g->constants_own ? "PURR_IN_LOCAL" : "PURR_IN_MATCH");
    for (int i = 0; i < d->fields.count; i++) {
        if (d->fields.items[i].kept_said) sb_printf(o, "    const bool purr_is%d = purr_constant_is(purr_constants, %du);\n", i, i);
    }
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        bool later = false; // (And build code's are the build's plain values until gen_build_main has made each)
        for (int n = 0; n < prog->constants_rest.count; n++) later |= prog->constants_rest.items[n].whole && prog->constants_rest.items[n].kept == i + 1;
        for (int n = 0; !generating_build && n < prog->constants_made.count; n++) later |= prog->constants_made.items[n]->kept_as == i + 1;
        if (later || !f->kept_said) continue;
        sb each = {0};
        sb_printf(&each, "UINT64_C(0x%016llx)", (unsigned long long)f->kept_said);
        gen_by_given(g, each.data);
        sb_printf(o, "    if (!purr_is%d) {\n        const %s purr_v = ", i, c_type(f->type));
        gen_value_of(g, o, f->default_value, f->type);
        sb_printf(o, ";\n        purr_sset_%s_%s(", name, field_cname(f));
        gen_store_ptr(g, o, d->shared_index);
        sb_printf(o, ", (%s){%s}, purr_v);\n    }\n", name, row);
    }
    g->indent = 2;
    for (int i = 0; i < prog->constants_rest.count + (generating_build ? 0 : prog->constants_made.count); i++) {
        const bool rest = i < prog->constants_rest.count;
        const decl *k = rest ? NULL : prog->constants_made.items[i - prog->constants_rest.count];
        const int kept = (rest ? prog->constants_rest.items[i].kept : k->kept_as) - 1;
        sb each = {0};
        sb_printf(&each, "UINT64_C(0x%016llx)", (unsigned long long)d->fields.items[kept].kept_said ^ ((unsigned long long)i + 1u));
        gen_by_given(g, each.data);
        sb_printf(o, "    if (!purr_is%d) {\n", kept);
        gen_stmt(g, rest ? prog->constants_rest.items[i].fill : k->match_fill);
        sb_put(o, "    }\n");
    }
    g->indent = indent;
    g->by = by;
    g->stores_active = active;
    g->constants_own = was;
    sb_put(o, "    purr_scratch_reset(purr_mark);\n");
}

// What the match has of the game's constants (objects_constants.inc): made as it starts, and as a world comes that lacks some,
// from a build that said something else of them. And what this machine's own code reads with no match, or in a match's event
static void gen_constant_objects(gen *g)
{
    const decl *d = g->prog->object_constants;
    if (!d) return;
    sb *o = &g->c;
    const char *name = type_cname(d);
    sb_printf(o, "// Whether constant number `n` is there: a world of another build's that has it has its objects\n"
                 "static bool purr_constant_is(const purr_store *st, const uint32_t n)\n{\n    switch (n) {\n");
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!f->kept_said) continue;
        sb places = {0};
        gen_constant_places(&places, f->type, "v");
        sb_printf(o, "    case %du: { const %s v = purr_sget_%s_%s(st, (%s){1u}); return %s; }\n", i, c_type(f->type), name, field_cname(f), name, places.data);
    }
    sb_put(o, "    default: return true;\n    }\n}\n\nstatic void purr_constants_start(purr_world *purr_w)\n{\n");
    gen_constants_fill(g, false);
    sb_put(o, "}\n\n");
    const int stores = g->prog->shared_structs.count, s = d->shared_index;
    sb_put(o, "// ...in the stores in use, which have this machine's own beside them\nstatic void purr_constants_beside(void)\n{\n");
    gen_constants_fill(g, true);
    sb_put(o, "}\n\n");
    if (g->prog->local_objects) sb_printf(o, "PURR_HELPER void purr_local_constants_start(purr_local *l)\n{\n    purr_store *const stores = purr_active_stores;\n"
                 "    purr_store beside[%d];\n    purr_stores_beside(beside, NULL, l->purr_stores, purr_objects_descs, %du);\n    purr_stores_use(beside);\n"
                 "    l->purr_stores[0].stores_clock = PURR_STORE_FIXED;\n"
                 "    purr_constants_beside();\n"
                 "    l->purr_stores[0].stores_clock = 0u;\n    purr_stores_use(stores);\n}\n\n", stores, stores);
    sb_put(o, "PURR_HELPER void purr_constants_alone(purr_stores_alone *alone)\n{\n    purr_constants_beside();\n");
    if (g->prog->local_objects) sb_printf(o, "    alone->stores[%d] = alone->local[%d];\n}\n\n", s, s);
    else sb_put(o, "    (void)alone;\n}\n\n");
}

// purr_rebuild_store_refs(w): every object's count, from all that refers to it in the world, as bytes don't say it. false
// where one refers to an object there isn't. And purr_rebuild_local_refs(w), the local state's own
static void gen_shared_rebuild_refs(gen *g, const bool local)
{
    const program *prog = g->prog;
    if (local ? !prog->local_objects : !prog->uses_shared) return;
    if (local) gen_let_go(g);
    sb *o = &g->c;
    const char *side = local ? "local_" : "", *world = local ? "purr_local" : "purr_world";
    for (int pass = 0; pass < 2; pass++) { // What holds others of itself, by functions that call themselves
        for (int i = 0; i < prog->structs.count; i++) {
            const decl *d = prog->structs.items[i];
            if (d->is_shared || !decl_has_shared(d) || !holds_itself(d)) continue;
            sb_printf(o, "static %sbool purr_count_%srefs_%s(%s *w, const %s *v)%s\n", local ? "__attribute__((unused)) " : "", side, type_cname(d), world,
                      type_cname(d), pass ? "\n{" : ";");
            if (!pass) continue;
            gen_rebuild_refs_fields(o, d, "*v", local, "    ", 0);
            sb_put(o, "    return true;\n}\n\n");
        }
    }
    sb_printf(o, "static bool purr_count_%srefs(%s *w)\n{\n", local ? "local_" : "store_", world);
    for (int s = 0; s < prog->shared_structs.count; s++) {
        sb_printf(o, "    purr_objects_reset_refs(&w->purr_stores[%du], &purr_objects_desc_%s);\n",
                  s, type_cname(prog->shared_structs.items[s]));
    }
    const decl *const fixed = prog->object_constants;
    if (fixed) {
        sb_printf(o, "    if (purr_objects_is_alive(&w->purr_stores[%du], &purr_objects_desc_%s, 1u)\n        && !purr_objects_add_ref_checked(&w->purr_stores[%du], &purr_objects_desc_%s, 1u)) return false;\n",
                  fixed->shared_index, type_cname(fixed), fixed->shared_index, type_cname(fixed));
    }
    // Singletons
    for (int i = 0; i < prog->singletons.count; i++) {
        const decl *d = prog->singletons.items[i];
        if (d->is_local != local || !decl_has_shared(d)) continue;
        sb root = {0};
        sb_printf(&root, "w->%s", type_cname(d));
        gen_rebuild_refs_type(o, (type){TY_SINGLETON, (decl *)d}, root.data, local, "    ", 0);
    }
    // Archetype tables (skipping holes and absent sparse components!)
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (arch_local(g, a) != local) continue;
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
            gen_rebuild_refs_type(o, (type){TY_COMPONENT, (decl *)comp}, "purr_v", local, "                ", 0);
            sb_put(o, "              }\n");
        }
        sb_put(o, "          }\n      }\n    }\n");
    }
    // The local parts of the match's components (its singletons' are among the singletons: counted twice, nothing in one ever went)
    for (int i = 0; local && i < prog->local_parts.count; i++) {
        const decl *d = prog->local_parts.items[i];
        if (d->kind != DECL_COMPONENT || !decl_has_shared(d)) continue;
        const char *name = type_cname(d);
        const type t = {TY_STRUCT, (decl *)d};
        sb_printf(o, "    for (uint32_t purr_row = 0; purr_row < w->%s.rows.count; purr_row++) {\n"
                     "        const %s *purr_v = purr_attached_get(&w->%s, %s, purr_row);\n", fields_table(d), name, fields_table(d), fields_columns(d));
        gen_rebuild_refs_type(o, t, "*purr_v", true, "        ", 0);
        sb_put(o, "    }\n");
    }
    // Queued commands (if unpacked mid-tick with commands still in queue)
    sb spawns = {0}, adds = {0}, events = {0};
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!prog->spawn_target.items[a] || arch_local(g, a) != local) continue;
        sb each = {0};
        for (int c = 0; c < prog->components.count; c++) {
            const decl *comp = prog->components.items[c];
            if (!arch_stores(g, a, c) || !decl_has_shared(comp)) continue;
            sb val = {0};
            sb_printf(&val, "c->data.spawn%d.values.%s", a, type_cname(comp));
            gen_rebuild_refs_type(&each, (type){TY_COMPONENT, (decl *)comp}, val.data, local, "                ", 0);
        }
        if (each.data) sb_printf(&spawns, "            case %d:\n%s                break;\n", a, each.data);
    }
    for (int c = 0; c < prog->components.count; c++) {
        const decl *comp = prog->components.items[c];
        if (!has_component(prog->added_mask, c) || comp->is_local != local || !decl_has_shared(comp)) continue;
        sb each = {0};
        sb val = {0};
        sb_printf(&val, "c->data.%s", type_cname(comp));
        gen_rebuild_refs_type(&each, (type){TY_COMPONENT, (decl *)comp}, val.data, local, "                ", 0);
        if (each.data) sb_printf(&adds, "            case %d:\n%s                break;\n", c, each.data);
    }
    for (int i = 0; i < prog->events.count; i++) {
        const decl *d = prog->events.items[i];
        if (!is_queued(prog, d) || d->is_local != local || !decl_has_shared(d)) continue;
        sb each = {0};
        sb val = {0};
        sb_printf(&val, "c->data.event_%s", type_cname(d));
        gen_rebuild_refs_type(&each, (type){TY_EVENT, (decl *)d}, val.data, local, "                ", 0);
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
    // Waiting task frames
    for (int i = 0; i < g->tasks.count; i++) {
        const task_info *ti = &g->tasks.items[i];
        if (!task_table_in(ti->fn, local) || !decl_has_shared(ti->frame)) continue;
        const char *id = task_id(ti->fn);
        sb_printf(o, "    for (uint32_t purr_ti = 0; purr_ti < w->purr_tasks_%s.count; purr_ti++) {\n"
                     "        const purr_task_%s *purr_t = purr_table_get(&w->purr_tasks_%s, &purr_columns_tasks_%s, purr_ti, 0);\n",
                  id, id, id, id);
        gen_rebuild_refs_type(o, (type){TY_STRUCT, ti->frame}, "purr_t->frame", local, "        ", 0);
        sb_put(o, "    }\n");
    }
    // Alive objects inside shared stores that hold references to shared objects
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        if (!decl_has_shared(d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    { const purr_store *st = &w->purr_stores[%du];\n"
                     "      for (uint32_t purr_id = 1u; purr_id <= st->count; purr_id++) {\n"
                     "          if (!purr_objects_is_alive(st, &purr_objects_desc_%s, purr_id)) continue;\n"
                     "          const uint32_t idx = purr_id - 1u, c = idx >> PURR_STORE_SHIFT, in = idx & PURR_STORE_MASK;\n",
                  s, name);
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            if (!type_has_shared(f->type)) continue;
            sb_printf(o, "          { const %s purr_v = ((const %s *)(const void *)st->rcols[%du][c])[in];\n", c_type(f->type), c_type(f->type), fi);
            gen_rebuild_refs_type(o, f->type, "purr_v", local, "            ", 0);
            sb_put(o, "          }\n");
        }
        sb_put(o, "      }\n    }\n");
    }
    sb_put(o, "    return true;\n}\n\n");
    // Another world can be the one in use: what a scene is prepared in, whose copies are unpacked beside it as it goes. And
    // its constants, for one that comes from a build that had none, or others (platform's migrate.c)
    for (int again = 0; again < (fixed ? 2 : 1); again++) {
        if (again) sb_printf(o, "static bool purr_%sconstants_again(%s *w)\n{\n    bool all = purr_objects_is_alive(&w->purr_stores[%du], &purr_objects_desc_%s, 1u);\n"
                                "    for (uint32_t i = 0; all && i < %du; i++) all = purr_constant_is(&w->purr_stores[%du], i);\n    if (all) return true;\n",
                             side, world, fixed->shared_index, type_cname(fixed), fixed->fields.count, fixed->shared_index);
        else sb_printf(o, "static bool purr_rebuild_%srefs(%s *w)\n{\n", local ? "local_" : "store_", world);
        sb_put(o, "    purr_store *const stores = purr_active_stores;\n");
        if (world_heap(prog, local)) sb_printf(o, "    purr_heaps *const match = purr_world_heaps[PURR_IN_MATCH], *const local = purr_world_heaps[PURR_IN_LOCAL];\n"
                                                  "    purr_text_use(%s);\n", local ? "NULL, &w->heap" : "&w->heap, NULL");
        if (!local) {
            sb_put(o, "    purr_stores_use(w->purr_stores);\n");
            gen_store_clock(g, o, "    ", "w");
        }
        if (again) sb_printf(o, "    purr_%sconstants_start(w);\n    purr_stores_use(stores);\n", side);
        else sb_printf(o, "    const bool ok = purr_count_%srefs(w);\n    purr_stores_use(stores);\n", local ? "local_" : "store_");
        if (world_heap(prog, local)) sb_put(o, "    purr_text_use(match, local);\n");
        sb_printf(o, "    return %s;\n}\n\n", again ? "true" : "ok");
    }
}

// The text and lists of a world's objects, the match's or the local state's
static void gen_shared_intake_walk(gen *g, const bool local)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    for (int s = 0; s < prog->shared_structs.count; s++) {
        const decl *d = prog->shared_structs.items[s];
        if (!decl_has_text(d)) continue;
        const char *name = type_cname(d);
        sb_printf(o, "    { const purr_store *st = &w->purr_stores[%du];\n"
                     "      for (uint32_t purr_id = 1u; purr_id <= st->count && in->ok; purr_id++) {\n"
                     "          if (!purr_objects_is_alive(st, &purr_objects_desc_%s, purr_id)) continue;\n"
                     "          const uint32_t idx = purr_id - 1u, c = idx >> PURR_STORE_SHIFT, in_row = idx & PURR_STORE_MASK;\n",
                  s, name);
        for (int fi = 0; fi < d->fields.count; fi++) {
            const field *f = &d->fields.items[fi];
            if (!type_has_text(f->type)) continue;
            const char *ct = shared_column_type(f->type);
            sb step = {0};
            if (!gen_intake_value(&step, g, f->type, "&purr_iv", local ? "PURR_IN_LOCAL" : intake_where(d))) continue;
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

// All the stores there are: code that isn't followed may make objects of any type
static comp_mask every_store(const gen *g)
{
    comp_mask all = mask_none();
    for (int i = 0; i < g->prog->shared_structs.count; i++) all = mask_or(all, mask_bit(i));
    return all;
}

// `place` is about to be changed where it is. Where that's in an object of a store, the address of its field is taken
// first, in a name of its own, which `place` is written through from here on: true, until stored_place_done. Where there
// is no such object (past a list's end), it's a value nothing keeps. The
// address holds while objects of the types `makes` has are made (NULL: none are)
static bool stored_place(gen *g, sb *o, const expr *place, stored_places *out, const comp_mask *makes)
{
    expr *sm = stored_field_of(g, place);
    if (!sm) return false;
    const decl *d = stored_owner(g, sm);
    if (makes && mask_has(*makes, d->shared_index)) {
        sb_put(o, "purr_objects_settle(");
        gen_store_ptr(g, o, d->shared_index);
        sb_printf(o, ", &purr_objects_desc_%s); ", type_cname(d));
    }
    const once_place *const found = once_at(g, sm); // (The loop around it makes none of its type)
    const char *at = made_up(g, "sp"), *none = made_up(g, "sn"), *where = made_up(g, "sw");
    const char *ct = shared_column_type(sm->field->type);
    const bool rows = rows_own_met(g, d);
    const bool beside = g->prog->local_objects || rows;
    const char *of = beside ? made_up(g, "sh") : NULL;
    if (beside) {
        sb_printf(o, "const %s %s = ", type_cname(d), of);
        gen_shared_handle_of(g, o, sm);
        sb_put(o, "; ");
    }
    if (found && found->write) {
        once_own(g, o, found, sm);
        sb_printf(o, "%s *%s = %s; ", ct, at, found->write);
    } else {
        once_beside(g, d, sm);
        sb_printf(o, "%s *%s = purr_smut_%s_%s(", ct, at, type_cname(d), field_cname(sm->field));
        gen_store_ptr(g, o, d->shared_index);
        sb_put(o, ", ");
        if (beside) sb_put(o, of);
        else gen_shared_handle_of(g, o, sm);
        sb_put(o, "); ");
    }
    sb_printf(o, "%s %s; const uint32_t %s = %s ? ", ct, none, where, at);
    sb id = {0}, st = {0};
    if (beside) sb_printf(&id, "%s.id", of);
    if (rows) gen_store_ptr(g, &st, d->shared_index);
    sb_put(o, shared_where(g->prog, d, st.data, id.data));
    sb_printf(o, " : PURR_IN_SCRATCH; (void)%s; if (!%s) { memset(&%s, 0, sizeof %s); %s = &%s; } ", where, at, none, none, at, none);
    sb through = {0};
    sb_printf(&through, "(*%s)", at);
    sm->hoisted = through.data;
    sm->hoisted_where = where;
    sm->hoisted_once = found && found->write;
    vec_push(*out, sm);
    return true;
}

static void stored_place_done(const stored_places *of)
{
    for (int i = 0; i < of->count; i++) {
        of->items[i]->hoisted = of->items[i]->hoisted_where = NULL;
        of->items[i]->hoisted_once = false;
    }
}

// What the call `e` changes of objects in a store, each taken by its address before it runs. Whether there was any;
// gen_stored_call_done ends it
static bool gen_stored_call(gen *g, sb *o, const expr *e, stored_places *out)
{
    if (!g->prog->uses_shared) return false;
    sb taken = {0};
    const decl *m = e->call == CALL_FUNCTION || e->call == CALL_METHOD ? e->method : NULL;
    comp_mask makes = m ? m->shared_allocs : mask_none();
    if (m && (m->shared_unknown || m->is_virtual || m->is_override || m->replaced_by || m->takes_action)) makes = every_store(g);
    if (e->kind == E_METHOD && e->object) {
        const bool changes = m ? m->is_mut_method && m->owner && !m->owner->is_shared
                               : e->call == CALL_MAP ? map_changes(e) : e->call == CALL_LIST || e->call == CALL_GRID || e->call == CALL_RANDOM ? writes(e)
                               : e->call == CALL_VISIBILITY ? (e->visibility_operation & (VISIBILITY_RECEIVER | VISIBILITY_MUT)) == (VISIBILITY_RECEIVER | VISIBILITY_MUT)
                               : e->call == CALL_SKINNED && !skinned_static(e->skin_operation) && skinned_changes_pose(e->skin_operation);
        if (changes) stored_place(g, &taken, e->object, out, &makes);
    }
    for (int i = 0; i < e->args.count; i++) {
        const param *p = m && i < m->params.count ? &m->params.items[i] : NULL;
        if (p ? p->mode == PARAM_MUT || p->is_out : e->args.items[i]->is_out || (i < 32 && ((e->arg_mut | e->arg_out) >> i & 1u))) {
            stored_place(g, &taken, e->args.items[i], out, &makes);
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
    const once_place *const found = once_at(g, sm);
    if (s->target == sm && !type_needs_own(sm->field->type) && !is_optional_field(sm) && found && found->write) {
        indent(g, o);
        sb_put(o, "{ ");
        once_own(g, o, found, sm);
        if (s->op == T_ASSIGN) { // What it reads is read where there's nothing to write it to, too: that can be what's wrong
            sb_printf(o, "const %s purr_put = ", c_type(sm->field->type));
            gen_value_of(g, o, s->value, sm->field->type);
            sb_printf(o, "; if (%s) *%s = purr_put; }\n", found->write, found->write);
            return;
        }
        sb_printf(o, "if (%s) *%s = ", found->write, found->write);
        gen_binary(g, o, compound_op(s->op), left, s->value, s->target->type, operator_by(g, s));
        sb_put(o, "; }\n");
        return;
    }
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
    stored_place(g, o, s->target, &places, NULL); // (What makes the value is in temporaries already)
    sb_put(o, "\n");
    if (left != s->target) g->read_before = left; // As the caller found it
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
    once_beside(g, d, s->target);
    indent(g, o);
    if (s->op != T_ASSIGN && !type_needs_own(ft)) {
        sb_printf(o, "{ %s *purr_sp = purr_smut_%s_%s(", c_type(ft), name, fn);
        gen_store_ptr(g, o, d->shared_index);
        sb_put(o, ", purr_sh); if (purr_sp) *purr_sp = ");
        if (!cur.kept) cur.hoisted = "(*purr_sp)";
        gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, operator_by(g, s));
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
    else gen_binary(g, o, compound_op(s->op), &cur, s->value, s->target->type, operator_by(g, s));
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
    sb_printf(o, "purr_gather_push_to(purr_log, %du, &purr_ge, (uint32_t)sizeof purr_ge, purr_objects_gather_share(purr_sh.id));\n",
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
        const decl *const sd = g->prog->shared_structs.items[s];
        const char *sn = type_cname(sd);
        sb_printf(o, "typedef struct purr_sa_%s_new_%d { %s *dst; uint32_t old_id; purr_shared_data_%s data;%s } purr_sa_%s_new_%d;\n",
                  name, s, sn, sn, causal_keyed ? " uint64_t by;" : "", name, s);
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
                 "            const uint8_t *const purr_gv = purr_gat + 8u;\n            (void)purr_gv;\n"
                 "            switch (purr_gtag) {\n",
              name);
    for (int s = 0; s < g->prog->shared_structs.count; s++) {
        const decl *sd = g->prog->shared_structs.items[s];
        const char *sn = type_cname(sd);
        if (mask_has(sys->shared_rcs, s) && !decl_needs_own(sd) && !sd->can_cycle) {
            for (int now = 0; now < 2; now++) {
                sb_printf(o, "            case %du: {\n"
                             "                purr_sa_%s_asg purr_e; memcpy(&purr_e, purr_gv, sizeof purr_e);\n", 1 + s * 4 + now, name);
                sb_printf(o, "                if (purr_e.new_id) purr_objects_retain(&purr_w->purr_stores[%du], &purr_objects_desc_%s, purr_e.new_id);\n"
                             "                if (purr_e.old_id) purr_objects_release%s(&purr_w->purr_stores[%du], &purr_objects_desc_%s, purr_e.old_id);\n"
                             "                break;\n            }\n",
                          s, sn, now ? "_now" : "", s, sn);
            }
        }
        if (mask_has(sys->shared_allocs, s) && !decl_needs_own(sd) && !sd->can_cycle) {
            sb_printf(o, "            case %du: {\n"
                         "                purr_sa_%s_new_%d purr_e; memcpy(&purr_e, purr_gv, sizeof purr_e);\n"
                         "                const %s purr_ns = purr_snew_owned_%s(&purr_w->purr_stores[%du], purr_e.data%s);\n"
                         "                purr_e.dst->id = purr_ns.id;\n"
                         "                if (purr_e.old_id) purr_objects_release(&purr_w->purr_stores[%du], &purr_objects_desc_%s, purr_e.old_id);\n"
                         "                break;\n            }\n",
                      1 + s * 4 + 2, name, s, sn, sn, s, causal_keyed ? ", purr_e.by" : "", s, sn);
            sb_printf(o, "            case %du: {\n"
                         "                purr_sa_%s_new_%d purr_e; memcpy(&purr_e, purr_gv, sizeof purr_e);\n"
                         "                const %s purr_ns = purr_snew_owned_%s(&purr_w->purr_stores[%du], purr_e.data%s);\n"
                         "                purr_e.dst->id = purr_ns.id;\n"
                         "                if (purr_e.old_id) purr_objects_release_now(&purr_w->purr_stores[%du], &purr_objects_desc_%s, purr_e.old_id);\n"
                         "                break;\n            }\n",
                      1 + s * 4 + 3, name, s, sn, sn, s, causal_keyed ? ", purr_e.by" : "", s, sn);
        }
    }
    sb_put(o, "            default: break;\n"
              "            }\n"
              "        }\n"
              "    }\n"
              "}\n\n");
}
