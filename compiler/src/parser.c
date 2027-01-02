#include <math.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/math.h"

#include "ast.h"
#include "host_words.h"
#include "types.h"

// Recursive descent. For the compiler, stops at the first syntax error: later
// errors after a bad parse are usually noise. For editors (`recover`), skips the
// broken statement, field or declaration and carries on, so a half-typed file
// still gives most of its structure.

typedef struct parser {
    token *toks;
    token *kept_toks; // Arena copy for generic declarations parsed again by the checker.
    int pos;
    jmp_buf fail; // Where a syntax error goes: the innermost place that can recover.
    bool recover;
    bool compact_prefabs;
    // File level. In the struct rather than locals: they change between setjmp and longjmp.
    program *prog;
    unit *unit; // The file's, or that of the namespace block being read
    VEC(attribute) pending; // Attributes waiting for the next declaration
    VEC(attribute) field_pending; // Attributes waiting for the next field
    bool seen_decl;
    // Parsing a declaration written after `override`: its name is the one it
    // replaces, which can be qualified, `Combat.Move` or `Combat.Stats.Hurt`
    bool overriding;
    // A '>>' (or '>>=') of which a type's '>' was read (close_angle): what's
    // left of it is the next token, before the one at `pos`
    token rest;
    bool has_rest;
    int deep; // How deep in others what's being read is (deeper)
} parser;

// The word of the switch a machine's states are told apart by (state_forms.inc): its text's address says a repeated
// case is a state's
static const char states_switch[] = "switch";

static bool at_type_argument(const parser *p);
static bool type_then_dot(const parser *p);
static bool type_then(const parser *p, tok_kind then);
static bool generic_literal_ahead(const parser *p);
static void parse_type_args(parser *p, struct expr *e);

static token *peek_at(const parser *p, int offset)
{
    if (p->has_rest) {
        if (offset == 0) return (token *)&p->rest;
        offset--;
    }
    token *t = &p->toks[p->pos];
    for (int i = 0; i < offset && t->kind != T_EOF; i++) t++;
    return t;
}

static token *peek(const parser *p)
{
    return peek_at(p, 0);
}

static bool at(const parser *p, const tok_kind kind)
{
    return peek(p)->kind == kind;
}

// Whether `t` is the word `text`: one written @text is a name, whatever the grammar reads that word as
static bool word_is(const token *t, const char *text)
{
    return !t->escaped && str_eq_c(t->text, text);
}

static token *advance(parser *p)
{
    if (p->has_rest) {
        p->has_rest = false;
        return &p->rest;
    }
    token *t = &p->toks[p->pos];
    if (t->kind != T_EOF) p->pos++;
    return t;
}

static bool accept(parser *p, const tok_kind kind)
{
    if (!at(p, kind)) return false;
    advance(p);
    return true;
}

static _Noreturn void fail_at(parser *p, const token *t, const char *what)
{
    if (t->kind == T_EOF) {
        diag_error_purr(t->at, "expected %s, found end of file", what);
    } else {
        diag_error_purr(t->at, "expected %s, found '" STR_FMT "'", what, STR_ARG(t->text));
    }
    longjmp(p->fail, 1);
}

static token *expect(parser *p, const tok_kind kind, const char *what)
{
    if (!at(p, kind)) fail_at(p, peek(p), what);
    return advance(p);
}

// The '>' that closes a type's <>, and where it is. Two that close one inside
// another, as in List<Grid2<Color>>, lex as one '>>' token (and with '=' after
// them as '>>='): the first '>' is read here, and what's left of the token is
// read next, as C#'s parser reads it.
static loc close_angle(parser *p, const char *what)
{
    const token *t = peek(p);
    const tok_kind left = t->kind == T_SHR ? T_GT : t->kind == T_SHR_ASSIGN ? T_GE : t->kind == T_GE ? T_ASSIGN : T_EOF;
    if (left == T_EOF) return expect(p, T_GT, what)->at;
    const token whole = *advance(p);
    p->rest = whole;
    p->rest.kind = left;
    p->rest.text = (str){whole.text.ptr + 1, whole.text.len - 1};
    p->rest.at.col++;
    p->has_rest = true;
    return whole.at;
}

static token *expect_ident(parser *p, const char *what)
{
    const token *t = peek(p);
    if (t->kind != T_IDENT && t->kind != T_EOF && lex_is_keyword(t->text)) {
        diag_error_purr(t->at, "expected %s, found '" STR_FMT "'", what, STR_ARG(t->text));
        if (diag_host_of(t->at) == DIAG_HOST_PURR) diag_note("it's one of the language's words: write '@" STR_FMT "' for something named so", STR_ARG(t->text));
        longjmp(p->fail, 1);
    }
    return expect(p, T_IDENT, what);
}

// ---------------------------------------------------------------------------
// Names

// "a" and "b" as "a.b", in the arena.
static str join_names(const str a, const str b)
{
    char *text = arena_alloc((size_t)a.len + (size_t)b.len + 2);
    memcpy(text, a.ptr, (size_t)a.len);
    text[a.len] = '.';
    memcpy(text + a.len + 1, b.ptr, (size_t)b.len);
    return (str){text, a.len + 1 + b.len};
}

// Name or Namespace.Name, as in `mut Combat.Health health` or `[After(Physics.Integrate)]`.
static qname parse_qname(parser *p, const char *what)
{
    const token *first = expect_ident(p, what);
    qname q = {.text = first->text, .at = first->at, .name_at = first->at};
    while (at(p, T_DOT) && peek_at(p, 1)->kind == T_IDENT) {
        advance(p);
        const token *part = advance(p);
        q.text = join_names(q.text, part->text);
        q.name_at = part->at;
    }
    return q;
}

// ---------------------------------------------------------------------------
// Expressions

// Generic types, which take a type in <>.
static bool generic_name(const str name)
{
    return str_eq_c(name, "Func") || generic_form_named(name) != NULL;
}

// Where an array type's lengths that start at the token `i` ahead end, int[32]'s and int[CAP * 2]'s: the token after
// the last, `i` for none, or -1 for a '[' nothing closes.
static int skip_lengths(const parser *p, int i)
{
    while (peek_at(p, i)->kind == T_LBRACKET) { // A constant between the brackets
        int depth = 0;
        for (;; i++) {
            const tok_kind k = peek_at(p, i)->kind;
            if (k == T_LBRACKET) depth++;
            else if (k == T_RBRACKET && --depth == 0) break;
            else if (k == T_EOF || k == T_SEMI || k == T_LBRACE || k == T_RBRACE || k == T_ASSIGN) return -1;
        }
        i++;
    }
    return i;
}

// Where a type that starts at the token `i` ahead ends: the token after it,
// or -1 for no type there. A name, maybe qualified, what it takes in <> (whose
// '>>' is one token), an array's lengths, and '?': List<Item>, List<int[2]>,
// Map<int, List<int>>, int?. For the lookaheads that tell a declaration from an
// expression; the type's own parser decides what it means.
static int skip_type(const parser *p, int i)
{
    if (peek_at(p, i)->kind != T_IDENT) return -1;
    i++;
    while (peek_at(p, i)->kind == T_DOT && peek_at(p, i + 1)->kind == T_IDENT) i += 2;
    if (peek_at(p, i)->kind == T_LT) {
        int depth = 1;
        i++;
        while (depth > 0) {
            const tok_kind k = peek_at(p, i)->kind;
            if (k == T_LBRACKET) {
                i = skip_lengths(p, i);
                if (i < 0) return -1;
                continue;
            }
            if (k == T_LT) depth++;
            else if (k == T_GT) depth--;
            else if (k == T_SHR) depth -= 2;
            else if (k != T_IDENT && k != T_MUT && k != T_DOT && k != T_COMMA && k != T_QUESTION) return -1;
            i++;
        }
        if (depth < 0) return -1;
    }
    i = skip_lengths(p, i);
    if (i < 0) return -1;
    if (peek_at(p, i)->kind == T_QUESTION) i++;
    return i;
}

// Everything that goes through code goes as deep as the code is nested, a call or more for each level: the checker,
// codegen, and clang in the C. Past what their stacks have room for, the build would crash and say nothing. So there's
// a most, in what a level takes of it: measured with the 10 MB they have (purr_deep_stack), with room to spare in 8 MB.
enum {
    DEEP_MOST = 2000,
    DEEP_VALUE = 100, // ...and past it for a value, so what's too deep for its statements is said of them
    DEEP_STMT = 2,   // A statement in another: 1,000, each 'else if' in the one before it
    DEEP_EXPR = 4,   // An expression in another: '?:' and '??' in one another, and (with its operand) a parenthesis
    DEEP_PREFIX = 4, // ...and a '!' or a '-' of another
    DEEP_OPERAND = 3 // An operator's operand. Each operator of a sum is as deep as those before it, and takes 1
};

static void check_deep(parser *p, const int deep, const bool value)
{
    if (deep <= DEEP_MOST + (value ? DEEP_VALUE : 0)) return;
    if (value) {
        diag_error_rule(peek(p)->at, "this value has too many parts in one another to be built");
        diag_note_purr("give some of them a name, like 'var part = ...;', and write the value with those");
    } else {
        diag_error_rule(peek(p)->at, "this is nested too deep in other code to be built");
        diag_note("each 'else if' is one deeper than the 'if' before it, and about %d is the most. Use a 'switch', or "
                  "move a part of it into a function", DEEP_MOST / DEEP_STMT);
    }
    longjmp(p->fail, 1);
}

// `by` deeper from here, until what's read there takes it off again (a syntax error goes to a place that has its own)
static void deeper(parser *p, const int by)
{
    p->deep += by;
    check_deep(p, p->deep, by != DEEP_STMT);
}

static expr *parse_expr(parser *p);

// An array's length as its text says it: a number, a name, or the expression
// written out ("CAP * 2"), as messages and editors write the type.
static void put_size_text(sb *out, const expr *e)
{
    switch (e->kind) {
    case E_INT: sb_printf(out, "%lld", (long long)e->int_value); break;
    case E_NAME: sb_printf(out, STR_FMT, STR_ARG(e->name)); break;
    case E_MEMBER:
        put_size_text(out, e->object);
        sb_printf(out, "." STR_FMT, STR_ARG(e->member));
        break;
    case E_BINARY:
        put_size_text(out, e->lhs);
        sb_printf(out, " %s ", e->op == T_PLUS ? "+" : e->op == T_MINUS ? "-" : e->op == T_STAR ? "*" : e->op == T_SLASH ? "/"
                                : e->op == T_PERCENT ? "%" : e->op == T_SHL ? "<<" : e->op == T_SHR ? ">>" : "...");
        put_size_text(out, e->rhs);
        break;
    default: sb_put(out, "..."); break;
    }
}

// `r`'s text from its parts: "Map<K, V>", with that comma and space, and '?' after.
static void set_type_text(type_ref *r)
{
    if (r->args.count == 0 && r->sizes.count == 0 && !r->optional && !r->failure) {
        r->text = r->name;
        return;
    }
    sb text = {0};
    sb_printf(&text, STR_FMT, STR_ARG(r->name));
    for (int i = 0; i < r->args.count; i++) {
        sb_printf(&text, "%s%s" STR_FMT, i == 0 ? "<" : ", ",
                  i < r->arg_mut.count && r->arg_mut.items[i].line ? "mut " : "", STR_ARG(r->args.items[i]->text));
    }
    if (r->args.count > 0) sb_put(&text, ">");
    for (int i = 0; i < r->sizes.count; i++) {
        sb_put(&text, "[");
        put_size_text(&text, r->sizes.items[i]);
        sb_put(&text, "]");
    }
    if (r->optional) sb_put(&text, "?");
    if (r->failure) sb_printf(&text, " fails " STR_FMT, STR_ARG(r->failure->text));
    r->text = (str){text.data, (int)text.len};
}

// How long the last part of a name is: 6 for Combat.Health.
static int last_name_len(const str name)
{
    int dot = name.len - 1;
    while (dot >= 0 && name.ptr[dot] != '.') dot--;
    return name.len - dot - 1;
}

// A type: a name, maybe qualified, and for a generic one what it takes in <>,
// as a tree (type_ref): List<T>, Map<K, V>, List<Grid2<Color>>. What may go
// in the <> is the checker's to say (resolve_type), so the tree holds whatever
// is written there.
static type_ref *parse_decl_type(parser *p, const char *what);

static type_ref *parse_type(parser *p, const char *what)
{
    const qname q = parse_qname(p, what);
    type_ref *r = NEW(type_ref);
    r->name = q.text;
    r->at = q.at;
    r->name_at = q.name_at;
    r->end = (loc){q.name_at.line, q.name_at.col + last_name_len(q.text), q.name_at.file};
    const generic_form *form = at(p, T_LT) ? generic_form_named(q.text) : NULL;
    if (at(p, T_LT) && str_eq_c(q.text, "Func")) {
        advance(p);
        do {
            const loc mut_at = at(p, T_MUT) ? advance(p)->at : (loc){0};
            vec_push(r->arg_mut, mut_at);
            vec_push(r->args, parse_type(p, "a function argument or result type"));
        } while (accept(p, T_COMMA));
        const loc close = close_angle(p, "'>' after the function signature");
        r->end = (loc){close.line, close.col + 1, close.file};
    } else if (form) {
        advance(p);
        for (int i = 0; i < form->arity; i++) {
            if (i == 1 && str_eq_c(q.text, "SkinnedMesh") && !at(p, T_COMMA)) break;
            if (i) expect(p, T_COMMA, form->comma);
            vec_push(r->args, parse_type(p, form->hints[i]));
            if (str_eq_c(q.text, "Task") || str_eq_c(q.text, "LocalTask")) {
                type_ref *held = r->args.items[r->args.count - 1];
                if (at(p, T_QUESTION)) {
                    held->question_at = advance(p)->at;
                    held->optional = true;
                }
                if (at(p, T_IDENT) && word_is(peek(p), "fails")) {
                    advance(p);
                    held->failure = parse_type(p, "the task's declared failure type");
                }
                set_type_text(held);
            }
            if (at(p, T_QUESTION) || at(p, T_COALESCE)) { // List<int?>: what a container holds is always there
                const type_ref *held = r->args.items[r->args.count - 1];
                diag_error_purr(peek(p)->at, "a " STR_FMT " can't hold a T?", STR_ARG(q.text));
                diag_note("use a struct with an optional field: 'struct Slot { " STR_FMT "? value; }'",
                          STR_ARG(held->text));
                advance(p);
            }
        }
        const loc close = close_angle(p, form->close);
        r->end = (loc){close.line, close.col + 1, close.file};
    } else if (at(p, T_LT)) { // Pair<int>, Stack<Item>: a generic struct, which the checker finds by its name
        advance(p);
        do {
            vec_push(r->args, parse_decl_type(p, "a type argument, like 'int' or 'Item'"));
        } while (accept(p, T_COMMA));
        const loc close = close_angle(p, "'>' after the type arguments");
        r->end = (loc){close.line, close.col + 1, close.file};
    }
    while (at(p, T_LBRACKET)) { // int[32]: an array of that many, N a constant expression
        advance(p);
        if (at(p, T_RBRACKET)) {
            diag_error_purr(peek(p)->at, "an array needs a constant length: 'int[32] cells'");
            diag_note("for a list that can grow, use 'List<int> cells'");
            longjmp(p->fail, 1);
        }
        vec_push(r->sizes, parse_expr(p));
        const token *close = expect(p, T_RBRACKET, "']' after the array's length");
        r->end = (loc){close->at.line, close->at.col + 1, close->at.file};
    }
    set_type_text(r);
    return r;
}

// A declared type, which can be T?: a value or nothing. Its text ends with '?'.
static type_ref *parse_decl_type(parser *p, const char *what)
{
    type_ref *r = parse_type(p, what);
    if (at(p, T_COALESCE)) { // int??: a T? of a T?
        diag_error_purr(peek(p)->at, "'" STR_FMT "?\?' isn't a type", STR_ARG(r->text));
        diag_note("write '" STR_FMT "?'", STR_ARG(r->text));
    } else if (!at(p, T_QUESTION)) {
        return r;
    }
    r->question_at = advance(p)->at;
    r->optional = true;
    r->end = (loc){r->question_at.line, r->question_at.col + 1, r->question_at.file};
    set_type_text(r);
    if (at(p, T_LBRACKET)) { // int?[4]: an array's elements are always there
        diag_error_purr(peek(p)->at, "an array can't hold a T?");
        diag_note("use a struct with an optional field: 'struct Slot { " STR_FMT " value; }'", STR_ARG(r->text));
        while (!at(p, T_RBRACKET) && !at(p, T_EOF) && !at(p, T_SEMI)) advance(p);
        if (at(p, T_RBRACKET)) advance(p);
    }
    return r;
}

static expr *new_expr(const expr_kind kind, const loc at)
{
    expr *e = NEW(expr);
    e->kind = kind;
    e->at = at;
    e->spawn_archetype = -1;
    return e;
}

static expr *parse_expr(parser *p);
static expr *parse_out_arg(parser *p);

// `word` before a type and a name, like the `out` of 'out Health health'. After its first name a type goes on in
// 'Game.Health', 'List<int>', 'int?' and 'int[2]'. Anywhere else the word is a name like any other, a type's too.
static bool at_word_before_type(const parser *p, const char *word)
{
    if (!at(p, T_IDENT) || !word_is(peek(p), word) || peek_at(p, 1)->kind != T_IDENT) return false;
    const tok_kind after = peek_at(p, 2)->kind;
    return after == T_IDENT || after == T_DOT || after == T_LT || after == T_QUESTION || after == T_LBRACKET;
}

// `out` before an argument, as in C#: `out health`, `out var health`, `out
// Health health`, `out mut var health`. No expression has two names in a row,
// so the word is a name like any other everywhere else.
static bool at_out_arg(const parser *p)
{
    if (!at(p, T_IDENT) || !word_is(peek(p), "out")) return false;
    const tok_kind next = peek_at(p, 1)->kind;
    return next == T_IDENT || next == T_VAR || next == T_MUT;
}

// (a, b), or with names as in C#: (a, crit: true). No expression starts with a
// name and a ':', so that's an argument's name. An argument for an `out`
// parameter says so: (key, out var value), (found: out health).
static void parse_args(parser *p, expr *call)
{
    expect(p, T_LPAREN, "'('");
    if (!at(p, T_RPAREN)) {
        do {
            const bool named = at(p, T_IDENT) && peek_at(p, 1)->kind == T_COLON;
            if (named || call->arg_names.count > 0) {
                while (call->arg_names.count < call->args.count) { // The ones before the first name
                    vec_push(call->arg_names, ((str){"", 0}));
                    vec_push(call->arg_name_at, ((loc){0}));
                }
                const token *name = named ? advance(p) : NULL;
                if (named) advance(p);
                vec_push(call->arg_names, name ? name->text : ((str){"", 0}));
                vec_push(call->arg_name_at, name ? name->at : ((loc){0}));
            }
            if (at(p, T_MUT)) { // TextField("Code", mut lobby.code): the word is the parameter's
                diag_error_purr(peek(p)->at, "an argument can't be 'mut'");
                diag_note("remove 'mut': the parameter already says it");
                longjmp(p->fail, 1);
            }
            vec_push(call->args, at_out_arg(p) ? parse_out_arg(p) : parse_expr(p));
        } while (accept(p, T_COMMA));
    }
    expect(p, T_RPAREN, "')' after arguments");
}

// Restrict compaction to pure numeric syntax. Names, calls into game code, assets,
// references and anything whose meaning depends on placement keep their own trees.
static bool prefab_scalar(const expr *e)
{
    if (e->kind == E_UNARY && e->op == T_MINUS) e = e->lhs;
    return e->kind == E_INT || e->kind == E_FLOAT || e->kind == E_BOOL;
}

static bool prefab_numeric(const expr *e)
{
    if (prefab_scalar(e)) return true;
    if (e->kind != E_CALL || e->type_args.count || e->arg_names.count || e->args.count > 4) return false;
    if (!str_eq_c(e->name, "float3") && !str_eq_c(e->name, "float2") && !str_eq_c(e->name, "quaternion")) return false;
    for (int i = 0; i < e->args.count; i++) if (!prefab_scalar(e->args.items[i])) return false;
    return true;
}

// Transform { position = float3(0, 1, 0), scale = float3(1, 1, 1) }
static void parse_inits(parser *p, expr *lit, const bool compact)
{
    expect(p, T_LBRACE, "'{'");
    while (!at(p, T_RBRACE)) {
        // What a '=' follows here is a field's name, whatever word it is: a scene's values are written by their names
        const token *name = peek_at(p, 1)->kind == T_ASSIGN && lex_is_keyword(peek(p)->text) ? advance(p) : expect_ident(p, "field name");
        expect(p, T_ASSIGN, "'=' after field name");
        const int start = p->pos;
        arena_mark mark;
        if (compact) mark = arena_checkpoint();
        field_init init = {.name = name->text, .at = name->at, .value = parse_expr(p)};
        const int count = p->pos - start;
        if (compact && count > 0 && count <= 16 && prefab_numeric(init.value)) {
            // Validate with the normal parser first, even for an overridden field. Only
            // these self-contained expressions can be discarded without side effects.
            arena_rewind(mark);
            init.value = NULL;
            prefab_numbers *n = arena_alloc(sizeof *n + (size_t)(count + 1) * sizeof(token));
            n->unit = p->unit;
            n->count = count;
            memcpy(n->tokens, p->toks + start, (size_t)count * sizeof(token));
            n->tokens[count] = (token){.kind = T_EOF, .at = peek(p)->at};
            init.numbers = n;
        }
        if (compact && !lit->inits.cap) {
            lit->inits.cap = 2;
            lit->inits.items = arena_alloc(2 * sizeof *lit->inits.items);
        }
        vec_push(lit->inits, init);
        if (!accept(p, T_COMMA)) break;
    }
    expect(p, T_RBRACE, "'}' after fields");
}

static void parse_literal_inits(parser *p, expr *lit)
{
    parse_inits(p, lit, false);
}

static stmt *parse_block(parser *p);

