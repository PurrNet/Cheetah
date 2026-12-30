// A front end's names of places: see refs.h.

#include "refs.h"

#include "changes.h"
#include "common.h"
#include "find.h"

#include <stdio.h>

enum { DEPTH = 16, CALLS = 8 };

// Where a place is: a component's or a singleton's, or a variable, and the fields of it down to the first element
typedef struct where {
    const decl *held;
    const expr *name;
    const field *in[DEPTH];
    int depth;
    bool any; // It can be anywhere
} where;

typedef struct places {
    VEC(where) all;
    const decl *gave; // It's a copy of the place, which this function gave
} places;

typedef VEC(stmt *) stmts;

static bool same_type(const type a, const type b) { return a.kind == b.kind && a.decl == b.decl; }
static bool is_held(const type t) { return (t.kind == TY_COMPONENT || t.kind == TY_SINGLETON) && t.decl; }

// What's in it can be read again by the same words. False for a value: what a call gives, a sum, a property
static bool is_part(const expr *e)
{
    if (e->kind == E_INDEX) return !e->skin_operation && (e->object->type.kind == TY_LIST || e->object->type.kind == TY_MAP || e->object->type.kind == TY_ARRAY);
    if (e->kind != E_MEMBER || e->property || e->data_field || e->enum_member || e->c_constant || e->edge != EDGE_NONE) return false;
    return e->field || e->swizzle_len == 1 || e->object->type.kind == TY_COLOR;
}

static bool is_got(const expr *e)
{
    return e->kind == E_METHOD && e->call == CALL_WORLD && !e->world_previous && e->type.kind == TY_COMPONENT && str_eq_c(e->name, "Get");
}

// The game's own function that a call runs
static decl *called(const expr *e)
{
    return (e->kind == E_CALL || e->kind == E_METHOD) && (e->call == CALL_FUNCTION || e->call == CALL_METHOD) && e->method && e->method->body ? e->method : NULL;
}

static bool find_place(const expr *e, where *out)
{
    *out = (where){0};
    const field *in[DEPTH];
    int count = 0;
    for (; is_part(e); e = e->object) {
        if (e->kind == E_INDEX) count = 0;
        else if (count == DEPTH) return false;
        else in[count++] = e->field;
        if (!is_held(e->object->type)) continue;
        out->held = e->object->type.decl;
        break;
    }
    if (out->held) for (e = e->object; is_part(e);) e = e->object;
    else if (is_held(e->type)) out->held = e->type.decl;
    out->name = e;
    while (count) out->in[out->depth++] = in[--count];
    return is_got(e) || (e->kind == E_NAME && (e->bind == BIND_LOCAL || e->bind == BIND_PARAM || e->bind == BIND_FIELD));
}

typedef struct returned {
    const expr *call;
    places *out;
    int deep;
} returned;

static void in_return(const stmt *s, void *with);
static void no_expr(const expr *e, void *with) { (void)e, (void)with; }
static void no_stmt(const stmt *s, void *with) { (void)s, (void)with; }

static const expr *root_of(const expr *e)
{
    while (is_part(e)) e = e->object;
    return e;
}

// The places `e` can be, of which a condition picks one, or a function did. False where it's none, but a value
static bool find_all(const expr *e, places *out, const int deep)
{
    where one;
    if (find_place(e, &one)) {
        vec_push(out->all, one);
        return true;
    }
    e = root_of(e);
    if (e->kind == E_CONDITIONAL) return same_type(e->lhs->type, e->type) && same_type(e->rhs->type, e->type) && find_all(e->lhs, out, deep) && find_all(e->rhs, out, deep);
    const decl *const m = called(e);
    if (!m || !m->gives_ref) return false;
    out->gave = m;
    if (deep == CALLS) vec_push(out->all, (where){.any = true});
    else each_in_stmt(m->body, &(each_in){no_expr, in_return, &(returned){e, out, deep + 1}});
    return true;
}

