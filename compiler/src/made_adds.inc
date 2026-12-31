// ---------------------------------------------------------------------------
// Components the code running has just added (made.h)
//
// An Add is made at the tick's end too, and the run that made it finds the component from there on. Which calls can come
// after an Add of what they ask for is worked out here, by going through each piece of code in the order it runs with the
// components its run may have added so far: what a function starts with is what any of its calls comes after, and a call
// leaves all that the function can add.
//
// Whose component it is isn't followed, as the queue says that, but for one: the entity of the row a foreach over a query
// is at, in its step's own text and as what it hands a function. Each row's comes once, so what the steps before gave
// theirs is none of this one's. `foreach (var row in all) if (!world.Has<Burning>(row.entity)) row.entity.Add(Burning);`
// asks the queue for nothing, and such a loop's rows still go on the tick's threads.

enum { ADDS_ANY = -1, ADDS_ROW = -2 }; // Whose, where it isn't a parameter's: any entity's, or the row's

static comp_mask adds_all(const adds_so_far s)
{
    return mask_or(s.any, mask_or(s.rows, s.own));
}

static adds_so_far adds_or(const adds_so_far a, const adds_so_far b)
{
    return (adds_so_far){.any = mask_or(a.any, b.any), .rows = mask_or(a.rows, b.rows), .own = mask_or(a.own, b.own)};
}

static bool adds_eq(const adds_so_far a, const adds_so_far b)
{
    return mask_eq(a.any, b.any) && mask_eq(a.rows, b.rows) && mask_eq(a.own, b.own);
}

// Where a loop is left, or gone on with, before its end
typedef struct adds_loop {
    adds_so_far left, on;
    stmt *rows; // A foreach over a query, whose steps started with `top`
    adds_so_far top;
} adds_loop;

typedef struct adds_walk {
    pieces *all;
    piece *of;
    adds_so_far may;
    bool live; // Whether the code gets here at all
    const stmt *row; // The innermost foreach over a query
    VEC(adds_loop) loops;
    adds_so_far out; // What it may have added where a `return`, a `break` or a `continue` left a call's block
    bool more; // A function was found to start with more than was known
    bool marks, loops_look; // Marks the calls; then finds the loops one step of which asks for what another added
} adds_walk;

static piece *adds_piece(pieces *all, decl *m)
{
    return m && !m->is_extern && m->body ? piece_of(all, m) : NULL;
}

// Which of its code's parameters an entity is, or the row's of `row`
static int adds_whose(const decl *code, const stmt *row, const expr *e)
{
    for (int depth = 0; e && depth < 8; depth++) {
        if (e->kind == E_CALL && e->call == CALL_CONSTRUCT && e->ctor == CTOR_ENTITY_OF && e->args.count == 1) e = e->args.items[0];
        else if (e->kind == E_NAME && e->bind == BIND_LOCAL && e->local && e->local->kind == S_VAR && !e->local->is_mut && !e->local->loop_var
                 && !e->local->out_decl && !e->local->delayed && e->local->value) e = e->local->value;
        else break;
    }
    if (!e) return ADDS_ANY;
    if (row && e->kind == E_MEMBER && e->object && e->object->kind == E_NAME && e->object->bind == BIND_LOCAL && e->object->local == row
        && str_eq_c(e->member, "entity")) return ADDS_ROW;
    if (e->kind != E_NAME || e->bind != BIND_PARAM || (code->kind != DECL_FUNCTION && code->kind != DECL_METHOD)) return ADDS_ANY;
    for (int i = 0; i < code->params.count && i < 64; i++) {
        const param *p = &code->params.items[i];
        if (p == e->param) return p->mode == PARAM_READ && !p->is_out && type_is_entity(p->type) ? i : ADDS_ANY;
    }
    return ADDS_ANY;
}

static int adds_entity(const adds_walk *w, const expr *e)
{
    const int of = adds_whose(w->of->code, w->row, e);
    return of >= 0 && !w->row && w->of->starts_row >> of & 1u ? ADDS_ROW : of;
}

