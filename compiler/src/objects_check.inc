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

static bool replaces_name(const expr *e, const void *with)
{
    const replaced_search *s = with;
    if (e->kind != E_CALL && e->kind != E_METHOD) return false;
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (a && a->is_out && a->kind == E_NAME && str_eq(a->name, s->name)) return true;
        if (a && a->kind == E_NAME && str_eq(a->name, s->name) && param_named_replaced(s->prog, e->name, i)) return true;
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
        if (!p->is_out && !param_replaced(prog, m->body, p->name)) continue;
        const replaced_param one = {m->name, i};
        vec_push(prog->replaced_params, one);
        found = true;
    }
    return found;
}

static bool is_kept(type t);
static bool is_value_of_object(type t);

// The parameter `p` of `m`, whose type is known now: a name of an object is no place of the caller's
static void param_of_object(const checker *c, const decl *m, param *p)
{
    if (!c->prog->objects || p->mode != PARAM_MUT || p->is_out) return;
    if (is_kept(p->type)) {
        if (param_replaced(c->prog, m->body, p->name)) return;
        p->mode = PARAM_READ;
        p->names_object = true;
    } else if (is_value_of_object(p->type) && m->body) {
        ((decl *)m)->object_takes = true;
    }
}

// Once the files are read, before any type is: which structs are classes, whose instances are objects
static void objects_begin(program *prog)
{
    if (!prog->objects) return;
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (note_replaced(prog, d)) more = true;
            for (int k = 0; k < d->methods.count; k++) if (note_replaced(prog, d->methods.items[k])) more = true;
            for (int k = 0; k < d->generic_methods.count; k++) if (note_replaced(prog, d->generic_methods.items[k])) more = true;
        }
    }
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind == DECL_GENERIC && d->unit && d->unit->src && strcmp(d->unit->src->path, OBJECTS_PRELUDE_PATH) == 0) *(str_eq_c(d->name, "PurrRemade") ? &prog->object_remake : &prog->object_remake_or) = d;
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
static void literal_of_values(checker *c, expr *e, type want);
static bool local_task(const checker *c);
static bool plain_code(const checker *c);
static bool plain_local(const checker *c, type t, const expr *value);
static void objects_on_entry(checker *c, decl *code, stmt *body, bool command);
static bool local_code(const checker *c);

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

// Whether the place written at `at` keeps objects in this version of its code: the proof says so of each (objects.h)
static bool marked_kept(const checker *c, const loc at, const int part, const type t)
{
    const object_marks *marks = c->prog->marks;
    for (int i = 0; i < marks->types.count; i++) if (strcmp(type_name(t), marks->types.items[i]) == 0) return true;
    int kind;
    if (!object_marked(marks, at, part, &kind)) return false;
    if (kind == OBJECT_SHARED) return true;
    decl *code = (decl *)object_code(c);
    if (kind == OBJECT_AS_RECEIVER) return code && code->owner && code->owner->is_object;
    if (!code) return false;
    const uint64_t group = (uint64_t)1 << (kind - 1);
    if (c->signing) code->object_groups |= group;
    return (code->object_version.groups & group) != 0;
}

// Whether another program calls `m` with values of its own, and no world
static bool native_code(const decl *m) { return m && attribute_named(m, "Native"); }

// Whether what `m` is handed, and gives, is a copy by what it is: it runs outside the match
static bool takes_copies(const decl *m) { return m->is_worker || m->is_extern || native_code(m); }

// Whether what is being read is of a value that goes into the match or out of it, which has plain values (objects_values.inc):
// a command's fields, what a worker, C or [Native] code takes and gives
static bool outside_match(const checker *c)
{
    const decl *d = c->declaring;
    if (d && (d->values_of || (d->kind == DECL_EVENT && d->is_command))) return true;
    return c->signing && takes_copies(c->signing);
}

