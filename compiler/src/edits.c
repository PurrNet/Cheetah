// Neighbouring Edits of one entity's component, joined (edits.h).
//
// Joining `Edit(e) { A } Edit(e) { B }` into `Edit(e) { A B }` changes two things, and only these are asked about:
//
// - `e` is worked out once, before A. So it's made only of names, their fields and reads through the World, and A
//   writes none of them (entity_stays).
// - What A changed is put back after B, not before it. So B reads the component only by the Edit's name: not through
//   the World, a query, or code that takes the World (look).
//
// And neither block does anything to the world but change that component, so the entity is as much there for B as it
// was for A. What a block may hold is listed, kind by kind: anything else, or anything new, keeps the two apart.
//
// An Edit that is all a loop does is the same, once for each time round: `for (...) Edit(e) { A }` becomes
// `if (it goes round at all) Edit(e) { for (...) A }`. There the loop's own line is asked what B is, and what A is too,
// since it's worked out between them. It may read the component of `e` through the World, which in the block is the
// Edit's own. The test is so that a loop that never goes round still asks nothing of an entity that may not be there.
// One that calls anything is left: what it works out each time is work its rows can do on threads, and the Edits'
// changes alone are one thread's (gather_codegen.inc).

#include "edits.h"

#include "find.h"
#include "purity.h"
#include "types.h"

typedef struct look {
    const decl *of;       // The component the Edits change
    const param *binding; // The name the block looked at has for it
    const expr *entity;   // The entity, which nothing looked at may write a part of. NULL: it isn't worked out after it
    bool after;           // It runs after a change that isn't put back: it reads the component by the Edit's name alone
    const expr *own;      // ...or, a loop's line, through the World of this entity, which the Edit's name can stand for
    param *renamed;       // Going through it to join it: the name the component has in the joined Edit, which its becomes
    str taken;            // Looking at B: A's name, which none of B's own locals may have
    bool calls;           // It calls something found on the way
    bool apart;           // Something found keeps the two apart
} look;

static void look_stmt(look *k, stmt *s);

// ---------------------------------------------------------------------------
// The entity

// What a place is written in: the nearest component (or singleton) around it and that one's field, or the name it
// starts with
typedef struct place {
    const decl *of;
    const field *in; // NULL for the whole of it
    const expr *root;
} place;

static bool held_type(const type t)
{
    return (t.kind == TY_COMPONENT || t.kind == TY_SINGLETON) && t.decl;
}

static bool plain_value(const type t)
{
    return t.kind != TY_LIST && t.kind != TY_MAP && t.kind != TY_SET && t.kind != TY_GRID && t.kind != TY_ARRAY && t.kind != TY_STRUCT;
}

static place place_of(const expr *e)
{
    place p = {0};
    for (; e; e = e->object) {
        if (held_type(e->type)) {
            p.of = e->type.decl;
            return p;
        }
        p.root = e;
        if (e->kind != E_MEMBER && e->kind != E_INDEX) return p;
        if (e->kind == E_MEMBER && e->field) p.in = e->field;
    }
    return p;
}

// Whether a place is in an object, which other names can be the same one's
static bool in_object(const expr *e)
{
    for (; e; e = e->kind == E_MEMBER || e->kind == E_INDEX ? e->object : NULL) {
        if (e->stored) return true;
        if (e->kind == E_MEMBER && e->object && e->object->type.kind == TY_STRUCT && e->object->type.decl && e->object->type.decl->is_shared) return true;
    }
    return false;
}

// Whether the entity reads what's written at `p`: that field of any such component, since two names can be one entity's
static bool entity_reads(const expr *e, const place *p)
{
    if (!e) return false;
    if (p->of) {
        if (e->kind == E_MEMBER && e->object && held_type(e->object->type) && e->object->type.decl == p->of && (!p->in || e->field == p->in)) return true;
    } else if (e->kind == E_NAME && p->root->kind == E_NAME && e->bind == BIND_LOCAL && e->local == p->root->local) {
        return true;
    }
    if (entity_reads(e->object, p) || entity_reads(e->lhs, p)) return true;
    for (int i = 0; i < e->args.count; i++) {
        if (entity_reads(e->args.items[i], p)) return true;
    }
    return false;
}