static void adds_to(piece *p, const int of, const comp_mask m)
{
    comp_mask *at = of >= 0 ? &p->adds_to[of] : &p->adds;
    *at = mask_or(*at, m);
}

static void asks_to(piece *p, const int of, const comp_mask m)
{
    comp_mask *at = of >= 0 ? &p->asks_to[of] : &p->asks;
    *at = mask_or(*at, m);
}

static comp_mask adds_itself(const expr *e)
{
    comp_mask m = mask_none();
    if (e->call != CALL_ADD || str_eq_c(e->name, "PatchVisibility")) return m;
    for (int i = 0; i < e->args.count; i++) {
        const decl *comp = e->args.items[i]->type_decl;
        if (comp && comp->index >= 0 && !comp->tick_end) m = mask_or(m, mask_bit(comp->index));
    }
    return m;
}

static void adds_so_far_give(adds_walk *w, const int of, const comp_mask m)
{
    comp_mask *at = of == ADDS_ROW ? &w->may.own : &w->may.any;
    *at = mask_or(*at, m);
}

// What an ask of `of`'s can find
static comp_mask adds_seen(const adds_so_far s, const int of)
{
    return mask_or(mask_or(s.any, s.own), of == ADDS_ROW ? mask_none() : s.rows);
}

// Something a step asks for that was added before it, or by another step to anything but its own row
static void adds_loops_look(adds_walk *w, const int of, const comp_mask asked)
{
    for (int i = 0; i < w->loops.count; i++) {
        adds_loop *loop = &w->loops.items[i];
        if (!loop->rows) continue;
        const bool its = loop->rows == w->row && of == ADDS_ROW;
        if (mask_intersects(asked, loop->top.any) || (!its && mask_intersects(asked, loop->top.rows))) loop->rows->adds_beyond = true;
    }
}

bool changes_entity(const expr *e)
{
    return e->call == CALL_ADD || e->call == CALL_REMOVE || e->call == CALL_DESTROY || e->call == CALL_SNAP || e->call == CALL_PARENT;
}

static void asks_for(adds_walk *w, expr *e, const unsigned bit, decl *comp, const expr *entity)
{
    if (!comp || comp->kind != DECL_COMPONENT || comp->index < 0) return;
    const int of = adds_entity(w, entity);
    if (!mask_has(adds_seen(w->may, of), comp->index)) return;
    if (w->loops_look) {
        adds_loops_look(w, of, mask_bit(comp->index));
        return;
    }
    comp->added_looked = true;
    if (bit != ADDED_NAMED && changes_entity(e)) comp->added_changing = true;
    else if (bit != ADDED_NAMED) comp->added_through = true;
    e->added |= (unsigned char)bit;
    asks_to(w->of, adds_whose(w->of->code, w->row, entity), mask_bit(comp->index));
}

static void adds_mark(adds_walk *w, expr *e)
{
    const expr *entity = e->args.count ? e->args.items[0] : NULL;
    switch (e->call) {
    case CALL_WORLD:
        if (!e->world_previous) asks_for(w, e, ADDED_NAMED, e->type_decl, entity);
        break;
    case CALL_TRANSFORM: { // (What is above and under an entity is in no component. What is above can be any's)
        static const char *const where[] = {"LocalToWorld", "ParentToWorld", "ParentTurn", "ParentFlips", "ParentPoint"};
        for (size_t i = 0; i < sizeof where / sizeof where[0] && !e->row_walk; i++) {
            if (str_eq_c(e->name, where[i])) asks_for(w, e, ADDED_NAMED, e->type_decl, NULL);
        }
        break;
    }
    case CALL_EXISTS: case CALL_SCENE_OF:
        break;
    case CALL_PARENT:
        asks_for(w, e, ADDED_PARENT, e->through_parent, entity);
        entity = e->object;
        break;
    case CALL_ADD: case CALL_REMOVE: case CALL_DESTROY: case CALL_SNAP:
        entity = e->object;
        break;
    default:
        return;
    }
    asks_for(w, e, ADDED_THROUGH, e->through, entity);
}

