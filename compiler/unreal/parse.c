// What of a project's C++ simulated code is made of: the classes, structs, enums and constants its files declare, with
// Unreal's marks and the match's, and the statements of the methods the lowering reaches. The rest of a file is passed
// over, whatever C++ it holds.

#include "cpp.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef struct parser {
    program *prog;
    const tok *t;
    bool failed; // An error was said of this declaration or body: nothing more of it is read
    bool quiet;  // ...and what can't be read isn't one: nothing says simulated code has it
    bool code;   // Simulated code is read, where an AActor is one of the match's
    bool lines;  // A statement of its own is read, whose `int32 A = 0, B = 1;` may declare several locals
    int rounds;  // How many loops what is read is in, and with them how many switches: what a continue and a break are for
    int inside;
    VEC(struct stmt *) more; // The locals after the first of such a line, for the block to take after it
    const decl *kept; // The last static constant of the function's
} parser;

static expr *parse_expr(parser *p);
static stmt *parse_stmt(parser *p);

bool tok_is(const tok *t, const char *text)
{
    return (t->kind == T_PUNCT || t->kind == T_NAME) && str_eq_c(t->s, text);
}

// Where the names have that one, or where it goes
static namesakes **place_of(const program *prog, const str name)
{
    unsigned hash = 2166136261u;
    for (int i = 0; i < name.len; i++) hash = (hash ^ (unsigned char)name.ptr[i]) * 16777619u;
    unsigned at = hash & (unsigned)(prog->names_room - 1);
    while (prog->names[at] && !str_eq(prog->names[at]->name, name)) at = (at + 1) & (unsigned)(prog->names_room - 1);
    return &prog->names[at];
}

static namesakes *add_name(program *prog, const str name)
{
    if (prog->names_count * 2 >= prog->names_room) {
        namesakes **const had = prog->names;
        const int room = prog->names_room;
        prog->names_room = room ? room * 2 : 1024;
        prog->names = arena_alloc(sizeof *prog->names * (size_t)prog->names_room);
        for (int i = 0; i < room; i++)
            if (had[i]) *place_of(prog, had[i]->name) = had[i];
    }
    namesakes **const at = place_of(prog, name);
    if (!*at) {
        *at = NEW(namesakes);
        (*at)->name = name;
        prog->names_count++;
    }
    return *at;
}

const namesakes *cpp_named(const program *prog, const str name)
{
    static const namesakes none = {0};
    const namesakes *const has = prog->names_room ? *place_of(prog, name) : NULL;
    return has ? has : &none;
}

// Which of those of its name comes first from the `k`th method of the `d`th class on
static int placed_from(const namesakes *has, const int d, const int k)
{
    int from = 0, to = has->methods.count;
    while (from < to) {
        const int half = (from + to) / 2;
        const placed_method *const one = &has->methods.items[half];
        if (one->d < d || (one->d == d && one->k < k)) from = half + 1;
        else to = half;
    }
    return from;
}

static void add_placed(program *prog, const decl *d, const int k)
{
    method *const m = d->methods.items[k];
    namesakes *const has = add_name(prog, m->name);
    const int at = placed_from(has, d->nth - 1, k); // A class is read when it's first asked for, so one before others may be last
    vec_push(has->methods, ((placed_method){0}));
    memmove(has->methods.items + at + 1, has->methods.items + at, sizeof *has->methods.items * (size_t)(has->methods.count - 1 - at));
    has->methods.items[at] = (placed_method){d->nth - 1, k, m};
    has->refers |= m->refers;
}

void cpp_add(program *prog, decl *d)
{
    vec_push(prog->decls, d);
    d->nth = prog->decls.count;
    vec_push(add_name(prog, d->name)->decls, d);
    if (d->free) vec_push(prog->free, d);
    for (int k = 0; k < d->methods.count; k++) add_placed(prog, d, k);
}

void cpp_add_method(program *prog, decl *d, method *m)
{
    vec_push(d->methods, m);
    prog->gained++;
    if (d->nth) add_placed(prog, d, d->methods.count - 1);
}

method *cpp_next(const program *prog, const str name, int *d, int *k)
{
    const namesakes *const has = cpp_named(prog, name);
    const int at = placed_from(has, *d, *k);
    if (at == has->methods.count) return NULL;
    *d = has->methods.items[at].d;
    *k = has->methods.items[at].k + 1;
    return has->methods.items[at].m;
}

// The type of that name. A constant's is another file's or namespace's own, which hides nothing here
decl *cpp_find(const program *prog, const str name)
{
    const namesakes *const has = cpp_named(prog, name);
    for (int i = 0; i < has->decls.count; i++)
        if (!has->decls.items[i]->free && has->decls.items[i]->kind != D_CONST) return has->decls.items[i];
    return NULL;
}

bool cpp_names_area(const program *prog, str name)
{
    for (int depth = 0; depth < 64; depth++) {
        if (str_eq_c(name, "UNavArea") || str_eq_c(name, "UNavAreaBase") || str_starts_with_c(name, "UNavArea_") || str_starts_with_c(name, "UNavAreaMeta")) return true;
        const decl *const d = cpp_find(prog, name);
        if (!d || !d->base.len) return false;
        name = d->base;
    }
    return false;
}

bool cpp_names_proxy(const program *prog, str name)
{
    for (int depth = 0; depth < 64; depth++) {
        if (str_eq_c(name, "ANavLinkProxy")) return true;
        const decl *const d = cpp_find(prog, name);
        if (!d || !d->base.len) return false;
        name = d->base;
    }
    return false;
}

method *cpp_method(const decl *d, const str name)
{
    for (int i = 0; i < d->methods.count; i++)
        if (str_eq(d->methods.items[i]->name, name)) return d->methods.items[i];
    return NULL;
}

static void fail(parser *p, const tok *at, const char *what)
{
    if (p->failed) return;
    p->failed = true;
    if (p->quiet) return;
    if (at->kind == T_EOF) diag_error_rule(at->at, "PUE0001: %s, but the file ends here", what);
    else diag_error_rule(at->at, "PUE0001: %s, found '" STR_FMT "'", what, STR_ARG(at->s));
}

static bool take(parser *p, const char *text)
{
    if (!tok_is(p->t, text)) return false;
    p->t++;
    return true;
}

static void need(parser *p, const char *text)
{
    if (take(p, text)) return;
    char what[64] = "expected '";
    strncat(what, text, 40);
    strcat(what, "'");
    fail(p, p->t, what);
}

// Past the ')', ']' or '}' that closes the one at `t`
const tok *cpp_past(const tok *t)
{
    int depth = 0;
    for (; t->kind != T_EOF; t++) {
        if (t->kind != T_PUNCT) continue;
        if (strchr("([{", t->s.ptr[0]) && t->s.len == 1) depth++;
        else if (strchr(")]}", t->s.ptr[0]) && t->s.len == 1 && --depth == 0) return t + 1;
    }
    return t;
}

// ---------------------------------------------------------------------------
// Types

static const struct {
    const char *name;
    type_kind kind;
} types[] = {
    {"void", K_VOID}, {"bool", K_BOOL}, {"uint8", K_BYTE}, {"TCHAR", K_CHAR}, {"int32", K_INT}, {"int", K_INT}, {"int64", K_LONG},
    {"float", K_FLOAT}, {"double", K_DOUBLE}, {"FString", K_STRING}, {"FName", K_STRING}, {"FVector", K_VEC3}, {"FVector2D", K_VEC2},
    {"FVector4", K_VEC4}, {"FIntPoint", K_INT2}, {"FIntVector", K_INT3},
    {"FQuat", K_QUAT}, {"FRotator", K_TURN}, {"FPlayerID", K_PLAYER}, {"auto", K_AUTO},
    {"FMatchTask", K_TASK}, {"FTimerHandle", K_TIMER}, {"FTimerManager", K_TIMERS}, {"FAudience", K_NATIVE}, {"FVisibilityGroup", K_NATIVE}, {"FPlayerCamera", K_NATIVE}, {"FMatchRewind", K_NATIVE},
    {"FBox", K_NATIVE},
};

static const type *simple(const type_kind kind, const str name)
{
    type *t = NEW(type);
    t->kind = kind;
    t->name = name;
    return t;
}

// Whether it's a class of Actors, by the A that Unreal's own build asks of its name: AActor, ATargetPoint
static bool names_actors(const str n)
{
    return n.len > 1 && n.ptr[0] == 'A' && isupper((unsigned char)n.ptr[1]);
}

// A pointer to what `at` names: to a simulated Actor or a component of one's, to an Actor's body or animator, or to
// nothing simulated code holds. A class of the project's that derives from UPurrWheelComponent only sets what a wheel is made with, so a
// pointer to one is to a wheel, and one that derives from UPhysicsConstraintComponent or a collision component the same
static type *pointer(const parser *p, const type *at)
{
    decl *d = at->of ? at->of : cpp_find(p->prog, p->code && str_eq_c(at->name, "AActor") ? str_from("ASimulatedActor") : at->name);
    type *t = NEW(type);
    *t = *at;
    t->of = d;
    if (d && d->apart) t->of = cpp_find(p->prog, str_from(d->wheel ? "UPurrWheelComponent" : d->constraint ? "UPhysicsConstraintComponent" : d->modifier ? "UNavModifierComponent" : d->smart ? "UNavLinkCustomComponent" : d->scene ? "USceneComponent" : "UPrimitiveComponent"));
    if (d && d->rows) t->of = d->rows; // A row of a Data Table's
    t->plain = names_actors(at->name) && !(d && !str_eq_c(at->name, "AActor") && (d->simulated || d->apart || d->face));
    if (t->plain && (!p->code || cpp_names_proxy(p->prog, at->name))) { // One of the match's where its code reads the UPROPERTY (plain.inc)
        t->of = cpp_find(p->prog, str_from("ASimulatedActor"));
        t->kind = K_OBJECT;
        return t;
    }
    t->kind = d && (d->simulated || d->apart || d->face) ? K_OBJECT : d && (d->asset || d->rows) ? K_ASSET : str_eq_c(at->name, "UPurrBodyComponent") ? K_BODY : str_eq_c(at->name, "UPurrAnimatorComponent") ? K_ANIMATOR : K_BAD;
    return t;
}

// The code from `from` to `past`, as it's written
static str spelled(const tok *from, const tok *past)
{
    bool stood = false;
    for (const tok *t = from; t < past; t++) stood |= t->stood;
    if (!stood) return (str){from->s.ptr, (int)(past[-1].s.ptr + past[-1].s.len - from->s.ptr)};
    sb out = {0};
    for (const tok *t = from; t < past; t++) sb_printf(&out, "%s" STR_FMT, t > from && t->kind == T_NAME && t[-1].kind == T_NAME ? " " : t > from && tok_is(t - 1, ",") ? " " : "", STR_ARG(t->s));
    return str_from(out.data);
}

const type cpp_name_key = {.kind = K_STRING, .name = {"FName", 5}};

// C++'s number types that simulated code has none of
static bool missing_number(const str name)
{
    static const char *const all[] = {"int8", "int16", "uint16", "uint32", "uint64"};
    for (size_t i = 0; i < sizeof all / sizeof *all; i++)
        if (str_eq_c(name, all[i])) return true;
    return false;
}

static const type *keyed(const type *t)
{
    return t->kind == K_STRING && str_eq_c(t->name, "FName") ? &cpp_name_key : t;
}

