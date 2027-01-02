#include "mentions.h"

#include <stdio.h>
#include <string.h>

#include "find.h"
#include "purity.h"
#include "types.h"

// Which types of objects stay plain values: see mentions.h, which has the list this goes by.
//
// `each_in` goes to every expression and every statement of the game's code once, and to what is around one before it. An
// expression puts its type in the store, unless it's made there or what is around it said that it's fine. So whatever this
// file has never heard of does.

typedef struct finder {
    const program *prog;
    stored_types *found;
    address_set fine;  // The expressions that are on the list
    address_set alone; // The calls that are all that runs in their statement
    address_set shut;  // The names of a local list that are in a block which may change it, or keep it
    const decl *code;  // The function, handler, system or method the code is of
    bool waits;        // It's async: it goes on while other code runs
} finder;

static size_t slot_of(const address_set *in, const void *one)
{
    size_t at = (((size_t)one >> 4) * 0x9E3779B97F4A7C15ull >> 20) & (size_t)(in->room - 1);
    while (in->at[at] && in->at[at] != one) at = (at + 1) & (size_t)(in->room - 1);
    return at;
}

static bool is_in(const address_set *in, const void *one) { return in->room && in->at[slot_of(in, one)]; }

static void put_in(address_set *in, const void *one)
{
    if (in->count * 2 >= in->room) {
        const address_set old = *in;
        in->room = old.room ? old.room * 2 : 1024;
        in->at = arena_alloc((size_t)in->room * sizeof *in->at);
        for (int i = 0; i < old.room; i++) if (old.at[i]) in->at[slot_of(in, old.at[i])] = old.at[i];
    }
    const size_t at = slot_of(in, one);
    if (!in->at[at]) in->count++;
    in->at[at] = one;
}

// ---------------------------------------------------------------------------
// Types

// The T of a T?, or of the struct a field keeps one in
static type unwrapped(type t)
{
    while (t.decl && (t.kind == TY_OPTIONAL || (t.kind == TY_STRUCT && t.decl->optional_of))) t = t.decl->fields.items[0].type;
    return t;
}

static bool of_objects(const finder *f, const decl *d) { return decl_home(d) && f->found->says[decl_home(d)->src->file]; }
static bool is_component(const type t) { return t.kind == TY_COMPONENT || t.kind == TY_SINGLETON; }

// Whether what has the type is an object: each list, map, set, grid and array, and each class the game declares
static bool is_object(const finder *f, const type t)
{
    for (int i = 0; i < f->found->plain.count; i++) if (f->found->plain.items[i] == t.decl) return false;
    return t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET || t.kind == TY_GRID || t.kind == TY_ARRAY || (t.kind == TY_STRUCT && of_objects(f, t.decl) && !t.decl->callable); // (A function is no object: nothing in one changes)
}

// (`List<Entity>` for a `List<Entity<Unit>>` too)
static const char *name_of(const type t) { return type_name((type){t.kind, t.decl}); }

static void in_store(finder *f, const type t, const mention why, const loc at)
{
    stored_type *one = NULL;
    for (int i = 0; i < f->found->types.count && !one; i++) if (f->found->types.items[i].decl == t.decl) one = &f->found->types.items[i];
    if (!one) {
        const stored_type first = {.decl = t.decl, .name = str_to_cstr(str_from(name_of(t))), .at = at};
        vec_push(f->found->types, first);
        one = &f->found->types.items[f->found->types.count - 1];
    }
    one->ways |= 1u << why;
}

// Something else has it too, or may: the type is in the store, or, of a plain value, those of the objects in it
static void store(finder *f, const type of, const mention why, const loc at)
{
    const type t = unwrapped(of);
    if (!t.decl || t.decl->query_row) return; // (A query's row only names components)
    if (is_object(f, t)) in_store(f, t, why, at);
    else if (t.kind == TY_STRUCT || t.kind == TY_LIST || is_component(t)) {
        for (int i = 0; i < t.decl->fields.count; i++) store(f, t.decl->fields.items[i].type, why, at);
    }
}

// ---------------------------------------------------------------------------
// What is on the list

static void say_fine(finder *f, const expr *e) { put_in(&f->fine, e); }

// 1. Made there and then, so nothing else has it
static bool is_made(const expr *e)
{
    return e->kind == E_LIST || e->kind == E_LITERAL || e->kind == E_NULL || e->kind == E_DEFAULT || (e->kind == E_CALL && e->call == CALL_NEW_GRID);
}

