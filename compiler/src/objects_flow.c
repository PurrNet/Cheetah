// Which places have to keep objects: see objects_flow.h.
#include "objects_flow.h"

#include "find.h"
#include "names.h"
#include "sharing.h"
#include "types.h"

#include <string.h>

// ---------------------------------------------------------------------------
// Places and sets of them

// One object of a written type: the list of `List<Row>`, or its rows
typedef struct level {
    int up;     // Another of its set, or itself
    loc at;     // Where it's written, or no line
    int path;   // ...and which part of it, where the text only names it (object_mark.part)
    // Of the one that stands for its set:
    bool fixed; // One of them is the game's own place, so the set is one for all calls
    bool kept;  // An object in them is kept twice
    int code;   // The function whose parameter or result one of them is, -1 for none
    int group;  // Its number there (objects.h)
    bool own;   // They're this machine's own (flow_own)
} level;

// The objects of a type: its own, and those of what it holds. A class's fields are places of their own
typedef struct shape {
    type t;
    int level; // -1 for what isn't an object: a grid, a T fails E, a plain generic struct
    int count;
    struct shape **in; // A list's elements, a map's values; a generic struct's type arguments; a failable's value and error
} shape;

typedef struct pair {
    int own, theirs;
} pair;

typedef struct entry {
    uint64_t key;
    void *value;
} entry;

typedef struct flow {
    program *prog;
    VEC(level) levels;
    entry *known; // Levels by where they're written, shapes by what they're of
    int count, room;
    VEC(pair) links; // A generic struct's type parameter in its own code, and the argument somewhere it's written
    VEC(const decl *) codes; // As their text has them: a generic's instances are one
    bool own;  // What is gone through is this machine's own code (flow_own)
    bool more; // ...which needs a place of the match's kept that isn't
    bool changed;
} flow;

typedef struct ctx {
    flow *f;
    const decl *code; // NULL for a field's default
} ctx;

static uint64_t hash_in(uint64_t key, const uint64_t with)
{
    key = (key ^ with) * 0x9E3779B97F4A7C15ull;
    return key ^ key >> 29;
}

static entry *entry_of(flow *f, uint64_t key)
{
    if (!key) key = 1;
    if (f->count * 2 >= f->room) {
        const flow old = *f;
        f->room = old.room ? old.room * 2 : 4096;
        f->known = arena_alloc((size_t)f->room * sizeof *f->known);
        for (int i = 0; i < old.room; i++) {
            if (!old.known[i].key) continue;
            size_t at = (size_t)old.known[i].key & (size_t)(f->room - 1);
            while (f->known[at].key) at = (at + 1) & (size_t)(f->room - 1);
            f->known[at] = old.known[i];
        }
    }
    size_t at = (size_t)key & (size_t)(f->room - 1);
    while (f->known[at].key && f->known[at].key != key) at = (at + 1) & (size_t)(f->room - 1);
    if (!f->known[at].key) {
        f->known[at].key = key;
        f->count++;
    }
    return &f->known[at];
}

static int first(const flow *f, int id)
{
    while (f->levels.items[id].up != id) id = f->levels.items[id].up;
    return id;
}

static void join(flow *f, const int a, const int b)
{
    const int into = first(f, a), from = first(f, b);
    if (into == from) return;
    level *const x = &f->levels.items[into], *const y = &f->levels.items[from];
    if (f->own && !(x->own && y->own)) {
        level *const own = x->own ? x : y;
        if (own->own && !own->kept && (own == x ? y : x)->kept) f->changed = own->kept = true;
        return;
    }
    y->up = into;
    x->fixed |= y->fixed || (x->code >= 0 && y->code >= 0 && x->code != y->code);
    x->kept |= y->kept;
    if (x->code < 0) x->code = y->code;
    f->changed = true;
}

static void keep(flow *f, const int id)
{
    level *const x = &f->levels.items[first(f, id)];
    if (!x->kept) f->changed = x->kept = true;
}

// ---------------------------------------------------------------------------
// Shapes

// Where a type is, for the places it has
typedef struct placing {
    const void *of; // What it's the type of
    loc at;         // The name of a `var`, or no line for what nobody writes
    bool fixed;
    bool own;                  // This machine's: its state's, or a function's that only it runs
    int code;
    const type_ref *fails;     // The E of a `T fails E`
    const decl *in[2];         // Whose type parameters its text can name: the function's, and its type's
    struct shape *const *args[2]; // ...what each stands for there
} placing;

static type unwrapped(type t)
{
    for (int i = 0; i < 16 && t.decl; i++) {
        if (t.kind == TY_OPTIONAL || (t.kind == TY_STRUCT && t.decl->optional_of)) t = t.decl->fields.items[0].type;
        else break;
    }
    return t;
}

static bool map_entry(const program *prog, const decl *d)
{
    for (int i = 0; i < prog->maps.count; i++) if (prog->maps.items[i]->entry == d) return true;
    return false;
}