// The type at `p`, NULL where what is there can't be one. One that can, and isn't simulated code's, is K_BAD.
static const type *try_type(parser *p)
{
    const tok *from = p->t;
    while (take(p, "const") || take(p, "class") || take(p, "struct") || take(p, "enum") || take(p, "typename")) { }
    const tok *name = p->t;
    if (name->kind != T_NAME) goto none;
    p->t++;
    while (tok_is(p->t, "::") && p->t[1].kind == T_NAME) p->t += 2;
    const str whole = spelled(name, p->t);
    const type *found = NULL;
    if (str_eq_c(whole, "TArray") && take(p, "<")) {
        const type *item = try_type(p);
        if (!item) goto none;
        while (!tok_is(p->t, ">") && p->t->kind != T_EOF && !tok_is(p->t, ";")) p->t++;
        if (!take(p, ">")) goto none;
        type *t = NEW(type);
        t->kind = K_LIST;
        t->item = item;
        t->name = whole;
        found = t;
    } else if ((str_eq_c(whole, "TMap") || str_eq_c(whole, "TSet") || str_eq_c(whole, "TPair")) && take(p, "<")) {
        const bool set = str_eq_c(whole, "TSet");
        const type *key = set ? NULL : try_type(p);
        if (!set && (!key || !take(p, ","))) goto none;
        const type *item = try_type(p);
        if (!item) goto none;
        while (!tok_is(p->t, ">") && p->t->kind != T_EOF && !tok_is(p->t, ";")) p->t++;
        if (!tok_is(p->t, ">")) goto none;
        type *t = NEW(type);
        *t = (type){.kind = set ? K_SET : str_eq_c(whole, "TMap") ? K_MAP : K_PAIR, .item = set ? keyed(item) : item, .key = set ? NULL : keyed(key),
            .name = spelled(name, p->t + 1)};
        p->t++;
        found = t;
    } else if (str_eq_c(whole, "TEnumAsByte") && take(p, "<")) { // The enum, which is a byte in the match too
        const type *item = try_type(p);
        if (!item || !take(p, ">")) goto none;
        found = item;
    } else if (str_eq_c(whole, "TObjectPtr") && take(p, "<")) {
        const type *item = try_type(p);
        if (!item || !take(p, ">")) goto none;
        found = pointer(p, item);
    } else if (str_eq_c(whole, "TScriptInterface") && take(p, "<")) { // The entity of what implements it
        const type *item = try_type(p);
        if (!item || !take(p, ">")) goto none;
        type *t = pointer(p, item);
        if (t->kind == K_BAD) t->name = spelled(name, p->t);
        found = t;
    } else if (str_eq_c(whole, "TSubclassOf") && take(p, "<")) {
        const type *item = try_type(p);
        if (!item || !tok_is(p->t, ">")) goto none;
        decl *d = item->of ? item->of : cpp_find(p->prog, item->name);
        type *t = NEW(type);
        const decl *const areas = cpp_names_area(p->prog, item->name) ? cpp_find(p->prog, str_from("TSubclassOf<UNavArea>")) : NULL;
        if (areas) *t = (type){.kind = K_ENUM, .of = (decl *)(uintptr_t)areas, .name = spelled(name, p->t + 1)};
        else *t = (type){.kind = d && d->simulated && !d->component && !d->apart ? K_CLASS : K_BAD, .of = d, .name = spelled(name, p->t + 1)};
        p->t++;
        return t;
    } else if (tok_is(p->t, "<")) { // Some other template: its whole text names it
        int depth = 0;
        const tok *t = p->t;
        for (; t->kind != T_EOF && !tok_is(t, ";") && !tok_is(t, "{") && !tok_is(t, ")"); t++) {
            if (tok_is(t, "(")) t = cpp_past(t) - 1; // TFunctionRef<void(int32)>
            if (tok_is(t, "<")) depth++;
            if (tok_is(t, ">") && --depth == 0) break;
        }
        if (!tok_is(t, ">")) goto none;
        p->t = t + 1;
        found = simple(K_BAD, spelled(name, t + 1));
    }
    if (!found && p->prog->names_purr && str_eq_c(whole, "FName")) found = simple(K_NAME, whole);
    for (size_t i = 0; !found && i < sizeof types / sizeof *types; i++)
        if (str_eq_c(whole, types[i].name)) found = simple(types[i].kind, whole);
    if (!found) {
        decl *d = cpp_find(p->prog, whole);
        if (!d && whole.len > 6 && !memcmp(whole.ptr + whole.len - 6, "::Type", 6)) { // EEasingFunc::Type, an enum in a namespace that has its name
            d = cpp_find(p->prog, (str){whole.ptr, whole.len - 6});
            if (d && d->kind != D_ENUM) d = NULL;
        }
        if (d && d->space) d = NULL; // A .purr file's namespace, which a value may be called as: Ring(10)
        type *t = NEW(type);
        t->name = whole;
        t->of = d;
        if (d && d->kind == D_ENUM) t->kind = K_ENUM;
        else if (d && d->kind == D_STRUCT) t->kind = K_STRUCT;
        else if (d && d->asset && whole.ptr[0] == 'F') t->kind = K_ASSET; // A FRuntimeFloatCurve, which is one of the build's (curves.inc)
        found = t;
    }
    take(p, "const");
    if (take(p, "*")) {
        while (take(p, "const") || take(p, "*")) { }
        if (found->kind == K_AUTO) return found;
        if (found->kind == K_CHAR) return simple(K_STRING, spelled(name, p->t)); // const TCHAR*
        type *t = pointer(p, found);
        if (t->kind == K_BAD && found->kind != K_BAD && found->name.len) { // A pointer to a value
            t->item = found;
            t->name = spelled(name, p->t);
        }
        found = t;
    }
    return found;
none:
    p->t = from;
    return NULL;
}

// Whether a statement at `p` declares a local: a type, then a name
static bool declares(parser *p)
{
    if (tok_is(p->t, "const") || tok_is(p->t, "constexpr") || tok_is(p->t, "static") || tok_is(p->t, "auto")) return true;
    if (tok_is(p->t, "co_await")) return false; // co_await Counting;
    parser ahead = *p;
    if (!try_type(&ahead)) return false;
    take(&ahead, "&");
    return ahead.t->kind == T_NAME && (tok_is(ahead.t + 1, "=") || tok_is(ahead.t + 1, ";") || tok_is(ahead.t + 1, "{")
        || tok_is(ahead.t + 1, "(") || tok_is(ahead.t + 1, ":") || tok_is(ahead.t + 1, ",") || tok_is(ahead.t + 1, "["));
}

// ---------------------------------------------------------------------------
// Expressions

static expr *node(const expr_kind kind, const tok *at)
{
    expr *e = NEW(expr);
    e->kind = kind;
    e->at = at->at;
    e->name = at->s;
    return e;
}

static void parse_args(parser *p, expr *e, const char *close)
{
    while (!p->failed && !tok_is(p->t, close)) {
        if (tok_is(p->t, ".") && p->t[1].kind == T_NAME && tok_is(p->t + 2, "=")) { // FDamage{.Amount = 1}
            vec_push(e->names, p->t[1].s);
            p->t += 3;
        }
        if (e->names.count && e->names.count != e->args.count + 1) fail(p, p->t, "name every field or none");
        vec_push(e->args, parse_expr(p));
        if (!take(p, ",")) break;
    }
    need(p, close);
}

// The text at `p`, with those written right after it, which C++ makes one. NULL where there's none
static expr *parse_text(parser *p)
{
    expr *e = NULL;
    sb all = {0};
    for (;;) {
        const bool wide = tok_is(p->t, "TEXT") && tok_is(p->t + 1, "(") && p->t[2].kind == T_STRING;
        if (!wide && p->t->kind != T_STRING) break;
        if (wide) p->t += 2;
        for (; p->t->kind == T_STRING; p->t++) {
            if (!e) e = node(E_STRING, p->t);
            else if (!all.data) sb_putn(&all, e->name.ptr, (size_t)e->name.len);
            if (all.data) sb_putn(&all, p->t->s.ptr, (size_t)p->t->s.len);
        }
        if (wide) need(p, ")");
    }
    if (all.data) e->name = str_from(all.data);
    return e;
}

static void parse_params(parser *p, method *m);
static stmt *parse_block(parser *p);

// [&](const FSlot& Slot) -> bool { return Slot.Count > Least; }
static expr *parse_lambda(parser *p)
{
    const tok *const t = p->t;
    expr *e = node(E_LAMBDA, t);
    method *m = NEW(method);
    m->at = t->at;
    m->name = str_from("lambda");
    for (p->t = t + 1; p->t->kind != T_EOF && !tok_is(p->t, "]"); p->t++) {
        const bool first = tok_is(p->t - 1, "[") || tok_is(p->t - 1, ",");
        if (!first) continue;
        e->copies |= tok_is(p->t, "=") || (p->t->kind == T_NAME && !tok_is(p->t, "this"));
        const tok *const name = tok_is(p->t, "&") ? p->t + 1 : p->t;
        if (name->kind == T_NAME && tok_is(name + 1, "=") && !p->failed) {
            p->failed = true;
            diag_error_rule(name->at, "PUE0002: a lambda of simulated code has no locals of its own in its [ ]");
            diag_note("make '" STR_FMT "' a local on the line before, and write [&]", STR_ARG(name->s));
        }
    }
    need(p, "]");
    if (tok_is(p->t, "(")) parse_params(p, m);
    for (; tok_is(p->t, "mutable") || tok_is(p->t, "constexpr") || tok_is(p->t, "noexcept"); p->t++)
        if (tok_is(p->t, "mutable") && !p->failed) {
            p->failed = true;
            diag_error_rule(p->t->at, "PUE0002: a lambda of simulated code can't be mutable");
            diag_note("take what it counts by &, from a local before it: int32 Seen = 0; ... [&Seen](...) { Seen++; ... }");
        }
    if (take(p, "->")) m->returns = try_type(p);
    parser within = {.prog = p->prog, .t = p->t, .failed = p->failed, .code = p->code}; // Its lines are its own
    m->body = parse_block(&within);
    p->t = within.t;
    p->failed = within.failed;
    m->parsed = true;
    e->code = m;
    return e;
}

static expr *parse_unary(parser *p);

static expr *parse_primary(parser *p)
{
    const tok *t = p->t;
    if (t->kind == T_NUMBER) {
        p->t++;
        return node(E_NUMBER, t);
    }
    expr *const said = parse_text(p);
    if (said) return said;
    if (t->kind == T_CHAR) {
        p->t++;
        return node(E_CHAR, t);
    }
    if (tok_is(t, "(")) {
        // (T)a, where T is a type that can't be a value
        parser ahead = *p;
        ahead.t++;
        const type *cast = try_type(&ahead);
        // (a number type simulated code has none of is a cast too, which its own error is said of: (uint32)Hp)
        if (cast && (cast->kind != K_BAD || missing_number(cast->name)) && tok_is(ahead.t, ")")) {
            p->t = ahead.t + 1;
            expr *e = node(E_CAST, t);
            e->type = cast;
            e->a = parse_unary(p); // (int32)L.Num() is (int32)(L.Num())
            return e;
        }
        p->t++;
        expr *e = node(E_PAREN, t);
        e->a = parse_expr(p);
        need(p, ")");
        return e;
    }
    if (tok_is(t, "[")) return parse_lambda(p);
    if ((tok_is(t, "TLess") || tok_is(t, "TGreater")) && tok_is(t + 1, "<")) { // TGreater<>(): what a sort is by
        expr *e = node(E_LAMBDA, t);
        while (p->t->kind != T_EOF && !tok_is(p->t, ">") && !tok_is(p->t, ";")) p->t++;
        need(p, ">");
        const bool braces = take(p, "{");
        if (!braces) need(p, "(");
        need(p, braces ? "}" : ")");
        return e;
    }
    if (take(p, "{")) { // {1, 2}: what it makes, where it goes says
        expr *e = node(E_MAKE, t);
        e->braces = true;
        parse_args(p, e, "}");
        return e;
    }
    if (t->kind != T_NAME) {
        fail(p, t, "expected a value");
        return node(E_NULL, t);
    }
    if (tok_is(t, "true") || tok_is(t, "false")) {
        p->t++;
        return node(E_BOOL, t);
    }
    if (tok_is(t, "nullptr")) {
        p->t++;
        return node(E_NULL, t);
    }
    if (tok_is(t, "this")) {
        p->t++;
        return node(E_THIS, t);
    }
    if (tok_is(t, "TEXT") && tok_is(t + 1, "(") && t[2].kind == T_CHAR && tok_is(t + 3, ")")) {
        p->t += 4;
        return node(E_CHAR, t + 2);
    }
    if (tok_is(t, "static_cast") && tok_is(t + 1, "<")) {
        p->t += 2;
        expr *e = node(E_CAST, t);
        e->type = try_type(p);
        need(p, ">");
        need(p, "(");
        e->a = parse_expr(p);
        need(p, ")");
        return e;
    }
    if (tok_is(t, "R") && t[1].kind == T_STRING && !p->failed) {
        p->failed = true;
        diag_error_rule(t->at, "PUE0002: simulated code has no raw string, R\"(...)\"");
        diag_note("write a \\ before each \" and each \\ in it: TEXT(\"say \\\"go\\\"\")");
        return node(E_NULL, t);
    }
    if (tok_is(t, "new") || tok_is(t, "delete") || tok_is(t, "reinterpret_cast") || tok_is(t, "const_cast") || tok_is(t, "co_yield")) {
        if (!p->failed) {
            p->failed = true;
            diag_error_rule(t->at, "PUE0002: simulated code can't use `" STR_FMT "`", STR_ARG(t->s));
            if (tok_is(t, "new")) diag_note("to put an Actor in the match, write Match::Spawn<AClass>(Location)");
            if (tok_is(t, "delete")) diag_note("to take an Actor out of the match, write Destroy()");
            if (tok_is(t, "co_yield")) diag_note("to go on in the next tick, write co_await Match::NextTick()");
        }
        return node(E_NULL, t);
    }
    parser ahead = *p;
    if (tok_is(t, "TNumericLimits") && tok_is(t + 1, "<")) { // ...<float>::Max(), as MAX_flt
        ahead.t += 2;
        const type *of = try_type(&ahead);
        const tok *n = ahead.t;
        const char *what = tok_is(n + 2, "Max") ? "MAX" : tok_is(n + 2, "Min") ? "MIN" : tok_is(n + 2, "Lowest") ? "LOWEST" : NULL;
        if (of && what && tok_is(n, ">") && tok_is(n + 1, "::") && tok_is(n + 3, "(") && tok_is(n + 4, ")")) {
            p->t = n + 5;
            expr *e = node(E_NAME, t);
            sb full = {0};
            sb_printf(&full, "%s_%s", what, of->kind == K_BYTE ? "uint8" : of->kind == K_INT ? "int32" : of->kind == K_LONG ? "int64" : of->kind == K_DOUBLE ? "dbl" : "flt");
            e->name = str_from(full.data);
            return e;
        }
        ahead = *p;
    }
    // T(a), T{a}
    const type *made = try_type(&ahead);
    if (made && (made->kind != K_BAD || made->of) && (tok_is(ahead.t, "(") || tok_is(ahead.t, "{"))) {
        const bool braces = tok_is(ahead.t, "{");
        p->t = ahead.t + 1;
        expr *e = node(E_MAKE, t);
        e->type = made;
        e->braces = braces;
        parse_args(p, e, braces ? "}" : ")");
        return e;
    }
    p->t++;
    expr *e = node(E_NAME, t);
    if (tok_is(p->t, "::") && p->t[1].kind == T_NAME) {
        e->kind = E_SCOPE;
        e->scope = t->s;
        while (tok_is(p->t, "::") && p->t[1].kind == T_NAME) {
            e->name = p->t[1].s;
            p->t += 2;
            if (tok_is(p->t, "::")) e->scope = spelled(t, p->t);
        }
    }
    // Name<T>(...)
    if (tok_is(p->t, "<")) {
        ahead = *p;
        ahead.t++;
        const type *of = try_type(&ahead);
        if (of && tok_is(ahead.t, ">") && tok_is(ahead.t + 1, "(")) {
            e->type = of;
            p->t = ahead.t + 1;
        }
    }
    return e;
}