static bool is_list(const type t) { return t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET; }

// ...or by a function: each `return` of one is gone through itself, and gives a list of its own or puts the type in the store
static bool is_given(const finder *f, const expr *e)
{
    const decl *const by = e->kind == E_CALL || e->kind == E_METHOD ? e->method : NULL;
    return by && by->body && !by->is_async && !by->gives_ref && !e->copied && is_list(e->type) && of_objects(f, by);
}

static bool is_fine(const finder *f, const expr *e) { return is_made(e) || is_given(f, e) || is_in(&f->fine, e); }

// 5. A list that a local has: `near`, declared with a value or given one later. (A foreach's, an `out`'s and one after `is` are
// names of what something else has)
static bool is_own(const finder *f, const expr *e)
{
    const stmt *const local = e && e->kind == E_NAME && e->bind == BIND_LOCAL && !e->copied && is_list(e->type) ? e->local : NULL;
    return local && local->kind == S_VAR && (local->value || local->delayed) && !local->ref && !local->names_same && !local->lent && !local->out_decl && !f->waits && !is_in(&f->shut, e);
}

// What a path starts at: `near` of `near[i].x`
static const expr *root_of(const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX || e->kind == E_DEFAULTED)) e = e->kind == E_DEFAULTED ? e->lhs : e->object;
    return e;
}

// 2. A path that starts at a component: `c.bag[i].item`, and in its own code `bag[i].item`. (In a class's own that's a step
// from an object something calls, which is in the store)
static bool is_path(const expr *e)
{
    while ((e->kind == E_MEMBER || e->kind == E_INDEX || e->kind == E_DEFAULTED) && !e->copied && !is_component(e->type)) e = e->kind == E_DEFAULTED ? e->lhs : e->object;
    return !e->copied && (is_component(e->type) || (e->kind == E_NAME && e->bind == BIND_FIELD));
}

// ...or what one of these is called on: they give nothing but an element, and keep nothing but what they're given
static bool is_named(const expr *e)
{
    static const char *const of_lists[] = {"Add", "Insert", "Remove", "RemoveAt", "Clear", "Resize", "Contains", "IndexOf", NULL};
    static const char *const of_maps[] = {"Add", "Has", "Get", "TryGet", "Remove", "Clear", NULL};
    const char *const *all = e->call == CALL_LIST ? of_lists : e->call == CALL_MAP ? of_maps : NULL;
    for (; all && *all; all++) if (str_eq_c(e->name, *all)) return true;
    return false;
}

// ...of those, the ones that change nothing. A Sort is one more that a local's own list can have
static bool only_looks(const expr *e)
{
    return is_named(e) && (str_eq_c(e->name, "Contains") || str_eq_c(e->name, "IndexOf") || str_eq_c(e->name, "Has") || str_eq_c(e->name, "Get") || str_eq_c(e->name, "TryGet"));
}
static bool is_sort(const expr *e) { return e->call == CALL_LIST && e->block && str_eq_c(e->name, "Sort"); }

// Whether a call hands `e->args[i]` on to be changed
static bool changes_arg(const expr *e, const int i)
{
    return e->args.items[i]->is_out || (e->method && i < e->method->params.count && e->method->params.items[i].mode == PARAM_MUT);
}

typedef struct changing {
    const stmt *local;
    bool found;
} changing;

static bool starts_at(const expr *path, const stmt *local)
{
    const expr *const root = root_of(path);
    return root && root->kind == E_NAME && root->bind == BIND_LOCAL && root->local == local;
}

static void change_in_expr(const expr *e, void *with)
{
    changing *const c = with;
    if (e->object && starts_at(e->object, c->local)) c->found |= e->method ? e->method->is_mut_method : e->kind != E_MEMBER && e->kind != E_INDEX && !only_looks(e);
    for (int i = 0; i < e->args.count; i++) if (changes_arg(e, i) && starts_at(e->args.items[i], c->local)) c->found = true;
}

static void change_in_stmt(const stmt *s, void *with)
{
    changing *const c = with;
    if (starts_at(s->target, c->local) || ((s->ref || (s->kind == S_FOREACH && s->is_mut)) && starts_at(s->value, c->local))) c->found = true;
}

// Whether anything in `body` changes the list `local` has, or an item of it, or gives it another
static bool changes_in(const stmt *body, const stmt *local)
{
    changing c = {.local = local};
    each_in_stmt(body, &(each_in){change_in_expr, change_in_stmt, &c});
    return c.found;
}