// Whether a type written at `place` can keep objects
static bool keeps_objects(const checker *c, const type_place place)
{
    if (!c->prog->object_box || (c->prog->objects == OBJECTS_STORED && !objects_unit(c->prog, c->unit))) return false;
    if (c->keeps_constant) return true;
    if (place == PLACE_CONST || place == PLACE_ASSET || place == PLACE_ALIAS || place == ARG_KEY || place == ARG_CELL) return false;
    if (c->on_entry) return true;
    if (outside_match(c)) return false;
    const decl *d = c->declaring;
    if (d && (d->kind == DECL_INPUT || d->part_of || (d->is_local && (d->kind != DECL_FUNCTION || d->is_async)))) return false;
    const decl *m = object_code(c); // (An operator works on values and gives one)
    if (m && (m->is_operator || str_eq_c(m->name, "Interpolate") || native_code(m))) return false;
    return !local_code(c) && !local_task(c) && !c->in_input;
}

// `place` has an object other places have too, and is one that can't: what it is that can't, and what to write
static type cant_keep(const checker *c, const type t, const type_place place, const loc at)
{
    const decl *d = c->declaring;
    const decl *m = object_code(c);
    const char *what = d && d->kind == DECL_INPUT ? "an input" : place == PLACE_ASSET ? "an asset" : place == ARG_KEY ? "a map's key"
        : place == ARG_CELL ? "a grid"
        : m && m->is_operator ? "an operator" : native_code(m) ? "[Native] code" : local_code(c) || local_task(c) || (d && (d->is_local || d->part_of)) ? "local code" : "this";
    const bool here = plain_code(c) && !(d && d->part_of);
    diag_error(at, here ? "this %s has another name too, one of which changes it, and %s can't have two names for one object yet"
                        : "this %s is an object the match has in another place too, and %s can't hold one of those yet", type_name(t), what);
    diag_note(here ? "use one name for it, or give this one its own with '.Copy()' if it isn't to change with the other"
                   : "give it one of its own with '.Copy()', or keep the index of the one it means");
    return T_ERR;
}

// Whether the checked grid `e` goes into a second place, whose type is written at `to`, as the grid it is in the first:
// said, as a grid is always in one. A copy of its own nothing changes, by the proof, is that grid too
static bool second_grid(const checker *c, const expr *e, const type_ref *to)
{
    if (!c->prog->objects || e->type.kind != TY_GRID || !to || fresh_grid(e, false)) return false;
    const object_marks *marks = c->prog->objects == OBJECTS_MARKED ? c->prog->marks : c->prog->shared_marks;
    int kind;
    if (!marks || !object_marked(marks, to->at, 0, &kind) || kind != OBJECT_SHARED) return false;
    diag_error(e->at, "this %s is one another place has too, and a grid can't be in two places yet", type_name(e->type));
    diag_note("give this place one of its own with '.Copy()', or use the grid where it is");
    return true;
}

static type kept_part(const checker *c, const type t, const type_place place, const loc written, const int part, const loc at)
{
    if (!is_value_of_object(t) || (outside_match(c) && !c->on_entry)) return t;
    if (place == PLACE_CONST && !c->keeps_constant) return t; // What the build has of it (objects_constants.inc)
    if ((c->prog->objects == OBJECTS_MARKED && !marked_kept(c, written, part, t)) || object_plain_list(c->prog, t)) return t;
    if (keeps_objects(c, place)) return kept_type(c, t, at);
    int kind;
    if (c->prog->objects == OBJECTS_MARKED
        || (c->prog->shared_marks && object_marked(c->prog->shared_marks, written, part, &kind) && kind == OBJECT_SHARED)) return cant_keep(c, t, place, at);
    return t;
}