// Whether the entity's value is made only of what can be followed: names, fields and elements of them, and reads
// through the World of another entity's
static bool entity_stays(const expr *e)
{
    if (!e || e->hoisted || e->property || e->block) return false;
    switch (e->kind) {
    case E_THIS:
    case E_INT:
        return true;
    case E_NAME:
        return e->bind == BIND_PARAM || e->bind == BIND_LOCAL || e->bind == BIND_CONST;
    case E_MEMBER:
        return e->swizzle_len <= 0 && !in_object(e) && entity_stays(e->object);
    case E_INDEX:
        return entity_stays(e->object) && entity_stays(e->lhs);
    case E_CALL: // Entity<Health>(e): the same entity
        return e->ctor == CTOR_ENTITY_OF && e->args.count == 1 && entity_stays(e->args.items[0]);
    case E_METHOD:
        return e->call == CALL_WORLD && str_eq_c(e->name, "Get") && e->args.count == 1 && !e->arg_order.count && entity_stays(e->args.items[0]);
    default:
        return false;
    }
}

static void writes(look *k, const expr *target)
{
    if (!k->entity || !target) return;
    if (in_object(target)) {
        k->apart = true;
        return;
    }
    const place p = place_of(target);
    // Beside a component's or a singleton's, only a local that holds a plain value: a list can have another name
    if (!p.of && (!p.root || p.root->kind != E_NAME || p.root->bind != BIND_LOCAL || !plain_value(p.root->type))) k->apart = true;
    else if (entity_reads(k->entity, &p)) k->apart = true;
}

// ---------------------------------------------------------------------------
// The blocks

// A function whose code is all it does, to what it's handed: it takes no World, and sends, spawns and starts nothing
static bool plain_callee(const decl *m)
{
    return m && m->body && !m->is_extern && !m->reaches_extern && !m->calls_c && !m->is_async && !m->starts_tasks && !m->asks_tasks
        && !m->is_virtual && !m->is_override && !m->replaced_by && !m->is_worker && !m->acts[0] && !m->acts[1] && !m->spawns && !m->rolls
        && !m->view_context && !m->takes_action && m->world_uses.count == 0
        && !mask_any(m->shared_writes) && !mask_any(m->shared_allocs) && !mask_any(m->shared_rcs);
}

static void look_expr(look *k, expr *e);

static void look_call(look *k, const expr *e)
{
    k->calls |= e->call == CALL_BUILTIN || e->call == CALL_FUNCTION || e->call == CALL_METHOD;
    switch (e->call) {
    case CALL_CONSTRUCT:
    case CALL_ENUM_COUNT:
    case CALL_TEXT:
        return;
    case CALL_BUILTIN:
        for (int i = 0; i < e->args.count; i++) {
            if (e->arg_mut >> i & 1u) writes(k, e->args.items[i]);
        }
        return;
    case CALL_LIST:
    case CALL_MAP:
        writes(k, e->object);
        return;
    case CALL_FUNCTION:
    case CALL_METHOD:
        if (!plain_callee(e->method)) break;
        if (e->method->is_mut_method) {
            if (!e->object) break; // Of the value the code around it is a method of
            writes(k, e->object);
        }
        for (int i = 0; i < e->args.count && i < e->method->params.count; i++) {
            const param_mode mode = e->method->params.items[i].mode;
            if (mode != PARAM_READ) writes(k, e->args.items[i]);
        }
        return;
    case CALL_WORLD: // Another component of any entity, or this one as the tick started: neither changes here
        if (!str_eq_c(e->name, "Get") && !str_eq_c(e->name, "Has")) break;
        if (k->after && !e->world_previous && (e->type_decl == k->of || e->through == k->of)) break;
        return;
    default:
        break;
    }
    k->apart = true;
}

