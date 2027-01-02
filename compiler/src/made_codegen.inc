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
//
// One that can be of a component the code has just added (expr.added, made_adds.inc) asks for the Add before either: its
// value is what the entity has once the tick's changes are done, whatever its row or its Spawn has now
// (purr_added_<Component>).

// What a look at `d` hands its [Made] function beside the world: the copies the code holds of what it reads
static const char *made_context(const decl *d)
{
    return d->made_by && takes_world_bindings(d->made_by) ? ", purr_bindings" : "";
}

// The copies a look above a made entity goes by, for its Transforms and for what their [Made] function reads
static const char *made_bindings(const gen *g, const expr *e)
{
    return *made_context(e->type_decl) || read_looks(g, e) ? "purr_bindings" : "NULL";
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
    if (takes_cause(by)) {
        sb_printf(o, "%spurr_made_cause(UINT64_C(%llu), e)", between, (unsigned long long)causal_code(by));
        between = ", ";
    }
    if (by->reads_seed) {
        sb_printf(o, "%sw->Time.seed", between);
        between = ", ";
    }
    if (by->reads_tweaks) {
        sb_printf(o, "%s&w->PurrTweaks.values", between);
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
    if (e->through && e->through != d && !(e->added & ADDED_THROUGH)) sb_printf(o, "!purr_made_has_%s(%s, %s) ? NULL : ", type_cname(e->through), world, at);
    sb_printf(o, "purr_made_at_%s(%s%s, %s)", type_cname(d), world, made_context(d), at);
}

// The call as it is of an entity that has a row, `at` in the place of its entity
static void gen_made_other(gen *g, sb *o, const expr *e, const int arg, const char *at)
{
    expr *const entity = e->args.items[arg], *const call = (expr *)(uintptr_t)e;
    const char *const was = entity->hoisted;
    const expr *const plain = g->made_plain;
    const str expected = entity->expected;
    decl *const through = e->through;
    entity->hoisted = at;
    g->made_plain = e;
    if (e->added) entity->expected = (str){0}; // (Said where `at` was worked out, as its T was asked for)
    if (e->added & ADDED_THROUGH) call->through = NULL;
    gen_expr(g, o, e);
    call->through = through;
    entity->expected = expected;
    g->made_plain = plain;
    entity->hoisted = was;
}

// Where the code has just added the component a World call names to the entity in the C variable `at`: its value in the
// Add, or NULL. `at` is no entity from there on where the code took it away again
static void gen_added_ask(gen *g, sb *o, const expr *e, const char *at)
{
    (void)g;
    sb_printf(o, "purr_added_%s(%s, &%s)", type_cname(e->type_decl), e->type_decl->is_local ? "purr_l" : "purr_w", at);
}

// An entity read through an Entity<T> whose T the code may have just added: the entity in `at`, or none where it has no T
static void gen_added_through(gen *g, sb *o, const expr *e, const char *at)
{
    (void)g;
    sb_printf(o, "purr_given_%s(%s, %s)", type_cname(e->through), e->through->is_local ? "purr_l" : "purr_w", at);
}

// Which purr_changing_<T> a change asks for its entity's T by, or for its parent's
static const char *changing_by(const expr *e, const int which)
{
    return e->added & which ? "added_" : e->made_through & which ? "made_" : "";
}

// The entity of a call that asks its Entity<T>'s T for itself, `through`, or leaves that to its helper
static void gen_call_entity(gen *g, sb *o, const expr *e, const decl *through)
{
    if (!added_through(g, e)) {
        gen_entity_through(g, o, e->args.items[0], through);
        return;
    }
    sb of = {0};
    gen_entity_through(g, &of, e->args.items[0], NULL);
    gen_added_through(g, o, e, of.data);
}

// Where an entity that can be a made one is, from it up: `m` the product of the made ones' Transforms, and `up` the first
// above them that has a row, whose own the call goes on with
static void gen_made_above(gen *g, sb *o, const expr *e, const char *at)
{
    if (str_eq_c(e->name, "ParentTurn") || str_eq_c(e->name, "ParentFlips")) {
        sb_printf(o, "%smade_turn(%s, %s, %s).%s", world_prefix(e->local_world), e->local_world ? "purr_l" : "purr_w",
                  read_looks(g, e) ? "purr_bindings" : "NULL", at, str_eq_c(e->name, "ParentTurn") ? "rotation" : "flips");
        return;
    }
    const bool point = str_eq_c(e->name, "ParentPoint"), own = str_eq_c(e->name, "LocalToWorld");
    const char *p = world_prefix(e->local_world), *world = e->local_world ? "purr_l" : "purr_w";
    const char *m = made_up(g, "made_matrix"), *any = made_up(g, "made_any"), *up = made_up(g, "made_up");
    sb whole = {0};
    sb_printf(&whole, "%slocal_to_world%s(%s, %s%s)", p, e->type_decl->above_read && read_looks(g, e) ? "_held" : "", world,
              e->type_decl->above_read && read_looks(g, e) ? "purr_bindings, " : "", up);
    sb_printf(o, "__extension__({ purr_float4x4 %s; bool %s = false; const purr_entity %s = %smade_above(%s, %s, %s, %s, &%s, &%s); ", m, any, up, p,
              world, made_bindings(g, e), at, own ? "true" : "false", m, any);
    sb_printf(o, "if (!purr_entity_is_null(%s)) { %s = %s ? purr_mul_f4x4(%s, %s) : %s; %s = true; } ", up, m, any, whole.data, m, whole.data, any);
    if (point) {
        const char *value = made_up(g, "made_point");
        sb_printf(o, "const purr_float3 %s = ", value);
        gen_as(g, o, e->args.items[1], (type){TY_FLOAT3, NULL});
        sb_printf(o, "; %s ? purr_transform_f4x4(%s, %s) : %s; })", any, m, value, value);
    } else sb_printf(o, "%s; })", m);
}

// Where an entity is, or what is above it, by the Transforms the code has just added too
static void gen_added_above(gen *g, sb *o, const expr *e, const char *at)
{
    if (str_eq_c(e->name, "ParentTurn") || str_eq_c(e->name, "ParentFlips")) {
        gen_made_above(g, o, e, at); // The same walk sees both
        return;
    }
    const bool point = str_eq_c(e->name, "ParentPoint"), own = str_eq_c(e->name, "LocalToWorld");
    const char *m = made_up(g, "added_matrix"), *any = made_up(g, "added_any");
    sb_printf(o, "purr_float4x4 %s; const bool %s = %sadded_to_world(%s, %s, %s, %s, &%s); ", m, any, world_prefix(e->local_world),
              e->local_world ? "purr_l" : "purr_w", read_looks(g, e) ? "purr_bindings" : "NULL", at, own ? "true" : "false", m);
    if (point) {
        const char *value = made_up(g, "added_point");
        sb_printf(o, "const purr_float3 %s = ", value);
        gen_as(g, o, e->args.items[1], (type){TY_FLOAT3, NULL});
        sb_printf(o, "; %s ? purr_transform_f4x4(%s, %s) : %s", any, m, value, value);
    } else sb_printf(o, "(void)%s; %s", any, m);
}

static void gen_made_transform(gen *g, sb *o, const expr *e, const char *at)
{
    const char *p = world_prefix(e->local_world), *world = e->local_world ? "purr_l" : "purr_w";
    if (e->added & ADDED_NAMED) {
        gen_added_above(g, o, e, at);
        return;
    }
    if (str_eq_c(e->name, "NextSibling")) { // (One with a row can have been put under a made one)
        sb_printf(o, "%smade_next_sibling(%s, %s)", p, world, at);
        return;
    }
    const bool any = looks_moved(e, g->prog->made_beneath[e->local_world], g->prog->made_over[e->local_world]); // Of one with a row too
    if (!any) sb_printf(o, "%smade_spawn(%s, %s) ? ", p, world, at);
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
    } else {
        // (Transform.position's own code is one for all who read it, and most of them are in no run that spawns)
        if (any) sb_put(o, "purr_made_now ? ");
        gen_made_above(g, o, e, at);
        if (any) {
            sb_put(o, " : ");
            gen_made_other(g, o, e, 0, at);
        }
    }
    if (any) return;
    sb_put(o, " : ");
    gen_made_other(g, o, e, 0, at);
}