// A task started with a component: its first step is the run's, and takes it from where the Add waits (as mark_start)
static void adds_mark_start(adds_walk *w, const expr *e)
{
    decl *task = e->method ? runs(e->method) : NULL;
    for (int i = 0; task && task->is_async && i < task->params.count; i++) {
        const param *p = &task->params.items[i];
        if (p->type.kind != TY_COMPONENT || !p->type.decl || p->type.decl->index < 0 || (p->mode != PARAM_READ && p->mode != PARAM_MUT)) continue;
        const comp_mask m = mask_bit(p->type.decl->index);
        if (!mask_intersects(m, adds_seen(w->may, ADDS_ANY))) continue;
        if (w->loops_look) {
            adds_loops_look(w, ADDS_ANY, m);
            continue;
        }
        p->type.decl->added_looked = true;
        asks_to(w->of, ADDS_ANY, m);
        task->made_started = true;
    }
}

static void adds_stmt(adds_walk *w, stmt *s);

// A call of a function: it starts with what the run may have added by now, and leaves what it can add. `e` is NULL for
// one that is handed no entity (an operator)
static void adds_call(adds_walk *w, const expr *e, decl *m)
{
    piece *const to = adds_piece(w->all, m);
    if (!to) return;
    const adds_so_far starts = adds_or(to->starts, w->may);
    uint64_t row = to->starts_row;
    for (int i = 0; mask_any(w->may.rows) && i < m->params.count && i < 64; i++) {
        if (!e || i >= e->args.count || adds_entity(w, e->args.items[i]) != ADDS_ROW) row &= ~((uint64_t)1 << i);
    }
    if (!adds_eq(starts, to->starts) || row != to->starts_row) {
        to->starts = starts;
        to->starts_row = row;
        to->seen = false;
        w->more = true;
    }
    if (w->loops_look) adds_loops_look(w, ADDS_ANY, to->asks);
    adds_so_far_give(w, ADDS_ANY, to->adds);
    for (int i = 0; i < m->params.count && i < 64; i++) {
        const int of = e && i < e->args.count ? adds_entity(w, e->args.items[i]) : ADDS_ANY;
        if (w->loops_look) adds_loops_look(w, of, to->asks_to[i]);
        adds_so_far_give(w, of, to->adds_to[i]);
    }
}

// All a function can add, whosever
static comp_mask piece_adds(const piece *p)
{
    comp_mask m = p->adds;
    for (int i = 0; i < p->code->params.count && i < 64; i++) m = mask_or(m, p->adds_to[i]);
    return m;
}

// A block a call takes. An Edit's is run once, where there's something to edit; a function's when and as often as the
// function says, among what that adds
static void adds_block(adds_walk *w, expr *e)
{
    decl *const of[] = {e->method, runs(e->method)};
    for (size_t i = 0; i < sizeof of / sizeof of[0]; i++) {
        const piece *p = adds_piece(w->all, of[i]);
        if (p) adds_so_far_give(w, ADDS_ANY, piece_adds(p));
    }
    const adds_so_far out = w->out;
    const bool live = w->live;
    for (adds_so_far top = w->may;;) {
        w->may = top;
        w->live = live;
        w->out = (adds_so_far){0};
        adds_stmt(w, e->block);
        w->may = adds_or(top, adds_or(w->may, w->out));
        if (e->call == CALL_WORLD || adds_eq(w->may, top)) break;
        top = w->may;
    }
    w->live = live;
    w->out = out;
}

