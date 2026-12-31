// Included by lower.c: functions that are no Actor's: those of a namespace or of none, the
// static ones of a class the match hasn't, and a USTRUCT's methods, constructors and operators. Each is a function of the
// Purr's. One that gives a T& and is one `return` is read where it's called, so what it names can be changed there.

// How far a value is from what a parameter takes, as C++ ranks the ways there: it is one, a small number made an int32 or a
// float a double, any other way of C++'s own, a pointer made a bool, and last what a type's own code does
enum { EXACT = 0, PROMOTED = 10, CONVERTED = 20, POINTS = 30, MADE = 40, UNKNOWN = 45 };

// Whether a text is C++'s own, a const TCHAR* as TEXT("Red") is, which C++ makes an FString only where nothing nearer goes
static bool bare_text(const value v)
{
    const str n = v.type->name;
    return v.type->kind == K_STRING && (is_literal(v) || (n.len && n.ptr[n.len - 1] == '*'));
}

// How far `from` is from what `to` takes, -1 where it can't be one: which of several of a name a call is of
static int fits(const value v, const expr *e, const type *to)
{
    const type *from = v.type;
    if (e && e->kind == E_MAKE && !e->type) return to->kind == K_STRUCT || to->kind == K_LIST || to->kind == K_MAP || to->kind == K_SET || vector(to) || to->kind == K_QUAT || to->kind == K_TURN ? CONVERTED : POINTS;
    if (from->kind == K_BAD || to->kind == K_BAD || to->kind == K_AUTO) return UNKNOWN;
    if (bare_text(v)) return to->kind == K_BOOL ? POINTS : to->kind != K_STRING ? -1 : to->name.len && to->name.ptr[to->name.len - 1] == '*' ? EXACT : MADE;
    if (from->kind == K_STRING && to->kind == K_STRING && is_fname(from) != is_fname(to)) return MADE;
    if ((from->kind == K_OBJECT && to->kind == K_OBJECT) || (from->kind == K_ASSET && to->kind == K_ASSET)) {
        int far = 0;
        for (const decl *d = from->of; d; d = d->parent, far++)
            if (d == to->of) return far ? CONVERTED + (far < 9 ? far : 9) : EXACT;
        return to->of && to->of->face && is_a(from->of, to->of) ? CONVERTED + 9 : -1;
    }
    if (same(from, to)) return EXACT;
    if ((number(from) || from->kind == K_BOOL) && (number(to) || to->kind == K_BOOL))
        return (from->kind < K_INT && to->kind == K_INT) || (from->kind == K_FLOAT && to->kind == K_DOUBLE) ? PROMOTED : CONVERTED;
    if (from->kind == K_NULL && (to->kind == K_OBJECT || to->kind == K_CLASS || to->kind == K_ASSET || to->kind == K_PLAYER || is_area(to))) return CONVERTED;
    if (from->kind == K_TURN && to->kind == K_QUAT) return MADE;
    if (from->kind == K_CLASS && to->kind == K_CLASS) return is_a(from->of, to->of) ? CONVERTED : -1;
    if (to->kind == K_BOOL && (from->kind == K_OBJECT || from->kind == K_FOUND || from->kind == K_CLASS || from->kind == K_ASSET || is_area(from))) return POINTS;
    if (from->kind == K_STRUCT && to->kind == K_STRUCT) return is_a(from->of, to->of) ? CONVERTED : -1;
    return -1;
}

static method *made_by(lowering *l, value v, const type *to);

// ...and by the project's own code, whose way C++ takes last: a constructor of `to`'s with no `explicit`, or `from`'s own operator
static int fits_made(lowering *l, const value v, const expr *e, const type *to)
{
    const int far = fits(v, e, to);
    if (far >= 0 || (v.type->kind != K_STRUCT && to->kind != K_STRUCT)) return far;
    const bool turns = v.type->kind == K_STRUCT && !v.type->of->purr && methods_named(l, v.type->of, str_from(text("operator " STR_FMT, STR_ARG(to->name)))).count;
    return turns || made_by(l, v, to) ? MADE : -1;
}

// What `e` is, with nothing of it written
static value looked_at(lowering *l, const expr *e, const type *to)
{
    const bool said = l->said, gone = l->lost;
    const int made_before = l->made;
    const since had = put_so_far(l);
    const int puts = l->puts, effects = l->effects, linked = l->linked.count, waited = l->waited;
    l->said = false;
    l->looks++;
    const value v = to ? lower_for(l, e, to) : lower_expr(l, e);
    l->looks--;
    l->linked.count = linked;
    l->waited = waited;
    l->puts = puts;
    l->effects = effects;
    l->said = said;
    l->lost = gone;
    l->made = made_before;
    take_back(l, had);
    return v;
}

// Which of `all` a call with these values is of: the nearest one, as C++ picks it
static method *pick(lowering *l, const methods *all, const expr *call, const value *self)
{
    const int args = call->args.count;
    method *best = all->items[0];
    if (all->count == 1) return best;
    value given[16];
    for (int i = 0; i < args && i < 16; i++)
        given[i] = call->args.items[i]->kind == E_MAKE && !call->args.items[i]->type ? (value){.type = &bad} : looked_at(l, call->args.items[i], NULL);
    int least = 1 << 20;
    for (int k = 0; k < all->count; k++) {
        method *m = all->items[k];
        settle_params(m);
        int needed = m->params.count, far = 0;
        while (needed > 0 && m->params.items[needed - 1].value) needed--;
        if (args < needed || args > m->params.count || args > 16) continue;
        for (int i = 0; i < args && far >= 0; i++) {
            const param *p = &m->params.items[i];
            const int one = p->changes && !same(given[i].type, p->type) ? -1 : fits_made(l, given[i], call->args.items[i], p->type);
            far = one < 0 ? -1 : far + one * 4;
        }
        if (far < 0) continue;
        if (self && m->constant == self->place) far++; // The const one is for what can't be changed
        if (far >= least) continue;
        least = far;
        best = m;
    }
    l->none_of = least == 1 << 20 ? *all : (methods){0};
    return best;
}