// A read, or a Set where one is a value: false where the call is written as any other is. One that changes the entity at
// the tick's end is: it asks for its Entity<T>'s T as it's recorded (purr_changing_added_T)
static bool gen_made(gen *g, sb *o, const expr *e)
{
    if ((!e->made && !e->added) || g->made_plain == e || !e->args.count || changes_entity(e)) return false;
    const bool local = e->call == CALL_WORLD ? e->type_decl->is_local : e->local_world;
    if (!local && view_reads(g)) return false; // Match entities a view reads: none of its own
    const char *at = made_up(g, "made"), *world = local ? "purr_l" : "purr_w";
    const bool named = e->added & ADDED_NAMED;
    sb_printf(o, "__extension__({ %spurr_entity %s = ", named && e->call == CALL_WORLD ? "" : "const ", at);
    gen_call_entity(g, o, e, NULL);
    sb_put(o, "; ");
    const decl *through = e->added & ADDED_THROUGH ? NULL : e->through; // What is still to ask for
    if (!e->made && (!named || e->world_previous)) {
        gen_made_other(g, o, e, 0, at);
        sb_put(o, "; })");
        return true;
    }
    if (e->call == CALL_EXISTS) { // Of an Entity<T>: whether it was spawned with a T
        if (through) sb_printf(o, "%smade_spawn(%s, %s) ? purr_made_has_%s(%s, %s) : ", world_prefix(local), world, at, type_cname(through), world, at);
        gen_made_other(g, o, e, 0, at);
        sb_put(o, "; })");
        return true;
    }
    if (e->call != CALL_WORLD && through) { // ...and one spawned without it is no entity
        const char *typed = made_up(g, "made");
        sb_printf(o, "const purr_entity %s = %smade_spawn(%s, %s) && !purr_made_has_%s(%s, %s) ? (purr_entity){0} : %s; ", typed, world_prefix(local),
                  world, at, type_cname(through), world, at, at);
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
        if (named) {
            gen_added_ask(g, o, e, at);
            sb_put(o, " != NULL || ");
        }
        if (e->made && through && through != d) sb_printf(o, "(purr_made_has_%s(%s, %s) && ", type_cname(through), world, at);
        if (e->made) sb_printf(o, "purr_made_has_%s(%s, %s)%s || ", name, world, at, through && through != d ? ")" : "");
        gen_made_other(g, o, e, 0, at);
        sb_put(o, "; })");
        return true;
    }
    const char *found = made_up(g, "made_at");
    sb_printf(o, "%s *%s%s = ", name, named && e->made ? "" : "const ", found);
    if (named) gen_added_ask(g, o, e, at);
    else gen_made_ask(g, o, e, at);
    sb_put(o, "; ");
    if (named && e->made) {
        sb_printf(o, "if (!%s) %s = ", found, found);
        gen_made_ask(g, o, e, at);
        sb_put(o, "; ");
    }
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

static void gen_made_spawns(gen *g)
{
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
    bool again = false, caused = false;
    for (int c = 0; c < g->prog->components.count; c++) {
        const decl *const d = g->prog->components.items[c];
        caused |= d->made_looked && d->made_by && takes_cause(d->made_by);
    }
    if (caused) sb_put(o, "// The objects a [Made] function makes for a look: each look runs it again, and makes others\n"
                          "PURR_HELPER uint64_t purr_made_cause(const uint64_t code, const purr_entity e)\n{\n"
                          "    purr_made_run *run = purr_made_now;\n    while (run->outer) run = run->outer;\n"
                          "    return purr_causal_mix(purr_causal_entity(code, e), ++run->looks);\n}\n\n");
    for (int c = 0; c < g->prog->components.count; c++) again |= g->prog->components.items[c]->made_looked && g->prog->components.items[c]->made_again;
    if (again) sb_put(o, "// The [Made] functions running, one asked for by another: of which component each is\n"
                         "typedef struct purr_making { struct purr_making *outer; const void *of; } purr_making;\n"
                         "static PURR_THREAD_LOCAL purr_making *purr_making_now;\n\n"
                         "PURR_HELPER bool purr_making_begins(purr_making *is)\n{\n"
                         "    for (const purr_making *at = purr_making_now; at; at = at->outer) if (at->of == is->of) return false;\n"
                         "    purr_making_now = is;\n    return true;\n}\n\n");
}

// The component an entity was spawned with, and whether it was with one
static void gen_made_component(gen *g, const decl *d)
{
    const program *prog = g->prog;
    sb *o = &g->c;
    const int c = d->index;
    const char *name = type_cname(d), *w = world_type(d->is_local);
    const bool context = *made_context(d);
    bool made = false; // Whether a [Made] function runs on any: one spawned without all that takes has none to run
    sb cases = {0};
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!prog->spawn_target.items[a] || !arch_stores(g, a, c)) continue;
        sb_printf(&cases, "    case %d:\n", a);
        const size_t before = cases.len;
        gen_made_by(g, &cases, d, a);
        made |= cases.len > before;
        if (comp_sparse(g, c)) sb_printf(&cases, "        return c->data.spawn%d.values.purr_has_%s ? &c->data.spawn%d.values.%s : NULL;\n", a, name, a, name);
        else sb_printf(&cases, "        return &c->data.spawn%d.values.%s;\n", a, name);
    }
    sb_printf(o, "PURR_HELPER %s *purr_made_at_%s(const %s *w%s, const purr_entity e)\n{\n%s"
                 "    purr_command *const c = %smade_spawn(w, e);\n    if (!c) return NULL;\n    switch (c->id) {\n%s"
                 "    default: return NULL;\n    }\n}\n\n",
              name, name, w, context ? ", const purr_component_binding *purr_bindings" : "", context && !made ? "    (void)purr_bindings;\n" : "",
              world_prefix(d->is_local), cases.data ? cases.data : "");
    sb_printf(o, "PURR_HELPER bool purr_made_has_%s(const %s *w, const purr_entity e)\n{\n"
                 "    const purr_command *const c = %smade_spawn(w, e);\n    if (!c) return false;\n    switch (c->id) {\n",
              name, w, world_prefix(d->is_local));
    for (int a = 0; a < prog->archetypes.count; a++) {
        if (!prog->spawn_target.items[a] || !arch_stores(g, a, c)) continue;
        if (comp_sparse(g, c)) sb_printf(o, "    case %d: return c->data.spawn%d.values.purr_has_%s;\n", a, a, name);
        else sb_printf(o, "    case %d: return true;\n", a);
    }
    sb_put(o, "    default: return false;\n    }\n}\n\n");
}