// (-1 in Purr's own code, a package's: a list there is a value, whatever a call hands it)
static int level_at(flow *f, const placing *p, const loc at, const int path)
{
    if (at.line && !objects_source(f->prog, diag_source(at.file))) return -1;
    uint64_t key = at.line ? hash_in(hash_in(hash_in(11, (uint64_t)at.file), (uint64_t)at.line), (uint64_t)at.col) : hash_in(13, (uint64_t)(uintptr_t)p->of);
    entry *const e = entry_of(f, hash_in(key, (uint64_t)path));
    if (!e->value) {
        const level one = {.up = f->levels.count, .at = at, .path = path, .fixed = p->fixed, .code = p->code, .own = p->own || (f->own && !p->fixed && p->code < 0)};
        vec_push(f->levels, one);
        e->value = (void *)(uintptr_t)f->levels.count;
    }
    return (int)(uintptr_t)e->value - 1;
}

static shape *const *own_args(flow *f, const decl *d);

static shape *shape_of(flow *f, const type of, const type_ref *r, const placing *p, const int path)
{
    const type t = unwrapped(of);
    if (!t.decl) return NULL;
    if (r && r->known.kind != TY_ERROR) r = NULL;
    const int sizes = r ? r->sizes.count : 0;
    for (int k = 0; r && !sizes && !r->args.count && k < 2; k++) {
        const decl *g = p->in[k] ? p->in[k]->generic_of : NULL;
        for (int i = 0; g && i < g->type_params.count; i++) if (str_eq(g->type_params.items[i], r->name)) return p->args[k][i];
    }
    loc at = r ? r->at : p->at;
    // Under an alias, or where the text says no more than a name: by which part it is
    const bool written = r && (r->args.count || sizes);
    shape *const s = NEW(shape);
    s->t = t;
    s->level = -1;
    struct { type t; const type_ref *r; } inner[4] = {0};
    int count = 0;
    type_ref less;
    switch (t.kind) {
    case TY_ARRAY:
        if (sizes) {
            at = r->sizes.items[0]->at;
            less = *r;
            less.sizes.items++;
            less.sizes.count--;
            less.sizes.cap = 0;
        }
        inner[count].t = t.decl->fields.items[0].type;
        inner[count++].r = sizes ? &less : NULL;
        s->level = level_at(f, p, at, path);
        break;
    case TY_SET:
        s->level = level_at(f, p, at, path);
        break;
    case TY_LIST: case TY_MAP: case TY_GRID: {
        const int value = t.kind == TY_MAP ? 1 : 0;
        inner[count].t = t.decl->fields.items[value].type;
        inner[count++].r = written && value < r->args.count ? r->args.items[value] : NULL;
        if (!object_plain_list(f->prog, t)) s->level = level_at(f, p, at, path);
        break;
    }
    case TY_FAILABLE:
        inner[count].t = t.decl->fields.items[0].type;
        inner[count++].r = r;
        if (t.decl->fields.count > 1) {
            inner[count].t = t.decl->fields.items[1].type;
            inner[count++].r = p->fails;
        }
        break;
    case TY_STRUCT:
        if (t.decl->task_handle) {
            inner[count].t = t.decl->task_value;
            inner[count++].r = written && r->args.count ? r->args.items[0] : NULL;
        } else if (map_entry(f->prog, t.decl)) {
            inner[count++].t = t.decl->fields.items[1].type;
        } else {
            for (int i = 0; i < t.decl->type_args.count && count < 4; i++) {
                inner[count].t = t.decl->type_args.items[i];
                inner[count++].r = written && i < r->args.count ? r->args.items[i] : NULL;
            }
            if (object_class(f->prog, t.decl)) s->level = level_at(f, p, at, path);
            else if (!count) return NULL;
        }
        break;
    default: return NULL;
    }
    s->count = count;
    s->in = arena_alloc((size_t)(count + 1) * sizeof *s->in);
    for (int i = 0; i < count; i++) {
        const int part = inner[i].r ? 0 : object_part(path, i);
        placing q = *p;
        q.fails = NULL;
        if (!inner[i].r) q.at = at;
        s->in[i] = shape_of(f, inner[i].t, inner[i].r, &q, inner[i].r == r && r ? path : part);
    }
    // What the code of a generic struct does to its type parameter, it does to the argument here
    if (t.kind == TY_STRUCT && t.decl->generic_of && count && p->of != t.decl) {
        shape *const *own = own_args(f, t.decl);
        for (int i = 0; i < count; i++) {
            const shape *a = own[i], *b = s->in[i];
            for (; a && b; a = a->count ? a->in[0] : NULL, b = b->count ? b->in[0] : NULL) {
                const pair one = {a->level, b->level};
                if (a->level >= 0 && b->level >= 0) vec_push(f->links, one);
            }
        }
    }
    return s;
}

static shape *cached(flow *f, const uint64_t key, const type t, const type_ref *r, const placing *p)
{
    entry *e = entry_of(f, key);
    if (!e->value) {
        shape *const s = shape_of(f, t, r, p, 0);
        static shape none = {.level = -1};
        entry_of(f, key)->value = s ? s : &none; // (Making it may have moved the entries)
        return s;
    }
    shape *const s = e->value;
    return s->level < 0 && !s->count ? NULL : s;
}

