// What each function is given of its caller: components of the entity it is of, singletons, Time, the World, queries.
// Every front end lowers a developer's method to a function whose `given` clause
// says what its own lines name; which functions it calls, and what those reach, is worked out here, once for all of
// them. The program is written out as plain Purr before a signature is checked: parameters added, arguments passed, a
// call `at` another entity turned into World calls, a dispatch into its tests. So nothing after this knows of it, and the
// schedule and the C are those of the same text written by hand. Included by check.c.

typedef enum given_kind {
    GIVEN_COMPONENT, // Of the entity the code is of
    GIVEN_SHARED,    // A singleton, the input, ViewTime
    GIVEN_WORLD,
    GIVEN_DEVICES,
    GIVEN_ENTITY,    // The entity itself: `this` in a system
    GIVEN_ABOVE,     // What is above the entity, for a function that asks one of GIVEN_ABOVES of it (`above`)
    GIVEN_QUERY,
    GIVEN_OWNER,     // The entity of a component it's handed, which it reads after it may have changed (given_handed.inc)
} given_kind;

typedef struct given_need {
    given_kind kind;
    decl *of;          // The component or singleton; the T of an Entity<T>, or NULL
    bool unscaled;     // Time.Scale, which can be another name of Time
    int above;         // GIVEN_ABOVE: which of GIVEN_ABOVES
    param as;          // As the code that names it writes it, in `unit`
    const unit *unit;
    VEC(decl *) parts; // A query's bindings and filters: what each of as.query names
    int place;         // Among the code's own parameters, or -1 for one to add
    int arg;           // GIVEN_OWNER: which of its own parameters that is
    bool fixed;        // A function's explicit parameter: passed on as it is, and never its caller's business
    bool refused;      // Said to be one this code can't be given (given_refuse)
    bool tasked;       // A task this code starts takes it: it's the entity's own, never a copy of it
    bool stale;        // ...and a caller hands it on after it may have changed: this code asks the World for what it reads of it
    const decl *asks;  // The code whose own text names it
    loc at;            // Where this code comes to need it: its clause, or the call that brings it
} given_need;

typedef struct given_code given_code;
typedef VEC(given_code *) given_codes;

// The World's calls of what is above an entity alone (reads_above_alone), what each gives, and the name a function has it by
static const struct { const char *call, *type, *name; } GIVEN_ABOVES[] = {
    {"ParentToWorld", "float4x4", "purrAbove"}, {"ParentTurn", "quaternion", "purrTurn"}, {"ParentFlips", "float3", "purrFlips"},
};

// One of the game's functions, generic or not
static bool given_function(const decl *d) { return d->kind == DECL_FUNCTION || (d->kind == DECL_GENERIC && !d->owner); }

// The function a declaration is or is one instantiation of, which code names
static const decl *given_named_decl(const decl *d) { return d->generic_of ? d->generic_of : d; }

// A component changed through the World, by its field, or whole where the field isn't known. Any component, where that
// isn't known either (NULL): a call of what isn't found by its name, which is passed the World
typedef struct given_change {
    const decl *of;
    str field;
} given_change;

// A component a function takes as a parameter of its own: `in Unit from`, to read as it is, or `mut Unit to`
typedef struct given_handed {
    str name;
    const decl *of;
    int arg; // Which of its own parameters it is
    bool in;
    bool valued; // Some call passes one that is nobody's: a copy
} given_handed;

// A `mut` parameter that some call passes a place in the caller's own component: `Add(bag.slots)`
typedef struct given_lent {
    const decl *of;
    int arg;
} given_lent;

struct given_code {
    decl *code;
    stmt **body;
    VEC(given_need) needs;
    VEC(given_handed) handed;
    VEC(given_lent) lent;
    VEC(expr *) calls;          // Every call in its text of a function there's a given_code for
    VEC(given_code *) callers;
    VEC(given_code *) alike;    // The other functions of its name
    const char *made;           // The instantiation of a generic it is, Show<int>, or NULL
    VEC(given_code *) versions; // A generic's: its instantiations, where what each is given is worked out by itself (call_picks)
    VEC(str) names;             // Its parameters and locals
    VEC(str) assigned;          // ...and those that are `mut`
    VEC(str) got;               // ...and those that are what a TryGet got, and the component of each
    VEC(decl *) got_of;
    VEC(const expr *) got_at;   // ...and the entity it's of
    VEC(const decl *) changes;  // The components it or what it calls changes through the World; NULL: any
    VEC(const decl *) run;      // ...those that what its callers hand it to run changes: an Action's
    bool runs;                  // It's handed an Action
    bool reads_again;           // It reads a component of its entity after it may have changed it (given_own_read)
    bool queued;
    bool method;                // Of a struct or component, or an operator: it can't be given anything
    bool valued;                // It may name a function as a value, no call (given_function_value)
    bool waits;                 // An async function that goes through no query before it has waited (given_waits_first)
    const decl *input;          // An input's Sample, Sanitize or Extrapolate
    int names_made;             // Names made for it
    bool listed;                // An instantiation that is among the program's codes
    bool outside;               // Of an `extern` function, or another whose code isn't the game's: it's given nothing
};

// A row of a query, in its loop: what its bindings read may be changed as the loop goes on
typedef VEC(given_change) given_changed_list;

typedef struct given_row {
    str name;
    const given_need *query;
    given_changed_list changed;
} given_row;

// GIVEN_ASK: once it's known what every call changes, whether the code reads its entity's own after a change
typedef enum given_mode { GIVEN_COLLECT, GIVEN_ASK, GIVEN_SCAN, GIVEN_WRITE } given_mode;

typedef struct given_walk {
    checker *c;
    given_code *code;
    given_mode mode;
    VEC(given_row) rows;
    given_changed_list own; // What was changed since the code began, and how many of those before the call being written
    int own_before;
    given_changed_list mine; // ...and what it changed of a component it has to change, which one it's handed may be too
    int mine_before;
    VEC(str) held; // The bindings of the Edits around here, and the component and the entity of each
    VEC(decl *) held_of;
    VEC(const expr *) held_at;
    VEC(int) held_moved; // The move that may have made what names the entity another's name, or 0
    VEC(str) held_named; // The local the entity is to be worked out in before the Edit, where something in it has to say whose
    VEC(stmt *) before;  // What goes before the statement being written: values worked out once
    int moves, call_moves; // How many there were, by now and as the call being written began
    loc said; // The last call refused for what its entity's owner has
    bool found_stale; // GIVEN_ASK: a function it calls has come to need `stale`
    bool found;       // GIVEN_ASK: the code has come to need whose a component is that it's handed
} given_walk;

static void given_expr(given_walk *w, expr *e);
static stmt *given_stmt(given_walk *w, stmt *s);
static void given_scan(given_walk *w, stmt *s);

// What a call says of whom its function is given things of, to read; and to write, for the few expressions that have any
static const given_call *given_in(const expr *e)
{
    static const given_call none;
    return e->given ? e->given : &none;
}

static given_call *given_of(expr *e)
{
    if (!e->given) e->given = NEW(given_call);
    return e->given;
}

// ---------------------------------------------------------------------------
// Names

static decl *given_type_named(checker *c, const unit *from, const str text)
{
    decl *other;
    decl *d = lookup(c->prog, from, text, NAME_TYPE, &other);
    return d && d->kind == DECL_ALIAS ? resolve_alias_type(c, d).decl : d;
}

// How code in `from` names `d`: by its name where that's what the name means there, or else exactly
static str given_text(checker *c, const unit *from, const decl *d, const name_kind kind)
{
    decl *other;
    if (lookup(c->prog, from, d->name, kind, &other) == d && !other) return d->name;
    if (d->qualified.len > d->name.len) return d->qualified;
    sb exact = {0}; // The global namespace's: an empty namespace, a dot and the name
    sb_printf(&exact, "." STR_FMT, STR_ARG(d->name));
    return (str){exact.data, (int)exact.len};
}

static bool given_named(const given_code *code, const str name)
{
    for (int i = 0; i < code->names.count; i++)
        if (str_eq(code->names.items[i], name)) return true;
    return false;
}

static str given_name(given_code *code, const char *word)
{
    for (;;) {
        sb name = {0};
        sb_printf(&name, "%s%d", word, ++code->names_made);
        const str made = {name.data, (int)name.len};
        if (given_named(code, made)) continue;
        vec_push(code->names, made);
        return made;
    }
}

// A name for what a call brought `code`, where the one its function has for it is taken: purrWeapon, of its Weapon
static str given_name_of(given_code *code, const decl *of)
{
    if (!of) return given_name(code, "purrGiven");
    sb name = {0};
    sb_printf(&name, "purr" STR_FMT, STR_ARG(of->name));
    const str made = {name.data, (int)name.len};
    if (given_named(code, made)) return given_name(code, name.data);
    vec_push(code->names, made);
    return made;
}

// ---------------------------------------------------------------------------
// Needs

// What a parameter names, or false for one that's the caller's to pass: a value
static bool given_need_of(checker *c, const unit *from, const param *p, given_need *out)
{
    *out = (given_need){.as = *p, .unit = from, .place = -1, .at = p->at};
    if (p->mode == PARAM_QUERY) {
        out->kind = GIVEN_QUERY;
        for (int i = 0; i < p->query.count; i++) {
            const param *q = &p->query.items[i];
            decl *of = q->ownership || q->scene ? NULL : given_type_named(c, from, q->type_name);
            vec_push(out->parts, of);
        }
        return true;
    }
    if (p->ownership || p->scene || p->verified || p->previous || p->changed) return false;
    const bool entity = p->type_ref && !p->type_ref->optional && p->type_ref->sizes.count == 0
        && (str_eq_c(p->type_ref->name, "Entity") || str_eq_c(p->type_ref->name, "LocalEntity"));
    if (entity) {
        out->kind = GIVEN_ENTITY;
        if (p->type_ref->args.count) out->of = given_type_named(c, from, p->type_ref->args.items[0]->name);
        return true;
    }
    if (p->type_ref && (p->type_ref->args.count || p->type_ref->optional || p->type_ref->sizes.count)) return false;
    decl *d = given_type_named(c, from, p->type_name);
    if (!d && names_type_as(c, p->type_name, "World")) {
        out->kind = GIVEN_WORLD;
        return true;
    }
    if (!d) {
        out->kind = GIVEN_DEVICES;
        return names_type_as(c, p->type_name, "Devices");
    }
    out->of = d;
    if (d->kind == DECL_COMPONENT) out->kind = GIVEN_COMPONENT;
    else if (d->kind == DECL_SINGLETON || d->kind == DECL_INPUT || d == c->prog->view_time) out->kind = GIVEN_SHARED;
    else return false;
    out->unscaled = d == c->prog->time && !str_eq_c(p->type_name, "Time");
    return true;
}

static bool given_same(const given_need *a, const given_need *b)
{
    if (a->kind != b->kind || a->unscaled != b->unscaled) return false;
    if (a->kind == GIVEN_ENTITY) return true;
    if (a->kind == GIVEN_ABOVE) return a->above == b->above;
    if (a->kind == GIVEN_OWNER) return a->arg == b->arg;
    if (a->kind != GIVEN_QUERY) return a->of == b->of;
    if (a->parts.count != b->parts.count) return false;
    for (int i = 0; i < a->parts.count; i++) { // The same selection, whichever of the two reads its rows
        bool found = false;
        const param *p = &a->as.query.items[i];
        for (int j = 0; j < b->parts.count && !found; j++) {
            const param *q = &b->as.query.items[j];
            found = a->parts.items[i] && a->parts.items[i] == b->parts.items[j] && p->previous == q->previous
                && p->verified == q->verified && p->placement_local == q->placement_local
                && (p->mode == PARAM_WITHOUT) == (q->mode == PARAM_WITHOUT);
        }
        if (!found) return false;
    }
    return true;
}

static given_need *given_find(given_code *code, const given_need *need)
{
    for (int i = 0; i < code->needs.count; i++) {
        given_need *had = &code->needs.items[i];
        if (!given_same(had, need) || had->as.mode == PARAM_WITHOUT) continue;
        if (had->fixed && need->as.mode == PARAM_MUT && had->as.mode != PARAM_MUT) continue;
        return had;
    }
    return NULL;
}

// `code` needs what `need` says, from the call or clause `at`. True where that's more than it had.
static bool given_add(given_code *code, const given_need *need, const loc at)
{
    given_need *had = given_find(code, need);
    if (!had) {
        given_need made = *need;
        made.place = -1;
        made.fixed = false;
        made.at = at;
        if (made.kind == GIVEN_QUERY) { // Its own list: a filter of it may become a binding
            made.as.query.items = NULL;
            made.as.query.count = made.as.query.cap = 0;
            for (int i = 0; i < need->as.query.count; i++) vec_push(made.as.query, need->as.query.items[i]);
        }
        vec_push(code->needs, made);
        return true;
    }
    bool more = need->tasked && !had->tasked;
    had->tasked |= need->tasked;
    if (had->kind == GIVEN_ENTITY && had->of != need->of && had->of && had->asks != code->code) {
        had->of = NULL; // Two functions that take it as two classes: it's handed on as an Entity
        more = true;
    }
    if (had->kind == GIVEN_QUERY) {
        for (int i = 0; i < need->parts.count; i++) {
            const param *p = &need->as.query.items[i];
            if (!param_binding(p)) continue;
            for (int j = 0; j < had->parts.count; j++) {
                param *q = &had->as.query.items[j];
                if (had->parts.items[j] != need->parts.items[i] || q->mode == PARAM_WITHOUT) continue;
                if (q->mode == p->mode || q->mode == PARAM_MUT || had->fixed) continue;
                const param was = *q;
                *q = *p;
                if (was.mode == PARAM_READ) q->name = was.name;
                more = true;
            }
        }
        return more;
    }
    if (had->fixed || had->kind == GIVEN_ENTITY || had->kind == GIVEN_OWNER) return more;
    if (had->as.mode == PARAM_WITH && need->as.mode != PARAM_WITH) {
        had->as.mode = need->as.mode;
        had->as.name = need->as.name;
        return true;
    }
    if (had->as.mode == PARAM_READ && need->as.mode == PARAM_MUT) {
        had->as.mode = PARAM_MUT;
        return true;
    }
    return more;
}

static bool given_of_entity(const given_need *need) { return need->kind == GIVEN_COMPONENT || need->kind == GIVEN_ENTITY; }

// Whether `code` is handed the matrix above its entity by its caller. Code that is run for an entity asks for it, and so
// does code that calls something `at` another: the schedule then sees whose parents are read, where an entity passed to a
// function could be anyone's
static bool given_asks_above(const given_code *code, const expr *call)
{
    return given_in(call)->entity || code->code->kind == DECL_SYSTEM || code->code->kind == DECL_INPUT;
}

// Whether what a call `at` an entity gives the function there is the entity's own, held in an Edit: what it changes, and
// all that a task takes, its own or one it starts, which is of the entity its components come from
static bool given_held(const given_code *to, const given_need *need)
{
    return need->kind == GIVEN_COMPONENT && !need->fixed && (need->as.mode == PARAM_MUT || need->tasked || to->code->is_async);
}

static bool given_changes(given_code *code, const decl *component)
{
    for (int i = 0; i < code->changes.count; i++)
        if (code->changes.items[i] == component) return false;
    vec_push(code->changes, component);
    return true;
}

// Whether `code` may change `component` through the World
static bool given_may_set(const given_code *code, const decl *component)
{
    for (int i = 0; i < code->changes.count; i++)
        if (!code->changes.items[i] || code->changes.items[i] == component) return true;
    return false;
}

// The query a call `at row.entity` goes over, where the row can have `component`: its binding is what a call that reads
// the component is given. `at Previous(row.entity)`: the one of the tick's start
static bool given_is_previous(const expr *entity);
static param *given_row_part(given_code *code, const expr *call, const decl *component)
{
    if (given_in(call)->row < 1) return NULL;
    given_need *query = &code->needs.items[given_in(call)->row - 1];
    for (int i = 0; i < query->parts.count; i++) {
        param *p = &query->as.query.items[i];
        if (query->parts.items[i] != component || p->mode == PARAM_WITHOUT || p->previous != given_is_previous(given_in(call)->entity) || p->verified) continue;
        return param_binding(p) || !query->fixed ? p : NULL;
    }
    return NULL;
}

// The component a call `at` an entity `with` a name has of it, or NULL
static const decl *given_with(const expr *call) { return given_in(call)->held ? given_in(given_in(call)->held)->gives : NULL; }

// `F(...) at Maybe(entity)`: the call runs where the entity is there, and nothing is said where it isn't
static bool given_is_maybe(const expr *entity)
{
    return entity->kind == E_CALL && str_eq_c(entity->name, "Maybe") && entity->args.count == 1;
}

// `F(...) at Previous(entity)`: of the entity as the tick started
static bool given_is_previous(const expr *entity)
{
    return entity->kind == E_CALL && str_eq_c(entity->name, "Previous") && entity->args.count == 1;
}

// What a call of `to` in `code` brings it. True where that's more than it had.
static int given_argument(const expr *call, const given_code *to, int arg);
static bool given_pull_whose(checker *c, given_code *code, const expr *arg, loc at);

// given_add for a call of `to`, which is kept where `code` comes to change what it only read
static bool given_add_called(given_code *code, const given_need *need, const expr *call, const given_code *to)
{
    const given_need *const had = given_find(code, need);
    const bool changes = need->as.mode == PARAM_MUT && !(had && had->as.mode == PARAM_MUT);
    const bool more = given_add(code, need, call->at);
    given_need *const now = changes ? given_find(code, need) : NULL;
    if (now) now->as.mut_by = to->code, now->as.mut_at = call->at;
    return more;
}

static bool given_pull(checker *c, given_code *code, const expr *call, given_code *to)
{
    const decl *const with = given_with(call);
    bool more = false, any = false, holds = false;
    for (int i = 0; i < to->needs.count; i++) {
        given_need need = to->needs.items[i]; // A copy: `code` can be `to`, whose list grows
        need.tasked |= need.kind == GIVEN_COMPONENT && to->code->is_async;
        if (need.fixed || (with && need.kind == GIVEN_COMPONENT && need.of == with)) continue;
        if (need.kind == GIVEN_QUERY && to->waits) continue;
        if (need.kind == GIVEN_OWNER || (need.kind == GIVEN_ENTITY && with && !given_in(call)->entity)) {
            const int at = need.kind == GIVEN_OWNER ? given_argument(call, to, need.arg) : 0;
            more |= given_pull_whose(c, code, need.kind == GIVEN_ENTITY ? given_in(call)->held : at < 0 ? NULL : call->args.items[at], call->at);
            continue;
        }
        if (need.kind == GIVEN_ABOVE && given_asks_above(code, call)) {
            any = true;
            continue;
        }
        if (given_in(call)->entity && given_of_entity(&need)) {
            param *row = need.kind == GIVEN_COMPONENT ? given_row_part(code, call, need.of) : NULL;
            if (row && row->mode != PARAM_MUT && given_held(to, &need)) row = NULL;
            if (row && row->mode == PARAM_WITH) { // The rows were only counted, and now one is read
                row->mode = PARAM_READ;
                row->name = given_name_of(code, need.of);
                row->given_bound = true;
                more = true;
            }
            if (row) continue;
            any |= need.kind == GIVEN_COMPONENT;
            holds |= given_held(to, &need);
            if (need.kind == GIVEN_COMPONENT && need.as.mode == PARAM_MUT) more |= given_changes(code, need.of);
            continue;
        }
        more |= given_add_called(code, &need, call, to);
    }
    for (int i = 0; i < to->changes.count; i++) more |= given_changes(code, to->changes.items[i]);
    if (any || (given_in(call)->entity && given_is_maybe(given_in(call)->entity))) { // (A Maybe's is asked for)
        const given_need world = {.kind = GIVEN_WORLD, .asks = to->code, .as = {.mode = holds ? PARAM_MUT : PARAM_READ,
                                  .type_name = str_from("World"), .name = str_from("purrWorld")}};
        more |= given_add_called(code, &world, call, to);
    }
    return more;
}

