// Included by lower.c: the lambdas simulated code writes, and a loop that asks one of each item.
// A lambda is no function of the Purr's: its lines are written where it's asked, so what is around it is itself.

// Where the answer of the lambda being written goes
struct asked {
    const type *to;   // What it gives, NULL until a return of its own says
    bool blocks;      // A sort's, or a list's method's, whose returns are its block's
    bool once;        // It is one return and nothing else: `answer` is what that gives
    value answer;
    char *gives, *left; // Else what the answer is kept in, and that a return ended a loop of its own
    int loops;        // Its own loops around the line being written
    bool leaves;
    bool straight;    // No return but its last line's
    const handed *hands; // A function's that gives a place, with which its caller goes on at each return (handed.inc)
};

static bool returns_in(const stmt *s)
{
    if (!s) return false;
    if (s->kind == S_RETURN) return true;
    for (int i = 0; i < s->list.count; i++)
        if (returns_in(s->list.items[i])) return true;
    return returns_in(s->body) || returns_in(s->other);
}

// return X; in a lambda
static void lower_answer(lowering *l, const stmt *s)
{
    asked *a = l->asked;
    if (a->hands && s->e) at_place(l, s->e, hand_back, a->hands);
    else if (s->e && a->to && a->to->kind == K_VOID) { // Nothing takes what it gives
        if (s->e->kind == E_CALL) lower_expr_stmt(l, s->e);
        else {
            lower_expr(l, s->e);
            because(l, "nothing takes what it gives");
        }
        if (a->once) return;
    } else if (s->e) {
        value v = a->to && a->to->kind != K_VOID ? lower_for(l, s->e, a->to) : lower_expr(l, s->e);
        if (a->to && a->to->kind != K_VOID && !same(v.type, a->to)) v = widened(l, v, a->to, s->e->at);
        if (!a->to) a->to = v.type;
        if (a->once) {
            a->answer = v;
            because(l, in_the_line);
            return;
        }
        if (v.type->kind == K_VOID) {
            if (v.s[0]) put(l, s->at, "%s;", v.s);
        } else put(l, s->at, a->blocks ? "return %s;" : "%s = %s;", a->blocks ? v.s : a->gives, v.s);
    } else if (a->once) {
        because(l, ends_there);
        return;
    }
    if (a->blocks || a->straight) {
        because(l, ends_there);
        return;
    }
    if (a->loops) {
        a->leaves = true;
        put(l, s->at, "%s = true;", a->left);
    }
    put(l, s->at, "break;");
}

// The lambda `e` is, or the one a local of that name keeps, and how many of the locals were there when it was made. NULL
// for anything else
static const expr *lambda_of(const lowering *l, const expr *e, int *there)
{
    while (e->kind == E_PAREN) e = e->a;
    *there = l->locals.count;
    if (e->kind == E_LAMBDA) return e;
    const local *v = e->kind == E_NAME ? find_local(l, e->name) : NULL;
    if (!v || !v->lambda) return NULL;
    *there = v->there;
    return v->lambda;
}

// A parameter of a lambda's, as another name of what it's handed where it may be one. `lasts`: that stays what it is
// while the lambda runs
static void bind(lowering *l, const param *p, const value item, const bool lasts)
{
    if (!p->name.len) return;
    const type *t = p->type;
    if (t->kind == K_AUTO) t = item.type;
    else if (t->kind == K_BAD && t->of && (t->of->simulated || t->of->apart || t->of->asset) && (item.type->kind == K_OBJECT || item.type->kind == K_ASSET)) t = pointer_to(t->of); // const AGuard&
    const bool alike = same(t, item.type);
    if (p->changes && !(alike && item.place)) {
        SAY(l, p->at, "PUE0005: this lambda may change its " STR_FMT ", and what it's handed can't be changed", STR_ARG(p->name));
        NOTE(l, "take it by const &, or by value");
    }
    const bool copy = !p->changes && (!alike || (!p->refers && is_changed(l, l->slots)) || (!lasts && !(p->refers && item.simple)));
    local *v = add_local(l, p->name, t);
    if (copy) {
        v->constant = p->refers;
        const int slot = v->slot;
        const char *out = v->out = text("purr" STR_FMT "%d", STR_ARG(p->name), ++l->made); // It may be asked again in this block
        put(l, p->at, "%s%s %s = %s;", is_changed(l, slot) ? "mut " : "", type_name(l, t, p->at), out, as(l, item, t, p->at));
        return;
    }
    value *is = NEW(value);
    *is = item;
    is->type = t;
    is->place = p->changes || !p->refers; // A copy that is written is made one the next time through (is_changed)
    v->is = is;
}

