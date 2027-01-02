// Purr's own code, and a package's, in a game that keeps objects (objects_check.inc). A file's language says what `=` means
// in it, and in Purr's it copies. So where such code handles a value with objects of the match's in it, what it puts in a
// place, keeps in a local, gives back or hands on is a copy of all of it: another object, whose own objects are others too.
// What it does to a place (`c.a.n = 5`, a `mut` argument, `c.rows.Add(...)`) it does to the object that's there once the
// line's calls have run, as a place is what it names (expr.by_place). A game of no such file has none of this.
//
// It's done once a body is checked, by going through it: what goes in a place and isn't made there and then is made a copy
// (copy_whole), whatever it is. So a form this has never heard of is copied once too often, which only costs time.
//
// Three names have a value without a line that says so. A parameter that's only read is one from when the code was called,
// a foreach's variable from when its turn began, and what an `out` argument or an `is` names from when that was asked. So
// each is a local of the code's own, whose value is copied as any local's is (own_read, own_element, own_outs).

// Whether the code being checked is of a language whose lists and structs are values, in a game that keeps objects
static bool copies_objects(const checker *c)
{
    if (!c->prog->objects || !c->unit || in_objects(c)) return false;
    return !c->unit->src || strcmp(c->unit->src->path, OBJECTS_PRELUDE_PATH) != 0 || (c->generic && c->generic->generic_of == c->prog->object_parts);
}

// Whether something of a `t` is an object of the match's: of a component and an event too
static bool copies_to_objects(const type t)
{
    if (holds_objects(t)) return true;
    if (t.kind != TY_COMPONENT && t.kind != TY_SINGLETON && t.kind != TY_EVENT) return false;
    for (int i = 0; i < t.decl->fields.count; i++) if (holds_objects(t.decl->fields.items[i].type)) return true;
    return false;
}

// What a task gives: Purr's own code and a language's with objects can have the same task, so it's an object in both
static type task_gives(const checker *c, const type t, const loc at)
{
    if (!copies_objects(c) || t.kind == TY_ERROR) return t;
    checker *const reading = (checker *)c;
    const bool before = c->keeps_all;
    reading->keeps_all = true;
    const type kept = kept_here(c, t, PLACE_FIELD, at);
    reading->keeps_all = before;
    return kept;
}

typedef struct changes_search {
    const checker *c;
    bool found;
    VEC(str) own; // The code's own locals
} changes_search;

static void own_locals(const stmt *s, void *with)
{
    changes_search *search = with;
    if (s->kind == S_VAR || s->kind == S_FOREACH || s->kind == S_PARALLEL) vec_push(search->own, s->name);
}

static bool own_place(const changes_search *search, const expr *target)
{
    if (!target || target->kind != E_NAME) return false;
    for (int i = 0; i < search->own.count; i++) if (str_eq(search->own.items[i], target->name)) return true;
    const stmt *before = find_local(search->c, target->name); // (One from before a loop: `sum += ...`)
    return before && before->kind == S_VAR && !before->names_same && !before->called.len && before->type.kind != TY_ERROR && !copies_to_objects(before->type);
}

static void changes_by_expr(const expr *e, void *with)
{
    changes_search *search = with;
    type made;
    const bool plain = e->kind == E_METHOD ? e->object && e->object->kind == E_NAME && (str_eq_c(e->object->name, "Math") || str_eq_c(e->object->name, "Debug"))
        : e->kind == E_CALL ? builtin_type_named(e->name, &made) : e->kind == E_STEP ? own_place(search, e->lhs) : e->kind != E_AWAIT;
    if (!plain) search->found = true;
}

static void changes_by_stmt(const stmt *s, void *with)
{
    changes_search *search = with;
    if (s->kind == S_ASSIGN && !own_place(search, s->target)) search->found = true;
}

// Whether `body`, which isn't checked yet, may change anything but its own locals, and those with no object in them that it's
// among: any call may
static bool may_change(const checker *c, const stmt *body)
{
    changes_search search = {.c = c};
    each_in_stmt(body, &(each_in){passes_nothing, own_locals, &search});
    each_in_stmt(body, &(each_in){changes_by_expr, changes_by_stmt, &search});
    return search.found;
}

// `var name = given;`, first in `body`, which is a block from here on
static stmt *own_first(stmt *body, const loc at, const str name, const str given)
{
    stmts_of all = {0};
    stmt *local = lb_local(at, name, (type){0}, lb_name(at, given));
    local->typed = false;
    vec_push(all, local);
    if (body->kind != S_BLOCK) {
        vec_push(all, body);
        return lb_block(at, &all);
    }
    for (int i = 0; i < body->stmts.count; i++) vec_push(all, body->stmts.items[i]);
    body->stmts.items = all.items;
    body->stmts.count = all.count;
    body->stmts.cap = all.cap;
    return body;
}

