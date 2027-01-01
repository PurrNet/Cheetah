// Whose entities an Add, a Remove or a SetParent in a function changes, followed back through the calls of it.
//
//     void Stun(Entity on, float time) { on.Add(Stunned { left = time }); }
//
// Left as it's written, that is an Add on any entity of the world: every archetype gets one more with Stunned, in every
// game that has the function, called or not. A package's (Navigation.SetGround, SetObstacle) doubled them all in every
// game that has the package. So once all the code is checked, and before anything goes by whose a change is, each such
// site becomes one for each entity its calls hand it, said as the code would have said it there: what the calling
// code's `this` is, what a Spawn made, or a query's row, which is what the query asks. One in a function nobody calls
// is none.
//
// Each of the archetypes missed here is a match that breaks, so only what leaves no doubt is followed: `this`, a Spawn,
// a local that has one value ever, and a parameter of a function that is called by its name alone. Everything else is
// any entity, as before: what is read from a field, a list, a lookup, a `?`, an event or a command, a
// function that calls itself or that something but its calls can run, and all of a site one of whose calls is that.

typedef struct changed_entity { // As a change_site says it: the code whose own it is, the Spawn that made it, or whose row's
    const decl *from;
    const expr *spawn;
    const param *row;
} changed_entity;

typedef struct change_flow {
    kept_flow calls;            // (transform_kept.inc's, for its calls in order)
    VEC(const param *) through; // The parameters being followed, for one that leads back to itself
    VEC(const param *) done;    // ...and those that were: what they can be is found
    VEC(changed_entity) found;
} change_flow;

// Whether nothing runs a function but the calls of it, each with an argument for each parameter
static bool change_called_alone(const checker *c, const decl *code)
{
    if ((code->kind != DECL_FUNCTION && code->kind != DECL_METHOD) || !code->body || code->attributes.count || code->is_extern
        || code->is_async || code->is_virtual || code->is_override || code->replaced_by || code->is_worker || code->embed_worker
        || code->native_entry || code->is_operator || code->is_interpolate || code->accessor || code->is_build || code->takes_action) return false;
    for (int i = 0; i < c->bare.count; i++) if (c->bare.items[i].to == code) return false;
    return true;
}

static void change_found(change_flow *f, const decl *from, const expr *spawn, const param *row)
{
    for (int i = 0; i < f->found.count; i++) {
        const changed_entity *was = &f->found.items[i];
        if (was->from == from && was->row == row && !was->spawn == !spawn && (!spawn || mask_eq(was->spawn->spawn_mask, spawn->spawn_mask))) return;
    }
    const changed_entity one = {from, spawn, row};
    vec_push(f->found, one);
}

// Finds what `e`, in the text of `code`, can be. False where that can be any entity
static bool change_follow(change_flow *f, const expr *e, const decl *code)
{
    for (;;) {
        if (e->kind == E_DEFAULT || e->kind == E_NULL) return true; // No entity's
        if (e->kind == E_THIS) {
            if (code->kind != DECL_SYSTEM || !code->per_entity) return false;
            change_found(f, code, NULL, NULL);
            return true;
        }
        if (e->kind == E_CALL && e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF && e->args.count == 1) {
            e = e->args.items[0]; // Entity<Enemy>(e): `e`'s
            continue;
        }
        if (e->kind == E_CALL && e->call == CALL_SPAWN && !e->spawns_value) {
            change_found(f, NULL, e, NULL);
            return true;
        }
        if (e->kind == E_MEMBER && e->object && e->object->type.decl && e->object->type.decl->query_row && str_eq_c(e->member, "entity")) {
            const param *query = e->object->type.decl->query_source;
            if (!query) return false;
            change_found(f, NULL, NULL, query);
            return true;
        }
        if (e->kind != E_NAME) return false;
        if (e->bind != BIND_LOCAL) break;
        const stmt *local = e->local;
        if (!local || local->kind != S_VAR || local->is_mut || local->loop_var || local->assigned || local->out_decl || local->delayed
            || !local->value) return false;
        e = local->value;
    }
    const param *p = e->bind == BIND_PARAM ? e->param : NULL;
    if (!p || p->mode != PARAM_READ || p->is_out || p->written || p < code->params.items || p >= code->params.items + code->params.count
        || !change_called_alone(f->calls.c, code)) return false;
    for (int i = 0; i < f->through.count; i++) if (f->through.items[i] == p) return false;
    for (int i = 0; i < f->done.count; i++) if (f->done.items[i] == p) return true;
    vec_push(f->through, p);
    const int k = (int)(p - code->params.items);
    bool all = true;
    for (int i = kept_first_call(&f->calls, p); all && i < f->calls.calls.count; i++) {
        const call_site *call = f->calls.calls.items[i];
        if (call->to->params.items != code->params.items) break;
        all = call->to == code && call->from && k < call->call->args.count && change_follow(f, call->call->args.items[k], call->from);
    }
    f->through.count--;
    vec_push(f->done, p);
    return all; // (One that can be any ends the whole search)
}

