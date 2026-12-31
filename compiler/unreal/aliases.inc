// Included by lower.c: one thing by two names. C++'s T& and const T& are what they're made of: what changes that changes
// them, and what is read by one name after a write by the other is the new value. In the match a const T& is a copy, and so is
// what is lent to a T& parameter from a container or another Actor, until the call is done. This finds where the code could
// tell, by the names in it and in what it calls: such a const T& of a local's is made another name of the place, and a call
// that can't have one is refused.

// What looking through a method found, by all of what is watched that it goes by there: a method is reached by many ways, and
// in a project of any size far too many to go through it by each
typedef struct looked {
    struct looked *next;
    const method *m;
    const decl *own;
    uint64_t locals; // Which of its parameters are the thing
    int alias, deep; // Which is the reference: -1 for none
    bool others, lends, changed, turned;
    struct { bool changed, turned, stale, placed; } found;
} looked;

// What is looked for in some code, in the order it runs
typedef struct watch {
    lowering *l;
    method *in;               // Whose code this is, and what called it; NULL for the code that has the reference
    const struct watch *outer;
    names locals;      // What the thing is, or is in, by this code's names for it: a local, or a T& of it
    names fields;      // ...an Actor's field
    const decl *own;   // ...or what this code's method is called on, a USTRUCT: any field of its own
    bool others;       // The field is another Actor's than the one this code runs for: only as Other->Hp
    bool either;       // ...or may be this one's all the same
    str alias;         // The reference's name here,
    names more;        // ...and the names that were made of it: a loop's item, const T& Count = One.Count;
    bool lends;        // It's a T& parameter, which the call may have a copy of
    const decl *place; // ...or the place itself, of this Actor's or this USTRUCT's: what else reads that is to have it too
    names hides;       // This code's own names, which are no field's
    VEC(const stmt *) lambdas; // ...and the lambdas its locals keep
    bool changed;      // The thing is written by a name of its own, so far
    bool turned;       // ...or by the reference
    bool stale;        // What one name wrote is read by the other
    bool placed;       // ...so what called this has to have the place (has_place)
    int deep;
    looked **seen;    // By method, 256 lists: the whole search's
} watch;

static void watch_expr(watch *w, const expr *e);
static void watch_stmt(watch *w, const stmt *s);
static bool never_past(const stmt *s);

// The methods named as `call` has it, that code of the project's has. NULL after the last
static method *next_named(const lowering *l, const expr *call, int *d, int *k)
{
    for (; *d < l->prog.decls.count; ++*d, *k = 0)
        for (const decl *of = l->prog.decls.items[*d]; *k < of->methods.count;) {
            method *const m = of->methods.items[(*k)++];
            if (!m->purr && m->parsed && m->body && str_eq(m->name, call->a->name)) return m;
        }
    return NULL;
}

static bool gives_it(const watch *w, const stmt *s);

typedef bool names_what(const watch *w, const expr *e);

// Whether `m` gives what `call` hands it by a T&, or what it's called on, where that is `what`
static bool hands_back(const watch *w, const method *m, const expr *call, names_what *what)
{
    if (!m->refers || w->deep > 5) return false;
    for (int i = 0; i < call->args.count && i < m->params.count; i++) {
        if (!m->params.items[i].refers || !what(w, call->args.items[i])) continue;
        watch in = {.l = w->l, .deep = w->deep + 1};
        vec_push(in.locals, m->params.items[i].name);
        if (gives_it(&in, m->body)) return true;
    }
    const watch in = {.l = w->l, .own = m->owner, .deep = w->deep + 1};
    return call->a->kind == E_MEMBER && loose(m) && !m->is_static && what(w, call->a->a) && gives_it(&in, m->body);
}

