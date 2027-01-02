// Which constants the game only reads: see constant_reads.h, which has the list this goes by.
//
// `each_in` goes to every expression and every statement of the code once, and to what is around one before it. What is around a
// mention says whether it's one that only reads; where nothing does, the constant is an object.
#include "constant_reads.h"

#include <stdio.h>
#include <string.h>

#include "find.h"
#include "objects.h"
#include "types.h"

typedef struct places { // Some nodes or places in the code, by their address or a mark of them
    size_t *at;
    int count, room;
} places;

static size_t slot_of(const places *in, const size_t one)
{
    size_t at = (one * 0x9E3779B97F4A7C15ull >> 20) & (size_t)(in->room - 1);
    while (in->at[at] && in->at[at] != one) at = (at + 1) & (size_t)(in->room - 1);
    return at;
}

static bool is_in(const places *in, const size_t one) { return in->room && in->at[slot_of(in, one)]; }

static bool put_in(places *in, const size_t one) // False where it's there
{
    if (in->count * 2 >= in->room) {
        const places old = *in;
        in->room = old.room ? old.room * 2 : 256;
        in->at = arena_alloc((size_t)in->room * sizeof *in->at);
        for (int i = 0; i < old.room; i++) if (old.at[i]) in->at[slot_of(in, old.at[i])] = old.at[i];
    }
    const size_t at = slot_of(in, one);
    if (in->at[at]) return false;
    in->at[at] = one;
    in->count++;
    return true;
}

typedef struct one_constant {
    str name;
    int bound, met;  // How many places in the code name it, as the checker bound them, and how many of them this came by
    bool object;
    loc why;         // The first mention that made it one
} one_constant;

typedef struct two_constants { // One has the other in it, by their numbers
    int one, other;
} two_constants;

typedef struct finder {
    program *prog;
    VEC(one_constant) all;
    VEC(two_constants) pairs;
    places fine; // The expressions that what's around them only reads
    places met;  // The places this came by
    int of;      // The value of one is being gone through, by its number + 1, or 0
    bool copies; // The code is Purr's own, which copies
    VEC(const decl *) makers; // What the code that makes one calls
} finder;

static int number_of(const finder *f, const str name)
{
    for (int i = 0; i < f->all.count; i++) if (str_eq(f->all.items[i].name, name)) return i;
    return -1;
}

static size_t mark_of(const loc at, const int which)
{
    const size_t parts[] = {(size_t)at.file + 1, (size_t)at.line, (size_t)at.col, (size_t)which};
    size_t mark = 0;
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) mark = (mark ^ parts[i]) * 0x9E3779B97F4A7C15ull, mark ^= mark >> 29;
    return mark | 1;
}

// ---------------------------------------------------------------------------
// Types

static type unwrapped(type t)
{
    while (t.decl && (t.kind == TY_OPTIONAL || (t.kind == TY_STRUCT && t.decl->optional_of))) t = t.decl->fields.items[0].type;
    return t;
}

// Whether an object is in a value of `maybe`, or it's one
static bool has_object_in(const type maybe, places *been)
{
    const type t = unwrapped(maybe);
    if (!t.decl || type_is_entity(t)) return false;
    if ((t.kind == TY_LIST || t.kind == TY_MAP || t.kind == TY_SET || t.kind == TY_GRID || t.kind == TY_ARRAY) && !object_plain_list(t)) return true;
    if (t.kind == TY_STRUCT && (t.decl->is_box || t.decl->is_object || t.decl->is_class)) return true;
    if (!put_in(been, (size_t)t.decl)) return false;
    for (int i = 0; i < t.decl->fields.count; i++) if (has_object_in(t.decl->fields.items[i].type, been)) return true;
    return false;
}
static bool has_object(const type t) { return has_object_in(t, &(places){0}); }

// ...in what a list or a map has in it, and not that itself
static bool holds_object(const type maybe)
{
    type t = unwrapped(maybe);
    if (t.kind == TY_STRUCT && t.decl->is_box) t = t.decl->fields.items[0].type;
    for (int i = 0; t.decl && i < t.decl->fields.count; i++) if (has_object(t.decl->fields.items[i].type)) return true;
    return !t.decl;
}

