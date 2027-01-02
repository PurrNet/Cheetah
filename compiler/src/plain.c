// The match's objects as another program has them: see plain.h.
#include "plain.h"

#include "types.h"

// The struct of the objects that a place of type `t` has one of, or none
static decl *one_of(const type t)
{
    if (t.kind != TY_STRUCT || !t.decl) return NULL;
    const decl *const d = t.decl->optional_of ? t.decl->fields.items[0].type.decl : t.decl;
    return d && d->is_object && !d->is_box ? d->value_of : NULL;
}

const decl *plain_one(const type t)
{
    const decl *const d = one_of(t);
    return d ? d->plain_one : NULL;
}

type plain_type(const type t)
{
    if (!t.decl) return t;
    const decl *const one = plain_one(t);
    if (one) return (type){TY_LIST, (decl *)(uintptr_t)one, t.of};
    if (t.decl->is_box) return plain_type(t.decl->fields.items[0].type);
    if (t.decl->is_object) return plain_type((type){TY_STRUCT, t.decl->value_of, t.of});
    return t.decl->plain ? (type){t.kind, t.decl->plain, t.of} : t;
}

// Whether an engine is given them, and whether it's given an object that holds itself through a list or a map (plain_settle)
static bool for_engine, in_lists;
static VEC(decl *) met; // What's looked at, each after what it has in it

typedef struct looking {
    const decl *d;
    const struct looking *outer;
} looking;

static bool look(decl *d, const looking *outer);

// The type a value of `t` is one of in the match: an object's class, and what a list that's an object is of
static decl *held_decl(const type t)
{
    if (!t.decl) return NULL;
    if (t.decl->is_box) return held_decl(t.decl->fields.items[0].type);
    switch (t.kind) {
    case TY_STRUCT: return plain_one(t) ? one_of(t) : t.decl->is_object ? t.decl->value_of : t.decl->is_shared ? NULL : t.decl;
    case TY_LIST: case TY_MAP: case TY_SET: case TY_ARRAY: return t.decl;
    default: return NULL;
    }
}

static bool is_list(const decl *d) { return d->kind == DECL_LIST || d->kind == DECL_MAP; }
static bool is_listed(const decl *d) { return is_list(d) || d->kind == DECL_ARRAY; }

// Whether a value of `t` can be said whole: false where it has something of what's being looked at in it, which is said. What a
// list holds, and an object that's given as one, is beside it, so where that may be what it's in, it's looked at for itself
static bool look_type(const type t, const looking *outer)
{
    decl *const d = held_decl(t);
    if (!d || d->plain_made) return true;
    if (!d->plain_one && (!in_lists || !is_list(d))) return look(d, outer);
    d->plain_made = true;
    for (int i = 0; i < d->fields.count; i++) {
        decl *const held = held_decl(d->fields.items[i].type);
        bool being = false;
        for (const looking *l = outer; l && !being; l = l->outer) being = l->d == held;
        if (!being) look_type(d->fields.items[i].type, NULL);
    }
    vec_push(met, d);
    return true;
}

static bool look(decl *d, const looking *outer)
{
    if (d->plain_made) return true;
    if (d->placement_of) { // The same component's, on this machine alone
        if (!look(d->placement_of, outer)) return false;
        vec_push(met, d);
        return d->plain_made = true;
    }
    for (const looking *l = outer; l; l = l->outer) if (l->d == d) return false;
    const looking here = {d, outer};
    const bool written = !is_listed(d) && !d->optional_of;
    for (int i = 0; i < d->fields.count; i++) {
        field *f = &d->fields.items[i];
        if (look_type(f->type, &here)) continue;
        if (!written) return false; // The field it's in says so
        f->plain_left = true;
        if (!for_engine) continue; // An inspector shows the rest
        diag_error_rule(f->at, "'" STR_FMT "' can hold the object it's in, which the engine can't be given", STR_ARG(f->name));
        diag_note("keep the entity or its index");
    }
    if (!d->plain_made) vec_push(met, d); // (Else a list of it came to it again, and looked at it whole)
    return d->plain_made = true;
}

// Whether another program has `d` otherwise than the match: as far as is found out yet
static bool is_other(const decl *d)
{
    if (d->placement_of) return d->placement_of->plain_other;
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (f->plain_left || (f->type.decl && f->type.decl->is_object) || plain_one(f->type)) return true;
        const decl *const held = held_decl(f->type);
        if (held && held->plain_other) return true;
    }
    return false;
}

// Whether a value of `d` can come to have one of `of` in it, `beside` in a list or a map too
static bool can_hold(const decl *d, const decl *of, const bool beside, type_walk *been)
{
    for (int i = 0; i < d->fields.count; i++) {
        const decl *const held = d->fields.items[i].plain_left ? NULL : held_decl(d->fields.items[i].type);
        if (!held || (!beside && is_list(held))) continue;
        if (held == of) return true;
        if (type_walk_new(been, held) && can_hold(held, of, beside, been)) return true;
    }
    return false;
}