// What the type parameters of an instance of a generic stand for, in its own code
static shape *const *own_args(flow *f, const decl *d)
{
    if (!d || !d->generic_of || !d->type_args.count) return NULL;
    entry *e = entry_of(f, hash_in(17, (uint64_t)(uintptr_t)d));
    if (e->value) return e->value;
    shape **const all = arena_alloc((size_t)d->type_args.count * sizeof *all);
    e->value = all;
    for (int i = 0; i < d->type_args.count; i++) {
        const placing p = {.of = &d->type_args.items[i], .code = -1};
        all[i] = shape_of(f, d->type_args.items[i], NULL, &p, 0);
    }
    return all;
}

static placing within(flow *f, const decl *code)
{
    placing p = {.code = -1};
    if (!code) return p;
    p.in[0] = code;
    p.args[0] = own_args(f, code);
    p.in[1] = code->owner;
    p.args[1] = own_args(f, code->owner);
    for (int i = 0; i < 2; i++) if (!p.args[i]) p.in[i] = NULL;
    return p;
}

static int number_of(flow *f, const decl *code)
{
    if (code->generic_of) code = code->generic_of;
    entry *const e = entry_of(f, hash_in(19, (uint64_t)(uintptr_t)code));
    if (!e->value) {
        vec_push(f->codes, code);
        e->value = (void *)(uintptr_t)f->codes.count;
    }
    return (int)(uintptr_t)e->value - 1;
}

// Whose places a function's parameters and result are: each version's of it, or, as this machine's own has one, the game's
static void placed_by(flow *f, placing *at, const decl *code)
{
    at->own = at->fixed = local_side(code);
    at->code = at->own ? -1 : number_of(f, code);
}

static shape *param_shape(flow *f, const decl *code, const int index)
{
    const param *p = &code->params.items[index];
    placing at = within(f, code);
    at.of = p;
    placed_by(f, &at, code);
    return cached(f, hash_in(23, (uint64_t)(uintptr_t)p), p->type, p->type_ref, &at);
}

static shape *result_shape(flow *f, const decl *code)
{
    placing at = within(f, code);
    at.of = &code->result;
    placed_by(f, &at, code);
    const bool fails = code->result.kind == TY_FAILABLE;
    at.fails = fails ? code->fails_ref : NULL;
    return cached(f, hash_in(29, (uint64_t)(uintptr_t)code), fails ? code->result : code->return_type, code->return_type_ref, &at);
}

static shape *local_shape(ctx *c, const stmt *l)
{
    placing at = within(c->f, c->code);
    at.of = l;
    at.at = l->at;
    return cached(c->f, hash_in(31, (uint64_t)(uintptr_t)l), l->type, l->type_name.len ? l->type_ref : NULL, &at);
}

// A field's, in an object `in`, whose type arguments its text can name
static shape *field_shape(flow *f, const decl *owner, const field *x, const shape *in)
{
    if (!owner) return NULL;
    if (map_entry(f->prog, owner)) return in && in->count && str_eq_c(x->name, "value") ? in->in[0] : NULL;
    placing at = {.of = x, .at = x->at, .fixed = true, .own = local_state(owner), .code = -1};
    at.in[0] = owner->generic_of ? owner : NULL;
    at.args[0] = in && in->t.decl == owner && in->count == owner->type_args.count ? in->in : own_args(f, owner);
    if (!at.args[0]) at.in[0] = NULL;
    if (at.in[0]) return shape_of(f, x->type, x->type_ref, &at, 0);
    return cached(f, hash_in(37, (uint64_t)(uintptr_t)x), x->type, x->type_ref, &at);
}

static shape *constant_shape(flow *f, const decl *d)
{
    const placing at = {.of = d, .at = d->at, .fixed = true, .code = -1};
    return cached(f, hash_in(41, (uint64_t)(uintptr_t)d), d->return_type, d->return_type_ref, &at);
}

// What an expression makes that nobody has a name for yet
static shape *made_shape(ctx *c, const void *of, const type t)
{
    const placing at = {.of = of, .code = -1};
    return cached(c->f, hash_in(43, (uint64_t)(uintptr_t)of), t, NULL, &at);
}

static bool goes_through(const shape *s) { return s && s->count && (s->t.kind == TY_FAILABLE || (s->t.kind == TY_STRUCT && s->t.decl->task_handle)); }

// The value of a `T fails E` or a task, where the other isn't one
static void plainly(const shape **a, const shape **b)
{
    for (int i = 0; i < 4 && goes_through(*a) && !goes_through(*b); i++) *a = (*a)->in[0];
    for (int i = 0; i < 4 && goes_through(*b) && !goes_through(*a); i++) *b = (*b)->in[0];
}

// An object goes from one to the other
static void unite(flow *f, const shape *a, const shape *b)
{
    if (!a || !b || a == b) return;
    plainly(&a, &b);
    if (!a || !b) return;
    if (a->level >= 0 && b->level >= 0) join(f, a->level, b->level);
    for (int i = 0; i < a->count && i < b->count; i++) unite(f, a->in[i], b->in[i]);
}

