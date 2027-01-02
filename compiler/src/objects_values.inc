// What goes into the match or out of it has plain values: a command, what a worker takes and gives, what C takes and gives.
// The number of an object in a store means nothing there.
//
// So a class with a field that keeps an object (objects_check.inc) has a second struct there: the same fields, by the same
// names, with a plain value in each place (decl.values_of). A value goes from one to the other where the two meet: a worker
// makes objects of what it's given before its first line, and what a command's call hands over is what its objects have
// then. That is what PurrRemade<From, To> does, whose code is written here, for the types it's asked for: a class can hold
// more of its own, so it calls itself.

static bool objects_in(const type t, type_walk *been)
{
    if (!t.decl) return false;
    if (is_kept(t)) return true;
    switch (t.kind) {
    case TY_LIST: case TY_MAP: case TY_SET: case TY_GRID: case TY_ARRAY: case TY_OPTIONAL: case TY_FAILABLE: case TY_STRUCT:
        if (t.decl->values_of || t.decl->is_shared || t.decl->task_handle || !type_walk_new(been, t.decl)) return false;
        for (int i = 0; i < t.decl->fields.count; i++) if (objects_in(t.decl->fields.items[i].type, been)) return true;
        return false;
    default: return false;
    }
}

// Whether a value of `t` has a number of an object somewhere in it
static bool holds_objects(const type t)
{
    type_walk been = {0};
    return objects_in(t, &been);
}

// The type `t` with a plain value in every place of it
static type valued(const checker *c, const type t, const loc at)
{
    if (!c->prog->objects || !holds_objects(t)) return t;
    if (is_kept(t)) {
        type in = unkept(t);
        in.of = t.of;
        return valued(c, in, at);
    }
    const field *f = t.decl->fields.items;
    switch (t.kind) {
    case TY_LIST: return list_of(c->prog, valued(c, type_inside(t, f[0].type), at));
    case TY_MAP: return map_of(c->prog, f[0].type, valued(c, type_inside(t, f[1].type), at), false);
    case TY_GRID: return grid_of(c->prog, valued(c, f[0].type, at), t.decl->dims);
    case TY_ARRAY: {
        type now = array_of(c->prog, valued(c, type_inside(t, f[0].type), at), t.decl->array_length, at);
        if (now.decl) now.decl->named |= t.decl->named;
        return now;
    }
    case TY_OPTIONAL: return optional_type(c, valued(c, type_inside(t, f[0].type), at), at);
    case TY_FAILABLE: return result_of(c->prog, valued(c, f[0].type, at), valued(c, f[1].type, at), false);
    default: break;
    }
    for (int i = 0; t.decl->builtin && i < c->prog->maps.count; i++) { // What a foreach over a map gives
        if (c->prog->maps.items[i]->entry == t.decl) return (type){TY_STRUCT, map_of(c->prog, f[0].type, valued(c, f[1].type, at), false).decl->entry, t.of};
    }
    if (is_stored_optional(t)) return optional_field_type(c, valued(c, type_inside(t, f[0].type), at), at);
    decl *const g = t.decl->generic_of ? (decl *)t.decl->generic_of : t.decl;
    const int count = t.decl->type_args.count;
    type *const args = arena_alloc((size_t)(count + 1) * sizeof *args);
    bool other = false;
    for (int i = 0; i < count; i++) {
        args[i] = valued(c, t.decl->type_args.items[i], at);
        other |= args[i].decl != t.decl->type_args.items[i].decl;
    }
    decl *const d = struct_instance((checker *)c, g, args, at, false, NULL, other ? NULL : t.decl);
    if (!d) return T_ERR;
    const type now = {TY_STRUCT, d, t.of};
    return other ? valued(c, now, at) : now;
}

