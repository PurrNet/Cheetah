// A row's own tests before its reads of other entities (own_tests.h).
//
// The parts of a condition joined by `&&` (or, in a guard, `||`) are asked in the order of what they cost. The row's own
// are made of what it has at hand and can't fail. Then whether another entity is there, or has a component, which no
// system changes while they run: it's asked in the row, on its thread. Then what a component of another's holds, which
// changes nothing but the variable its `out` makes. Anything else may do something, or be what makes the parts after it
// safe to ask: nothing moves past it.

#include "own_tests.h"

#include "find.h"
#include "types.h"

typedef VEC(expr *) parts;

static bool plain_value(const type t)
{
    return type_dim(t) > 0 || t.kind == TY_BOOL || t.kind == TY_LONG || t.kind == TY_CHAR || t.kind == TY_ENUM || t.kind == TY_ENTITY
        || t.kind == TY_PLAYER || t.kind == TY_QUATERNION || t.kind == TY_COLOR || t.kind == TY_RECT;
}

// What a plain expression reads: the row's own values alone, whether other entities are there too, or their values too
typedef enum reach { REACH_OWN, REACH_HAS, REACH_VALUES, REACH_KINDS } reach;

static bool plain(const expr *e, reach reads);

// What a field is read from: a component, a singleton or a struct, by a name, or where `reads` through the World
static bool plain_owner(const expr *e, const reach reads)
{
    if (!e) return false;
    if (e->kind == E_NAME) return (e->bind == BIND_PARAM && e->param) || (e->bind == BIND_LOCAL && e->local);
    if (e->type.kind != TY_COMPONENT && e->type.kind != TY_SINGLETON && e->type.kind != TY_STRUCT && !plain_value(e->type)) return false;
    return plain(e, reads);
}

static bool plain_args(const expr *e, const reach reads)
{
    if (e->arg_order.count || e->arg_mut || e->arg_out) return false;
    for (int i = 0; i < e->args.count; i++) {
        if (!plain_value(e->args.items[i]->type) || !plain(e->args.items[i], reads)) return false;
    }
    return true;
}

// world.Has, Get and TryGet: what isn't there reads as the component's zero, so they can't fail
static bool world_read(const expr *e, const reach reads)
{
    if (e->call == CALL_EXISTS) return !e->local_world && plain_args(e, reads);
    if (e->call != CALL_WORLD || e->expected.len || e->local_world || e->arg_order.count || !e->args.count || !plain(e->args.items[0], reads)) return false;
    if (str_eq_c(e->name, "Has")) return e->args.count == 1;
    if (reads < REACH_VALUES) return false;
    if (str_eq_c(e->name, "Get")) return e->args.count == 1;
    // (`out` of a variable the code already has would change it)
    return str_eq_c(e->name, "TryGet") && e->args.count == 2 && e->args.items[1]->out_local;
}

// Whether `e` is made only of what `reads` says, and of nothing that can fail or change anything
static bool plain(const expr *e, const reach reads)
{
    if (!e || e->hoisted || e->lambda || e->lambda_body || e->block || e->step || e->binding || e->is_out || e->callable_receiver
        || e->task_source || e->task_for || e->priority_arg) return false;
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL:
        return true;
    case E_THIS:
        return e->type.kind == TY_ENTITY;
    case E_NAME:
        if (!plain_value(e->type)) return false;
        return e->bind == BIND_CONST || (e->bind == BIND_FIELD && e->field) || plain_owner(e, reads);
    case E_MEMBER:
        if (e->enum_member) return true;
        if (e->property || e->local_field || e->edge != EDGE_NONE || e->c_constant || e->typed_text || e->asset_ref_value || e->task_completion
            || e->mesh_part) return false;
        if (e->constant) return plain_value(e->type);
        return (e->field || e->swizzle_len > 0) && plain_owner(e->object, reads);
    case E_UNARY:
        return !e->method && plain_value(e->type) && plain(e->lhs, reads);
    case E_BINARY:
        return !e->method && plain_value(e->lhs->type) && plain_value(e->rhs->type) && plain(e->lhs, reads) && plain(e->rhs, reads);
    case E_CONDITIONAL:
        return plain_value(e->type) && plain(e->cond, reads) && plain(e->lhs, reads) && plain(e->rhs, reads);
    case E_CALL:
        return e->call == CALL_CONSTRUCT && plain_value(e->type) && plain_args(e, reads);
    case E_METHOD:
        if (e->call == CALL_BUILTIN) {
            return e->object && e->object->kind == E_NAME && e->object->bind == BIND_NONE && str_eq_c(e->object->name, "Math") && plain_value(e->type)
                && plain_args(e, reads);
        }
        return reads > REACH_OWN && world_read(e, reads);
    default:
        return false;
    }
}