// ---------------------------------------------------------------------------
// Calls

typedef VEC(pair) pairs;

static void hand(pairs *all, const shape *own, const shape *theirs)
{
    if (!own || !theirs) return;
    plainly(&own, &theirs);
    if (!own || !theirs) return;
    const pair one = {own->level, theirs->level};
    if (own->level >= 0 && theirs->level >= 0) vec_push(*all, one);
    for (int i = 0; i < own->count && i < theirs->count; i++) hand(all, own->in[i], theirs->in[i]);
}

// What the function does to its own places, done to those a call hands it: the first `handed` are its arguments'
static void do_again(flow *f, const pairs *all, const int handed)
{
    for (int i = 0; i < all->count; i++) {
        const pair *const p = &all->items[i];
        const int set = first(f, p->own);
        const level *const own = &f->levels.items[set];
        if (own->fixed || own->kept) join(f, p->own, p->theirs);
        if (f->own && i < handed && own->fixed && !own->own && !own->kept && f->levels.items[first(f, p->theirs)].kept) {
            keep(f, p->own);
            f->more = true;
        }
        for (int k = 0; k < i; k++) {
            if (first(f, all->items[k].own) != set) continue;
            join(f, all->items[k].theirs, p->theirs);
            break;
        }
    }
}

static shape *flow_expr(ctx *c, const expr *e);
static void flow_stmt(ctx *c, const stmt *s);

static bool names_no_value(const expr *e)
{
    return !e || (e->kind == E_NAME && (e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE || e->bind == BIND_DEVICES))
        || (e->kind == E_MEMBER && (e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE));
}

static shape *flow_args(ctx *c, const expr *e)
{
    for (int i = 0; i < e->args.count; i++) if (e->args.items[i]) flow_expr(c, e->args.items[i]);
    return made_shape(c, e, e->type);
}

static shape *flow_call(ctx *c, const expr *e, const decl *d)
{
    flow *const f = c->f;
    const bool operator = e->kind == E_BINARY || e->kind == E_UNARY;
    const shape *self = e->object && !names_no_value(e->object) ? flow_expr(c, e->object) : NULL;
    if (operator || !d || !d->body || d->is_operator || d->is_worker) { // Of plain values, or not the match's: what it gives is new
        if (operator) flow_expr(c, e->lhs), e->rhs ? flow_expr(c, e->rhs) : NULL;
        else flow_args(c, e);
        if (e->block) flow_stmt(c, e->block);
        return made_shape(c, e, e->type);
    }
    pairs all = {0};
    for (int i = 0; i < d->params.count && i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (!a) continue;
        const shape *theirs = a->out_local ? local_shape(c, a->out_local) : flow_expr(c, a);
        hand(&all, param_shape(f, d, i), theirs);
    }
    const int handed = all.count;
    shape *const gives = made_shape(c, e, e->type);
    hand(&all, result_shape(f, d), gives);
    // A task holds what its function gave until the match reads it: that is one object, whoever awaits it
    if (e->type.kind == TY_STRUCT && e->type.decl->task_handle) unite(f, result_shape(f, d), gives);
    if (d->owner && d->owner->generic_of) {
        shape *const *own = own_args(f, d->owner);
        const bool other = self && self->t.decl == d->owner;
        for (int i = 0; own && other && i < self->count && i < d->owner->type_args.count; i++) hand(&all, own[i], self->in[i]);
    }
    if (e->type_args.count && d->generic_of) { // F<Row>(x): what's written there is what the parameter stands for
        shape *const *own = own_args(f, d);
        for (int i = 0; own && i < e->type_args.count && i < d->type_args.count; i++) {
            placing at = within(f, c->code);
            at.of = e->type_args.items[i];
            hand(&all, own[i], shape_of(f, d->type_args.items[i], e->type_args.items[i], &at, 0));
        }
    }
    do_again(f, &all, handed);
    if (e->block) flow_stmt(c, e->block);
    return gives;
}

static shape *inside(const shape *s)
{
    while (goes_through(s)) s = s->in[0];
    return s && s->count ? s->in[0] : NULL;
}

// A list's, a map's or a grid's own method
static shape *flow_holder(ctx *c, const expr *e)
{
    const shape *of = flow_expr(c, e->object);
    shape *const in = inside(of);
    const bool grows = e->call != CALL_GRID && (str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert") || str_eq_c(e->name, "Set"));
    const bool gets = e->call == CALL_MAP && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "TryGet"));
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        const shape *one = a->out_local ? local_shape(c, a->out_local) : flow_expr(c, a);
        const bool last = i == e->args.count - 1;
        if (last && ((grows && !(e->call == CALL_MAP && e->args.count < 2)) || (gets && i))) unite(c->f, one, in);
    }
    for (int i = 0; i < 2; i++) if (e->compare[i]) unite(c->f, local_shape(c, e->compare[i]), in);
    if (e->block) flow_stmt(c, e->block);
    if (gets && str_eq_c(e->name, "Get")) return in;
    return made_shape(c, e, e->type);
}