// Whether `e` reads the component of the loop's own entity: what the Edit's name is
static bool reads_own(const look *k, const expr *e)
{
    return k->own && e->kind == E_METHOD && e->call == CALL_WORLD && str_eq_c(e->name, "Get") && !e->world_previous && !e->expected.len
        && e->type_decl == k->of && !e->through && e->args.count == 1 && !e->arg_order.count && pure_same_expr(e->args.items[0], k->own);
}

static void look_expr(look *k, expr *e)
{
    if (!e || k->apart) return;
    if (reads_own(k, e)) {
        if (k->renamed) {
            k->renamed->read = true;
            *e = (expr){.kind = E_NAME, .at = e->at, .type = e->type, .name = k->renamed->name, .bind = BIND_PARAM, .param = k->renamed};
        }
        return;
    }
    if (e->hoisted || e->lambda || e->lambda_body || e->block || e->step || e->compare[0] || e->compare[1] || e->out_local || e->binding
        || e->priority_arg || e->callable_receiver || e->task_source || e->task_for || e->is_out) {
        k->apart = true;
        return;
    }
    switch (e->kind) {
    case E_INT: case E_FLOAT: case E_BOOL: case E_STRING: case E_INTERP: case E_LITERAL: case E_LIST: case E_THIS: case E_DEFAULT:
    case E_BINARY: case E_UNARY: case E_CONDITIONAL: case E_SWITCH: case E_INDEX:
        if (e->method && !plain_callee(e->method)) k->apart = true; // An operator of the game's
        break;
    case E_NAME:
        if (e->bind == BIND_PARAM && e->param == k->binding) {
            if (k->renamed) {
                e->param = k->renamed;
                e->name = k->renamed->name;
            }
            return;
        }
        if (e->bind == BIND_FIELD || (k->taken.len && str_eq(e->name, k->taken))) k->apart = true;
        return;
    case E_MEMBER:
        // (A row of a query's has the component as the World does)
        if (e->property || (k->after && e->type.kind == TY_COMPONENT && e->type.decl == k->of)) k->apart = true;
        break;
    case E_CALL:
    case E_METHOD:
        look_call(k, e);
        break;
    default:
        k->apart = true;
        return;
    }
    look_expr(k, e->object);
    look_expr(k, e->lhs);
    look_expr(k, e->rhs);
    look_expr(k, e->cond);
    for (int i = 0; i < e->args.count; i++) look_expr(k, e->args.items[i]);
    for (int i = 0; i < e->written.count; i++) if (!written_in_args(e, i)) look_expr(k, e->written.items[i]);
    for (int i = 0; i < e->inits.count; i++) look_expr(k, e->inits.items[i].value);
}

static void look_stmt(look *k, stmt *s)
{
    if (!s || k->apart) return;
    switch (s->kind) {
    case S_BLOCK: case S_IF: case S_WHILE: case S_FOR: case S_SWITCH: case S_EXPR: case S_BREAK: case S_CONTINUE: case S_RETURN:
        break;
    case S_VAR:
        if (k->taken.len && str_eq(s->name, k->taken)) k->apart = true;
        break;
    case S_FOREACH: // Over a list: a query's rows are the world's
        if (s->query || s->parallel || !s->value || s->value->type.kind != TY_LIST) k->apart = true;
        if (k->taken.len && str_eq(s->name, k->taken)) k->apart = true;
        break;
    case S_ASSIGN:
        writes(k, s->target);
        break;
    default:
        k->apart = true;
        return;
    }
    look_expr(k, s->value);
    look_expr(k, s->target);
    look_expr(k, s->property_set);
    look_expr(k, s->cond);
    look_stmt(k, s->init);
    look_stmt(k, s->step);
    look_stmt(k, s->then_stmt);
    look_stmt(k, s->else_stmt);
    for (int i = 0; i < s->stmts.count; i++) look_stmt(k, s->stmts.items[i]);
    for (int i = 0; i < s->cases.count; i++) {
        for (int j = 0; j < s->cases.items[i].labels.count; j++) look_expr(k, s->cases.items[i].labels.items[j]);
        for (int j = 0; j < s->cases.items[i].body.count; j++) look_stmt(k, s->cases.items[i].body.items[j]);
    }
}