// Those named `n` of `d`, or of the nearest it derives from that has one
static methods methods_named(lowering *l, decl *d, const str n)
{
    methods all = {0};
    for (; d && !all.count; d = d->parent) {
        cpp_parse_decl(&l->prog, d);
        for (int i = 0; i < d->methods.count; i++)
            if (str_eq(d->methods.items[i]->name, n) && !d->methods.items[i]->makes && !d->methods.items[i]->hidden) vec_push(all, d->methods.items[i]);
        for (int f = 0; f < d->faces.count && !all.count; f++) { // A static function of an interface it implements
            const methods of = methods_named(l, d->faces.items[f], n);
            for (int i = 0; i < of.count; i++)
                if (of.items[i]->is_static) vec_push(all, of.items[i]);
        }
    }
    return all;
}

// What `of`'s code, run for `d`, a USTRUCT that derives from it, calls by the name `n`: its own, but where one is virtual
static methods methods_seen(lowering *l, decl *of, decl *d, const str n)
{
    methods all = methods_named(l, of, n);
    for (int i = 0; of != d && i < all.count; i++) {
        const method *root = all.items[i]->root ? all.items[i]->root : all.items[i];
        for (int k = 0; k < d->methods.count; k++) {
            method *m = d->methods.items[k];
            if (!str_eq(m->name, n) || (root->is_virtual ? m->hidden || cpp_same_method(d, m) != cpp_same_method(d, root) : m->root != root)) continue;
            all.items[i] = m;
            break;
        }
    }
    return all;
}

// Whether `end` is all of `whole`, or its last names: Swords of Combat::Swords
static bool ends_in(const str whole, const str end)
{
    const int more = whole.len - end.len;
    return more >= 0 && str_eq((str){whole.ptr + more, end.len}, end) && (!more || whole.ptr[more - 1] == ':');
}

// Whether the code at `at` has `m`, of no class, declared before it: in its own file, or in a header
static bool declared_for(const method *m, const loc at)
{
    bool has = m->at.file == at.file || cpp_in_header(m->at);
    for (int i = 0; i < m->also.count; i++) has |= m->also.items[i].file == at.file || cpp_in_header(m->also.items[i]);
    return has;
}

// Those of a namespace, or, with no `scope`, of any the code may be using: its own first. `hidden`: those the code at `at`
// has no declaration of, which Unreal compiles only where it joins the two files, and not the ones it has
static methods free_of(lowering *l, const str scope, const str n, const loc at, const bool hidden)
{
    methods all = {0};
    const str own = l->within ? l->within->within : (str){0};
    for (int nearest = scope.len ? 1 : 0; nearest < 2 && !all.count; nearest++)
        for (int i = 0; i < l->prog.decls.count; i++) {
            decl *d = l->prog.decls.items[i];
            if (!d->free || (scope.len ? !ends_in(d->within, scope) && !ends_in(scope, d->within) : !nearest && !str_eq(d->within, own))) continue;
            cpp_parse_functions(&l->prog, d, n);
            for (int k = 0; k < d->methods.count; k++)
                if (str_eq(d->methods.items[k]->name, n) && declared_for(d->methods.items[k], at) != hidden) vec_push(all, d->methods.items[k]);
        }
    return all;
}

static methods free_named(lowering *l, const str scope, const str n, const loc at)
{
    const methods all = free_of(l, scope, n, at, false);
    return all.count ? all : free_of(l, scope, n, at, true);
}

// How the code writes it: FStack::Weight, Combat::Falloff, Falloff
static char *said_function(const method *m)
{
    const str of = m->owner->free ? m->owner->within : m->owner->name;
    return text(STR_FMT "%s" STR_FMT, STR_ARG(of), of.len ? "::" : "", STR_ARG(m->name));
}

// Whether `m` takes as many values as `call` hands it. False once an error says what it takes, `name` as the code has it
static bool takes_all(lowering *l, const expr *call, const method *m, const char *name)
{
    const int args = call->args.count, most = m->params.count;
    const methods all = l->none_of;
    l->none_of = (methods){0};
    int least = most;
    while (least > 0 && m->params.items[least - 1].value) least--;
    if (args >= least && args <= most) return true;
    if (all.count) {
        sb each = {0};
        for (int i = 0; i < all.count; i++) {
            sb_printf(&each, "%s(", !i ? "" : i + 1 < all.count ? ", " : " or ");
            for (int k = 0; k < all.items[i]->params.count; k++) sb_printf(&each, "%s" STR_FMT, k ? ", " : "", STR_ARG(said_name(all.items[i]->params.items[k].type)));
            sb_printf(&each, ")");
        }
        SAY(l, call->at, "PUE0005: %s doesn't take %s", name, args == 0 ? "nothing" : args == 1 ? "this one value" : text("these %d values", args));
        NOTE(l, "it takes %s", each.data);
        return false;
    }
    if (least == most) SAY(l, call->at, "PUE0005: %s takes %d value%s, not %d", name, most, most == 1 ? "" : "s", args);
    else SAY(l, call->at, "PUE0005: %s takes %d to %d values, not %d", name, least, most, args);
    return false;
}