// Whether `e` names what is watched, or something in it
static bool is_of(const watch *w, const expr *e)
{
    while (e) {
        if (e->kind == E_THIS) return w->own != NULL;
        if (e->kind == E_NAME) {
            if (one_of(&w->locals, e->name)) return true;
            if (one_of(&w->hides, e->name)) return false;
        }
        const bool bare = e->kind == E_NAME || (e->kind == E_MEMBER && e->a->kind == E_THIS);
        if (bare) return ((!w->others || w->either) && one_of(&w->fields, e->name)) || (w->own && field_of(w->own, e->name, NULL));
        if (e->kind == E_MEMBER && e->points && one_of(&w->fields, e->name)) return true;
        if (e->kind == E_CALL) { // Best().Count = 3, Items.Last().Count = 3
            int d = 0, k = 0;
            for (const method *m = next_named(w->l, e, &d, &k); m; m = next_named(w->l, e, &d, &k)) {
                watch in = {.l = w->l, .fields = w->fields, .others = w->others && e->a->kind != E_MEMBER, .either = w->either, .deep = w->deep + 1};
                if (m->refers && in.deep < 6 && gives_it(&in, m->body)) return true;
                if (hands_back(w, m, e, is_of)) return true; // Up(Hp) = 3
            }
            e = e->a->kind == E_MEMBER ? e->a->a : NULL;
            continue;
        }
        if (e->kind == E_COND) return is_of(w, e->b) || is_of(w, e->c);
        if (e->kind != E_MEMBER && e->kind != E_INDEX && e->kind != E_PAREN && !(e->kind == E_UNARY && (op(e, "*") || op(e, "&")))) return false;
        e = e->a;
    }
    return false;
}

// Whether a function that gives a T& gives what is watched
static bool gives_it(const watch *w, const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_RETURN && is_of(w, s->e)) return true;
    for (int i = 0; i < s->list.count; i++)
        if (gives_it(w, s->list.items[i])) return true;
    return gives_it(w, s->body) || gives_it(w, s->other);
}

// Unreal's own that give an item of what they're called on, or a pointer at it
static bool gives_item(const str name) { return str_eq_c(name, "Last") || str_eq_c(name, "Top") || str_eq_c(name, "Find") || str_eq_c(name, "FindChecked"); }

static bool names_alias(const watch *w, const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX || e->kind == E_PAREN || (e->kind == E_UNARY && op(e, "*")))) e = e->a;
    if (!e || !w->alias.len) return false;
    if (e->kind == E_COND) return names_alias(w, e->b) || names_alias(w, e->c);
    if (e->kind == E_CALL) { // One.Me(), Items.Last()
        int d = 0, k = 0;
        for (const method *m = next_named(w->l, e, &d, &k); m; m = next_named(w->l, e, &d, &k))
            if (hands_back(w, m, e, names_alias)) return true;
        return e->a->kind == E_MEMBER && gives_item(e->a->name) && names_alias(w, e->a->a);
    }
    return e->kind == E_NAME && (str_eq(e->name, w->alias) || one_of(&w->more, e->name));
}

// What a method that writes `w.place` by its T& parameter reads that by has to be the place too, and not a copy of it made
// for the call: as one that writes it itself has
static void has_place(const watch *w)
{
    for (; w && w->in; w = w->outer) {
        method *const m = w->in;
        if (loose(m) ? !w->own || sets_self(m) : !has(m->needs.reads.items, m->needs.reads.count, w->place) || has(m->needs.sets.items, m->needs.sets.count, w->place)) continue;
        if (!loose(m)) vec_push(m->needs.sets, (decl *)(uintptr_t)w->place);
        else if (m->changed.count) m->changed.items[0] = true;
        else vec_push(m->changed, true);
        w->l->grew = true;
    }
}

// The thing is written, or read, by a name of its own
static void meets(watch *w, const bool writes)
{
    if (writes) w->changed = true;
    if (!w->lends || (!writes && !w->turned)) return;
    w->stale = true;
    if (!w->place) return;
    w->placed = true;
    has_place(w);
}

