// A game's components by what its files say (declared.h).

#include "declared.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "graph.h"
#include "lexer.h"
#include "purr/sha256.h"
#include "version.h"

typedef VEC(str) words;

// A type or constant of a file: what a component's fields can be made of
typedef struct declaration {
    str name;
    const char *ns; // Its namespace, "" for none
    const words *usings; // Its file's
    const token *from; // Its first token, an attribute's or its first word
    const token *body; // After the '{' of a type with fields; NULL for what counts whole: an enum, a constant, an alias
    const token *end; // Past its last
    bool component;
    bool taken;
} declaration;

typedef VEC(declaration) declarations;
typedef VEC(uint8_t *) digests;

static bool is(const token *t, const char *word)
{
    return t->kind == T_IDENT && !t->escaped && str_eq_c(t->text, word);
}

static bool one_of(const token *t, const char *const *list)
{
    for (int i = 0; list[i]; i++) {
        if (is(t, list[i])) return true;
    }
    return false;
}

static bool opens(const token *t)
{
    return t->kind == T_LBRACE || t->kind == T_LPAREN || t->kind == T_LBRACKET;
}

static bool closes(const token *t)
{
    return t->kind == T_RBRACE || t->kind == T_RPAREN || t->kind == T_RBRACKET;
}

// Past the declaration or the member that starts at `t`: its ';', or its body's '}'
static const token *past(const token *t)
{
    int depth = 0;
    bool value = false; // `= ...;` and `=> ...;` go to their ';', whatever braces are in them
    for (; t->kind != T_EOF; t++) {
        if (opens(t)) depth++;
        else if (closes(t)) {
            if (!depth) return t; // The '}' of what it's in
            if (!--depth && t->kind == T_RBRACE && !value) return t[1].kind == T_SEMI ? t + 2 : t + 1;
        } else if (!depth && t->kind == T_SEMI) return t + 1;
        else if (!depth && (t->kind == T_ASSIGN || t->kind == T_ARROW)) value = true;
    }
    return t;
}

// Past the attributes at `t`
static const token *past_attributes(const token *t)
{
    while (t->kind == T_LBRACKET) {
        int depth = 0;
        do {
            if (opens(t)) depth++;
            else if (closes(t)) depth--;
            t++;
        } while (depth && t->kind != T_EOF);
    }
    return t;
}

// The first '(', '=', ';' or '{' from `t`, outside what is in brackets: what a declaration or a member is told by
static const token *sign(const token *t)
{
    int depth = 0;
    for (; t->kind != T_EOF; t++) {
        if (t->kind == T_LBRACKET) depth++;
        else if (t->kind == T_RBRACKET) depth--;
        else if (!depth && (t->kind == T_LPAREN || t->kind == T_ASSIGN || t->kind == T_SEMI || t->kind == T_LBRACE)) return t;
    }
    return t;
}

static const char *inside(const char *ns, const token **at)
{
    sb name = {0};
    sb_printf(&name, "%s%s", ns, ns[0] ? "." : "");
    for (; (*at)->kind == T_IDENT || (*at)->kind == T_DOT; ++*at) sb_printf(&name, STR_FMT, STR_ARG((*at)->text));
    return name.data;
}