// ---------------------------------------------------------------------------
// Which function a call is of

// How many arguments a call of `fn` is written with: nothing of what it's given
static int given_arguments(const decl *fn, const bool least)
{
    int count = 0;
    for (int i = fn->given_count; i < fn->params.count; i++) {
        const param *p = &fn->params.items[i];
        if (str_eq_c(p->type_name, "Action") && i == fn->params.count - 1) continue;
        count += !least || !(p->default_value || (fn->is_async && p->mode == PARAM_QUERY));
    }
    return count;
}

static bool given_takes(const decl *fn, const int count)
{
    return given_arguments(fn, true) <= count && count <= given_arguments(fn, false);
}

static int given_before(const loc a, const loc b)
{
    if (a.file != b.file) return a.file < b.file ? -1 : 1;
    if (a.line != b.line) return a.line < b.line ? -1 : 1;
    return a.col == b.col ? 0 : a.col < b.col ? -1 : 1;
}

// By the place of the call, its name and the instantiation it is in, and then by what was found
static int given_pick_order(const void *left, const void *right)
{
    const call_pick *a = left, *b = right;
    int order = given_before(a->at, b->at);
    if (!order) order = a->name.len != b->name.len ? a->name.len - b->name.len : memcmp(a->name.ptr, b->name.ptr, (size_t)a->name.len);
    return order ? order : strcmp(a->in ? a->in : "", b->in ? b->in : "");
}

// What the check before this one found a call of `name` to mean, or NULL where it found nothing or, for one text checked for
// several types with no name of its own, not one thing
static const call_pick *given_pick(const checker *c, const given_code *from, const expr *e, const str name)
{
    const call_picks *picks = c->prog->picks;
    if (!picks || !picks->count) return NULL;
    const decl *owner = from->code->owner;
    const call_pick want = {.at = e->at, .name = name, .in = from->made ? from->made : owner ? owner->generic_name : NULL};
    const call_pick *found = bsearch(&want, picks->items, (size_t)picks->count, sizeof *picks->items, given_pick_order);
    if (!found) return NULL;
    const call_pick *const end = picks->items + picks->count;
    while (found > picks->items && !given_pick_order(&want, found - 1)) found--;
    for (const call_pick *other = found + 1; other < end && !given_pick_order(&want, other); other++)
        if (given_before(other->of, found->of) || strcmp(other->made ? other->made : "", found->made ? found->made : "") != 0) return NULL;
    return found;
}

static void given_sort_picks(program *prog)
{
    if (prog->found.count) qsort(prog->found.items, (size_t)prog->found.count, sizeof *prog->found.items, given_pick_order);
}

static given_code *given_version(checker *c, given_code *generic, const char *made);

// Whether the code is a method's, which has its type's own by their names
static bool given_type_code(const decl *code) { return code->owner && !code->is_operator && !code->is_interpolate; }

// A Func the type keeps, which its methods call by its name
static bool given_func_field(const decl *owner, const str name)
{
    for (int i = 0; i < owner->fields.count; i++) {
        const field *f = &owner->fields.items[i];
        if (str_eq(f->name, name)) return f->type_ref && str_eq_c(f->type_ref->name, "Func");
    }
    return false;
}

// The function a call names: the one the check before this found it to mean, or the only one of its name that takes as many
// arguments. NULL for a call of anything else, a local, a method, a built-in, an extern, and where it may be of several,
// which `may` gets
static given_code *given_callee(checker *c, const given_code *from, const expr *e, given_codes *may)
{
    const decl *own = from->code;
    str text = e->name;
    if (e->kind == E_METHOD) {
        const expr *root = chain_root(e->object);
        str left;
        if (root->kind != E_NAME || given_named(from, root->name) || !qualified_text(e->object, &left)) return NULL;
        sb full = {0};
        sb_printf(&full, STR_FMT "." STR_FMT, STR_ARG(left), STR_ARG(e->name));
        text = (str){full.data, (int)full.len};
    } else if (given_named(from, e->name) || (given_type_code(own) && (find_method(own->owner, e->name) || given_func_field(own->owner, e->name)))) {
        return NULL; // (In a method, its type's come before the functions: check_call)
    }
    decl *other;
    decl *fn = lookup(c->prog, from->code->unit, text, NAME_FUNCTION, &other);
    if (!fn || !fn->given_code) return NULL;
    given_code *const first = fn->given_code;
    const call_pick *pick = given_pick(c, from, e, fn->name);
    for (int i = -1; pick && i < first->alike.count; i++) {
        given_code *const one = i < 0 ? first : first->alike.items[i];
        if (!given_before(one->code->at, pick->of)) return one->outside ? NULL : pick->made ? given_version(c, one, pick->made) : one;
    }
    const bool versions = c->prog->picks && fn->kind == DECL_GENERIC; // Which instantiation it means is what isn't known
    if (!first->alike.count && !versions) return first;
    // `priority: ...`, the last a call of a local worker may say, is none of the function's
    const int last = e->args.count - 1;
    const bool priority = last >= 0 && last < e->arg_names.count && str_eq_c(e->arg_names.items[last], "priority");
    for (int i = -1; i < first->alike.count; i++) {
        given_code *const one = i < 0 ? first : first->alike.items[i];
        if (given_takes(one->code, e->args.count) || (priority && one->code->is_worker && given_takes(one->code, last))) vec_push(*may, one);
    }
    if (may->count > 1 || (may->count && c->prog->picks && may->items[0]->code->kind == DECL_GENERIC)) return NULL;
    given_code *const only = may->count ? may->items[0] : first; // (None takes them: said as the call is checked)
    may->count = 0;
    return only->outside ? NULL : only;
}

// The function a name is where it's no call: one whose value code can only keep where it's given nothing
static void given_function_value(given_walk *w, const expr *e)
{
    if (w->mode == GIVEN_SCAN || (w->mode == GIVEN_WRITE && !w->code->valued) || given_named(w->code, e->name)) return;
    const decl *own = w->code->code;
    if (given_type_code(own) && (field_named(own->owner, e->name) || find_property(own->owner, e->name) || find_method(own->owner, e->name))) return;
    decl *other;
    const decl *fn = lookup(w->c->prog, w->code->code->unit, e->name, NAME_FUNCTION, &other);
    if (w->mode == GIVEN_COLLECT) {
        w->code->valued |= fn && fn->given_code;
        return;
    }
    if (fn && fn->given_code && fn->given_code->alike.count) return; // Said where the Func it goes to says which (callable_given)
    for (int i = 0; fn && fn->given_code && i < fn->given_code->needs.count; i++) {
        if (fn->given_code->needs.items[i].fixed) continue;
        diag_error_rule(e->at, "'" STR_FMT "' is given what it needs by the code that calls it, so it can't be kept or passed as a value",
                   STR_ARG(fn->name));
        diag_note("call it here, or take what it needs as parameters");
        return;
    }
}

// ---------------------------------------------------------------------------
// The text made

static expr *given_new(const expr_kind kind, const loc at)
{
    expr *e = NEW(expr);
    e->kind = kind;
    e->at = at;
    e->spawn_archetype = -1;
    return e;
}

static expr *given_new_name(const str name, const loc at)
{
    expr *e = given_new(E_NAME, at);
    e->name = name;
    return e;
}

static stmt *given_new_stmt(const stmt_kind kind, const loc at)
{
    stmt *s = NEW(stmt);
    s->kind = kind;
    s->at = at;
    s->end = at;
    return s;
}

static stmt *given_run(expr *value)
{
    stmt *s = given_new_stmt(S_EXPR, value->at);
    s->value = value;
    return s;
}

static type_ref *given_ref(const str name, const type_ref *arg, const loc at)
{
    type_ref *r = NEW(type_ref);
    r->name = name;
    r->at = r->name_at = r->end = at;
    r->text = name;
    if (!arg) return r;
    sb text = {0};
    sb_printf(&text, STR_FMT "<" STR_FMT ">", STR_ARG(name), STR_ARG(arg->text));
    r->text = (str){text.data, (int)text.len};
    vec_push(r->args, (type_ref *)arg);
    vec_push(r->arg_mut, ((loc){0}));
    return r;
}

// Entity<C>(entity), of an entity its caller knows as something else
static bool given_is_cast(const expr *e)
{
    return e->kind == E_CALL && str_eq_c(e->name, "Entity") && e->type_args.count == 1 && e->args.count == 1 && !given_in(e)->entity;
}

static expr *given_cast(expr *entity, const str component)
{
    expr *e = given_new(E_CALL, entity->at);
    e->name = str_from("Entity");
    vec_push(e->type_args, given_ref(component, NULL, entity->at));
    vec_push(e->args, entity);
    return e;
}

// Names and members alone: the same however often it's read
static bool given_plain(const expr *e)
{
    for (; e->kind == E_MEMBER; e = e->object) { }
    return e->kind == E_NAME || e->kind == E_THIS || (given_is_cast(e) && given_plain(e->args.items[0]));
}

static expr *given_copy(const expr *e) { return copied_expr(e); }

// world.Get<C>(entity), world.Has<C>(entity), and world.Edit<C>(entity, held) with its block to come. `entity` is the
// call's own, no node of what a developer wrote
static expr *given_world_call(given_walk *w, const char *what, const decl *component, expr *entity)
{
    const given_need world = {.kind = GIVEN_WORLD, .as = {.mode = PARAM_READ}};
    const given_need *had = given_find(w->code, &world);
    expr *e = given_new(E_METHOD, entity->at);
    e->object = given_new_name(had ? had->as.name : str_from("purrWorld"), entity->at);
    e->name = str_from(what);
    entity->given_whose = true;
    vec_push(e->args, entity);
    if (!component) return e;
    const type_ref *arg = given_ref(given_text(w->c, w->code->code->unit, component, NAME_TYPE), NULL, entity->at);
    e->type_arg = arg->text;
    e->type_arg_at = e->type_arg_qual_at = entity->at;
    e->type_arg_ref = arg;
    vec_push(e->type_args, arg);
    return e;
}

// `entity`'s component as it is now, which the code has as it was before a change
static expr *given_get_again(given_walk *w, const decl *component, expr *entity)
{
    for (expr *of = entity; of; of = of->given_as ? of->args.items[0] : NULL) of->given_again = true;
    return given_world_call(w, "Get", component, entity);
}

// `entity` as an Entity<component>
static expr *given_as(given_walk *w, const expr *entity, const decl *component)
{
    const str name = given_text(w->c, w->code->code->unit, component, NAME_TYPE);
    if (entity->given_as && str_eq(entity->type_args.items[0]->text, name)) return given_copy(entity);
    expr *as = given_cast(given_copy(entity), name);
    as->given_as = true;
    return as;
}

// `row.entity`, of a loop around here
static bool given_is_row(const given_walk *w, const expr *entity)
{
    if (entity->kind != E_MEMBER || entity->object->kind != E_NAME || !str_eq_c(entity->member, "entity")) return false;
    for (int i = 0; i < w->rows.count; i++)
        if (str_eq(w->rows.items[i].name, entity->object->name)) return true;
    return false;
}

// `entity`, for a World call of its `component`: one of the game's as an Entity of that, so that the schedule knows whose it
// is where nothing else says (where its own type does, check_world_call goes by that); an engine's or a package's (a
// Transform, a body) as what it was written as, since to be of so common a component says nothing
static expr *given_holder(given_walk *w, const expr *entity, const decl *component)
{
    if (given_is_row(w, entity)) return given_copy(entity); // Of whatever its rows have, and reached as the row's is
    if (is_transform(w->c->prog, component) || package_of(component)) return given_copy(entity);
    return given_as(w, entity, component);
}

// The code's query of that name is used otherwise than by a loop over it: its rows are read where this doesn't see
static void given_keep_query(const given_walk *w, const expr *name)
{
    if (w->mode != GIVEN_WRITE || !name || name->kind != E_NAME) return;
    for (int i = 0; i < w->code->needs.count; i++) {
        const given_need *need = &w->code->needs.items[i];
        if (need->kind != GIVEN_QUERY || !str_eq(need->as.name, name->name)) continue;
        for (int k = 0; k < need->as.query.count; k++) need->as.query.items[k].given_kept = true;
    }
}

static void given_keep_row(const given_walk *w, const expr *name)
{
    given_keep_query(w, name);
    for (int i = 0; w->mode == GIVEN_WRITE && name->kind == E_NAME && i < w->rows.count; i++) {
        const given_row *row = &w->rows.items[i];
        for (int k = 0; str_eq(row->name, name->name) && k < row->query->as.query.count; k++)
            row->query->as.query.items[k].given_kept = true;
    }
}

// What this code passes on for `need`, its own name for it
static bool given_own_changed(const given_walk *w, const given_need *own, str field, int count, int mine);
static expr *given_own_now(given_walk *w, const given_need *own, loc at);
static expr *given_pass(given_walk *w, const given_need *need, const loc at)
{
    if (need->kind == GIVEN_ABOVE && w->code->code->kind == DECL_SYSTEM)
        return given_world_call(w, GIVEN_ABOVES[need->above].call, NULL, given_new(E_THIS, at));
    const given_need *had = given_find(w->code, need);
    if (had && need->kind == GIVEN_COMPONENT && !need->tasked && given_own_changed(w, had, (str){0}, w->own_before, w->mine_before))
        return given_own_now(w, had, at);
    if (had && need->kind == GIVEN_QUERY)
        for (int k = 0; k < had->as.query.count; k++) had->as.query.items[k].given_kept = true;
    if (need->kind != GIVEN_ENTITY) return given_new_name(had ? had->as.name : need->as.name, at);
    const bool system = w->code->code->kind == DECL_SYSTEM;
    expr *entity = system ? given_new(E_THIS, at) : given_new_name(had ? had->as.name : need->as.name, at);
    return need->of && (system || !had || had->of != need->of) ? given_as(w, entity, need->of) : entity;
}

// A method of a list, a map or a text that's known to change nothing by its name, or by the lambda it takes
static bool given_only_reads(const expr *call)
{
    static const char *const reads[] = {"Contains", "ContainsKey", "Count", "Get", "Has", "IndexOf", "Length", "Substring", "ToString"};
    for (size_t i = 0; i < sizeof reads / sizeof reads[0]; i++)
        if (str_eq_c(call->name, reads[i])) return true;
    return call->args.count && call->args.items[0]->lambda_params.count;
}

// Whether `e` has something in it that may change what the code around it reads: a call that changes a component, a
// statement's own operator, a list's method
static bool given_acts(const expr *e)
{
    if (!e) return false;
    if (e->kind == E_STEP || e->kind == E_AWAIT || e->is_out || e->block) return true;
    if (e->kind == E_METHOD && e->object && e->object->kind != E_NAME && !given_only_reads(e)) return true;
    const given_code *to = given_in(e)->callee;
    if (to && to->changes.count) return true;
    for (int i = 0; to && i < to->code->params.count; i++)
        if (to->code->params.items[i].mode == PARAM_MUT) return true;
    for (int i = 0; to && i < to->needs.count; i++)
        if (to->needs.items[i].as.mode == PARAM_MUT) return true;
    if (given_acts(e->object) || given_acts(e->lhs) || given_acts(e->rhs) || given_acts(e->cond)) return true;
    for (int i = 0; i < e->args.count; i++)
        if (given_acts(e->args.items[i])) return true;
    for (int i = 0; i < e->inits.count; i++)
        if (given_acts(e->inits.items[i].value)) return true;
    return false;
}

static bool given_passed_acts(const expr *call)
{
    for (int i = 0; i < call->args.count; i++)
        if (given_acts(call->args.items[i])) return true;
    return false;
}

// Puts `first` before the arguments a call wrote
static void given_put(expr *e, expr *const *first, const int count)
{
    if (!count) return;
    // What the function reads of its entity, it reads once what it's passed is worked out: Weigh(Grow()) weighs the grown one
    if (given_passed_acts(e)) given_of(e)->first = count;
    const int written = e->args.count;
    expr **args = arena_alloc(sizeof(expr *) * (size_t)(written + count));
    memcpy(args, first, sizeof(expr *) * (size_t)count);
    for (int i = 0; i < written; i++) args[count + i] = e->args.items[i];
    e->args.items = args;
    e->args.count = e->args.cap = written + count;
    if (!e->arg_names.count) return;
    const int named = e->arg_names.count;
    str *names = arena_alloc(sizeof(str) * (size_t)(named + count));
    loc *at = arena_alloc(sizeof(loc) * (size_t)(named + count));
    for (int i = 0; i < count; i++) names[i] = str_from("");
    memcpy(names + count, e->arg_names.items, sizeof(str) * (size_t)named);
    memcpy(at + count, e->arg_name_at.items, sizeof(loc) * (size_t)named);
    e->arg_names.items = names;
    e->arg_name_at.items = at;
    e->arg_names.count = e->arg_names.cap = e->arg_name_at.count = e->arg_name_at.cap = named + count;
}

// The component of its entity that the code only reads, and has by that name, or NULL
static given_need *given_own_named(const given_walk *w, const str name)
{
    for (int i = 0; name.len && i < w->code->needs.count; i++) {
        given_need *need = &w->code->needs.items[i];
        if (need->kind == GIVEN_COMPONENT && !need->fixed && need->as.mode == PARAM_READ && str_eq(need->as.name, name)) return need;
    }
    return NULL;
}