static void writes(watch *w, const expr *to)
{
    const expr *at = to;
    while (at && (at->kind == E_MEMBER || at->kind == E_INDEX || at->kind == E_PAREN)) at = at->a;
    if (at && at->kind == E_COND) { // Either of the two
        writes(w, at->b);
        writes(w, at->c);
        return;
    }
    if (names_alias(w, to)) w->turned = true;
    else if (is_of(w, to)) meets(w, true);
}

// A call of `m`, whose code has its own names for what is watched
static void watch_method(watch *w, const expr *call, method *m)
{
    if (w->deep > 6) return;
    const expr *const on = call->a->kind == E_MEMBER && call->a->a->kind != E_THIS ? call->a->a : NULL;
    // A method of this Actor's runs for this one, and one called on another may be the one whose field it is
    watch in = {.l = w->l, .in = m, .outer = w, .fields = w->fields, .others = loose(m) || (on ? !w->others : w->others), .either = w->either && !loose(m), .deep = w->deep + 1, .changed = w->changed, .turned = w->turned, .place = w->place};
    if (loose(m) && !m->is_static && (on ? is_of(w, on) : w->own != NULL)) in.own = m->owner;
    int alias = -1;
    uint64_t locals = 0;
    for (int i = 0; i < m->params.count; i++) {
        const param *const p = &m->params.items[i];
        const expr *const e = i < call->args.count ? call->args.items[i] : NULL;
        if (e && p->refers && names_alias(w, e)) {
            alias = i;
            in.alias = p->name;
            in.lends = w->lends && p->changes;
        } else if (e && p->changes && is_of(w, e)) {
            locals |= i < 64 ? (uint64_t)1 << i : 0;
            vec_push(in.locals, p->name);
        } else vec_push(in.hides, p->name);
    }
    if (!in.locals.count && !in.fields.count && !in.own) return;
    if (!in.alias.len) in.lends = w->lends; // What it reads by its own names is what the reference wrote
    if (!w->seen) w->seen = arena_alloc(256 * sizeof *w->seen);
    in.seen = w->seen;
    looked **const list = &w->seen[((uintptr_t)m >> 4) % 256];
    looked *had = m->params.count > 64 ? NULL : *list;
    while (had && !(had->m == m && had->own == in.own && had->locals == locals && had->alias == alias && had->deep == in.deep && had->others == in.others && had->lends == in.lends && had->changed == in.changed
        && had->turned == in.turned)) had = had->next;
    if (!had) {
        had = NEW(looked);
        *had = (looked){.next = *list, .m = m, .own = in.own, .locals = locals, .alias = alias, .deep = in.deep, .others = in.others, .lends = in.lends, .changed = in.changed, .turned = in.turned};
        watch_stmt(&in, m->body);
        had->found.changed = in.changed, had->found.turned = in.turned, had->found.stale = in.stale, had->found.placed = in.placed;
        *list = had; // Once it's known: what it calls is deeper, so none of that is this
    }
    w->changed |= had->found.changed;
    w->turned |= had->found.turned;
    w->stale |= had->found.stale;
    if (!had->found.placed) return;
    w->placed = true;
    has_place(w); // What called it by this way too
}

static void watch_call(watch *w, const expr *e)
{
    for (int i = 0; i < e->args.count; i++) watch_expr(w, e->args.items[i]);
    if (e->a->kind == E_MEMBER) watch_expr(w, e->a->a);
    if (e->a->kind == E_MEMBER && changes_container(e->a->name)) writes(w, e->a->a);
    if (str_eq_c(e->a->name, "Swap") || str_eq_c(e->a->name, "Exchange"))
        for (int i = 0; i < e->args.count; i++) writes(w, e->args.items[i]);
    const int gives = gives_at(e);
    if (gives >= 0 && gives < e->args.count) writes(w, e->args.items[gives]);
    int there;
    const expr *lambda = e->a->kind == E_NAME ? lambda_of(w->l, e->a, &there) : NULL;
    for (int i = 0; e->a->kind == E_NAME && i < w->lambdas.count; i++)
        if (str_eq(w->lambdas.items[i]->name, e->a->name)) lambda = w->lambdas.items[i]->e;
    if (lambda && lambda->code && w->deep < 6) {
        w->deep++;
        watch_stmt(w, lambda->code->body);
        w->deep--;
    }
    int d = 0, k = 0;
    for (method *m = next_named(w->l, e, &d, &k); m; m = next_named(w->l, e, &d, &k)) watch_method(w, e, m);
}

