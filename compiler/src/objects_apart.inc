// Included by check.c, after shared_check.inc's masks. Which of the objects this machine's own code has are the match's.
//
// A view reads the match's objects where they are, and makes and changes objects of its own beside them (purr/store.h,
// PURR_STORE_LOCAL). It can keep one of the match's, or of an event it's told of, in a place of this machine's: that reads it
// as the match has it, for as long as the match does (purr_objects_lent), which costs a field in every object of its type that
// says when it was made (whose_keeps). It can't change one, which would leave this machine with a match of its own. Where a
// line of the code can only do what can't be done, it's an error here, at the line. Where it's either, by what runs, nothing
// is said here: running it leaves the object as it is, or finds none, and says so there (purr_objects_refused,
// purr_objects_elsewhere).
//
// So this follows each value from where it comes from: what of it is the match's, what is this machine's. Locals are
// followed line by line, functions once for each kind of argument they're given, and an object's fields as one for all of
// its kind that this machine makes, until nothing more is found.

enum {
    WHOSE_OWN = 1,     // An object this machine's own code made
    WHOSE_MATCH = 2,   // One of the match's, or of an event of its
    WHOSE_NOTHING = 4, // None, put there on purpose
    WHOSE_FIXED = 8,   // This machine's own of a constant's, which code with no match has: changed, it would be another than the match's
    WHOSE_EITHER = WHOSE_OWN | WHOSE_MATCH,
};

typedef struct whose_var {
    const void *key; // The `const stmt *` or `const param *` that declares it
    int is;
} whose_var;

typedef struct whose_state {
    VEC(whose_var) vars;
    bool over; // Nothing gets here
} whose_state;

typedef enum whose_wrong_kind {
    WRONG_NONE,
    WRONG_CHANGE,
    WRONG_AWAY, // One of the match's, in code that runs with no match
} whose_wrong_kind;

typedef struct whose_wrong {
    whose_wrong_kind kind;
    loc at;
    const decl *in; // The function whose line it is
    type of;        // The object
} whose_wrong;

typedef VEC(int) whose_list;

// A function, run with values of these kinds
typedef struct whose_run {
    const decl *fn;
    bool apart;       // ...in code that runs with no match (whose_apart)
    int self;
    whose_list given;
    int result, self_after;
    whose_list after; // Its parameters', for its `mut` and `out` ones
    int round;
    whose_wrong wrong; // The first thing in it, or in what it calls, that can't be done
} whose_run;

typedef struct whose_code {
    whose_run *run;
    const decl *root; // The code of this machine's that it all runs in
    whose_state now;
    int self;
    whose_state *breaks, *goes_on; // Where the loop or switch around it goes next, each with what gets there
} whose_code;

static struct {
    VEC(whose_run *) runs;
    int round;
    bool more;    // Something new was found in this round
    bool lost;    // Some code that isn't followed may have put anything in an object
    bool saying;
    comp_mask kept, lasts; // The types whose objects are in places that last past the frame: the match's, and this machine's
    comp_mask same;        // ...and those of which one is asked to be another
    VEC(loc) said;
} whose;

static int whose_value(whose_code *c, const expr *e);
static void whose_stmt(whose_code *c, const stmt *s);
static int whose_starts(const field *f);

static bool whose_has(const type t) { return mask_any(shared_type_mask(t)); }
static bool whose_object(const type t) { return t.kind == TY_STRUCT && t.decl && t.decl->is_shared; }
static bool whose_part(const type t) { return t.kind == TY_COMPONENT || t.kind == TY_SINGLETON || t.kind == TY_EVENT; }

static int *whose_find(whose_state *s, const void *key)
{
    for (int i = 0; i < s->vars.count; i++) if (s->vars.items[i].key == key) return &s->vars.items[i].is;
    return NULL;
}

static void whose_set(whose_state *s, const void *key, const int is, const bool all)
{
    int *const at = whose_find(s, key);
    if (at) {
        *at = all ? is : *at | is;
        return;
    }
    const whose_var one = {key, is};
    vec_push(s->vars, one);
}

static whose_state whose_copy(const whose_state *s)
{
    whose_state to = {.over = s->over};
    for (int i = 0; i < s->vars.count; i++) vec_push(to.vars, s->vars.items[i]);
    return to;
}

// What gets to `to` from `from` too. Whether that's more than did
static bool whose_join(whose_state *to, const whose_state *from)
{
    if (from->over) return false;
    bool more = to->over;
    if (to->over) *to = (whose_state){0};
    for (int i = 0; i < from->vars.count; i++) {
        const whose_var one = from->vars.items[i];
        const int *const had = whose_find(to, one.key);
        if (had && (*had | one.is) == *had) continue;
        whose_set(to, one.key, one.is, false);
        more = true;
    }
    return more;
}