// 3. Whether `e` itself, and not what is in it, runs some of the game's code or changes something. All does but what is known
// not to: `whole` is all that the statement works out, which can change a list or a map as its last step
static bool runs(const expr *e, const void *whole)
{
    if (e->method) return true; // (An operator of the game's, a getter)
    if (e->made) return true; // A look at what was just spawned runs its [Made] function (made.h)
    for (int i = 0; i < e->args.count; i++) if (e->args.items[i]->is_out && !e->args.items[i]->out_local) return true; // (A new local is no change)
    switch ((int)e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_NAME: case E_MEMBER: case E_INDEX: case E_THIS: case E_DEFAULT: case E_NULL:
    case E_BINARY: case E_UNARY: case E_CONDITIONAL: case E_COALESCE: case E_DEFAULTED: case E_LITERAL: case E_LIST: case E_INTERP:
        return false;
    }
    switch ((int)e->call) {
    case CALL_CONSTRUCT: case CALL_NEW_GRID: case CALL_EXISTS:
    case CALL_BUILTIN: // One of builtins.c's functions, which are the engine's own and given numbers and text: Math's, Debug.Log
        return false;
    case CALL_LIST: // (They compare numbers and names, or ask which object one is: a class's own `==` isn't let there)
        return e != whole && !str_eq_c(e->name, "Contains") && !str_eq_c(e->name, "IndexOf");
    case CALL_MAP:
        return e != whole && !str_eq_c(e->name, "Has") && !str_eq_c(e->name, "Get") && !str_eq_c(e->name, "TryGet");
    case CALL_WORLD: // (A Set or an Edit is a statement of its own)
        return false;
    }
    return true;
}

// 6. Whether a value of the type is an object, or has one in it
static bool has_object(const finder *f, const type of)
{
    const type t = unwrapped(of);
    if (!t.decl) return false;
    if (is_object(f, t)) return true;
    for (int i = 0; (t.kind == TY_STRUCT || is_component(t)) && i < t.decl->fields.count; i++) if (has_object(f, t.decl->fields.items[i].type)) return true;
    return false;
}

static bool is_class(const finder *f, const type t) { return t.kind == TY_STRUCT && is_object(f, t); }

// Whether a local is a variable of its own, and not one more name of a place: a query's row is the entity's
static bool is_variable(const stmt *s) { return s && !s->ref && !s->ref_at && !s->names_same && !s->lent && !s->out_decl && !s->query; }

// What a foreach goes over, by a path: `c.units`, `c.bags[i].items`, and `items` in a component's or a class's own code
static bool goes_by_path(const stmt *s)
{
    for (const expr *e = s->value; e && !is_component(e->type); e = e->object) if (e->kind == E_DEFAULTED || (e->kind == E_MEMBER && e->property)) return false;
    return !s->query && !s->ref_at && is_list(s->value->type) && is_path(s->value);
}

typedef struct leaving {
    const finder *f;
    const expr *over; // The path
    bool through;     // ...which goes through another object
    bool changes;
} leaving;

// Whether a change of this local list is of nothing on the path: another name can have what's in the store, `rows = c.rows;`
static bool is_apart(const leaving *l, const expr *list)
{
    if (!is_own(l->f, list)) return false;
    for (const expr *e = l->over->object; e && !is_component(e->type); e = e->object) if (e->type.decl == list->type.decl) return false;
    return true;
}

// Whether what an assignment gives a value to is no list that something has, nothing in one and no object that one is in: a
// variable, an item of a local's own list, or a number, a text or the like in a component or an object. (Which item a path
// goes through is worked out before the loop: `c.bags[c.at]` is the same bag when its body changes `c.at`)
static bool is_beside(const leaving *l, const expr *to)
{
    const finder *const f = l->f;
    if (to->kind == E_NAME && to->bind == BIND_LOCAL) return is_variable(to->local);
    if (to->kind == E_INDEX && is_apart(l, to->object)) return true;
    if (has_object(f, to->type)) return false;
    for (; to->kind == E_MEMBER && !to->property && !is_component(to->type); to = to->object) if (is_component(to->object->type) || is_class(f, to->object->type)) return true;
    if (to->kind == E_INDEX) return is_apart(l, to->object);
    if (to->kind != E_NAME) return false;
    if (to->bind == BIND_LOCAL) return is_variable(to->local);
    const decl *const of = to->bind == BIND_FIELD ? f->code->owner : NULL;
    return of && (of->kind == DECL_COMPONENT || of->kind == DECL_SINGLETON || is_class(f, (type){TY_STRUCT, (decl *)of}));
}

