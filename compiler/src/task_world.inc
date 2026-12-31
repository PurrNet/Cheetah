// An async function that takes the World.
// Part of check.c.
//
// Its task is the match's, and is handed the match's world again each time it goes on, as an async handler's is:
// nothing of the World is kept in its frame. A call runs it inside the code that calls it until its first wait, so
// what it reaches through the World before that is its caller's reach, and what it reaches after is its task's,
// which goes on at the tick's end with nothing beside it (purr_run_tasks). The first part is `start_uses`:
//
//   - each World call in its own text is recorded as it's checked (task_world_call), by the reference it's made
//     through, as a system's own is;
//   - once every body is checked, a walk of each async function's statements (task_flows) says which of its
//     expressions every path reaches only after a wait that is sure to wait, and marks them (expr.task_later);
//   - what isn't marked is the start's: the function's own calls, and what the functions it calls there reach
//     (task_start_join, in check_world_passing's rounds).
//
// A wait is sure where it can't go on in the same step: 'await Wait.Ticks(n)' of a constant n of 1 or more,
// 'await Wait.Seconds(s)' of a constant s above 0, an await of an async function every path of which waits so
// (decl.surely_waits, the least such set), and every await in a [Coroutine]. Everything else may not wait (a task handle that is done already, a
// count worked out as the game runs), and what follows it is counted with the start. An expression the walk doesn't
// reach is the start's too, so a form it doesn't know costs threads and never a wrong result.

static void task_takes_world(decl *fn, param *p)
{
    const loc at = p->type_at.line ? p->type_at : p->at;
    if (fn->task_world) return; // (A second World parameter is said where a function's parameters are checked)
    if (fn->task_side == TASK_LOCAL) {
        diag_error_rule(at, "'" STR_FMT "' uses local state on line %d, so it's a local task, and a local task can't take a "
                   "World yet", STR_ARG(fn->name), fn->task_side_at.line);
        diag_note("read what it needs from the match in the view or handler that starts it, and pass the values");
        p->type = T_ERR;
        return;
    }
    fn->task_world = p;
    p->task_ref = true; // Nothing of it is the frame's, nor an argument a start copies
    if (fn->task_side == TASK_EITHER) {
        fn->task_side = TASK_MATCH;
        fn->task_side_at = at;
        fn->task_match_by = "takes the match's World";
    }
}

// A query an async function takes is its task's own: the entities its components and filters say, found again
// in each loop over it, in the tick the task is in, as a system's are. Nothing of it is the frame's. The code that
// starts the task passes a query of the same entities (task_query_arg), so what the start reads is what its
// caller's query reads already.
static void task_takes_query(decl *fn, param *p)
{
    if (fn->task_side == TASK_LOCAL) {
        diag_error_rule(p->at, "'" STR_FMT "' uses local state on line %d, so it's a local task, and a local task can't "
                   "take a query yet", STR_ARG(fn->name), fn->task_side_at.line);
        diag_note("pass it what it needs from other entities when you start it");
        return;
    }
    p->task_ref = true;
    if (fn->task_side == TASK_EITHER) {
        fn->task_side = TASK_MATCH;
        fn->task_side_at = p->at;
        fn->task_match_by = "goes through a query of the match";
    }
}

// The query passed to an async function's: of the same entities, as the task finds them again by its own
// parameter once the call has returned. True when it's refused.
static bool task_query_arg(const decl *m, const param *want, const expr *arg)
{
    if (!m->is_async || !want->task_ref || !arg->param) return false;
    const param *given = arg->param;
    if (mask_eq(want->query_need_mask, given->query_need_mask) && mask_eq(want->query_without_mask, given->query_without_mask)
        && same_scenes(&want->query_scenes, &given->query_scenes) && !given->query_local && !given->query_rows && !mask_any(given->query_verified_need) && !mask_any(given->query_verified_without)) {
        return false;
    }
    diag_error_rule(arg->at, "'" STR_FMT "' can't take '" STR_FMT "' as its '" STR_FMT "', because they select different "
               "entities", STR_ARG(m->name), STR_ARG(arg->name), STR_ARG(want->name));
    diag_note("pass a query with the same components and the same 'with' and 'without' filters");
    return true;
}