static void adds_expr(adds_walk *w, expr *e)
{
    if (!e) return;
    adds_expr(w, e->object);
    adds_expr(w, e->callable_receiver);
    adds_expr(w, e->task_source);
    adds_expr(w, e->cond);
    adds_expr(w, e->lhs);
    adds_expr(w, e->rhs);
    for (int i = 0; i < e->written.count; i++) adds_expr(w, e->written.items[i]); // (In the order they're worked out in)
    for (int i = 0; i < e->args.count; i++) adds_expr(w, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) adds_expr(w, e->inits.items[i].value);
    adds_expr(w, e->priority_arg);
    if (e->lambda_body) { // (Run for each of a list, so after itself)
        adds_expr(w, e->lambda_body);
        adds_expr(w, e->lambda_body);
    }
    adds_stmt(w, e->step);
    if (e->kind == E_BLOCK) adds_stmt(w, e->block);
    if (w->marks || w->loops_look) {
        adds_mark(w, e);
        adds_mark_start(w, e);
    }
    if (e->block && e->kind != E_BLOCK) adds_block(w, e);
    if (e->call == CALL_ADD) adds_so_far_give(w, adds_entity(w, e->object), adds_itself(e));
    if (e->method) {
        decl *const other = runs(e->method);
        adds_call(w, e, e->method);
        if (other != e->method) adds_call(w, e, other);
    }
    if (e->made && made_by_of(e)) adds_call(w, NULL, e->type_decl->made_by);
}

static void adds_within_expr(const expr *e, void *with)
{
    adds_walk *w = with;
    adds_so_far_give(w, ADDS_ANY, adds_itself(e));
    const piece *const of[] = {adds_piece(w->all, e->method), adds_piece(w->all, runs(e->method))};
    for (int i = 0; i < 2; i++) if (of[i]) adds_so_far_give(w, ADDS_ANY, piece_adds(of[i]));
}

static void adds_within_stmt(const stmt *s, void *with)
{
    adds_walk *w = with;
    const piece *of = adds_piece(w->all, s->operator_decl);
    if (of) adds_so_far_give(w, ADDS_ANY, piece_adds(of));
}

// A foreach over a query. After it, what its steps gave their rows is something's as any other is
static void adds_rows(adds_walk *w, stmt *s)
{
    const adds_so_far before = w->may;
    const bool live = w->live;
    const stmt *const row = w->row;
    const adds_loop its = {.rows = s};
    vec_push(w->loops, its);
    w->row = s;
    for (adds_so_far top = {.any = adds_all(before)};;) {
        w->may = w->loops.items[w->loops.count - 1].top = top;
        w->live = live;
        adds_stmt(w, s->then_stmt);
        const adds_so_far end = adds_or(w->live ? w->may : (adds_so_far){0}, w->loops.items[w->loops.count - 1].on);
        const adds_so_far next = {.any = mask_or(top.any, end.any), .rows = mask_or(top.rows, mask_or(end.rows, end.own))};
        if (adds_eq(next, top)) break;
        top = next;
    }
    w->loops.count--;
    w->row = row;
    w->live = live;
    w->may = before;
    each_in_stmt(s->then_stmt, &(each_in){adds_within_expr, adds_within_stmt, w});
}

static void adds_loop_of(adds_walk *w, stmt *s)
{
    adds_stmt(w, s->init);
    adds_expr(w, s->value);
    adds_expr(w, s->by);
    adds_expr(w, s->offset);
    if (s->kind == S_FOREACH && s->query) {
        adds_rows(w, s);
        return;
    }
    const bool live = w->live;
    const adds_loop none = {0};
    vec_push(w->loops, none);
    adds_so_far top = w->may, out;
    for (;;) {
        w->may = top;
        w->live = live;
        adds_expr(w, s->cond);
        out = w->may;
        adds_stmt(w, s->then_stmt);
        w->may = adds_or(w->live ? w->may : top, w->loops.items[w->loops.count - 1].on);
        w->live = live;
        adds_stmt(w, s->step);
        const adds_so_far next = adds_or(top, w->may);
        if (adds_eq(next, top)) break;
        top = next;
    }
    w->may = adds_or(out, w->loops.items[w->loops.count - 1].left);
    w->live = live;
    w->loops.count--;
}

// The code goes no further: `w->may` is of code nothing gets to from here
static void adds_leave(adds_walk *w)
{
    w->out = adds_or(w->out, w->may);
    w->live = false;
    w->may = (adds_so_far){0};
}

