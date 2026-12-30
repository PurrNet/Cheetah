// Names of the project's own for types: using FSlots = TArray<int32>; and typedef TArray<int32> FSlots;. What each stands
// for is written where the name is, before anything reads the C++. And a type a .cpp file has for itself, struct FSwing
// { ... };, where another file has one of that name: no other file sees it, so it gets a name of its own there, FSwing__2

#include "cpp.h"

#include <string.h>

// One of them. A function's own ends with its braces, a class's is for it, what derives from it and as AShop::FSlots
typedef struct stand_in {
    str name, owner; // `owner`: the class or the namespace it's in
    bool space;      // ...a namespace
    int file, open;  // `open`: the braces around it in a function, 0 for one of no function
    const tok *from, *to;
} stand_in;

typedef struct based {
    str name, base;
} based;

typedef VEC(tok) toks;
typedef VEC(stand_in) stand_ins;

// What the braces around a line are of
typedef struct around {
    str of; // The class or the namespace, or whose method it is: void AShop::Work() {
    bool space, function;
} around;

// A type of the project's, in no class and no function
typedef struct own_type {
    str name, space; // `space`: the namespace it's in, if that has a name
    loc at;
} own_type;

typedef struct names {
    stand_ins all;
    VEC(own_type) types;
    VEC(based) bases;
} names;

static const tok *line_end(const tok *t)
{
    while (t->kind != T_EOF && !tok_is(t, ";")) t = tok_is(t, "{") || tok_is(t, "(") || tok_is(t, "[") ? cpp_past(t) : t + 1;
    return t;
}

// The one the line at `t` makes. False where it makes none: using namespace Tuning;, or one of a function's type
static bool stands_in(const tok *t, stand_in *out)
{
    const tok *const end = line_end(t);
    *out = (stand_in){.file = t->at.file};
    if (tok_is(t, "using") && t[1].kind == T_NAME && tok_is(t + 2, "=")) {
        out->name = t[1].s;
        out->from = t + 3;
        if (tok_is(out->from, "typename")) out->from++;
        out->to = end;
    } else if (tok_is(t, "typedef") && end - t > 2 && end[-1].kind == T_NAME) {
        out->name = end[-1].s;
        out->from = t + 1;
        out->to = end - 1;
    }
    if (!out->from || out->from >= out->to) return false;
    for (const tok *q = out->from; q < out->to; q++)
        if (tok_is(q, "(") || tok_is(q, "[") || tok_is(q, "{")) return false;
    return out->to - out->from > 1 || !str_eq(out->from->s, out->name);
}

// What the braces at `t` are of, whose line starts at `start`
static around opened(names *n, const tok *start, const tok *t, const around *in)
{
    around a = {.of = in ? in->of : (str){0}, .function = in && in->function};
    if (a.function) return a;
    for (const tok *q = start; q < t; q = tok_is(q, "(") || tok_is(q, "[") ? cpp_past(q) : q + 1) {
        if (tok_is(q, "=")) break;
        if (tok_is(q, "enum")) return a;
        if (tok_is(q, "namespace")) return (around){.of = t > q + 1 ? t[-1].s : (str){0}, .space = true};
        if (!tok_is(q, "class") && !tok_is(q, "struct")) continue;
        q++;
        if (q->kind == T_NAME && q[1].kind == T_NAME && !tok_is(q + 1, "final")) q++; // class PURR_API AShop
        a.of = q->s;
        while (q < t && !tok_is(q, ":")) q++;
        while (q < t && (tok_is(q, ":") || tok_is(q, "public") || tok_is(q, "protected") || tok_is(q, "private") || tok_is(q, "virtual"))) q++;
        if (q < t && q->kind == T_NAME) vec_push(n->bases, ((based){a.of, q->s}));
        return a;
    }
    a.function = true;
    for (const tok *q = start; q < t && !tok_is(q, "("); q++)
        if (q->kind == T_NAME && tok_is(q + 1, "::")) a.of = q->s;
    return a;
}

