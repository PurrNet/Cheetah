// What each local that is a name for a place is, line by line: see names.h.
#include "names.h"

#include "find.h"
#include "sharing.h"
#include "types.h"

#include <string.h>

// What the locals are where the walk is
typedef struct now {
    bool over; // Nothing comes here
    int *is;
} now;

typedef struct walk {
    program *prog;
    const decl *code;
    names_code *out;
    VEC(const stmt *) stmts; // Of each local
    VEC(str) others;         // Every name the code declares
    now now;
    VEC(now *) breaks;
    VEC(now *) continues;
    const stmt *line;  // The statement, where one can go before it, or NULL
    bool stirred;      // Something it has worked out by now can have changed something
    int maybe;         // In a side of &&, || or ?: that may not run
    int inside;        // In a list method's loop, or a call's block
    int missing;       // The local a TryGet just named, or -1
    bool again;        // Another local was refused
} walk;

static bool same_loc(const loc a, const loc b) { return a.line == b.line && a.col == b.col && a.file == b.file; }

static bool names_no_value(const expr *e)
{
    return !e || (e->kind == E_NAME && (e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE || e->bind == BIND_DEVICES))
        || (e->kind == E_MEMBER && (e->bind == BIND_TYPE || e->bind == BIND_NAMESPACE));
}

static int slot_of(const walk *w, const stmt *l)
{
    for (int i = 0; i < w->stmts.count; i++) if (w->stmts.items[i] == l) return i;
    return -1;
}

static int slot_named(const walk *w, const expr *e)
{
    if (e->kind != E_NAME) return -1;
    if (e->bind == BIND_LOCAL) return slot_of(w, e->local);
    for (int i = 0; e->bind == BIND_PARAM && i < w->out->locals.count; i++) {
        const int p = w->out->locals.items[i].param;
        if (p >= 0 && &w->code->params.items[p] == e->param) return i;
    }
    return -1;
}

typedef struct change_of {
    const walk *w;
    int slot;
    bool is;
} change_of;

static void changes(change_of *f, const expr *place)
{
    while (place && (place->kind == E_MEMBER || place->kind == E_INDEX)) place = place->object;
    f->is |= place && slot_named(f->w, place) == f->slot;
}

// Whether a list's, a map's or a set's own method leaves it as it was
static bool only_reads(const expr *e)
{
    static const char *const reads[] = {"Has", "Contains", "IndexOf", "Get", "TryGet"};
    for (size_t i = 0; i < sizeof reads / sizeof *reads; i++) if (str_eq_c(e->name, reads[i])) return true;
    return false;
}

static void change_expr(const expr *e, void *with)
{
    change_of *const f = with;
    if (e->kind == E_STEP) changes(f, e->lhs);
    if ((e->call == CALL_LIST || e->call == CALL_MAP) && !only_reads(e)) changes(f, e->object);
    if (!e->method || (e->kind != E_METHOD && e->kind != E_CALL)) return;
    if (e->method->is_mut_method && e->kind == E_METHOD) changes(f, e->object);
    for (int i = 0; i < e->args.count && i < e->method->params.count; i++) if (e->method->params.items[i].mode == PARAM_MUT) changes(f, e->args.items[i]);
}

static void change_stmt(const stmt *s, void *with)
{
    if (s->kind == S_ASSIGN && (s->target->kind == E_MEMBER || s->target->kind == E_INDEX)) changes(with, s->target);
}

// Whether something in the code is changed through the local
static bool changed_through(const walk *w, const int slot)
{
    change_of f = {w, slot, false};
    const stmt *const bodies[] = {w->code->body, w->code->kind == DECL_INPUT ? w->code->sanitize : NULL, w->code->kind == DECL_INPUT ? w->code->extrapolate : NULL};
    for (int i = 0; i < 3; i++) if (bodies[i]) each_in_stmt(bodies[i], &(each_in){change_expr, change_stmt, &f});
    return f.is;
}

// Whether the game compiled again can write the local as places that start at `root`: that's there by where the local is
// declared, or it can say its type there, and what's changed through the local can be changed through it
static bool root_serves(const walk *w, const int slot, const expr *root)
{
    const name_local *l = &w->out->locals.items[slot];
    const bool local = root->kind == E_NAME && root->bind == BIND_LOCAL;
    const loc at = local ? root->local->at : (loc){0};
    const bool before = !local || (l->param < 0 && (at.line < l->at.line || (at.line == l->at.line && at.col < l->at.col)));
    if (!before && name_type_again(w->prog, root->local->type).kind == TY_ERROR) return false;
    const bool writes = local ? root->local->is_mut || root->local->kind == S_VAR // (A `var` that's a root is `mut` then: names_line)
                      : root->kind == E_NAME && root->bind == BIND_PARAM ? root->param->mode == PARAM_MUT
                      : !w->code->owner || w->code->is_mut_method;
    return writes || !changed_through(w, slot);
}