static shape *flow_run(ctx *c, const expr *e)
{
    if (e->kind == E_MEMBER) return flow_call(c, e, e->property->get);
    if (e->kind == E_UNARY || e->kind == E_BINARY) return flow_call(c, e, e->method);
    if (e->priority_arg) flow_expr(c, e->priority_arg);
    switch (e->call) {
    case CALL_FUNCTION: case CALL_METHOD: return flow_call(c, e, e->method);
    case CALL_LIST: case CALL_MAP: case CALL_GRID: return flow_holder(c, e);
    default:
        if (e->object && !names_no_value(e->object)) flow_expr(c, e->object);
        if (e->method && !e->args.count) flow_call(c, e, e->method);
        flow_args(c, e);
        if (e->block) flow_stmt(c, e->block);
        return made_shape(c, e, e->type);
    }
}

static shape *flow_value(ctx *c, const expr *e)
{
    flow *const f = c->f;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_HAS: case E_THIS: return NULL;
    case E_DEFAULT: case E_NULL: return made_shape(c, e, e->type);
    case E_NAME:
        switch (e->bind) {
        case BIND_LOCAL: return e->local->query ? NULL : local_shape(c, e->local);
        case BIND_PARAM:
            for (int i = 0; c->code && i < c->code->params.count; i++) if (&c->code->params.items[i] == e->param) return param_shape(f, c->code, i);
            return NULL;
        case BIND_FIELD: {
            const decl *owner = !c->code ? NULL : c->code->owner ? c->code->owner : c->code;
            return e->field ? field_shape(f, owner, e->field, NULL) : NULL;
        }
        case BIND_CONST: case BIND_TWEAK: case BIND_ASSET: return e->constant ? constant_shape(f, e->constant) : NULL;
        default: return NULL;
        }
    case E_MEMBER: {
        if (names_no_value(e->object)) {
            const bool constant = e->bind == BIND_CONST || e->bind == BIND_TWEAK || e->bind == BIND_ASSET;
            return constant && e->constant ? constant_shape(f, e->constant) : NULL;
        }
        if (e->property) return flow_run(c, e);
        const shape *of = flow_expr(c, e->object);
        while (goes_through(of)) of = of->in[0];
        const type t = unwrapped(e->object->type.kind == TY_FAILABLE ? e->object->type.decl->fields.items[0].type : e->object->type);
        if (e->data_field) return field_shape(f, e->object->type.decl, e->data_field, NULL);
        if (!e->field || !t.decl) return made_shape(c, e, e->type);
        return field_shape(f, e->local_field && t.decl->local_part ? t.decl->local_part : t.decl, e->field, of);
    }
    case E_INDEX: {
        const shape *of = flow_expr(c, e->object);
        flow_expr(c, e->lhs);
        return inside(of);
    }
    case E_UNARY: case E_BINARY:
        if (e->method) return flow_run(c, e);
        flow_expr(c, e->lhs);
        if (e->rhs) flow_expr(c, e->rhs);
        return NULL;
    case E_CONDITIONAL: case E_COALESCE: {
        if (e->cond) flow_expr(c, e->cond);
        shape *const all = made_shape(c, e, e->type);
        unite(f, all, flow_expr(c, e->lhs));
        unite(f, all, flow_expr(c, e->rhs));
        return all;
    }
    case E_SWITCH: {
        flow_expr(c, e->object);
        shape *const all = made_shape(c, e, e->type);
        for (int i = 0; i < e->args.count; i++) unite(f, all, flow_expr(c, e->args.items[i]));
        return all;
    }
    case E_TRY: case E_DEFAULTED: case E_AWAIT: {
        shape *const all = made_shape(c, e, e->type);
        unite(f, all, flow_expr(c, e->lhs));
        return all;
    }
    case E_IS: {
        const shape *of = flow_expr(c, e->lhs);
        if (!e->binding) return NULL;
        const bool error = e->looks_for == IS_ERROR && of && of->t.kind == TY_FAILABLE;
        unite(f, local_shape(c, e->binding), error ? of->count > 1 ? of->in[1] : NULL : of);
        return NULL;
    }
    case E_INTERP:
        flow_args(c, e);
        return NULL;
    case E_LIST: {
        shape *const all = made_shape(c, e, e->type);
        for (int i = 0; i < e->args.count; i++) {
            const shape *one = flow_expr(c, e->args.items[i]);
            if (!e->sized && (!e->entries || i % 2 == 1)) unite(f, one, inside(all));
        }
        return all;
    }
    case E_LITERAL: {
        placing at = within(f, c->code);
        at.of = e;
        shape *const all = e->type_arg_ref ? cached(f, hash_in(43, (uint64_t)(uintptr_t)e), e->type, e->type_arg_ref, &at) // `Line<Row> { }`: written
                                           : made_shape(c, e, e->type);
        const type t = unwrapped(e->type);
        const decl *of = t.decl ? t.decl : e->type_decl;
        for (int i = 0; i < e->inits.count; i++) {
            const field_init *in = &e->inits.items[i];
            if (!in->value) continue;
            const shape *one = flow_expr(c, in->value);
            const field *x = in->field;
            for (int k = 0; !x && of && k < of->fields.count; k++) if (str_eq(of->fields.items[k].name, in->name)) x = &of->fields.items[k];
            if (x && of) unite(f, one, field_shape(f, of, x, all));
        }
        return all;
    }
    case E_STEP:
        flow_expr(c, e->lhs);
        return NULL;
    case E_BLOCK:
        for (int i = 0; i < e->block->stmts.count; i++) flow_stmt(c, e->block->stmts.items[i]);
        return flow_expr(c, e->lhs);
    case E_CALL: case E_METHOD: return flow_run(c, e);
    }
    return NULL;
}