static expr *parse_postfix(parser *p)
{
    expr *e = parse_primary(p);
    while (!p->failed) {
        const tok *t = p->t;
        if (take(p, "(")) {
            expr *call = node(E_CALL, t);
            call->at = e->at;
            call->a = e;
            call->type = e->type;
            parse_args(p, call, ")");
            e = call;
        } else if (take(p, "[")) {
            expr *at = node(E_INDEX, t);
            at->a = e;
            at->b = parse_expr(p);
            need(p, "]");
            e = at;
        } else if (take(p, ".") || take(p, "->")) {
            if (p->t->kind != T_NAME) {
                fail(p, p->t, "expected a name");
                return e;
            }
            expr *member = node(E_MEMBER, p->t);
            member->a = e;
            member->points = tok_is(p->t - 1, "->") || (e->kind == E_PAREN && e->a->kind == E_UNARY && str_eq_c(e->a->name, "*"));
            p->t++;
            if (tok_is(p->t, "<")) { // World->SpawnActor<AHero>()
                parser ahead = *p;
                ahead.t++;
                const type *of = try_type(&ahead);
                if (of && tok_is(ahead.t, ">") && tok_is(ahead.t + 1, "(")) {
                    member->type = of;
                    p->t = ahead.t + 1;
                }
            }
            e = member;
        } else if (tok_is(t, "++") || tok_is(t, "--")) {
            p->t++;
            expr *post = node(E_POSTFIX, t);
            post->a = e;
            e = post;
        } else break;
    }
    return e;
}

static expr *parse_unary(parser *p)
{
    const tok *t = p->t;
    static const char *const signs[] = {"-", "+", "!", "~", "++", "--", "*", "&", "co_await"};
    for (size_t i = 0; i < sizeof signs / sizeof *signs; i++) {
        if (!take(p, signs[i])) continue;
        expr *e = node(E_UNARY, t);
        e->a = parse_unary(p);
        return e;
    }
    return parse_postfix(p);
}

// C++'s, tightest last
static int binds(const tok *t)
{
    static const char *const levels[][5] = {{"||"}, {"&&"}, {"|"}, {"^"}, {"&"}, {"==", "!="}, {"<", ">", "<=", ">="}, {"<<"},
        {"+", "-"}, {"*", "/", "%"}};
    if (t->kind != T_PUNCT) return 0;
    if (tok_is(t, ">") && tok_is(t + 1, ">") && t[1].s.ptr == t->s.ptr + 1) return 8;
    for (int i = 0; i < 10; i++)
        for (int j = 0; j < 5 && levels[i][j]; j++)
            if (str_eq_c(t->s, levels[i][j])) return i + 1;
    return 0;
}

static expr *parse_binary(parser *p, const int least)
{
    expr *left = parse_unary(p);
    while (!p->failed) {
        const tok *t = p->t;
        const int level = binds(t);
        if (!level || level < least) break;
        expr *e = node(E_BINARY, t);
        p->t++;
        if (level == 8 && tok_is(t, ">")) {
            e->name = (str){t->s.ptr, 2};
            p->t++;
        }
        e->a = left;
        e->b = parse_binary(p, level + 1);
        left = e;
    }
    return left;
}

static expr *parse_expr(parser *p)
{
    expr *left = parse_binary(p, 1);
    const tok *t = p->t;
    if (take(p, "?")) {
        expr *e = node(E_COND, t);
        e->a = left;
        e->b = parse_expr(p);
        need(p, ":");
        e->c = parse_expr(p);
        return e;
    }
    static const char *const sets[] = {"=", "+=", "-=", "*=", "/=", "%=", "&=", "|=", "^=", "<<=", ">>="};
    for (size_t i = 0; i < sizeof sets / sizeof *sets; i++) {
        if (!take(p, sets[i])) continue;
        expr *e = node(E_ASSIGN, t);
        e->a = left;
        e->b = parse_expr(p);
        return e;
    }
    return left;
}

// ---------------------------------------------------------------------------
// Statements

static stmt *new_stmt(const stmt_kind kind, const tok *at)
{
    stmt *s = NEW(stmt);
    s->kind = kind;
    s->at = at->at;
    return s;
}

// How many values the braces at `t` have, 0 where there are none
static int values_in(const tok *t)
{
    if (!tok_is(t, "{")) return 0;
    int count = 0;
    bool in = false; // ...one
    for (const tok *const end = cpp_past(t++) - 1; t < end; t = tok_is(t, "{") || tok_is(t, "(") || tok_is(t, "[") ? cpp_past(t) : t + 1) {
        count += !in && !tok_is(t, ",");
        in = !tok_is(t, ",");
    }
    return count;
}

// The next name of the type that `name` is of: B of int32 A = 1, B = 2;. NULL for none, and where a * is the first's alone
static const tok *next_name(const tok *name)
{
    const bool pointer = tok_is(name - 1, "*");
    for (const tok *t = name + 1; t->kind != T_EOF && !tok_is(t, ";");) {
        if (tok_is(t, "<") && t[-1].kind == T_NAME) { // The ',' of TMap<int32, float>() is between no names
            const tok *q = t;
            int depth = 0;
            do depth += tok_is(q, "<") - tok_is(q, ">") - 2 * tok_is(q, ">>");
            while (q++, depth > 0 && (q->kind == T_NAME || tok_is(q, "<") || tok_is(q, ">") || tok_is(q, ">>") || tok_is(q, ",") || tok_is(q, "*") || tok_is(q, "::")));
            t = depth <= 0 && (tok_is(q, "(") || tok_is(q, "{") || tok_is(q, "::")) ? q : t + 1;
            continue;
        }
        if (tok_is(t, ",")) {
            const tok *next = t + 1;
            if (pointer != tok_is(next, "*")) return NULL;
            next += pointer;
            return next->kind == T_NAME ? next : NULL;
        }
        t = tok_is(t, "{") || tok_is(t, "(") || tok_is(t, "[") ? cpp_past(t) : t + 1;
    }
    return NULL;
}

// The other names of `d`, a constant whose own is `name`
static void add_next_names(program *prog, const decl *d, const tok *name)
{
    while ((name = next_name(name))) {
        decl *next = NEW(decl);
        *next = *d;
        next->name = name->s;
        next->at = name->at;
        next->named = name;
        cpp_add(prog, next);
    }
}

// `T name = value`, without the ';'
static stmt *parse_local(parser *p)
{
    stmt *s = new_stmt(S_LOCAL, p->t);
    for (;;) {
        if (tok_is(p->t, "static") && (tok_is(p->t + 1, "const") || tok_is(p->t + 1, "constexpr"))) {
            decl *d = NEW(decl);
            *d = (decl){.kind = D_CONST, .at = p->t->at, .kept = true, .body = p->t + 1};
            while (tok_is(d->body, "constexpr")) d->body++;
            s->kept = d;
            p->t++;
            continue;
        }
        if (tok_is(p->t, "static")) {
            if (!p->failed) diag_error_rule(p->t->at, "PUE0002: simulated code can't keep a static: it isn't rolled back, so machines would differ");
            if (!p->failed) diag_note("make it a UPROPERTY of the class, or constexpr outside it");
            p->failed = true;
            s->type = simple(K_BAD, str_from("static"));
            return s;
        }
        if (tok_is(p->t, "const") || tok_is(p->t, "constexpr")) {
            s->constant = true;
            p->t++;
        } else break;
    }
    s->type = try_type(p);
    if (!s->type) {
        fail(p, p->t, "expected a type");
        return s;
    }
    if (tok_is(p->t - 1, "*")) s->constant = false; // const AHero* Best: what it points at, and not which
    else if (tok_is(p->t - 1, "const") && tok_is(p->t - 2, "*")) s->constant = true;
    s->refers = take(p, "&");
    if (tok_is(p->t, "[") && p->t[1].kind == T_NAME && tok_is(p->t + 2, ",") && p->t[3].kind == T_NAME && tok_is(p->t + 4, "]") && tok_is(p->t + 5, ":")) {
        s->name = p->t[1].s; // for (auto& [Key, Value] : Map)
        s->second = p->t[3].s;
        s->at = p->t[1].at;
        p->t += 5;
        return s;
    }
    if (tok_is(p->t, "[") && !p->failed) {
        p->failed = true;
        diag_error_rule(p->t->at, "PUE0002: simulated code takes a value apart by [...] only where a for goes through a TMap");
        diag_note("keep the whole of it, and read its fields: const FSpan Span = Find(); Span.From");
        return s;
    }
    if (p->t->kind != T_NAME) {
        fail(p, p->t, "expected a name");
        return s;
    }
    const bool pointer = tok_is(p->t - 1, "*") || s->refers;
    for (stmt *one = s;;) {
        one->name = p->t->s;
        one->at = p->t->at;
        const tok *name = p->t++;
        if (one->kept) {
            one->kept->name = name->s;
            one->kept->before = p->kept;
            p->kept = one->kept;
            cpp_add(p->prog, one->kept);
            const tok *const also = p->lines ? next_name(name) : NULL;
            if (also) {
                p->t = also;
                stmt *next = new_stmt(S_LOCAL, also);
                next->type = s->type;
                next->constant = s->constant;
                next->kept = NEW(decl);
                *next->kept = *s->kept;
                next->kept->named = also;
                vec_push(p->more, next);
                one = next;
                continue;
            }
            while (!tok_is(p->t, ";") && p->t->kind != T_EOF) p->t = tok_is(p->t, "{") || tok_is(p->t, "(") || tok_is(p->t, "[") ? cpp_past(p->t) : p->t + 1;
            break;
        }
        if (tok_is(p->t, "[")) { // int32 Steps[] = { 1, 2 };, a list of them
            const tok *const of = p->t + 1;
            if (tok_is(cpp_past(p->t), "[")) {
                if (!p->failed) diag_error_rule(name->at, "PUE0004: " STR_FMT " is an array of arrays", STR_ARG(name->s));
                if (!p->failed) diag_note("write one of all of them, and read it by its row and its column: " STR_FMT "[Row * Columns + Column]", STR_ARG(name->s));
                p->failed = true;
                break;
            }
            type *all = NEW(type);
            *all = (type){.kind = K_LIST, .item = one->type, .name = str_from("TArray")};
            one->type = all;
            p->t = cpp_past(p->t);
            const int given = values_in(tok_is(p->t, "=") ? p->t + 1 : p->t);
            if (!given || (of->kind == T_NUMBER && strtol(of->s.ptr, NULL, 0) > given)) {
                if (!p->failed) diag_error_rule(name->at, "PUE0004: " STR_FMT " is a C array with values left to say", STR_ARG(name->s));
                if (!p->failed) diag_note("give each of them, or write a TArray: TArray<" STR_FMT "> " STR_FMT "; " STR_FMT ".Init(0, Count);", STR_ARG(s->type->kind == K_LIST ? s->type->item->name : s->type->name), STR_ARG(name->s),
                    STR_ARG(name->s));
                p->failed = true;
                break;
            }
        }
        if (take(p, "=")) one->e = parse_expr(p);
        else if (tok_is(p->t, "{") || tok_is(p->t, "(")) {
            const bool braces = tok_is(p->t, "{");
            p->t++;
            expr *e = node(E_MAKE, name);
            e->type = one->type;
            e->braces = braces;
            parse_args(p, e, braces ? "}" : ")");
            one->e = e;
        }
        if (!tok_is(p->t, ",") || p->failed) break;
        // int32 A = 0, B = 1; each a local of the type, in the block. AActor* A, B: C++ gives the * to A alone
        if (!p->lines || pointer) {
            if (!pointer && !p->failed) {
                p->failed = true;
                diag_error_rule(p->t->at, "PUE0002: a for of simulated code has one counter of its own");
                diag_note("declare the other on the line above, and change it at the end of the loop's body, and before each continue");
                break;
            }
            fail(p, p->t, "declare one local a line");
            if (pointer) diag_note("in C++ a *, or a &, is the first name's alone: write AActor* A = nullptr; AActor* B = nullptr;");
            break;
        }
        p->t++;
        if (p->t->kind != T_NAME) {
            fail(p, p->t, "expected a name");
            break;
        }
        stmt *next = new_stmt(S_LOCAL, p->t);
        next->type = s->type;
        next->constant = s->constant;
        vec_push(p->more, next);
        one = next;
    }
    return s;
}

static stmt *parse_simple(parser *p)
{
    if (declares(p)) return parse_local(p);
    stmt *s = new_stmt(S_EXPR, p->t);
    s->e = parse_expr(p);
    return s;
}

static stmt *parse_block(parser *p)
{
    stmt *s = new_stmt(S_BLOCK, p->t);
    need(p, "{");
    while (!p->failed && !tok_is(p->t, "}") && p->t->kind != T_EOF) {
        vec_push(s->list, parse_stmt(p));
        for (int i = 0; i < p->more.count; i++) vec_push(s->list, p->more.items[i]); // int32 A = 0, B = 1;
        p->more.count = 0;
    }
    need(p, "}");
    return s;
}