static void refuse(walk *w, const int local, const char *why)
{
    name_local *const l = &w->out->locals.items[local];
    if (l->no) return;
    l->no = why;
    w->again = true;
}

// ---------------------------------------------------------------------------
// Both ways through

static now copied(const walk *w, const now of)
{
    now n = {of.over, arena_alloc((size_t)(w->out->locals.count + 1) * sizeof(int))};
    memcpy(n.is, of.is, (size_t)w->out->locals.count * sizeof(int));
    return n;
}

static int either(const int a, const int b) { return a == b || b == NAME_NONE ? a : a == NAME_NONE ? b : NAME_MIXED; }

static bool join(const walk *w, now *into, const now from)
{
    if (from.over) return false;
    if (into->over) {
        *into = copied(w, from);
        return true;
    }
    bool changed = false;
    for (int i = 0; i < w->out->locals.count; i++) {
        const int both = either(into->is[i], from.is[i]);
        changed |= both != into->is[i];
        into->is[i] = both;
    }
    return changed;
}

// ---------------------------------------------------------------------------
// Paths

static bool same_root(const expr *a, const expr *b)
{
    return a->kind == b->kind && (a->kind == E_THIS || (a->bind == b->bind && a->local == b->local && a->param == b->param && str_eq(a->name, b->name)));
}

static bool same_steps(const name_path *a, const name_path *b)
{
    if (!same_root(a->root, b->root) || a->steps.count != b->steps.count) return false;
    for (int i = 0; i < a->steps.count; i++) if (!str_eq(a->steps.items[i].field, b->steps.items[i].field)) return false;
    return true;
}

static void path_copy(name_path *into, const name_path *from)
{
    into->root = from->root;
    into->steps.items = NULL;
    into->steps.count = into->steps.cap = 0;
    for (int i = 0; i < from->steps.count; i++) vec_push(into->steps, from->steps.items[i]);
}

// `path`, whose temporaries are other locals' or none yet (their types), as one of the local's own
static int path_number(walk *w, const int local, const name_path *path)
{
    name_local *const l = &w->out->locals.items[local];
    for (int i = 0; i < l->paths.count; i++) if (same_steps(&l->paths.items[i], path)) return i;
    name_path own;
    path_copy(&own, path);
    for (int i = 0; i < own.steps.count; i++) {
        name_step *const s = &own.steps.items[i];
        if (s->field.len) continue;
        const type t = w->out->temps.items[s->temp];
        s->temp = w->out->temps.count;
        vec_push(w->out->temps, t);
    }
    own.handle = w->out->temps.count;
    vec_push(w->out->temps, ((type){TY_ERROR, NULL}));
    vec_push(l->paths, own);
    return l->paths.count - 1;
}

static void path_index(walk *w, name_path *path, const type key)
{
    const name_step s = {.temp = w->out->temps.count};
    vec_push(w->out->temps, key);
    vec_push(path->steps, s);
}

// Whether a temporary can have a value of the type: the game compiled again has to find it by its name
static bool can_hold(const walk *w, const type t)
{
    return t.kind != TY_ERROR && name_type_again(w->prog, t).kind != TY_ERROR;
}

static bool index_type(const walk *w, const type of, type *key)
{
    if (of.kind == TY_LIST || of.kind == TY_ARRAY) *key = (type){TY_INT, NULL};
    else if (of.kind == TY_MAP) *key = of.decl->fields.items[0].type;
    else return false;
    return can_hold(w, *key);
}