static stmt *stmt_again(const stmt *s, bool others);

// Another of `e`, for a function's code that is written where it's called. `others`: its `this` is the Actor it's called on, which
// may be any, and goes by its name there
static expr *expr_again(const expr *e, const bool others)
{
    if (!e) return NULL;
    expr *const is = NEW(expr);
    *is = *e;
    if (others && e->kind == E_THIS) {
        is->kind = E_NAME;
        is->name = this_name;
        return is;
    }
    is->a = expr_again(e->a, others);
    is->b = expr_again(e->b, others);
    is->c = expr_again(e->c, others);
    is->args.items = arena_alloc(sizeof(expr *) * (size_t)(is->args.cap = e->args.count + 1));
    for (int i = 0; i < e->args.count; i++) is->args.items[i] = expr_again(e->args.items[i], others);
    if (e->code) {
        is->code = NEW(method);
        *is->code = *e->code;
        is->code->body = stmt_again(e->code->body, others);
    }
    return is;
}

// ...of a statement, which each writing of has one of its own of, as it's held to account by itself (lower_lambda): what the
// function's caller goes on with may call the function again
static stmt *stmt_again(const stmt *s, const bool others)
{
    if (!s) return NULL;
    stmt *const is = NEW(stmt);
    *is = *s;
    is->e = expr_again(s->e, others);
    is->step = expr_again(s->step, others);
    is->init = stmt_again(s->init, others);
    is->body = stmt_again(s->body, others);
    is->other = stmt_again(s->other, others);
    is->list.items = arena_alloc(sizeof(stmt *) * (size_t)(is->list.cap = s->list.count + 1));
    for (int i = 0; i < s->list.count; i++) is->list.items[i] = stmt_again(s->list.items[i], others);
    return is;
}

// The one line of a function that gives a T&, whose value is what it names. NULL for any other
static const expr *names_a_place(lowering *l, method *m)
{
    if (!m->refers || !cpp_body(&l->prog, m) || l->inlined > 8) return NULL;
    cpp_parse_body(&l->prog, m);
    const stmt *line = m->body->list.count == 1 ? m->body->list.items[0] : NULL;
    return line && line->kind == S_RETURN ? line->e : NULL;
}

// Whether all a statement returns is *this
static bool only_itself(const stmt *s)
{
    if (!s) return true;
    for (int i = 0; i < s->list.count; i++)
        if (!only_itself(s->list.items[i])) return false;
    return (s->kind != S_RETURN || (s->e && s->e->kind == E_UNARY && op(s->e, "*") && s->e->a->kind == E_THIS)) && only_itself(s->body) && only_itself(s->other);
}

// Whether `m` is a USTRUCT's that gives itself back, FStack& Add(int32 More) { ...; return *this; }: it returns nothing in
// the Purr, and what the call is of goes on
static bool gives_itself(lowering *l, method *m)
{
    if (m->itself) return m->itself == 'y';
    m->itself = 'n';
    if (!m->refers || m->is_static || m->makes || !loose(m) || !cpp_body(&l->prog, m)) return false;
    cpp_parse_body(&l->prog, m);
    if (only_itself(m->body)) m->itself = 'y';
    return m->itself == 'y';
}

// Whether some method named `n` gives a T&: what it's called on is worked out once, and is written where it is
static bool may_refer(const lowering *l, const str n)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        for (int k = 0; k < d->methods.count; k++)
            if (d->methods.items[k]->refers && str_eq(d->methods.items[k]->name, n)) return true;
    }
    return false;
}

typedef VEC(value) values;
typedef VEC(const expr *) exprs;

static value any_assets(lowering *l, const expr *call, method *m, const methods *over, const value *self, values *given, const exprs *from); // assets.inc

// `gives`, the one line of `m`, with these values: what it names, where it is. `self`: what `m` is called on, NULL for
// this Actor, or nothing
static value read_there(lowering *l, const loc at, const method *m, const value *self, const value *given, const expr *gives)
{
    const int had = l->locals.count, sets = l->sets;
    const expr *line = l->line;
    const decl *within = l->within;
    const bool *was = hide(l, 0);
    l->inlined++;
    if (self) {
        value *is = NEW(value);
        *is = *self;
        add_local(l, this_name, self->type)->is = is;
    }
    for (int i = 0; i < m->params.count; i++) {
        value v = given[i];
        if (!v.simple && !v.place && !v.is_constant) {
            const char *name = text("purrGiven%d", ++l->made);
            put(l, at, "%s %s = %s;", type_name(l, v.type, at), name, v.s);
            v = (value){.s = (char *)(uintptr_t)name, .type = v.type, .simple = true};
        }
        bind(l, &m->params.items[i], v, true);
    }
    const decl *written = l->written;
    l->within = loose(m) || self ? m->owner : NULL;
    l->written = m->root ? m->root->owner : NULL;
    l->line = NULL;
    l->sets = 0;
    value v = lower_expr(l, self && self->type->kind == K_OBJECT ? expr_again(gives, true) : gives);
    if (m->returns->kind != K_BAD && m->returns->kind != K_AUTO && !same(v.type, m->returns)) v = widened(l, v, m->returns, at);
    l->inlined--;
    l->within = within;
    l->written = written;
    l->line = line;
    l->sets = sets;
    unhide(l, 0, had, was);
    return v;
}

