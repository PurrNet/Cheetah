// Post-check analysis for `shared struct` declarations: assigns store indices
// and records which shared stores each system, handler, function, or method
// reads, writes fields of, allocates in, or retains/releases references to.

static comp_mask shared_type_mask_in(const type t, const int depth)
{
    if (depth > 32) return mask_none();
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) {
        return t.decl->shared_index >= 0 ? mask_bit(t.decl->shared_index) : mask_none();
    }
    if (t.kind == TY_LIST || t.kind == TY_ARRAY || t.kind == TY_SET || t.kind == TY_OPTIONAL) {
        return t.decl && t.decl->fields.count > 0 ? shared_type_mask_in(t.decl->fields.items[0].type, depth + 1) : mask_none();
    }
    if (t.kind == TY_MAP && t.decl && t.decl->fields.count >= 2) {
        return mask_or(shared_type_mask_in(t.decl->fields.items[0].type, depth + 1),
                       shared_type_mask_in(t.decl->fields.items[1].type, depth + 1));
    }
    if (t.kind == TY_FAILABLE && t.decl) {
        comp_mask m = mask_none();
        for (int i = 0; i < t.decl->fields.count; i++) {
            m = mask_or(m, shared_type_mask_in(t.decl->fields.items[i].type, depth + 1));
        }
        return m;
    }
    if (t.kind == TY_STRUCT || t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT) {
        comp_mask m = mask_none();
        if (!t.decl) return m;
        for (int i = 0; i < t.decl->fields.count; i++) {
            m = mask_or(m, shared_type_mask_in(t.decl->fields.items[i].type, depth + 1));
        }
        return m;
    }
    return mask_none();
}

static comp_mask shared_decl_fields_mask(const decl *d)
{
    comp_mask m = mask_none();
    if (!d) return m;
    for (int i = 0; i < d->fields.count; i++) {
        m = mask_or(m, shared_type_mask_in(d->fields.items[i].type, 0));
    }
    return m;
}

// Walks from `e` up through E_MEMBER/E_INDEX to see if it traverses a shared struct field.
// Returns the outermost (closest to target) shared struct decl whose field is accessed, or NULL.
static const decl *shared_member_owner(const decl *fn, const expr *e)
{
    for (; e && (e->kind == E_MEMBER || e->kind == E_INDEX); e = e->object) {
        if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
            && e->object->type.decl && e->object->type.decl->is_shared) {
            return e->object->type.decl;
        }
    }
    if (e && e->kind == E_NAME && e->bind == BIND_FIELD && fn && fn->owner && fn->owner->is_shared) {
        return fn->owner;
    }
    return NULL;
}

// Whether an lvalue expression modifies world-owned storage (a mut component/singleton,
// a shared struct's field, or a container inside one), as opposed to a local scratch variable.
static bool is_world_stored_place(const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) {
        if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
            && e->object->type.decl && e->object->type.decl->is_shared) {
            return true;
        }
        e = e->object;
    }
    if (!e) return false;
    if (e->kind == E_NAME && e->bind == BIND_PARAM && e->param) {
        const type pt = e->param->type;
        if (pt.kind == TY_COMPONENT || pt.kind == TY_SINGLETON) return true;
        if (e->param->mode == PARAM_MUT || e->param->is_out) return true;
    }
    if (e->kind == E_NAME && e->bind == BIND_FIELD) return true;
    return false;
}

static void shared_add_match_heap(decl *fn)
{
    fn->writes_text = true;
    for (int i = 0; i < fn->heap_owners.count; i++) {
        if (fn->heap_owners.items[i] == NULL) return;
    }
    vec_push(fn->heap_owners, NULL);
}

// `fn` reads objects of the type `d`
static void shared_note_reads(decl *fn, const decl *d)
{
    if (d && d->is_shared && d->shared_index >= 0) fn->shared_reads = mask_or(fn->shared_reads, mask_bit(d->shared_index));
}

// `fn` hands a place to code that changes it: where that is an object's text or list, the match's heap is written
static void shared_hands_out(decl *fn, const expr *place)
{
    if (place->kind == E_THIS || !is_world_stored_place(place)) return;
    if (type_in_heap(place->type, 0) && shared_member_owner(fn, place)) shared_add_match_heap(fn);
    fn->shared_rcs = mask_or(fn->shared_rcs, shared_type_mask_in(place->type, 0));
}

static void shared_walk_stmt(decl *fn, const stmt *s);

static void shared_walk_expr(decl *fn, const expr *e, const bool write_target, const bool compound)
{
    if (!e) return;
    switch (e->kind) {
    case E_NAME:
        if (e->bind == BIND_FIELD && fn->owner && fn->owner->is_shared && fn->owner->shared_index >= 0) {
            const int idx = fn->owner->shared_index;
            if (write_target) {
                fn->shared_writes = mask_or(fn->shared_writes, mask_bit(idx));
                if (compound) fn->shared_reads = mask_or(fn->shared_reads, mask_bit(idx));
            } else {
                fn->shared_reads = mask_or(fn->shared_reads, mask_bit(idx));
            }
        }
        break;
    case E_LITERAL:
        if (e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->is_shared && e->type.decl->shared_index >= 0) {
            fn->shared_allocs = mask_or(fn->shared_allocs, mask_bit(e->type.decl->shared_index));
            fn->shared_rcs = mask_or(fn->shared_rcs, shared_decl_fields_mask(e->type.decl));
            if (decl_holds_text(e->type.decl)) shared_add_match_heap(fn);
        }
        for (int i = 0; i < e->inits.count; i++) shared_walk_expr(fn, e->inits.items[i].value, false, false);
        if (e->of_value && !e->type.decl->is_shared) shared_note_reads(fn, e->inits.items[0].value->type.decl); // The plain value of an object
        break;
    case E_MEMBER:
        if (e->object && e->object->type.kind == TY_STRUCT && e->object->type.decl && e->object->type.decl->is_shared) {
            const int idx = e->object->type.decl->shared_index;
            if (idx >= 0) {
                if (write_target) {
                    fn->shared_writes = mask_or(fn->shared_writes, mask_bit(idx));
                    if (compound) fn->shared_reads = mask_or(fn->shared_reads, mask_bit(idx));
                } else {
                    fn->shared_reads = mask_or(fn->shared_reads, mask_bit(idx));
                }
            }
            // The object handle expression itself is always read, never written.
            shared_walk_expr(fn, e->object, false, false);
        } else {
            shared_walk_expr(fn, e->object, write_target, compound);
        }
        break;
    case E_INDEX:
        shared_walk_expr(fn, e->object, write_target, compound);
        for (int i = 0; i < e->args.count; i++) shared_walk_expr(fn, e->args.items[i], false, false);
        if (e->lhs) shared_walk_expr(fn, e->lhs, false, false);
        if (e->rhs) shared_walk_expr(fn, e->rhs, false, false);
        break;
    case E_BINARY:
        shared_walk_expr(fn, e->lhs, false, false);
        shared_walk_expr(fn, e->rhs, false, false);
        break;
    case E_UNARY:
        shared_walk_expr(fn, e->lhs, false, false);
        break;
    case E_CONDITIONAL:
        shared_walk_expr(fn, e->cond, false, false);
        shared_walk_expr(fn, e->lhs, false, false);
        shared_walk_expr(fn, e->rhs, false, false);
        break;
    case E_LIST:
        for (int i = 0; i < e->args.count; i++) shared_walk_expr(fn, e->args.items[i], false, false);
        break;
    case E_CALL:
    case E_METHOD: {
        const bool is_mut_container = e->kind == E_METHOD && e->object
            && (e->object->type.kind == TY_LIST || e->object->type.kind == TY_MAP || e->object->type.kind == TY_SET)
            && (str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert") || str_eq_c(e->name, "RemoveAt")
                || str_eq_c(e->name, "Remove") || str_eq_c(e->name, "Clear") || str_eq_c(e->name, "Resize"));
        if (is_mut_container && is_world_stored_place(e->object)) {
            fn->shared_rcs = mask_or(fn->shared_rcs, shared_type_mask_in(e->object->type, 0));
            const decl *owner = shared_member_owner(fn, e->object);
            if (owner && owner->shared_index >= 0) {
                fn->shared_writes = mask_or(fn->shared_writes, mask_bit(owner->shared_index));
                fn->shared_reads = mask_or(fn->shared_reads, mask_bit(owner->shared_index));
                shared_add_match_heap(fn);
            }
        }
        // Spawn/Add/Send/world.Set/world.Edit of components/events holding shared structs retain/release immediately.
        if (e->call == CALL_SPAWN || e->call == CALL_ADD || (e->kind == E_CALL && (str_eq_c(e->name, "Spawn") || str_eq_c(e->name, "Add")))) {
            for (int i = 0; i < e->args.count; i++) {
                fn->shared_rcs = mask_or(fn->shared_rcs, shared_type_mask_in(e->args.items[i]->type, 0));
                if (e->args.items[i]->type_decl) {
                    fn->shared_rcs = mask_or(fn->shared_rcs, shared_decl_fields_mask(e->args.items[i]->type_decl));
                }
            }
        }
        if (e->call == CALL_SEND && e->type_decl) {
            fn->shared_rcs = mask_or(fn->shared_rcs, shared_decl_fields_mask(e->type_decl));
        }
        if (e->call == CALL_WORLD && e->type_decl
            && (str_eq_c(e->name, "Set") || str_eq_c(e->name, "Edit") || str_eq_c(e->name, "TryGet"))) {
            fn->shared_rcs = mask_or(fn->shared_rcs, shared_decl_fields_mask(e->type_decl));
        }
        if (e->object) {
            const bool mut_recv = e->method && e->method->is_mut_method;
            if (mut_recv) shared_hands_out(fn, e->object);
            shared_walk_expr(fn, e->object, mut_recv, mut_recv);
        }
        for (int i = 0; i < e->args.count; i++) {
            const bool is_mut_arg = e->method && i < e->method->params.count
                && (e->method->params.items[i].mode == PARAM_MUT || e->method->params.items[i].is_out);
            if (is_mut_arg) shared_hands_out(fn, e->args.items[i]);
            shared_walk_expr(fn, e->args.items[i], is_mut_arg, is_mut_arg);
        }
        if (e->block) shared_walk_stmt(fn, e->block);
        break;
    }
    case E_INTERP:
    case E_IS:
    case E_TRY:
    case E_COALESCE:
    case E_DEFAULTED:
    case E_AWAIT:
    case E_SWITCH:
        shared_walk_expr(fn, e->lhs, false, false);
        shared_walk_expr(fn, e->rhs, false, false);
        shared_walk_expr(fn, e->object, false, false);
        for (int i = 0; i < e->args.count; i++) shared_walk_expr(fn, e->args.items[i], false, false);
        for (int i = 0; i < e->inits.count; i++) shared_walk_expr(fn, e->inits.items[i].value, false, false);
        break;
    default:
        break;
    }
}

