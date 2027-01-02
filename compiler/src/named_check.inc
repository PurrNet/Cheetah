// The code changes what a call gave, or one of two that a line picks. In a language with objects that's an object something
// else has too, and the line changes it there: it gets a name of its own first, which is a name for that object.
//
//     (first ? mine : more)[2] = 50;    mut var purr_given = first ? mine : more; purr_given[2] = 50;
//     int at = Mine().Pop();            mut var purr_given = Mine(); int purr_gave = purr_given.Pop(); at = purr_gave;

// `default` where an object goes that a place can have none of: no object, `Put(default)`
static bool is_no_object(const expr *e) { return e->kind == E_DEFAULT && e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->kind_field; }

// Whether the code makes it there, `[1, 2]`, `Row { hp = 1 }`, `rows.Copy()`: nothing else has it, whatever it is
static bool is_made_here(const expr *e)
{
    return e->kind == E_LIST || e->kind == E_LITERAL || e->copied;
}

// ...or is one of several that are, `first ? [1, 2] : [3]`
static bool is_picked_here(const expr *e)
{
    if (e->kind == E_CONDITIONAL || e->kind == E_COALESCE) return is_picked_here(e->lhs) && is_picked_here(e->rhs);
    if (e->kind != E_SWITCH) return is_made_here(e);
    for (int i = 0; i < e->args.count; i++) if (!is_picked_here(e->args.items[i])) return false;
    return true;
}

// What `place` starts at, where that is a call, a pick or something made there, or NULL
static expr *given_root(expr *place)
{
    while (place && !place->copied && (place->kind == E_MEMBER || place->kind == E_INDEX)) place = place->object;
    if (!place) return NULL;
    const bool gives = is_made_here(place) || is_no_object(place) || place->kind == E_CONDITIONAL || place->kind == E_SWITCH || place->kind == E_COALESCE || ((place->kind == E_CALL || place->kind == E_METHOD) && place->method)
                    || (place->kind == E_BLOCK && place->own_lines);
    return gives ? place : NULL;
}

// Whether what the code writes at `target` is in such an object, which is noted for the two below
static bool names_given(const checker *c, expr *target)
{
    expr *const root = given_root(target);
    if (!root || c->parallel || !in_objects(c)) return false;
    const bool object = is_picked_here(root) || is_kept(root->type);
    return root->given_named = object;
}

static expr *to_name(expr *place)
{
    expr *const root = given_root(place);
    return root && root->given_named ? root : NULL;
}

// The checked `root` in a local, declared now, and its name where it was
static void name_root(checker *c, stmts_of *all, expr *root, const str name)
{
    root->given_named = false;
    element_first(c, all, root, name);
    check_stmt(c, all->items[all->count - 1]);
    check_expr_any(c, root);
}

// `Mine()[2] = 50;`, checked
static void name_target(checker *c, stmt *s)
{
    expr *const root = to_name(s->target);
    if (!root) return;
    stmts_of all = {0};
    stmt *const set = NEW(stmt);
    push_scope(c);
    name_root(c, &all, root, element_named("given", ++c->list_blocks, 0));
    c->list_blocks--;
    pop_scope(c);
    *set = *s;
    vec_push(all, set);
    *s = *lb_block(set->at, &all);
    take_outs(all.items, all.count, s);
}

// The checked call or step `e`, which changes such an object: what it's called on, or what it's handed. What the line works
// out before that is worked out before it
static type name_operands(checker *c, expr *e, const type gives)
{
    VEC(expr *) operands = {0};
    if (e->kind == E_STEP) vec_push(operands, e->lhs);
    if (e->kind == E_METHOD && e->object) vec_push(operands, e->object);
    for (int i = 0; e->kind != E_STEP && i < e->args.count; i++) vec_push(operands, e->args.items[i < e->arg_order.count ? e->arg_order.items[i] : i]);
    int count = 0;
    for (int i = 0; i < operands.count; i++) if (operands.items[i] && to_name(operands.items[i])) count = i + 1;
    if (!count || gives.kind == TY_ERROR) return gives;
    const loc at = e->at, end = e->end;
    const int depth = ++c->list_blocks, errors = diag_error_count();
    int number = 0;
    stmts_of all = {0};
    push_scope(c);
    expr *const call = NEW(expr);
    *call = *e;
    moved_expr(c, e, call);
    for (int i = 0; i < count; i++) {
        expr *const one = operands.items[i];
        if (!one) continue;
        expr *const root = to_name(one);
        if (root) name_root(c, &all, root, element_named("given", depth, number++));
        else if (element_runs(one) && !one->lambda && !one->is_out && one->type.kind != TY_WORLD && one->type.kind != TY_QUERY && one->type.kind != TY_INPUT && one->type.kind != TY_ACTION)
            name_root(c, &all, one, element_named("of", depth, number++));
    }
    call->type = gives;
    call->prechecked = true;
    const str gave = element_named("gave", depth, number);
    stmt *const line = gives.kind == TY_VOID ? lb_stmt(S_EXPR, at) : lb_local(at, gave, gives, call);
    line->value = call;
    check_stmt(c, line);
    vec_push(all, line);
    expr *const result = gives.kind == TY_VOID ? lb_int(at, 0) : lb_name(at, gave);
    check_expr_any(c, result);
    pop_scope(c);
    c->list_blocks--;
    *e = *lb_expr(E_BLOCK, at);
    e->end = end;
    e->block = lb_block(at, &all);
    take_outs(all.items, all.count, e->block);
    e->lhs = result;
    e->around = e->prechecked = true;
    return e->type = diag_error_count() == errors ? gives : T_ERR;
}
