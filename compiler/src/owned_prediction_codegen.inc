// What a predicted tick runs, compares and draws. A mut parameter also reads
// the whole value: if two systems update different fields, both must run.
typedef struct prediction_uses {
    VEC(const decl *) reads;
    VEC(const decl *) writes;
    VEC(const decl *) visited;
    VEC(const decl *) observed_tasks;
    bool observes_all;
    bool writes_all;
    bool reaches_others;
} prediction_uses;
typedef struct prediction_plan {
    prediction_uses *uses;
    prediction_uses outside; // Match code that can run without a system starting it this tick
    bool *private_tasks;
    bool skips_globals;
} prediction_plan;

static void prediction_read(prediction_uses *u, const decl *d, bool write)
{
    if (!d || d->is_local || (d->kind != DECL_COMPONENT && d->kind != DECL_SINGLETON)) return;
    bool found = false;
    for (int i = 0; i < u->reads.count; i++) found |= u->reads.items[i] == d;
    if (!found) vec_push(u->reads, d);
    if (!write) return;
    found = false;
    for (int i = 0; i < u->writes.count; i++) found |= u->writes.items[i] == d;
    if (!found) vec_push(u->writes, d);
}
static void prediction_code(const program *p, prediction_uses *u, const decl *d);

// The stores of the objects a value of type `t` has in it
static void prediction_stores_of(const type t, type_walk *been, comp_mask *of)
{
    if (!t.decl) return;
    if (t.kind == TY_STRUCT && t.decl->is_shared) {
        *of = mask_or(*of, mask_bit(t.decl->shared_index));
        return;
    }
    if (!type_has_shared(t) || !type_walk_new(been, t.decl)) return;
    for (int i = 0; i < t.decl->fields.count; i++) prediction_stores_of(t.decl->fields.items[i].type, been, of);
}

// Whether a value of `d`'s leads to an object of one of the stores `to`, through others too
static bool prediction_leads_to(const program *p, const decl *d, const comp_mask to)
{
    comp_mask of = mask_none(), had;
    type_walk been = {0};
    for (int i = 0; i < d->fields.count; i++) prediction_stores_of(d->fields.items[i].type, &been, &of);
    do {
        had = of;
        for (int s = 0; s < p->shared_structs.count; s++) {
            if (!mask_has(had, s)) continue;
            type_walk in = {0};
            for (int i = 0; i < p->shared_structs.items[s]->fields.count; i++) prediction_stores_of(p->shared_structs.items[s]->fields.items[i].type, &in, &of);
        }
    } while (!mask_eq(had, of));
    return mask_intersects(of, to);
}