static void shared_walk_stmt(decl *fn, const stmt *s)
{
    if (!s) return;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) shared_walk_stmt(fn, s->stmts.items[i]);
        break;
    case S_VAR:
        if (s->type.kind != TY_VOID) fn->shared_locals = mask_or(fn->shared_locals, shared_type_mask_in(s->type, 0));
        shared_walk_expr(fn, s->value, false, false);
        break;
    case S_ASSIGN: {
        const bool compound = s->op != T_ASSIGN;
        shared_walk_expr(fn, s->target, true, compound);
        shared_walk_expr(fn, s->value, false, false);
        const decl *owner = shared_member_owner(fn, s->target);
        if (owner && owner->shared_index >= 0) {
            fn->shared_writes = mask_or(fn->shared_writes, mask_bit(owner->shared_index));
            if (compound) fn->shared_reads = mask_or(fn->shared_reads, mask_bit(owner->shared_index));
            if (type_in_heap(s->target->type, 0) || decl_holds_text(owner)) shared_add_match_heap(fn);
        }
        if (is_world_stored_place(s->target)) {
            fn->shared_rcs = mask_or(fn->shared_rcs, shared_type_mask_in(s->target->type, 0));
            if (s->target->type.kind == TY_STRUCT && s->target->type.decl && s->target->type.decl->is_shared
                && decl_holds_text(s->target->type.decl)) {
                shared_add_match_heap(fn);
            }
        }
        break;
    }
    case S_EXPR:
    case S_RETURN:
    case S_FAIL:
        shared_walk_expr(fn, s->value, false, false);
        break;
    case S_IF:
        shared_walk_expr(fn, s->cond, false, false);
        shared_walk_stmt(fn, s->then_stmt);
        shared_walk_stmt(fn, s->else_stmt);
        break;
    case S_WHILE:
        shared_walk_expr(fn, s->cond, false, false);
        shared_walk_stmt(fn, s->then_stmt);
        break;
    case S_FOR:
        shared_walk_stmt(fn, s->init);
        shared_walk_expr(fn, s->cond, false, false);
        shared_walk_stmt(fn, s->step);
        shared_walk_stmt(fn, s->then_stmt);
        break;
    case S_FOREACH:
    case S_PARALLEL:
        if (s->type.kind != TY_VOID) fn->shared_locals = mask_or(fn->shared_locals, shared_type_mask_in(s->type, 0));
        shared_walk_expr(fn, s->value, false, false);
        shared_walk_stmt(fn, s->then_stmt);
        break;
    case S_SWITCH:
        shared_walk_expr(fn, s->value, false, false);
        for (int i = 0; i < s->cases.count; i++) {
            for (int k = 0; k < s->cases.items[i].body.count; k++) {
                shared_walk_stmt(fn, s->cases.items[i].body.items[k]);
            }
        }
        break;
    default:
        break;
    }
}

static bool shared_propagate_stmt(decl *fn, const stmt *s);

static bool shared_propagate_expr(decl *fn, const expr *e)
{
    if (!e) return false;
    bool changed = false;
    if ((e->kind == E_CALL || e->kind == E_METHOD) && e->method) {
        const decl *cal = e->method;
        const comp_mask r = mask_or(fn->shared_reads, cal->shared_reads);
        const comp_mask w = mask_or(fn->shared_writes, cal->shared_writes);
        const comp_mask a = mask_or(fn->shared_allocs, cal->shared_allocs);
        const comp_mask c = mask_or(fn->shared_rcs, cal->shared_rcs);
        if (!mask_eq(r, fn->shared_reads)) { fn->shared_reads = r; changed = true; }
        if (!mask_eq(w, fn->shared_writes)) { fn->shared_writes = w; changed = true; }
        if (!mask_eq(a, fn->shared_allocs)) { fn->shared_allocs = a; changed = true; }
        if (!mask_eq(c, fn->shared_rcs)) { fn->shared_rcs = c; changed = true; }
        for (int i = 0; i < cal->heap_owners.count; i++) {
            if (cal->heap_owners.items[i] == NULL) {
                bool had = false;
                for (int j = 0; j < fn->heap_owners.count; j++) had |= fn->heap_owners.items[j] == NULL;
                if (!had) { shared_add_match_heap(fn); changed = true; }
                break;
            }
        }
    }
    changed |= shared_propagate_expr(fn, e->object);
    changed |= shared_propagate_expr(fn, e->lhs);
    changed |= shared_propagate_expr(fn, e->rhs);
    changed |= shared_propagate_expr(fn, e->cond);
    for (int i = 0; i < e->args.count; i++) changed |= shared_propagate_expr(fn, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) changed |= shared_propagate_expr(fn, e->inits.items[i].value);
    if (e->block) changed |= shared_propagate_stmt(fn, e->block);
    return changed;
}

static bool shared_propagate_stmt(decl *fn, const stmt *s)
{
    if (!s) return false;
    bool changed = false;
    changed |= shared_propagate_expr(fn, s->value);
    changed |= shared_propagate_expr(fn, s->target);
    changed |= shared_propagate_expr(fn, s->cond);
    changed |= shared_propagate_stmt(fn, s->init);
    changed |= shared_propagate_stmt(fn, s->step);
    changed |= shared_propagate_stmt(fn, s->then_stmt);
    changed |= shared_propagate_stmt(fn, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) changed |= shared_propagate_stmt(fn, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) {
            changed |= shared_propagate_stmt(fn, s->cases.items[i].body.items[k]);
        }
    }
    return changed;
}

static bool shared_expr_equal(const expr *a, const expr *b)
{
    if (a == b) return true;
    if (!a || !b || a->kind != b->kind) return false;
    switch (a->kind) {
    case E_NAME:
        return a->bind == b->bind
            && (a->bind == BIND_LOCAL ? a->local == b->local
                : a->bind == BIND_PARAM ? a->param == b->param
                : a->bind == BIND_CONST ? a->constant == b->constant
                : str_eq(a->name, b->name));
    case E_MEMBER:
        return a->field == b->field && a->property == b->property && a->local_field == b->local_field
            && a->swizzle_len == b->swizzle_len && str_eq(a->member, b->member)
            && shared_expr_equal(a->object, b->object);
    case E_INDEX:
        return shared_expr_equal(a->object, b->object) && shared_expr_equal(a->lhs, b->lhs);
    case E_INT: return a->int_value == b->int_value;
    case E_FLOAT: return a->float_value == b->float_value;
    case E_BOOL: return a->bool_value == b->bool_value;
    case E_BINARY: return a->op == b->op && shared_expr_equal(a->lhs, b->lhs) && shared_expr_equal(a->rhs, b->rhs);
    case E_UNARY: return a->op == b->op && shared_expr_equal(a->lhs, b->lhs);
    default: return false;
    }
}