// What a function returns, by its caller's names
static void in_return(const stmt *s, void *with)
{
    const returned *r = with;
    const decl *const m = r->call->method;
    places its = {0};
    if (s->kind != S_RETURN || !s->value || !find_all(s->value, &its, r->deep)) return;
    for (int i = 0; i < its.all.count; i++) {
        const where w = its.all.items[i];
        const expr *from = NULL;
        for (int k = 0; !w.held && !w.any && !its.gave && w.name->bind == BIND_PARAM && k < m->params.count && k < r->call->args.count; k++)
            if (str_eq(m->params.items[k].name, w.name->name)) from = r->call->args.items[k];
        if (from) find_all(from, r->out, r->deep);
        else vec_push(r->out->all, w.held ? w : (where){.any = true});
    }
}

// A variable only this code has: what isn't named by it is something else
static bool is_own(const where *w)
{
    return !w->held && !w->any && w->name->kind == E_NAME && (w->name->bind == BIND_LOCAL || (w->name->bind == BIND_PARAM && w->name->param->mode == PARAM_READ));
}

static bool overlap(const where *a, const where *b)
{
    if (a->any || b->any) return true;
    if (a->held && b->held && a->held != b->held) return false;
    const bool one = !a->held && !b->held && a->name->kind == E_NAME && b->name->kind == E_NAME && a->name->bind == b->name->bind && str_eq(a->name->name, b->name->name);
    if (!one && (is_own(a) || is_own(b))) return false;
    if (!one && !(a->held && b->held)) return true; // What a caller handed one of them can be in the other
    for (int i = 0; i < a->depth && i < b->depth; i++) if (a->in[i] != b->in[i]) return false;
    return true;
}

// ---------------------------------------------------------------------------
// An element's place, which is left behind once the list or the map it's in has another number of them

// The code a call runs, and the call of the code that one is in
typedef struct running {
    const expr *call;
    const struct running *by;
} running;

// The way to a place, by the names of the outermost code: the fields down to it, and NULL for an element
typedef struct way {
    const expr *name;
    const field *step[DEPTH];
    int count;
} way;

static bool find_way(const expr *e, const running *in, way *out)
{
    const field *back[DEPTH];
    int count = 0;
    for (; is_part(e); e = e->object) {
        if (count == DEPTH) return false;
        back[count++] = e->kind == E_INDEX ? NULL : e->field;
    }
    if (e->kind != E_NAME) return false; // (Another entity's, which is another's list)
    *out = (way){.name = e};
    const expr *from = NULL;
    for (int i = 0; in && e->bind == BIND_PARAM && i < in->call->method->params.count && i < in->call->args.count; i++)
        if (str_eq(in->call->method->params.items[i].name, e->name)) from = in->call->args.items[i];
    if (in && (!from || !find_way(from, in->by, out))) return false;
    while (count && out->count < DEPTH) out->step[out->count++] = back[--count];
    return !count;
}

// Whether `list` can be one that `to` is an element of, or in an element of
static bool leads(const way *list, const way *to)
{
    if (list->count >= to->count || to->step[list->count] || list->name->bind != to->name->bind || !str_eq(list->name->name, to->name->name)) return false;
    for (int i = 0; i < list->count; i++) if (list->step[i] != to->step[i]) return false;
    return true;
}

typedef struct resizing {
    const way *of;
    const running *in;
    int deep;
    bool found;
} resizing;

static void resizing_stmt(const stmt *s, void *with);

static void resized(const expr *list, resizing *r)
{
    way w;
    r->found |= find_way(list, r->in, &w) && leads(&w, r->of);
}

static void resizing_expr(const expr *e, void *with)
{
    resizing *r = with;
    static const char *const names[] = {"Add", "Insert", "Remove", "RemoveAt", "RemoveAll", "Clear", "Resize"};
    for (int i = 0; e->kind == E_METHOD && (e->call == CALL_LIST || e->call == CALL_MAP) && i < (int)(sizeof names / sizeof *names); i++) if (str_eq_c(e->name, names[i])) resized(e->object, r);
    if (!called(e) || r->found || r->deep == CALLS) return;
    resizing its = {r->of, &(running){e, r->in}, r->deep + 1, false};
    each_in_stmt(called(e)->body, &(each_in){resizing_expr, resizing_stmt, &its});
    r->found = its.found;
}

static void resizing_stmt(const stmt *s, void *with)
{
    if (s->kind == S_ASSIGN && s->target->kind == E_INDEX && s->target->object->type.kind == TY_MAP) resized(s->target->object, with);
}

// ---------------------------------------------------------------------------
// Whether a name is read after the place changed, on some way through the code it's named in