// A call for the entity the code is of
static bool given_handed_read(given_walk *w, expr *e, expr *name, str field, int own, int mine);
static expr *given_pass_owner(given_walk *w, expr *call, const given_code *to, const given_need *need);
static expr *given_pass_with(given_walk *w, expr *call, const given_code *to, const given_need *need);
static void given_call_here(given_walk *w, expr *e, const given_code *to)
{
    VEC(expr *) first = {0};
    for (int i = 0; i < to->needs.count; i++) {
        const given_need *need = &to->needs.items[i];
        if (need->fixed || (need->kind == GIVEN_QUERY && to->waits)) continue;
        if (need->kind == GIVEN_OWNER || (need->kind == GIVEN_ENTITY && given_in(e)->held)) {
            vec_push(first, need->kind == GIVEN_OWNER ? given_pass_owner(w, e, to, need) : given_pass_with(w, e, to, need));
            continue;
        }
        const bool had = given_in(e)->held && need->kind == GIVEN_COMPONENT && need->of == given_with(e) && !given_own_named(w, given_in(e)->held->name);
        given_need passed = *need;
        passed.tasked |= to->code->is_async; // (A task takes its components from the World itself, as they are when it starts)
        expr *has = had ? given_new_name(given_in(e)->held->name, e->at) : given_pass(w, &passed, e->at);
        if (had) (void)given_handed_read(w, has, has, (str){0}, w->own_before, w->mine_before);
        vec_push(first, has);
    }
    given_put(e, first.items, first.count);
    given_of(e)->put = first.count;
}

// `row.unit`, for a call `at row.entity`: NULL where the loop may have changed it since it came to the row, and for a call
// that changes it unless the query hands it to change, as one of this machine's handlers does
static bool given_reads_changed(const given_row *row, const decl *component, str field);
static expr *given_row_binding(given_walk *w, const expr *call, const decl *component, const bool changes, const loc at)
{
    param *part = given_row_part(w->code, call, component);
    if (!part) return NULL;
    if (changes && part->mode != PARAM_MUT) {
        part->given_reread = true; // Only asked for, so that the row is of an entity that has it to change
        return NULL;
    }
    // A system that changes the component of others through its World can put that off, and go across threads, where no
    // query of its reads it (gather_codegen.inc)
    if (part->given_bound && w->code->code->kind == DECL_SYSTEM)
        if (given_may_set(w->code, component)) return NULL;
    const expr *row = chain_root(part->previous ? given_in(call)->entity->args.items[0] : given_in(call)->entity);
    for (int i = w->rows.count - 1; i >= 0; i--) {
        if (!str_eq(w->rows.items[i].name, row->name)) continue;
        if (part->mode != PARAM_MUT && !part->previous && given_reads_changed(&w->rows.items[i], component, (str){0})) return NULL;
        expr *binding = given_new(E_MEMBER, at);
        binding->object = given_new_name(row->name, at);
        binding->member = part->name;
        part->given_kept = true;
        return binding;
    }
    return NULL;
}

// Whether two names, or members of them, are written alike, whatever component each is said to have
static bool given_same_place(const expr *a, const expr *b)
{
    while (given_is_cast(a)) a = a->args.items[0];
    while (given_is_cast(b)) b = b->args.items[0];
    if (a->kind != b->kind) return false;
    if (a->kind == E_MEMBER) return str_eq(a->member, b->member) && given_same_place(a->object, b->object);
    return a->kind == E_THIS || (a->kind == E_NAME && str_eq(a->name, b->name));
}

// A call's entity's `component` where the code has it already: by the name the call says (`with bag`), or by that of an
// Edit around here of the same entity. NULL where it has to be asked for
static expr *given_at_hand(const given_walk *w, const expr *call, const expr *entity, const decl *component)
{
    if (given_with(call) == component) return given_new_name(given_in(call)->held->name, call->at);
    for (int i = w->held.count - 1; i >= 0 && given_plain(entity); i--) {
        const int moved = w->held_moved.items[i];
        if (w->held_of.items[i] != component || (moved && moved <= w->call_moves) || !given_plain(w->held_at.items[i])) continue;
        if (given_same_place(w->held_at.items[i], entity)) return given_new_name(w->held.items[i], call->at);
    }
    return NULL;
}

// In what's passed to a call that goes in an Edit of `entity`'s `component`, that component read by the World is `held`: it
// is as it was before the call there, and a Get beside an Edit of the same entity is refused
static void given_read_held(given_walk *w, expr *e, const decl *component, const expr *entity, const str held)
{
    if (!e) return;
    if (e->kind == E_METHOD && str_eq_c(e->name, "Get") && e->type_arg.len && e->args.count == 1 && given_plain(e->args.items[0])
        && given_same_place(e->args.items[0], entity) && given_type_named(w->c, w->code->code->unit, e->type_arg) == component) {
        *e = *given_new_name(held, e->at);
        return;
    }
    given_read_held(w, e->object, component, entity, held);
    given_read_held(w, e->lhs, component, entity, held);
    given_read_held(w, e->rhs, component, entity, held);
    given_read_held(w, e->cond, component, entity, held);
    for (int i = 0; i < e->args.count; i++) given_read_held(w, e->args.items[i], component, entity, held);
    for (int i = 0; i < e->inits.count; i++) given_read_held(w, e->inits.items[i].value, component, entity, held);
}

// `Expected(entity, "message")`, as the entity of a call: said by the first World call it becomes
static const expr *given_marked(const expr *entity)
{
    if (entity->kind != E_CALL) return NULL;
    if (str_eq_c(entity->name, "Expected") && entity->args.count == 2) return entity;
    return given_is_maybe(entity) || given_is_previous(entity) ? entity : NULL;
}

// F(...) at entity, once: `entity` is one that can be read again. The Edits that hold what it changes come back in
// `held`, for the call to go in; `e` is the call itself.
typedef VEC(expr *) given_exprs;
static void given_call_at(given_walk *w, expr *e, const given_code *to, const expr *entity, given_exprs *held)
{
    const expr *mark = given_marked(entity);
    if (mark) entity = mark->args.items[0];
    const bool previous = mark && given_is_previous(mark);
    if (previous) mark = NULL;
    const expr *root = chain_root(entity); // Named, though nothing may come to be read of it
    for (int i = 0; root->kind == E_NAME && i < w->code->code->params.count; i++) {
        param *p = &w->code->code->params.items[i];
        if (str_eq(p->name, root->name)) p->given_named = true;
    }
    VEC(expr *) first = {0}, owners = {0};
    for (int i = 0; i < to->needs.count; i++) // (Before what's passed is read by the name of an Edit made here)
        if (to->needs.items[i].kind == GIVEN_OWNER) vec_push(owners, given_pass_owner(w, e, to, &to->needs.items[i]));
    int owner = 0;
    for (int i = 0; i < to->needs.count; i++) {
        const given_need *need = &to->needs.items[i];
        if (need->fixed || (need->kind == GIVEN_QUERY && to->waits)) continue;
        if (need->kind == GIVEN_OWNER) {
            vec_push(first, owners.items[owner++]);
            continue;
        }
        if (need->kind == GIVEN_ENTITY) {
            vec_push(first, need->of ? given_as(w, entity, need->of) : given_copy(entity));
            continue;
        }
        if (need->kind == GIVEN_ABOVE) {
            vec_push(first, given_world_call(w, GIVEN_ABOVES[need->above].call, NULL, given_copy(entity)));
            continue;
        }
        if (previous && need->kind == GIVEN_COMPONENT) {
            expr *row = given_row_binding(w, e, need->of, false, e->at);
            vec_push(first, row ? row : given_world_call(w, "GetPrevious", need->of, given_holder(w, entity, need->of)));
            continue;
        }
        if (need->kind != GIVEN_COMPONENT) {
            vec_push(first, given_pass(w, need, e->at));
            continue;
        }
        expr *had = given_at_hand(w, e, entity, need->of);
        if (had) {
            vec_push(first, had);
            for (int k = 0; k < e->args.count; k++) given_read_held(w, e->args.items[k], need->of, entity, had->name);
            continue;
        }
        expr *row = given_row_binding(w, e, need->of, given_held(to, need), e->at);
        if (row) {
            vec_push(first, row);
            continue;
        }
        expr *of = given_holder(w, entity, need->of);
        if (mark) {
            expr *said = given_new(E_CALL, mark->at);
            said->name = mark->name;
            vec_push(said->args, of);
            if (given_is_maybe(mark)) {
                of = said;
            } else { // Said once
                vec_push(said->args, given_copy(mark->args.items[1]));
                of = said;
                mark = NULL;
            }
        }
        if (given_held(to, need)) {
            expr *edit = given_world_call(w, "Edit", need->of, of);
            edit->given_edit = true;
            const str name = given_name(w->code, "purrHeld");
            vec_push(edit->args, given_new_name(name, e->at));
            vec_push(*held, edit);
            vec_push(first, given_new_name(name, e->at));
            for (int k = 0; k < e->args.count; k++) given_read_held(w, e->args.items[k], need->of, entity, name);
        } else {
            vec_push(first, given_world_call(w, "Get", need->of, of));
        }
    }
    given_put(e, first.items, first.count);
    given_of(e)->put = first.count;
    given_of(e)->entity = NULL;
}

static stmt *given_in_edits(const given_exprs *held, stmt *inner)
{
    for (int i = held->count - 1; i >= 0; i--) {
        expr *edit = held->items[i];
        edit->stacked = held->count > 1;
        if (inner->kind != S_BLOCK && i == held->count - 1) {
            stmt *block = given_new_stmt(S_BLOCK, inner->at);
            vec_push(block->stmts, inner);
            inner = block;
        }
        edit->block = inner;
        inner = given_run(edit);
    }
    return inner;
}

static given_code *given_registered(checker *c, decl *d, stmt **body);
static void given_note_whose(given_walk *w, expr *arg);

// The game's component the entity of a call of `to` has, which says whose entity it is: NULL where nothing says
static decl *given_type_of(checker *c, const given_code *to)
{
    for (int i = 0; i < to->needs.count; i++) {
        const given_need *need = &to->needs.items[i];
        const bool entitys = need->kind == GIVEN_COMPONENT || need->kind == GIVEN_ENTITY;
        if (entitys && !need->fixed && need->of && !is_transform(c->prog, need->of) && !package_of(need->of)) return need->of;
    }
    return NULL;
}

// The function made for the calls of `to` at an entity whose value is used, or whose entity is worked out: it takes the
// entity and what `to` takes, and returns what `to` does, or the type's default where the entity lacks what `to` changes.
// `mark`: the call's Maybe, Previous or Expected of the entity, or NULL. What an Expected says is its own call's alone
static decl *given_wrapper(given_walk *w, given_code *to, const expr *mark)
{
    decl *fn = to->code;
    const bool says = mark && !given_is_maybe(mark) && !given_is_previous(mark);
    for (int i = 0; i < fn->given_wrappers.count; i++) {
        const expr *had = fn->given_wrappers.items[i]->given_mark;
        const bool same = mark && had ? str_eq(mark->name, had->name) && (!says || !given_before(mark->at, had->at)) : mark == had;
        if (same) return fn->given_wrappers.items[i];
    }
    decl *made = NEW(decl);
    made->kind = DECL_FUNCTION;
    made->given_mark = mark;
    sb name = {0};
    sb_printf(&name, "purrAt" STR_FMT, STR_ARG(mark ? mark->name : (str){0}));
    if (says) sb_printf(&name, "%d", fn->given_wrappers.count);
    sb_printf(&name, "_" STR_FMT, STR_ARG(fn->name));
    made->name = (str){name.data, (int)name.len};
    sb full = {0};
    if (fn->qualified.len > fn->name.len) sb_printf(&full, "%.*s", fn->qualified.len - fn->name.len, fn->qualified.ptr);
    sb_printf(&full, STR_FMT, STR_ARG(made->name));
    made->qualified = (str){full.data, (int)full.len};
    made->at = made->body_at = made->end = fn->at;
    made->unit = fn->unit;
    made->is_dev = fn->is_dev;
    made->shares_name = fn->shares_name; // Each that shares it may have one
    made->return_type_at = fn->return_type_at;
    made->return_type_qual_at = fn->return_type_qual_at;
    made->return_type_name = fn->return_type_name;
    made->return_type_ref = fn->return_type_ref;
    made->fails_at = fn->fails_at;
    made->fails_name = fn->fails_name;
    made->fails_type_at = fn->fails_type_at;
    made->fails_type_qual_at = fn->fails_type_qual_at;
    made->fails_ref = fn->fails_ref;
    const bool nothing = str_eq_c(fn->return_type_name, "void");
    if (fn->is_async) { // Its task, started here as the entity's
        const type_ref *task = given_ref(str_from("Task"), nothing ? NULL : fn->return_type_ref, fn->at);
        made->return_type_ref = task;
        made->return_type_name = task->text;
    }
    param entity = {.mode = PARAM_READ, .type_name = str_from("Entity"), .name = str_from("purrTarget"), .at = fn->at,
                    .type_at = fn->at, .type_qual_at = fn->at, .name_at = fn->at, .function_param = true};
    const decl *whose = given_type_of(w->c, to);
    const type_ref *of = whose ? given_ref(given_text(w->c, fn->unit, whose, NAME_TYPE), NULL, fn->at) : NULL;
    entity.type_ref = given_ref(entity.type_name, of, fn->at);
    entity.type_name = entity.type_ref->text;
    vec_push(made->params, entity);
    expr *call = given_new(E_CALL, fn->at);
    call->name = given_text(w->c, fn->unit, fn, NAME_FUNCTION);
    expr *target = given_new_name(entity.name, says ? mark->at : fn->at); // (What's missing is said where the call is)
    if (mark) {
        expr *marked = given_copy(mark);
        marked->args.items[0] = target;
        target = marked;
    }
    given_of(call)->entity = target;
    for (int i = fn->given_count; i < fn->params.count; i++) {
        param p = fn->params.items[i];
        if (p.default_value) p.default_value = given_copy(p.default_value);
        vec_push(made->params, p);
        expr *arg = given_new_name(p.name, fn->at);
        arg->is_out = p.is_out;
        arg->out_at = fn->at;
        vec_push(call->args, arg);
    }
    made->body = given_new_stmt(S_BLOCK, fn->at);
    stmt *run = given_new_stmt(nothing && !fn->is_async ? S_EXPR : S_RETURN, fn->at);
    run->value = call;
    if (fn->fails_name.len) { // It fails as that does
        run->value = given_new(E_TRY, fn->at);
        run->value->lhs = call;
    }
    vec_push(made->body->stmts, run);
    vec_push(fn->given_wrappers, made);
    made->given_made = true;
    vec_push(w->c->prog->decls, made);
    given_code *code = given_registered(w->c, made, &made->body);
    vec_push(code->calls, call);
    given_of(call)->callee = to;
    given_of(call)->sure = true;
    given_walk w_made = {.c = w->c, .code = code, .mode = GIVEN_COLLECT};
    for (int i = 0; i < call->args.count; i++) given_note_whose(&w_made, call->args.items[i]);
    given_pull(w->c, code, call, to);
    return made;
}

enum { GIVEN_CASES = 8, GIVEN_COPIED = 24 }; // What's written at the call: so many cases at most, and names and numbers in what each is passed

// How much `e` is to write again, or more than GIVEN_COPIED for what stands in one place alone
static int given_size(const expr *e)
{
    if (!e) return 0;
    if (e->lambda_params.count || e->lambda_body || e->kind == E_SWITCH || e->kind == E_AWAIT || given_in(e)->entity || e->out_local || e->binding) return GIVEN_COPIED + 1;
    int size = 1 + given_size(e->object) + given_size(e->lhs) + given_size(e->rhs) + given_size(e->cond);
    for (int i = 0; i < e->args.count; i++) size += given_size(e->args.items[i]);
    for (int i = 0; i < e->inits.count; i++) size += given_size(e->inits.items[i].value);
    return size;
}

// Whether a call `at` an entity goes in an Edit made for it
static bool given_holds(given_walk *w, const expr *call, const expr *entity, const given_code *to)
{
    for (int i = 0; i < to->needs.count; i++) {
        const given_need *need = &to->needs.items[i];
        if (given_held(to, need) && !given_at_hand(w, call, entity, need->of) && !given_row_binding(w, call, need->of, true, call->at)) return true;
    }
    return false;
}

// Whether a call `at` an entity names it once, and in what it is passed first: one worked out can be there
static bool given_once(const expr *entity, const given_code *to)
{
    int uses = 0;
    for (int i = 0; i < to->needs.count; i++) {
        const given_need *need = &to->needs.items[i];
        uses += !need->fixed && (need->kind == GIVEN_ENTITY || need->kind == GIVEN_ABOVE || need->kind == GIVEN_COMPONENT);
    }
    return uses == 1 && given_size(entity) <= GIVEN_COPIED;
}

// Whether what a call is passed may give the place its entity is read from another: whose it is, is worked out first
static bool given_moves(const expr *call, const expr *entity)
{
    while (given_is_cast(entity)) entity = entity->args.items[0];
    return entity->kind != E_NAME && entity->kind != E_THIS && given_passed_acts(call);
}

// The locals the `out`s of `e` declare: they are of the code around `all`, which `e` is now in
static void given_take_outs(expr *e, stmt *all)
{
    if (!e) return;
    if (e->out_local && !str_eq_c(e->out_local->name, "_")) {
        e->out_local->given_outside = true;
        vec_push(all->given_outs, e->out_local);
    }
    if (e->kind == E_BLOCK) {
        for (int i = 0; i < e->block->given_outs.count; i++) vec_push(all->given_outs, e->block->given_outs.items[i]);
        e->block->given_outs.count = 0;
    }
    given_take_outs(e->object, all);
    given_take_outs(e->cond, all);
    if (e->kind == E_SWITCH) return; // Each arm has its own
    given_take_outs(e->lhs, all);
    given_take_outs(e->rhs, all);
    for (int i = 0; i < e->args.count; i++) given_take_outs(e->args.items[i], all);
    for (int i = 0; i < e->inits.count; i++) given_take_outs(e->inits.items[i].value, all);
}

// `left = default;`, for each variable of the code's own that a call makes: NULL where there is none
static stmt *given_unmade(const expr *call)
{
    stmt *all = NULL;
    for (int i = 0; i < call->args.count; i++) {
        const expr *made = call->args.items[i];
        if (!made->is_out || made->out_local || (made->kind == E_NAME && str_eq_c(made->name, "_"))) continue;
        stmt *set = given_new_stmt(S_ASSIGN, call->at);
        set->op = T_ASSIGN;
        set->target = given_copy(made);
        set->target->is_out = false;
        set->value = given_new(E_DEFAULT, call->at);
        if (!all) all = given_new_stmt(S_BLOCK, call->at);
        vec_push(all->stmts, set);
    }
    return all;
}

static expr *given_there(given_walk *w, const expr *entity, const given_code *to);