static bool refuse_lambda(lowering *l, const expr *lambda, const int count)
{
    if (!lambda->code) {
        SAY(l, lambda->at, "PUE0005: " STR_FMT "<>() says which of two goes first, and this asks about %s", STR_ARG(lambda->name), count == 1 ? "one" : "something else");
        return true;
    }
    if (lambda->code->params.count == count) return false;
    SAY(l, lambda->at, "PUE0005: this lambda takes %d value%s, and it's handed %d", lambda->code->params.count, lambda->code->params.count == 1 ? "" : "s", count);
    return true;
}

// What was declared since a lambda was made isn't around it: hidden while its lines are written
static bool *hide(lowering *l, const int there)
{
    bool *was = arena_alloc((size_t)(l->locals.count - there + 1) * sizeof *was);
    for (int i = there; i < l->locals.count; i++) {
        was[i - there] = l->locals.items[i].hidden;
        l->locals.items[i].hidden = true;
    }
    return was;
}

static void unhide(lowering *l, const int there, const int had, const bool *was)
{
    l->locals.count = had;
    for (int i = there; i < had; i++) l->locals.items[i].hidden = was[i - there];
}

// &FSlot::Weight, &AGuard::IsDead: a member of the item, or what a method of it says
static value ask_member(lowering *l, const expr *written, const value item)
{
    const int had = l->locals.count;
    value *is = NEW(value);
    *is = item;
    is->place = false;
    add_local(l, str_from(" item"), item.type)->is = is; // No name of C++'s
    expr *of = NEW(expr), *member = NEW(expr), *call = NEW(expr);
    *of = (expr){.kind = E_NAME, .at = written->at, .name = str_from(" item")};
    *member = (expr){.kind = E_MEMBER, .at = written->at, .a = of, .name = written->a->name};
    *call = (expr){.kind = E_CALL, .at = written->at, .a = member};
    const value v = lower_expr(l, item.type->kind == K_OBJECT && item.type->of && method_of(item.type->of, written->a->name) ? call
        : item.type->kind == K_STRUCT && methods_named(l, item.type->of, written->a->name).count ? call : member);
    l->locals.count = had;
    return v;
}

// What the lambda `written` gives for these, its lines written here. `to`: what is asked of it, NULL for whatever it gives
static value ask(lowering *l, const expr *written, const value *items, const int count, const type *to, const bool lasts)
{
    int there;
    const expr *lambda = lambda_of(l, written, &there);
    if (!lambda && count == 1 && written->kind == E_UNARY && op(written, "&") && written->a->kind == E_SCOPE) {
        const value v = ask_member(l, written, items[0]);
        return !to || same(v.type, to) || v.type->kind == K_BAD ? v : widened(l, v, to, written->at);
    }
    value gives;
    if (!lambda && ask_function(l, written, items, count, &gives)) return !to || to->kind == K_VOID || same(gives.type, to) || gives.type->kind == K_BAD ? gives : widened(l, gives, to, written->at);
    if (!lambda) {
        SAY(l, written->at, "PUE0005: a lambda goes here");
        const char *of = items[0].type->kind == K_OBJECT && items[0].type->of ? text(STR_FMT "*", STR_ARG(items[0].type->of->name)) : text(STR_FMT "&", STR_ARG(said_name(items[0].type)));
        NOTE(l, "write one where it's asked: [&](const %s One%s) { return ...; }", of, count == 2 ? text(", const %s Other", of) : "");
        return lost(l);
    }
    if (refuse_lambda(l, lambda, count)) return lost(l);
    const method *code = lambda->code;
    const stmt *body = code->body, *end = body->list.count ? body->list.items[body->list.count - 1] : NULL;
    const expr *line = l->line;
    const bool captures = l->captures;
    const int sets = l->sets, had = l->locals.count;
    asked *outer = l->asked;
    const bool *was = hide(l, there);
    l->line = NULL;
    l->sets = 0;
    l->captures = false;
    for (int i = 0; i < count; i++) bind(l, &code->params.items[i], items[i], lasts);
    asked a = {.to = code->returns && code->returns->kind != K_AUTO && !(to && to->kind == K_VOID) ? code->returns : to, .once = true, .answer = made("", &t_void)};
    bool early = false; // It may return before its last line
    for (int i = 0; i < body->list.count; i++) early |= !(body->list.items[i] == end && end->kind == S_RETURN) && returns_in(body->list.items[i]);
    a.once = !early && body->list.count <= 1;
    a.straight = !early;
    l->asked = &a;
    if (a.once) lower_lambda(l, code);
    else {
        a.gives = text("purrGives%d", ++l->made);
        a.left = text("purrLeft%d", l->made);
        const since so_far = put_so_far(l);
        l->depth++;
        lower_lambda(l, code);
        if (early && end->kind != S_RETURN) put(l, (loc){0}, "break;");
        l->depth--;
        const taken its = take_back(l, so_far);
        const bool gives = a.to && a.to->kind != K_VOID;
        if (gives) put(l, written->at, "mut %s %s = %s;", type_name(l, a.to, written->at), a.gives, default_of(l, a.to, written->at));
        if (a.leaves) put(l, written->at, "mut bool %s = false;", a.left);
        if (early) put(l, written->at, "while (true)");
        put(l, (loc){0}, "{");
        put_back(l, its);
        put(l, (loc){0}, "}");
        if (gives) a.answer = (value){.s = a.gives, .type = a.to, .simple = true};
    }
    l->asked = outer;
    l->line = line;
    l->sets = sets;
    l->captures = captures;
    unhide(l, there, had, was);
    if (to && to->kind != K_VOID && a.answer.type->kind == K_VOID) {
        SAY(l, written->at, "PUE0005: this lambda returns nothing, and it's asked for " STR_FMT, STR_ARG(said_name(to)));
        return lost(l);
    }
    if (a.answer.type->kind == K_BAD) return lost(l);
    if (to && !same(a.answer.type, to)) a.answer = widened(l, a.answer, to, written->at);
    a.answer.place = false;
    a.answer.local = NULL;
    return a.answer;
}

