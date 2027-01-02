// A system's own objects, on threads. Two entities can have the same object, so a system that changes some goes through its
// entities in order, on one thread. It needn't where each entity's objects are its own, which takes two things:
//
// - its code gets every object it changes, and every one on the way to those, from the components of the entity it runs for:
//   not from a singleton, a query, another entity or a constant. That is what's found here, from the code alone;
// - no two places have one of those objects. Each is then in one entity's components, or in another object that is. A store
//   counts the objects more than one place has (purr_store.twice), and the system asks for that as it starts: with one, it
//   goes through its entities in their order on one thread, as it does where the code isn't like this.
//
// One that changes which places have an object, and makes none, goes in order: who has what changes as it runs.
//
// One that makes objects goes to threads too, where all of the above is so of the objects it changes. What its rows make and
// what they do to counts is kept by runs (purr/store.h, A system's runs on threads), and no row can tell what another did:
// it reads no place another changes, as no system on threads does (rows_independent in parallel.c).

typedef struct alone_walk {
    comp_mask apart; // The types whose objects have to be the entity's own
    VEC(const decl *) been;
    const expr *other; // What gets one from anywhere else, the first there is
} alone_walk;

static bool alone_stmt(alone_walk *w, const stmt *s);
static bool alone_expr(alone_walk *w, const expr *e);

static bool alone_holds(const alone_walk *w, const type t)
{
    return mask_any(mask_and(shared_type_mask(t), w->apart));
}

// Whether the objects in the value of `e` are the entity's own: what holds it is one of its components, or what the code
// around got from there. A parameter's are, as every call is asked of what it passes, and a local's, as all it's given is
static bool alone_value(const alone_walk *w, const expr *e)
{
    if (!e || !alone_holds(w, e->type)) return true;
    switch (e->kind) {
    case E_NULL:
    case E_DEFAULT:
    case E_THIS:
        return true;
    case E_NAME:
        if (e->bind == BIND_FIELD) return true;
        if (e->bind == BIND_LOCAL) return !e->local->query;
        if (e->bind != BIND_PARAM || e->param->edit || e->param->previous || e->param->verified) return false;
        return e->param->type.kind != TY_SINGLETON && e->param->type.kind != TY_QUERY && e->param->type.kind != TY_WORLD
            && e->param->type.kind != TY_INPUT && e->param->type.kind != TY_EVENT;
    case E_MEMBER:
    case E_INDEX:
        return e->bind == BIND_NONE && e->object && alone_value(w, e->object);
    case E_CONDITIONAL:
    case E_COALESCE:
        return alone_value(w, e->lhs) && alone_value(w, e->rhs);
    case E_TRY:
    case E_DEFAULTED:
    case E_BLOCK:
        return alone_value(w, e->lhs);
    case E_LITERAL:
        for (int i = 0; i < e->inits.count; i++) if (!alone_value(w, e->inits.items[i].value)) return false;
        return true;
    case E_LIST:
    case E_SWITCH:
        for (int i = 0; i < e->args.count; i++) if (!alone_value(w, e->args.items[i])) return false;
        return true;
    case E_CALL:
    case E_METHOD:
        if (e->call != CALL_FUNCTION && e->call != CALL_METHOD && e->call != CALL_LIST && e->call != CALL_MAP && e->call != CALL_GRID
            && e->call != CALL_BUILTIN && e->call != CALL_CONSTRUCT) return false;
        if (!alone_value(w, e->object)) return false;
        for (int i = 0; i < e->args.count; i++) if (!alone_value(w, e->args.items[i])) return false;
        return true;
    default:
        return false;
    }
}

// What a field or an element is of: naming it gives the code no object, but for those it goes through
static bool alone_path(alone_walk *w, const expr *e)
{
    if (!e || e->kind == E_NAME) return !e || e->bind != BIND_PARAM || !e->param->edit || !alone_holds(w, e->type);
    if (e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->is_shared) return alone_expr(w, e);
    if (e->kind == E_MEMBER && !e->property) return alone_path(w, e->object);
    if (e->kind == E_INDEX) return alone_path(w, e->object) && alone_expr(w, e->lhs);
    return alone_expr(w, e);
}

static bool alone_code(alone_walk *w, const decl *code)
{
    for (int i = 0; i < w->been.count; i++) if (w->been.items[i] == code) return true;
    vec_push(w->been, code);
    return !code->body || alone_stmt(w, code->body);
}

