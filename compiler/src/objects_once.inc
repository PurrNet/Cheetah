// A loop's objects, found once. A field of an object in a store is found by its handle: the store's columns, the object's
// chunk, its row. A loop that goes through a kept list, or works on one object's fields, did that again for each element.
// Before a loop, each such field whose place can't change while it runs is found once, and what's in the loop goes through
// that address (gen_stored_read, gen_ptr, stored_place, gen_shared_assign_direct).
//
// Where a field is changes with four things, which the loop's code is gone through for:
// - which object it is: the names, fields and indexes that say so are changed (once_kept);
// - the page it's in, by the first write to that column since the world was copied. The loop's own writes to the field have
//   to be to the same object, by the same words, and then go through the address too (once_written); a write by any other
//   name, or by code it calls, can be to an object beside it;
// - an object of its type is made, or let go of: the page may grow, or be made this world's;
// - what isn't followed here: another entity's components through the World, code that waits, a parallel loop.
// What a loop only might write isn't made this world's before it does.
//
// Nor does the loop say anything that it wouldn't have: this machine's own code can keep an object that the match has no
// more, which is an error to read (purr/store.h). Found before the loop, that's silent, and said where the loop reads it.
// Where the first round is sure to, it's said before that starts, and no round asks (once_say).

typedef struct once_use {
    const expr *field; // The object's field, as the code says it
    const decl *of;
    const char *key;
    bool writes;
} once_use;

typedef struct once_scan {
    VEC(once_use) uses;
    VEC(const expr *) changed;   // Places that are no object's, which the loop writes, hands on to be, or calls a `mut` method of
    VEC(str) declared;           // The loop's own names
    decl found;                  // What it does to objects (loop_objects)
    VEC(const decl *) calls;     // The code it calls, with all that calls
    comp_mask moved;             // The types it makes objects of, or changes which places have one of
    bool stop;
} once_scan;

// What says which object or list `e` is, by names, fields and indexes alone. False where it's more than that, or where
// that was read before what the code is in, for `now`
static bool once_key_of(const expr *e, sb *out, const bool now)
{
    if (now ? e->hoisted || e->kept : e->kept && !e->hoisted) return false;
    if (e->property || e->local_field || e->data_field || e->made || e->added || e->fold || e->constant) return false;
    if (e->kind == E_THIS) {
        sb_put(out, "this");
        return true;
    }
    if (e->kind == E_NAME) {
        if (e->bind != BIND_LOCAL && e->bind != BIND_PARAM && e->bind != BIND_FIELD) return false;
        if (e->bind == BIND_LOCAL && (!e->local || e->local->query)) return false;
        if (e->bind == BIND_PARAM && (!e->param || e->param->type.kind == TY_QUERY || e->param->verified || e->param->previous)) return false;
        sb_printf(out, "%s" STR_FMT, e->bind == BIND_FIELD ? "this." : "", STR_ARG(e->name));
        return true;
    }
    if (e->kind == E_MEMBER) {
        if (!e->field || e->swizzle_len > 0 || e->typed_text || e->edge != EDGE_NONE || e->c_constant || !once_key_of(e->object, out, now)) return false;
        sb_printf(out, "." STR_FMT, STR_ARG(e->member));
        return true;
    }
    if (e->kind != E_INDEX || (e->object->type.kind != TY_LIST && e->object->type.kind != TY_ARRAY) || !once_key_of(e->object, out, now)) return false;
    sb_put(out, "[");
    if (e->lhs->kind == E_INT) sb_printf(out, "%lld", (long long)e->lhs->int_value);
    else if (e->lhs->kind != E_NAME || (e->lhs->bind != BIND_LOCAL && e->lhs->bind != BIND_PARAM) || !once_key_of(e->lhs, out, now)) return false;
    sb_put(out, "]");
    return true;
}

static bool once_key(const expr *e, sb *out) { return once_key_of(e, out, true); }

static const decl *once_owner(const gen *g, const expr *field)
{
    return field->kind == E_NAME ? g->routine->owner : field->object->type.decl;
}

static void once_stmt(const gen *g, once_scan *s, const stmt *st);