// Whether `written` says yes to an item
static char *holds(lowering *l, const expr *written, const value item)
{
    return ask(l, written, &item, 1, &t_bool, true).s;
}

// IsOld(Slot): a lambda a local keeps, called
static value call_lambda(lowering *l, const expr *call)
{
    int there;
    const method *code = lambda_of(l, call->a, &there)->code;
    if (!takes_all(l, call, code, text(STR_FMT, STR_ARG(call->a->name)))) return lost(l);
    VEC(value) given = {0};
    for (int i = 0; i < code->params.count; i++) {
        const type *t = code->params.items[i].type;
        const expr *one = i < call->args.count ? call->args.items[i] : cpp_parse_value(&l->prog, code->params.items[i].value);
        const value v = t->kind == K_AUTO || t->kind == K_BAD ? lower_expr(l, one) : lower_for(l, one, t);
        if (v.type->kind == K_BAD) return lost(l);
        vec_push(given, v);
    }
    if (!may_bind(l, code, given.items, call)) return lost(l);
    return ask(l, call->a, given.items, given.count, l->line == call ? &t_void : NULL, false);
}

// auto IsOld = [&](const FSlot& Slot) { return Slot.Age > 3; };
static bool lambda_local(lowering *l, const stmt *s)
{
    if (!s->e || s->e->kind != E_LAMBDA || !s->e->code) return false;
    if (s->type->kind != K_AUTO && !(s->type->kind == K_BAD && str_starts_with_c(s->type->name, "TFunction"))) return false;
    if (s->e->copies) {
        SAY(l, s->e->at, "PUE0002: a lambda a local keeps takes what's around it by &, as it runs where it's called");
        NOTE(l, "write [&], or write the lambda in the call that takes it");
    }
    const int there = l->locals.count;
    local *v = add_local(l, s->name, &bad);
    v->lambda = s->e;
    v->there = there;
    v->constant = true;
    return true;
}

// ---------------------------------------------------------------------------
// Loops through a container, for the methods that ask something of each item

typedef struct round {
    value item;
    char *at; // Its place, of a loop that counts
} round;

typedef enum round_kind {
    R_EACH,  // Every item, in order
    R_COUNTS, // ...and which it is
} round_kind;

static void put_open(lowering *l)
{
    put(l, (loc){0}, "{");
    l->depth++;
}

static void put_close(lowering *l)
{
    l->depth--;
    put(l, (loc){0}, "}");
}

static bool is_find_all(const expr *e)
{
    return e->kind == E_CALL && e->a->kind == E_SCOPE && str_eq_c(e->a->scope, "Match") && str_eq_c(e->a->name, "FindAll");
}

