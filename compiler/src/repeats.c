#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "repeats.h"

#include "changes.h"
#include "purity.h"
#include "types.h"

// What code works out more than once, made one: see repeats.h.
//
// The body is gone through in the order it runs. A pure call or a look (a candidate) is remembered where it's sure to
// run: not on the right of `&&` or `||`, in a side of `?:`, or in an expression's switch, nor in a `Maybe(...)`, which
// asks whether it's there. A later candidate that is the same expression, within the block the first one's statement is
// in, reads the first one's value: the first is worked out into a read-only local just before its statement, which both
// then name.
//
// Whatever the code changes ends what's remembered that reads such a place (changed), on whichever way through the code
// it did:
// - What a statement's own expression changes has changed before any of it is read (changes_first): no candidate in it
//   that the change could tell from its local, which goes before the statement, is remembered.
// - A loop comes round again, so what it changes anywhere has changed before its first line.
// - A side of an `if` that leaves (`return`, `continue`) has no say in what comes after the `if`. A `break` leaves its
//   loop or its switch alone, so what's after those counts all that's changed in them.
// A pure call whose arguments stay what they are throughout (pure_stable_expr) is never gone.
//
// A grid's cell a loop's condition reads each time round, and nothing in the loop changes, is made one too (read_before).
//
// A loop's body that other threads run (a parallel loop, a query's rows, a grid's cells) and a call's block start over:
// they share no local with the code around them that the code didn't write itself.

typedef struct available {
    expr *first;     // The call, where it's sure to run: once it has a local, the E_NAME it became
    expr *call;      // ...and the call itself, the local's value
    stmt *local;     // The local it's worked out into, once a second one asked for it
    stmt *block;     // The block its statement is in
    int statement;   // ...and which statement of it, as the block was before anything was added to it
    int found;       // When it was found, among all of them: one found inside another's arguments comes first
    bool stays;      // Nothing the code does can change it
    bool gone;       // Something changed what it reads
} available;

// A test of whether an entity has a component, world.Has<Enemy>(e)
typedef struct tested {
    expr *has;
    stmt *local; // Once a read it guards asked for it: the variable of the TryGet it became
    int holds;   // Above 0 where it's known to be true
    bool gone;   // Something changed the component since, or which entity it is
} tested;

// A condition that's known to hold, or not to, for the rest of the block
typedef struct known_test {
    const expr *cond;
    bool holds;
} known_test;

typedef struct insertion {
    stmt *block;
    int before; // The statement it goes before, as the block was
    int order;  // Among the ones before the same statement
    stmt *local;
} insertion;

typedef struct mctx {
    program *prog;
    decl *code;
    moved_calls *moved;
    bool tries; // Its tests can become TryGets
    VEC(available) known;
    VEC(tested) tests;
    VEC(known_test) held;
    VEC(change) changes; // All it has changed so far
    int changed_from;    // ...and the first of them the statement being gone through made
    VEC(insertion) insertions;
    stmt *block;   // The block being gone through
    int statement; // ...and its statement
    int unsure;    // Inside something that may not run: nothing found there is remembered
    int asked;     // Inside a `Maybe(...)`, whose own test it is: what's read there may be missing, and nothing is said of it
    int frozen;    // Inside a loop's guards an index was planned from: nothing there changes
    bool editing;  // Inside an Edit's block, whose log takes plain values from its row alone (gather_codegen.inc)
    int found;
    int temps;
    int merged;
} mctx;

static const char *text(const char *fmt, ...)
{
    char buffer[64];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buffer, sizeof buffer, fmt, args);
    va_end(args);
    return str_to_cstr(str_from(buffer));
}

// ---------------------------------------------------------------------------
// What can be one

static bool plain_value(const type t)
{
    return type_dim(t) > 0 || matrix_dim(t) > 0 || t.kind == TY_BOOL || t.kind == TY_LONG || t.kind == TY_CHAR || t.kind == TY_ENUM
        || t.kind == TY_QUATERNION || t.kind == TY_COLOR || t.kind == TY_RECT || t.kind == TY_ENTITY || t.kind == TY_PLAYER;
}