static void leave_in_expr(const expr *e, void *with)
{
    leaving *const l = with;
    for (int i = 0; i < e->args.count; i++) if (changes_arg(e, i) && !e->args.items[i]->out_local) l->changes = true;
    if (e->kind == E_STEP || e->kind == E_BLOCK || e->kind == E_IS || e->kind == E_SWITCH) return; // (What a step or a block does is a statement in it)
    if (e->call == CALL_LIST || e->call == CALL_MAP) l->changes |= !only_looks(e) && !((is_named(e) || is_sort(e)) && is_apart(l, e->object));
    else if (e->call == CALL_WORLD) l->changes |= !pure_look(e);
    // (A pure function takes nothing to change, and every other object it can come to is a plain value to what said so)
    else l->changes |= e->method && !e->made ? l->through || !e->method->pure : runs(e, NULL);
}

static void leave_in_stmt(const stmt *s, void *with)
{
    leaving *const l = with;
    if (s->kind == S_PARALLEL || s->property_set || s->operator_decl || s->ref || (s->kind == S_ASSIGN && !is_beside(l, s->target))) l->changes = true;
}

// Whether what a foreach does leaves the list that a path leads to as it is, and the path leading to it
static bool leaves_list(const finder *f, const stmt *s)
{
    if (f->waits || !goes_by_path(s)) return false;
    leaving l = {.f = f, .over = s->value};
    for (const expr *e = s->value->object; e && !is_component(e->type); e = e->object) l.through |= is_object(f, unwrapped(e->type));
    l.through |= f->code->owner && is_class(f, (type){TY_STRUCT, f->code->owner}); // (`items` in a class's own code is this object's)
    each_in_stmt(s->then_stmt, &(each_in){leave_in_expr, leave_in_stmt, &l});
    return !l.changes;
}

static void run_over(const expr *e, void *with)
{
    if (!is_made(e) && !is_component(e->type) && !is_given(with, e) && !is_own(with, e)) store(with, e->type, M_CALL, e->at); // (No other code can change a local's own)
}

typedef struct running {
    const expr *whole;
    const expr *last;
    int count;
} running;

static void count_run(const expr *e, void *with)
{
    running *const r = with;
    if (runs(e, r->whole)) r->last = e, r->count++;
}

static void no_stmt(const stmt *s, void *with) { (void)s, (void)with; }

// What one statement works out by itself: `what`, and not the statements in it. `operated`: `a += b` by a function too
static void at_once(finder *f, const expr *const *what, const int count, const bool operated)
{
    running r = {.count = operated};
    for (int i = 0, some = 0; i < count; i++) if (what[i]) r.whole = some++ ? NULL : what[i];
    for (int i = 0; i < count; i++) each_in_expr(what[i], &(each_in){count_run, no_stmt, &r});
    for (int i = 0; r.count && i < count; i++) each_in_expr(what[i], &(each_in){run_over, no_stmt, f});
    if (r.count == 1 && r.last) put_in(&f->alone, r.last);
}

// ---------------------------------------------------------------------------
// The code

static void see_stmt(const stmt *s, void *with);

// Whether `d` can change an entity's `comp` while it runs. Code changes only what it's given: that one itself, any by a World,
// and what its caller writes in a block, or by a look at one it has just spawned, which its [Made] function changes (made.h)
static bool reaches(const decl *d, const decl *comp)
{
    if (d->sees_made || d->is_async || (d->is_mut_method && d->owner == comp)) return true;
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        if (p->type.kind == TY_ACTION || (p->mode == PARAM_MUT && (p->type.kind == TY_WORLD || p->type.decl == comp))) return true;
    }
    return false;
}

// Code that can't write to a component it's handed has a copy of it, whose objects are the component's own. A plain one is as
// good if the call is all that runs in its statement: between the copy and the end of the call only the called function runs,
// and that can't reach the component. (In a file of values the copy is one of all that's in it, whatever runs)
static void see_call(finder *f, const decl *d, const expr *call)
{
    if (!of_objects(f, d)) return;
    const bool alone = is_in(&f->alone, call);
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        if (is_component(p->type) && p->mode != PARAM_MUT && (!alone || reaches(d, p->type.decl))) store(f, p->type, M_HANDED, call->at);
    }
    if (d->owner && (d->owner->kind == DECL_COMPONENT || d->owner->kind == DECL_SINGLETON) && !d->is_mut_method && (!alone || reaches(d, d->owner))) store(f, (type){TY_COMPONENT, d->owner}, M_HANDED, call->at);
}