// What the entity of a site that doesn't say it can be, in f->found: none where nobody calls the code. False for any
static bool change_find(change_flow *f, const expr *entity, const decl *code)
{
    f->found.count = f->through.count = f->done.count = 0;
    return entity && code && change_follow(f, entity, code);
}

static void follow_changes(change_flow *f, change_sites *sites)
{
    change_sites all = {0};
    for (int i = 0; i < sites->count; i++) {
        change_site s = sites->items[i];
        if (s.from || s.spawn || !change_find(f, s.entity, s.code)) {
            vec_push(all, s);
            continue;
        }
        for (int k = 0; k < f->found.count; k++) {
            s.from = f->found.items[k].from;
            s.spawn = f->found.items[k].spawn;
            s.row = f->found.items[k].row;
            s.of = s.row ? sites->items[i].of : NULL; // Whose it is says more (entity_reach)
            add_site(&all, s);
        }
    }
    *sites = all;
}

// ...and a SetParent has two, the child and the parent, each of which can be with each of the other's. Past so many
// pairs, one of the two stays any entity
static void follow_parents(change_flow *f, parent_site_list *sites)
{
    enum { MOST_PAIRS = 256 };
    parent_site_list all = {0};
    for (int i = 0; i < sites->count; i++) {
        parent_site s = sites->items[i];
        const bool child = !s.child_from && !s.child_spawn && change_find(f, s.child, s.code);
        const int first = all.count;
        for (int k = 0; child && k < f->found.count; k++) {
            s.child_from = f->found.items[k].from;
            s.child_spawn = f->found.items[k].spawn;
            s.child_row = f->found.items[k].row;
            s.child_of = s.child_row ? sites->items[i].child_of : NULL;
            vec_push(all, s);
        }
        if (!child) vec_push(all, s);
        const int with = all.count - first;
        if (s.parent_from || s.parent_spawn || !change_find(f, s.parent, s.code) || with * f->found.count > MOST_PAIRS) continue;
        for (int k = 0; k < f->found.count; k++) {
            for (int j = 0; j < with; j++) {
                parent_site both = all.items[first + j];
                both.parent_from = f->found.items[k].from;
                both.parent_spawn = f->found.items[k].spawn;
                both.parent_row = f->found.items[k].row;
                both.parent_of = both.parent_row ? s.parent_of : NULL;
                vec_push(all, both);
            }
        }
        // (The pairs are after those they're of, which go)
        const int pairs = all.count - first - with;
        for (int j = 0; j < pairs; j++) all.items[first + j] = all.items[first + with + j];
        all.count = first + pairs;
    }
    *sites = all;
}

static void settle_changes(const checker *c)
{
    program *prog = c->prog;
    if (prog->library || !prog->main) return; // Another program calls what a library declares
    change_flow flow = {.calls = {.c = c}};
    kept_calls(&flow.calls, false);
    follow_changes(&flow, &prog->adds);
    follow_changes(&flow, &prog->removes);
    follow_parents(&flow, &prog->parent_sites);
    follow_parents(&flow, &prog->move_sites); // Scene.Move's, whose parent is the scene (link_moves)
}