// Where `e` says an object is, by names and members and what's at an index. False for all else
static bool path_of(walk *w, const expr *e, name_path *path)
{
    if (!e || e->copied || e->lambda) return false;
    switch (e->kind) {
    case E_THIS:
        *path = (name_path){.root = e};
        return true;
    case E_NAME: {
        *path = (name_path){.root = e};
        if (e->bind == BIND_FIELD) { // Said by its name alone, which another can take
            for (int i = 0; i < w->others.count; i++) if (str_eq(w->others.items[i], e->name)) return false;
            return true;
        }
        if (e->bind != BIND_LOCAL && e->bind != BIND_PARAM) return false;
        const int slot = slot_named(w, e);
        if (slot < 0) return e->type.kind != TY_ENTITY && e->type.kind != TY_LOCAL_ENTITY;
        name_local *const l = &w->out->locals.items[slot];
        const int is = w->now.is[slot];
        if (l->no || is == NAME_MIXED) return false;
        if (is >= NAME_PATHS) path_copy(path, &l->paths.items[is - NAME_PATHS]);
        else l->own = true;
        return true;
    }
    case E_MEMBER: {
        if (names_no_value(e->object) || e->property || e->data_field || !e->field) return false;
        const type_kind of = e->object->type.kind;
        if (of != TY_STRUCT && of != TY_COMPONENT && of != TY_SINGLETON && of != TY_EVENT && of != TY_INPUT) return false;
        if (!path_of(w, e->object, path)) return false;
        const int slot = slot_named(w, e->object);
        if (slot >= 0 && w->out->locals.items[slot].entry) return str_eq_c(e->member, "value"); // Its path has the key
        const name_step s = {.field = e->member};
        vec_push(path->steps, s);
        return true;
    }
    case E_INDEX: {
        type key;
        if (e->method || !index_type(w, e->object->type, &key) || !path_of(w, e->object, path)) return false;
        path_index(w, path, key);
        return true;
    }
    default: return false;
    }
}

// ---------------------------------------------------------------------------
// Expressions

static void go(walk *w, const expr *e);
static void walk_stmt(walk *w, const stmt *s);

static void act(walk *w, const name_act_kind kind, const int local, const int path, const int was, const int by, const loc call)
{
    const name_act one = {.kind = kind, .at = w->line->at, .of = w->line->kind, .local = local, .path = path, .was = was, .by = by,
                          .late = kind == NAME_TAKES && w->stirred, .call = call};
    for (int i = 0; i < w->out->acts.count; i++) { // A loop's next round, or another way to the same line
        const name_act *a = &w->out->acts.items[i];
        if (a->kind != kind || a->local != local || !same_loc(a->at, one.at) || a->of != one.of || !same_loc(a->call, call)) continue;
        if (a->path != path || a->was != was || a->by != by) refuse(w, local, "another place each round");
        return;
    }
    vec_push(w->out->acts, one);
}

static void use(walk *w, const expr *e, const int slot)
{
    name_local *const l = &w->out->locals.items[slot];
    if (l->no) return;
    const int is = w->now.is[slot] == NAME_NONE ? NAME_OWN : w->now.is[slot];
    name_use *had = NULL;
    for (int i = 0; i < w->out->uses.count && !had; i++) {
        if (w->out->uses.items[i].local == slot && same_loc(w->out->uses.items[i].at, e->at)) had = &w->out->uses.items[i];
    }
    if (!had) {
        const name_use one = {e->at, slot, is};
        vec_push(w->out->uses, one);
        had = &w->out->uses.items[w->out->uses.count - 1];
    }
    had->is = either(had->is, is);
    if (had->is == NAME_MIXED) refuse(w, slot, "one place by one way, and another by another");
    if (is == NAME_OWN) l->own = true;
}

// Whether working `e` out before the line it's in says the same and does nothing: names, members and numbers, and what's
// at an index where that is sure to be asked for
static bool can_go_before(const expr *e, const bool sure)
{
    if (!e) return true;
    if (e->lambda) return false;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_THIS: case E_NAME: return true;
    case E_MEMBER: return !e->property && (names_no_value(e->object) || can_go_before(e->object, sure));
    case E_INDEX: return sure && !e->method && can_go_before(e->object, sure) && can_go_before(e->lhs, sure);
    case E_UNARY: case E_BINARY: return !e->method && can_go_before(e->lhs, sure) && can_go_before(e->rhs, sure);
    default: return false;
    }
}

static void binds(walk *w, const int slot, const loc at, const expr *from)
{
    name_local *const l = &w->out->locals.items[slot];
    if (l->no) return;
    switch (sharing_binds(w->prog->found, w->code, w->stmts.items[slot], at)) {
    case SHARING_NAME: {
        name_path path;
        if (!w->line || w->inside) refuse(w, slot, "named where no line can go before");
        else if (!path_of(w, from, &path) || !root_serves(w, slot, path.root)) refuse(w, slot, "a name for a place its line doesn't say");
        else {
            const int k = path_number(w, slot, &path);
            act(w, NAME_BINDS, slot, k, -1, -1, (loc){0});
            w->now.is[slot] = NAME_PATHS + k;
        }
        return;
    }
    case SHARING_EITHER: refuse(w, slot, "a place's name or its own"); return;
    default:
        l->own = true;
        w->now.is[slot] = NAME_OWN;
        return;
    }
}

