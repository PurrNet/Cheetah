#include "endless.h"

#include <limits.h>
#include <stdlib.h>

#include "find.h"

// ---------------------------------------------------------------------------
// Functions that come back to themselves: the strongly connected parts of what calls what (Tarjan), of more than one
// function, or of one that calls itself

typedef struct routine {
    decl *of;
    VEC(int) calls;
    int order, low; // When it was come to, from 1, and the first it leads back to
    bool open;      // Its part isn't known yet
} routine;

typedef struct calls_walk {
    routine *all;
    int count;
    int from;
} calls_walk;

static int by_decl(const void *a, const void *b)
{
    const decl *const p = ((const routine *)a)->of, *const q = ((const routine *)b)->of;
    return (p > q) - (p < q);
}

static void add_call(const calls_walk *w, decl *to)
{
    if (!to) return;
    const routine *found = bsearch(&(routine){.of = to}, w->all, (size_t)w->count, sizeof *w->all, by_decl);
    if (found) vec_push(w->all[w->from].calls, (int)(found - w->all));
}

static void call_in_expr(const expr *e, void *with)
{
    add_call(with, e->method);
}

static void call_in_stmt(const stmt *s, void *with)
{
    add_call(with, s->operator_decl);
}

static bool runs(const decl *d)
{
    return (d->kind == DECL_FUNCTION || d->kind == DECL_METHOD) && d->body && !d->is_extern;
}

typedef VEC(int) numbers;

void find_coming_back(const program *prog)
{
    VEC(routine) all = {0};
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        if (runs(d)) vec_push(all, (routine){.of = d});
        for (int k = 0; k < d->methods.count; k++) {
            if (runs(d->methods.items[k])) vec_push(all, (routine){.of = d->methods.items[k]});
        }
    }
    if (!all.count) return;
    qsort(all.items, (size_t)all.count, sizeof *all.items, by_decl);
    for (int i = 0; i < all.count; i++) {
        calls_walk w = {all.items, all.count, i};
        each_in_stmt(all.items[i].of->body, &(each_in){call_in_expr, call_in_stmt, &w});
    }
    // With a path of its own in place of the C stack: a chain of calls can be long
    int came = 0;
    numbers path = {0}, next = {0}, open = {0}; // The functions gone into, each one's next call, and those of no known part
    for (int i = 0; i < all.count; i++) {
        if (all.items[i].order) continue;
        vec_push(path, i);
        vec_push(next, 0);
        while (path.count) {
            const int at = path.items[path.count - 1];
            routine *r = &all.items[at];
            if (!r->order) {
                r->order = r->low = ++came;
                r->open = true;
                vec_push(open, at);
            }
            if (next.items[next.count - 1] < r->calls.count) {
                const routine *to = &all.items[r->calls.items[next.items[next.count - 1]++]];
                if (to == r) r->of->comes_back = true;
                else if (!to->order) {
                    vec_push(path, (int)(to - all.items));
                    vec_push(next, 0);
                } else if (to->open && to->order < r->low) r->low = to->order;
                continue;
            }
            path.count--;
            next.count--;
            if (path.count && r->low < all.items[path.items[path.count - 1]].low) all.items[path.items[path.count - 1]].low = r->low;
            if (r->low != r->order) continue;
            const bool several = open.items[open.count - 1] != at;
            for (int one = -1; one != at;) {
                one = open.items[--open.count];
                all.items[one].open = false;
                if (several) all.items[one].of->comes_back = true;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Loops that end

typedef struct change {
    const stmt *local; // The variable: a local...
    const param *param; // ...or a parameter
    bool found;
} change;

static bool is_it(const change *c, const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX)) e = e->object;
    return e && e->kind == E_NAME && ((c->local && e->bind == BIND_LOCAL && e->local == c->local)
                                      || (c->param && e->bind == BIND_PARAM && e->param == c->param));
}

static void change_in_expr(const expr *e, void *with)
{
    change *c = with;
    for (int i = 0; !c->found && i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        if (!is_it(c, arg)) continue;
        if (arg->is_out) c->found = true;
        else if (e->method) c->found = i < e->method->params.count && (e->method->params.items[i].mode == PARAM_MUT || e->method->params.items[i].is_out);
        else c->found = e->call == CALL_ACTION; // What it runs isn't known
    }
}

static void change_in_stmt(const stmt *s, void *with)
{
    change *c = with;
    if (s->kind == S_ASSIGN && is_it(c, s->target)) c->found = true;
}

static bool unchanged(const stmt *loop, const expr *name)
{
    change c = {.local = name->bind == BIND_LOCAL ? name->local : NULL, .param = name->bind == BIND_PARAM ? name->param : NULL};
    if (!c.local && !c.param) return false;
    if (c.param && c.param->mode != PARAM_READ) return false;
    const each_in each = {change_in_expr, change_in_stmt, &c};
    each_in_expr(loop->cond, &each);
    each_in_stmt(loop->then_stmt, &each);
    return !c.found;
}

// 1 or -1 for a step that counts `index` by it, 0 for any other
static int counts_by(const stmt *step, const stmt *index)
{
    if (!step || step->kind != S_ASSIGN || step->operator_decl || !step->target || step->target->kind != E_NAME || step->target->bind != BIND_LOCAL
        || step->target->local != index) return 0;
    if (step->op == T_PLUS_PLUS) return 1;
    if (step->op == T_MINUS_MINUS) return -1;
    const expr *by = step->value;
    if (step->op == T_ASSIGN) {
        if (!by || by->kind != E_BINARY || (by->op != T_PLUS && by->op != T_MINUS) || !by->lhs || by->lhs->kind != E_NAME || by->lhs->local != index) return 0;
        return by->rhs && by->rhs->kind == E_INT && by->rhs->int_value == 1 ? by->op == T_PLUS ? 1 : -1 : 0;
    }
    if (!by || by->kind != E_INT || by->int_value != 1) return 0;
    return step->op == T_PLUS_ASSIGN ? 1 : step->op == T_MINUS_ASSIGN ? -1 : 0;
}

bool loop_ends(const stmt *s, list_still *still, const void *with)
{
    if (s->kind != S_FOR || !s->init || s->init->kind != S_VAR || !s->cond || s->cond->kind != E_BINARY) return false;
    const expr *index = s->cond->lhs, *bound = s->cond->rhs;
    if (!index || !bound || index->kind != E_NAME || index->bind != BIND_LOCAL || index->local != s->init) return false;
    if (index->type.kind != TY_INT || bound->type.kind != TY_INT) return false;
    const int by = counts_by(s->step, s->init);
    const tok_kind op = s->cond->op;
    if (!(by > 0 && (op == T_LT || op == T_LE)) && !(by < 0 && (op == T_GT || op == T_GE))) return false;
    if (bound->kind == E_INT) {
        // (Past the last int it goes round to the other end)
        if ((op == T_LE && bound->int_value >= INT_MAX) || (op == T_GE && bound->int_value <= INT_MIN)) return false;
    } else if (op == T_LE || op == T_GE) {
        return false;
    } else if (bound->kind == E_MEMBER) {
        if (!bound->object || bound->object->type.kind != TY_LIST || !str_eq_c(bound->member, "count") || !still(bound->object, with)) return false;
    } else if (bound->kind != E_NAME || !unchanged(s, bound)) {
        return false;
    }
    return unchanged(s, index);
}
