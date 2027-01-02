// A front end's own lines, before the line they stand in: see lines_first.h.

#include "lines_first.h"

#include "changes.h"
#include "find.h"
#include "purity.h"

typedef VEC(stmt *) stmts;

// What a line works out, in its order, up to the first lines of a front end's
typedef struct ahead {
    VEC(const expr *) first;
    expr *lines;
    bool stay; // ...which it may not come to
} ahead;

static bool front_end_lines(const expr *e, const void *with)
{
    (void)with;
    return e->kind == E_BLOCK && e->own_lines && e->lhs->kind == E_NAME;
}

static void ahead_in(ahead *a, expr *e);

static void ahead_of(ahead *a, expr *e)
{
    if (!e || a->lines || a->stay || names_no_value(e)) return;
    ahead_in(a, e);
    if (!a->lines) vec_push(a->first, e);
}

static void ahead_in(ahead *a, expr *e)
{
    if (front_end_lines(e, NULL)) {
        a->lines = e;
        return;
    }
    switch (e->kind) {
    case E_CONDITIONAL:
        ahead_of(a, e->cond);
        break;
    case E_COALESCE:
        ahead_of(a, e->lhs);
        break;
    case E_SWITCH:
        ahead_of(a, e->object);
        break;
    case E_BINARY:
        ahead_of(a, e->lhs);
        if (e->op != T_AND && e->op != T_OR) ahead_of(a, e->rhs);
        break;
    case E_MEMBER: case E_INDEX: case E_UNARY: case E_LITERAL: case E_LIST: case E_INTERP: case E_CALL: case E_METHOD:
        if (e->block || e->lambda || e->arg_order.count) break;
        ahead_of(a, e->object);
        ahead_of(a, e->lhs);
        for (int i = 0; i < e->args.count; i++) ahead_of(a, e->args.items[i]);
        for (int i = 0; i < e->inits.count; i++) ahead_of(a, e->inits.items[i].value);
        break;
    default:
        break;
    }
    // (Any that weren't come to above may not run, or their turn isn't known)
    if (!a->lines && find_in_expr(e, front_end_lines, NULL)) a->stay = true;
}

// The place a line writes: what says where it is
static void ahead_place(ahead *a, expr *e)
{
    for (; e && !a->lines && !a->stay; e = e->object) {
        if (e->kind == E_MEMBER && e->object->type.kind == TY_STRUCT && e->object->type.decl->is_object) { // (The object has it)
            ahead_of(a, e->object);
            return;
        }
        if (e->kind == E_INDEX) ahead_of(a, e->lhs);
        else if (e->kind != E_MEMBER) {
            if (e->kind != E_NAME && e->kind != E_THIS) ahead_of(a, e);
            return;
        }
    }
}

static void ahead_stmt(ahead *a, const stmt *s)
{
    switch (s->kind) {
    case S_ASSIGN:
        if (s->property_set) return;
        if (s->op == T_ASSIGN) ahead_place(a, s->target);
        else ahead_of(a, s->target);
        ahead_of(a, s->value);
        return;
    case S_VAR: case S_EXPR: case S_RETURN: case S_FAIL: case S_FOREACH:
        ahead_of(a, s->value);
        return;
    case S_IF: case S_SWITCH:
        ahead_of(a, s->cond);
        return;
    case S_FOR:
        if (s->init) ahead_stmt(a, s->init);
        return;
    default:
        return;
    }
}

static void meets(const change *c, void *with)
{
    ahead *a = with;
    for (int i = 0; i < a->first.count && !a->stay; i++) a->stay = change_meets(c, a->first.items[i]);
}

typedef struct declared {
    str name;
    int count;
} declared;

static void declares(const stmt *s, void *with)
{
    declared *d = with;
    if ((s->kind == S_VAR || s->kind == S_FOREACH || s->kind == S_PARALLEL) && str_eq(s->name, d->name)) d->count++;
}

static void no_expr(const expr *e, void *with)
{
    (void)e;
    (void)with;
}

// Whether the code has one local of each name the lines declare: around the line too, a name is still what it was
static bool names_alone(const decl *code, const stmt *block)
{
    for (int i = 0; i < block->stmts.count; i++) {
        if (block->stmts.items[i]->kind != S_VAR) continue;
        declared d = {block->stmts.items[i]->name, 0};
        for (int k = 0; k < code->params.count; k++) if (str_eq(code->params.items[k].name, d.name)) return false;
        each_in_stmt(code->body, &(each_in){no_expr, declares, &d});
        if (d.count != 1) return false;
    }
    return true;
}

// The statement, after the lines it can have before it
static void put(const decl *code, stmts *out, stmt *s)
{
    for (;;) {
        ahead a = {0};
        ahead_stmt(&a, s);
        if (!a.lines || a.stay) break;
        for (int i = 0; i < a.first.count && !a.stay; i++) a.stay = !pure_followed_expr(a.first.items[i]);
        if (!a.stay) changes_in_stmt(a.lines->block, meets, &a);
        if (a.stay || a.lines->block->given_outs.count || !names_alone(code, a.lines->block)) break; // (An `out` of theirs is declared before the line)
        for (int i = 0; i < a.lines->block->stmts.count; i++) vec_push(*out, a.lines->block->stmts.items[i]);
        *a.lines = *a.lines->lhs;
    }
    vec_push(*out, s);
}

#define PUT_EACH(code, list)                                                                           \
    do {                                                                                               \
        stmts put_ = {0};                                                                              \
        for (int i_ = 0; i_ < (list).count; i_++) put(code, &put_, (list).items[i_]);                  \
        if (put_.count == (list).count) break;                                                         \
        (list).count = 0;                                                                              \
        for (int i_ = 0; i_ < put_.count; i_++) vec_push(list, put_.items[i_]);                        \
    } while (0)

// A statement with no braces around it gets them where lines come before it
static void put_alone(const decl *code, stmt **at)
{
    if (!*at || (*at)->kind == S_BLOCK) return;
    stmts all = {0};
    put(code, &all, *at);
    if (all.count == 1) return;
    stmt *block = NEW(stmt);
    block->kind = S_BLOCK;
    block->at = block->end = (*at)->at;
    for (int i = 0; i < all.count; i++) vec_push(block->stmts, all.items[i]);
    *at = block;
}

static void note(const stmt *s, void *with)
{
    stmts *all = with;
    vec_push(*all, (stmt *)s);
}

static void in_code(const decl *code)
{
    if (!code || !code->body || !find_in_stmt(code->body, front_end_lines, NULL)) return;
    stmts all = {0};
    each_in_stmt(code->body, &(each_in){no_expr, note, &all});
    for (int i = all.count - 1; i >= 0; i--) { // The innermost first: what comes out of them is among the lines around them
        stmt *s = all.items[i];
        PUT_EACH(code, s->stmts);
        for (int k = 0; k < s->cases.count; k++) PUT_EACH(code, s->cases.items[k].body);
        put_alone(code, &s->then_stmt);
        put_alone(code, &s->else_stmt);
    }
}

void lines_first(program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        in_code(d);
        for (int k = 0; k < d->methods.count; k++) {
            in_code(d->methods.items[k]);
            in_code(d->methods.items[k]->placement_method);
        }
    }
}