static shape *flow_expr(ctx *c, const expr *e)
{
    if (!e) return NULL;
    if (e->lambda) {
        if (e->lambda_body) flow_expr(c, e->lambda_body);
        return NULL;
    }
    shape *const s = flow_value(c, e);
    if (!e->copied || !s) return s;
    shape *const copy = NEW(shape); // `.Copy()`: another object, with what the first one holds
    const shape *made = made_shape(c, &e->copied, e->type);
    *copy = *s;
    copy->level = made ? made->level : -1;
    return copy;
}

// ---------------------------------------------------------------------------
// Statements

static void flow_stmt(ctx *c, const stmt *s)
{
    flow *const f = c->f;
    if (!s) return;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) flow_stmt(c, s->stmts.items[i]);
        return;
    case S_EXPR:
        flow_expr(c, s->value);
        return;
    case S_VAR:
        unite(f, local_shape(c, s), flow_expr(c, s->value));
        return;
    case S_ASSIGN: {
        if (s->property_set) {
            flow_expr(c, s->property_set);
            return;
        }
        const shape *into = flow_expr(c, s->target), *one = flow_expr(c, s->value);
        if (s->op == T_ASSIGN) unite(f, into, one);
        return;
    }
    case S_IF:
        flow_expr(c, s->cond);
        flow_stmt(c, s->then_stmt);
        flow_stmt(c, s->else_stmt);
        return;
    case S_SWITCH:
        flow_expr(c, s->cond);
        for (int i = 0; i < s->cases.count; i++) {
            for (int k = 0; k < s->cases.items[i].body.count; k++) flow_stmt(c, s->cases.items[i].body.items[k]);
        }
        return;
    case S_WHILE: case S_FOR:
        flow_stmt(c, s->init);
        flow_expr(c, s->cond);
        flow_stmt(c, s->step);
        flow_stmt(c, s->then_stmt);
        return;
    case S_FOREACH: case S_PARALLEL:
        if (!s->query) {
            const shape *over = flow_expr(c, s->value);
            shape *const one = local_shape(c, s);
            if (one && one->t.kind == TY_STRUCT && map_entry(f->prog, one->t.decl)) unite(f, inside(one), inside(over));
            else unite(f, one, inside(over));
        }
        flow_expr(c, s->by);
        flow_expr(c, s->offset);
        flow_stmt(c, s->then_stmt);
        return;
    case S_RETURN: {
        const shape *one = flow_expr(c, s->value);
        if (c->code && s->value) unite(f, result_shape(f, c->code), one);
        return;
    }
    case S_FAIL: {
        const shape *one = flow_expr(c, s->value), *to = c->code ? result_shape(f, c->code) : NULL;
        if (to && to->t.kind == TY_FAILABLE && to->count > 1) unite(f, to->in[1], one);
        return;
    }
    case S_BREAK: case S_CONTINUE: return;
    }
}

// ---------------------------------------------------------------------------
// The game

static void flow_code(flow *f, const decl *d, const stmt *body)
{
    if (!body || local_side(d) != f->own) return;
    ctx c = {f, d};
    flow_stmt(&c, body);
}

static bool with_fields(const decl *d)
{
    return !d->builtin && !d->query_row
        && (d->kind == DECL_COMPONENT || d->kind == DECL_SINGLETON || d->kind == DECL_STRUCT || d->kind == DECL_EVENT || d->kind == DECL_INPUT);
}

static void each_code(flow *f, void (*of)(flow *f, const decl *d, const stmt *body))
{
    for (int i = 0; i < f->prog->decls.count; i++) {
        const decl *d = f->prog->decls.items[i];
        if (d->kind == DECL_FUNCTION || d->kind == DECL_SYSTEM) of(f, d, d->body);
        if (d->kind == DECL_INPUT) of(f, d, d->body), of(f, d, d->sanitize), of(f, d, d->extrapolate);
        for (int k = 0; k < d->methods.count; k++) {
            const decl *m = d->methods.items[k];
            of(f, m, m->body);
            if (m->placement_method) of(f, m->placement_method, m->placement_method->body);
        }
    }
}