// `bag.TryGet(key, out var x)`
static void binds_found(walk *w, const expr *e, const int slot, const loc at, const bool stirred)
{
    name_local *const l = &w->out->locals.items[slot];
    if (l->no) return;
    const sharing_is is = sharing_binds(w->prog->found, w->code, w->stmts.items[slot], at);
    if (is == SHARING_EITHER) refuse(w, slot, "a place's name or its own");
    if (is != SHARING_NAME) {
        l->own = true;
        w->now.is[slot] = NAME_OWN;
        return;
    }
    name_path path;
    type key;
    const bool sure = !w->maybe;
    if (e->call != CALL_MAP || !index_type(w, e->object->type, &key) || !path_of(w, e->object, &path) || !root_serves(w, slot, path.root)) refuse(w, slot, "a name for a place its line doesn't say");
    else if (!w->line || w->inside || stirred || !can_go_before(e->object, sure) || !can_go_before(e->args.items[0], sure)) refuse(w, slot, "named where no line can go before");
    else {
        path_index(w, &path, key);
        const int k = path_number(w, slot, &path);
        act(w, NAME_BINDS, slot, k, -1, -1, e->at);
        w->now.is[slot] = NAME_PATHS + k;
        w->missing = slot;
    }
}

static int turned(const walk *w, const sharing_turn *t)
{
    for (int i = 0; i < w->out->locals.count; i++) {
        const name_local *l = &w->out->locals.items[i];
        if (same_loc(l->at, t->local) && str_eq(l->name, t->name)) return i;
    }
    return -1;
}

// Whether `var x = e;` has a type
static bool has_type(const expr *e) { return e->kind != E_LIST && e->kind != E_DEFAULT && e->kind != E_NULL && !e->lambda; }

// What the line at `at` does to the locals. `value` is what it puts at `home`, or NULL where it puts nothing
static void turns(walk *w, const loc at, const expr *value, const name_path *home)
{
    int count;
    const sharing_turn *all = sharing_turns(w->prog->found, w->code, at, &count);
    name_path from;
    const bool said = value && path_of(w, value, &from);
    int put = -1, into = -1;
    for (int i = 0; i < count; i++) {
        const int slot = turned(w, &all[i]);
        if (slot < 0 || w->out->locals.items[slot].no) continue;
        name_local *const l = &w->out->locals.items[slot];
        const int is = w->now.is[slot];
        switch (all[i].kind) {
        case SHARING_TAKES:
            if (!w->line || w->inside || is < NAME_PATHS || w->maybe || (w->stirred && !(value && has_type(value)))) refuse(w, slot, "taken out where no line can go before");
            else {
                act(w, NAME_TAKES, slot, is - NAME_PATHS, -1, -1, (loc){0});
                l->own = true;
                w->now.is[slot] = NAME_OWN;
            }
            break;
        case SHARING_PUTS: {
            if (is >= NAME_PATHS) break; // A name by now
            const bool alone = said && !from.steps.count && slot_named(w, from.root) == slot;
            if (!w->line || w->inside || !home || !root_serves(w, slot, home->root) || !alone || is == NAME_MIXED) refuse(w, slot, "put where its line doesn't say");
            else {
                into = path_number(w, slot, home);
                act(w, NAME_PUTS, slot, into, -1, -1, (loc){0});
                l->own = true;
                w->now.is[slot] = NAME_PATHS + into;
                put = slot;
            }
            break;
        }
        case SHARING_GOES: {
            if (is < NAME_PATHS) {
                if (is == NAME_MIXED) refuse(w, slot, "moved with a place it may not name");
                break;
            }
            name_path was;
            path_copy(&was, &l->paths.items[is - NAME_PATHS]);
            if (!w->line || w->inside || !home || !root_serves(w, slot, home->root)) refuse(w, slot, "moved where its line doesn't say");
            else if (put >= 0 && slot_named(w, was.root) == put) {
                name_path now_at;
                path_copy(&now_at, &w->out->locals.items[put].paths.items[into]);
                for (int k = 0; k < was.steps.count; k++) vec_push(now_at.steps, was.steps.items[k]);
                const int k = path_number(w, slot, &now_at);
                act(w, NAME_GOES, slot, k, is - NAME_PATHS, put, (loc){0});
                w->now.is[slot] = NAME_PATHS + k;
            } else if (said && same_steps(&from, &was)) {
                const int k = path_number(w, slot, home);
                act(w, NAME_GOES, slot, k, is - NAME_PATHS, -1, (loc){0});
                w->now.is[slot] = NAME_PATHS + k;
            } else refuse(w, slot, "moved where its line doesn't say");
            break;
        }
        }
    }
}

static void no_names_in(const expr *e, void *with)
{
    walk *const w = with;
    const int slot = slot_named(w, e);
    if (slot >= 0) refuse(w, slot, "in a function of its own");
}