// An object this machine makes may hold `is` in its field `f`, or its state may there
static void whose_put_field(const field *f, const int is)
{
    field *const to = (field *)(uintptr_t)f;
    if ((to->own_holds | is) == to->own_holds) return;
    to->own_holds |= is;
    whose.more = true;
}

static int whose_field(const field *f)
{
    return f->own_holds | (whose.lost ? WHOSE_EITHER : 0);
}

// A place that lasts past the frame has `is`, a value of the type `t`
static void whose_last(const type t, const int is)
{
    const comp_mask of = shared_type_mask(t);
    if (is & (WHOSE_MATCH | WHOSE_FIXED)) whose.kept = mask_or(whose.kept, of); // (Its copy of a constant says it's one there)
    if (is & (WHOSE_OWN | WHOSE_FIXED)) whose.lasts = mask_or(whose.lasts, of);
}

// Whether code runs with no match: an input's, before the tick. What it has of the game's constants is this machine's own
static bool whose_apart(const decl *root) { return root->kind == DECL_INPUT; }
static int whose_constant(const whose_code *c) { return whose_apart(c->root) ? WHOSE_FIXED : WHOSE_MATCH; }

// What the field `f` of the objects `of` holds
static int whose_through(const int of, const field *f)
{
    if (!f || !whose_has(f->type)) return 0;
    return (of & (WHOSE_MATCH | WHOSE_FIXED)) | (of & WHOSE_OWN ? whose_field(f) : 0);
}

// What `t` made with nothing said of it holds
static int whose_made(const type t, type_walk *been)
{
    if (!whose_has(t) || !default_makes(t)) return 0;
    if (type_walk_new(been, t.decl)) {
        for (int i = 0; i < t.decl->fields.count; i++) {
            const field *f = &t.decl->fields.items[i];
            const int is = f->default_value ? whose_starts(f) : whose_made(f->type, been);
            if (whose_object(t)) whose_put_field(f, is);
        }
    }
    return WHOSE_OWN;
}

static int whose_default(const type t)
{
    type_walk been = {0};
    return whose_made(t, &been);
}

// What a field starts with where nothing says what goes in it
static int whose_starts(const field *f)
{
    if (!whose_has(f->type)) return 0;
    if (!f->default_value) return whose_default(f->type);
    static const decl nowhere = {0};
    whose_run run = {.fn = &nowhere};
    whose_code c = {.run = &run, .root = &nowhere};
    return whose_value(&c, f->default_value);
}

static const char *whose_name(const whose_code *c)
{
    const decl *const root = local_side(c->run->fn) ? c->run->fn : c->root;
    return root->is_view ? "a view" : root->kind == DECL_INPUT ? "an input's code" : root->is_handler ? "a local handler" : "local code";
}

static void whose_say(const whose_code *c, const loc at, const whose_wrong *w)
{
    for (int i = 0; i < whose.said.count; i++) {
        const loc had = whose.said.items[i];
        if (had.file == at.file && had.line == at.line && had.col == at.col) return;
    }
    vec_push(whose.said, at);
    const bool copies = !whose_object(w->of) || w->of.decl->is_object;
    const char *copy = copies ? ", or give it one of its own with '.Copy()'" : "";
    const char *object = whose_object(w->of) && w->of.decl->is_box ? "this " : "the ", *type = type_name(w->of);
    if (w->kind == WRONG_CHANGE) {
        diag_error_rule(at, "%s can't change %s%s here: it's an object of the match's, which only the match's own code changes", whose_name(c), object, type);
    } else {
        diag_error_rule(at, "%s can't read %s%s here: it's an object of the match's, and this runs with no match to read it in", whose_name(c), object, type);
    }
    if (w->in != c->run->fn) diag_note_at(w->at, "'" STR_FMT "' does on line %d", STR_ARG(w->in->name), w->at.line);
    if (w->kind == WRONG_CHANGE) diag_note("do it in a system, or where a command arrives%s", copy);
    else diag_note("read it in a view, and keep what this needs of it");
}

// The code can only do what it can't here: said at its own line, or where this machine's code calls it
static void whose_found(whose_code *c, const whose_wrong w)
{
    if (!whose.saying) return;
    if (c->run->fn == c->root || local_side(c->run->fn)) whose_say(c, w.at, &w);
    else if (!c->run->wrong.kind) c->run->wrong = w;
}

static void whose_changed(whose_code *c, const int of, const type object, const loc at)
{
    if (of && !(of & ~(WHOSE_MATCH | WHOSE_FIXED))) whose_found(c, (whose_wrong){.kind = WRONG_CHANGE, .at = at, .in = c->run->fn, .of = object});
}