// `place` is written, or handed to code that may write it: a field of an object's, or a place of its own
static void once_writes(const gen *g, once_scan *s, const expr *place)
{
    for (const expr *e = place;; e = e->object) {
        if (stored_field(e)) {
            sb key = {0};
            const bool said = once_key(e, &key);
            vec_push(s->uses, ((once_use){e, once_owner(g, e), said ? key.data : NULL, true}));
            return;
        }
        if (e->kind != E_MEMBER && e->kind != E_INDEX) break;
    }
    vec_push(s->changed, place);
}

static void once_expr(const gen *g, once_scan *s, const expr *e)
{
    if (!e || s->stop) return;
    if (e->lambda || e->property || e->kind == E_AWAIT || (e->block && e->kind != E_BLOCK) || e->call == CALL_ACTION || e->type.kind == TY_WORLD) {
        s->stop = true;
        return;
    }
    if (stored_field(e)) {
        sb key = {0};
        if (once_key(e, &key)) vec_push(s->uses, ((once_use){e, once_owner(g, e), key.data, false}));
    }
    if (e->binding) vec_push(s->declared, e->binding->name);
    if (e->out_local) vec_push(s->declared, e->out_local->name);
    if (e->kind == E_STEP) once_writes(g, s, e->lhs);
    if (e->kind == E_METHOD && e->object && (e->call == CALL_METHOD ? !e->method || e->method->is_mut_method : writes(e))
        && e->object->type.kind != TY_ENTITY && e->object->type.kind != TY_LOCAL_ENTITY) once_writes(g, s, e->object);
    const decl *const m = e->call == CALL_FUNCTION || e->call == CALL_METHOD ? e->method : NULL;
    for (int i = 0; i < e->args.count; i++) {
        const param *p = m && i < m->params.count ? &m->params.items[i] : NULL;
        const expr *const arg = e->args.items[i];
        if (is_place(arg) && (p ? p->mode == PARAM_MUT || p->is_out : arg->is_out || i >= 32 || ((e->arg_mut | e->arg_out) >> i & 1u))) once_writes(g, s, arg);
        once_expr(g, s, arg);
    }
    for (int i = 0; i < e->inits.count; i++) once_expr(g, s, e->inits.items[i].value);
    once_expr(g, s, e->object);
    once_expr(g, s, e->lhs);
    once_expr(g, s, e->rhs);
    once_expr(g, s, e->cond);
    once_expr(g, s, e->priority_arg);
    for (int i = 0; i < 2; i++) once_stmt(g, s, e->compare[i]);
    once_stmt(g, s, e->step);
    if (e->kind == E_BLOCK) once_stmt(g, s, e->block);
}

// What `st`, a local or a `foreach`, makes: its name, and where a loop by names is in its list (refs.h)
static void once_loop_names(once_scan *s, const stmt *st)
{
    vec_push(s->declared, st->name);
    if (st->ref_at) vec_push(s->declared, st->ref_at->name);
}

static void once_stmt(const gen *g, once_scan *s, const stmt *st)
{
    if (!st || s->stop) return;
    if (st->kind == S_PARALLEL || st->parallel || st->property_set) {
        s->stop = true;
        return;
    }
    if (st->kind == S_VAR || st->kind == S_FOREACH) {
        once_loop_names(s, st);
        if (st->is_mut && st->kind == S_FOREACH && st->value && is_place(st->value)) once_writes(g, s, st->value);
    }
    if (st->kind == S_ASSIGN) once_writes(g, s, st->target);
    once_expr(g, s, st->value);
    once_expr(g, s, st->target);
    once_expr(g, s, st->cond);
    once_expr(g, s, st->by);
    once_expr(g, s, st->offset);
    for (int i = 0; i < st->stmts.count; i++) once_stmt(g, s, st->stmts.items[i]);
    for (int i = 0; i < st->cases.count; i++) {
        const switch_case *part = &st->cases.items[i];
        for (int k = 0; k < part->labels.count; k++) once_expr(g, s, part->labels.items[k]);
        for (int k = 0; k < part->body.count; k++) once_stmt(g, s, part->body.items[k]);
    }
    once_stmt(g, s, st->init);
    once_stmt(g, s, st->step);
    once_stmt(g, s, st->then_stmt);
    once_stmt(g, s, st->else_stmt);
}