// Whether what's known of the entity `e` names (known_to_have: a local set to the entity a Spawn made, which has
// what it was made with) may be of before a wait. A structural change waits for the tick's end, so the entity has
// it for all of a system's code; a task goes on in later ticks, where it may have lost it, or be gone. A use that
// may come after a wait is tested as any other reference's is (note_through): after an await checked since the
// local was declared, or in a loop the local was declared outside of, whose later rounds may follow a wait in it.
static bool task_forgets(const checker *c, const expr *e, const int depth)
{
    if (!e || depth > 8 || !async_code(c)) return false;
    if (e->kind == E_CALL && e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF && e->args.count == 1) {
        return task_forgets(c, e->args.items[0], depth + 1);
    }
    if (e->kind == E_NAME && e->bind == BIND_LOCAL && e->local && !e->local->is_mut && !e->local->loop_var && e->local->value) {
        const stmt *local = e->local;
        if (c->awaits != local->awaits_before || c->loop_depth > local->loops_around) return true;
        return task_forgets(c, local->value, depth + 1);
    }
    return false;
}

// A wait inside a foreach over a query: the rows are of the tick the loop is in, and the next tick's are others.
// True when it's refused.
static bool task_waits_in_query(const checker *c, const expr *e)
{
    if (c->query_loops <= 0) return false;
    diag_error_rule(e->at, "a task can't wait inside a foreach over a query, because its rows change each tick");
    diag_note("keep the entities in a list first, with 'entities.Add(row.entity)', and wait in a loop over that list");
    return true;
}

// What a task reaches through its World is the match's: a local entity is one machine's, and the match's tasks run
// the same on every one. Said where it's written; a function it hands its World to is said at the call
// (task_world_checks). True when it's refused.
static bool task_world_local(const checker *c, const decl *component, const loc at)
{
    if (!in_async_function(c) || !c->method->task_world || !component->is_local) return false;
    diag_error_rule(at, "a task's World is the match's, so it can't read a local entity's '" STR_FMT "'",
               STR_ARG(component->name));
    diag_note("read local entities in a view or a local handler");
    return true;
}

static bool join_world_uses(world_use_list *into, const world_use_list *theirs_list, const loc at);
static const param *world_param(const decl *d);

// One World call in the text of an async function that takes the World, as note_world_use counts it for the whole
// function: kept by itself, for what the start reaches.
static void task_world_call(const checker *c, decl *component, const bool writes, const bool edits, const loc at,
                            const expr *entity, const bool reads)
{
    decl *code = c->system;
    if (!code || !code->task_world) return;
    task_world_use made = {{component, writes, at, writes ? at : (loc){0, 0, 0}, false, true, writes && edits, .others = true}, false};
    if (reads) note_reach(c, &made.use.reads, entity, at);
    if (writes) note_reach(c, &made.use.writes_of, entity, at);
    vec_push(code->task_world_calls, made);
}

// ...and one that reads the Transforms above its entity, world.LocalToWorld(e) and world.ParentToWorld(e)
// (note_above_use): note_world_use makes the record with no entity and no read, and the function's use gets its
// reach after, so the record just made gets the same. Without it the start would read no entity's Transform as
// far as its record says.
static void task_world_above(const checker *c, const decl *transform, const loc at, const expr *entity, const bool self)
{
    decl *code = c->system;
    if (!code || !code->task_world || !code->task_world_calls.count) return;
    task_world_use *made = &code->task_world_calls.items[code->task_world_calls.count - 1];
    if (made->use.component != transform || made->use.at.line != at.line || made->use.at.col != at.col || made->use.at.file != at.file) return;
    note_reach_above(c, &made->use.reads, entity, at, self);
}

typedef struct task_flow {
    decl *fn;
    // Every path to here has waited: true where no path comes, after a return
    bool waited;
    // ...and so has every `break` of the loop or switch around here, every `continue` of the loop, and every
    // return, fail and passed-on error so far
    bool breaks, continues, ends;
} task_flow;

static bool task_sure_wait(const expr *e)
{
    const expr *call = e->lhs;
    if (!call) return false;
    if (call->call == CALL_WAIT && call->args.count == 1) {
        int64_t ticks;
        // A timed wait is a tick at least, whatever its seconds come to (purr_ticks_for), and so is one for a step
        if (str_eq_c(call->name, "Seconds") || str_eq_c(call->name, "UnscaledSeconds") || str_eq_c(call->name, "Steps")) return true;
        return str_eq_c(call->name, "Ticks") && fold_int(call->args.items[0], &ticks) && ticks >= 1;
    }
    if ((call->kind == E_CALL || call->kind == E_METHOD) && call->call == CALL_FUNCTION && call->method) {
        return call->method->is_async && !call->method->is_worker && call->method->surely_waits;
    }
    return false;
}

static void task_flow_stmt(task_flow *f, stmt *s);

// A block a call runs: no wait is in it, and what ends it may end the code around it
static void task_flow_inner(task_flow *f, stmt *s)
{
    if (!s) return;
    task_flow inner = *f;
    task_flow_stmt(&inner, s);
    f->breaks &= inner.breaks;
    f->continues &= inner.continues;
    f->ends &= inner.ends;
}