// What a call gives each parameter of `m`: its values, and what the code writes for each. False once an error is said
static bool given_values(lowering *l, const expr *call, const method *m, values *given, exprs *from)
{
    const int args = call->args.count, most = m->params.count;
    if (!takes_all(l, call, m, said_function(m))) return false;
    const bool captures = l->captures;
    l->captures |= m->refers;
    for (int i = 0; i < most; i++) {
        const expr *e = i < args ? call->args.items[i] : cpp_parse_value(&l->prog, m->params.items[i].value);
        const value v = m->params.items[i].changes ? lower_place(l, e, m->params.items[i].type) : lower_for(l, e, m->params.items[i].type);
        vec_push(*given, v);
        vec_push(*from, e);
        if (v.type->kind == K_BAD && m->params.items[i].type->kind != K_BAD) return false;
    }
    l->captures = captures;
    return true;
}

// A call of a simulated class's method that gives a T& and is one `return`: what it names. False for any other
static bool read_method(lowering *l, const expr *call, method *m, const value *on, value *gives)
{
    const expr *there = names_a_place(l, m);
    if (!there || (on && on->type->kind == K_OBJECT && base_asked(l, m->owner, there))) return false;
    settle_params(m);
    values given = {0};
    exprs from = {0};
    *gives = given_values(l, call, m, &given, &from) ? read_there(l, call->at, m, on, given.items, there) : lost(l);
    return true;
}

// The name of a function in the Purr: FStack_Weight, FSlot_Op_eqeq
static char *purr_name(const method *m)
{
    static const char *const signs[] = {"=eq", "<lt", ">gt", "+add", "-sub", "*mul", "/div", "%rem", "[at", "(of", "!not", "&and", "|or", "^xor", "~inv"};
    sb name = {0};
    const bool sign = str_starts_with_c(m->name, "operator");
    sb_printf(&name, STR_FMT "_", STR_ARG(m->owner->name));
    if (m->hidden && m->root) sb_printf(&name, STR_FMT "_", STR_ARG(m->root->owner->name));
    sb_printf(&name, "%s", m->makes ? "Make" : sign ? "Op_" : "");
    for (int i = sign ? (int)strlen("operator") : 0; !m->makes && i < m->name.len; i++) {
        const char c = m->name.ptr[i];
        const char *word = NULL;
        for (size_t k = 0; k < sizeof signs / sizeof *signs; k++)
            if (signs[k][0] == c) word = signs[k] + 1;
        if (word) sb_put(&name, word);
        else if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_') sb_putn(&name, &c, 1);
    }
    if (m->again) sb_printf(&name, "__%d", m->again + 1);
    return name.data;
}

// Whether `e` asks anything of what a constructor is making: this, a field of it, or a method
static bool asks_own(lowering *l, const method *m, const expr *e)
{
    if (!e) return false;
    if (e->kind == E_THIS || e->code) return true;
    bool given = false;
    for (int i = 0; e->kind == E_NAME && i < m->params.count; i++) given |= str_eq(m->params.items[i].name, e->name);
    if (e->kind == E_NAME && !given && (field_of(m->owner, e->name, NULL) || methods_named(l, m->owner, e->name).count)) return true;
    for (int i = 0; i < e->args.count; i++)
        if (asks_own(l, m, e->args.items[i])) return true;
    return asks_own(l, m, e->a) || asks_own(l, m, e->b) || asks_own(l, m, e->c);
}

// FStack(3, 0.5f), of a constructor that only sets fields, `: Count(InCount), Weight(InWeight) { }`: the fields themselves,
// which a default and a constant may be too. False for one with more to it
static bool fields_made(lowering *l, const loc at, method *m, const value *given, const expr *const *from, value *gives)
{
    cpp_parse_body(&l->prog, m);
    expr *made_of = NEW(expr);
    *made_of = (expr){.kind = E_MAKE, .at = at, .type = struct_type(m->owner), .braces = true};
    for (int i = 0; i < m->body->list.count; i++) {
        const stmt *s = m->body->list.items[i];
        if (s->kind != S_EXPR || s->e->kind != E_ASSIGN || !op(s->e, "=") || asks_own(l, m, s->e->b)) return false;
        const expr *to = s->e->a;
        if (to->kind == E_UNARY && to->a->kind == E_THIS && m->body->list.count == 1) { // : FStack(3, 0.5f), another of its constructors
            made_of = s->e->b;
            break;
        }
        const field *f = to->kind == E_MEMBER && to->a->kind == E_THIS ? field_of(m->owner, to->name, NULL) : NULL;
        if (!f || f->constant) return false;
        for (int k = 0; k < made_of->names.count; k++)
            if (str_eq(made_of->names.items[k], to->name)) return false;
        vec_push(made_of->names, to->name);
        vec_push(made_of->args, s->e->b);
    }
    value *const all = arena_alloc(sizeof(value) * (size_t)(m->params.count + 1));
    for (int i = 0; i < m->params.count; i++) {
        all[i] = given[i];
        const type *t = m->params.items[i].type;
        if (!same(all[i].type, t)) {
            all[i] = widened(l, given[i], t, from[i]->at);
            all[i].is_constant = given[i].is_constant;
        }
        if (!l->m) all[i].simple = true; // No line can keep it, and nothing between changes it
    }
    *gives = read_there(l, at, m, NULL, all, made_of);
    return true;
}