// An expression that ends a statement. A comma after it is C++'s operator, which the match hasn't
static void no_comma(parser *p)
{
    if (!tok_is(p->t, ",") || p->failed) return;
    p->failed = true;
    diag_error_rule(p->t->at, "PUE0002: simulated code has no `,` that does one thing after another");
    diag_note("write each on a line of its own. In a for's step, change one counter there and the other at the end of the loop's body, and before each continue");
}

static stmt *parse_stmt(parser *p);

// What a loop does each round
static stmt *parse_round(parser *p)
{
    p->rounds++;
    p->inside++;
    stmt *const s = parse_stmt(p);
    p->rounds--;
    p->inside--;
    return s;
}

// `break` and `continue` where there's nothing to leave or to go on with. A lambda in a loop isn't in it
static void parse_leaves(parser *p, const tok *t, const bool goes_on)
{
    if (p->failed || (goes_on ? p->rounds : p->inside)) return;
    p->failed = true;
    diag_error_rule(t->at, goes_on ? "PUE0001: this `continue` is in no loop. Use `return` to stop here" : "PUE0001: this `break` is in no loop or switch. Use `return` to stop here");
}

static stmt *parse_stmt(parser *p)
{
    while (tok_is(p->t, "[") && tok_is(p->t + 1, "[")) p->t = cpp_past(p->t); // [[fallthrough]];, [[maybe_unused]] int32 N
    const tok *t = p->t;
    if (tok_is(t, "{")) return parse_block(p);
    if (take(p, ";")) return new_stmt(S_EMPTY, t);
    const bool jumps = tok_is(t, "goto") || tok_is(t, "try") || tok_is(t, "throw");
    if (jumps || ((tok_is(t, "unsigned") || tok_is(t, "signed") || tok_is(t, "short") || tok_is(t, "long")) && t[1].kind == T_NAME)) {
        if (!p->failed) {
            diag_error_rule(t->at, jumps ? "PUE0002: simulated code has no `" STR_FMT "`" : "PUE0004: simulated code can't hold a number of the type `" STR_FMT "`", STR_ARG(t->s));
            diag_note("%s", tok_is(t, "goto") ? "leave a loop by break or by a return: a method of its own can return out of several" : jumps ? "return a bool that says whether it worked, and test that"
                : "write int32, int64 or uint8");
        }
        p->failed = true;
        return new_stmt(S_EMPTY, t);
    }
    if (take(p, "if")) {
        stmt *s = new_stmt(S_IF, t);
        take(p, "constexpr");
        need(p, "(");
        if (declares(p)) {
            s->init = parse_local(p); // if (AHero* H = Cast<AHero>(X))
            if (take(p, ";")) s->e = parse_expr(p);
            else s->e = NULL;
        } else s->e = parse_expr(p);
        need(p, ")");
        s->body = parse_stmt(p);
        if (take(p, "else")) s->other = parse_stmt(p);
        return s;
    }
    if (take(p, "for")) {
        stmt *s = new_stmt(S_FOR, t);
        need(p, "(");
        if (!tok_is(p->t, ";")) {
            s->init = parse_simple(p);
            if (s->init->kind == S_LOCAL && take(p, ":")) {
                s->kind = S_EACH;
                s->e = parse_expr(p);
                need(p, ")");
                s->body = parse_round(p);
                return s;
            }
        }
        need(p, ";");
        if (!tok_is(p->t, ";")) s->e = parse_expr(p);
        need(p, ";");
        if (!tok_is(p->t, ")")) s->step = parse_expr(p);
        no_comma(p);
        need(p, ")");
        s->body = parse_round(p);
        return s;
    }
    if (take(p, "while")) {
        stmt *s = new_stmt(S_WHILE, t);
        need(p, "(");
        if (declares(p)) { // while (int32 Next = Take()): one of its own each round, and the loop ends where it says no
            stmt *round = new_stmt(S_IF, t);
            round->init = parse_local(p);
            need(p, ")");
            round->body = parse_round(p);
            round->other = new_stmt(S_BREAK, t);
            s->e = node(E_BOOL, t);
            s->e->name = str_from("true");
            s->body = round;
            return s;
        }
        s->e = parse_expr(p);
        need(p, ")");
        s->body = parse_round(p);
        return s;
    }
    if (take(p, "do")) {
        stmt *s = new_stmt(S_DO, t);
        s->body = parse_round(p);
        need(p, "while");
        need(p, "(");
        s->e = parse_expr(p);
        need(p, ")");
        need(p, ";");
        return s;
    }
    if (take(p, "switch")) {
        stmt *s = new_stmt(S_SWITCH, t);
        need(p, "(");
        s->e = parse_expr(p);
        need(p, ")");
        p->inside++;
        s->body = parse_block(p);
        p->inside--;
        return s;
    }
    if (take(p, "case")) {
        stmt *s = new_stmt(S_CASE, t);
        s->e = parse_binary(p, 1);
        need(p, ":");
        return s;
    }
    if (take(p, "default")) {
        need(p, ":");
        return new_stmt(S_DEFAULT, t);
    }
    stmt *s;
    if (take(p, "break")) {
        s = new_stmt(S_BREAK, t);
        parse_leaves(p, t, false);
    } else if (take(p, "continue")) {
        s = new_stmt(S_CONTINUE, t);
        parse_leaves(p, t, true);
    } else if (take(p, "return") || take(p, "co_return")) {
        s = new_stmt(S_RETURN, t);
        s->name = t->s;
        if (!tok_is(p->t, ";")) s->e = parse_expr(p);
    } else {
        p->lines = true;
        s = parse_simple(p);
        p->lines = false;
        no_comma(p);
    }
    need(p, ";");
    return s;
}

// What `made`, T(A) or T{A}, is where a T goes: for a number, a text or an Actor, A itself
static expr *value_of(expr *made)
{
    if (made->args.count != 1 || made->names.count) return made;
    switch (made->type->kind) {
    case K_VEC2: case K_VEC3: case K_VEC4: case K_INT2: case K_INT3: case K_QUAT: case K_TURN: case K_STRUCT: return made;
    case K_LIST: case K_MAP: case K_SET: return made->braces ? made : made->args.items[0];
    default: return made->args.items[0];
    }
}

// Whether one of these is under an #if that isn't the same for the whole match, or that nothing here answers. The match has
// one code for every machine in it, so that's an error
static bool under_if(const tok *t, const tok *const end)
{
    while (t < end && t->kind != T_EOF && !t->under) t++;
    if (t >= end || !t->under) return false;
    const if_line *const c = t->under;
    if (c->why == COND_UNKNOWN) {
        diag_error_rule(t->at, "PUE0002: simulated code is under `#" STR_FMT "` of line %d, and nothing in this file says what that is", STR_ARG(c->said), c->at.line);
        diag_note("make it a constant and an if, which every machine of the match has the same: static constexpr bool bCheats = false; ... if (bCheats) { ... }. Or #define it above, in this file");
    } else {
        diag_error_rule(t->at, "PUE0002: simulated code is under `#" STR_FMT "` of line %d, which two %s of one match may answer differently, and all of them run the same simulated code", STR_ARG(c->said),
            c->at.line, c->why == COND_BUILD ? "builds" : "machines");
        diag_note("take the line out of the #if, or make it a constant and an if: static constexpr bool bLogs = true; ... if (bLogs) { ... }. What only shows goes in Tick, where an #if is this machine's");
    }
    return true;
}

void cpp_parse_body(program *prog, method *m)
{
    if (m->parsed) return;
    m->parsed = true;
    if (under_if(m->sets ? m->sets : m->from, cpp_past(m->from))) {
        m->body = new_stmt(S_BLOCK, m->from);
        return;
    }
    parser p = {.prog = prog, .t = m->from, .code = true};
    m->body = parse_block(&p);
    if (!m->sets) return;
    p.t = m->sets; // FStack(int32 InCount) : Count(InCount): each a line before its own
    stmt *all = new_stmt(S_BLOCK, m->from);
    do {
        const tok *const name = p.t++;
        const bool braces = tok_is(p.t, "{"), whole = str_eq(name->s, m->owner->name); // : FStack(1, 2) makes it whole
        const decl *const base = m->owner->parent && str_eq(name->s, m->owner->parent->name) ? m->owner->parent : NULL;
        const field *f = NULL;
        for (int i = 0; i < m->owner->fields.count; i++)
            if (str_eq(m->owner->fields.items[i].name, name->s)) f = &m->owner->fields.items[i];
        p.t++;
        type *own = NEW(type);
        *own = (type){.kind = K_STRUCT, .of = base ? m->owner->parent : m->owner, .name = base ? base->name : m->owner->name};
        expr *made = node(E_MAKE, name), *to = node(whole ? E_UNARY : E_MEMBER, name), *set = node(E_ASSIGN, name);
        made->type = whole || base ? own : f ? f->type : simple(K_BAD, name->s);
        made->braces = braces;
        parse_args(&p, made, braces ? "}" : ")");
        if (base) { // : FGood(3, 1), what it derives from: its fields, from one made so
            stmt *local = new_stmt(S_LOCAL, name);
            local->type = own;
            local->name = str_from("purrBase");
            local->e = made;
            vec_push(all->list, local);
            for (int i = 0; i < base->fields.count; i++) {
                if (base->fields.items[i].constant) continue;
                expr *one = node(E_MEMBER, name), *that = node(E_MEMBER, name), *line = node(E_ASSIGN, name);
                one->a = node(E_THIS, name);
                that->a = node(E_NAME, name);
                that->a->name = local->name;
                one->name = that->name = base->fields.items[i].name;
                line->name = str_from("=");
                line->a = one;
                line->b = that;
                stmt *sets = new_stmt(S_EXPR, name);
                sets->e = line;
                vec_push(all->list, sets);
            }
            continue;
        }
        to->a = node(E_THIS, name);
        if (whole) to->name = str_from("*");
        set->name = str_from("=");
        set->a = to;
        set->b = whole ? made : value_of(made);
        stmt *line = new_stmt(S_EXPR, name);
        line->e = set;
        vec_push(all->list, line);
    } while (take(&p, ",") && !p.failed);
    for (int i = 0; i < m->body->list.count; i++) vec_push(all->list, m->body->list.items[i]);
    m->body = all;
}

expr *cpp_parse_value(program *prog, const tok *at)
{
    parser p = {.prog = prog, .t = at};
    return parse_expr(&p);
}

expr *cpp_parse_default(program *prog, const field *f)
{
    if (!f->built) return cpp_parse_value(prog, f->value);
    parser p = {.prog = prog, .t = f->value + 1};
    expr *made = node(E_MAKE, f->value);
    made->type = f->type;
    made->braces = tok_is(f->value, "{");
    parse_args(&p, made, made->braces ? "}" : ")");
    return value_of(made);
}

// What a T is made of where its name has been said, `after` it: = 3, {3}, (3) or [] = {1, 2}
static void read_value(field *f, const tok *after)
{
    if (tok_is(after, "[")) { // int32 Costs[] = { 1, 2 }: a list of them
        type *all = NEW(type);
        *all = (type){.kind = K_LIST, .item = f->type, .name = str_from("TArray")};
        f->type = all;
        after = cpp_past(after);
    }
    const bool built = (tok_is(after, "{") && !tok_is(after + 1, "}")) || tok_is(after, "(");
    f->value = tok_is(after, "=") ? after + 1 : built ? after : NULL;
    f->built = built;
}

// ---------------------------------------------------------------------------
// Declarations

bool cpp_is_mark(const tok *t)
{
    static const char *const marks[] = {"SIMULATE", "ON", "ON_CHANGED", "COMMAND", "VIEW_CALL", "SHOULD_PREDICT"};
    for (size_t i = 0; i < sizeof marks / sizeof *marks; i++)
        if (tok_is(t, marks[i])) return tok_is(t + 1, "(");
    return false;
}