// What `seen` has of an expression: its place in the file and its type, not its address. The generator copies some to write them
// in another way, and what one of the same place and type says of an object has been said
static const void *mark_of(const expr *e)
{
    const size_t parts[] = {(size_t)e->at.file, (size_t)e->at.line, (size_t)e->at.col, (size_t)e->type.kind, (size_t)e->type.decl};
    size_t mark = 0;
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) mark = (mark ^ parts[i]) * 0x9E3779B97F4A7C15ull, mark ^= mark >> 29;
    return (const void *)(mark | 1);
}

// `a == b`, `c.units.Contains(a)`: of two objects, whether they're one. Only the store can tell, wherever they come from
static void see_compared(finder *f, const expr *e)
{
    if (e->kind == E_BINARY && (e->op == T_EQ || e->op == T_NE) && !e->method) {
        const type l = unwrapped(e->lhs->type), r = unwrapped(e->rhs->type);
        if (l.kind == TY_STRUCT && l.decl == r.decl && is_object(f, l)) in_store(f, l, M_USED, e->at);
    }
    if (e->call == CALL_LIST && (str_eq_c(e->name, "Contains") || str_eq_c(e->name, "IndexOf") || str_eq_c(e->name, "Remove"))) {
        const type one = e->object ? unwrapped(e->object->type.decl->fields.items[0].type) : (type){0};
        if (one.kind == TY_STRUCT && is_object(f, one)) in_store(f, one, M_USED, e->at);
    }
}

typedef struct block_names {
    finder *f;
    const stmt *block;  // NULL where it may keep what it names, or run later: a lambda, a Sort's comparison, an Edit
    address_set inside; // What it declares
} block_names;

static void declared_in(const stmt *s, void *with) { put_in(&((block_names *)with)->inside, s); }
static void no_expr(const expr *e, void *with) { (void)e, (void)with; }
static void shut_name(const expr *e, void *with)
{
    block_names *const b = with;
    if (e->kind == E_NAME && e->bind == BIND_LOCAL && is_list(e->type) && !is_in(&b->inside, e->local) && (!b->block || changes_in(b->block, e->local))) put_in(&b->f->shut, e);
}

// The names in the block of `e` of lists that locals around it have
static void see_block(finder *f, const expr *e)
{
    if (!e->block && !e->lambda_body && !e->compare[0] && !e->compare[1]) return;
    block_names b = {.f = f, .block = e->kind == E_BLOCK ? e->block : NULL, .inside = {.room = 16, .at = arena_alloc(16 * sizeof(void *))}};
    const stmt *const parts[] = {e->block, e->compare[0], e->compare[1]};
    for (int i = 0; i < 3; i++) each_in_stmt(parts[i], &(each_in){no_expr, declared_in, &b});
    for (int i = 0; i < 3; i++) each_in_stmt(parts[i], &(each_in){shut_name, no_stmt, &b});
    each_in_expr(e->lambda_body, &(each_in){shut_name, no_stmt, &b});
}

static void see_expr(const expr *e, void *with)
{
    finder *const f = with;
    see_block(f, e);
    for (int i = 0; i < e->args.count; i++) if (changes_arg(e, i) && is_own(f, root_of(e->args.items[i]))) put_in(&f->shut, root_of(e->args.items[i]));
    if (e->method && e->method->is_mut_method && is_own(f, root_of(e->object))) put_in(&f->shut, root_of(e->object));
    if (is_own(f, e->object) && (e->kind == E_MEMBER || e->kind == E_INDEX || only_looks(e))) say_fine(f, e->object);
    if (f->prog->sharing->out) put_in(&f->found->seen, mark_of(e));
    if (!is_fine(f, e) && !names_no_value(e)) {
        store(f, e->type, M_USED, e->at);
        const type t = unwrapped(e->type);
        for (int i = 0; e->copied && t.decl && i < t.decl->fields.count; i++) store(f, t.decl->fields.items[i].type, M_COPIED, e->at);
    }
    if (e->method) see_call(f, e->method, e);
    see_compared(f, e);
    if (e->kind == E_DEFAULTED && is_fine(f, e)) say_fine(f, e->lhs); // The same object
    if (e->object && (e->kind == E_MEMBER || e->kind == E_INDEX || is_named(e)) && is_path(e->object)) say_fine(f, e->object);
    if (e->object && is_component(e->object->type)) say_fine(f, e->object);
    for (int i = 0; (e->method || e->block) && i < e->args.count; i++) if (is_component(e->args.items[i]->type)) say_fine(f, e->args.items[i]); // (`see_call`, and the name an Edit's block has for it)
}