// ---------------------------------------------------------------------------
// Joining

// The Edit a statement is, or NULL
static expr *edit_of(const stmt *s)
{
    expr *e = s->kind == S_EXPR ? s->value : NULL;
    return e && e->kind == E_METHOD && e->call == CALL_WORLD && str_eq_c(e->name, "Edit") && e->type_decl && e->block && e->edit_binding
        && !e->stacked && !e->hoisted && !e->arg_order.count && e->args.count == 2 ? e : NULL;
}

static bool declares(const stmt *block)
{
    for (int i = 0; block->kind == S_BLOCK && i < block->stmts.count; i++) {
        if (block->stmts.items[i]->kind == S_VAR) return true;
    }
    return false;
}

// A block's statements into the joined one: the block itself where it has locals, which are its own
static void take_in(stmt *into, stmt *block)
{
    if (block->kind != S_BLOCK || declares(block)) {
        vec_push(into->stmts, block);
        return;
    }
    for (int i = 0; i < block->stmts.count; i++) vec_push(into->stmts, block->stmts.items[i]);
}

static expr *made(const expr *as, const expr with)
{
    expr *e = NEW(expr);
    *e = with;
    e->at = as->at;
    return e;
}

// A copy of a loop's condition as it is the first time round: its variable is what it starts as
static expr *at_first(const expr *e, const stmt *variable)
{
    if (!e) return NULL;
    if (variable && e->kind == E_NAME && e->bind == BIND_LOCAL && e->local == variable) return at_first(variable->value, NULL);
    expr *copy = made(e, *e);
    copy->object = at_first(e->object, variable);
    copy->lhs = at_first(e->lhs, variable);
    copy->rhs = at_first(e->rhs, variable);
    copy->cond = at_first(e->cond, variable);
    copy->args.items = NULL;
    copy->args.count = copy->args.cap = 0;
    for (int i = 0; i < e->args.count; i++) vec_push(copy->args, at_first(e->args.items[i], variable));
    copy->inits.items = NULL;
    copy->inits.count = copy->inits.cap = 0;
    for (int i = 0; i < e->inits.count; i++) {
        vec_push(copy->inits, e->inits.items[i]);
        copy->inits.items[i].value = at_first(e->inits.items[i].value, variable);
    }
    return copy;
}

static bool names_local(const expr *e, const void *local)
{
    return e->kind == E_NAME && e->bind == BIND_LOCAL && e->local == local;
}