static void keep_fields(flow *f, const decl *d)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *x = &d->fields.items[i];
        const shape *s = field_shape(f, d, x, NULL);
        for (int depth = 0; s && depth < 31; depth++, s = inside(s)) {
            if (s->level >= 0 && sharing_field(f->prog->found, d, x, depth)) keep(f, s->level);
        }
    }
}

typedef struct in_code {
    flow *f;
    const decl *d;
} in_code;

static void keep_local(const stmt *l, void *with)
{
    const in_code *const in = with;
    if ((l->kind != S_VAR && l->kind != S_FOREACH) || l->query || !l->type.decl) return;
    ctx c = {in->f, in->d};
    const shape *s = local_shape(&c, l);
    const bool refused = names_refused(in->f->prog->names_found, in->d, l->at, l->name); // A name for a place, that can't be written as it
    for (int depth = 0; s && depth < 31; depth++, s = inside(s)) {
        if (s->level >= 0 && ((refused && !depth) || sharing_local(in->f->prog->found, in->d, l, depth))) keep(in->f, s->level);
    }
}

static void no_expr(const expr *e, void *with)
{
    (void)e;
    (void)with;
}

static void keep_code(flow *f, const decl *d, const stmt *body)
{
    if (!body || local_side(d) != f->own) return;
    each_in_stmt(body, &(each_in){.expr = no_expr, .stmt = keep_local, .with = &(in_code){f, d}});
    if (d->kind != DECL_FUNCTION && d->kind != DECL_METHOD) return;
    for (int i = -1; i < d->params.count; i++) {
        const shape *s = i < 0 ? result_shape(f, d) : param_shape(f, d, i);
        while (goes_through(s)) s = s->in[0];
        for (int depth = 0; s && depth < 31; depth++, s = inside(s)) {
            if (s->level >= 0 && sharing_param(f->prog->found, d, i, depth)) keep(f, s->level);
        }
    }
}

// What a constant, a prefab and a row of data are made of: `const List<int> SAME = STEPS;` is one list
static void flow_constants(flow *f)
{
    const program *const prog = f->prog;
    ctx c = {f, NULL};
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind == DECL_CONST && !d->is_tweak && !d->build_fn && d->value) unite(f, constant_shape(f, d), flow_expr(&c, d->value));
        for (int k = 0; d->prefab_checked && k < d->prefab_checked->entities.count; k++) flow_expr(&c, d->prefab_checked->entities.items[k].spawn);
    }
    for (int i = 0; i < prog->data_types.count; i++) {
        const decl *d = prog->data_types.items[i];
        for (int k = 0; k < d->data_shape->fields.count; k++) {
            const field *x = &d->data_shape->fields.items[k];
            if (x->default_value) unite(f, field_shape(f, d, x, NULL), flow_expr(&c, x->default_value));
        }
        for (int r = 0; r < d->data_rows.count; r++) {
            const expr *row = d->data_rows.items[r]->value;
            for (int k = 0; k < row->inits.count; k++) {
                const field_init *one = &row->inits.items[k];
                if (one->field) unite(f, field_shape(f, d, one->field, NULL), flow_expr(&c, one->value));
            }
        }
    }
}

static void mark_level(const flow *f, object_marks *marks, const int id, const int kind)
{
    const level *const x = &f->levels.items[id];
    if (!x->at.line || !kind) return;
    const object_mark one = {.path = diag_source(x->at.file)->path, .line = x->at.line, .col = x->at.col, .part = x->path, .kind = kind};
    vec_push(marks->places, one);
}

static void flow_defaults_of(flow *f, const decl *d)
{
    for (int k = 0; with_fields(d) && local_state(d) == f->own && k < d->fields.count; k++) {
        const field *x = &d->fields.items[k];
        ctx c = {f, NULL};
        if (x->default_value) unite(f, field_shape(f, d, x, NULL), flow_expr(&c, x->default_value));
    }
}

// What the fields start with: the match's, or this machine's
static void flow_defaults(flow *f)
{
    for (int i = 0; i < f->prog->decls.count; i++) flow_defaults_of(f, f->prog->decls.items[i]);
    for (int i = 0; i < f->prog->local_parts.count; i++) flow_defaults_of(f, f->prog->local_parts.items[i]);
}

// The places of the match's code
static void flow_match(flow *f)
{
    f->own = f->more = false;
    for (int i = 0; i < f->levels.count; i++) f->levels.items[i].group = 0;
    int *groups = NULL; // A function's sets that go with what a call hands it, by number
    for (int round = 0; round < 1000; round++) {
        f->changed = false;
        flow_defaults(f);
        flow_constants(f);
        each_code(f, flow_code);
        for (int i = 0; i < f->links.count; i++) {
            const pair *const p = &f->links.items[i];
            const level *own = &f->levels.items[first(f, p->own)];
            if (own->fixed || own->kept) join(f, p->own, p->theirs);
        }
        if (f->changed) continue;
        groups = arena_alloc((size_t)(f->codes.count + 1) * sizeof *groups);
        for (int i = 0; i < f->levels.count; i++) {
            level *const x = &f->levels.items[i];
            if (x->up != i || x->fixed || x->kept || x->code < 0) continue;
            if (groups[x->code] == OBJECT_GROUPS) keep(f, i); // More than there are numbers for: in the store for all, and what goes with them
            else x->group = ++groups[x->code];
        }
        if (!f->changed) break;
    }
}

