// Objects kept by reference (program.objects). In C#, GDScript and TypeScript a list, a map, an array or an instance of a
// class is an object: `a = b` gives it a second name, and a change through one shows through the other. Purr's own are
// values. Where an object can really be in two places it goes in a store (shared_check.inc) and every place that has it
// keeps its number, so both languages mean the same by the same line. Everywhere else it stays the value it is, and costs
// what it did.
//
// A place that keeps objects has another type than one that keeps values:
//  - of a class, the struct's own twin (decl.value_of): the same fields and methods, read again from its text, declared as
//    `shared struct` declares one. It's made where a place first needs it.
//  - of a collection, which has no declaration to have a twin of, a box: `PurrKept<List<int>>`, a shared struct of one
//    field, `value` (OBJECTS_PRELUDE_PATH). What the code does with the list is done to `value`: `bag.items.Add(1)` is
//    `bag.items.value.Add(1)`, which changes the one list everybody has.
// Only this file knows of either. The code is written, and its messages are said, with the type as it's written.
//
// The rules, all of them:
//  - An object put in a place is the same object: the number is copied.
//  - A value nobody has a name for yet (a list written out, what a call made) becomes a new object where a place takes it.
//  - An object read where a plain value goes (a built-in's argument, a loop, `.Copy()`) is what's in it now.
//  - What comes from outside the match or goes out of it (an input, a command) is a value: numbers mean nothing there.

// A function's parameter is one more name of the object it's handed, as everything else is: `mut List<int> x` says no more
// than that the code changes the list, which every name of it shows. Only where the code puts another object in `x` itself
// is that `mut` the caller's own place (C#'s `ref`), which takes the new one.
typedef struct replaced_search {
    const program *prog;
    str name; // The parameter's
} replaced_search;

static bool param_named_replaced(const program *prog, const str routine, const int index)
{
    for (int i = 0; i < prog->replaced_params.count; i++) {
        const replaced_param *p = &prog->replaced_params.items[i];
        if (p->index == index && str_eq(p->routine, routine)) return true;
    }
    return false;
}

// Whether what a Func with `count` arguments is can put another object in argument `index`, the caller's own place then
static bool callable_replaces(const program *prog, const int count, const int index)
{
    for (int i = 0; i < prog->replacing_values.count; i++) {
        const replaced_param *const p = &prog->replacing_values.items[i];
        if (p->index == index && p->function == count) return true;
    }
    return false;
}

// Whether a call of `name` can be of a function a field, a parameter or a local has
static bool calls_value(const program *prog, const str name)
{
    bool routine = false;
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *const d = prog->decls.items[i];
        for (int k = 0; k < d->fields.count; k++) if (str_eq(d->fields.items[k].name, name)) return true;
        routine |= (d->kind == DECL_FUNCTION || d->kind == DECL_GENERIC) && str_eq(d->name, name);
        for (int k = 0; k < d->methods.count; k++) routine |= str_eq(d->methods.items[k]->name, name);
        for (int k = 0; k < d->generic_methods.count; k++) routine |= str_eq(d->generic_methods.items[k]->name, name);
    }
    return !routine;
}

static bool replaces_name(const expr *e, const void *with)
{
    const replaced_search *s = with;
    if (e->kind != E_CALL && e->kind != E_METHOD) return false;
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (!a || a->kind != E_NAME || !str_eq(a->name, s->name)) continue;
        if (a->is_out || param_named_replaced(s->prog, e->name, i)) return true;
        if (callable_replaces(s->prog, e->args.count, i) && calls_value(s->prog, e->name)) return true;
    }
    return false;
}

static void assigns_name(const stmt *s, void *with)
{
    str *name = with;
    if (name->ptr && s->kind == S_ASSIGN && s->target && s->target->kind == E_NAME && str_eq(s->target->name, *name)) name->ptr = NULL;
}

static void passes_nothing(const expr *e, void *with)
{
    (void)e;
    (void)with;
}

// Whether `body` puts another object in its parameter `name`, or hands it to code that does
static bool param_replaced(const program *prog, const stmt *body, const str name)
{
    if (!body) return false;
    str assigned = name;
    each_in_stmt(body, &(each_in){.expr = passes_nothing, .stmt = assigns_name, .with = &assigned});
    return !assigned.ptr || find_in_stmt(body, replaces_name, &(replaced_search){prog, name});
}

static bool note_replaced(program *prog, const decl *m)
{
    bool found = false;
    for (int i = 0; m->body && i < m->params.count; i++) {
        const param *p = &m->params.items[i];
        if (p->mode != PARAM_MUT || param_named_replaced(prog, m->name, i)) continue;
        if (!p->is_out && !p->place && !param_replaced(prog, m->body, p->name)) continue;
        const replaced_param one = {m->name, i, m->owner || m->kind == DECL_METHOD ? 0 : m->params.count};
        vec_push(prog->replaced_params, one);
        found = true;
    }
    return found;
}

// The functions and lambdas the game has as values, `rules.first = Swap;`, that put another object in a parameter of theirs:
// a Func with as many can be any of them (callable_replaces)
static void note_replacing_value(const expr *e, void *with)
{
    program *const prog = with;
    for (int i = 0; e->lambda && i < e->lambda_params.count; i++) {
        const replaced_search search = {prog, e->lambda_params.items[i].name};
        if (e->lambda_params.items[i].mode != PARAM_MUT || callable_replaces(prog, e->lambda_params.count, i)) continue;
        if (e->lambda_params.items[i].place || find_in_expr(e->lambda_body, replaces_name, &search)) vec_push(prog->replacing_values, ((replaced_param){{0}, i, e->lambda_params.count}));
    }
    const str name = e->kind == E_NAME ? e->name : e->kind == E_MEMBER ? e->member : (str){0};
    for (int i = 0; name.len && i < prog->replaced_params.count; i++) {
        const replaced_param *const p = &prog->replaced_params.items[i];
        if (p->function && str_eq(p->routine, name) && !callable_replaces(prog, p->function, p->index)) vec_push(prog->replacing_values, *p);
    }
}

