// Objects kept by reference (program.objects). In C#, GDScript and TypeScript a list, a map, an array or an instance of a
// class is an object: `a = b` gives it a second name, and a change through one shows through the other. Purr's own are
// values. Where an object can really be in two places it goes in a store (shared_check.inc) and every place that has it
// keeps its number, so both languages mean the same by the same line.
//
// A class is a struct its places name as `shared struct` does. A collection has no declaration to say that of, so it goes
// in a box: `PurrKept<List<int>>`, a shared struct of one field, `value` (OBJECTS_PRELUDE_PATH). A place's type is the box,
// and what the code does with the list in it is done to `value`: `bag.items.Add(1)` is `bag.items.value.Add(1)`, which
// changes the one list everybody has. Only this file knows that boxes are there. The code is written, and its messages
// are said, with the collection's own type.
//
// The rules, all of them:
//  - An object put in a place is the same object: the number is copied.
//  - A value nobody has a name for yet (a list written out, what a call made) becomes a new object where a place takes it.
//  - An object read where a plain collection goes (a built-in's argument, a loop, `.Copy()`) is what's in it now.
//  - What comes from outside the match or goes out of it (an input, a command) is a value: numbers mean nothing there.

enum { OBJECTS_VALUES, OBJECTS_STORED }; // program.objects: every object is a value, or every one is in a store

// Whether the code of `u` is of a language with objects: the game's own, and not a package's or Purr's
static bool objects_unit(const unit *u)
{
    return u && u->src && !u->src->package && strncmp(u->src->path, "<purr", 5) != 0;
}

// Whether the type `name` is a plain value in the language it was written in: C#'s structs and tuples, which its front
// end lists (`// plain values: Row,Cell`)
static bool plain_value(const program *prog, const str name)
{
    for (const char *at = prog->plain_values; at && *at;) {
        const char *end = strchr(at, ',');
        const int len = end ? (int)(end - at) : (int)strlen(at);
        if (len == name.len && memcmp(at, name.ptr, (size_t)len) == 0) return true;
        at = end ? end + 1 : NULL;
    }
    return false;
}

// Once the files are read, before any type is: which structs are classes, whose instances are objects
static void objects_begin(program *prog)
{
    if (!prog->objects) return;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind != DECL_STRUCT && d->kind != DECL_GENERIC_STRUCT) continue;
        if (d->unit && d->unit->src && strcmp(d->unit->src->path, OBJECTS_PRELUDE_PATH) == 0) {
            d->is_object = d->is_box = true;
            prog->object_box = d;
        } else if (!d->builtin && !d->is_local && objects_unit(d->unit) && !plain_value(prog, d->name)) {
            d->is_shared = d->is_object = true;
        }
    }
}

static bool is_box(const type t)
{
    return t.kind == TY_STRUCT && t.decl && t.decl->is_box;
}

static bool is_collection(const type t)
{
    return t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET || t.kind == TY_ARRAY;
}

// What a box has in it
static type unboxed(const type t)
{
    return t.decl->fields.items[0].type;
}

static decl *struct_instance(checker *c, decl *g, const type *args, loc at, bool probe);
static bool local_code(const checker *c);

// The type of a place that keeps a `t` as an object: a collection's box, and any other type itself
static type kept_type(const checker *c, const type t, const loc at)
{
    if (t.kind == TY_OPTIONAL) return optional_type(c, kept_type(c, t.decl->fields.items[0].type, at), at);
    if (!is_collection(t) || !c->prog->object_box) return t;
    const type args[1] = {{t.kind, t.decl, NULL}};
    decl *box = struct_instance((checker *)c, c->prog->object_box, args, at, false);
    if (!box) return T_ERR;
    if (box->name.len > 8 && memcmp(box->name.ptr, "PurrKept", 8) == 0) { // What messages say of it: the collection, as it's written
        sb shown = {0};
        sb_put(&shown, type_name(t));
        box->name = box->qualified = (str){shown.data, (int)shown.len};
    }
    return (type){TY_STRUCT, box, t.of};
}

// Whether a type written at `place` is one that keeps objects as objects
static bool keeps_objects(const checker *c, const type_place place)
{
    if (!c->prog->object_box || !objects_unit(c->unit)) return false;
    if (place == PLACE_CONST || place == PLACE_ASSET || place == PLACE_ALIAS) return false;
    const decl *d = c->declaring;
    if (d && (d->kind == DECL_INPUT || (d->kind == DECL_EVENT && d->is_command) || d->is_local)) return false;
    return !local_code(c) && !c->in_input;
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

// The checked expression `e`, a value nobody has a name for, as a new object of `box`
static type box_value(checker *c, expr *e, const type box)
{
    expr *held = NEW(expr);
    *held = *e;
    moved_expr(c, e, held);
    memset(e, 0, sizeof *e);
    e->kind = E_LITERAL;
    e->at = held->at;
    e->end = held->end;
    e->name = box.decl->name;
    e->type_decl = box.decl;
    e->type = box;
    e->prechecked = true;
    const field_init value = {.name = box.decl->fields.items[0].name, .at = held->at, .value = held, .field = &box.decl->fields.items[0]};
    vec_push(e->inits, value);
    c->prog->uses_text = true; // Made in the scratch area, and then the match's own
    return box;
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
    e->at = box->at;
    e->end = box->end;
    e->object = box;
    e->member = t.decl->fields.items[0].name;
    e->field = &t.decl->fields.items[0];
    e->prechecked = true;
    if (box->kind == E_INDEX && box->object->type.decl && (box->object->type.kind == TY_LIST || box->object->type.kind == TY_MAP)
        && builds(c->prog)) box->object->type.decl->paths = true;
    e->type = unboxed(t);
    e->type.of = t.of;
    return e->type;
}

static type check_expr_want_any(checker *c, expr *e, type stored, bool checked);
static type check_conditional(checker *c, expr *e, type want_list, bool checked);
static bool untyped_list_side(const expr *e);

// An expression where a box goes, or a T? of one: `want`
static type check_expr_want_box(checker *c, expr *e, const type want, const bool checked)
{
    const type box = want.kind == TY_OPTIONAL ? wrapped_value(want) : want;
    const type held = unboxed(box);
    if (want.kind == TY_OPTIONAL && (e->kind == E_NULL || e->kind == E_DEFAULT)) return check_expr_want_any(c, e, want, checked);
    if (e->kind == E_CONDITIONAL) return e->type = check_conditional(c, e, want, checked); // Each side is one, or becomes one
    const bool written = e->kind == E_LIST || e->kind == E_DEFAULT || untyped_list_side(e);
    const type t = check_expr_want_any(c, e, written ? held : want, checked);
    if (t.kind == held.kind && t.decl == held.decl) return box_value(c, e, box);
    return t;
}

// The type `t` of the checked expression `e`, for a place that takes its type from it (`var x = ...`): an object is kept
// as one
static type kept_value(checker *c, expr *e, const type t)
{
    if (!is_collection(t) || !keeps_objects(c, PLACE_LOCAL)) return t;
    const type box = kept_type(c, t, e->at);
    return box.kind == TY_ERROR ? T_ERR : box_value(c, e, box);
}
