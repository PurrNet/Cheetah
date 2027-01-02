// Which lists stay in the code that made them: see stays.h, which has the list this goes by.
//
// `see` goes through the code by what's around each name. A name that nothing around it says is fine makes its list an object.
// What a function's result and its parameters do is known once all is gone through: each name has what it needs of those, and
// one that needs what isn't so isn't either, until nothing more falls.
#include "stays.h"

#include <stdio.h>
#include <string.h>

#include "find.h"
#include "objects.h"

typedef struct need { // Of a function of the game's: that its parameter `param` stays, or, at -1, its result
    int code, param;
} need;

typedef struct one_name {
    str name;
    bool given;  // Declared, and given nothing but what's new, as far as is known
    bool bad;    // Something else has it, or may
    int param;   // Which of the function's own parameters it is, or -1
    VEC(need) needs;
} one_name;

typedef struct one_code {
    decl *of;
    bool callable;      // A function whose parameters and result can stay
    bool as_value;      // ...but for its name being somewhere else than in a call
    bool result_bad, gives; // Some return gives no new one; some gives one
    bool result;
    VEC(one_name) names;
    VEC(need) results;  // What its result needs of other functions
    VEC(int) returned;  // Its own names it returns
    uint64_t wanted;    // Its parameters that some call hands a list that stays
} one_code;

typedef struct handed { // What a call hands a parameter: new, what another function gives, or a name of the code's own
    need to;
    int from, name; // The code, and its name, or -1
    need of;        // ...or whose result, at code >= 0
} handed;

typedef struct slots { // Names, each to a number
    int *at;
    int count, room;
} slots;

typedef struct finder {
    program *prog;
    VEC(one_code) all;
    slots functions;   // The names of `all`'s functions
    slots names;       // ...and of the names of the code being gone through
    VEC(handed) calls;
    int code;          // The one being gone through
    bool shut;         // Its names are in a block, a lambda or code that waits: none is fine there
} finder;

// ---------------------------------------------------------------------------
// Names

static uint32_t hash_of(const str name)
{
    uint32_t h = 2166136261u;
    for (int i = 0; i < name.len; i++) h = (h ^ (uint8_t)name.ptr[i]) * 16777619u;
    return h ^ h >> 15;
}

static str name_at(const finder *f, const slots *in, const int i) { return in == &f->functions ? f->all.items[i].of->name : f->all.items[f->code].names.items[i].name; }

static int *slot_of(const finder *f, const slots *in, const str name)
{
    uint32_t at = hash_of(name) & (uint32_t)(in->room - 1);
    while (in->at[at] && !str_eq(name_at(f, in, in->at[at] - 1), name)) at = (at + 1) & (uint32_t)(in->room - 1);
    return &in->at[at];
}

static int find(const finder *f, const slots *in, const str name) { return in->room && name.len ? *slot_of(f, in, name) - 1 : -1; }

static void note(const finder *f, slots *in, const int number)
{
    if (in->count * 2 >= in->room) {
        const slots old = *in;
        in->room = old.room ? old.room * 2 : 64;
        in->at = arena_alloc((size_t)in->room * sizeof *in->at);
        for (int i = 0; i < old.room; i++) if (old.at[i]) *slot_of(f, in, name_at(f, in, old.at[i] - 1)) = old.at[i];
    }
    *slot_of(f, in, name_at(f, in, number)) = number + 1;
    in->count++;
}

static one_code *code(finder *f) { return &f->all.items[f->code]; }

// The code's own name `name`, its number, which is one from here on if `add`
static int own(finder *f, const str name, const bool add)
{
    const int at = find(f, &f->names, name);
    if (at >= 0 || !add || !name.len) return at;
    const one_name one = {.name = name, .param = -1};
    vec_push(code(f)->names, one);
    note(f, &f->names, code(f)->names.count - 1);
    return code(f)->names.count - 1;
}