static void see_stmt(const stmt *s, void *with)
{
    finder *const f = with;
    const expr *const what[] = {s->cond, s->value, s->target, s->by, s->offset, s->property_set == s->value ? NULL : s->property_set};
    at_once(f, what, sizeof what / sizeof *what, s->operator_decl);
    if (s->kind == S_ASSIGN && is_path(s->target)) say_fine(f, s->target); // Another object is put there
    if (s->ref && is_own(f, root_of(s->value))) put_in(&f->shut, root_of(s->value)); // (A name of a place in it)
    const expr *const whole = s->kind == S_EXPR || s->kind == S_VAR ? s->value : s->kind == S_IF ? s->cond : NULL;
    if (s->kind == S_ASSIGN && is_own(f, s->target)) say_fine(f, s->target);
    if (s->kind == S_RETURN && is_own(f, s->value)) say_fine(f, s->value);
    if (s->kind == S_FOREACH && is_own(f, s->value) && !s->is_mut && !changes_in(s->then_stmt, s->value->local)) say_fine(f, s->value);
    if (s->kind == S_FOREACH && leaves_list(f, s)) say_fine(f, s->value);
    if (whole && (is_named(whole) || is_sort(whole)) && is_own(f, whole->object)) say_fine(f, whole->object);
}

static void see(finder *f, const expr *value, const stmt *body)
{
    const each_in all = {see_expr, see_stmt, f};
    each_in_expr(value, &all);
    each_in_stmt(body, &all);
}

static void see_code(finder *f, const decl *d, const stmt *body)
{
    f->code = d;
    f->waits = d->is_async;
    if (of_objects(f, d)) see(f, NULL, body);
    f->waits = false;
}

static void see_attributes(finder *f, const attribute *all, const int count)
{
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < all[i].values.count; k++) see(f, all[i].values.items[k], NULL);
        see(f, all[i].call, NULL);
    }
}

static void see_decl(finder *f, const decl *d)
{
    see_code(f, d, d->body), see_code(f, d, d->sanitize), see_code(f, d, d->extrapolate); // (The last two are an input's, and the first its Sample)
    for (int i = 0; i < d->methods.count; i++) {
        const decl *m = d->methods.items[i];
        see_code(f, m, m->body);
        if (m->placement_method) see_code(f, m->placement_method, m->placement_method->body);
    }
    if (!of_objects(f, d)) return;
    for (int i = 0; d->prefab_checked && i < d->prefab_checked->entities.count; i++) see(f, d->prefab_checked->entities.items[i].spawn, NULL);
    see(f, d->value, NULL); // (A constant's can name another one twice: `[FIRST, FIRST]`)
    see_attributes(f, d->attributes.items, d->attributes.count);
    const decl *of = d->data_shape ? d->data_shape : d; // What `data Item { ... }` holds
    for (int i = 0; i < of->fields.count; i++) {
        const field *one = &of->fields.items[i];
        see(f, one->default_value, NULL);
        see_attributes(f, one->attributes.items, one->attributes.count); // `[Clamp(-MOST, MOST)]`
    }
    for (int i = 0; i < d->data_rows.count; i++) see(f, d->data_rows.items[i]->value, NULL);
}

// ---------------------------------------------------------------------------
// Which files are of a language with objects, and what is a plain value in it

// `// plain values: Row,Cell`, the last line of Purr a front end wrote from such a language. NULL without one
static const char *plain_line(const source *src)
{
    static const char says[] = "// plain values:";
    if (!src || !src->text) return NULL;
    size_t end = src->len;
    while (end && (src->text[end - 1] == '\n' || src->text[end - 1] == '\r' || src->text[end - 1] == ' ')) end--;
    size_t at = end;
    while (at && src->text[at - 1] != '\n') at--;
    if (end - at < sizeof says - 1 || memcmp(src->text + at, says, sizeof says - 1) != 0) return NULL;
    at += sizeof says - 1;
    while (at < end && src->text[at] == ' ') at++;
    char *names = arena_alloc(end - at + 1);
    memcpy(names, src->text + at, end - at);
    return names;
}