// SIMULATE(WithOwner, After = Move), ON(Damage, Local), COMMAND(WithSender), VIEW_CALL(Verified), SHOULD_PREDICT()
static void parse_mark(parser *p, method *m)
{
    m->mark_at = p->t->at;
    m->watches = tok_is(p->t, "ON_CHANGED");
    m->mark = tok_is(p->t, "SIMULATE") ? M_SIMULATE : m->watches || tok_is(p->t, "ON") ? M_ON : tok_is(p->t, "VIEW_CALL") ? M_VIEW_CALL : tok_is(p->t, "SHOULD_PREDICT") ? M_PREDICT : M_COMMAND;
    p->t++;
    need(p, "(");
    if (m->mark == M_ON) {
        if (p->t->kind != T_NAME && m->watches) fail(p, p->t, "ON_CHANGED takes the field it watches, like ON_CHANGED(Hp)");
        else if (p->t->kind != T_NAME) fail(p, p->t, "ON takes the event it hears, like ON(Spawned) or ON(Damage)");
        else m->event = p->t++->s;
        if (!tok_is(p->t, ")")) need(p, ",");
    }
    while (!p->failed && !tok_is(p->t, ")")) {
        const tok *t = p->t++;
        if (tok_is(t, "Verified") && m->mark == M_VIEW_CALL) m->verified = true;
        else if (m->mark == M_VIEW_CALL) {
            p->failed = true;
            diag_error_rule(t->at, "PUE0003: VIEW_CALL doesn't take '" STR_FMT "'", STR_ARG(t->s));
            diag_note("it takes Verified, which plays it once the server confirmed the tick: VIEW_CALL(Verified). VIEW_CALL() plays it as predicted");
        } else if (m->mark == M_PREDICT) {
            p->failed = true;
            diag_error_rule(t->at, "PUE0003: SHOULD_PREDICT takes nothing, and this has '" STR_FMT "'", STR_ARG(t->s));
            diag_note("write SHOULD_PREDICT() bool ChasesMe(FPlayerID Player) const");
        } else if (tok_is(t, "WithOwner") && m->mark != M_COMMAND) m->with_owner = true;
        else if (tok_is(t, "Local") && (m->mark == M_ON || m->mark == M_COMMAND)) m->local = true;
        else if (tok_is(t, "Verified") && m->mark == M_ON) m->verified = true;
        else if (tok_is(t, "WithSender") && m->mark == M_COMMAND) m->with_sender = true;
        else if (tok_is(t, "Dev") && m->mark == M_COMMAND) m->dev = true;
        else if (tok_is(t, "WithOwnership") && m->mark == M_COMMAND) m->with_ownership = true;
        else if (tok_is(t, "Secret") && m->mark == M_COMMAND) m->secret = true;
        else if ((tok_is(t, "After") || tok_is(t, "Before")) && m->mark != M_COMMAND) {
            need(p, "=");
            order_name o = {.after = tok_is(t, "After"), .at = p->t->at};
            if (p->t->kind != T_NAME) fail(p, p->t, "expected a method's name");
            else {
                o.name = p->t++->s;
                if (tok_is(p->t, "::") && p->t[1].kind == T_NAME) {
                    o.scope = o.name;
                    o.name = p->t[1].s;
                    p->t += 2;
                }
                vec_push(m->order, o);
            }
        } else if (!p->failed) {
            p->failed = true;
            diag_error_rule(t->at, "PUE0003: %s doesn't take '" STR_FMT "'", m->mark == M_SIMULATE ? "SIMULATE" : m->watches ? "ON_CHANGED" : m->mark == M_ON ? "ON" : "COMMAND", STR_ARG(t->s));
            diag_note(m->mark == M_SIMULATE ? "it takes WithOwner, After = Method and Before = Method, and a stage: After = Stages::Tick, Stages::Animation, Stages::Physics"
                : m->watches ? "after the field it takes Local, Verified, WithOwner, After = Method and Before = Method"
                : m->mark == M_ON ? "after the event it takes Local, Verified, WithOwner, After = Method and Before = Method"
                                  : "use WithSender or WithOwnership for a match command, with Secret to keep it on the server, or Dev, Local for this machine");
        }
        if (!take(p, ",")) break;
    }
    need(p, ")");
}

static void parse_params(parser *p, method *m)
{
    need(p, "(");
    if (tok_is(p->t, "void") && tok_is(p->t + 1, ")")) p->t++;
    while (!p->failed && !tok_is(p->t, ")")) {
        param one = {.at = p->t->at};
        if (tok_is(p->t, "UPARAM") && tok_is(p->t + 1, "(")) {
            const tok *const close = cpp_past(p->t + 1);
            for (; p->t < close; p->t++) one.reads |= tok_is(p->t, "ref");
        }
        one.fixed = tok_is(p->t, "const");
        one.type = try_type(p);
        if (!one.type) {
            fail(p, p->t, "expected a type");
            return;
        }
        one.refers = take(p, "&") || take(p, "&&");
        one.changes = one.refers && !one.fixed;
        if (p->t->kind == T_NAME) one.name = p->t++->s;
        else { // `void Hear(const FTold&)`, which its body never names
            sb unused = {0};
            sb_printf(&unused, CPP_UNUSED "%d", m->params.count + 1);
            one.name = str_from(unused.data);
        }
        if (take(p, "=")) one.value = p->t;
        if (one.value) while (!tok_is(p->t, ",") && !tok_is(p->t, ")") && p->t->kind != T_EOF) p->t = tok_is(p->t, "(") ? cpp_past(p->t) : p->t + 1;
        vec_push(m->params, one);
        if (!take(p, ",")) break;
    }
    need(p, ")");
}

// Past the end of the member at `t`: its ';', or its body's '}'
static const tok *past_member(const tok *t)
{
    while (t->kind != T_EOF && !tok_is(t, "}")) {
        if (tok_is(t, ";")) return t + 1;
        if (tok_is(t, "{")) {
            t = cpp_past(t);
            if (!tok_is(t, ";") && !tok_is(t, ",")) return t;
            continue;
        }
        t = tok_is(t, "(") || tok_is(t, "[") ? cpp_past(t) : t + 1;
    }
    return t;
}

static void parse_enum(parser *p, decl *d)
{
    while (!p->failed && p->t->kind == T_NAME) {
        field v = {.name = p->t->s, .at = p->t->at};
        p->t++;
        if (take(p, "=")) {
            v.value = p->t;
            while (p->t->kind != T_EOF && !tok_is(p->t, ",") && !tok_is(p->t, "}") && !tok_is(p->t, "UMETA")) p->t++;
        }
        if (take(p, "UMETA")) p->t = cpp_past(p->t);
        vec_push(d->fields, v);
        if (!take(p, ",")) break;
    }
    if (!p->failed && !tok_is(p->t, "}")) fail(p, p->t, "expected '}'");
}

// The text of `Purr = "..."` in a macro's (...), which opens at `t`. NULL for none
static const char *purr_named(const tok *t)
{
    const tok *const close = cpp_past(t);
    for (; t < close; t++)
        if (tok_is(t, "Purr") && tok_is(t + 1, "=") && t[2].kind == T_STRING) return str_to_cstr(t[2].s);
    return NULL;
}

// Combat.CreateStats($0, out $1): a call of a function `d`, a shared namespace, has
static const char *shared_call(const char *of, const str name, const method *m)
{
    sb form = {0};
    sb_printf(&form, "%s." STR_FMT "(", of, STR_ARG(name));
    for (int i = 0; i < m->params.count; i++)
        sb_printf(&form, "%s%s$%d", i ? ", " : "", m->params.items[i].changes && !m->params.items[i].reads ? "out " : "", i);
    sb_put(&form, ")");
    return form.data;
}

// template <typename... T> void Max(T&&...) { static_assert(..., "why C++ can't have it"); }, in a shared namespace
static void parse_missing(program *prog, decl *d, const tok *t, const tok *end)
{
    method *m = NEW(method);
    m->owner = d;
    for (; t < end; t++) {
        if (tok_is(t, "void") && t[1].kind == T_NAME) {
            m->name = t[1].s;
            m->at = t[1].at;
        }
        if (t->kind == T_STRING) m->instead = str_to_cstr(t->s);
    }
    if (m->instead) cpp_add_method(prog, d, m);
}

// Whether nothing between the '(' at `t` and its ')' is what simulated code's parameters have none of
static bool plain_params(const tok *t)
{
    const tok *const close = cpp_past(t);
    bool plain = true;
    for (; t < close; t++) plain &= !tok_is(t, "&&") && !tok_is(t, "...") && !tok_is(t, "[");
    return plain;
}

// Whether two types are written alike
static bool alike(const type *a, const type *b)
{
    if (!a || !b) return a == b;
    return a->kind == b->kind && a->of == b->of && (a->item || b->item || str_eq(a->name, b->name)) && alike(a->item, b->item) && alike(a->key, b->key);
}

bool cpp_same(const method *a, const method *b)
{
    bool same = str_eq(a->name, b->name) && a->params.count == b->params.count;
    for (int k = 0; same && k < b->params.count; k++) same = alike(a->params.items[k].type, b->params.items[k].type);
    return same;
}

method *cpp_same_method(const decl *d, const method *m)
{
    for (; d; d = d->parent)
        for (int i = 0; i < d->methods.count; i++)
            if (cpp_same(d->methods.items[i], m)) return d->methods.items[i];
    return NULL;
}

bool cpp_body(program *prog, method *m)
{
    if (m->from || !m->owner) return m->from != NULL;
    bool several = m->again > 0;
    const str owner = m->owner->row_of ? m->owner->row_of->name : m->owner->name;
    for (int i = 0; i < m->owner->methods.count; i++) several |= m->owner->methods.items[i] != m && str_eq(m->owner->methods.items[i]->name, m->name);
    const namesakes *const of = cpp_named(prog, owner);
    for (int i = 0; i < of->bodies.count; i++) {
        const method *b = of->bodies.items[i];
        if (!str_eq(b->name, m->name)) continue;
        if (several) { // The one of these parameters
            method its = {0};
            parser p = {.prog = prog, .t = b->open};
            if (!plain_params(b->open)) continue;
            parse_params(&p, &its);
            bool same = its.params.count == m->params.count && m->constant == tok_is(cpp_past(b->open), "const");
            for (int k = 0; same && k < its.params.count; k++) same = alike(its.params.items[k].type, m->params.items[k].type) && its.params.items[k].changes == m->params.items[k].changes;
            if (!same) continue;
        }
        m->from = b->from;
        m->sets = b->sets;
        for (int k = 0; k < m->params.count && k < b->params.count; k++) m->params.items[k].name = b->params.items[k].name;
        return true;
    }
    return false;
}

static void parse_decl(program *prog, decl *d);
static void add_method(program *prog, decl *d, method *m);

// Whether a `t` is, or has in it, what simulated code has no type for at all. `inside` is how many structs it's within:
// one within itself, which Unreal refuses, ends
static bool only_unreals(program *prog, const type *t, const int inside)
{
    if (t->kind == K_LIST || t->kind == K_SET) return only_unreals(prog, t->item, inside);
    if (t->kind == K_MAP) return only_unreals(prog, t->key, inside) || only_unreals(prog, t->item, inside);
    if (t->kind != K_STRUCT || t->of->purr) return t->kind == K_BAD || t->plain || (t->kind == K_OBJECT && t->of && (t->of->collider || t->of->scene || t->of->modifier || t->of->smart)) || t->kind == K_BODY || t->kind == K_ANIMATOR || t->kind == K_TIMERS;
    if (inside == 16) return false;
    cpp_parse_decl(prog, t->of);
    for (int i = 0; i < t->of->fields.count; i++)
        if (!t->of->fields.items[i].constant && only_unreals(prog, t->of->fields.items[i].type, inside + 1)) return true;
    return false;
}

// What a row of a Data Table has: the USTRUCT's own fields and methods, as what it derives from has a class of its own
static void parse_row(program *prog, decl *d)
{
    decl *const of = d->row_of;
    cpp_parse_decl(prog, of);
    int above = 0;
    for (int i = 0; of->parent && i < of->parent->fields.count; i++) above += !of->parent->fields.items[i].constant;
    for (int i = above; i < of->fields.count; i++) vec_push(d->fields, of->fields.items[i]);
    for (int i = 0; i < of->left.count; i++) vec_push(d->fields, of->left.items[i]); // Said by its name where the match reads it
    for (int i = 0; i < of->methods.count; i++) {
        const method *from = of->methods.items[i];
        if (from->root || from->makes || str_starts_with_c(from->name, "operator")) continue;
        method *m = NEW(method);
        *m = (method){.name = from->name, .at = from->at, .returns = from->returns, .params = from->params, .is_virtual = from->is_virtual, .is_static = from->is_static, .pure = from->pure,
            .constant = from->constant, .refers = from->refers, .from = from->from};
        add_method(prog, d, m);
    }
}

void cpp_parse_decl(program *prog, decl *d)
{
    if (d->parsed) return;
    d->parsed = true;
    if (d->row_of) {
        parse_row(prog, d);
        return;
    }
    const bool names = prog->names_purr; // One is read when it's first asked for, whatever is being read then
    prog->names_purr = d->declared;
    parse_decl(prog, d);
    prog->names_purr = names;
    int kept = 0;
    for (int i = 0; d->loose && i < d->fields.count; i++) {
        const field f = d->fields.items[i];
        if (!f.constant && only_unreals(prog, f.type, 0)) vec_push(d->left, f);
        else d->fields.items[kept++] = f;
    }
    if (d->loose) d->fields.count = kept;
}

// The word of a UPROPERTY(...) or a UFUNCTION(...) from `t` to `end` that Unreal's own replication reads, NULL for none
static const tok *replication(const tok *t, const tok *end, const bool function)
{
    for (int depth = 0; t < end; t++) {
        if (tok_is(t, "(")) depth++;
        else if (tok_is(t, ")")) depth--;
        else if (depth) continue; // meta = (ToolTip = Server)
        else if (function ? tok_is(t, "Server") || tok_is(t, "Client") || tok_is(t, "NetMulticast") : tok_is(t, "Replicated") || tok_is(t, "ReplicatedUsing")) return t;
    }
    return NULL;
}

// `operator` at `t`: its name, "operator==", and past it
static str operator_name(const tok **t)
{
    sb name = {0};
    sb_put(&name, "operator");
    for (++*t; (*t)->kind != T_EOF && (name.len == strlen("operator") || !tok_is(*t, "(")); ++*t) sb_putn(&name, (*t)->s.ptr, (size_t)(*t)->s.len);
    return str_from(name.data);
}

static str turn_name(const type *to)
{
    sb name = {0};
    sb_printf(&name, "operator " STR_FMT, STR_ARG(to->name));
    return str_from(name.data);
}