static void spoil(finder *f, const str name)
{
    const int at = own(f, name, true);
    if (at >= 0) code(f)->names.items[at].bad = true;
}

// The places of the mentions that are fine, and of those that aren't: `met` is every one this came by
static size_t mark_of(const loc at)
{
    const size_t parts[] = {(size_t)at.file + 1, (size_t)at.line, (size_t)at.col};
    size_t mark = 0;
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) mark = (mark ^ parts[i]) * 0x9E3779B97F4A7C15ull, mark ^= mark >> 29;
    return mark | 1;
}

static size_t *met_at(const stays_met *in, const size_t one)
{
    size_t at = (one * 0x9E3779B97F4A7C15ull >> 20) & (size_t)(in->room - 1);
    while (in->at[at] && in->at[at] != one) at = (at + 1) & (size_t)(in->room - 1);
    return &in->at[at];
}

static void meet(finder *f, const loc at)
{
    stays_met *const in = &f->prog->stays_met;
    if (in->count * 2 >= in->room) {
        const stays_met old = *in;
        in->room = old.room ? old.room * 2 : 1024;
        in->at = arena_alloc((size_t)in->room * sizeof *in->at);
        for (int i = 0; i < old.room; i++) if (old.at[i]) *met_at(in, old.at[i]) = old.at[i];
    }
    size_t *const slot = met_at(in, mark_of(at));
    if (!*slot) in->count++;
    *slot = mark_of(at);
}

// ---------------------------------------------------------------------------
// The code

static void see(finder *f, const expr *e);
static void see_stmt(finder *f, const stmt *s);
static void part_expr(const expr *e, void *with) { see(with, e); }
static void part_stmt(const stmt *s, void *with) { see_stmt(with, s); }
static void parts_of(finder *f, const expr *e) { each_part_of_expr(e, &(each_in){.expr = part_expr, .stmt = part_stmt, .with = f}); }

// The code's own name that `e` is, which nothing around it says is fine: -1 for another expression
static int own_of(finder *f, const expr *e) { return e && e->kind == E_NAME ? own(f, e->name, false) : -1; }

// ...and here it's fine
static bool fine(finder *f, const expr *e)
{
    const int at = f->shut ? -1 : own_of(f, e);
    if (at >= 0) meet(f, e->at);
    return at >= 0;
}

static bool own_method(const str name)
{
    static const char *const all[] = {"Add", "Insert", "RemoveAt", "Remove", "Clear", "Resize", "Contains", "IndexOf", "Sort", "Has", "Get", "TryGet", "Copy",
        "Any", "All", "Count", "FindIndex", "FindLastIndex", "First", "Where", "Select", "Fold", "Reduce", "RemoveAll"};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (str_eq_c(name, all[i])) return true;
    return false;
}

// The function of the game's that `e` calls by its name, or -1
static int called(const finder *f, const expr *e)
{
    if (e->kind != E_CALL || find(f, &f->names, e->name) >= 0) return -1;
    return find(f, &f->functions, e->name);
}

static int mentions(finder *f, const expr *e, int of);
typedef struct counting { finder *f; int of, count; } counting;
static void count_expr(const expr *e, void *with)
{
    counting *const c = with;
    if (own_of(c->f, e) == c->of) c->count++;
}
static void count_stmt(const stmt *s, void *with) { (void)s, (void)with; }
static int mentions(finder *f, const expr *e, const int of)
{
    counting c = {f, of, 0};
    each_in_expr(e, &(each_in){.expr = count_expr, .stmt = count_stmt, .with = &c});
    return c.count;
}

