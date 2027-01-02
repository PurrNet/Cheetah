// A call that changes a list's element, a map's value or an array's element, which it may move (goes_around): the element is
// handed over as a copy, and put back.

static expr *given_copy(const expr *e);

// Whether the operand `e` of a call is such an element (`around` of a block says that it's a call's own, which is checked)
static bool is_put_back(const expr *e) { return e->around && e->kind != E_BLOCK; }

// Whether working `e` out does something, or says something else after a call
static bool element_runs(const expr *e)
{
    if (!e) return false;
    if (e->lambda || e->block || e->method || e->property) return true;
    switch (e->kind) {
    case E_CALL: case E_METHOD: case E_AWAIT: case E_STEP: case E_BLOCK: case E_TRY: case E_DEFAULTED: return true;
    default: break;
    }
    for (int i = 0; i < e->args.count; i++) if (element_runs(e->args.items[i])) return true;
    for (int i = 0; i < e->inits.count; i++) if (element_runs(e->inits.items[i].value)) return true;
    return element_runs(e->object) || element_runs(e->lhs) || element_runs(e->rhs) || element_runs(e->cond);
}

static str element_named(const char *what, const int depth, const int number)
{
    sb text = {0};
    sb_printf(&text, "purr_%s%d_%d", what, depth, number);
    return (str){text.data, (int)text.len};
}

// The checked expression `e` kept in a local before the call, and the name for it in its place
static void element_first(checker *c, stmts_of *all, expr *e, const str name)
{
    expr *held = NEW(expr);
    *held = *e;
    moved_expr(c, e, held);
    held->prechecked = true;
    vec_push(*all, lb_local(e->at, name, e->type, held));
    *e = *lb_name(e->at, name);
}

// A checked place, to check again: without the step into what an object in the store has, which checking puts there
static expr *element_again(const expr *place)
{
    expr *same = given_copy(place);
    for (expr *e = same; e; e = e->object, place = place->object) {
        e->around = e->prechecked = false;
        if (place->object && place->object->kind == E_MEMBER && is_box(place->object->object->type)) {
            e->object = e->object->object;
            place = place->object;
        }
    }
    return same;
}

// `rows[Next()].Take(x)`, whose Take may move the rows, and `Give(c, rows[i])`, which has all of `c`: the element is a copy to
// the function, which is put back where it was once the call is done. What the line works out first is worked out first, in
// its order:
//
//     int purr_at = Next(); mut Row purr_held = rows[purr_at]; purr_held.Take(x); rows[purr_at] = purr_held;
static type call_around(checker *c, expr *e, const type gives)
{
    typedef struct operand_of {
        expr *e;
        const param *p; // NULL for what a method is called on
    } operand_of;
    VEC(operand_of) operands = {0};
    if (gives.kind == TY_ERROR || !e->method || (e->kind == E_METHOD && !e->object)) return gives;
    bool any = false, runs = false;
    if (e->kind == E_METHOD && e->method->owner) vec_push(operands, ((operand_of){e->object, NULL}));
    for (int i = 0; i < e->args.count && i < e->method->params.count; i++) {
        const int k = i < e->arg_order.count ? e->arg_order.items[i] : i;
        vec_push(operands, ((operand_of){e->args.items[k], &e->method->params.items[k]}));
    }
    for (int i = 0; i < operands.count; i++) {
        any |= is_put_back(operands.items[i].e);
        runs |= element_runs(operands.items[i].e);
    }
    if (!any) return gives;
    const loc at = e->at, end = e->end;
    const int depth = ++c->list_blocks;
    const int errors = diag_error_count();
    int number = 0;
    push_scope(c);
    expr *call = NEW(expr);
    *call = *e;
    moved_expr(c, e, call);
    stmts_of all = {0}, back = {0};
    for (int i = 0; i < operands.count; i++) {
        const operand_of *one = &operands.items[i];
        const bool changed = one->p ? one->p->mode == PARAM_MUT : e->method->is_mut_method;
        if (is_put_back(one->e)) {
            VEC(expr *) at_index = {0};
            for (expr *in = one->e; in->kind == E_MEMBER || in->kind == E_INDEX; in = in->object) if (in->kind == E_INDEX) vec_push(at_index, in->lhs);
            for (int k = at_index.count - 1; k >= 0; k--) {
                expr *index = at_index.items[k];
                if (index->kind != E_INT) element_first(c, &all, index, element_named("at", depth, number++));
            }
        } else if (runs && !changed && !(one->p && one->p->is_out) && !one->e->lambda && one->e->type.kind != TY_WORLD
                   && one->e->type.kind != TY_QUERY && one->e->type.kind != TY_INPUT && one->e->type.kind != TY_ACTION) {
            element_first(c, &all, one->e, element_named("of", depth, number++));
        }
    }
    for (int i = 0; i < operands.count; i++) {
        expr *one = operands.items[i].e;
        if (!is_put_back(one)) continue;
        const str name = element_named("held", depth, number++);
        expr *value = lb_name(at, name);
        value->taken = true;
        vec_push(back, lb_set(at, element_again(one), value));
        vec_push(all, lb_local(at, name, one->type, element_again(one)));
        *one = *lb_name(one->at, name);
    }
    for (int i = 0; i < all.count; i++) check_stmt(c, all.items[i]);
    for (int i = 0; i < operands.count; i++) {
        const operand_of *one = &operands.items[i];
        if (one->e->kind != E_NAME || !str_starts_with_c(one->e->name, "purr_")) continue;
        check_expr_any(c, one->e);
        if (one->p ? one->p->mode == PARAM_MUT : e->method->is_mut_method) check_writable(c, one->e, e->method, one->p);
    }
    call->type = gives;
    call->prechecked = true;
    const str gave = element_named("gave", depth, number);
    stmt *line = gives.kind == TY_VOID ? lb_stmt(S_EXPR, at) : lb_local(at, gave, gives, call);
    line->value = call;
    vec_push(all, line);
    check_stmt(c, line);
    for (int i = 0; i < back.count; i++) {
        check_stmt(c, back.items[i]);
        vec_push(all, back.items[i]);
    }
    expr *result = gives.kind == TY_VOID ? lb_int(at, 0) : lb_name(at, gave);
    check_expr_any(c, result);
    pop_scope(c);
    c->list_blocks--;
    *e = *lb_expr(E_BLOCK, at);
    e->end = end;
    e->block = lb_block(at, &all);
    for (int i = 0; i < all.count; i++) given_take_outs(all.items[i]->value, e->block); // (The code after the line names them)
    e->lhs = result;
    e->around = true;
    e->prechecked = true;
    return e->type = diag_error_count() == errors ? gives : T_ERR;
}