// Past what a constructor sets before its body: Count(3), Weight{0.5f}
static const tok *past_sets(const tok *t)
{
    while (t->kind == T_NAME && (tok_is(t + 1, "(") || tok_is(t + 1, "{"))) {
        t = cpp_past(t + 1);
        if (!tok_is(t, ",")) break;
        t++;
    }
    return t;
}

// Whether `m` and one `d` has are a BlueprintNativeEvent and its body in the class: int32 Loudness(); and
// virtual int32 Loudness_Implementation() { ... }, one method here (lex.c)
static bool with_its_body(decl *d, const method *m)
{
    for (int i = 0; i < d->methods.count; i++) {
        method *const had = d->methods.items[i];
        if (had->executes == m->executes || had->constant != m->constant || !cpp_same(had, m)) continue;
        const method first = *had, *const event = m->executes ? m : &first, *const body = m->executes ? &first : m;
        *had = *event;
        had->from = body->from;
        for (int k = 0; body->from && k < had->params.count; k++) had->params.items[k].name = body->params.items[k].name;
        if (had->mark == M_NONE && body->mark != M_NONE) {
            *had = *body;
            had->executes = had->is_virtual = true;
            had->is_function = event->is_function;
        }
        had->again = first.again;
        return true;
    }
    return false;
}

static void add_method(program *prog, decl *d, method *m)
{
    m->owner = d;
    for (int i = 0; i < d->methods.count; i++) m->again += str_eq(d->methods.items[i]->name, m->name);
    cpp_add_method(prog, d, m);
}

// A USTRUCT's constructor at `p`. `empty`: what one of no values sets, which its fields are at first
// Past a word before a declaration that says nothing of what it is: inline, MYGAME_API, [[nodiscard]]. NULL where there's none
static const tok *past_word(const tok *t)
{
    static const char *const words[] = {"inline", "FORCEINLINE", "FORCEINLINE_DEBUGGABLE", "FORCENOINLINE", "UE_FORCEINLINE_HINT", "UE_NODISCARD", "UE_NODISCARD_CTOR", "UE_REWRITE", "explicit",
        "mutable", "virtual", "static", "constexpr", "consteval", "friend"};
    for (size_t i = 0; i < sizeof words / sizeof *words; i++)
        if (tok_is(t, words[i])) return t + 1;
    if (tok_is(t, "[") && tok_is(t + 1, "[")) return cpp_past(t);
    if (tok_is(t, "UE_DEPRECATED") && tok_is(t + 1, "(")) return cpp_past(t + 1);
    return t->kind == T_NAME && t[1].kind == T_NAME && t->s.len > 4 && strncmp(t->s.ptr + t->s.len - 4, "_API", 4) == 0 ? t + 1 : NULL;
}

// Past what follows a function's parameters: const, noexcept, -> FHealth. `gives`: where that type is, NULL for none
static const tok *past_ending(const tok *t, const tok **gives)
{
    *gives = NULL;
    while (t->kind == T_NAME) t = tok_is(t + 1, "(") ? cpp_past(t + 1) : t + 1;
    if (!tok_is(t, "->")) return t;
    *gives = t + 1;
    while (t->kind != T_EOF && !tok_is(t, "{") && !tok_is(t, ";") && !tok_is(t, "=")) t++;
    return t;
}

static void parse_constructor(parser *p, decl *d, const bool asked, const tok **empty)
{
    method *m = NEW(method);
    type *t = NEW(type);
    *t = (type){.kind = K_STRUCT, .of = d, .name = d->name};
    *m = (method){.name = d->name, .at = p->t->at, .returns = t, .is_static = true, .makes = true, .asked = asked};
    const tok *const open = p->t + 1, *after = cpp_past(open);
    if (plain_params(open)) {
        p->t = open;
        parse_params(p, m);
    }
    while (after->kind == T_NAME) after++; // noexcept
    if (tok_is(after, ":")) m->sets = after + 1;
    if (m->sets) after = past_sets(m->sets);
    if (tok_is(after, "{")) {
        m->from = after;
        p->t = cpp_past(after);
    } else p->t = past_member(after);
    if (m->params.count) {
        add_method(p->prog, d, m);
        return;
    }
    const namesakes *const of = cpp_named(p->prog, d->name);
    for (int i = 0; !m->from && i < of->bodies.count; i++) { // FStack::FStack() : Count(3) { }, in a .cpp
        const method *b = of->bodies.items[i];
        if (!str_eq(b->name, d->name) || b->params.count) continue;
        m->from = b->from;
        m->sets = b->sets;
    }
    if (m->from && !tok_is(m->from + 1, "}")) d->empty = m->from + 1;
    *empty = m->sets;
}

// ...once its fields are read: each one's default
static void set_defaults(decl *d, const tok *one)
{
    for (; one && one->kind == T_NAME; one = cpp_past(one + 1) + 1) {
        bool known = false;
        for (int i = 0; i < d->fields.count; i++)
            if (str_eq(d->fields.items[i].name, one->s)) {
                d->fields.items[i].value = NULL;
                if (!tok_is(one + 2, ")") && !tok_is(one + 2, "}")) d->fields.items[i].value = one + 1;
                d->fields.items[i].built = true;
                known = true;
            }
        if (!known) d->empty = one; // What it derives from, made of values
        if (!tok_is(cpp_past(one + 1), ",")) break;
    }
}

// The functions of a namespace, or of none, as the methods of a class that isn't there
static decl *free_functions(program *prog, const str within)
{
    for (int i = 0; i < prog->free.count; i++)
        if (str_eq(prog->free.items[i]->within, within)) return prog->free.items[i];
    sb name = {0};
    for (int i = 0; i < within.len; i++)
        if (within.ptr[i] != ':') sb_putn(&name, within.ptr + i, 1);
        else if (within.ptr[i - 1] != ':') sb_put(&name, "_");
    decl *d = NEW(decl);
    *d = (decl){.kind = D_CLASS, .name = str_from(name.data ? name.data : "purrFn"), .within = within, .parsed = true, .free = true};
    cpp_add(prog, d);
    return d;
}

bool cpp_in_header(const loc at)
{
    const source *const from = diag_source(at.file);
    return from && !strstr(from->path, ".cpp");
}

// float Falloff(float Distance) { ... }, whose line starts at `t`: one of `d`'s
static void parse_function(program *prog, decl *d, const tok *t)
{
    parser p = {.prog = prog, .t = t};
    method *m = NEW(method);
    for (const tok *past; (past = past_word(p.t)); p.t = past) m->alone |= tok_is(p.t, "static");
    m->returns = try_type(&p);
    m->refers = take(&p, "&");
    if (!m->returns) return;
    while (p.t->kind == T_NAME && tok_is(p.t + 1, "::")) p.t += 2;
    if (p.t->kind != T_NAME) return;
    m->at = p.t->at;
    m->name = tok_is(p.t, "operator") ? operator_name(&p.t) : p.t++->s;
    m->is_static = true;
    if (!tok_is(p.t, "(")) return;
    const tok *gives;
    m->from = past_ending(cpp_past(p.t), &gives);
    if (!tok_is(m->from, "{")) m->from = NULL;
    if (gives) m->returns = try_type(&(parser){.prog = prog, .t = gives});
    if (!m->returns) return;
    if (plain_params(p.t)) parse_params(&p, m);
    for (int i = 0; i < d->methods.count; i++) { // Declared in a header, whose defaults it has, and written in a .cpp
        method *had = d->methods.items[i];
        const bool apart = (had->alone || m->alone) && had->at.file != m->at.file && !cpp_in_header(had->at) && !cpp_in_header(m->at);
        bool same = !apart && str_eq(had->name, m->name) && had->params.count == m->params.count && (!had->from || !m->from);
        for (int k = 0; same && k < m->params.count; k++) same = alike(had->params.items[k].type, m->params.items[k].type);
        if (!same) continue;
        for (int k = 0; k < m->params.count; k++) {
            if (m->from && m->params.items[k].name.len) had->params.items[k].name = m->params.items[k].name;
            if (m->params.items[k].value) had->params.items[k].value = m->params.items[k].value;
        }
        if (m->from) had->from = m->from;
        vec_push(had->also, m->at);
        return;
    }
    add_method(prog, d, m);
}

void cpp_scanned(program *prog)
{
    for (int i = 0; i < prog->values.count; i++) { // const float Combat::Reach = 3;, of a namespace
        const outside *v = &prog->values.items[i];
        if (cpp_find(prog, v->owner)) continue;
        decl *d = NEW(decl);
        *d = (decl){.kind = D_CONST, .name = v->name, .within = v->owner, .at = v->type->at, .body = v->type};
        cpp_add(prog, d);
    }
    for (int i = 0; i < prog->bodies.count; i++) { // float Combat::Falloff(float Distance) { ... }, of a namespace
        const method *b = prog->bodies.items[i];
        const decl *of = cpp_find(prog, b->owner->name);
        if ((of && !of->free) || !b->head) continue;
        decl *in = NULL;
        for (int k = 0; k < prog->free.count && !in; k++) { // Combat's own, or Game::Combat's
            decl *d = prog->free.items[k];
            const int more = d->within.len - b->owner->name.len;
            if (more >= 0 && str_eq((str){d->within.ptr + more, b->owner->name.len}, b->owner->name) && (!more || d->within.ptr[more - 1] == ':')) in = d;
        }
        vec_push((in ? in : free_functions(prog, b->owner->name))->heads, ((head){.at = b->head, .name = b->name}));
    }
}

void cpp_parse_functions(program *prog, decl *d, const str name)
{
    for (int i = 0; i < d->heads.count; i++) {
        if (d->heads.items[i].read || !str_eq(d->heads.items[i].name, name)) continue;
        d->heads.items[i].read = true;
        parse_function(prog, d, d->heads.items[i].at);
    }
}

// What meta = (...) of an input's field says of it where a tick has no new input, and what a guess of one does then
static const struct {
    const char *word, *does;
} guesses[] = {
    {"Absolute", "keeps an Absolute field"},
    {"DontExtrapolate", "sets a DontExtrapolate one back to its default"},
    {"Accumulate", "has an Accumulate one at zero"},
};
enum { GUESSES = sizeof guesses / sizeof *guesses };

static const char *guess_does(const char *word)
{
    int i = 0;
    while (strcmp(guesses[i].word, word) != 0) i++;
    return guesses[i].does;
}

static bool adds_up(const type *t)
{
    switch (t->kind) {
    case K_BOOL: case K_INT: case K_LONG: case K_FLOAT: case K_DOUBLE: case K_VEC2: case K_VEC3: case K_VEC4: case K_INT2: case K_INT3: case K_TURN:
    case K_BAD: return true; // (one that is no type is said elsewhere)
    default: return false;
    }
}