// `purr_ref`, before a parameter, a local or a loop's name: refs.h. No name of a game's starts with 'purr_'.
static bool accept_ref(parser *p)
{
    const tok_kind after = peek_at(p, 1)->kind;
    if (!at(p, T_IDENT) || !word_is(peek(p), "purr_ref") || (after != T_IDENT && after != T_VAR)) return false;
    advance(p);
    p->prog->from_front_end = true;
    return true;
}

static expr *parse_primary(parser *p)
{
    const token *t = peek(p);
    if (t->kind == T_IDENT && word_is(t, "local") && peek_at(p, 1)->kind == T_IDENT
        && word_is(peek_at(p, 1), "Spawn") && peek_at(p, 2)->kind == T_LPAREN) {
        advance(p);
        expr *e = parse_primary(p);
        e->placement_local = true;
        return e;
    }
    // `local Scene.Load(Menu)` and `local Scene.Switch(Menu)`: the mark is on `Scene`, for the call
    if (t->kind == T_IDENT && word_is(t, "local") && peek_at(p, 1)->kind == T_IDENT
        && word_is(peek_at(p, 1), "Scene") && peek_at(p, 2)->kind == T_DOT && peek_at(p, 3)->kind == T_IDENT
        && (word_is(peek_at(p, 3), "Load") || word_is(peek_at(p, 3), "Switch") || word_is(peek_at(p, 3), "Unload"))
        && peek_at(p, 4)->kind == T_LPAREN) {
        advance(p);
        expr *e = parse_primary(p);
        e->placement_local = true;
        return e;
    }
    // `purr_value { ...; return count; }`: what a front end's own lines leave, worked out where it stands in its line.
    // No name of a game's starts with 'purr_', so only a front end writes it.
    if (t->kind == T_IDENT && word_is(t, "purr_value") && peek_at(p, 1)->kind == T_LBRACE) {
        advance(p);
        p->prog->from_front_end = true;
        expr *e = new_expr(E_BLOCK, t->at);
        e->block = parse_block(p);
        return e;
    }
    switch (t->kind) {
    case T_DOT: {
        advance(p);
        const token *name = expect(p, T_IDENT, "an enum member after '.'");
        expr *e = new_expr(E_MEMBER, name->at);
        e->member = name->text;
        e->enum_shorthand = true;
        e->object = new_expr(E_NAME, t->at);
        e->object->name = str_from("");
        return e;
    }
    case T_INT: {
        advance(p);
        expr *e = new_expr(E_INT, t->at);
        e->text = t->text;
        str digits = t->text;
        int base = 10;
        if (digits.len > 2 && digits.ptr[0] == '0' && (digits.ptr[1] == 'x' || digits.ptr[1] == 'X')) base = 16;
        if (digits.len > 2 && digits.ptr[0] == '0' && (digits.ptr[1] == 'b' || digits.ptr[1] == 'B')) base = 2;
        if (base != 10) {
            digits.ptr += 2;
            digits.len -= 2;
        }
        // An L suffix makes a long, and so does a value past int's range.
        // Decimal literals go up to INT64_MAX. Hex and binary literals can use
        // all 32 bits of an int, or all 64 of a long, and are read as its bit
        // pattern: 0xFFFFFFFF is -1, and 0xFFFFFFFFL is 4294967295.
        bool suffix = false;
        if (digits.len > 0 && (digits.ptr[digits.len - 1] == 'L' || digits.ptr[digits.len - 1] == 'l')) {
            suffix = true;
            digits.len--;
        }
        const uint64_t limit = base == 10 ? 9223372036854775807ull : UINT64_MAX;
        uint64_t v = 0;
        for (int i = 0; i < digits.len; i++) {
            const char ch = digits.ptr[i];
            if (ch == '_') continue; // Digit separator.
            const uint64_t d = (uint64_t)(ch <= '9' ? ch - '0' : (ch | 0x20) - 'a' + 10);
            if (v > (limit - d) / (uint64_t)base) {
                diag_error_purr(t->at, "integer '" STR_FMT "' is too large for long", STR_ARG(t->text));
                if (base == 10)
                    diag_note("use a value up to 9223372036854775807, or a double with a 'd' suffix");
                else
                    diag_note("hexadecimal and binary integers can have at most 64 bits");
                longjmp(p->fail, 1);
            }
            v = v * (uint64_t)base + d;
        }
        const uint64_t int_limit = base == 10 ? 2147483647ull : 4294967295ull;
        e->is_long = suffix || v > int_limit;
        if (e->is_long) e->int_value = (int64_t)v;
        else e->int_value = base == 10 ? (int64_t)v : (int64_t)(int32_t)(uint32_t)v;
        return e;
    }
    case T_FLOAT: {
        advance(p);
        expr *e = new_expr(E_FLOAT, t->at);
        e->text = t->text;
        e->is_double = t->text.len > 0 && (t->text.ptr[t->text.len - 1] == 'd' || t->text.ptr[t->text.len - 1] == 'D');
        if (e->is_double) {
            char *digits = arena_alloc((size_t)t->text.len);
            int count = 0;
            for (int i = 0; i < t->text.len - 1; i++) {
                if (t->text.ptr[i] != '_') digits[count++] = t->text.ptr[i];
            }
            digits[count] = '\0';
            if (!isfinite(strtod(digits, NULL))) {
                diag_error_purr(t->at, "double literal '" STR_FMT "' is too large for double", STR_ARG(t->text));
                diag_note("the largest double is about 1.7976931348623157e308d");
                longjmp(p->fail, 1);
            }
        }
        if (t->text.len >= 3 && memcmp(t->text.ptr + t->text.len - 3, "deg", 3) == 0) {
            // Read directly as binary32, then use the same binary32 multiply
            // as Math.Radians. Keep the result, so generated C gets one value
            // and the original spelling stays available to editor tools.
            char *digits = arena_alloc((size_t)t->text.len - 2);
            int count = 0;
            for (int i = 0; i < t->text.len - 3; i++) {
                if (t->text.ptr[i] != '_') digits[count++] = t->text.ptr[i];
            }
            digits[count] = '\0';
            const float degrees = strtof(digits, NULL);
            if (!isfinite(degrees)) {
                diag_error_purr(t->at, "degree literal '" STR_FMT "' is too large for float", STR_ARG(t->text));
                diag_note("use a smaller angle, like one within a full turn");
                longjmp(p->fail, 1);
            }
            e->is_degrees = true;
            e->float_value = purr_radians_f(degrees);
        }
        return e;
    }
    case T_TRUE:
    case T_FALSE: {
        advance(p);
        expr *e = new_expr(E_BOOL, t->at);
        e->bool_value = t->kind == T_TRUE;
        return e;
    }
    case T_STRING: {
        advance(p);
        expr *e = new_expr(E_STRING, t->at);
        e->text = t->text;
        return e;
    }
    case T_CHAR: {
        // 'a': a number that's a char, its code point, so what reads an int literal reads it
        advance(p);
        expr *e = new_expr(E_INT, t->at);
        e->text = t->text;
        e->is_char = true;
        const unsigned char *s = (const unsigned char *)t->text.ptr + 1; // Past the quote; the lexer checked what's between
        const int bytes = t->text.len - 2;
        if (s[0] == '\\') {
            const char esc = (char)s[1];
            e->int_value = esc == 'n' ? '\n' : esc == 'r' ? '\r' : esc == 't' ? '\t' : esc == '0' ? 0 : esc;
        } else if (bytes == 1) {
            e->int_value = s[0];
        } else if (bytes == 2) {
            e->int_value = (s[0] & 0x1F) << 6 | (s[1] & 0x3F);
        } else if (bytes == 3) {
            e->int_value = (s[0] & 0x0F) << 12 | (s[1] & 0x3F) << 6 | (s[2] & 0x3F);
        } else {
            e->int_value = (s[0] & 0x07) << 18 | (s[1] & 0x3F) << 12 | (s[2] & 0x3F) << 6 | (s[3] & 0x3F);
        }
        return e;
    }
    case T_THIS:
        advance(p);
        return new_expr(E_THIS, t->at);
    case T_DEFAULT:
        advance(p);
        return new_expr(E_DEFAULT, t->at);
    case T_NULL:
        advance(p);
        return new_expr(E_NULL, t->at);
    case T_INTERP: {
        // $"a {x} b {y:F2} c": the tokens are `$"a {`, x, `} b {`, y, `:F2`, `} c"`.
        advance(p);
        expr *e = new_expr(E_INTERP, t->at);
        vec_push(e->parts, ((str){t->text.ptr + 2, t->text.len - 3}));
        bool open = t->text.ptr[t->text.len - 1] == '{';
        while (open) {
            vec_push(e->args, parse_expr(p));
            str format = {"", 0};
            if (at(p, T_INTERP_FORMAT)) {
                const token *f = advance(p);
                format = (str){f->text.ptr + 1, f->text.len - 1};
            }
            vec_push(e->formats, format);
            const token *part = expect(p, T_INTERP_PART, "'}' to end the value in the text");
            vec_push(e->parts, ((str){part->text.ptr + 1, part->text.len - 2}));
            open = part->text.ptr[part->text.len - 1] == '{';
        }
        return e;
    }
    case T_LPAREN: {
        // A typed expression lambda: (float3 position, float scale) => ...
        int look = 1;
        bool lambda = peek_at(p, look)->kind == T_RPAREN;
        while (!lambda) {
            if (peek_at(p, look)->kind == T_MUT && word_is(peek_at(p, ++look), "purr_ref")) look++;
            const int end = skip_type(p, look);
            if (end < 0 || peek_at(p, end)->kind != T_IDENT) break;
            look = end + 1;
            if (peek_at(p, look)->kind == T_RPAREN) { lambda = true; break; }
            if (peek_at(p, look)->kind != T_COMMA) break;
            look++;
        }
        if (lambda && peek_at(p, look + 1)->kind == T_ARROW) {
            advance(p);
            expr *e = new_expr(E_LITERAL, t->at);
            e->lambda = true;
            if (!at(p, T_RPAREN)) do {
                param a = {0};
                const token *mut = at(p, T_MUT) ? advance(p) : NULL;
                a.place = mut && accept_ref(p);
                a.type_ref = parse_type(p, "a lambda parameter type");
                a.type_name = a.type_ref->text;
                a.type_at = a.type_ref->name_at;
                a.type_qual_at = a.type_ref->at;
                const token *name = expect_ident(p, "a lambda parameter name");
                a.name = name->text;
                a.name_at = name->at;
                a.at = mut ? mut->at : a.type_qual_at;
                a.mode = mut ? PARAM_MUT : PARAM_READ;
                a.function_param = true;
                if (mut) a.mode_word = mut->text;
                vec_push(e->lambda_params, a);
            } while (accept(p, T_COMMA));
            expect(p, T_RPAREN, "')' after the lambda parameters");
            expect(p, T_ARROW, "'=>' before the lambda expression");
            e->lambda_body = parse_expr(p);
            e->end = peek(p)->at;
            return e;
        }
        advance(p);
        expr *e = parse_expr(p);
        expect(p, T_RPAREN, "')'");
        return e;
    }
    case T_LBRACKET: { // [a, b, c]: a list, [k: v]: a map's entries, or [default; n]: n of its element's default
        advance(p);
        expr *e = new_expr(E_LIST, t->at);
        if (!at(p, T_RBRACKET)) {
            do {
                vec_push(e->args, parse_expr(p));
                if (e->args.count == 1 && e->args.items[0]->kind == E_DEFAULT && accept(p, T_SEMI)) { // [default; n]
                    e->args.items[0] = parse_expr(p);
                    e->sized = true;
                    break;
                }
                if (e->args.count == 1) e->entries = at(p, T_COLON);
                if (e->entries != at(p, T_COLON)) {
                    diag_error_purr(e->args.items[e->args.count - 1]->at, "a map's entries are each 'key: value'");
                    longjmp(p->fail, 1);
                }
                if (accept(p, T_COLON)) vec_push(e->args, parse_expr(p));
            } while (accept(p, T_COMMA) && !at(p, T_RBRACKET));
        }
        expect(p, T_RBRACKET, e->entries ? "']' after the map's entries" : "']' after the list's elements");
        return e;
    }
    case T_IDENT: {
        // Mesh<V>.Decode(bytes) and Grid3<T>.FromBytes(bytes): a type whose static method is called, where '>' is followed by '.'
        const bool grid_type = word_is(t, "Grid2") || word_is(t, "Grid3");
        if ((word_is(t, "SkinnedMesh") || ((word_is(t, "Mesh") || grid_type) && type_then_dot(p))) && peek_at(p, 1)->kind == T_LT) {
            const type_ref *model = parse_type(p, grid_type ? "a grid type" : word_is(t, "Mesh") ? "a mesh type" : "a skinned mesh type");
            expr *e = new_expr(E_NAME, t->at);
            e->name = model->text;
            e->type_arg_ref = model;
            return e;
        }
        if (!grid_type && generic_literal_ahead(p)) { // Pair<int> { a = 1, b = 2 }, Geo.Pair<int> { }: a generic struct's value
            const type_ref *written = parse_type(p, "a struct type");
            expr *e = new_expr(E_LITERAL, t->at);
            e->name = written->name;
            e->type_arg_ref = written;
            e->qual_at = t->at;
            parse_literal_inits(p, e);
            return e;
        }
        advance(p);
        if (at(p, T_LPAREN) || (at(p, T_LT) && at_type_argument(p))) {
            expr *e = new_expr(E_CALL, t->at);
            e->name = t->text;
            if (accept(p, T_LT)) parse_type_args(p, e); // Max<float>(a, b)
            parse_args(p, e);
            return e;
        }
        if (at(p, T_LBRACE)) {
            expr *e = new_expr(E_LITERAL, t->at);
            e->name = t->text;
            e->qual_at = t->at;
            parse_literal_inits(p, e);
            return e;
        }
        expr *e = new_expr(E_NAME, t->at);
        e->name = t->text;
        return e;
    }
    default:
        fail_at(p, t, "an expression");
    }
}

// Whether the '<' the parser is at starts a method's type, as in
// world.Get<Health>(e), rather than a comparison: a name, maybe qualified,
// then '>' and the call's '('. As in C#, what follows the '>' decides, and
// no comparison reads that way (it would compare a bool). The type can take
// types of its own, as in Json.Read<List<Score>>(text): names, dots and
// commas up to the '>' that closes the first '<', which a '>>' can be part of.
// Whether the name the parser is at is a type with <>, then a token of kind `then`: Mesh<Vertex3>.Decode with
// '.', Pair<int> { ... } with '{', never a comparison.
static bool type_then(const parser *p, const tok_kind then)
{
    if (peek_at(p, 1)->kind != T_LT || peek_at(p, 2)->kind != T_IDENT) return false;
    int i = 2, depth = 1;
    while (depth > 0) {
        const tok_kind k = peek_at(p, i)->kind;
        if (k == T_LT) depth++;
        else if (k == T_GT) depth--;
        else if (k == T_SHR) depth -= 2;
        else if (k != T_IDENT && k != T_DOT && k != T_COMMA && k != T_LBRACKET && k != T_RBRACKET && k != T_INT
                 && k != T_QUESTION) return false;
        i++;
    }
    return depth == 0 && peek_at(p, i)->kind == then;
}

static bool type_then_dot(const parser *p)
{
    return type_then(p, T_DOT);
}

// Whether a name, maybe qualified, with types in <> and then '{' is ahead: a generic struct's value, Pair<int> { }
// or Geo.Pair<int> { }. No expression reads `a.b < c > {`.
static bool generic_literal_ahead(const parser *p)
{
    int i = 1;
    while (peek_at(p, i)->kind == T_DOT && peek_at(p, i + 1)->kind == T_IDENT) i += 2;
    if (peek_at(p, i)->kind != T_LT) return false;
    const int end = skip_type(p, 0);
    return end > i && peek_at(p, end)->kind == T_LBRACE;
}

static bool at_type_argument(const parser *p)
{
    int i = 1;
    if (peek_at(p, i)->kind != T_IDENT) return false;
    int depth = 1;
    while (depth > 0) {
        const tok_kind k = peek_at(p, i)->kind;
        if (k == T_LT) depth++;
        else if (k == T_GT) depth--;
        else if (k == T_SHR) depth -= 2;
        else if (k != T_IDENT && k != T_DOT && k != T_COMMA && k != T_LBRACKET && k != T_RBRACKET && k != T_INT
                 && k != T_QUESTION) return false; // Map<string, int>'s comma, Pick<int, float>'s, int[4], int?
        i++;
    }
    return depth == 0 && peek_at(p, i)->kind == T_LPAREN;
}

static stmt *new_stmt(stmt_kind kind, loc at);

// The types in <> before a call's arguments, its '<' read: Max<float>(...).
static void parse_type_args(parser *p, expr *e)
{
    do {
        vec_push(e->type_args, parse_type(p, "a type in '<>'"));
    } while (accept(p, T_COMMA));
    close_angle(p, "'>' after the types");
}

// ++i, i++, --i or i--, as a value: with the assignment it makes, `i += 1`,
// which is the whole of it where it's a statement (parse_simple).
static expr *new_step(const token *op, expr *target, const bool postfix)
{
    expr *e = new_expr(E_STEP, op->at);
    e->op = op->kind;
    e->lhs = target;
    e->postfix = postfix;
    stmt *s = new_stmt(S_ASSIGN, op->at);
    s->target = target;
    s->op = op->kind;
    s->value = new_expr(E_INT, op->at);
    s->value->int_value = 1;
    e->step = s;
    return e;
}

// The methods of a list that take a block wherever they're called (list_blocks.inc, which has the same names)
static bool takes_list_block(const str name)
{
    static const char *const names[] = {"Any", "All", "Count", "FindIndex", "FindLastIndex", "First", "Where", "Select", "Fold", "Reduce", "RemoveAll"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        if (str_eq_c(name, names[i])) return true;
    }
    return false;
}

// `at` after a call, before the entity the call is for: a word of its own there, where no name could be
static bool at_entity_word(const parser *p, const expr *e)
{
    if ((e->kind != E_CALL && e->kind != E_METHOD) || !at(p, T_IDENT) || !word_is(peek(p), "at")) return false;
    const tok_kind next = peek_at(p, 1)->kind;
    return next == T_IDENT || next == T_THIS || next == T_LPAREN;
}

// ...and the name the code has a component of that entity under already, `Bag_take(2) at owner with bag`: of its own entity
// where the call names none, `Bag_take(2) with bag`
static bool at_held_word(parser *p, const expr *e)
{
    return (e->kind == E_CALL || e->kind == E_METHOD) && at(p, T_WITH);
}

// Combat.Health { ... }: a component or struct literal with a qualified name, `e` its name so far. NULL for anything else.
static expr *parse_qualified_literal(parser *p, const expr *e)
{
    if (!at(p, T_LBRACE) || e->kind != E_MEMBER) return NULL;
    const expr *first = e;
    for (const expr *part = e; part; part = part->kind == E_MEMBER ? part->object : NULL) {
        if (part->kind != E_MEMBER && part->kind != E_NAME) return NULL;
        first = part;
    }
    // Rebuild "A.B.C" from the chain, innermost first.
    str text = first->name;
    const expr *chain[16];
    int n = 0;
    for (const expr *part = e; part->kind == E_MEMBER && n < 16; part = part->object) chain[n++] = part;
    for (int i = n - 1; i >= 0; i--) text = join_names(text, chain[i]->member);
    expr *lit = new_expr(E_LITERAL, e->at);
    lit->name = text;
    lit->qual_at = first->at;
    parse_literal_inits(p, lit);
    return lit;
}

static expr *parse_postfix(parser *p)
{
    expr *e = parse_primary(p);
    for (;;) {
        expr *const literal = parse_qualified_literal(p, e);
        if (literal) {
            e = literal; // ...of which a member may be read, as of any value: Combat.Hit { by = 2 }.Total()
            continue;
        }
        if (!at(p, T_DOT) && !at(p, T_LBRACKET) && !at(p, T_NOT) && !at(p, T_PLUS_PLUS) && !at(p, T_MINUS_MINUS) && !at_entity_word(p, e)
            && !at_held_word(p, e)) break;
        if (at(p, T_IDENT) || at(p, T_WITH)) { // Unit_hit(2) at purrSelf.target
            if (!e->given) e->given = NEW(given_call);
            given_call *given = e->given;
            if (at(p, T_IDENT)) {
                given->at = advance(p)->at;
                given->entity = parse_postfix(p);
            }
            if (!given->held && accept(p, T_WITH)) {
                const token *name = expect(p, T_IDENT, "the name of the component the code has of that entity");
                given->held = new_expr(E_NAME, name->at);
                given->held->name = name->text;
            }
            p->prog->uses_givens = true;
            break;
        }
        if (at(p, T_PLUS_PLUS) || at(p, T_MINUS_MINUS)) { // i++: i's value, which then goes up by 1
            e = new_step(advance(p), e, true);
            continue;
        }
        if (at(p, T_NOT)) { // Parse(text)!: its value, or the default when it fails
            const token *bang = advance(p);
            expr *value = new_expr(E_DEFAULTED, bang->at);
            value->lhs = e;
            e = value;
            continue;
        }
        if (at(p, T_LBRACKET)) { // items[i], or a grid's cells[x, y]: cells[int2(x, y)]
            const token *open = advance(p);
            expr *index = new_expr(E_INDEX, open->at);
            index->object = e;
            index->lhs = parse_expr(p);
            if (at(p, T_COMMA)) {
                expr *position = new_expr(E_CALL, index->lhs->at);
                vec_push(position->args, index->lhs);
                while (accept(p, T_COMMA)) vec_push(position->args, parse_expr(p));
                position->name = str_from(position->args.count == 2 ? "int2" : "int3");
                index->lhs = position;
            }
            expect(p, T_RBRACKET, "']' after the index");
            e = index;
            continue;
        }
        advance(p);
        const token *name = expect_ident(p, "member name after '.'");
        if (at(p, T_LPAREN) || (at(p, T_LT) && at_type_argument(p))) {
            expr *m = new_expr(E_METHOD, name->at);
            m->object = e;
            m->name = name->text;
            if (word_is(name, "IsPrepared") && e->kind == E_NAME && str_eq_c(e->name, "Scene")) p->prog->uses_prepared = true;
            if (accept(p, T_LT)) { // world.Get<Health>(e), Geometry.Bounds<Corner>(...)
                parse_type_args(p, m);
                const type_ref *arg = m->type_args.items[0];
                m->type_arg = arg->text;
                m->type_arg_at = arg->name_at;
                m->type_arg_qual_at = arg->at;
                m->type_arg_ref = arg;
                if (word_is(name, "Edit") || word_is(name, "Set")) p->prog->changes_world = true;
            }
            parse_args(p, m);
            if (at(p, T_LBRACE) && takes_list_block(m->name)) m->block = parse_block(p); // items.Any(one) { return one > 0; }
            e = m;
        } else {
            expr *m = new_expr(E_MEMBER, name->at);
            m->object = e;
            m->member = name->text;
            e = m;
        }
    }
    return e;
}