// A Sort's comparison: no wait is in it either, and it is a function of its own, so its `return` is its answer
// and ends nothing around it. Walked for what its code reaches (task_later), with nothing of its ends kept: a
// sort before a function's first wait leaves the wait as sure as it was.
static void task_flow_comparison(const task_flow *f, stmt *s)
{
    if (!s) return;
    task_flow own = *f;
    task_flow_stmt(&own, s);
}

static void task_flow_expr(task_flow *f, expr *e)
{
    if (!e) return;
    e->task_later = f->waited;
    if (e->kind == E_TRY) f->ends &= f->waited; // Its error ends the function here
    if ((e->call == CALL_WORLD || e->call == CALL_TRANSFORM) && f->fn->task_world) {
        for (int i = 0; i < f->fn->task_world_calls.count; i++) {
            task_world_use *u = &f->fn->task_world_calls.items[i];
            if (u->use.at.line == e->at.line && u->use.at.col == e->at.col && u->use.at.file == e->at.file) u->later = f->waited;
        }
    }
    task_flow_expr(f, e->object);
    task_flow_expr(f, e->lhs);
    task_flow_expr(f, e->rhs);
    task_flow_expr(f, e->cond);
    for (int i = 0; i < e->args.count; i++) task_flow_expr(f, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) task_flow_expr(f, e->inits.items[i].value);
    task_flow_expr(f, e->priority_arg);
    if (e->kind == E_STEP) task_flow_inner(f, e->step);
    if (e->compare[0]) task_flow_comparison(f, e->block);
    else task_flow_inner(f, e->block);
    for (int i = 0; i < 2; i++) task_flow_inner(f, e->compare[i]);
}

// The value a statement is of: whether it's a wait that is sure to wait, once what it's made of has run. `try`
// and `!` around the wait look at its answer after it.
static bool task_flow_value(task_flow *f, expr *e)
{
    if (!e) return false;
    if (e->kind == E_TRY || e->kind == E_DEFAULTED) {
        e->task_later = f->waited;
        const bool waits = task_flow_value(f, e->lhs);
        task_flow_expr(f, e->rhs);
        if (e->kind == E_TRY) f->ends &= f->waited || waits;
        return waits;
    }
    task_flow_expr(f, e);
    if (e->kind != E_AWAIT || !(f->fn->waits_each || task_sure_wait(e))) return false;
    // (A wait of its own that the generated C never skips: codegen.c, gen_await)
    if (e->lhs->call == CALL_WAIT) e->task_waits = true;
    return true;
}

// `for (var i = 0; i < 3; i++)`: a loop whose first test is known to hold, so its body runs once at least
static bool task_for_runs(const stmt *s)
{
    const stmt *init = s->init;
    const expr *test = s->cond;
    int64_t from, to;
    if (!init || init->kind != S_VAR || !init->value || !test || test->kind != E_BINARY || test->method) return false;
    if (!test->lhs || test->lhs->kind != E_NAME || test->lhs->bind != BIND_LOCAL || test->lhs->local != init) return false;
    if (!type_is_integer(init->type) || !fold_int(init->value, &from) || !test->rhs || !fold_int(test->rhs, &to)) return false;
    switch (test->op) {
    case T_LT: return from < to;
    case T_LE: return from <= to;
    case T_GT: return from > to;
    case T_GE: return from >= to;
    case T_NE: return from != to;
    default: return false;
    }
}