// purr_changing_<T> of one the running code may have made: it knows whether it was made with a T
static void gen_made_changing(gen *g, const decl *d)
{
    if (!g->prog->through_changes[d->is_local]) return;
    bool through = false;
    for (int i = 0; i < g->prog->through_uses.count && !through; i++) through = g->prog->through_uses.items[i].of == d;
    if (!through) return;
    const char *name = type_cname(d);
    sb_printf(&g->c, "PURR_HELPER uint32_t purr_changing_made_%s(const %s *w, const purr_entity e)\n{\n"
                     "    return !%smade_spawn(w, e) ? purr_changing_%s(w, e) : purr_made_has_%s(w, e) ? 0u : UINT32_MAX;\n}\n\n",
              name, world_type(d->is_local), world_prefix(d->is_local), name, name);
}

// What a look gives of one it found in the queue, and puts there
static void gen_made_values(gen *g, const decl *d)
{
    sb *o = &g->c;
    const char *name = type_cname(d);
    const type t = {TY_COMPONENT, (decl *)(uintptr_t)d};
    // TryGet's, into the caller's variable as purr_tryget_<Component> gives it: a copy, its lists the copy's own
    const char *copy = type_has_list(t) ? "purr_copy_" : "";
    sb_printf(o, "PURR_HELPER bool purr_made_take_%s(const %s *made, %s *value, const uint32_t where)\n{\n"
                 "    (void)where;\n    if (!made) return false;\n", name, name, name);
    if (decl_needs_own(d)) sb_printf(o, "    purr_assign_%s(value, %s%s(*made), where);\n", name, copy, *copy ? name : "");
    else sb_printf(o, "    *value = %s%s(*made);\n", copy, *copy ? name : "");
    sb_put(o, "    return true;\n}\n\n");
    sb_printf(o, "PURR_HELPER void purr_made_put_%s(%s *made, const %s value)\n{\n", name, name, name);
    if (decl_needs_own(d)) sb_printf(o, "    purr_assign_%s(made, value, %s);\n}\n\n", name, decl_where(d));
    else sb_put(o, "    *made = value;\n}\n\n");
}