static void passes_no_line(const stmt *s, void *with)
{
    (void)s;
    (void)with;
}

static bool note_replacing_values(program *prog)
{
    const int before = prog->replacing_values.count;
    const each_in each = {.expr = note_replacing_value, .stmt = passes_no_line, .with = prog};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *const d = prog->decls.items[i];
        each_in_stmt(d->body, &each);
        for (int k = 0; k < d->fields.count; k++) each_in_expr(d->fields.items[k].default_value, &each);
        for (int k = 0; k < d->methods.count; k++) each_in_stmt(d->methods.items[k]->body, &each);
        for (int k = 0; k < d->generic_methods.count; k++) each_in_stmt(d->generic_methods.items[k]->body, &each);
    }
    return prog->replacing_values.count > before;
}

static bool is_kept(type t);
static bool is_value_of_object(type t);

// The parameter `p` of `m`, whose type is known now: a name of an object is no place of the caller's
static void param_of_object(const checker *c, const decl *m, param *p)
{
    if (!c->prog->objects || (p->mode != PARAM_MUT && !p->stays) || p->is_out) return;
    if (is_kept(p->type)) {
        if (p->place || param_replaced(c->prog, m->body, p->name)) return;
        // (A Func's own function, which is handed what it is first)
        if (m->generated_callable && !m->body && callable_replaces(c->prog, m->params.count - 1, (int)(p - m->params.items) - 1)) return;
        p->mode = PARAM_READ;
        p->names_object = true;
    } else if (is_value_of_object(p->type) && m->body) {
        ((decl *)m)->object_takes = true;
    }
}

// Once the files are read, before any type is: which structs are classes, whose instances are objects
static void objects_begin(program *prog)
{
    objects_plain(prog);
    if (!prog->objects) return;
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (note_replaced(prog, d)) more = true;
            for (int k = 0; k < d->methods.count; k++) if (note_replaced(prog, d->methods.items[k])) more = true;
            for (int k = 0; k < d->generic_methods.count; k++) if (note_replaced(prog, d->generic_methods.items[k])) more = true;
        }
        if (!more && prog->replaced_params.count) more = note_replacing_values(prog);
    }
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind == DECL_GENERIC && d->unit && d->unit->src && strcmp(d->unit->src->path, OBJECTS_PRELUDE_PATH) == 0) {
            *(str_eq_c(d->name, "PurrRemade") ? &prog->object_remake : str_eq_c(d->name, "PurrWhole") ? &prog->object_whole : str_eq_c(d->name, "PurrParts") ? &prog->object_parts : str_eq_c(d->name, "PurrEntry") ? &prog->object_entry : &prog->object_remake_or) = d;
        }
        if (d->kind != DECL_STRUCT && d->kind != DECL_GENERIC_STRUCT) continue;
        if (d->unit && d->unit->src && strcmp(d->unit->src->path, OBJECTS_PRELUDE_PATH) == 0) {
            if (d->kind == DECL_STRUCT) {
                prog->object_constants = d;
                continue;
            }
            if (str_eq_c(d->name, "PurrRowMaybe")) {
                prog->object_maybe = d;
                continue;
            }
            d->is_object = d->is_box = true;
            prog->object_box = d;
        } else if (object_class(prog, d)) {
            d->is_class = true;
        }
    }
}

static bool is_box(const type t)
{
    return t.kind == TY_STRUCT && t.decl && t.decl->is_box;
}

// What a new box is made with (new_object), or `e` where it's something else
static const expr *unboxed(const expr *e)
{
    return e->kind == E_LITERAL && is_box(e->type) && e->inits.count == 1 ? e->inits.items[0].value : e;
}

// Whether a `t` is the number of an object: a box, or a class's twin
static bool is_kept(const type t)
{
    return t.kind == TY_STRUCT && t.decl && t.decl->is_object;
}

static bool is_collection(const type t)
{
    return t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET || t.kind == TY_ARRAY;
}

// Whether a plain `t` is an object in its language
static bool is_value_of_object(const type t)
{
    return is_collection(t) || (t.kind == TY_STRUCT && t.decl && t.decl->is_class && !t.decl->is_object);
}

// The plain value of an object: what a box has in it, or the class's own struct
static type unkept(const type t)
{
    return t.decl->is_box ? t.decl->fields.items[0].type : (type){TY_STRUCT, t.decl->value_of, t.of};
}

static bool same_value(const type a, const type b) { return a.kind == b.kind && a.decl == b.decl; }

static type check_expr_want_any(checker *c, expr *e, type stored, bool checked);
static type check_expr_want_checked(checker *c, expr *e, type want, bool checked);
static decl *struct_instance(checker *c, decl *g, const type *args, loc at, bool probe, decl *value_of, decl *values_of);
static type valued(const checker *c, type t, loc at);
static type whole(const checker *c, type t, loc at);
static type remade(checker *c, expr *e, type want);
static type whole_again(checker *c, expr *e);
static bool holds_objects(type t);
static void outside_fields(checker *c);
static void result_values(checker *c);
static void endless_objects(const program *prog);
static void input_fields(checker *c, decl *input);
static type input_object_read(expr *e, field *f, type input);
static void input_sent(expr *e);
static void input_on_entry(const decl *input, stmt *body);
static void input_filled(checker *c, decl *input);
static void literal_of_values(checker *c, expr *e, type want);
static void objects_on_entry(checker *c, decl *code, stmt *body, bool command);
static bool local_code(const checker *c);
static bool copies_objects(const checker *c);