typedef struct telling {
    const way *element; // Whether it's named after its list has another number of them, and not after any change
    const running *in;
    const places *of;
    stmts names;        // The locals that are another name of it, or of a part of it
    const param *param; // ...or a parameter, of the function `call` runs: what changes is by that one's own names
    const expr *call;
    int inside;   // How many loops and switches of the code this is in
    bool changed; // The place was, on some way here. Where nothing comes, it wasn't
    bool left;    // ...on some way out of the loop this is in
    bool told;    // It was read after
} telling;

static void tell_expr(const expr *e, void *with);
static void tell_stmt(const stmt *s, void *with);
static void tell_moved(telling *t, const expr *e);

static bool named(const telling *t, const expr *e)
{
    while ((e->kind == E_MEMBER || e->kind == E_INDEX) && e->object) e = e->object;
    if (e->kind == E_CONDITIONAL) return named(t, e->lhs) || named(t, e->rhs);
    if (e->kind == E_NAME && e->bind == BIND_PARAM) return t->param && e->param->function_param && str_eq(e->name, t->param->name);
    for (int i = 0; e->kind == E_NAME && e->bind == BIND_LOCAL && i < t->names.count; i++) if (t->names.items[i] == e->local) return true;
    const decl *const m = called(e);
    for (int i = 0; m && m->gives_ref && i < e->args.count; i++) if (named(t, e->args.items[i])) return true;
    return false;
}

static bool can_be_in(const telling *t, const change *c, const where *w)
{
    if (c->local) return !t->call && !w->held && !w->any && w->name->kind == E_NAME && w->name->bind == BIND_LOCAL && w->name->local == c->local;
    if (!(t->call && c->param)) return !is_own(w) && (!c->of || !w->held || (w->held == c->of && (!c->in || !w->depth || c->in == w->in[0])));
    for (int i = 0; i < t->call->method->params.count && i < t->call->args.count; i++) {
        where given;
        if (str_eq(t->call->method->params.items[i].name, c->param->name)) return !find_place(t->call->args.items[i], &given) || overlap(w, &given);
    }
    return true;
}

static void meets(const change *c, void *with)
{
    telling *t = with;
    for (int i = 0; i < t->of->all.count && !t->changed; i++) t->changed = can_be_in(t, c, &t->of->all.items[i]);
}

static void tell_expr(const expr *e, void *with)
{
    telling *t = with;
    if (e->kind == E_CONDITIONAL) {
        tell_expr(e->cond, t);
        const bool before = t->changed;
        tell_expr(e->lhs, t);
        const bool then = t->changed;
        t->changed = before;
        tell_expr(e->rhs, t);
        t->changed |= then;
        return;
    }
    if (e->kind == E_BLOCK) {
        tell_stmt(e->block, t);
        if (e->lhs) tell_expr(e->lhs, t);
        return;
    }
    each_part_of_expr(e, &(each_in){tell_expr, tell_stmt, t});
    if (e->block) tell_stmt(e->block, t); // What it's handed to can run it twice
    t->told |= t->changed && (named(t, e) || (e->object && named(t, e->object)));
    if (t->element) {
        tell_moved(t, e);
        return;
    }
    changes_of_expr(e, meets, t);
    const decl *const m = called(e); // Handed on, it's read by that one's own name of it
    for (int i = 0; m && t->changed && i < m->params.count && i < e->args.count; i++) t->told |= m->params.items[i].ref && named(t, e->args.items[i]);
}