// What `t` declares, into `out` where it's something a component's fields can be made of. Past it.
static const token *read_declaration(const token *t, const char *ns, const words *usings, const bool dev, declarations *out)
{
    static const char *const before[] = {"local", "dev", "flags", "async", "worker", "build", "cached", "virtual", "override",
                                         "tweak", "extern", NULL};
    static const char *const with_fields[] = {"struct", "event", "input", "data", NULL};
    static const char *const no_type[] = {"prefab", "scene", "view", "predict", "asset", "command", "settings", NULL};
    declaration d = {.ns = ns, .usings = usings, .from = t};
    const token *const end = past(past_attributes(t));
    t = past_attributes(t);
    bool left_out = false;
    while (one_of(t, before) && (t[1].kind == T_IDENT || t[1].kind == T_COMPONENT || t[1].kind == T_SINGLETON)) {
        left_out = left_out || (!dev && is(t, "dev"));
        t++;
    }
    d.end = end;
    if (left_out || t->kind == T_SYSTEM || (one_of(t, no_type) && t[1].kind != T_ASSIGN)) return end;
    if (t->kind == T_COMPONENT || t->kind == T_SINGLETON || (one_of(t, with_fields) && t[1].kind == T_IDENT)) {
        // `data ItemData Sword { ... }` is a row of one
        if (is(t, "data") && (t[2].kind == T_IDENT || t[2].kind == T_DOT)) return end;
        const token *open = sign(t);
        if (open->kind != T_LBRACE) return end; // event(...) and what doesn't parse
        d.component = t->kind == T_COMPONENT;
        d.name = t[1].text;
        d.body = open + 1;
    } else if (is(t, "enum") && t[1].kind == T_IDENT) {
        d.name = t[1].text;
    } else {
        const token *at = sign(t);
        if ((at->kind != T_ASSIGN && at->kind != T_SEMI) || at == t || at[-1].kind != T_IDENT) return end; // A function
        d.name = at[-1].text; // A constant's, or an alias's
    }
    vec_push(*out, d);
    return end;
}

// The declarations from `t` to the '}' of the block they're in, or to the file's end. Past them.
static const token *read_scope(const token *t, const char *ns, words *usings, const bool dev,
                               declarations *out)
{
    while (t->kind != T_EOF && t->kind != T_RBRACE) {
        if (is(t, "namespace") && t[1].kind == T_IDENT) {
            t++;
            const char *name = inside(ns, &t);
            if (t->kind == T_LBRACE) {
                t = read_scope(t + 1, name, usings, dev, out);
                if (t->kind == T_RBRACE) t++;
            } else {
                ns = name;
                if (t->kind == T_SEMI) t++;
            }
        } else if (is(t, "using") && t[1].kind == T_IDENT && sign(t)->kind == T_SEMI) {
            t++;
            const char *name = inside("", &t);
            vec_push(*usings, str_from(name));
            if (t->kind == T_SEMI) t++;
        } else {
            const token *next = read_declaration(t, ns, usings, dev, out);
            t = next > t ? next : t + 1; // (A stray bracket)
        }
    }
    return t;
}

static void read_input(const compile_input *in, const bool dev, declarations *out)
{
    const bool graph = graph_is_path(in->path);
    const size_t length = strlen(in->path);
    if (!graph && (length < 5 || strcmp(in->path + length - 5, ".purr") != 0)) return; // Prefabs, and content's rows
    source *src = NEW(source);
    src->path = in->path;
    src->package = in->package;
    src->text = in->text ? in->text : graph_read_file(in->path, &src->len);
    if (!src->text) return; // The compile says so
    if (in->text) src->len = strlen(in->text);
    diag_add_source(src);
    if (graph && !graph_lower(src)) return;
    words *usings = NEW(words);
    const token *t = lex_all(src);
    while (t->kind != T_EOF) {
        t = read_scope(t, "", usings, dev, out);
        if (t->kind == T_RBRACE) t++;
    }
}

// Everything called `name` that a field's type or its length could be: which of two the checker takes is for it to say
static void take(declarations *all, const str name)
{
    for (int i = 0; i < all->count; i++) {
        declaration *d = &all->items[i];
        if (!d->component && str_eq(d->name, name)) d->taken = true;
    }
}

static void add_token(purr_sha256 *h, const token *t, declarations *all)
{
    const uint8_t kind = (uint8_t)t->kind;
    purr_sha256_add(h, &kind, 1);
    purr_sha256_add(h, t->text.ptr, (size_t)t->text.len);
    purr_sha256_add(h, "", 1);
    if (t->kind == T_IDENT) take(all, t->text);
}