// A call's arguments: a name of the code's own goes on to a parameter that stays, if it's in no other argument
static void see_args(finder *f, const expr *e)
{
    const int to = called(f, e);
    for (int i = 0; i < e->args.count; i++) {
        const expr *const arg = e->args.items[i];
        const int name = own_of(f, arg);
        int others = 0;
        for (int k = 0; name >= 0 && k < e->args.count; k++) if (k != i) others += mentions(f, e->args.items[k], name);
        if (name < 0 || to < 0 || i >= 64 || f->shut || arg->is_out || e->arg_names.count || others) {
            see(f, arg);
            continue;
        }
        meet(f, arg->at);
        vec_push(code(f)->names.items[name].needs, ((need){to, i}));
        vec_push(f->calls, ((handed){.to = {to, i}, .from = f->code, .name = name, .of = {-1, 0}}));
    }
}

// Whether `e` is new, so nothing else has it: with what that needs of the game's functions in `needs`. What's in it is gone through
static bool is_new(finder *f, const expr *e, need *needs, int *count)
{
    enum { MOST = 8 };
    if (f->shut || !e) return false;
    if (e->kind == E_LIST) return true;
    if (e->kind == E_METHOD && (str_eq_c(e->name, "Copy") ? e->args.count == 0 : e->block && (str_eq_c(e->name, "Where") || str_eq_c(e->name, "Select")))) return true;
    if (e->kind == E_CONDITIONAL) return is_new(f, e->lhs, needs, count) && is_new(f, e->rhs, needs, count);
    const int by = called(f, e);
    if (by < 0 || *count == MOST) return false;
    needs[(*count)++] = (need){by, -1};
    return true;
}

static void see(finder *f, const expr *e)
{
    if (!e) return;
    switch ((int)e->kind) {
    case E_NAME: {
        const int at = own_of(f, e);
        if (at >= 0) code(f)->names.items[at].bad = true;
        const int by = at < 0 ? find(f, &f->functions, e->name) : -1;
        if (by >= 0) f->all.items[by].as_value = true;
        return;
    }
    case E_MEMBER: {
        const int by = find(f, &f->functions, e->member); // `Combat.Hit`, which may be that function as a value
        if (by >= 0) f->all.items[by].as_value = true;
        if (str_eq_c(e->member, "count") && fine(f, e->object)) return;
        break;
    }
    case E_INDEX:
        if (!fine(f, e->object)) see(f, e->object);
        see(f, e->lhs);
        return;
    case E_METHOD:
        if (own_method(e->name) && fine(f, e->object)) {
            const expr rest = *e;
            expr *const without = NEW(expr);
            *without = rest;
            without->object = NULL;
            parts_of(f, without);
            return;
        }
        break;
    case E_CALL: {
        see_args(f, e);
        expr *const without = NEW(expr);
        *without = *e;
        without->args.count = 0;
        parts_of(f, without);
        return;
    }
    }
    parts_of(f, e);
}

static void see_shut(finder *f, const stmt *s)
{
    const bool was = f->shut;
    f->shut = true;
    see_stmt(f, s);
    f->shut = was;
}

// What the code's own name is given
static void give(finder *f, const int name, const expr *value)
{
    need needs[8];
    int count = 0;
    const bool is = is_new(f, value, needs, &count);
    see(f, value);
    one_name *const one = &code(f)->names.items[name];
    one->given = true;
    if (!is) one->bad = true;
    for (int i = 0; is && i < count; i++) vec_push(one->needs, needs[i]);
}