// Into `all`, `s`, whose value is a call `at` an entity: run where the entity has what the call changes, and at a Maybe
// where it's there. Where it isn't run nothing the call is passed is worked out, and what it would have made with an `out`
// is the type's default, or at a Maybe what it was. True where it may not be run
static bool given_run_at(given_walk *w, stmt *all, stmt *s, expr *call, given_code *to)
{
    const expr *mark = given_marked(given_in(call)->entity), *entity = mark ? mark->args.items[0] : given_in(call)->entity;
    const bool maybe = mark && given_is_maybe(mark);
    given_exprs held = {0};
    given_call_at(w, call, to, given_in(call)->entity, &held);
    stmt *none = held.count && !maybe ? given_unmade(call) : NULL;
    if (none && s->kind != S_RETURN) {
        stmt *ran = given_new_stmt(S_VAR, s->at), *does = given_new_stmt(S_ASSIGN, s->at), *both = given_new_stmt(S_BLOCK, s->at);
        ran->name = given_name(w->code, "purrRan");
        ran->name_at = s->at;
        ran->is_mut = ran->read = true;
        ran->value = given_new(E_BOOL, s->at);
        does->op = T_ASSIGN;
        does->target = given_new_name(ran->name, s->at);
        does->value = given_new(E_BOOL, s->at);
        does->value->bool_value = true;
        vec_push(both->stmts, s);
        vec_push(both->stmts, does);
        s = both;
        stmt *unless = given_new_stmt(S_IF, s->at);
        unless->cond = given_new(E_UNARY, s->at);
        unless->cond->op = T_NOT;
        unless->cond->lhs = given_new_name(ran->name, s->at);
        unless->then_stmt = none;
        unless->given_unmade = true;
        none = unless;
        vec_push(all->stmts, ran);
    }
    s = given_in_edits(&held, s);
    if (maybe && !held.count) { // What it changes is the test, where it changes something
        stmt *asked = given_new_stmt(S_IF, s->at);
        asked->cond = given_there(w, entity, to);
        asked->then_stmt = given_new_stmt(S_BLOCK, s->at);
        vec_push(asked->then_stmt->stmts, s);
        s = asked;
    }
    vec_push(all->stmts, s);
    if (none) vec_push(all->stmts, none);
    return maybe || held.count;
}

// Whether what a function gives can be one side of a `?:`: no T?, no error and no task
static bool given_gives_plain(checker *c, const decl *fn)
{
    if (fn->is_async || fn->fails_name.len || (fn->return_type_ref && fn->return_type_ref->optional)) return false;
    decl *other, *d = lookup(c->prog, fn->unit, fn->return_type_name, NAME_TYPE, &other);
    return !d || d->kind != DECL_ALIAS || resolve_alias_type(c, d).kind != TY_OPTIONAL;
}

static bool given_outs(const expr *call)
{
    for (int i = 0; i < call->args.count; i++)
        if (call->args.items[i]->is_out) return true;
    return false;
}

// F(...) at entity where its value is used
static void given_call_value(given_walk *w, expr *e, given_code *to)
{
    const expr *mark = given_marked(given_in(e)->entity);
    const expr *of = mark ? mark->args.items[0] : given_in(e)->entity;
    const bool moves = given_moves(e, of), plain = given_plain(of) && !moves, maybe = mark && given_is_maybe(mark);
    if ((plain || (given_once(of, to) && !moves)) && !given_holds(w, e, of, to) && !maybe) {
        given_exprs none = {0};
        given_call_at(w, e, to, given_in(e)->entity, &none);
        return;
    }
    const bool generic = given_named_decl(to->code)->kind == DECL_GENERIC; // No function could be made of it that says its types
    const bool wraps = to->code->is_async || to->code->fails_name.len; // What it gives is more than its value
    const bool nothing = !wraps && str_eq_c(to->code->return_type_name, "void");
    if ((maybe || generic || ((plain || mark) && !wraps)) && !nothing) {
        expr *call = NEW(expr);
        *call = *e;
        if (plain && maybe && !given_holds(w, e, of, to) && given_gives_plain(w->c, to->code) && !given_outs(e)) {
            given_exprs none = {0}; // Has<C>(entity) ? F(...) : default
            given_call_at(w, call, to, given_in(call)->entity, &none);
            *e = *given_new(E_CONDITIONAL, call->at);
            e->cond = given_there(w, of, to);
            e->lhs = call;
            e->rhs = given_new(E_DEFAULT, call->at);
            return;
        }
        // The call in a block of its own, which leaves its value in a local: the default where the call isn't run
        const str said = given_name(w->code, "purrSaid");
        stmt *value = given_new_stmt(S_VAR, e->at), *set = given_new_stmt(S_ASSIGN, e->at), *all = given_new_stmt(S_BLOCK, e->at);
        given_take_outs(call, all);
        value->name = said;
        value->name_at = e->at;
        value->is_mut = value->typed = value->read = true;
        value->value = given_new(E_DEFAULT, e->at);
        given_of(value->value)->fine = true;
        value->given_said = true;
        if (!plain) { // What's worked out is, once, before the rest
            stmt *whose = given_new_stmt(S_VAR, e->at);
            whose->name = given_name(w->code, "purrWhose");
            whose->name_at = e->at;
            whose->value = (expr *)of;
            whose->value->maybe = maybe;
            whose->read = true;
            vec_push(all->stmts, whose);
            expr *name = given_new_name(whose->name, e->at);
            if (mark) given_in(call)->entity->args.items[0] = name;
            else given_of(call)->entity = name;
        }
        set->op = T_ASSIGN;
        set->target = given_new_name(said, e->at);
        set->value = call;
        vec_push(all->stmts, value);
        for (int i = 0; maybe && i < call->args.count; i++)
            if (call->args.items[i]->is_out && !call->args.items[i]->out_local) vec_push(all->given_sets, call->args.items[i]);
        (void)given_run_at(w, all, set, call, to);
        *e = *given_new(E_BLOCK, call->at);
        given_of(e)->gives = to->code;
        e->block = all;
        e->lhs = given_new_name(said, call->at);
        return;
    }
    const decl *made = given_wrapper(w, to, mark);
    const decl *whose = given_type_of(w->c, to);
    expr *entity = whose ? given_as(w, of, whose) : (expr *)of;
    e->kind = E_CALL;
    e->object = NULL;
    e->name = given_text(w->c, w->code->code->unit, made, NAME_FUNCTION);
    given_of(e)->entity = NULL;
    given_of(e)->callee = made->given_code;
    given_of(e)->sure = true;
    given_put(e, &entity, 1);
    given_call_here(w, e, made->given_code);
}

// ---------------------------------------------------------------------------
// What a loop's rows read once their component was changed

static bool given_names_member(const expr *place, const str member)
{
    for (; place->kind == E_MEMBER; place = place->object)
        if (str_eq(place->member, member)) return true;
    return false;
}

// The component a name of this code's holds, or NULL
static const decl *given_held_by(const given_walk *w, const str name)
{
    for (int i = w->held.count - 1; i >= 0; i--)
        if (str_eq(w->held.items[i], name)) return w->held_of.items[i];
    for (int i = 0; i < w->code->needs.count; i++) {
        const given_need *need = &w->code->needs.items[i];
        if (need->kind == GIVEN_COMPONENT && str_eq(need->as.name, name)) return need->of;
    }
    return NULL;
}

// `member` where it's a field of `component`'s, and nothing for a property, which may be of any of them
static str given_field(const decl *component, const str member)
{
    for (int i = 0; component && i < component->fields.count; i++)
        if (str_eq(component->fields.items[i].name, member)) return member;
    return (str){0};
}

static bool given_changed_in(const given_changed_list *all, const int count, const decl *component, const str member)
{
    const str field = given_field(component, member);
    for (int i = 0; i < count; i++) {
        const given_change *change = &all->items[i];
        if ((!change->of || change->of == component) && (!field.len || !change->field.len || str_eq(change->field, field))) return true;
    }
    return false;
}

static void given_note_change(given_changed_list *all, const given_change change)
{
    for (int i = 0; i < all->count; i++) {
        const given_change *had = &all->items[i];
        if ((!had->of || had->of == change.of) && (!had->field.len || str_eq(had->field, change.field))) return;
    }
    vec_push(*all, change);
}

// Whether `own`, a component of its entity that the code only reads, or its field `field`, may not be what it was as the
// code began: `count` of the walk's changes came before, and `mine` of those to what it's handed, which may be of its
// entity too
static bool given_own_changed(const given_walk *w, const given_need *own, const str field, const int count, const int mine)
{
    if (own->kind != GIVEN_COMPONENT || own->fixed || own->as.mode != PARAM_READ) return false;
    return own->stale || given_changed_in(&w->own, count, own->of, field) || given_changed_in(&w->mine, mine, own->of, field);
}

// ...as it is now, through the World
static const expr *given_uncast(const expr *e);
static expr *given_own_now(given_walk *w, const given_need *own, const loc at)
{
    decl *d = w->code->code;
    for (int i = 0; i < d->params.count; i++)
        if (str_eq(d->params.items[i].name, own->as.name)) d->params.items[i].given_reread = true;
    const given_need entity = {.kind = GIVEN_ENTITY};
    const given_need *mine = d->kind == DECL_SYSTEM ? NULL : given_find(w->code, &entity);
    for (int i = w->held.count - 1; i >= 0; i--) { // In an Edit of the entity's own, it's what that holds
        const expr *whose = given_uncast(w->held_at.items[i]);
        if (w->held_of.items[i] == own->of && (mine ? whose->kind == E_NAME && str_eq(whose->name, mine->as.name) : whose->kind == E_THIS))
            return given_new_name(w->held.items[i], at);
    }
    return given_get_again(w, own->of, mine ? given_new_name(mine->as.name, at) : given_new(E_THIS, at));
}

// `unit`, a component of its entity that the code only reads, of which it reads the field `field` or the whole. The
// parameter is a copy, as the entity was when the code began: where the code or what it calls may have changed that
// component through the World since, of this very entity for all it knows, it's read there
static bool given_own_read(given_walk *w, expr *e, const str field)
{
    if (!e || e->kind != E_NAME || w->mode == GIVEN_COLLECT) return false;
    const given_need *own = given_own_named(w, e->name);
    if (!own || !given_own_changed(w, own, field, w->own.count, w->mine.count)) return false;
    if (w->mode == GIVEN_ASK) w->code->reads_again = true;
    if (w->mode == GIVEN_WRITE) *e = *given_own_now(w, own, e->at);
    return true;
}

// ...and as a call `e` of `to` for the entity is given it
static void given_ask_passed(given_walk *w, const expr *e, const given_code *to)
{
    if (w->mode != GIVEN_ASK || given_in(e)->entity || to->code->is_async) return;
    for (int i = 0; i < to->needs.count; i++) {
        given_need *need = &to->needs.items[i], *had = need->fixed || need->kind != GIVEN_COMPONENT ? NULL : given_find(w->code, need);
        if (!had || !given_own_changed(w, had, (str){0}, w->own_before, w->mine_before)) continue;
        if (!need->tasked) w->code->reads_again = true;
        else if (!need->stale) need->stale = w->found_stale = true;
    }
}

static const expr *given_uncast(const expr *e);

// What an Edit around here is of was named by a place that something is now done to: `place` itself, or the `field` of some
// entity's `component`, or any of its fields. The name may be another entity's from here on
static void given_moved(given_walk *w, const expr *place, const decl *component, const str field)
{
    w->moves++;
    const expr *root = place ? chain_root(place) : NULL;
    for (int i = 0; i < w->held.count; i++) {
        const expr *at = given_uncast(w->held_at.items[i]), *from = chain_root(at);
        if (w->held_moved.items[i] || from->kind != E_NAME) continue;
        bool moved;
        if (place) { // A name that isn't `mut` stays what it is, and so does what is reached through it
            bool assigned = false;
            for (int k = 0; k < w->code->assigned.count && !assigned; k++) assigned = str_eq(w->code->assigned.items[k], from->name);
            moved = assigned && root->kind == E_NAME && str_eq(root->name, from->name)
                && (place->kind != E_MEMBER || given_names_member(at, place->member));
        } else {
            const decl *of = given_held_by(w, from->name);
            moved = at->kind == E_MEMBER && (!of || of == component) && !given_is_row(w, at) && (!field.len || given_names_member(at, field));
        }
        if (moved) w->held_moved.items[i] = w->moves;
    }
}

static void given_changed(given_walk *w, const decl *component, const str member)
{
    const str field = given_field(component, member);
    if (w->mode == GIVEN_COLLECT) given_changes(w->code, component);
    given_moved(w, NULL, component, field);
    const given_change change = {component, field};
    given_note_change(&w->own, change);
    for (int i = 0; i < w->rows.count; i++) given_note_change(&w->rows.items[i].changed, change);
}

static bool given_reads_changed(const given_row *row, const decl *component, const str field)
{
    return given_changed_in(&row->changed, row->changed.count, component, field);
}

// `row.unit`, a read of a row's component, of its field `field` or whole: through the World where the loop may have
// changed it since it came to the row, so that it's what the entity holds now
static bool given_row_read(given_walk *w, expr *e, const str field)
{
    if (!e || e->kind != E_MEMBER || !e->object || e->object->kind != E_NAME) return false;
    for (int i = w->rows.count - 1; i >= 0; i--) {
        const given_row *row = &w->rows.items[i];
        if (!str_eq(row->name, e->object->name)) continue;
        for (int k = 0; k < row->query->parts.count; k++) {
            param *p = &row->query->as.query.items[k];
            const decl *of = row->query->parts.items[k];
            if (p->mode != PARAM_READ || p->previous || p->verified || !str_eq(p->name, e->member)) continue;
            if (w->mode != GIVEN_WRITE || !of || !given_reads_changed(row, of, field)) {
                p->given_kept |= w->mode == GIVEN_WRITE;
                return true;
            }
            p->given_reread = true;
            for (int h = w->held.count - 1; h >= 0; h--) { // In an Edit of the row's own, it's what that holds
                const expr *at = w->held_at.items[h];
                if (w->held_of.items[h] != of || at->kind != E_MEMBER || !str_eq_c(at->member, "entity")
                    || at->object->kind != E_NAME || !str_eq(at->object->name, row->name)) continue;
                *e = *given_new_name(w->held.items[h], e->at);
                return true;
            }
            expr *entity = given_new(E_MEMBER, e->at);
            entity->object = e->object;
            entity->member = str_from("entity");
            const expr *now = given_get_again(w, of, entity);
            *e = *now;
            return true;
        }
        return false;
    }
    return false;
}

// Something is done to a place: what an Edit around holds may be changed by it, or what the code has to change
static void given_mine_changed(given_walk *w, const expr *place, str member);
static void given_place_changed(given_walk *w, const expr *place)
{
    if (place) given_moved(w, place, NULL, (str){0});
    str field = {0};
    for (; place && (place->kind == E_MEMBER || place->kind == E_INDEX); place = place->object)
        if (place->kind == E_MEMBER) field = place->member;
    if (!place || place->kind != E_NAME) return;
    for (int i = w->held.count - 1; i >= 0; i--) {
        if (!str_eq(w->held.items[i], place->name)) continue;
        given_changed(w, w->held_of.items[i], field);
        return;
    }
    if (w->code->handed.count) given_mine_changed(w, place, field);
}

static bool given_is_world(const given_walk *w, const expr *name)
{
    for (int i = 0; name->kind == E_NAME && i < w->code->needs.count; i++) {
        const given_need *need = &w->code->needs.items[i];
        if (need->kind == GIVEN_WORLD && str_eq(need->as.name, name->name)) return true;
    }
    return false;
}

// Whether a call of what isn't found by its name (a struct's method, a function kept in a local) is passed the World, which
// it may change anything through
static bool given_takes_world(const given_walk *w, const expr *call)
{
    for (int i = 0; i < call->args.count; i++) {
        const expr *arg = call->args.items[i];
        for (int k = 0; arg->kind == E_NAME && k < w->code->needs.count; k++) {
            const given_need *need = &w->code->needs.items[k];
            if (need->kind == GIVEN_WORLD && need->as.mode == PARAM_MUT && str_eq(need->as.name, arg->name)) return true;
        }
    }
    return false;
}

// The component a method of the World is of (`world.Get<Unit>(one)`), or NULL
static decl *given_world_of(const given_walk *w, const expr *e)
{
    if (e->kind != E_METHOD || !e->type_arg.len || e->object->kind != E_NAME) return NULL;
    return given_is_world(w, e->object) ? given_type_named(w->c, w->code->code->unit, e->type_arg) : NULL;
}

// The component of world.Edit<C>(...) and world.Set<C>(...)
static decl *given_world_change(given_walk *w, const expr *e)
{
    if (e->kind != E_METHOD || (!str_eq_c(e->name, "Edit") && !str_eq_c(e->name, "Set"))) return NULL;
    return given_world_of(w, e);
}

// world.Get<C>(...) and world.GetPrevious<C>(...)
static bool given_reads_component(const given_walk *w, const expr *e)
{
    return e->kind == E_METHOD && (str_eq_c(e->name, "Get") || str_eq_c(e->name, "GetPrevious")) && given_world_of(w, e);
}

// ---------------------------------------------------------------------------
// Going through a body

static void given_block(given_walk *w, stmt **s)
{
    if (*s) *s = given_stmt(w, *s);
}

// Whether a call may change what its argument names: a function's says so once the calls are known, the World's own methods never
static bool given_may_change(const given_walk *w, const expr *call, const int i)
{
    const expr *arg = call->args.items[i];
    if (arg->is_out) return true;
    if (call->kind == E_METHOD) return !given_is_world(w, call->object);
    const decl *to = given_in(call)->callee ? given_in(call)->callee->code : NULL;
    if (!to || call->arg_names.count || i + to->given_count >= to->params.count) return true;
    return to->params.items[i + to->given_count].mode == PARAM_MUT;
}

static void given_children(given_walk *w, expr *e)
{
    given_keep_query(w, e->object);
    if (!e->object || e->object->kind != E_NAME) given_expr(w, e->object); // (A name before a dot is no function's)
    given_expr(w, given_in(e)->entity);
    given_expr(w, e->cond);
    given_expr(w, e->lhs);
    given_expr(w, e->rhs);
    if (e->kind == E_SWITCH) {
        for (int i = 0; i < e->inits.count; i++) {
            given_expr(w, e->inits.items[i].value);
            if (i < e->args.count) given_expr(w, e->args.items[i]);
        }
        return;
    }
    // Task.CancelAll(entity, F) and Task.Count name F's tasks: it's called by neither, and needs nothing there
    const bool names_tasks = e->kind == E_METHOD && e->object->kind == E_NAME && str_eq_c(e->object->name, "Task") && !given_named(w->code, e->object->name);
    for (int i = 0; i < e->args.count; i++) {
        if (names_tasks && i == 1) continue;
        const bool starts = given_in(e)->callee && given_in(e)->callee->code->is_async && given_own_named(w, e->args.items[i]->kind == E_NAME ? e->args.items[i]->name : (str){0});
        if (!starts) given_expr(w, e->args.items[i]); // (A task takes its entity's own component itself: given_call_here)
    }
    const int own = w->own.count, mine = w->mine.count; // (What a call changes of what it's passed, it changes once that's all passed)
    for (int i = 0; i < e->args.count; i++) {
        if (names_tasks && i == 1) continue;
        if ((e->kind == E_CALL || e->kind == E_METHOD) && given_may_change(w, e, i)) given_place_changed(w, e->args.items[i]);
    }
    for (int i = 0; i < e->inits.count; i++) given_expr(w, e->inits.items[i].value);
    given_expr(w, e->priority_arg);
    given_expr(w, e->lambda_body);
    w->own_before = own;
    w->mine_before = mine;
}

