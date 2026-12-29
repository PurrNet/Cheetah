// ---------------------------------------------------------------------------
// Entities the code running has just spawned (made.h)
//
// A World call that can be of one (expr.made) asks the queue first, and only for an entity spawned this tick by code
// that says where its Spawns start (purr_made_run, purr/jobs.h). What it finds is the component among the values the
// Spawn was queued with (purr_made_at_<Component>), which is what the entity's row will be made from. So a read is of that,
// a change is made there, and nothing is put back anywhere.
//
// Its text and lists are in the component's own heap from the Spawn on, so the block of an Edit changes them as it does a
// row's.

// What a look at `d` hands its [Made] function beside the world: the copies the code holds of what it reads
static const char *made_context(const decl *d)
{
    return d->made_by && takes_world_bindings(d->made_by) ? ", purr_bindings" : "";
}

// Runs the [Made] function of a component on what an entity of archetype `a` is spawned with, where it has all that takes
static void gen_made_by(gen *g, sb *o, const decl *d, const int a)
{
    const decl *by = d->made_by;
    if (!by) return;
    sb has = {0};
    for (int i = 0; i < by->params.count; i++) {
        const param *p = &by->params.items[i];
        if (p->type.kind != TY_COMPONENT) continue;
        const int c = p->type.decl->index;
        if (c < 0 || !arch_stores(g, a, c)) return;
        if (comp_sparse(g, c)) sb_printf(&has, "%sc->data.spawn%d.values.purr_has_%s", has.len ? " && " : "", a, type_cname(p->type.decl));
    }
    sb_put(o, "        ");
    if (has.len) sb_printf(o, "if (%s) ", has.data);
    // What it asks of other new entities can come round to this one, which gives what it has by then
    if (d->made_again) sb_printf(o, "{ purr_making purr_is = {purr_making_now, &c->data.spawn%d.values.%s}; if (purr_making_begins(&purr_is)) { ", a, type_cname(d));
    sb_printf(o, "%s(", routine_cname(by));
    const char *between = "";
    if (takes_world(by)) {
        sb_printf(o, "%s", changes_world(by) ? "(purr_world *)(uintptr_t)w" : "w");
        between = ", ";
    }
    if (takes_world_bindings(by)) {
        sb_printf(o, "%spurr_bindings", between);
        between = ", ";
    }
    for (int i = 0; i < by->params.count; i++) {
        const param *p = &by->params.items[i];
        if (p->type.kind == TY_WORLD) continue;
        if (p->type.kind == TY_ENTITY) sb_printf(o, "%se", between);
        else sb_printf(o, "%s%sc->data.spawn%d.values.%s", between, is_pointer_param(p) ? "&" : "", a, type_cname(p->type.decl));
        between = ", ";
        if (takes_where(p)) sb_printf(o, ", %s", decl_where(p->type.decl));
        if (p->owner_context) sb_put(o, p->owner_world ? ", e, (purr_world *)(uintptr_t)w" : ", e");
    }
    sb_put(o, d->made_again ? "); purr_making_now = purr_is.outer; } }\n" : ");\n");
}

// The component the entity in the C variable `at` was spawned with, or NULL: one with a row, or one another run spawned
static void gen_made_ask(gen *g, sb *o, const expr *e, const char *at)
{
    (void)g;
    const decl *d = e->type_decl;
    const char *world = d->is_local ? "purr_l" : "purr_w";
    if (e->through && e->through != d) sb_printf(o, "!purr_made_has_%s(%s, %s) ? NULL : ", type_cname(e->through), world, at);
    sb_printf(o, "purr_made_at_%s(%s%s, %s)", type_cname(d), world, made_context(d), at);
}

// The call as it is of an entity that has a row, `at` in the place of its entity
static void gen_made_other(gen *g, sb *o, const expr *e, const int arg, const char *at)
{
    expr *const entity = e->args.items[arg];
    const char *const was = entity->hoisted;
    const expr *const plain = g->made_plain;
    entity->hoisted = at;
    g->made_plain = e;
    gen_expr(g, o, e);
    g->made_plain = plain;
    entity->hoisted = was;
}