// Whether a variable's value is reached by an address, so that another name's can be the same
static bool once_by_address(const expr *root)
{
    if (root->kind == E_THIS || root->bind == BIND_FIELD) return true;
    return root->bind == BIND_PARAM && root->param->function_param && (root->param->mode == PARAM_MUT || root->param->is_out);
}

static const expr *once_root(const expr *e)
{
    while (e->kind == E_MEMBER || e->kind == E_INDEX) e = e->object;
    return e;
}

// Whether the loop leaves `field` of objects of `of` as it is, but for the uses `but` says (NULL: none of them)
static bool once_unwritten(const once_scan *s, const decl *of, const field *field, const char *but)
{
    for (int i = 0; i < s->uses.count; i++) {
        const once_use *u = &s->uses.items[i];
        if (u->writes && u->of == of && u->field->field == field && (!but || !u->key || strcmp(u->key, but) != 0)) return false;
    }
    for (int i = 0; i < s->calls.count; i++) {
        const decl *const m = s->calls.items[i];
        for (int k = 0; k < m->shared_changes.count; k++) {
            const shared_read *one = &m->shared_changes.items[k];
            if (one->of == of && (!one->field || one->field == field)) return false;
        }
    }
    return true;
}

// Whether `e`, which says which object or list, says the same one for as long as the loop runs. `holds`: it's what has that, of
// which the loop may change something else
static bool once_kept_in(const gen *g, const once_scan *s, const expr *e, const bool holds);
static bool once_kept(const gen *g, const once_scan *s, const expr *e) { return once_kept_in(g, s, e, false); }

static bool once_kept_in(const gen *g, const once_scan *s, const expr *e, const bool holds)
{
    if (e->kind == E_INT) return true;
    if (stored_field(e)) {
        if (mask_has(s->moved, once_owner(g, e)->shared_index) || !once_unwritten(s, once_owner(g, e), e->field, NULL)) return false;
        return e->kind == E_NAME || once_kept(g, s, e->object);
    }
    if (e->kind == E_NAME) {
        for (int i = 0; i < s->declared.count; i++) if (str_eq(s->declared.items[i], e->name)) return false;
    }
    // (A place of the loop's that this is in, or that is in this)
    sb key = {0};
    if (!once_key(e, &key)) return false;
    for (int i = 0; i < s->changed.count; i++) {
        const expr *at = s->changed.items[i];
        const expr *const root = once_root(at), *const mine = once_root(e);
        if (root->kind != E_NAME && root->kind != E_THIS) return false;
        if (root->kind == E_NAME && mine->kind == E_NAME && root->bind == mine->bind && !str_eq(root->name, mine->name)
            && !(once_by_address(root) && once_by_address(mine))) continue;
        if (root->kind == E_NAME && root->bind == BIND_LOCAL && (mine->kind != E_NAME || mine->bind != BIND_LOCAL)) continue;
        if (once_by_address(root) && once_by_address(mine) && (root->kind != mine->kind || root->bind != mine->bind || !str_eq(root->name, mine->name))) return false;
        sb theirs = {0};
        while (!once_key(at, &theirs)) { // `row[i + 1].x`: of `row`
            theirs = (sb){0};
            if (at->kind != E_MEMBER && at->kind != E_INDEX) return false;
            at = at->object;
        }
        const size_t a = strlen(key.data), b = strlen(theirs.data), n = a < b ? a : b;
        if (strncmp(key.data, theirs.data, n) != 0) continue;
        if (holds && a < b) continue;
        const char next = a == b ? 0 : a < b ? theirs.data[n] : key.data[n];
        if (!next || next == '.' || next == '[') return false;
    }
    if (e->kind == E_NAME || e->kind == E_THIS) return true;
    return once_kept_in(g, s, e->object, true) && (e->kind != E_INDEX || once_kept(g, s, e->lhs));
}

static void once_called(once_scan *s, const decl *code)
{
    for (int k = 0; k < code->shared_calls.count; k++) {
        const decl *const m = code->shared_calls.items[k];
        bool had = false;
        for (int j = 0; j < s->calls.count && !had; j++) had = s->calls.items[j] == m;
        if (!had) vec_push(s->calls, m);
    }
}