// ---------------------------------------------------------------------------
// The variables a read's `out` makes

typedef VEC(const stmt *) outs;

static void outs_of(const expr *e, outs *made)
{
    if (!e) return;
    if (e->out_local) vec_push(*made, e->out_local);
    outs_of(e->object, made);
    outs_of(e->lhs, made);
    outs_of(e->rhs, made);
    outs_of(e->cond, made);
    for (int i = 0; i < e->args.count; i++) outs_of(e->args.items[i], made);
}

static bool names_out(const expr *e, const void *with)
{
    const outs *made = with;
    for (int i = 0; e->kind == E_NAME && e->bind == BIND_LOCAL && i < made->count; i++) {
        if (e->local == made->items[i]) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Conditions

static void split(expr *e, const tok_kind op, parts *into)
{
    if (e->kind == E_BINARY && e->op == op && !e->method && !e->hoisted) {
        split(e->lhs, op, into);
        split(e->rhs, op, into);
    } else {
        vec_push(*into, e);
    }
}

static expr *joined(const parts *of, const tok_kind op, const expr *whole)
{
    expr *e = of->items[0];
    for (int i = 1; i < of->count; i++) {
        expr *both = NEW(expr);
        *both = (expr){.kind = E_BINARY, .op = op, .at = whole->at, .type = whole->type, .lhs = e, .rhs = of->items[i]};
        e = both;
    }
    return e;
}

// A condition's parts by what they read, each kind in the order its parts were, with those nothing can go before and all
// after them in the last. How many kinds there are: one is nothing to order.
static int sort_parts(expr *cond, const tok_kind op, parts kinds[REACH_KINDS], outs *made)
{
    parts all = {0};
    split(cond, op, &all);
    bool stop = false;
    for (int i = 0; i < all.count; i++) {
        expr *e = all.items[i];
        reach kind = REACH_OWN;
        while (kind < REACH_VALUES && !plain(e, kind)) kind++;
        if (stop || find_in_expr(e, names_out, made)) kind = REACH_VALUES; // (After the read that makes what it names)
        stop |= kind == REACH_VALUES && !plain(e, kind);
        outs_of(e, made);
        vec_push(kinds[kind], e);
    }
    int count = 0;
    for (int i = 0; i < REACH_KINDS; i++) count += kinds[i].count > 0;
    return count;
}

// `return;`, `continue;` or `break;`, which a guard does and nothing else
static const stmt *leaves(const stmt *s)
{
    if (s && s->kind == S_BLOCK && s->stmts.count == 1) s = s->stmts.items[0];
    return s && ((s->kind == S_RETURN && !s->value) || s->kind == S_CONTINUE || s->kind == S_BREAK) ? s : NULL;
}

static stmt *an_if(const stmt *as, expr *cond, stmt *then)
{
    stmt *s = NEW(stmt);
    *s = (stmt){.kind = S_IF, .at = as->at, .cond = cond, .then_stmt = then};
    return s;
}

static stmt *block_of(const stmt *as, stmt *only)
{
    stmt *s = NEW(stmt);
    *s = (stmt){.kind = S_BLOCK, .at = as->at, .end = as->kind == S_BLOCK ? as->end : as->at};
    vec_push(s->stmts, only);
    return s;
}

typedef VEC(stmt *) stmts;

// Asks an `if`'s cheaper parts first, each kind in an `if` of its own around the next, or, where it's a guard among the
// statements `into`, in one more guard before it. `after`: the statements that follow it, where what a read's `out` made
// has its name too.
static void order_if(stmt *s, stmts *into, stmt *const *after, const int count, int *moved)
{
    parts kinds[REACH_KINDS] = {0};
    outs made = {0};
    const stmt *leave = s->else_stmt ? NULL : leaves(s->then_stmt);
    if (leave && into && s->cond->kind == E_BINARY && s->cond->op == T_OR) {
        if (sort_parts(s->cond, T_OR, kinds, &made) < 2) return;
        const expr *whole = s->cond;
        bool last = true;
        stmts guards = {0};
        for (int i = REACH_KINDS - 1; i >= 0; i--) { // The last kind's is the guard that's there
            if (!kinds[i].count) continue;
            if (last) {
                s->cond = joined(&kinds[i], T_OR, whole);
                last = false;
                continue;
            }
            stmt *copy = NEW(stmt);
            *copy = *leave;
            stmt *guard = an_if(s, joined(&kinds[i], T_OR, whole), block_of(s->then_stmt, copy));
            vec_push(guards, guard);
        }
        for (int i = guards.count - 1; i >= 0; i--) vec_push(*into, guards.items[i]);
        (*moved)++;
        return;
    }
    if (sort_parts(s->cond, T_AND, kinds, &made) < 2) return;
    if (s->else_stmt) { // Its `else` is for a no of any: one test still, the cheaper parts of it first
        if (made.count) return;
        parts all = {0};
        for (int i = 0; i < REACH_KINDS; i++) {
            for (int k = 0; k < kinds[i].count; k++) vec_push(all, kinds[i].items[k]);
        }
        s->cond = joined(&all, T_AND, s->cond);
        (*moved)++;
        return;
    }
    for (int i = 0; made.count && i < count; i++) {
        if (find_in_stmt(after[i], names_out, &made)) return;
    }
    const expr *whole = s->cond;
    stmt *then = s->then_stmt;
    int left = 0;
    for (int i = 0; i < REACH_KINDS; i++) left += kinds[i].count > 0;
    for (int i = REACH_KINDS - 1; i >= 0; i--) {
        if (!kinds[i].count) continue;
        expr *cond = joined(&kinds[i], T_AND, whole);
        if (--left == 0) s->cond = cond;
        else then = block_of(s->then_stmt, an_if(s, cond, then));
    }
    s->then_stmt = then;
    (*moved)++;
}

static void order_stmt(stmt *s, int *moved);

static void order_list(stmt ***items, int *count, int *cap, int *moved)
{
    stmts now = {0};
    for (int i = 0; i < *count; i++) {
        stmt *s = (*items)[i];
        order_stmt(s, moved);
        if (s->kind == S_IF) order_if(s, &now, *items + i + 1, *count - i - 1, moved);
        vec_push(now, s);
    }
    if (now.count == *count) return; // The statements are the same ones, changed where they are
    *items = now.items;
    *count = now.count;
    *cap = now.cap;
}

// The statements in a statement
static void order_stmt(stmt *s, int *moved)
{
    if (!s) return;
    order_list(&s->stmts.items, &s->stmts.count, &s->stmts.cap, moved);
    for (int i = 0; i < s->cases.count; i++) order_list(&s->cases.items[i].body.items, &s->cases.items[i].body.count, &s->cases.items[i].body.cap, moved);
    if (s->value && s->value->block) order_stmt(s->value->block, moved);
    stmt *const alone[2] = {s->then_stmt, s->else_stmt};
    for (int i = 0; i < 2; i++) {
        order_stmt(alone[i], moved);
        if (alone[i] && alone[i]->kind == S_IF) order_if(alone[i], NULL, NULL, 0, moved);
    }
}

int order_own_tests(program *prog)
{
    if (prog->tests_ordered) return 0;
    prog->tests_ordered = true;
    int moved = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            decl *code = k < 0 ? d : d->methods.items[k];
            if (code->builtin || code->is_extern || code->is_build || code->is_async) continue;
            order_stmt(code->body, &moved);
            if (code->placement_method) order_stmt(code->placement_method->body, &moved);
        }
    }
    return moved;
}