// ---------------------------------------------------------------------------
// Mentions

// The constant or the row's field that the expression itself names, by its number, or -1: as the match's object of it, or, in
// code that has the build's value, by its own name
static int named_by(const finder *f, const expr *e)
{
    const decl *const all = f->prog->object_constants;
    if (!all || !e) return -1;
    if (e->kind == E_MEMBER && e->field && e->object && e->object->type.decl == all && e->object->type.kind == TY_STRUCT)
        return number_of(f, e->constant ? e->constant->qualified : e->field->kept_name); // (`const List<int> SAME = STEPS;` is that one's object)
    if (e->kind == E_MEMBER && e->data_field) return e->data_field->kept_as ? number_of(f, all->fields.items[e->data_field->kept_as - 1].kept_name) : -1;
    return (e->bind == BIND_CONST || e->bind == BIND_ASSET) && e->constant && e->constant->kept_as ? number_of(f, e->constant->qualified) : -1;
}

// ...or that the path `e` starts at: `ROWS[i].at` starts at ROWS. What a copy has is no part of it
static int path_of(const finder *f, const expr *e)
{
    while (e) {
        const int of = named_by(f, e);
        if (of >= 0) return of;
        if (e->kind != E_MEMBER && e->kind != E_INDEX && e->kind != E_DEFAULTED) return -1;
        e = e->kind == E_DEFAULTED ? e->lhs : e->object;
        if (e && e->copied) return -1;
    }
    return -1;
}

static void object(finder *f, const int which, const loc at)
{
    one_constant *const one = &f->all.items[which];
    if (one->object) return;
    one->object = true;
    one->why = at;
}

static void say_fine(finder *f, const expr *e) { put_in(&f->fine, (size_t)e); }

static bool only_looks(const expr *e)
{
    static const char *const names[] = {"Contains", "IndexOf", "Has", "Get", "TryGet"};
    if (e->call != CALL_LIST && e->call != CALL_MAP) return false;
    for (size_t i = 0; i < sizeof names / sizeof *names; i++) if (str_eq_c(e->name, names[i])) return true;
    return false;
}

// Whether a call hands `e->args[i]` on to be changed
static bool changes_arg(const expr *e, const int i)
{
    return e->args.items[i]->is_out || (e->method && i < e->method->params.count && e->method->params.items[i].mode == PARAM_MUT);
}

// Code of Purr's own that the call runs: it has what it's handed only while it runs
static const decl *values_called(const finder *f, const expr *e)
{
    const decl *const by = e->kind == E_CALL || e->kind == E_METHOD ? e->method : NULL;
    if (!by || !decl_home(by) || objects_unit(f->prog, decl_home(by)) || by->is_async || by->is_worker || by->gives_ref || by->is_virtual || by->is_override) return NULL;
    return by;
}

static bool calls_back(const expr *e, const decl *by) // ...and code of its caller's
{
    if (e->block || e->lambda_body) return true;
    for (int i = 0; i < by->params.count; i++) {
        const type t = by->params.items[i].type;
        if (t.kind == TY_ACTION || (t.kind == TY_STRUCT && t.decl->callable)) return true;
    }
    return false;
}