// The entity that is asked for as one with a component: `one` of Entity<Unit>(one)
static const expr *given_uncast(const expr *e)
{
    const expr *mark = given_marked(e);
    if (mark) e = mark->args.items[0];
    while (given_is_cast(e)) e = e->args.items[0];
    return e;
}

static const char *given_what(const given_need *need)
{
    sb said = {0};
    if (need->kind == GIVEN_ENTITY) sb_put(&said, "the entity it is of");
    else if (need->kind == GIVEN_COMPONENT) sb_printf(&said, "the " STR_FMT " of the entity it is of", STR_ARG(need->of->name));
    else if (need->kind == GIVEN_QUERY) sb_put(&said, "a query");
    else sb_printf(&said, "the " STR_FMT, STR_ARG(need->as.type_name));
    return said.data;
}

// ...and as anyone's who writes no Purr
static const char *given_whose(const given_need *need)
{
    if (need->kind == GIVEN_DEVICES) return "the devices";
    if (need->kind != GIVEN_SHARED) return "the match's entities";
    if (need->of && need->of->kind == DECL_INPUT) return "a player's input or camera";
    return need->as.type_name.len && str_eq_c(need->as.type_name, "Time") ? "the match's time" : "the match's state";
}

// A call for an entity as it was reads its components of then, and nothing else could be of then
static void given_refuse_previous(expr *call, const given_code *to)
{
    if (!given_is_previous(given_in(call)->entity)) return;
    for (int i = 0; i < to->needs.count; i++) {
        const given_need *need = &to->needs.items[i];
        const bool changes = given_held(to, need);
        if (need->fixed || !(changes || need->kind == GIVEN_ABOVE || (need->kind == GIVEN_ENTITY && to->code->dispatch.count))) continue;
        diag_error_rule(given_in(call)->entity->at, "'" STR_FMT "' %s, so it can't be called for an entity as it was", STR_ARG(to->code->name),
                   changes ? need->as.mode == PARAM_MUT ? "changes what it's given" : "starts a task for its entity" : need->kind == GIVEN_ABOVE ? "asks where its entity is in the world" : "picks a function by its entity's components");
        diag_note("call it for the entity as it is, or read what you need with 'world.GetPrevious<...>(entity)'");
        given_of(call)->entity = given_in(call)->entity->args.items[0]; // As if it said so: nothing more is wrong with it
        return;
    }
}

// What a Get or a TryGet gave is a copy, and what a call changes of that nobody sees
static void given_refuse_copy(const given_walk *w, expr *call, const given_code *to)
{
    const decl *with = given_with(call);
    bool copy = false, changes = false;
    for (int i = 0; with && i < w->code->got.count; i++) copy |= str_eq(w->code->got.items[i], given_in(call)->held->name);
    for (int i = 0; copy && i < w->held.count; i++) copy = !str_eq(w->held.items[i], given_in(call)->held->name);
    for (int i = 0; copy && i < to->needs.count; i++) changes |= given_held(to, &to->needs.items[i]) && to->needs.items[i].of == with;
    if (!changes) return;
    diag_error_rule(given_in(call)->held->at, "'" STR_FMT "' changes the " STR_FMT " it's given, and '" STR_FMT "' is a copy of it", STR_ARG(to->code->name),
               STR_ARG(with->name), STR_ARG(given_in(call)->held->name));
    diag_note("leave out 'with " STR_FMT "', and the entity's own is changed", STR_ARG(given_in(call)->held->name));
    if (given_in(call)->entity) given_of(call)->held = NULL;
}

static bool given_is_view_time(const given_need *need) { return need->kind == GIVEN_SHARED && str_eq_c(need->as.type_name, "ViewTime"); }

static bool given_is_input(const given_need *need)
{
    return need->kind == GIVEN_DEVICES || (need->kind == GIVEN_SHARED && need->of && need->of->kind == DECL_INPUT);
}

// The input and ViewTime a system has are those of the player who owns its entity, and a call for another entity would
// read them as that one's
static void given_refuse_owners(given_walk *w, const expr *call, const given_code *to)
{
    const decl *here = w->code->code;
    if (given_in(call)->entity->kind == E_THIS || here->dispatch.count || here->given_made) return; // (Said where those are called)
    for (int i = 0; i < to->needs.count; i++) {
        const given_need *need = &to->needs.items[i];
        const bool seen = given_is_view_time(need);
        if (need->fixed || !(seen || given_is_input(need))) continue;
        const char *what = diag_host_of(call->at) == DIAG_HOST_PURR ? given_what(need)
            : seen ? "the world as its player saw it" : "its player's input";
        if (given_in(call)->case_of && w->said.line == call->at.line && w->said.col == call->at.col) return; // Of another of its cases
        w->said = call->at;
        diag_error_host(call->at, HW_GIVEN_OWNERS, STR_ARG(given_in(call)->case_of ? given_in(call)->case_of->name : to->code->name), what);
        diag_note_host(call->at, HW_GIVEN_OWNERS_NOTE);
        return;
    }
}

// Which component the name in `F(...) at entity with bag` holds: a parameter's, what a Get or a TryGet gave, or an Edit's
// around here
static void given_find_with(given_walk *w, expr *call)
{
    const str name = given_in(call)->held->name;
    decl **const of = &given_of(given_in(call)->held)->gives;
    for (int i = w->held.count - 1; !*of && i >= 0; i--)
        if (str_eq(w->held.items[i], name)) *of = w->held_of.items[i];
    for (int i = w->code->got.count - 1; !*of && i >= 0; i--)
        if (str_eq(w->code->got.items[i], name)) *of = w->code->got_of.items[i];
    for (int i = 0; !*of && i < w->code->code->params.count; i++) {
        const param *p = &w->code->code->params.items[i];
        if (str_eq(p->name, name)) *of = given_type_named(w->c, w->code->code->unit, p->type_name);
    }
    if (*of && (*of)->kind == DECL_COMPONENT) return;
    *of = NULL;
    diag_error_purr(given_in(call)->held->at, "'" STR_FMT "' is no component this code has", STR_ARG(name));
    diag_note("after 'with' comes the name of a parameter, of what 'world.Get' or 'world.TryGet' gave or of what a 'world.Edit' holds: the component "
              "that entity has");
}

static void given_note_name(given_walk *w, const str name)
{
    if (w->mode == GIVEN_COLLECT && name.len && !given_named(w->code, name)) vec_push(w->code->names, name);
}

// What the code comes to need as it's walked. The rows' queries are among what it is given, which moves as it grows
static void given_rows_moved(given_walk *w, const given_need *had)
{
    for (int i = 0; i < w->rows.count; i++) w->rows.items[i].query = w->code->needs.items + (w->rows.items[i].query - had);
}

static void given_add_here(given_walk *w, const given_need *need, const loc at)
{
    const given_need *const had = w->code->needs.items;
    given_add(w->code, need, at);
    given_rows_moved(w, had);
}

static bool given_calls_nothing(const expr *e);
#include "given_handed.inc"

// ---------------------------------------------------------------------------
// A dispatch called `at` a loop's row

// One of the cases a call at a row comes to: whether the row's entity has the component (none: it runs), and the call
typedef struct given_open {
    expr *has;
    expr *call;
} given_open;

typedef VEC(given_open) given_opened;

// The cases of a dispatch called `at row.entity`, to be written at the call: each is given what the row has at hand, where
// the dispatch itself, which is told whose alone, asks the World for it. None for any other call
static given_opened given_cases_at(given_walk *w, const expr *e)
{
    given_opened all = {0};
    const expr *at = given_in(e)->entity;
    if (w->mode != GIVEN_COLLECT || !at || at->kind != E_MEMBER || !str_eq_c(at->member, "entity") || at->object->kind != E_NAME) return all;
    int of = -1;
    for (int i = w->rows.count - 1; i >= 0 && of < 0; i--)
        if (str_eq(w->rows.items[i].name, at->object->name)) of = i;
    given_codes may = {0};
    given_code *const to = of < 0 ? NULL : given_callee(w->c, w->code, e, &may);
    if (!to || !to->code->dispatch.count || to->code->dispatch.count > GIVEN_CASES || str_starts_with_c(to->code->return_type_name, "Task")) return all;
    const decl *const fn = to->code;
    if (e->arg_names.count || e->args.count != fn->params.count) return all;
    int size = 0;
    for (int i = 0; i < e->args.count; i++) size += given_size(e->args.items[i]);
    if (size > GIVEN_COPIED) return all;
    decl *runs[GIVEN_CASES], *component[GIVEN_CASES];
    int count = 0;
    bool asks = false;
    for (int i = 0; i < fn->dispatch.count; i++) {
        const dispatch_case *one = &fn->dispatch.items[i];
        decl *has = one->component.len ? given_type_named(w->c, fn->unit, one->component) : NULL, *other;
        decl *const run = lookup(w->c->prog, fn->unit, one->function->name, NAME_FUNCTION, &other);
        if (!run || !run->given_code || run->given_code->alike.count || run->params.count != fn->params.count || (one->component.len && !has)) return all; // (Said where it's declared)
        const bool rest = i == fn->dispatch.count - 1; // Whatever it's for: none of the others were
        bool never = false, always = rest;
        const given_need *const query = w->rows.items[of].query;
        for (int k = 0; !rest && k < query->parts.count; k++) {
            if (query->parts.items[k] != has) continue;
            never |= query->as.query.items[k].mode == PARAM_WITHOUT;
            always |= query->as.query.items[k].mode != PARAM_WITHOUT;
        }
        if (never) continue;
        component[count] = always ? NULL : has;
        runs[count++] = run;
        asks |= !always;
        if (always) break;
    }
    if (asks) {
        const given_need world = {.kind = GIVEN_WORLD, .asks = w->code->code, .as = {.mode = PARAM_READ, .type_name = str_from("World"), .name = str_from("purrWorld")}};
        given_add_here(w, &world, e->at);
    }
    for (int i = 0; i < count; i++) {
        given_open one = {.call = given_copy(e)};
        one.call->kind = E_CALL;
        one.call->object = NULL;
        one.call->name = given_text(w->c, w->code->code->unit, runs[i], NAME_FUNCTION);
        given_of(one.call)->entity = given_copy(at);
        given_of(one.call)->case_of = fn;
        if (component[i]) one.has = given_world_call(w, "Has", component[i], given_copy(at));
        vec_push(all, one);
    }
    return all;
}

// world.ParentToWorld(self), ParentTurn and ParentFlips in a function, of the entity it's given: its caller hands it that,
// where nothing the function or what it calls does to a Transform through the World could change it on the way. True
// where that's written
static bool given_above_own(given_walk *w, expr *e)
{
    if (e->kind != E_METHOD || !reads_above_alone(e->name) || e->args.count != 1 || !given_is_world(w, e->object)
        || e->args.items[0]->kind != E_NAME || !given_function(w->code->code)) return false;
    int which = 0;
    while (!str_eq_c(e->name, GIVEN_ABOVES[which].call)) which++;
    if (w->code->code->is_async) return false; // (What was above it as the task started may have moved since)
    const given_need *own = NULL;
    for (int i = 0; i < w->code->needs.count && !own; i++) {
        const given_need *need = &w->code->needs.items[i];
        if (need->kind == GIVEN_ENTITY && !need->fixed && str_eq(need->as.name, e->args.items[0]->name)) own = need;
    }
    if (!own) return false;
    const given_need above = {.kind = GIVEN_ABOVE, .above = which, .asks = w->code->code, .at = e->at, .as = {.mode = PARAM_READ, .type_name = str_from(GIVEN_ABOVES[which].type),
                              .at = e->at, .type_at = e->at, .type_qual_at = e->at, .name_at = e->at, .given = true, .function_param = true}};
    if (w->mode == GIVEN_COLLECT) {
        given_need made = above;
        if (given_find(w->code, &above)) return false;
        made.as.name = given_name(w->code, GIVEN_ABOVES[which].name);
        given_add_here(w, &made, e->at);
        return false;
    }
    const given_need *had = given_find(w->code, &above);
    if (given_may_set(w->code, w->c->prog->transform)) return false;
    if (w->mode != GIVEN_WRITE || !had) return false;
    *e = *given_new_name(had->as.name, e->at);
    return true;
}

static void given_edits(given_walk *w, expr *e, bool statement);
static void given_value_here(given_walk *w, expr *e, const bool statement)
{
    if (w->mode == GIVEN_COLLECT) given_edits(w, e, false);
    const given_opened cases = e->kind == E_CALL || e->kind == E_METHOD ? given_cases_at(w, e) : (given_opened){0};
    if (cases.count) { // Has<C>(row.entity) ? F(...) at row.entity : ...
        expr *all = cases.items[cases.count - 1].call;
        for (int i = cases.count - 2; i >= 0; i--) {
            expr *test = given_new(E_CONDITIONAL, e->at);
            test->cond = cases.items[i].has;
            test->lhs = cases.items[i].call;
            test->rhs = all;
            all = test;
        }
        *e = *all;
    }
    if (e->kind == E_NAME) given_function_value(w, e);
    given_keep_row(w, e);
    if (e->kind == E_MEMBER && given_row_read(w, e->object, e->member)) return;
    if (given_row_read(w, e, (str){0})) return;
    if (e->kind == E_MEMBER && given_own_read(w, e->object, e->member)) return;
    if (given_own_read(w, e, (str){0})) return;
    if (e->kind == E_METHOD) (void)given_own_read(w, e->object, (str){0});
    const int own = w->own.count, mine = w->mine.count;
    if (e->kind == E_MEMBER && given_handed_read(w, e, e->object, e->member, own, mine)) return;
    if (given_handed_read(w, e, e, (str){0}, own, mine)) return;
    if (e->kind == E_METHOD) (void)given_handed_read(w, e->object, e->object, (str){0}, own, mine);
    if (e->out_local) given_note_name(w, e->out_local->name);
    if (w->mode == GIVEN_COLLECT && e->kind == E_METHOD && str_eq_c(e->name, "TryGet") && e->args.count == 2 && e->args.items[1]->out_local) {
        decl *component = given_world_of(w, e);
        if (component) {
            vec_push(w->code->got, e->args.items[1]->out_local->name);
            vec_push(w->code->got_of, component);
            vec_push(w->code->got_at, e->args.items[0]);
        }
    }
    if (e->binding) given_note_name(w, e->binding->name);
    for (int i = 0; i < e->lambda_params.count; i++) given_note_name(w, e->lambda_params.items[i].name);
    if (given_above_own(w, e)) return;
    given_children(w, e);
    if (e->kind == E_STEP) given_place_changed(w, e->lhs);
    if (e->kind == E_METHOD) given_place_changed(w, e->object); // list.Add(one), or a `mut` method of its own
    if (e->kind == E_CALL || e->kind == E_METHOD) {
        given_code *to = given_in(e)->callee;
        if (w->mode == GIVEN_COLLECT) {
            vec_push(w->code->calls, e);
            if (given_in(e)->held) {
                given_find_with(w, e);
                given_note_whose(w, given_in(e)->held);
            }
            for (int i = 0; i < e->args.count; i++) given_note_whose(w, e->args.items[i]);
            const expr *whose = given_in(e)->entity && given_is_previous(given_in(e)->entity) ? given_in(e)->entity->args.items[0] : given_in(e)->entity;
            const expr *row = whose && whose->kind == E_MEMBER && str_eq_c(whose->member, "entity") ? whose->object : NULL;
            for (int i = w->rows.count - 1; row && row->kind == E_NAME && i >= 0; i--) {
                if (!str_eq(w->rows.items[i].name, row->name)) continue;
                given_of(e)->row = (int)(w->rows.items[i].query - w->code->needs.items) + 1;
                break;
            }
        }
        w->call_moves = w->moves;
        const int before = w->own_before, mine_before = w->mine_before; // (given_children)
        for (int i = 0; e->kind == E_CALL && i < w->code->run.count && given_named(w->code, e->name); i++) given_changed(w, w->code->run.items[i], (str){0});
        if (to) given_ask_passed(w, e, to);
        else if (w->mode != GIVEN_COLLECT && given_takes_world(w, e)) given_changed(w, NULL, (str){0}); // (As given_collect has it)
        for (int i = 0; to && i < to->changes.count; i++) given_changed(w, to->changes.items[i], (str){0});
        for (int i = 0; to && (given_in(e)->entity || given_in(e)->held) && i < to->needs.count; i++) {
            const given_need *need = &to->needs.items[i];
            if (need->kind != GIVEN_COMPONENT || need->fixed || need->as.mode != PARAM_MUT) continue;
            if (given_in(e)->held && need->of == given_with(e)) given_place_changed(w, given_in(e)->held); // As a line that changes it does
            else if (given_in(e)->entity) given_changed(w, need->of, (str){0});
        }
        for (int i = 0; to && w->code->handed.count && !given_in(e)->entity && i < to->needs.count; i++) { // ...and of this code's own
            const given_need *need = &to->needs.items[i];
            const given_change change = {.of = need->of};
            if (need->kind == GIVEN_COMPONENT && !need->fixed && need->as.mode == PARAM_MUT) given_note_change(&w->mine, change);
        }
        if (given_in(e)->held && w->mode == GIVEN_ASK) { // What the call is given of it, as it's passed (given_call_here)
            expr *held = given_new_name(given_in(e)->held->name, e->at);
            (void)given_handed_read(w, held, held, (str){0}, before, mine_before);
        }
        if (to && w->mode == GIVEN_WRITE && given_in(e)->held) given_refuse_copy(w, e, to);
        if (to && w->mode == GIVEN_WRITE && given_in(e)->entity) {
            given_refuse_previous(e, to);
            given_refuse_owners(w, e, to);
        }
        w->own_before = before;
        w->mine_before = mine_before;
        if (to && w->mode == GIVEN_WRITE && !statement) {
            if (given_in(e)->entity) given_call_value(w, e, to);
            else given_call_here(w, e, to);
            if (e->kind == E_BLOCK) return; // Written whole
        }
    }
    decl *component = given_world_change(w, e);
    if (!e->block) {
        if (component) given_changed(w, component, (str){0}); // Set
        return;
    }
    const bool holds = component && str_eq_c(e->name, "Edit") && e->args.count == 2 && e->args.items[1]->kind == E_NAME;
    if (holds) {
        given_note_name(w, e->args.items[1]->name);
        if (w->mode == GIVEN_COLLECT) given_changes(w->code, component);
        vec_push(w->held, e->args.items[1]->name);
        vec_push(w->held_of, component);
        const expr *mark = given_marked(e->args.items[0]); // `Edit<Unit>(Maybe(target), held)` holds target's
        vec_push(w->held_at, mark ? mark->args.items[0] : e->args.items[0]);
        vec_push(w->held_moved, 0);
        vec_push(w->held_named, ((str){0}));
    }
    if (!holds) given_scan(w, e->block); // What a call is handed to run, it may run again
    given_block(w, &e->block);
    if (holds) {
        const str named = w->held_named.items[--w->held_named.count];
        w->held.count--;
        w->held_of.count--;
        w->held_at.count--;
        w->held_moved.count--;
        if (named.len) { // Something in it says whose this is, and what says it says it once
            const expr *mark = given_marked(e->args.items[0]);
            expr **of = mark ? &((expr *)mark)->args.items[0] : &e->args.items[0];
            stmt *whose = given_new_stmt(S_VAR, (*of)->at);
            whose->name = named;
            whose->name_at = (*of)->at;
            whose->value = *of;
            whose->value->maybe = mark && given_is_maybe(mark);
            whose->read = true;
            vec_push(w->before, whose);
            *of = given_new_name(named, whose->at);
        }
    }
}