static expr *parse_prefixed(parser *p);

static expr *parse_unary(parser *p)
{
    deeper(p, DEEP_OPERAND);
    expr *e = parse_prefixed(p);
    p->deep -= DEEP_OPERAND;
    return e;
}

// What a prefix operator is of: another's, in !!a
static expr *parse_operand(parser *p)
{
    deeper(p, DEEP_PREFIX);
    expr *e = parse_unary(p);
    p->deep -= DEEP_PREFIX;
    return e;
}

static expr *parse_prefixed(parser *p)
{
    // (int)value or (Game.Phase)value: unmistakable cast syntax. Do not
    // consume operators that can follow a valid parenthesized expression,
    // such as (phase) - 1, (value)++, (items)[i] or (result)!.
    if (at(p, T_LPAREN) && peek_at(p, 1)->kind == T_IDENT) {
        int close = 2;
        while (peek_at(p, close)->kind == T_DOT && peek_at(p, close + 1)->kind == T_IDENT) close += 2;
        if (peek_at(p, close)->kind == T_RPAREN) {
            const tok_kind next = peek_at(p, close + 1)->kind;
            if (next == T_IDENT || next == T_THIS || next == T_INT || next == T_FLOAT || next == T_CHAR
                || next == T_TRUE || next == T_FALSE || next == T_DEFAULT || next == T_NULL
                || next == T_LPAREN || next == T_TILDE) {
                const token *open = advance(p);
                const token *name = peek(p);
                const token *end = peek_at(p, close - 2);
                const str target = {name->text.ptr, (int)(end->text.ptr + end->text.len - name->text.ptr)};
                for (int i = 0; i < close; i++) advance(p);
                const token *value = peek(p);
                parse_unary(p);
                const token *last = &p->toks[p->pos - 1];
                const str operand = {value->text.ptr, (int)(last->text.ptr + last->text.len - value->text.ptr)};
                diag_error_purr(open->at, "Purr has no '(" STR_FMT ")value' cast", STR_ARG(target));
                diag_note("write '" STR_FMT "(" STR_FMT ")'", STR_ARG(target), STR_ARG(operand));
                longjmp(p->fail, 1);
            }
        }
    }
    // try Parse(text): binds like a unary operator, as C#'s await does.
    if (at(p, T_TRY)) {
        const token *keyword = advance(p);
        if (at(p, T_LBRACE)) {
            diag_error_purr(keyword->at, "Purr has no 'try { } catch'");
            diag_note("put 'try' before a call that can fail to pass its error on: 'var score = try Parse(text);'");
            longjmp(p->fail, 1);
        }
        expr *e = new_expr(E_TRY, keyword->at);
        e->lhs = parse_operand(p);
        return e;
    }
    // await Load(name): binds like try. A `!` after the call is the awaited
    // value's, as in `await Load(name)!`: its default when the task failed.
    if (at(p, T_AWAIT)) {
        const token *keyword = advance(p);
        expr *e = new_expr(E_AWAIT, keyword->at);
        e->lhs = parse_operand(p);
        if (e->lhs->kind != E_DEFAULTED) return e;
        expr *outer = e->lhs;
        while (outer->lhs->kind == E_DEFAULTED) outer = outer->lhs;
        expr *top = e->lhs;
        e->lhs = outer->lhs;
        outer->lhs = e;
        return top;
    }
    if (at(p, T_PLUS_PLUS) || at(p, T_MINUS_MINUS)) { // ++i: i goes up by 1, and that's the value
        const token *op = advance(p);
        return new_step(op, parse_operand(p), false);
    }
    if (at(p, T_NOT) || at(p, T_MINUS) || at(p, T_TILDE)) {
        const token *op = advance(p);
        expr *e = new_expr(E_UNARY, op->at);
        e->op = op->kind;
        e->lhs = parse_operand(p);
        return e;
    }
    return parse_postfix(p);
}

// C# precedence, lowest first.
static int binary_precedence(const tok_kind kind)
{
    switch (kind) {
    case T_OR: return 1;
    case T_AND: return 2;
    case T_PIPE: return 3;
    case T_CARET: return 4;
    case T_AMP: return 5;
    case T_EQ:
    case T_NE: return 6;
    case T_LT:
    case T_LE:
    case T_GT:
    case T_GE: return 7;
    case T_SHL:
    case T_SHR: return 8;
    case T_PLUS:
    case T_MINUS: return 9;
    case T_STAR:
    case T_SLASH:
    case T_PERCENT: return 10;
    default: return 0;
    }
}

#define IS_PRECEDENCE 7 // `is` is relational, as in C#

// x is int score, x is ParseError why, x is ParseError.Empty, or without the name.
static expr *parse_is(parser *p, expr *lhs)
{
    const token *keyword = advance(p);
    expr *e = new_expr(E_IS, keyword->at);
    e->lhs = lhs;
    const type_ref *type = parse_type(p, "a type after 'is', like 'is int score'");
    e->pattern = type->text;
    e->pattern_at = type->name_at;
    e->pattern_qual_at = type->at;
    e->pattern_ref = type;
    if (at(p, T_IDENT)) {
        const token *name = advance(p);
        stmt *binding = NEW(stmt);
        binding->kind = S_VAR;
        binding->at = type->at;
        binding->name = name->text;
        binding->name_at = name->at;
        binding->type_name = type->text;
        binding->type_at = type->name_at;
        binding->type_qual_at = type->at;
        binding->type_ref = type;
        e->binding = binding;
    }
    return e;
}

// Precedence climbing; all binary operators are left-associative.
static expr *parse_binary(parser *p, const int min_prec)
{
    expr *lhs = parse_unary(p);
    for (int operators = 1;; operators++) {
        check_deep(p, p->deep + operators, true);
        if (at(p, T_SWITCH) && min_prec <= 11) {
            const token *word = advance(p);
            expr *e = new_expr(E_SWITCH, word->at);
            e->states = word->text.ptr == states_switch;
            e->object = lhs;
            expect(p, T_LBRACE, "'{' and the switch expression's arms");
            while (!at(p, T_RBRACE) && !at(p, T_EOF)) {
                field_init arm = {.at = peek(p)->at};
                if (at(p, T_IDENT) && word_is(peek(p), "_")) advance(p);
                else arm.value = parse_expr(p);
                expect(p, T_ARROW, "'=>' after a switch expression's case");
                vec_push(e->inits, arm);
                vec_push(e->args, parse_expr(p));
                if (!accept(p, T_COMMA)) break;
            }
            const token *close = expect(p, T_RBRACE, "'}' after the switch expression's arms");
            e->end = close->at;
            e->end.col++;
            lhs = e;
            continue;
        }
        if (at(p, T_IS) && IS_PRECEDENCE >= min_prec) {
            lhs = parse_is(p, lhs);
            continue;
        }
        // V has float3 normal: a contextual word, as a name and then another name reads no other way
        if (at(p, T_IDENT) && word_is(peek(p), "has") && lhs->kind == E_NAME && peek_at(p, 1)->kind == T_IDENT
            && IS_PRECEDENCE >= min_prec) {
            const token *word = advance(p);
            expr *e = new_expr(E_HAS, word->at);
            e->lhs = lhs;
            e->pattern_ref = parse_type(p, "a field's type after 'has', like 'V has float3 normal'");
            e->pattern = e->pattern_ref->text;
            const token *name = expect_ident(p, "the field's name after its type, like 'V has float3 normal'");
            e->pattern_field = name->text;
            e->pattern_field_at = name->at;
            lhs = e;
            continue;
        }
        const int prec = binary_precedence(peek(p)->kind);
        if (prec == 0 || prec < min_prec) return lhs;
        const token *op = advance(p);
        expr *e = new_expr(E_BINARY, op->at);
        e->op = op->kind;
        e->lhs = lhs;
        e->rhs = parse_binary(p, prec + 1);
        lhs = e;
    }
}

// a ?? b binds looser than || and tighter than ?:, and groups to the right,
// as in C#: a ?? b ?? 0 is a ?? (b ?? 0).
static expr *parse_coalesce(parser *p)
{
    expr *lhs = parse_binary(p, 1);
    if (!at(p, T_COALESCE)) return lhs;
    const token *op = advance(p);
    expr *e = new_expr(E_COALESCE, op->at);
    e->lhs = lhs;
    deeper(p, DEEP_EXPR);
    e->rhs = parse_coalesce(p);
    p->deep -= DEEP_EXPR;
    return e;
}

// cond ? a : b binds looser than every binary operator and groups to the
// right, as in C#: a ? b : c ? d : e is a ? b : (c ? d : e).
static expr *parse_conditional(parser *p);

static expr *parse_expr(parser *p)
{
    deeper(p, DEEP_EXPR);
    expr *e = parse_conditional(p);
    p->deep -= DEEP_EXPR;
    return e;
}

static expr *parse_conditional(parser *p)
{
    expr *cond = parse_coalesce(p);
    if (!at(p, T_QUESTION)) return cond;
    const token *question = advance(p);
    expr *e = new_expr(E_CONDITIONAL, question->at);
    e->cond = cond;
    e->lhs = parse_expr(p);
    if (at(p, T_INTERP_FORMAT)) { // $"{a ? b : c}": the ':' started a format
        diag_error_purr(peek(p)->at, "in text, '?:' needs parentheses: '{(a ? b : c)}'");
        diag_note("without them, ':' starts a format, like '{x:F2}'");
        longjmp(p->fail, 1);
    }
    expect(p, T_COLON, "':' and the value for when the condition is false");
    e->rhs = parse_expr(p);
    return e;
}

// ---------------------------------------------------------------------------
// Statements

static stmt *new_stmt(const stmt_kind kind, const loc at)
{
    stmt *s = NEW(stmt);
    s->kind = kind;
    s->at = at;
    return s;
}

static stmt *parse_stmt(parser *p);

// After `out`: `Health health`, `Combat.Health health`, `List<int> found` or
// `int? best`, a type and the name of the local the argument declares, rather
// than a variable the code has. What follows the name ends the argument.
static bool at_out_decl(const parser *p)
{
    if (!at(p, T_IDENT)) return false;
    int i = skip_type(p, 0);
    if (i < 0 || peek_at(p, i)->kind != T_IDENT) return false;
    const tok_kind after = peek_at(p, i + 1)->kind;
    return after == T_COMMA || after == T_RPAREN;
}

// An argument after `out`. `out var health`, `out Health health` and, for a
// local the code changes later, `out mut var health` declare the variable
// where they're written: an E_NAME of it, with the S_VAR it declares, which
// has no value. Anything else is a variable the code has, or a part of one,
// which the checker says whether the call can make; `out _` among them, which
// leaves what the call makes out when nothing is named `_`.
static expr *parse_out_arg(parser *p)
{
    const token *word = advance(p);
    if (!at(p, T_MUT) && !at(p, T_VAR) && !at_out_decl(p)) {
        expr *e = parse_postfix(p);
        e->is_out = true;
        e->out_at = word->at;
        return e;
    }
    stmt *local = new_stmt(S_VAR, peek(p)->at);
    local->is_mut = accept(p, T_MUT);
    local->out_decl = true;
    if (!accept(p, T_VAR)) {
        const type_ref *type = parse_decl_type(p, "'var' or the type of the variable 'out' declares, like 'out var health'");
        local->type_name = type->text;
        local->type_at = type->name_at;
        local->type_qual_at = type->at;
        local->type_ref = type;
    }
    const token *name = expect_ident(p, "the name of the variable 'out' declares, like 'out var health'");
    local->name = name->text;
    local->name_at = name->at;
    expr *e = new_expr(E_NAME, name->at);
    e->name = name->text;
    e->is_out = true;
    e->out_at = word->at;
    e->out_local = local;
    local->out_arg = e;
    return e;
}

// Contextual keywords: special only where a declaration or a file header can
// start, so they can still name parameters and locals.
static bool is_decl_word(const token *word)
{
    return word_is(word, "input") || word_is(word, "view") || word_is(word, "struct") || word_is(word, "shared") || word_is(word, "event") || word_is(word, "command")
        || word_is(word, "enum") || word_is(word, "scene") || word_is(word, "local") || word_is(word, "namespace")
        || word_is(word, "using") || word_is(word, "extern") || word_is(word, "const")
        || word_is(word, "asset")
        || word_is(word, "worker")
        || word_is(word, "build") || word_is(word, "cached");
}

// Keywords that only start declarations, and the contextual ones at the start
// of a line: where recovery can safely pick up again.
bool attributes_before_field(const token *toks, int i)
{
    do { // [A(...)] [B] ...: skip to after the last ']'
        int depth = 0;
        for (; toks[i].kind != T_EOF; i++) {
            if (toks[i].kind == T_LBRACKET) depth++;
            else if (toks[i].kind == T_RBRACKET && --depth == 0) break;
        }
        if (toks[i].kind == T_EOF) return false;
        i++;
    } while (toks[i].kind == T_LBRACKET);
    const token *t = &toks[i];
    // [Snap] local float x;: a local field, where `local` then a declaration's word starts one
    if (t->kind == T_IDENT && word_is(t, "local") && toks[i + 1].kind == T_IDENT && !is_decl_word(&toks[i + 1])) {
        const tok_kind after = toks[i + 2].kind;
        return after == T_IDENT || after == T_DOT || after == T_LT || after == T_QUESTION;
    }
    return t->kind == T_IDENT && (toks[i + 1].kind == T_IDENT || toks[i + 1].kind == T_DOT || toks[i + 1].kind == T_QUESTION)
        && !is_decl_word(t);
}

// `<T, U>` from token `i` on, a generic function's type parameters: where they
// end, or `i` if there are none (or what's there isn't them).
static int skip_type_params(const parser *p, int i)
{
    if (peek_at(p, i)->kind != T_LT || peek_at(p, i + 1)->kind != T_IDENT) return i;
    int k = i + 2;
    while (peek_at(p, k)->kind == T_COMMA && peek_at(p, k + 1)->kind == T_IDENT) k += 2;
    return peek_at(p, k)->kind == T_GT ? k + 1 : i;
}

// [mut] Type Name(, `from` tokens on: a method or function, rather than a
// field or a local. With `qualified`, the name can be: `float Combat.Damage(`,
// an override's, which names what it replaces.
static bool at_method_from(const parser *p, const int from, const bool qualified)
{
    int i = from + (peek_at(p, from)->kind == T_MUT ? 1 : 0);
    if (peek_at(p, i)->kind != T_IDENT || is_decl_word(peek_at(p, i))) return false; // view Name(...)
    i = skip_type(p, i); // List<Item> Name(...), Map<int, Item> Name(...), int? Find(...)
    if (i < 0 || peek_at(p, i)->kind != T_IDENT) return false;
    i++;
    while (qualified && peek_at(p, i)->kind == T_DOT && peek_at(p, i + 1)->kind == T_IDENT) i += 2;
    i = skip_type_params(p, i); // T Max<T>(...)
    return peek_at(p, i)->kind == T_LPAREN;
}

// [mut] Type Name(: a method or function, rather than a field or a local.
static bool at_method(const parser *p)
{
    return at_method_from(p, 0, false);
}

static bool is_replace_word(const token *word)
{
    return word_is(word, "virtual") || word_is(word, "override");
}

static str word_and_space(const token *word);
static bool at_operator_from(const parser *p, int from);
static void refuse_replace_word(const token *word, const char *why);

// `virtual` and `override` before a declaration with code, as in C#. Words of
// their own only there: before a declaration's word (`virtual system`,
// `override view`, `virtual event(`, `virtual local event(`, `virtual async
// void`) or a function's or method's type and name (`virtual float Damage(`,
// `override bool Stats.IsDead(`). Anywhere else they're names like any other,
// a function's type too (`virtual Make(`). In a type's body (`in_type`), only
// a method or an operator follows one.
static bool at_replace_word(const parser *p, const bool in_type)
{
    const token *t = peek(p);
    if (t->kind != T_IDENT || !is_replace_word(t)) return false;
    const token *next = peek_at(p, 1);
    if (next->kind == T_SYSTEM || next->kind == T_COMPONENT || next->kind == T_SINGLETON) return !in_type;
    if (next->kind == T_MUT) return true; // virtual mut void Hurt(...)
    if (next->kind != T_IDENT) return false;
    const tok_kind after = peek_at(p, 2)->kind;
    if (word_is(next, "operator")) return false; // A type named so, with an operator
    if (!in_type && after == T_LPAREN) return word_is(next, "event") || word_is(next, "command"); // virtual event(Hit hit) ...
    if (!in_type && (is_decl_word(next) || word_is(next, "async") || is_replace_word(next))) {
        return after == T_IDENT || after == T_LPAREN || after == T_MUT || after == T_SYSTEM || after == T_COMPONENT
            || after == T_SINGLETON;
    }
    // A type and a name, then '(': a function's or a method's. An operator's is `Type operator`.
    return at_operator_from(p, 1) || at_method_from(p, 1, true);
}

// `predict ChasesMe(`, where a declaration starts: a name like any other everywhere else
static bool at_filter(const parser *p)
{
    const token *t = peek(p);
    return t->kind == T_IDENT && word_is(t, "predict") && peek_at(p, 1)->kind == T_IDENT
        && (peek_at(p, 2)->kind == T_LPAREN || peek_at(p, 2)->kind == T_DOT);
}

// Where recovery can pick up again: a declaration's start. `Type Name(` at
// column 1 starts a function, except in a type's body (`functions` false),
// where it's a method. Column 1 is a file's: inside a namespace block it's the
// column the block's declarations are at (unit.decl_col).
static bool at_decl_start_or_function(const parser *p, const bool functions)
{
    const token *t = peek(p);
    const int col = p->unit->decl_col; // 1, or where the namespace block being read has its declarations
    if (t->kind == T_COMPONENT || t->kind == T_SINGLETON || t->kind == T_SYSTEM) return true;
    if (t->kind == T_LBRACKET && t->at.col == col) return !attributes_before_field(p->toks, p->pos);
    if (t->kind == T_IDENT && t->at.col == col && peek_at(p, 1)->kind == T_IDENT && is_decl_word(t)) {
        // `local float x;` is a field; `local event Blink` starts a declaration
        if (!word_is(t, "local")) return true;
        const token *next = peek_at(p, 1);
        if (peek_at(p, 2)->kind != T_SEMI && (is_decl_word(next) || word_is(next, "async"))) return true;
    }
    if (t->kind == T_IDENT && t->at.col == col && peek_at(p, 1)->kind == T_LPAREN
        && (word_is(t, "event") || word_is(t, "command"))) return true;
    if (t->kind == T_IDENT && t->at.col == col && peek_at(p, 1)->kind == T_LBRACE && word_is(t, "settings")) return true;
    if (t->at.col == col && at_filter(p)) return true;
    // `virtual system ...`, `override float Combat.Damage(...)`. In a type's body a method can be virtual,
    // so there only a declaration's own word after it starts one
    if (t->kind == T_IDENT && t->at.col == col && is_replace_word(t) && at_replace_word(p, false)) {
        const token *next = peek_at(p, 1);
        if (functions || next->kind == T_SYSTEM || next->kind == T_COMPONENT || next->kind == T_SINGLETON) return true;
        if (next->kind == T_IDENT && (is_decl_word(next) || word_is(next, "async"))) return true;
    }
    if (t->kind == T_IDENT && t->at.col == col && peek_at(p, 1)->kind == T_IDENT && word_is(t, "async")) return true;
    if (t->kind == T_IDENT && t->at.col == col && peek_at(p, 1)->kind == T_SYSTEM && word_is(t, "extern")) return true; // extern system
    if (t->kind == T_IDENT && t->at.col == col && word_is(t, "local")
        && (peek_at(p, 1)->kind == T_COMPONENT || peek_at(p, 1)->kind == T_SINGLETON || peek_at(p, 1)->kind == T_SYSTEM)) {
        return true;
    }
    return functions && (t->kind == T_IDENT || t->kind == T_MUT) && t->at.col == col && at_method(p);
}

static bool at_decl_start(const parser *p)
{
    return at_decl_start_or_function(p, true);
}

// After a syntax error in a statement or field: skips to the end of it (a ';'
// at this level), stopping before the '}' that closes the enclosing block and
// before the next declaration.
static void skip_statement(parser *p)
{
    int depth = 0;
    while (!at(p, T_EOF) && !at_decl_start(p)) {
        const tok_kind kind = peek(p)->kind;
        if (kind == T_RBRACE && depth == 0) return;
        advance(p);
        if (kind == T_LBRACE) depth++;
        else if (kind == T_RBRACE) depth--;
        else if (kind == T_SEMI && depth == 0) return;
    }
}

// Runs one statement or field parser, recovering from a syntax error in it.
// Returns false if it failed; the parser then stands after the broken part.
#define RECOVERING(p, action)                                                  \
    do {                                                                       \
        jmp_buf outer_;                                                        \
        const int deep_ = (p)->deep;                                           \
        memcpy(outer_, (p)->fail, sizeof outer_);                              \
        if (setjmp((p)->fail) == 0) {                                          \
            action;                                                            \
        } else {                                                               \
            (p)->has_rest = false;                                             \
            (p)->deep = deep_;                                                 \
            skip_statement(p);                                                 \
        }                                                                      \
        memcpy((p)->fail, outer_, sizeof outer_);                              \
    } while (0)