static void see_stmt(finder *f, const stmt *s)
{
    if (!s) return;
    switch ((int)s->kind) {
    case S_VAR: {
        const int name = own(f, s->name, true);
        if (name < 0) break;
        if (f->shut || s->ref || s->out_decl || (!s->value && !s->delayed)) code(f)->names.items[name].bad = true;
        if (s->value) give(f, name, s->value);
        return;
    }
    case S_ASSIGN:
        if (s->op == T_ASSIGN && s->target && s->target->kind == E_NAME && fine(f, s->target)) {
            give(f, own_of(f, s->target), s->value);
            return;
        }
        break;
    case S_RETURN: {
        if (!s->value) return;
        const int name = f->shut ? -1 : own_of(f, s->value);
        if (name >= 0 && code(f)->names.items[name].param < 0) {
            meet(f, s->value->at);
            vec_push(code(f)->returned, name);
            code(f)->gives = true;
            return;
        }
        need needs[8];
        int count = 0;
        if (is_new(f, s->value, needs, &count)) {
            for (int i = 0; i < count; i++) vec_push(code(f)->results, needs[i]);
            code(f)->gives = true;
        } else code(f)->result_bad = true;
        break;
    }
    case S_FOREACH: {
        spoil(f, s->name); // A name of what's in the list, or a row
        const int name = s->value && !s->is_mut && !s->ref ? own_of(f, s->value) : -1;
        if (name >= 0 && !f->shut) {
            meet(f, s->value->at);
            counting all = {f, name, 0};
            each_in_stmt(s->then_stmt, &(each_in){.expr = count_expr, .stmt = count_stmt, .with = &all});
            if (all.count) code(f)->names.items[name].bad = true; // (Its steps may change it, or hand it to what does)
            see(f, s->by), see(f, s->offset);
            see_stmt(f, s->then_stmt);
            return;
        }
        break;
    }
    case S_PARALLEL: // Each step is a function of its own
        spoil(f, s->name);
        if (!f->shut) {
            see_shut(f, s);
            return;
        }
        break;
    }
    each_part_of_stmt(s, &(each_in){.expr = part_expr, .stmt = part_stmt, .with = f});
}

// What a call's block, a lambda or a comparison names, which may run at any time and keep it. And what an `out` or an `is` declares
// is a name of something else's
static void shut_expr(const expr *e, void *with)
{
    finder *const f = with;
    const stmt *const inside[] = {e->block, e->compare[0], e->compare[1], e->step};
    for (size_t i = 0; i < sizeof inside / sizeof *inside; i++) {
        if (inside[i]) each_in_stmt(inside[i], &(each_in){.expr = shut_expr, .stmt = count_stmt, .with = f});
    }
    if (e->kind == E_NAME) spoil(f, e->name);
    if (e->binding) spoil(f, e->binding->name);
    if (e->out_local) spoil(f, e->out_local->name);
}

static void find_shut(const expr *e, void *with)
{
    finder *const f = with;
    const stmt *const inside[] = {e->block, e->compare[0], e->compare[1]};
    for (size_t i = 0; i < sizeof inside / sizeof *inside; i++) each_in_stmt(inside[i], &(each_in){.expr = shut_expr, .stmt = count_stmt, .with = f});
    if (e->lambda) for (int i = 0; i < e->lambda_params.count; i++) spoil(f, e->lambda_params.items[i].name);
    each_in_expr(e->lambda_body, &(each_in){.expr = shut_expr, .stmt = count_stmt, .with = f});
    for (int i = 0; e->block && e->kind == E_METHOD && i < e->args.count; i++) if (e->args.items[i]->kind == E_NAME) spoil(f, e->args.items[i]->name); // `Fold(0, sum, one)`: names it declares
    if (e->binding) spoil(f, e->binding->name);
    if (e->out_local) spoil(f, e->out_local->name);
}

static bool is_function(const decl *d)
{
    return d->kind == DECL_FUNCTION && d->body && !d->owner && !d->is_virtual && !d->is_override && !d->is_async && !d->is_worker && !d->is_cached && !d->is_extern
        && !d->takes_action && !d->gives_ref && !d->is_operator && !d->is_interpolate && !d->is_build && !d->attributes.count && !d->dispatch.count;
}

static void add_code(finder *f, decl *d, const stmt *body)
{
    if (!body || !d) return;
    f->code = f->all.count;
    const one_code one = {.of = d, .callable = is_function(d)};
    vec_push(f->all, one);
    if (d->kind != DECL_FUNCTION || d->owner) return;
    const int same = find(f, &f->functions, d->name);
    if (same < 0) note(f, &f->functions, f->code);
    else f->all.items[same].callable = code(f)->callable = false; // Two of one name: which is called is known later
}