static void task_flow_stmt(task_flow *f, stmt *s)
{
    if (!s) return;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) task_flow_stmt(f, s->stmts.items[i]);
        return;
    case S_IF: {
        task_flow_expr(f, s->cond);
        const bool in = f->waited;
        task_flow_stmt(f, s->then_stmt);
        const bool then = f->waited;
        f->waited = in;
        task_flow_stmt(f, s->else_stmt);
        f->waited = then && f->waited;
        return;
    }
    case S_RETURN: {
        const bool waits = task_flow_value(f, s->value);
        f->ends &= f->waited || waits;
        f->waited = true;
        return;
    }
    case S_FAIL:
        task_flow_expr(f, s->value);
        f->ends &= f->waited;
        f->waited = true;
        return;
    case S_BREAK:
        f->breaks &= f->waited;
        f->waited = true;
        return;
    case S_CONTINUE:
        f->continues &= f->waited;
        f->waited = true;
        return;
    case S_VAR:
    case S_EXPR:
        if (task_flow_value(f, s->value)) f->waited = true;
        return;
    case S_ASSIGN:
        task_flow_expr(f, s->target);
        task_flow_expr(f, s->property_set);
        if (task_flow_value(f, s->value)) f->waited = true;
        return;
    case S_SWITCH: {
        task_flow_expr(f, s->cond);
        const bool in = f->waited, outer = f->breaks;
        bool out = true, all = false;
        f->breaks = true;
        for (int i = 0; i < s->cases.count; i++) {
            switch_case *part = &s->cases.items[i];
            f->waited = in;
            for (int k = 0; k < part->labels.count; k++) {
                if (!part->labels.items[k]) all = true; // `default`
                else task_flow_expr(f, part->labels.items[k]);
            }
            for (int k = 0; k < part->body.count; k++) task_flow_stmt(f, part->body.items[k]);
            out = out && f->waited;
        }
        f->waited = out && f->breaks && (all || in);
        f->breaks = outer;
        return;
    }
    case S_WHILE:
    case S_FOR:
    case S_FOREACH:
    case S_PARALLEL: {
        task_flow_stmt(f, s->init);
        task_flow_expr(f, s->cond);
        task_flow_expr(f, s->value);
        task_flow_expr(f, s->by);
        task_flow_expr(f, s->offset);
        // (A path that comes round again has waited wherever the first has: the loop's top is as its start)
        const bool in = f->waited, breaks = f->breaks, continues = f->continues;
        f->breaks = f->continues = true;
        task_flow_stmt(f, s->then_stmt);
        const bool round = f->waited && f->continues; // Where its step runs, and the test after it
        f->waited = round;
        task_flow_stmt(f, s->step);
        const bool endless = (s->kind == S_WHILE && s->cond && s->cond->kind == E_BOOL && s->cond->bool_value)
                          || (s->kind == S_FOR && !s->cond);
        // It ends by a `break`; or by its test, which every round but a first that isn't sure to run comes to
        if (endless) f->waited = f->breaks;
        else if (s->kind == S_FOR && task_for_runs(s)) f->waited = round && f->breaks;
        else f->waited = in;
        f->breaks = breaks;
        f->continues = continues;
        return;
    }
    }
}

static bool task_flows_round(checker *c)
{
    bool changed = false;
    for (int i = 0; i < c->prog->decls.count; i++) {
        decl *fn = c->prog->decls.items[i];
        if (fn->kind != DECL_FUNCTION || !fn->is_async || !fn->body) continue;
        task_flow f = {fn, false, true, true, true};
        task_flow_stmt(&f, fn->body);
        const bool waits = f.waited && f.ends;
        changed |= waits != fn->surely_waits;
        fn->surely_waits = waits;
    }
    return changed;
}

// ---------------------------------------------------------------------------
// A query left out
//
// A query an async function takes is its task's own (task_takes_query): each loop over it finds its rows in the
// tick the task is in, and nothing of it is passed in the generated C. The query a call passes is there for the
// first step alone, which runs inside the code that calls: what that step reads of the query's entities is then
// among what its caller's own query reads, so the schedule has it. A function that goes through its query only
// once it has waited has no such step, and its call may pass none: the caller then needs no query of those
// entities, and waits for nothing on the task's account.
//
//   - A call passes every query of the function's or none of them (bind_args, check.c: by the arguments, a
//     query's name in each query's place, or the function's arguments without its queries). One left out has an
//     argument that stands for it (expr.own_query), for which no code is written.
//   - Each place the function's own text names a query of its own is kept as it's checked (task_query_use): a
//     foreach's source, and the argument that hands it on to a function that borrows one or to another task.
//   - Once every body is checked, the walk that says which expressions come after a wait that is sure
//     (task_flows) says for each query where it's first named before one (param.task_early_at). A call that
//     leaves the queries out is refused where there is such a place, unless the call itself comes after a sure
//     wait in a task: that call runs at the tick's end, with nothing beside it, as all of the task does then.
//
// The walk is run only for a program in which some call leaves a query out, or some function takes the World: a
// program with neither has the C it had. (An async handler's queries are found at its turn and no code calls one,
// so nothing is left out of it; and a method can't be async.)

static bool task_query_own(const decl *m, const param *p)
{
    return m->is_async && !m->is_extern && !m->is_worker && p->mode == PARAM_QUERY;
}

static int task_queries_own(const decl *m)
{
    int own = 0;
    if (!m->is_async || m->is_extern || m->is_worker) return 0;
    for (int i = 0; i < arg_params(m); i++) own += m->params.items[i].mode == PARAM_QUERY;
    return own;
}