// The name of the type whose braces open at `t`: struct FSwing {, enum class ESwing : uint8 {. NULL where they're no type's
static const tok *type_opened(const tok *start, const tok *t)
{
    const tok *q = start;
    while (q < t && !tok_is(q, "class") && !tok_is(q, "struct") && !tok_is(q, "enum")) {
        if (tok_is(q, "=")) return NULL;
        q = tok_is(q, "(") || tok_is(q, "[") ? cpp_past(q) : q + 1;
    }
    if (q >= t) return NULL;
    q++;
    if (tok_is(q, "class") || tok_is(q, "struct")) q++;
    if (q->kind == T_NAME && q[1].kind == T_NAME && !tok_is(q + 1, "final")) q++; // struct PURR_API FSwing
    return q < t && q->kind == T_NAME && (q + 1 == t || tok_is(q + 1, ":") || tok_is(q + 1, "final")) ? q : NULL;
}

static bool of_class(const names *n, str name, const str owner)
{
    for (int deep = 0; name.len && deep < 32; deep++) {
        if (str_eq(name, owner)) return true;
        str base = {0};
        for (int i = 0; i < n->bases.count; i++)
            if (str_eq(n->bases.items[i].name, name)) base = n->bases.items[i].base;
        name = base;
    }
    return false;
}

// What the name at `t` stands for there, NULL for none. `locals`: those of the function around it
static const stand_in *stands_for(const names *n, const stand_ins *locals, const tok *start, const tok *t, const around *in)
{
    if (t->kind != T_NAME) return NULL;
    if (t > start && (tok_is(t - 1, ".") || tok_is(t - 1, "->"))) return NULL;
    const bool asked = t > start + 1 && tok_is(t - 1, "::") && t[-2].kind == T_NAME; // AShop::FSlots
    for (int i = locals->count; !asked && i-- > 0;)
        if (str_eq(locals->items[i].name, t->s)) return &locals->items[i];
    const stand_in *found = NULL;
    for (int i = 0; i < n->all.count; i++) {
        const stand_in *one = &n->all.items[i];
        if (!str_eq(one->name, t->s)) continue;
        if (asked && one->owner.len && of_class(n, t[-2].s, one->owner)) return one;
        if (asked || (one->owner.len && !one->space && (!in || !of_class(n, in->of, one->owner)))) continue;
        if (!found || one->file == t->at.file) found = one;
    }
    return found;
}

static bool names_a_value(const tok *t) // int32 K = 3;, where K is a type elsewhere
{
    static const char *const before[] = {"const", "return", "new", "static", "constexpr", "inline", "public", "protected", "private", "virtual", "else", "case", "typename", "mutable", "co_return", "friend",
        "volatile", "explicit", "override"};
    if (t->kind != T_NAME) return false;
    for (size_t i = 0; i < sizeof before / sizeof *before; i++)
        if (tok_is(t, before[i])) return false;
    return !(t->s.len > 4 && memcmp(t->s.ptr + t->s.len - 4, "_API", 4) == 0);
}

static void put_named(const names *n, const stand_ins *locals, const tok *start, const tok *t, const around *in, toks *out, const int deep)
{
    const stand_in *is = deep < 8 && !(t > start && names_a_value(t - 1)) ? stands_for(n, locals, start, t, in) : NULL;
    if (!is) {
        vec_push(*out, *t);
        return;
    }
    if (t > start + 1 && tok_is(t - 1, "::") && t[-2].kind == T_NAME) { // AShop::FSlots, Tuning::Combat::FSlots
        while (out->count > 1 && tok_is(&out->items[out->count - 1], "::") && out->items[out->count - 2].kind == T_NAME) out->count -= 2;
    }
    const around there = {.of = is->owner.len ? is->owner : in ? in->of : (str){0}};
    for (const tok *q = is->from; q < is->to; q++) {
        const int from = out->count;
        put_named(n, locals, is->from, q, &there, out, deep + 1);
        for (int i = from; i < out->count; i++) { // An error of it is where the code has the name
            out->items[i].at = t->at;
            out->items[i].stood = true;
        }
    }
}