// The type `t`, which the text at `written` only names (an alias, or a `var`): the same with what each part of it keeps.
// `part` is which one `t` is
static type kept_parts(const checker *c, const type t, const type_place place, const loc written, const int part, const loc at)
{
    if (!t.decl) return t;
    type now = t;
    if (is_kept(t)) { // One already: what's in it
        const type in = kept_parts(c, unkept(t), place, written, part, at);
        return in.kind == TY_ERROR || is_kept(in) ? in : same_value(in, unkept(t)) ? t : kept_type(c, in, at);
    }
    if (t.kind == TY_OPTIONAL) return optional_type(c, kept_parts(c, t.decl->fields.items[0].type, place, written, part, at), at);
    if (t.kind == TY_LIST || t.kind == TY_ARRAY || t.kind == TY_MAP) {
        const int value = t.kind == TY_MAP ? 1 : 0;
        const type held = type_inside(t, t.decl->fields.items[value].type), in = kept_parts(c, held, place, written, object_part(part, 0), at);
        if (in.kind == TY_ERROR) return T_ERR;
        if (in.decl != held.decl) {
            now = value ? map_of(c->prog, t.decl->fields.items[0].type, in, false)
                : t.kind == TY_LIST ? list_of(c->prog, in) : array_of(c->prog, in, t.decl->array_length, at);
            if (t.kind == TY_ARRAY && t.decl->named) now.decl->named = true;
        }
    } else if (t.kind == TY_STRUCT && t.decl->generic_of && t.decl->type_args.count) {
        const int count = t.decl->type_args.count;
        type *const args = arena_alloc((size_t)count * sizeof *args);
        bool other = false;
        for (int i = 0; i < count; i++) {
            args[i] = i < 4 ? kept_parts(c, t.decl->type_args.items[i], place, written, object_part(part, i), at) : t.decl->type_args.items[i];
            if (args[i].kind == TY_ERROR) return T_ERR;
            other |= args[i].decl != t.decl->type_args.items[i].decl;
        }
        decl *const d = other ? struct_instance((checker *)c, t.decl->generic_of, args, at, false, NULL, NULL) : t.decl;
        if (!d) return T_ERR;
        now = (type){TY_STRUCT, d, t.of};
    }
    return kept_part(c, now, place, written, part, at);
}

// The type `t`, which is written at `written` for a `place`: what that place keeps of it
static type kept_here(const checker *c, const type t, const type_place place, const loc written, const loc at)
{
    if (!c->prog->objects) return t;
    if (c->prog->marks && object_part_marked(c->prog->marks, written)) return kept_parts(c, t, place, written, 0, at);
    return kept_part(c, t, place, written, 0, at);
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
    for (int i = 0; i < d->fields.count; i++) d->fields.items[i].code_writes = true;
    return kept;
}

static bool lost_object(const checker *c, const expr *e);
static type made_again(checker *c, expr *e, type want);
static bool same_but_kept(type a, type b);
static type open_object(checker *c, expr *e);

// The first field in a `t`, or in what it holds, that keeps an object
static const field *kept_field(const type t, const int depth)
{
    for (int i = 0; t.decl && depth < 8 && i < t.decl->fields.count; i++) {
        const field *f = &t.decl->fields.items[i];
        const type held = is_stored_optional(f->type) ? f->type.decl->fields.items[0].type : f->type;
        if (is_kept(held)) return is_collection(t) || t.kind == TY_OPTIONAL ? NULL : f;
        const field *in = held.decl && !held.decl->is_shared && !held.decl->task_handle ? kept_field(held, depth + 1) : NULL;
        if (in) return in;
    }
    return NULL;
}