// The parameter the `i`th argument in order is for where a call leaves the queries out, or as many as there are
static int task_query_past(const decl *m, int i)
{
    const int count = arg_params(m);
    for (int k = 0; k < count; k++) {
        if (task_query_own(m, &m->params.items[k])) continue;
        if (i-- == 0) return k;
    }
    return count;
}

// Whether a call whose arguments are `m`'s as written passes its queries: each argument in a query's place is
// the name of a query. (`F(5)` for 'F(query (...) foes, int n = 0)' is the call that leaves the query out.)
static bool task_queries_passed(const checker *c, const expr *e, const decl *m, const int *param_of)
{
    for (int i = 0; i < e->args.count; i++) {
        if (param_of[i] < 0 || !task_query_own(m, &m->params.items[param_of[i]])) continue;
        const expr *arg = e->args.items[i];
        if (arg->kind != E_NAME || find_local(c, arg->name)) return false;
        const param *p = find_param(c, arg->name);
        if (!p || p->mode != PARAM_QUERY) return false;
    }
    return true;
}

// After "'F' takes 3 arguments, not 1": that its queries may be left out, and when
static void task_queries_note(const decl *m)
{
    const int own = task_queries_own(m);
    if (!own) return;
    diag_note("pass %s. A query can be left out if '" STR_FMT "' only uses it after waiting",
              own == 1 ? "its query" : "all of its queries, or none", STR_ARG(m->name));
}

// What stands among a call's arguments for a query it leaves out
static expr *task_query_stand_in(const param *p, const loc at)
{
    expr *e = arena_alloc(sizeof *e);
    *e = (expr){.kind = E_DEFAULT, .at = at, .type = p->type, .own_query = true, .spawn_archetype = -1};
    return e;
}

// A query's name in the text of the async function whose own it is
static void task_query_use(const checker *c, expr *e, const param *p)
{
    decl *fn = c->method;
    if (!fn || !fn->is_async || p->mode != PARAM_QUERY || p->function_param) return;
    vec_push(fn->task_query_uses, e);
}

static bool task_loc_before(const loc a, const loc b)
{
    if (a.file != b.file) return a.file < b.file;
    return a.line != b.line ? a.line < b.line : a.col < b.col;
}

static void task_query_early(decl *fn)
{
    for (int i = 0; i < fn->task_query_uses.count; i++) {
        const expr *use = fn->task_query_uses.items[i];
        if (use->task_later || !use->param) continue;
        param *p = use->param;
        if (!p->task_early_at.line || task_loc_before(use->at, p->task_early_at)) p->task_early_at = use->at;
    }
}

static bool task_leaves_queries(const expr *call)
{
    for (int i = 0; i < call->args.count; i++) {
        if (call->args.items[i] && call->args.items[i]->own_query) return true;
    }
    return false;
}

// The tasks each code starts with their queries left out, itself or through the functions it calls: for what the
// schedule says of the systems that start them (task_schedule.inc), as task_starts_spread does for the World's
static void task_query_starts_spread(const checker *c)
{
    for (bool grew = true; grew;) {
        grew = false;
        for (int i = 0; i < c->calls.count; i++) {
            const call_site *site = &c->calls.items[i];
            decl *from = site->from;
            const bool leaves = site->call && site->to->task_queries_out && task_leaves_queries(site->call);
            for (int k = leaves ? -1 : 0; k < site->to->task_query_starts.count; k++) {
                // (A task's own starts are its own: what it starts once it runs is no start of its caller's)
                if (k >= 0 && site->to->is_async) break;
                decl *task = k < 0 ? site->to : site->to->task_query_starts.items[k];
                bool known = false;
                for (int j = 0; j < from->task_query_starts.count; j++) known |= from->task_query_starts.items[j] == task;
                if (known) continue;
                vec_push(from->task_query_starts, task);
                grew = true;
            }
        }
    }
}

// Once the walk has run: each call that leaves a query out, held to where the function goes through it
static void task_query_checks(const checker *c)
{
    task_query_starts_spread(c);
    for (int i = 0; i < c->prog->decls.count; i++) task_query_early(c->prog->decls.items[i]);
    for (int i = 0; i < c->calls.count; i++) {
        const call_site *site = &c->calls.items[i];
        const expr *call = site->call;
        const decl *to = site->to;
        if (!call || !to->task_queries_out) continue;
        // (The caller has waited: it's a task at the tick's end, where its own loops find their rows too)
        if (site->from->kind == DECL_FUNCTION && site->from->is_async && call->task_later) continue;
        for (int k = 0; k < call->args.count && k < to->params.count; k++) {
            const expr *arg = call->args.items[k];
            const param *p = &to->params.items[k];
            if (!arg || !arg->own_query || !p->task_early_at.line) continue;
            diag_error_rule(call->at, "'" STR_FMT "' may use its '" STR_FMT "' in its first step (line %d), so this call "
                       "must pass the query", STR_ARG(to->name), STR_ARG(p->name), p->task_early_at.line);
            diag_note("pass a query with the same components and filters, or wait at least a tick before line %d, like "
                      "'await Wait.Ticks(1)'", p->task_early_at.line);
            break;
        }
    }
}