static void parse_decl(program *prog, decl *d)
{
    parser p = {.prog = prog, .t = d->body};
    if (d->kind == D_ENUM) {
        under_if(d->body, cpp_past(d->body - 1));
        parse_enum(&p, d);
        return;
    }
    if (d->kind == D_CONST) {
        const tok *end = d->body;
        while (end->kind != T_EOF && !tok_is(end, ";")) end = tok_is(end, "{") || tok_is(end, "(") || tok_is(end, "[") ? cpp_past(end) : end + 1;
        under_if(d->body, end);
        field f = {.name = d->name, .type = try_type(&p), .at = d->at, .constant = true};
        if (!f.type) f.type = simple(K_BAD, d->name);
        while (p.t->kind == T_NAME && tok_is(p.t + 1, "::")) p.t += 2;
        read_value(&f, (d->named ? d->named : p.t) + 1);
        vec_push(d->fields, f);
        return;
    }
    bool property = false;
    const char *purr = NULL;
    bool machines = false; // UPROPERTY(meta = (Local)): a shared component's field that this machine alone has
    const char *guess = NULL; // What a late player's guessed input does with the next field
    loc guess_at = {0};
    const char *smooth = NULL;
    loc smooth_at = {0};
    const tok *replicated = NULL, *precision = NULL;
    method next = {0}; // The marks before a method
    const tok *empty = NULL;
    decl *const base = d->kind == D_STRUCT && !d->declared ? cpp_find(prog, d->base) : NULL;
    if (base && base != d && base->kind == D_STRUCT && base->body && !base->declared) { // Its fields and methods are this one's too
        cpp_parse_decl(prog, base);
        d->parent = base;
        for (int i = 0; i < base->fields.count; i++)
            if (!base->fields.items[i].constant) vec_push(d->fields, base->fields.items[i]);
        for (int i = 0; base->plain_purr && i < d->fields.count; i++) d->fields.items[i].purr = NULL; // Its own there, by the names C++ has
    }
    while (!p.failed && p.t->kind != T_EOF && !tok_is(p.t, "}")) {
        const tok *t = p.t;
        if (take(&p, ";")) continue;
        if ((tok_is(t, "public") || tok_is(t, "protected") || tok_is(t, "private")) && tok_is(t + 1, ":")) {
            p.t += 2;
            continue;
        }
        if (cpp_is_mark(t)) {
            if (next.mark) {
                diag_error_rule(t->at, "PUE0003: a method has one of SIMULATE, ON, ON_CHANGED, COMMAND, VIEW_CALL and SHOULD_PREDICT");
                return;
            }
            parse_mark(&p, &next);
            continue;
        }
        if (t->kind == T_NAME && tok_is(t + 1, "(") && (str_eq_c(t->s, "UPROPERTY") || str_eq_c(t->s, "UFUNCTION") || str_starts_with_c(t->s, "GENERATED_"))) {
            property |= str_eq_c(t->s, "UPROPERTY");
            if (d->declared) purr = purr_named(t + 1);
            next.is_function |= str_eq_c(t->s, "UFUNCTION");
            p.t = cpp_past(t + 1);
            // A Blueprint may override it, and C++ does in M_Implementation (lex.c): a virtual method
            for (const tok *q = t + 2; str_eq_c(t->s, "UFUNCTION") && q < p.t; q++) {
                next.is_virtual |= tok_is(q, "BlueprintNativeEvent");
                next.edits |= tok_is(q, "CallInEditor");
                next.executes |= tok_is(q, "BlueprintNativeEvent") || tok_is(q, "BlueprintImplementableEvent");
            }
            if (str_eq_c(t->s, "UFUNCTION")) next.replicated = replication(t + 2, p.t - 1, true);
            if (str_eq_c(t->s, "UPROPERTY")) {
                replicated = replication(t + 2, p.t - 1, false);
                for (const tok *q = t + 2; q < p.t; q++) {
                    if (!tok_is(q, "meta") || !tok_is(q + 1, "=") || !tok_is(q + 2, "(")) continue;
                    const tok *close = cpp_past(q + 2);
                    for (const tok *m = q + 3; m < close; m++) {
                        const char *moves = tok_is(m, "Position") ? "Position" : tok_is(m, "Rotation") ? "Rotation" : NULL;
                        if (moves && !tok_is(m - 1, "=") && !tok_is(m + 1, "=")) {
                            if (smooth) {
                                diag_error_rule(m->at, "PUE0011: the field is %s already", smooth);
                                diag_note("keep one of the two");
                            }
                            smooth = moves;
                            smooth_at = m->at;
                        }
                        if (tok_is(m, "Precision") && !tok_is(m - 1, "=")) precision = m;
                        machines |= d->shared && tok_is(m, "Local");
                        if (tok_is(m, "DontPredict") && !tok_is(m - 1, "=")) {
                            diag_error_rule(m->at, "PUE0011: DontPredict is now DontExtrapolate");
                            continue;
                        }
                        const char *said = NULL;
                        for (int g = 0; g < GUESSES; g++) if (tok_is(m, guesses[g].word)) said = guesses[g].word;
                        if (!said || tok_is(m - 1, "=")) continue; // meta = (ToolTip = "Absolute") says nothing of it
                        if (guess && strcmp(guess, said) == 0) {
                            diag_error_rule(m->at, "PUE0011: the field is %s already", said);
                            diag_note("remove the second");
                            continue;
                        }
                        if (guess) {
                            diag_error_rule(m->at, "PUE0011: a field is %s or %s, not both", guess, said);
                            diag_note("a late player's guessed input %s and %s: keep one", guess_does(guess), guess_does(said));
                            continue;
                        }
                        guess = said;
                        guess_at = m->at;
                    }
                    q = close;
                }
            }
            continue;
        }
        if (d->kind == D_STRUCT && !property) {
            const tok *made = t;
            for (const tok *past; (past = past_word(made));) made = past;
            if (made->kind == T_NAME && str_eq(made->s, d->name) && tok_is(made + 1, "(")) {
                p.t = made;
                bool asked = false;
                for (const tok *q = t; q < made; q++) asked |= tok_is(q, "explicit");
                parse_constructor(&p, d, asked, &empty);
                continue;
            }
        }
        const tok *end = past_member(t);
        const bool holds = d->kind == D_STRUCT || (d->simulated && (property || (next.mark && !next.local)));
        const tok *head = t;
        while (holds && head < end && !tok_is(head, "(") && !tok_is(head, ";")) head++;
        if (holds && under_if(t, tok_is(head, "(") ? cpp_past(head) : end)) return;
        const tok *made = t;
        for (const tok *past; d->kind == D_CLASS && (past = past_word(made));) made = past;
        if (d->kind == D_CLASS && made->kind == T_NAME && str_eq(made->s, d->name) && tok_is(made + 1, "(")) { // AHero() { Fill(); }
            const tok *const after = cpp_past(made + 1), *const sets = tok_is(after, ":") ? after + 1 : NULL, *const from = sets ? past_sets(sets) : after;
            if (tok_is(from, "{")) {
                method *m = NEW(method);
                *m = (method){.name = d->name, .at = made->at, .owner = d, .from = from, .sets = sets};
                vec_push(d->constructs, m);
            }
        }
        if (tok_is(t, "friend")) { // friend bool operator==(const FSlot& A, const FSlot& B) { ... }
            const tok *body = t;
            while (body < end && !tok_is(body, "{") && !tok_is(body, "=")) body++;
            if (tok_is(body, "{") && !tok_is(t + 1, "class") && !tok_is(t + 1, "struct")) parse_function(prog, free_functions(prog, d->within), t);
        }
        if (tok_is(t, "friend") || tok_is(t, "using") || tok_is(t, "typedef") || tok_is(t, "template") || tok_is(t, "class")
            || tok_is(t, "struct") || tok_is(t, "enum") || tok_is(t, "~")) {
            if (!property) { // `class UCamera* Camera;` is a field, whose type simulated code can't hold
                if (d->shared && tok_is(t, "template")) parse_missing(prog, d, t, end);
                p.t = end;
                continue;
            }
        }
        bool is_virtual = false, is_static = false, constant = false;
        for (const tok *past; (past = past_word(p.t)); p.t = past) {
            is_virtual |= tok_is(p.t, "virtual");
            is_static |= tok_is(p.t, "static");
            constant |= tok_is(p.t, "constexpr");
        }
        const bool fixed = tok_is(p.t, "const");
        const bool turns = tok_is(p.t, "operator"); // operator bool() const
        if (turns) p.t++;
        const type *type = try_type(&p);
        const bool refers = take(&p, "&");
        const tok *name = p.t;
        const str sign = turns && type ? turn_name(type) : type && tok_is(name, "operator") ? operator_name(&p.t) : (str){0};
        if (sign.len) name = p.t - 1;
        if (str_eq_c(sign, "operator==")) { // = default: by its fields, as one with none is compared (functions.inc)
            const tok *after = cpp_past(name + 1);
            while (after->kind == T_NAME) after++;
            if (tok_is(after, "=") && tok_is(after + 1, "default")) {
                p.t = after + 2;
                next = (method){0};
                continue;
            }
        }
        if (type && (sign.len || name->kind == T_NAME) && tok_is(name + 1, "(") && !property) {
            method *m = NEW(method);
            *m = next;
            m->name = sign.len ? sign : name->s;
            m->refers = refers;
            m->at = name->at;
            m->owner = d;
            m->returns = type;
            m->is_virtual = is_virtual || next.is_virtual;
            m->is_static = is_static;
            m->constant = tok_is(cpp_past(name + 1), "const");
            const tok *gives;
            past_ending(cpp_past(name + 1), &gives);
            const struct type *const said = gives ? try_type(&(parser){.prog = prog, .t = gives}) : NULL; // auto Healed() const -> FHealth
            if (said) m->returns = said;
            m->purr = purr;
            p.t = name + 1;
            parser params = p;
            params.quiet = true;
            // A method nothing marks may take what simulated code can't
            if (next.mark) parse_params(&p, m);
            else {
                if (plain_params(p.t)) parse_params(&params, m);
            }
            if (d->space) {
                m->is_static = true;
                m->purr = shared_call(d->purr, m->name, m);
            }
            for (const tok *q = p.t; q < end; q++) {
                if (tok_is(q, "override") || tok_is(q, "final")) m->is_virtual = true;
                m->overrides |= tok_is(q, "override");
                if (tok_is(q, "PURE_VIRTUAL") || (tok_is(q, "=") && tok_is(q + 1, "0"))) m->pure = true;
                if (tok_is(q, "{")) {
                    m->from = q;
                    break;
                }
            }
            for (const tok *q = m->from; d->shared && !d->space && q && q < end && !m->purr; q++) { // A component's: { Purr::SendShared(this, TEXT("Duel.Heal"), amount); }
                if (q->kind != T_STRING) continue;
                m->purr = shared_call("$s", q->s, m);
                m->constant = true; // It's queued, and changes nothing here
            }
            const bool whole = with_its_body(d, m);
            const method *same = whole ? NULL : cpp_method(d, m->name);
            if (same && (same->mark || m->mark)) {
                diag_error_rule(m->at, "PUE0003: " STR_FMT " has two methods named " STR_FMT ", and one is the match's. Give each its own name",
                    STR_ARG(d->name), STR_ARG(m->name));
            }
            if (!whole) add_method(prog, d, m);
        } else if (type && name->kind == T_NAME && !tok_is(name + 1, "(")) for (; name; name = next_name(name)) {
            if (next.mark) {
                diag_error_rule(next.mark_at, "PUE0003: " STR_FMT " is a field, and this marks a method", STR_ARG(name->s));
                diag_note("remove the mark");
                next.mark = M_NONE;
            }
            field f = {.name = name->s, .type = type, .at = name->at, .constant = constant || (is_static && fixed), .guess = guess, .guess_at = guess_at, .smooth = smooth, .smooth_at = smooth_at,
                .replicated = replicated, .purr = purr, .precision = precision};
            if (guess && (d->kind != D_STRUCT || !str_eq_c(d->base, "FMatchInput"))) {
                diag_error_rule(guess_at, "PUE0011: %s goes on a UPROPERTY of the player's input, a USTRUCT that derives from FMatchInput, and " STR_FMT " isn't",
                    guess, STR_ARG(d->name));
                diag_note(strcmp(guess, "Accumulate") == 0 ? "it says that each Session::SetInput adds to one of its fields until a tick takes it: remove meta = (%s) from " STR_FMT
                                                           : "it says what a late player's guessed input does with one of its fields: remove meta = (%s) from " STR_FMT, guess, STR_ARG(f.name));
                f.guess = NULL;
            }
            const tok *after = name + 1;
            if (tok_is(after, ":")) { // uint8 bFast : 1
                after += 2;
                f.type = simple(K_BOOL, type->name);
            }
            if (f.guess && strcmp(f.guess, "Accumulate") == 0 && !adds_up(f.type)) {
                diag_error_rule(guess_at, "PUE0011: Accumulate adds up int32, int64, float, double, bool, vectors and FRotator, and " STR_FMT " is " STR_FMT, STR_ARG(f.name), STR_ARG(type->name));
                diag_note("change its type, or remove meta = (Accumulate): every tick has the last one set");
                f.guess = NULL;
            }
            if (f.constant || !tok_is(after, "[")) read_value(&f, after);
            else if (property && (d->asset || d->loose)) { // Said where the match reads it, as most of an asset may be Unreal's alone
                sb whole = {0};
                sb_printf(&whole, STR_FMT STR_FMT, STR_ARG(type->name), STR_ARG(spelled(after, cpp_past(after))));
                f.type = simple(K_BAD, str_from(whole.data));
            }
            else if (property) diag_error_rule(f.at, "PUE0004: " STR_FMT " is a C array, which simulated code doesn't hold. Write TArray", STR_ARG(f.name));
            const namesakes *const outer = cpp_named(prog, d->name);
            for (int i = 0; f.constant && !f.value && i < outer->values.count; i++) // const TArray<int32> AShop::Costs = { 1, 2 };, in a .cpp
                if (str_eq(prog->values.items[outer->values.items[i]].name, f.name)) {
                    parser there = {.prog = prog, .t = prog->values.items[outer->values.items[i]].type};
                    try_type(&there);
                    read_value(&f, there.t + 3);
                }
            // A struct's members are all its value's, but an input's with no UPROPERTY, which Unreal wouldn't send
            if (f.type->kind == K_NAME) f.type = simple(K_STRING, f.type->name); // A purr's own method takes a hash, and a field holds the text
            if ((property && !machines) || f.constant || (d->kind == D_STRUCT && !str_eq_c(d->base, "FMatchInput"))) vec_push(d->fields, f);
            else vec_push(d->plain, f);
        }
        p.t = end;
        property = machines = false;
        guess = purr = smooth = NULL;
        replicated = precision = NULL;
        next = (method){0};
    }
    set_defaults(d, empty);
    const int own = d->methods.count;
    for (int i = 0; d->parent && d->kind == D_STRUCT && i < base->methods.count; i++) {
        method *const from = base->methods.items[i], *m = NEW(method);
        if (from->makes) continue;
        cpp_body(prog, from);
        *m = (method){.name = from->name, .at = from->at, .returns = from->returns, .params = from->params, .is_virtual = from->is_virtual, .is_static = from->is_static, .pure = from->pure,
            .constant = from->constant, .refers = from->refers, .from = from->from, .root = from->root ? from->root : from, .hidden = from->hidden};
        for (int k = 0; k < own; k++) m->hidden |= str_eq(d->methods.items[k]->name, from->name);
        add_method(prog, d, m);
    }
}