// What the names mean in the file `from`, as everywhere in it: `Row`, `Godot.Rect2`, a generic struct, each kind of it, and
// `List<Row>`, C#'s events. One the file doesn't see names nothing, and what it was for is an object
static void read_plain(finder *f, const char *names, const unit *from)
{
    const program *const prog = f->prog;
    while (names && *names) {
        const char *end = strchr(names, ',');
        int len = end ? (int)(end - names) : (int)strlen(names);
        const bool list = len > 6 && memcmp(names, "List<", 5) == 0;
        const decl *d = type_named(prog, from, list ? (str){names + 5, len - 6} : (str){names, len});
        for (int i = 0; d && list && i < prog->lists.count; i++) if (prog->lists.items[i]->fields.items[0].type.decl == d) vec_push(f->found->plain, prog->lists.items[i]);
        for (int i = 0; d && !list && i < prog->decls.count; i++) if (prog->decls.items[i] == d || prog->decls.items[i]->generic_of == d) vec_push(f->found->plain, prog->decls.items[i]);
        names = end ? end + 1 : NULL;
    }
}

// ---------------------------------------------------------------------------
// What it found

static void write_out(const stored_types *found, const char *to)
{
    static const char *const words[M_COUNT] = {"used", "copied", "handed", "call"};
    FILE *file = strcmp(to, "-") == 0 ? stdout : fopen(to, "wb");
    if (!file) {
        diag_error_rule((loc){0}, "can't write '%s'", to);
        return;
    }
    for (int i = 0; i < found->types.count; i++) {
        const stored_type *one = &found->types.items[i];
        const source *src = diag_source(one->at.file);
        fprintf(file, "%s\t%s:%d\t", one->name, src && src->path ? src->path : "", one->at.line);
        for (int k = 0, any = 0; k < M_COUNT; k++) if (one->ways >> k & 1) fprintf(file, "%s%s", any++ ? "," : "", words[k]);
        fprintf(file, "\n");
    }
    if (file != stdout) fclose(file);
}

bool type_stored(const stored_types *found, const type of)
{
    const type t = unwrapped(of);
    for (int i = 0; found && t.decl && i < found->types.count; i++) if (strcmp(found->types.items[i].name, name_of(t)) == 0) return true;
    return false;
}

// The types in the store, from the tree as it is now, and all it went to, after `seen`
static stored_types *go_through(const program *prog, const address_set seen)
{
    finder all = {.prog = prog, .found = NEW(stored_types)}, *const f = &all;
    f->found->seen = seen;
    f->found->says = arena_alloc((size_t)(diag_source_count() + 1) * sizeof *f->found->says);
    for (int i = 0; i < prog->units.count; i++) {
        const unit *file = prog->units.items[i];
        const char *plain = file->outer ? NULL : plain_line(file->src);
        if (plain) f->found->says[file->src->file] = true;
        read_plain(f, plain, file);
    }
    read_plain(f, prog->sharing->values, NULL);
    for (int i = 0; i < prog->decls.count; i++) see_decl(f, prog->decls.items[i]);
    for (int i = 0; i < prog->local_parts.count; i++) see_decl(f, prog->local_parts.items[i]);
    return f->found;
}

void settle_mentions(program *prog)
{
    prog->stored = go_through(prog, (address_set){0});
    diag_phase("finding how objects are mentioned");
    if (prog->sharing->out) write_out(prog->stored, prog->sharing->out);
}

void mention_all(program *prog)
{
    if (!prog->sharing->out) return;
    const stored_types *now = go_through(prog, prog->stored->seen);
    prog->stored->seen = now->seen;
    prog->stored->says = now->says;
}

void check_mentioned(const program *prog, const expr *e)
{
    stored_types *const found = prog->stored;
    if (!prog->sharing->out || !e->at.line || !found->says[e->at.file] || is_in(&found->seen, mark_of(e))) return; // (No line: the generator's own)
    put_in(&found->seen, mark_of(e)); // (Said once)
    // (see_decl, or each_in_expr, leaves it out)
    diag_error_purr(e->at, "unexpected line");
    diag_note("write it another way, and please report it");
}