static void tell_stmt(const stmt *s, void *with)
{
    telling *t = with;
    const each_in parts = {tell_expr, tell_stmt, t};
    const bool before = t->changed, left = t->left;
    if ((s->kind == S_VAR || s->kind == S_FOREACH) && s->ref && named(t, s->value)) vec_push(t->names, (stmt *)s);
    switch (s->kind) {
    case S_RETURN:
    case S_FAIL:
        each_part_of_stmt(s, &parts);
        t->changed = false;
        return;
    case S_BREAK:
    case S_CONTINUE: // (Out of the code it's named in, where that is in the loop)
        t->left |= t->inside && t->changed;
        t->changed = false;
        return;
    case S_IF: {
        tell_expr(s->cond, t);
        const bool either = t->changed;
        tell_stmt(s->then_stmt, t);
        const bool then = t->changed;
        t->changed = either;
        if (s->else_stmt) tell_stmt(s->else_stmt, t);
        t->changed |= then;
        return;
    }
    case S_SWITCH: {
        t->inside++;
        tell_expr(s->cond, t);
        const bool each = t->changed;
        bool after = each;
        for (int i = 0; i < s->cases.count; i++) {
            t->changed = each;
            for (int k = 0; k < s->cases.items[i].body.count; k++) tell_stmt(s->cases.items[i].body.items[k], t);
            after |= t->changed;
        }
        t->inside--;
        t->changed = after | t->left;
        return;
    }
    case S_WHILE:
    case S_FOR:
    case S_FOREACH:
    case S_PARALLEL:
        t->inside++;
        t->left = false;
        for (int round = 0; round < 2; round++) { // What one changes, the next one reads
            each_part_of_stmt(s, &parts);
            t->changed |= t->left | before;
        }
        t->inside--;
        t->left = left;
        return;
    default:
        each_part_of_stmt(s, &parts);
        if (t->element) {
            resizing r = {.of = t->element, .in = t->in};
            resizing_stmt(s, &r);
            t->changed |= r.found;
        } else changes_of_stmt(s, meets, t);
    }
}

// What a call does to the list, and with the element it's handed on
static void tell_moved(telling *t, const expr *e)
{
    const decl *const m = called(e);
    const running its = {e, t->in};
    for (int i = 0, deep = 0; m && !t->told && i < m->params.count && i < e->args.count; i++) {
        if (m->params.items[i].mode != PARAM_MUT || !named(t, e->args.items[i])) continue;
        for (const running *r = t->in; r; r = r->by) deep++;
        telling in = {.element = t->element, .in = &its, .of = t->of, .param = &m->params.items[i], .call = e, .changed = t->changed};
        if (deep < CALLS) tell_stmt(m->body, &in);
        t->told = in.told;
    }
    resizing r = {.of = t->element, .in = t->in};
    resizing_expr(e, &r);
    t->changed |= r.found;
}

// ---------------------------------------------------------------------------
// Names for what stays what it is

typedef struct code {
    program *prog;
    const decl *in;
    int made;  // The names made in it
    bool more; // Something became what others go by
} code;

static stmt *made_local(code *c, const type t, const loc at)
{
    char name[32];
    snprintf(name, sizeof name, "purr_named%d", ++c->made);
    stmt *s = NEW(stmt);
    *s = (stmt){.kind = S_VAR, .at = at, .name_at = at, .type_at = at, .type_qual_at = at, .name = str_from(str_to_cstr(str_from(name))), .type = t, .read = true};
    return s;
}

static expr *made_expr(const expr_kind kind, const type t, const loc at)
{
    expr *e = NEW(expr);
    *e = (expr){.kind = kind, .at = at, .type = t, .spawn_archetype = -1};
    return e;
}

static expr *name_of(stmt *local, const loc at)
{
    expr *e = made_expr(E_NAME, local->type, at);
    e->name = local->name;
    e->bind = BIND_LOCAL;
    e->local = local;
    return e;
}

static bool is_steady(const expr *e)
{
    if (e->kind == E_INT || e->kind == E_STRING || e->kind == E_BOOL || e->kind == E_THIS) return true;
    if (e->kind != E_NAME) return false;
    if (e->bind == BIND_LOCAL) return !e->local->is_mut && !e->local->loop_var && !e->local->delayed && !e->local->out_decl && !e->local->ref;
    return e->bind == BIND_PARAM && e->param->function_param && e->param->mode == PARAM_READ && !e->param->ref;
}

// `only`: where the place is this one, and the rest isn't worked out
static expr *steady(code *c, stmts *before, expr *e, const expr *only)
{
    if (is_steady(e)) return e;
    stmt *s = made_local(c, e->type, e->at);
    s->value = e;
    if (only) {
        s->value = made_expr(E_CONDITIONAL, e->type, e->at);
        s->value->cond = (expr *)only;
        s->value->lhs = e;
        s->value->rhs = made_expr(E_DEFAULT, e->type, e->at);
    }
    vec_push(*before, s);
    return name_of(s, e->at);
}

static expr *not_of(const expr *e)
{
    expr *n = made_expr(E_UNARY, e->type, e->at);
    n->op = T_NOT;
    n->lhs = (expr *)e;
    return n;
}