// Helper predicate: a user function/method with known read-only effects (safe to call in parallel gather).
static bool shared_fn_is_readonly_helper(const decl *cal)
{
    if (!cal || !cal->body || cal->is_extern || cal->reaches_extern || cal->is_async || cal->starts_tasks
        || cal->spawns || cal->logs || cal->writes_text || cal->is_mut_method || cal->rolls
        || cal->world_uses.count || cal->borrows_queries || cal->takes_action
        || cal->is_virtual || cal->is_override || cal->replaced_by
        || cal->fails.kind != TY_VOID) return false;
    if (mask_any(cal->shared_writes) || mask_any(cal->shared_allocs) || mask_any(cal->shared_rcs)) return false;
    for (int i = 0; i < cal->params.count; i++) {
        const param *p = &cal->params.items[i];
        if (p->mode != PARAM_READ || p->is_out || p->type.kind == TY_WORLD || p->type.kind == TY_QUERY) return false;
    }
    return true;
}

static bool shared_fn_only_handle_stmt(const decl *cal, const decl *store_decl, const param *hparam,
                                       const stmt *s, const int depth);

static bool shared_fn_is_own_handle(const decl *cal, const param *hparam, const expr *e)
{
    if (!e) return false;
    if (hparam) return e->kind == E_NAME && e->bind == BIND_PARAM && e->param == hparam;
    return e->kind == E_THIS && cal->owner != NULL;
}

static bool shared_fn_only_handle_expr(const decl *cal, const decl *store_decl, const param *hparam,
                                       const expr *e, const int depth)
{
    if (!e) return true;
    if (depth > 8) return false;
    if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
        && e->object->type.decl == store_decl) {
        return shared_fn_is_own_handle(cal, hparam, e->object);
    }
    if ((e->kind == E_CALL || e->kind == E_METHOD) && e->method) {
        const decl *sub = e->method;
        if (!sub->body || sub->is_extern || sub->reaches_extern || sub->is_async || sub->starts_tasks
            || sub->spawns || sub->logs || sub->writes_text || sub->rolls || sub->world_uses.count
            || sub->is_virtual || sub->is_override || sub->replaced_by) return false;
        if (mask_any(sub->shared_allocs) || mask_any(sub->shared_rcs)) return false;
        if (mask_has(sub->shared_reads, store_decl->shared_index)
            || mask_has(sub->shared_writes, store_decl->shared_index)) {
            const param *sub_hp = NULL;
            if (sub->owner == store_decl) {
                if (!shared_fn_is_own_handle(cal, hparam, e->object)) return false;
            } else {
                int matches = 0;
                for (int i = 0; i < sub->params.count; i++) {
                    if (sub->params.items[i].type.kind == TY_STRUCT && sub->params.items[i].type.decl == store_decl) {
                        if (i >= e->args.count || !shared_fn_is_own_handle(cal, hparam, e->args.items[i])) return false;
                        sub_hp = &sub->params.items[i];
                        matches++;
                    }
                }
                if (matches != 1) return false;
            }
            if (!shared_fn_only_handle_stmt(sub, store_decl, sub_hp, sub->body, depth + 1)) return false;
        }
    }
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->object, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->lhs, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->rhs, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->cond, depth)) return false;
    for (int i = 0; i < e->args.count; i++) {
        if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->args.items[i], depth)) return false;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (!shared_fn_only_handle_expr(cal, store_decl, hparam, e->inits.items[i].value, depth)) return false;
    }
    return true;
}

static bool shared_fn_only_handle_stmt(const decl *cal, const decl *store_decl, const param *hparam,
                                       const stmt *s, const int depth)
{
    if (!s) return true;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, s->cond, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, s->value, depth)) return false;
    if (!shared_fn_only_handle_expr(cal, store_decl, hparam, s->target, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->init, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->step, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->then_stmt, depth)) return false;
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->else_stmt, depth)) return false;
    for (int i = 0; i < s->stmts.count; i++) {
        if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, s->stmts.items[i], depth)) return false;
    }
    return true;
}

// Helper predicate: a user function/method that only mutates plain fields of a single `shared struct` handle.
static bool shared_fn_is_single_handle_mutator(const decl *cal, const decl *store_decl, int *out_param_idx)
{
    if (!cal || !store_decl || !store_decl->is_shared || store_decl->shared_index < 0) return false;
    if (!cal->body || cal->is_extern || cal->reaches_extern || cal->is_async || cal->starts_tasks
        || cal->spawns || cal->logs || cal->writes_text || cal->rolls || cal->world_uses.count
        || cal->borrows_queries || cal->takes_action || cal->is_mut_method
        || cal->is_virtual || cal->is_override || cal->replaced_by
        || cal->fails.kind != TY_VOID) return false;
    if (mask_any(cal->shared_allocs) || mask_any(cal->shared_rcs)) return false;
    const comp_mask bit = mask_bit(store_decl->shared_index);
    if (!mask_eq(cal->shared_writes, bit)) return false;
    for (int i = 0; i < cal->params.count; i++) {
        const param *p = &cal->params.items[i];
        if (p->mode != PARAM_READ || p->is_out || p->type.kind == TY_WORLD || p->type.kind == TY_QUERY) return false;
    }
    const param *hparam = NULL;
    int pidx = -1;
    if (cal->owner == store_decl) {
        for (int i = 0; i < cal->params.count; i++) {
            if (cal->params.items[i].type.kind == TY_STRUCT && cal->params.items[i].type.decl == store_decl) return false;
        }
    } else if (!cal->owner) {
        for (int i = 0; i < cal->params.count; i++) {
            if (cal->params.items[i].type.kind == TY_STRUCT && cal->params.items[i].type.decl == store_decl) {
                if (hparam) return false;
                hparam = &cal->params.items[i];
                pidx = i;
            }
        }
        if (!hparam) return false;
    } else {
        return false;
    }
    if (!shared_fn_only_handle_stmt(cal, store_decl, hparam, cal->body, 0)) return false;
    *out_param_idx = pidx;
    return true;
}

static bool shared_expr_reads_written(const expr *e, const comp_mask written)
{
    if (!e) return false;
    if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT
        && e->object->type.decl && e->object->type.decl->is_shared) {
        const int idx = e->object->type.decl->shared_index;
        if (idx >= 0 && mask_has(written, idx)) return true;
    }
    if ((e->kind == E_CALL || e->kind == E_METHOD) && e->method) {
        if (mask_any(mask_and(e->method->shared_reads, written))
            || mask_any(mask_and(e->method->shared_writes, written))) return true;
    }
    if (shared_expr_reads_written(e->object, written)) return true;
    if (shared_expr_reads_written(e->lhs, written)) return true;
    if (shared_expr_reads_written(e->rhs, written)) return true;
    if (shared_expr_reads_written(e->cond, written)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (shared_expr_reads_written(e->args.items[i], written)) return true;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (shared_expr_reads_written(e->inits.items[i].value, written)) return true;
    }
    return false;
}

static bool shared_expr_is_pure(const expr *e)
{
    if (!e) return true;
    switch (e->kind) {
    case E_INT:
    case E_FLOAT:
    case E_BOOL:
    case E_NULL:
    case E_NAME:
        return true;
    case E_MEMBER:
        return !e->property && shared_expr_is_pure(e->object);
    case E_INDEX:
        return shared_expr_is_pure(e->object) && shared_expr_is_pure(e->lhs);
    case E_BINARY:
        return shared_expr_is_pure(e->lhs) && shared_expr_is_pure(e->rhs);
    case E_UNARY:
        return shared_expr_is_pure(e->lhs);
    case E_CONDITIONAL:
        return shared_expr_is_pure(e->cond) && shared_expr_is_pure(e->lhs) && shared_expr_is_pure(e->rhs);
    case E_CALL:
    case E_METHOD:
        if (e->block) return false;
        if (e->method) {
            if (!shared_fn_is_readonly_helper(e->method)) return false;
            if (e->object && !shared_expr_is_pure(e->object)) return false;
            for (int i = 0; i < e->args.count; i++) {
                if (!shared_expr_is_pure(e->args.items[i])) return false;
            }
            return true;
        }
        if (e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!shared_expr_is_pure(e->args.items[i])) return false;
        }
        return true;
    default:
        return false;
    }
}