// What an object `of` holds is read
static void whose_reads(whose_code *c, const int of, const type object, const loc at)
{
    if (of == WHOSE_MATCH && whose_apart(c->root)) whose_found(c, (whose_wrong){.kind = WRONG_AWAY, .at = at, .in = c->run->fn, .of = object});
}

// Whether `e` is a component, a singleton or an event where it is, and not a local's copy of one
static bool whose_placed(const expr *e)
{
    return whose_part(e->type) && !(e->kind == E_NAME && e->bind == BIND_LOCAL);
}

// The place `e` is changed where it is
static void whose_change(whose_code *c, const expr *e)
{
    for (const expr *p = e; p; p = p->object) {
        if (p->kind == E_NAME && p->bind == BIND_FIELD && c->run->fn->owner && c->run->fn->owner->is_shared) {
            whose_changed(c, c->self, (type){TY_STRUCT, c->run->fn->owner}, e->at);
            return;
        }
        if (p->kind != E_MEMBER && p->kind != E_INDEX) return;
        if (p->kind == E_MEMBER && whose_object(p->object->type)) {
            whose_changed(c, whose_value(c, p->object), p->object->type, e->at);
            return;
        }
    }
}

// `is` goes in some field of the component, singleton or event `d`, which is this machine's or has a part that is
static void whose_put_part(const decl *d, const int is)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if ((d->is_local || f->is_local) && whose_has(f->type)) whose_put_field(f, is);
    }
}

// `is` goes in the place `e`: all that's there from here on, or some of it
static void whose_store(whose_code *c, const expr *e, const int is, bool all)
{
    if (!is) return;
    const decl *const owner = c->run->fn->owner;
    if (whose_placed(e)) {
        whose_put_part(e->type.decl, is);
        return;
    }
    for (;; e = e->object) {
        if (e->kind == E_MEMBER && whose_object(e->object->type)) {
            if (whose_value(c, e->object) & WHOSE_OWN) whose_put_field(e->field, is);
            return;
        }
        if (e->kind == E_MEMBER && e->field && whose_placed(e->object)) {
            if (e->local_field || e->object->type.decl->is_local) whose_put_field(e->field, is);
            return;
        }
        if (e->kind != E_MEMBER && e->kind != E_INDEX) break;
        all = false;
    }
    if (e->kind != E_NAME) return;
    if (e->bind == BIND_LOCAL && e->local) whose_set(&c->now, e->local, is, all);
    else if (e->bind == BIND_PARAM && !whose_part(e->type)) whose_set(&c->now, e->param, is, all);
    else if (e->bind == BIND_FIELD && owner && owner->is_shared) {
        if (c->self & WHOSE_OWN) whose_put_field(e->field, is);
    } else if (e->bind == BIND_FIELD) c->self |= is;
}

// Code that isn't followed gets what holds objects: it may put any of them anywhere
static int whose_unknown(const type t)
{
    if (!whose.lost) whose.lost = whose.more = true;
    return whose_has(t) ? WHOSE_EITHER : 0;
}

// NULL where the function has been given too many kinds to follow each
static whose_run *whose_run_of(const whose_code *c, const decl *fn, const int self, const whose_list *given)
{
    const bool apart = whose_apart(c->root);
    int others = 0;
    for (int i = 0; i < whose.runs.count; i++) {
        whose_run *const r = whose.runs.items[i];
        if (r->fn != fn || r->apart != apart) continue;
        others++;
        bool same = r->self == self;
        for (int k = 0; k < given->count && same; k++) same = r->given.items[k] == given->items[k];
        if (same) return r;
    }
    if (others > 32) return NULL;
    whose_run *const r = NEW(whose_run);
    r->fn = fn;
    r->apart = apart;
    r->self = self;
    for (int i = 0; i < given->count; i++) {
        vec_push(r->given, given->items[i]);
        vec_push(r->after, 0);
    }
    vec_push(whose.runs, r);
    whose.more = true;
    return r;
}

static void whose_go(whose_run *run, const decl *root)
{
    if (run->round == whose.round) return; // Already, or it's running: what's known of it so far
    run->round = whose.round;
    whose_code c = {.run = run, .root = root, .self = run->self};
    for (int i = 0; i < run->given.count; i++) whose_set(&c.now, &run->fn->params.items[i], run->given.items[i], true);
    whose_stmt(&c, run->fn->body);
    if (c.now.over) return;
    for (int i = 0; i < run->after.count; i++) {
        const int is = run->after.items[i] | *whose_find(&c.now, &run->fn->params.items[i]);
        whose.more |= is != run->after.items[i];
        run->after.items[i] = is;
    }
    whose.more |= (run->self_after | c.self) != run->self_after;
    run->self_after |= c.self;
}