static bool alone_expr(alone_walk *w, const expr *e)
{
    if (!e) return true;
    if (e->lambda || e->call == CALL_SNAP || !alone_value(w, e)) {
        if (!w->other) w->other = e;
        return false;
    }
    if (e->method && !alone_code(w, e->method)) return false;
    if (e->property && e->property->get && !alone_code(w, e->property->get)) return false;
    if (e->kind == E_MEMBER || e->kind == E_INDEX) {
        if (!alone_path(w, e->object)) return false;
    } else if (!alone_expr(w, e->object)) return false;
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        // (The function's own code is asked what it takes from a singleton)
        const bool lent = e->method && arg->kind == E_NAME && arg->bind == BIND_PARAM
                       && (arg->param->type.kind == TY_SINGLETON || arg->param->type.kind == TY_QUERY || arg->param->type.kind == TY_WORLD);
        if (!lent && !alone_expr(w, arg)) return false;
    }
    for (int i = 0; i < e->inits.count; i++) if (!alone_expr(w, e->inits.items[i].value)) return false;
    for (int i = 0; i < 2; i++) if (!alone_stmt(w, e->compare[i])) return false;
    return alone_expr(w, e->lhs) && alone_expr(w, e->rhs) && alone_expr(w, e->cond) && alone_expr(w, e->priority_arg)
        && alone_stmt(w, e->block) && alone_stmt(w, e->step);
}

static bool alone_stmt(alone_walk *w, const stmt *s)
{
    if (!s) return true;
    if (s->operator_decl && !alone_code(w, s->operator_decl)) return false;
    if (!alone_expr(w, s->target) || !alone_expr(w, s->value) || !alone_expr(w, s->cond) || !alone_expr(w, s->property_set)
        || !alone_expr(w, s->by) || !alone_expr(w, s->offset)) return false;
    for (int i = 0; i < s->stmts.count; i++) if (!alone_stmt(w, s->stmts.items[i])) return false;
    for (int i = 0; i < s->cases.count; i++) {
        const switch_case *part = &s->cases.items[i];
        for (int k = 0; k < part->labels.count; k++) if (!alone_expr(w, part->labels.items[k])) return false;
        for (int k = 0; k < part->body.count; k++) if (!alone_stmt(w, part->body.items[k])) return false;
    }
    return alone_stmt(w, s->init) && alone_stmt(w, s->step) && alone_stmt(w, s->then_stmt) && alone_stmt(w, s->else_stmt);
}

// The type in `types` that the others are in, or are beside
static const decl *kept_outer(const program *prog, const comp_mask types)
{
    const decl *found = NULL;
    for (int i = 0; i < prog->shared_structs.count; i++) {
        if (!mask_has(types, i)) continue;
        bool inside = false;
        for (int k = 0; k < prog->shared_structs.count && !inside; k++) {
            inside = k != i && mask_has(types, k) && mask_has(shared_mask_from(mask_bit(k)), i) && !mask_has(shared_mask_from(mask_bit(i)), k);
        }
        if (!inside) return prog->shared_structs.items[i];
        if (!found) found = prog->shared_structs.items[i];
    }
    return found;
}

// The first statement in `s` that makes an object, or changes which places have one (`makes`: only the first)
static const stmt *kept_first(decl *sys, const stmt *s, const bool makes, comp_mask *types)
{
    if (!s) return NULL;
    decl does = {0};
    loop_objects(sys, s, &does);
    const comp_mask of = makes ? does.shared_allocs : does.shared_rcs;
    if (!mask_any(of)) return NULL;
    const stmt *inside = NULL;
    for (int i = 0; i < s->stmts.count && !inside; i++) inside = kept_first(sys, s->stmts.items[i], makes, types);
    for (int i = 0; i < s->cases.count && !inside; i++) {
        for (int k = 0; k < s->cases.items[i].body.count && !inside; k++) inside = kept_first(sys, s->cases.items[i].body.items[k], makes, types);
    }
    const stmt *const parts[] = {s->init, s->then_stmt, s->else_stmt, s->step};
    for (int i = 0; i < 4 && !inside; i++) inside = kept_first(sys, parts[i], makes, types);
    if (inside) return inside;
    *types = of;
    return s;
}

// Whether `s` has a loop whose steps go to threads themselves, which would be on a run of none
static bool has_parallel(const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_PARALLEL || (s->kind == S_FOREACH && (s->parallel || s->scatter))) return true;
    for (int i = 0; i < s->stmts.count; i++) if (has_parallel(s->stmts.items[i])) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) if (has_parallel(s->cases.items[i].body.items[k])) return true;
    }
    return has_parallel(s->init) || has_parallel(s->step) || has_parallel(s->then_stmt) || has_parallel(s->else_stmt);
}