// The type `t` with each class in it as the match has it, where `t` is of a value from outside: what a local that takes its
// type from one is
static type whole(const checker *c, const type t, const loc at)
{
    if (!t.decl) return t;
    if (t.kind == TY_STRUCT) return t.decl->values_of ? (type){TY_STRUCT, t.decl->values_of, t.of} : t;
    if (t.kind != TY_LIST && t.kind != TY_MAP && t.kind != TY_GRID && t.kind != TY_ARRAY && t.kind != TY_OPTIONAL) return t;
    const type held = type_inside(t, t.decl->fields.items[t.kind == TY_MAP ? 1 : 0].type), now = whole(c, held, at);
    if (now.decl == held.decl) return t;
    if (t.kind == TY_GRID) return grid_of(c->prog, now, t.decl->dims);
    return t.kind == TY_LIST ? list_of(c->prog, now) : t.kind == TY_MAP ? map_of(c->prog, t.decl->fields.items[0].type, now, false)
        : t.kind == TY_ARRAY ? array_of(c->prog, now, t.decl->array_length, at) : optional_type(c, now, at);
}

// Once every field has its type: those of a command and of an input, which go into the match
static void outside_fields(checker *c)
{
    if (!c->prog->objects) return;
    for (int i = 0; i < c->prog->decls.count; i++) {
        decl *d = c->prog->decls.items[i];
        if (d->kind == DECL_INPUT) input_fields(c, d);
        if (d->kind != DECL_EVENT || !d->is_command) continue;
        for (int k = 0; k < d->fields.count; k++) d->fields.items[k].type = valued(c, d->fields.items[k].type, d->fields.items[k].at);
    }
}

// `Row { count = 1 }`, unchecked, where a value with no objects goes: made as that
static void literal_of_values(checker *c, expr *e, type want)
{
    if (want.kind == TY_OPTIONAL) want = wrapped_value(want);
    if (want.kind != TY_STRUCT || !want.decl->values_of || e->lambda || e->type_arg_ref || e->command_value) return;
    if (find_type(c, e->name, e->at) == want.decl->values_of) e->made_type = want.decl;
}

static expr *vl_member(const loc at, expr *of, const str name)
{
    expr *e = lb_expr(E_MEMBER, at);
    e->object = of;
    e->member = name;
    e->taken = true;
    return e;
}

// ...of a grid: one of the same size, with each cell of the chunks it has
static stmt *remade_grid(const type to, const loc at)
{
    static const char *const axes[] = {"x", "y", "z"};
    stmts_of all = {0};
    const str from = str_from("from"), made = str_from("made"), cell = str_from("at");
    expr *const sized = lb_expr(E_CALL, at);
    sb name = {0};
    sb_printf(&name, "Grid%d", to.decl->dims);
    sized->name = (str){name.data, (int)name.len};
    for (int i = 0; i < to.decl->dims; i++) vec_push(sized->args, vl_member(at, vl_member(at, lb_name(at, from), str_from("size")), str_from(axes[i])));
    stmt *const local = lb_local(at, made, to, sized);
    local->remade = true;
    vec_push(all, local);
    expr *const into = lb_expr(E_INDEX, at), *const given = lb_expr(E_INDEX, at);
    into->object = lb_name(at, made);
    given->object = lb_name(at, from);
    into->lhs = lb_name(at, cell);
    given->lhs = lb_name(at, cell);
    stmt *const each = lb_stmt(S_FOREACH, at);
    each->name = cell;
    each->name_at = at;
    each->value = lb_name(at, from);
    each->remade = true;
    each->then_stmt = lb_set(at, into, given);
    vec_push(all, each);
    stmt *const back = lb_stmt(S_RETURN, at);
    back->value = lb_name(at, made);
    vec_push(all, back);
    return lb_block(at, &all);
}