static bool shared_expr_is_replay_const(const expr *e)
{
    if (!e) return true;
    switch (e->kind) {
    case E_INT:
    case E_FLOAT:
    case E_BOOL:
    case E_NULL:
        return true;
    case E_NAME:
        if (e->bind == BIND_CONST || e->bind == BIND_TYPE) return true;
        if (e->bind == BIND_PARAM && e->param && e->param->type.kind == TY_SINGLETON
            && e->param->mode == PARAM_READ && e->param->type.decl && !e->param->type.decl->is_local) return true;
        return false;
    case E_MEMBER:
        return !e->property && shared_expr_is_replay_const(e->object);
    case E_UNARY:
        return shared_expr_is_replay_const(e->lhs);
    case E_BINARY:
        return shared_expr_is_replay_const(e->lhs) && shared_expr_is_replay_const(e->rhs);
    default:
        return false;
    }
}

static bool shared_type_plain_value(const type t)
{
    if (t.kind == TY_VOID || t.kind == TY_STRING || t.kind == TY_LIST || t.kind == TY_MAP
        || t.kind == TY_SET || t.kind == TY_GRID || t.kind == TY_ARRAY || t.kind == TY_OPTIONAL) return false;
    if (t.kind == TY_STRUCT && t.decl) {
        if (t.decl->is_shared) return true;
        for (int i = 0; i < t.decl->fields.count; i++) {
            if (!shared_type_plain_value(t.decl->fields.items[i].type)) return false;
        }
    }
    const layout l = type_layout(t);
    return l.size > 0 && l.size <= 64;
}

// Whether the call `e` reads no object of `store` but the one `handle` names, given to it once.
static bool shared_call_reads_only(const expr *e, const decl *store, const expr *handle)
{
    const decl *cal = e->method;
    const param *own = NULL;
    if (cal->owner == store) {
        if (!e->object || !shared_expr_equal(e->object, handle)) return false;
    } else {
        for (int i = 0; i < cal->params.count; i++) {
            const type t = cal->params.items[i].type;
            if (t.kind != TY_STRUCT || t.decl != store) continue;
            if (own || i >= e->args.count || !shared_expr_equal(e->args.items[i], handle)) return false;
            own = &cal->params.items[i];
        }
        if (!own) return false;
    }
    return shared_fn_only_handle_stmt(cal, store, own, cal->body, 0);
}

static bool shared_gather_collect_rhs(const expr *e, const expr *handle, const comp_mask written,
                                      shared_gather_group *grp)
{
    if (!e) return true;
    if (shared_expr_equal(e, handle)) return true;
    if (!shared_expr_reads_written(e, written)) {
        if (!shared_expr_is_pure(e)) return false;
        if (shared_expr_is_replay_const(e)) return true;
        if (!shared_type_plain_value(e->type)) return false;
        for (int i = 0; i < grp->caps.count; i++) {
            if (shared_expr_equal(grp->caps.items[i].value, e)) return true;
        }
        if (grp->caps.count >= 16) return false;
        const shared_gather_capture cap = {e, grp->caps.count};
        vec_push(grp->caps, cap);
        return true;
    }
    switch (e->kind) {
    case E_MEMBER:
        if (e->object && e->object->type.kind == TY_STRUCT && e->object->type.decl
            && e->object->type.decl->is_shared && e->object->type.decl->shared_index >= 0
            && mask_has(written, e->object->type.decl->shared_index)) {
            return e->field && !e->property && shared_expr_equal(e->object, handle);
        }
        return !e->property && shared_gather_collect_rhs(e->object, handle, written, grp);
    case E_BINARY:
        return shared_gather_collect_rhs(e->lhs, handle, written, grp)
            && shared_gather_collect_rhs(e->rhs, handle, written, grp);
    case E_UNARY:
        return shared_gather_collect_rhs(e->lhs, handle, written, grp);
    case E_CONDITIONAL:
        return shared_gather_collect_rhs(e->cond, handle, written, grp)
            && shared_gather_collect_rhs(e->lhs, handle, written, grp)
            && shared_gather_collect_rhs(e->rhs, handle, written, grp);
    case E_CALL:
    case E_METHOD:
        if (e->block) return false;
        if (e->method) {
            if (!shared_fn_is_readonly_helper(e->method)) return false;
            // Another object the system writes is changed by its own replay, on another thread at the same time: what the
            // helper reads of the written stores must be the target's own fields.
            const comp_mask other_written = mask_andnot(written, mask_bit(grp->store_decl->shared_index));
            if (mask_any(mask_and(e->method->shared_reads, other_written))) return false;
            if (mask_has(e->method->shared_reads, grp->store_decl->shared_index)
                && !shared_call_reads_only(e, grp->store_decl, handle)) return false;
            if (e->object && !shared_gather_collect_rhs(e->object, handle, written, grp)) return false;
            for (int i = 0; i < e->args.count; i++) {
                if (!shared_gather_collect_rhs(e->args.items[i], handle, written, grp)) return false;
            }
            return true;
        }
        if (e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!shared_gather_collect_rhs(e->args.items[i], handle, written, grp)) return false;
        }
        return true;
    default:
        return false;
    }
}

static bool shared_is_gatherable_assign(const stmt *s, const comp_mask written, const decl **out_store,
                                        const expr **out_handle)
{
    if (!s || s->kind != S_ASSIGN || !s->target || s->target->kind != E_MEMBER) return false;
    if (s->target->property || s->target->local_field || !s->target->field || s->target->swizzle_len > 0) return false;
    const expr *h = s->target->object;
    if (!h || h->type.kind != TY_STRUCT || !h->type.decl || !h->type.decl->is_shared) return false;
    const int idx = h->type.decl->shared_index;
    if (idx < 0 || !mask_has(written, idx)) return false;
    if (!shared_type_plain_value(s->target->field->type)) return false;
    if (s->target->field->type.kind == TY_STRUCT && s->target->field->type.decl
        && s->target->field->type.decl->is_shared) return false;
    if (!shared_expr_is_pure(h) || shared_expr_reads_written(h, written)) return false;
    *out_store = h->type.decl;
    *out_handle = h;
    return true;
}

static bool shared_is_gatherable_call(const stmt *s, const comp_mask written, const decl **out_store,
                                      const expr **out_handle)
{
    if (!s || s->kind != S_EXPR || !s->value) return false;
    const expr *e = s->value;
    if ((e->kind != E_CALL && e->kind != E_METHOD) || !e->method || e->block) return false;
    const decl *cal = e->method;
    const decl *store = NULL;
    const expr *h = NULL;
    if (cal->owner && cal->owner->is_shared) {
        store = cal->owner;
        h = e->object;
    } else {
        for (int i = 0; i < cal->params.count; i++) {
            if (cal->params.items[i].type.kind == TY_STRUCT && cal->params.items[i].type.decl
                && cal->params.items[i].type.decl->is_shared) {
                if (store || i >= e->args.count) return false;
                store = cal->params.items[i].type.decl;
                h = e->args.items[i];
            }
        }
    }
    if (!store || !h || store->shared_index < 0 || !mask_has(written, store->shared_index)) return false;
    int pidx = -1;
    if (!shared_fn_is_single_handle_mutator(cal, store, &pidx)) return false;
    const comp_mask other_written = mask_andnot(written, mask_bit(store->shared_index));
    if (mask_any(mask_and(cal->shared_reads, other_written))) return false;
    if (!shared_expr_is_pure(h) || shared_expr_reads_written(h, written)) return false;
    *out_store = store;
    *out_handle = h;
    return true;
}

static bool shared_gather_collect_stmt(const stmt *st, const expr *handle, const comp_mask written,
                                       shared_gather_group *grp)
{
    if (st->kind == S_ASSIGN) return shared_gather_collect_rhs(st->value, handle, written, grp);
    if (st->kind == S_EXPR && st->value) {
        const expr *e = st->value;
        if (e->object && !shared_gather_collect_rhs(e->object, handle, written, grp)) return false;
        for (int i = 0; i < e->args.count; i++) {
            if (!shared_gather_collect_rhs(e->args.items[i], handle, written, grp)) return false;
        }
        return true;
    }
    return false;
}

static bool shared_gather_walk_stmt(const stmt *s, const comp_mask written, shared_gather_plan *plan);