static stmt *parse_block(parser *p)
{
    const token *open = expect(p, T_LBRACE, "'{'");
    stmt *s = new_stmt(S_BLOCK, open->at);
    while (!at(p, T_RBRACE)) {
        if (at(p, T_EOF) || (p->recover && at_decl_start(p))) {
            if (!p->recover) fail_at(p, peek(p), "'}'");
            diag_error_purr(peek(p)->at, "expected '}' to close the block on line %d", open->at.line);
            s->end = peek(p)->at;
            return s;
        }
        if (p->recover) RECOVERING(p, vec_push(s->stmts, parse_stmt(p)));
        else vec_push(s->stmts, parse_stmt(p));
    }
    s->end = peek(p)->at;
    advance(p);
    return s;
}

static bool is_assign_op(const tok_kind kind)
{
    return kind == T_ASSIGN || kind == T_PLUS_ASSIGN || kind == T_MINUS_ASSIGN
        || kind == T_STAR_ASSIGN || kind == T_SLASH_ASSIGN || kind == T_PERCENT_ASSIGN
        || kind == T_SHL_ASSIGN || kind == T_SHR_ASSIGN || kind == T_AMP_ASSIGN
        || kind == T_PIPE_ASSIGN || kind == T_CARET_ASSIGN;
}

// [mut] (var | Type) name = value;
static stmt *parse_var(parser *p)
{
    const token *first = peek(p);
    stmt *s = new_stmt(S_VAR, first->at);
    s->is_mut = accept(p, T_MUT);
    if (!accept(p, T_VAR)) {
        const type_ref *type = parse_decl_type(p, "'var' or a type");
        s->type_name = type->text;
        s->type_at = type->name_at;
        s->type_qual_at = type->at;
        s->type_ref = type;
    }
    const token *name = expect_ident(p, "variable name");
    s->name = name->text;
    s->name_at = name->at;
    if (at(p, T_SEMI) && s->type_name.len > 0) {
        advance(p);
        s->delayed = true;
        return s;
    }
    if (!at(p, T_ASSIGN)) {
        diag_error_purr(name->at, "local variable '" STR_FMT "' needs a value or a type", STR_ARG(s->name));
        diag_note("write 'var " STR_FMT " = ...;', or a type to set it later, like 'int " STR_FMT ";'",
                  STR_ARG(s->name), STR_ARG(s->name));
        longjmp(p->fail, 1);
    }
    advance(p);
    s->value = parse_expr(p);
    expect(p, T_SEMI, "';'");
    return s;
}

// switch (value) { case A: ... break; case B: case C: ... break; default: ... break; }
// Labels in a row share one section.
static stmt *parse_switch(parser *p)
{
    const token *keyword = advance(p);
    stmt *s = new_stmt(S_SWITCH, keyword->at);
    expect(p, T_LPAREN, "'(' after 'switch'");
    s->cond = parse_expr(p);
    expect(p, T_RPAREN, "')' after the switch's value");
    const token *open = expect(p, T_LBRACE, "'{' and the switch's cases");
    while (!at(p, T_RBRACE)) {
        if (at(p, T_EOF) || (p->recover && at_decl_start(p))) {
            if (!p->recover) fail_at(p, peek(p), "'}'");
            diag_error_purr(peek(p)->at, "expected '}' to close the switch on line %d", open->at.line);
            s->end = peek(p)->at;
            return s;
        }
        if (!at(p, T_CASE) && !at(p, T_DEFAULT)) fail_at(p, peek(p), "'case' or 'default'");
        switch_case section = {0};
        while (at(p, T_CASE) || at(p, T_DEFAULT)) {
            const token *label = advance(p);
            vec_push(section.label_at, label->at);
            expr *value = label->kind == T_CASE ? parse_expr(p) : NULL;
            vec_push(section.labels, value);
            expect(p, T_COLON, label->kind == T_CASE ? "':' after the case's value" : "':' after 'default'");
        }
        while (!at(p, T_CASE) && !at(p, T_DEFAULT) && !at(p, T_RBRACE) && !at(p, T_EOF)
               && !(p->recover && at_decl_start(p))) {
            if (p->recover) RECOVERING(p, vec_push(section.body, parse_stmt(p)));
            else vec_push(section.body, parse_stmt(p));
        }
        vec_push(s->cases, section);
    }
    s->end = peek(p)->at;
    advance(p);
    return s;
}

// `Type name`, `Combat.Stats name` or `int? name =`: a local's declaration,
// rather than an expression.
static bool at_local_decl(const parser *p)
{
    const token *t = peek(p);
    if (t->kind != T_IDENT) return false;
    if (word_is(t, "local") && word_is(peek_at(p, 1), "Spawn") && peek_at(p, 2)->kind == T_LPAREN) return false;
    if (word_is(t, "local") && word_is(peek_at(p, 1), "Scene") && peek_at(p, 2)->kind == T_DOT) return false; // local Scene.Load(...)
    if (generic_name(t->text) && peek_at(p, 1)->kind == T_LT) {
        const int end = skip_type(p, 0);
        return end > 0 && peek_at(p, end)->kind == T_IDENT;
    }
    int next = 1;
    while (peek_at(p, next)->kind == T_DOT && peek_at(p, next + 1)->kind == T_IDENT) next += 2;
    if (peek_at(p, next)->kind == T_IDENT) return true;
    if (peek_at(p, next)->kind == T_LT) { // Pair<int> best, Geo.Stack<Item> items: no expression reads `a < b > c`
        const int end = skip_type(p, 0);
        return end > 0 && peek_at(p, end)->kind == T_IDENT;
    }
    if (peek_at(p, next)->kind == T_LBRACKET) { // int[32] cells = ..., rather than cells[i] = ...
        const int end = skip_type(p, 0);
        if (end < 0) return false;
        if (peek_at(p, end - 1)->kind != T_QUESTION) return peek_at(p, end)->kind == T_IDENT;
        next = end - 1; // int[32]? cells = ..., rather than cells[i] ? a : b
    }
    const tok_kind after = peek_at(p, next + 2)->kind;
    return peek_at(p, next)->kind == T_QUESTION && peek_at(p, next + 1)->kind == T_IDENT
        && (after == T_ASSIGN || after == T_SEMI);
}

// i++, --i, x = y, x += y or a call: a statement without its ';', as a for's
// step and as the start of most statements.
static stmt *parse_simple(parser *p)
{
    expr *e = parse_expr(p);
    if (e->kind == E_STEP) return e->step; // ++i or i++ alone: its assignment, as nothing takes its value
    if (e->kind == E_NAME && str_eq_c(e->name, "_") && at(p, T_ASSIGN)) {
        // `_ = Compute();`: the value is worked out and dropped, on purpose. It's a variable no code
        // can name, so everything a variable's value goes through is this one's too.
        advance(p);
        stmt *s = new_stmt(S_VAR, e->at);
        char *name = arena_alloc(48);
        snprintf(name, 48, "_dropped_%d_%d", e->at.line, e->at.col);
        s->name = str_from(name);
        s->name_at = e->at;
        s->discard = true;
        s->read = true; // Nothing reads it, which is the point
        s->value = parse_expr(p);
        return s;
    }
    if (is_assign_op(peek(p)->kind)) {
        const token *op = advance(p);
        stmt *s = new_stmt(S_ASSIGN, op->at);
        s->target = e;
        s->op = op->kind;
        s->value = parse_expr(p);
        return s;
    }
    stmt *s = new_stmt(S_EXPR, e->at);
    s->value = e;
    return s;
}

// for (init; cond; step) body, each part optional: for (var i = 0; i < n; i++)
static stmt *parse_for(parser *p)
{
    const token *keyword = advance(p);
    stmt *s = new_stmt(S_FOR, keyword->at);
    expect(p, T_LPAREN, "'(' after 'for'");
    if (!accept(p, T_SEMI)) {
        const token *t = peek(p);
        if (t->kind == T_MUT || t->kind == T_VAR || at_local_decl(p)) {
            s->init = parse_var(p); // Takes the ';'
            s->init->loop_var = true;
        } else {
            s->init = parse_simple(p);
            expect(p, T_SEMI, "';' after the for's start");
        }
    }
    if (!at(p, T_SEMI)) s->cond = parse_expr(p);
    expect(p, T_SEMI, "';' after the for's condition");
    if (!at(p, T_RPAREN)) s->step = parse_simple(p);
    expect(p, T_RPAREN, "')' after the for's step");
    s->then_stmt = parse_stmt(p);
    return s;
}

static decl *parse_const(parser *p);

#include "state_forms.inc"

static stmt *parse_one_stmt(parser *p);

static stmt *parse_stmt(parser *p)
{
    deeper(p, DEEP_STMT);
    stmt *s = parse_one_stmt(p);
    p->deep -= DEEP_STMT;
    return s;
}

static stmt *parse_one_stmt(parser *p)
{
    const token *t = peek(p);
    switch (t->kind) {
    case T_LBRACE:
        return parse_block(p);

    case T_IF: {
        advance(p);
        stmt *s = new_stmt(S_IF, t->at);
        expect(p, T_LPAREN, "'(' after 'if'");
        s->cond = parse_expr(p);
        expect(p, T_RPAREN, "')' after condition");
        s->then_stmt = parse_stmt(p);
        if (accept(p, T_ELSE)) s->else_stmt = parse_stmt(p);
        return s;
    }

    case T_RETURN: {
        advance(p);
        stmt *s = new_stmt(S_RETURN, t->at);
        if (!at(p, T_SEMI)) s->value = parse_expr(p); // Only methods return values; the checker says so
        expect(p, T_SEMI, "';'");
        return s;
    }

    case T_FAIL: { // fail ParseError.Empty;
        advance(p);
        stmt *s = new_stmt(S_FAIL, t->at);
        if (at(p, T_SEMI)) {
            diag_error_purr(t->at, "'fail' needs an error, like 'fail ParseError.Empty;'");
            longjmp(p->fail, 1);
        }
        s->value = parse_expr(p);
        expect(p, T_SEMI, "';'");
        return s;
    }

    case T_MUT:
    case T_VAR:
        return parse_var(p);

    case T_SWITCH:
        return parse_switch(p);

    case T_BREAK:
    case T_CONTINUE: {
        advance(p);
        stmt *s = new_stmt(t->kind == T_BREAK ? S_BREAK : S_CONTINUE, t->at);
        expect(p, T_SEMI, "';'");
        return s;
    }

    case T_WHILE: {
        advance(p);
        stmt *s = new_stmt(S_WHILE, t->at);
        expect(p, T_LPAREN, "'(' after 'while'");
        s->cond = parse_expr(p);
        expect(p, T_RPAREN, "')' after the condition");
        s->then_stmt = parse_stmt(p);
        return s;
    }

    case T_FOR:
        return parse_for(p);

    case T_FOREACH: {
        // foreach (var name in list) or foreach (Type name in list)
        advance(p);
        stmt *s = new_stmt(S_FOREACH, t->at);
        expect(p, T_LPAREN, "'(' after 'foreach'");
        s->ref = accept_ref(p);
        if (!accept(p, T_VAR)) {
            const type_ref *type = parse_type(p, "'var' or the elements' type");
            s->type_name = type->text;
            s->type_at = type->name_at;
            s->type_qual_at = type->at;
            s->type_ref = type;
        }
        const token *name = expect_ident(p, "the variable for each element");
        s->name = name->text;
        s->name_at = name->at;
        if (!at(p, T_IDENT) || !word_is(peek(p), "in")) fail_at(p, peek(p), "'in' and the list");
        advance(p);
        s->value = parse_expr(p);
        expect(p, T_RPAREN, "')' after the list");
        s->then_stmt = parse_stmt(p);
        return s;
    }

    case T_INDEXED: {
        // indexed foreach (...) or indexed parallel (...): the loop promises to visit only rows its guard can pass
        advance(p);
        if (!at(p, T_FOREACH) && !at(p, T_PARALLEL)) {
            diag_error_purr(peek(p)->at, "'indexed' must come before a loop: 'indexed foreach (...)' or 'indexed parallel "
                       "(...)'");
            longjmp(p->fail, 1);
        }
        stmt *s = parse_stmt(p);
        s->indexed = true;
        s->indexed_at = t->at;
        return s;
    }

    case T_PARALLEL: {
        // parallel (var at in cells), or by blocks: parallel (var at in cells by 2 offset shift)
        advance(p);
        stmt *s = new_stmt(S_PARALLEL, t->at);
        expect(p, T_LPAREN, "'(' after 'parallel'");
        if (!accept(p, T_VAR)) {
            const type_ref *type = parse_type(p, "'var' or the position's type");
            s->type_name = type->text;
            s->type_at = type->name_at;
            s->type_qual_at = type->at;
            s->type_ref = type;
        }
        const token *name = expect_ident(p, "the variable for each step's place");
        s->name = name->text;
        s->name_at = name->at;
        if (!at(p, T_IDENT) || !word_is(peek(p), "in")) fail_at(p, peek(p), "'in' and the grid");
        advance(p);
        s->value = parse_expr(p);
        if (at(p, T_IDENT) && word_is(peek(p), "by")) {
            advance(p);
            s->by = parse_expr(p);
        }
        if (at(p, T_IDENT) && word_is(peek(p), "offset")) {
            advance(p);
            s->offset = parse_expr(p);
        }
        expect(p, T_RPAREN, "')' after the grid");
        s->then_stmt = parse_stmt(p);
        return s;
    }

    default: {
        // `Type name = ...` declares a local: two identifiers in a row, the
        // first maybe qualified, as in `Combat.Stats stats = ...`.
        if (t->kind == T_IDENT && word_is(t, "const") && peek_at(p, 1)->kind == T_IDENT
            && peek_at(p, 2)->kind == T_IDENT) {
            diag_error_purr(t->at, "a constant must be at the top of a file, outside any code");
            diag_note("for a local, remove 'const': '" STR_FMT " " STR_FMT " = ...;'", STR_ARG(peek_at(p, 1)->text),
                      STR_ARG(peek_at(p, 2)->text));
            longjmp(p->fail, 1);
        }
        if (accept_ref(p)) {
            stmt *s = parse_var(p);
            s->ref = true;
            return s;
        }
        if (at_local_decl(p)) return parse_var(p);
        if (at_state_form(p, "machine")) return parse_machine(p);
        if (at_state_form(p, "tree")) return parse_tree(p);

        stmt *s = parse_simple(p);
        if (s->kind == S_EXPR && s->value->block) { // items.RemoveAll(one) { ... }, with a ';' or without
            accept(p, T_SEMI);
            return s;
        }
        // A call's block: Foldout("Audio") { ... }
        if (s->kind == S_EXPR && at(p, T_LBRACE) && (s->value->kind == E_CALL || s->value->kind == E_METHOD)) {
            s->value->block = parse_block(p);
            return s;
        }
        // Calls listed with commas before one block: Panel(area), Row() { ... }. It
        // means what nesting them in that order does: each one's block is the call after it.
        if (s->kind == S_EXPR && at(p, T_COMMA) && (s->value->kind == E_CALL || s->value->kind == E_METHOD)) {
            stmt *last = s;
            while (accept(p, T_COMMA)) {
                const token *start = peek(p);
                stmt *next = parse_simple(p);
                if (next->kind != S_EXPR || (next->value->kind != E_CALL && next->value->kind != E_METHOD)) {
                    diag_error_purr(start->at, "only calls that take a block can be listed with commas");
                    diag_note("end a statement with ';', or write 'Panel(area), Row() { ... }'");
                    longjmp(p->fail, 1);
                }
                last->value->block = next;
                last->value->stacked = true;
                last = next;
            }
            last->value->stacked = true;
            if (!at(p, T_LBRACE)) {
                diag_error_purr(peek(p)->at, "calls listed with commas need a block: expected '{'");
                diag_note("end a call that takes no block with ';'");
                longjmp(p->fail, 1);
            }
            last->value->block = parse_block(p);
            return s;
        }
        expect(p, T_SEMI, "';'");
        return s;
    }
    }
}

// ---------------------------------------------------------------------------
// Declarations

static decl *new_decl(const decl_kind kind, const token *name)
{
    decl *d = NEW(decl);
    d->kind = kind;
    d->name = name->text;
    d->at = name->at;
    return d;
}

// A declaration's name where it's declared: one word. After `override` it's
// the name of what the declaration replaces, written as any reference to it
// is, so it can be qualified: `Combat.Move`, or a method's `Combat.Stats.Hurt`.
// The declaration is named by the last part, and keeps the whole.
static decl *new_named_decl(parser *p, const decl_kind kind, const char *what)
{
    if (!p->overriding) return new_decl(kind, expect_ident(p, what));
    const qname q = parse_qname(p, what);
    decl *d = NEW(decl);
    d->kind = kind;
    int dot = q.text.len - 1;
    while (dot >= 0 && q.text.ptr[dot] != '.') dot--;
    d->name = (str){q.text.ptr + dot + 1, q.text.len - dot - 1};
    d->at = q.name_at;
    d->override_name = q.text;
    d->override_qual_at = q.at;
    return d;
}

// Sample() { ... } inside an input declaration, maybe taking local singletons.
static void parse_sample(parser *p, decl *d, const token *name)
{
    const bool spelled_sample = word_is(name, "Sample") || word_is(name, "sample");
    if (d->kind != DECL_INPUT) {
        if (spelled_sample) diag_error_purr(name->at, "only an input can have Sample");
        else diag_error_purr(name->at, "only an input can have methods; give fields defaults instead of a constructor");
        longjmp(p->fail, 1);
    }
    if (d->body) {
        diag_error_purr(name->at, "an input can only have one Sample");
        longjmp(p->fail, 1);
    }
    if (word_is(name, "sample")) {
        diag_error_purr(name->at, "write 'Sample()' with a capital S");
    } else if (!spelled_sample) {
        diag_error_purr(name->at, "an input reads the devices in 'Sample()'");
    }
    d->body_at = name->at;
    expect(p, T_LPAREN, "'('");
    if (!at(p, T_RPAREN)) {
        do {
            param prm = {0};
            accept_ref(p); // (What an input reads stays what it is)
            prm.at = peek(p)->at;
            prm.type_at = peek(p)->at;
            prm.type_name = expect_ident(p, "parameter type")->text;
            prm.name_at = peek(p)->at;
            prm.name = expect_ident(p, "parameter name")->text;
            vec_push(d->params, prm);
        } while (accept(p, T_COMMA));
    }
    expect(p, T_RPAREN, "')' after parameters");
    d->body = parse_block(p);
}

// Sanitize() { ... } inside an input declaration.
static void parse_sanitize(parser *p, decl *d, const token *name)
{
    if (d->kind != DECL_INPUT) {
        diag_error_purr(name->at, "only an input can have Sanitize");
        longjmp(p->fail, 1);
    }
    if (d->sanitize) {
        diag_error_purr(name->at, "an input can only have one Sanitize");
        longjmp(p->fail, 1);
    }
    if (name->text.ptr[0] == 's') diag_error_purr(name->at, "write 'Sanitize()' with a capital S");
    d->sanitize_at = name->at;
    expect(p, T_LPAREN, "'('");
    expect(p, T_RPAREN, "')': Sanitize takes no parameters");
    d->sanitize = parse_block(p);
}

// Extrapolate() adjusts the previous input when a client guesses a future tick.
static void parse_extrapolate(parser *p, decl *d, const token *name)
{
    if (d->kind != DECL_INPUT) {
        diag_error_purr(name->at, "only an input can have Extrapolate");
        longjmp(p->fail, 1);
    }
    if (d->extrapolate) {
        diag_error_purr(name->at, "an input can only have one Extrapolate");
        longjmp(p->fail, 1);
    }
    if (word_is(name, "Predict")) diag_error_purr(name->at, "an input's 'Predict()' is now 'Extrapolate()'");
    else if (name->text.ptr[0] == 'e') diag_error_purr(name->at, "write 'Extrapolate()' with a capital E");
    d->extrapolate_at = name->at;
    expect(p, T_LPAREN, "'('");
    expect(p, T_RPAREN, "')': Extrapolate takes no parameters");
    d->extrapolate = parse_block(p);
}

// [Clamp(-1, 1)] before a field. Unlike a declaration's attributes, the
// arguments are values.
static void parse_field_attributes(parser *p)
{
    expect(p, T_LBRACKET, "'['");
    do {
        attribute a = {0};
        const token *name = expect_ident(p, "attribute name");
        a.name = name->text;
        a.at = name->at;
        if (accept(p, T_LPAREN)) {
            if (!at(p, T_RPAREN)) {
                do {
                    vec_push(a.values, parse_expr(p));
                } while (accept(p, T_COMMA));
            }
            expect(p, T_RPAREN, "')' after the attribute's arguments");
        }
        vec_push(p->field_pending, a);
    } while (accept(p, T_COMMA));
    expect(p, T_RBRACKET, "']' after attributes");
}

// `local` before a field: the word, then the field's type and its name.
static bool at_local_field(const parser *p)
{
    return at_word_before_type(p, "local");
}

// Accessors are ordinary methods, with independent syntax trees for each
// component placement just like methods written with parentheses.
static void parse_property(parser *p, decl *owner, const type_ref *type, const token *name)
{
    property *prop = NEW(property);
    prop->name = name->text;
    prop->at = name->at;
    prop->type_ref = type;
    prop->owner = owner;
    vec_push(owner->properties, prop);
    expect(p, T_LBRACE, "'{' before property accessors");
    while (!at(p, T_RBRACE)) {
        const token *word = expect_ident(p, "'get' or 'set'");
        const bool set = word_is(word, "set");
        if (!set && !word_is(word, "get")) fail_at(p, word, "'get' or 'set'");
        if (set ? prop->set != NULL : prop->get != NULL) {
            diag_error_purr(word->at, "a property can only have one '%s' accessor", set ? "set" : "get");
            longjmp(p->fail, 1);
        }
        decl *m = new_decl(DECL_METHOD, name);
        m->unit = p->unit;
        m->owner = owner;
        m->accessor = prop;
        m->is_mut_method = set;
        m->return_type_name = set ? str_from("void") : type->text;
        m->return_type_at = type->name_at;
        m->return_type_qual_at = type->at;
        m->return_type_ref = set ? NULL : type;
        if (set) {
            param value = {0};
            value.name = str_from("value");
            value.name_at = value.at = word->at;
            value.type_name = type->text;
            value.type_ref = type;
            value.type_at = type->name_at;
            value.type_qual_at = type->at;
            value.function_param = true;
            vec_push(m->params, value);
        }
        const int body_start = p->pos;
        m->body_at = word->at;
        m->body = parse_block(p);
        m->end = m->body->end;
        if (owner->kind == DECL_COMPONENT) {
            parser placement = *p;
            placement.pos = body_start;
            decl *local = NEW(decl);
            *local = *m;
            local->params.items = NULL;
            local->params.count = local->params.cap = 0;
            if (set) vec_push(local->params, m->params.items[0]);
            local->body = parse_block(&placement);
            m->placement_method = local;
        }
        if (set) prop->set = m;
        else prop->get = m;
        vec_push(owner->methods, m);
    }
    if (!prop->get && !prop->set) fail_at(p, peek(p), "'get' or 'set' in the property");
    prop->end = peek(p)->at;
    advance(p);
}