// Whether a component's state is plain values alone: a TryGet gives a copy its own lists and text, which a Get doesn't
static bool plain_state(const decl *d, const int depth)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->is_local) return false;
        if (!plain_value(f->type) && !(f->type.kind == TY_STRUCT && f->type.decl && depth < 8 && plain_state(f->type.decl, depth + 1))) return false;
    }
    return true;
}

static bool holds_grid_in(const type t, type_walk *been)
{
    if (t.kind == TY_GRID) return true;
    // A shared value is held by its handle, and its type may name itself
    if (t.kind == TY_STRUCT && t.decl && t.decl->is_shared) return false;
    if (!t.decl || (t.kind != TY_STRUCT && t.kind != TY_COMPONENT && t.kind != TY_SINGLETON && t.kind != TY_FAILABLE)) return false;
    if (!type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) {
        if (holds_grid_in(t.decl->fields.items[i].type, been)) return true;
    }
    return false;
}

static bool holds_grid(const type t)
{
    type_walk been = {0};
    return holds_grid_in(t, &been);
}

// Whether a value of `t` has an object of the match's store in it, which the tick keeps where code reads it as it was
// when the tick started (collect_previous_objects): kept whole in a local, all of it would be read
static bool holds_object_in(const type t, type_walk *been)
{
    if (!t.decl) return false;
    if (t.kind == TY_STRUCT && t.decl->is_shared) return true;
    if (!type_walk_new(been, t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) if (holds_object_in(t.decl->fields.items[i].type, been)) return true;
    return false;
}

static bool holds_object(const type t)
{
    type_walk been = {0};
    return holds_object_in(t, &been);
}

static bool mergeable_type(const mctx *m, const type t)
{
    switch (t.kind) {
    case TY_VOID: case TY_ERROR: case TY_GRID: case TY_OPTIONAL: case TY_FAILABLE: case TY_MESH: case TY_WORLD: case TY_QUERY: case TY_ACTION:
    case TY_UNITY_MESH: case TY_UNITY_MATERIAL: case TY_UNITY_CLIP: case TY_RESIDENT: case TY_RECORD:
        return false;
    default:
        return m->editing ? plain_value(t) : !holds_grid(t);
    }
}

// Whether an entity has a component, or is there: asked again it's cheap, and it's what tells a use is tested (untested.h)
static bool asks_there(const expr *e)
{
    return e->call == CALL_EXISTS || (e->call == CALL_WORLD && str_eq_c(e->name, "Has"));
}

// A field of what a look gives, in an Edit's block, where the whole of it can't be kept
static bool looked_field(const expr *e)
{
    if (e->kind != E_MEMBER) return false;
    while (e->kind == E_MEMBER && !e->property && !e->local_field) e = e->object;
    return pure_look(e) && e->type.kind == TY_COMPONENT;
}

static bool candidate(const mctx *m, const expr *e, bool *stays)
{
    *stays = false;
    if (e->hoisted || !mergeable_type(m, e->type)) return false;
    if (e->world_previous && holds_object(e->type)) return false;
    if (m->editing && looked_field(e)) return pure_followed_expr(e);
    if (pure_call(e) || pure_turn(e)) *stays = pure_stable_expr(m->code, e);
    else if (!pure_look(e) || asks_there(e)) return false;
    return *stays || pure_followed_expr(e);
}

// ---------------------------------------------------------------------------
// What changes on the way

static void changed(const change *c, void *with)
{
    mctx *m = with;
    for (int i = 0; i < m->known.count; i++) {
        available *a = &m->known.items[i];
        if (!a->stays && !a->gone) a->gone = change_meets(c, a->call);
    }
    for (int i = 0; i < m->tests.count; i++) {
        tested *t = &m->tests.items[i];
        t->gone |= c->of == t->has->type_decl || change_meets(c, t->has);
    }
    vec_push(m->changes, *c);
}

static bool changed_before(const mctx *m, const expr *e)
{
    for (int i = m->changed_from; i < m->changes.count; i++) {
        if (change_meets(&m->changes.items[i], e)) return true;
    }
    return false;
}

// What's gone on one way through an `if` isn't on the other
typedef struct ways {
    bool *known, *tests;
    int known_count, test_count;
} ways;

static ways ways_now(const mctx *m)
{
    ways w = {.known_count = m->known.count, .test_count = m->tests.count};
    w.known = arena_alloc((size_t)w.known_count + 1);
    w.tests = arena_alloc((size_t)w.test_count + 1);
    for (int i = 0; i < w.known_count; i++) w.known[i] = m->known.items[i].gone;
    for (int i = 0; i < w.test_count; i++) w.tests[i] = m->tests.items[i].gone;
    return w;
}

static void ways_back(mctx *m, const ways *w)
{
    for (int i = 0; i < w->known_count; i++) m->known.items[i].gone = w->known[i];
    for (int i = 0; i < w->test_count; i++) m->tests.items[i].gone = w->tests[i];
}

static void ways_meet(mctx *m, const ways *w)
{
    for (int i = 0; i < w->known_count; i++) m->known.items[i].gone |= w->known[i];
    for (int i = 0; i < w->test_count; i++) m->tests.items[i].gone |= w->tests[i];
}

// ---------------------------------------------------------------------------
// One for several

static stmt *make_local(mctx *m, const expr *of)
{
    stmt *local = NEW(stmt);
    local->kind = S_VAR;
    local->at = of->at;
    local->name_at = of->at;
    local->type_at = of->at;
    local->type_qual_at = of->at;
    local->name = str_from(text("purr_same%d", ++m->temps));
    local->type = of->type;
    local->read = true;
    return local;
}

static void name_local(expr *e, stmt *local)
{
    const loc at = e->at;
    const uint32_t site = e->causal_site;
    // A component value given to Spawn or Add names its component (check_component_arg), which codegen reads of it
    decl *const component = e->type.kind == TY_COMPONENT ? e->type_decl : NULL;
    memset(e, 0, sizeof *e);
    e->kind = E_NAME;
    e->at = at;
    e->causal_site = site;
    e->name = local->name;
    e->bind = BIND_LOCAL;
    e->local = local;
    e->type = local->type;
    e->type_decl = component;
    e->spawn_archetype = -1;
    e->pure_seen = true;
}

static void moves(mctx *m, const expr *from, expr *to)
{
    const moved_call move = {from, to};
    vec_push(*m->moved, move);
}

// Makes `e` read what the first call like it gave, if one is still good
static bool from_known(mctx *m, expr *e)
{
    for (int i = 0; i < m->known.count; i++) {
        available *known = &m->known.items[i];
        if (known->gone || !pure_same_expr(known->call, e)) continue;
        if (!known->local) {
            known->local = make_local(m, known->call);
            expr *value = NEW(expr);
            *value = *known->first;
            known->local->value = value;
            known->call = value;
            moves(m, known->first, value);
            name_local(known->first, known->local);
            // Among the locals that go before one statement, in the order their calls were found: a call
            // inside another's arguments was found first, and the other's local reads its local
            const insertion add = {known->block, known->statement, known->found, known->local};
            vec_push(m->insertions, add);
        }
        moves(m, e, known->local->value);
        name_local(e, known->local);
        m->merged++;
        return true;
    }
    return false;
}

// Makes a read read what the test that guards it found: world.Has<Enemy>(e) becomes world.TryGet<Enemy>(e, out purr_same1)
static bool from_test(mctx *m, expr *e)
{
    if (e->call != CALL_WORLD || !str_eq_c(e->name, "Get")) return false;
    for (int i = 0; i < m->tests.count; i++) {
        tested *t = &m->tests.items[i];
        expr *has = t->has;
        if (t->gone || t->holds <= 0 || has->type_decl != e->type_decl || has->through != e->through || has->world_previous != e->world_previous
            || !pure_same_entity(has->args.items[0], e->args.items[0])) continue;
        if (!t->local) {
            t->local = make_local(m, e);
            t->local->out_decl = true;
            expr *into = NEW(expr);
            *into = (expr){.at = has->at, .type = e->type};
            name_local(into, t->local);
            into->out_at = has->at;
            into->is_out = true;
            into->out_local = t->local;
            t->local->out_arg = into;
            has->name = str_from("TryGet");
            vec_push(has->args, into);
            has->type_decl->tried = true; // Generated C has its helper
            if (has->world_previous) has->type_decl->tried_previous = true;
            m->prog->out_args = true; // Some statement declares what an `out` makes (codegen.c, declare_outs)
        }
        name_local(e, t->local);
        m->merged++;
        return true;
    }
    return false;
}

// What's known where `cond` holds, or where it doesn't: each test in it that then has to be true. `by`: 1 going in, -1 coming out
static void know(mctx *m, const expr *cond, const bool holds, const int by)
{
    if (!cond || cond->method) return;
    if (cond->kind == E_BINARY && cond->op == (holds ? T_AND : T_OR)) {
        know(m, cond->lhs, holds, by);
        know(m, cond->rhs, holds, by);
        return;
    }
    if (cond->kind == E_UNARY && cond->op == T_NOT) {
        know(m, cond->lhs, !holds, by);
        return;
    }
    for (int i = 0; holds && i < m->tests.count; i++) {
        if (m->tests.items[i].has == cond) m->tests.items[i].holds += by;
    }
}

// ---------------------------------------------------------------------------
// The body, in the order it runs

static void merge_stmt(mctx *m, stmt *s);
static void merge_block(mctx *m, stmt *s, int skip);
static void merge_inner(mctx *m, stmt **slot);
static void merge_expr(mctx *m, expr *e);
static void merge_asked(mctx *m, expr *e);

// A region of its own: what's known outside isn't inside, and the other way.
// `skip` of a block's first statements stay as they are.
static void merge_apart(mctx *m, stmt **slot, const int skip, const bool editing)
{
    if (!*slot) return;
    const mctx outer = *m;
    memset(&m->known, 0, sizeof m->known);
    memset(&m->tests, 0, sizeof m->tests);
    memset(&m->held, 0, sizeof m->held);
    memset(&m->changes, 0, sizeof m->changes);
    m->changed_from = 0;
    m->unsure = 0;
    m->asked = 0;
    m->editing |= editing;
    if ((*slot)->kind == S_BLOCK) merge_block(m, *slot, skip);
    else merge_inner(m, slot);
    m->known.items = outer.known.items;
    m->known.count = outer.known.count;
    m->known.cap = outer.known.cap;
    m->tests.items = outer.tests.items;
    m->tests.count = outer.tests.count;
    m->tests.cap = outer.tests.cap;
    m->held.items = outer.held.items;
    m->held.count = outer.held.count;
    m->held.cap = outer.held.cap;
    m->changes.items = outer.changes.items;
    m->changes.count = outer.changes.count;
    m->changes.cap = outer.changes.cap;
    m->changed_from = outer.changed_from;
    m->block = outer.block;
    m->statement = outer.statement;
    m->unsure = outer.unsure;
    m->asked = outer.asked;
    m->editing = outer.editing;
}

// Whether a call wrote its argument `i` itself. One it left out is its
// parameter's own default, the same expression at every such call, in
// whichever code: it's read, never changed.
static bool written_arg(const expr *e, const int i)
{
    if (!e->settled) return true;
    for (int k = 0; k < e->written.count; k++) {
        if (e->written.items[k] == e->args.items[i]) return true;
    }
    return false;
}

// (What of a statement changes something has changed it already, as far as what's known says: changes_first. So the
// order these are worked out in isn't asked here.)
static void merge_args(mctx *m, expr *e)
{
    for (int i = 0; i < e->args.count; i++) {
        if (!written_arg(e, i)) continue;
        // (A component handed over with whose it is stays the read that says so: gen_component_owner)
        const bool owned = e->method && i < e->method->params.count && e->method->params.items[i].owner_context && got_from_world(e->args.items[i]);
        if (owned) merge_args(m, e->args.items[i]);
        else merge_expr(m, e->args.items[i]);
    }
}

static void merge_object(mctx *m, expr *e)
{
    const decl *code = e->method ? e->method : e->property ? e->property->get : NULL;
    if (code && code->uses_this && e->object && got_from_world(e->object)) merge_args(m, e->object);
    else merge_expr(m, e->object);
}

static void merge_parts(mctx *m, expr *e)
{
    switch (e->kind) {
    case E_BINARY:
        merge_expr(m, e->lhs);
        if (e->op == T_AND || e->op == T_OR) {
            m->unsure++;
            know(m, e->lhs, e->op == T_AND, 1);
        }
        merge_expr(m, e->rhs);
        if (e->op == T_AND || e->op == T_OR) {
            know(m, e->lhs, e->op == T_AND, -1);
            m->unsure--;
        }
        return;
    case E_COALESCE:
        merge_expr(m, e->lhs);
        m->unsure++;
        merge_expr(m, e->rhs);
        m->unsure--;
        return;
    case E_CONDITIONAL:
        merge_expr(m, e->cond);
        m->unsure++;
        know(m, e->cond, true, 1);
        merge_expr(m, e->lhs);
        know(m, e->cond, true, -1);
        know(m, e->cond, false, 1);
        merge_expr(m, e->rhs);
        know(m, e->cond, false, -1);
        m->unsure--;
        return;
    case E_SWITCH:
        merge_expr(m, e->object);
        m->unsure++;
        for (int i = 0; i < e->inits.count; i++) merge_expr(m, e->inits.items[i].value);
        for (int i = 0; i < e->args.count; i++) merge_expr(m, e->args.items[i]);
        m->unsure--;
        return;
    case E_STEP: // Its assignment names the same place again: left as written
    case E_AWAIT:
        return;
    default:
        break;
    }
    merge_object(m, e);
    merge_expr(m, e->lhs);
    merge_expr(m, e->rhs);
    merge_expr(m, e->cond);
    merge_args(m, e);
    for (int i = 0; i < e->inits.count; i++) merge_expr(m, e->inits.items[i].value);
    merge_expr(m, e->priority_arg);
    if (e->block) {
        merge_apart(m, &e->block, 0, e->kind == E_METHOD && e->call == CALL_WORLD);
        changes_in_stmt(e->block, changed, m);
    }
}

static void merge_expr(mctx *m, expr *e)
{
    if (!e) return;
    if (e->maybe) {
        m->asked++;
        merge_asked(m, e);
        m->asked--;
        return;
    }
    merge_asked(m, e);
}

static void merge_asked(mctx *m, expr *e)
{
    if (e->pure_seen || e->lambda) { // Two places hold it, or its body is another function's: only what it does is asked
        changes_in_expr(e, changed, m);
        return;
    }
    e->pure_seen = true;
    bool stays = false;
    if (!m->frozen && candidate(m, e, &stays)) {
        // The arguments first: a call inside them that's the first of its own kind goes before this one. (A field of a
        // look, in an Edit's block, is all one)
        if (e->kind != E_MEMBER) {
            if (e->object) merge_object(m, e);
            merge_args(m, e);
            merge_expr(m, e->lhs); // (Of a product of two rotations)
            merge_expr(m, e->rhs);
        }
        if (from_known(m, e) || from_test(m, e)) return;
        if (!m->unsure && !m->asked && m->block && (stays || !changed_before(m, e))) {
            const available found = {.first = e, .call = e, .block = m->block, .statement = m->statement, .found = m->found++, .stays = stays};
            vec_push(m->known, found);
        }
        return;
    }
    merge_parts(m, e);
    if (m->tries && !m->frozen && e->kind == E_METHOD && e->call == CALL_WORLD && str_eq_c(e->name, "Has") && pure_look(e) && pure_followed_expr(e)
        && e->type_decl && plain_state(e->type_decl, 0)) {
        const tested test = {.has = e};
        vec_push(m->tests, test);
    }
    if (e->compare[0] || e->compare[1] || e->callable_receiver || e->task_source || e->task_for || e->lambda_body) changed(&(change){.anything = true}, m);
    else changes_of_expr(e, changed, m);
}

// What's inside a statement's expression and changes something, has it changed before any of it is read, as far as
// this pass goes: which part of an expression is worked out first is its language's to say (a call's arguments by name,
// what a function is given of an entity after what it's passed), and a read moved before the statement is before all of
// them. What the whole of it does itself, a call's own work, comes after what it's handed.
static void changes_first(mctx *m, const expr *e, const bool whole)
{
    while (!whole && e && (e->kind == E_UNARY || (e->kind == E_MEMBER && !e->property)) && !e->method) e = e->kind == E_UNARY ? e->lhs : e->object;
    if (!e) return;
    if (whole) {
        changes_in_expr(e, changed, m);
        return;
    }
    changes_in_expr(e->object, changed, m);
    changes_in_expr(e->lhs, changed, m);
    changes_in_expr(e->rhs, changed, m);
    changes_in_expr(e->cond, changed, m);
    for (int i = 0; i < e->args.count; i++) if (written_arg(e, i)) changes_in_expr(e->args.items[i], changed, m);
    for (int i = 0; i < e->inits.count; i++) changes_in_expr(e->inits.items[i].value, changed, m);
    changes_in_expr(e->priority_arg, changed, m);
}

static void merge_value(mctx *m, expr *e)
{
    changes_first(m, e, false);
    merge_expr(m, e);
}

// Whether where a place is has to be worked out, an element's index: maybe after what's put there
static bool finds_place(const expr *e)
{
    for (; e; e = e->object) if (e->kind == E_INDEX || e->kind == E_CALL || e->kind == E_METHOD) return true;
    return false;
}

// A statement inside another: a block of its own, or one statement, which gets one where a local goes before it
static void merge_inner(mctx *m, stmt **slot)
{
    stmt *s = *slot;
    if (!s) return;
    if (s->kind == S_BLOCK) {
        merge_block(m, s, 0);
        return;
    }
    stmt *block = NEW(stmt);
    block->kind = S_BLOCK;
    block->at = s->at;
    vec_push(block->stmts, s);
    const int locals = m->insertions.count;
    merge_block(m, block, 0);
    for (int i = locals; i < m->insertions.count; i++) if (m->insertions.items[i].block == block) *slot = block;
}

// How many of a loop's first statements are its guards, which its index was
// planned from (indexing.c, walk_guards): they stay as they are.
static int guards(const stmt *loop)
{
    if (!loop->index) return 0;
    const stmt *body = loop->then_stmt;
    if (!body || body->kind != S_BLOCK) return -1;
    int n = 0;
    while (n < body->stmts.count && (body->stmts.items[n]->kind == S_VAR || body->stmts.items[n]->kind == S_IF)) n++;
    return n;
}

// Whether what runs after a statement never runs after this one
static bool leaves(const stmt *s)
{
    while (s && s->kind == S_BLOCK && s->stmts.count) s = s->stmts.items[s->stmts.count - 1];
    return s && (s->kind == S_RETURN || s->kind == S_FAIL || s->kind == S_BREAK || s->kind == S_CONTINUE);
}

typedef struct meeting {
    const expr *with;
    bool met;
} meeting;

static void meets(const change *c, void *with)
{
    meeting *at = with;
    at->met |= change_meets(c, at->with);
}

// Whether what a loop goes through is changed as it does: it goes through it as it was, which is that read's to see to
static bool changes_its_list(const stmt *loop)
{
    meeting at = {.with = loop->value};
    changes_in_stmt(loop->then_stmt, meets, &at);
    return at.met;
}

// A switch's section, whose statements are in the switch's braces: they get their own where a local goes before one
static void merge_section(mctx *m, switch_case *part)
{
    if (!part->body.count) return;
    stmt *block = NEW(stmt);
    block->kind = S_BLOCK;
    block->at = part->body.items[0]->at;
    for (int i = 0; i < part->body.count; i++) vec_push(block->stmts, part->body.items[i]);
    const int locals = m->insertions.count;
    merge_block(m, block, 0);
    for (int i = locals; i < m->insertions.count; i++) {
        if (m->insertions.items[i].block != block) continue;
        part->body.items[0] = block;
        part->body.count = 1;
        return;
    }
}

// Whether an expression reads a variable the loop's own line declares, which is there only inside it
static bool reads_its_variable(const stmt *loop, const expr *e)
{
    if (!loop->init || loop->init->kind != S_VAR) return false;
    const change its = {.local = loop->init};
    return change_meets(&its, e);
}

// A grid's cell that a loop's condition reads again each time round, `slot < crowd.count[x, z]`, where nothing in the
// loop can change it or where it is: it's read once, before the loop, whose condition runs once at least. Finding a
// cell costs a look for its chunk, and code that goes over the cells around it looks for others in between.
static void read_before(mctx *m, const stmt *loop, expr *e)
{
    if (!e || e->maybe || e->pure_seen || e->hoisted || e->lambda) return;
    if (e->kind == E_BINARY && !e->method) {
        read_before(m, loop, e->lhs);
        if (e->op != T_AND && e->op != T_OR) read_before(m, loop, e->rhs); // (The other side may never be asked)
        return;
    }
    if (e->kind == E_UNARY && !e->method) {
        read_before(m, loop, e->lhs);
        return;
    }
    if (e->kind != E_INDEX || !e->object || e->object->type.kind != TY_GRID || !plain_value(e->type) || !pure_followed_expr(e)) return;
    meeting at = {.with = e};
    changes_in_stmt(loop, meets, &at);
    if (at.met || reads_its_variable(loop, e)) return;
    stmt *local = make_local(m, e);
    expr *value = NEW(expr);
    *value = *e;
    local->value = value;
    name_local(e, local);
    merge_expr(m, value); // What works out where it is comes before it, and may be known already
    const insertion add = {m->block, m->statement, m->found++, local};
    vec_push(m->insertions, add);
    m->merged++;
}

static void merge_stmt(mctx *m, stmt *s)
{
    if (!s) return;
    if ((s->kind == S_WHILE || s->kind == S_FOR) && !m->unsure && !m->asked && !m->frozen && !m->editing && m->block) read_before(m, s, s->cond);
    switch (s->kind) {
    case S_BLOCK:
        merge_block(m, s, 0);
        return;
    case S_IF: {
        merge_value(m, s->cond);
        const ways before = ways_now(m);
        know(m, s->cond, true, 1);
        merge_inner(m, &s->then_stmt);
        know(m, s->cond, true, -1);
        const bool ends = leaves(s->then_stmt);
        const ways after = ways_now(m);
        ways_back(m, &before);
        know(m, s->cond, false, 1);
        merge_inner(m, &s->else_stmt);
        know(m, s->cond, false, -1);
        if (!ends) ways_meet(m, &after);
        return;
    }
    case S_WHILE: // Its condition runs again each time round: after the body, which nothing known in is known to
        changes_in_stmt(s, changed, m);
        m->unsure++;
        merge_expr(m, s->cond);
        m->unsure--;
        know(m, s->cond, true, 1);
        merge_inner(m, &s->then_stmt);
        know(m, s->cond, true, -1);
        return;
    case S_FOR: {
        // Its own variable's scope: what's first found in its parts has nowhere to go
        const int known = m->known.count, tests = m->tests.count;
        m->unsure++;
        merge_stmt(m, s->init);
        changes_in_stmt(s, changed, m);
        merge_expr(m, s->cond);
        m->unsure--;
        know(m, s->cond, true, 1);
        merge_inner(m, &s->then_stmt);
        know(m, s->cond, true, -1);
        m->unsure++;
        merge_stmt(m, s->step);
        m->unsure--;
        m->known.count = known;
        m->tests.count = tests;
        return;
    }
    case S_FOREACH:
    case S_PARALLEL: {
        changes_first(m, s->value, s->by || s->offset);
        changes_first(m, s->by, true);
        changes_first(m, s->offset, true);
        if (!s->value || !changes_its_list(s)) merge_expr(m, s->value);
        merge_expr(m, s->by);
        merge_expr(m, s->offset);
        const int skip = guards(s);
        if (s->kind == S_PARALLEL || s->parallel || s->query || s->value == NULL || (s->value && s->value->type.kind == TY_GRID)) {
            if (skip >= 0) merge_apart(m, &s->then_stmt, skip, false);
            changes_in_stmt(s->then_stmt, changed, m);
            return;
        }
        changes_in_stmt(s->then_stmt, changed, m);
        if (skip == 0) merge_inner(m, &s->then_stmt);
        else if (skip > 0) merge_block(m, s->then_stmt, skip);
        return;
    }
    case S_SWITCH:
        merge_value(m, s->cond);
        for (int i = 0; i < s->cases.count; i++) merge_section(m, &s->cases.items[i]);
        changes_in_stmt(s, changed, m); // What a section changed before a `break` too, which only leaves the switch
        return;
    case S_ASSIGN:
        // A property's assignment is its setter's call, which reads the getter's own call as its place: as written
        if (s->property_set || (s->target && s->target->property)) {
            changes_in_stmt(s, changed, m);
            return;
        }
        changes_first(m, s->value, finds_place(s->target));
        if (s->target) { // The place stays a place; what works out where it is (an index) is a value like any
            s->target->pure_seen = true;
            changes_first(m, s->target, false);
            merge_expr(m, s->target->object);
            merge_expr(m, s->target->lhs);
        }
        merge_expr(m, s->value);
        changes_of_stmt(s, changed, m);
        return;
    case S_VAR:
    case S_EXPR:
    case S_RETURN:
    case S_FAIL:
        merge_value(m, s->value);
        return;
    default:
        changes_in_stmt(s, changed, m);
        return;
    }
}

static void merge_block(mctx *m, stmt *s, const int skip)
{
    stmt *const outer_block = m->block;
    const int outer_statement = m->statement, outer_changed = m->changed_from;
    const int known = m->known.count, tests = m->tests.count, held = m->held.count;
    const int unsure = m->unsure;
    m->unsure = 0; // Its statements run in order, once it does
    for (int i = 0; i < s->stmts.count; i++) {
        stmt *at = s->stmts.items[i];
        m->block = s;
        m->statement = i;
        m->changed_from = m->changes.count;
        if (i < skip) m->frozen++;
        merge_stmt(m, at);
        if (i < skip) m->frozen--;
        if (at->kind == S_IF && !at->else_stmt && leaves(at->then_stmt)) { // A guard: what comes after it runs where it didn't hold
            const known_test guard = {at->cond, false};
            know(m, guard.cond, guard.holds, 1);
            vec_push(m->held, guard);
        }
    }
    while (m->held.count > held) {
        const known_test guard = m->held.items[--m->held.count];
        know(m, guard.cond, guard.holds, -1);
    }
    m->block = outer_block;
    m->statement = outer_statement;
    m->changed_from = outer_changed;
    m->unsure = unsure;
    m->known.count = known; // Its locals end with it
    m->tests.count = tests;
}

static int by_place(const void *a, const void *b)
{
    const insertion *x = a, *y = b;
    if (x->block != y->block) return (uintptr_t)x->block < (uintptr_t)y->block ? -1 : 1;
    if (x->before != y->before) return x->before - y->before;
    return x->order - y->order;
}

static void merge_code(program *prog, decl *code, moved_calls *moved, int *merged)
{
    stmt *body = code->body;
    if (!body || body->kind != S_BLOCK) return;
    // (Where code changes the world, what follows a TryGet can be put off with it: gather_codegen.inc)
    mctx m = {.prog = prog, .code = code, .moved = moved, .tries = !code_changes_world(code)};
    merge_block(&m, body, 0);
    *merged += m.merged;
    if (!m.insertions.count) return;
    // Each block's new locals go in from its end, so the places the others were found at still hold
    qsort(m.insertions.items, (size_t)m.insertions.count, sizeof *m.insertions.items, by_place);
    for (int i = m.insertions.count - 1; i >= 0; i--) {
        const insertion *add = &m.insertions.items[i];
        stmt *block = add->block;
        vec_push(block->stmts, NULL);
        for (int k = block->stmts.count - 1; k > add->before; k--) block->stmts.items[k] = block->stmts.items[k - 1];
        block->stmts.items[add->before] = add->local;
    }
}

int merge_repeats(program *prog, moved_calls *moved)
{
    if (prog->calls_merged) return 0;
    prog->calls_merged = true;
    int merged = 0;
    for (int i = 0; i < prog->decls.count; i++) {
        decl *d = prog->decls.items[i];
        for (int k = -1; k < d->methods.count; k++) {
            decl *code = k < 0 ? d : d->methods.items[k];
            if (k < 0 && d->kind != DECL_FUNCTION && d->kind != DECL_SYSTEM && d->kind != DECL_METHOD) continue;
            if (d->kind == DECL_INPUT) continue;
            if (code->is_extern || code->is_async || code->is_worker || code->is_build
                || code->builtin || code->takes_action || code->extern_system) continue;
            merge_code(prog, code, moved, &merged);
            if (code->placement_method && code->placement_method->body) merge_code(prog, code->placement_method, moved, &merged);
        }
    }
    return merged;
}