// Whether the checked expression `e`, a `t` with objects of the match's in it, goes where this machine's own code would have
// a copy of them: said, as in the game's language it has those
static bool local_copy(const checker *c, const expr *e, const type t)
{
    if (!plain_code(c) || c->goes_out || e->taken) return false;
    const field *f = kept_field(t, 0);
    if (f) {
        diag_error(e->at, "the '" STR_FMT "' of this %s is an object the match has in another place too, and local code can't keep one of those yet",
                   STR_ARG(f->name), type_name(t));
        diag_note("make one of its own here, with a copy of what it needs: '" STR_FMT " = value." STR_FMT ".Copy()'", STR_ARG(f->name), STR_ARG(f->name));
    } else {
        diag_error(e->at, "what is in this %s are objects the match has in other places too, and local code can't keep one of those yet", type_name(t));
        diag_note("read them where the match has them, or keep a '.Copy()' of each");
    }
    return true;
}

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
    if (t.kind != TY_LIST && t.kind != TY_MAP && t.kind != TY_ARRAY && t.kind != TY_STRUCT && t.kind != TY_OPTIONAL) return t;
    if (holds_objects(want) ? lost_object(c, e) : local_copy(c, e, t)) return T_ERR;
    const bool line = c->method || c->system || c->in_input; // A field's default and a constant have no line for a loop to be in
    return t.kind == TY_STRUCT || t.kind == TY_OPTIONAL || !line ? remade(c, e, want) : made_again(c, e, want);
}