static void adds_stmt(adds_walk *w, stmt *s)
{
    if (!s) return;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) adds_stmt(w, s->stmts.items[i]);
        return;
    case S_IF: {
        adds_expr(w, s->cond);
        const adds_so_far before = w->may;
        const bool live = w->live;
        adds_stmt(w, s->then_stmt);
        const adds_so_far then = w->may;
        const bool goes_on = w->live;
        w->may = before;
        w->live = live;
        adds_stmt(w, s->else_stmt);
        if (goes_on) w->may = adds_or(w->may, then);
        w->live = w->live || goes_on;
        return;
    }
    case S_SWITCH: { // (A `break` leaves it, and a `continue` the loop around it)
        adds_expr(w, s->cond);
        const adds_so_far before = w->may;
        const bool live = w->live;
        adds_so_far after = before;
        for (int i = 0; i < s->cases.count; i++) {
            switch_case *c = &s->cases.items[i];
            const adds_loop none = {0};
            vec_push(w->loops, none);
            w->may = before;
            w->live = live;
            for (int k = 0; k < c->labels.count; k++) adds_expr(w, c->labels.items[k]);
            for (int k = 0; k < c->body.count; k++) adds_stmt(w, c->body.items[k]);
            const adds_loop ended = w->loops.items[--w->loops.count];
            after = adds_or(after, adds_or(w->may, ended.left));
            if (w->loops.count) w->loops.items[w->loops.count - 1].on = adds_or(w->loops.items[w->loops.count - 1].on, ended.on);
        }
        w->may = after;
        w->live = live;
        return;
    }
    case S_BREAK: case S_CONTINUE:
        if (w->loops.count) {
            adds_loop *loop = &w->loops.items[w->loops.count - 1];
            if (s->kind == S_BREAK) loop->left = adds_or(loop->left, w->may);
            else loop->on = adds_or(loop->on, w->may);
        }
        adds_leave(w);
        return;
    case S_RETURN: case S_FAIL:
        adds_expr(w, s->value);
        adds_leave(w);
        return;
    case S_VAR: case S_EXPR: case S_ASSIGN:
        adds_expr(w, s->target);
        adds_expr(w, s->value);
        adds_expr(w, s->property_set);
        if (s->operator_decl) adds_call(w, NULL, s->operator_decl);
        // A wait that is sure to be one: what goes on is a run of a later tick, with a queue of its own
        if (s->kind == S_EXPR && s->value->kind == E_AWAIT && s->value->task_waits) w->may = (adds_so_far){0};
        return;
    case S_WHILE: case S_FOR: case S_FOREACH: case S_PARALLEL:
        adds_loop_of(w, s);
        return;
    }
}

static void adds_go_through(pieces *all, const bool marks, const bool loops_look)
{
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < all->room; i++) {
            piece *p = all->at[i];
            if (!p || p->seen || (!mask_any(piece_adds(p)) && !mask_any(adds_all(p->starts)))) continue;
            p->seen = true;
            adds_walk w = {.all = all, .of = p, .may = p->starts, .live = true, .marks = marks, .loops_look = loops_look};
            adds_stmt(&w, p->code->body);
            more = more || w.more;
        }
    }
    for (int i = 0; i < all->room; i++) if (all->at[i]) all->at[i]->seen = false;
}

// What a piece of code adds itself, and to which of its parameters
static void adds_expr_of(const expr *e, void *with)
{
    piece *p = with;
    if (e->call == CALL_ADD) adds_to(p, adds_whose(p->code, NULL, e->object), adds_itself(e));
    if (e->method) vec_push(p->sites, e);
}

// ...and in what it calls: `asks` for what that asks for instead
typedef struct adds_reach {
    pieces *all;
    bool asks, more;
} adds_reach;