static void watch_expr(watch *w, const expr *e)
{
    if (!e) return;
    switch (e->kind) {
    case E_ASSIGN:
        watch_expr(w, e->b); // C++ works out what's right of the = first
        if (!op(e, "=")) watch_expr(w, e->a);
        else // What it's written in isn't read, and which of them may be: Items[Index]
            for (const expr *to = e->a; to; to = to->a) watch_expr(w, to->b);
        writes(w, e->a);
        return;
    case E_POSTFIX:
        watch_expr(w, e->a);
        writes(w, e->a);
        return;
    case E_UNARY:
        watch_expr(w, e->a);
        if (op(e, "++") || op(e, "--")) writes(w, e->a);
        return;
    case E_CALL:
        watch_call(w, e);
        return;
    case E_COND: {
        watch_expr(w, e->a);
        const bool changed = w->changed, turned = w->turned;
        watch_expr(w, e->b);
        const bool then = w->changed, then_turned = w->turned;
        w->changed = changed;
        w->turned = turned;
        watch_expr(w, e->c);
        w->changed |= then;
        w->turned |= then_turned;
        return;
    }
    default: break;
    }
    if (e->kind == E_NAME && names_alias(w, e)) w->stale |= w->changed;
    else if ((e->kind == E_NAME || e->kind == E_MEMBER || e->kind == E_THIS) && is_of(w, e)) meets(w, false);
    if (e->code) watch_stmt(w, e->code->body);
    watch_expr(w, e->a);
    watch_expr(w, e->b);
    watch_expr(w, e->c);
    for (int i = 0; i < e->args.count; i++) watch_expr(w, e->args.items[i]);
}

static void watch_local(watch *w, const stmt *s)
{
    watch_expr(w, s->e);
    if (s->e && s->e->kind == E_LAMBDA) vec_push(w->lambdas, s);
    // Another T& of it, or a pointer at a value in it
    const bool points = s->e && s->e->kind == E_CALL && s->e->a->kind == E_MEMBER && str_eq_c(s->e->a->name, "Find");
    vec_push(*(((s->refers && !s->constant) || points) && is_of(w, s->e) ? &w->locals : &w->hides), s->name);
    if ((s->refers || points) && names_alias(w, s->e)) vec_push(w->more, s->name);
}

static void watch_stmt(watch *w, const stmt *s)
{
    if (!s) return;
    if (s->kind == S_LOCAL) {
        watch_local(w, s);
        return;
    }
    const int hides = w->hides.count, locals = w->locals.count, lambdas = w->lambdas.count, more = w->more.count;
    if (s->kind == S_EACH) {
        const stmt *const one = s->init;
        watch_expr(w, s->e);
        if (one->refers && names_alias(w, s->e)) {
            vec_push(w->more, one->name);
            if (one->second.len) vec_push(w->more, one->second);
        }
        const bool its = one->refers && !one->constant && is_of(w, s->e);
        vec_push(*(its ? &w->locals : &w->hides), one->name);
        if (one->second.len) vec_push(*(its ? &w->locals : &w->hides), one->second);
    } else watch_stmt(w, s->init);
    if (s->kind == S_IF) {
        watch_expr(w, s->e);
        const bool changed = w->changed, turned = w->turned;
        watch_stmt(w, s->body);
        const bool then = !never_past(s->body) && w->changed, then_turned = !never_past(s->body) && w->turned;
        w->changed = changed;
        w->turned = turned;
        watch_stmt(w, s->other);
        w->changed |= then;
        w->turned |= then_turned;
    } else
        for (int round = s->kind == S_FOR || s->kind == S_EACH || s->kind == S_WHILE || s->kind == S_DO ? 0 : 1; round < 2; round++) { // What a round changes, the next one reads
            if (s->kind != S_EACH) watch_expr(w, s->e);
            else if (names_alias(w, s->e)) w->stale |= w->changed; // Its next item
            for (int i = 0; i < s->list.count; i++) watch_stmt(w, s->list.items[i]);
            watch_stmt(w, s->body);
            watch_expr(w, s->step);
        }
    if (s->kind == S_CASE || s->kind == S_DEFAULT) return; // Its names are the switch's
    w->hides.count = hides;
    w->locals.count = locals;
    w->lambdas.count = lambdas;
    w->more.count = more;
}