static void see_expr(const expr *e, void *with)
{
    finder *const f = with;
    const int named = named_by(f, e);
    if (named >= 0) put_in(&f->met, mark_of(e->at, named));
    if (f->of || f->copies) {
        if (f->of && named >= 0) vec_push(f->pairs, ((two_constants){f->of - 1, named}));
        return;
    }
    if (e->object && path_of(f, e->object) >= 0) {
        if ((e->kind == E_MEMBER || e->kind == E_INDEX) && !e->method && !e->property) say_fine(f, e->object);
        else if (only_looks(e) && !holds_object(e->object->type)) say_fine(f, e->object);
        else if (e->method && e->method->is_mut_method) object(f, path_of(f, e->object), e->at);
    }
    if (e->kind == E_STEP && path_of(f, e->lhs) >= 0) object(f, path_of(f, e->lhs), e->at);
    if (e->kind == E_DEFAULTED || (e->kind == E_IS && !e->binding) || (e->kind == E_BINARY && e->rhs->kind == E_NULL)) say_fine(f, e->lhs);
    const decl *const by = values_called(f, e);
    for (int i = 0; i < e->args.count; i++) {
        const expr *const arg = e->args.items[i];
        const int of = path_of(f, arg);
        if (of < 0) continue;
        if (changes_arg(e, i)) object(f, of, arg->at);
        else if (by && !has_object(e->type) && (!calls_back(e, by) || !holds_object(arg->type))) say_fine(f, arg);
    }
    const int of = path_of(f, e);
    if (of < 0 || is_in(&f->fine, (size_t)e)) return;
    if (e->copied ? holds_object(e->type) : has_object(e->type)) object(f, of, e->at);
}

static void see_stmt(const stmt *s, void *with)
{
    finder *const f = with;
    if (f->of || f->copies) return;
    const int value = path_of(f, s->value), target = path_of(f, s->target);
    if (target >= 0) object(f, target, s->at);
    if (value < 0) return;
    if (s->ref) object(f, value, s->at);
    else if (s->opens || (s->kind == S_FOREACH && !holds_object(s->value->type))) say_fine(f, s->value);
}

// ---------------------------------------------------------------------------
// The code

static void see(finder *f, const expr *value, const stmt *body)
{
    const each_in all = {see_expr, see_stmt, f};
    each_in_expr(value, &all);
    each_in_stmt(body, &all);
}

static void see_code(finder *f, const decl *d, const stmt *body)
{
    f->copies = !decl_home(d) || !objects_unit(f->prog, decl_home(d));
    see(f, NULL, body);
    f->copies = false;
}

static void see_attributes(finder *f, const attribute *all, const int count)
{
    for (int i = 0; i < count; i++) {
        for (int k = 0; k < all[i].values.count; k++) see(f, all[i].values.items[k], NULL);
        see(f, all[i].call, NULL);
    }
}

// The value of the constant or of the row's field called that
static void see_value(finder *f, const str name, const expr *value)
{
    f->of = name.len ? number_of(f, name) + 1 : 0;
    see(f, value, NULL);
    f->of = 0;
}

static str row_name(const finder *f, const field *of) { return of && of->kept_as ? f->prog->object_constants->fields.items[of->kept_as - 1].kept_name : (str){0}; }

static void see_decl(finder *f, const decl *d)
{
    if (d == f->prog->object_constants) return; // (What fills each of them in is where it's written)
    see_code(f, d, d->body), see_code(f, d, d->sanitize), see_code(f, d, d->extrapolate); // (The last two are an input's, and the first its Sample)
    for (int i = 0; i < d->methods.count; i++) {
        const decl *const m = d->methods.items[i];
        see_code(f, m, m->body);
        if (m->placement_method) see_code(f, m->placement_method, m->placement_method->body);
    }
    for (int i = 0; d->prefab_checked && i < d->prefab_checked->entities.count; i++) see(f, d->prefab_checked->entities.items[i].spawn, NULL);
    see_value(f, d->kind == DECL_CONST && d->kept_as ? d->qualified : (str){0}, d->value);
    see_attributes(f, d->attributes.items, d->attributes.count);
    const decl *const of = d->data_shape ? d->data_shape : d; // What `data Item { ... }` holds
    for (int i = 0; i < of->fields.count; i++) {
        const field *const one = &of->fields.items[i];
        see_value(f, d->data_shape ? row_name(f, one) : (str){0}, one->default_value);
        see_attributes(f, one->attributes.items, one->attributes.count);
    }
    for (int i = 0; i < d->data_rows.count; i++) {
        const expr *const row = d->data_rows.items[i]->value;
        for (int k = 0; row && k < row->inits.count; k++) see_value(f, row_name(f, row->inits.items[k].field), row->inits.items[k].value);
    }
}