// Past a macro's (...), and what names an export: UCLASS(...) class MYGAME_API AHero final
static void scan_decl(program *prog, const tok **at, const decl_kind kind, const char *purr, const str within)
{
    const tok *t = *at + 1;
    if (kind == D_ENUM && (tok_is(t, "class") || tok_is(t, "struct"))) t++;
    if (t->kind == T_NAME && t[1].kind == T_NAME && !tok_is(t + 1, "final")) t++;
    if (t->kind != T_NAME) {
        *at = t;
        return;
    }
    decl *d = NEW(decl);
    d->kind = kind;
    d->name = kind == D_ENUM && within.len && tok_is(t, "Type") ? within : t->s; // namespace EWay { enum Type { Left, Right }; }, as Unreal's older ones are: EWay::Left
    d->at = t->at;
    d->purr = purr;
    d->declared = prog->names_purr;
    d->shared = prog->shares;
    t++;
    if (tok_is(t, "final")) t++;
    if (tok_is(t, ":")) {
        t++;
        while (tok_is(t, "public") || tok_is(t, "protected") || tok_is(t, "private") || tok_is(t, "virtual")) t++;
        d->base = t->s;
        for (bool names = true; t->kind != T_EOF && !tok_is(t, "{") && !tok_is(t, ";"); t++) { // public ASimulatedActor, public IDamageable
            const bool says = tok_is(t, "public") || tok_is(t, "protected") || tok_is(t, "private") || tok_is(t, "virtual");
            if (names && !says) vec_push(d->bases, t->s);
            names = tok_is(t, ",") || (names && says);
        }
    }
    d->space = prog->shares && kind == D_CLASS && str_eq_c(d->base, "UBlueprintFunctionLibrary"); // Another is a component
    if (!tok_is(t, "{")) { // Declared ahead
        *at = t;
        return;
    }
    d->body = t + 1;
    cpp_add(prog, d);
    *at = cpp_past(t);
}

// A namespace the scan went into, up to its end
typedef struct space {
    str name;
    const tok *end;
} space;

typedef VEC(space) spaces;

// The namespaces `t` is in, "Combat::Swords"
static str space_of(const spaces *in, const tok *t)
{
    sb out = {0};
    for (int i = 0; i < in->count; i++)
        if (t < in->items[i].end) sb_printf(&out, "%s" STR_FMT, out.len ? "::" : "", STR_ARG(in->items[i].name));
    return out.len ? str_from(out.data) : (str){0};
}

// Past the function whose line starts at `t`: static float Falloff(float Distance) { ... }, or ;. NULL where none does.
// `member`: whether it's a class's, AHero::Move, or a namespace's written so
static const tok *past_function(const tok *t, str *name, bool *member)
{
    static const char *const others[] = {"class", "struct", "enum", "union", "namespace", "using", "typedef", "template", "extern", "return", "else", "if", "for", "while"};
    for (size_t i = 0; i < sizeof others / sizeof *others; i++)
        if (tok_is(t, others[i])) return NULL;
    const tok *q = t;
    int names = 0;
    for (; !tok_is(q, "("); q++) {
        if (tok_is(q, "operator")) {
            *name = operator_name(&q);
            names++;
            break;
        }
        if (q->kind == T_NAME) {
            names++;
            *name = q->s;
        }
        else if (tok_is(q, "[")) q = cpp_past(q) - 1;
        else if (tok_is(q, "<")) {
            for (int depth = 0; q->kind != T_EOF && !tok_is(q, ";") && !tok_is(q, "{"); q++) {
                depth += tok_is(q, "<") - tok_is(q, ">") - 2 * tok_is(q, ">>");
                if (depth <= 0) break;
            }
        } else if (!tok_is(q, "::") && !tok_is(q, "*") && !tok_is(q, "&")) return NULL;
    }
    if (names < 2 || !tok_is(q, "(")) return NULL;
    if (q[1].kind == T_NUMBER || q[1].kind == T_STRING || tok_is(q + 1, "TEXT") || tok_is(q + 1, "-")) return NULL; // const FVector Up(0, 0, 1);
    const tok *first = q + 1; // ...or const FVector Up(FMath::Sqrt(2), 0, 0);, where a parameter's type has its name after it
    while (first->kind == T_NAME && tok_is(first + 1, "::") && first[2].kind == T_NAME) first += 2;
    const bool scoped = first > q + 1;
    if (first->kind == T_NAME) {
        static const char *const values[] = {"(", "{", ".", "[", "+", "-", "/"};
        for (size_t i = 0; i < sizeof values / sizeof *values; i++)
            if (tok_is(first + 1, values[i])) return NULL;
        if (scoped && (tok_is(first + 1, ",") || tok_is(first + 1, ")"))) return NULL;
    }
    *member = false;
    for (const tok *n = q - 1; n > t; n--) // void AHero::Move(
        if (tok_is(n, "::") && (tok_is(n + 1, "operator") || n + 2 == q)) *member = true;
    const tok *gives, *after = past_ending(cpp_past(q), &gives);
    return tok_is(after, "{") ? cpp_past(after) : tok_is(after, ";") ? after + 1 : NULL;
}

// A line of no function's that says a value has a name
typedef struct global {
    const tok *type, *name;
    str owner; // const int32 AShop::Most = 3;, none for any other
    bool constant;
} global;

// `static const TArray<int32> Costs = { 1, 2 };`, at `t`: past it. NULL where that's something else
static const tok *past_global(const tok *t, global *out)
{
    static const char *const others[] = {"class", "struct", "enum", "union", "namespace", "using", "typedef", "template", "extern", "return", "else", "if", "for", "while", "goto", "case"};
    *out = (global){0};
    for (const tok *past; tok_is(t, "const") || (past = past_word(t)); t = tok_is(t, "const") ? t + 1 : past) out->constant |= tok_is(t, "const") || tok_is(t, "constexpr");
    for (size_t i = 0; i < sizeof others / sizeof *others; i++)
        if (tok_is(t, others[i])) return NULL;
    out->type = t;
    int names = 0;
    for (;; t++) {
        if (tok_is(t, "const")) out->constant = true;
        else if (t->kind == T_NAME) {
            names += !names || !tok_is(t - 1, "::");
            out->name = t;
        } else if (tok_is(t, "<")) {
            for (int depth = 0; t->kind != T_EOF && !tok_is(t, ";") && !tok_is(t, "{"); t++) {
                depth += tok_is(t, "<") - tok_is(t, ">");
                if (depth <= 0) break;
            }
            if (!tok_is(t, ">")) return NULL;
        } else if (!tok_is(t, "::") && !tok_is(t, "*")) break;
    }
    if (names < 2 || out->name != t - 1) return NULL;
    if (tok_is(out->name - 1, "::")) out->owner = out->name[-2].s;
    if (tok_is(t, "[")) t = cpp_past(t);
    if (!tok_is(t, "=") && !tok_is(t, "{") && !tok_is(t, "(") && !tok_is(t, ";")) return NULL;
    while (t->kind != T_EOF && !tok_is(t, ";")) t = tok_is(t, "{") || tok_is(t, "(") || tok_is(t, "[") ? cpp_past(t) : t + 1;
    return t->kind == T_EOF ? NULL : t + 1;
}

static void add_global(program *prog, const global *g, const str within)
{
    decl *d = NEW(decl);
    *d = (decl){.kind = D_CONST, .name = g->name->s, .within = within, .at = g->name->at, .body = g->type, .global = !g->constant};
    cpp_add(prog, d);
    add_next_names(prog, d, g->name);
}

void cpp_scan(program *prog, const tok *toks)
{
    spaces in = {0};
    const char *purr = NULL; // What the USTRUCT(...) or the UENUM(...) before a type says it is
    const tok *start = toks; // Where the line starts
    for (const tok *t = toks; t->kind != T_EOF;) {
        if (t == toks || tok_is(t - 1, ";") || tok_is(t - 1, "}") || tok_is(t - 1, "{") || tok_is(t - 1, ")")) {
            start = t;
            bool member = false;
            str name = {0};
            const tok *past = prog->names_purr || prog->shares ? NULL : past_function(t, &name, &member);
            if (past && !member) {
                const str within = space_of(&in, t);
                decl *d = free_functions(prog, within);
                vec_push(d->heads, ((head){.at = t, .name = name}));
                t = past;
                continue;
            }
            global g;
            past = past || prog->names_purr || prog->shares ? NULL : past_global(t, &g);
            if (past) {
                if (g.owner.len) {
                    vec_push(add_name(prog, g.owner)->values, prog->values.count);
                    vec_push(prog->values, ((outside){.owner = g.owner, .name = g.name->s, .type = g.type}));
                } else add_global(prog, &g, space_of(&in, t));
                t = past;
                continue;
            }
        }
        if (prog->names_purr && (tok_is(t, "USTRUCT") || tok_is(t, "UENUM") || tok_is(t, "UCLASS")) && tok_is(t + 1, "(")) {
            purr = purr_named(t + 1);
            t = cpp_past(t + 1);
        } else if (prog->shares && tok_is(t, "namespace") && t[1].kind == T_NAME) { // namespace Combat::Rules {, which is Combat.Rules
            const tok *open = t + 2;
            sb whole = {0};
            sb_putn(&whole, t[1].s.ptr, (size_t)t[1].s.len);
            for (; tok_is(open, "::") && open[1].kind == T_NAME; open += 2) sb_printf(&whole, "." STR_FMT, STR_ARG(open[1].s));
            decl *d = NEW(decl);
            *d = (decl){.kind = D_CLASS, .name = spelled(t + 1, open), .at = t[1].at, .body = open + 1, .purr = whole.data, .declared = true, .shared = true, .space = true};
            cpp_add(prog, d);
            t = cpp_past(open);
        } else if (tok_is(t, "namespace")) { // Its names are read as any other's
            const tok *named = t + 1;
            while (t->kind != T_EOF && !tok_is(t, "{") && !tok_is(t, ";")) t++;
            for (; tok_is(t, "{") && named < t; named++) // namespace Combat::Swords {
                if (named->kind == T_NAME) vec_push(in, ((space){named->s, cpp_past(t)}));
            t++;
        } else if (tok_is(t, "template")) {
            const tok *n = t;
            while (n->kind != T_EOF && !tok_is(n, "(") && !tok_is(n, "{") && !tok_is(n, ";")) n++;
            if (tok_is(n, "(") && n[-1].kind == T_NAME) vec_push(prog->templates, n[-1].s);
            while (t->kind != T_EOF && !tok_is(t, "{") && !tok_is(t, ";")) t++;
            t = tok_is(t, "{") ? cpp_past(t) : t + 1;
        } else if (tok_is(t, "class") || tok_is(t, "struct") || tok_is(t, "enum")) {
            const bool inside = in.count && t < in.items[in.count - 1].end;
            scan_decl(prog, &t, tok_is(t, "class") ? D_CLASS : tok_is(t, "struct") ? D_STRUCT : D_ENUM, purr, inside ? in.items[in.count - 1].name : (str){0});
            purr = NULL;
        } else if (tok_is(t, "constexpr") || tok_is(t, "const")) {
            // constexpr float TopSpeed = 30.0f;
            const tok *q = t;
            while (tok_is(q, "constexpr") || tok_is(q, "const") || tok_is(q, "static") || tok_is(q, "inline")) q++;
            const bool named = tok_is(q, "FName") && tok_is(q + 2, "(") && (q[3].kind == T_STRING || tok_is(q + 3, "TEXT")); // const FName Speed(TEXT("Speed"));
            if (q->kind != T_NAME || q[1].kind != T_NAME || (!tok_is(q + 2, "=") && !tok_is(q + 2, "{") && !named)
                || (t != toks && (tok_is(t - 1, "(") || tok_is(t - 1, ",")))) {
                t++; // What a function returns or takes
                continue;
            }
            {
                decl *d = NEW(decl);
                d->kind = D_CONST;
                d->name = q[1].s;
                d->within = space_of(&in, t);
                d->at = q[1].at;
                d->body = q;
                cpp_add(prog, d);
                add_next_names(prog, d, q + 1);
            }
            while (t->kind != T_EOF && !tok_is(t, ";") && !tok_is(t, "{")) t++;
            if (tok_is(t, "{")) t = cpp_past(t);
        } else if (t->kind == T_NAME && tok_is(t + 1, "::") && t[2].kind == T_NAME && (tok_is(t + 3, "(") || tok_is(t + 2, "operator"))) {
            const tok *open = t + 2; // The '(' of its parameters
            const str name = tok_is(open, "operator") ? operator_name(&open) : open++->s;
            const tok *gives, *after = past_ending(cpp_past(open), &gives);
            const tok *const sets = tok_is(after, ":") ? after + 1 : NULL;
            if (sets) after = past_sets(sets);
            if (tok_is(after, "{")) {
                method *m = NEW(method);
                decl *owner = NEW(decl); // Its name alone: which class it is, the lowering finds
                owner->name = t->s;
                m->owner = owner;
                m->name = name;
                m->at = t[2].at;
                m->from = after;
                m->sets = sets;
                m->head = start;
                m->open = open;
                vec_push(prog->bodies, m);
                vec_push(add_name(prog, owner->name)->bodies, m);
                // Its parameters' names, which a header may leave out or name otherwise
                int within = 0; // TMap<FString, int32>'s own comma is none between parameters
                for (const tok *q = open + 1; q < after; within += tok_is(q, "<") - tok_is(q, ">"), q++)
                    if (!within && q->kind == T_NAME && (tok_is(q + 1, ",") || tok_is(q + 1, ")") || tok_is(q + 1, "="))) {
                        const param one = {.name = q->s, .at = q->at};
                        vec_push(m->params, one);
                    }
                after = cpp_past(after);
            }
            t = after;
        } else if (tok_is(t, "SHOULD_PREDICT") && tok_is(t + 1, "(")) { // On a function of no class, or on a method's body in a .cpp
            diag_error_rule(t->at, "PUE0003: SHOULD_PREDICT goes on a method in its class");
            diag_note("write it in the header, in an ASimulatedActor or a USimulatedComponent: SHOULD_PREDICT() bool ChasesMe(FPlayerID Player) const;");
            t = cpp_past(t + 1);
        } else if (tok_is(t, "{")) t = cpp_past(t);
        else t++;
    }
}