static void adds_reach_of(adds_reach *r, piece *p, const expr *e, decl *m)
{
    const piece *to = adds_piece(r->all, m);
    if (!to) return;
    void (*const give)(piece *, int, comp_mask) = r->asks ? asks_to : adds_to;
    const comp_mask *each = r->asks ? to->asks_to : to->adds_to;
    const comp_mask whole = r->asks ? to->asks : to->adds;
    for (int i = -1; i < m->params.count && i < 64; i++) {
        const comp_mask m_of = i < 0 ? whole : each[i];
        if (!mask_any(m_of)) continue;
        const int of = i >= 0 && e && i < e->args.count ? adds_whose(p->code, NULL, e->args.items[i]) : ADDS_ANY;
        const comp_mask had = of >= 0 ? (r->asks ? p->asks_to : p->adds_to)[of] : r->asks ? p->asks : p->adds;
        if (mask_subset(m_of, had)) continue;
        give(p, of, m_of);
        r->more = true;
    }
}

static void adds_reach_all(pieces *all, const bool asks)
{
    adds_reach r = {.all = all, .asks = asks, .more = true};
    while (r.more) {
        r.more = false;
        for (int i = 0; i < all->room; i++) {
            piece *p = all->at[i];
            for (int k = 0; p && k < p->sites.count; k++) {
                const expr *e = p->sites.items[k];
                adds_reach_of(&r, p, e, e->method);
                if (runs(e->method) != e->method) adds_reach_of(&r, p, e, runs(e->method));
            }
            // (An operator's, which a statement names)
            for (int k = 0; p && k < p->calls.count; k++) {
                if (p->calls.items[k]->code->is_operator) adds_reach_of(&r, p, NULL, p->calls.items[k]->code);
            }
        }
    }
}

// A run that can ask for what it has added says where it starts, as one that asks for what it has spawned does
static void adds_run(program *prog, pieces *all, decl *code)
{
    if (!code->body) return;
    flow f = {0};
    const int number = ++all->runs;
    piece *own = piece_of(all, code);
    const comp_mask adds = piece_adds(own);
    if (!mask_any(adds)) return;
    own->run = number;
    vec_push(f.reach, own);
    (void)reach_all(&f, number);
    bool asks = false;
    for (int i = 0; i < f.reach.count && !asks; i++) asks = mask_intersects(f.reach.items[i]->asks_itself, adds);
    if (!asks) return;
    code->made_run = prog->sees_added = true;
    for (int i = 0; i < f.reach.count; i++) {
        piece *p = f.reach.items[i];
        p->code->made_in = true;
        if (mask_intersects(p->asks_itself, adds)) p->code->sees_added = true;
    }
    for (bool more = true; more;) { // Whoever calls code that looks does too
        more = false;
        for (int i = 0; i < f.reach.count; i++) {
            const piece *p = f.reach.items[i];
            for (int k = 0; k < p->calls.count && !p->code->sees_added; k++) {
                if (p->calls.items[k]->code->sees_added) p->code->sees_added = more = true;
            }
        }
    }
}

static void find_added(program *prog, pieces *all)
{
    bool any = false;
    for (int i = 0; i < all->room; i++) {
        piece *p = all->at[i];
        if (!p) continue;
        const size_t size = sizeof(comp_mask) * (size_t)(p->code->params.count + 1);
        p->adds_to = arena_alloc(size);
        p->asks_to = arena_alloc(size);
        memset(p->adds_to, 0, size);
        memset(p->asks_to, 0, size);
        p->starts_row = UINT64_MAX;
        each_in_stmt(p->code->body, &(each_in){adds_expr_of, nothing, p});
        any = any || mask_any(piece_adds(p));
    }
    if (!any) return;
    adds_reach_all(all, false);
    adds_go_through(all, false, false);
    adds_go_through(all, true, false);
    for (int i = 0; i < all->room; i++) {
        piece *p = all->at[i];
        if (!p) continue;
        p->asks_itself = p->asks;
        for (int k = 0; k < p->code->params.count && k < 64; k++) p->asks_itself = mask_or(p->asks_itself, p->asks_to[k]);
    }
    adds_reach_all(all, true);
    adds_go_through(all, false, true);
    each_run(prog, all, adds_run);
}