// Goes through what loop `loop` runs. False where it does what isn't followed
static bool once_look(const gen *g, once_scan *s, const stmt *loop)
{
    loop_objects(g->routine ? g->routine : g->code, loop, &s->found);
    if (s->found.shared_unknown) return false;
    s->moved = mask_or(s->found.shared_allocs, s->found.shared_rcs);
    once_called(s, &s->found);
    for (int i = 0; i < s->calls.count; i++) once_called(s, s->calls.items[i]);
    if (loop->kind == S_FOREACH) once_loop_names(s, loop);
    else {
        once_expr(g, s, loop->cond);
        once_stmt(g, s, loop->step);
    }
    once_stmt(g, s, loop->then_stmt);
    // (A write it makes some way that isn't said here is by no name)
    for (int i = 0; i < s->found.shared_changes.count && !s->stop; i++) {
        const shared_read *one = &s->found.shared_changes.items[i];
        bool said = false;
        for (int k = 0; k < s->uses.count && !said; k++) said = s->uses.items[k].writes && s->uses.items[k].of == one->of && s->uses.items[k].field->field == one->field;
        if (!said) s->moved = mask_or(s->moved, mask_bit(one->of->shared_index));
    }
    return !s->stop;
}

static bool once_allowed(const gen *g)
{
    if (!g->prog->uses_shared || g->task || g->comparing || g->shared_replay || g->shared_inline_handle || g->no_objects) return false;
    if (!g->code) return g->routine != NULL;
    return !g->code->gathers_shared_store && !g->code->gathers_shared_alloc; // (What those write is put off)
}

// Whether the code can be this machine's own, for which there are objects that it's an error to read
static bool once_can_miss(const gen *g)
{
    return g->prog->local_objects && (g->stores_active || g->in_input || !has_world(g) || in_own_code(g) || own_routine(g));
}

// Before the address of `field`, which a loop reads: what it says where the object isn't there, or the one that has that
static void once_said(const gen *g, sb *o, const expr *field)
{
    if (g->once_asks && !*g->once_asks) return;
    for (const expr *e = field; e; e = e->kind == E_MEMBER || e->kind == E_INDEX ? e->object : NULL) {
        const once_place *const p = once_at(g, e);
        if (!p || !p->missing) continue;
        if (g->once_asks) sb_printf(o, "%s |= %s, ", g->once_asks, p->missing);
        else if (!p->said) sb_printf(o, "purr_objects_said(%s, &purr_objects_desc_%s), ", p->missing, type_cname(p->of));
    }
}

// The object that has `field`, of `d`, for a read of it: none where it would say the object isn't there, and only is to ask
static void once_handle(gen *g, sb *o, const expr *field, const decl *d)
{
    const bool asks = g->once_asks && *g->once_asks && once_can_miss(g);
    if (asks) {
        sb_printf(o, "(%s){purr_objects_there(", type_cname(d));
        gen_store_ptr(g, o, d->shared_index);
        sb_put(o, ", (");
    }
    gen_shared_handle_of(g, o, field);
    if (asks) sb_printf(o, ").id, &%s)}", g->once_asks);
}

// Whether `e` can be worked out where the code doesn't come to it: it reads no object that this machine's own code may have
// to say isn't there
static bool once_harmless(const gen *g, const expr *e)
{
    if (!e || !once_can_miss(g)) return true;
    if (stored_field(e)) {
        const once_place *const p = once_at(g, e);
        if (!p || (p->missing && !p->said)) return false;
    }
    for (int i = 0; i < e->args.count; i++) if (!once_harmless(g, e->args.items[i])) return false;
    return once_harmless(g, e->object) && once_harmless(g, e->lhs) && once_harmless(g, e->rhs) && once_harmless(g, e->cond);
}