static expr *both(const expr *a, const expr *b)
{
    if (!a) return (expr *)b;
    expr *e = made_expr(E_BINARY, b->type, b->at);
    e->op = T_AND;
    e->lhs = (expr *)a;
    e->rhs = (expr *)b;
    return e;
}

// The place by words that go on naming it: its indexes, and whose component it's in, worked out here
static expr *fixed(code *c, stmts *before, const expr *place, const expr *only)
{
    expr *e = NEW(expr);
    *e = *place;
    if (is_got(place)) {
        memset(&e->args, 0, sizeof e->args);
        vec_push(e->args, steady(c, before, place->args.items[0], only));
    } else if (place->kind == E_CONDITIONAL) {
        e->cond = steady(c, before, place->cond, only);
        e->lhs = fixed(c, before, place->lhs, both(only, e->cond));
        e->rhs = fixed(c, before, place->rhs, both(only, not_of(e->cond)));
    } else if (is_part(place)) {
        e->object = fixed(c, before, place->object, only);
        if (place->kind == E_INDEX) e->lhs = steady(c, before, place->lhs, only);
    }
    return e;
}

static expr *again(const expr *place)
{
    if (!place) return NULL;
    expr *e = NEW(expr);
    *e = *place;
    e->object = again(e->object);
    e->lhs = again(e->lhs);
    e->rhs = again(e->rhs);
    e->cond = again(e->cond);
    memset(&e->args, 0, sizeof e->args);
    for (int i = 0; i < place->args.count; i++) vec_push(e->args, again(place->args.items[i]));
    memset(&e->inits, 0, sizeof e->inits);
    for (int i = 0; i < place->inits.count; i++) {
        vec_push(e->inits, place->inits.items[i]);
        e->inits.items[i].value = again(e->inits.items[i].value);
    }
    if (e->kind == E_INDEX && e->object->type.kind != TY_ARRAY) e->object->type.decl->paths = true; // Its fields can be read there
    return e;
}

// ---------------------------------------------------------------------------
// Parameters

// F(c ? a : b), of which each is a place: c ? F(a) : F(b)
static expr *with_side(const expr *call, const int arg, const bool left)
{
    expr *e = again(call), **at = &e->args.items[arg];
    while ((*at)->kind != E_CONDITIONAL) at = &(*at)->object;
    *at = left ? (*at)->lhs : (*at)->rhs;
    return e;
}

static bool only_once(const expr *e, const void *with)
{
    (void)with;
    return e->block || e->lambda_body || e->written.count || e->compare[0] || e->compare[1] || e->out_local || e->binding;
}

// Whether what a caller handed `in` to change can be a part of the component `held`, which it was given
static bool given_with_part(const decl *in, const where *given, const decl *held)
{
    if (given->held || given->name->kind != E_NAME || given->name->bind != BIND_PARAM || !given->name->param->function_param) return true;
    for (int i = 0; i < in->params.count; i++) {
        const param *p = &in->params.items[i];
        if (p->given && p->type.decl == held) return p->by_place;
    }
    return true;
}

// What a function is given of its caller is the caller's own: what it's handed to change can be a part of that
static void beside_part(code *c, const expr *e, param *given, const expr *own)
{
    const decl *const m = e->method;
    where of, part;
    if (given->by_place || given->mode != PARAM_READ || !is_held(given->type) || !find_place(own, &of)) return;
    for (int i = 0; i < m->params.count && i < e->args.count && !given->by_place; i++) {
        const param *p = &m->params.items[i];
        if (p->mode != PARAM_MUT || p->ref || p->type.kind == TY_WORLD || is_held(p->type)) continue;
        given->by_place = !find_place(e->args.items[i], &part) || (overlap(&of, &part) && given_with_part(c->in, &part, of.held));
        c->more |= given->by_place;
    }
}

// Generated code hands a place in an element over by its slot (gen_slot in codegen.c), which needs their helpers
static void reaches(program *prog, const expr *place)
{
    for (bool field = false; is_part(place); place = place->object) {
        prog->element_fields |= field && place->kind == E_INDEX;
        field |= place->kind == E_MEMBER;
        if (place->kind == E_INDEX && place->object->type.kind != TY_ARRAY) place->object->type.decl->paths = true;
    }
}