// ---------------------------------------------------------------------------
// A task of another entity
//
// A task belongs to the entity its code is started for, and gets that entity's components again each time it goes
// on. Until this the entity was always the one the starting code runs for, so a call took the caller's own
// parameters. `world.Edit<Health>(target, health) { Wound(health); }` names another entity's component the same
// way a `mut` parameter names the code's own, so a task started with it is the edited entity's: it is counted and
// ended with that entity's tasks, ends when that entity is destroyed, and outlives the one that started it.
//
//   - The start is where the call is written, in the Edit's block, as any start: what the block changed until then
//     is put back first, the task runs to its first wait for the edited entity, and the block takes the component
//     again, so the lines after the call see what the first step did (gen_task_start_in, codegen.c).
//   - The function takes each of its components of that entity from the Edits listed before one block with one
//     entity: `world.Edit<Health>(target, health), world.Edit<Body>(target, body) { Wound(health, body); }`. Any
//     other second component is of an entity nothing says is the same (task_edits_one).
//   - It is a start, so the system runs on one thread, in its entities' order, and none of its Edits is put off
//     (check_task_call sets starts_tasks, as for any start).

// Whether an Edit's entity is the same each time it is worked out, with nothing run between: a name, a field or an
// element of one, and what the World says of one. A function's call may roll or change something, so it isn't.
static bool task_entity_steady(const expr *e)
{
    if (!e) return false;
    switch (e->kind) {
    case E_THIS: case E_NAME: case E_INT:
        return true;
    case E_MEMBER:
        return task_entity_steady(e->object);
    case E_INDEX:
        return task_entity_steady(e->object) && task_entity_steady(e->lhs);
    case E_CALL:
        return e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF && e->args.count == 1 && task_entity_steady(e->args.items[0]);
    case E_METHOD:
        return e->object && e->object->type.kind == TY_WORLD && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "Parent"))
            && e->args.count == 1 && task_entity_steady(e->args.items[0]);
    default:
        return false;
    }
}

// `entity`, whatever its caller knows it as: `Entity<Transform>(foe)` is `foe`
static const expr *task_entity_itself(const expr *entity)
{
    while (entity->kind == E_CALL && entity->call == CALL_CONSTRUCT && entity->ctor == CTOR_ENTITY_OF && entity->args.count == 1)
        entity = entity->args.items[0];
    return entity;
}

// Whether two arguments name components of one entity that Edits listed before one block give: each Edit's block is
// the next one alone, so nothing runs between the two and the same expression is the same entity
static bool task_edits_one(const expr *one, const expr *other)
{
    const param *a = one && one->kind == E_NAME && one->bind == BIND_PARAM ? one->param : NULL;
    const param *b = other && other->kind == E_NAME && other->bind == BIND_PARAM ? other->param : NULL;
    if (!a || !b || !a->edit || !b->edit) return false;
    const expr *const entity = task_entity_itself(a->edit->args.items[0]);
    const expr *const same = task_entity_itself(b->edit->args.items[0]);
    if (!task_entity_steady(entity) || !pure_same_expr(entity, same)) return false;
    for (int turn = 0; turn < 2; turn++) {
        const expr *e = turn ? b->edit : a->edit;
        const expr *const last = turn ? a->edit : b->edit;
        while (e != last && e->stacked && e->block && e->block->kind == S_EXPR) e = e->block->value;
        if (e == last) return true;
    }
    return false;
}

