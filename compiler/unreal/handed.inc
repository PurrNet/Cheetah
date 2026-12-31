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
    bool captures, straight;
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
    return (scope){l->within, l->written, l->line, l->block, l->asked, l->handing, l->sets, l->writing, l->inlined, l->captures, l->straight};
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
    l->straight = s.straight;
}

// What `e` is reached through, NULL for a name or what is made there
static const expr *reached_by(const expr *e)
{
    if (e->kind == E_PAREN || e->kind == E_MEMBER || e->kind == E_INDEX || (e->kind == E_UNARY && op(e, "*"))) return e->a;
    return e->kind == E_CALL && e->a->kind == E_MEMBER ? e->a->a : NULL;
}

// What `e`, a part of a line, is by itself
static value part_of(lowering *l, const expr *e)
{
    const bool part = l->part;
    const int sets = l->sets; // What's asked of the line is still to be done
    naming *const names = l->naming;
    l->part = true;
    l->sets = 0;
    l->naming = NULL;
    const value v = looked_at(l, e, NULL);
    l->part = part;
    l->sets = sets;
    l->naming = names;
    return v;
}

// The copy that `e`, a call, would change, by what it's called on or by a T& it takes: the first of them. NULL for none.
// `gives`: what it gives
static const expr *changed_in(lowering *l, const expr *e, value *gives)
{
    const expr *const wanted = l->wanted, *const asked_in = l->asked_in;
    l->wanted = NULL;
    l->asked_in = e;
    const value v = part_of(l, e);
    const expr *const copy = l->wanted;
    l->wanted = wanted;
    l->asked_in = asked_in;
    if (gives) *gives = v;
    return copy;
}

// What of that is worked out first and is a copy here of a place in C++: a ?: of two, or a call, one it hands on by a T& before
// what it gives itself. NULL for none
static const expr *copied_in(lowering *l, const expr *e)
{
    const expr *of = reached_by(e);
    if (of && e->kind != E_PAREN) { // Which Actor or asset it is is all that's asked of a pointer
        const type_kind k = part_of(l, of).type->kind;
        if (k == K_OBJECT || k == K_ASSET) of = NULL;
    }
    const expr *const first = of ? copied_in(l, of) : NULL;
    if (first) return first;
    if (e->kind != E_COND && e->kind != E_CALL && e->kind != E_INDEX) return NULL; // (a USTRUCT's own operator[])
    value v;
    const expr *const handed_on = changed_in(l, e, &v);
    return handed_on ? handed_on : v.either || v.gave ? e : NULL;
}

static bool may_copy(const expr *e)
{
    for (const expr *at = e; at; at = reached_by(at))
        if (at->kind == E_COND || at->kind == E_CALL || at->kind == E_INDEX) return true;
    return false;
}

// ...asked only of what may be one. A look goes on with the copy, which has the place's type
static const expr *copy_changed(lowering *l, const expr *e) { return !l->looks && may_copy(e) ? copied_in(l, e) : NULL; }

// The function whose copy `e` is, or is in, where its lines couldn't be written here
static const method *gave_in(const lowering *l, const expr *e)
{
    while (reached_by(e)) e = reached_by(e);
    const local *const v = e->kind == E_NAME ? find_local(l, e->name) : NULL;
    return v && v->is ? v->is->gave : NULL;
}

// `e`, with `is` in place of `of`. `e` itself where that isn't in it
static const expr *standing(const expr *e, const expr *of, const expr *is)
{
    if (!e || e == of) return e ? is : NULL;
    expr with = *e;
    with.a = (expr *)(uintptr_t)standing(e->a, of, is);
    with.b = (expr *)(uintptr_t)standing(e->b, of, is);
    with.c = (expr *)(uintptr_t)standing(e->c, of, is);
    bool in = with.a != e->a || with.b != e->b || with.c != e->c;
    if (e->args.count) with.args.items = arena_alloc(sizeof(expr *) * (size_t)(with.args.cap = e->args.count));
    for (int i = 0; i < e->args.count; i++) {
        with.args.items[i] = (expr *)(uintptr_t)standing(e->args.items[i], of, is);
        in |= with.args.items[i] != e->args.items[i];
    }
    if (!in) return e;
    expr *const one = NEW(expr);
    *one = with;
    return one;
}

// What each call in `from` was asked of, said of the one in `to` it stood for (harmless)
static void tell_asked(const expr *from, const expr *to)
{
    if (!from || !to || from == to || from->kind != to->kind) return;
    ((expr *)(uintptr_t)to)->asked_of = from->asked_of;
    tell_asked(from->a, to->a);
    tell_asked(from->b, to->b);
    tell_asked(from->c, to->c);
    for (int i = 0; i < from->args.count; i++) tell_asked(from->args.items[i], to->args.items[i]);
}

