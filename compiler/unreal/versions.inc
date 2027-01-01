// Which method runs for which class. Included by lower.c, above call_reached.
//
// Every class is known here. What an Actor's method calls on itself is its class's own, so a method whose calls aren't the
// same for a class under it is written once more for that one: AUnit_Work_AElite, and a system for each. What's called on
// another Actor is a function that picks by its class, AUnit_Hurt_any, which purrc writes the tests of.
// A call says whose the method is and nothing of what it needs.

// The method being written calls `to`
static void calls(lowering *l, method *to, const bool here, const bool by_class)
{
    if (!l->m) return;
    if (to->returns && waits(to)) acts(l, text("starts " STR_FMT ", which waits", STR_ARG(to->name)));
    for (int i = 0; i < l->m->calls.count; i++) {
        const call_made had = l->m->calls.items[i];
        if (had.to == to && had.here == here && had.by_class == by_class) return;
    }
    vec_push(l->m->calls, ((call_made){to, here, by_class, l->reading.line ? l->reading : l->statement ? l->statement->at : l->m->at}));
    gains(l);
}

// `m` as an Actor of `d` has it: the nearest that stands in for it, going up from there
static method *stands_in(method *m, const decl *d)
{
    for (; d && d != m->owner && m->is_virtual; d = d->parent)
        for (int k = 0; k < d->methods.count; k++) {
            method *const own = d->methods.items[k];
            const method *from = own;
            while (from && from != m) from = from->over;
            if (m->owner->face ? !own->hidden && cpp_same(own, m) : from != NULL) return own;
        }
    return m;
}

static unsigned looks; // How many looks through the calls there were (method.seen)

static bool alike(method *m, const decl *a, const decl *b)
{
    if (m->seen == looks) return true;
    m->seen = looks;
    for (int i = 0; i < m->calls.count; i++) {
        const call_made c = m->calls.items[i];
        if (!c.here || !is_a(a, c.to->owner)) continue; // A part's is picked by the part (own_call)
        method *const its = c.by_class ? stands_in(c.to, a) : c.to;
        if ((c.by_class && its != stands_in(c.to, b)) || !alike(its, a, b)) return false;
    }
    return true;
}

// The class whose version of `m` an Actor of `d` runs: the first, from the method's own down, for which it runs all that it
// does for `d`
static const decl *version_of(method *m, const decl *d)
{
    const decl *at = m->owner;
    if (m->is_static || !d || d == m->owner || !is_a(d, m->owner)) return at;
    at = d;
    for (const decl *up = d; up && up != m->owner; up = up->parent) {
        looks++;
        if (up->parent && alike(m, up->parent, d)) at = up->parent;
    }
    return at;
}

static char *version_name(const method *m, const decl *of)
{
    const char *own = text("%s%s", purr_name(m), m->mark ? "_Each" : "");
    return of == m->owner ? (char *)(uintptr_t)own : text("%s_" STR_FMT, own, STR_ARG(of->name));
}

// The name of the function that is `m` for an Actor of `d`, which is written from here on
static char *version(lowering *l, method *m, const decl *d)
{
    const decl *const of = version_of(m, d);
    if (!m->reached || (m->mark && !m->called)) l->grew = true;
    m->reached = true;
    m->called |= m->mark != M_NONE;
    if (!has((decl *const *)m->wanted.items, m->wanted.count, of)) vec_push(m->wanted, of);
    if (!has((decl *const *)m->versions.items, m->versions.count, of)) {
        vec_push(m->versions, of);
        l->grew = true;
    }
    return version_name(m, of);
}

// Between two passes: the versions nothing calls after all, since more is known of what the methods call, aren't written
static void settle_versions(lowering *l, method *m, const bool ends)
{
    if (ends && m->wanted.count != m->versions.count) {
        m->versions.count = 0;
        for (int i = 0; i < m->wanted.count; i++) vec_push(m->versions, m->wanted.items[i]);
        l->grew = true;
    }
    m->wanted.count = 0;
    m->any = NULL;
}

static void settle_all_versions(lowering *l, const bool ends)
{
    for (int i = 0; i < l->prog.decls.count; i++)
        for (int k = 0; k < l->prog.decls.items[i]->methods.count; k++) settle_versions(l, l->prog.decls.items[i]->methods.items[k], ends);
    for (int i = 0; i < l->machines.count; i++) settle_versions(l, &l->machines.items[i]->run, ends);
}

enum { N_SETS = 1 << 29, N_READS = 1 << 30 }; // Of `does`: it changes a class's fields, or reads them or goes through a class