// Where an entity that can be a made one is, from it up: `m` the product of the made ones' Transforms, and `up` the first
// above them that has a row, whose own the call goes on with
static void gen_made_above(gen *g, sb *o, const expr *e, const char *at)
{
    const bool point = str_eq_c(e->name, "ParentPoint"), own = str_eq_c(e->name, "LocalToWorld");
    const char *p = world_prefix(e->local_world), *world = e->local_world ? "purr_l" : "purr_w";
    const char *m = made_up(g, "made_matrix"), *any = made_up(g, "made_any"), *up = made_up(g, "made_up");
    sb whole = {0};
    sb_printf(&whole, "%slocal_to_world%s(%s, %s%s)", p, e->type_decl->above_read && read_looks(g, e) ? "_held" : "", world,
              e->type_decl->above_read && read_looks(g, e) ? "purr_bindings, " : "", up);
    sb_printf(o, "__extension__({ purr_float4x4 %s; bool %s = false; const purr_entity %s = %smade_above(%s%s, %s, %s, &%s, &%s); ", m, any, up, p,
              world, made_context(e->type_decl), at, own ? "true" : "false", m, any);
    sb_printf(o, "if (!purr_entity_is_null(%s)) { %s = %s ? purr_mul_f4x4(%s, %s) : %s; %s = true; } ", up, m, any, whole.data, m, whole.data, any);
    if (point) {
        const char *value = made_up(g, "made_point");
        sb_printf(o, "const purr_float3 %s = ", value);
        gen_as(g, o, e->args.items[1], (type){TY_FLOAT3, NULL});
        sb_printf(o, "; %s ? purr_transform_f4x4(%s, %s) : %s; })", any, m, value, value);
    } else sb_printf(o, "%s; })", m);
}

static void gen_made_transform(gen *g, sb *o, const expr *e, const char *at)
{
    const char *p = world_prefix(e->local_world), *world = e->local_world ? "purr_l" : "purr_w";
    if (str_eq_c(e->name, "NextSibling")) { // (One with a row can have been put under a made one)
        sb_printf(o, "%smade_next_sibling(%s, %s)", p, world, at);
        return;
    }
    sb_printf(o, "%smade_spawn(%s, %s) ? ", p, world, at);
    if (str_eq_c(e->name, "Parent")) sb_printf(o, "%smade_parent(%s, %s, false)", p, world, at);
    else if (str_eq_c(e->name, "FirstChild")) sb_printf(o, "%smade_first_child(%s, %s)", p, world, at);
    else if (str_eq_c(e->name, "ChildCount")) sb_printf(o, "%smade_child_count(%s, %s)", p, world, at);
    else if (str_eq_c(e->name, "Child")) {
        sb_printf(o, "%smade_child_at(%s, %s, ", p, world, at);
        gen_as(g, o, e->args.items[1], (type){TY_INT, NULL});
        sb_put(o, ")");
    } else if (str_eq_c(e->name, "NextUnder")) {
        sb_printf(o, "%smade_next_under(%s, %s, ", p, world, at);
        gen_as(g, o, e->args.items[1], (type){e->local_world ? TY_LOCAL_ENTITY : TY_ENTITY, NULL});
        sb_put(o, ", ");
        gen_as(g, o, e->args.items[2], (type){TY_BOOL, NULL});
        sb_put(o, ")");
    } else gen_made_above(g, o, e, at);
    sb_put(o, " : ");
    gen_made_other(g, o, e, 0, at);
}