static void gen_made_hierarchy(gen *g, const decl *transform, const int side)
{
    const program *prog = g->prog;
    sb *o = &g->c;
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
                 "    if (!run) return %sparent_of(w, e);\n"
                 "    for (const purr_command *c; (c = purr_queue_next(run->queue, &at));) {\n"
                 "        if (c->kind == PURR_CMD_PARENT && purr_entity_equal(c->entity, e) && !(place && c->data.parent.keep)) parent = c->data.parent.parent;\n"
                 "    }\n    return %smade_spawn(w, e) || %smade_spawn(w, parent) ? parent : %sparent_of(w, e);\n}\n\n", p, w, p, p, p, p, p);
    // Under one it made there can be others with a row, where the run put one of those there (`over`): theirs are multiplied
    // too, up to the last made one, and where there is none above `e` it's all as the links say
    sb_printf(o, "// The made entities' Transforms from `e` up, multiplied, and the first entity above them that has a row\n"
                 "PURR_HELPER purr_entity %smade_above(const %s *w, const purr_component_binding *bindings, const purr_entity e, const bool own,\n"
                 "                                   purr_float4x4 *matrix, bool *any)\n{\n"
                 "    (void)bindings;\n"
                 "    *matrix = purr_identity_f4x4();\n"
                 "    purr_entity at = own ? e : %smade_parent(w, e, true);\n", p, w, p);
    if (prog->made_over[side]) {
        sb_printf(o, "    purr_entity last = {0};\n"
                     "    uint32_t steps = purr_entity_slots_used(&w->entities) + (purr_made_now ? purr_made_now->queue->count : 0u) + 1u;\n"
                     "    for (purr_entity up = at; purr_made_now && steps && !purr_entity_is_null(up); steps--) {\n"
                     "        if (%smade_spawn(w, up)) last = up;\n"
                     "        up = %smade_parent(w, up, true);\n"
                     "    }\n"
                     "    while (!purr_entity_is_null(last)) {\n"
                     "        %s row;\n"
                     "        const %s *t = purr_made_at_%s(w%s, at);\n"
                     "        if (!t && !%smade_spawn(w, at) && (", p, p, t, t, t, *made_context(transform) ? ", bindings" : "", p);
        if (transform->world_held) sb_printf(o, "purr_bound_load_%s(bindings, w, at, &row) || ", t);
        sb_printf(o, "purr_load_%s(w, at, &row))) t = &row;\n"
                     "        if (t) {\n"
                     "            const purr_float4x4 local = purr_trs_f4x4(t->localPosition, purr_normalize_q(t->localRotation), t->localScale);\n"
                     "            *matrix = *any ? purr_mul_f4x4(local, *matrix) : local;\n"
                     "            *any = true;\n        }\n"
                     "        const bool done = purr_entity_equal(at, last);\n"
                     "        at = %smade_parent(w, at, true);\n"
                     "        if (done) break;\n"
                     "    }\n    return at;\n}\n\n", t, p);
    } else sb_printf(o, "    for (uint32_t left = purr_made_now ? purr_made_now->queue->count + 1u : 0u; left && %smade_spawn(w, at); left--) {\n"
                 "        const %s *const t = purr_made_at_%s(w%s, at);\n"
                 "        if (t) {\n"
                 "            const purr_float4x4 local = purr_trs_f4x4(t->localPosition, purr_normalize_q(t->localRotation), t->localScale);\n"
                 "            *matrix = *any ? purr_mul_f4x4(local, *matrix) : local;\n"
                 "            *any = true;\n        }\n"
                 "        at = %smade_parent(w, at, true);\n"
                 "    }\n    return at;\n}\n\n", p, t, t, *made_context(transform) ? ", bindings" : "", p);
    if (!prog->children_asked[side]) return;
    // What is under a made entity: what the run put there, in that order, but what it put somewhere else after. Under one
    // with a row, what of that it made (`beneath`), after what the links say, but what it put under one it made (`over`)
    const bool beneath = prog->made_beneath[side], over = prog->made_over[side];
    if (over) {
        sb_printf(o, "PURR_HELPER purr_entity %smade_stays(const %s *w, purr_entity e)\n{\n"
                     "    while (!purr_entity_is_null(e) && %smade_spawn(w, %smade_parent(w, e, false))) e = %snext_sibling(w, e);\n"
                     "    return e;\n}\n\n", p, w, p, p, p);
    }
    sb links = {0}, next = {0};
    if (over) {
        sb_printf(&links, "%smade_stays(w, %sfirst_child(w, e))", p, p);
        sb_printf(&next, "%smade_stays(w, %snext_sibling(w, e))", p, p);
    } else {
        sb_printf(&links, "%sfirst_child(w, e)", p);
        sb_printf(&next, "%snext_sibling(w, e)", p);
    }
    sb_printf(o, "PURR_HELPER purr_entity %smade_under(const purr_made_run *run, purr_queue_place at, const purr_entity parent)\n{\n"
                 "    for (const purr_command *c; (c = purr_queue_next(run->queue, &at));) {\n"
                 "        if (c->kind != PURR_CMD_PARENT || !purr_entity_equal(c->data.parent.parent, parent)) continue;\n", p);
    if (beneath) sb_printf(o, "        if (!%smade_spawn(run->world, c->entity) && !%smade_spawn(run->world, parent)) continue;\n", p, p);
    sb_printf(o, "        purr_queue_place after = at;\n        const purr_command *next;\n"
                 "        while ((next = purr_queue_next(run->queue, &after)) && !(next->kind == PURR_CMD_PARENT && purr_entity_equal(next->entity, c->entity))) {}\n"
                 "        if (!next) return c->entity;\n"
                 "    }\n    return (purr_entity){0};\n}\n\n");
    sb_printf(o, "PURR_HELPER purr_entity %smade_first_child(const %s *w, const purr_entity e)\n{\n", p, w);
    if (beneath) sb_printf(o, "    const purr_entity first = %smade_spawn(w, e) ? (purr_entity){0} : %s;\n"
                              "    if (!purr_entity_is_null(first) || purr_entity_is_null(e)) return first;\n", p, links.data);
    else sb_printf(o, "    if (!%smade_spawn(w, e)) return %s;\n", p, links.data);
    sb_printf(o, "    purr_queue_place at;\n    const purr_made_run *const run = %smade_run_of(w, e, &at);\n"
                 "    return %s%smade_under(run, at, e)%s;\n}\n\n", p, beneath ? "run ? " : "", p, beneath ? " : first" : "");
    sb_printf(o, "PURR_HELPER purr_entity %smade_next_sibling(const %s *w, const purr_entity e)\n{\n"
                 "    purr_queue_place at, after = {0};\n    purr_entity parent = {0};\n"
                 "    const purr_made_run *const run = %smade_run_of(w, e, &at);\n"
                 "    for (const purr_command *c; run && (c = purr_queue_next(run->queue, &at));) {\n"
                 "        if (c->kind != PURR_CMD_PARENT || !purr_entity_equal(c->entity, e)) continue;\n"
                 "        parent = c->data.parent.parent;\n        after = at;\n    }\n"
                 "    if (!purr_entity_is_null(parent) && (%smade_spawn(w, e) || %smade_spawn(w, parent))) return %smade_under(run, after, parent);\n", p, w, p, p, p, p);
    if (beneath) sb_printf(o, "    const purr_entity next = %s, above = purr_entity_is_null(next) ? %sparent_of(w, e) : (purr_entity){0};\n"
                              "    if (!run || purr_entity_is_null(above)) return next;\n"
                              "    at = run->from;\n    return %smade_under(run, at, above);\n}\n\n", next.data, p, p);
    else sb_printf(o, "    return %s;\n}\n\n", next.data);
    sb_printf(o, "PURR_HELPER int32_t %smade_child_count(const %s *w, const purr_entity e)\n{\n"
                 "    int32_t count = 0;\n"
                 "    for (purr_entity at = %smade_first_child(w, e); !purr_entity_is_null(at); at = %smade_next_sibling(w, at)) count++;\n"
                 "    return count;\n}\n\n", p, w, p, p);
    sb_printf(o, "PURR_HELPER purr_entity %smade_child_at(const %s *w, const purr_entity e, int32_t index)\n{\n"
                 "    if (index < 0) return (purr_entity){0};\n"
                 "    purr_entity at = %smade_first_child(w, e);\n"
                 "    while (index-- > 0 && !purr_entity_is_null(at)) at = %smade_next_sibling(w, at);\n"
                 "    return at;\n}\n\n", p, w, p, p);
    if (!prog->under_asked[side]) return;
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