// A call of `m` with its parameters' values, each written as `from` has it. `line`: nothing takes what it gives
static value run_function(lowering *l, const loc at, const bool line, method *m, const value *self, const value *given, const expr *const *from)
{
    const int count = m->params.count;
    for (int i = 0; i < count; i++)
        if (given[i].type->kind == K_BAD && m->params.items[i].type->kind != K_BAD) return lost(l);
    if (!cpp_body(&l->prog, m)) {
        SAY(l, at, "PUE0009: %s has no body in the project's sources", said_function(m));
        NOTE(l, "write it in a .cpp of the game's Source folder, which is what the match is built of. A function only Unreal has is called from Tick, which runs every "
                "frame on this machine");
        return lost(l);
    }
    value made_of;
    if (m->makes && fields_made(l, at, m, given, from, &made_of)) return made_of;
    if (!l->m) {
        SAY(l, at, "PUE0002: a default is a value, and %s is code", said_function(m));
        NOTE(l, "set the field where the Actor comes into the match: ON(Spawned) void Begin() { ... }");
        return lost(l);
    }
    const expr *there = names_a_place(l, m);
    if (there) return read_there(l, at, m, self, given, there);
    if (says_shows(l, at, m)) return lost(l);
    calls(l, m, true, false);
    lents lends = {0};
    sb out = {0};
    sb_printf(&out, "%s(", version(l, m, m->owner));
    bool comma = false;
    value on = {0};
    if (self) {
        on = *self;
        if (on.type->of != m->owner) on = made(as(l, on, self_type(m->owner), at), self_type(m->owner));
        if (sets_self(m)) {
            lent it = {0};
            if (!on.place && !on.local) { // MakeStack().Take(1): its own, which nothing sees after
                it.name = text("purrOn%d", ++l->made);
                put(l, at, "mut %s %s = %s;", type_name(l, on.type, at), it.name, on.s);
            } else if (!lend(l, &(expr){.kind = E_NAME, .at = at}, on, &it)) return lost(l);
            else vec_push(lends, it);
            on.s = it.name;
            on.type = struct_type(m->owner);
        }
        sb_put(&out, on.s);
        comma = true;
    }
    for (int i = 0; i < count; i++) {
        const param *p = &m->params.items[i];
        char *s;
        if (p->changes) {
            lent it;
            if (!same(given[i].type, p->type)) {
                SAY(l, from[i]->at, "PUE0005: this is " STR_FMT ", and " STR_FMT "& goes here", STR_ARG(said_name(given[i].type)), STR_ARG(said_name(p->type)));
                return lost(l);
            }
            if (!lend(l, from[i], given[i], &it)) return lost(l);
            if (given[i].type->kind == K_TIMER) names_any(l, given[i]);
            vec_push(lends, it);
            s = it.name;
        } else s = as(l, given[i], p->type, from[i]->at);
        sb_printf(&out, "%s%s", comma ? ", " : "", s);
        comma = true;
    }
    sb_put(&out, ")");
    if (self && gives_itself(l, m)) {
        const value gone = all_back(l, at, true, made(out.data, &t_void), &lends);
        if (line) return gone;
        if (gone.s[0]) put(l, at, "%s;", gone.s);
        return self->place ? *self : made(on.s, on.type);
    }
    return all_back(l, at, line, (value){.s = out.data, .type = waits(m) && line ? &t_void : m->returns, .gave = m->refers ? m : NULL}, &lends);
}

// ...as the code calls it. `exact`: this one, where it's an asset's and virtual, as Super's and UGun::Cost() are
static value called(lowering *l, const expr *call, const methods *all, const value *self, const bool exact)
{
    method *m = pick(l, all, call, self);
    settle_params(m);
    if (!self && !m->is_static) {
        SAY(l, call->at, "PUE0002: %s is called on a " STR_FMT, said_function(m), STR_ARG(m->owner->name));
        return lost(l);
    }
    if (hand_over(l, call, m, m->is_static ? NULL : self)) return made("", &t_void);
    const expr *const on = self && !self->place && !self->local && sets_self(m) && call->a && call->a->kind == E_MEMBER ? call->a->a : NULL;
    if (on && (!l->looks || l->asking) && (gave_in(l, on) || copied_in(l, on)) && !can_change(l, on, *self)) return lost(l); // Row(1).Grow(3), where that names one of Rows
    values given = {0};
    exprs from = {0};
    if (!given_values(l, call, m, &given, &from)) return lost(l);
    if (self && !exact && self->type->kind == K_ASSET && m->is_virtual) {
        const methods over = overriders(l, m, self->type->of);
        if (over.count) return any_assets(l, call, m, &over, self, &given, &from);
    }
    if (!may_alias(l, m, m->is_static ? NULL : self, call->a && call->a->kind == E_MEMBER ? call->a->a : NULL, given.items, from.items, given.count)) return lost(l);
    return run_function(l, call->at, l->line == call, m, m->is_static ? NULL : self, given.items, from.items);
}

static value function_call(lowering *l, const expr *call, const methods *all, const value *self)
{
    return called(l, call, all, self, false);
}

// Falloff(Distance), in code of the class or the namespace it's in: a function of the project's by this name. False where
// there's none
static bool named_call(lowering *l, const expr *call, const str n, value *gives)
{
    decl *in = (decl *)(uintptr_t)(l->within ? l->within : l->m ? l->m->owner : l->in);
    if (in && !in->free) {
        const methods own = l->written ? methods_seen(l, (decl *)(uintptr_t)l->written, in, n) : methods_named(l, in, n);
        if (own.count && loose(own.items[0])) {
            const local *it = find_local(l, this_name);
            value self = {0};
            if (it) self = lower_expr(l, &(expr){.kind = E_NAME, .at = call->at, .name = this_name});
            *gives = function_call(l, call, &own, it ? &self : NULL);
            return true;
        }
        if (own.count) return false;
    }
    const methods all = free_of(l, (str){0}, n, call->at, false);
    if (all.count) *gives = function_call(l, call, &all, NULL);
    return all.count > 0;
}