// What an object holds is part of whatever has it, so code that changes one changes all that can lead to it: what reads any
// of those needs it run first, and a singleton that can have one is as the predicted ticks left it
static void prediction_objects(const program *p, prediction_uses *u, const comp_mask written)
{
    if (!p->uses_shared || !mask_any(written)) return;
    for (int i = 0; i < p->components.count; i++) {
        const decl *d = p->components.items[i];
        if (!d->is_local && decl_has_shared(d) && prediction_leads_to(p, d, written)) prediction_read(u, d, true);
    }
    for (int i = 0; i < p->singletons.count; i++) {
        const decl *d = p->singletons.items[i];
        if (!d->is_local && decl_has_shared(d) && prediction_leads_to(p, d, written)) prediction_read(u, d, true);
    }
}
static void prediction_stmt(const program *p, prediction_uses *u, const stmt *s);
static void prediction_event(const program *p, prediction_uses *u, const decl *event)
{
    for (int i = 0; i < p->handlers.count; i++) {
        const decl *h = p->handlers.items[i];
        if (!h->is_local && h->event == event) prediction_code(p, u, h);
    }
}
static void prediction_expr(const program *p, prediction_uses *u, const expr *e)
{
    if (!e) return;
    if (!e->local_world) {
        // Match-only sends inherit their handlers' dependencies. Events heard
        // locally, visibility, snaps and opaque calls are observable themselves.
        if (e->call == CALL_SPAWN || e->call == CALL_VISIBILITY || e->call == CALL_SNAP
            || e->call == CALL_TASK || e->call == CALL_TASKS || (e->method && e->method->is_extern)
            || (e->call == CALL_SEND && (!e->type_decl || e->type_decl->listeners.count))) u->reaches_others = true;
        if (e->call == CALL_TASKS) {
            // CancelAll can also end a task waiting for the named one.
            if (!e->task_fns.count || e->tasks_call == 2) u->observes_all = true;
            for (int i = 0; i < e->task_fns.count; i++) vec_push(u->observed_tasks, e->task_fns.items[i]);
        }
        if (e->call == CALL_SEND) prediction_event(p, u, e->type_decl);
        if (e->call == CALL_SPAWN) {
            for (int c = 0; c < p->components.count; c++) if (mask_has(e->spawn_mask, c)) prediction_read(u, p->components.items[c], true);
            for (int h = 0; h < p->handlers.count; h++) {
                const decl *handler = p->handlers.items[h];
                if (!handler->is_local && (handler->event == p->early_spawned || handler->event == p->spawned)
                    && mask_subset(handler->need_mask, e->spawn_mask)
                    && !mask_intersects(handler->without_mask, e->spawn_mask)) prediction_code(p, u, handler);
            }
        }
        if (e->call == CALL_ADD || e->call == CALL_REMOVE || e->call == CALL_PARENT) {
            // Add/Remove lifecycle and dynamically selected entity targets can
            // change later row admission. Keep these writers conservatively.
            u->writes_all = true;
            for (int h = 0; h < p->handlers.count; h++) {
                const decl *handler = p->handlers.items[h];
                if (!handler->is_local && handler->event->builtin) prediction_code(p, u, handler);
            }
        }
        if (e->call == CALL_FINISH || e->call == CALL_JOIN_AGAIN || e->call == CALL_KEEP || e->call == CALL_MOVE_SCENE) u->writes_all = true;
        if (e->call == CALL_DESTROY || e->call == CALL_LOAD || e->call == CALL_UNLOAD) {
            u->writes_all = true;
            prediction_event(p, u, p->destroyed);
            if (e->call != CALL_DESTROY) {
                prediction_event(p, u, p->early_spawned);
                prediction_event(p, u, p->spawned); // None where nothing names it
            }
        }
    }
    if (e->method && !e->method->is_extern) prediction_code(p, u, e->method);
    const decl *callable = e->object ? e->object->type.decl : NULL;
    for (int i = 0; callable && i < callable->call_targets.count; i++) prediction_code(p, u, callable->call_targets.items[i]);
    prediction_expr(p, u, e->object); prediction_expr(p, u, e->lhs); prediction_expr(p, u, e->rhs); prediction_expr(p, u, e->cond);
    for (int i = 0; i < e->args.count; i++) prediction_expr(p, u, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) prediction_expr(p, u, e->inits.items[i].value);
    // A Spawn through a value spawns what the Spawn of any prefab it can name does (check_prefab_choice)
    for (int i = 0; i < e->prefab_choices.count; i++) prediction_expr(p, u, e->prefab_choices.items[i]);
    prediction_stmt(p, u, e->block);
    prediction_expr(p, u, e->lambda_body);
}
static void prediction_stmt(const program *p, prediction_uses *u, const stmt *s)
{
    if (!s) return;
    prediction_expr(p, u, s->cond); prediction_expr(p, u, s->value); prediction_expr(p, u, s->target);
    prediction_expr(p, u, s->property_set); prediction_expr(p, u, s->by); prediction_expr(p, u, s->offset);
    if (s->operator_decl) prediction_code(p, u, s->operator_decl);
    prediction_stmt(p, u, s->init); prediction_stmt(p, u, s->step); prediction_stmt(p, u, s->then_stmt); prediction_stmt(p, u, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) prediction_stmt(p, u, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].labels.count; k++) prediction_expr(p, u, s->cases.items[i].labels.items[k]);
        for (int k = 0; k < s->cases.items[i].body.count; k++) prediction_stmt(p, u, s->cases.items[i].body.items[k]);
    }
}
static void prediction_code(const program *p, prediction_uses *u, const decl *d)
{
    for (int i = 0; i < u->visited.count; i++) if (u->visited.items[i] == d) return;
    vec_push(u->visited, d);
    if (d->per_entity) {
        prediction_read(u, p->owner, false); // Input routing and predicted membership.
        prediction_read(u, p->hierarchy[0], false);
    }
    for (int i = 0; i < d->params.count; i++) {
        const param *a = &d->params.items[i];
        if (a->mode == PARAM_READ || a->mode == PARAM_MUT) prediction_read(u, a->type.decl, a->mode == PARAM_MUT);
    }
    for (int i = 0; i < d->world_uses.count; i++) prediction_read(u, d->world_uses.items[i].component, d->world_uses.items[i].writes);
    // What a query reads of the tick's start is what the tick before left: its writers are wanted as any read's are
    for (int i = 0; i < d->previous_reads.count; i++) prediction_read(u, d->previous_reads.items[i], false);
    prediction_objects(p, u, d->shared_writes); // (Those of all it calls too)
    // Task registries are not yet partitioned by causal ownership.
    if (d->starts_tasks || d->task_access[0]) u->writes_all = true;
    prediction_stmt(p, u, d->body);
}
// Systems on near rows and explicit queries for Far are roots. The latter
// only run in prediction. A match-wide system can affect any
// row through World, spawns or lifecycle code, or have effects outside its
// arguments. Only a pure singleton producer can be left to confirmation.
// Ordinary presentation reads use the confirmed clock for such singletons.
// A task that resumes independently still needs all its inputs.
// Where filters alone leave anything out, a client predicts all the match but that.
static bool prediction_root(const program *p, const decl *s, const prediction_uses *u)
{
    if (!p->owned_prediction && p->predict_range <= 0.0) return true;
    if (s->per_entity || s->extern_system || u->writes_all || u->reaches_others) return true;
    for (int i = 0; i < u->writes.count; i++) {
        const decl *d = u->writes.items[i];
        if (d->kind == DECL_COMPONENT || d->builtin) return true;
    }
    return false;
}
// An entity's own task is local to it only if its code cannot write
// elsewhere. Use this same rule when resuming and comparing tasks.
static bool prediction_private_task(const program *p, const decl *fn)
{
    prediction_uses uses = {0};
    prediction_code(p, &uses, fn);
    if (uses.writes_all || uses.reaches_others || p->task_slots[0]) return false;
    for (int i = 0; i < uses.writes.count; i++) if (uses.writes.items[i]->kind == DECL_SINGLETON) return false;
    for (int i = 0; i < uses.visited.count; i++) {
        const decl *d = uses.visited.items[i];
        if (d->world_uses.count || (d != fn && d->event)) return false;
    }
    return true;
}