static bool shared_gather_walk_block(const stmt *block, const comp_mask written, shared_gather_plan *plan)
{
    for (int i = 0; i < block->stmts.count; i++) {
        const stmt *st = block->stmts.items[i];
        const decl *store = NULL;
        const expr *handle = NULL;
        if (shared_is_gatherable_assign(st, written, &store, &handle)
            || shared_is_gatherable_call(st, written, &store, &handle)) {
            if (plan->groups.count >= 63) return false;
            shared_gather_group grp = {.store_decl = store, .handle = handle, .tag = plan->groups.count + 1};
            if (!shared_gather_collect_stmt(st, handle, written, &grp)) return false;
            vec_push(grp.stmts, st);
            // Coalesce consecutive writes/calls to the exact same handle expression into one gather entry.
            while (i + 1 < block->stmts.count) {
                const stmt *nxt = block->stmts.items[i + 1];
                const decl *nstore = NULL;
                const expr *nhandle = NULL;
                if (!shared_is_gatherable_assign(nxt, written, &nstore, &nhandle)
                    && !shared_is_gatherable_call(nxt, written, &nstore, &nhandle)) break;
                if (nstore != store || !shared_expr_equal(nhandle, handle)) break;
                if (!shared_gather_collect_stmt(nxt, handle, written, &grp)) return false;
                vec_push(grp.stmts, nxt);
                i++;
            }
            vec_push(plan->groups, grp);
            continue;
        }
        if (!shared_gather_walk_stmt(st, written, plan)) return false;
    }
    return true;
}

static bool shared_gather_walk_stmt(const stmt *s, const comp_mask written, shared_gather_plan *plan)
{
    if (!s) return true;
    switch (s->kind) {
    case S_BLOCK:
        return shared_gather_walk_block(s, written, plan);
    case S_VAR:
        return shared_expr_is_pure(s->value) && !shared_expr_reads_written(s->value, written);
    case S_ASSIGN: {
        const decl *store = NULL;
        const expr *handle = NULL;
        if (shared_is_gatherable_assign(s, written, &store, &handle)) {
            if (plan->groups.count >= 63) return false;
            shared_gather_group grp = {.store_decl = store, .handle = handle, .tag = plan->groups.count + 1};
            if (!shared_gather_collect_rhs(s->value, handle, written, &grp)) return false;
            vec_push(grp.stmts, s);
            vec_push(plan->groups, grp);
            return true;
        }
        return shared_expr_is_pure(s->target) && shared_expr_is_pure(s->value)
            && !shared_expr_reads_written(s->target, written) && !shared_expr_reads_written(s->value, written);
    }
    case S_EXPR: {
        const decl *store = NULL;
        const expr *handle = NULL;
        if (shared_is_gatherable_call(s, written, &store, &handle)) {
            if (plan->groups.count >= 63) return false;
            shared_gather_group grp = {.store_decl = store, .handle = handle, .tag = plan->groups.count + 1};
            if (!shared_gather_collect_stmt(s, handle, written, &grp)) return false;
            vec_push(grp.stmts, s);
            vec_push(plan->groups, grp);
            return true;
        }
        return shared_expr_is_pure(s->value) && !shared_expr_reads_written(s->value, written);
    }
    case S_RETURN:
        return shared_expr_is_pure(s->value) && !shared_expr_reads_written(s->value, written);
    case S_IF:
        return shared_expr_is_pure(s->cond) && !shared_expr_reads_written(s->cond, written)
            && shared_gather_walk_stmt(s->then_stmt, written, plan)
            && shared_gather_walk_stmt(s->else_stmt, written, plan);
    case S_WHILE:
        return shared_expr_is_pure(s->cond) && !shared_expr_reads_written(s->cond, written)
            && shared_gather_walk_stmt(s->then_stmt, written, plan);
    case S_FOR:
        return (!s->init || (s->init->kind == S_VAR && shared_expr_is_pure(s->init->value)
                             && !shared_expr_reads_written(s->init->value, written)))
            && shared_expr_is_pure(s->cond) && !shared_expr_reads_written(s->cond, written)
            && (!s->step || (s->step->kind == S_ASSIGN && shared_expr_is_pure(s->step->target)
                             && shared_expr_is_pure(s->step->value)
                             && !shared_expr_reads_written(s->step->target, written)
                             && !shared_expr_reads_written(s->step->value, written)))
            && shared_gather_walk_stmt(s->then_stmt, written, plan);
    default:
        return false;
    }
}

static void plan_shared_gather(const program *prog, decl *sys)
{
    if (sys->kind != DECL_SYSTEM || !sys->per_entity || !sys->body || sys->is_view || sys->is_handler
        || sys->extern_system || sys->reaches_extern || sys->starts_tasks || sys->is_async || sys->is_virtual
        || sys->is_override || sys->replaced_by || sys->is_local || sys->spawns || sys->logs
        || sys->preparation_cpu || sys->preparation_owner || prog->shard_state || prog->rows_whole) return;
    if (!mask_any(sys->shared_writes) || mask_any(sys->shared_allocs) || mask_any(sys->shared_rcs)) return;
    if (sys->writes_text) return;
    for (int i = 0; i < sys->world_uses.count; i++) {
        if (sys->world_uses.items[i].writes) return;
    }
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if (p->mode == PARAM_MUT || p->type.kind == TY_QUERY || p->type.kind == TY_WORLD) return;
    }

    shared_gather_plan *plan = arena_alloc(sizeof *plan);
    memset(plan, 0, sizeof *plan);
    if (!shared_gather_walk_stmt(sys->body, sys->shared_writes, plan) || plan->groups.count == 0) return;
    sys->shared_gather = plan;
    sys->gathers_shared_store = true;
}

// Whether a value of type `t` has a list, a map or a set in it at any depth, short of a shared struct's own fields.
static bool shared_alloc_holds_list(const type t, const int depth)
{
    if (t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET) return true;
    if (!t.decl || depth > 32 || (t.kind == TY_STRUCT && t.decl->is_shared)) return false;
    if (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_SINGLETON && t.kind != TY_EVENT
        && t.kind != TY_ARRAY && t.kind != TY_OPTIONAL && t.kind != TY_FAILABLE) return false;
    for (int i = 0; i < t.decl->fields.count; i++) {
        if (shared_alloc_holds_list(t.decl->fields.items[i].type, depth + 1)) return true;
    }
    return false;
}

// Once a row made an object for a list (`allow_list_read` false), its list shows it only after the system: nothing may read
// one until then, neither here nor in a function the list is handed to, alone or in what holds it. Naming the holder to
// reach another of its fields reads none.
static bool shared_alloc_expr_clean(const expr *e, const bool allow_list_read)
{
    if (!e) return true;
    if (e->block || e->lambda) return false;
    if (!allow_list_read && shared_alloc_holds_list(e->type, 0)) return false;
    if (!allow_list_read && e->kind == E_MEMBER) {
        const expr *holder = e->object;
        while (holder && holder->kind == E_MEMBER) holder = holder->object;
        return !holder || holder->kind == E_NAME || shared_alloc_expr_clean(holder, false);
    }
    if (e->kind == E_LITERAL && e->type.kind == TY_STRUCT && e->type.decl && e->type.decl->is_shared) return false;
    if (e->kind == E_CALL || e->kind == E_METHOD) {
        if (e->method) {
            if (mask_any(e->method->shared_allocs) || mask_any(e->method->shared_rcs)
                || mask_any(e->method->shared_writes)) return false;
        }
        if (e->kind == E_METHOD && e->object
            && (e->object->type.kind == TY_LIST || e->object->type.kind == TY_MAP || e->object->type.kind == TY_SET)
            && (str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert") || str_eq_c(e->name, "RemoveAt")
                || str_eq_c(e->name, "Remove") || str_eq_c(e->name, "Clear") || str_eq_c(e->name, "Resize"))) {
            if (mask_any(shared_type_mask_in(e->object->type, 0)) || !allow_list_read) return false;
        }
        if (e->call == CALL_SPAWN || e->call == CALL_ADD || e->call == CALL_SEND || e->call == CALL_WORLD) return false;
    }
    if (!shared_alloc_expr_clean(e->object, allow_list_read)) return false;
    if (!shared_alloc_expr_clean(e->lhs, allow_list_read)) return false;
    if (!shared_alloc_expr_clean(e->rhs, allow_list_read)) return false;
    if (!shared_alloc_expr_clean(e->cond, allow_list_read)) return false;
    for (int i = 0; i < e->args.count; i++) {
        if (!shared_alloc_expr_clean(e->args.items[i], allow_list_read)) return false;
    }
    for (int i = 0; i < e->inits.count; i++) {
        if (!shared_alloc_expr_clean(e->inits.items[i].value, allow_list_read)) return false;
    }
    return true;
}