// The first name of `path`: Items, of Items[0].Count
static str first_name(const char *path)
{
    return (str){path, (int)strcspn(path, ".[( ")};
}

static bool overlap(value a, const expr *a_from, value b, const expr *b_from);

// What `v`, which the code writes as `from`, is in, by its names here
static void add_roots(watch *w, const value v, const expr *from)
{
    while (from && from->kind == E_PAREN) from = from->a;
    if (from && from->kind == E_COND) { // Either of the two
        add_roots(w, looked_at(w->l, from->b, NULL), from->b);
        add_roots(w, looked_at(w->l, from->c, NULL), from->c);
        return;
    }
    const bool on_this = v.local && str_eq(v.local->name, this_name);
    if (v.entity || v.of || on_this) {
        const char *const at = v.entity ? v.path : strchr(v.s, '.');
        if (at) vec_push(w->fields, first_name(at + !v.entity));
        else w->own = w->l->within;
        w->others = v.entity != NULL;
    } else if (v.local) vec_push(w->locals, v.local->name);
    while (from && (from->kind == E_MEMBER || from->kind == E_INDEX || from->kind == E_PAREN)) from = from->a;
    const local *const it = from && from->kind == E_NAME ? find_local(w->l, from->name) : NULL;
    if (!it || !it->is) return;
    vec_push(w->locals, it->name); // FItem& Best = Items[0];, of whose Count this is
    if (it->among) add_roots(w, *it->among, NULL); // ...or an item of a loop's
    else if (it->is->entry) add_roots(w, it->is->entry->map, NULL);
}

// ...and the names that were given it before
static void add_names(watch *w, const value v)
{
    for (int i = 0; i < w->l->locals.count; i++) {
        const local *const it = &w->l->locals.items[i];
        if (it->is && !it->hidden && it->is->place && overlap(v, NULL, *it->is, NULL)) vec_push(w->locals, it->name);
    }
}

static void add_given(watch *w, const stmt *s, int deep);

// Whether a method that `call` may be of takes its argument `i` by a T&, which what it gives can be
static bool takes_place(const lowering *l, const expr *call, const int i)
{
    int d = 0, k = 0;
    for (const method *m = next_named(l, call, &d, &k); m; m = next_named(l, call, &d, &k))
        if (i < m->params.count && m->params.items[i].refers) return true;
    return false;
}

static const expr *part_named(const expr *e)
{
    while (e && (e->kind == E_MEMBER || e->kind == E_INDEX || e->kind == E_PAREN || (e->kind == E_UNARY && op(e, "*"))) && !(e->kind == E_MEMBER && (e->points || e->a->kind == E_THIS))) e = e->a;
    return e;
}

// The fields that `e`, which a function gives, is of: either side of a ?:, and what the functions it calls give
static void add_fields(watch *w, const expr *e, const int deep)
{
    e = part_named(e);
    if (!e) return;
    if (e->kind == E_NAME || e->kind == E_MEMBER) vec_push(w->fields, e->name);
    if (e->kind == E_COND) {
        add_fields(w, e->b, deep);
        add_fields(w, e->c, deep);
    }
    if (e->kind != E_CALL || deep > 6) return;
    int d = 0, k = 0;
    for (const method *m = next_named(w->l, e, &d, &k); m; m = next_named(w->l, e, &d, &k))
        if (m->refers) add_given(w, m->body, deep + 1);
    for (int i = 0; i < e->args.count; i++)
        if (takes_place(w->l, e, i)) add_fields(w, e->args.items[i], deep);
    if (e->a->kind == E_MEMBER) add_fields(w, e->a->a, deep); // Items.Last()
}

