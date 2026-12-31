// The match's objects as another program has them: see plain.h.
#include "plain.h"

#include "types.h"

type plain_type(const type t)
{
    if (!t.decl) return t;
    if (t.decl->is_box) return plain_type(t.decl->fields.items[0].type);
    if (t.decl->is_object) return plain_type((type){TY_STRUCT, t.decl->value_of, t.of});
    return t.decl->plain ? (type){t.kind, t.decl->plain, t.of} : t;
}

typedef struct making {
    const decl *d;
    const struct making *outer;
} making;

static bool make(program *prog, decl *d, const making *outer);

// Whether a value of `t` can be said whole: false where it holds something of what's being made, which is said
static bool make_type(program *prog, const type t, const making *outer)
{
    if (!t.decl) return true;
    if (t.decl->is_box) return make_type(prog, t.decl->fields.items[0].type, outer);
    switch (t.kind) {
    case TY_STRUCT: return t.decl->is_shared && !t.decl->is_object ? true : make(prog, t.decl->is_object ? t.decl->value_of : t.decl, outer);
    case TY_LIST: case TY_MAP: case TY_SET: case TY_ARRAY: return make(prog, t.decl, outer);
    default: return true;
    }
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

// Whether an engine is given them (plain_settle)
static bool for_engine;

static bool make(program *prog, decl *d, const making *outer)
{
    if (d->plain_made) return true;
    if (d->placement_of) { // The same component's, on this machine alone
        if (!make(prog, d->placement_of, outer)) return false;
        d->plain = d->placement_of->plain;
        return d->plain_made = true;
    }
    for (const making *m = outer; m; m = m->outer) if (m->d == d) return false;
    const making here = {d, outer};
    const bool written = d->kind != DECL_LIST && d->kind != DECL_MAP && d->kind != DECL_ARRAY && !d->optional_of;
    bool other = false;
    for (int i = 0; i < d->fields.count; i++) {
        field *f = &d->fields.items[i];
        if (!make_type(prog, f->type, &here)) {
            if (!written) return false; // The field it's in says so
            f->plain_left = other = true;
            if (!for_engine) continue; // An inspector shows the rest
            diag_error_rule(f->at, "'" STR_FMT "' can come to hold the object it's in, and the engine can't be given one of those yet", STR_ARG(f->name));
            diag_note("keep the entity it means, or its index in a list of the component's");
            continue;
        }
        other |= plain_differs(f->type);
    }
    d->plain_made = true;
    if (!other) return true;
    decl *const p = NEW(decl);
    *p = *d;
    p->plain_of = d;
    p->gen_name = NULL;
    p->laid_size = 0;
    p->fields.items = NULL;
    p->fields.count = p->fields.cap = 0;
    for (int i = 0; i < d->fields.count; i++) {
        field f = d->fields.items[i];
        if (f.plain_left) continue;
        f.type = plain_type(f.type);
        vec_push(p->fields, f);
    }
    d->plain = d->kind == DECL_LIST || d->kind == DECL_MAP || d->kind == DECL_ARRAY ? found(prog, p) : NULL;
    if (d->plain) return true;
    d->plain = p;
    vec_push(prog->plains, p);
    return true;
}

void plain_settle(program *prog, const bool engine)
{
    for_engine = engine;
    for (int i = 0; i < prog->components.count; i++) make(prog, prog->components.items[i], NULL);
    for (int i = 0; i < prog->local_parts.count; i++) make(prog, prog->local_parts.items[i], NULL);
    for (int i = 0; i < prog->singletons.count; i++) make(prog, prog->singletons.items[i], NULL);
    for (int i = 0; i < prog->events.count; i++) make(prog, prog->events.items[i], NULL);
    for (int i = 0; i < prog->structs.count; i++) if (!prog->structs.items[i]->is_shared) make(prog, prog->structs.items[i], NULL);
}