// The code of PurrRemade<From, To>, for the two types it's for: `To { a = from.a, ... }`, and of a T? its value where
// there's one. Of anything else it's `return from;`, which makes it a `To` as any line does
static stmt *remade_body(const type from, const type to, const loc at)
{
    if (to.kind == TY_GRID) return remade_grid(to, at);
    stmts_of all = {0};
    stmt *back = lb_stmt(S_RETURN, at);
    if (is_kept(from) || is_box(to) || (to.kind != TY_OPTIONAL && to.kind != TY_STRUCT)) {
        back->value = lb_name(at, str_from("from"));
        back->value->taken = true;
        vec_push(all, back);
        return lb_block(at, &all);
    }
    if (to.kind == TY_OPTIONAL) {
        back->value = lb_expr(E_DEFAULTED, at);
        back->value->lhs = lb_name(at, str_from("from"));
        back->value->taken = true;
        stmt *none = lb_stmt(S_RETURN, at);
        none->value = lb_expr(E_NULL, at);
        vec_push(all, lb_if(lb_binary(at, T_EQ, lb_name(at, str_from("from")), lb_expr(E_NULL, at)), none, NULL));
        vec_push(all, back);
        return lb_block(at, &all);
    }
    expr *made = lb_expr(E_LITERAL, at);
    made->name = to.decl->name;
    made->made_type = to.decl;
    for (int i = 0; i < to.decl->fields.count; i++) {
        const str name = to.decl->fields.items[i].name;
        const field_init one = {.name = name, .at = at, .value = vl_member(at, lb_name(at, str_from("from")), name)};
        if (!to.decl->fields.items[i].hidden) vec_push(made->inits, one);
    }
    back->value = made;
    vec_push(all, back);
    return lb_block(at, &all);
}

// ...and that of PurrRemadeOr<From, To, Error>: `if (from is Error why) fail why; return from!;`, with `error` From's
static stmt *remade_or_body(const type error, const type to, const loc at)
{
    stmts_of all = {0};
    type_ref *const written = NEW(type_ref);
    written->known = error;
    written->at = written->name_at = at;
    expr *const failed = lb_expr(E_IS, at);
    failed->lhs = lb_name(at, str_from("from"));
    failed->pattern = str_from("Error");
    failed->pattern_at = failed->pattern_qual_at = at;
    failed->pattern_ref = written;
    failed->binding = lb_local(at, str_from("why"), error, NULL);
    stmt *const fails = lb_stmt(S_FAIL, at);
    fails->value = lb_name(at, str_from("why"));
    fails->value->taken = true;
    vec_push(all, lb_if(failed, fails, NULL));
    if (to.kind == TY_VOID) return lb_block(at, &all);
    stmt *const back = lb_stmt(S_RETURN, at);
    back->value = lb_expr(E_DEFAULTED, at);
    back->value->lhs = lb_name(at, str_from("from"));
    back->value->taken = true;
    vec_push(all, back);
    return lb_block(at, &all);
}

// The function that makes a `to` of a `from`, which is the same but for what of it is kept as objects
static decl *remake_of(checker *c, const type from, const type to, const loc at)
{
    const bool fails = from.kind == TY_FAILABLE;
    const type args[3] = {from, fails ? wrapped_value(to) : to, fails ? wrapped_error(to) : T_VOID_};
    decl *const fn = generic_instance(c, fails ? c->prog->object_remake_or : c->prog->object_remake, args, at, 0);
    if (!fn) return NULL;
    if (!fn->generic_placed) fn->body = fails ? remade_or_body(wrapped_error(from), args[1], at) : remade_body(from, to, at);
    place_generic_instance(c, fn);
    return fn;
}

// The match's result is written outside the match: once the code is checked, what gives the plain value of each field of it
static void result_values(checker *c)
{
    for (int i = 0; c->prog->objects && i < c->prog->result_marks.count; i++) {
        struct field_mark *const mark = &c->prog->result_marks.items[i];
        const field *f = &mark->component->fields.items[mark->field];
        const type held = is_stored_optional(f->type) ? f->type.decl->fields.items[0].type : f->type, plain = valued(c, held, mark->at);
        if (!holds_objects(held)) continue;
        mark->values = remake_of(c, held, plain, mark->at);
        if (builds(c->prog)) mark_json(c->prog, plain, false);
    }
}