// [local] Type name; [= default]; or Type name { get { ... } set { ... } }
static void parse_field(parser *p, decl *d)
{
    // `local List<Vertex3> verts;`: this machine's, outside the match
    const token *local = at_local_field(p) ? advance(p) : NULL;
    const type_ref *type = parse_decl_type(p, "field type or '}'");
    const token *field_name = expect_ident(p, "field name");
    if (at(p, T_LBRACE)) {
        if (local || p->field_pending.count) {
            diag_error_purr(field_name->at, "a computed property can't be 'local' or have field attributes: put them on its "
                       "backing field");
            longjmp(p->fail, 1);
        }
        parse_property(p, d, type, field_name);
        return;
    }
    field f = {0};
    if (local) {
        f.is_local = true;
        f.local_at = local->at;
    }
    f.name = field_name->text;
    f.at = field_name->at;
    f.type_name = type->text;
    f.type_at = type->name_at;
    f.type_qual_at = type->at;
    f.type_ref = type;
    f.attributes.items = p->field_pending.items;
    f.attributes.count = p->field_pending.count;
    f.attributes.cap = p->field_pending.cap;
    p->field_pending.items = NULL;
    p->field_pending.count = p->field_pending.cap = 0;
    if (accept(p, T_ASSIGN)) f.default_value = parse_expr(p);
    expect(p, T_SEMI, "';' after field");
    vec_push(d->fields, f);
}

static void parse_query_params(parser *p, decl *d);

// (Type name, ...): a method's, function's or operator's parameters, or a function's `given` ones.
static void parse_routine_param_list(parser *p, decl *m)
{
    expect(p, T_LPAREN, "'('");
    if (!at(p, T_RPAREN)) {
        do {
            param prm = {0};
            prm.at = peek(p)->at;
            if ((at(p, T_MUT) || (at(p, T_IDENT) && word_is(peek(p), "out")))
                && peek_at(p, 1)->kind == T_IDENT && word_is(peek_at(p, 1), "query")
                && peek_at(p, 2)->kind == T_LPAREN) {
                diag_error_purr(peek(p)->at, "a query parameter can't be 'mut' or 'out'");
                longjmp(p->fail, 1);
            }
            if (at(p, T_IDENT) && word_is(peek(p), "query") && peek_at(p, 1)->kind == T_LPAREN) {
                advance(p);
                prm.mode = PARAM_QUERY;
                prm.function_param = true;
                decl nested = {0};
                parse_query_params(p, &nested);
                prm.query.items = nested.params.items;
                prm.query.count = nested.params.count;
                prm.query.cap = nested.params.cap;
                prm.name_at = peek(p)->at;
                prm.name = expect_ident(p, "query parameter name")->text;
                if (at(p, T_ASSIGN)) {
                    diag_error_purr(peek(p)->at, "a query parameter can't have a default");
                    longjmp(p->fail, 1);
                }
                vec_push(m->params, prm);
                continue;
            }
            if (at(p, T_IDENT) && word_is(peek(p), "local")) {
                prm.placement_at = advance(p)->at;
                prm.placement_local = true;
            }
            const token *mut = at(p, T_MUT) ? advance(p) : NULL;
            prm.mode = mut ? PARAM_MUT : PARAM_READ;
            if (!prm.placement_local && at(p, T_IDENT) && word_is(peek(p), "local")) {
                prm.placement_at = advance(p)->at;
                prm.placement_local = true;
            }
            // `in Stats stats`: `in` before a type and a name (the checker says what it's for)
            if (prm.mode == PARAM_READ && at_word_before_type(p, "in")) {
                advance(p);
                if (m->is_extern) prm.mode = PARAM_IN;
                else prm.itself = p->prog->uses_givens = true;
            }
            // `out Health health`: `out` before a type and a name, as in C#. The call makes the caller's variable,
            // so it's a `mut` parameter to everything but what checks that the code assigns it
            if (prm.mode != PARAM_IN && at_word_before_type(p, "out")) {
                if (mut) {
                    diag_error_purr(mut->at, "a parameter can't be both 'out' and 'mut': remove 'mut'");
                    diag_note("like 'bool TryFind(Entity target, out Health health)'");
                    const token *word = peek(p);
                    if (word->at.line == mut->at.line) { // What editors offer: `mut out` as `out`
                        suggest_replacement((str){mut->text.ptr, (int)(word->text.ptr + word->text.len - mut->text.ptr)}, "out");
                    }
                    longjmp(p->fail, 1);
                }
                prm.out_at = advance(p)->at;
                prm.is_out = true;
                prm.mode = PARAM_MUT;
            }
            // `verified Health health` is a view's parameter: a function takes the value it's passed
            if (at_word_before_type(p, "verified")) {
                diag_error_purr(peek(p)->at, "a function's parameter can't be 'verified'");
                diag_note("use it in the view and pass the value on: 'view Name(verified Health health) { "
                          "Show(health); }'");
                longjmp(p->fail, 1);
            }
            const bool ref = accept_ref(p);
            prm.place = ref && mut;
            prm.ref = ref && !mut;
            if (prm.ref) p->prog->uses_givens = true; // (given_read_edit)
            prm.function_param = true;
            const type_ref *type = parse_decl_type(p, "parameter type");
            prm.type_name = type->text;
            prm.type_qual_at = type->at;
            prm.type_ref = type;
            prm.type_at = type->name_at;
            prm.name_at = peek(p)->at;
            prm.name = expect_ident(p, "parameter name")->text;
            if (accept(p, T_ASSIGN)) { // float multiplier = 1
                const token *first = peek(p);
                prm.default_value = parse_expr(p);
                const token *last = &p->toks[p->pos - 1];
                // As written, with the quotes a text token leaves out
                const char *start = first->text.ptr - (first->kind == T_STRING ? 1 : 0);
                const char *end = last->text.ptr + last->text.len + (last->kind == T_STRING ? 1 : 0);
                prm.default_text = (str){start, (int)(end - start)};
            }
            vec_push(m->params, prm);
        } while (accept(p, T_COMMA));
    }
    expect(p, T_RPAREN, "')' after parameters");
}

static void parse_routine_params(parser *p, decl *m)
{
    parse_routine_param_list(p, m);
    // `given (Weapon purrSelf, Time time)`: what its own text names of its caller (given.inc). Only a keyword here.
    if (at(p, T_IDENT) && word_is(peek(p), "given") && peek_at(p, 1)->kind == T_LPAREN) {
        m->given_at = advance(p)->at;
        decl clause = {0};
        parse_routine_param_list(p, &clause);
        for (int i = 0; i < clause.params.count; i++) {
            param *g = &clause.params.items[i];
            g->given = true;
            if (!g->default_value && !g->is_out) continue;
            diag_error_purr(g->name_at, "what a function is given can't %s", g->is_out ? "be 'out'" : "have a default");
            longjmp(p->fail, 1);
        }
        m->givens.items = clause.params.items;
        m->givens.count = clause.params.count;
        m->givens.cap = clause.params.cap;
        p->prog->uses_givens = true;
    }
    // `fails ParseError`: the error it can end with. Only a keyword here.
    if (at(p, T_IDENT) && word_is(peek(p), "fails")) {
        m->fails_at = advance(p)->at;
        const type_ref *error = parse_type(p, "the error it fails with, like 'fails ParseError'");
        m->fails_name = error->text;
        m->fails_type_at = error->name_at;
        m->fails_type_qual_at = error->at;
        m->fails_ref = error;
    }
    if (at(p, T_IDENT) && word_is(peek(p), "purr_ref")) { // A front end's function that gives another name of a place: refs.h
        advance(p);
        p->prog->from_front_end = m->gives_ref = true;
    }
}

// (Type name, ...) { ... }: the rest of a method, function or operator.
static void parse_routine_rest(parser *p, decl *m, const token *name)
{
    parse_routine_params(p, m);
    m->body_at = name->at;
    m->body = parse_block(p);
    m->end = m->body->end;
}

// extern float Noise(float x, float y);: a function written in C, which the
// game's C files or libraries define.
static decl *parse_extern(parser *p)
{
    // `extern view Name(...)` and `extern event(Hit hit) Name(...)`: C can be a system, and nothing else the engine runs
    const bool view = word_is(peek(p), "view") && peek_at(p, 1)->kind == T_IDENT && peek_at(p, 2)->kind == T_LPAREN;
    const bool handler = (word_is(peek(p), "event") || word_is(peek(p), "command")) && peek_at(p, 1)->kind == T_LPAREN;
    const bool filter = at_filter(p);
    if (view || handler || filter) {
        diag_error_purr(peek(p)->at, "%s can't be written in C yet, only a system can: 'extern system Name(...);'", view ?
                   "a view" : filter ? "a filter" : "an event handler");
        diag_note("write it in Purr, and call an 'extern' function from it");
        longjmp(p->fail, 1);
    }
    const type_ref *ret = parse_decl_type(p, "return type");
    const token *name = expect_ident(p, "function name");
    decl *m = new_decl(DECL_FUNCTION, name);
    m->unit = p->unit;
    m->is_extern = true;
    m->return_type_name = ret->text;
    m->return_type_at = ret->name_at;
    m->return_type_qual_at = ret->at;
    m->return_type_ref = ret;
    parse_routine_params(p, m);
    m->body_at = name->at;
    if (at(p, T_LBRACE)) {
        diag_error_purr(peek(p)->at, "an extern function can't have a body: its code is in C");
        diag_note("end it with ';', like 'extern float Noise(float x);', or remove 'extern'");
        longjmp(p->fail, 1);
    }
    m->end = expect(p, T_SEMI, "';' after the extern function")->at;
    return m;
}

// const int MAX_HEALTH = 100;: a constant, at the top of a file.
static decl *parse_const(parser *p)
{
    if (peek(p)->kind == T_IDENT && peek_at(p, 1)->kind == T_ASSIGN) {
        diag_error_purr(peek(p)->at, "a constant needs a type: 'const int " STR_FMT " = ...;'", STR_ARG(peek(p)->text));
        longjmp(p->fail, 1);
    }
    const type_ref *type = parse_type(p, "the constant's type");
    const token *name = expect_ident(p, "constant name");
    decl *d = new_decl(DECL_CONST, name);
    d->unit = p->unit;
    d->return_type_name = type->text;
    d->return_type_at = type->name_at;
    d->return_type_qual_at = type->at;
    d->return_type_ref = type;
    if (!at(p, T_ASSIGN)) {
        diag_error_purr(peek(p)->at, "a constant needs a value: 'const " STR_FMT " " STR_FMT " = ...;'", STR_ARG(type->text),
                   STR_ARG(name->text));
        if (at(p, T_LBRACE)) diag_note("to compute it, call a function: 'const " STR_FMT " " STR_FMT " = Make();'",
                                       STR_ARG(type->text), STR_ARG(name->text));
        longjmp(p->fail, 1);
    }
    advance(p);
    d->value = parse_expr(p);
    d->end = expect(p, T_SEMI, "';' after the constant")->at;
    return d;
}

// asset Grid2<Color> hero = "art/hero.png";: a file's contents under a name,
// at the top of a file. Its value is its path, a
// constant text, which the checker resolves, or what build code makes, like
// 'asset Grid2<Color> board = Checker(64);'.
static decl *parse_asset(parser *p)
{
    if (peek(p)->kind == T_IDENT && peek_at(p, 1)->kind == T_ASSIGN) {
        diag_error_purr(peek(p)->at, "an asset needs a type: 'asset Grid2<Color> " STR_FMT " = \"art/" STR_FMT ".png\";'",
                   STR_ARG(peek(p)->text), STR_ARG(peek(p)->text));
        diag_note("use string, List<byte> or Grid2<Color>, or a List or Map<string, ...> of one for a glob");
        longjmp(p->fail, 1);
    }
    const type_ref *type = parse_type(p, "the asset's type");
    const token *name = expect_ident(p, "asset name");
    decl *d = new_decl(DECL_ASSET, name);
    d->unit = p->unit;
    d->return_type_name = type->text;
    d->return_type_at = type->name_at;
    d->return_type_qual_at = type->at;
    d->return_type_ref = type;
    if (!at(p, T_ASSIGN)) {
        diag_error_purr(peek(p)->at, "an asset needs its file's path, relative to this file: 'asset " STR_FMT " " STR_FMT
                   " = \"...\";'", STR_ARG(type->text), STR_ARG(name->text));
        diag_note("or make it with build code: 'asset " STR_FMT " " STR_FMT " = Make();'", STR_ARG(type->text),
                  STR_ARG(name->text));
        longjmp(p->fail, 1);
    }
    advance(p);
    d->value = parse_expr(p);
    if (at(p, T_LBRACE)) {
        diag_error_purr(peek(p)->at, "an asset can't have a block");
        diag_note("to make or change it with code, call a function: 'asset " STR_FMT " " STR_FMT " = Outlined(source, "
                  "Color.red);'", STR_ARG(type->text), STR_ARG(name->text));
        longjmp(p->fail, 1);
    }
    d->end = expect(p, T_SEMI, "';' after the asset's value")->at;
    return d;
}

static decl *parse_alias(parser *p)
{
    const token *name = expect_ident(p, "a type alias name");
    decl *d = new_decl(DECL_ALIAS, name);
    if (at(p, T_LT)) {
        diag_error_purr(peek(p)->at, "a type alias can't have type parameters: write 'using Name = Type;'");
        longjmp(p->fail, 1);
    }
    expect(p, T_ASSIGN, "'=' and the aliased type, like 'using Point = float3;'");
    d->alias_ref = parse_decl_type(p, "the aliased type");
    d->end = expect(p, T_SEMI, "';' after the type alias")->at;
    return d;
}

// name = value;: one of the settings in a settings block, which the checker
// knows the types of.
static void parse_setting(parser *p, decl *d)
{
    int past = 1; // `Type name =`: past a qualified type's parts
    while (peek_at(p, past)->kind == T_DOT && peek_at(p, past + 1)->kind == T_IDENT) past += 2;
    if (at(p, T_IDENT) && peek_at(p, past)->kind == T_IDENT) {
        diag_error_purr(peek(p)->at, "a setting has no type: '" STR_FMT " = ...;'", STR_ARG(peek_at(p, past)->text));
        diag_note("for your own value, declare a constant at the top of a file: 'const " STR_FMT " " STR_FMT " = ...;'",
                  STR_ARG(peek(p)->text), STR_ARG(peek_at(p, past)->text));
        longjmp(p->fail, 1);
    }
    const token *name = expect_ident(p, "a setting's name, like 'tickRate', or '}'");
    field f = {0};
    f.name = name->text;
    f.at = name->at;
    expect(p, T_ASSIGN, "'=' and its value, like 'tickRate = 30;'");
    f.default_value = parse_expr(p);
    expect(p, T_SEMI, "';' after the setting");
    vec_push(d->fields, f);
}

// settings { tickRate = 30; }: the engine's settings for the game.
static decl *parse_settings(parser *p, const token *keyword)
{
    decl *d = new_decl(DECL_SETTINGS, keyword);
    d->unit = p->unit;
    expect(p, T_LBRACE, "'{'");
    while (!at(p, T_RBRACE)) {
        if (p->recover && (at(p, T_EOF) || at_decl_start(p))) {
            diag_error_purr(peek(p)->at, "expected '}' to close 'settings'");
            d->end = peek(p)->at;
            return d;
        }
        if (p->recover) RECOVERING(p, parse_setting(p, d));
        else parse_setting(p, d);
    }
    d->end = peek(p)->at;
    advance(p);
    return d;
}

// <T, U> after a generic's name: its type parameters, as written.
static void parse_type_params(parser *p, decl *d)
{
    expect(p, T_LT, "'<'");
    do {
        const token *name = expect_ident(p, "a type parameter's name, like 'T'");
        vec_push(d->type_params, name->text);
        vec_push(d->type_param_at, name->at);
    } while (accept(p, T_COMMA));
    close_angle(p, "'>' after the type parameters");
}

// `where T : comparable, hashable where U : equatable`, as C#'s: what a generic's type parameters can be, before
// its body. Which rules there are, and that each names a parameter, the checker says (check_type_rules).
static void parse_where(parser *p, decl *d)
{
    while (at(p, T_IDENT) && word_is(peek(p), "where") && peek_at(p, 1)->kind == T_IDENT && peek_at(p, 2)->kind == T_COLON) {
        advance(p);
        const token *param = advance(p);
        advance(p);
        do {
            const token *rule = expect_ident(p, "what the type parameter can be: 'equatable', 'comparable' or 'hashable'");
            const type_rule r = {param->text, param->at, rule->text, rule->at};
            vec_push(d->type_rules, r);
        } while (accept(p, T_COMMA));
    }
}

// Generic structs, functions and methods save a parser for later instantiation.
// Retain a single exact-sized token array for files that need it, shared by every
// saved parser, including methods inside a generic struct parsed a second time.
static parser *save_generic_parser(parser *p, const parser *start)
{
    if (!p->kept_toks) {
        size_t count = 0;
        while (p->toks[count++].kind != T_EOF) {}
        p->kept_toks = arena_alloc(count * sizeof(token));
        memcpy(p->kept_toks, p->toks, count * sizeof(token));
    }
    parser *saved = NEW(parser);
    *saved = *start;
    saved->toks = saved->kept_toks = p->kept_toks;
    return saved;
}

// `= Aura: Aura_power, Blade: Blade_power, Weapon_power;`: a function that is which function runs, by the first of
// these components its entity has, the last one for the rest (given.inc)
static void parse_dispatch(parser *p, decl *m)
{
    const token *start = advance(p);
    do {
        dispatch_case one = {0};
        qname name = parse_qname(p, "a component or a function");
        if (accept(p, T_COLON)) {
            one.component = name.text;
            one.component_at = name.at;
            name = parse_qname(p, "the function that runs for it");
        } else if (at(p, T_COMMA)) {
            diag_error_purr(peek(p)->at, "only the last function runs for the entities none of the others do");
            diag_note("say which component the ones before it are for: 'Aura: " STR_FMT "'", STR_ARG(name.text));
            longjmp(p->fail, 1);
        }
        one.function = new_expr(E_NAME, name.at);
        one.function->name = name.text;
        vec_push(m->dispatch, one);
    } while (accept(p, T_COMMA));
    m->body = new_stmt(S_BLOCK, start->at);
    m->body->end = expect(p, T_SEMI, "';' after the functions")->at;
    m->end = m->body->end;
    p->prog->uses_givens = true;
}

// [mut] ReturnType Name(Type name, ...) { ... }: a method of `owner`, or with
// no owner, a function. The checker says where methods are allowed.
static decl *parse_method(parser *p, decl *owner)
{
    const parser start = *p;
    const bool is_mut = accept(p, T_MUT);
    const type_ref *ret = parse_decl_type(p, "return type");
    decl *m = new_named_decl(p, owner ? DECL_METHOD : DECL_FUNCTION, owner ? "method name" : "function name");
    if (at(p, T_LT)) { // T Max<T>(T a, T b): a generic function, read again for each instantiation (parse_generic_instance)
        const token *open = peek(p);
        parse_type_params(p, m);
        if (owner && owner->kind != DECL_STRUCT && owner->kind != DECL_GENERIC_STRUCT) {
            diag_error_purr(open->at, "only a struct's methods can have type parameters");
            diag_note("use a function instead, like 'void Fill<V>(mut " STR_FMT " value, List<V> items)'",
                      STR_ARG(owner->name));
            m->type_params.count = 0;
        } else if (p->overriding) {
            diag_error_purr(open->at, "a generic function can't be virtual or an override");
            m->type_params.count = 0;
        } else {
            m->kind = DECL_GENERIC;
            m->generic_parser = save_generic_parser(p, &start);
        }
    }
    if (p->prog->objects) m->generic_parser = save_generic_parser(p, &start); // Read again for a version of it on objects (version_called)
    m->unit = p->unit;
    m->owner = owner;
    m->is_mut_method = is_mut;
    m->return_type_name = ret->text;
    m->return_type_at = ret->name_at;
    m->return_type_qual_at = ret->at;
    m->return_type_ref = ret;
    const int params_start = p->pos;
    parse_routine_params(p, m);
    parse_where(p, m);
    m->body_at = m->at;
    if (!owner && at(p, T_ASSIGN)) {
        parse_dispatch(p, m);
        return m;
    }
    m->body = parse_block(p);
    m->end = m->body->end;
    if ((owner && owner->kind == DECL_COMPONENT) || p->overriding) {
        // Checking annotates and rewrites expressions; each placement needs its
        // own syntax tree, while source locations and immutable type refs agree.
        parser local_parser = *p;
        local_parser.pos = params_start;
        decl *local_method = NEW(decl);
        *local_method = *m;
        local_method->params.items = NULL;
        local_method->params.count = local_method->params.cap = 0;
        parse_routine_params(&local_parser, local_method);
        local_method->type_rules.count = 0;
        parse_where(&local_parser, local_method);
        local_method->body = parse_block(&local_parser);
        m->placement_method = local_method;
    }
    return m;
}

// Type operator, `from` tokens on: an operator of a struct, rather than a field or method. What it gives can be any type,
// as a method's: Item?, List<int>, Pair<T>.
static bool at_operator_from(const parser *p, const int from)
{
    if (peek_at(p, from)->kind != T_IDENT) return false;
    const int i = skip_type(p, from);
    return i > from && peek_at(p, i)->kind == T_IDENT && word_is(peek_at(p, i), "operator");
}

static bool at_operator(const parser *p) { return at_operator_from(p, 0); }

