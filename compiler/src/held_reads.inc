// Which reads of a component through the World can come after the code of a system or a handler has changed the copy
// of it that it holds. Until then the copy is what its row has, so a read before is of the row, as any other's is, and
// what it costs is what it cost with no copy held: most code reads what is around it, then changes its own.
// The walk goes in the order the code runs, and says a change where it can't tell.

typedef struct held_walk {
    const decl *comp;
    bool changed;  // The code may have changed its copy by here
    bool late;     // Some read comes after such a change: the copy is one its reads look for
    int edits;     // Inside an Edit's block of the component
    held_rows_test *rows; // Told of the loops over a query and the calls after a change (held_rows_after_change)
    void *with;
} held_walk;

static bool held_stmt_writes(const stmt *s, const decl *comp);

// Whether a place can be in a copy of `comp` the code holds
static bool held_place(const expr *e, const decl *comp)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) e = e->object;
    if (!e || (e->kind != E_NAME && e->kind != E_THIS)) return false; // (A value something gives is in no copy)
    if (e->kind == E_THIS) return true;
    if (e->bind == BIND_PARAM && e->param) return e->param->type.kind == TY_COMPONENT && e->param->type.decl == comp;
    if (e->bind == BIND_LOCAL && e->local) return e->local->kind != S_VAR; // (A loop's row is another's component itself)
    return e->bind != BIND_TYPE && e->bind != BIND_CONST;
}

static const decl *held_routine(const expr *e)
{
    const bool may = e->kind == E_CALL || e->kind == E_METHOD || e->kind == E_BINARY || e->kind == E_UNARY;
    return may ? e->method : NULL;
}

// Whether what `e` itself does, its parts aside, can change a copy of `comp`
static bool held_writes_here(const expr *e, const decl *comp)
{
    if (e->lambda || e->lambda_body || e->kind == E_AWAIT || e->task_start_value) return true;
    if (e->call == CALL_ACTION || e->call == CALL_TASK || e->call == CALL_TASKS) return true;
    if (e->kind == E_STEP) return held_place(e->lhs, comp);
    const decl *m = held_routine(e);
    if (m) {
        if (m->is_extern || m->reaches_extern || m->starts_tasks || m->is_async) return true;
        for (int i = 0; i < m->world_uses.count; i++) {
            if (m->world_uses.items[i].writes && m->world_uses.items[i].component == comp) return true;
        }
        if (m->is_mut_method && (!e->object || held_place(e->object, comp))) return true;
    } else if (e->kind == E_METHOD && e->call != CALL_WORLD && held_place(e->object, comp)) return true; // A list's Add
    if (e->call == CALL_WORLD && e->type_decl == comp && (str_eq_c(e->name, "Set") || str_eq_c(e->name, "Edit"))) return true;
    if (e->kind != E_CALL && e->kind != E_METHOD) return false;
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        const bool changes = a->is_out || (i < 32 ? (e->arg_mut >> i & 1u) != 0 : e->arg_mut != 0)
            || (m && (i >= m->params.count || m->params.items[i].mode == PARAM_MUT));
        if (changes && held_place(a, comp)) return true;
    }
    return false;
}

static bool held_writes(const expr *e, const decl *comp)
{
    if (!e) return false;
    if (held_writes_here(e, comp) || held_writes(e->object, comp) || held_writes(e->lhs, comp) || held_writes(e->rhs, comp)
        || held_writes(e->cond, comp) || held_writes(e->priority_arg, comp) || held_stmt_writes(e->block, comp)) return true;
    for (int i = 0; i < e->args.count; i++) if (held_writes(e->args.items[i], comp)) return true;
    for (int i = 0; i < e->inits.count; i++) if (held_writes(e->inits.items[i].value, comp)) return true;
    return false;
}

static bool held_stmt_writes(const stmt *s, const decl *comp)
{
    if (!s) return false;
    if (s->kind == S_ASSIGN && held_place(s->target, comp)) return true;
    if (held_writes(s->value, comp) || held_writes(s->target, comp) || held_writes(s->cond, comp) || held_writes(s->property_set, comp)
        || held_stmt_writes(s->init, comp) || held_stmt_writes(s->step, comp) || held_stmt_writes(s->then_stmt, comp)
        || held_stmt_writes(s->else_stmt, comp)) return true;
    for (int i = 0; i < s->stmts.count; i++) if (held_stmt_writes(s->stmts.items[i], comp)) return true;
    for (int i = 0; i < s->cases.count; i++) {
        const switch_case *c = &s->cases.items[i];
        for (int k = 0; k < c->labels.count; k++) if (held_writes(c->labels.items[k], comp)) return true;
        for (int k = 0; k < c->body.count; k++) if (held_stmt_writes(c->body.items[k], comp)) return true;
    }
    return false;
}

static void held_stmt(held_walk *w, stmt *s);