// The components the code running has just added, whose Adds wait there too
static void gen_added_helpers(gen *g)
{
    sb *o = &g->c;
    sb_printf(o, "// The last Add the running code queued of a component to an entity, or the Remove after it: what the entity has of it\n"
                 "// once the tick's changes are done. A Remove of what it didn't add is seen as those are, at the tick's end\n"
                 "static __attribute__((noinline, unused)) purr_command *purr_added_find(const void *w, const purr_entity e, const uint32_t component)\n{\n"
                 "    for (purr_made_run *run = purr_made_now; run; run = run->outer) {\n"
                 "        if (run->world != w) continue;\n"
                 "        purr_command *found = NULL, *c = NULL;\n"
                 "        purr_queue_place at = run->from;\n"
                 "        for (uint32_t near = run->notes ? 0u : 16u; near; near--) { // Most runs queue a few\n"
                 "            if (!(c = purr_queue_next(run->queue, &at))) break;\n"
                 "            if (%sc->id != component || !purr_entity_equal(c->entity, e)) continue;\n"
                 "            if (c->kind == PURR_CMD_ADD || (c->kind == PURR_CMD_REMOVE && found)) found = c;\n"
                 "        }\n"
                 "        if (c || run->notes) { // The others note them, once each\n"
                 "            while ((c = purr_queue_next(run->queue, &run->noted))) {\n"
                 "                if (%s(c->kind == PURR_CMD_ADD || (c->kind == PURR_CMD_REMOVE && purr_made_noted(run, c->entity, c->id)))) {\n"
                 "                    purr_made_note(run, c->entity, c->id, c);\n"
                 "                }\n"
                 "            }\n"
                 "            found = purr_made_noted(run, e, component);\n"
                 "        }\n"
                 "        if (found) return found;\n"
                 "    }\n    return NULL;\n}\n\n",
              g->prog->patches_visibility ? "(c->kind == PURR_CMD_ADD && c->visibility_patch) || " : "",
              g->prog->patches_visibility ? "!(c->kind == PURR_CMD_ADD && c->visibility_patch) && " : "");
}