// The fields that an object made as its type says is made with, each in the one before it
typedef struct field_walk {
    VEC(const field *) on, done;
} field_walk;

static bool field_ends(field_walk *w, const field *f);

static bool fields_end(field_walk *w, const decl *d, const expr *literal)
{
    for (int i = 0; i < d->fields.count; i++) {
        bool said = false;
        for (int k = 0; literal && k < literal->inits.count; k++) said |= str_eq(literal->inits.items[k].name, d->fields.items[i].name);
        if (!said && !field_ends(w, &d->fields.items[i])) return false;
    }
    return true;
}

static bool makes_endless(const expr *e, const void *with)
{
    return e->kind == E_LITERAL && e->type_decl && !fields_end((field_walk *)(uintptr_t)with, e->type_decl, e);
}

static bool field_ends(field_walk *w, const field *f)
{
    for (int i = 0; i < w->on.count; i++) if (w->on.items[i] == f) return false;
    for (int i = 0; i < w->done.count; i++) if (w->done.items[i] == f) return true;
    vec_push(w->on, f);
    type of = f->type;
    while (of.kind == TY_ARRAY) of = array_element(of);
    const bool in = of.kind == TY_STRUCT && !of.decl->optional_of && (always_object(of.decl) || !of.decl->is_shared);
    const bool ends = f->default_value && f->default_value->kind != E_DEFAULT ? !find_in_expr(f->default_value, makes_endless, w)
        : !in || fields_end(w, of.decl, NULL);
    w->on.count--;
    vec_push(w->done, f);
    return ends;
}

// An object whose class has one of its own kind made with each, which no machine has room for
static void endless_objects(const program *prog)
{
    field_walk w = {0};
    for (int i = 0; prog->objects && i < prog->structs.count; i++) {
        const decl *const d = prog->structs.items[i];
        for (int k = 0; d->is_object && k < d->fields.count; k++) {
            const field *const f = &d->fields.items[k];
            if (field_ends(&w, f)) continue;
            diag_error_rule(f->at, "a new '" STR_FMT "' makes another in '" STR_FMT "', without end", STR_ARG(d->name), STR_ARG(f->name));
            diag_note("leave '" STR_FMT "' empty at first", STR_ARG(f->name));
            return;
        }
    }
}

// The checked expression `e` as what `fn`, a function of the checker's own, makes of it: a `want`
static type made_by_call(checker *c, expr *e, decl *fn, const type want)
{
    expr *held = NEW(expr);
    *held = *e;
    moved_expr(c, e, held);
    held->prechecked = true;
    *e = *lb_expr(E_CALL, held->at);
    e->end = held->end;
    e->name = fn->name;
    e->call = CALL_FUNCTION;
    e->method = fn;
    e->names_taken = true;
    e->type_decl = held->type_decl; // (A component that Spawn or Add is given: which)
    vec_push(e->args, held);
    vec_push(e->arg_want, held->type);
    decl *const from = reading_code(c);
    if (from) {
        const call_site site = {from, fn, e, c->parallel != NULL, c->compare != NULL, c->in_sanitize, c->in_extrapolate,
                                false, c->loop_depth > 0 || c->loop_header > 0};
        vec_push(c->calls, site);
    }
    e->prechecked = true;
    return e->type = want;
}

// The checked expression `e`, a struct or a T?, as the type `want`, which is the same but for what of it is kept as objects
static type remade(checker *c, expr *e, const type want)
{
    decl *const fn = remake_of(c, e->type, want, e->at);
    return fn ? made_by_call(c, e, fn, want) : (e->type = T_ERR);
}

// The checked expression `e`, a plain value of a class that keeps objects in the match (valued), as one that does: for its
// methods and its properties, which are of that one
static type whole_again(checker *c, expr *e)
{
    const type t = e->type;
    if (t.kind != TY_STRUCT || !t.decl || !t.decl->values_of) return t;
    return remade(c, e, (type){TY_STRUCT, t.decl->values_of, t.of});
}