// The type of a place that keeps a `t` as an object
static type kept_type(const checker *c, const type t, const loc at)
{
    if (t.kind == TY_OPTIONAL) return optional_type(c, kept_type(c, t.decl->fields.items[0].type, at), at);
    if (!is_value_of_object(t) || !c->prog->object_box) return t;
    if (t.kind == TY_STRUCT) {
        decl *g = t.decl->generic_of ? (decl *)t.decl->generic_of : t.decl;
        decl *twin = struct_instance((checker *)c, g, t.decl->type_args.items, at, false, t.decl, NULL);
        return twin ? (type){TY_STRUCT, twin, t.of} : T_ERR;
    }
    const type args[1] = {{t.kind, t.decl, NULL}};
    decl *box = struct_instance((checker *)c, c->prog->object_box, args, at, false, NULL, NULL);
    if (!box) return T_ERR;
    if (box->name.len > 8 && memcmp(box->name.ptr, "PurrKept", 8) == 0) { // What messages say of it: the collection, as it's written
        sb shown = {0};
        sb_put(&shown, type_name(t));
        box->name = box->qualified = (str){shown.data, (int)shown.len};
    }
    return (type){TY_STRUCT, box, t.of};
}

// The code whose text this is
static const decl *object_code(const checker *c) { return c->signing ? c->signing : c->method; }

// Whether another program calls `m` with values of its own, and no world
static bool native_code(const decl *m) { return m && attribute_named(m, "Native"); }

// Whether `m` makes no object of the match's: [Native] code has none, and a cached result is found again by what it is
static bool plain_code(const decl *m) { return m && (m->is_cached || native_code(m)); }

// Whether what `m` is handed, and gives, is a copy by what it is: it runs outside the match, or for more than one call of it
static bool takes_copies(const decl *m) { return m->is_worker || m->is_extern || plain_code(m); }

// Whether what is being read is of a value that goes into the match or out of it, which has plain values (objects_values.inc):
// a command's fields, what a worker, C or [Native] code takes and gives
static bool outside_match(const checker *c)
{
    const decl *d = c->declaring;
    if (d && (d->values_of || (d->kind == DECL_EVENT && d->is_command))) return true;
    return c->signing && takes_copies(c->signing);
}

// Whether `m` is an Interpolate, which gives a view what's between two ticks: no property of that name
static bool gives_between(const decl *m) { return !m->accessor && str_eq_c(m->name, "Interpolate"); }

// Whether `m` is code of a class that takes and gives plain values of it: its Interpolate, which gives a view what's between
// two ticks, and an operator of the plain value, for what the build works out, a constant's value. (The operator that a match
// uses is the twin's, which is handed the objects)
static bool value_code(const checker *c, const decl *m)
{
    if (!m || !m->owner || (!m->is_operator && !gives_between(m))) return false;
    const type own = {TY_STRUCT, (decl *)m->owner, NULL};
    return is_value_of_object(own) && c->prog->objects;
}

// Whether a type written at `place` can keep objects
static bool keeps_objects(const checker *c, const type_place place)
{
    if (!c->prog->object_box) return false;
    if (c->keeps_constant) return true;
    if (place == PLACE_CONST || place == PLACE_ASSET || place == PLACE_ALIAS || place == ARG_KEY || place == ARG_CELL) return false;
    if (c->on_entry || c->keeps_all) return true;
    if (outside_match(c)) return false;
    const decl *m = object_code(c);
    return !m || !(value_code(c, m) || gives_between(m) || plain_code(m));
}

// Whether the objects of `t` have to be in a store, as the game's own files say they're objects, and not for a comparison only: a
// place that can't have one then is an error
static bool must_store(const checker *c, const type t) { return c->prog->objects_said && (is_value_of_object(t) || t.kind == TY_GRID); }

// `place` is of a type whose objects are in a store, and is one that can't have them: what it is, and what to write
static type cant_keep(const checker *c, const type t, const type_place place, const loc at)
{
    const decl *m = object_code(c);
    const char *what = place == ARG_CELL ? "a grid"
        : native_code(m) ? "[Native] code" : "this place";
    diag_error_rule(at, "%s can't hold this %s, because another place has it too", what, type_name(t));
    diag_note_host(at, copy_word(t));
    return T_ERR;
}

// Whether the checked grid `e` goes into a second place, as the grid it is in the first: said, as a grid is always in one
static bool second_grid(const checker *c, const expr *e)
{
    if (e->type.kind != TY_GRID || e->copied || !must_store(c, e->type) || fresh_grid(e, false)) return false;
    diag_error_rule(e->at, "two places can't have one grid");
    diag_note_host(e->at, copy_word(e->type));
    return true;
}

// What a `place` keeps of a `t`, which is all but the number of an object in it already
static type kept_part(const checker *c, const type t, const type_place place, const loc at)
{
    if (!is_value_of_object(t) || (outside_match(c) && !c->on_entry) || !(c->keeps_all || objects_unit(c->prog, c->unit))) return t;
    if (place == PLACE_CONST && !c->keeps_constant) return t; // What the build has of it (objects_constants.inc)
    if (place == PLACE_ALIAS) return t; // A name of the type: what keeps one is where that's written
    if (place == PLACE_ASSET) return t; // The build's own, which nothing changes
    if (object_plain_list(t)) return t;
    if (place == ARG_KEY) return t; // (None can be one, which is said where the map is made)
    if (keeps_objects(c, place)) return kept_type(c, t, at);
    const decl *m = object_code(c);
    if (value_code(c, m) || (m && m->is_cached)) return t;
    return must_store(c, t) ? cant_keep(c, t, place, at) : t;
}