// This machine's own places, its state's and its code's, after the match's code: what a view reads is no reason for the match
// to keep an object, and what it makes is its own. So a place of the match's says what one here has, and never the other
// way (join), but for one: an object that goes into a function by a place that keeps none, and which a place of the game's
// shares, might come back as another. That place is kept then, and the match's code gone through again
static bool flow_own(flow *f)
{
    f->own = true;
    for (int round = 0; round < 1000; round++) {
        f->changed = false;
        flow_defaults(f);
        each_code(f, flow_code);
        if (!f->changed) break;
    }
    return !f->more;
}

object_marks *objects_flow(program *prog)
{
    flow all = {.prog = prog}, *const f = &all;
    for (int i = 0; i < prog->decls.count; i++) if (with_fields(prog->decls.items[i])) keep_fields(f, prog->decls.items[i]);
    for (int i = 0; i < prog->local_parts.count; i++) keep_fields(f, prog->local_parts.items[i]);
    each_code(f, keep_code);
    f->own = true;
    each_code(f, keep_code);
    bool any = false;
    for (int i = 0; i < f->levels.count && !any; i++) any = f->levels.items[i].kept;
    if (!any) return NULL;
    do flow_match(f); while (!flow_own(f));
    object_marks *const marks = NEW(object_marks);
    for (int i = 0; i < f->levels.count; i++) {
        const level *const set = &f->levels.items[first(f, i)];
        mark_level(f, marks, i, set->kept ? OBJECT_SHARED : set->group);
    }
    if (!marks->places.count) return NULL;
    object_marks_sort(marks);
    return marks;
}

// ---------------------------------------------------------------------------
// The game compiled again

static bool kept(const type t) { return t.kind == TY_STRUCT && t.decl && t.decl->is_object; }

// The object `e` is the plain value of, or NULL: the checker reads it so where a plain value goes (objects_check.inc)
static const expr *read_plainly(const expr *e)
{
    while (e && (e->kind == E_DEFAULTED || e->kind == E_TRY) && !e->copied) e = e->lhs;
    if (!e || e->copied || e->taken) return NULL;
    const expr *from = NULL;
    if (e->kind == E_LITERAL && e->of_value && e->inits.count == 1) from = e->inits.items[0].value;
    else if (e->kind == E_MEMBER && e->object && e->object->type.decl && e->object->type.decl->is_box) from = e->object;
    return from && kept(from->type) && from->kind != E_LITERAL ? from : NULL;
}

static void lost(const expr *e)
{
    if (!e) return;
    if (e->kind == E_CONDITIONAL || e->kind == E_COALESCE) {
        lost(e->lhs);
        lost(e->rhs);
        return;
    }
    const expr *from = read_plainly(e);
    if (!from) return;
    diag_error(from->at, "this %s is an object the match has in another place too, and this line would keep a copy of it", type_name(e->type));
    diag_note("purrc should have kept it as one here: tell PurrNet about this line. To have a copy, say so, with '.Copy()'");
}

static void lost_in_expr(const expr *e, void *with)
{
    (void)with;
    if (e->kind == E_LIST) for (int i = 0; i < e->args.count; i++) lost(e->args.items[i]);
    // (What a command carries goes to the server: plain values)
    if (e->kind == E_LITERAL && !e->of_value && !(e->type_decl && (e->type_decl->values_of || e->type_decl->is_command))) for (int i = 0; i < e->inits.count; i++) lost(e->inits.items[i].value);
    const bool grows = str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert") || str_eq_c(e->name, "Set") || str_eq_c(e->name, "Fill") || str_eq_c(e->name, "Resize");
    if (grows && (e->call == CALL_LIST || e->call == CALL_MAP || e->call == CALL_GRID)) for (int i = 0; i < e->args.count; i++) lost(e->args.items[i]);
}

static void lost_in_stmt(const stmt *s, void *with)
{
    const decl *const code = with;
    if (s->kind == S_RETURN && !code->is_worker) lost(s->value); // (What a worker gives goes out of its match: plain values)
    if (s->kind != S_ASSIGN || s->op != T_ASSIGN) return;
    const expr *t = s->target;
    if (t->kind == E_MEMBER || t->kind == E_INDEX || (t->kind == E_NAME && t->bind == BIND_FIELD)) lost(s->value);
}

static void lost_in(flow *f, const decl *d, const stmt *body)
{
    if (!body || d->is_operator || (d->generic_of && (d->generic_of == f->prog->object_remake || d->generic_of == f->prog->object_remake_or))) return;
    each_in_stmt(body, &(each_in){.expr = lost_in_expr, .stmt = lost_in_stmt, .with = (void *)d});
}

void objects_lost(const program *prog)
{
    flow f = {.prog = (program *)prog};
    each_code(&f, lost_in);
}