static void nothing(const stmt *s, void *with)
{
    (void)s;
    (void)with;
}

// Code that may run, any number of times: a call's block, what a list's method does for each
static void rounds(walk *w, const stmt *body)
{
    now head = copied(w, w->now);
    w->inside++;
    for (int round = 0; round < 64; round++) {
        w->now = copied(w, head);
        walk_stmt(w, body);
        if (!join(w, &head, w->now)) break;
    }
    w->inside--;
    w->now = head;
}

static void go_call(walk *w, const expr *e)
{
    const bool stirred = w->stirred;
    if (e->object && !names_no_value(e->object)) go(w, e->object);
    go(w, e->priority_arg);
    for (int i = 0; i < e->args.count; i++) if (!e->args.items[i]->is_out) go(w, e->args.items[i]);
    w->missing = -1;
    for (int i = 0; i < e->args.count; i++) {
        const expr *a = e->args.items[i];
        if (!a->is_out) continue;
        const int slot = a->out_local ? slot_of(w, a->out_local) : slot_named(w, a);
        if (slot < 0) {
            if (!a->out_local && a->kind != E_NAME) go(w, a);
            continue;
        }
        if (str_eq_c(e->name, "TryGet") && i == 1) binds_found(w, e, slot, a->out_local ? a->out_local->at : a->at, stirred);
        else {
            w->out->locals.items[slot].own = true;
            w->now.is[slot] = NAME_OWN;
        }
    }
    const bool list = e->call == CALL_LIST || e->call == CALL_MAP;
    const bool grows = e->call == CALL_LIST && e->args.count && (str_eq_c(e->name, "Add") || str_eq_c(e->name, "Insert"));
    const bool line = w->line && w->line->kind == S_EXPR && w->line->value == e;
    if (list) {
        name_path home;
        const bool there = grows && line && path_of(w, e->object, &home);
        if (there) path_index(w, &home, (type){TY_INT, NULL});
        turns(w, e->at, grows && line ? e->args.items[e->args.count - 1] : NULL, there ? &home : NULL);
    }
    if (!(list && only_reads(e)) && e->call != CALL_CONSTRUCT && e->call != CALL_BUILTIN) w->stirred = true;
    if (e->block) rounds(w, e->block);
}

static void go_branch(walk *w, const now from, const expr *e, now *into)
{
    w->now = copied(w, from);
    w->maybe++;
    go(w, e);
    w->maybe--;
    join(w, into, w->now);
}

// A condition: what the locals are where it holds, and where it doesn't
static void test(walk *w, const expr *e, now *yes, now *no)
{
    *yes = *no = (now){.over = true};
    if (e->kind == E_BINARY && !e->method && (e->op == T_AND || e->op == T_OR)) {
        now y, n, y2, n2;
        test(w, e->lhs, &y, &n);
        w->now = copied(w, e->op == T_AND ? y : n);
        if (w->now.over) w->now = copied(w, e->op == T_AND ? n : y);
        w->maybe++;
        test(w, e->rhs, &y2, &n2);
        w->maybe--;
        if (e->op == T_AND) {
            *yes = y2;
            *no = n;
            join(w, no, n2);
        } else {
            *no = n2;
            *yes = y;
            join(w, yes, y2);
        }
        return;
    }
    if (e->kind == E_UNARY && !e->method && e->op == T_NOT) {
        test(w, e->lhs, no, yes);
        return;
    }
    w->missing = -1;
    go(w, e);
    *yes = copied(w, w->now);
    *no = copied(w, w->now);
    if (w->missing >= 0 && (e->kind == E_METHOD || e->kind == E_CALL)) no->is[w->missing] = NAME_OWN; // The object it's given has no name
}