// What the code gives where it ends early
static void whose_leaves(whose_code *c)
{
    whose_run *const run = c->run;
    for (int i = 0; i < run->after.count && !c->now.over; i++) {
        const int *const at = whose_find(&c->now, &run->fn->params.items[i]);
        const int is = run->after.items[i] | (at ? *at : 0);
        whose.more |= is != run->after.items[i];
        run->after.items[i] = is;
    }
    whose.more |= (run->self_after | c->self) != run->self_after;
    run->self_after |= c->self;
    c->now.over = true;
}

static int whose_call(whose_code *c, const expr *e, const int self)
{
    const decl *to = e->method;
    whose_list given = {0};
    int all = self;
    for (int i = 0; i < e->args.count; i++) {
        const int is = whose_value(c, e->args.items[i]);
        vec_push(given, is);
        all |= is;
    }
    if (!to || !to->body || to->is_virtual || to->is_override || to->replaced_by || to->takes_action || to->is_worker || e->block
        || to->params.count != given.count) {
        for (int i = 0; i < e->args.count; i++) {
            const param *p = to && i < to->params.count ? &to->params.items[i] : NULL;
            const expr *arg = e->args.items[i];
            if (!arg->is_out && !(p && p->mode == PARAM_MUT && !whose_object(p->type))) continue;
            whose_change(c, arg);
            if (whose_has(arg->type)) whose_store(c, arg, WHOSE_EITHER, false);
        }
        if (to && to->is_worker) return whose_has(e->type) ? WHOSE_OWN : 0; // Each has a match of its own for its objects
        if (e->block) { // Its caller's lines, run some times or none
            const whose_state before = whose_copy(&c->now);
            whose_stmt(c, e->block);
            whose_join(&c->now, &before);
        }
        return all || !to || changes_any_object(to) ? whose_unknown(e->type) : whose_has(e->type) ? WHOSE_EITHER : 0;
    }
    const bool touches = all || changes_any_object(to) || reads_any_object(to);
    if (!touches && !whose_has(e->type)) {
        for (int i = 0; i < given.count; i++) if (to->params.items[i].mode == PARAM_MUT || to->params.items[i].is_out) whose_change(c, e->args.items[i]);
        return 0;
    }
    whose_run *const run = whose_run_of(c, to, self, &given);
    if (!run) return whose_unknown(e->type);
    whose_go(run, c->root);
    if (run->wrong.kind && whose.saying) {
        if (c->run->fn == c->root || local_side(c->run->fn)) whose_say(c, e->at, &run->wrong);
        else if (!c->run->wrong.kind) c->run->wrong = run->wrong;
    }
    for (int i = 0; i < given.count; i++) {
        const param *p = &to->params.items[i];
        const expr *arg = e->args.items[i];
        if (p->mode != PARAM_MUT && !p->is_out) continue;
        if (whose_object(p->type) && !p->is_out) continue; // Which object it is stays the caller's
        whose_change(c, arg);
        whose_store(c, arg, run->after.items[i], false);
    }
    if (to->is_mut_method && to->owner && !to->owner->is_shared && e->object) {
        whose_change(c, e->object);
        whose_store(c, e->object, run->self_after, false);
    }
    return whose_has(e->type) ? run->result : 0;
}

// `l op r` by an operator of the game's, which is a call of it. `-l` has no `r`
static int whose_operator(whose_code *c, decl *op, const type gives, const loc at, expr *l, expr *r)
{
    expr *of[2] = {l, r};
    expr call = {.kind = E_CALL, .call = CALL_FUNCTION, .method = op, .type = gives, .at = at};
    call.args.items = of;
    call.args.count = call.args.cap = r ? 2 : 1;
    return whose_call(c, &call, 0);
}