static bool shared_alloc_walk_stmt(const stmt *s, bool *saw_alloc_into, const bool in_loop)
{
    if (!s) return true;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) {
            if (!shared_alloc_walk_stmt(s->stmts.items[i], saw_alloc_into, in_loop)) return false;
        }
        return true;
    case S_VAR:
        return shared_alloc_expr_clean(s->value, !*saw_alloc_into);
    case S_EXPR:
    case S_RETURN:
        return shared_alloc_expr_clean(s->value, !*saw_alloc_into);
    case S_ASSIGN: {
        const expr *t = s->target;
        if (!t) return false;
        // Form 2: list[i] = SharedStruct { ... }
        if (s->op == T_ASSIGN && t->kind == E_INDEX && t->object && t->object->type.kind == TY_LIST
            && t->type.kind == TY_STRUCT && t->type.decl && t->type.decl->is_shared
            && !decl_holds_text(t->type.decl) && !mask_any(shared_decl_fields_mask(t->type.decl))
            && !t->type.decl->can_cycle
            && is_world_stored_place(t->object)
            && s->value && s->value->kind == E_LITERAL && s->value->type_decl == t->type.decl && !s->value->of_value
            && !s->value->hoisted && !s->value->kept) {
            if (in_loop || *saw_alloc_into) return false;
            if (!shared_alloc_expr_clean(t->lhs, true)) return false;
            for (int i = 0; i < s->value->inits.count; i++) {
                if (!shared_alloc_expr_clean(s->value->inits.items[i].value, true)) return false;
            }
            *saw_alloc_into = true;
            return true;
        }
        // Form 1: world_place = handle_expr (direct shared struct field/component slot, non-list-index)
        if (s->op == T_ASSIGN && t->kind != E_INDEX
            && t->type.kind == TY_STRUCT && t->type.decl && t->type.decl->is_shared
            && !decl_holds_text(t->type.decl) && !mask_any(shared_decl_fields_mask(t->type.decl))
            && !t->type.decl->can_cycle
            && is_world_stored_place(t)) {
            return shared_alloc_expr_clean(t, !*saw_alloc_into)
                && shared_alloc_expr_clean(s->value, !*saw_alloc_into);
        }
        // Any other world-stored place holding a shared struct is not deferred-logged.
        if (is_world_stored_place(t) && mask_any(shared_type_mask_in(t->type, 0))) return false;
        return shared_alloc_expr_clean(t, !*saw_alloc_into)
            && shared_alloc_expr_clean(s->value, !*saw_alloc_into);
    }
    case S_IF: {
        const bool prev = *saw_alloc_into;
        if (!shared_alloc_expr_clean(s->cond, !prev)) return false;
        bool t_saw = prev, e_saw = prev;
        if (!shared_alloc_walk_stmt(s->then_stmt, &t_saw, in_loop)) return false;
        if (s->else_stmt && !shared_alloc_walk_stmt(s->else_stmt, &e_saw, in_loop)) return false;
        *saw_alloc_into = t_saw || e_saw;
        return true;
    }
    case S_WHILE:
        if (*saw_alloc_into) return false;
        return shared_alloc_expr_clean(s->cond, true)
            && shared_alloc_walk_stmt(s->then_stmt, saw_alloc_into, true);
    case S_FOR:
        if (*saw_alloc_into) return false;
        return (!s->init || shared_alloc_walk_stmt(s->init, saw_alloc_into, true))
            && shared_alloc_expr_clean(s->cond, true)
            && (!s->step || shared_alloc_walk_stmt(s->step, saw_alloc_into, true))
            && shared_alloc_walk_stmt(s->then_stmt, saw_alloc_into, true);
    default:
        return false;
    }
}

static void plan_shared_alloc_gather(const program *prog, decl *sys)
{
    if (sys->kind != DECL_SYSTEM || !sys->per_entity || !sys->body || sys->is_view || sys->is_handler
        || sys->extern_system || sys->reaches_extern || sys->starts_tasks || sys->is_async || sys->is_virtual
        || sys->is_override || sys->replaced_by || sys->is_local || sys->spawns || sys->logs
        || sys->preparation_cpu || sys->preparation_owner || prog->shard_state || prog->rows_whole) return;
    if (sys->gathers || sys->gathers_shared_store) return;
    if (!mask_any(sys->shared_allocs) && !mask_any(sys->shared_rcs)) return;
    if (mask_any(sys->shared_writes)) return;
    if (mask_any(mask_and(sys->shared_reads, mask_or(sys->shared_allocs, sys->shared_rcs)))) return;
    if ((sys->task_access[0] | sys->task_access[1]) & 2u) return;
    if (sys->writes_text) {
        if (!sys->heap_owners.count) return;
        for (int i = 0; i < sys->heap_owners.count; i++) {
            const decl *owner = sys->heap_owners.items[i];
            if (!owner || !owner->heap_id) return;
        }
    }
    for (int i = 0; i < sys->world_uses.count; i++) {
        if (sys->world_uses.items[i].writes) return;
    }
    for (int i = 0; i < sys->params.count; i++) {
        const param *p = &sys->params.items[i];
        if ((p->type.kind == TY_SINGLETON && p->mode == PARAM_MUT)
            || p->type.kind == TY_QUERY || p->type.kind == TY_WORLD) return;
    }
    bool saw_alloc_into = false;
    if (!shared_alloc_walk_stmt(sys->body, &saw_alloc_into, false)) return;
    sys->gathers_shared_alloc = true;
    if (sys->writes_text) {
        for (int i = 0; i < sys->heap_owners.count; i++) {
            if (sys->heap_owners.items[i]) sys->heap_owners.items[i]->heap_runs = true;
        }
    }
}

static void shared_check_local_access(const decl *d)
{
    if (!d) return;
    if ((d->is_local || d->is_view)
        && (mask_any(d->shared_writes) || mask_any(d->shared_allocs) || mask_any(d->shared_rcs))) {
        diag_error(d->at, "local code or a view can't create or change a shared struct");
    }
}

// ---------------------------------------------------------------------------
// Statement-level backward liveness for immediate-free (`stmt.shared_free_now`)
//
// Tracks up to 64 local variables / value parameters (plus `this` for shared
// struct methods) whose types hold any `shared struct`. An `S_ASSIGN` to a
// world-stored `shared struct` T can immediately free the overwritten object
// (when rc reaches 0) iff:
//   - T is non-cyclic and has no owned fields (`!decl_needs_own(T) && !T->can_cycle`),
//   - no tracked local/value-param holding T is live AFTER this statement, and
//   - no caller has a local/value-param holding T live across any call to `fn`.

typedef struct shared_live_var {
    const void *key; // `const stmt *` (BIND_LOCAL), `const param *` (BIND_PARAM), or `fn` (method `this`)
    comp_mask types;
} shared_live_var;

typedef struct shared_live_ctx {
    decl *fn;
    shared_live_var vars[64];
    int count;
    bool overflow;
    bool record_calls;
    bool mark;
    bool changed;
} shared_live_ctx;

static void shared_live_add_var(shared_live_ctx *ctx, const void *key, const type t)
{
    if (ctx->overflow || !key) return;
    const comp_mask m = shared_type_mask_in(t, 0);
    if (!mask_any(m)) return;
    for (int i = 0; i < ctx->count; i++) {
        if (ctx->vars[i].key == key) return;
    }
    if (ctx->count >= 64) {
        ctx->overflow = true;
        return;
    }
    ctx->vars[ctx->count].key = key;
    ctx->vars[ctx->count].types = m;
    ctx->count++;
}

static int shared_live_find(const shared_live_ctx *ctx, const void *key)
{
    if (!key) return -1;
    for (int i = 0; i < ctx->count; i++) {
        if (ctx->vars[i].key == key) return i;
    }
    return -1;
}

static comp_mask shared_live_types(const shared_live_ctx *ctx, const uint64_t live_bits)
{
    comp_mask m = ctx->fn->shared_caller_live;
    if (ctx->overflow) return mask_or(m, ctx->fn->shared_locals);
    for (int i = 0; i < ctx->count; i++) {
        if ((live_bits >> i) & UINT64_C(1)) m = mask_or(m, ctx->vars[i].types);
    }
    return m;
}

static void shared_live_collect_stmt(shared_live_ctx *ctx, const stmt *s);

static void shared_live_collect_expr(shared_live_ctx *ctx, const expr *e)
{
    if (!e || ctx->overflow) return;
    if (e->lambda) { ctx->overflow = true; return; }
    if (e->binding) shared_live_add_var(ctx, e->binding, e->binding->type);
    if (e->out_local) shared_live_add_var(ctx, e->out_local, e->out_local->type);
    shared_live_collect_expr(ctx, e->object);
    shared_live_collect_expr(ctx, e->lhs);
    shared_live_collect_expr(ctx, e->rhs);
    shared_live_collect_expr(ctx, e->cond);
    shared_live_collect_expr(ctx, e->priority_arg);
    shared_live_collect_expr(ctx, e->lambda_body);
    for (int i = 0; i < e->args.count; i++) shared_live_collect_expr(ctx, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) shared_live_collect_expr(ctx, e->inits.items[i].value);
    if (e->block) shared_live_collect_stmt(ctx, e->block);
}