// What is given as a list of none or one: each object whose own fields come to another of its kind
static void find_ones(const program *prog)
{
    for (int i = 0, n = 0; i < prog->shared_structs.count; i++) {
        decl *const d = one_of((type){TY_STRUCT, prog->shared_structs.items[i]});
        type_walk been = {0};
        if (!d || d->plain_one || !can_hold(d, d, false, &been)) continue;
        decl *const one = NEW(decl);
        one->kind = DECL_LIST;
        one->builtin = true;
        one->name = d->name;
        one->array_length = 1;
        one->index = prog->lists.count + n++;
        const field item = {.name = str_from("item"), .type = {TY_STRUCT, d}};
        vec_push(one->fields, item);
        d->plain_one = one;
    }
}

// Whether `d` has what goes round in it, `one`: an object that's given as a list of none or one
static bool has_such(const decl *d, const bool one)
{
    if (d->plain_one || (!one && d->holds_itself)) return true;
    for (int i = 0; i < d->fields.count; i++) {
        const decl *const held = d->fields.items[i].plain_left ? NULL : held_decl(d->fields.items[i].type);
        if (held && (one ? held->has_one : held->has_itself)) return true;
    }
    return false;
}

static bool held_same(const decl *a, const decl *b)
{
    if (a->kind != b->kind || a->array_length != b->array_length || a->fields.count != b->fields.count) return false;
    for (int i = 0; i < a->fields.count; i++) {
        if (a->fields.items[i].type.kind != b->fields.items[i].type.kind || a->fields.items[i].type.decl != b->fields.items[i].type.decl) return false;
    }
    return true;
}

// The list, map or array type `p` is one more of, or NULL: the game's own, or one made here
static decl *found(const program *prog, const decl *p)
{
    const int own = p->kind == DECL_LIST ? prog->lists.count : p->kind == DECL_MAP ? prog->maps.count : prog->arrays.count;
    decl *const *all = p->kind == DECL_LIST ? prog->lists.items : p->kind == DECL_MAP ? prog->maps.items : prog->arrays.items;
    for (int i = 0; i < own; i++) if (all[i]->is_set == p->is_set && held_same(all[i], p)) return all[i];
    for (int i = 0; i < prog->plains.count; i++) if (held_same(prog->plains.items[i], p)) return prog->plains.items[i];
    return NULL;
}

static void make(program *prog, decl *d)
{
    if (!d->plain_other || d->plain) return;
    if (d->placement_of) {
        make(prog, d->placement_of);
        d->plain = d->placement_of->plain;
        return;
    }
    decl *const p = NEW(decl);
    *p = *d;
    p->plain_of = d;
    p->plain_made = false; // (Not in its place yet)
    p->gen_name = NULL;
    p->laid_size = 0;
    p->fields.items = NULL;
    p->fields.count = p->fields.cap = 0;
    if (!is_listed(d)) d->plain = p; // What its fields hold may be it
    if (d->plain_one) d->plain_one->fields.items[0].type.decl = p;
    for (int i = 0; i < d->fields.count; i++) {
        field f = d->fields.items[i];
        if (f.plain_left) continue;
        decl *const held = held_decl(f.type);
        if (held) make(prog, held);
        f.type = plain_type(f.type);
        vec_push(p->fields, f);
    }
    if (is_listed(d)) {
        if (d->plain) return; // Made for what it holds
        d->plain = found(prog, p);
        if (d->plain) return;
        d->plain = p;
    }
    vec_push(prog->plains, p);
}

// Each after those its values have in them
static void place(program *prog, decl *p)
{
    if (!p->plain_of || p->plain_made) return;
    p->plain_made = true;
    for (int i = 0; i < p->fields.count; i++) {
        const type t = p->fields.items[i].type;
        if (!is_list(p) && t.decl && (t.kind == TY_STRUCT || t.kind == TY_ARRAY)) place(prog, t.decl);
    }
    vec_push(prog->plains, p);
}

void plain_settle(program *prog, const bool engine, const bool lists)
{
    for_engine = engine;
    in_lists = lists;
    memset(&met, 0, sizeof met); // Its room was the arena's of the program before
    if (lists) find_ones(prog);
    for (int i = 0; i < prog->components.count; i++) look(prog->components.items[i], NULL);
    for (int i = 0; i < prog->local_parts.count; i++) look(prog->local_parts.items[i], NULL);
    for (int i = 0; i < prog->singletons.count; i++) look(prog->singletons.items[i], NULL);
    for (int i = 0; i < prog->events.count; i++) look(prog->events.items[i], NULL);
    for (int i = 0; i < prog->structs.count; i++) if (!prog->structs.items[i]->is_shared) look(prog->structs.items[i], NULL);
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < met.count; i++) if (!met.items[i]->plain_other && is_other(met.items[i])) more = met.items[i]->plain_other = true;
    }
    for (int i = 0; lists && i < met.count; i++) {
        type_walk been = {0};
        if (is_list(met.items[i]) && met.items[i]->plain_other) met.items[i]->holds_itself = can_hold(met.items[i], met.items[i], true, &been);
    }
    for (bool more = lists; more;) {
        more = false;
        for (int i = 0; i < met.count; i++) {
            decl *const d = met.items[i];
            if (!d->has_itself && has_such(d, false)) more = d->has_itself = true;
            if (!d->has_one && has_such(d, true)) more = d->has_one = true;
        }
    }
    for (int i = 0; i < met.count; i++) make(prog, met.items[i]);
    decl *const *const made = prog->plains.items;
    const int count = prog->plains.count;
    memset(&prog->plains, 0, sizeof prog->plains);
    for (int i = 0; i < count; i++) place(prog, made[i]);
}
