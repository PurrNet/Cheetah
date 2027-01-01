#include "looked.h"

#include "changes.h"
#include "find.h"
#include "made.h"

// Whether the lists of what a World look gives stay what they are while code reads them: see looked.h.

typedef struct looked {
    const expr *look;
    const expr *value; // The part of it the local has
    VEC(const stmt *) names; // The local, and the ones made of a part of it, which have its lists too
    bool changed;            // Something may have changed the component by here
    bool late;               // A list of it is read after that, or as it happens
} looked;

static bool holds_list(const type t, const int depth)
{
    if (t.kind == TY_STRUCT && t.decl->is_shared) return false; // An object's: every place that has it reads what it is now
    switch (t.kind) {
    case TY_LIST: case TY_MAP: case TY_SET:
        return true;
    case TY_ARRAY: case TY_OPTIONAL: case TY_FAILABLE: case TY_STRUCT: case TY_EVENT: case TY_COMPONENT: case TY_SINGLETON:
        break;
    default:
        return false;
    }
    if (depth > 16) return true;
    for (int i = 0; t.decl && i < t.decl->fields.count; i++) if (holds_list(t.decl->fields.items[i].type, depth + 1)) return true;
    return false;
}

// ---------------------------------------------------------------------------
// What reads a list

// How often a local is named, and how often only for a part of it with no list in it (`bag.size`, `bag.at.x`)
typedef struct naming {
    const looked *l;
    int named, plain;
} naming;

static bool names_it(const looked *l, const expr *e)
{
    if (e->kind != E_NAME || e->bind != BIND_LOCAL || e->out_local) return false; // (An `out var` makes it)
    for (int i = 0; i < l->names.count; i++) if (e->local == l->names.items[i] || str_eq(e->name, l->names.items[i]->name)) return true;
    return false;
}

// Whether `e` is a field of a local or of a struct in it, by names alone
static bool field_of_it(const looked *l, const expr *e)
{
    while (e->kind == E_MEMBER && e->field && !e->property && !e->local_field && e->object
           && (e->object->type.kind == TY_STRUCT || e->object->type.kind == TY_COMPONENT)) e = e->object;
    return names_it(l, e);
}

static void name_seen(const expr *e, void *with)
{
    naming *n = with;
    if (names_it(n->l, e)) n->named++;
    // The first step from the name to what holds no list: counted once for the name it starts at
    else if (e->kind == E_MEMBER && field_of_it(n->l, e) && !holds_list(e->type, 0) && holds_list(e->object->type, 0)) n->plain++;
}

static void no_stmt(const stmt *s, void *with)
{
    (void)s;
    (void)with;
}

static void no_expr(const expr *e, void *with)
{
    (void)e;
    (void)with;
}

static int list_reads(const looked *l, const expr *e)
{
    naming n = {.l = l};
    if (e) each_in_expr(e, &(each_in){name_seen, no_stmt, &n});
    return n.named - n.plain;
}

static bool reads_in_stmt(const looked *l, const stmt *s)
{
    naming n = {.l = l};
    each_in_stmt(s, &(each_in){name_seen, no_stmt, &n});
    return n.named > n.plain;
}

// ---------------------------------------------------------------------------
// What changes one

typedef struct changing {
    const expr *look;
    const expr *value; // The part of it that's asked about: itself, or what's come to from it, through objects too
    const expr *but; // What isn't asked: only what's in it is
    const field *part; // The one field of the component that's asked about: NULL for all of it
    bool changes;
} changing;

// Whether `value` is come to through an object's field that changes, which another name can have changed. (It goes the way
// looked_at does in codegen.c, by fields and indexes alone: what that learns to go through, a `!` say, this has to as well)
static bool through_changed(const expr *value, const change *c)
{
    for (const expr *e = value; c->object && e && (e->kind == E_MEMBER || e->kind == E_INDEX); e = e->object) {
        if (e->kind == E_MEMBER && e->object->type.kind == TY_STRUCT && e->object->type.decl == c->object && (!c->in || c->in == e->field)) return true;
    }
    return false;
}