static void note_maker(finder *f, const decl *fn)
{
    for (int i = 0; fn && i < f->makers.count; i++) if (f->makers.items[i] == fn) return;
    if (fn && fn->body) vec_push(f->makers, fn);
}
static void see_maker(const expr *e, void *with)
{
    finder *const f = with;
    note_maker(f, e->method);
    const int named = named_by(f, e);
    if (named < 0) return;
    put_in(&f->met, mark_of(e->at, named));
    vec_push(f->pairs, ((two_constants){f->of - 1, named}));
}
static void no_stmt(const stmt *s, void *with) { (void)s, (void)with; }

// The code `fn` makes the constant number `which` as the game builds: what it reads, and what it calls does
static void see_makers(finder *f, const int which, const decl *fn)
{
    f->makers.count = 0;
    f->of = which + 1;
    note_maker(f, fn);
    for (int i = 0; i < f->makers.count; i++) each_in_stmt(f->makers.items[i]->body, &(each_in){see_maker, no_stmt, f});
    f->of = 0;
}

void constant_mentioned(program *prog, const str name, const loc at)
{
    vec_push(prog->constant_mentions, ((constant_mention){at, name}));
}

bool constant_only_read(const program *prog, const str name)
{
    for (int i = 0; prog->constants_read && i < prog->constants_read->all.count; i++) if (str_eq(prog->constants_read->all.items[i], name)) return true;
    return false;
}

void find_constant_reads(program *prog)
{
    constant_names *const found = prog->constants_found = NEW(constant_names);
    const decl *const all = prog->object_constants;
    if (!all) return;
    finder f = {.prog = prog};
    for (int i = 0; i < all->fields.count; i++) vec_push(f.all, ((one_constant){.name = all->fields.items[i].kept_name}));
    for (int i = 0; i < prog->decls.count; i++) see_decl(&f, prog->decls.items[i]);
    for (int i = 0; i < prog->local_parts.count; i++) see_decl(&f, prog->local_parts.items[i]);
    for (int i = 0; i < prog->build_roots.count; i++) { // What build code makes can have what it reads in it
        const decl *const k = prog->build_roots.items[i];
        if (k->kept_as) see_makers(&f, number_of(&f, k->qualified), k->match_fn);
    }
    places bound = {0};
    for (int i = 0; i < prog->constant_mentions.count; i++) {
        const constant_mention *const m = &prog->constant_mentions.items[i];
        const int which = number_of(&f, m->name);
        if (which < 0) continue;
        if (!put_in(&bound, mark_of(m->at, which))) continue;
        f.all.items[which].bound++;
        if (is_in(&f.met, mark_of(m->at, which))) f.all.items[which].met++;
        else object(&f, which, m->at); // (This never came by it)
    }
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < f.pairs.count; i++) {
            one_constant *const one = &f.all.items[f.pairs.items[i].one], *const other = &f.all.items[f.pairs.items[i].other];
            if (one->object == other->object) continue;
            if (!one->object) object(&f, f.pairs.items[i].one, other->why);
            else object(&f, f.pairs.items[i].other, one->why);
            more = true;
        }
    }
    for (int i = 0; i < f.all.count; i++) {
        const one_constant *const one = &f.all.items[i];
        if (!one->object) vec_push(found->all, one->name);
        vec_push(found->said, ((constant_said){one->name, one->bound, one->met, one->object, one->why}));
    }
}

void write_constant_reads(const program *prog, const char *to)
{
    FILE *const file = strcmp(to, "-") == 0 ? stdout : fopen(to, "wb");
    if (!file) {
        diag_error_rule((loc){0}, "can't write '%s'", to);
        return;
    }
    for (int i = 0; prog->constants_found && i < prog->constants_found->said.count; i++) {
        const constant_said *const one = &prog->constants_found->said.items[i];
        fprintf(file, STR_FMT "\t%s\t%d\t%d\t%d\n", STR_ARG(one->name), one->object ? "object" : "constant", one->bound, one->met, one->object ? one->why.line : 0);
    }
    if (file != stdout) fclose(file);
}