// Walks a file. With `out`, writes it with each name as what it stands for; with none, finds those of no function
static void walk(names *n, const tok *t, toks *out)
{
    VEC(around) in = {0};
    stand_ins locals = {0};
    const tok *start = t;
    for (; t->kind != T_EOF; t++) {
        const around *now = in.count ? &in.items[in.count - 1] : NULL;
        if (tok_is(t, "template") && tok_is(t + 1, "<")) { // Its own names are types of the caller's
            for (int depth = 0; t->kind != T_EOF; t++) {
                if (out) vec_push(*out, *t);
                depth += tok_is(t, "<") - tok_is(t, ">");
                if (tok_is(t, ">") && depth <= 0) break;
            }
            if (tok_is(t + 1, "using")) {
                const tok *const end = line_end(t);
                while (t < end) {
                    t++;
                    if (out) vec_push(*out, *t);
                }
                start = t + 1;
            }
            continue;
        }
        stand_in one;
        if ((tok_is(t, "using") || tok_is(t, "typedef")) && stands_in(t, &one)) {
            const bool own = now && now->function;
            one.open = own ? in.count : 0;
            one.owner = own || !now ? (str){0} : now->of;
            one.space = !own && now && now->space;
            if (own) vec_push(locals, one);
            else if (!out) vec_push(n->all, one);
            t = line_end(t);
            if (t->kind == T_EOF) break;
            start = t + 1;
            continue;
        }
        if (tok_is(t, "{")) {
            const tok *const type = !out && (!now || now->space) ? type_opened(start, t) : NULL;
            if (type) vec_push(n->types, ((own_type){type->s, now ? now->of : (str){0}, type->at}));
            vec_push(in, opened(n, start, t, now));
        }
        if (tok_is(t, "}") && in.count) {
            in.count--;
            while (locals.count && locals.items[locals.count - 1].open > in.count) locals.count--;
        }
        if (out) put_named(n, &locals, start, t, in.count ? &in.items[in.count - 1] : NULL, out, 0);
        if (tok_is(t, "{") || tok_is(t, "}") || tok_is(t, ";")) start = t + 1;
    }
    if (out) vec_push(*out, *t);
}

// Each type a .cpp file has for itself whose name is another file's too, named apart all over that file
static void name_apart(const names *n, tok **files, const int count)
{
    for (int i = 0; i < n->types.count; i++) {
        const own_type *const one = &n->types.items[i];
        if (cpp_in_header(one->at)) continue;
        int others = 0;
        for (int k = 0; k < n->types.count; k++) {
            const own_type *const other = &n->types.items[k];
            if (str_eq(other->name, one->name) && other->at.file != one->at.file && (k < i || cpp_in_header(other->at))) others++;
        }
        if (!others) continue;
        sb apart = {0};
        sb_printf(&apart, STR_FMT "__%d", STR_ARG(one->name), others + 1);
        for (int f = 0; f < count; f++) {
            if (files[f]->at.file != one->at.file) continue;
            for (tok *t = files[f]; t->kind != T_EOF; t++) {
                if (t->kind != T_NAME || !str_eq(t->s, one->name)) continue;
                if (t > files[f] && (tok_is(t - 1, ".") || tok_is(t - 1, "->"))) continue;
                if (t > files[f] && tok_is(t - 1, "::") && (t - files[f] < 2 || t[-2].kind != T_NAME || !str_eq(t[-2].s, one->space))) continue;
                t->s = str_from(apart.data);
            }
        }
    }
}

void cpp_name(tok **files, const int count)
{
    names n = {0};
    for (int i = 0; i < count; i++) walk(&n, files[i], NULL);
    name_apart(&n, files, count);
    bool any = false;
    for (int i = 0; i < count; i++)
        for (const tok *t = files[i]; t->kind != T_EOF; t++) any |= tok_is(t, "using") || tok_is(t, "typedef");
    if (!any) return;
    n.bases.count = 0;
    for (int i = 0; i < count; i++) {
        toks out = {0};
        walk(&n, files[i], &out);
        files[i] = out.items;
    }
}