static unsigned does_too(const lowering *l, method *m)
{
    if (m->seen == looks) return 0;
    m->seen = looks;
    unsigned all = m->needs.bits | (m->needs.sets.count ? N_SETS : 0) | (m->needs.reads.count || m->needs.queries.count ? N_READS : 0);
    for (int i = 0; i < m->calls.count; i++) {
        all |= does_too(l, m->calls.items[i].to);
        const methods over = m->calls.items[i].by_class ? overriders(l, m->calls.items[i].to, m->calls.items[i].to->owner) : (methods){0};
        for (int k = 0; k < over.count; k++) all |= does_too(l, over.items[k]);
    }
    return all;
}

// What a method reaches, itself and by all it calls: the N_ of each
static unsigned does(const lowering *l, const method *m)
{
    looks++;
    return does_too(l, (method *)(uintptr_t)m);
}

static bool changes_match(const unsigned done) { return done & (N_SETS | N_PLACE_SET | N_BODY_SET | N_ANIMATOR_SET | N_WORLD_SET | N_JUMP); }

// Whether `m` is given its Actor's body whatever class it's of: by a line of its own, or one of what it calls by name
static bool has_body_too(method *m)
{
    if (m->needs.bits & N_BODY) return true;
    if (m->seen == looks) return false;
    m->seen = looks;
    for (int i = 0; i < m->calls.count; i++)
        if (m->calls.items[i].here && !m->calls.items[i].by_class && has_body_too(m->calls.items[i].to)) return true;
    return false;
}

static bool has_body(method *m)
{
    looks++;
    return has_body_too(m);
}

// ---------------------------------------------------------------------------
// The systems, handlers and commands of a marked method

// One of them: for the Actors of `of`, but those of the classes of `without`, which have another
typedef struct run_for {
    const decl *of;
    VEC(const decl *) without;
} run_for;

typedef VEC(run_for) runs_for;

static bool overridden_in(const method *m, const decl *d) { return stands_in((method *)(uintptr_t)m, d)->owner == d; }

// Whether an Actor of `d` would run a method with no body: there's none of it then
static bool unfinished(const lowering *l, method *m, const decl *d)
{
    if (!m->from && !m->tree && !m->times && !m->ends && !view_call_of(m)) return m->pure && !gives_none(l, m);
    if (m->seen == looks) return false;
    m->seen = looks;
    for (int i = 0; i < m->calls.count; i++) {
        const call_made c = m->calls.items[i];
        if (c.here && is_a(d, c.to->owner) && unfinished(l, c.by_class ? stands_in(c.to, d) : c.to, d)) return true;
    }
    return false;
}

static void leaves_out(run_for *one, const method *m, const decl *of, const runs_for *all)
{
    for (int i = 0; i < of->under.count; i++) {
        const decl *d = of->under.items[i];
        bool other = overridden_in(m, d);
        for (int k = 0; k < all->count; k++) other |= all->items[k].of == d;
        if (other) vec_push(one->without, d);
        else leaves_out(one, m, d, all);
    }
}

static void find_runs(runs_for *all, method *m, const decl *d)
{
    looks++;
    if (d == m->owner || !alike(m, d->parent, d)) vec_push(*all, ((run_for){.of = d}));
    for (int i = 0; i < d->under.count; i++)
        if (!overridden_in(m, d->under.items[i])) find_runs(all, m, d->under.items[i]);
}

// Its own class's, then one for each class under that whose Actors don't run the same
static runs_for runs_of(const lowering *l, const method *marked)
{
    method *const m = (method *)(uintptr_t)marked;
    runs_for all = {0}, some = {0};
    find_runs(&all, m, m->owner);
    for (int i = 0; i < all.count; i++) leaves_out(&all.items[i], m, all.items[i].of, &all);
    for (int i = 0; all.count > 1 && i < all.count; i++) {
        looks++;
        if (!unfinished(l, m, all.items[i].of)) vec_push(some, all.items[i]);
    }
    return some.count ? some : all;
}

// AUnit_Work, and AElite_Work for the one AElite runs
static char *run_name(const method *m, const decl *of) { return text(STR_FMT "_" STR_FMT, STR_ARG(of->name), STR_ARG(m->name)); }

static void put_run_names(const lowering *l, sb *out, const method *m)
{
    const runs_for all = runs_of(l, m);
    for (int i = 0; i < all.count; i++) sb_printf(out, "%s%s", out->len ? ", " : "", run_name(m, all.items[i].of));
}

// ---------------------------------------------------------------------------
// Calls

// What an Actor of a class, and of those under it that have no other, runs of a method
typedef struct any_case {
    const decl *of;
    method *runs; // NULL for a class that has nothing for it
    const decl *version;
} any_case;