// The Edit a loop is as one, with the loop in its block, and in `*runs` whether it goes round at all (NULL: it always
// does), or NULL where it stays a loop of Edits
static stmt *loop_edit(stmt *loop, expr **runs)
{
    if (loop->kind != S_FOR && loop->kind != S_WHILE && loop->kind != S_FOREACH) return NULL;
    stmt *body = loop->then_stmt;
    if (body && body->kind == S_BLOCK && body->stmts.count == 1) body = body->stmts.items[0];
    expr *edit = body ? edit_of(body) : NULL;
    if (!edit || edit->expected.len || edit->object->kind != E_NAME) return NULL;
    // The variable it goes round by: a counter, or an element of a list. The entity is the same each time
    const stmt *variable = loop->kind == S_FOREACH ? loop : loop->init;
    const expr *entity = edit->args.items[0];
    if (loop->kind == S_FOR && variable && (variable->kind != S_VAR || !variable->value || !plain_value(variable->type) || variable->value->type.kind != variable->type.kind)) return NULL;
    if (loop->kind == S_FOREACH && (loop->query || loop->parallel || !loop->value || loop->value->type.kind != TY_LIST)) return NULL;
    if (!entity_stays(entity) || (variable && find_in_expr(entity, names_local, variable))) return NULL;
    param *const name = edit->edit_binding;
    // The loop's line: before each change, and after the ones before it
    look line = {.of = edit->type_decl, .entity = entity, .after = true, .own = edit->through || loop->kind == S_FOREACH ? NULL : entity, .taken = name->name};
    stmt *const parts[2] = {loop->init, loop->step};
    for (int pass = 0; pass < 2; pass++) {
        if (pass) { // Nothing keeps it apart: the test it's under is made from the line as it was, then the line reads by name
            look block = {.of = edit->type_decl, .binding = name, .entity = entity, .after = true};
            look_stmt(&block, edit->block);
            if (line.apart || line.calls || block.apart || block.calls) return NULL;
            if (loop->kind == S_FOREACH) {
                expr *count = made(loop->value, (expr){.kind = E_MEMBER, .object = at_first(loop->value, NULL), .type = (type){.kind = TY_INT}});
                count->member = str_from("count");
                expr *none = made(loop->value, (expr){.kind = E_INT, .type = (type){.kind = TY_INT}});
                *runs = made(loop->value, (expr){.kind = E_BINARY, .op = T_GT, .lhs = count, .rhs = none, .type = (type){.kind = TY_BOOL}});
            } else {
                *runs = at_first(loop->cond, loop->kind == S_FOR ? variable : NULL);
            }
            line.renamed = name;
        }
        for (int i = 0; i < 2; i++) {
            if (parts[i] && parts[i]->kind != S_VAR && parts[i]->kind != S_ASSIGN) return NULL;
            look_stmt(&line, parts[i]);
        }
        look_expr(&line, loop->cond);
        look_expr(&line, loop->value);
        if (variable && str_eq(variable->name, name->name)) return NULL;
    }
    stmt *inside = NEW(stmt);
    *inside = *loop;
    inside->then_stmt = edit->block;
    stmt *block = NEW(stmt);
    *block = (stmt){.kind = S_BLOCK, .at = loop->at, .end = loop->then_stmt->kind == S_BLOCK ? loop->then_stmt->end : loop->at};
    vec_push(block->stmts, inside);
    edit->block = block;
    stmt *whole = NEW(stmt);
    *whole = *body;
    return whole;
}

static bool join(expr *a, expr *b)
{
    if (a->type_decl != b->type_decl || a->through != b->through || a->object->kind != E_NAME || b->object->kind != E_NAME
        || a->object->param != b->object->param) return false;
    const expr *entity = a->args.items[0];
    // (Where one says something of an entity that isn't there and the other doesn't, each has its say)
    if (entity->maybe != b->args.items[0]->maybe || a->expected.len || b->expected.len) return false;
    if (!entity_stays(entity) || !entity_stays(b->args.items[0]) || !pure_same_expr(entity, b->args.items[0])) return false;
    look first = {.of = a->type_decl, .binding = a->edit_binding, .entity = entity};
    look_stmt(&first, a->block);
    if (first.apart) return false;
    param *const name = a->edit_binding;
    look then = {.of = b->type_decl, .binding = b->edit_binding, .after = true, .taken = str_eq(name->name, b->edit_binding->name) ? (str){0} : name->name};
    look_stmt(&then, b->block);
    if (then.apart) return false;

    look renames = {.of = b->type_decl, .binding = b->edit_binding, .after = true, .renamed = name};
    look_stmt(&renames, b->block);
    stmt *block = NEW(stmt);
    block->kind = S_BLOCK;
    block->at = a->block->at;
    block->end = b->block->kind == S_BLOCK ? b->block->end : b->block->at;
    take_in(block, a->block);
    take_in(block, b->block);
    a->block = block;
    name->read |= b->edit_binding->read;
    name->written |= b->edit_binding->written;
    return true;
}

static void join_stmt(stmt *s, int *merged);

// `s`, or the Edit it is as one where it's a loop of them, under whether it goes round
static stmt *under(stmt *edit, expr *runs)
{
    if (!runs) return edit;
    stmt *s = NEW(stmt);
    *s = (stmt){.kind = S_IF, .at = edit->at, .cond = runs, .then_stmt = edit};
    return s;
}