static void gen_added_component(gen *g, const decl *d)
{
    sb *o = &g->c;
    const char *name = type_cname(d), *w = world_type(d->is_local);
    sb_printf(o, "// What the running code has added to `e`, which is no entity from there on where it took it away again\n"
                 "PURR_HELPER %s *purr_added_%s(const %s *w, purr_entity *e)\n{\n"
                 "    purr_command *const c = purr_made_now && !purr_entity_is_null(*e) ? purr_added_find(w, *e, %du) : NULL;\n"
                 "    if (!c || !%s) return NULL;\n"
                 "    if (c->kind == PURR_CMD_ADD) return &c->data.%s;\n"
                 "    *e = (purr_entity){0};\n    return NULL;\n}\n\n", name, name, w, d->index,
              d->is_local ? "purr_entity_alive(&w->entities, *e)" : "purr_entity_exists(&w->entities, *e, w->purr_identity_clock)", name);
    if (d->added_through) {
        sb_printf(o, "// An Entity<" STR_FMT ">'s entity as the running code has it, or none where it has no " STR_FMT "\n"
                     "PURR_HELPER purr_entity purr_given_%s(const %s *w, purr_entity e)\n{\n"
                     "    if (purr_added_%s(w, &e)) return e;\n", STR_ARG(d->name), STR_ARG(d->name), name, w, name);
        if (d->made_looked) sb_printf(o, "    if (%smade_spawn(w, e)) return purr_made_has_%s(w, e) ? e : (purr_entity){0};\n", world_prefix(d->is_local), name);
        sb_printf(o, "    return purr_through_%s(w, e);\n}\n\n", name);
    }
    if (d->added_changing) {
        sb_printf(o, "// purr_changing_%s of one the running code may have added it to: that is there as the change is done\n"
                     "PURR_HELPER uint32_t purr_changing_added_%s(const %s *w, purr_entity e)\n{\n"
                     "    const bool some = !purr_entity_is_null(e);\n"
                     "    if (purr_added_%s(w, &e)) return %du;\n"
                     "    return some && purr_entity_is_null(e) ? UINT32_MAX : purr_changing_%s%s(w, e);\n}\n\n", name, name, w, name, d->index + 1,
                  d->made_looked ? "made_" : "", name);
    }
}