// A method called of an Actor known as a `seen`, which runs its own class's
typedef struct any_method {
    method *m;
    const decl *seen;
    VEC(any_case) cases;   // The deepest class first, and the last is every other's
    const char *name;       // Its function's, NULL where there's one case: that one is called itself
    struct any_method *next; // The one before of the same method, for another class
    const struct any_method *as;  // Another with the same cases, whose function is this one's too
    bool used;
} any_method;

static any_case case_of(const lowering *l, method *m, const decl *d)
{
    method *const its = stands_in(m, d);
    if (!its->from && !view_call_of(its) && (its->owner->face || gives_none(l, its))) return (any_case){.of = d};
    return (any_case){d, its, version_of(its, d)};
}

static void find_cases(const lowering *l, any_method *p, const decl *d, const bool all)
{
    const any_case one = case_of(l, p->m, d);
    looks++;
    const bool none = one.runs && !view_call_of(one.runs) && (all ? !one.runs->from : unfinished(l, one.runs, d)); // No Actor is of it: one under it is
    const decl *const up = d->parent && is_a(d->parent, p->seen) && is_a(d->parent, p->m->owner) ? d->parent : NULL;
    const any_case above = up ? case_of(l, p->m, up) : (any_case){0};
    if (none || (up && above.runs == one.runs && above.version == one.version)) return;
    vec_push(p->cases, one);
    for (int k = p->cases.count - 1; k > 0 && depth_of(p->cases.items[k].of) > depth_of(p->cases.items[k - 1].of); k--) {
        const any_case deeper = p->cases.items[k];
        p->cases.items[k] = p->cases.items[k - 1];
        p->cases.items[k - 1] = deeper;
    }
}

static bool same_cases(const any_method *a, const any_method *b)
{
    if (a->cases.count != b->cases.count) return false;
    for (int i = 0; i < a->cases.count; i++) {
        const any_case *x = &a->cases.items[i], *y = &b->cases.items[i];
        if (x->of != y->of || x->runs != y->runs || x->version != y->version) return false;
    }
    return true;
}

static void find_cases_under(const lowering *l, any_method *p, const decl *d, const bool all)
{
    if (d->simulated) find_cases(l, p, d, all);
    for (int i = 0; i < d->under.count; i++) find_cases_under(l, p, d->under.items[i], all);
}

static any_method *any_for(lowering *l, method *m, const decl *seen)
{
    for (any_method *had = m->any; had; had = had->next)
        if (had->seen == seen) return had;
    any_method *const p = NEW(any_method);
    *p = (any_method){.m = m, .seen = seen, .next = m->any};
    m->any = p;
    vec_push(l->any_methods, p);
    for (int all = 0; !p->cases.count && all < 2; all++) {
        if (!seen->face && !m->owner->face) {
            find_cases_under(l, p, is_a(seen, m->owner) ? seen : m->owner, all);
            continue;
        }
        for (int i = 0; i < l->prog.decls.count; i++) { // An interface's: classes that have only it in common
            const decl *d = l->prog.decls.items[i];
            if (d->simulated && is_a(d, seen) && is_a(d, m->owner)) find_cases(l, p, d, all);
        }
    }
    // An event is called of any Actor, whether or not its class has it (Execute_)
    if (m->owner->face && m->executes && p->cases.count && p->cases.items[p->cases.count - 1].runs) vec_push(p->cases, ((any_case){0}));
    if (p->cases.count == 1 && p->cases.items[0].runs && !view_call_of(p->cases.items[0].runs)) return p;
    const any_method *const whole = seen == m->owner ? NULL : any_for(l, m, m->owner);
    const char *own = text("%s%s_any", purr_name(m), m->mark ? "_Each" : "");
    while (cpp_method(m->owner, str_from(own + m->owner->name.len + 1))) own = text("%s_", own); // A method has the name
    if (whole && same_cases(p, whole)) p->as = whole;
    p->name = whole && !p->as ? text("%s_" STR_FMT, own, STR_ARG(seen->name)) : own;
    return p;
}

// The function that runs a method as an Actor of any class under `seen` has it
static const char *any_name(lowering *l, method *m, const decl *seen)
{
    any_method *p = any_for(l, m, seen);
    if (!p->cases.count) return NULL;
    if (p->as) p = (any_method *)(uintptr_t)p->as;
    if (!p->name) return version(l, p->cases.items[0].runs, p->cases.items[0].of);
    for (int i = 0; !p->used && i < p->cases.count; i++) {
        const any_case *one = &p->cases.items[i];
        if (one->of) use(l, (decl *)(uintptr_t)one->of);
        if (one->runs && !view_call_of(one->runs)) version(l, one->runs, one->of);
    }
    p->used = true;
    return p->name;
}