// The type `t` for a `place`: what it keeps of it, and of each part of it. Of a type written out the parts are that already.
// An alias names one, and a `var` takes one from its value, whose parts can be plain
static type kept_here(const checker *c, const type t, const type_place place, const loc at)
{
    if (!c->prog->objects || !t.decl) return t;
    type now = t;
    if (is_kept(t)) { // One already: what's in it, which as the game's structs are still being read may have no type yet
        if (unkept(t).kind == TY_ERROR) return t;
        const type in = kept_here(c, unkept(t), place, at);
        return in.kind == TY_ERROR || is_kept(in) ? in : same_value(in, unkept(t)) ? t : kept_type(c, in, at);
    }
    if (t.kind == TY_OPTIONAL) return optional_type(c, kept_here(c, t.decl->fields.items[0].type, place, at), at);
    if (t.kind == TY_LIST || t.kind == TY_ARRAY || t.kind == TY_MAP) {
        const int value = t.kind == TY_MAP ? 1 : 0;
        const type held = type_inside(t, t.decl->fields.items[value].type), in = kept_here(c, held, place, at);
        if (in.kind == TY_ERROR) return T_ERR;
        if (in.decl != held.decl) {
            now = value ? map_of(c->prog, t.decl->fields.items[0].type, in, false)
                : t.kind == TY_LIST ? list_of(c->prog, in) : array_of(c->prog, in, t.decl->array_length, at);
            if (t.kind == TY_ARRAY && t.decl->named) now.decl->named = true;
        }
    } else if (t.kind == TY_STRUCT && t.decl->generic_of && t.decl->type_args.count) {
        const int count = t.decl->type_args.count;
        const type_place held = place == ARG_CELL ? ARG_ELEMENT : place; // A cell is a struct, whose own fields keep objects
        type *const args = arena_alloc((size_t)count * sizeof *args);
        bool other = false;
        for (int i = 0; i < count; i++) {
            args[i] = kept_here(c, t.decl->type_args.items[i], held, at);
            if (args[i].kind == TY_ERROR) return T_ERR;
            other |= args[i].decl != t.decl->type_args.items[i].decl;
        }
        decl *const d = other ? struct_instance((checker *)c, t.decl->generic_of, args, at, false, NULL, NULL) : t.decl;
        if (!d) return T_ERR;
        now = (type){TY_STRUCT, d, t.of};
    }
    return kept_part(c, now, place, at);
}

// The checked expression `e` has moved to `to`, and something else is where it was: what was noted of it is of `to`
static void moved_expr(checker *c, const expr *e, expr *to)
{
    for (int i = c->calls.count - 1; i >= 0; i--) {
        if (c->calls.items[i].call == e) c->calls.items[i].call = to;
    }
    for (int i = c->task_calls.count - 1; i >= 0; i--) {
        if (c->task_calls.items[i].call == e) c->task_calls.items[i].call = to;
    }
    for (int i = c->prog->io_calls.count - 1; i >= 0; i--) {
        if (c->prog->io_calls.items[i] == e) c->prog->io_calls.items[i] = to;
    }
}

// The checked expression `e`, a plain value nobody has a name for, as a new object of the type `kept`
static bool gives_entities(type t);
static void note_give(const checker *c, const void *to, str field, const expr *value, const expr *under);
static type new_object(checker *c, expr *e, const type kept)
{
    c->prog->uses_text = true; // Made in the scratch area, and then the match's own
    decl *d = kept.decl;
    if (!d->is_box && e->kind == E_LITERAL && !e->of_value) { // Row { count = 1 }: written out, so it's made as one
        for (int i = 0; i < e->inits.count; i++) {
            field_init *init = &e->inits.items[i];
            if (!init->field) continue;
            init->field = &d->fields.items[init->field - e->type_decl->fields.items];
            init->field->code_writes = true;
        }
        e->type_decl = d;
        return e->type = kept;
    }
    expr *held = NEW(expr);
    *held = *e;
    moved_expr(c, e, held);
    memset(e, 0, sizeof *e);
    e->kind = E_LITERAL;
    e->at = held->at;
    e->end = held->end;
    e->name = d->name;
    e->type_decl = d;
    e->type = kept;
    e->prechecked = true;
    e->of_value = !d->is_box;
    const field_init value = {.name = d->is_box ? d->fields.items[0].name : str_from(""), .at = held->at, .value = held,
                              .field = d->is_box ? &d->fields.items[0] : NULL};
    vec_push(e->inits, value);
    if (d->is_box && gives_entities(held->type)) note_give(c, d, value.name, held, NULL); // ...which any list of its type can be
    // (Of a box it says that code changes what is in one where it is: kept_list_alone)
    for (int i = 0; !d->is_box && i < d->fields.count; i++) d->fields.items[i].code_writes = true;
    return kept;
}

// The type of a list that stays in its code (stays.h), which would be an object by the type `t` it's written with: what's in it is
// what it would be. `stays` is false from here on where it's no list, map or set
static type plain_type(const type t, bool *stays)
{
    type in = is_kept(t) ? unkept(t) : t;
    in.of = t.of; // (which entities are in it)
    *stays = is_kept(t) && (in.kind == TY_LIST || in.kind == TY_MAP || in.kind == TY_SET);
    return *stays ? in : t;
}

// What such a list is given: an object of the match's would be copied there, where its language has one more name of it
static void must_be_new(expr *e)
{
    e->for_plain = true;
    if (e->kind == E_CONDITIONAL) must_be_new(e->lhs), must_be_new(e->rhs);
}

static bool lost_object(const checker *c, const expr *e);
static type made_again(checker *c, expr *e, type want);
static bool same_but_kept(type a, type b);
static type open_object(checker *c, expr *e);