static stmt *join_one(stmt *s, int *merged)
{
    if (!s) return NULL;
    join_stmt(s, merged);
    expr *runs = NULL;
    stmt *edit = loop_edit(s, &runs);
    if (!edit) return s;
    (*merged)++;
    return under(edit, runs);
}

// A list of statements, in order: each Edit takes in the ones after it
static void join_list(stmt **items, int *count, int *merged)
{
    int kept = 0;
    for (int i = 0; i < *count; i++) {
        stmt *s = items[i];
        join_stmt(s, merged);
        expr *runs = NULL;
        stmt *loop = loop_edit(s, &runs);
        if (loop) (*merged)++;
        expr *edit = edit_of(loop ? loop : s);
        expr *before = edit && kept ? edit_of(items[kept - 1]) : NULL;
        if (before && join(before, edit)) { // (The Edit before asks of the entity whether the loop goes round or not)
            (*merged)++;
            continue;
        }
        items[kept++] = loop ? under(loop, runs) : s;
    }
    *count = kept;
}

static void join_stmt(stmt *s, int *merged)
{
    if (!s) return;
    join_list(s->stmts.items, &s->stmts.count, merged);
    for (int i = 0; i < s->cases.count; i++) join_list(s->cases.items[i].body.items, &s->cases.items[i].body.count, merged);
    if (s->value && s->value->block) join_stmt(s->value->block, merged);
    s->then_stmt = join_one(s->then_stmt, merged);
    s->else_stmt = join_one(s->else_stmt, merged);
}

// ---------------------------------------------------------------------------
// Tests of what an Edit changes
//
// `if (world.Get<Health>(e).hp > 0) world.Edit<Health>(e, h) { A }`, where `e` is known to have one, is
// `world.Edit<Health>(e, h) { if (h.hp > 0) { A } }`: the entity is found once, and the log's run, which such a test is
// put off to, has it found already (gather_codegen.inc). Where nothing says it has one the two aren't the same: the read
// gives zeros where there's none, which the test may go by.

// Whether one of a condition's parts, joined by `op`, asks that the entity has the component, or (`none`) that it hasn't
static bool asks_has(const expr *e, const tok_kind op, const bool none, const expr *edit)
{
    if (e->kind == E_BINARY && e->op == op && !e->method) return asks_has(e->lhs, op, none, edit) || asks_has(e->rhs, op, none, edit);
    if (none) {
        if (e->kind != E_UNARY || e->op != T_NOT || e->method) return false;
        e = e->lhs;
    }
    return e->kind == E_METHOD && e->call == CALL_WORLD && str_eq_c(e->name, "Has") && !e->world_previous && e->type_decl == edit->type_decl
        && e->through == edit->through && e->args.count == 1 && !e->arg_order.count && pure_same_expr(e->args.items[0], edit->args.items[0]);
}

static bool reads_component(const expr *e, const void *with)
{
    const look *k = with;
    return reads_own(k, e);
}

static stmt *only(stmt *s)
{
    while (s && s->kind == S_BLOCK && s->stmts.count == 1) s = s->stmts.items[0];
    return s;
}

// Puts an Edit's block under a test of what it changes. `passes`: the test holds where the block runs, not where it doesn't
static bool test_inside(expr *edit, expr *cond, const bool passes)
{
    const expr *entity = edit->args.items[0];
    if (edit->through || edit->expected.len || !entity_stays(entity)) return false;
    param *const name = edit->edit_binding;
    look line = {.of = edit->type_decl, .own = entity, .taken = name->name};
    if (!find_in_expr(cond, reads_component, &line)) return false;
    look_expr(&line, cond);
    if (line.apart) return false;
    line.renamed = name;
    look_expr(&line, cond);
    if (!passes) cond = made(cond, (expr){.kind = E_UNARY, .op = T_NOT, .lhs = cond, .type = cond->type});
    stmt *test = NEW(stmt);
    *test = (stmt){.kind = S_IF, .at = cond->at, .cond = cond, .then_stmt = edit->block};
    stmt *block = NEW(stmt);
    *block = (stmt){.kind = S_BLOCK, .at = edit->block->at, .end = edit->block->kind == S_BLOCK ? edit->block->end : edit->block->at};
    vec_push(block->stmts, test);
    edit->block = block;
    return true;
}