// What `d` says of how its values are laid out and saved: its fields, less their defaults, and none of its code
static void add_declaration(purr_sha256 *h, const declaration *d, declarations *all)
{
    purr_sha256_add(h, d->ns, strlen(d->ns) + 1);
    for (int i = 0; i < d->usings->count; i++) {
        purr_sha256_add(h, d->usings->items[i].ptr, (size_t)d->usings->items[i].len);
        purr_sha256_add(h, "", 1);
    }
    for (const token *t = d->from; t < (d->body ? d->body : d->end); t++) add_token(h, t, all);
    for (const token *t = d->body; t && t < d->end && t->kind != T_RBRACE;) {
        const token *next = past(past_attributes(t));
        const token *first = past_attributes(t), *at = sign(first);
        const bool code = at->kind == T_LBRACE || (at->kind == T_LPAREN && at != first);
        for (; !code && t < next && t != at; t++) add_token(h, t, all);
        t = next > t ? next : t + 1;
    }
}

static const char *whole_name(const declaration *d)
{
    sb name = {0};
    sb_printf(&name, "%s%s" STR_FMT, d->ns, d->ns[0] ? "." : "", STR_ARG(d->name));
    return name.data;
}

static int digest_order(const void *a, const void *b)
{
    return memcmp(*(uint8_t *const *)a, *(uint8_t *const *)b, 32);
}

static int name_order(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static void unheard(void *user, const diag_severity severity, const loc at, const char *message)
{
    (void)user;
    (void)severity;
    (void)at;
    (void)message;
}

void declared_read(const compile_input *inputs, const int count, const int purr, const codegen_options *opts, const bool every,
                   declared_components *out)
{
    *out = (declared_components){0};
    declarations all = {0};
    VEC(const char *) names = {0}, given = {0};
    diag_reset();
    diag_set_sink(unheard, NULL); // The compile says what's wrong with the game
    compile_symbols(inputs, count, opts);
    for (int i = 0; i < purr; i++) {
        const compile_input *in = &inputs[i];
        declarations theirs = {0};
        if (!in->builtin_package || every) read_input(in, opts->dev, &theirs);
        for (int k = 0; k < theirs.count; k++) {
            const declaration *d = &theirs.items[k];
            if (d->component) vec_push(names, whole_name(d));
            if (!in->builtin_package) vec_push(all, *d);
        }
        if (in->builtin_package && (!given.count || strcmp(given.items[given.count - 1], in->package) != 0)) vec_push(given, in->package);
    }
    const int own = all.count;
    bool any = false;
    for (int i = 0; i < own; i++) any = any || all.items[i].component;
    for (int i = purr; any && i < count; i++) read_input(&inputs[i], opts->dev, &all);
    for (int i = 0; i < own; i++) all.items[i].taken = all.items[i].component;
    // The components, then what their fields name, then what that names. In no order of files or places: a file moved
    // is the same game, and every machine and checkout has to find the same
    digests made = {0};
    bool *done = arena_alloc((size_t)(all.count ? all.count : 1));
    for (bool more = true; more;) {
        more = false;
        for (int i = 0; i < all.count; i++) {
            if (!all.items[i].taken || done[i]) continue;
            done[i] = more = true;
            purr_sha256 h;
            purr_sha256_init(&h);
            add_declaration(&h, &all.items[i], &all);
            uint8_t *digest = arena_alloc(32);
            purr_sha256_end(&h, digest);
            vec_push(made, digest);
        }
    }
    if (made.count) qsort(made.items, (size_t)made.count, sizeof *made.items, digest_order);
    if (given.count) qsort(given.items, (size_t)given.count, sizeof *given.items, name_order);
    purr_sha256 h;
    purr_sha256_init(&h);
    purr_sha256_add(&h, purr_version_text(), strlen(purr_version_text()) + 1);
    for (int i = 0; i < given.count; i++) purr_sha256_add(&h, given.items[i], strlen(given.items[i]) + 1);
    for (int i = 0; i < made.count; i++) purr_sha256_add(&h, made.items[i], 32);
    uint8_t digest[32];
    purr_sha256_end(&h, digest);
    for (int i = 0; i < 8; i++) snprintf(out->of + 2 * i, 3, "%02x", digest[i]);
    out->names = names.items;
    out->count = names.count;
    diag_set_sink(NULL, NULL);
    diag_reset();
    lex_symbols_reset(); // They're of `inputs`, which are the caller's
}