static value gives_default(lowering *l, const expr *call, const method *m)
{
    return made(m->returns->kind == K_VOID ? "" : default_of(l, m->returns, call->at), m->returns);
}

static value call_written(lowering *l, const expr *call, method *m, const value *on, const decl *seen, const char *args, const texts *given)
{
    const char *name;
    if (!on && (m->is_static || is_a(l->m->owner, m->owner))) {
        const bool by_class = seen && m->is_virtual;
        method *const its = by_class ? stands_in(m, l->view) : m;
        calls(l, m, true, by_class);
        if (view_call_of(its)) {
            send_shown(l, call->at, view_call_of(its), NULL, given);
            return made("", &t_void);
        }
        if (!its->from) return gives_default(l, call, m); // No Actor is of a class that leaves it so, or it has nothing for it
        name = version(l, its, l->view);
    } else {
        calls(l, m, !on, true);
        const local *const row = on ? loop_at(l, on->s) : NULL;
        for (decl *of = row ? row->every : NULL; of; of = of->parent) // What every Actor there has, for what the method reads
            reads_row(l, &l->m->needs, (row_read){.every = row->every, .of = of->parent ? of : NULL, .only_has = true});
        name = any_name(l, m, seen ? seen : m->owner);
        if (!name) return gives_default(l, call, m);
    }
    const char *it = text("%s(%s)", name, args);
    if (on) it = text(l->line == call ? "%s at %s" : "(%s at %s)", it, wrap(*on));
    return made((char *)(uintptr_t)it, m->returns);
}

// How a function's parameter has what it's handed: T& and const T& are the place itself, by another name
static const char *handed_as(const param *p) { return p->changes ? "mut " : p->refers && !is_input(p->type) ? "purr_ref " : ""; }

// Each function that runs a method as the Actor's own class has it
static void put_any_methods(lowering *l)
{
    for (int i = 0; i < l->any_methods.count; i++) {
        const any_method *const p = l->any_methods.items[i];
        if (!p->used) continue;
        const method *const m = p->m;
        sb takes = {0}, cases = {0};
        sb_put(&takes, "");
        texts names = {0};
        for (int k = 0; k < m->params.count; k++) {
            const param *one = &m->params.items[k];
            vec_push(names, safe_local(one->name));
            sb_printf(&takes, "%s%s%s %s", k ? ", " : "", handed_as(one), is_input(one->type) ? str_to_cstr(one->type->of->name) : type_name(l, one->type, one->at), names.items[k]);
        }
        const char *const gives = waits(m) ? "Task" : type_name(l, m->returns, m->at);
        bool has_none = false;
        for (int k = 0; k < p->cases.count; k++) {
            const any_case *const one = &p->cases.items[k];
            method *const shown = one->runs ? view_call_of(one->runs) : NULL;
            const char *runs = one->runs && !shown ? version_name(one->runs, one->version) : text(shown ? "%s_" STR_FMT : "%s_none", p->name, STR_ARG(one->of ? one->of->name : m->name));
            if (shown) {
                say_method(l, one->runs, runs);
                put(l, one->runs->at, "void %s(%s) given (Entity purrMe)", runs, takes.data);
                put(l, (loc){0}, "{");
                l->depth++;
                send_shown(l, one->runs->at, shown, "purrMe", &names);
                l->depth--;
                put(l, (loc){0}, "}");
                put(l, (loc){0}, "");
            } else if (!one->runs && !has_none) {
                has_none = true;
                say_method(l, m, runs);
                put(l, m->at, m->returns->kind == K_VOID ? "%s %s(%s) { }" : "%s %s(%s) { return %s; }", gives, runs, takes.data, default_of(l, m->returns, m->at));
                put(l, (loc){0}, "");
            }
            // The last one's class too where the target's type names none: whose it reaches is the schedule's to know
            if (k + 1 < p->cases.count || (p->seen->face && one->of && one->runs)) sb_printf(&cases, "%s: %s%s", part_name(one->of), runs, k + 1 < p->cases.count ? ", " : "");
            else sb_put(&cases, runs);
        }
        say_method(l, m, p->name);
        put(l, m->at, "%s %s(%s) given (%s purrTarget) = %s;", gives, p->name, takes.data, p->seen->face ? "Entity" : text("Entity<%s>", part_name(p->seen)), cases.data);
        put(l, (loc){0}, "");
    }
}