static void go(walk *w, const expr *e)
{
    if (!e || w->now.over) return;
    if (e->lambda) {
        if (e->lambda_body) each_in_expr(e->lambda_body, &(each_in){no_names_in, nothing, w});
        return;
    }
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_HAS: case E_THIS: case E_DEFAULT: case E_NULL: return;
    case E_NAME: {
        const int slot = slot_named(w, e);
        if (slot < 0) return;
        if (w->out->locals.items[slot].entry) refuse(w, slot, "a map's entry, whole");
        else use(w, e, slot);
        return;
    }
    case E_MEMBER: {
        if (names_no_value(e->object)) return;
        const int slot = slot_named(w, e->object);
        if (slot >= 0 && w->out->locals.items[slot].entry) {
            if (str_eq_c(e->member, "value")) use(w, e->object, slot);
            return;
        }
        go(w, e->object);
        if (e->property) w->stirred = true;
        return;
    }
    case E_INDEX:
        go(w, e->object);
        go(w, e->lhs);
        return;
    case E_BINARY:
        if (!e->method && (e->op == T_AND || e->op == T_OR)) {
            now yes, no;
            test(w, e, &yes, &no);
            join(w, &yes, no);
            w->now = yes;
            return;
        }
        go(w, e->lhs);
        go(w, e->rhs);
        if (e->method) w->stirred = true;
        return;
    case E_UNARY:
        go(w, e->lhs);
        if (e->method) w->stirred = true;
        return;
    case E_CONDITIONAL: {
        now yes, no, after = {.over = true};
        test(w, e->cond, &yes, &no);
        go_branch(w, yes, e->lhs, &after);
        go_branch(w, no, e->rhs, &after);
        w->now = after;
        return;
    }
    case E_COALESCE: {
        go(w, e->lhs);
        now after = copied(w, w->now);
        go_branch(w, after, e->rhs, &after);
        w->now = after;
        return;
    }
    case E_SWITCH: {
        go(w, e->object);
        const now before = w->now;
        now after = {.over = true};
        for (int i = 0; i < e->args.count; i++) go_branch(w, before, e->args.items[i], &after);
        if (!after.over) w->now = after;
        return;
    }
    case E_TRY: case E_DEFAULTED:
        go(w, e->lhs);
        return;
    case E_AWAIT:
        go(w, e->lhs);
        w->stirred = true;
        return;
    case E_IS: {
        go(w, e->lhs);
        const int slot = e->binding ? slot_of(w, e->binding) : -1;
        if (slot >= 0) binds(w, slot, e->binding->at, NULL);
        return;
    }
    case E_INTERP: case E_LIST:
        for (int i = 0; i < e->args.count; i++) go(w, e->args.items[i]);
        return;
    case E_LITERAL:
        for (int i = 0; i < e->inits.count; i++) go(w, e->inits.items[i].value);
        return;
    case E_STEP:
        go(w, e->lhs);
        w->stirred = true;
        return;
    case E_BLOCK:
        w->inside++;
        for (int i = 0; i < e->block->stmts.count; i++) walk_stmt(w, e->block->stmts.items[i]);
        go(w, e->lhs);
        w->inside--;
        w->stirred = true;
        return;
    case E_CALL: case E_METHOD:
        go_call(w, e);
        return;
    }
}

// ---------------------------------------------------------------------------
// Statements

static void line(walk *w, const stmt *s)
{
    w->line = s;
    w->stirred = false;
    w->maybe = 0;
}

static void loop(walk *w, const stmt *s, const int slot)
{
    now left = {.over = true}, head = copied(w, w->now);
    for (int round = 0; round < 64; round++) {
        w->now = copied(w, head);
        w->line = NULL;
        if (s->cond && s->kind != S_FOREACH) {
            now yes, no;
            test(w, s->cond, &yes, &no);
            join(w, &left, no);
            w->now = yes;
        } else if (s->kind == S_FOREACH || s->kind == S_PARALLEL) join(w, &left, w->now);
        if (slot >= 0 && !w->out->locals.items[slot].no) {
            w->line = s;
            const expr *over = s->value;
            const sharing_is is = sharing_binds(w->prog->found, w->code, s, s->at);
            name_path path;
            type key;
            if (is == SHARING_EITHER) refuse(w, slot, "a place's name or its own");
            else if (is != SHARING_NAME) w->now.is[slot] = NAME_OWN;
            else if (w->inside || !index_type(w, over->type, &key) || !path_of(w, over, &path) || !root_serves(w, slot, path.root)) refuse(w, slot, "a name for a place its line doesn't say");
            else {
                path_index(w, &path, key);
                const int k = path_number(w, slot, &path);
                act(w, NAME_BINDS, slot, k, -1, -1, (loc){0});
                w->now.is[slot] = NAME_PATHS + k;
            }
        }
        now again = {.over = true};
        vec_push(w->breaks, &left);
        vec_push(w->continues, &again);
        walk_stmt(w, s->then_stmt);
        w->breaks.count--;
        w->continues.count--;
        join(w, &again, w->now);
        w->now = again;
        if (!again.over && s->step) {
            w->inside++; // (No line goes before it)
            walk_stmt(w, s->step);
            w->inside--;
        }
        if (!join(w, &head, w->now)) break;
    }
    w->now = left;
}