// ...another file's, where Unreal has none of the name
static bool hidden_call(lowering *l, const expr *call, const str n, value *gives)
{
    const methods all = free_of(l, (str){0}, n, call->at, true);
    if (all.count) *gives = function_call(l, call, &all, NULL);
    return all.count > 0;
}

// Combat::Falloff(Distance), UCombatLibrary::Falloff(Distance), FStack::Of(3)
static bool scoped_call(lowering *l, const expr *call, const str of, const str n, value *gives)
{
    const decl *const in = l->within ? l->within : l->m ? l->m->owner : NULL;
    decl *d = in && in->asset && str_eq_c(of, "Super") ? in->parent : cpp_find(&l->prog, of);
    const bool own = d && !d->simulated && !d->apart && !d->purr && !d->free && d->kind != D_ENUM;
    const methods all = own ? methods_named(l, d, n) : d && !d->free ? (methods){0} : free_named(l, of, n, call->at);
    if (!all.count) return false;
    const local *it = own ? find_local(l, this_name) : NULL; // FWeapon::Damage(), of what it derives from
    value self = {0};
    if (it) self = lower_expr(l, &(expr){.kind = E_NAME, .at = call->at, .name = this_name});
    if (it && ((self.type->kind != K_STRUCT && self.type->kind != K_ASSET) || !is_a(self.type->of, d))) it = NULL;
    const methods own_one = it && self.type->kind == K_STRUCT ? methods_seen(l, d, self.type->of, n) : all;
    *gives = called(l, call, &own_one, it ? &self : NULL, true);
    return true;
}

// A function by its name where a lambda goes: Algo::CountIf(Ages, IsOld), &Combat::IsOld. False for anything else
static bool ask_function(lowering *l, const expr *written, const value *items, const int count, value *gives)
{
    while (written->kind == E_PAREN || (written->kind == E_UNARY && op(written, "&"))) written = written->a;
    if (written->kind != E_NAME && written->kind != E_SCOPE) return false;
    if (written->kind == E_NAME && find_local(l, written->name)) return false;
    decl *of = written->kind == E_SCOPE ? cpp_find(&l->prog, written->scope) : NULL;
    const methods all = of && !of->free ? methods_named(l, of, written->name) : free_named(l, written->kind == E_SCOPE ? written->scope : (str){0}, written->name, written->at);
    method *best = NULL;
    int least = 1 << 20;
    for (int i = 0; i < all.count; i++) {
        settle_params(all.items[i]);
        if (all.items[i]->params.count != count || !all.items[i]->is_static || !loose(all.items[i])) continue;
        int far = 0;
        for (int k = 0; k < count && far >= 0; k++) {
            const int one = fits(items[k], NULL, all.items[i]->params.items[k].type);
            far = one < 0 ? -1 : far + one;
        }
        if (far < 0 || far >= least) continue;
        least = far;
        best = all.items[i];
    }
    if (!best) return false;
    const expr *from[] = {written, written};
    *gives = run_function(l, written->at, false, best, NULL, items, from);
    return true;
}

// ---------------------------------------------------------------------------
// Operators and constructors of a USTRUCT's

// `a sign b`, as the project's own operator has it. False where it has none
static bool own_operator(lowering *l, const expr *e, const value a, const value b, const char *sign, value *gives)
{
    if ((a.type->kind != K_STRUCT || a.type->of->purr) && (b.type->kind != K_STRUCT || b.type->of->purr)) return false;
    const str name = str_from(text("operator%s", sign));
    method *best = NULL;
    int least = 1 << 20;
    methods own = {0};
    if (a.type->kind == K_STRUCT) own = methods_named(l, a.type->of, name);
    const methods apart = free_named(l, (str){0}, name, e->at);
    for (int i = 0; i < own.count + apart.count; i++) {
        method *m = i < own.count ? own.items[i] : apart.items[i - own.count];
        settle_params(m);
        const bool member = i < own.count;
        if (m->params.count != (member ? 1 : 2)) continue;
        const int x = member ? 0 : fits_made(l, a, e->a, m->params.items[0].type), y = fits_made(l, b, e->b, m->params.items[member ? 0 : 1].type);
        if (x < 0 || y < 0 || x + y >= least) continue;
        best = m;
        least = x + y;
    }
    if (!best && strcmp(sign, "==") == 0 && same(a.type, b.type)) best = own_equals(l, a.type);
    if (!best) {
        if (strcmp(sign, "!=") != 0 || !own_operator(l, e, a, b, "==", gives)) return false; // C++ makes the one of the other
        if (gives->type->kind != K_BAD) *gives = made(text("!%s", wrap(*gives)), &t_bool);
        return true;
    }
    const bool member = best->params.count == 1;
    const value both[] = {a, b};
    const expr *const from[] = {e->a, e->b};
    *gives = may_alias(l, best, member ? &a : NULL, e->a, both + member, from + member, 2 - member) ? run_function(l, e->at, false, best, member ? &a : NULL, both + member, from + member) : lost(l);
    return true;
}

// The == a USTRUCT of the project's has in its code
static method *written_equals(lowering *l, const type *t)
{
    if (t->kind != K_STRUCT || t->of->purr) return NULL;
    const str name = str_from("operator==");
    const methods own = methods_named(l, t->of, name), apart = free_named(l, (str){0}, name, t->of->at);
    for (int i = 0; i < own.count; i++)
        if (own.items[i]->params.count == 1 && same(own.items[i]->params.items[0].type, t) && cpp_body(&l->prog, own.items[i])) return own.items[i];
    for (int i = 0; i < apart.count; i++)
        if (apart.items[i]->params.count == 2 && same(apart.items[i]->params.items[0].type, t) && same(apart.items[i]->params.items[1].type, t)) return apart.items[i];
    return NULL;
}

