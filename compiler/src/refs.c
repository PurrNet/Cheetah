// A front end's names of places: see refs.h.

#include "refs.h"

#include "changes.h"
#include "common.h"
#include "find.h"

#include <stdio.h>

enum { DEPTH = 16, CALLS = 8, LOOKS = 256 };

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
    int looked; // How many functions were gone through for them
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
    if (deep == CALLS || ++out->looked > LOOKS) vec_push(out->all, (where){.any = true});
    else each_in_stmt(m->body, &(each_in){no_expr, in_return, &(returned){e, out, deep + 1}});
    return true;
}

// What a function returns, by its caller's names
static void in_return(const stmt *s, void *with)
{
    const returned *r = with;
    const decl *const m = r->call->method;
    places its = {.looked = r->out->looked};
    const bool found = s->kind == S_RETURN && s->value && find_all(s->value, &its, r->deep);
    r->out->looked = its.looked;
    if (!found) return;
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
// Which lists and maps of its caller's a function adds to or removes from. An element's place is left behind by that

// The way to a list, by the names of the code: the fields down to it, and NULL for an element
typedef struct way {
    const expr *name;
    const field *step[DEPTH];
    int count;
} way;

// Each list is a bit, of which more than there are share the last
struct resizes {
    VEC(way) lists;
    uint64_t *after; // By parameter: those after which it uses what it was handed to change
};

static bool find_way(const expr *e, way *out)
{
    const field *back[DEPTH];
    int count = 0;
    for (; is_part(e); e = e->object) {
        if (count == DEPTH) return false;
        back[count++] = e->kind == E_INDEX ? NULL : e->field;
    }
    if (e->kind != E_NAME) return false; // (Another entity's, which is another's list)
    *out = (way){.name = e};
    while (count) out->step[out->count++] = back[--count];
    return true;
}

static bool one_name(const way *a, const way *b) { return a->name->bind == b->name->bind && str_eq(a->name->name, b->name->name); }

static uint64_t list_bit(struct resizes *h, const way *w)
{
    int i = 0;
    for (; i < h->lists.count; i++) {
        const way *one = &h->lists.items[i];
        if (one->count == w->count && one_name(one, w) && !memcmp(one->step, w->step, sizeof *w->step * (size_t)w->count)) break;
    }
    if (i == h->lists.count && i < 64) vec_push(h->lists, *w);
    return 1ull << (i < 64 ? i : 63);
}

// What a function names `w`, by its caller's names
static bool by_caller(const expr *call, const way *w, way *out)
{
    const expr *from = NULL;
    for (int i = 0; w->name->bind == BIND_PARAM && i < call->method->params.count && i < call->args.count; i++)
        if (str_eq(call->method->params.items[i].name, w->name->name)) from = call->args.items[i];
    if (!from || !find_way(from, out) || out->count + w->count > DEPTH) return false;
    memcpy(out->step + out->count, w->step, sizeof *w->step * (size_t)w->count);
    out->count += w->count;
    return true;
}

static uint64_t of_caller(struct resizes *h, const way *w) { return w->name->bind == BIND_PARAM ? list_bit(h, w) : 0; }

// The bits of `of`, a function that `call` runs, as those of the one the call is in
static uint64_t bits_of(struct resizes *h, const expr *call, const struct resizes *of, const uint64_t bits)
{
    uint64_t all = 0;
    for (int i = 0; i < of->lists.count; i++) {
        const way its = of->lists.items[i];
        way w;
        if (bits >> i & 1u && by_caller(call, &its, &w)) all |= of_caller(h, &w);
    }
    return all;
}

static uint64_t resized(struct resizes *h, const expr *e)
{
    static const char *const names[] = {"Add", "Insert", "Remove", "RemoveAt", "RemoveAll", "Clear", "Resize"};
    way w;
    uint64_t all = 0;
    for (int i = 0; e->kind == E_METHOD && (e->call == CALL_LIST || e->call == CALL_MAP) && i < (int)(sizeof names / sizeof *names); i++)
        if (str_eq_c(e->name, names[i]) && find_way(e->object, &w)) all |= of_caller(h, &w);
    const decl *const m = called(e);
    return m && m->resizes ? all | bits_of(h, e, m->resizes, ~0ull) : all;
}

static uint64_t resized_by(struct resizes *h, const stmt *s)
{
    way w;
    return s->kind == S_ASSIGN && s->target->kind == E_INDEX && s->target->object->type.kind == TY_MAP && find_way(s->target->object, &w) ? of_caller(h, &w) : 0;
}

// ---------------------------------------------------------------------------
// Whether a name is read after the place changed, on some way through the code it's named in

typedef struct telling {
    struct resizes *lists; // Which lists have another number of elements by then. NULL for any change, which is bit 0
    const places *of;
    stmts names;        // The locals that are another name of it, or of a part of it
    const param *param; // ...or a parameter, of the function `call` runs: what changes is by that one's own names
    const expr *call;
    int inside;   // How many loops and switches of the code this is in
    uint64_t changed; // The place was, on some way here. Where nothing comes, it wasn't
    uint64_t left;    // ...on some way out of the loop this is in
    uint64_t told;    // It was read after
    loc at, change;   // What's being gone through, and where the place first may have changed
    decl *by;         // The function that is a call of
} telling;

static void tell_expr(const expr *e, void *with);
static void tell_stmt(const stmt *s, void *with);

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

// Which fields of components a function changes, with what it calls
struct fields_written {
    VEC(change) all;
    bool more; // ...and others, which aren't known
};

typedef struct following {
    struct fields_written *out;
    VEC(const decl *) been;
    bool of_call; // What's told is of a call that's gone into: of a component it has whole, its code says which fields
} following;

static void field_written(const change *c, void *with)
{
    const following *f = with;
    if (c->local || (c->anything && c->param) || (f->of_call && c->of && !c->in)) return; // (What a caller hands over is told where it does)
    f->out->more |= c->anything || c->object;
    if (c->of) vec_push(f->out->all, *c);
}

static void fields_in_expr(const expr *e, void *with)
{
    following *f = with;
    const decl *const m = called(e);
    f->of_call = m != NULL;
    changes_of_expr(e, field_written, f);
    if (!m || f->out->more) return;
    for (int i = 0; i < f->been.count; i++) if (f->been.items[i] == m) return;
    vec_push(f->been, m);
    f->out->more |= f->been.count > LOOKS;
}

static void fields_in_stmt(const stmt *s, void *with)
{
    following *f = with;
    f->of_call = false;
    changes_of_stmt(s, field_written, f);
}

// Whether `m` can change the field `in` of the component `of`
static bool writes_field(decl *m, const decl *of, const field *in)
{
    if (!m->fields_written) {
        m->fields_written = NEW(struct fields_written);
        following f = {.out = m->fields_written};
        vec_push(f.been, m);
        for (int i = 0; i < f.been.count && !f.out->more; i++) each_in_stmt(f.been.items[i]->body, &(each_in){fields_in_expr, fields_in_stmt, &f});
    }
    const struct fields_written *const w = m->fields_written;
    for (int i = 0; i < w->all.count; i++) if (w->all.items[i].of == of && (!w->all.items[i].in || w->all.items[i].in == in)) return true;
    return w->more;
}

static bool can_be_in(const telling *t, const change *c, const where *w)
{
    // A call is told to change the whole of what it's given
    if (t->by && c->of && !c->in && c->of == w->held && w->depth && w->in[0] && !writes_field(t->by, c->of, w->in[0])) return false;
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
    if (t->changed && !t->change.line) t->change = t->at;
}

static void tell_expr(const expr *e, void *with)
{
    telling *t = with;
    if (e->kind == E_CONDITIONAL) {
        tell_expr(e->cond, t);
        const uint64_t before = t->changed;
        tell_expr(e->lhs, t);
        const uint64_t then = t->changed;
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
    if (named(t, e) || (e->object && named(t, e->object))) t->told |= t->changed;
    decl *const m = called(e);
    if (t->lists) {
        for (int i = 0; m && m->resizes && i < m->params.count && i < e->args.count; i++) if (named(t, e->args.items[i])) t->told |= bits_of(t->lists, e, m->resizes, m->resizes->after[i]);
        t->changed |= resized(t->lists, e);
        return;
    }
    t->at = e->at;
    t->by = m;
    changes_of_expr(e, meets, t); // Handed on, it's read by that one's own name of it
    for (int i = 0; m && i < m->params.count && i < e->args.count; i++) if (m->params.items[i].ref && named(t, e->args.items[i])) t->told |= t->changed;
}

static void tell_stmt(const stmt *s, void *with)
{
    telling *t = with;
    const each_in parts = {tell_expr, tell_stmt, t};
    const uint64_t before = t->changed, left = t->left;
    if ((s->kind == S_VAR || s->kind == S_FOREACH) && s->ref && named(t, s->value)) vec_push(t->names, (stmt *)s);
    switch (s->kind) {
    case S_RETURN:
    case S_FAIL:
        each_part_of_stmt(s, &parts);
        t->changed = 0;
        return;
    case S_BREAK:
    case S_CONTINUE: // (Out of the code it's named in, where that is in the loop)
        if (t->inside) t->left |= t->changed;
        t->changed = 0;
        return;
    case S_IF: {
        tell_expr(s->cond, t);
        const uint64_t either = t->changed;
        tell_stmt(s->then_stmt, t);
        const uint64_t then = t->changed;
        t->changed = either;
        if (s->else_stmt) tell_stmt(s->else_stmt, t);
        t->changed |= then;
        return;
    }
    case S_SWITCH: {
        t->inside++;
        tell_expr(s->cond, t);
        const uint64_t each = t->changed;
        uint64_t after = each;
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
        t->left = 0;
        for (int round = 0; round < 2; round++) { // What one changes, the next one reads
            each_part_of_stmt(s, &parts);
            t->changed |= t->left | before;
        }
        t->inside--;
        t->left = left;
        return;
    default:
        each_part_of_stmt(s, &parts);
        if (t->lists) t->changed |= resized_by(t->lists, s);
        else {
            t->at = s->at;
            t->by = NULL;
            changes_of_stmt(s, meets, t);
        }
    }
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

static bool by_index(const expr *place)
{
    for (; is_part(place); place = place->object) if (place->kind == E_INDEX) return true;
    return false;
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
        if (!p->ref || !same_type(arg->type, p->type) || !find_all(arg, &of, 0)) continue;
        const bool picked = root_of(arg)->kind == E_CONDITIONAL;
        bool others = false; // Another entity's is a place in an Edit alone (given_read_edit)
        for (int k = 0; k < of.all.count; k++) others |= of.all.items[k].name && is_got(of.all.items[k].name);
        const bool copy = others || of.gave || (picked && find_in_expr(e, only_once, NULL));
        if (p->mode != PARAM_READ) reaches(c->prog, arg);
        if (p->mode != PARAM_READ && !of.gave && !picked && !others) continue;
        telling late = {.of = &of}; // By the arguments after it, before the function starts
        for (int k = i + 1; k < e->args.count; k++) tell_expr(e->args.items[k], &late);
        telling t = {.of = &of, .param = p, .call = e, .changed = late.changed};
        tell_stmt(m->body, &t);
        if (!t.told) continue;
        c->more |= p->mode == PARAM_READ;
        p->mode = PARAM_MUT;
        if (copy) {
            telling itself = {.of = &of, .param = p, .call = e};
            tell_stmt(m->body, &itself);
            if (itself.told) {
                diag_error_rule(arg->at, "'" STR_FMT "' changes this while '" STR_FMT "' is another name of it", STR_ARG(m->name), STR_ARG(p->name));
                diag_note("take '" STR_FMT "' by value", STR_ARG(p->name));
            } else {
                diag_error_rule(late.change, "this changes what '" STR_FMT "' is handed before it", STR_ARG(m->name));
                diag_note("work it out on a line before");
            }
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
    if (!t->told || !t->of->gave) return t->told != 0;
    diag_error_rule(t->change, "'" STR_FMT "' may be gone after this change", STR_ARG(s->name));
    diag_note("read what you need of it first");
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
            if (by_index(s->value)) c->prog->element_fields = true;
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
            c->more = c->prog->element_fields = true; // (`x.count` is `list[at].count` by now)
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

// ---------------------------------------------------------------------------
// An element a function changes by a name of its own, after its list has another number of them, isn't the list's

typedef struct handings {
    VEC(const expr *) calls;
    VEC(decl *) all; // What they run, and what that calls
} handings;

static void runs(const expr *e, void *with)
{
    handings *h = with;
    decl *const m = called(e);
    if (!m || m->resizes) return;
    m->resizes = NEW(struct resizes);
    m->resizes->after = arena_alloc(sizeof *m->resizes->after * ((size_t)m->params.count + 1));
    vec_push(h->all, m);
}

static bool hands(const param *p, const expr *arg)
{
    while (is_part(arg) && !(arg->kind == E_INDEX && arg->object->type.kind != TY_ARRAY)) arg = arg->object;
    return p->mode == PARAM_MUT && is_part(arg);
}

static void in_element(const expr *e, void *with)
{
    const decl *const m = called(e);
    if (!m || m->is_async || m->is_worker || m->native_entry) return;
    bool any = false;
    for (int i = 0; i < m->params.count && i < e->args.count; i++) any |= hands(&m->params.items[i], e->args.items[i]);
    if (!any) return;
    vec_push(((handings *)with)->calls, e);
    runs(e, with);
}

static void its_lists(const expr *e, void *with) { resized(with, e); }
static void its_maps(const stmt *s, void *with) { resized_by(with, s); }

static bool more_known(const decl *m)
{
    struct resizes *h = m->resizes;
    const int lists = h->lists.count;
    bool more = false;
    each_in_stmt(m->body, &(each_in){its_lists, its_maps, h});
    for (int i = 0; h->lists.count && i < m->params.count; i++) {
        if (m->params.items[i].mode != PARAM_MUT || is_held(m->params.items[i].type) || m->params.items[i].type.kind == TY_WORLD) continue;
        telling t = {.lists = h, .param = &m->params.items[i]};
        tell_stmt(m->body, &t);
        more |= t.told != h->after[i];
        h->after[i] = t.told;
    }
    return more || h->lists.count != lists;
}

static void left_behind(const expr *e)
{
    const decl *const m = e->method;
    for (int i = 0; i < m->params.count && i < e->args.count; i++) {
        way element, list;
        bool told = false, map = false;
        if (!hands(&m->params.items[i], e->args.items[i]) || !find_way(e->args.items[i], &element)) continue;
        for (int k = 0; k < m->resizes->lists.count; k++) {
            if (!(m->resizes->after[i] >> k & 1u) || !by_caller(e, &m->resizes->lists.items[k], &list) || !one_name(&list, &element)) continue;
            if (list.count >= element.count || element.step[list.count] || memcmp(list.step, element.step, sizeof *list.step * (size_t)list.count)) continue;
            told = true;
            const field *const in = list.count ? list.step[list.count - 1] : NULL; // (An element's: a list)
            map = list.count ? in && in->type.kind == TY_MAP : list.name->type.kind == TY_MAP;
        }
        if (!told) continue;
        diag_error_rule(e->args.items[i]->at, "'" STR_FMT "' changes the %s this is in, and then uses '" STR_FMT "'", STR_ARG(m->name), map ? "map" : "list", STR_ARG(m->params.items[i].name));
        diag_note("use '" STR_FMT "' first", STR_ARG(m->params.items[i].name));
    }
}

static void find_handings(const decl *d, handings *h)
{
    if (d && d->body) each_in_stmt(d->body, &(each_in){in_element, no_stmt, h});
}

static void check_handings(const program *prog)
{
    handings h = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        find_handings(d, &h);
        for (int k = 0; k < d->methods.count; k++) {
            find_handings(d->methods.items[k], &h);
            find_handings(d->methods.items[k]->placement_method, &h);
        }
    }
    for (int i = 0; i < h.all.count; i++) each_in_stmt(h.all.items[i]->body, &(each_in){runs, no_stmt, &h});
    for (bool more = true; more;) {
        more = false;
        for (int i = h.all.count - 1; i >= 0; i--) more |= more_known(h.all.items[i]);
    }
    for (int i = 0; i < h.calls.count; i++) left_behind(h.calls.items[i]);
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
    if (diag_error_count() == 0) check_handings(prog);
}
