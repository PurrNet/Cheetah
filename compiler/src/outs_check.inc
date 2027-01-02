// An `out` argument whose variable and parameter have the same type but for what's kept as an object (objects_check.inc):
// a package's OverlapParts makes a plain list, for a list the match has in two places. The call makes one of its own, and
// the variable gets that after it:
//
//     int purr_gave = physics.OverlapParts(shape, at, out var purr_made); found = purr_made;

// Whether the checked call `e` has such an argument
static bool keeps_outs(const expr *e)
{
    for (int i = 0; e->kind != E_BLOCK && i < e->args.count; i++) if (e->args.items[i] && e->args.items[i]->out_other.kind) return true;
    return false;
}

// The checked call `e`, as those lines
static type keep_outs(checker *c, expr *e)
{
    const loc at = e->at, end = e->end;
    const int errors = diag_error_count();
    const type gives = e->type;
    stmts_of all = {0}, back = {0}, closed = {0};
    expr *call = NEW(expr), *const whole = lb_expr(E_BLOCK, at);
    *call = *e;
    moved_expr(c, e, call);
    c->list_blocks++;
    push_scope(c);
    for (int i = 0; i < call->args.count; i++) {
        expr *arg = call->args.items[i];
        if (!arg->out_other.kind) continue;
        const type made = arg->out_other;
        arg->out_other = (type){0};
        sb name = {0};
        sb_printf(&name, "purr_made_%d_%d", at.line, arg->at.col);
        expr *own = lb_name(arg->at, (str){name.data, (int)name.len});
        stmt *local = lb_local(arg->at, own->name, made, NULL);
        local->out_decl = true;
        local->out_arg = own;
        own->is_out = own->prechecked = true;
        own->out_at = arg->out_at;
        own->out_local = own->local = local;
        own->bind = BIND_LOCAL;
        own->type = made;
        vec_push(c->locals, local);
        if (arg->out_local) vec_push(whole->args, arg); // The game's own is declared before the statement still (declare_outs)
        expr *target = arg->out_local ? lb_name(arg->at, arg->out_local->name) : element_again(arg);
        target->is_out = false;
        target->out_local = NULL;
        expr *value = lb_name(arg->at, own->name);
        value->taken = !same_type(made, arg->type); // (One of the same type is a second name of what the call gave: objects_copied.inc)
        if (!arg->out_local || !arg->out_local->discard) vec_push(back, lb_set(at, target, value));
        if (arg->out_local && !arg->out_local->is_mut) { // (Purr's `out var x` is only read, but by this)
            arg->out_local->is_mut = true;
            vec_push(closed, arg->out_local);
        }
        call->args.items[i] = own;
    }
    call->prechecked = true;
    sb gave = {0};
    sb_printf(&gave, "purr_gave_%d_%d", at.line, at.col);
    stmt *line = gives.kind == TY_VOID ? lb_stmt(S_EXPR, at) : lb_local(at, (str){gave.data, (int)gave.len}, gives, call);
    line->value = call;
    check_stmt(c, line);
    vec_push(all, line);
    for (int i = 0; i < back.count; i++) {
        check_stmt(c, back.items[i]);
        vec_push(all, back.items[i]);
    }
    for (int i = 0; i < closed.count; i++) closed.items[i]->is_mut = false;
    whole->lhs = gives.kind == TY_VOID ? lb_int(at, 0) : lb_name(at, line->name);
    check_expr_any(c, whole->lhs);
    pop_scope(c);
    c->list_blocks--;
    *e = *whole;
    e->end = end;
    e->block = lb_block(at, &all);
    for (int i = 0; i < call->args.count; i++) { // (Those of the calls in its arguments: the code after the line names them)
        if (!str_starts_with_c(call->args.items[i]->name, "purr_made_")) given_take_outs(call->args.items[i], e->block);
    }
    given_take_outs(call->object, e->block);
    e->prechecked = e->keeps_outs = true;
    return e->type = diag_error_count() == errors ? gives : T_ERR;
}