// The checked expression `e`, a plain `t`, for a place of the type `want`, which is the same but for what of it is kept as
// objects: made again as that
static type plain_again(checker *c, expr *e, type t, type want)
{
    if (t.kind != TY_OPTIONAL && want.kind == TY_OPTIONAL) want = wrapped_value(want);
    if (is_kept(want) || same_value(t, want)) return t;
    if (is_kept(t)) {
        if (!same_but_kept(t, want)) return t;
        t = open_object(c, e);
        if (same_value(t, want)) return t;
    }
    if (t.kind != TY_LIST && t.kind != TY_MAP && t.kind != TY_GRID && t.kind != TY_ARRAY && t.kind != TY_STRUCT && t.kind != TY_OPTIONAL) return t;
    if (holds_objects(want) && lost_object(c, e)) return T_ERR;
    const bool line = c->method || c->system || c->in_input; // A field's default and a constant have no line for a loop to be in
    return t.kind == TY_STRUCT || t.kind == TY_OPTIONAL || t.kind == TY_GRID || !line ? remade(c, e, want) : made_again(c, e, want);
}

// The checked expression `e`, a box, as what's in it, in place
static type open_box(checker *c, expr *e)
{
    expr *box = NEW(expr);
    *box = *e;
    moved_expr(c, e, box);
    const type t = box->type;
    memset(e, 0, sizeof *e);
    e->kind = E_MEMBER;
    e->taken = box->taken;
    e->at = box->at;
    e->end = box->end;
    e->object = box;
    e->member = t.decl->fields.items[0].name;
    e->field = &t.decl->fields.items[0];
    e->prechecked = true;
    if (box->kind == E_INDEX && box->object->type.decl && (box->object->type.kind == TY_LIST || box->object->type.kind == TY_MAP)
        && builds(c->prog)) box->object->type.decl->paths = true;
    e->type = unkept(t);
    e->type.of = t.of;
    return e->type;
}

// The checked expression `e`, an object, as the plain value it is now
static type open_object(checker *c, expr *e)
{
    if (e->for_plain && !e->copied && !e->taken) stays_given(c->prog, e->at);
    if (e->type.decl->is_box) return open_box(c, e);
    expr *object = NEW(expr);
    *object = *e;
    moved_expr(c, e, object);
    const type plain = unkept(object->type);
    memset(e, 0, sizeof *e);
    e->kind = E_LITERAL;
    e->taken = object->taken;
    e->at = object->at;
    e->end = object->end;
    e->name = plain.decl->name;
    e->type_decl = plain.decl;
    e->type = plain;
    e->prechecked = true;
    e->of_value = true;
    const field_init value = {.name = str_from(""), .at = object->at, .value = object};
    vec_push(e->inits, value);
    return plain;
}

static type kept_value(checker *c, expr *e, type t);
static type kept_operand(checker *c, expr *e, type t);

// Whether a type of the game's has the operator `op`, as a class or as a plain value
static bool has_operator(const type t, const tok_kind op)
{
    if (t.kind != TY_STRUCT || !t.decl || t.decl->is_box) return false;
    for (int i = 0; i < t.decl->methods.count; i++) {
        if (t.decl->methods.items[i]->is_operator && t.decl->methods.items[i]->op == op) return true;
    }
    return false;
}

// The operands of `op` (one of them, without `rhs`), where a type of the game's has it: what's new is an object first, as
// what a function is handed is. Purr's own code works on values, and so does what the build works out. (A field's default
// that names an object of the match's is worked out by the match.) Without `lhs`, that one is a place, a struct's, which `op=`
// changes
static void keep_operands(checker *c, const tok_kind op, expr *lhs, type *l, expr *rhs, type *r)
{
    // (A new one is no other: `Row { } == held` asks that too)
    const bool same = rhs && (op == T_EQ || op == T_NE) && (is_kept(*l) || is_kept(*r) || same_type(*l, *r)) && (l->kind == TY_STRUCT || is_collection(*l));
    if (!c->prog->objects || (!same && !has_operator(*l, op) && !(rhs && has_operator(*r, op)))) return;
    if (c->constants_only && !is_kept(*l) && !(rhs && is_kept(*r))) return;
    if (!objects_unit(c->prog, c->unit)) {
        if (lhs && is_kept(*l) && !is_box(*l)) *l = open_object(c, lhs);
        if (rhs && is_kept(*r) && !is_box(*r)) *r = open_object(c, rhs);
        return;
    }
    if (lhs) *l = kept_operand(c, lhs, *l);
    if (rhs) *r = kept_operand(c, rhs, *r);
}

static void share_property_place(expr *e);
static type binary_result(const program *prog, tok_kind op, type l, type r, loc at, decl **overload);

// `a += b` where `a` is an object whose class has the operator: `a = a + b`, another object, as in its language. The
// place `a` is found once. Whether it was one of those
static bool assign_operator(checker *c, stmt *s, const type target, type value)
{
    if (!is_kept(target) || !has_operator(target, compound_op(s->op))) return false;
    expr *now = NEW(expr);
    *now = *s->target;
    share_property_place(now->object);
    share_property_place(now->lhs);
    expr *sum = NEW(expr);
    sum->kind = E_BINARY;
    sum->at = s->at;
    sum->end = s->value->end;
    sum->op = compound_op(s->op);
    sum->lhs = now;
    sum->rhs = s->value;
    type held = target;
    keep_operands(c, sum->op, sum->lhs, &held, sum->rhs, &value);
    sum->type = binary_result(c->prog, sum->op, held, value, s->at, &sum->method);
    note_operator_call(c, sum->method, sum);
    s->op = T_ASSIGN;
    s->value = sum;
    if (sum->type.kind == TY_ERROR) return true;
    if (same_value(sum->type, unkept(target))) {
        new_object(c, sum, target); // (Purr's own code)
    } else if (!type_assignable(target, sum->type)) {
        diag_error_purr(s->value->at, "can't assign %s to %s", type_name(sum->type), type_name(target));
        note_conversion(target, sum->type);
    }
    return true;
}

static type check_conditional(checker *c, expr *e, type want_list, bool checked);
static bool untyped_list_side(const expr *e);