// `d`'s fields beside Other's, as its `= default` is in C++, and as Blueprint compares any: those of one within it that has no ==
// of its own too. `at`: which of the struct's they are, "Worn."
static void each_field(lowering *l, sb *out, decl *d, const char *at, const int inside)
{
    cpp_parse_decl(&l->prog, d);
    for (int i = 0; i < d->fields.count; i++) {
        const type *t = d->fields.items[i].type;
        const char *its = text("%s" STR_FMT, at, STR_ARG(d->fields.items[i].name));
        if (d->fields.items[i].constant) continue;
        if (t->kind == K_STRUCT && !t->of->purr && inside < 16 && !written_equals(l, t)) each_field(l, out, t->of, text("%s.", its), inside + 1);
        else sb_printf(out, "%s%s == Other.%s", out->len ? " && " : "", its, its);
    }
}

// What compares two of a USTRUCT's, which its containers search by: its own ==, or its fields
static method *own_equals(lowering *l, const type *t)
{
    if (t->kind != K_STRUCT || t->of->purr) return NULL;
    decl *const d = t->of;
    method *const own = d->same ? d->same : written_equals(l, t);
    if (own) return own;
    sb all = {0};
    each_field(l, &all, d, "", 0);
    const char *lines = text("{ return %s; }", all.len ? all.data : "true");
    tok *const from = cpp_lex(&(source){.path = "", .text = lines, .len = strlen(lines)});
    for (tok *one = from;; one++) {
        one->at = d->at;
        if (one->kind == T_EOF) break;
    }
    method *const m = d->same = NEW(method);
    *m = (method){.name = str_from("operator=="), .at = d->at, .owner = d, .returns = &t_bool, .constant = true, .from = from};
    vec_push(m->params, ((param){.name = str_from("Other"), .type = struct_type(d), .refers = true, .at = d->at}));
    for (int i = 0; i < d->methods.count; i++) m->again += str_eq(d->methods.items[i]->name, m->name);
    vec_push(d->methods, m);
    return m;
}

// Whether two items are one, as Unreal's containers ask: text whatever its case, a USTRUCT by its own == or its fields
static char *same_items(lowering *l, const loc at, const value a, const char *b)
{
    method *m = own_equals(l, a.type);
    if (!m) return text("%s == %s", a.type->kind == K_STRING ? in_small(a) : a.s, b);
    calls(l, m, true, false);
    const char *asks = version(l, m, m->owner);
    if (does(l, m)) {
        SAY(l, at, "PUE0002: %s reads the match, and what an array searches by can't", said_function(m));
        NOTE(l, "search by a lambda: IndexOfByPredicate([&](const " STR_FMT "& One) { return ...; })", STR_ARG(a.type->of->name));
        return lost(l).s;
    }
    return text("%s(%s, %s)", asks, a.s, b);
}

// A struct's constructors, but one of no values, which is its fields' defaults
static methods constructors(lowering *l, decl *d)
{
    methods all = {0};
    cpp_parse_decl(&l->prog, d);
    for (int i = 0; i < d->methods.count; i++)
        if (d->methods.items[i]->makes) vec_push(all, d->methods.items[i]);
    return all;
}

// The one a lone `v` is made a `to` by, where that's not a value of it. NULL for none
static method *made_by(lowering *l, const value v, const type *to)
{
    if (to->kind != K_STRUCT || to->of->purr) return NULL;
    const methods all = constructors(l, to->of);
    method *best = NULL;
    int least = 1 << 20;
    for (int i = 0; i < all.count; i++) {
        method *m = all.items[i];
        settle_params(m);
        if (m->asked || (m->params.count > 1 && !m->params.items[1].value)) continue;
        const int far = fits(v, NULL, m->params.items[0].type);
        if (far < 0 || far >= least) continue;
        least = far;
        best = m;
    }
    return best;
}

// `v`, made a `to` by what the project's code has for it: a constructor of `to`'s, `v`'s operator bool, or the fields of
// what `v` derives from. False where it has none
static bool converted(lowering *l, const value v, const type *to, const loc at, char **s)
{
    const expr from = {.kind = E_NAME, .at = at};
    if (v.type->kind == K_STRUCT && to->kind == K_STRUCT && is_a(v.type->of, to->of)) { // FWeapon Any = Bow: the part of it that is one
        const char *all = v.s;
        if (!v.simple) {
            all = text("purrWhole%d", ++l->made);
            put(l, at, "%s %s = %s;", type_name(l, v.type, at), all, v.s);
        }
        sb out = {0};
        sb_printf(&out, to->of->plain_purr ? "%s(" : "%s {", type_name(l, to, at));
        bool comma = false;
        for (int i = 0; i < to->of->fields.count; i++) {
            const field *f = &to->of->fields.items[i];
            if (f->constant) continue;
            const field *its = f;
            for (int k = 0; k < v.type->of->fields.count; k++)
                if (str_eq(v.type->of->fields.items[k].name, f->name)) its = &v.type->of->fields.items[k];
            if (to->of->plain_purr) sb_printf(&out, "%s%s.%s", comma ? ", " : "", all, purr_of(its));
            else sb_printf(&out, "%s %s = %s.%s", comma ? "," : "", purr_of(f), all, purr_of(its));
            comma = true;
        }
        sb_put(&out, to->of->plain_purr ? ")" : " }");
        *s = out.data;
        return true;
    }
    if (v.type->kind == K_STRUCT && !v.type->of->purr) {
        const methods all = methods_named(l, v.type->of, str_from(text("operator " STR_FMT, STR_ARG(to->name))));
        if (all.count) {
            *s = run_function(l, at, false, all.items[0], &v, NULL, NULL).s;
            return true;
        }
    }
    method *m = made_by(l, v, to);
    if (!m) return false;
    VEC(value) given = {0};
    VEC(const expr *) froms = {0};
    vec_push(given, v);
    vec_push(froms, &from);
    for (int i = 1; i < m->params.count; i++) {
        const expr *e = cpp_parse_value(&l->prog, m->params.items[i].value);
        const value more = lower_for(l, e, m->params.items[i].type);
        vec_push(given, more);
        vec_push(froms, e);
    }
    *s = run_function(l, at, false, m, NULL, given.items, froms.items).s;
    return true;
}