// A read, or a Set where one is a value: false where the call is written as any other is
static bool gen_made(gen *g, sb *o, const expr *e)
{
    if (!e->made || g->made_plain == e || !e->args.count) return false;
    const bool local = e->call == CALL_WORLD ? e->type_decl->is_local : e->local_world;
    if (!local && view_reads(g)) return false; // Match entities a view reads: none of its own
    const char *at = made_up(g, "made"), *world = local ? "purr_l" : "purr_w";
    sb_printf(o, "__extension__({ const purr_entity %s = ", at);
    gen_entity_through(g, o, e->args.items[0], NULL);
    sb_put(o, "; ");
    if (e->call == CALL_EXISTS) { // Of an Entity<T>: whether it was spawned with a T
        sb_printf(o, "%smade_spawn(%s, %s) ? purr_made_has_%s(%s, %s) : ", world_prefix(local), world, at, type_cname(e->through), world, at);
        gen_made_other(g, o, e, 0, at);
        sb_put(o, "; })");
        return true;
    }
    if (e->call != CALL_WORLD && e->through) { // ...and one spawned without it is no entity
        const char *typed = made_up(g, "made");
        sb_printf(o, "const purr_entity %s = %smade_spawn(%s, %s) && !purr_made_has_%s(%s, %s) ? (purr_entity){0} : %s; ", typed, world_prefix(local),
                  world, at, type_cname(e->through), world, at, at);
        at = typed;
    }
    if (e->call == CALL_TRANSFORM) {
        gen_made_transform(g, o, e, at);
        sb_put(o, "; })");
        return true;
    }
    if (e->call == CALL_SCENE_OF) {
        sb_printf(o, "const purr_command *const purr_new = purr_made_spawn(purr_w, %s); purr_new ? purr_new->data.scene : ", at);
        gen_made_other(g, o, e, 0, at);
        sb_put(o, "; })");
        return true;
    }
    const decl *d = e->type_decl;
    const char *name = type_cname(d);
    if (str_eq_c(e->name, "Has")) {
        if (e->through && e->through != d) sb_printf(o, "(purr_made_has_%s(%s, %s) && ", type_cname(e->through), world, at);
        sb_printf(o, "purr_made_has_%s(%s, %s)%s || ", name, world, at, e->through && e->through != d ? ")" : "");
        gen_made_other(g, o, e, 0, at);
        sb_put(o, "; })");
        return true;
    }
    const char *found = made_up(g, "made_at");
    sb_printf(o, "%s *const %s = ", name, found);
    gen_made_ask(g, o, e, at);
    sb_put(o, "; ");
    if (str_eq_c(e->name, "Get")) {
        sb_printf(o, "%s ? *%s : ", found, found);
        gen_made_other(g, o, e, 0, at);
    } else if (str_eq_c(e->name, "TryGet")) {
        const expr *value = e->args.items[1];
        sb_printf(o, "purr_made_take_%s(%s, &(", name, found);
        gen_expr(g, o, value);
        sb_printf(o, "), %s) || ", place_where(g, value));
        gen_made_other(g, o, e, 0, at);
    } else {
        const char *value = made_up(g, "made_value");
        sb_printf(o, "const %s %s = ", name, value);
        gen_as(g, o, e->args.items[1], (type){TY_COMPONENT, (decl *)(uintptr_t)d});
        sb_printf(o, "; if (%s) purr_made_put_%s(%s, %s); else ", found, name, found, value);
        expr *const given = e->args.items[1];
        const char *const was = given->hoisted;
        given->hoisted = value;
        gen_made_other(g, o, e, 0, at);
        given->hoisted = was;
    }
    sb_put(o, "; })");
    return true;
}

// Where a run of `code` that looks at what it spawns starts, before anything of it runs
static void gen_made_run(gen *g, const decl *code, const bool local)
{
    if (!code->made_run) return;
    line(g, &g->c, "purr_made_run purr_made_here __attribute__((cleanup(purr_made_end)));");
    if (local) line(g, &g->c, "purr_made_begin(&purr_made_here, purr_l, &purr_l->commands);");
    else line(g, &g->c, "purr_made_begin(&purr_made_here, purr_w, purr_recording(&purr_w->commands));");
}