// What has the checked expression `e` for good, which every line that names it means: NULL when nothing has
static const char *lasting_place(const expr *e)
{
    for (; e; e = e->object) {
        if (e->kind != E_NAME && e->kind != E_MEMBER && e->kind != E_INDEX) return NULL;
        if (e->kind == E_NAME && e->bind == BIND_PARAM && e->param->lent) return e->param->lent;
        if (e->kind == E_NAME && e->bind == BIND_LOCAL && e->local && e->local->lent) return e->local->lent;
        if (e->mesh_part || (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_MESH)) return NULL; // `mesh.vertices` is another list each time
        if (e->bind == BIND_CONST) return "a constant";
        if (e->bind == BIND_ASSET) return e->constant->kind == DECL_CONST ? "a constant" : "an asset";
        if (e->kind == E_MEMBER && e->data_field) return "a data row";
        if (e->property) return NULL;
    }
    return NULL;
}

// Whether the checked expression `e`, a plain value, goes where the match keeps objects, though what has it has it for good
// and can't keep one: said, as a copy would be another object
static bool lost_object(const checker *c, const expr *e)
{
    while ((e->kind == E_DEFAULTED || e->kind == E_TRY) && !e->copied && !e->taken) e = e->lhs;
    if (e->copied || e->taken || local_code(c) || copies_objects(c)) return false; // (This machine's own code makes one of it, and so does Purr's)
    const char *of = lasting_place(e);
    if (!of) return false;
    const bool whole = e->kind == E_NAME, named = whole || e->kind == E_MEMBER;
    sb what = {0};
    if (named) sb_printf(&what, "'" STR_FMT "'", STR_ARG(whole ? e->name : e->member));
    else sb_printf(&what, "this %s", type_name(e->type));
    diag_error_rule(e->at, "%s is %s%s, so nothing else can hold it", what.data, whole ? "" : "in ", of);
    diag_note_host(e->at, copy_word(e->type));
    return true;
}

// An expression where an object goes, or a T? of one: `want`
static type check_expr_want_object(checker *c, expr *e, const type want, const bool checked)
{
    const type kept = want.kind == TY_OPTIONAL ? wrapped_value(want) : want;
    const type plain = unkept(kept);
    if (want.kind == TY_OPTIONAL && (e->kind == E_NULL || e->kind == E_DEFAULT)) return check_expr_want_any(c, e, want, checked);
    if (e->kind == E_CONDITIONAL) return e->type = check_conditional(c, e, want, checked); // Each side is one, or becomes one
    const bool written = e->kind == E_LIST || (e->kind == E_DEFAULT && kept.decl->is_box) || untyped_list_side(e);
    type t = check_expr_want_any(c, e, written ? plain : want, checked);
    if (t.kind == TY_OPTIONAL && want.kind == TY_OPTIONAL && !same_value(t, want) && same_but_kept(t, want)) return plain_again(c, e, t, want);
    if (!same_value(t, plain) && !is_kept(t) && t.kind != TY_OPTIONAL && same_but_kept(t, plain)) t = plain_again(c, e, t, plain);
    if (!same_value(t, plain)) return t;
    return lost_object(c, e) ? (e->type = T_ERR) : new_object(c, e, kept);
}

// Whether two types are the same but for which of their places keep objects: a List<Row> and one of Rows that are kept
static bool same_but_kept(type a, type b)
{
    if (is_kept(a)) a = unkept(a);
    if (is_kept(b)) b = unkept(b);
    if (a.kind != b.kind) return false;
    if (a.decl == b.decl) return true;
    if (!a.decl || !b.decl) return false;
    switch (a.kind) {
    case TY_ARRAY:
        if (a.decl->array_length != b.decl->array_length) return false;
        return same_but_kept(a.decl->fields.items[0].type, b.decl->fields.items[0].type);
    case TY_MAP:
        return same_but_kept(a.decl->fields.items[0].type, b.decl->fields.items[0].type)
            && same_but_kept(a.decl->fields.items[1].type, b.decl->fields.items[1].type);
    case TY_LIST:
    case TY_SET:
    case TY_GRID:
    case TY_OPTIONAL: return same_but_kept(a.decl->fields.items[0].type, b.decl->fields.items[0].type);
    case TY_STRUCT:
        if (a.decl->values_of) return same_but_kept((type){TY_STRUCT, a.decl->values_of}, b);
        if (b.decl->values_of) return same_but_kept(a, (type){TY_STRUCT, b.decl->values_of});
        if (!a.decl->generic_of || a.decl->generic_of != b.decl->generic_of) return same_type(a, b);
        for (int i = 0; i < a.decl->type_args.count; i++) {
            if (!same_but_kept(a.decl->type_args.items[i], b.decl->type_args.items[i])) return false;
        }
        return true;
    default: return same_type(a, b);
    }
}

static decl *generic_instance(checker *c, decl *g, const type *args, loc at, uint64_t objects);
static bool names_value(const checker *c, str name);
static bool untyped_arg(const expr *arg);

// Whether the call of `m` lends its parameter `p` the checked `arg`: a plain value that something has for good, an asset's or a
// data row's, which code that only reads it reads where it is. So it's not a copy, and a line there that keeps it is an error
static bool lends(const checker *c, const decl *m, const param *p, const expr *arg)
{
    if (!m->body || m->is_virtual || m->is_override || m->is_worker || m->is_async || m->is_cached || m->dispatch.count || m->takes_action) return false;
    if (p->mode != PARAM_READ || p->is_out || p->names_object || !p->type_ref || local_code(c) || copies_objects(c)) return false;
    return objects_unit(c->prog, m->unit) && is_kept(p->type) && !is_kept(arg->type) && same_but_kept(p->type, arg->type) && lasting_place(arg);
}