// The class Match::FindAll<AClass>() goes through every one of, which the method then does. NULL once an error is said
static decl *found_class(lowering *l, const expr *e)
{
    decl *d = e->type ? e->type->of : NULL;
    if (d && d->apart && !apart_own(l, e->at, d->name, d)) return NULL;
    if (!d || (!d->simulated && !d->apart)) {
        const char *const why = e->type ? not_shared(l, e->type->name) : NULL;
        if (why) SAY(l, e->at, "PUE0004: %s", why);
        else SAY(l, e->at, "PUE0005: Match::FindAll takes a simulated class: Match::FindAll<AHero>()");
        return NULL;
    }
    if (d->constraint) use_constraints(l);
    l->physics |= d->wheel;
    use(l, d);
    needs *n = &l->m->needs;
    if (!has(n->queries.items, n->queries.count, d)) {
        vec_push(n->queries, d);
        l->grew = true;
    }
    return d;
}

// Match::FindAll<AClass>() as what is gone through: value.every, a list no line has made
static value every_one(lowering *l, const expr *e)
{
    decl *d = found_class(l, e);
    if (!d) return lost(l);
    type *t = NEW(type);
    *t = (type){.kind = K_LIST, .item = pointer_to(d), .name = {"TArray", 6}};
    return (value){.s = "default", .type = t, .every = d};
}

static round open_round(lowering *l, loc at, value v, const expr *written, round_kind kind);

// ...and as a list of them
static value listed_now(lowering *l, const loc at, const value v)
{
    if (!v.every) return v;
    char *all = text("purrAll%d", ++l->made);
    put(l, at, "mut %s %s = [];", type_name(l, v.type, at), all);
    const round r = open_round(l, at, v, NULL, R_EACH);
    put(l, at, "%s.Add(%s);", all, r.item.s);
    put_close(l);
    return (value){.s = all, .type = v.type, .simple = true, .place = true};
}

// Opens a loop through the container `v`, which put_close ends. `written`: what is asked of each item first, whose `auto&`
// may change it
static round open_round(lowering *l, const loc at, const value v, const expr *written, const round_kind kind)
{
    int there;
    const expr *lambda = written ? lambda_of(l, written, &there) : NULL;
    const param *p = lambda && lambda->code && lambda->code->params.count ? &lambda->code->params.items[0] : NULL;
    const bool listed = v.type->kind == K_LIST, changes = p && p->changes && v.place && listed, writes = changes && is_changed(l, l->slots);
    const int n = ++l->made;
    char *one = text("purrOne%d", n);
    if (v.every) {
        put(l, at, "foreach (var purrRow%d in every" STR_FMT ")", n, STR_ARG(v.every->name));
        put_open(l);
        local *row = add_local(l, (str){0}, v.type->item); // Which no code names: what's read of it is read at its row (other)
        row->row = text("purrRow%d", n);
        row->every = (decl *)(uintptr_t)v.every;
        row->out = one = text("purrRow%d.entity", n);
        return (round){.item = {.s = one, .type = v.type->item, .simple = true}};
    }
    if (!listed || (kind == R_EACH && !writes)) {
        const char *from = v.s;
        if (*from == '[') { // Written there: it's made first
            from = text("purrAll%d", n);
            put(l, at, "%s %s = %s;", type_name(l, v.type, at), from, v.s);
        }
        put(l, at, "foreach (var %s in %s)", one, from);
        put_open(l);
        if (v.type->kind != K_MAP) return (round){.item = {.s = one, .type = v.type->item, .simple = true, .place = changes}};
        entry *of = NEW(entry);
        *of = (entry){.row = one, .map = v};
        type *pair = NEW(type);
        *pair = (type){.kind = K_PAIR, .key = v.type->key, .item = v.type->item, .name = {"TPair", 5}};
        return (round){.item = {.s = one, .type = pair, .simple = true, .entry = of}};
    }
    char *i = text("purrI%d", n);
    const char *all = v.s;
    if (!writes && (v.entity || strchr(v.s, '('))) {
        all = text("purrAll%d", n);
        put(l, at, "%s %s = %s;", type_name(l, v.type, at), all, v.s);
    }
    put(l, at, "for (mut int %s = 0; %s < %s.count; %s++)", i, i, all, i);
    put_open(l);
    if (writes) return (round){.item = item_at(v, i, i), .at = i};
    put(l, at, "var %s = %s[%s];", one, all, i);
    return (round){.item = {.s = one, .type = v.type->item, .simple = true, .place = changes}, .at = i};
}