static void see_code(finder *f, const int number)
{
    f->code = number;
    f->names = (slots){0};
    one_code *const one = code(f);
    decl *const d = one->of;
    f->shut = !objects_unit(f->prog, d->unit) || d->is_async;
    for (int i = 0; i < d->params.count; i++) {
        const param *const p = &d->params.items[i];
        const int name = own(f, p->name, true);
        if (name < 0) continue;
        code(f)->names.items[name].param = i;
        code(f)->names.items[name].given = true;
        if (!one->callable || f->shut || i >= 64 || p->is_out || p->mode == PARAM_QUERY || p->placement_local || p->ref || p->itself || p->default_value) code(f)->names.items[name].bad = true;
    }
    for (int i = 0; i < d->givens.count; i++) spoil(f, d->givens.items[i].name);
    each_in_stmt(d->body, &(each_in){.expr = find_shut, .stmt = count_stmt, .with = f});
    see_stmt(f, d->body);
}

// ---------------------------------------------------------------------------
// What stays

static bool met(const finder *f, const need n)
{
    const one_code *const c = &f->all.items[n.code];
    if (!c->callable || c->as_value) return false;
    if (n.param < 0) return c->result;
    for (int i = 0; i < c->names.count; i++) if (c->names.items[i].param == n.param) return !c->names.items[i].bad;
    return false;
}

static bool settle(finder *f)
{
    bool more = false;
    for (int i = 0; i < f->all.count; i++) {
        one_code *const c = &f->all.items[i];
        for (int k = 0; k < c->names.count; k++) {
            one_name *const one = &c->names.items[k];
            for (int n = 0; n < one->needs.count && !one->bad; n++) if (!met(f, one->needs.items[n])) one->bad = more = true;
        }
        bool result = c->result;
        for (int k = 0; k < c->results.count && result; k++) result = met(f, c->results.items[k]);
        for (int k = 0; k < c->returned.count && result; k++) result = !c->names.items[c->returned.items[k]].bad;
        if (result != c->result) c->result = false, more = true;
    }
    return more;
}

// The parameters that some call hands a list that stays. The others are handed objects alone, as they are
static bool settle_wanted(finder *f)
{
    bool more = false;
    for (int i = 0; i < f->calls.count; i++) {
        const handed *const h = &f->calls.items[i];
        one_code *const to = &f->all.items[h->to.code];
        if (to->wanted >> h->to.param & 1) continue;
        const one_code *const from = &f->all.items[h->from];
        const one_name *const name = &from->names.items[h->name];
        if (name->bad || (name->param >= 0 && !(from->wanted >> name->param & 1))) continue;
        to->wanted |= (uint64_t)1 << h->to.param;
        more = true;
    }
    return more;
}

void stays_find(program *prog)
{
    if (!prog->objects_said || prog->stays_off) return;
    finder f = {.prog = prog};
    for (int i = 0; i < prog->decls.count; i++) {
        decl *const d = prog->decls.items[i];
        if (d->builtin || d->sanitize || d->extrapolate) continue;
        add_code(&f, d, d->body);
        for (int k = 0; k < d->methods.count; k++) add_code(&f, d->methods.items[k], d->methods.items[k]->body);
        for (int k = 0; k < d->generic_methods.count; k++) add_code(&f, d->generic_methods.items[k], d->generic_methods.items[k]->body);
    }
    for (int i = 0; i < f.all.count; i++) see_code(&f, i);
    for (int i = 0; i < f.all.count; i++) f.all.items[i].result = f.all.items[i].callable && f.all.items[i].gives && !f.all.items[i].result_bad;
    while (settle(&f)) {}
    while (settle_wanted(&f)) {}
    for (int i = 0; i < f.all.count; i++) { // (One that only hands on what it's handed is an object there too, and then so is what it's handed to)
        one_code *const c = &f.all.items[i];
        for (int k = 0; k < c->names.count; k++) if (c->names.items[k].param >= 0 && !(c->names.items[k].param < 64 && c->wanted >> c->names.items[k].param & 1)) c->names.items[k].bad = true;
    }
    while (settle(&f)) {}
    for (int i = 0; i < f.all.count; i++) {
        const one_code *const c = &f.all.items[i];
        if (!objects_unit(prog, c->of->unit)) continue;
        code_stays said = {.result = c->result && c->callable && !c->as_value};
        for (int k = 0; k < c->names.count; k++) {
            const one_name *const one = &c->names.items[k];
            if (one->bad || !one->given) continue;
            if (one->param < 0) vec_push(said.locals, one->name);
            else if (!c->as_value) said.params |= (uint64_t)1 << one->param;
        }
        if (said.locals.count || said.params || said.result) *(c->of->stays = NEW(code_stays)) = said;
    }
}