// The call `e` in the Edits `held`, with `all` before them where they're in the middle of a line, and what it gives after
// them, unless nothing asks for that. `fn`: what it calls. Gives the call itself, which `e` no longer is
static expr *given_edit(given_walk *w, expr *e, decl *fn, const given_exprs *held, stmt *all, const bool statement)
{
    const given_need world = {.kind = GIVEN_WORLD, .asks = w->code->code, .as = {.mode = PARAM_MUT, .type_name = str_from("World"), .name = str_from("purrWorld")}};
    given_add(w->code, &world, e->at);
    expr *call = NEW(expr);
    *call = *e;
    stmt *run = given_run(call);
    if (statement) {
        *e = *given_in_edits(held, run)->value;
        return call;
    }
    if (!all) all = given_new_stmt(S_BLOCK, e->at);
    stmt *said = given_new_stmt(S_VAR, e->at);
    said->name = given_name(w->code, "purrSaid");
    said->name_at = e->at;
    said->is_mut = said->typed = said->read = said->given_said = true;
    said->value = given_new(E_DEFAULT, e->at);
    vec_push(all->stmts, said);
    run->kind = S_ASSIGN;
    run->op = T_ASSIGN;
    run->target = given_new_name(said->name, e->at);
    vec_push(all->stmts, given_in_edits(held, run));
    *e = *given_new(E_BLOCK, call->at);
    given_of(e)->gives = fn;
    e->block = all;
    e->lhs = given_new_name(said->name, call->at);
    return call;
}

// Whether what `e` starts at is another entity's component: world.Get<C>(one).hp
static bool given_of_other(given_walk *w, const expr *e)
{
    while (e->kind == E_MEMBER || e->kind == E_INDEX) e = e->object;
    return given_reads_component(w, e) && str_eq_c(e->name, "Get");
}

// The function `e` calls, or one of those it may be of where all take and give the same: NULL where they don't, and the
// call is to be told apart (given_must_pick)
static const given_code *given_alike(given_walk *w, expr *e)
{
    given_codes may = {0};
    const given_code *to = given_callee(w->c, w->code, e, &may);
    if (!to && may.count) to = may.items[0];
    for (int i = 1; i < may.count; i++) {
        const decl *a = may.items[0]->code, *b = may.items[i]->code;
        bool same = a->params.count == b->params.count && str_eq(a->return_type_name, b->return_type_name);
        for (int k = 0; same && k < a->params.count; k++) same = a->params.items[k].mode == b->params.items[k].mode;
        if (same) continue;
        given_of(e)->apart = true;
        return NULL;
    }
    return to;
}

// F(world.Get<C>(one).hp), whose function changes what it's handed: a part of another entity's, so the call goes in an
// Edit of that, as a line that changes it does. `statement`: nothing asks for its value
static void given_edits(given_walk *w, expr *e, const bool statement)
{
    bool other = false;
    for (int i = 0; e->kind == E_CALL && !e->arg_names.count && i < e->args.count; i++) other |= given_of_other(w, e->args.items[i]);
    const given_code *to = other ? given_alike(w, e) : NULL;
    given_exprs held = {0};
    stmt *all = given_new_stmt(S_BLOCK, e->at);
    for (int i = 0; to && i < e->args.count && i < to->code->params.count; i++) {
        const expr *got = e->args.items[i];
        while (got->kind == E_MEMBER || got->kind == E_INDEX) got = got->object;
        if (to->code->params.items[i].mode != PARAM_MUT || !given_of_other(w, got)) continue;
        decl *component = given_world_of(w, got);
        expr *entity = got->args.items[0];
        if (!given_plain(entity)) { // Worked out once
            stmt *whose = given_new_stmt(S_VAR, entity->at);
            whose->name = given_name(w->code, "purrWhose");
            whose->name_at = entity->at;
            whose->value = entity;
            vec_push(all->stmts, whose);
            entity = ((expr *)got)->args.items[0] = given_new_name(whose->name, entity->at);
        }
        expr *name = given_at_hand(w, e, entity, component);
        if (!name) {
            name = given_new_name(given_name(w->code, "purrHeld"), e->at);
            expr *edit = given_world_call(w, "Edit", component, given_copy(entity));
            edit->given_edit = true;
            vec_push(edit->args, name);
            vec_push(held, edit);
        }
        for (int k = 0; k < e->args.count; k++) given_read_held(w, e->args.items[k], component, entity, name->name);
    }
    if (!held.count) return;
    if (statement) {
        for (int i = 0; i < all->stmts.count; i++) vec_push(w->before, all->stmts.items[i]);
        all = NULL;
    }
    given_edit(w, e, to->code, &held, all, statement);
}

// `whole`: it's all its statement is, which puts what has to come before it there itself (given_after)
static void given_value(given_walk *w, expr *e, const bool statement, const bool whole)
{
    if (!e) return;
    const int before = w->before.count;
    given_value_here(w, e, statement);
    if (!whole && w->before.count > before) given_value_after(w, before, e);
}

static void given_expr(given_walk *w, expr *e) { given_value(w, e, false, false); }

// What a loop inside a row's comes back to: a change anywhere in it comes before every read of it
static void given_scan(given_walk *w, stmt *s)
{
    if ((w->mode != GIVEN_WRITE && w->mode != GIVEN_ASK) || !s) return;
    const given_mode was = w->mode;
    w->mode = GIVEN_SCAN;
    given_stmt(w, s);
    w->mode = was;
}

// The query a loop goes over, by its name
static const given_need *given_query_named(const given_walk *w, const expr *value)
{
    if (!value || value->kind != E_NAME) return NULL;
    for (int i = 0; i < w->code->needs.count; i++) {
        const given_need *need = &w->code->needs.items[i];
        if (need->kind == GIVEN_QUERY && str_eq(need->as.name, value->name)) return need;
    }
    return NULL;
}

// Whether `entity` is there, with what a call of `to` for it needs first
static expr *given_there(given_walk *w, const expr *entity, const given_code *to)
{
    decl *of = given_type_of(w->c, to);
    for (int i = 0; i < to->needs.count && !of; i++)
        if (to->needs.items[i].kind == GIVEN_COMPONENT && !to->needs.items[i].fixed) of = to->needs.items[i].of;
    if (of) return given_world_call(w, "Has", of, given_as(w, entity, of));
    return given_world_call(w, "Exists", NULL, given_copy(entity));
}

// A statement whose whole value is a call at another entity
static stmt *given_statement_at(given_walk *w, stmt *s, expr *call, given_code *to)
{
    const expr *mark = given_marked(given_in(call)->entity);
    const bool maybe = mark && given_is_maybe(mark);
    expr **entity = mark ? &((expr *)mark)->args.items[0] : &given_of(call)->entity;
    stmt *all = given_new_stmt(S_BLOCK, s->at), *outs = given_new_stmt(S_BLOCK, s->at);
    given_take_outs(call, outs);
    // Worked out once. (A Maybe's may be asked for before the call, so it is read twice)
    const bool twice = maybe || !given_once(*entity, to);
    if ((!given_plain(*entity) && twice) || given_moves(call, *entity)) {
        stmt *before = given_new_stmt(S_VAR, (*entity)->at);
        before->name = given_name(w->code, "purrAt");
        before->name_at = (*entity)->at;
        before->value = *entity;
        before->value->maybe = maybe;
        before->read = true;
        *entity = given_new_name(before->name, before->at);
        vec_push(all->stmts, before);
    }
    if (given_run_at(w, all, s, call, to) && s->kind == S_RETURN) {
        stmt *none = given_new_stmt(S_RETURN, s->at);
        none->value = given_new(E_DEFAULT, s->at);
        vec_push(all->stmts, none);
    }
    if (outs->given_outs.count) {
        outs->stmts.items = all->stmts.items;
        outs->stmts.count = outs->stmts.cap = all->stmts.count;
        return outs;
    }
    all->given_several = true;
    return all->stmts.count == 1 ? all->stmts.items[0] : all;
}

static stmt *given_stmt(given_walk *w, stmt *s)
{
    if (!s) return NULL;
    switch (s->kind) {
    case S_BLOCK: {
        const int count = s->stmts.count;
        stmt **was = s->stmts.items;
        bool same = true;
        for (int i = 0; i < count; i++) {
            const stmt_kind kind = was[i]->kind;
            was[i] = given_stmt(w, was[i]);
            same &= kind == S_BLOCK || was[i]->kind != S_BLOCK;
        }
        if (same) return s;
        VEC(stmt *) all = {0}; // A statement that became several goes in as them
        for (int i = 0; i < count; i++) {
            const bool several = was[i]->kind == S_BLOCK && was[i]->given_several;
            for (int k = 0; several && k < was[i]->stmts.count; k++) vec_push(all, was[i]->stmts.items[k]);
            if (!several) vec_push(all, was[i]);
        }
        s->stmts.items = all.items;
        s->stmts.count = all.count;
        s->stmts.cap = all.cap;
        return s;
    }
    case S_IF: {
        given_expr(w, s->cond);
        given_block(w, &s->then_stmt);
        given_block(w, &s->else_stmt);
        return s;
    }
    case S_SWITCH:
        given_expr(w, s->cond);
        for (int i = 0; i < s->cases.count; i++) {
            switch_case *one = &s->cases.items[i];
            for (int k = 0; k < one->labels.count; k++) given_expr(w, one->labels.items[k]);
            for (int k = 0; k < one->body.count; k++) one->body.items[k] = given_stmt(w, one->body.items[k]);
        }
        return s;
    case S_WHILE:
    case S_FOR:
        given_scan(w, s);
        given_block(w, &s->init);
        given_expr(w, s->cond);
        given_block(w, &s->then_stmt);
        given_block(w, &s->step);
        return s;
    case S_FOREACH:
    case S_PARALLEL: {
        given_note_name(w, s->name);
        const given_need *query = given_query_named(w, s->value);
        if (!query || s->by || s->offset) given_expr(w, s->value);
        given_expr(w, s->by);
        given_expr(w, s->offset);
        given_scan(w, s->then_stmt);
        if (query) {
            const given_row row = {.name = s->name, .query = query};
            vec_push(w->rows, row);
        }
        given_block(w, &s->then_stmt);
        if (query) w->rows.count--;
        return s;
    }
    case S_VAR:
        given_note_name(w, s->name);
        if (s->is_mut && w->mode == GIVEN_COLLECT) vec_push(w->code->assigned, s->name);
        given_expr(w, s->value);
        if (s->value && w->mode == GIVEN_COLLECT && given_reads_component(w, s->value)) {
            vec_push(w->code->got, s->name);
            vec_push(w->code->got_of, given_world_of(w, s->value));
            vec_push(w->code->got_at, s->value->args.count ? s->value->args.items[0] : NULL);
        }
        return s;
    case S_ASSIGN:
        given_expr(w, s->target);
        given_expr(w, s->value);
        given_place_changed(w, s->target);
        return s;
    case S_EXPR:
    case S_RETURN: {
        expr *call = s->value;
        // `try F(...) at entity;`, whose error is the code's own, and `(F(...) at entity)!;`
        if (call && (call->kind == E_TRY || call->kind == E_DEFAULTED) && given_in(call->lhs)->entity) call = call->lhs;
        const bool calls = call && (call->kind == E_CALL || call->kind == E_METHOD);
        const given_opened cases = calls && s->kind == S_EXPR && call == s->value ? given_cases_at(w, call) : (given_opened){0};
        if (cases.count) { // if (Has<C>(row.entity)) F(...) at row.entity; else ...
            stmt *all = NULL;
            for (int i = cases.count - 1; i >= 0; i--) {
                stmt *run = given_new_stmt(S_EXPR, s->at);
                run->value = cases.items[i].call;
                if (!cases.items[i].has) {
                    all = run;
                    continue;
                }
                stmt *test = given_new_stmt(S_IF, s->at);
                test->cond = cases.items[i].has;
                test->then_stmt = run;
                test->else_stmt = all;
                all = test;
            }
            return given_stmt(w, all);
        }
        given_code *to = calls && w->mode == GIVEN_WRITE && given_in(call)->entity ? given_in(call)->callee : NULL;
        const int before = w->before.count;
        if (calls && s->kind == S_EXPR && w->mode == GIVEN_COLLECT) given_edits(w, call, true);
        given_value(w, call, to != NULL, true);
        return given_after(w, before, to ? given_statement_at(w, s, call, to) : s);
    }
    case S_FAIL:
        given_expr(w, s->value);
        return s;
    default:
        return s;
    }
}

// ---------------------------------------------------------------------------
// The program

static given_code *given_registered(checker *c, decl *d, stmt **body)
{
    given_code *code = NEW(given_code);
    code->code = d;
    code->body = body;
    d->given_code = code;
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        code->runs |= str_eq_c(p->type_name, "Action");
        if (p->name.len) vec_push(code->names, p->name);
        if (p->mode == PARAM_MUT || p->is_out) vec_push(code->assigned, p->name);
        if (p->mode == PARAM_EVENT || p->mode == PARAM_SENDER || p->command_payload || p->is_out) continue;
        given_need need;
        if (!given_need_of(c, d->unit, p, &need)) continue;
        need.asks = d;
        if (given_function(d) && need.kind == GIVEN_COMPONENT && !p->placement_local && (p->itself || p->mode == PARAM_MUT)) {
            const given_handed handed = {.name = p->name, .of = need.of, .arg = i, .in = p->itself};
            vec_push(code->handed, handed);
        }
        if (d->kind == DECL_INPUT) { // Sample's own
            if (given_of_entity(&need)) continue;
        } else if (d->kind != DECL_SYSTEM) {
            if (given_of_entity(&need)) continue; // An argument, of whatever entity the call says
            need.fixed = true;
        } else if (need.kind == GIVEN_ENTITY) {
            continue; // Refused, with its own error
        }
        need.place = i;
        vec_push(code->needs, need);
    }
    for (int i = 0; i < d->givens.count; i++) {
        const param *p = &d->givens.items[i];
        given_need need;
        if (!given_need_of(c, d->unit, p, &need)) {
            type builtin;
            if (p->type_ref && !p->type_ref->args.count && !builtin_type_named(p->type_name, &builtin) && !str_eq_c(p->type_name, "string")
                && !find_named(c, p->type_name, p->at, NAME_TYPE)) {
                diag_error_purr(p->type_at.line ? p->type_at : p->at, "unknown component or singleton '" STR_FMT "'", STR_ARG(p->type_name));
                suggestion s = suggest_start(p->type_name);
                suggest_decls(&s, c->prog, true, true, true);
                suggest_note(&s);
                continue;
            }
            diag_error_purr(p->type_at.line ? p->type_at : p->at, "'" STR_FMT "' can't be given a " STR_FMT ": a function is given "
                       "components, singletons, the World and queries", STR_ARG(d->name), STR_ARG(p->type_name));
            diag_note("write it among the function's own parameters, and pass it");
            continue;
        }
        need.asks = d;
        if (p->name.len) vec_push(code->names, p->name);
        if (p->mode == PARAM_MUT) vec_push(code->assigned, p->name);
        vec_push(code->needs, need);
    }
    return code;
}

// Whether a system, view, handler or command runs for entities, going by its parameters
static bool given_per_entity(checker *c, const decl *d)
{
    for (int i = 0; i < d->params.count; i++) {
        const param *p = &d->params.items[i];
        if (p->ownership || p->scene) return true;
        if (p->mode == PARAM_EVENT || p->mode == PARAM_SENDER || p->mode == PARAM_QUERY || p->command_payload) continue;
        const decl *of = given_type_named(c, d->unit, p->type_name);
        if (of && of->kind == DECL_COMPONENT) return true;
    }
    return false;
}

// Refused, with its error said: a body that says nothing more
static void given_no_dispatch(decl *d)
{
    if (str_eq_c(d->return_type_name, "void")) return;
    stmt *none = given_new_stmt(S_RETURN, d->at);
    none->value = given_new(E_DEFAULT, d->at);
    vec_push(d->body->stmts, none);
}

// A dispatch's tests, as the statements they stand for
static void given_write_dispatch(checker *c, decl *d)
{
    const given_need *entity = NULL;
    given_code *code = d->given_code;
    for (int i = 0; i < code->needs.count; i++)
        if (code->needs.items[i].kind == GIVEN_ENTITY && !code->needs.items[i].fixed) entity = &code->needs.items[i];
    if (!entity) {
        diag_error_rule(d->at, "'" STR_FMT "' picks a function by its entity's components, so it has to be given the entity", STR_ARG(d->name));
        diag_note("write 'given (Entity target)' after its parameters");
        given_no_dispatch(d);
        return;
    }
    const str target = entity->as.name;
    if (d->dispatch.count > 1) {
        const given_need world = {.kind = GIVEN_WORLD, .asks = d, .as = {.mode = PARAM_READ, .type_name = str_from("World"),
                                  .name = str_from("purrWorld")}};
        given_add(code, &world, d->at);
    }
    given_walk w = {.c = c, .code = code};
    const bool nothing = str_eq_c(d->return_type_name, "void");
    for (int i = 0; i < d->dispatch.count; i++) {
        const dispatch_case *one = &d->dispatch.items[i];
        const loc at = one->function->at;
        decl *component = one->component.len ? given_type_named(c, d->unit, one->component) : NULL;
        if (one->component.len && (!component || component->kind != DECL_COMPONENT)) {
            diag_error_purr(one->component_at, "unknown component '" STR_FMT "'", STR_ARG(one->component));
            given_no_dispatch(d);
            return;
        }
        expr *call = given_new(E_CALL, at);
        call->name = one->function->name;
        for (int k = 0; k < d->params.count; k++) {
            expr *arg = given_new_name(d->params.items[k].name, at);
            arg->is_out = d->params.items[k].is_out;
            arg->out_at = at;
            vec_push(call->args, arg);
        }
        // As an entity of that component, so that what the function reaches is only such an entity's to the schedule: a
        // class nothing spawns is one no entity is of, and no mistake
        const expr *whose = given_new_name(target, at);
        given_of(call)->entity = component ? given_as(&w, whose, component) : (expr *)whose;
        given_in(call)->entity->given_known = i < d->dispatch.count - 1;
        stmt *block = given_new_stmt(S_BLOCK, at);
        stmt *run = given_new_stmt(nothing ? S_EXPR : S_RETURN, at);
        run->value = call;
        vec_push(block->stmts, run);
        if (i == d->dispatch.count - 1) { // Asked nothing first: an entity that isn't of it has nothing the call finds
            vec_push(d->body->stmts, run);
            break;
        }
        if (nothing) vec_push(block->stmts, given_new_stmt(S_RETURN, at));
        stmt *test = given_new_stmt(S_IF, at);
        test->cond = given_world_call(&w, "Has", component, given_copy(given_in(call)->entity));
        test->then_stmt = block;
        vec_push(d->body->stmts, test);
    }
}