// Whether `name` is an asset, a constant, a data row or a parameter that's lent, or with a `part` of it named may be where one is
static bool names_lasting(const checker *c, const str name, const bool part)
{
    const param *own = find_param(c, name);
    const stmt *local = own ? NULL : find_local(c, name);
    const type t = own ? own->type : local ? local->type : (type){0};
    if (own || local) return (own && own->lent) || (local && local->lent) || (part && t.decl && t.decl->data_shape);
    decl *other;
    if (lookup(c->prog, c->unit, name, NAME_CONST, &other) || lookup(c->prog, c->unit, name, NAME_ASSET, &other)) return true;
    return part && !names_value(c, name) && !lookup(c->prog, c->unit, name, NAME_TYPE, &other);
}

// ...of what `e` says, which isn't checked yet
static bool may_last(const checker *c, const expr *e)
{
    if (prefab_name(c, e)) return false;
    const bool part = e->kind == E_MEMBER || e->kind == E_INDEX;
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) e = e->object;
    return e && e->kind == E_NAME && names_lasting(c, e->name, part);
}

// Whether the call `e`, whose arguments aren't checked yet, may lend one
static bool may_lend(const checker *c, const expr *e, const decl *m)
{
    if (!c->prog->objects || !objects_unit(c->prog, m->unit) || !m->body) return false;
    for (int i = 0; i < e->args.count; i++) if (may_last(c, e->args.items[i])) return true;
    return false;
}

// What has the checked `e` for good, a plain `t`, where a local that isn't changed names it: such a local is lent it too
static const char *lent_here(const checker *c, const expr *e, const type t)
{
    if (!c->prog->objects || !t.decl || !objects_unit(c->prog, c->unit) || local_code(c) || copies_objects(c) || holds_objects(t)) return NULL;
    return lasting_place(e);
}

// The version of `m` that the call `e` runs. Purr's own code, and a package's, changes the plain value it's handed: where
// that's an object of the match's, it's changed where it is, by a version of the code that has its number. NULL with the error
// said where there can't be one
static decl *version_called(checker *c, const expr *e, decl *m, const int *param_of)
{
    uint64_t objects = 0, kept = 0;
    const char *lent = NULL;
    for (int i = 0; c->prog->objects && i < e->args.count && param_of[i] < 64; i++) {
        const expr *arg = e->args.items[i];
        if (arg->is_out || untyped_arg(arg) || arg->type.kind == TY_ERROR || !lends(c, m, &m->params.items[param_of[i]], arg)) continue;
        objects |= (uint64_t)1 << param_of[i];
        lent = lasting_place(arg);
    }
    // A list that stays is a plain one, and here is an object: changed where it is, as in a package's code below
    for (int i = 0; c->prog->objects && m->stays && i < e->args.count && param_of[i] < 64; i++) {
        if (m->params.items[param_of[i]].stays && !untyped_arg(e->args.items[i]) && is_kept(e->args.items[i]->type)) kept |= (uint64_t)1 << param_of[i];
    }
    if (objects | kept) {
        objects |= kept;
        decl *made = generic_instance(c, m->generic_of ? m->generic_of : m, m->type_args.items, e->at, objects);
        for (int k = 0; made && k < made->params.count; k++) if (made->params.items[k].lent) made->params.items[k].lent = lent;
        return made;
    }
    if (!m->object_takes) return m;
    int handed = 0; // The last of them
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        const param *p = &m->params.items[param_of[i]];
        if (!p->type_ref || arg->is_out || untyped_arg(arg) || arg->type.kind == TY_ERROR) continue;
        if (p->mode == PARAM_MUT && is_value_of_object(p->type) && !same_type(p->type, arg->type) && same_but_kept(p->type, arg->type) && param_of[i] < 64) {
            objects |= (uint64_t)1 << param_of[i];
            handed = i;
        }
    }
    if (!objects) return m;
    if (!m->body || m->is_virtual || m->is_override || m->is_worker || m->dispatch.count) {
        diag_error_rule(e->at, "%s can't hold this %s, because another place has it too",
                   m->is_worker ? "a worker" : !m->body ? "C" : "a function with versions of its own", type_name(e->args.items[handed]->type));
        diag_note_host(e->at, copy_word(e->args.items[handed]->type));
        return NULL;
    }
    return generic_instance(c, m->generic_of ? m->generic_of : m, m->type_args.items, e->at, objects);
}

// Whether C is to change an object of the match's where it is, which `arg` is the plain value of: said
static bool object_to_c(const decl *m, const param *p, const expr *arg)
{
    if (!m->is_extern || p->mode != PARAM_MUT || p->is_out || arg->kind != E_LITERAL || !arg->of_value) return false;
    diag_error_rule(arg->at, "'" STR_FMT "' is C and can't change an object of the match's", STR_ARG(m->name));
    diag_note("hand it a local, then set the fields from that");
    return true;
}

static bool is_this(const expr *e, const void *with)
{
    (void)with;
    return e->kind == E_THIS;
}

// Whether a plain `t` is of a class with a method that says `this`, which can go on to have another name: `new Node().Put(leaf)`
// with `leaf.up = this` in it is called on an object
static bool says_itself(const type t)
{
    if (t.kind != TY_STRUCT || !is_value_of_object(t)) return false;
    for (int i = 0; i < t.decl->methods.count; i++) if (t.decl->methods.items[i]->body && find_in_stmt(t.decl->methods.items[i]->body, is_this, NULL)) return true;
    return false;
}

// The type `t` of the checked expression `e`, for a place that takes its type from it (`var x = ...`): an object is kept
// as one
static type kept_operand(checker *c, expr *e, const type t)
{
    if (!c->prog->objects) return t;
    const type kept = kept_here(c, whole(c, t, e->at), PLACE_LOCAL, e->at);
    if (kept.kind == TY_ERROR || same_type(kept, t)) return kept;
    return is_value_of_object(t) && is_kept(kept) && same_value(unkept(kept), t) ? new_object(c, e, kept) : check_expr_want_checked(c, e, kept, true);
}