static void held_expr(held_walk *w, expr *e)
{
    if (!e) return;
    const decl *comp = w->comp;
    // Parts one of which changes it: the others may be worked out after that one
    expr *const parts[] = {e->object, e->cond, e->lhs, e->rhs, e->priority_arg};
    bool changes = false;
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) changes = changes || held_writes(parts[i], comp);
    for (int i = 0; i < e->args.count; i++) changes = changes || held_writes(e->args.items[i], comp);
    for (int i = 0; i < e->inits.count; i++) changes = changes || held_writes(e->inits.items[i].value, comp);
    if (changes) w->changed = true;
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) held_expr(w, parts[i]);
    for (int i = 0; i < e->args.count; i++) held_expr(w, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) held_expr(w, e->inits.items[i].value);
    const bool here = held_writes_here(e, comp);
    if (e->block) {
        // A block can be run again after itself; an Edit's of the component holds a copy of its own
        const bool edit = e->call == CALL_WORLD && e->type_decl == comp && str_eq_c(e->name, "Edit");
        if (here || (e->kind != E_BLOCK && held_stmt_writes(e->block, comp))) w->changed = true;
        const bool before = w->changed;
        w->edits += edit;
        held_stmt(w, e->block);
        w->changed = w->changed || before;
        w->edits -= edit;
    }
    // What it reads itself
    const decl *m = held_routine(e);
    if (m && w->rows && (w->changed || here)) (void)w->rows(w->with, NULL, m);
    if (m) {
        // (Where its own entity is reads the rows above it, of which it holds none)
        const bool own = comp->above_read && m->owner == comp && !w->edits && e->object && e->object->kind == E_NAME && e->object->bind == BIND_PARAM;
        for (int i = 0; i < m->world_uses.count && !own; i++) {
            const world_use *u = &m->world_uses.items[i];
            if (u->component == comp && u->through_world && u->takes_value && (w->changed || here)) w->late = true;
        }
    } else if (e->type_decl == comp && !e->world_previous && (e->call == CALL_TRANSFORM
               || (e->call == CALL_WORLD && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "TryGet"))))) {
        const bool walk = e->call == CALL_TRANSFORM;
        const bool up = walk && (str_eq_c(e->name, "LocalToWorld") || str_eq_c(e->name, "ParentToWorld") || str_eq_c(e->name, "ParentPoint"));
        const bool own = up && !str_eq_c(e->name, "LocalToWorld") && e->args.count && e->args.items[0]->kind == E_THIS && !w->edits;
        if (walk && !up) {} // (What is above or under an entity is in no Transform's own fields)
        else if ((w->changed || here) && !own) { // (As above)
            e->held_read |= HELD_READ_LATE;
            w->late = true;
        } else e->held_read |= HELD_READ_FIRST;
    }
    if ((w->changed || here) && made_look_reads(e, comp)) w->late = true;
    if (here) w->changed = true;
}

static bool held_breaks(const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_BREAK || held_breaks(s->then_stmt) || held_breaks(s->else_stmt)) return true;
    for (int i = 0; i < s->stmts.count; i++) if (held_breaks(s->stmts.items[i])) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) if (held_breaks(s->cases.items[i].body.items[k])) return true;
    }
    return false;
}

// Whether no line after a statement runs once it has: what it changed is changed for none of them
static bool held_leaves(const stmt *s)
{
    if (held_breaks(s)) return false; // (It can go on after what it breaks out of)
    if (s && s->kind == S_BLOCK) return s->stmts.count && held_leaves(s->stmts.items[s->stmts.count - 1]);
    return s && (s->kind == S_RETURN || s->kind == S_FAIL);
}

static void held_stmt(held_walk *w, stmt *s)
{
    if (!s) return;
    const decl *comp = w->comp;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) held_stmt(w, s->stmts.items[i]);
        return;
    case S_IF: {
        held_expr(w, s->cond);
        const bool before = w->changed;
        held_stmt(w, s->then_stmt);
        const bool then = w->changed && !held_leaves(s->then_stmt);
        w->changed = before;
        held_stmt(w, s->else_stmt);
        w->changed = (w->changed && !held_leaves(s->else_stmt)) || then || (before && !s->else_stmt);
        return;
    }
    case S_SWITCH: {
        held_expr(w, s->cond);
        const bool before = w->changed;
        bool after = before;
        for (int i = 0; i < s->cases.count; i++) {
            switch_case *c = &s->cases.items[i];
            w->changed = before;
            for (int k = 0; k < c->labels.count; k++) held_expr(w, c->labels.items[k]);
            bool leaves = c->body.count && held_leaves(c->body.items[c->body.count - 1]);
            for (int k = 0; k < c->body.count; k++) {
                held_stmt(w, c->body.items[k]);
                if (held_breaks(c->body.items[k])) leaves = false; // (An `if (..) break;` before it goes on below)
            }
            after = after || (w->changed && !leaves);
        }
        w->changed = after;
        return;
    }
    case S_VAR: case S_EXPR: case S_RETURN: case S_FAIL: case S_ASSIGN:
        held_expr(w, s->value);
        if (s->kind == S_ASSIGN) {
            held_expr(w, s->target);
            held_expr(w, s->property_set);
        }
        if (s->kind == S_ASSIGN && held_place(s->target, comp)) w->changed = true;
        return;
    case S_BREAK: case S_CONTINUE:
        return;
    default: { // A loop: what one step changes, the next one has changed
        held_stmt(w, s->init);
        held_expr(w, s->value);
        held_expr(w, s->by);
        held_expr(w, s->offset);
        const bool before = w->changed;
        if (held_writes(s->cond, comp) || held_stmt_writes(s->step, comp) || held_stmt_writes(s->then_stmt, comp)) w->changed = true;
        const bool within = w->changed;
        if (w->rows && s->query && within) (void)w->rows(w->with, s, NULL);
        held_expr(w, s->cond);
        held_stmt(w, s->then_stmt);
        held_stmt(w, s->step);
        w->changed = before || within;
        return;
    }
    }
}

// Whether system or handler `code` reads component `comp`, which it holds a copy of, after it may have changed it
static bool reads_after_change(const decl *code, const decl *comp)
{
    held_walk w = {.comp = comp};
    held_stmt(&w, code->body);
    return w.late;
}

void held_rows_after_change(const decl *code, const decl *comp, held_rows_test *test, void *with)
{
    held_walk w = {.comp = comp, .rows = test, .with = with};
    held_stmt(&w, code->body);
}