// The address of a field, found before what comes next
static void once_find(gen *g, const expr *field, const bool writes, const char *key)
{
    sb *o = &g->c;
    const decl *const d = once_owner(g, field);
    const char *const ct = shared_column_type(field->field->type);
    const char *const r = made_up(g, "at"), *const w = writes ? made_up(g, "to") : NULL, *missing = NULL, *one = NULL;
    g->once_asks = "";
    if (once_can_miss(g)) {
        one = made_up(g, "one");
        missing = made_up(g, "missing");
        indent(g, o);
        sb_printf(o, "%s %s = ", type_cname(d), one);
        gen_shared_handle_of(g, o, field);
        sb_put(o, ";\n");
        indent(g, o);
        sb_printf(o, "const uint32_t %s = purr_objects_missing(", missing);
        gen_store_ptr(g, o, d->shared_index);
        sb_printf(o, ", %s.id);\n", one);
        line(g, o, "if (%s) %s.id = 0u;", missing, one);
    }
    indent(g, o);
    sb_printf(o, "const %s *%s%s = purr_sref_%s_%s(", ct, writes ? "" : "const ", r, type_cname(d), field_cname(field->field));
    gen_store_ptr(g, o, d->shared_index);
    sb_put(o, ", ");
    if (one) sb_put(o, one);
    else gen_shared_handle_of(g, o, field);
    sb_put(o, ");\n");
    g->once_asks = NULL;
    if (writes) line(g, o, "%s *%s = NULL;", ct, w);
    line(g, o, "(void)%s;", r);
    if (writes) line(g, o, "(void)%s;", w); // (What it writes can be by way of an object the loop finds itself)
    vec_push(g->once, ((once_place){key, r, w, missing, 0, d, field->field, g->routine, g->code, g->frame, g->par_loop, g->rows_task}));
}

// What `loop` does to objects, for the field `field`: it's found before it, once what says which object it's in is
static void once_take(gen *g, const once_scan *s, const expr *field, const int before, const bool block)
{
    if (once_at(g, field)) return; // A loop's around this one, or here already
    const decl *const d = once_owner(g, field);
    sb key = {0};
    if (!once_key(field, &key) || !d->is_shared || mask_has(s->moved, d->shared_index)) return;
    if (field->kind != E_NAME && !once_kept(g, s, field->object)) return;
    if (!once_unwritten(s, d, field->field, key.data)) return;
    for (const expr *e = field->kind == E_NAME ? NULL : field->object; e; e = e->kind == E_MEMBER || e->kind == E_INDEX ? e->object : NULL) {
        if (!stored_field(e)) continue;
        once_take(g, s, e, before, block);
        if (!once_at(g, e)) return;
        break;
    }
    bool writes = false;
    for (int k = 0; k < s->uses.count; k++) writes |= s->uses.items[k].writes && s->uses.items[k].key && strcmp(s->uses.items[k].key, key.data) == 0;
    if (block && g->once.count == before) {
        line(g, &g->c, "{");
        g->indent++;
    }
    once_find(g, field, writes, key.data);
}

// Before loop `loop`: what can be found once is, in a block of its own where `block` says the loop has none. Whether there
// was any; once_close, with how many there were before (g->once.count), ends it
static bool once_open(gen *g, const stmt *loop, const bool block)
{
    g->once_loops++;
    if (!once_allowed(g)) return false;
    once_scan scan = {0};
    if (!once_look(g, &scan, loop)) return false;
    const int before = g->once.count;
    for (int i = 0; i < scan.uses.count; i++) if (scan.uses.items[i].key) once_take(g, &scan, scan.uses.items[i].field, before, block);
    return g->once.count > before;
}

// Whether working `e` out can leave the function first
static bool once_tries(const expr *e)
{
    if (!e) return false;
    if (e->kind == E_TRY || e->kind == E_BLOCK || once_tries(e->object) || once_tries(e->lhs) || once_tries(e->rhs) || once_tries(e->cond)) return true;
    for (int i = 0; i < e->args.count; i++) if (once_tries(e->args.items[i])) return true;
    for (int i = 0; i < e->inits.count; i++) if (once_tries(e->inits.items[i].value)) return true;
    return false;
}