// FStack(3, 0.5f), of a USTRUCT with constructors. False where C++ sets its fields in order
static bool constructed(lowering *l, const expr *e, value *gives)
{
    const methods all = constructors(l, e->type->of);
    if (!all.count || !e->args.count || e->names.count) return false;
    *gives = function_call(l, &(expr){.kind = E_CALL, .at = e->at, .args.items = e->args.items, .args.count = e->args.count}, &all, NULL);
    return true;
}

// What of a USTRUCT's own code would make the match's differ from Unreal's
static void check_made(lowering *l, const decl *d)
{
    if (d->empty) {
        SAY(l, d->empty->at, "PUE0002: " STR_FMT "'s constructor of no values has code of its own, and the match makes one of its fields' defaults", STR_ARG(d->name));
        NOTE(l, "give each field its default where it's declared, int32 Count = 3;, or after the constructor's ':'");
    }
    for (int i = 0; i < d->methods.count; i++) {
        const method *m = d->methods.items[i];
        const bool copies = m->makes ? m->params.count == 1 && m->params.items[0].refers && m->params.items[0].type->of == d : str_eq_c(m->name, "operator=");
        if (!copies || !m->from) continue;
        SAY(l, m->at, "PUE0002: the match copies a " STR_FMT " whole, so it can't say how itself", STR_ARG(d->name));
        NOTE(l, "take this off, or write = default; for what it differs in, a method of its own that the code calls");
    }
}

// Swap(A, B), Exchange(A, B), which is another name for it, and MoveTemp(Kept), which leaves a container empty. False
// where `n` is none of them
static bool moving_call(lowering *l, const expr *call, const str n, value *gives)
{
    const bool swaps = str_eq_c(n, "Swap") || str_eq_c(n, "Exchange"), moves = str_eq_c(n, "MoveTemp") || str_eq_c(n, "MoveTempIfPossible");
    if (!swaps && !moves) return false;
    if (!takes(l, call, moves ? 1 : 2, moves ? 1 : 2)) return *gives = lost(l), true;
    const value a = lower_place(l, call->args.items[0], NULL);
    if (a.type->kind == K_BAD) return *gives = a, true;
    const bool empties = a.type->kind == K_LIST || a.type->kind == K_MAP || a.type->kind == K_SET || a.type->kind == K_STRING;
    if (moves && (!empties || (!a.place && !a.local))) return *gives = a, true;
    if (!can_change(l, call->args.items[0], a)) return *gives = lost(l), true;
    const value b = swaps ? lower_place(l, call->args.items[1], NULL) : a;
    if (b.type->kind == K_BAD || (swaps && !can_change(l, call->args.items[1], b))) return *gives = lost(l), true;
    if (!same(a.type, b.type)) {
        SAY(l, call->at, "PUE0005: " STR_FMT " takes two of a type, and these are " STR_FMT " and " STR_FMT, STR_ARG(n), STR_ARG(said_name(a.type)), STR_ARG(said_name(b.type)));
        return *gives = lost(l), true;
    }
    char *const was = text("purrWas%d", ++l->made);
    put(l, call->at, "%s %s = %s;", type_name(l, a.type, call->at), was, a.s);
    write_to(l, a);
    put_change(l, call->at, a, "", text(" = %s", moves ? default_of(l, a.type, call->at) : b.s));
    if (swaps) {
        write_to(l, b);
        put_change(l, call->at, b, "", text(" = %s", was));
    }
    *gives = swaps ? made("", &t_void) : (value){.s = was, .type = a.type, .simple = true};
    return true;
}

// Every function that is reached, and the searches by a USTRUCT's own ==
static void put_functions(lowering *l)
{
    for (int i = 0; i < l->prog.decls.count; i++) {
        const decl *d = l->prog.decls.items[i];
        for (int k = 0; !d->simulated && k < d->methods.count; k++)
            if (d->methods.items[k]->reached) lower_method(l, d->methods.items[k]);
        if (!d->finds) continue;
        method *const m = own_equals(l, struct_type((decl *)(uintptr_t)d));
        put(l, (loc){0}, "int " STR_FMT "_FindIn(List<%s> all, %s one)", STR_ARG(d->name), decl_name(l, d), decl_name(l, d));
        put(l, (loc){0}, "{");
        put(l, (loc){0}, "    for (mut int i = 0; i < all.count; i++)");
        put(l, (loc){0}, "        if (%s(all[i], one)) return i;", purr_name(m));
        put(l, (loc){0}, "    return -1;");
        put(l, (loc){0}, "}");
        put(l, (loc){0}, "");
    }
}