static void change_seen_here(const change *c, void *with)
{
    changing *w = with;
    w->changes |= through_changed(w->value, c);
    if (w->look->world_previous) return; // The tick's start is what it is, whatever the tick changes
    if (w->part && c->of && c->of == w->look->type_decl && c->in && c->in != w->part) return; // Another field of it
    // (A local's change is none of the world's: the look is made already)
    w->changes |= c->anything || (c->of && (c->of == w->look->type_decl || made_look_goes_by(w->look, c->of)));
}

static void change_in_expr(const expr *e, void *with)
{
    changing *w = with;
    // (An Edit changes what its block does, which is asked in its turn)
    if (w->part && e->call == CALL_WORLD && e->block && str_eq_c(e->name, "Edit") && !e->arg_mut && !e->arg_out) return;
    if (e != w->but) changes_of_expr(e, change_seen_here, w);
}

static void change_in_stmt(const stmt *s, void *with)
{
    changes_of_stmt(s, change_seen_here, with);
}

// Whether anything in `e` changes it, but what `but` does itself
static bool changes_inside(const looked *l, const expr *e, const expr *but)
{
    changing w = {.look = l->look, .value = l->value, .but = but};
    if (e) each_in_expr(e, &(each_in){change_in_expr, change_in_stmt, &w});
    return w.changes;
}

static bool changes_itself(const looked *l, const expr *e)
{
    changing w = {.look = l->look, .value = l->value};
    if (e) changes_of_expr(e, change_seen_here, &w);
    return w.changes;
}

static bool changes_inside_stmt(const looked *l, const stmt *s)
{
    changing w = {.look = l->look, .value = l->value};
    if (s) each_in_stmt(s, &(each_in){change_in_expr, change_in_stmt, &w});
    return w.changes;
}

// ---------------------------------------------------------------------------
// What else has its lists

static bool part_of_it(const looked *l, const expr *e)
{
    while ((e->kind == E_MEMBER && !e->property) || e->kind == E_INDEX) e = e->object;
    return names_it(l, e);
}

static void named_too(looked *l, const stmt *local)
{
    for (int i = 0; i < l->names.count; i++) if (l->names.items[i] == local) return;
    vec_push(l->names, local);
}

// A read-only local made of a part of it, or a foreach's element, whose reads are then its own. (Anything else that takes
// one of its lists has a copy: is_fresh and gen_value_of in codegen.c. Whether such a local has one too isn't asked:
// local_borrows)
static void kept_stmt(const stmt *s, void *with)
{
    looked *l = with;
    if (s->kind == S_VAR && !s->is_mut && s->value && holds_list(s->type, 0) && part_of_it(l, s->value)) named_too(l, s);
    if (s->kind == S_FOREACH && holds_list(s->type, 0) && list_reads(l, s->value) > 0) named_too(l, s);
}

// ---------------------------------------------------------------------------
// The statements, in the order they run

// Whether a call is handed a list of it, which it can read as it runs, and not only numbers worked out of one before
static bool handed_list(const looked *l, const expr *call)
{
    if (call->block || (call->method && call->method->takes_action)) return list_reads(l, call) > 0;
    int left = list_reads(l, call);
    const expr *const parts[] = {call->object, call->lhs, call->rhs, call->cond};
    for (size_t i = 0; i < sizeof parts / sizeof parts[0]; i++) if (parts[i] && !holds_list(parts[i]->type, 0)) left -= list_reads(l, parts[i]);
    for (int i = 0; i < call->args.count; i++) if (!holds_list(call->args.items[i]->type, 0)) left -= list_reads(l, call->args.items[i]);
    for (int i = 0; i < call->written.count; i++) if (!holds_list(call->written.items[i]->type, 0)) left -= list_reads(l, call->written.items[i]);
    return left > 0;
}