typedef void with_expr(lowering *l, const expr *e, const void *of);

// `first`, a copy in `e`, and what is done with `e` once that is a place
typedef struct chosen_place {
    const expr *e, *first;
    with_expr *then;
    const void *of;
    bool ends; // ...after which the code never goes on
} chosen_place;

static void at_place(lowering *l, const expr *e, with_place *then, const void *of, bool ends);

static void go_on(lowering *l, const value v, const void *of)
{
    const chosen_place *const p = of;
    const int had = l->locals.count, fresh = l->fresh.count, chosen = l->chosen.count, waited = l->waited; // As lower_lines
    const expr *const with = standing(p->e, p->first, named_value(l, v, p->first->at));
    p->then(l, with, p->of);
    tell_asked(with, p->e);
    l->locals.count = had;
    l->fresh.count = fresh;
    l->chosen.count = chosen;
    l->waited = waited;
}

static void arm_place(lowering *l, const expr *e, const chosen_place *p)
{
    put(l, (loc){0}, "{");
    l->depth++;
    l->arms++;
    at_place(l, e, go_on, p, p->ends);
    l->arms--;
    l->depth--;
    put(l, (loc){0}, "}");
}

// Does `then` with `e`, in each of the places here where it's known which place `first` in it is
static void name_place(lowering *l, const expr *e, const expr *first, with_expr *then, const void *of, const bool ends)
{
    const chosen_place p = {e, first, then, of, ends};
    if (first->kind == E_COND) {
        put(l, first->at, "if (%s)", condition(l, first->a));
        arm_place(l, first->b, &p);
        put(l, (loc){0}, "else");
        arm_place(l, first->c, &p);
        return;
    }
    naming its = {.call = first, .then = go_on, .of = &p, .ends = ends};
    naming *const around = l->naming;
    l->naming = &its;
    const value v = lower_expr(l, first);
    l->naming = around;
    if (!its.done && v.type->kind != K_BAD) go_on(l, v, &p); // It stays a copy, which can_change says of a line that changes it
}

typedef struct place_then {
    with_place *then;
    const void *of;
    bool ends;
} place_then;

static void again_at(lowering *l, const expr *e, const void *of)
{
    const place_then *const next = of;
    at_place(l, e, next->then, next->of, next->ends);
}

// ...with the place `e` itself names
static void at_place(lowering *l, const expr *e, with_place *then, const void *of, const bool ends)
{
    const expr *const first = copied_in(l, e);
    if (first) {
        name_place(l, e, first, again_at, &(place_then){then, of, ends}, ends);
        return;
    }
    const value v = lower_place(l, e, NULL);
    if (v.type->kind != K_BAD) then(l, v, of);
}

static void as_line(lowering *l, const expr *e, const void *of)
{
    (void)of;
    lower_expr_stmt(l, e);
}

typedef struct given_to {
    const char *name;
    const type *type;
} given_to;

static void as_value(lowering *l, const expr *e, const void *of)
{
    const given_to *const to = of;
    const value v = lower_expr(l, e);
    if (v.type->kind != K_BAD) put(l, e->at, "%s = %s;", to->name, as(l, v, to->type, e->at));
}

// `e`, a call or a change that changes what `copy` in it is a copy of, written for each place that may be. What it gives is kept
// beside, where anything takes it
static value by_places(lowering *l, const expr *e, const expr *copy)
{
    value gives = {.type = &t_void};
    if (l->line != e) gives = looked_at(l, e, NULL);
    const type *const t = gives.type;
    const expr *const line = l->line;
    l->line = NULL;
    if (t->kind == K_VOID || t->kind == K_BAD) {
        name_place(l, e, copy, as_line, NULL, false);
        l->line = line;
        return t->kind == K_BAD ? lost(l) : made("", &t_void);
    }
    const given_to to = {text("purrGives%d", ++l->made), t};
    put(l, e->at, "mut %s %s = %s;", type_name(l, t, e->at), to.name, default_of(l, t, e->at));
    name_place(l, e, copy, as_value, &to, false);
    l->line = line;
    return (value){.s = (char *)(uintptr_t)to.name, .type = t, .simple = true, .either = gives.place || gives.gave || gives.either};
}

// What a call gives, or an item. One that would change a copy (can_change) is written with each place that may be of
static value read_placed(lowering *l, const expr *e)
{
    bool may = false;
    if (!l->looks) {
        const expr *const of = reached_by(e);
        may = of && may_copy(of);
        for (int i = 0; i < e->args.count; i++) may |= may_copy(e->args.items[i]);
    }
    const expr *const copy = may ? changed_in(l, e, NULL) : NULL;
    return copy ? by_places(l, e, copy) : read_expr(l, e);
}

// ---------------------------------------------------------------------------
// The lines of a block after T& Name = ...;, which are what is done with the place