static void assign(walk *w, const stmt *s)
{
    if (s->property_set) {
        go(w, s->property_set);
        return;
    }
    const expr *t = s->target;
    const int slot = slot_named(w, t);
    if (slot >= 0 && s->op == T_ASSIGN) {
        go(w, s->value);
        if (w->now.over) return;
        if (w->out->locals.items[slot].param >= 0) refuse(w, slot, "a parameter given another object");
        else binds(w, slot, s->at, s->value);
        return;
    }
    if (t->kind == E_MEMBER || t->kind == E_INDEX) go(w, t);
    go(w, s->value);
    if (w->now.over || s->op != T_ASSIGN || s->operator_decl) return;
    name_path home;
    const bool there = path_of(w, t, &home);
    turns(w, s->at, s->value, there ? &home : NULL);
}

// The names a block declared are gone with it, and with them what others are names for by those
static void left_block(walk *w, const stmt *block)
{
    if (w->now.over || block->end.file != block->at.file || block->end.line < block->at.line) return;
    for (int i = 0; i < w->out->locals.count; i++) {
        const int is = w->now.is[i];
        if (is < NAME_PATHS) continue;
        const expr *root = w->out->locals.items[i].paths.items[is - NAME_PATHS].root;
        if (root->kind != E_NAME || root->bind != BIND_LOCAL) continue;
        const loc at = root->local->at;
        const bool after = at.line > block->at.line || (at.line == block->at.line && at.col > block->at.col);
        const bool before = at.line < block->end.line || (at.line == block->end.line && at.col < block->end.col);
        if (at.file == block->at.file && after && before) w->now.is[i] = NAME_MIXED;
    }
}

static void walk_stmt(walk *w, const stmt *s)
{
    if (!s || w->now.over) return;
    const stmt *const around = w->line;
    const bool stirred = w->stirred;
    const int maybe = w->maybe;
    if (s->kind != S_BLOCK) line(w, s);
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) walk_stmt(w, s->stmts.items[i]);
        left_block(w, s);
        break;
    case S_EXPR: go(w, s->value); break;
    case S_VAR: {
        go(w, s->value);
        const int slot = slot_of(w, s);
        if (slot >= 0 && !w->now.over) {
            if (w->inside) refuse(w, slot, "declared in a list method's block");
            else if (!s->value) w->now.is[slot] = NAME_OWN;
            else binds(w, slot, s->at, s->value);
        }
        break;
    }
    case S_ASSIGN: assign(w, s); break;
    case S_IF: {
        now yes, no;
        test(w, s->cond, &yes, &no);
        w->now = yes;
        walk_stmt(w, s->then_stmt);
        now after = w->now;
        w->now = no;
        walk_stmt(w, s->else_stmt);
        join(w, &after, w->now);
        w->now = after;
        break;
    }
    case S_SWITCH: {
        go(w, s->cond);
        const now before = w->now;
        now after = {.over = true};
        bool all = false;
        for (int i = 0; i < s->cases.count; i++) {
            const switch_case *part = &s->cases.items[i];
            w->now = copied(w, before);
            for (int k = 0; k < part->labels.count; k++) all |= !part->labels.items[k];
            vec_push(w->breaks, &after);
            for (int k = 0; k < part->body.count; k++) walk_stmt(w, part->body.items[k]);
            w->breaks.count--;
            join(w, &after, w->now);
        }
        if (!all) join(w, &after, before);
        w->now = after;
        break;
    }
    case S_WHILE: loop(w, s, -1); break;
    case S_FOR:
        walk_stmt(w, s->init);
        loop(w, s, -1);
        break;
    case S_FOREACH: case S_PARALLEL:
        if (!s->query) go(w, s->value);
        go(w, s->by);
        go(w, s->offset);
        loop(w, s, s->query ? -1 : slot_of(w, s));
        break;
    case S_BREAK:
        if (w->breaks.count) join(w, w->breaks.items[w->breaks.count - 1], w->now);
        w->now.over = true;
        break;
    case S_CONTINUE:
        if (w->continues.count) join(w, w->continues.items[w->continues.count - 1], w->now);
        w->now.over = true;
        break;
    case S_RETURN: case S_FAIL:
        go(w, s->value);
        w->now.over = true;
        break;
    }
    w->line = around;
    w->stirred = stirred;
    w->maybe = maybe;
}

// ---------------------------------------------------------------------------
// The game

static void found_local(const stmt *s, void *with)
{
    walk *const w = with;
    if (s->kind != S_VAR && s->kind != S_FOREACH && s->kind != S_PARALLEL) return;
    vec_push(w->others, s->name);
    if (s->query || s->kind == S_PARALLEL || !s->type.decl || !sharing_follows(w->prog->found, w->code, s)) return;
    const name_local one = {.at = s->at, .name = s->name, .param = -1, .entry = s->kind == S_FOREACH && s->value->type.kind == TY_MAP};
    vec_push(w->out->locals, one);
    vec_push(w->stmts, s);
}