// Whether a value of type `t` has a task's handle in it, but for what an object of its own has
static bool has_task(const type t, type_walk *been)
{
    if (!t.decl || (t.kind == TY_STRUCT && t.decl->is_shared && been->count) || !type_walk_new(been, t.decl)) return false;
    if (t.decl->task_handle) return true;
    for (int i = 0; i < t.decl->fields.count; i++) if (has_task(t.decl->fields.items[i].type, been)) return true;
    return false;
}

// Whether system `sys`, which makes objects, can do it in runs as far as its own code says, and all it calls: no loop of
// theirs goes to threads, and no object it can let go of has a task's handle, as the tasks are told of that at once
static bool makes_in_runs(const program *prog, decl *sys)
{
    VEC(decl *) code = {0};
    vec_push(code, sys);
    for (int i = 0; i < code.count; i++) {
        if (has_parallel(code.items[i]->body)) return false;
        for (int k = 0; k < code.items[i]->shared_calls.count; k++) {
            decl *const to = code.items[i]->shared_calls.items[k];
            bool had = to->is_worker;
            for (int j = 0; j < code.count && !had; j++) had = code.items[j] == to;
            if (!had) vec_push(code, to);
        }
    }
    const comp_mask goes = shared_goes(sys);
    for (int i = 0; i < prog->shared_structs.count; i++) {
        type_walk been = {0};
        if (mask_has(goes, i) && has_task((type){TY_STRUCT, prog->shared_structs.items[i]}, &been)) return false;
    }
    return true;
}

static void plan_objects_alone(const program *prog, decl *sys)
{
    sys->objects_alone = sys->objects_runs = false;
    sys->objects_apart = mask_none();
    sys->objects_kept = NULL;
    if (sys->kind != DECL_SYSTEM || !sys->per_entity || !sys->body || sys->is_view || sys->is_handler || sys->is_local || sys->extern_system
        || sys->is_async || sys->starts_tasks || sys->is_virtual || sys->is_override || sys->replaced_by || sys->preparation_cpu
        || sys->preparation_owner || prog->shard_state || prog->rows_whole || sys->shared_unknown || sys->gathers_shared_store) return;
    const bool makes = mask_any(sys->shared_allocs);
    if (makes || mask_any(sys->shared_rcs)) {
        comp_mask types = makes ? sys->shared_allocs : sys->shared_rcs;
        const stmt *const first = kept_first(sys, sys->body, makes, &types);
        sys->objects_kept = makes ? "it makes objects of " : "it changes which places have an object of ";
        sys->objects_kept_of = kept_outer(prog, types);
        sys->objects_kept_at = first ? first->at : sys->at;
        if (!makes || sys->gathers_shared_alloc || !makes_in_runs(prog, sys)) return;
    }
    if (!mask_any(sys->shared_writes)) {
        sys->objects_runs = makes;
        if (makes) sys->objects_cost = system_row_cost(sys);
        return;
    }
    // The objects it changes, and those it reads that can lead to one
    alone_walk w = {.apart = sys->shared_writes};
    const comp_mask all = mask_or(sys->shared_reads, sys->shared_writes);
    for (int i = 0; i < prog->shared_structs.count; i++) {
        if (mask_has(all, i) && mask_any(mask_and(shared_mask_from(mask_bit(i)), sys->shared_writes))) w.apart = mask_or(w.apart, mask_bit(i));
    }
    // A component of another entity's, through the World
    for (int i = 0; i < sys->world_uses.count; i++) {
        if (!alone_holds(&w, (type){TY_COMPONENT, sys->world_uses.items[i].component})) continue;
        sys->objects_kept = "it changes objects, and reaches through its World ";
        sys->objects_kept_of = sys->world_uses.items[i].component;
        sys->objects_kept_at = sys->world_uses.items[i].at;
        return;
    }
    if (!alone_code(&w, sys)) {
        sys->objects_kept = "it changes objects, and gets one that isn't its entity's own";
        sys->objects_kept_of = NULL;
        if (w.other) sys->objects_kept_at = w.other->at;
        return;
    }
    sys->objects_alone = !makes;
    sys->objects_runs = makes;
    if (makes) sys->objects_cost = system_row_cost(sys);
    sys->objects_apart = w.apart;
}