// A list's, map's, set's or grid's own method, or the engine's
static int whose_builtin(whose_code *c, const expr *e, const int self)
{
    int all = 0;
    for (int i = 0; i < e->args.count; i++) all |= whose_value(c, e->args.items[i]);
    whose_value(c, e->priority_arg);
    if (e->lambda) whose_unknown(e->type);
    const stmt *const lines[] = {e->block, e->compare[0], e->compare[1]}; // An Edit's, a Sort's: they run some times or none
    for (int i = 0; i < 3; i++) {
        if (!lines[i]) continue;
        const whose_state before = whose_copy(&c->now);
        whose_stmt(c, lines[i]);
        whose_join(&c->now, &before);
    }
    const type_kind held = e->kind == E_METHOD && e->object ? e->object->type.kind : TY_ERROR;
    const bool collection = held == TY_LIST || held == TY_MAP || held == TY_SET || held == TY_GRID || held == TY_ARRAY;
    if (collection && e->args.count && whose_object(e->args.items[0]->type)
        && (str_eq_c(e->name, "Contains") || str_eq_c(e->name, "IndexOf") || str_eq_c(e->name, "Remove"))) {
        whose.same = mask_or(whose.same, shared_type_mask(e->args.items[0]->type));
    }
    if ((collection && !shared_leaves(e)) || (held != TY_ERROR && e->call == CALL_RANDOM)) {
        whose_change(c, e->object);
        static const char *const takes[] = {"Remove", "RemoveAt", "RemoveAll", "Clear", "Sort", "Reverse", "Pop"};
        bool out = false;
        for (size_t i = 0; i < sizeof takes / sizeof takes[0]; i++) out |= str_eq_c(e->name, takes[i]);
        if (collection && !out && whose_has(e->object->type)) {
            const int made = str_eq_c(e->name, "Resize") ? whose_default(e->object->type.decl->fields.items[0].type) : 0;
            whose_store(c, e->object, all | made, false);
        }
    }
    for (int i = 0; i < e->args.count; i++) {
        const expr *arg = e->args.items[i];
        if (!arg->is_out && !(i < 32 && ((e->arg_mut | e->arg_out) >> i & 1u))) continue;
        whose_change(c, arg);
        if (whose_has(arg->type)) whose_store(c, arg, self | all ? self | all : WHOSE_EITHER, false);
    }
    for (int i = 0; i < e->args.count; i++) { // This machine's: a component keeps what it's given, and an event waits for its handlers
        const expr *arg = e->args.items[i];
        const decl *d = arg->type_decl ? arg->type_decl : arg->type.decl;
        if (!d || !d->is_local || (d->kind != DECL_COMPONENT && d->kind != DECL_EVENT)) continue;
        if (arg->kind != E_LITERAL) whose_put_part(d, whose_value(c, arg)); // (whose_literal has put a literal's)
    }
    if (!whose_has(e->type)) return 0;
    if (e->call == CALL_WORLD) return e->type_decl && e->type_decl->is_local ? WHOSE_OWN : WHOSE_MATCH;
    if (e->call == CALL_ACTION || e->call == CALL_FUNCTION || e->call == CALL_METHOD) return whose_unknown(e->type);
    return self | all ? self | all : WHOSE_EITHER;
}

static int whose_literal(whose_code *c, const expr *e)
{
    const decl *d = e->type_decl ? e->type_decl : e->type.decl;
    int all = 0;
    if (e->of_value) { // Of a class's plain value: what that one's fields hold is what the object's do
        for (int i = 0; i < e->inits.count; i++) all |= whose_value(c, e->inits.items[i].value);
        for (int i = 0; d && d->is_shared && i < d->fields.count; i++) {
            if (whose_has(d->fields.items[i].type)) whose_put_field(&d->fields.items[i], all & WHOSE_MATCH ? all : WHOSE_EITHER);
        }
        return d && d->is_shared ? WHOSE_OWN : all;
    }
    const bool places = d && (d->is_shared || ((whose_part(e->type) || d->kind == DECL_COMPONENT || d->kind == DECL_EVENT) && d->is_local));
    for (int i = 0; i < e->inits.count; i++) {
        const int is = whose_value(c, e->inits.items[i].value);
        if (places && e->inits.items[i].field) whose_put_field(e->inits.items[i].field, is);
        all |= is;
    }
    for (int i = 0; d && i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        bool said = false;
        for (int k = 0; k < e->inits.count && !said; k++) said = e->inits.items[k].field == f;
        if (said || !whose_has(f->type)) continue;
        const int is = whose_starts(f);
        if (places) whose_put_field(f, is);
        all |= is;
    }
    return d && d->is_shared ? WHOSE_OWN : all;
}

static int whose_named(whose_code *c, const expr *e)
{
    const decl *const owner = c->run->fn->owner;
    if (e->bind == BIND_FIELD && owner && owner->is_shared) whose_reads(c, c->self, (type){TY_STRUCT, (decl *)(uintptr_t)owner}, e->at);
    if (!whose_has(e->type)) return 0;
    if (whose_part(e->type) && !(e->bind == BIND_LOCAL && e->local && !e->local->query)) return e->type.decl->is_local ? WHOSE_OWN : WHOSE_MATCH;
    if (e->bind == BIND_FIELD) return owner && owner->is_shared ? whose_through(c->self, e->field) : c->self;
    if (e->bind == BIND_CONST) return whose_constant(c);
    if (e->bind != BIND_LOCAL && e->bind != BIND_PARAM) return WHOSE_EITHER;
    if (e->bind == BIND_LOCAL && e->local && e->local->query) return WHOSE_MATCH;
    const int *const at = whose_find(&c->now, e->bind == BIND_LOCAL ? (const void *)e->local : (const void *)e->param);
    return at ? *at : WHOSE_EITHER;
}