// Whether working `e`, which has no `try`, out is sure to come to the field found under `key`
static bool once_comes_to(const expr *e, const char *key)
{
    if (!e) return false;
    if (stored_field(e)) {
        sb said = {0};
        if (once_key(e, &said) && strcmp(said.data, key) == 0) return true;
    }
    switch (e->kind) {
    case E_BINARY:
        return once_comes_to(e->lhs, key) || (e->op != T_AND && e->op != T_OR && once_comes_to(e->rhs, key));
    case E_CONDITIONAL:
        return once_comes_to(e->cond, key);
    case E_MEMBER: case E_SWITCH:
        return once_comes_to(e->object, key);
    case E_INDEX:
        return once_comes_to(e->object, key) || once_comes_to(e->lhs, key);
    case E_UNARY: case E_COALESCE: case E_IS: case E_DEFAULTED: case E_STEP:
        return once_comes_to(e->lhs, key);
    case E_CALL: case E_METHOD:
        if (e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN && e->call != CALL_METHOD && e->call != CALL_FUNCTION && e->call != CALL_TEXT
            && e->call != CALL_LIST && e->call != CALL_MAP) return false;
        if (once_comes_to(e->object, key)) return true;
        break;
    case E_LITERAL:
        for (int i = 0; i < e->inits.count; i++) if (once_comes_to(e->inits.items[i].value, key)) return true;
        return false;
    case E_LIST: case E_INTERP: break;
    default: return false;
    }
    for (int i = 0; i < e->args.count; i++) if (once_comes_to(e->args.items[i], key)) return true;
    return false;
}

// Whether working `e` out is sure to read that field: a `try` anywhere in it can leave before that is read
static bool once_reads(const expr *e, const char *key)
{
    return !once_tries(e) && once_comes_to(e, key);
}

// Whether what comes after `s` may not run
static bool once_leaves(const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_RETURN || s->kind == S_BREAK || s->kind == S_CONTINUE || s->kind == S_FAIL || once_tries(s->value) || once_tries(s->target)
        || once_tries(s->cond) || once_leaves(s->init) || once_leaves(s->step) || once_leaves(s->then_stmt) || once_leaves(s->else_stmt)) return true;
    for (int i = 0; i < s->stmts.count; i++) if (once_leaves(s->stmts.items[i])) return true;
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) if (once_leaves(s->cases.items[i].body.items[k])) return true;
    }
    return false;
}

// Whether running `s` is sure to read the field found under `key`
static bool once_runs(const stmt *s, const char *key)
{
    if (!s) return false;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) {
            if (once_runs(s->stmts.items[i], key)) return true;
            if (once_leaves(s->stmts.items[i])) return false;
        }
        return false;
    case S_VAR: case S_EXPR: case S_RETURN: case S_FAIL: case S_FOREACH:
        return !s->query && once_reads(s->value, key);
    case S_ASSIGN:
        if (once_tries(s->value) || once_tries(s->target)) return false;
        if (once_reads(s->value, key)) return true;
        // (What's written in an object isn't read, but for `+=`: which object it is is)
        for (const expr *e = s->target; e; e = e->object) {
            if (stored_field(e)) return once_reads(s->op != T_ASSIGN && e == s->target ? e : e->object, key);
            if (e->kind == E_INDEX && once_reads(e->lhs, key)) return true;
            if (e->kind != E_MEMBER && e->kind != E_INDEX) return false;
        }
        return false;
    case S_IF: case S_SWITCH: case S_WHILE:
        return once_reads(s->cond, key);
    case S_FOR:
        return once_runs(s->init, key) || (!once_leaves(s->init) && once_reads(s->cond, key));
    default:
        return false;
    }
}