// What a function that gives a copy of a T& has it of
static void add_given(watch *w, const stmt *s, const int deep)
{
    if (!s) return;
    if (s->kind == S_RETURN) add_fields(w, s->e, deep);
    for (int i = 0; i < s->list.count; i++) add_given(w, s->list.items[i], deep);
    add_given(w, s->body, deep);
    add_given(w, s->other, deep);
}

// What the calls that `from` is of give, by this code's names for what they're handed
static void add_called(watch *w, const expr *from)
{
    from = part_named(from);
    if (from && from->kind == E_COND) {
        add_called(w, from->b);
        add_called(w, from->c);
    }
    if (!from || from->kind != E_CALL) return;
    int d = 0, k = 0;
    for (const method *m = next_named(w->l, from, &d, &k); m; m = next_named(w->l, from, &d, &k)) {
        if (!m->refers) continue;
        add_given(w, m->body, 1);
        w->others = false; // (Its fields are of whichever it's called on)
    }
    for (int i = -1; i < from->args.count; i++) {
        const expr *const of = i >= 0 ? from->args.items[i] : from->a->kind == E_MEMBER ? from->a->a : NULL; // Best().Me()
        if (!of || (i >= 0 && !takes_place(w->l, from, i))) continue;
        const value v = looked_at(w->l, of, NULL);
        if (v.type->kind != K_OBJECT) add_roots(w, v, of);
        add_called(w, of);
        w->others = false;
    }
}

static bool any_roots(const watch *w) { return w->locals.count || w->fields.count || w->own; }

// Whether the code can tell `name`, a const T& of `v`, from a copy: it's read in the rest of its block after `v` changes
static bool told_apart(lowering *l, const value v, const expr *from, const stmt *s, const str name)
{
    watch w = {.l = l, .alias = name};
    add_roots(&w, v, from);
    add_names(&w, v);
    add_called(&w, from);
    w.others = false;
    w.either = true; // (Other can be this one)
    if (!any_roots(&w)) return false;
    for (int i = 0; i < w.fields.count; i++) // A local that hides the field
        if (find_local(l, w.fields.items[i])) vec_push(w.hides, w.fields.items[i]);
    if (s->kind == S_EACH) { // Each round has its own
        watch_stmt(&w, s->body);
        return w.stale;
    }
    const int count = l->block ? l->block->list.count : 0;
    int at = 0;
    while (at < count && l->block->list.items[at] != s) at++;
    for (at = at == count ? 0 : at + 1; at < count; at++) watch_stmt(&w, l->block->list.items[at]);
    return w.stale;
}

static bool same_written(const expr *a, const expr *b)
{
    if (!a || !b) return a == b;
    if (a->kind != b->kind || !str_eq(a->name, b->name) || !str_eq(a->scope, b->scope) || a->args.count != b->args.count || a->code || b->code) return false;
    for (int i = 0; i < a->args.count; i++)
        if (!same_written(a->args.items[i], b->args.items[i])) return false;
    return same_written(a->a, b->a) && same_written(a->b, b->b) && same_written(a->c, b->c);
}

// Whether two values are one place, or one is in the other: Items[0] and Items[0].Count. Two items of one array by names that
// may say the same number are taken for two
static bool overlap(const value a, const expr *a_from, const value b, const expr *b_from)
{
    if (a_from && b_from && same_written(a_from, b_from)) return true;
    if (!a.entity != !b.entity || (a.entity && strcmp(a.entity, b.entity) != 0)) return false;
    const char *const x = a.entity ? a.path : a.s, *const y = b.entity ? b.path : b.s;
    const size_t n = strlen(x) < strlen(y) ? strlen(x) : strlen(y);
    return (a.of || a.local) && (b.of || b.local) && strncmp(x, y, n) == 0 && (!x[n] || strchr(".[", x[n])) && (!y[n] || strchr(".[", y[n]));
}