static int whose_value_of(whose_code *c, const expr *e)
{
    int is = 0;
    switch (e->kind) {
    case E_NAME: return whose_named(c, e);
    case E_NULL: return WHOSE_NOTHING;
    case E_DEFAULT: return e->lhs ? whose_value(c, e->lhs) : whose_default(e->type);
    case E_MEMBER: {
        const int of = e->object ? whose_value(c, e->object) : 0;
        if (e->property && e->property->get) {
            whose_list none = {0};
            const decl *get = e->property->get;
            if (!get->body || get->is_virtual || get->is_override || get->replaced_by) return of ? whose_unknown(e->type) : whose_has(e->type) ? WHOSE_EITHER : 0;
            whose_run *const run = whose_run_of(c, get, of, &none);
            if (!run) return whose_unknown(e->type);
            whose_go(run, c->root);
            return whose_has(e->type) ? run->result : 0;
        }
        if (e->object && whose_object(e->object->type)) whose_reads(c, of, e->object->type, e->at);
        if (!whose_has(e->type)) return 0;
        if (e->bind == BIND_CONST || !e->object) return whose_constant(c);
        if (e->object->type.kind == TY_STRUCT && e->object->type.decl == shared_prog->object_constants) return whose_constant(c);
        if (whose_part(e->type)) return e->type.decl->is_local ? WHOSE_OWN : WHOSE_MATCH; // A query row's
        if (whose_object(e->object->type)) return whose_through(of, e->field);
        if (whose_placed(e->object) && e->field) return e->local_field || e->object->type.decl->is_local ? whose_field(e->field) : WHOSE_MATCH;
        return of;
    }
    case E_INDEX:
        whose_value(c, e->lhs);
        is = whose_value(c, e->object);
        return whose_has(e->type) ? is : 0;
    case E_LITERAL: return whose_literal(c, e);
    case E_LIST:
        for (int i = 0; i < e->args.count; i++) is |= whose_value(c, e->args.items[i]);
        if (e->sized) is |= whose_default(e->type.decl->fields.items[0].type);
        return whose_has(e->type) ? is : 0;
    // (What only one side of these runs puts nothing in a local that was there before it)
    case E_CONDITIONAL:
        whose_value(c, e->cond);
        is = whose_value(c, e->lhs);
        return is | whose_value(c, e->rhs);
    case E_SWITCH:
        whose_value(c, e->object);
        for (int i = 0; i < e->inits.count; i++) whose_value(c, e->inits.items[i].value);
        for (int i = 0; i < e->args.count; i++) is |= whose_value(c, e->args.items[i]);
        return is;
    case E_UNARY:
        if (e->method) return whose_operator(c, e->method, e->type, e->at, e->lhs, NULL);
        whose_value(c, e->lhs);
        return whose_has(e->type) ? WHOSE_EITHER : 0;
    case E_BINARY: {
        if (e->method) return whose_operator(c, e->method, e->type, e->at, e->lhs, e->rhs);
        whose_value(c, e->lhs);
        whose_value(c, e->rhs);
        if ((e->op == T_EQ || e->op == T_NE) && whose_object(e->lhs->type)) whose.same = mask_or(whose.same, shared_type_mask(e->lhs->type));
        return whose_has(e->type) ? WHOSE_EITHER : 0;
    }
    case E_COALESCE:
        is = whose_value(c, e->lhs) & ~WHOSE_NOTHING;
        return is | whose_value(c, e->rhs);
    case E_DEFAULTED: return whose_value(c, e->lhs) & ~WHOSE_NOTHING;
    case E_TRY: return whose_value(c, e->lhs);
    case E_IS:
        is = whose_value(c, e->lhs) & ~WHOSE_NOTHING;
        if (e->binding && whose_has(e->binding->type)) whose_set(&c->now, e->binding, is, true);
        return 0;
    case E_AWAIT:
        is = whose_value(c, e->lhs);
        return !whose_has(e->type) ? 0 : is && !(is & WHOSE_MATCH) ? is : WHOSE_EITHER;
    case E_STEP:
        whose_value(c, e->lhs);
        whose_change(c, e->lhs);
        return 0;
    case E_BLOCK:
        whose_stmt(c, e->block);
        return whose_value(c, e->lhs);
    case E_CALL:
    case E_METHOD:
        is = e->object ? whose_value(c, e->object) : (e->call == CALL_METHOD ? c->self : 0);
        return e->method && (e->call == CALL_FUNCTION || e->call == CALL_METHOD) ? whose_call(c, e, is) : whose_builtin(c, e, is);
    default:
        whose_value(c, e->object);
        whose_value(c, e->lhs);
        whose_value(c, e->rhs);
        whose_value(c, e->cond);
        for (int i = 0; i < e->args.count; i++) whose_value(c, e->args.items[i]);
        return whose_has(e->type) ? WHOSE_EITHER : 0;
    }
}

// The objects `e` gives. What a task has at any time may be what it has as it waits, which its frame keeps
static int whose_value(whose_code *c, const expr *e)
{
    if (!e) return 0;
    const int is = whose_value_of(c, e);
    if (is && c->run->fn->is_async) whose_last(e->type, is);
    return is;
}

