// Included by lower.c: a place that ?: chooses, or that a function of more than one line gives (T&), where a loop goes through it
// or a line changes it. What Purr's ?: and its functions give is a copy, so what is done with the place is written once for each
// it may be: in an if and an else, or at each return of the function, whose lines are written here as a lambda's are.

typedef void with_place(lowering *l, value place, const void *of);

// Where code is written: in whose names, and what its return is
typedef struct scope {
    const decl *within, *written;
    const expr *line;
    const stmt *block;
    asked *asked;
    const handed *handing;
    int sets, writing, inlined;
    bool captures;
} scope;

struct handed {
    const method *m;
    const naming *to;
    scope around;    // Where it's called,
    int had;         // ...how many locals there were,
    const bool *was; // ...and which of them were hidden
};

static scope scope_of(const lowering *l)
{
    return (scope){l->within, l->written, l->line, l->block, l->asked, l->handing, l->sets, l->writing, l->inlined, l->captures};
}

static void set_scope(lowering *l, const scope s)
{
    l->within = s.within;
    l->written = s.written;
    l->line = s.line;
    l->block = s.block;
    l->asked = s.asked;
    l->handing = s.handing;
    l->sets = s.sets;
    l->writing = s.writing;
    l->inlined = s.inlined;
    l->captures = s.captures;
}

// What `e` is reached through that is worked out first and is a copy here of a place in C++: a ?: of two, or a call. NULL for none
static const expr *copied_in(lowering *l, const expr *e)
{
    const expr *of = e->kind == E_PAREN || e->kind == E_MEMBER || e->kind == E_INDEX ? e->a : e->kind == E_CALL && e->a->kind == E_MEMBER ? e->a->a : NULL;
    if (of && e->kind != E_PAREN) { // Which Actor or asset it is is all that's asked of a pointer
        const type_kind k = looked_at(l, of, NULL).type->kind;
        if (k == K_OBJECT || k == K_ASSET) of = NULL;
    }
    const expr *const first = of ? copied_in(l, of) : NULL;
    if (first) return first;
    if (e->kind != E_COND && e->kind != E_CALL && e->kind != E_INDEX) return NULL; // (a USTRUCT's own operator[])
    const value v = looked_at(l, e, NULL);
    return v.either || v.gave ? e : NULL;
}

// `e`, with `is` where `of` is in what it's reached through
static expr *standing(const expr *e, const expr *of, expr *is)
{
    if (e == of) return is;
    expr *const with = NEW(expr);
    *with = *e;
    with->a = standing(e->a, of, is);
    return with;
}

typedef struct chosen_place {
    const expr *e, *first;
    with_place *then;
    const void *of;
} chosen_place;

static void at_place(lowering *l, const expr *e, with_place *then, const void *of);

static void go_on(lowering *l, const value v, const void *of)
{
    const chosen_place *const p = of;
    const int had = l->locals.count;
    const expr *const with = standing(p->e, p->first, named_value(l, v, p->first->at));
    at_place(l, with, p->then, p->of);
    for (const expr *from = with, *to = p->e; to != p->first; from = from->a, to = to->a) ((expr *)(uintptr_t)to)->asked_of = from->asked_of; // (harmless)
    l->locals.count = had;
}

static void arm_place(lowering *l, const expr *e, const chosen_place *p)
{
    put(l, (loc){0}, "{");
    l->depth++;
    at_place(l, e, go_on, p);
    l->depth--;
    put(l, (loc){0}, "}");
}

// Does `then` with the place `e` names, in each of the places here where it's known which that is
static void at_place(lowering *l, const expr *e, with_place *then, const void *of)
{
    const expr *const first = copied_in(l, e);
    if (!first) {
        const value v = lower_place(l, e, NULL);
        if (v.type->kind != K_BAD) then(l, v, of);
        return;
    }
    const chosen_place p = {e, first, then, of};
    if (first->kind == E_COND) {
        put(l, first->at, "if (%s)", condition(l, first->a));
        arm_place(l, first->b, &p);
        put(l, (loc){0}, "else");
        arm_place(l, first->c, &p);
        return;
    }
    naming its = {.call = first, .then = go_on, .of = &p};
    naming *const around = l->naming;
    l->naming = &its;
    const value v = lower_expr(l, first);
    l->naming = around;
    if (!its.done && v.type->kind != K_BAD) go_on(l, v, &p); // It stays a copy, which can_change says of a line that changes it
}

// What a function gives, with which the code that called it goes on, by its own names
static void hand_back(lowering *l, value place, const void *of)
{
    const handed *const h = of;
    const type *const gives = h->m->returns;
    if (gives->kind != K_BAD && gives->kind != K_AUTO && !same(place.type, gives)) place = widened(l, place, gives, h->m->at);
    const scope its = scope_of(l);
    const int had = l->locals.count;
    const bool *const was = hide(l, h->had);
    for (int i = 0; i < h->had; i++) l->locals.items[i].hidden = h->was[i];
    set_scope(l, h->around);
    h->to->then(l, place, h->to->of);
    set_scope(l, its);
    for (int i = 0; i < h->had; i++) l->locals.items[i].hidden = true;
    unhide(l, h->had, had, was);
}