// A statement's expression. Which of its parts is worked out first isn't asked: one that changes the component and
// another that reads a list of it are one late read. What the whole of it does itself, a call's own work, comes after
// what it's handed.
static void look_expr(looked *l, const expr *e)
{
    if (!e) return;
    const expr *last = e;
    while (last && (last->kind == E_UNARY || (last->kind == E_MEMBER && !last->property)) && !last->method) last = last->kind == E_UNARY ? last->lhs : last->object;
    const bool inside = changes_inside(l, e, last), itself = changes_itself(l, last);
    if (list_reads(l, e) > 0) {
        each_in_expr(e, &(each_in){no_expr, kept_stmt, l});
        if (l->changed || inside || (itself && handed_list(l, last))) l->late = true;
    }
    l->changed |= inside || itself;
}

// All of a statement as one: a loop, which comes round to what it changed
static void look_whole(looked *l, const stmt *s)
{
    const bool changes = changes_inside_stmt(l, s);
    if (reads_in_stmt(l, s)) {
        each_in_stmt(s, &(each_in){no_expr, kept_stmt, l});
        l->late |= l->changed || changes;
    }
    l->changed |= changes;
}

// Whether nothing after a statement in its block runs once it has. (Not for a `break`, which code after its loop or
// switch comes after)
static bool returns(const stmt *s)
{
    while (s && s->kind == S_BLOCK && s->stmts.count) s = s->stmts.items[s->stmts.count - 1];
    return s && (s->kind == S_RETURN || s->kind == S_FAIL);
}

static void look_stmt(looked *l, const stmt *s)
{
    if (!s || l->late) return;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) look_stmt(l, s->stmts.items[i]);
        return;
    case S_VAR:
    case S_EXPR:
    case S_RETURN:
    case S_FAIL:
        look_expr(l, s->value);
        kept_stmt(s, l);
        return;
    case S_ASSIGN: {
        const bool finds = changes_inside(l, s->target, NULL);
        if (s->property_set || s->operator_decl || list_reads(l, s->target) > 0 || (finds && list_reads(l, s->value) > 0)) {
            look_whole(l, s);
            return;
        }
        look_expr(l, s->value);
        kept_stmt(s, l);
        changing w = {.look = l->look, .value = l->value}; // The place is written once its value is worked out
        changes_of_stmt(s, change_seen_here, &w);
        l->changed |= finds || w.changes;
        return;
    }
    case S_IF: {
        look_expr(l, s->cond);
        const bool before = l->changed;
        look_stmt(l, s->then_stmt);
        const bool then = l->changed && !returns(s->then_stmt);
        l->changed = before;
        look_stmt(l, s->else_stmt);
        l->changed = then || (l->changed && !returns(s->else_stmt));
        return;
    }
    case S_SWITCH: {
        look_expr(l, s->cond);
        const bool before = l->changed;
        bool after = before;
        for (int i = 0; i < s->cases.count; i++) {
            l->changed = before;
            for (int k = 0; k < s->cases.items[i].body.count; k++) look_stmt(l, s->cases.items[i].body.items[k]);
            after |= l->changed;
        }
        l->changed = after;
        return;
    }
    default:
        look_whole(l, s);
        return;
    }
}

bool looked_lists_stay(const expr *look, const expr *value, const stmt *local, stmt *const *run, const int count)
{
    looked l = {.look = look, .value = value};
    vec_push(l.names, local);
    for (int i = 0; i < count && !l.late; i++) look_stmt(&l, run[i]);
    return !l.late;
}

bool looked_unchanged(const expr *look, const stmt *loop)
{
    const expr *e = loop->value;
    while (e != look && (e->kind == E_MEMBER || e->kind == E_INDEX) && e->object != look) e = e->object;
    changing w = {.look = look, .value = loop->value, .part = e != look && e->kind == E_MEMBER ? e->field : NULL};
    if (loop->then_stmt) each_in_stmt(loop->then_stmt, &(each_in){change_in_expr, change_in_stmt, &w});
    return !w.changes;
}