// The steps of a loop, run any number of times
static void whose_loop(whose_code *c, const stmt *s, const expr *over)
{
    whose_state out = {.over = true}, *const breaks = c->breaks, *const goes_on = c->goes_on;
    whose_state head = whose_copy(&c->now);
    const int held = whose_value(c, over);
    whose_join(&head, &c->now);
    for (bool more = true; more;) {
        whose_state next = {.over = true};
        c->now = whose_copy(&head);
        c->breaks = &out;
        c->goes_on = &next;
        whose_value(c, s->cond);
        whose_join(&out, &c->now);
        if (over || s->kind == S_PARALLEL || s->kind == S_FOREACH) whose_set(&c->now, s, s->query ? WHOSE_MATCH : held, true);
        whose_stmt(c, s->then_stmt);
        whose_join(&next, &c->now);
        c->now = next;
        if (!next.over) whose_stmt(c, s->step);
        more = whose_join(&head, &c->now);
    }
    c->breaks = breaks;
    c->goes_on = goes_on;
    whose_join(&out, &head); // It may never run
    c->now = out;
}

static void whose_assign(whose_code *c, const stmt *s)
{
    const int is = s->operator_decl ? whose_operator(c, s->operator_decl, s->target->type, s->at, s->target, s->value) : whose_value(c, s->value);
    whose_value(c, s->target);
    if (s->property_set) {
        whose_value(c, s->property_set);
        return;
    }
    whose_change(c, s->target);
    if (!whose_has(s->target->type)) return;
    whose_store(c, s->target, is, true);
}

static void whose_stmt(whose_code *c, const stmt *s)
{
    if (!s || c->now.over) return;
    switch (s->kind) {
    case S_BLOCK:
        for (int i = 0; i < s->stmts.count; i++) whose_stmt(c, s->stmts.items[i]);
        return;
    case S_VAR: {
        const int is = s->value ? whose_value(c, s->value) : whose_has(s->type) ? whose_default(s->type) : 0;
        if (whose_has(s->type)) whose_set(&c->now, s, is, true);
        return;
    }
    case S_ASSIGN: whose_assign(c, s); return;
    case S_EXPR: whose_value(c, s->value); return;
    case S_RETURN:
    case S_FAIL: {
        const int is = whose_value(c, s->value);
        if (s->kind == S_RETURN && s->value && whose_has(s->value->type)) {
            whose.more |= (c->run->result | is) != c->run->result;
            c->run->result |= is;
        }
        whose_leaves(c);
        return;
    }
    case S_IF: {
        whose_value(c, s->cond);
        const whose_state before = whose_copy(&c->now);
        whose_stmt(c, s->then_stmt);
        const whose_state one = c->now;
        c->now = before;
        whose_stmt(c, s->else_stmt);
        whose_join(&c->now, &one);
        return;
    }
    case S_SWITCH: {
        whose_value(c, s->cond);
        whose_state out = whose_copy(&c->now), *const breaks = c->breaks;
        const whose_state before = whose_copy(&c->now);
        c->breaks = &out;
        for (int i = 0; i < s->cases.count; i++) {
            c->now = whose_copy(&before);
            for (int k = 0; k < s->cases.items[i].labels.count; k++) whose_value(c, s->cases.items[i].labels.items[k]);
            for (int k = 0; k < s->cases.items[i].body.count; k++) whose_stmt(c, s->cases.items[i].body.items[k]);
            whose_join(&out, &c->now);
        }
        c->breaks = breaks;
        c->now = out;
        return;
    }
    case S_BREAK:
        if (c->breaks) whose_join(c->breaks, &c->now);
        c->now.over = true;
        return;
    case S_CONTINUE:
        if (c->goes_on) whose_join(c->goes_on, &c->now);
        c->now.over = true;
        return;
    case S_WHILE: whose_loop(c, s, NULL); return;
    case S_FOR:
        whose_stmt(c, s->init);
        whose_loop(c, s, NULL);
        return;
    case S_FOREACH:
    case S_PARALLEL:
        whose_value(c, s->by);
        whose_value(c, s->offset);
        whose_loop(c, s, s->value);
        return;
    }
}

// What this machine's state has to begin with. A component's is made as a frame runs, which has the match's constants
static void whose_state_starts(const decl *d)
{
    for (int i = 0; i < d->fields.count; i++) {
        const field *f = &d->fields.items[i];
        if (!whose_has(f->type)) continue;
        const int is = whose_starts(f);
        if (is) whose_put_field(f, d->kind == DECL_COMPONENT || !(is & WHOSE_MATCH) ? is : WHOSE_FIXED);
    }
}