// The operators a struct can declare, as in C#.
static bool is_overloadable(const tok_kind kind)
{
    switch (kind) {
    case T_PLUS: case T_MINUS: case T_STAR: case T_SLASH: case T_PERCENT: case T_AMP: case T_PIPE: case T_CARET:
    case T_SHL: case T_SHR: case T_EQ: case T_NE: case T_LT: case T_LE: case T_GT: case T_GE: case T_NOT: case T_TILDE:
        return true;
    default:
        return false;
    }
}

// ReturnType operator +(Type a, Type b) { ... } in a struct.
static decl *parse_operator(parser *p, decl *owner)
{
    const type_ref *ret = parse_decl_type(p, "return type");
    const token *keyword = advance(p);
    const token *op = advance(p);
    if (!is_overloadable(op->kind)) {
        diag_error_purr(op->at, "expected an operator after 'operator'");
        diag_note("a struct can have: + - * / %% & | ^ << >> == != < <= > >= ! ~");
        longjmp(p->fail, 1);
    }
    decl *m = new_decl(DECL_METHOD, keyword);
    sb name = {0};
    sb_printf(&name, "operator " STR_FMT, STR_ARG(op->text));
    m->name = (str){name.data, (int)name.len};
    m->unit = p->unit;
    m->owner = owner;
    m->is_operator = true;
    m->op = op->kind;
    m->return_type_name = ret->text;
    m->return_type_at = ret->name_at;
    m->return_type_qual_at = ret->at;
    m->return_type_ref = ret;
    parse_routine_rest(p, m, keyword);
    return m;
}

// component Name { Type field; ... }, and the same for singletons, inputs and structs.
static prefab_node *parse_prefab_node(parser *p, const str name, const loc where, const int depth)
{
    if (depth > 128) fail_at(p, peek(p), "a prefab tree at most 128 levels deep");
    prefab_node *node = NEW(prefab_node);
    node->name = name;
    node->at = where;
    node->unit = p->unit;
    if (accept(p, T_COLON)) {
        const qname base = parse_qname(p, "nested prefab name");
        node->base = base.text; node->base_at = base.name_at; node->base_qual_at = base.at;
    }
    expect(p, T_LBRACE, "'{' after prefab or entity name");
    while (!at(p, T_RBRACE)) {
        // `loose entity Gun { ... }`: one the tree is made with that stands under nothing, as a body of Godot's does in
        // the world. What's under it is under it
        const bool loose = at(p, T_IDENT) && word_is(peek(p), "loose") && peek_at(p, 1)->kind == T_IDENT
                           && word_is(peek_at(p, 1), "entity") && peek_at(p, 2)->kind == T_IDENT;
        if (loose) advance(p);
        if (at(p, T_IDENT) && word_is(peek(p), "entity") && peek_at(p, 1)->kind == T_IDENT) {
            advance(p);
            const token *child = expect_ident(p, "child entity name");
            prefab_node *made = parse_prefab_node(p, child->text, child->at, depth + 1);
            made->loose = loose;
            vec_push(node->children, made);
        } else {
            // `offered Transform { ... };`: a Unity GameObject's own Transform, kept where code can reach it
            // (transform_kept.inc). A word of its own only before a name, as `entity` is
            const bool offered = at(p, T_IDENT) && word_is(peek(p), "offered") && peek_at(p, 1)->kind == T_IDENT;
            if (offered) advance(p);
            const qname comp = parse_qname(p, "component name or 'entity Name { ... }'");
            expr *value = new_expr(E_LITERAL, comp.name_at);
            value->qual_at = comp.at;
            value->name = comp.text;
            value->authored_unit = p->unit;
            value->offered = offered;
            if (at(p, T_LBRACE)) parse_inits(p, value, p->compact_prefabs);
            expect(p, T_SEMI, "';' after a prefab component");
            vec_push(node->components, value);
        }
    }
    advance(p);
    return node;
}

static decl *parse_prefab(parser *p)
{
    decl *d = new_named_decl(p, DECL_PREFAB, "prefab name");
    d->prefab_root = parse_prefab_node(p, (str){0}, d->at, 0);
    if (d->prefab_root->base.len) diag_error_purr(d->at, "a top-level prefab can't be based on another: nest it with "
                                             "'entity Name : Prefab'");
    d->end = p->toks[p->pos - 1].at;
    return d;
}

static void parse_preparation(parser *p, decl *scene)
{
    const token *word = advance(p);
    if (!scene->is_scene) {
        diag_error_purr(word->at, "prepare(...) must be inside a scene");
        longjmp(p->fail, 1);
    }
    if (scene->preparation) {
        diag_error_purr(word->at, "a scene can only have one prepare block");
        longjmp(p->fail, 1);
    }
    decl *h = new_decl(DECL_SYSTEM, word);
    sb name = {0};
    sb_printf(&name, "purr_prepare_" STR_FMT, STR_ARG(scene->name));
    h->name = str_from(name.data);
    h->is_handler = true;
    h->preparation_owner = scene;
    h->preparation_cpu = true;
    param trigger = {0};
    trigger.mode = PARAM_EVENT;
    trigger.at = trigger.type_at = trigger.type_qual_at = word->at;
    trigger.type_name = str_from("purr_preparing");
    vec_push(h->params, trigger);
    param self = {0};
    self.mode = PARAM_MUT;
    self.name = str_from("purr_preparation_scene");
    self.type_name = scene->name;
    self.at = self.type_at = self.type_qual_at = self.name_at = word->at;
    vec_push(h->params, self);
    parse_query_params(p, h);
    h->body = parse_block(p);
    h->end = h->body->end;
    scene->preparation = h;
    p->prog->uses_prepared = true;
}

static decl *parse_data_decl(parser *p, const decl_kind kind, const bool is_scene)
{
    const char *what = kind == DECL_COMPONENT   ? "component or scene name"
                       : kind == DECL_SINGLETON ? "singleton name"
                       : kind == DECL_STRUCT    ? "struct name"
                       : kind == DECL_EVENT     ? "event name"
                                                : "input name";
    const parser start = *p;
    const token *name = expect_ident(p, what);
    decl *d = new_decl(kind, name);
    d->is_scene = is_scene;
    if (kind == DECL_STRUCT && p->prog->objects) d->generic_parser = save_generic_parser(p, &start); // Read again where it's an object (struct_instance)
    if (at(p, T_LT) && peek_at(p, 1)->kind == T_IDENT) { // struct Pair<T> { ... }: read again for each instantiation
        const token *open = peek(p);
        parse_type_params(p, d);
        if (kind != DECL_STRUCT) {
            diag_error_purr(open->at, "only a struct can have type parameters, not %s", kind == DECL_COMPONENT ? (is_scene ?
                       "a scene" : "a component") : kind == DECL_SINGLETON ? "a singleton" : kind == DECL_EVENT ?
                       "an event" : "the input");
            diag_note("use a generic struct as a field, like 'Stack<Item> items;'");
            d->type_params.count = 0;
        } else {
            d->kind = DECL_GENERIC_STRUCT;
            d->generic_parser = save_generic_parser(p, &start);
        }
    }
    parse_where(p, d);
    if (is_scene && at(p, T_SEMI)) {
        d->end = advance(p)->at;
        return d;
    }
    expect(p, T_LBRACE, "'{'");
    while (!at(p, T_RBRACE)) {
        if (at(p, T_IDENT) && word_is(peek(p), "prepare")
            && (peek_at(p, 1)->kind == T_LPAREN || peek_at(p, 1)->kind == T_LBRACE)) {
            parse_preparation(p, d);
            continue;
        }
        if (p->recover && (at(p, T_EOF) || at_decl_start_or_function(p, false))) {
            diag_error_purr(peek(p)->at, "expected '}' to close '" STR_FMT "'", STR_ARG(name->text));
            d->end = peek(p)->at;
            return d;
        }
        if (at(p, T_LBRACKET)) {
            if (p->recover) RECOVERING(p, parse_field_attributes(p));
            else parse_field_attributes(p);
            continue;
        }
        if (p->field_pending.count > 0 && ((at(p, T_IDENT) && peek_at(p, 1)->kind == T_LPAREN) || at_method(p))) {
            diag_error_purr(p->field_pending.items[0].at, "field attributes must be right before a field");
            p->field_pending.count = 0;
        }
        // Sample(...), or a constructor: the type's own name followed by '('.
        if (at(p, T_IDENT) && peek_at(p, 1)->kind == T_LPAREN
            && (word_is(peek(p), "Sample") || word_is(peek(p), "sample")
                || str_eq(peek(p)->text, name->text))) {
            parse_sample(p, d, advance(p));
            continue;
        }
        if (at(p, T_IDENT) && peek_at(p, 1)->kind == T_LPAREN
            && (word_is(peek(p), "Sanitize") || word_is(peek(p), "sanitize"))) {
            parse_sanitize(p, d, advance(p));
            continue;
        }
        if (at(p, T_IDENT) && peek_at(p, 1)->kind == T_LPAREN
            && (word_is(peek(p), "Extrapolate") || word_is(peek(p), "extrapolate")
                || (d->kind == DECL_INPUT && word_is(peek(p), "Predict")))) {
            parse_extrapolate(p, d, advance(p));
            continue;
        }
        if (at(p, T_IDENT) && word_is(peek(p), "extern") && peek_at(p, 1)->kind == T_IDENT) {
            diag_error_purr(peek(p)->at, "an extern function must be at the top of a file, outside '" STR_FMT "'",
                       STR_ARG(name->text));
            if (!p->recover) longjmp(p->fail, 1);
            skip_statement(p);
            continue;
        }
        if (at(p, T_IDENT) && word_is(peek(p), "const") && peek_at(p, 1)->kind == T_IDENT) {
            diag_error_purr(peek(p)->at, "a constant must be at the top of a file, outside '" STR_FMT "'",
                       STR_ARG(name->text));
            diag_note("to set a field's starting value, give it a default: 'int lives = 3;'");
            if (!p->recover) longjmp(p->fail, 1);
            skip_statement(p);
            continue;
        }
        if (at(p, T_IDENT) && word_is(peek(p), "cached") && at_method_from(p, 1, false)) {
            diag_error_purr(peek(p)->at, "a method can't be cached, only a function can");
            diag_note("write a function outside '" STR_FMT "': 'cached float Name(" STR_FMT " value) { ... }'",
                      STR_ARG(name->text), STR_ARG(name->text));
            suggest_replacement(word_and_space(peek(p)), "");
            if (!p->recover) longjmp(p->fail, 1);
            advance(p);
            continue;
        }
        if (at(p, T_IDENT) && word_is(peek(p), "async") && (peek_at(p, 1)->kind == T_IDENT || peek_at(p, 1)->kind == T_MUT)) {
            diag_error_purr(peek(p)->at, "a method can't be async yet, only a function can");
            diag_note("write a function outside '" STR_FMT "': 'async void Name(...) { ... }'", STR_ARG(name->text));
            if (!p->recover) longjmp(p->fail, 1);
            advance(p);
            continue;
        }
        // `tweak float kick = 0.1;`: a tweak of the type's, which every value of it reads (gun.kick), in a namespace
        // of the type's name, so a .tweaks file names it Gun.kick
        if (at(p, T_IDENT) && word_is(peek(p), "tweak") && peek_at(p, 1)->kind == T_IDENT && peek_at(p, 2)->kind != T_ASSIGN
            && peek_at(p, 2)->kind != T_SEMI && peek_at(p, 2)->kind != T_LPAREN) {
            const token *word = advance(p);
            decl *t = parse_const(p);
            t->is_tweak = true;
            t->tweak_at = word->at;
            t->tweak_owner = d;
            unit *u = NEW(unit);
            *u = *p->unit;
            sb ns = {0};
            if (p->unit->ns.len) sb_printf(&ns, STR_FMT ".", STR_ARG(p->unit->ns));
            sb_printf(&ns, STR_FMT, STR_ARG(d->name));
            u->ns = (str){ns.data, (int)ns.len};
            t->unit = u;
            vec_push(d->tweaks, t);
            continue;
        }
        // `dev void Refill() { ... }`: a method only dev builds have
        const token *dev = NULL;
        if (at(p, T_IDENT) && word_is(peek(p), "dev") && (peek_at(p, 1)->kind == T_IDENT || peek_at(p, 1)->kind == T_MUT)) {
            dev = advance(p);
            if (!at_method(p) && !at_replace_word(p, true)) {
                diag_error_purr(dev->at, "'dev' must come before a method or a whole declaration");
                diag_note("for a dev-only field, use a dev component or singleton");
                if (!p->recover) longjmp(p->fail, 1);
                dev = NULL;
            }
        }
        // `virtual bool IsDead() { ... }`: a method another package can replace. Its override is written
        // outside the type, in that package: `override bool Stats.IsDead() { ... }`
        const token *virtual = NULL;
        if (at_replace_word(p, true)) {
            const token *word = advance(p);
            if (at_operator(p)) {
                refuse_replace_word(word, "an operator can't be replaced, but it can call a virtual method");
            } else if (word_is(word, "override")) {
                diag_error_purr(word->at, "an override must be outside the type");
                diag_note("write it at the top level: 'override bool " STR_FMT ".IsDead() { ... }'",
                          STR_ARG(name->text));
                suggest_replacement(word_and_space(word), "");
            } else {
                virtual = word;
            }
        } else if (at(p, T_IDENT) && is_replace_word(peek(p)) && peek_at(p, 1)->kind == T_IDENT
                   && peek_at(p, 2)->kind == T_LPAREN
                   && (word_is(peek_at(p, 1), "Sample") || word_is(peek_at(p, 1), "Sanitize"))) {
            refuse_replace_word(advance(p), "an input's methods can't be replaced");
            continue;
        }
        if (at_operator(p)) {
            if (p->recover) RECOVERING(p, vec_push(d->methods, parse_operator(p, d)));
            else vec_push(d->methods, parse_operator(p, d));
            continue;
        }
        if (at_method(p)) {
            const int before = d->methods.count;
            if (p->recover) RECOVERING(p, vec_push(d->methods, parse_method(p, d)));
            else vec_push(d->methods, parse_method(p, d));
            if (d->methods.count > before && d->methods.items[before]->kind == DECL_GENERIC) {
                // U Map<U>(...): a method with type parameters of its own, instantiated as its calls need
                vec_push(d->generic_methods, d->methods.items[before]);
                d->methods.count = before;
                decl *generic = d->generic_methods.items[d->generic_methods.count - 1];
                if (virtual) diag_error_purr(virtual->at, "a generic method can't be virtual");
                if (dev) {
                    generic->is_dev = true;
                    generic->dev_at = dev->at;
                }
                continue;
            }
            if (virtual && d->methods.count > before) {
                d->methods.items[before]->is_virtual = true;
                d->methods.items[before]->virtual_at = virtual->at;
            }
            if (dev && d->methods.count > before) {
                d->methods.items[before]->is_dev = true;
                d->methods.items[before]->dev_at = dev->at;
            }
            continue;
        }
        if (p->recover) RECOVERING(p, parse_field(p, d));
        else parse_field(p, d);
    }
    d->end = peek(p)->at;
    advance(p);
    return d;
}

// (Time time, mut Transform trs, with Player, without Dead) { ... }: the rest
// of a system, view or event handler.
static void parse_query_params(parser *p, decl *d)
{
    expect(p, T_LPAREN, "'('");
    if (!at(p, T_RPAREN)) {
        do {
            param prm = {0};
            prm.at = peek(p)->at;
            const char *what = "parameter type";
            if (at(p, T_IDENT) && word_is(peek(p), "local")
                && (peek_at(p, 1)->kind == T_MUT || peek_at(p, 1)->kind == T_IDENT)) {
                prm.placement_local = true;
                prm.placement_at = advance(p)->at;
            }
            if (at(p, T_IDENT) && word_is(peek(p), "query") && peek_at(p, 1)->kind == T_LPAREN) {
                advance(p);
                prm.mode = PARAM_QUERY;
                decl nested = {0};
                parse_query_params(p, &nested);
                prm.query.items = nested.params.items;
                prm.query.count = nested.params.count;
                prm.query.cap = nested.params.cap;
                prm.name_at = peek(p)->at;
                prm.name = expect_ident(p, "query parameter name")->text;
                vec_push(d->params, prm);
                continue;
            }
            // `chunk mut Field.cells cells`: removed syntax, refused with its replacement
            const token *first = peek(p);
            if (first->kind == T_IDENT && word_is(first, "chunk")
                && (peek_at(p, 1)->kind == T_MUT || (peek_at(p, 1)->kind == T_IDENT && peek_at(p, 2)->kind != T_COMMA
                                                     && peek_at(p, 2)->kind != T_RPAREN))) {
                diag_error_purr(first->at, "chunk systems no longer exist: use a parallel loop");
                diag_note("write 'system Fall(mut Field field) { parallel (var at in field.cells) { ... } }'");
                longjmp(p->fail, 1);
            }
            if (accept(p, T_WITH)) {
                prm.mode = PARAM_WITH;
                what = "component name after 'with'";
            } else if (accept(p, T_WITHOUT)) {
                prm.mode = PARAM_WITHOUT;
                what = "component name after 'without'";
            } else {
                const token *mut = at(p, T_MUT) ? advance(p) : NULL;
                prm.mode = mut ? PARAM_MUT : PARAM_READ;
                if (mut) prm.mode_word = mut->text;
                // `lookup Health health` and `mut lookup`: removed syntax, refused with its replacement
                if (at(p, T_IDENT) && word_is(peek(p), "lookup") && peek_at(p, 1)->kind == T_IDENT
                    && (peek_at(p, 2)->kind == T_IDENT || peek_at(p, 2)->kind == T_DOT)) {
                    const token *keyword = advance(p);
                    const qname component = parse_qname(p, "component name");
                    const str name = at(p, T_IDENT) ? peek(p)->text : str_from("health");
                    diag_error_purr(keyword->at, "'lookup' parameters no longer exist: use the World");
                    if (prm.mode == PARAM_MUT) {
                        diag_note("take 'mut World world', and write 'world.Get<" STR_FMT ">(entity)' for '" STR_FMT
                                  "[entity]' and 'world.Set<" STR_FMT ">(entity, value)' for '" STR_FMT
                                  "[entity] = value'", STR_ARG(component.text), STR_ARG(name), STR_ARG(component.text),
                                  STR_ARG(name));
                    } else {
                        diag_note("take 'World world', and write 'world.Get<" STR_FMT ">(entity)' for '" STR_FMT
                                  "[entity]' and 'world.Has<" STR_FMT ">(entity)' for '" STR_FMT ".Has(entity)'",
                                  STR_ARG(component.text), STR_ARG(name), STR_ARG(component.text), STR_ARG(name));
                    }
                    longjmp(p->fail, 1);
                }
                if (at_word_before_type(p, "out")) { // An `out` parameter is for the code that calls, and the engine calls these
                    diag_error_purr(peek(p)->at, "only functions and methods can have 'out' parameters");
                    if (peek_at(p, 2)->kind == T_IDENT) {
                        diag_note("use 'mut' instead: 'mut " STR_FMT " " STR_FMT "'", STR_ARG(peek_at(p, 1)->text),
                                  STR_ARG(peek_at(p, 2)->text));
                    } else {
                        diag_note("use 'mut' instead, like 'mut Health health'");
                    }
                    if (prm.mode == PARAM_READ) suggest_replacement(peek(p)->text, "mut"); // What editors offer
                    longjmp(p->fail, 1);
                }
            }
            const bool filter = prm.mode == PARAM_WITH || prm.mode == PARAM_WITHOUT;
            if (at(p, T_IDENT) && word_is(peek(p), "local") && peek_at(p, 1)->kind == T_IDENT) {
                prm.placement_local = true;
                prm.placement_at = advance(p)->at;
            }
            // `verified Health health`, `with verified Dead`: a word of its own
            // before a parameter's type, and a name like any other everywhere
            // else, a type's too (`verified score`, `with verified`)
            if (at(p, T_IDENT) && word_is(peek(p), "verified") && peek_at(p, 1)->kind == T_IDENT
                && (filter || peek_at(p, 2)->kind == T_IDENT || peek_at(p, 2)->kind == T_DOT || peek_at(p, 2)->kind == T_LT)) {
                prm.verified = true;
                prm.verified_at = advance(p)->at;
            }
            // `previous Trooper other`, in a system's query: a word of its own before a binding's type, and a name
            // like any other everywhere else (`previous score`, a component or a field named previous)
            if (at(p, T_IDENT) && word_is(peek(p), "previous") && peek_at(p, 1)->kind == T_MUT) {
                diag_error_purr(peek(p)->at, "a 'previous' binding can't be 'mut'");
                suggest_replacement((str){peek(p)->text.ptr, (int)(peek_at(p, 1)->text.ptr + peek_at(p, 1)->text.len - peek(p)->text.ptr)},
                                    "previous");
                longjmp(p->fail, 1);
            }
            if (at(p, T_IDENT) && word_is(peek(p), "previous") && peek_at(p, 1)->kind == T_IDENT
                && (filter || peek_at(p, 2)->kind == T_IDENT || peek_at(p, 2)->kind == T_DOT || peek_at(p, 2)->kind == T_LT)) {
                prm.previous = true;
                prm.previous_at = advance(p)->at;
            }
            if (!prm.placement_local && at(p, T_IDENT) && word_is(peek(p), "local") && peek_at(p, 1)->kind == T_IDENT) {
                prm.placement_local = true;
                prm.placement_at = advance(p)->at;
            }
            // `with ownership`, `without ownership`: a word of its own right after
            // them, and a name like any other everywhere else, a namespace's too
            // (`with ownership.Flag`)
            if (filter && at(p, T_IDENT) && word_is(peek(p), "ownership") && peek_at(p, 1)->kind != T_DOT) {
                const token *word = advance(p);
                prm.ownership = true;
                prm.type_name = word->text;
                prm.type_qual_at = word->at;
                prm.type_at = word->at;
                vec_push(d->params, prm);
                continue;
            }
            // `with scene Arena`, `without scene Arena`: a word of its own right after them, before a name, and a
            // name like any other everywhere else (a component named scene, `with scene`)
            if (filter && at(p, T_IDENT) && word_is(peek(p), "scene") && peek_at(p, 1)->kind == T_IDENT) {
                advance(p);
                prm.scene = true;
            }
            const type_ref *type = parse_decl_type(p, what);
            prm.type_name = type->text;
            prm.type_qual_at = type->at;
            prm.type_ref = type;
            prm.type_at = type->name_at;
            if (!filter) {
                prm.name_at = peek(p)->at;
                prm.name = expect_ident(p, "parameter name")->text;
            }
            if (at(p, T_ASSIGN)) { // Nothing calls it, so nothing leaves a parameter out
                diag_error_purr(peek(p)->at, "a parameter can't have a default here");
                diag_note("only a function or a method can have one: 'float Damage(float base, float multiplier = 1)'");
                longjmp(p->fail, 1);
            }
            vec_push(d->params, prm);
        } while (accept(p, T_COMMA));
    }
    expect(p, T_RPAREN, "')' after parameters");
}