typedef struct rest {
    const stmt *s, *block; // ...NULL for an if
    int at;        // Which of its lines the local is
    bool straight; // What was asked of them around it,
    bool now;      // ...and of the function that gives the place
    bool ends;     // They never go on past them
} rest;

// Whether a break or a continue in `s` is for a loop around it
static bool leaves_loop(const stmt *s, const bool in_switch)
{
    if (!s) return false;
    if (s->kind == S_BREAK) return !in_switch;
    if (s->kind == S_CONTINUE) return true;
    if (s->kind == S_FOR || s->kind == S_EACH || s->kind == S_WHILE || s->kind == S_DO) return false;
    for (int i = 0; i < s->list.count; i++)
        if (leaves_loop(s->list.items[i], in_switch || s->kind == S_SWITCH)) return true;
    return leaves_loop(s->body, in_switch || s->kind == S_SWITCH) || leaves_loop(s->other, in_switch);
}

static void lower_from(lowering *l, const stmt *block, int i);
static void lower_if(lowering *l, const stmt *s);
static const expr *handed_back(lowering *l, const expr *e);

static void rest_there(lowering *l, const expr *e, const void *of)
{
    const rest *const r = of;
    const stmt *const its = r->s->kind == S_IF ? r->s->init : r->s;
    const expr *const back = its->constant ? handed_back(l, e) : NULL, *const copy = back ? back : copied_in(l, e);
    if (copy) { // int32& Best = Larger(Row(1).Hp, Row(2).Hp);
        name_place(l, e, copy, rest_there, r, r->ends);
        return;
    }
    l->straight = r->straight;
    stmt *const names = NEW(stmt);
    if (!r->block) { // if (int32* It = Counts().Find(3)), whose own lines they are
        stmt *const one = NEW(stmt);
        *one = *r->s;
        *names = *r->s->init;
        names->e = (expr *)(uintptr_t)e;
        one->init = names;
        lower_if(l, one);
    } else {
        *names = *r->s;
        names->e = (expr *)(uintptr_t)e;
        lower_local(l, names);
        lower_from(l, r->block, r->at + 1);
    }
    l->straight = r->now;
}

// Items.Find(Id), whose T* is another name of the item
static bool finds(const expr *e)
{
    return e->kind == E_CALL && e->a->kind == E_MEMBER && str_eq_c(e->a->name, "Find");
}

// What a function that gives a T& is handed by a const T&, and may give back, where that's a ?: or what another one gives:
// Same(bFirst ? Hp : Mp). NULL for none
static const expr *handed_back(lowering *l, const expr *e)
{
    while (e && e->kind != E_CALL) e = reached_by(e);
    if (!e) return NULL;
    bool refers = false;
    for (int i = 0; i < l->prog.decls.count; i++)
        for (int k = 0; k < l->prog.decls.items[i]->methods.count; k++) {
            const method *const m = l->prog.decls.items[i]->methods.items[k];
            refers |= m->refers && str_eq(m->name, e->a->name);
        }
    for (int i = 0; refers && i < e->args.count; i++) {
        const expr *const arg = e->args.items[i], *const copy = may_copy(arg) ? copied_in(l, arg) : NULL;
        if (copy) return copy;
        const expr *const in = handed_back(l, arg);
        if (in) return in;
    }
    return handed_back(l, reached_by(e));
}

// bFirst ? Hp : Mp, of two that stay where they are: Purr has a name for what that gives (purr_ref)
static bool either_there(const expr *e)
{
    while (e->kind == E_PAREN) e = e->a;
    return e->kind == E_COND && !may_copy(e->b) && !may_copy(e->c);
}