static void whose_code_of(const decl *d)
{
    if (!local_side(d) || d->is_worker || (d->is_async && d->kind == DECL_FUNCTION)) return; // (A task's code is run where it's started)
    const stmt *const all[] = {d->body, d->sanitize, d->extrapolate};
    for (int i = 0; i < 3; i++) {
        if (!all[i]) continue;
        whose_run run = {.fn = d};
        whose_code c = {.run = &run, .root = d};
        for (int k = 0; k < d->params.count; k++) {
            const type t = d->params.items[k].type;
            whose_set(&c.now, &d->params.items[k], whose_has(t) ? d->kind == DECL_INPUT ? WHOSE_OWN : WHOSE_MATCH : 0, true);
        }
        whose_stmt(&c, all[i]);
    }
}

// The types whose objects this machine's state may keep one of the match's of, or of a constant's: those in a place that lasts,
// and those in an object of this machine's own that one has. Each of the match's says when it was made, so another in its place later is told
// from it (purr_objects_lent)
static void whose_keeps(program *prog)
{
    bool hears = false; // One of an event's is another only where both were made then
    for (int i = 0; i < prog->events.count; i++) hears |= prog->events.items[i]->listeners.count != 0;
    if (hears) whose.kept = mask_or(whose.kept, whose.same);
    for (int k = 0; k < 2; k++) {
        const int count = k ? prog->local_parts.count : prog->decls.count;
        for (int i = 0; i < count; i++) {
            const decl *d = k ? prog->local_parts.items[i] : prog->decls.items[i];
            if (!k && (!d->is_local || !whose_part((type){d->kind == DECL_COMPONENT ? TY_COMPONENT : d->kind == DECL_SINGLETON ? TY_SINGLETON
                                                              : d->kind == DECL_EVENT ? TY_EVENT : TY_VOID, NULL}))) continue;
            for (int n = 0; n < d->fields.count; n++) whose_last(d->fields.items[n].type, whose_field(&d->fields.items[n]));
        }
    }
    for (bool more = true; more;) {
        const comp_mask before = mask_or(whose.kept, whose.lasts);
        for (int s = 0; s < prog->shared_structs.count; s++) {
            const decl *d = prog->shared_structs.items[s];
            for (int i = 0; i < d->fields.count && mask_has(whose.lasts, s); i++) whose_last(d->fields.items[i].type, whose_field(&d->fields.items[i]));
        }
        const comp_mask after = mask_or(whose.kept, whose.lasts);
        more = !mask_eq(before, after);
    }
    for (int s = 0; s < prog->shared_structs.count; s++) {
        decl *d = prog->shared_structs.items[s];
        if (!mask_has(whose.kept, s) || d == prog->object_constants) continue;
        d->made_field = d->fields.count + 1; // (Its key, where the match's objects have those: key_objects)
        if (objects_keyed(prog)) continue;
        field f = {.name = str_from("purrMade"), .type = {TY_INT, NULL}, .hidden = true};
        vec_push(d->fields, f); // (There's room, vec_room, so the others stay where they are)
    }
}

// A match that hides things from players: each of its objects says which it is, by what made it, as an entity does, so what a
// player is sent says the same of it whatever else there is that the player isn't told of (client_objects_codegen.inc)
static void key_objects(program *prog)
{
    for (int s = 0; objects_keyed(prog) && s < prog->shared_structs.count; s++) {
        decl *d = prog->shared_structs.items[s];
        // (The name says whether this machine keeps some, for a build that goes on with the match: lends, platform/src/migrate.c)
        field f = {.name = str_from(d->made_field ? "purrMadeKey" : "purrKey"), .type = {TY_LONG, NULL}, .hidden = true};
        vec_push(d->fields, f); // (There's room, vec_room)
        d->key_field = d->fields.count;
    }
}

// Every line of this machine's own code that can only do what can't be done with an object, and what it keeps
static void whose_check(program *prog)
{
    if (!prog->local_objects) return;
    memset(&whose, 0, sizeof whose);
    for (whose.round = 1, whose.more = true; whose.more || !whose.saying; whose.round++) {
        whose.saying = !whose.more;
        whose.more = false;
        for (int i = 0; i < prog->decls.count; i++) {
            const decl *d = prog->decls.items[i];
            if (d->is_local && (d->kind == DECL_COMPONENT || d->kind == DECL_SINGLETON)) whose_state_starts(d);
        }
        for (int i = 0; i < prog->local_parts.count; i++) whose_state_starts(prog->local_parts.items[i]);
        for (int i = 0; i < prog->decls.count; i++) {
            whose_code_of(prog->decls.items[i]);
            for (int k = 0; k < prog->decls.items[i]->methods.count; k++) whose_code_of(prog->decls.items[i]->methods.items[k]);
        }
        if (whose.saying) break;
    }
    whose_keeps(prog);
}