static void shared_live_collect_stmt(shared_live_ctx *ctx, const stmt *s)
{
    if (!s || ctx->overflow) return;
    if ((s->kind == S_VAR || s->kind == S_FOREACH || s->kind == S_PARALLEL) && s->type.kind != TY_VOID) {
        shared_live_add_var(ctx, s, s->type);
    }
    shared_live_collect_expr(ctx, s->value);
    shared_live_collect_expr(ctx, s->target);
    shared_live_collect_expr(ctx, s->cond);
    shared_live_collect_stmt(ctx, s->init);
    shared_live_collect_stmt(ctx, s->step);
    shared_live_collect_stmt(ctx, s->then_stmt);
    shared_live_collect_stmt(ctx, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) shared_live_collect_stmt(ctx, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) {
            shared_live_collect_stmt(ctx, s->cases.items[i].body.items[k]);
        }
    }
}

static uint64_t shared_live_reads_stmt(const shared_live_ctx *ctx, const stmt *s);

static uint64_t shared_live_reads_expr(const shared_live_ctx *ctx, const expr *e)
{
    if (!e) return 0;
    uint64_t bits = 0;
    if (e->kind == E_NAME) {
        int idx = -1;
        if (e->bind == BIND_LOCAL) idx = shared_live_find(ctx, e->local);
        else if (e->bind == BIND_PARAM) idx = shared_live_find(ctx, e->param);
        else if (e->bind == BIND_FIELD && ctx->fn->owner && ctx->fn->owner->is_shared) idx = shared_live_find(ctx, ctx->fn);
        if (idx >= 0) bits |= UINT64_C(1) << idx;
    } else if (e->kind == E_THIS && ctx->fn->owner && ctx->fn->owner->is_shared) {
        const int idx = shared_live_find(ctx, ctx->fn);
        if (idx >= 0) bits |= UINT64_C(1) << idx;
    }
    bits |= shared_live_reads_expr(ctx, e->object);
    bits |= shared_live_reads_expr(ctx, e->lhs);
    bits |= shared_live_reads_expr(ctx, e->rhs);
    bits |= shared_live_reads_expr(ctx, e->cond);
    bits |= shared_live_reads_expr(ctx, e->priority_arg);
    bits |= shared_live_reads_expr(ctx, e->lambda_body);
    for (int i = 0; i < e->args.count; i++) bits |= shared_live_reads_expr(ctx, e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) bits |= shared_live_reads_expr(ctx, e->inits.items[i].value);
    if (e->block) bits |= shared_live_reads_stmt(ctx, e->block);
    return bits;
}

static uint64_t shared_live_reads_stmt(const shared_live_ctx *ctx, const stmt *s)
{
    if (!s) return 0;
    uint64_t bits = 0;
    bits |= shared_live_reads_expr(ctx, s->value);
    bits |= shared_live_reads_expr(ctx, s->target);
    bits |= shared_live_reads_expr(ctx, s->cond);
    bits |= shared_live_reads_stmt(ctx, s->init);
    bits |= shared_live_reads_stmt(ctx, s->step);
    bits |= shared_live_reads_stmt(ctx, s->then_stmt);
    bits |= shared_live_reads_stmt(ctx, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) bits |= shared_live_reads_stmt(ctx, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) {
            bits |= shared_live_reads_stmt(ctx, s->cases.items[i].body.items[k]);
        }
    }
    return bits;
}

static void shared_live_note_calls_expr(shared_live_ctx *ctx, const expr *e, const uint64_t live_bits)
{
    if (!e) return;
    if ((e->kind == E_CALL || e->kind == E_METHOD) && e->method) {
        decl *cal = e->method;
        const comp_mask m = shared_live_types(ctx, live_bits);
        const comp_mask next = mask_or(cal->shared_caller_live, m);
        if (!mask_eq(next, cal->shared_caller_live)) {
            cal->shared_caller_live = next;
            ctx->changed = true;
        }
    }
    shared_live_note_calls_expr(ctx, e->object, live_bits);
    shared_live_note_calls_expr(ctx, e->lhs, live_bits);
    shared_live_note_calls_expr(ctx, e->rhs, live_bits);
    shared_live_note_calls_expr(ctx, e->cond, live_bits);
    shared_live_note_calls_expr(ctx, e->priority_arg, live_bits);
    shared_live_note_calls_expr(ctx, e->lambda_body, live_bits);
    for (int i = 0; i < e->args.count; i++) shared_live_note_calls_expr(ctx, e->args.items[i], live_bits);
    for (int i = 0; i < e->inits.count; i++) shared_live_note_calls_expr(ctx, e->inits.items[i].value, live_bits);
    // Note: `e->block` statements are analyzed directly with their own flow if present; conservatively
    // treat calls inside inline blocks as seeing `live_bits | reads(block)`.
    if (e->block) {
        const uint64_t bl = live_bits | shared_live_reads_stmt(ctx, e->block);
        for (int i = 0; i < e->block->stmts.count; i++) {
            const stmt *bs = e->block->stmts.items[i];
            shared_live_note_calls_expr(ctx, bs->value, bl);
            shared_live_note_calls_expr(ctx, bs->target, bl);
            shared_live_note_calls_expr(ctx, bs->cond, bl);
        }
    }
}

static uint64_t shared_live_stmt(shared_live_ctx *ctx, stmt *s, const uint64_t live_out,
                                 const uint64_t break_live, const uint64_t cont_live, const bool active)
{
    if (!s) return live_out;
    switch (s->kind) {
    case S_BLOCK: {
        uint64_t live = live_out;
        for (int i = s->stmts.count - 1; i >= 0; i--) {
            live = shared_live_stmt(ctx, s->stmts.items[i], live, break_live, cont_live, active);
        }
        return live;
    }
    case S_VAR: {
        uint64_t live = live_out;
        const int idx = shared_live_find(ctx, s);
        if (idx >= 0) live &= ~(UINT64_C(1) << idx);
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, live | rd);
        return live | rd;
    }
    case S_ASSIGN: {
        uint64_t live = live_out;
        const bool kills_local = s->op == T_ASSIGN && s->target && s->target->kind == E_NAME
            && (s->target->bind == BIND_LOCAL || s->target->bind == BIND_PARAM);
        if (kills_local) {
            const int idx = shared_live_find(ctx, s->target->bind == BIND_LOCAL
                                             ? (const void *)s->target->local : (const void *)s->target->param);
            if (idx >= 0) live &= ~(UINT64_C(1) << idx);
        }
        if (active && ctx->mark && s->op == T_ASSIGN && s->target && s->target->type.kind == TY_STRUCT
            && s->target->type.decl && s->target->type.decl->is_shared && s->target->type.decl->shared_index >= 0
            && is_world_stored_place(s->target) && !ctx->fn->is_async) {
            const comp_mask live_after = shared_live_types(ctx, live_out);
            s->shared_free_now = !mask_has(live_after, s->target->type.decl->shared_index);
        }
        const uint64_t rd_val = shared_live_reads_expr(ctx, s->value);
        const uint64_t rd_tgt = kills_local ? 0 : shared_live_reads_expr(ctx, s->target);
        if (active && ctx->record_calls) {
            shared_live_note_calls_expr(ctx, s->value, live | rd_val | rd_tgt);
            if (!kills_local) shared_live_note_calls_expr(ctx, s->target, live | rd_val | rd_tgt);
        }
        return live | rd_val | rd_tgt;
    }
    case S_EXPR: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, live_out | rd);
        return live_out | rd;
    }
    case S_RETURN:
    case S_FAIL: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, rd);
        return rd;
    }
    case S_BREAK:
        return break_live;
    case S_CONTINUE:
        return cont_live;
    case S_IF: {
        const uint64_t lt = shared_live_stmt(ctx, s->then_stmt, live_out, break_live, cont_live, active);
        const uint64_t le = s->else_stmt ? shared_live_stmt(ctx, s->else_stmt, live_out, break_live, cont_live, active) : live_out;
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->cond, lt | le | rd);
        return lt | le | rd;
    }
    case S_SWITCH: {
        uint64_t in = 0;
        bool has_default = false;
        for (int i = 0; i < s->cases.count; i++) {
            for (int l = 0; l < s->cases.items[i].labels.count; l++) {
                if (!s->cases.items[i].labels.items[l]) has_default = true;
            }
            uint64_t clive = live_out;
            for (int k = s->cases.items[i].body.count - 1; k >= 0; k--) {
                clive = shared_live_stmt(ctx, s->cases.items[i].body.items[k], clive, live_out, cont_live, active);
            }
            in |= clive;
        }
        if (!has_default) in |= live_out;
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond) | shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) {
            shared_live_note_calls_expr(ctx, s->cond, in | rd);
            shared_live_note_calls_expr(ctx, s->value, in | rd);
        }
        return in | rd;
    }
    case S_WHILE: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond);
        uint64_t header = live_out | rd;
        for (int iter = 0; iter < 66; iter++) {
            const uint64_t body_in = shared_live_stmt(ctx, s->then_stmt, header, live_out, header, false);
            const uint64_t next = live_out | rd | body_in;
            if (next == header) break;
            header = next;
        }
        if (active) {
            (void)shared_live_stmt(ctx, s->then_stmt, header, live_out, header, true);
            if (ctx->record_calls) shared_live_note_calls_expr(ctx, s->cond, header);
        }
        return header;
    }
    case S_FOR: {
        const uint64_t rd = shared_live_reads_expr(ctx, s->cond);
        uint64_t cond_in = live_out | rd;
        uint64_t step_in = cond_in;
        for (int iter = 0; iter < 66; iter++) {
            step_in = s->step ? shared_live_stmt(ctx, s->step, cond_in, live_out, cond_in, false) : cond_in;
            const uint64_t body_in = shared_live_stmt(ctx, s->then_stmt, step_in, live_out, step_in, false);
            const uint64_t next = live_out | rd | body_in;
            if (next == cond_in) break;
            cond_in = next;
        }
        if (active) {
            if (s->step) (void)shared_live_stmt(ctx, s->step, cond_in, live_out, cond_in, true);
            (void)shared_live_stmt(ctx, s->then_stmt, step_in, live_out, step_in, true);
            if (ctx->record_calls) shared_live_note_calls_expr(ctx, s->cond, cond_in);
        }
        return s->init ? shared_live_stmt(ctx, s->init, cond_in, break_live, cont_live, active) : cond_in;
    }
    case S_FOREACH:
    case S_PARALLEL: {
        const int idx = shared_live_find(ctx, s);
        const uint64_t kill_mask = idx >= 0 ? ~(UINT64_C(1) << idx) : ~UINT64_C(0);
        uint64_t header = live_out;
        for (int iter = 0; iter < 66; iter++) {
            const uint64_t body_in = shared_live_stmt(ctx, s->then_stmt, header, live_out, header, false) & kill_mask;
            const uint64_t next = live_out | body_in;
            if (next == header) break;
            header = next;
        }
        if (active) (void)shared_live_stmt(ctx, s->then_stmt, header, live_out, header, true);
        const uint64_t rd = shared_live_reads_expr(ctx, s->value);
        if (active && ctx->record_calls) shared_live_note_calls_expr(ctx, s->value, header | rd);
        return header | rd;
    }
    }
    return live_out;
}