// `call` starts `fn` with the component an Edit changes as its `which`th argument
static void task_edit_start(checker *c, expr *call, const decl *fn, const int which, const bool awaited)
{
    (void)c;
    const expr *arg = call->args.items[which];
    const param *p = &fn->params.items[which];
    // (Awaited, it would run as part of this task, for this task's entity. The await is in the Edit's block, where
    // a task can't wait, and that is said where the await is checked.)
    if (awaited) return;
    if (p->type.decl->is_local) {
        diag_error_rule(arg->at, "'" STR_FMT "' takes its '" STR_FMT "' from a match entity, and '" STR_FMT "' in this Edit "
                   "is local", STR_ARG(fn->name), STR_ARG(p->name), STR_ARG(arg->name));
        diag_note("pass the task the values it needs, or start it from code that runs for that entity");
        return;
    }
    for (int k = 0; k < fn->params.count; k++) {
        const param *q = &fn->params.items[k];
        if (k == which || !q->task_ref || q->type.kind != TY_COMPONENT) continue;
        if (k < call->args.count && task_edits_one(arg, call->args.items[k])) continue;
        const loc at = k < call->args.count && call->args.items[k] ? call->args.items[k]->at : call->at;
        diag_error_rule(at, "'" STR_FMT "' also takes its '" STR_FMT "' from the entity, and the Edit of '" STR_FMT "' only "
                   "gives one component", STR_ARG(fn->name), STR_ARG(q->name), STR_ARG(arg->name));
        // (An async function has no 'this': the entity is a value it is handed.)
        diag_note("pass the entity too, as 'Entity target', and read the rest in the task with "
                  "'world.Get<" STR_FMT ">(target)'", STR_ARG(q->type.decl->name));
        return;
    }
    call->task_for = arg;
}

// ---------------------------------------------------------------------------
// A function starts a task with its component
//
// A plain function's or method's component parameter was "any entity's, or a copy", so a call that started a task
// with it was refused, and code that starts a task had to be a system, a handler or a task itself. Now the
// parameter is the entity's it is passed for, by name, at every call: the calling code's own parameter (a
// system's, a view's, a handler's, a task's), a function's own that is passed the same way, or the name of an
// Edit, and then the task is the edited entity's as one started in the block is. Never a copy, which belongs to
// no entity.
//
//   - The parameter is marked (param.task_own, as a singleton the function starts a task with is) and comes with
//     the entity it is of (param.owner_context: the hidden argument a component whose method uses `this` has).
//   - The task is that entity's (expr.task_for). Where the calling code passes its own, that is the entity the
//     code runs for, as before.
//   - A function with several such parameters takes them from one entity: every call passes its own for all of
//     them, or the names of Edits of one entity listed before one block (task_edits_one).

// `call`, in a function or method, starts a task with `arg`, a name: whether that is the function's own component
// parameter, which the task's entity then comes with
static bool task_param_start(expr *call, const expr *arg)
{
    param *p = arg->param;
    if (p->type.kind != TY_COMPONENT || !p->function_param || p->task_ref || p->is_out) return false;
    if (!p->task_own) p->task_own_at = arg->at;
    p->task_own = true;
    p->owner_context = true;
    if (!call->task_for) call->task_for = arg;
    return true;
}

// Whether `to` starts tasks with a component parameter other than its `k`th, which `call` doesn't pass from an Edit
// of the same entity
static bool task_param_others(const decl *to, const expr *call, const int k)
{
    for (int j = 0; j < to->params.count; j++) {
        if (j == k || !to->params.items[j].task_own || to->params.items[j].type.kind != TY_COMPONENT) continue;
        if (j >= call->args.count || !task_edits_one(call->args.items[k], call->args.items[j])) return true;
    }
    return false;
}

// `call` passes `to` its `k`th parameter, a component `to` starts a task with (check_task_params, once every
// body is checked): the argument names the component of an entity, or what is wrong is said
static void task_param_passed(const decl *to, const expr *call, const int k)
{
    const param *q = &to->params.items[k];
    const expr *arg = call->args.items[k];
    const param *held = arg->kind == E_NAME && arg->bind == BIND_PARAM ? arg->param : NULL;
    if (held && held->edit) {
        // An Edit's: the task is the edited entity's, with the limits a start in the block has (task_edit_start)
        if (q->type.decl->is_local) {
            diag_error_rule(arg->at, "'" STR_FMT "' starts a task with its '" STR_FMT "' from a match entity, and "
                       "'" STR_FMT "' in this Edit is local", STR_ARG(to->name), STR_ARG(q->name), STR_ARG(arg->name));
            diag_note_at(q->task_own_at, "it starts the task on line %d", q->task_own_at.line);
            diag_note("pass the task the values it needs, or start it from code that runs for that entity");
        } else if (task_param_others(to, call, k)) {
            diag_error_rule(arg->at, "'" STR_FMT "' starts tasks with more than its '" STR_FMT "', and the Edit of "
                       "'" STR_FMT "' only gives one component", STR_ARG(to->name), STR_ARG(q->name),
                       STR_ARG(arg->name));
            diag_note_at(q->task_own_at, "it starts a task on line %d", q->task_own_at.line);
            diag_note("call it from code that runs for that entity, or pass its tasks 'Entity target', and read the "
                      "rest through their World");
        }
        return;
    }
    // The calling code's own: a system's, a view's, a handler's, a task's, or a function's passed the same way
    if (held && !held->is_out && !held->query_source && (!held->function_param || held->task_ref || held->task_own)) return;
    diag_error_rule(arg->at, "'" STR_FMT "' starts a task with its '" STR_FMT "', so it needs an entity's component, not a "
               "copy", STR_ARG(to->name), STR_ARG(q->name));
    diag_note_at(q->task_own_at, "it starts the task on line %d", q->task_own_at.line);
    diag_note("pass this code's own parameter, or call '" STR_FMT "' in 'world.Edit<" STR_FMT ">(entity, " STR_FMT ") "
              "{ ... }'", STR_ARG(to->name), STR_ARG(q->type.decl->name), STR_ARG(q->name));
}