// A lambda's const T& handed what isn't a name, which its lines have a copy of. False once an error says they can tell
static bool may_bind(lowering *l, const method *code, const value *given, const expr *call)
{
    for (int i = 0; i < code->params.count && i < call->args.count; i++) {
        const param *const p = &code->params.items[i];
        if (!p->refers || p->changes || (given[i].simple && !given[i].gave)) continue;
        watch w = {.l = l, .alias = p->name};
        add_roots(&w, given[i], call->args.items[i]);
        add_called(&w, call->args.items[i]);
        add_names(&w, given[i]);
        if (!any_roots(&w)) continue;
        for (int k = 0; k < code->params.count; k++) vec_push(w.hides, code->params.items[k].name);
        watch_stmt(&w, code->body);
        if (!w.stale) continue;
        SAY(l, call->args.items[i]->at, "PUE0005: this lambda changes this while it reads it as " STR_FMT ", which is a copy in the match and stays as it was", STR_ARG(p->name));
        NOTE(l, "take it by value, which is that copy in C++ too, or read the place itself after it changes");
        return false;
    }
    return true;
}

// A call of `m`, or of what a class of its own has of it, whose code can tell a copy of what it's handed from the place. False
// once an error says so. `on`: what it's called on, NULL for this
static bool may_alias(lowering *l, method *m, const value *on, const expr *on_from, const value *given, const expr *const *from, const int count)
{
    if (!cpp_body(&l->prog, m)) return true;
    cpp_parse_body(&l->prog, m);
    for (int i = 0; i < count; i++) {
        const param *const p = &m->params.items[i];
        if (!p->refers || !same(given[i].type, p->type)) continue;
        watch of = {.l = l};
        add_roots(&of, given[i], from[i]);
        if (!p->changes) add_called(&of, from[i]);
        if (!any_roots(&of)) continue;
        bool runs_there = on && given[i].entity && on->s && strcmp(on->s, given[i].entity) == 0; // Other->Heal(Other->Hp)
        for (const expr *e = on ? from[i] : NULL; e && !runs_there; e = e->a) runs_there = same_written(e, on_from);
        watch w = {.l = l, .in = m, .fields = of.fields, .alias = p->name, .lends = p->changes, .others = loose(m) || ((on || given[i].entity) && !runs_there)};
        if (loose(m) && on && overlap(*on, on_from, given[i], from[i])) w.own = m->owner;
        bool twice = false;
        for (int k = 0; k < count; k++) {
            if (k == i) continue;
            const bool too = m->params.items[k].changes && overlap(given[i], from[i], given[k], from[k]);
            vec_push(*(too ? &w.locals : &w.hides), m->params.items[k].name);
            twice |= too;
        }
        const bool there = p->changes && !given[i].entity && !given[i].in; // It has the place itself
        if (there) w.place = given[i].of ? given[i].of : w.own;
        watch_stmt(&w, m->body);
        if (!w.stale || there) continue;
        const char *const name = str_to_cstr(p->name);
        if (p->changes) {
            SAY(l, from[i]->at, "PUE0005: %s changes %s, and has this by another name too: in the match %s is a copy of an item, or of another Actor's field, until the call is done", said_function(m), name, name);
            NOTE(l, "%s", twice ? "hand it two that are apart" : text("hand it a local and write that back after the call, or have " STR_FMT " write the place itself", STR_ARG(m->name)));
        } else {
            SAY(l, from[i]->at, "PUE0005: %s changes this while it reads it as %s, which is a copy in the match and stays as it was", said_function(m), name);
            NOTE(l, "take it by value, " STR_FMT " %s, which is that copy in C++ too, or have %s read the place itself after it changes it", STR_ARG(said_name(p->type)), name, said_function(m));
        }
        return false;
    }
    return true;
}