// Where an entity is, by the Transforms the running code has added and those it was spawned with. From the last of these
// up, what is above it is as any other's
static void gen_added_hierarchy(gen *g, const decl *transform, const int side)
{
    sb *o = &g->c;
    const char *p = world_prefix(side != 0), *w = world_type(side != 0), *t = type_cname(transform);
    const bool made = transform->made_looked, held = transform->world_held && transform->above_read;
    sb parent = {0}, load = {0};
    if (made) sb_printf(&parent, "%smade_parent(w, at, true)", p);
    else sb_printf(&parent, "%sparent_of(w, at)", p);
    if (transform->world_held) sb_printf(&load, "purr_bound_load_%s(bindings, w, seen, &row) || ", t);
    sb_printf(o, "PURR_HELPER bool %sadded_to_world(const %s *w, const purr_component_binding *bindings, const purr_entity e, const bool own,\n"
                 "                                  purr_float4x4 *matrix)\n{\n"
                 "    (void)bindings;\n"
                 "    purr_entity last = {0}, at = e;\n"
                 "    uint32_t left = purr_entity_slots_used(&w->entities) + (purr_made_now ? purr_made_now->queue->count : 0u) + 1u;\n"
                 "    if (!own) at = %s;\n"
                 "    const purr_entity first = at;\n"
                 "    for (; left && !purr_entity_is_null(at); left--) {\n"
                 "        purr_entity seen = at;\n"
                 "        if (purr_added_%s(w, &seen) || purr_entity_is_null(seen)%s%s%s) last = at;\n"
                 "        at = %s;\n"
                 "    }\n", p, w, parent.data, t, made ? " || " : "", made ? p : "", made ? "made_spawn(w, at)" : "", parent.data);
    sb_printf(o, "    if (purr_entity_is_null(last)) {\n"
                 "        if (!own) return %sparent_chain%s(w, %se, matrix);\n"
                 "        return %stransform_chain%s(w, %se, matrix, NULL);\n"
                 "    }\n"
                 "    bool any = false;\n"
                 "    *matrix = purr_identity_f4x4();\n"
                 "    for (at = first;; at = %s) {\n"
                 "        purr_entity seen = at;\n"
                 "        %s row;\n"
                 "        const %s *has = purr_added_%s(w, &seen);\n", p, held ? "_held" : "", held ? "bindings, " : "", p, held ? "_held" : "",
              held ? "bindings, " : "", parent.data, t, t, t);
    if (made) sb_printf(o, "        if (!has) has = purr_made_at_%s(w%s, seen);\n", t, *made_context(transform) ? ", bindings" : "");
    sb_printf(o, "        if (!has && !purr_entity_is_null(seen) && (%spurr_load_%s(w, seen, &row))) has = &row;\n"
                 "        if (has) {\n"
                 "            const purr_float4x4 local = purr_trs_f4x4(has->localPosition, purr_normalize_q(has->localRotation), has->localScale);\n"
                 "            *matrix = any ? purr_mul_f4x4(local, *matrix) : local;\n"
                 "            any = true;\n        }\n"
                 "        if (purr_entity_equal(at, last)) break;\n"
                 "    }\n"
                 "    purr_float4x4 above;\n", transform->world_held ? load.data : "", t);
    if (made) {
        sb_printf(o, "    if (%smade_spawn(w, last)) {\n"
                     "        at = %smade_parent(w, last, true);\n"
                     "        if (purr_entity_is_null(at) || !%stransform_chain%s(w, %sat, &above, NULL)) return any;\n"
                     "    } else ", p, p, p, held ? "_held" : "", held ? "bindings, " : "");
    } else sb_put(o, "    ");
    sb_printf(o, "if (!%sparent_chain%s(w, %slast, &above)) return any;\n"
                 "    *matrix = any ? purr_mul_f4x4(above, *matrix) : above;\n"
                 "    return true;\n}\n\n", p, held ? "_held" : "", held ? "bindings, " : "");
}