static str handed_name(const str name)
{
    sb text = {0};
    sb_printf(&text, "purr_given_" STR_FMT, STR_ARG(name));
    return (str){text.data, (int)text.len};
}

// Whether an object of one type can be in a value of each
static bool meet_in(const type one, const type other, type_walk *been)
{
    if (!one.decl || type_is_entity(one) || !copies_to_objects(one)) return false;
    const decl *const d = is_kept(one) ? unkept(one).decl : one.decl;
    if (!type_walk_new(been, d)) return false;
    type_walk of = {0};
    if (one.kind != TY_COMPONENT && one.kind != TY_SINGLETON && has_inside(other, d, &of)) return true;
    for (int i = 0; i < d->fields.count; i++) if (meet_in(d->fields.items[i].type, other, been)) return true;
    return false;
}

// Whether `m` can change something in a value of `t` that it's handed to read, while it runs: by a World, by code its caller
// gives it, or by another parameter, which may have an object that's in this one too
static bool may_reach(const decl *m, const type t)
{
    if (m->is_mut_method || m->is_async || m->sees_made) return true;
    for (int i = 0; i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        if (p->type.kind == TY_ACTION || (p->type.kind == TY_STRUCT && p->type.decl->callable)) return true;
        if (p->mode != PARAM_MUT) continue;
        type_walk been = {0};
        if (p->type.kind == TY_WORLD || p->type.decl == t.decl || (copies_to_objects(p->type) && meet_in(p->type, t, &been))) return true;
    }
    return false;
}

// Before the code `m` is checked: each parameter it only reads, whose value has objects in it, is a local
static void own_read(const checker *c, decl *m)
{
    if (!copies_objects(c) || !m->body || m->body->kind != S_BLOCK || m->is_worker || m->generic_of == c->prog->object_parts) return;
    bool any = false;
    for (int i = 0; i < m->params.count && !any; i++) any = m->params.items[i].mode == PARAM_READ && copies_to_objects(m->params.items[i].type) && may_reach(m, m->params.items[i].type);
    if (!any || !may_change(c, m->body)) return;
    for (int i = m->params.count - 1; i >= 0; i--) {
        param *p = &m->params.items[i];
        if (p->mode != PARAM_READ || p->names_object || !copies_to_objects(p->type) || holds_grid(p->type) || !may_reach(m, p->type)) continue; // (No local has a grid)
        const str name = p->name;
        p->outside_name = name;
        p->name = handed_name(name);
        own_first(m->body, p->name_at, name, p->name);
    }
}

// ...and before the steps of the foreach `s` are, whose elements have the type `element`
static void own_element(const checker *c, stmt *s, const type element)
{
    if (!copies_objects(c) || s->query || s->names_same || !holds_objects(element) || !may_change(c, s->then_stmt)) return;
    const str name = s->name;
    s->name = handed_name(name);
    s->typed = true;
    s->then_stmt = own_first(s->then_stmt, s->name_at, name, s->name);
}

// ...and once the call `e` is: a variable that code of another language makes, or that a map's TryGet does, is one of its own (keep_outs)
static void own_outs(const checker *c, const expr *e)
{
    if (!copies_objects(c) || (e->kind != E_CALL && e->kind != E_METHOD) || (e->method && !objects_unit(c->prog, e->method->unit))) return;
    for (int i = 0; i < e->args.count; i++) {
        expr *arg = e->args.items[i];
        if (arg && arg->is_out && !arg->out_other.kind && !(arg->out_local && arg->out_local->discard) && copies_to_objects(arg->type)) arg->out_other = arg->type;
    }
}

// A component as the tick started has the objects it had then, and those are read as they were then. What code of any
// language keeps of one, hands on or gives back is a copy of it, as nothing can have an object of another time. The
// checked argument `arg` of the call `e` whose `out` makes a local of one: that local names it, and isn't kept itself
static void started_outs(const expr *e)
{
    for (int i = 0; e->world_previous && i < e->args.count; i++) if (e->args.items[i] && e->args.items[i]->out_local) e->args.items[i]->out_local->as_started = true;
}

// The code of PurrParts<T>: `mut var made = from; made.a = from.a; ... return made;`, each part that has objects in it, which
// `=` copies, as this is code of values
static stmt *parts_body(const type t, const loc at)
{
    const str from = str_from("from"), made = str_from("purr_made");
    stmts_of all = {0};
    stmt *const local = lb_local(at, made, t, lb_name(at, from)), *const back = lb_stmt(S_RETURN, at);
    local->names_same = true;
    vec_push(all, local);
    for (int i = 0; i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        if (!holds_objects(f->type)) continue;
        expr *const part = vl_member(at, lb_name(at, from), f->name);
        part->taken = false;
        vec_push(all, lb_set(at, vl_member(at, lb_name(at, made), f->name), part));
    }
    back->value = lb_name(at, made);
    back->value->taken = true;
    vec_push(all, back);
    return lb_block(at, &all);
}