// Writes the lines of `m` here, and at each of its returns what is done with what that names
static void lines_of(lowering *l, const loc at, const method *m, const handed *h, const bool others)
{
    const method its_own = {.body = stmt_again(m->body, others)};
    const stmt *const body = its_own.body, *const end = body->list.items[body->list.count - 1];
    bool early = end->kind != S_RETURN; // It may return before its last line
    for (int i = 0; i < body->list.count - 1; i++) early |= returns_in(body->list.items[i]);
    asked a = {.hands = h, .straight = !early, .left = text("purrLeft%d", ++l->made)};
    l->asked = &a;
    if (!early) {
        lower_lambda(l, &its_own);
        return;
    }
    const since so_far = put_so_far(l);
    l->depth++;
    lower_lambda(l, &its_own);
    if (!never_past(body)) put(l, (loc){0}, "break;");
    l->depth--;
    const taken its = take_back(l, so_far);
    if (a.leaves) put(l, at, "mut bool %s = false;", a.left);
    put(l, at, "while (true)");
    put(l, (loc){0}, "{");
    put_back(l, its);
    put(l, (loc){0}, "}");
}

static bool asks_base(lowering *l, const decl *of, const stmt *s, int deep);
static bool can_hand_past(lowering *l, method *m, bool others, int deep);

// The method `e` calls as what `of` derives from has it, Super::Weight(). NULL for any other
static method *base_of(lowering *l, const decl *of, const expr *e)
{
    if (e->kind != E_CALL || e->a->kind != E_SCOPE) return NULL;
    const decl *const d = str_eq_c(e->a->scope, "Super") ? of->parent : cpp_find(&l->prog, e->a->scope);
    method *const m = d && d->simulated && is_a(of, d) ? method_of(d, e->a->name) : NULL;
    return m && !m->is_static ? m : NULL;
}

// Whether `e` calls one, which Purr has no call of for another Actor
static bool base_asked(lowering *l, const decl *of, const expr *e)
{
    if (!e) return false;
    if (base_of(l, of, e)) return true;
    for (int i = 0; i < e->args.count; i++)
        if (base_asked(l, of, e->args.items[i])) return true;
    return (e->code && asks_base(l, of, e->code->body, 0)) || base_asked(l, of, e->a) || base_asked(l, of, e->b) || base_asked(l, of, e->c);
}

static bool given_base(lowering *l, const decl *of, const expr *call)
{
    for (int i = 0; i < call->args.count; i++)
        if (base_asked(l, of, call->args.items[i])) return true;
    return false;
}

// ...anywhere in `s` but in place of what it gives, which is written there too, `deep` functions in
static bool asks_base(lowering *l, const decl *of, const stmt *s, const int deep)
{
    if (!s) return false;
    for (int i = 0; i < s->list.count; i++)
        if (asks_base(l, of, s->list.items[i], deep)) return true;
    const expr *e = s->e;
    method *const m = s->kind == S_RETURN && e ? base_of(l, of, e) : NULL;
    if (m && !given_base(l, of, e) && can_hand_past(l, m, true, deep + 1)) e = NULL;
    return base_asked(l, of, e) || base_asked(l, of, s->step) || asks_base(l, of, s->init, deep) || asks_base(l, of, s->body, deep) || asks_base(l, of, s->other, deep);
}

// Whether the lines of `m` can be written where it's called: not those of one that calls itself, or of one that isn't the match's.
// `others`: called on another Actor. `deep`: how many functions are to be written around it that aren't yet
static bool can_hand_past(lowering *l, method *m, const bool others, const int deep)
{
    int around = deep;
    for (const handed *h = l->handing; h; h = h->around.handing, around++)
        if (h->m == m) return false;
    if (around > 8 || !m->refers || m->purr || m->local || m->absent || m->instead || view_call_of(m) || !cpp_body(&l->prog, m)) return false;
    cpp_parse_body(&l->prog, m);
    return m->body->list.count > 0 && !(others && asks_base(l, m->owner, m->body, deep));
}

static bool can_hand(lowering *l, method *m, const bool others)
{
    return can_hand_past(l, m, others, 0);
}

// `on`, an Actor code is asked of, by a name that stays that one's
static value which_one(lowering *l, const value on, const loc at)
{
    if (on.own || on.type->kind != K_OBJECT || (on.local && !is_changed(l, on.local->slot)) || !strncmp(on.s, "purrOn", 6) || !strcmp(on.s, "purrMe")) return on;
    char *const name = text("purrOn%d", ++l->made);
    put(l, at, "%s %s = %s;", type_name(l, on.type, at), name, on.s);
    return (value){.s = name, .type = on.type, .simple = true, .fresh = on.fresh, .chosen = on.chosen};
}