// A dispatch's own function (`IHurt_Hurt_any_Body` of `IHurt_Hurt_any`), which looks up what a body is handed
static void given_names_hands(const decl *d, const given_code *runs)
{
    if (!runs || runs->code->name.len <= d->name.len + 1 || runs->code->name.ptr[d->name.len] != '_') return;
    if (memcmp(runs->code->name.ptr, d->name.ptr, (size_t)d->name.len) == 0) runs->code->dispatch_hands = true;
}

static void given_find_alike(checker *c, given_code *code)
{
    const decl *d = code->code;
    const decl_index *index = decls_by(c->prog, false);
    const str ns = decl_ns(d);
    const uint32_t h = name_hash(name_hash(NAME_HASH, ns.ptr, (size_t)ns.len), d->name.ptr, (size_t)d->name.len);
    for (int i = index->first[h & (uint32_t)(index->buckets - 1)]; i >= 0; i = index->next[i]) {
        decl *o = c->prog->decls.items[i];
        if (o == d || !given_function(o) || !str_eq(o->name, d->name) || !str_eq(decl_ns(o), ns)) continue;
        if (!o->given_code) { // A call may mean one there is no code of as well
            if (o->generic_of) continue;
            given_registered(c, o, &o->body)->outside = true;
            given_find_alike(c, o->given_code);
        }
        vec_push(code->alike, o->given_code);
    }
}

// An input's Sample, Sanitize and Extrapolate
static void given_register_input(checker *c, decl *input, given_codes *codes)
{
    stmt **bodies[] = {&input->body, &input->sanitize, &input->extrapolate};
    static const char *const names[] = {"Sample", "Sanitize", "Extrapolate"};
    for (int i = 0; i < 3; i++) {
        if (!*bodies[i]) continue;
        decl *d = input;
        if (i) { // Of the two that take nothing
            d = NEW(decl);
            d->kind = DECL_METHOD;
            d->name = str_from(names[i]);
            d->at = input->at;
            d->unit = input->unit;
        }
        given_code *made = given_registered(c, d, bodies[i]);
        made->input = input;
        vec_push(*codes, made);
    }
}

// Its parameters as they come out: what it's given first, then its own. A generic's stay as they're written, for a call to
// say its types by: each instantiation has what it is given itself (given_write_instance)
static void given_write_params(checker *c, given_code *code)
{
    decl *d = code->code;
    const bool system = d->kind == DECL_SYSTEM || d->kind == DECL_INPUT;
    VEC(param) first = {0};
    for (int i = 0; i < code->needs.count; i++) {
        given_need *need = &code->needs.items[i];
        if (need->fixed || (system && need->kind == GIVEN_ENTITY)) continue; // (Its entity is `this`)
        param *p = &need->as;
        if (need->place < 0 && need->asks != d && given_named(code, p->name)) p->name = given_name_of(code, need->of);
        else if (need->place < 0 && need->asks != d && p->name.len) vec_push(code->names, p->name);
        if (need->place >= 0) { // A system's own, which its calls may ask more of
            param *own = &d->params.items[need->place];
            if (own->mode == PARAM_WITH && p->mode != PARAM_WITH) {
                if (given_named(code, p->name)) p->name = given_name_of(code, need->of);
                else vec_push(code->names, p->name);
                own->name = p->name;
                own->name_at = need->at;
                own->given_bound = true;
            }
            if (own->mode == PARAM_READ && p->mode == PARAM_MUT) {
                own->mode_word = str_from("mut");
                own->mut_by = p->mut_by;
                own->mut_at = p->mut_at;
            }
            own->mode = p->mode;
        } else if (need->asks != d) { // Brought by a call: said there, and its type as this file names it
            p->at = p->type_at = p->type_qual_at = p->name_at = need->at;
            p->given = true;
            p->given_refused = need->refused;
            p->function_param = !system;
            if (need->kind == GIVEN_ENTITY || need->kind == GIVEN_OWNER) {
                const type_ref *of = need->of ? given_ref(given_text(c, d->unit, need->of, NAME_TYPE), NULL, need->at) : NULL;
                p->type_ref = given_ref(str_from("Entity"), of, need->at);
                p->type_name = p->type_ref->text;
            } else if (need->of) {
                p->type_ref = NULL;
                if (!need->unscaled) p->type_name = given_text(c, d->unit, need->of, NAME_TYPE);
            }
        }
        if (need->kind == GIVEN_QUERY) {
            for (int k = 0; k < p->query.count; k++) {
                param *q = &p->query.items[k];
                if (!need->parts.items[k]) continue;
                q->type_name = given_text(c, d->unit, need->parts.items[k], NAME_TYPE);
                q->type_ref = NULL;
            }
            if (need->place >= 0) {
                param *own = &d->params.items[need->place];
                own->query.items = p->query.items;
                own->query.count = p->query.count;
                own->query.cap = p->query.cap;
            }
        }
        if (need->place < 0) vec_push(first, *p);
    }
    if (!first.count || d->kind == DECL_GENERIC) return;
    if (system) { // A handler's trigger and a command's sender stay the first
        for (int i = 0; i < first.count; i++) vec_push(d->params, first.items[i]);
        return;
    }
    d->given_count = first.count;
    for (int i = 0; i < d->params.count; i++) vec_push(first, d->params.items[i]);
    d->params.items = first.items;
    d->params.count = first.count;
    d->params.cap = first.cap;
}

static void given_refuse(checker *c, given_code *code)
{
    const decl *d = code->code;
    const bool system = d->kind == DECL_SYSTEM;
    const bool none = system && !given_per_entity(c, d);
    for (int i = 0; i < code->needs.count; i++) {
        const given_need *need = &code->needs.items[i];
        if (need->fixed || need->place >= 0) continue;
        if (code->input) {
            const bool samples = d == code->input;
            if (samples && need->as.mode == PARAM_READ
                && (need->kind == GIVEN_DEVICES || (need->kind == GIVEN_SHARED && need->of->is_local))) continue;
            bool said = false; // One line's call can bring several
            for (int k = 0; k < i && !said; k++) said = code->needs.items[k].refused && code->needs.items[k].at.line == need->at.line;
            code->needs.items[i].refused = true;
            if (said) continue;
            const host_word word = samples ? HW_GIVEN_SAMPLE : HW_GIVEN_SANITIZE;
            diag_error_host(need->at, word, STR_ARG(code->input->name),
                            diag_host_of(need->at) == DIAG_HOST_PURR ? given_what(need) : given_whose(need));
            if (samples) diag_note_host(need->at, HW_GIVEN_SAMPLE_NOTE);
            continue;
        }
        if (none && given_of_entity(need)) {
            diag_error_rule(need->at, "this needs %s, and '" STR_FMT "' runs for no entity", given_what(need), STR_ARG(d->name));
            diag_note("'" STR_FMT "' is given it: say whose, '" STR_FMT "(...) at entity'", STR_ARG(need->asks->name),
                      STR_ARG(need->asks->name));
            return;
        }
        if (code->method) {
            diag_error_rule(need->at, "this needs %s, and a method can't be given anything", given_what(need));
            diag_note("make '" STR_FMT "' a function", STR_ARG(d->name));
            return;
        }
        const given_need *reads = NULL; // Its own World, which only reads, where what it calls changes something through it
        for (int k = 0; need->kind == GIVEN_WORLD && k < code->needs.count; k++)
            if (code->needs.items[k].kind == GIVEN_WORLD && code->needs.items[k].fixed) reads = &code->needs.items[k];
        if (reads) {
            diag_error_rule(need->at, "'" STR_FMT "' changes a component of the entity it's called at, and the World of '" STR_FMT "' only reads",
                       STR_ARG(need->asks->name), STR_ARG(d->name));
            diag_note_purr("write 'mut World " STR_FMT "', which whoever calls '" STR_FMT "' passes, or 'given (World " STR_FMT ")' after its parameters",
                      STR_ARG(reads->as.name), STR_ARG(d->name), STR_ARG(reads->as.name));
            code->needs.items[i].refused = code->code->params.items[reads->place].given_refused = true;
            return;
        }
        // A player's input, or what they saw: only code of one entity that's over by the tick's end has its owner's. A
        // machine's own code reads its own devices whenever it runs
        const bool seen = given_is_view_time(need);
        if ((seen || given_is_input(need)) && !d->is_view && !d->is_local && (d->is_async || attribute_named(d, "Each"))) {
            code->needs.items[i].refused = true;
            const char *what = diag_host_of(need->at) == DIAG_HOST_PURR ? (seen ? "ViewTime" : need->kind == GIVEN_DEVICES ? "Devices" : "the input")
                : seen ? "the world as its player saw it" : "the player's input or camera";
            diag_error_host(need->at, d->is_async ? HW_GIVEN_INPUT_TASK : HW_GIVEN_INPUT_EACH, STR_ARG(need->asks->name), what, STR_ARG(d->name));
            diag_note_host(need->at, HW_GIVEN_INPUT_NOTE);
            return;
        }
        if (d->is_worker) {
            code->needs.items[i].refused = true;
            diag_error_host(need->at, HW_GIVEN_WORKER, STR_ARG(d->name),
                            diag_host_of(need->at) == DIAG_HOST_PURR ? given_what(need) : given_whose(need));
            diag_note_host(need->at, HW_GIVEN_WORKER_NOTE);
            return;
        }
        if (d->is_virtual || d->is_override) {
            diag_error_purr(need->at, "'" STR_FMT "' is %s, whose parameters are those it's written with, and this needs %s",
                       STR_ARG(d->name), d->is_override ? "an override" : "virtual", given_what(need));
            diag_note("take it as a parameter");
            return;
        }
    }
}

// Whether a value calls nothing, so that no query is gone through in it
static bool given_calls_nothing(const expr *e)
{
    if (!e) return true;
    if (e->kind == E_CALL || e->kind == E_METHOD || e->kind == E_AWAIT || e->kind == E_BLOCK || e->kind == E_SWITCH || e->block || e->lambda_body) return false;
    for (int i = 0; i < e->args.count; i++)
        if (!given_calls_nothing(e->args.items[i])) return false;
    for (int i = 0; i < e->inits.count; i++)
        if (!given_calls_nothing(e->inits.items[i].value)) return false;
    return given_calls_nothing(e->object) && given_calls_nothing(e->lhs) && given_calls_nothing(e->rhs) && given_calls_nothing(e->cond);
}

// Whether an async function waits before it calls anything or goes through a loop: a call that starts it then passes none
// of its queries, and the code that starts it reads none of their entities.
// One with a query written among its parameters is passed them as its author does.
static bool given_waits_first(const given_code *code)
{
    if (!code->code->is_async || !given_function(code->code) || !*code->body || (*code->body)->kind != S_BLOCK) return false;
    for (int i = 0; i < code->needs.count; i++)
        if (code->needs.items[i].kind == GIVEN_QUERY && code->needs.items[i].fixed) return false;
    for (int i = 0; i < (*code->body)->stmts.count; i++) {
        const stmt *s = (*code->body)->stmts.items[i];
        if (s->kind == S_VAR && given_calls_nothing(s->value)) continue;
        if (s->kind == S_ASSIGN && given_calls_nothing(s->target) && given_calls_nothing(s->value)) continue;
        const expr *wait = s->kind == S_EXPR && s->value && s->value->kind == E_AWAIT ? s->value->lhs : NULL;
        if (!wait || wait->kind != E_METHOD || wait->args.count != 1 || wait->object->kind != E_NAME || !str_eq_c(wait->object->name, "Wait")
            || given_named(code, wait->object->name) || !given_calls_nothing(wait->args.items[0])) return false;
        if (str_eq_c(wait->name, "Seconds") || str_eq_c(wait->name, "UnscaledSeconds") || str_eq_c(wait->name, "Steps")) return true;
        return str_eq_c(wait->name, "Ticks") && wait->args.items[0]->kind == E_INT && wait->args.items[0]->int_value >= 1;
    }
    return false;
}

static void given_queue(given_codes *line, given_code *code)
{
    if (code->queued) return;
    code->queued = true;
    vec_push(*line, code);
}

// Whether some component is read by the name of a system's parameter, or a query's rows by one: a change of it through the
// World is seen by both
static bool given_reads_names(const program *prog)
{
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *d = prog->decls.items[i];
        for (int k = 0; k < d->params.count; k++) {
            const param *p = &d->params.items[k];
            if (d->kind == DECL_SYSTEM && p->mode == PARAM_READ) return true;
            for (int n = 0; p->mode == PARAM_QUERY && n < p->query.count; n++)
                if (p->query.items[n].mode == PARAM_READ) return true;
        }
    }
    return false;
}

// What the calls in `code`'s text are of, for the first time it's walked
static void given_collect(checker *c, given_code *code)
{
    given_walk w = {.c = c, .code = code, .mode = GIVEN_COLLECT};
    given_stmt(&w, *code->body);
    for (int k = 0; k < code->calls.count; k++) {
        expr *call = code->calls.items[k];
        given_codes may = {0};
        given_code *to = given_callee(c, code, call, &may);
        if (to) {
            given_of(call)->callee = to;
            given_of(call)->sure = true;
        } else if (may.count && c->prog->picks) {
            given_of(call)->loose = true;
        } else if (may.count) {
            given_of(call)->may = may.items;
            given_of(call)->may_count = may.count;
        } else if (given_takes_world(&w, call)) {
            given_changes(code, NULL);
        }
    }
}

// Whether `to` changes a `component`: through the World, of an entity it's given, or of one it's handed
static bool given_reaches(given_code *to, decl *component)
{
    const given_need own = {.kind = GIVEN_COMPONENT, .of = component};
    const given_need *had = given_find(to, &own);
    if (given_may_set(to, component) || (had && had->as.mode == PARAM_MUT)) return true;
    for (int i = 0; i < to->handed.count; i++) if (!to->handed.items[i].in && to->handed.items[i].of == component) return true;
    return false;
}

// F(world.Get<C>(one).hp), whose function only reads what it's handed, by another name of it (`purr_ref`): where what the
// function does can change that very entity's, the call goes in an Edit of it, as given_edits' does, so that both are one
// place. True where one did: the code changes that component then
static bool given_read_edit(checker *c, given_code *code)
{
    given_walk w = {.c = c, .code = code, .mode = GIVEN_COLLECT};
    bool any = false;
    c->unit = code->code->unit;
    for (int n = 0; n < code->calls.count; n++) {
        expr *call = code->calls.items[n];
        given_code *to = call->arg_names.count ? NULL : given_in(call)->callee;
        given_exprs held = {0};
        for (int i = 0; to && i < call->args.count && i < to->code->params.count; i++) {
            expr *got = call->args.items[i];
            while (got->kind == E_MEMBER || got->kind == E_INDEX) got = got->object;
            if (!to->code->params.items[i].ref) continue;
            const given_need *own = got->kind == E_NAME ? given_own_named(&w, got->name) : NULL;
            decl *component = own ? own->of : given_reads_component(&w, got) && str_eq_c(got->name, "Get") ? given_world_of(&w, got) : NULL;
            if (!component || !given_reaches(to, component)) continue;
            expr *entity = own ? given_new(E_THIS, got->at) : got->args.items[0];
            if (own && code->code->kind != DECL_SYSTEM) { // self.hp, of what this code only reads: the entity's own
                const given_need whose = {.kind = GIVEN_ENTITY};
                given_add_entity(c, code, component, got->at);
                entity = given_new_name(given_find(code, &whose)->as.name, got->at);
            }
            expr *name = given_new_name(given_name(code, "purrHeld"), call->at), *edit = given_world_call(&w, "Edit", component, entity);
            edit->given_edit = true;
            vec_push(edit->args, name);
            vec_push(held, edit);
            *got = *given_new_name(name->name, got->at);
            given_changes(code, component);
        }
        if (!held.count) continue;
        any = true;
        code->calls.items[n] = given_edit(&w, call, to->code, &held, NULL, str_eq_c(to->code->return_type_name, "void"));
    }
    return any;
}

// One instantiation of a generic, whose calls can mean other functions than another's: read from its text, for what it is
// given to be worked out. (The one the program gets is read again: given_write_instance)
static given_code *given_version(checker *c, given_code *generic, const char *made)
{
    for (int i = 0; i < generic->versions.count; i++)
        if (strcmp(generic->versions.items[i]->made, made) == 0) return generic->versions.items[i];
    decl *d = generic->code->kind == DECL_GENERIC ? parse_generic_instance(generic->code) : NULL;
    if (!d) return generic;
    const unit *const was = c->unit;
    c->unit = d->unit;
    d->generic_of = generic->code;
    given_code *code = given_registered(c, d, &d->body);
    code->made = made;
    vec_push(generic->versions, code);
    c->unit = was;
    return code;
}

// Whether anything in `code`'s text comes out otherwise than it's written, now that what each function is given is known
static bool given_writes(const given_code *code)
{
    if (code->valued || code->reads_again) return true;
    for (int i = 0; i < code->needs.count; i++)
        if (code->needs.items[i].kind == GIVEN_QUERY || code->needs.items[i].kind == GIVEN_ABOVE || code->needs.items[i].kind == GIVEN_OWNER) return true;
    for (int i = 0; i < code->calls.count; i++) {
        const given_call *call = given_in(code->calls.items[i]);
        if (call->entity || call->held) return true;
        for (int k = 0; call->callee && k < call->callee->needs.count; k++)
            if (!call->callee->needs.items[k].fixed) return true;
    }
    return false;
}