static bool shared_run_liveness_decl(decl *d, const bool record_calls, const bool mark)
{
    if (!d || !d->body) return false;
    shared_live_ctx ctx = {.fn = d, .record_calls = record_calls, .mark = mark};
    if (d->is_virtual || d->is_override || d->is_async || d->written_in) ctx.overflow = true;
    if (d->owner && d->owner->is_shared) {
        shared_live_add_var(&ctx, d, (type){TY_STRUCT, d->owner});
    }
    for (int p = 0; p < d->params.count; p++) {
        const param *pa = &d->params.items[p];
        if (pa->type.kind != TY_COMPONENT && pa->type.kind != TY_SINGLETON
            && pa->type.kind != TY_WORLD && pa->type.kind != TY_QUERY
            && pa->mode != PARAM_MUT && !pa->is_out) {
            shared_live_add_var(&ctx, pa, pa->type);
        }
    }
    shared_live_collect_stmt(&ctx, d->body);
    (void)shared_live_stmt(&ctx, d->body, 0, 0, 0, true);
    return ctx.changed;
}

static void analyze_shared_structs(program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        d->shared_index = -1;
        d->can_cycle = false;
        d->cycle_scc = -1;
        if (d->kind == DECL_STRUCT && d->is_shared) {
            d->shared_index = prog->shared_structs.count;
            vec_push(prog->shared_structs, d);
        }
    }
    if (!prog->shared_structs.count) return;
    prog->uses_shared = true;

    // Static cycle-capability analysis:
    // Build directed reference graph A -> B (any field of A holds B at any depth)
    // and compute transitive reachability. Type A can form a cycle iff A reaches A
    // in >= 1 hops; types A and B are in the same SCC iff A reaches B and B reaches A.
    const int n = prog->shared_structs.count;
    comp_mask *reach = arena_alloc((size_t)n * sizeof *reach);
    for (int a = 0; a < n; a++) {
        reach[a] = shared_decl_fields_mask(prog->shared_structs.items[a]);
    }
    bool rchanged = true;
    while (rchanged) {
        rchanged = false;
        for (int a = 0; a < n; a++) {
            comp_mask cur = reach[a];
            for (int b = 0; b < n; b++) {
                if (mask_has(cur, b)) cur = mask_or(cur, reach[b]);
            }
            if (!mask_eq(cur, reach[a])) {
                reach[a] = cur;
                rchanged = true;
            }
        }
    }
    for (int a = 0; a < n; a++) {
        decl *da = prog->shared_structs.items[a];
        if (mask_has(reach[a], a)) {
            da->can_cycle = true;
            prog->uses_cycles = true;
            int scc = a;
            for (int b = 0; b < a; b++) {
                if (mask_has(reach[a], b) && mask_has(reach[b], a)) {
                    scc = b;
                    break;
                }
            }
            da->cycle_scc = scc;
        }
    }

    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        for (int p = 0; p < d->params.count; p++) {
            const param *pa = &d->params.items[p];
            if (pa->type.kind != TY_COMPONENT && pa->type.kind != TY_SINGLETON) {
                d->shared_locals = mask_or(d->shared_locals, shared_type_mask_in(pa->type, 0));
            }
        }
        if (d->body) shared_walk_stmt(d, d->body);
        if (d->is_async && (d->is_local || d->task_side == TASK_LOCAL)
            && (mask_any(d->shared_locals) || mask_any(shared_type_mask_in(d->return_type, 0)))) {
            diag_error(d->at, "a local async task can't hold a shared struct");
        }
        for (int m = 0; m < d->methods.count; m++) {
            decl *md = d->methods.items[m];
            for (int p = 0; p < md->params.count; p++) {
                md->shared_locals = mask_or(md->shared_locals, shared_type_mask_in(md->params.items[p].type, 0));
            }
            if (md->body) shared_walk_stmt(md, md->body);
            if (md->is_async && (md->is_local || md->task_side == TASK_LOCAL)
                && (mask_any(md->shared_locals) || mask_any(shared_type_mask_in(md->return_type, 0)))) {
                diag_error(md->at, "a local async task can't hold a shared struct");
            }
        }
    }
    bool changed = true;
    while (changed) {
        changed = false;
        for (int i = 0; i < prog->decls.count; i++) {
            decl *d = prog->decls.items[i];
            if (d->body) changed |= shared_propagate_stmt(d, d->body);
            for (int m = 0; m < d->methods.count; m++) {
                if (d->methods.items[m]->body) changed |= shared_propagate_stmt(d->methods.items[m], d->methods.items[m]->body);
            }
        }
    }
    for (int i = 0; i < prog->decls.count; i++) {
        shared_check_local_access(prog->decls.items[i]);
    }
    // Interprocedural backward liveness for `stmt.shared_free_now`.
    bool lchanged = true;
    while (lchanged) {
        lchanged = false;
        for (int i = 0; i < prog->decls.count; i++) {
            decl *d = prog->decls.items[i];
            if (d->body) lchanged |= shared_run_liveness_decl(d, true, false);
            for (int m = 0; m < d->methods.count; m++) {
                if (d->methods.items[m]->body) lchanged |= shared_run_liveness_decl(d->methods.items[m], true, false);
            }
        }
    }
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->body) (void)shared_run_liveness_decl(d, false, true);
        for (int m = 0; m < d->methods.count; m++) {
            if (d->methods.items[m]->body) (void)shared_run_liveness_decl(d->methods.items[m], false, true);
        }
    }
    for (int i = 0; i < prog->systems.count; i++) {
        plan_shared_gather(prog, prog->systems.items[i]);
        plan_shared_alloc_gather(prog, prog->systems.items[i]);
    }
}