// Before loop `loop` starts: what its first round is sure to say, where it has one. A foreach has where `counts` of `of`
// isn't 0, or `of` holds where that's NULL (`of` NULL: that isn't told before it)
static void once_say(gen *g, const stmt *loop, const char *counts, const char *of)
{
    sb *o = &g->c;
    sb count = {0};
    if (of && counts) sb_printf(&count, "%s(%s) > 0", counts, of);
    const char *runs = count.data ? count.data : of;
    bool asked = loop->kind == S_FOREACH;
    for (int i = 0; i < g->once.count; i++) {
        once_place *const p = &g->once.items[i];
        if (!p->missing || p->said || p->routine != g->routine || p->code != g->code || p->frame != g->frame || p->par_loop != g->par_loop
            || p->rows_task != g->rows_task || g->comparing) continue;
        const bool first = loop->kind != S_FOREACH && once_reads(loop->cond, p->key);
        if (!first) {
            if (!once_runs(loop->then_stmt, p->key)) continue;
            if (!asked) runs = !loop->cond ? "true" : pure_followed_expr(loop->cond) && !needs_hoisting(loop->cond) ? condition_text(g, loop->cond) : NULL;
            asked = true;
            if (!runs) continue;
        }
        if (first || strcmp(runs, "true") == 0) line(g, o, "purr_objects_said(%s, &purr_objects_desc_%s);", p->missing, type_cname(p->of));
        else line(g, o, "if (%s && (%s)) purr_objects_missed(%s, &purr_objects_desc_%s);", p->missing, runs, p->missing, type_cname(p->of));
        p->said = g->once_loops;
    }
}

static void once_close(gen *g, const int before, const bool block)
{
    for (int i = 0; i < g->once.count; i++) if (g->once.items[i].said == g->once_loops) g->once.items[i].said = 0;
    g->once_loops--;
    if (g->once.count == before) return;
    g->once.count = before;
    if (!block) return;
    g->indent--;
    line(g, &g->c, "}");
}

// The address of the object's field `field` found before a loop this is in, or NULL. Which object that is can be in a name
// by now, as in `bag.items.Add(Made())`, where what's called comes before the write: it's the same one all through the loop
// (once_kept), and a write to it has to go through the address as any other, as the loop would read another page after it
static const once_place *once_at(const gen *g, const expr *field)
{
    if (!g->once.count || field->hoisted || !stored_field(field)) return NULL;
    sb key = {0};
    if (!once_key_of(field, &key, false)) return NULL;
    for (int i = g->once.count - 1; i >= 0; i--) {
        const once_place *p = &g->once.items[i];
        if (strcmp(p->key, key.data) == 0) {
            return p->routine == g->routine && p->code == g->code && p->frame == g->frame && p->par_loop == g->par_loop
                && p->rows_task == g->rows_task && !g->comparing ? p : NULL;
        }
    }
    return NULL;
}

// `field` of `d` is written by what isn't the address a loop around it found: that loop would read the page it had before
// from there on, which no error says. once_unwritten keeps a loop from finding one it has such a write to, so there's none:
// a compiler that isn't a released one (PURRC_CHECKS, compiler/CMakeLists.txt) stops at it, and with that its tests
static void once_beside(const gen *g, const decl *d, const expr *field)
{
#ifdef PURRC_CHECKS
    for (int i = 0; i < g->once.count; i++) {
        const once_place *const p = &g->once.items[i];
        if (p->of != d || p->field != field->field || p->routine != g->routine || p->code != g->code || p->frame != g->frame) continue;
        say_error("line %d writes '%s' of a " STR_FMT ", and not through the address that the loop around it found for '%s'",
                  field->at.line, field_cname(field->field), STR_ARG(d->name), p->key);
        exit(3);
    }
#else
    (void)g, (void)d, (void)field;
#endif
}

// Before a write through it: its page made this world's, at the loop's first
static void once_own(gen *g, sb *o, const once_place *p, const expr *field)
{
    sb_printf(o, "if (!%s && (%s = purr_smut_%s_%s(", p->write, p->write, type_cname(p->of), field_cname(p->field));
    gen_store_ptr(g, o, p->of->shared_index);
    sb_put(o, ", ");
    gen_shared_handle_of(g, o, field);
    sb_printf(o, ")) != NULL) %s = %s; ", p->read, p->write);
}

// Whether the list a foreach goes through, an object's field, stays where it is as the loop runs
static bool once_through(const gen *g, const stmt *loop, const expr *field)
{
    if (!loop || !once_allowed(g) || loop->is_mut || loop->query || loop->parallel) return false;
    once_scan scan = {0};
    const decl *const d = once_owner(g, field);
    return once_look(g, &scan, loop) && !mask_has(scan.moved, d->shared_index) && once_unwritten(&scan, d, field->field, NULL)
        && (!field->by_place || once_kept(g, &scan, field->object)); // (The list its place has each round: foreach_place)
}