// An element a function changes by a name of its own, after its list has another number of them, isn't the list's
static void stays(const expr *e, const int arg)
{
    const param *const p = &e->method->params.items[arg];
    const expr *of = e->args.items[arg];
    way element;
    while (is_part(of) && !(of->kind == E_INDEX && of->object->type.kind != TY_ARRAY)) of = of->object;
    if (!is_part(of) || !find_way(e->args.items[arg], NULL, &element)) return;
    telling t = {.element = &element, .in = &(running){e, NULL}, .of = &(places){0}, .param = p, .call = e};
    tell_stmt(e->method->body, &t);
    if (!t.told) return;
    diag_error(e->args.items[arg]->at, "'" STR_FMT "' adds to or removes from what this is in, and then uses it as '" STR_FMT "', which is no longer in there", STR_ARG(e->method->name), STR_ARG(p->name));
    diag_note("use '" STR_FMT "' before that, or hand it the index", STR_ARG(p->name));
}

static void in_call(const expr *e, void *with)
{
    code *c = with;
    decl *const m = called(e);
    if (!m || m->is_async || m->is_worker || m->native_entry) return; // (A task's outlives the call, and is a copy)
    for (int i = 0; i < m->params.count && i < e->args.count; i++) {
        param *p = &m->params.items[i];
        const expr *arg = e->args.items[i];
        places of = {0};
        if (p->given) beside_part(c, e, p, arg);
        if (p->mode == PARAM_MUT) stays(e, i);
        if (!p->ref || !same_type(arg->type, p->type) || !find_all(arg, &of, 0)) continue;
        const bool picked = root_of(arg)->kind == E_CONDITIONAL;
        bool copy = of.gave || (picked && find_in_expr(e, only_once, NULL));
        for (int k = 0; k < of.all.count; k++) copy |= of.all.items[k].name && is_got(of.all.items[k].name); // (Another entity's is a place in an Edit alone: given_lend_read)
        if (p->mode != PARAM_READ) reaches(c->prog, arg);
        if (p->mode != PARAM_READ && !of.gave && !picked) continue;
        telling t = {.of = &of, .param = p, .call = e};
        tell_stmt(m->body, &t);
        if (!t.told) continue;
        c->more |= p->mode == PARAM_READ;
        p->mode = PARAM_MUT;
        if (copy) {
            diag_error(arg->at, "'" STR_FMT "' changes this while it reads it as '" STR_FMT "', which here is a copy, and stays as it was", STR_ARG(m->name), STR_ARG(p->name));
            diag_note("take '" STR_FMT "' by value, which is a copy in every language, or read the place itself after it changes", STR_ARG(p->name));
        } else if (picked) {
            expr *both_calls = made_expr(E_CONDITIONAL, e->type, e->at);
            both_calls->cond = (expr *)root_of(arg)->cond;
            both_calls->lhs = with_side(e, i, true);
            both_calls->rhs = with_side(e, i, false);
            *(expr *)e = *both_calls;
            return;
        }
    }
}

// ---------------------------------------------------------------------------
// Locals and loops

typedef struct renamed {
    const stmt *local;
    const expr *place; // What it's now
    const expr *map;   // ...or the map whose entry it is, of which only the value can change
} renamed;

static void rename_in(const expr *read, void *with)
{
    const renamed *r = with;
    expr *e = (expr *)read;
    const expr *of = r->map ? e->object : e;
    if (!of || of->kind != E_NAME || of->bind != BIND_LOCAL || of->local != r->local) return;
    const loc at = e->at;
    if (r->map) {
        if (e->kind != E_MEMBER || !str_eq_c(e->member, "value")) return;
        expr *key = NEW(expr), entry = {.kind = E_INDEX, .object = (expr *)r->map, .lhs = key, .type = e->type, .spawn_archetype = -1};
        *key = *e;
        key->member = str_from("key");
        key->field = &r->local->type.decl->fields.items[0];
        key->type = key->field->type;
        *e = *again(&entry);
    } else *e = *again(r->place);
    e->at = at;
}

static void renames(const renamed *r, const stmt *s)
{
    each_in_stmt(s, &(each_in){rename_in, no_stmt, (void *)(uintptr_t)r});
}