// The turn of what is above an entity (world.ParentTurn, world.ParentFlips), by the Transforms the running code has added
// or spawned too: from the entity up, each one's before what's under it
static void gen_made_turn(gen *g, const decl *transform, const int side)
{
    sb *o = &g->c;
    const char *p = world_prefix(side != 0), *w = world_type(side != 0), *t = type_cname(transform);
    const bool made = transform->made_looked;
    sb parent = {0};
    if (made) sb_printf(&parent, "%smade_parent(w, at, true)", p);
    else sb_printf(&parent, "%sparent_of(w, at)", p);
    sb_printf(o, "PURR_HELPER purr_turn %smade_turn(const %s *w, const purr_component_binding *bindings, const purr_entity e)\n{\n"
                 "    (void)bindings;\n"
                 "    purr_turn turn = purr_turn_none();\n"
                 "    bool any = false;\n"
                 "    purr_entity last = e, at = e;\n"
                 "    uint32_t left = purr_entity_slots_used(&w->entities) + (purr_made_now ? purr_made_now->queue->count : 0u) + 1u;\n"
                 "    for (at = %s; left && !purr_entity_is_null(at); at = %s, left--) {\n"
                 "        purr_entity seen = at;\n"
                 "        %s row;\n"
                 "        const %s *has = NULL;\n", p, w, parent.data, parent.data, t, t);
    if (transform->added_looked) sb_printf(o, "        has = purr_added_%s(w, &seen);\n", t);
    if (made) sb_printf(o, "        if (!has) has = purr_made_at_%s(w%s, seen);\n", t, *made_context(transform) ? ", bindings" : "");
    sb_put(o, "        if (!has && !purr_entity_is_null(seen) && (");
    if (transform->world_held) sb_printf(o, "purr_bound_load_%s(bindings, w, seen, &row) || ", t);
    sb_printf(o, "purr_load_%s(w, seen, &row))) has = &row;\n"
                 "        if (has) {\n"
                 "            const purr_turn own = purr_turn_of(purr_normalize_q(has->localRotation), has->localScale);\n"
                 "            turn = any ? purr_turn_under(own, turn) : own;\n"
                 "            any = true;\n        }\n"
                 "        last = at;\n    }\n", t);
    if (side == 0 && g->prog->visibility_state) {
        sb_put(o, "    purr_turn hidden;\n"
                  "    if (purr_entity_alive(&w->entities, last) && purr_hierarchy_anchor(w, last, NULL, &hidden)) turn = any ? purr_turn_under(hidden, turn) : hidden;\n");
    } else sb_put(o, "    (void)last;\n");
    sb_put(o, "    return turn;\n}\n\n");
}

// What the World calls that can be of a just spawned entity are written with. After the commands (gen_command_recorders)
static void gen_made_helpers(gen *g)
{
    const program *prog = g->prog;
    if (prog->sees_made) gen_made_spawns(g);
    if (prog->sees_added) gen_added_helpers(g);
    for (int c = 0; c < prog->components.count; c++) {
        const decl *d = prog->components.items[c];
        if (d->made_looked) gen_made_component(g, d);
        if (d->made_looked) gen_made_changing(g, d);
        if (d->added_looked) gen_added_component(g, d);
        if (d->made_looked || d->added_looked) gen_made_values(g, d);
    }
    for (int side = 0; side < 2; side++) {
        const decl *transform = side ? prog->transform ? prog->transform->local_placement : NULL : prog->transform;
        if (!prog->hierarchy[side] || !transform) continue;
        if (transform->made_looked) gen_made_hierarchy(g, transform, side);
        if (transform->added_looked) gen_added_hierarchy(g, transform, side);
        if (prog->turns_asked[side] && (transform->made_looked || transform->added_looked)) gen_made_turn(g, transform, side);
    }
}