static bool prediction_observes_task(const prediction_uses *u, const decl *fn)
{
    if (u->observes_all) return true;
    for (int i = 0; i < u->observed_tasks.count; i++) if (u->observed_tasks.items[i] == fn) return true;
    return false;
}

static prediction_plan *prediction_plan_of(gen *g)
{
    if (g->prediction_plan) return g->prediction_plan;
    prediction_plan *plan = NEW(prediction_plan);
    const size_t count = g->prog->systems.count ? (size_t)g->prog->systems.count : 1u;
    plan->uses = arena_alloc(sizeof(prediction_uses) * count);
    memset(plan->uses, 0, sizeof(prediction_uses) * count);
    const program *p = g->prog;
    for (int i = 0; i < p->systems.count; i++) {
        const decl *s = p->systems.items[i];
        prediction_code(p, &plan->uses[i], s);
        if (!prediction_root(p, s, &plan->uses[i])) plan->skips_globals = true;
    }
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        if (task_table_in(fn, false)) prediction_code(p, &plan->outside, fn);
    }
    for (int i = 0; i < p->handlers.count; i++) {
        const decl *h = p->handlers.items[i];
        if (!h->is_local && (h->event->is_command || h->event->builtin)) prediction_code(p, &plan->outside, h);
    }
    // A view can read a confirmed singleton directly. A Changed listener
    // needs its transition during the tick, as do match handlers.
    for (int i = 0; i < p->changed.count; i++) {
        const decl *event = p->changed.items[i];
        prediction_read(&plan->outside, event->watches, false);
        prediction_event(p, &plan->outside, event);
    }
    if (g->tasks.count) plan->private_tasks = arena_alloc((size_t)g->tasks.count * sizeof *plan->private_tasks);
    for (int i = 0; i < g->tasks.count; i++) {
        const decl *fn = g->tasks.items[i].fn;
        bool alone = task_table_in(fn, false) && prediction_private_task(p, fn)
            && !prediction_observes_task(&plan->outside, fn);
        for (int k = 0; alone && k < p->systems.count; k++) alone = !prediction_observes_task(&plan->uses[k], fn);
        plan->private_tasks[i] = alone;
    }
    return g->prediction_plan = plan;
}
static bool prediction_produces(const prediction_uses *producer, const prediction_uses *consumer)
{
    if (producer->writes_all && consumer->reads.count) return true;
    for (int i = 0; i < producer->writes.count; i++) for (int j = 0; j < consumer->reads.count; j++)
        if (producer->writes.items[i] == consumer->reads.items[j]) return true;
    return false;
}
static void gen_prediction_selection(gen *g)
{
    const program *p = g->prog;
    if (!predicts_near(g) || !p->systems.count) return;
    prediction_plan *plan = prediction_plan_of(g);
    sb *o = &g->c;
    const int sys_n = p->systems.count;
    const int words = (sys_n + 63) / 64;
    const int match_n = arch_side_count(g, false);
    const bool has_far_col = comp_stored_count(g, p->predict_far->index) > 0;
    bool asks_far = false;
    for (int i = 0; i < sys_n; i++) asks_far |= mask_has(p->systems.items[i]->need_mask, p->predict_far->index);
    const bool use_far_bits = asks_far && has_far_col;
    uint64_t *global_elig = arena_alloc((size_t)words * sizeof *global_elig);
    uint64_t *root_bits = arena_alloc((size_t)words * sizeof *root_bits);
    memset(global_elig, 0, (size_t)words * sizeof *global_elig);
    memset(root_bits, 0, (size_t)words * sizeof *root_bits);
    for (int i = 0; i < sys_n; i++) {
        const decl *s = p->systems.items[i];
        const uint64_t bit = UINT64_C(1) << (i & 63);
        if (!s->per_entity) global_elig[i >> 6] |= bit;
        if (prediction_root(p, s, &plan->uses[i]) || prediction_produces(&plan->uses[i], &plan->outside))
            root_bits[i >> 6] |= bit;
    }
    sb_printf(o, "static void purr_predict_select(purr_world *w)\n{\n    uint64_t elig[%d] = {", words);
    for (int w = 0; w < words; w++) sb_printf(o, "%sUINT64_C(0x%llx)", w ? ", " : "", (unsigned long long)global_elig[w]);
    sb_put(o, "};\n");
    if (match_n > 0) {
        uint64_t *row_bits = arena_alloc((size_t)words * sizeof *row_bits);
        sb_printf(o, "    static const uint64_t purr_arch_near_sys[PURR_MATCH_ARCHETYPES][%d] = {\n", words);
        for (int a = 0; a < p->archetypes.count; a++) {
            if (arch_local(g, a)) continue;
            memset(row_bits, 0, (size_t)words * sizeof *row_bits);
            for (int i = 0; i < sys_n; i++) {
                const decl *s = p->systems.items[i];
                if (s->per_entity && !mask_has(s->need_mask, p->predict_far->index) && runs_on(g, s, a))
                    row_bits[i >> 6] |= UINT64_C(1) << (i & 63);
            }
            sb_put(o, "        {");
            for (int w = 0; w < words; w++) sb_printf(o, "%sUINT64_C(0x%llx)", w ? ", " : "", (unsigned long long)row_bits[w]);
            sb_put(o, "},\n");
        }
        sb_put(o, "    };\n");
        if (use_far_bits) {
            sb_printf(o, "    static const uint64_t purr_arch_far_sys[PURR_MATCH_ARCHETYPES][%d] = {\n", words);
            for (int a = 0; a < p->archetypes.count; a++) {
                if (arch_local(g, a)) continue;
                memset(row_bits, 0, (size_t)words * sizeof *row_bits);
                for (int i = 0; i < sys_n; i++) {
                    const decl *s = p->systems.items[i];
                    if (s->per_entity && mask_has(s->need_mask, p->predict_far->index) && runs_on(g, s, a))
                        row_bits[i >> 6] |= UINT64_C(1) << (i & 63);
                }
                sb_put(o, "        {");
                for (int w = 0; w < words; w++) sb_printf(o, "%sUINT64_C(0x%llx)", w ? ", " : "", (unsigned long long)row_bits[w]);
                sb_put(o, "},\n");
            }
            sb_put(o, "    };\n");
        }
        const bool has_cache = has_far_col && rows_cache_count(g) > 0;
        if (has_cache) {
            sb_put(o, "    static const int16_t purr_far_plan[PURR_MATCH_ARCHETYPES] = {");
            for (int a = 0, ai = 0; a < p->archetypes.count; a++) {
                if (arch_local(g, a)) continue;
                const int pid = arch_stores(g, a, p->predict_far->index) ? rows_cache_far_plan(g, a) : -1;
                sb_printf(o, "%s%d", ai++ ? ", " : "", pid);
            }
            sb_put(o, "};\n");
        }
        sb_put(o, "    for (uint32_t ai = 0u; ai < PURR_MATCH_ARCHETYPES; ai++) {\n"
                  "        const uint32_t arch = purr_match_arches[ai];\n"
                  "        const purr_table *t = purr_arch_table_c(w, arch);\n");
        if (has_far_col) {
            sb_put(o, "        bool near_ok = false, far_ok = false;\n        (void)far_ok;\n"
                      "        const uint16_t col = purr_comp_col_purr_far[arch];\n"
                      "        if (col == UINT16_MAX) {\n            near_ok = t->count != 0u;\n        }");
            if (has_cache) {
                sb_put(o, " else if (!t->holes && purr_far_plan[ai] >= 0 && w->purr_rows_cache && w->purr_rows_cache->abi == PURR_ROWS_CACHE_ABI\n"
                          "            && (uint32_t)purr_far_plan[ai] < w->purr_rows_cache->plans && w->purr_rows_cache->plan[purr_far_plan[ai]].chunks == t->chunks\n"
                          "            && w->purr_rows_cache->plan[purr_far_plan[ai]].all_ready) {\n"
                          "            const uint32_t pass = w->purr_rows_cache->plan[purr_far_plan[ai]].total_pass;\n"
                          "            near_ok = pass > 0u;\n            far_ok = pass < t->count;\n        }");
            }
            sb_printf(o, " else {\n            purr_predict_arch_flags(t, purr_arches[arch].columns, col - 1u, %s, &near_ok, &far_ok);\n        }\n"
                         "        if (near_ok) for (uint32_t j = 0u; j < %du; j++) elig[j] |= purr_arch_near_sys[ai][j];\n",
                      use_far_bits ? "true" : "false", (unsigned)words);
            if (use_far_bits) {
                sb_printf(o, "        if (far_ok) for (uint32_t j = 0u; j < %du; j++) elig[j] |= purr_arch_far_sys[ai][j];\n", (unsigned)words);
            }
        } else {
            sb_printf(o, "        if (t->count != 0u) for (uint32_t j = 0u; j < %du; j++) elig[j] |= purr_arch_near_sys[ai][j];\n", (unsigned)words);
        }
        sb_put(o, "    }\n");
    }
    sb_printf(o, "    static const uint64_t root[%d] = {", words);
    for (int w = 0; w < words; w++) sb_printf(o, "%sUINT64_C(0x%llx)", w ? ", " : "", (unsigned long long)root_bits[w]);
    sb_put(o, "};\n");
    // Propagate selection through producer bitsets instead of scanning an edge list each tick.
    bool has_edges = false;
    for (int consumer = 0; !has_edges && consumer < sys_n; consumer++) {
        for (int producer = 0; !has_edges && producer < sys_n; producer++) {
            if (consumer != producer && prediction_produces(&plan->uses[producer], &plan->uses[consumer])) has_edges = true;
        }
    }
    if (has_edges) {
        sb_printf(o, "    static const uint64_t deps[%d][%d] = {\n", sys_n, words);
        uint64_t *row_bits = arena_alloc((size_t)words * sizeof *row_bits);
        for (int consumer = 0; consumer < sys_n; consumer++) {
            memset(row_bits, 0, (size_t)words * sizeof *row_bits);
            for (int producer = 0; producer < sys_n; producer++) {
                if (consumer != producer && prediction_produces(&plan->uses[producer], &plan->uses[consumer]))
                    row_bits[producer >> 6] |= UINT64_C(1) << (producer & 63);
            }
            sb_put(o, "        {");
            for (int w = 0; w < words; w++) sb_printf(o, "%sUINT64_C(0x%llx)", w ? ", " : "", (unsigned long long)row_bits[w]);
            sb_put(o, "},\n");
        }
        sb_printf(o, "    };\n"
                     "    uint64_t sel[%d], front[%d];\n"
                     "    for (uint32_t j = 0u; j < %du; j++) sel[j] = front[j] = elig[j] & root[j];\n"
                     "    for (;;) {\n"
                     "        uint64_t next[%d] = {0}, any = 0u;\n"
                     "        for (uint32_t k = 0u; k < %du; k++) {\n"
                     "            uint64_t m = front[k];\n"
                     "            while (m) {\n"
                     "                const uint32_t c = (k << 6) + (uint32_t)__builtin_ctzll(m);\n"
                     "                m &= m - 1u;\n"
                     "                for (uint32_t j = 0u; j < %du; j++) next[j] |= deps[c][j];\n"
                     "            }\n"
                     "        }\n"
                     "        for (uint32_t j = 0u; j < %du; j++) {\n"
                     "            front[j] = next[j] & elig[j] & ~sel[j];\n"
                     "            sel[j] |= front[j];\n"
                     "            any |= front[j];\n"
                     "        }\n"
                     "        if (!any) break;\n"
                     "    }\n"
                     "    for (uint32_t i = 0u; i < %du; i++) w->purr_selected[i] = (sel[i >> 6] >> (i & 63u) & 1u) != 0u;\n",
                  words, words, (unsigned)words, words, (unsigned)words, (unsigned)words, (unsigned)words, (unsigned)sys_n);
    } else {
        sb_printf(o, "    for (uint32_t i = 0u; i < %du; i++) w->purr_selected[i] = ((elig[i >> 6] & root[i >> 6]) >> (i & 63u) & 1u) != 0u;\n", (unsigned)sys_n);
    }
    sb_put(o, "}\n\n");
}
static void gen_prediction_singleton_users(gen *g, const decl *d, bool writers)
{
    prediction_plan *plan = prediction_plan_of(g);
    const prediction_uses *outside = &plan->outside;
    const int count = writers ? outside->writes.count : outside->reads.count;
    for (int k = 0; k < count; k++) {
        if ((writers ? outside->writes.items[k] : outside->reads.items[k]) == d) { sb_put(&g->c, "true"); return; }
    }
    bool first = true;
    for (int i = 0; i < g->prog->systems.count; i++) {
        const prediction_uses *u = &plan->uses[i];
        bool used = false;
        if (writers) {
            for (int k = 0; k < u->writes.count; k++) used |= u->writes.items[k] == d;
        } else {
            for (int k = 0; k < u->reads.count; k++) used |= u->reads.items[k] == d;
        }
        if (used) { sb_printf(&g->c, "%sp->purr_selected[%d]", first ? "" : " || ", i); first = false; }
    }
    if (first) sb_put(&g->c, "false");
}