// Writes `s`, and what is after it at `i` in `block`, where it's T& Name = ...; or T* Name = ....Find(...); of a copy, or an if of
// that. False for any other
static bool lower_named(lowering *l, const stmt *s, const stmt *block, const int i)
{
    const stmt *const names = s->kind == S_IF ? s->init : s;
    const bool many = l->arms >= 5; // Each writes them twice
    const bool may = !many && names && names->kind == S_LOCAL && names->e && names->e->kind != E_LAMBDA && (names->refers || finds(names->e));
    const expr *const back = may && names->constant && !l->looks ? handed_back(l, names->e) : NULL;
    const expr *const copy = back ? back : may ? copy_changed(l, names->e) : NULL;
    if (!copy) return false;
    const value is = looked_at(l, names->e, NULL);
    const type_kind k = is.type->kind;
    if (k != K_FOUND && (!names->refers || k == K_OBJECT || k == K_ASSET)) return false; // (a pointer to an Actor, whatever C++ calls it)
    rest its = {.s = s, .block = block, .at = i, .straight = l->straight};
    bool sets = false, leaves = false, returns = false, ends = false;
    for (int j = block ? i + 1 : 0; j < (block ? block->list.count : 1); j++) {
        const stmt *const line = block ? block->list.items[j] : s;
        sets |= stmt_changes(l, line, names->constant ? NULL : block ? block : s);
        leaves |= leaves_loop(line, false);
        returns |= returns_in(line);
        ends |= never_past(line);
    }
    if (!sets && (k == K_FOUND || names->constant)) return false; // (Any copy of what nothing changes after it is as good: lower_local)
    if (names->constant && k != K_FOUND && ((names->type->kind != K_AUTO && !same(names->type, is.type)) || either_there(names->e))) return false; // One of another type is a copy in C++ too
    const outcome had = block ? begin_stmt(l, s) : (outcome){0}; // (an if's is on)
    // The function's lines are in a loop of their own where it may return early, which a break of these would end
    l->straight = its.now = leaves || (returns && l->asked && !l->asked->blocks && !l->asked->straight);
    its.ends = ends && !its.now;
    name_place(l, names->e, copy, rest_there, &its, its.ends);
    l->straight = its.straight;
    if (block) end_stmt(l, s, had);
    return true;
}

// Whether a function may return before its last line
static bool returns_early(const stmt *body)
{
    bool early = body->list.items[body->list.count - 1]->kind != S_RETURN;
    for (int i = 0; i < body->list.count - 1; i++) early |= returns_in(body->list.items[i]);
    return early;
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
    const bool arm = returns_early(h->m->body);
    set_scope(l, h->around);
    l->arms += arm;
    h->to->then(l, place, h->to->of);
    l->arms -= arm;
    set_scope(l, its);
    for (int i = 0; i < h->had; i++) l->locals.items[i].hidden = true;
    unhide(l, h->had, had, was);
}

// return E; in the lines of a function that are written where it's called
static void give_place(lowering *l, const expr *e, const handed *h)
{
    l->straight = h->around.straight;
    at_place(l, e, hand_back, h, h->to->ends);
    l->straight = false;
}

// Whether each return in `s`, after which a function has no line, can be the last thing done: one in an if with lines after it,
// where those can go to its other side
static bool in_tail(const stmt *s)
{
    if (!returns_in(s) || s->kind == S_RETURN) return true;
    if (s->kind == S_IF) return in_tail(s->body) && in_tail(s->other);
    if (s->kind != S_BLOCK) return false;
    const int last = s->list.count - 1;
    for (int i = 0; i < last; i++) {
        const stmt *const line = s->list.items[i];
        if (!returns_in(line)) continue;
        if (line->kind != S_IF || line->init || !in_tail(line)) return false;
        const stmt *const goes_on = never_past(line->body) ? line->other : line->body;
        if (returns_in(goes_on) || (goes_on == line->body && !never_past(line->other))) return false;
    }
    return in_tail(s->list.items[last]);
}

// ...and puts them there
static void to_tail(stmt *s)
{
    if (!s || !returns_in(s)) return;
    if (s->kind == S_IF) {
        to_tail(s->body);
        to_tail(s->other);
    }
    for (int i = 0; s->kind == S_BLOCK && i < s->list.count; i++) {
        stmt *const line = s->list.items[i];
        if (!returns_in(line)) continue;
        if (i + 1 < s->list.count) {
            stmt **const goes_on = never_past(line->body) ? &line->other : &line->body;
            stmt *const more = NEW(stmt);
            *more = (stmt){.kind = S_BLOCK, .at = s->list.items[i + 1]->at};
            if (*goes_on) vec_push(more->list, *goes_on);
            for (int k = i + 1; k < s->list.count; k++) vec_push(more->list, s->list.items[k]);
            *goes_on = more;
            s->list.count = i + 1;
        }
        to_tail(line);
    }
}

// Writes the lines of `m` here, and at each of its returns what is done with what that names
static void lines_of(lowering *l, const loc at, const method *m, const handed *h, const bool others)
{
    const method its_own = {.body = stmt_again(m->body, others)};
    const stmt *const body = its_own.body;
    if (in_tail(body)) to_tail(its_own.body);
    const bool early = !in_tail(body) && !h->to->ends; // Its lines are in a loop, which each return leaves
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
    return m->body->list.count > 0 && !(l->straight && !in_tail(m->body)) && !(others && asks_base(l, m->owner, m->body, deep));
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
    set_scope(l, (scope){.within = loose(m) || on ? m->owner : NULL, .written = m->root ? m->root->owner : NULL, .handing = &h, .writing = l->writing, .inlined = l->inlined + 1, .straight = line && l->straight});
    const bool others = on && on->type->kind == K_OBJECT;
    if (line) at_place(l, others ? expr_again(line, true) : line, hand_back, &h, to->ends);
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