// What the World calls that can be of a just spawned entity are written with. After the commands (gen_command_recorders)
static void gen_made_helpers(gen *g)
{
    const program *prog = g->prog;
    if (!prog->sees_made) return;
    sb *o = &g->c;
    sb_put(o, "// Entities the code running has just spawned, whose Spawns wait in the queue (purr_made_run, purr/jobs.h)\n\n"
              "static __attribute__((noinline, unused)) purr_command *purr_made_find(const void *w, const purr_entity e, purr_made_run **of)\n{\n"
              "    for (purr_made_run *run = purr_made_now; run; run = run->outer) {\n"
              "        if (run->world != w) continue;\n"
              "        purr_queue_place at = run->last; // Most ask for what they spawned last\n"
              "        for (int pass = 0; pass < 2; pass++) {\n"
              "            for (;;) {\n"
              "                const purr_queue_place here = at;\n"
              "                purr_command *const c = purr_queue_next(run->queue, &at);\n"
              "                if (!c) break;\n"
              "                if (c->kind != PURR_CMD_SPAWN || !purr_entity_equal(c->entity, e)) continue;\n"
              "                run->last = here;\n"
              "                if (of) *of = run;\n"
              "                return c;\n"
              "            }\n"
              "            at = run->from;\n"
              "        }\n"
              "    }\n    return NULL;\n}\n\n"
              "// (A match entity's key says the tick it was made in: any other is told apart by that alone)\n"
              "PURR_INLINE_HELPER purr_command *purr_made_spawn(const purr_world *w, const purr_entity e)\n{\n"
              "    return __builtin_expect(e.birth == w->purr_identity_clock, 0) && purr_made_now ? purr_made_find(w, e, NULL) : NULL;\n}\n\n");
    sb_put(o, "PURR_INLINE_HELPER purr_command *purr_local_made_spawn(const purr_local *l, const purr_entity e)\n{\n"
              "    return purr_made_now && !purr_entity_is_null(e) && purr_entity_location(&l->entities, e).archetype == PURR_ARCHETYPE_NONE\n"
              "        ? purr_made_find(l, e, NULL) : NULL;\n}\n\n");
    bool again = false;
    for (int c = 0; c < prog->components.count; c++) again |= prog->components.items[c]->made_looked && prog->components.items[c]->made_again;
    if (again) sb_put(o, "// The [Made] functions running, one asked for by another: of which component each is\n"
                         "typedef struct purr_making { struct purr_making *outer; const void *of; } purr_making;\n"
                         "static PURR_THREAD_LOCAL purr_making *purr_making_now;\n\n"
                         "PURR_HELPER bool purr_making_begins(purr_making *is)\n{\n"
                         "    for (const purr_making *at = purr_making_now; at; at = at->outer) if (at->of == is->of) return false;\n"
                         "    purr_making_now = is;\n    return true;\n}\n\n");
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (!d->made_looked) continue;
        const char *name = type_cname(d), *w = world_type(d->is_local);
        const type t = {TY_COMPONENT, (decl *)(uintptr_t)d};
        sb_printf(o, "PURR_HELPER %s *purr_made_at_%s(const %s *w%s, const purr_entity e)\n{\n"
                     "    purr_command *const c = %smade_spawn(w, e);\n    if (!c) return NULL;\n    switch (c->id) {\n",
                  name, name, w, *made_context(d) ? ", const purr_component_binding *purr_bindings" : "", world_prefix(d->is_local));
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (!prog->spawn_target.items[a] || !arch_stores(g, a, c)) continue;
            sb_printf(o, "    case %d:\n", a);
            gen_made_by(g, o, d, a);
            if (comp_sparse(g, c)) sb_printf(o, "        return c->data.spawn%d.values.purr_has_%s ? &c->data.spawn%d.values.%s : NULL;\n", a, name, a, name);
            else sb_printf(o, "        return &c->data.spawn%d.values.%s;\n", a, name);
        }
        sb_put(o, "    default: return NULL;\n    }\n}\n\n");
        sb_printf(o, "PURR_HELPER bool purr_made_has_%s(const %s *w, const purr_entity e)\n{\n"
                     "    const purr_command *const c = %smade_spawn(w, e);\n    if (!c) return false;\n    switch (c->id) {\n",
                  name, w, world_prefix(d->is_local));
        for (int a = 0; a < prog->archetypes.count; a++) {
            if (!prog->spawn_target.items[a] || !arch_stores(g, a, c)) continue;
            if (comp_sparse(g, c)) sb_printf(o, "    case %d: return c->data.spawn%d.values.purr_has_%s;\n", a, a, name);
            else sb_printf(o, "    case %d: return true;\n", a);
        }
        sb_put(o, "    default: return false;\n    }\n}\n\n");
        // TryGet's, into the caller's variable as purr_tryget_<Component> gives it: a copy, its lists the copy's own
        const char *copy = type_has_list(t) ? "purr_copy_" : "";
        sb_printf(o, "PURR_HELPER bool purr_made_take_%s(const %s *made, %s *value, const uint32_t where)\n{\n"
                     "    (void)where;\n    if (!made) return false;\n", name, name, name);
        if (decl_has_text(d)) sb_printf(o, "    purr_assign_%s(value, %s%s(*made), where);\n", name, copy, *copy ? name : "");
        else sb_printf(o, "    *value = %s%s(*made);\n", copy, *copy ? name : "");
        sb_put(o, "    return true;\n}\n\n");
        sb_printf(o, "PURR_HELPER void purr_made_put_%s(%s *made, const %s value)\n{\n", name, name, name);
        if (decl_has_text(d)) sb_printf(o, "    purr_assign_%s(made, value, %s);\n}\n\n", name, decl_where(d));
        else sb_put(o, "    *made = value;\n}\n\n");
    }
    for (int side = 0; side < 2; side++) {
        const decl *transform = side ? prog->transform ? prog->transform->local_placement : NULL : prog->transform;
        if (!prog->hierarchy[side] || !transform || !transform->made_looked) continue;
        const char *p = world_prefix(side != 0), *w = world_type(side != 0), *t = type_cname(transform);
        // What a made entity is under, by the SetParents and the prefab's own that the run queued of it. `place`: whose
        // space its Transform is in, which one that keeps the entity where it is leaves as it was
        // (one with a row is under a made one where the run put it there, and else where its links say)
        sb_printf(o, "PURR_HELPER const purr_made_run *%smade_run_of(const %s *w, const purr_entity e, purr_queue_place *at)\n{\n"
                     "    purr_made_run *run = NULL;\n"
                     "    if (%smade_spawn(w, e) && purr_made_find(w, e, &run)) {\n        *at = run->last;\n        return run;\n    }\n"
                     "    for (purr_made_run *each = purr_made_now; each; each = each->outer) if (each->world == w) run = each;\n"
                     "    if (run) *at = run->from;\n    return run;\n}\n\n", p, w, p);
        sb_printf(o, "PURR_HELPER purr_entity %smade_parent(const %s *w, const purr_entity e, const bool place)\n{\n"
                     "    purr_queue_place at;\n    purr_entity parent = {0};\n"
                     "    const purr_made_run *const run = %smade_run_of(w, e, &at);\n"
                     "    if (!run) return parent;\n"
                     "    for (const purr_command *c; (c = purr_queue_next(run->queue, &at));) {\n"
                     "        if (c->kind == PURR_CMD_PARENT && purr_entity_equal(c->entity, e) && !(place && c->data.parent.keep)) parent = c->data.parent.parent;\n"
                     "    }\n    return %smade_spawn(w, e) || %smade_spawn(w, parent) ? parent : %sparent_of(w, e);\n}\n\n", p, w, p, p, p, p);
        sb_printf(o, "// The made entities' Transforms from `e` up, multiplied, and the first entity above them that has a row\n"
                     "PURR_HELPER purr_entity %smade_above(const %s *w%s, const purr_entity e, const bool own, purr_float4x4 *matrix, bool *any)\n{\n"
                     "    *matrix = purr_identity_f4x4();\n"
                     "    purr_entity at = own ? e : %smade_parent(w, e, true);\n"
                     "    for (uint32_t left = purr_made_now ? purr_made_now->queue->count + 1u : 0u; left && %smade_spawn(w, at); left--) {\n"
                     "        const %s *const t = purr_made_at_%s(w%s, at);\n"
                     "        if (t) {\n"
                     "            const purr_float4x4 local = purr_trs_f4x4(t->localPosition, purr_normalize_q(t->localRotation), t->localScale);\n"
                     "            *matrix = *any ? purr_mul_f4x4(local, *matrix) : local;\n"
                     "            *any = true;\n        }\n"
                     "        at = %smade_parent(w, at, true);\n"
                     "    }\n    return at;\n}\n\n", p, w, made_context(transform)[0] ? ", const purr_component_binding *purr_bindings" : "", p, p, t, t, made_context(transform), p);
        if (!prog->children_asked[side]) continue;
        // What is under a made entity: what the run put there, in that order, but what it put somewhere else after
        sb_printf(o, "PURR_HELPER purr_entity %smade_under(const purr_made_run *run, purr_queue_place at, const purr_entity parent)\n{\n"
                     "    for (const purr_command *c; (c = purr_queue_next(run->queue, &at));) {\n"
                     "        if (c->kind != PURR_CMD_PARENT || !purr_entity_equal(c->data.parent.parent, parent)) continue;\n"
                     "        purr_queue_place after = at;\n        const purr_command *next;\n"
                     "        while ((next = purr_queue_next(run->queue, &after)) && !(next->kind == PURR_CMD_PARENT && purr_entity_equal(next->entity, c->entity))) {}\n"
                     "        if (!next) return c->entity;\n"
                     "    }\n    return (purr_entity){0};\n}\n\n", p);
        sb_printf(o, "PURR_HELPER purr_entity %smade_first_child(const %s *w, const purr_entity e)\n{\n"
                     "    if (!%smade_spawn(w, e)) return %sfirst_child(w, e);\n"
                     "    purr_queue_place at;\n    const purr_made_run *const run = %smade_run_of(w, e, &at);\n"
                     "    return %smade_under(run, at, e);\n}\n\n", p, w, p, p, p, p);
        sb_printf(o, "PURR_HELPER purr_entity %smade_next_sibling(const %s *w, const purr_entity e)\n{\n"
                     "    purr_queue_place at, after = {0};\n    purr_entity parent = {0};\n"
                     "    const purr_made_run *const run = %smade_run_of(w, e, &at);\n"
                     "    for (const purr_command *c; run && (c = purr_queue_next(run->queue, &at));) {\n"
                     "        if (c->kind != PURR_CMD_PARENT || !purr_entity_equal(c->entity, e)) continue;\n"
                     "        parent = c->data.parent.parent;\n        after = at;\n    }\n"
                     "    if (!purr_entity_is_null(parent) && (%smade_spawn(w, e) || %smade_spawn(w, parent))) return %smade_under(run, after, parent);\n"
                     "    return %snext_sibling(w, e);\n}\n\n", p, w, p, p, p, p, p);
        sb_printf(o, "PURR_HELPER int32_t %smade_child_count(const %s *w, const purr_entity e)\n{\n"
                     "    int32_t count = 0;\n"
                     "    for (purr_entity at = %smade_first_child(w, e); !purr_entity_is_null(at); at = %smade_next_sibling(w, at)) count++;\n"
                     "    return count;\n}\n\n", p, w, p, p);
        sb_printf(o, "PURR_HELPER purr_entity %smade_child_at(const %s *w, const purr_entity e, int32_t index)\n{\n"
                     "    if (index < 0) return (purr_entity){0};\n"
                     "    purr_entity at = %smade_first_child(w, e);\n"
                     "    while (index-- > 0 && !purr_entity_is_null(at)) at = %smade_next_sibling(w, at);\n"
                     "    return at;\n}\n\n", p, w, p, p);
        if (!prog->under_asked[side]) continue;
        sb_printf(o, "PURR_HELPER purr_entity %smade_next_under(const %s *w, const purr_entity root, const purr_entity e, const bool down)\n{\n"
                     "    const purr_entity under = down ? %smade_first_child(w, e) : (purr_entity){0};\n"
                     "    if (!purr_entity_is_null(under)) return under;\n"
                     "    purr_entity at = e;\n"
                     "    for (uint64_t left = (uint64_t)purr_entity_slots_used(&w->entities) + (purr_made_now ? purr_made_now->queue->count : 0u);\n"
                     "         left && !purr_entity_is_null(at) && !purr_entity_equal(at, root); left--) {\n"
                     "        const purr_entity beside = %smade_next_sibling(w, at);\n"
                     "        if (!purr_entity_is_null(beside)) return beside;\n"
                     "        at = %smade_parent(w, at, false);\n"
                     "    }\n    return (purr_entity){0};\n}\n\n", p, w, p, p, p);
    }
}