// Whether the name's read after a change. An error, where all there is is a copy
static bool is_told(const stmt *s, const telling *t)
{
    if (!t->told || !t->of->gave) return t->told;
    diag_error(s->name_at, "'" STR_FMT "' is read after this can change, and what '" STR_FMT "' gives is a copy here, which stays as it was", STR_ARG(s->name), STR_ARG(t->of->gave->name));
    diag_note("read all it's needed for before that, or name the place itself instead of calling '" STR_FMT "'", STR_ARG(t->of->gave->name));
    return false;
}

// `s`, the `at`th of `in`, with what it needs before it in `out`
static void put(code *c, stmts *out, const stmts *in, const int at)
{
    stmt *s = in->items[at];
    places of = {0};
    telling t = {.of = &of};
    if (!s->ref || !s->value || !find_all(s->value, &of, 0)) {
        s->ref = false;
    } else if (s->kind == S_VAR) {
        vec_push(t.names, s);
        for (int i = at + 1; i < in->count; i++) tell_stmt(in->items[i], &t);
        if (same_type(s->value->type, s->type) && is_told(s, &t)) {
            const renamed r = {.local = s, .place = fixed(c, out, s->value, NULL)};
            for (int i = at + 1; i < in->count; i++) renames(&r, in->items[i]);
            c->more = true;
            return;
        }
    } else if (!s->query && (s->value->type.kind == TY_LIST || s->value->type.kind == TY_MAP)) {
        vec_push(t.names, s);
        tell_stmt(s, &t);
        if (is_told(s, &t)) {
            s->ref = false;
            s->value = fixed(c, out, s->value, NULL);
            renamed r = {.local = s};
            if (s->value->type.kind == TY_LIST) {
                expr *item = made_expr(E_INDEX, s->type, s->at);
                s->ref_at = made_local(c, (type){TY_INT, NULL, NULL}, s->at);
                item->object = s->value;
                item->lhs = name_of(s->ref_at, s->at);
                r.place = item;
            } else r.map = s->value;
            renames(&r, s->then_stmt);
            c->more = true;
        }
    }
    vec_push(*out, s);
}

static void put_each(code *c, stmts *list)
{
    stmts out = {0};
    for (int i = 0; i < list->count; i++) put(c, &out, list, i);
    *list = out;
}

// A statement with no braces around it gets them where something comes before it
static void put_alone(code *c, stmt **at)
{
    if (!*at || (*at)->kind == S_BLOCK) return;
    stmts one = {0}, out = {0};
    vec_push(one, *at);
    put(c, &out, &one, 0);
    if (out.count == 1) return;
    stmt *block = NEW(stmt);
    *block = (stmt){.kind = S_BLOCK, .at = (*at)->at, .end = (*at)->at};
    for (int i = 0; i < out.count; i++) vec_push(block->stmts, out.items[i]);
    *at = block;
}

typedef struct found {
    stmts all;
    bool refs;
    int made;
} found;

static void note(const stmt *s, void *with)
{
    found *f = with;
    vec_push(f->all, (stmt *)s);
    f->refs |= s->ref;
    f->made += str_starts_with_c(s->name, "purr_named") || s->ref_at;
}

static bool in_code(program *prog, const decl *of)
{
    if (!of || !of->body) return false;
    found f = {0};
    each_in_stmt(of->body, &(each_in){no_expr, note, &f});
    code c = {.prog = prog, .in = of, .made = f.made};
    each_in_stmt(of->body, &(each_in){in_call, no_stmt, &c});
    for (int i = 0; f.refs && i < f.all.count; i++) { // The outermost first: a name's place can be by a name around it
        stmt *s = f.all.items[i];
        put_each(&c, (stmts *)&s->stmts);
        for (int k = 0; k < s->cases.count; k++) put_each(&c, (stmts *)&s->cases.items[k].body);
        put_alone(&c, &s->then_stmt);
        put_alone(&c, &s->else_stmt);
    }
    return c.more;
}

void settle_refs(program *prog)
{
    for (bool more = true; more && diag_error_count() == 0;) { // A name of a parameter that is a place now is one too
        more = false;
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            more |= in_code(prog, d);
            for (int k = 0; k < d->methods.count; k++) {
                more |= in_code(prog, d->methods.items[k]);
                more |= in_code(prog, d->methods.items[k]->placement_method);
            }
        }
    }
}