static void parse_query_rest(parser *p, decl *d)
{
    parse_query_params(p, d);
    d->body = parse_block(p);
    d->end = d->body->end;
}

// enum Page { Title, Options = 3, Credits }, with an optional ',' after the last.
static decl *parse_enum(parser *p)
{
    const token *name = expect_ident(p, "enum name");
    decl *d = new_decl(DECL_ENUM, name);
    if (accept(p, T_COLON)) { // enum Voxel : byte, as in C#
        const type_ref *backing = parse_type(p, "what the enum is stored as: 'byte', 'ushort' or 'int'");
        d->backing_ref = backing;
        d->backing = backing->text;
        d->backing_at = backing->name_at;
    }
    expect(p, T_LBRACE, "'{'");
    while (!at(p, T_RBRACE)) {
        const token *member = expect_ident(p, "a member name or '}'");
        enum_member m = {member->text, member->at, NULL, 0};
        if (accept(p, T_ASSIGN)) m.value = parse_expr(p);
        vec_push(d->members, m);
        if (!accept(p, T_COMMA)) break;
    }
    d->end = peek(p)->at;
    expect(p, T_RBRACE, "',' or '}' after the member");
    return d;
}

// data ItemData { string displayName; int maxStack = 99; }: a type of constant rows (data_check.inc), after `data`.
// It's an enum whose member 0 is none and whose others are the rows; the fields are a struct's, read as one is.
static decl *parse_data_shape(parser *p)
{
    const token *name = peek(p);
    decl *shape = parse_data_decl(p, DECL_STRUCT, false);
    decl *d = new_decl(DECL_ENUM, name);
    d->end = shape->end;
    d->data_shape = shape;
    sb none = {0}; // Unnamed, as a name has no space: `default`, and what a field with no row holds
    sb_printf(&none, "no " STR_FMT, STR_ARG(name->text));
    vec_push(d->members, ((enum_member){{none.data, (int)none.len}, {0, 0, 0}, NULL, 0}));
    return d;
}

// Whether `data` is followed by a row's type, maybe qualified, its name and '{': data ItemData Sword { ... }
static bool at_data_row(const parser *p)
{
    if (peek(p)->kind != T_IDENT || !word_is(peek(p), "data") || peek_at(p, 1)->kind != T_IDENT) return false;
    int i = 2;
    while (peek_at(p, i)->kind == T_DOT && peek_at(p, i + 1)->kind == T_IDENT) i += 2;
    return peek_at(p, i)->kind == T_IDENT && peek_at(p, i + 1)->kind == T_LBRACE;
}

// data ItemData Sword { displayName = "Sword", maxStack = 1 }: one row of a data type, which the checker finds
// (data_check.inc). Its values are written as a struct literal's are.
static data_row *parse_data_row(parser *p)
{
    advance(p);
    data_row *r = NEW(data_row);
    const qname type = parse_qname(p, "the data type the row is one of");
    r->type_name = type.text;
    r->type_at = type.at;
    const token *name = expect_ident(p, "the row's name");
    r->name = name->text;
    r->at = name->at;
    r->unit = p->unit;
    r->value = new_expr(E_LITERAL, name->at);
    parse_literal_inits(p, r->value);
    return r;
}

// system Name(Time time, mut Transform trs, with Player, without Dead) { ... }
// Views have the same shape: view Name(Transform trs, with Player) { ... }
static decl *parse_system(parser *p, const bool is_view)
{
    decl *d = new_named_decl(p, DECL_SYSTEM, is_view ? "view name" : "system name");
    d->is_view = is_view;
    parse_query_rest(p, d);
    return d;
}

// predict Name(Enemy enemy, PlayerID player, without Dead) { return enemy.target == player; }
// Whether the machine `player` plays on predicts the entity.
static decl *parse_filter(parser *p)
{
    decl *d = new_named_decl(p, DECL_SYSTEM, "filter name");
    d->is_filter = true;
    parse_query_rest(p, d);
    for (int i = 0; i < d->params.count; i++) {
        param *prm = &d->params.items[i];
        if (prm->mode == PARAM_READ && str_eq_c(prm->type_name, "PlayerID")) prm->mode = PARAM_SENDER;
    }
    return d;
}

// extern system Move(mut Position position, Velocity velocity, Time time);: a
// system written in C, which the game's C files or libraries define. It's
// declared as a system is, with no body: C gets its rows' components as arrays
// (purr/rows.h). The `system` keyword is next.
static decl *parse_extern_system(parser *p)
{
    advance(p);
    const token *name = expect_ident(p, "system name");
    decl *d = new_decl(DECL_SYSTEM, name);
    d->extern_system = true;
    parse_query_params(p, d);
    if (at(p, T_LBRACE)) {
        diag_error_purr(peek(p)->at, "an extern system can't have a body: its code is in C");
        diag_note("end it with ';', like 'extern system Move(mut Position position, Time time);', or remove 'extern'");
        longjmp(p->fail, 1);
    }
    d->end = expect(p, T_SEMI, "';' after the extern system")->at;
    return d;
}

// event(Hit hit) TakeHit(mut Health health) { ... }: runs when a Hit is sent.
// The trigger is the first parameter; an event without fields needs no name.
static decl *parse_handler(parser *p, const bool command)
{
    expect(p, T_LPAREN, "'(' and the event it handles");
    param trigger = {0};
    trigger.mode = PARAM_EVENT;
    trigger.at = peek(p)->at;
    // `event(verified Died died)`: the word before the event, where an event follows it
    if (!command && at(p, T_IDENT) && word_is(peek(p), "verified") && peek_at(p, 1)->kind == T_IDENT) {
        trigger.verified = true;
        trigger.verified_at = advance(p)->at;
    }
    // `event(Changed<Health.value> c)`: a field of the match that changed over a tick
    if (!command && at(p, T_IDENT) && word_is(peek(p), "Changed") && peek_at(p, 1)->kind == T_LT) {
        trigger.changed = true;
        advance(p);
        advance(p);
        const qname field = parse_qname(p, "the field it watches, like 'Changed<Health.value>'");
        trigger.type_name = field.text;
        trigger.type_qual_at = field.at;
        trigger.type_at = field.at;
        expect(p, T_GT, "'>' after the field it watches");
    } else {
        const qname type = parse_qname(p, "the event it handles, like 'event(Hit hit)'");
        trigger.type_name = type.text;
        trigger.type_qual_at = type.at;
        trigger.type_at = type.name_at;
    }
    if (at(p, T_IDENT)) {
        trigger.name_at = peek(p)->at;
        trigger.name = advance(p)->text;
    }
    param sender = {0};
    // The sender may go unnamed where the handler filters by it, `with ownership` (the checker says where it can't)
    const bool named_sender = command && !at(p, T_RPAREN);
    if (named_sender) {
        expect(p, T_COMMA, "',' and the command sender: 'PlayerID sender'");
        sender.mode = PARAM_SENDER;
        sender.at = peek(p)->at;
        const qname sender_type = parse_qname(p, "PlayerID for the command sender");
        sender.type_name = sender_type.text;
        sender.type_qual_at = sender_type.at;
        sender.type_at = sender_type.name_at;
        const token *sender_name = expect_ident(p, "command sender name");
        sender.name = sender_name->text;
        sender.name_at = sender_name->at;
    }
    expect(p, T_RPAREN, "')' after the trigger");
    decl *d = new_named_decl(p, DECL_SYSTEM, "handler name, like 'event(Hit hit) TakeHit(...)'");
    d->is_handler = true;
    d->is_command = command;
    vec_push(d->params, trigger);
    if (named_sender) vec_push(d->params, sender);
    parse_query_rest(p, d);
    return d;
}

// command(int round, int slot) PickCard(mut Fighter fighter, mut Duel duel, with ownership) { ... }
// What the first parentheses hold is what a call of it passes, `fighter.PickCard(2, 0)`: the command's payload,
// which crosses the network. The second hold what the match gives its code, as a handler's: components,
// singletons, filters, and `PlayerID sender`, the player the connection says sent it.
// It's two declarations: the payload's type (`*payload`, of the command's name, with a field for each of the
// first parentheses' parameters) and the handler that runs for it, whose trigger is that type. An override has
// no type of its own: what it's called with is the command's it replaces, kept in `written_payload` to compare.
static decl *parse_command(parser *p, decl **payload)
{
    expect(p, T_LPAREN, "'(' and what the command is called with: 'command(int slot) PickCard(mut Hand hand, with ownership)'");
    decl *type = NEW(decl);
    type->kind = DECL_EVENT;
    type->is_command = true;
    if (!at(p, T_RPAREN)) {
        do {
            while (at(p, T_LBRACKET)) parse_field_attributes(p);
            if (at(p, T_MUT) || at_word_before_type(p, "out")) {
                diag_error_purr(peek(p)->at, "a command's argument can't be '" STR_FMT "'", STR_ARG(peek(p)->text));
                diag_note("put the match state it changes in the second parentheses: 'command(int slot) PickCard(mut "
                          "Hand hand)'");
                longjmp(p->fail, 1);
            }
            const type_ref *value_type = parse_decl_type(p, "the type of a value the command is called with, or ')'");
            const token *value_name = expect_ident(p, "the value's name, like 'command(int slot)'");
            field f = {0};
            f.name = value_name->text;
            f.at = value_name->at;
            f.type_name = value_type->text;
            f.type_at = value_type->name_at;
            f.type_qual_at = value_type->at;
            f.type_ref = value_type;
            f.attributes.items = p->field_pending.items;
            f.attributes.count = p->field_pending.count;
            f.attributes.cap = p->field_pending.cap;
            p->field_pending.items = NULL;
            p->field_pending.count = p->field_pending.cap = 0;
            if (accept(p, T_ASSIGN)) f.default_value = parse_expr(p);
            for (int i = 0; i < type->fields.count; i++) {
                if (!str_eq(type->fields.items[i].name, f.name)) continue;
                diag_error_purr(f.at, "the command has two arguments named '" STR_FMT "'", STR_ARG(f.name));
                longjmp(p->fail, 1);
            }
            vec_push(type->fields, f);
        } while (accept(p, T_COMMA));
    }
    expect(p, T_RPAREN, "')' after what the command is called with");
    if (at(p, T_LPAREN)) {
        diag_error_purr(peek(p)->at, "a command's name must be between its two parentheses: 'command(int slot) PickCard(mut "
                   "Hand hand)'");
        longjmp(p->fail, 1);
    }
    const bool overriding = p->overriding;
    decl *d = new_named_decl(p, DECL_SYSTEM, "the command's name, like 'command(int slot) PickCard(mut Hand hand)'");
    d->is_handler = true;
    d->is_command = true;
    type->name = d->name;
    type->at = d->at;
    param trigger = {0};
    trigger.mode = PARAM_EVENT;
    trigger.at = d->at;
    trigger.type_name = overriding ? d->override_name : d->name;
    trigger.type_qual_at = overriding ? d->override_qual_at : d->at;
    trigger.type_at = d->at;
    trigger.name = str_from("purr_payload");
    trigger.name_at = d->at;
    trigger.command_payload = true;
    vec_push(d->params, trigger);
    parse_query_rest(p, d);
    type->end = d->end;
    // `PlayerID sender` among what the match gives it: the player who sent it, after the payload as the checker has it
    for (int i = 1; i < d->params.count; i++) {
        param *prm = &d->params.items[i];
        if (prm->mode != PARAM_READ || !str_eq_c(prm->type_name, "PlayerID")) continue;
        param sender = *prm;
        sender.mode = PARAM_SENDER;
        for (int k = i; k > 1; k--) d->params.items[k] = d->params.items[k - 1];
        d->params.items[1] = sender;
        break;
    }
    for (int i = 1; i < d->params.count; i++) {
        const param *prm = &d->params.items[i];
        for (int k = 0; prm->name.len && k < type->fields.count; k++) {
            if (!str_eq(type->fields.items[k].name, prm->name)) continue;
            diag_error_purr(prm->name_at.line ? prm->name_at : prm->at, "'" STR_FMT "' is both a command argument and a "
                       "parameter", STR_ARG(prm->name));
            diag_note("rename one of them");
        }
    }
    d->written_payload = type;
    *payload = overriding ? NULL : type;
    return d;
}

// After a syntax error outside any body: skips to the next declaration. A
// failed declaration always consumed its first token, so this makes progress.
// Inside a namespace block it stops at the block's '}' too, which is the one
// under the block's `namespace` word, as the formatter puts it: the braces of
// a broken declaration don't pair, so counting them tells nothing.
static void skip_declaration(parser *p)
{
    while (!at(p, T_EOF) && !at_decl_start(p)) {
        if (p->unit->outer && at(p, T_RBRACE) && peek(p)->at.col == p->unit->block_at.col) break;
        advance(p);
    }
}

// (Position, Velocity, with Player) after a name in [Before] and [After]: the
// parameters of the declaration it means, among those that share the name.
// Types only, as C#'s `cref` writes them: no names, and no `mut`.
static void parse_signature(parser *p, sig_items *out)
{
    expect(p, T_LPAREN, "'('");
    if (!at(p, T_RPAREN)) {
        do {
            sig_item item = {0};
            item.at = peek(p)->at;
            item.mode = PARAM_READ;
            if (at(p, T_MUT)) {
                diag_error_purr(peek(p)->at, "remove 'mut': only the parameters' types go here");
                longjmp(p->fail, 1);
            }
            if (at(p, T_IDENT) && word_is(peek(p), "query") && peek_at(p, 1)->kind == T_LPAREN) {
                advance(p);
                item.mode = PARAM_QUERY;
                sig_items nested = {0};
                parse_signature(p, &nested);
                item.query.items = nested.items;
                item.query.count = nested.count;
                item.query.cap = nested.cap;
                vec_push(*out, item);
                continue;
            }
            if (accept(p, T_WITH)) item.mode = PARAM_WITH;
            else if (accept(p, T_WITHOUT)) item.mode = PARAM_WITHOUT;
            // `verified Health`: the word, then the type. No names are written here, so a name after it is one.
            if (at(p, T_IDENT) && word_is(peek(p), "verified") && peek_at(p, 1)->kind == T_IDENT) {
                advance(p);
                item.verified = true;
            }
            const type_ref *type = parse_decl_type(p, "a parameter's type, like 'Move(Position, with Player)'");
            item.type_name = type->text;
            item.type_at = type->name_at;
            item.type_qual_at = type->at;
            item.type_ref = type;
            if (at(p, T_IDENT)) {
                diag_error_purr(peek(p)->at, "remove the parameter's name: only the types go here");
                diag_note("write '" STR_FMT "' alone", STR_ARG(type->text));
                longjmp(p->fail, 1);
            }
            vec_push(*out, item);
        } while (accept(p, T_COMMA));
    }
    expect(p, T_RPAREN, "')' after the parameters' types");
}

// [Before(A.B), After(C)], one or more groups before a declaration.
static void parse_attributes(parser *p)
{
    expect(p, T_LBRACKET, "'['");
    do {
        attribute a = {0};
        const token *name = expect_ident(p, "attribute name");
        a.name = name->text;
        a.at = name->at;
        if (str_eq_c(a.name, "Retarget") && at(p, T_LPAREN)) {
            a.call = NEW(expr);
            a.call->at = a.at;
            parse_args(p, a.call);
        } else if (accept(p, T_LPAREN)) {
            if (!at(p, T_RPAREN)) {
                if (str_eq_c(a.name, "LOD")) { // [LOD(2)]: a number, which a constant can say
                    do vec_push(a.values, parse_expr(p)); while (accept(p, T_COMMA));
                } else if (str_eq_c(a.name, "Stage")) {
                    vec_push(a.args, parse_qname(p, "an enum member, like 'RenderStages.Objects'"));
                    while (accept(p, T_COMMA)) vec_push(a.values, parse_expr(p));
                } else {
                    const bool orders = str_eq_c(a.name, "Before") || str_eq_c(a.name, "After");
                    do {
                        // [NativeName("stb_perlin_noise3")] takes text
                        const bool call = !orders && at(p, T_IDENT) && peek_at(p, 1)->kind == T_LPAREN;
                        if (at(p, T_STRING) || at(p, T_INT) || at(p, T_MINUS) || call) {
                            vec_push(a.values, parse_expr(p));
                            continue;
                        }
                        qname name = parse_qname(p, "a name");
                        if (orders && at(p, T_LPAREN)) { // [After(Move(Position, with Player))]
                            name.has_signature = true;
                            parse_signature(p, &name.signature);
                        }
                        vec_push(a.args, name);
                    } while (accept(p, T_COMMA));
                }
            }
            expect(p, T_RPAREN, "')' after the attribute's arguments");
        }
        vec_push(p->pending, a);
    } while (accept(p, T_COMMA));
    expect(p, T_RBRACKET, "']' after attributes");
}

// `namespace Game.Combat;` and `using Physics;` come before a file's
// declarations. `namespace Combat { ... }` goes anywhere a declaration does,
// and is a unit of its own until its '}': its namespace is its name inside
// the one it's written in.
static void parse_file_header(parser *p, const token *keyword)
{
    const bool is_namespace = str_eq_c(keyword->text, "namespace");
    if (is_namespace) { // namespace Name {: a block
        int i = 1;
        while (peek_at(p, i)->kind == T_DOT && peek_at(p, i + 1)->kind == T_IDENT) i += 2;
        if (peek_at(p, i)->kind == T_LBRACE) {
            const qname name = parse_qname(p, "a namespace name");
            unit *block = NEW(unit);
            block->src = p->unit->src;
            block->outer = p->unit;
            block->usings = p->unit->usings; // Complete: `using` comes before any declaration, and a block is one
            block->using_at = p->unit->using_at;
            block->ns_written = name.text;
            block->ns_at = name.at;
            block->block_at = keyword->at;
            block->open_at = advance(p)->at;
            const token *first = peek(p);
            block->decl_col = first->kind != T_EOF && first->kind != T_RBRACE && first->at.line > block->open_at.line
                                ? first->at.col : keyword->at.col + 4;
            if (p->unit->ns.len > 0) {
                sb ns = {0};
                sb_printf(&ns, STR_FMT "." STR_FMT, STR_ARG(p->unit->ns), STR_ARG(name.text));
                block->ns = (str){ns.data, (int)ns.len};
            } else {
                block->ns = name.text;
            }
            vec_push(p->prog->units, block);
            p->unit = block;
            p->seen_decl = true;
            return;
        }
    }
    if (p->seen_decl) {
        diag_error_purr(keyword->at, "'" STR_FMT "' must be at the top of the file", STR_ARG(keyword->text));
        if (is_namespace) {
            diag_note("to put only some declarations in a namespace, use a block: 'namespace Name { ... }'");
        } else if (p->unit->outer) {
            diag_note("it then applies to the whole file");
        }
        longjmp(p->fail, 1);
    }
    const qname name = parse_qname(p, "a namespace name");
    expect(p, T_SEMI, is_namespace ? "';', or '{' and the namespace's declarations" : "';'");
    if (is_namespace) {
        if (p->unit->ns.len > 0) {
            diag_error_purr(keyword->at, "a file can only have one namespace, and it's already '" STR_FMT "'",
                       STR_ARG(p->unit->ns));
            diag_note("use a block for another, 'namespace Name { ... }', inside '" STR_FMT "'", STR_ARG(p->unit->ns));
            return;
        }
        p->unit->ns = name.text;
        p->unit->ns_at = name.at;
    } else {
        vec_push(p->unit->usings, name.text);
        vec_push(p->unit->using_at, name.at);
    }
}

// The word and the spaces after it, as source: what editors remove with it.
static str word_and_space(const token *word)
{
    const char *end = word->text.ptr + word->text.len;
    while (*end == ' ' || *end == '\t') end++;
    return (str){word->text.ptr, (int)(end - word->text.ptr)};
}

// `virtual` or `override` where it means nothing: what the words are for, and
// why this isn't it. Editors offer to remove the word.
static void refuse_replace_word(const token *word, const char *why)
{
    if (word_is(word, "virtual")) {
        diag_error_purr(word->at, "'virtual' only works on a system, a view, a handler, a function or a method");
    } else {
        diag_error_purr(word->at, "'override' only works on a system, a view, a handler, a function or a method");
    }
    diag_note("%s", why);
    suggest_replacement(word_and_space(word), "");
}

// What `virtual` or `override` can't go before, though it's a declaration:
// data, which no package replaces, and what isn't Purr's code. NULL for code.
static const char *replace_refusal(const parser *p)
{
    const token *t = peek(p);
    if (t->kind == T_COMPONENT) {
        return "a component can't be replaced: add another component to the entity instead";
    }
    if (t->kind == T_SINGLETON) return "a singleton can't be replaced";
    if (t->kind == T_IDENT && word_is(t, "extern") && peek_at(p, 1)->kind == T_SYSTEM) {
        return "an extern system can't be replaced, only one written in Purr";
    }
    if (t->kind != T_IDENT || peek_at(p, 1)->kind != T_IDENT) return NULL;
    if (word_is(t, "struct")) return "a struct can't be replaced: mark its methods 'virtual' instead";
    if (word_is(t, "event")) {
        return "an event can't be replaced: mark its handler instead, like 'virtual event(Hit hit) TakeHit(...)'";
    }
    if (word_is(t, "enum")) return "an enum can't be replaced";
    if (word_is(t, "scene")) return "a scene can't be replaced";
    if (word_is(t, "input")) return "the input can't be replaced";
    if (word_is(t, "const")) return "a constant can't be replaced";
    if (word_is(t, "asset")) return "an asset can't be replaced";
    if (word_is(t, "extern")) {
        return "an extern function can't be replaced: call it from a virtual function instead";
    }
    return NULL;
}