// Whether the class of an object has an operator of its own for `op`. It works on plain values, which its operands are
// read as: a twin has none (struct_instance)
static bool class_operator(const type t, const tok_kind op)
{
    if (!is_kept(t) || t.decl->is_box) return false;
    for (int i = 0; i < t.decl->value_of->methods.count; i++) {
        const decl *m = t.decl->value_of->methods.items[i];
        if (m->is_operator && m->op == op) return true;
    }
    return false;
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

// The operands of `op`: where a class's own operator has either, both are read as the plain values it works on
static void open_operands(checker *c, const tok_kind op, expr *lhs, type *l, expr *rhs, type *r)
{
    if (!class_operator(*l, op) && !class_operator(*r, op)) return;
    if (is_kept(*l)) *l = open_object(c, lhs);
    if (is_kept(*r)) *r = open_object(c, rhs);
}

static void share_property_place(expr *e);
static type binary_result(const program *prog, tok_kind op, type l, type r, loc at, decl **overload);

// `a += b` where `a` is an object whose class has the operator: `a = a + b`, another object, as in its language. The
// place `a` is found once. Whether it was one of those
static bool assign_operator(checker *c, stmt *s, const type target, type value)
{
    if (!class_operator(target, compound_op(s->op))) return false;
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
    open_operands(c, sum->op, sum->lhs, &held, sum->rhs, &value);
    sum->type = binary_result(c->prog, sum->op, held, value, s->at, &sum->method);
    note_operator_call(c, sum->method, sum);
    s->op = T_ASSIGN;
    s->value = sum;
    if (sum->type.kind == TY_ERROR) return true;
    if (same_value(sum->type, unkept(target))) {
        new_object(c, sum, target);
    } else if (!type_assignable(target, sum->type)) {
        diag_error(s->value->at, "can't assign %s to %s", type_name(sum->type), type_name(target));
        note_conversion(target, sum->type);
    }
    return true;
}

static type check_conditional(checker *c, expr *e, type want_list, bool checked);
static bool untyped_list_side(const expr *e);

// Whether `e` is a place that this machine's code, which only reads the match, may give a name with a written type. That
// name then has what the place has: which places keep objects is worked out from the match's code alone (objects_flow.h).
// `declared` is that type
static bool names_match_object(const checker *c, const expr *e, type declared)
{
    if (declared.kind == TY_OPTIONAL) declared = declared.decl->fields.items[0].type;
    const bool holds = is_value_of_object(declared) || is_kept(declared) || (declared.kind == TY_STRUCT && declared.decl->generic_of);
    return holds && c->prog->objects == OBJECTS_MARKED && local_code(c) && (e->kind == E_NAME || e->kind == E_MEMBER || e->kind == E_INDEX);
}

// What has the checked expression `e` for good, which every line that names it means: NULL when nothing has
static const char *lasting_place(const expr *e)
{
    for (; e; e = e->object) {
        if (e->kind != E_NAME && e->kind != E_MEMBER && e->kind != E_INDEX) return NULL;
        if (e->mesh_part || (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_MESH)) return NULL; // `mesh.vertices` is another list each time
        if (e->bind == BIND_CONST) return "a constant";
        if (e->bind == BIND_ASSET) return "an asset";
        if (e->kind == E_MEMBER && e->data_field) return "a data row";
        if (e->property) return NULL;
    }
    return NULL;
}

// Whether the checked expression `e`, a plain value, goes where the match keeps objects, though something has a name for it:
// the name should keep an object too, as each place one can come through does (objects_flow.h). Said, as a copy would be
// another object
static bool lost_object(const checker *c, const expr *e)
{
    while ((e->kind == E_DEFAULTED || e->kind == E_TRY) && !e->copied && !e->taken) e = e->lhs;
    if (!e->copied && !e->taken && !local_code(c)) {
        const char *of = lasting_place(e);
        if (of) {
            diag_error(e->at, "the match would have this %s in more than one place, as an object, and %s can't hold one of those yet",
                       type_name(e->type), of);
            diag_note("give the place one of its own with '.Copy()'");
            return true;
        }
    }
    if (c->prog->objects != OBJECTS_MARKED) return false;
    const bool named = (e->kind == E_NAME && (e->bind == BIND_LOCAL || e->bind == BIND_PARAM || e->bind == BIND_FIELD))
        || (e->kind == E_MEMBER && e->field && !e->property) || e->kind == E_INDEX;
    if (!named || e->copied || e->taken) return false;
    diag_error(e->at, "this %s goes where the match keeps an object that is in another place too, and it isn't kept as one here", type_name(e->type));
    diag_note("give that place one of its own with '.Copy()', and tell PurrNet about this line: purrc should have seen it");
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
    return lost_object(c, e) ? T_ERR : new_object(c, e, kept);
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

// The groups of the function's places (objects.h) that `given`, handed where the type `r` is written, has objects for
static void groups_handed(const checker *c, const type_ref *r, type given, uint64_t *groups)
{
    const object_marks *marks = c->prog->marks;
    int kind;
    if (given.kind == TY_OPTIONAL) given = given.decl->fields.items[0].type;
    for (int i = 0; i < r->sizes.count; i++) {
        if (is_kept(given)) {
            if (object_marked(marks, r->sizes.items[i]->at, 0, &kind) && kind > 0) *groups |= (uint64_t)1 << (kind - 1);
            given = unkept(given);
        }
        if (given.kind != TY_ARRAY) return;
        given = given.decl->fields.items[0].type;
        if (given.kind == TY_OPTIONAL) given = given.decl->fields.items[0].type;
    }
    if (is_kept(given)) {
        if (object_marked(marks, r->at, 0, &kind) && kind > 0) *groups |= (uint64_t)1 << (kind - 1);
        given = unkept(given);
    }
    if (!given.decl) return;
    if (given.kind == TY_STRUCT) {
        for (int i = 0; i < r->args.count && i < given.decl->type_args.count; i++) {
            groups_handed(c, r->args.items[i], given.decl->type_args.items[i], groups);
        }
    } else if (is_collection(given) || given.kind == TY_GRID) {
        for (int i = 0; i < r->args.count && i < given.decl->fields.count; i++) {
            groups_handed(c, r->args.items[i], given.decl->fields.items[i].type, groups);
        }
    }
}

static decl *generic_instance(checker *c, decl *g, const type *args, loc at, object_version version);
static bool untyped_arg(const expr *arg);
static bool out_untyped(const expr *arg);

// The version of `m` that the call `e` runs: the one whose places keep objects where it's handed some, and `m` itself,
// on plain values, where it isn't. NULL with the error said where there can't be one
static decl *version_called(checker *c, const expr *e, decl *m, const int *param_of)
{
    if (!m->object_groups && !m->object_takes) return m;
    object_version version = {0};
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        const param *p = &m->params.items[param_of[i]];
        if (!p->type_ref) continue;
        const bool made = out_untyped(arg); // `out var x`: `x` says what it keeps
        if (!made && (untyped_arg(arg) || arg->type.kind == TY_ERROR)) continue;
        const type given = !made ? arg->type : c->prog->marks ? kept_here(c, p->type, PLACE_LOCAL, arg->out_local->at, arg->at) : p->type;
        if (m->object_groups) groups_handed(c, p->type_ref, given, &version.groups);
        if (arg->is_out) continue;
        // An object it changes is changed where it is, by code that has it: the proof has nothing to say of Purr's own
        int kind;
        const bool marked = c->prog->marks && object_marked(c->prog->marks, p->type_ref->at, 0, &kind);
        if (p->mode == PARAM_MUT && is_value_of_object(p->type) && is_kept(arg->type) && !marked && param_of[i] < 64) {
            version.params |= (uint64_t)1 << param_of[i];
        }
    }
    if (!version.groups && !version.params) return m;
    if (!m->body || m->is_virtual || m->is_override || m->is_worker || m->dispatch.count) {
        diag_error(e->at, "'" STR_FMT "' is handed an object the match has in another place too, and %s can't take one of those yet",
                   STR_ARG(m->name), m->is_worker ? "a worker" : !m->body ? "a C function" : "a function that is one of several by what runs it");
        diag_note("hand it a copy, '.Copy()'");
        return NULL;
    }
    return generic_instance(c, m->generic_of ? m->generic_of : m, m->type_args.items, e->at, version);
}

// Whether C is to change an object of the match's where it is, which `arg` is the plain value of: said
static bool object_to_c(const decl *m, const param *p, const expr *arg)
{
    if (!m->is_extern || p->mode != PARAM_MUT || p->is_out || arg->kind != E_LITERAL || !arg->of_value) return false;
    diag_error(arg->at, "'" STR_FMT "' is C, which changes its '" STR_FMT "', and this %s is an object the match has in another place too: C can't "
               "change one of those yet", STR_ARG(m->name), STR_ARG(p->name), type_name(arg->type));
    diag_note("hand it a local with what C needs, and set the object's fields from that after");
    return true;
}

// The type `t` of the checked expression `e`, for a place that takes its type from it (`var x = ...`): an object is kept
// as one. `at` is the place's name
static type kept_value(checker *c, expr *e, const type t, const loc at)
{
    if (!c->prog->objects) return t;
    // (A place of the match's, read by this machine's code, is read as the match has it)
    const bool made = plain_code(c) && (local_task(c) || !(e->kind == E_NAME || e->kind == E_MEMBER || e->kind == E_INDEX)) && !e->copied;
    const type kept = kept_here(c, made ? valued(c, t, e->at) : whole(c, t, e->at), PLACE_LOCAL, at, e->at);
    if (kept.kind == TY_ERROR || same_type(kept, t)) return kept;
    return is_value_of_object(t) && is_kept(kept) && same_value(unkept(kept), t) ? new_object(c, e, kept) : check_expr_want_checked(c, e, kept, true);
}

// Two types that are the same but for which of their places keep objects, where they'd have to be one: said, where they are
static bool kept_apart(const checker *c, const type a, const type b, const loc at)
{
    if (!c->prog->marks || !a.decl || !b.decl || same_type(a, b) || !same_but_kept(a, b)) return false;
    diag_error(at, "one side of this has %s as an object the match has in another place too, and the other side makes a new one, which "
               "can't go together here yet", type_name(a));
    diag_note("put the new one in a local first: 'var made = ...;'");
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

// The two sides `a` and `b` of one value, checked: where one has objects and the other something new, that is made one too
static void keep_alike(checker *c, expr *a, type *of_a, expr *b, type *of_b)
{
    if (!c->prog->marks || !of_a->decl || !of_b->decl || same_type(*of_a, *of_b) || !same_but_kept(*of_a, *of_b)) return;
    if (has_kept(*of_a)) *of_b = check_expr_want_checked(c, b, *of_a, true);
    else *of_a = check_expr_want_checked(c, a, *of_b, true);
}