static const code_stays *stays_of(const decl *code)
{
    return !code ? NULL : code->generic_of ? code->generic_of->stays : code->stays;
}

bool stays_local(const decl *code, const str name)
{
    const code_stays *const s = stays_of(code);
    for (int i = 0; s && i < s->locals.count; i++) if (str_eq(s->locals.items[i], name)) return true;
    return false;
}

bool stays_param(const decl *code, const int own)
{
    const code_stays *const s = stays_of(code);
    return s && own >= 0 && own < 64 && (s->params >> own & 1);
}

bool stays_result(const decl *code)
{
    const code_stays *const s = stays_of(code);
    return s && s->result;
}

void stays_bound(program *prog, const loc at)
{
    if (prog->stays_met.room && *met_at(&prog->stays_met, mark_of(at))) return;
    if (!prog->stays_wrong) prog->stays_at = at;
    prog->stays_wrong = true;
}

void stays_given(program *prog, const loc at)
{
    if (!prog->stays_wrong) prog->stays_at = at;
    prog->stays_wrong = prog->stays_another = true;
}

static void write_of(FILE *file, const decl *d)
{
    if (!d->stays) return;
    const str code = d->qualified.len ? d->qualified : d->name;
    for (int i = 0; i < d->stays->locals.count; i++) fprintf(file, STR_FMT "\tlocal\t" STR_FMT "\n", STR_ARG(code), STR_ARG(d->stays->locals.items[i]));
    for (int i = 0; i < 64; i++) {
        const int at = d->given_count + i;
        if (d->stays->params >> i & 1 && at < d->params.count) fprintf(file, STR_FMT "\tparameter\t" STR_FMT "\n", STR_ARG(code), STR_ARG(d->params.items[at].name));
    }
    if (d->stays->result) fprintf(file, STR_FMT "\tresult\t\n", STR_ARG(code));
}

static FILE *opened(const char *to)
{
    FILE *const file = strcmp(to, "-") == 0 ? stdout : fopen(to, "wb");
    if (!file) diag_error_rule((loc){0}, "can't write '%s'", to);
    return file;
}

void stays_refused(const char *to)
{
    FILE *const file = opened(to);
    if (!file) return;
    fprintf(file, "wrong: it builds only with none of them\n");
    if (file != stdout) fclose(file);
}

void stays_write(const program *prog, const char *to)
{
    FILE *const file = opened(to);
    if (!file) return;
    if (prog->stays_wrong) fprintf(file, "wrong at %d:%d: %s\n", prog->stays_at.line, prog->stays_at.col, prog->stays_another ? "given what something else has" : "a name nothing looked at");
    else fprintf(file, "right\n");
    for (int i = 0; i < prog->decls.count; i++) {
        const decl *const d = prog->decls.items[i];
        write_of(file, d);
        for (int k = 0; k < d->methods.count; k++) write_of(file, d->methods.items[k]);
        for (int k = 0; k < d->generic_methods.count; k++) write_of(file, d->generic_methods.items[k]);
    }
    if (file != stdout) fclose(file);
}