// Whether some ticks use `d` and others don't, by what's near in them
static bool prediction_singleton_varies(gen *g, const decl *d)
{
    const prediction_plan *plan = prediction_plan_of(g);
    if (d->is_local || d->builtin || d == g->prog->time) return false;
    for (int k = 0; k < plan->outside.reads.count; k++) if (plan->outside.reads.items[k] == d) return false;
    for (int i = 0; i < g->prog->systems.count; i++) {
        for (int k = 0; k < plan->uses[i].reads.count; k++) if (plan->uses[i].reads.items[k] == d) return true;
    }
    return false;
}

// Whether no predicted tick can use `d`, whatever is near in it: nothing that runs in one, for itself or for what another
// reads, has to do with it. Views have such a singleton from the confirmed world (purr_far_singleton_<name>)
static bool prediction_singleton_idle(gen *g, const decl *d)
{
    if (d->builtin || !prediction_singleton_varies(g, d)) return false;
    const program *p = g->prog;
    const prediction_plan *plan = prediction_plan_of(g);
    bool *const runs = arena_alloc((size_t)p->systems.count * sizeof *runs);
    for (int i = 0; i < p->systems.count; i++) {
        runs[i] = prediction_root(p, p->systems.items[i], &plan->uses[i]) || prediction_produces(&plan->uses[i], &plan->outside);
    }
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < p->systems.count; i++) {
            for (int k = 0; !runs[i] && k < p->systems.count; k++) {
                if (runs[k] && prediction_produces(&plan->uses[i], &plan->uses[k])) runs[i] = more = true;
            }
        }
    }
    for (int i = 0; i < p->systems.count; i++) {
        for (int k = 0; runs[i] && k < plan->uses[i].reads.count; k++) if (plan->uses[i].reads.items[k] == d) return false;
    }
    return true;
}

static void gen_prediction_singleton_guard(gen *g, const decl *d)
{
    sb_put(&g->c, "    if (");
    gen_prediction_singleton_users(g, d, false);
    sb_put(&g->c, ") {\n");
}