// `leave`: what ends the list's code early and nothing more, S_RETURN in a body that gives nothing back, S_CONTINUE in a
// loop's. S_BLOCK: nothing does
static void test_stmt(stmt *s, stmt_kind leave, int *merged);

static bool leaves_by(stmt *then, const stmt_kind leave)
{
    const stmt *s = only(then);
    return leave != S_BLOCK && s && s->kind == leave && !s->value;
}

static void test_list(stmt **items, int *count, const stmt_kind leave, int *merged)
{
    for (int i = 0; i < *count; i++) test_stmt(items[i], S_BLOCK, merged);
    // if (!Has(e)) return;  if (Get(e).hp <= 0) return;  Edit(e) { ... }  at the end of what a `return` ends
    const int last = *count - 1;
    if (last < 2) return;
    const stmt *has = items[last - 2], *test = items[last - 1];
    expr *edit = edit_of(items[last]);
    if (!edit || has->kind != S_IF || has->else_stmt || test->kind != S_IF || test->else_stmt || !leaves_by(has->then_stmt, leave)
        || !leaves_by(test->then_stmt, leave) || !asks_has(has->cond, T_OR, true, edit) || !test_inside(edit, test->cond, false)) return;
    items[last - 1] = items[last];
    (*count)--;
    (*merged)++;
}

static void test_stmt(stmt *s, const stmt_kind leave, int *merged)
{
    if (!s) return;
    test_list(s->stmts.items, &s->stmts.count, leave, merged);
    for (int i = 0; i < s->cases.count; i++) test_list(s->cases.items[i].body.items, &s->cases.items[i].body.count, S_BLOCK, merged);
    if (s->value && s->value->block) test_stmt(s->value->block, S_BLOCK, merged);
    test_stmt(s->then_stmt, s->kind == S_FOR || s->kind == S_WHILE || s->kind == S_FOREACH ? S_CONTINUE : S_BLOCK, merged);
    test_stmt(s->else_stmt, S_BLOCK, merged);
    // if (Has(e)) { if (Get(e).hp > 0) { Edit(e) { ... } } }
    stmt *test = s->kind == S_IF && !s->else_stmt ? only(s->then_stmt) : NULL;
    stmt *change = test && test->kind == S_IF && !test->else_stmt ? only(test->then_stmt) : NULL;
    expr *edit = change ? edit_of(change) : NULL;
    if (edit && asks_has(s->cond, T_AND, false, edit) && test_inside(edit, test->cond, true)) {
        s->then_stmt = change;
        (*merged)++;
    }
}

// ---------------------------------------------------------------------------
// The program

static void join_body(const decl *code, int *merged)
{
    join_stmt(code->body, merged);
}

static void test_body(const decl *code, int *merged)
{
    test_stmt(code->body, code->kind == DECL_SYSTEM || code->return_type.kind == TY_VOID ? S_RETURN : S_BLOCK, merged);
}

static void each_body(const program *prog, void (*with)(const decl *code, int *merged), int *merged)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            const decl *code = k < 0 ? d : d->methods.items[k];
            if (code->builtin || code->is_extern || code->is_build) continue;
            with(code, merged);
            if (code->placement_method) with(code->placement_method, merged);
        }
    }
}

int merge_edits(program *prog)
{
    if (prog->edits_merged) return 0;
    prog->edits_merged = true;
    int merged = 0;
    each_body(prog, join_body, &merged);
    return merged;
}

int merge_edit_tests(program *prog)
{
    if (prog->edit_tests_merged) return 0;
    prog->edit_tests_merged = true;
    int merged = 0;
    each_body(prog, test_body, &merged);
    return merged;
}