// Whether `a` goes before `b`, by the `<` C++ has for them
static char *before(lowering *l, const loc at, const value a, const value b)
{
    const type *t = a.type;
    expr whole = {.kind = E_NAME, .at = at};
    value own;
    if (own_operator(l, &(expr){.kind = E_BINARY, .at = at, .a = &whole, .b = &whole}, a, b, "<", &own)) return own.s;
    if (t->kind == K_STRING) return text("%s.CompareTo(%s) < 0", in_small(a), in_small(b)); // As Unreal's, whatever their case
    if (number(t) || t->kind == K_CHAR || t->kind == K_ENUM) return text("%s < %s", wrap(a), wrap(b));
    if (t->kind != K_BAD) {
        const char *name = t->kind == K_OBJECT && t->of ? text(STR_FMT, STR_ARG(t->of->name)) : text(STR_FMT, STR_ARG(said_name(t)));
        SAY(l, at, "PUE0005: there's no < for two of " STR_FMT, STR_ARG(said_name(t)));
        NOTE(l, "say which goes first by a lambda: [](const %s& A, const %s& B) { return A... < B...; }", name, name);
    }
    lost(l);
    return "false";
}

// Whether `a` goes before `b`, as `written` says: a lambda of the two, TLess<>(), TGreater<>(), or NULL for <
static char *goes_first(lowering *l, const loc at, const expr *written, const value a, const value b)
{
    int there;
    const expr *lambda = written ? lambda_of(l, written, &there) : NULL;
    if (written && !lambda) {
        SAY(l, written->at, "PUE0005: what says which goes first is a lambda, TLess<>() or TGreater<>()");
        return lost(l).s;
    }
    if (lambda && !lambda->code) return str_eq_c(lambda->name, "TGreater") ? before(l, at, b, a) : before(l, at, a, b);
    if (lambda) return ask(l, written, (value[]){a, b}, 2, &t_bool, true).s;
    return before(l, at, a, b);
}

// ---------------------------------------------------------------------------
// The list a line changes over and over

// Itself, or a copy where Purr has no name for it: another Actor's, one in an item. put_hand ends it
static value at_hand(lowering *l, const loc at, const value v)
{
    if (!v.entity && !copied(v, false)) {
        write_to(l, v);
        return v;
    }
    char *all = text("purrAll%d", ++l->made);
    put(l, at, "mut %s %s = %s;", type_name(l, v.type, at), all, v.s);
    return (value){.s = all, .type = v.type, .simple = true, .place = true};
}

static void put_hand(lowering *l, const loc at, const value v, const value hand, const char *where)
{
    if (hand.s != v.s) put_change(l, at, v, where, text(" = %s", hand.s));
}

// The lines of a lambda as a block of Purr's, whose names `items` are: its returns are the block's. False where it's no
// lambda with a return, which nothing is written for
static bool put_answers(lowering *l, const expr *written, const value *items, const int count)
{
    int there;
    const expr *lambda = written ? lambda_of(l, written, &there) : NULL;
    if (!lambda || !lambda->code || refuse_lambda(l, lambda, count) || !lambda->code->body->list.count || !returns_in(lambda->code->body)) return false;
    const int had = l->locals.count;
    asked *outer = l->asked, its = {.to = &t_bool, .blocks = true};
    const bool *was = hide(l, there);
    const expr *line = l->line;
    l->line = NULL;
    for (int i = 0; i < count; i++) bind(l, &lambda->code->params.items[i], items[i], true);
    l->asked = &its;
    lower_lambda(l, lambda->code);
    l->asked = outer;
    l->line = line;
    unhide(l, there, had, was);
    return true;
}

// `list`, sorted: the lines after are the sort's own block, which gives what goes_first says of the names it gave
static bool put_sort(lowering *l, const loc at, const char *list, const type *item, const expr *written, const expr *by)
{
    const int n = ++l->made;
    const value a = {.s = text("purrA%d", n), .type = item, .simple = true}, b = {.s = text("purrB%d", n), .type = item, .simple = true};
    put(l, at, "%s.Sort(%s, %s)", list, a.s, b.s);
    put_open(l);
    if (by) {
        const value x = ask(l, by, &a, 1, NULL, true), y = ask(l, by, &b, 1, NULL, true);
        put(l, at, "return %s;", goes_first(l, at, written, x, y));
    } else if (!put_answers(l, written, (value[]){a, b}, 2)) put(l, at, "return %s;", goes_first(l, at, written, a, b));
    put_close(l);
    return true;
}