// ...for a local that stays, `var near = Made();`
static type plain_value(checker *c, stmt *s, const type t)
{
    must_be_new(s->value);
    const type want = plain_type(kept_here(c, whole(c, t, s->value->at), PLACE_LOCAL, s->value->at), &s->stays);
    if (!s->stays) return kept_value(c, s->value, t);
    return same_type(want, t) ? t : check_expr_want_checked(c, s->value, want, true);
}

// ...that can change it, unlike an operator's operand: what something has for good would be another object there
static type kept_value(checker *c, expr *e, const type t)
{
    if (c->prog->objects && is_value_of_object(t) && is_kept(kept_here(c, whole(c, t, e->at), PLACE_LOCAL, e->at)) && lost_object(c, e)) return e->type = T_ERR;
    return kept_operand(c, e, t);
}

// ...for what a task gives, whose objects are the game's whichever code has the task (task_gives)
static type task_keeps(checker *c, expr *e, const type t)
{
    const bool before = c->keeps_all;
    c->keeps_all = true;
    const type kept = kept_value(c, e, t);
    c->keeps_all = before;
    return kept;
}

// Two types that are the same but for which of their places keep objects, where they'd have to be one: said, where they are
static bool kept_apart(const checker *c, const type a, const type b, const loc at)
{
    if (!c->prog->objects || !a.decl || !b.decl || same_type(a, b) || !same_but_kept(a, b)) return false;
    diag_error_rule(at, "one side here is an object and the other is new");
    diag_note("put the new one in a local first");
    return true;
}

// Whether some of what's in a `t` is kept as an object
static bool has_kept(type t)
{
    for (; t.decl; t = t.decl->fields.items[t.kind == TY_MAP ? 1 : 0].type) {
        if (is_kept(t)) return true;
        if (!is_collection(t) && t.kind != TY_OPTIONAL && t.kind != TY_FAILABLE) return false;
    }
    return false;
}

// The type of one value that comes from an `a` or from a `b`, which are the same but for what of them is kept as objects: what
// either has as an object is one in it, so an object of one of them goes on as itself, and what's new in the other is made one
static type kept_in_either(const checker *c, const type a, const type b, const loc at)
{
    if (same_type(a, b) || !a.decl || !b.decl || !same_but_kept(a, b)) return a;
    if (is_kept(a) || is_kept(b)) {
        const type of_a = is_kept(a) ? unkept(a) : a, of_b = is_kept(b) ? unkept(b) : b, in = kept_in_either(c, of_a, of_b, at);
        return is_kept(a) && same_value(in, of_a) ? a : is_kept(b) && same_value(in, of_b) ? b : kept_type(c, in, at);
    }
    const field *x = a.decl->fields.items, *y = b.decl->fields.items;
    switch (a.kind) {
    case TY_LIST: return list_of(c->prog, kept_in_either(c, type_inside(a, x[0].type), type_inside(b, y[0].type), at));
    case TY_MAP: return map_of(c->prog, x[0].type, kept_in_either(c, type_inside(a, x[1].type), type_inside(b, y[1].type), at), false);
    case TY_OPTIONAL: return optional_type(c, kept_in_either(c, type_inside(a, x[0].type), type_inside(b, y[0].type), at), at);
    case TY_ARRAY: {
        type of = array_of(c->prog, kept_in_either(c, type_inside(a, x[0].type), type_inside(b, y[0].type), at), a.decl->array_length, at);
        if (of.decl) of.decl->named |= a.decl->named || b.decl->named;
        return of;
    }
    case TY_STRUCT: break;
    default: return a;
    }
    if (a.decl->values_of || b.decl->values_of) return kept_in_either(c, whole(c, a, at), whole(c, b, at), at);
    const int count = a.decl->type_args.count;
    type *const args = arena_alloc((size_t)(count + 1) * sizeof *args);
    for (int i = 0; i < count; i++) args[i] = kept_in_either(c, a.decl->type_args.items[i], b.decl->type_args.items[i], at);
    decl *const d = struct_instance((checker *)c, a.decl->generic_of, args, at, false, NULL, NULL);
    return d ? (type){TY_STRUCT, d, a.of ? a.of : b.of} : a;
}

// The T? or the failable's result `t`, with a `value` in it
static type wrapped_as(const checker *c, const type t, const type value, const loc at)
{
    return t.kind == TY_OPTIONAL ? optional_type(c, value, at) : result_of(c->prog, value, wrapped_error(t), false);
}

// The type of one value that comes from an `a` or from a `b`, two types that are the same but for what of them is kept as objects
// (kept_in_either), or a T? and a T that are: a T?. TY_VOID where they're one type, or others
static type kept_of_both(const checker *c, const type a, const type b, const loc at)
{
    if (!c->prog->objects || !a.decl || !b.decl || same_type(a, b)) return T_VOID_;
    if ((a.kind == TY_OPTIONAL) == (b.kind == TY_OPTIONAL)) return same_but_kept(a, b) ? kept_in_either(c, a, b, at) : T_VOID_;
    const type of_a = a.kind == TY_OPTIONAL ? wrapped_value(a) : a, of_b = b.kind == TY_OPTIONAL ? wrapped_value(b) : b;
    if (!of_a.decl || !of_b.decl || same_type(of_a, of_b) || !same_but_kept(of_a, of_b)) return T_VOID_;
    return optional_type(c, kept_in_either(c, of_a, of_b, at), at);
}

// The two sides `a` and `b` of one value, checked: where one has objects and the other something new, that is made one too
static void keep_alike(checker *c, expr *a, type *of_a, expr *b, type *of_b)
{
    const type of = kept_of_both(c, *of_a, *of_b, a->at);
    if (of.kind == TY_VOID) return;
    if (!same_type(*of_a, of)) *of_a = check_expr_want_checked(c, a, of, true);
    if (!same_type(*of_b, of)) *of_b = check_expr_want_checked(c, b, of, true);
}