static void no_expr(const expr *e, void *with)
{
    (void)e;
    (void)with;
}

static const char *args_of(const decl *d)
{
    sb text = {0};
    for (int i = 0; d->owner && i < d->owner->type_args.count; i++) sb_printf(&text, "%s;", type_name(d->owner->type_args.items[i]));
    for (int i = 0; i < d->type_args.count; i++) sb_printf(&text, "%s,", type_name(d->type_args.items[i]));
    return text.data ? text.data : "";
}

static void find_in(names *all, program *prog, const decl *d)
{
    const stmt *const bodies[] = {d->body, d->kind == DECL_INPUT ? d->sanitize : NULL, d->kind == DECL_INPUT ? d->extrapolate : NULL};
    if (!bodies[0] && !bodies[1] && !bodies[2]) return;
    walk w = {.prog = prog, .code = d, .out = NEW(names_code)};
    w.out->at = d->at;
    for (int i = 0; i < d->params.count; i++) {
        vec_push(w.others, d->params.items[i].name);
        if (!sharing_param_follows(prog->found, d, i)) continue;
        const name_local one = {.at = d->params.items[i].at, .name = d->params.items[i].name, .param = i};
        vec_push(w.out->locals, one);
        vec_push(w.stmts, NULL);
    }
    for (int i = 0; i < 3; i++) if (bodies[i]) each_in_stmt(bodies[i], &(each_in){no_expr, found_local, &w});
    if (!w.out->locals.count) return;
    w.out->args = args_of(d);
    do {
        w.again = false;
        w.out->uses.count = w.out->acts.count = w.out->temps.count = 0;
        for (int i = 0; i < w.out->locals.count; i++) {
            w.out->locals.items[i].paths.count = 0;
            w.out->locals.items[i].own = false;
        }
        for (int i = 0; i < 3; i++) {
            const now start = {false, arena_alloc((size_t)(w.out->locals.count + 1) * sizeof(int))};
            for (int k = 0; k < w.out->locals.count; k++) start.is[k] = w.out->locals.items[k].param >= 0 ? NAME_OWN : NAME_NONE;
            w.now = start;
            w.inside = 0;
            walk_stmt(&w, bodies[i]);
        }
    } while (w.again);
    vec_push(all->codes, w.out);
    all->any |= w.out->acts.count > 0;
}

names *names_find(program *prog)
{
    names *const all = NEW(names);
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        if (d->kind == DECL_FUNCTION || d->kind == DECL_SYSTEM || d->kind == DECL_INPUT) find_in(all, prog, d);
        for (int k = 0; k < d->methods.count; k++) {
            find_in(all, prog, d->methods.items[k]);
            if (d->methods.items[k]->placement_method) find_in(all, prog, d->methods.items[k]->placement_method);
        }
    }
    return all->codes.count ? all : NULL;
}

const names_code *names_of(const names *all, const decl *d)
{
    const char *args = NULL;
    for (int i = 0; all && i < all->codes.count; i++) {
        const names_code *n = all->codes.items[i];
        if (!same_loc(n->at, d->at)) continue;
        if (!args) args = args_of(d);
        if (strcmp(args, n->args) == 0) return n;
    }
    return NULL;
}

bool names_refused(const names *all, const decl *code, const loc at, const str name)
{
    const names_code *n = names_of(all, code);
    for (int i = 0; n && i < n->locals.count; i++) {
        const name_local *l = &n->locals.items[i];
        if (same_loc(l->at, at) && str_eq(l->name, name)) return l->no != NULL;
    }
    return false;
}

bool names_has(const names *all, const stmt *local)
{
    for (int i = 0; all && i < all->codes.count; i++) {
        const names_code *n = all->codes.items[i];
        for (int k = 0; k < n->locals.count; k++) if (same_loc(n->locals.items[k].at, local->at) && str_eq(n->locals.items[k].name, local->name)) return true;
    }
    return false;
}

type name_type_again(const program *prog, const type t)
{
    if (t.of) return (type){TY_ERROR, NULL};
    if (!t.decl) return t;
    if (t.kind != TY_ENUM && t.kind != TY_STRUCT) return (type){TY_ERROR, NULL};
    if (t.decl->type_args.count || !t.decl->at.line) return (type){TY_ERROR, NULL};
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind == t.decl->kind && same_loc(d->at, t.decl->at) && str_eq(d->name, t.decl->name)) return (type){t.kind, d};
    }
    return (type){TY_ERROR, NULL};
}
