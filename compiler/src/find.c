#include "find.h"

// One walk of the tree, which stops at the first expression `test` holds of
typedef struct walk {
    find_test *test;
    const void *with;
    const each_in *each; // ...or tells of all it goes through
    bool parts;          // ...and of nothing in them
} walk;

static const expr *in_stmt(const walk *w, const stmt *s);
static const expr *in_expr(const walk *w, const expr *e);

bool written_in_args(const expr *e, const int i)
{
    for (int k = 0; k < e->args.count; k++) if (e->args.items[k] == e->written.items[i]) return true;
    return false;
}

bool receiver_in_args(const expr *e)
{
    return e->args.count && e->args.items[0] == e->callable_receiver;
}

static const expr *in_parts_of_expr(const walk *w, const expr *e)
{
    const expr *found = NULL;
    // (What sets a step's property is in the step itself, where it comes after all that's read for it)
    if ((e->kind != E_STEP && (found = in_expr(w, e->object))) || (found = in_expr(w, e->lhs)) || (found = in_expr(w, e->rhs)) || (found = in_expr(w, e->cond))) return found;
    for (int i = 0; i < e->args.count; i++) if ((found = in_expr(w, e->args.items[i]))) return found;
    for (int i = 0; i < e->written.count; i++) if (!written_in_args(e, i) && (found = in_expr(w, e->written.items[i]))) return found;
    for (int i = 0; i < e->inits.count; i++) if ((found = in_expr(w, e->inits.items[i].value))) return found;
    if ((found = in_expr(w, e->lambda_body)) || (found = in_expr(w, e->priority_arg)) || (!receiver_in_args(e) && (found = in_expr(w, e->callable_receiver)))
        || (found = in_expr(w, e->task_source))
        || (!(w->each && w->each->line && e->kind != E_BLOCK) && (found = in_stmt(w, e->block))) || (found = in_stmt(w, e->step))
        || (found = in_stmt(w, e->compare[0])) || (found = in_stmt(w, e->compare[1])) || (found = in_stmt(w, e->out_local))) return found;
    return in_stmt(w, e->binding);
}

static const expr *in_expr(const walk *w, const expr *e)
{
    if (!e) return NULL;
    if (w->test && w->test(e, w->with)) return e;
    if (w->each) w->each->expr(e, w->each->with);
    return w->parts ? NULL : in_parts_of_expr(w, e);
}

static const expr *in_parts_of_stmt(const walk *w, const stmt *s)
{
    const expr *found = NULL;
    for (int i = 0; i < s->stmts.count; i++) if ((found = in_stmt(w, s->stmts.items[i]))) return found;
    for (int i = 0; i < s->cases.count; i++) {
        const switch_case *part = &s->cases.items[i];
        for (int k = 0; k < part->labels.count; k++) if ((found = in_expr(w, part->labels.items[k]))) return found;
        for (int k = 0; k < part->body.count; k++) if ((found = in_stmt(w, part->body.items[k]))) return found;
    }
    if ((found = in_expr(w, s->cond)) || (found = in_expr(w, s->value)) || (found = in_expr(w, s->target)) || (s->property_set != s->value && (found = in_expr(w, s->property_set)))
        || (found = in_expr(w, s->by)) || (found = in_expr(w, s->offset)) || (found = in_stmt(w, s->init)) || (found = in_stmt(w, s->step))
        || (found = in_stmt(w, s->then_stmt))) return found;
    return in_stmt(w, s->else_stmt);
}

static const expr *in_stmt(const walk *w, const stmt *s)
{
    if (!s) return NULL;
    if (w->each && w->each->stmt) w->each->stmt(s, w->each->with);
    return w->parts ? NULL : in_parts_of_stmt(w, s);
}

const expr *find_in_expr(const expr *e, find_test *test, const void *with)
{
    return in_expr(&(walk){.test = test, .with = with}, e);
}

const expr *find_in_stmt(const stmt *s, find_test *test, const void *with)
{
    return in_stmt(&(walk){.test = test, .with = with}, s);
}

void each_in_expr(const expr *e, const each_in *each)
{
    in_expr(&(walk){.each = each}, e);
}

void each_in_stmt(const stmt *s, const each_in *each)
{
    in_stmt(&(walk){.each = each}, s);
}

expr *copied_expr(const expr *e)
{
    expr *copy = NEW(expr);
    *copy = *e;
    if (e->given) *(copy->given = NEW(given_call)) = *e->given;
    if (e->object) copy->object = copied_expr(e->object);
    if (e->lhs) copy->lhs = copied_expr(e->lhs);
    if (e->rhs) copy->rhs = copied_expr(e->rhs);
    if (e->cond) copy->cond = copied_expr(e->cond);
    if (e->step) { // `i++`: the assignment it makes is of the same place
        *(copy->step = NEW(stmt)) = *e->step;
        copy->step->target = copy->lhs;
        copy->step->value = copied_expr(e->step->value);
        if (e->step->property_set) copy->step->property_set = copy->object; // (check_step_value)
    }
    copy->args.items = NULL;
    copy->args.count = copy->args.cap = 0;
    for (int i = 0; i < e->args.count; i++) vec_push(copy->args, copied_expr(e->args.items[i]));
    copy->inits.items = NULL;
    copy->inits.count = copy->inits.cap = 0;
    for (int i = 0; i < e->inits.count; i++) {
        field_init init = e->inits.items[i];
        if (init.value) init.value = copied_expr(init.value);
        vec_push(copy->inits, init);
    }
    return copy;
}

void each_part_of_expr(const expr *e, const each_in *each)
{
    in_parts_of_expr(&(walk){.each = each, .parts = true}, e);
}

void each_part_of_stmt(const stmt *s, const each_in *each)
{
    in_parts_of_stmt(&(walk){.each = each, .parts = true}, s);
}