// The code of PurrWhole<T>, for all that asks what it does: `mut Plain made = from; return made;`, by the plain value of it.
// The C written for it goes from object to object (gen_whole), so what's one object in two places is one in the copy
static stmt *whole_body(const type plain, const loc at)
{
    const str made = str_from("purr_made");
    stmts_of all = {0};
    vec_push(all, lb_local(at, made, plain, lb_name(at, str_from("from"))));
    stmt *const back = lb_stmt(S_RETURN, at);
    back->value = lb_name(at, made);
    vec_push(all, back);
    return lb_block(at, &all);
}

// A map's value that Purr's own code changes something in: `c.named[key].hp = 5` adds the key where the map hasn't got it, as
// `named[key] = ...` does, and what is there then is an object like any other. The checked `e`, `map[key]`, is PurrEntry(map, key)
static void entry_made(checker *c, expr *e)
{
    const type map = e->object->type, args[2] = {map.decl->fields.items[0].type, map.decl->fields.items[1].type};
    decl *const fn = generic_instance(c, c->prog->object_entry, args, e->at, 0);
    if (!fn) return;
    fn->makes_entry = true;
    place_generic_instance(c, fn);
    expr *const key = e->lhs, *const place = e->object;
    made_by_call(c, e, fn, args[1]);
    e->args.items[0] = place;
    e->arg_want.items[0] = map;
    vec_push(e->args, key);
    vec_push(e->arg_want, args[0]);
}

// Goes along the checked place `e`, which is changed, or something in it is (`inside`)
static void change_in(checker *c, expr *e, const bool inside)
{
    for (bool in = inside; e && (e->kind == E_MEMBER || e->kind == E_INDEX); e = e->object, in = true) {
        if (!in || e->kind != E_INDEX || e->object->type.kind != TY_MAP || !is_kept(e->object->type.decl->fields.items[1].type)) continue;
        expr *const map = e->object;
        entry_made(c, e);
        e = e->args.items[0];
        if (e != map) return;
        change_in(c, e, true);
        return;
    }
}

// The checked expression `e` as a copy of all of it
static void copy_whole(checker *c, expr *e)
{
    const type t = e->type;
    if (is_kept(t) && !holds_objects(unkept(t))) {
        open_object(c, e);
        new_object(c, e, t);
        return;
    }
    const bool whole = holds_objects(t) && (t.kind != TY_STRUCT || !t.decl->builtin); // (A map's entry has no plain kind of its own)
    const type args[1] = {t};
    decl *const fn = generic_instance(c, whole ? c->prog->object_whole : c->prog->object_parts, args, e->at, 0);
    if (!fn) return;
    if (!fn->generic_placed) fn->body = whole ? whole_body(valued(c, t, e->at), e->at) : parts_body(t, e->at);
    place_generic_instance(c, fn);
    made_by_call(c, e, fn, t);
}

// Whether nothing else has what the checked expression `e` gives
static bool is_new(const checker *c, const expr *e)
{
    if (e->taken) return true;
    switch (e->kind) {
    case E_LITERAL: return !e->of_value || !e->inits.count || !is_kept(e->inits.items[0].value->type); // (That is what's in an object now)
    case E_LIST: case E_NULL: case E_DEFAULT: return true;
    case E_NAME: return e->bind == BIND_TYPE; // `Spawn(Unit)`
    case E_CONDITIONAL: case E_SWITCH: case E_COALESCE: case E_BLOCK: return true; // Each of its values is, by now (copy_in)
    case E_DEFAULTED: case E_TRY: case E_AWAIT: return is_new(c, e->lhs);
    case E_CALL: case E_METHOD:
        return e->method && (e->method->is_extern || e->method->is_worker || !objects_unit(c->prog, e->method->unit)); // (It copies what it gives, below)
    default: return false;
    }
}

static void copy_in_stmt(checker *c, stmt *s);

// Whether what a built-in call is handed is only looked at
static bool only_reads(const expr *e)
{
    static const char *const names[] = {"Contains", "IndexOf", "Remove", "Has", "Get", NULL};
    if (e->call == CALL_TEXT || e->call == CALL_CONSTRUCT) return true;
    for (int i = 0; (e->call == CALL_LIST || e->call == CALL_MAP) && names[i]; i++) if (str_eq_c(e->name, names[i])) return true;
    return false;
}