// Once every body is checked: what each async function that takes the World reaches through it before its first
// wait, by its own text, and where each goes through a query of its own before one. Nothing is done for a program
// with no such function and no call that leaves a query out.
static void task_flows(checker *c)
{
    bool any = false, out = false;
    for (int i = 0; i < c->prog->decls.count; i++) {
        const decl *d = c->prog->decls.items[i];
        any |= d->task_world != NULL;
        out |= d->task_queries_out;
    }
    if (!any && !out) return;
    // The least set: a function is sure to wait by the waits of its own that are, and by those of the ones it awaits
    while (task_flows_round(c)) {}
    if (out) task_query_checks(c);
    for (int i = 0; i < c->prog->decls.count; i++) {
        decl *fn = c->prog->decls.items[i];
        for (int k = 0; k < fn->task_world_calls.count; k++) {
            task_world_use *u = &fn->task_world_calls.items[k];
            if (u->later) continue;
            const world_use_list one = {&u->use, 1, 1};
            (void)join_world_uses(&fn->start_uses, &one, u->use.at);
        }
    }
}

// What a call reaches through the World while the code that makes it runs (check_world_passing): all its function
// reaches, or for a task that takes the World, what its start does. An async caller goes on with what it awaits,
// so it counts the whole.
static const world_use_list *task_call_reach(const call_site *site)
{
    return site->to->task_world && !site->from->is_async ? &site->to->start_uses : &site->to->world_uses;
}

// ...and what a call in a task's start adds to what its own start reaches: whether that grew
static bool task_start_join(const call_site *site)
{
    if (!site->from->task_world || site->call->task_later) return false;
    return join_world_uses(&site->from->start_uses, site->to->task_world ? &site->to->start_uses : &site->to->world_uses,
                           site->call->at);
}

// The tasks that take the World each code starts, itself or through the functions it calls: for what the schedule
// says of the systems that start them (task_schedule.inc)
static void task_starts_spread(const checker *c)
{
    for (bool grew = true; grew;) {
        grew = false;
        for (int i = 0; i < c->calls.count; i++) {
            const call_site *site = &c->calls.items[i];
            decl *from = site->from;
            for (int k = site->to->task_world ? -1 : 0; k < site->to->task_starts.count; k++) {
                // (A task's own starts are its own: what it starts once it runs is no start of its caller's)
                if (k >= 0 && site->to->is_async) break;
                decl *task = k < 0 ? site->to : site->to->task_starts.items[k];
                bool known = false;
                for (int j = 0; j < from->task_starts.count; j++) known |= from->task_starts.items[j] == task;
                if (known) continue;
                vec_push(from->task_starts, task);
                grew = true;
            }
        }
    }
}

// The rules of a task's World that depend on what the functions it hands it to reach, once that's known: said at
// the call, as a system's are.
static void task_world_checks(const checker *c)
{
    task_starts_spread(c);
    for (int i = 0; i < c->calls.count; i++) {
        const call_site *site = &c->calls.items[i];
        const decl *to = site->to;
        if (!site->from->task_world || (!world_param(to) && !to->borrows_owner_world)) continue;
        const loc at = site->call->at;
        if (to->previous_read_at.line) {
            diag_error_rule(at, "'" STR_FMT "' uses GetPrevious, which a task can't, because it goes on after the tick's "
                       "changes are done", STR_ARG(to->name));
            diag_note("call it from a system or a match handler");
            continue;
        }
        for (int k = 0; k < to->world_uses.count; k++) {
            const world_use *u = &to->world_uses.items[k];
            if (!u->through_world || !u->component->is_local) continue;
            diag_error_rule(at, "'" STR_FMT "' reads a local entity's '" STR_FMT "' through its World, and a task's World "
                       "is the match's", STR_ARG(to->name), STR_ARG(u->component->name));
            diag_note("read local entities in a view or a local handler");
            break;
        }
    }
}