// An instance of generic `g`, read again from its text: given what `g` is, its calls written as `g`'s are
static void given_write_instance(checker *c, const decl *g, decl *d)
{
    if (!g->given_code) return;
    const unit *const was = c->unit;
    c->unit = d->unit;
    given_code *code = given_registered(c, d, &d->body);
    if (c->prog->finds_picks) { // Only what its own clause says
        given_write_params(c, code);
        c->unit = was;
        return;
    }
    const given_code *of = g->given_code;
    if (c->prog->picks) {
        code->made = d->generic_name;
        const int known = of->versions.count;
        given_code *version = given_version(c, g->given_code, d->generic_name);
        if (known != of->versions.count) { // That nothing which is checked calls: what it calls is worked out already
            given_collect(c, version);
            for (bool more = true; more;) {
                more = false;
                for (int k = 0; k < version->calls.count; k++) {
                    expr *call = version->calls.items[k];
                    if (given_in(call)->callee) more |= given_pull(c, version, call, given_in(call)->callee);
                }
            }
        }
        of = version;
    }
    given_collect(c, code);
    code->needs.items = NULL;
    code->needs.count = code->needs.cap = 0;
    for (int i = 0; i < of->needs.count; i++) {
        given_need need = of->needs.items[i];
        if (need.asks == of->code) need.asks = d;
        need.as.query.items = NULL;
        need.as.query.count = need.as.query.cap = 0;
        for (int k = 0; k < of->needs.items[i].as.query.count; k++) vec_push(need.as.query, of->needs.items[i].as.query.items[k]);
        vec_push(code->needs, need);
    }
    for (int i = 0; i < of->changes.count; i++) vec_push(code->changes, of->changes.items[i]);
    for (int i = 0; i < of->run.count; i++) vec_push(code->run, of->run.items[i]);
    for (int i = 0; i < of->handed.count; i++) code->handed.items[i].valued = of->handed.items[i].valued;
    given_write_params(c, code);
    given_walk w = {.c = c, .code = code, .mode = GIVEN_WRITE};
    d->body = given_stmt(&w, d->body);
    c->unit = was;
}

// What an Action `code` hands to a function it calls changes is changed where that runs it
static void given_hand_changes(given_codes *line, const given_code *code, given_code *to)
{
    if (!to->runs) return;
    bool more = false;
    for (int i = 0; i < code->changes.count; i++) {
        bool known = false;
        for (int k = 0; k < to->run.count && !known; k++) known = to->run.items[k] == code->changes.items[i];
        if (known) continue;
        vec_push(to->run, code->changes.items[i]);
        given_changes(to, code->changes.items[i]);
        more = true;
    }
    if (more) given_queue(line, to);
}

// What a call passes `to` to change may be in the very component `to` is given to read, and it would read a copy, as it was
// before the call: it's given the component itself. `to` hands it on in the same way
static void given_lend(given_codes *line, const given_code *code, const expr *call, given_code *to)
{
    if (given_in(call)->entity || given_in(call)->held || to->code->is_async) return;
    for (int i = 0; i < to->code->params.count; i++) {
        const int at = to->code->params.items[i].mode == PARAM_MUT ? given_argument(call, to, i) : -1;
        const expr *place = at < 0 ? NULL : call->args.items[at];
        const decl *of = NULL;
        const bool inside = place && (place->kind == E_MEMBER || place->kind == E_INDEX);
        while (place && (place->kind == E_MEMBER || place->kind == E_INDEX)) place = place->object;
        if (!place || place->kind != E_NAME) continue;
        for (int k = 0; k < code->lent.count && !of; k++)
            if (str_eq(code->code->params.items[code->lent.items[k].arg].name, place->name)) of = code->lent.items[k].of;
        for (int k = 0; k < code->needs.count && inside && !of; k++) {
            const given_need *need = &code->needs.items[k];
            if (need->kind == GIVEN_COMPONENT && !need->fixed && str_eq(need->as.name, place->name)) of = need->of;
        }
        bool known = !of;
        for (int k = 0; k < to->lent.count && !known; k++) known = to->lent.items[k].arg == i && to->lent.items[k].of == of;
        if (known) continue;
        const given_lent lent = {.of = of, .arg = i};
        vec_push(to->lent, lent);
        given_queue(line, to);
    }
}

// Goes through the codes in `line`, and their callers while they come to need more. The first `all` are every one there
// is, whose callers hear of what they needed to begin with
static void given_settle(checker *c, given_codes *line, const int all)
{
    for (int i = 0; i < line->count; i++) {
        given_code *code = line->items[i];
        code->queued = false;
        bool more = false;
        for (int k = 0; k < code->calls.count; k++) {
            expr *call = code->calls.items[k];
            const given_call *in = given_in(call);
            if (in->callee) more |= given_pull(c, code, call, in->callee);
            for (int n = 0; n < in->may_count; n++) more |= given_pull(c, code, call, in->may[n]);
        }
        for (int k = 0; k < code->calls.count; k++) {
            const expr *call = code->calls.items[k];
            const given_call *in = given_in(call);
            for (int n = in->callee ? -1 : 0; n < in->may_count; n++) {
                given_code *to = n < 0 ? in->callee : in->may[n];
                given_hand_changes(line, code, to);
                given_lend(line, code, call, to);
            }
        }
        for (int k = 0; k < code->lent.count; k++) {
            for (int n = 0; n < code->needs.count; n++) {
                given_need *need = &code->needs.items[n];
                if (need->kind != GIVEN_COMPONENT || need->fixed || need->of != code->lent.items[k].of || need->as.mode != PARAM_READ) continue;
                need->as.mode = PARAM_MUT;
                more = true;
            }
        }
        if (!more && (i >= all || !(code->needs.count || code->changes.count))) continue;
        for (int k = 0; k < code->callers.count; k++) given_queue(line, code->callers.items[k]);
    }
}

// Whether what a call is passed, or what its code is given, goes by which of the functions it may be of it means
static bool given_must_pick(const given_call *in)
{
    if (in->entity || in->held || in->apart) return true;
    const decl *first = in->may[0]->code;
    for (int i = 0; i < in->may_count; i++) {
        const given_code *to = in->may[i];
        const decl *d = to->code;
        if (to->changes.count || to->handed.count || to->runs || d->is_async != first->is_async || d->params.count != first->params.count) return true;
        for (int k = 0; k < to->needs.count; k++) // (What one with no code changes through the World isn't known)
            if (!to->needs.items[k].fixed || (to->outside && to->needs.items[k].kind == GIVEN_WORLD && to->needs.items[k].as.mode == PARAM_MUT)) return true;
        for (int k = 0; k < d->params.count; k++)
            if ((d->params.items[k].mode == PARAM_MUT) != (first->params.items[k].mode == PARAM_MUT) || d->params.items[k].ref != first->params.items[k].ref) return true;
    }
    return false;
}

// Whether every call is known to mean one function, as far as it matters to what anything is given. Where it isn't, the
// program is checked first with every function given what its own clause says and no more, only to find which function each
// call means, and is compiled again with that known (compile_inputs)
static bool given_all_picked(checker *c, const given_codes *codes)
{
    bool all = true;
    for (int i = 0; i < codes->count; i++) {
        const given_code *code = codes->items[i];
        for (int k = 0; k < code->calls.count; k++) {
            given_call *in = code->calls.items[k]->given;
            if (!in || !in->may_count) continue;
            all &= !given_must_pick(in);
            for (int n = 0; n < in->may_count && !in->callee; n++)
                if (!in->may[n]->outside) in->callee = in->may[n]; // Whichever it is
            in->may_count = 0;
        }
    }
    if (all) return true;
    c->prog->finds_picks = true;
    diag_silent(true);
    for (int i = 0; i < codes->count; i++) {
        const given_code *code = codes->items[i];
        for (int k = 0; k < code->calls.count; k++) {
            given_call *in = code->calls.items[k]->given;
            if (!in) continue;
            in->callee = NULL;
            in->sure = false;
        }
        if (!code->code->givens.count) continue;
        c->unit = code->code->unit;
        given_write_params(c, given_registered(c, code->code, &code->code->body));
    }
    c->unit = NULL;
    return false;
}

// Whether `code` reads a component of its entity, or one it's handed, after a change that may have been of it, which it
// then asks its World for: a function is given whose it is. True where that's more than it had
static bool given_reads_again(checker *c, given_code *code, bool *stale)
{
    const given_need *own = NULL;
    for (int i = 0; i < code->needs.count && !own; i++) {
        const given_need *need = &code->needs.items[i];
        if (need->kind != GIVEN_COMPONENT || need->fixed || need->as.mode != PARAM_READ) continue;
        bool sets = need->stale || given_may_set(code, need->of);
        for (int k = 0; k < code->handed.count; k++) sets |= !code->handed.items[k].in && code->handed.items[k].of == need->of;
        if (sets) own = need;
    }
    bool handed = false;
    for (int i = 0; i < code->handed.count; i++) handed |= code->handed.items[i].in;
    if ((!own && !handed) || code->input) return false;
    const loc at = own ? own->at : code->code->at;
    const decl *const of = own ? own->of : NULL;
    c->unit = code->code->unit;
    given_walk w = {.c = c, .code = code, .mode = GIVEN_ASK};
    given_stmt(&w, *code->body);
    *stale |= w.found_stale;
    if (!code->reads_again) return w.found;
    const given_need world = {.kind = GIVEN_WORLD, .asks = code->code, .as = {.mode = PARAM_READ, .type_name = str_from("World"), .name = str_from("purrWorld")}};
    const bool more = given_add(code, &world, at) || w.found;
    return given_add_entity(c, code, of, at) || more;
}

// ---------------------------------------------------------------------------
// Which function a call was found to mean, as the calls are checked

// How many of `m`'s parameters are what it's given and a call doesn't pass, as it isn't known to be a call of `m`
static int given_left(const expr *e, const decl *m) { return e->given && e->given->callee ? 0 : m->given_count; }

// Whether call `e` can be one of `m`: where it's known which function it is of, it's passed what that one is given
static bool given_means(const expr *e, const decl *m)
{
    if (!e->given || !e->given->sure) return true;
    const decl *const of = given_named_decl(e->given->callee->code);
    return of == m || of == m->generic_of || of == m->replaces;
}

// A function's entity and what is said of it, checked for what its own calls mean: nothing is made of it here
static void given_find_picks(checker *c, const expr *e)
{
    const expr *entity = c->prog->finds_picks ? given_in(e)->entity : NULL;
    const expr *mark = entity ? given_marked(entity) : NULL;
    if (entity) check_expr_any(c, mark ? mark->args.items[0] : (expr *)entity);
}

// Call `e` means `m`, one of the functions `first` names. False where that's one given something, and the call wasn't
// known to be of it as that was worked out, which is said
static bool given_picked(checker *c, const expr *e, const decl *first, const decl *m)
{
    if (c->prog->finds_picks) {
        if (m->owner) return true;
        const call_pick pick = {.at = e->at, .name = first->name, .in = c->generic ? c->generic->generic_name : NULL,
                                .in_of = c->generic ? c->generic->generic_of->at : (loc){0}, .of = m->replaces ? m->replaces->at : given_named_decl(m)->at, .made = m->generic_of ? m->generic_name : NULL};
        vec_push(c->prog->found, pick);
        return true;
    }
    const bool whose = given_in(e)->loose && (given_in(e)->entity || given_in(e)->held);
    if (!given_left(e, m) && !whose) return true;
    const given_need *need = NULL;
    for (int i = 0; m->given_code && i < m->given_code->needs.count && !need; i++)
        if (!m->given_code->needs.items[i].fixed) need = &m->given_code->needs.items[i];
    if (!given_in(e)->loose) {
        diag_error_rule(e->at, "'" STR_FMT "' is given what it needs by its caller, which only a system's, a handler's, a view's "
                   "or a function's own code can do", STR_ARG(m->name));
        diag_note_purr("take what it needs as parameters of '" STR_FMT "', and pass them", STR_ARG(m->name));
    } else if (need && in_routine(c) && c->method->kind == DECL_METHOD) {
        diag_error_rule(e->at, "this needs %s, and a method can't be given anything", given_what(need));
        diag_note("make '" STR_FMT "' a function", STR_ARG(c->method->name));
    } else {
        diag_error_rule(e->at, "which function of its name '" STR_FMT "' is here isn't known in time to give it what it needs", STR_ARG(m->name));
        diag_note("give the functions different names");
    }
    return false;
}

// A lambda keeps plain values of the code around it: what the function of `call` is given `put`th isn't one
static void given_refuse_lambda(const expr *call, int put)
{
    const given_code *to = call->given->callee;
    const given_need *need = NULL;
    for (int i = 0; i < to->needs.count && put >= 0; i++) {
        if (to->needs.items[i].fixed || (to->needs.items[i].kind == GIVEN_QUERY && to->waits)) continue;
        need = &to->needs.items[i];
        put--;
    }
    diag_error_rule(call->at, "this needs %s, and a lambda can't be given anything", given_what(need));
    diag_note("call '" STR_FMT "' before the lambda, and use what it returned there", STR_ARG(to->code->name));
}

static void given_list_version(given_codes *codes, given_code *code)
{
    if (!code->made || code->listed) return;
    code->listed = true;
    vec_push(*codes, code);
}

static void write_givens(checker *c)
{
    program *prog = c->prog;
    if (!prog->uses_givens && !(prog->changes_world && given_reads_names(prog))) return;
    given_codes codes = {0};
    const int declared = prog->decls.count;
    for (int i = 0; i < declared; i++) {
        decl *d = prog->decls.items[i];
        if (d->kind == DECL_INPUT) given_register_input(c, d, &codes);
        for (int k = -1; k < d->methods.count; k++) {
            decl *code = k < 0 ? d : d->methods.items[k];
            if (code->given_at.line && (k >= 0 || !given_function(d) || d->is_extern)) {
                diag_error_purr(code->given_at, "only an ordinary function can be given what its caller has");
                diag_note("take it as a parameter, and pass it");
                continue;
            }
            if (code->builtin || !code->body || code->is_extern || code->extern_system) continue;
            if (code->kind != DECL_FUNCTION && code->kind != DECL_GENERIC && code->kind != DECL_SYSTEM && code->kind != DECL_METHOD) continue;
            c->unit = code->unit;
            given_code *made = given_registered(c, code, &code->body);
            made->method = k >= 0;
            vec_push(codes, made);
        }
    }
    for (int i = 0; i < codes.count; i++) {
        c->unit = codes.items[i]->code->unit;
        if (given_function(codes.items[i]->code)) given_find_alike(c, codes.items[i]);
        if (codes.items[i]->code->dispatch.count) given_write_dispatch(c, codes.items[i]->code);
    }
    for (int i = 0; prog->picks && i < codes.count; i++) { // The instantiations there are, which nothing may call
        given_code *generic = codes.items[i]->code->kind == DECL_GENERIC ? codes.items[i] : NULL;
        for (int k = 0; generic && k < prog->picks->count; k++) {
            const call_pick *pick = &prog->picks->items[k];
            if (!pick->in || given_before(pick->in_of, generic->code->at)) continue;
            c->unit = generic->code->unit;
            given_list_version(&codes, given_version(c, generic, pick->in));
        }
    }
    given_codes line = {0};
    for (int i = 0; i < codes.count; i++) { // (The other instantiations come with the calls that mean them)
        given_code *code = codes.items[i];
        c->unit = code->code->unit;
        given_collect(c, code);
        code->waits = given_waits_first(code);
        for (int k = 0; k < code->calls.count; k++) {
            const expr *call = code->calls.items[k];
            const given_call *in = given_in(call);
            if (code->code->dispatch.count) given_names_hands(code->code, in->callee);
            for (int n = 0; n < in->may_count; n++) vec_push(in->may[n]->callers, code);
            if (in->callee) {
                vec_push(in->callee->callers, code);
                given_list_version(&codes, in->callee);
            } else if ((in->entity || in->held) && !in->may_count && !in->loose) {
                diag_error_purr(given_in(call)->entity ? given_in(call)->at : given_in(call)->held->at,
                           "'" STR_FMT "' isn't a function that can be given an entity's components", STR_ARG(call->name));
                diag_note("only a call of one of the game's functions can be '%s'", given_in(call)->entity ? "at an entity" : "with a component");
            }
        }
    }
    given_codes found = codes; // As they're written: a generic's instantiations where it is
    codes = (given_codes){0};
    for (int i = 0; i < found.count; i++) {
        given_code *code = found.items[i];
        if (!code->made) vec_push(codes, code);
        for (int k = 0; k < code->versions.count; k++) vec_push(codes, code->versions.items[k]);
    }
    // Callers after what they call, as far as the order they're written in goes: most of a program settles in one go
    for (int i = codes.count - 1; i >= 0; i--) given_queue(&line, codes.items[i]);
    given_settle(c, &line, codes.count);
    if (!prog->picks && !given_all_picked(c, &codes)) return;
    for (bool lent = true; lent;) { // (Each has one less to lend)
        lent = false;
        given_codes more = {0};
        for (int i = 0; i < codes.count; i++) {
            if (!given_read_edit(c, codes.items[i])) continue;
            lent = true;
            given_queue(&more, codes.items[i]);
            for (int k = 0; k < codes.items[i]->callers.count; k++) given_queue(&more, codes.items[i]->callers.items[k]);
        }
        given_settle(c, &more, 0);
    }
    // Now that it's known what every call changes. (What that adds, an entity and the World to read, changes nothing)
    given_codes again = {0};
    for (bool stale = true; stale;) {
        stale = false;
        for (int i = 0; i < codes.count; i++) {
            given_code *code = codes.items[i];
            if (!given_reads_again(c, code, &stale)) continue;
            for (int k = 0; k < code->callers.count; k++) given_queue(&again, code->callers.items[k]);
        }
    }
    given_settle(c, &again, 0);
    given_settle_values(&codes);
    for (int i = 0; i < codes.count; i++) given_refuse(c, codes.items[i]);
    for (int i = 0; i < codes.count; i++) given_write_params(c, codes.items[i]);
    for (int i = 0; i < codes.count; i++) {
        given_code *code = codes.items[i];
        c->unit = code->code->unit;
        if (code->input && code->code != code->input && code->needs.count) { // Said, and it takes no parameter to be of it
            *code->body = given_new_stmt(S_BLOCK, (*code->body)->at);
            continue;
        }
        if (!given_writes(code)) continue;
        given_walk w = {.c = c, .code = code, .mode = GIVEN_WRITE};
        *code->body = given_stmt(&w, *code->body);
        for (int k = 0; code->code->kind == DECL_SYSTEM && k < code->needs.count; k++) { // A binding nothing reads after all
            const given_need *need = &code->needs.items[k];
            for (int n = 0; need->kind == GIVEN_QUERY && n < need->as.query.count; n++) {
                param *p = &need->as.query.items[n];
                if (p->mode != PARAM_READ || p->given_kept || !(p->given_reread || p->given_bound)) continue;
                p->mode = PARAM_WITH;
                p->name = (str){0};
            }
        }
    }
    for (int i = declared; i < prog->decls.count; i++) { // The functions made meanwhile, which make no others
        decl *made = prog->decls.items[i];
        if (!made->given_code) continue; // (A type first named there: an instance of one)
        c->unit = made->unit;
        given_write_params(c, made->given_code);
        given_walk w = {.c = c, .code = made->given_code, .mode = GIVEN_WRITE};
        made->body = given_stmt(&w, made->body);
    }
    c->unit = NULL;
}