// `virtual` and `override` on the declaration they were written before.
static void mark_replace_words(decl *d, const token *virtual, const token *override)
{
    if (virtual && override) {
        diag_error_purr(virtual->at, "an override can't be virtual");
        diag_note("remove 'virtual'");
        suggest_replacement(word_and_space(virtual), "");
        virtual = NULL;
    }
    if (virtual) {
        d->is_virtual = true;
        d->virtual_at = virtual->at;
    }
    if (override) {
        d->is_override = true;
        d->override_at = override->at;
    }
}

program *program_new(void)
{
    return NEW(program);
}

static bool parse_file_impl(program *prog, const source *src, token *toks, const bool recover, const bool batch)
{
    for (const token *t = toks; t->kind != T_EOF; t++)
        if (t->kind == T_IDENT && word_is(t, "Scene") && t[1].kind == T_DOT
            && t[2].kind == T_IDENT && str_eq_c(t[2].text, "IsPrepared")) prog->uses_prepared = true;
    // Scene.JoinAgain: the match keeps its players and PlayerJoined says the scene (add_builtins), declared before any
    // code is checked
    for (const token *t = toks; t->kind != T_EOF; t++)
        if (t->kind == T_IDENT && word_is(t, "Scene") && t[1].kind == T_DOT
            && t[2].kind == T_IDENT && str_eq_c(t[2].text, "JoinAgain")) prog->joins_again = true;
    const size_t path_len = strlen(src->path);
    // A Unity prefab or scene is read as the prefab `purr unity` makes of it
    const bool prefab_file = (path_len >= 8 && strcmp(src->path + path_len - 8, ".tprefab") == 0) ||
                             (path_len >= 7 && strcmp(src->path + path_len - 7, ".prefab") == 0) ||
                             (path_len >= 6 && strcmp(src->path + path_len - 6, ".unity") == 0);
    parser p = {.toks = toks, .kept_toks = batch ? NULL : toks, .recover = recover, .prog = prog,
                .compact_prefabs = batch && prefab_file && src->len >= 65536};
    p.unit = NEW(unit);
    p.unit->src = src;
    p.unit->decl_col = 1;
    vec_push(prog->units, p.unit);

    if (!recover && setjmp(p.fail)) return false;

    while (!at(&p, T_EOF)) {
        if (recover && setjmp(p.fail)) {
            p.pending.count = 0;
            p.has_rest = false;
            p.deep = 0;
            skip_declaration(&p);
            continue;
        }
        const token *t = peek(&p);
        if (src->values_at && t->at.line > src->values_at && !p.unit->values && !p.unit->outer) { // (The rest of the file: objects.h)
            unit *const rest = NEW(unit);
            *rest = *p.unit;
            rest->values = true;
            vec_push(prog->units, rest);
            p.unit = rest;
        }
        // '}' ends the namespace block it's in
        if (t->kind == T_RBRACE && p.unit->outer) {
            if (p.pending.count > 0) {
                diag_error_purr(p.pending.items[0].at, "attributes must be right before a declaration");
                p.pending.count = 0;
                if (!recover) return false;
            }
            p.unit->close_at = advance(&p)->at;
            p.unit = (unit *)p.unit->outer;
            continue;
        }
        // `local` before a declaration: it belongs to this machine, not the match.
        // `async` before a function or an event handler: it runs as a task.
        // `virtual` before a declaration with code: another package can replace it.
        // `override` before one: it replaces the virtual declaration it names.
        const token *local = NULL;
        const token *async = NULL;
        const token *worker = NULL;
        const token *virtual = NULL;
        const token *override = NULL;
        const token *build = NULL;
        const token *cached = NULL;
        const token *dev = NULL; // `dev view GunTools(...)`: only in a dev build
        const token *tweak = NULL; // `tweak float KickUp = 0.1;`: a value a .tweaks file can change (decl.is_tweak)
        // `flags enum Sides { Left, Right }`: a word only right before `enum` and its name, and before another type's
        // word and its name, where it's refused by name
        const token *flags = NULL;
        const token *shared = NULL; // `shared struct Slot { ... }`
        p.overriding = false;
        for (;;) {
            const tok_kind after = peek_at(&p, 1)->kind;
            if (!flags && t->kind == T_IDENT && word_is(t, "flags") && peek_at(&p, 2)->kind == T_IDENT
                && (after == T_COMPONENT || after == T_SINGLETON
                    || (after == T_IDENT && (str_eq_c(peek_at(&p, 1)->text, "enum") || str_eq_c(peek_at(&p, 1)->text, "struct"))))) {
                flags = advance(&p);
            } else if (!shared && t->kind == T_IDENT && word_is(t, "shared") && after == T_IDENT
                && str_eq_c(peek_at(&p, 1)->text, "struct") && peek_at(&p, 2)->kind == T_IDENT) {
                shared = advance(&p);
            } else if (!tweak && t->kind == T_IDENT && word_is(t, "tweak") && after == T_IDENT && peek_at(&p, 2)->kind != T_ASSIGN
                && peek_at(&p, 2)->kind != T_SEMI && peek_at(&p, 2)->kind != T_LPAREN) {
                tweak = advance(&p);
            } else if (!dev && t->kind == T_IDENT && word_is(t, "dev")
                && (after == T_IDENT || after == T_MUT || after == T_COMPONENT || after == T_SINGLETON || after == T_SYSTEM)) {
                dev = advance(&p);
            } else if (!local && t->kind == T_IDENT && word_is(t, "local")
                && (after == T_IDENT || after == T_COMPONENT || after == T_SINGLETON || after == T_SYSTEM)) {
                local = advance(&p);
            } else if (!async && t->kind == T_IDENT && word_is(t, "async") && (after == T_IDENT || after == T_MUT)) {
                async = advance(&p);
            } else if (!worker && t->kind == T_IDENT && word_is(t, "worker") && after == T_IDENT) {
                worker = advance(&p);
            } else if (!build && t->kind == T_IDENT && word_is(t, "build") && (after == T_IDENT || after == T_MUT)) {
                build = advance(&p); // build void Outline(...): it runs while the game builds
            } else if (!cached && t->kind == T_IDENT && word_is(t, "cached")
                       && (after == T_IDENT || after == T_MUT || after == T_COMPONENT || after == T_SINGLETON || after == T_SYSTEM)) {
                cached = advance(&p); // cached float4 Eyepiece(...): it remembers its results
            } else if (!virtual && t->kind == T_IDENT && word_is(t, "virtual") && at_replace_word(&p, false)) {
                virtual = advance(&p);
            } else if (!override && t->kind == T_IDENT && word_is(t, "override") && at_replace_word(&p, false)) {
                override = advance(&p);
                p.overriding = true;
            } else {
                break;
            }
            t = peek(&p);
        }
        const token *replace_word = virtual ? virtual : override;
        // Contextual keywords: only special at the start of a declaration or a
        // file, so they can still name parameters and locals.
        const bool followed_by_name = peek_at(&p, 1)->kind == T_IDENT;
        const bool alias = t->kind == T_IDENT && word_is(t, "using") && followed_by_name
                           && (peek_at(&p, 2)->kind == T_ASSIGN || peek_at(&p, 2)->kind == T_LT);
        if (!alias && t->kind == T_IDENT && followed_by_name && (word_is(t, "namespace") || word_is(t, "using"))) {
            advance(&p);
            if (local) diag_error_purr(local->at, "'local' must come before a declaration, like 'local singleton Fx { ... "
                                  "}'");
            if (dev) diag_error_purr(dev->at, "'dev' must come before a declaration, like 'dev command GiveAmmo { int "
                                "amount; }'");
            if (replace_word) refuse_replace_word(replace_word, "a namespace can't be replaced");
            if (p.pending.count > 0 && word_is(t, "namespace")) {
                diag_error_purr(p.pending.items[0].at, "a namespace can't have attributes");
                diag_note("put them on the declarations inside it");
                p.pending.count = 0;
                if (!recover) return false;
            }
            parse_file_header(&p, t);
            continue;
        }
        if (t->kind == T_LBRACKET) {
            parse_attributes(&p);
            continue;
        }
        // settings { ... }: kept apart from the declarations, as it names nothing
        if (t->kind == T_IDENT && word_is(t, "settings") && peek_at(&p, 1)->kind == T_LBRACE) {
            if (prefab_file) diag_error_purr(t->at, "a .tprefab file can only have prefabs: put settings and code in a "
                                        ".purr file");
            advance(&p);
            if (local) diag_error_purr(local->at, "settings can't be local");
            if (dev) diag_error_purr(dev->at, "settings can't be 'dev'");
            if (replace_word) refuse_replace_word(replace_word, "settings can't be replaced");
            if (p.pending.count > 0) {
                diag_error_purr(p.pending.items[0].at, "settings can't have attributes");
                p.pending.count = 0;
            }
            vec_push(prog->settings, parse_settings(&p, t));
            p.seen_decl = true;
            continue;
        }
        // data ItemData Sword { ... }: a row, kept apart as settings are, as the type it's one of may be anywhere
        if (at_data_row(&p)) {
            const token *word = local ? local : dev ? dev : replace_word ? replace_word : flags ? flags : tweak ? tweak : async ? async
                                : worker ? worker : build ? build : cached;
            if (word) diag_error_purr(word->at, "a data row can't be '" STR_FMT "'", STR_ARG(word->text));
            if (p.pending.count > 0) {
                diag_error_purr(p.pending.items[0].at, "a data row can't have attributes");
                p.pending.count = 0;
            }
            vec_push(prog->data_rows, parse_data_row(&p));
            p.seen_decl = true;
            continue;
        }
        // Data, constants and C functions aren't replaced: said before the
        // declaration is read, which then goes as it would without the word
        const char *refusal = replace_word ? replace_refusal(&p) : NULL;
        if (refusal) {
            refuse_replace_word(replace_word, refusal);
            p.overriding = false;
            virtual = override = NULL;
        }
        decl *d;
        decl *command_payload = NULL; // A command's type, which is declared with it
        const bool filter = !tweak && at_filter(&p);
        const bool function = !tweak && !filter && at_method_from(&p, 0, p.overriding);
        if (!function && !tweak) advance(&p);
        if (tweak) {
            d = parse_const(&p); // Read as a constant is: its type, its name and its value in the code
            d->is_tweak = true;
            d->tweak_at = tweak->at;
        }
        else if (alias) d = parse_alias(&p);
        else if (filter) d = parse_filter(&p);
        else if (function) d = parse_method(&p, NULL);
        else if (t->kind == T_COMPONENT || t->kind == T_SINGLETON) {
            d = parse_data_decl(&p, t->kind == T_COMPONENT ? DECL_COMPONENT : DECL_SINGLETON, false);
            vec_room(d->fields, d->fields.count + 8); // (A count for each that snaps alone, once the code that names them is read)
        }
        else if (t->kind == T_SYSTEM) d = parse_system(&p, false);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "input")) d = parse_data_decl(&p, DECL_INPUT, false);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "view")) d = parse_system(&p, true);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "struct")) {
            d = parse_data_decl(&p, DECL_STRUCT, false);
            if (shared) {
                d->is_shared = true;
                vec_room(d->fields, 2); // (whose_keeps, key_objects)
            }
        }
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "event")) d = parse_data_decl(&p, DECL_EVENT, false);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "command")) {
            diag_error_purr(t->at, "a command must be declared with its code");
            diag_note("write 'command(int slot) " STR_FMT "(mut Hand hand, with ownership) { ... }'",
                      STR_ARG(peek(&p)->text));
            longjmp(p.fail, 1);
        }
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "enum")) d = parse_enum(&p);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "prefab")) d = parse_prefab(&p);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "data")
                 && (peek_at(&p, 1)->kind == T_LBRACE || peek_at(&p, 1)->kind == T_LT)) d = parse_data_shape(&p);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "scene")) d = parse_data_decl(&p, DECL_COMPONENT, true);
        else if (t->kind == T_IDENT && at(&p, T_LPAREN) && word_is(t, "event")) d = parse_handler(&p, false);
        else if (t->kind == T_IDENT && at(&p, T_LPAREN) && word_is(t, "command")) d = parse_command(&p, &command_payload);
        else if (t->kind == T_IDENT && at(&p, T_SYSTEM) && word_is(t, "extern")) d = parse_extern_system(&p);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "extern")) d = parse_extern(&p);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "const")) d = parse_const(&p);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "asset")) d = parse_asset(&p);
        else if (t->kind == T_IDENT && followed_by_name && word_is(t, "external")) {
            diag_error_purr(t->at, "did you mean 'extern'? It declares a C function: 'extern float Noise(float x);'");
            longjmp(p.fail, 1);
        }
        else fail_at(&p, t, "'component', 'scene', 'singleton', 'struct', 'enum', 'event', 'input', 'system', 'view', 'extern', 'const', 'asset' or a function"); // Consumed, so recovery skips it
        d->unit = p.unit;
        if (prefab_file && d->kind != DECL_PREFAB) diag_error_purr(d->at, "a .tprefab file can only have prefabs: put "
                                                              "components and code in a .purr file");
        p.overriding = false;
        if (local) {
            if (d->kind == DECL_COMPONENT && !d->is_scene) {
                diag_error_purr(local->at, "a component can't be local: use 'local Spawn(...)' and 'local' component access");
            } else {
                d->is_local = true;
                d->local_at = local->at;
            }
        }
        if (virtual || override) mark_replace_words(d, virtual, override);
        if (flags) {
            if (d->kind == DECL_ENUM) {
                d->is_flags = true;
                d->flags_at = flags->at;
            } else {
                diag_error_purr(flags->at, "'flags' must come before an enum: 'flags enum Sides { Left, Right }'");
            }
        }
        if (dev) {
            d->is_dev = true;
            d->dev_at = dev->at;
            for (int m = 0; m < d->methods.count; m++) d->methods.items[m]->is_dev = true; // A dev type's methods are too
            if (d->preparation) d->preparation->is_dev = true;
        }
        if (worker) {
            if ((d->kind != DECL_FUNCTION && d->kind != DECL_GENERIC) || d->is_extern) { // A generic one: check.c refuses it
                diag_error_purr(worker->at, "'local worker' must come before a function: 'local worker Result Build(Input "
                           "input) { ... }'");
            } else {
                d->is_worker = true;
                d->worker_at = worker->at;
                if (!local) diag_error_purr(worker->at, "a worker must be local: write 'local worker'");
                if (async) diag_error_purr(async->at, "a worker can't be async: remove 'async', and await it from a local "
                                      "async function");
            }
        }
        if (build) {
            if (d->kind != DECL_FUNCTION || d->is_extern) {
                diag_error_purr(build->at, "'build' must come before a function: 'build Grid2<Color> Checker(int size) { "
                           "... }'");
            } else {
                d->is_build = true;
                d->build_at = build->at;
                if (local) diag_error_purr(local->at, "a build function can't be local");
                if (async) diag_error_purr(async->at, "a build function can't be async");
                if (worker) diag_error_purr(worker->at, "a build function can't be a worker");
            }
        }
        if (cached) {
            if ((d->kind != DECL_FUNCTION && d->kind != DECL_GENERIC) || d->is_extern) {
                diag_error_purr(cached->at, "'cached' must come before a function: 'cached Box Bounds(Catalog catalog, int "
                           "def) { ... }'");
                if (d->kind == DECL_FUNCTION) diag_note("a C function can't be cached");
            } else {
                d->is_cached = true;
                d->cached_at = cached->at;
            }
        }
        if (async && (d->kind == DECL_FUNCTION || (d->kind == DECL_SYSTEM && d->is_handler))) {
            d->is_async = true;
            d->async_at = async->at;
        } else if (async) {
            diag_error_purr(async->at, "'async' must come before a function or an event handler, like 'async void "
                       "Countdown() { ... }'");
            if (d->kind == DECL_SYSTEM) diag_note("%s can't wait, but it can start a task by calling an async function",
                                                  d->is_view ? "a view" : d->is_filter ? "a filter" : "a system");
        }
        if (command_payload) {
            // Declared before its code, as a type is before what uses it. How it's delivered is the type's
            // ([Channel], [Unordered], [Secret], [HostOnly]); the other attributes are its code's
            command_payload->unit = d->unit;
            command_payload->is_dev = d->is_dev;
            command_payload->dev_at = d->dev_at;
            int kept = 0;
            for (int k = 0; k < p.pending.count; k++) {
                const attribute a = p.pending.items[k];
                if (str_eq_c(a.name, "Channel") || str_eq_c(a.name, "Unordered") || str_eq_c(a.name, "Secret")
                    || str_eq_c(a.name, "HostOnly"))
                    vec_push(command_payload->attributes, a);
                else p.pending.items[kept++] = a;
            }
            p.pending.count = kept;
            vec_push(prog->decls, command_payload);
        }
        d->attributes.items = p.pending.items;
        d->attributes.count = p.pending.count;
        d->attributes.cap = p.pending.cap;
        p.pending.items = NULL;
        p.pending.count = p.pending.cap = 0;
        p.seen_decl = true;
        vec_push(prog->decls, d);
        for (int k = 0; k < d->tweaks.count; k++) { // Its tweak fields, which are the program's tweaks
            d->tweaks.items[k]->is_dev |= d->is_dev;
            vec_push(prog->decls, d->tweaks.items[k]);
        }
        if (d->preparation) {
            d->preparation->unit = d->unit;
            if (d->is_local) diag_error_purr(d->preparation->at, "a local scene can't use prepare: use an EarlySpawned "
                                        "handler");
            vec_push(prog->decls, d->preparation);
        }
    }
    if (p.unit->outer) {
        diag_error_purr(peek(&p)->at, "expected '}' to close the namespace '" STR_FMT "', opened on line %d",
                   STR_ARG(p.unit->ns_written), p.unit->open_at.line);
        if (!recover) return false;
    }
    if (p.pending.count > 0) {
        diag_error_purr(p.pending.items[0].at, "attributes must be right before a declaration");
        if (!recover) return false;
    }
    return true;
}

bool parse_file(program *prog, const source *src, token *toks, const bool recover)
{
    return parse_file_impl(prog, src, toks, recover, false);
}

bool parse_batch_file(program *prog, const source *src)
{
    token *toks = lex_temporary(src);
    if (!toks) return false;
    if (src->len >= 1024 * 1024) diag_memory("large file lexed");
    const bool ok = parse_file_impl(prog, src, toks, false, true);
    free(toks);
    if (src->len >= 1024 * 1024) diag_memory("large file parsed");
    return ok;
}

// One instantiation of generic function `generic`: its declaration read again
// from its tokens, a syntax tree of its own that the checker annotates as it
// checks it with the type arguments bound. It read once, so it reads again.
decl *parse_generic_instance(const decl *generic)
{
    parser p = *(const parser *)generic->generic_parser;
    p.recover = false;
    p.has_rest = false;
    p.pending.items = NULL;
    p.pending.count = p.pending.cap = 0;
    if (setjmp(p.fail)) return NULL;
    decl *d = parse_method(&p, generic->owner);
    d->kind = generic->owner ? DECL_METHOD : DECL_FUNCTION;
    d->generic_parser = NULL;
    d->unit = generic->unit;
    return d;
}

// One instantiation of generic struct `generic`, read again from its name on: a DECL_STRUCT of its own, with its
// own fields and methods, that the checker checks with the type arguments bound.
decl *parse_generic_struct_instance(const decl *generic)
{
    parser p = *(const parser *)generic->generic_parser;
    p.recover = false;
    p.has_rest = false;
    p.pending.items = NULL;
    p.pending.count = p.pending.cap = 0;
    if (setjmp(p.fail)) return NULL;
    decl *d = parse_data_decl(&p, DECL_STRUCT, false);
    d->kind = DECL_STRUCT;
    d->generic_parser = NULL;
    d->unit = generic->unit;
    return d;
}

// What a build starts in, written as code (purrc --scene "Battle { side = 50 }"): one expression, the whole text.
// NULL, with the error said, when it isn't one.
expr *parse_expression_text(program *prog, token *toks)
{
    parser p = {.toks = toks, .prog = prog};
    p.unit = NEW(unit);
    p.unit->decl_col = 1;
    if (setjmp(p.fail)) return NULL;
    expr *e = parse_expr(&p);
    if (!at(&p, T_EOF)) {
        diag_error_rule(peek(&p)->at, "--scene takes a prefab, a scene, or a scene and its fields, like 'Battle { side = 50 "
                   "}'");
        return NULL;
    }
    return e;
}

// A .tweaks file: `Name = value;` entries, a tweak's qualified name and a constant expression, with comments
// (tweaks.c). False, with the error said, at the first that isn't one.
bool parse_tweaks_file(program *prog, token *toks, tweak_entries *out)
{
    parser p = {.toks = toks, .prog = prog};
    p.unit = NEW(unit);
    p.unit->decl_col = 1;
    if (setjmp(p.fail)) return false;
    while (!at(&p, T_EOF)) {
        tweak_entry entry = {0};
        const token *first = expect_ident(&p, "a tweak's name, like 'KickUp' or 'Gun.kick'");
        entry.at = first->at;
        sb name = {0};
        sb_printf(&name, STR_FMT, STR_ARG(first->text));
        while (at(&p, T_DOT)) {
            advance(&p);
            const token *part = expect_ident(&p, "the rest of the tweak's name after '.'");
            sb_printf(&name, "." STR_FMT, STR_ARG(part->text));
        }
        entry.name = (str){name.data, (int)name.len};
        expect(&p, T_ASSIGN, "'=' after the tweak's name: 'KickUp = 0.5;'");
        const token *from = peek(&p);
        entry.value = parse_expr(&p);
        const token *semi = expect(&p, T_SEMI, "';' after the tweak's value");
        entry.text = (str){from->text.ptr, (int)(semi->text.ptr - from->text.ptr)};
        while (entry.text.len > 0 && (entry.text.ptr[entry.text.len - 1] == ' ' || entry.text.ptr[entry.text.len - 1] == '\t'))
            entry.text.len--;
        vec_push(*out, entry);
    }
    return true;
}