// Writes the lines of `m` for `call`, where that is the one whose place is asked for. `on`: what it's called on, NULL for this Actor
// or none. False for any other call
static bool hand_over(lowering *l, const expr *call, method *m, const value *on)
{
    naming *const to = l->naming;
    if (!to || to->call != call || !can_hand(l, m, on && on->type->kind == K_OBJECT)) return false;
    l->naming = NULL;
    to->done = true;
    settle_params(m);
    values given = {0};
    exprs from = {0};
    if (says_shows(l, call->at, m) || !given_values(l, call, m, &given, &from)) {
        lost(l);
        return true;
    }
    for (int i = 0; i < m->params.count; i++) {
        const param *const p = &m->params.items[i];
        if (!p->changes) continue;
        const type *const is = given.items[i].type;
        const bool alike = same(is, p->type);
        if (alike && can_change(l, from.items[i], given.items[i])) continue;
        if (!alike) SAY(l, from.items[i]->at, "PUE0005: this is " STR_FMT ", and " STR_FMT "& goes here", STR_ARG(said_name(is)), STR_ARG(said_name(p->type)));
        lost(l);
        return true;
    }
    const expr *const line = names_a_place(l, m);
    if (!line) { // Its locals are its own
        put(l, (loc){0}, "{");
        l->depth++;
    }
    value self = on ? *on : (value){0};
    if (on && !line) self = which_one(l, self, call->at); // Its lines may change which one that was
    if (on && on->type->kind == K_STRUCT && !on->place && !on->local) { // MakeStack().All(): its own
        self.s = text("purrOn%d", ++l->made);
        put(l, call->at, "mut %s %s = %s;", type_name(l, on->type, call->at), self.s, on->s);
        self = (value){.s = self.s, .type = on->type, .simple = true, .place = true};
    }
    handed h = {.m = m, .to = to, .around = scope_of(l), .had = l->locals.count};
    h.was = hide(l, 0);
    if (on) {
        value *const is = NEW(value);
        *is = self;
        add_local(l, this_name, self.type)->is = is;
    }
    for (int i = 0; i < m->params.count; i++) bind(l, &m->params.items[i], given.items[i], line || given.items[i].is_constant);
    set_scope(l, (scope){.within = loose(m) || on ? m->owner : NULL, .written = m->root ? m->root->owner : NULL, .handing = &h, .writing = l->writing, .inlined = l->inlined + 1});
    const bool others = on && on->type->kind == K_OBJECT;
    if (line) at_place(l, others ? expr_again(line, true) : line, hand_back, &h);
    else lines_of(l, call->at, m, &h, others);
    set_scope(l, h.around);
    unhide(l, 0, h.had, h.was);
    came(l, call); // What it wrote may all be its caller's
    if (!line) {
        l->depth--;
        put(l, (loc){0}, "}");
    }
    return true;
}

// ...of a simulated class's: `m` as the Actor's own class has it, where that is one under `seen`
static bool hand_any(lowering *l, const expr *call, method *m, const value *on, const decl *seen)
{
    naming *const to = l->naming;
    if (!to || to->call != call || !m->refers) return false;
    if (!on || on->own) { // This Actor's, or a component's of its own, whose class is known
        const bool part = on && on->type->of->component;
        method *const its = seen ? stands_in(m, part ? on->type->of : l->view) : m;
        const bool here = its->is_static || is_a(l->m->owner, its->owner);
        if (!can_hand(l, its, !here)) return false;
        if (!part && seen && m->is_virtual) calls(l, m, true, true); // The method being written is written for each class
        if (here) return hand_over(l, call, its, NULL);
        // Of a class under the method's, whose fields only an Actor of that has: they are reached as another's
        const value as_one = {.s = (char *)(uintptr_t)me(l), .type = pointer_to(its->owner), .simple = true};
        return hand_over(l, call, its, &as_one);
    }
    const methods over = seen ? overriders(l, m, seen) : (methods){0};
    if (!over.count) return hand_over(l, call, m, on);
    for (int i = 0; i < over.count; i++)
        if (!can_hand(l, over.items[i], true)) return false;
    const bool based = !m->absent && !m->pure;
    if (based && !can_hand(l, m, true)) return false;
    const value one = which_one(l, *on, call->at);
    for (int i = 0; i < over.count + based; i++) {
        method *const its = i < over.count ? over.items[i] : m;
        value as_one = one;
        if (i < over.count) {
            use(l, its->owner);
            as_one.type = pointer_to(its->owner);
            put(l, call->at, "%sif (%s.Has<%s>(%s))", i ? "else " : "", world(l, false), part_name(its->owner), one.s);
        } else put(l, (loc){0}, "else");
        put(l, (loc){0}, "{");
        l->depth++;
        l->naming = to;
        hand_over(l, call, its, &as_one);
        l->depth--;
        put(l, (loc){0}, "}");
    }
    return true;
}