// Before the first line of a worker's or a command's code: an object of each plain value it's given, where its code keeps
// one there or in it
static void objects_on_entry(checker *c, decl *code, stmt *body, const bool command)
{
    if (!c->prog->objects || !body || body->kind != S_BLOCK) return;
    const decl *payload = command ? code->params.items[0].type.decl : NULL;
    if (command && (code->params.items[0].type.kind != TY_EVENT || !code->params.items[0].command_payload || !payload)) return;
    stmts_of all = {0};
    const int count = command ? payload->fields.count : code->params.count;
    for (int i = 0; i < count; i++) {
        param *const p = command ? NULL : &code->params.items[i];
        const field *const f = command ? &payload->fields.items[i] : NULL;
        const type_ref *const r = p ? p->type_ref : f->type_ref;
        const type given = p ? p->type : read_type(f->type);
        if (!r || !given.decl) continue;
        const loc at = p ? p->name_at : f->at;
        const str name = p ? p->name : f->name;
        c->on_entry = true;
        const type own = resolve_type(c, r, PLACE_LOCAL, at);
        c->on_entry = false;
        if (own.kind == TY_ERROR || same_type(own, given) || !same_but_kept(own, given)) continue;
        expr *value;
        sb text = {0};
        sb_printf(&text, "purr_given_" STR_FMT, STR_ARG(name));
        const str given_name = {text.data, (int)text.len};
        if (p) {
            p->outside_name = p->name;
            p->name = given_name;
            value = lb_name(at, p->name);
            value->taken = true;
        } else value = vl_member(at, lb_name(at, code->params.items[0].name), name);
        stmt *const local = lb_local(at, p ? name : given_name, own, value);
        if (!p) local->called = name;
        if (own.kind == TY_GRID) {
            local->is_mut = false; // As the one it's given
            local->remade = true;
        }
        vec_push(all, local);
    }
    if (!all.count) return;
    for (int i = 0; i < body->stmts.count; i++) vec_push(all, body->stmts.items[i]);
    body->stmts.items = all.items;
    body->stmts.count = all.count;
    body->stmts.cap = all.cap;
}

// `async void Later(mut List<int> x)`: in a language with objects the task has a name for the object it's handed, as any
// code has, and the caller's line goes on beside it. So what it's handed is only read, and `x` is a local that names it,
// `mut var x = purr_given_x;`, which the task keeps from one step to the next. Each time the game is compiled, before its
// code is checked. (A plain value by `ref`, which no async code of C# can take, stays an error). An operator of a class that
// changes what it's handed, `Fee operator +(mut Fee a, Fee b) { a.cents += b.cents; return a; }`, has a local for it as well
static void task_names(const checker *c, decl *fn)
{
    if (!in_objects(c) || !fn->body || fn->body->kind != S_BLOCK) return;
    stmts_of all = {0};
    for (int i = 0; i < fn->params.count; i++) {
        param *p = &fn->params.items[i];
        if ((p->mode != PARAM_MUT && !p->names_object) || p->is_out) continue;
        if (!is_collection(p->type) && !is_kept(p->type) && (p->type.kind != TY_STRUCT || !object_class(c->prog, p->type.decl))) continue;
        sb text = {0};
        sb_printf(&text, "purr_given_" STR_FMT, STR_ARG(p->name));
        const str given = {text.data, (int)text.len};
        stmt *local = lb_local(p->name_at, p->name, (type){0}, lb_name(p->name_at, given));
        local->typed = false;
        vec_push(all, local);
        p->mode = PARAM_READ;
        p->name = given;
    }
    if (!all.count) return;
    for (int i = 0; i < fn->body->stmts.count; i++) vec_push(all, fn->body->stmts.items[i]);
    fn->body->stmts.items = all.items;
    fn->body->stmts.count = all.count;
    fn->body->stmts.cap = all.cap;
}