// Goes through the checked expression `e`. `kept`: something keeps what it gives
static void copy_in(checker *c, expr *e, bool kept)
{
    if (!e) return;
    const bool started = c->copies_started;
    if (!started) e->by_place = true;
    switch (e->kind) {
    case E_CONDITIONAL:
        copy_in(c, e->cond, false);
        copy_in(c, e->lhs, kept);
        copy_in(c, e->rhs, kept);
        break;
    case E_COALESCE:
        copy_in(c, e->lhs, kept);
        copy_in(c, e->rhs, kept);
        break;
    case E_SWITCH:
        copy_in(c, e->object, false);
        for (int i = 0; i < e->args.count; i++) copy_in(c, e->args.items[i], kept);
        break;
    case E_IS: copy_in(c, e->lhs, e->binding != NULL); break;
    case E_LIST:
        for (int i = 0; i < e->args.count; i++) copy_in(c, e->args.items[i], true);
        break;
    case E_CALL: case E_METHOD: {
        copy_in(c, e->object, started && e->method);
        if (!started && e->kind == E_METHOD && e->object && (e->method ? e->method->is_mut_method || e->method->changes_object : !only_reads(e))) change_in(c, e->object, true);
        copy_in(c, e->callable_receiver, false);
        int run = 0; // How many of the arguments run code: what's worked out before one is what it was then
        for (int i = 0; i < e->args.count; i++) run += element_runs(e->args.items[i]);
        for (int i = 0; i < e->args.count; i++) {
            expr *arg = e->args.items[i];
            if (!arg || e->compare[0]) continue; // (`items.Sort(a, b) { ... }`: the names its block has)
            const param *p = e->method && i < e->method->params.count ? &e->method->params.items[i] : NULL;
            const bool place = arg->is_out || (p && (p->mode == PARAM_MUT || (p->names_object && !started))) || (!p && only_reads(e))
                || (p && !objects_unit(c->prog, e->method->unit) && run - element_runs(arg) == 0); // (Its code copies it: own_read)
            copy_in(c, arg, !place);
            if (!started && p && (p->mode == PARAM_MUT || p->names_object)) change_in(c, arg, true);
        }
        started_outs(e);
        copy_in(c, e->priority_arg, false);
        break;
    }
    default:
        copy_in(c, e->object, false);
        copy_in(c, e->lhs, false);
        copy_in(c, e->rhs, false);
        copy_in(c, e->cond, false);
        for (int i = 0; i < e->args.count; i++) copy_in(c, e->args.items[i], false);
        break;
    }
    if (!e->of_value) for (int i = 0; i < e->inits.count; i++) copy_in(c, e->inits.items[i].value, true);
    else if (e->inits.count) copy_in(c, e->inits.items[0].value, !is_kept(e->inits.items[0].value->type));
    copy_in(c, e->lambda_body, true);
    copy_in_stmt(c, e->block);
    if (kept && copies_to_objects(e->type) && (started ? as_started(e) : !is_new(c, e))) copy_whole(c, e);
}

static void copy_in_stmt(checker *c, stmt *s)
{
    if (!s) return;
    const stmt *const parallel = c->parallel;
    const bool loops = s->kind == S_FOREACH || s->kind == S_PARALLEL || s->kind == S_WHILE || s->kind == S_FOR;
    for (int i = 0; i < s->stmts.count; i++) copy_in_stmt(c, s->stmts.items[i]);
    copy_in_stmt(c, s->init);
    c->loop_depth += loops;
    copy_in(c, s->cond, false);
    if (s->property_set) {
        copy_in(c, s->property_set, false); // (Its value is its argument)
    } else {
        copy_in(c, s->target, false);
        if (!c->copies_started) change_in(c, s->target, false);
        const bool named = s->names_same || (c->copies_started && s->ref);
        if (s->kind == S_VAR && named && as_started(s->value)) s->as_started = true;
        copy_in(c, s->value, (s->kind == S_VAR && !named) || s->kind == S_RETURN || s->kind == S_FAIL || (s->kind == S_ASSIGN && s->op == T_ASSIGN));
    }
    for (int i = 0; i < s->cases.count; i++) {
        for (int k = 0; k < s->cases.items[i].body.count; k++) copy_in_stmt(c, s->cases.items[i].body.items[k]);
    }
    copy_in_stmt(c, s->step);
    if (s->kind == S_PARALLEL) c->parallel = s;
    copy_in_stmt(c, s->then_stmt);
    c->parallel = parallel;
    copy_in_stmt(c, s->else_stmt);
    c->loop_depth -= loops;
}

// The checked code `body`, with no error in it since there were `errors`: all of what it keeps, where its language copies, or
// else what it does of a component as the tick started
static void copy_objects(checker *c, stmt *body, const int errors)
{
    const bool copies = copies_objects(c);
    if (diag_error_count() != errors || (!copies && (!c->prog->objects || !c->prog->keeps_previous))) return;
    const bool before = c->copies_started;
    c->copies_started = !copies;
    copy_in_stmt(c, body);
    c->copies_started = before;
}
