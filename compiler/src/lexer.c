#include "lexer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "version.h"
#include "say.h"

static const struct {
    const char *text;
    tok_kind kind;
} keywords[] = {
    {"component", T_COMPONENT},
    {"singleton", T_SINGLETON},
    {"system", T_SYSTEM},
    {"mut", T_MUT},
    {"var", T_VAR},
    {"with", T_WITH},
    {"without", T_WITHOUT},
    {"if", T_IF},
    {"else", T_ELSE},
    {"return", T_RETURN},
    {"true", T_TRUE},
    {"false", T_FALSE},
    {"switch", T_SWITCH},
    {"case", T_CASE},
    {"default", T_DEFAULT},
    {"break", T_BREAK},
    {"while", T_WHILE},
    {"for", T_FOR},
    {"foreach", T_FOREACH},
    {"parallel", T_PARALLEL},
    {"indexed", T_INDEXED},
    {"continue", T_CONTINUE},
    {"this", T_THIS},
    {"fail", T_FAIL},
    {"try", T_TRY},
    {"await", T_AWAIT},
    {"is", T_IS},
    {"null", T_NULL},
};

// The words that are special only before another name or a bracket, where a declaration, a parameter or a statement
// starts: parser.c's. tools/purr_words.mjs checks that every one it reads is here.
static const char *const leading_words[] = {
    "asset", "async", "at", "build", "by", "cached", "chunk", "command", "const", "data", "dev", "entity", "enum",
    "event", "extern", "external", "extrapolate", "fails", "flags", "get", "given", "has", "in", "input", "local",
    "lookup", "loose", "machine", "namespace", "offered", "offset", "operator", "out", "override", "ownership", "predict",
    "prefab", "prepare", "previous", "query", "sample", "sanitize", "scene", "set", "settings", "shared", "struct", "tree", "tweak",
    "using", "verified", "view", "virtual", "where", "worker",
};

const char *lex_keyword_at(const int index)
{
    return index >= 0 && (size_t)index < sizeof keywords / sizeof keywords[0] ? keywords[index].text : NULL;
}

const char *lex_leading_word_at(const int index)
{
    return index >= 0 && (size_t)index < sizeof leading_words / sizeof leading_words[0] ? leading_words[index] : NULL;
}

bool lex_is_keyword(const str name)
{
    for (int i = 0; lex_keyword_at(i); i++) {
        if (str_eq_c(name, lex_keyword_at(i))) return true;
    }
    return false;
}

bool lex_is_word(const str name)
{
    for (int i = 0; lex_leading_word_at(i); i++) {
        if (str_eq_c(name, lex_leading_word_at(i))) return true;
    }
    return lex_is_keyword(name);
}

typedef struct lexer {
    const char *p;
    const char *end;
    int line;
    const char *line_start;
    int file;
} lexer;

static loc here(const lexer *lx)
{
    return (loc){lx->line, (int)(lx->p - lx->line_start) + 1, lx->file};
}

// A line ends at "\n", or "\r\n" in files saved on Windows.
static bool is_line_end(const char *p, const char *end)
{
    return *p == '\n' || (*p == '\r' && p + 1 < end && p[1] == '\n');
}

static bool is_ident_start(const char c)
{
    return isalpha((unsigned char)c) || c == '_';
}

static bool is_ident_char(const char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

// Skips whitespace and comments. Returns false on an unterminated block comment.
static bool skip_trivia(lexer *lx)
{
    while (lx->p < lx->end) {
        const char c = *lx->p;
        if (c == '\n') {
            lx->p++;
            lx->line++;
            lx->line_start = lx->p;
        } else if (c == ' ' || c == '\t' || c == '\r') {
            lx->p++;
        } else if (c == '/' && lx->p + 1 < lx->end && lx->p[1] == '/') {
            while (lx->p < lx->end && *lx->p != '\n') lx->p++;
        } else if (c == '/' && lx->p + 1 < lx->end && lx->p[1] == '*') {
            const loc start = here(lx);
            lx->p += 2;
            while (lx->p < lx->end && !(*lx->p == '*' && lx->p + 1 < lx->end && lx->p[1] == '/')) {
                if (*lx->p == '\n') {
                    lx->line++;
                    lx->line_start = lx->p + 1;
                }
                lx->p++;
            }
            if (lx->p >= lx->end) {
                diag_error_purr(start, "this comment has no closing '*/'");
                return false;
            }
            lx->p += 2;
        } else {
            break;
        }
    }
    return true;
}

static bool is_digit_in_base(const char c, const int base)
{
    if (base == 2) return c == '0' || c == '1';
    if (base == 16) return isxdigit((unsigned char)c);
    return isdigit((unsigned char)c);
}

// Digits with optional `_` separators, as in C#: a run of underscores is only
// consumed when a digit follows it, so `1_` stops before the underscore and is
// then rejected as an invalid number. `leading` allows `_` before the first
// digit, which C# permits right after a 0x or 0b prefix.
static void lex_digits(lexer *lx, const int base, const bool leading)
{
    bool any = false;
    while (lx->p < lx->end) {
        if (is_digit_in_base(*lx->p, base)) {
            lx->p++;
            any = true;
            continue;
        }
        if (*lx->p != '_' || (!any && !leading)) break;
        const char *q = lx->p;
        while (q < lx->end && *q == '_') q++;
        if (q >= lx->end || !is_digit_in_base(*q, base)) break;
        lx->p = q;
    }
}

// Numbers: 12, 1.5, .5, 1e3, 2.5e-3, with an optional f suffix meaning float,
// or deg for a float in radians, converted from degrees by the parser.
// Integers can also be hex (0x1F) or binary (0b1010). `_` separates digits.
static tok_kind lex_number(lexer *lx)
{
    if (*lx->p == '0' && lx->p + 1 < lx->end) {
        const char prefix = lx->p[1];
        const bool hex = prefix == 'x' || prefix == 'X';
        const bool binary = prefix == 'b' || prefix == 'B';
        if (hex || binary) {
            lx->p += 2;
            lex_digits(lx, hex ? 16 : 2, true);
            if (lx->p < lx->end && (*lx->p == 'L' || *lx->p == 'l')) lx->p++; // A long
            return T_INT;
        }
    }

    bool is_float = false;
    lex_digits(lx, 10, false);
    if (lx->p + 1 < lx->end && *lx->p == '.' && isdigit((unsigned char)lx->p[1])) {
        is_float = true;
        lx->p++;
        lex_digits(lx, 10, false);
    }
    if (lx->p < lx->end && (*lx->p == 'e' || *lx->p == 'E')) {
        const char *save = lx->p;
        lx->p++;
        if (lx->p < lx->end && (*lx->p == '+' || *lx->p == '-')) lx->p++;
        if (lx->p < lx->end && isdigit((unsigned char)*lx->p)) {
            is_float = true;
            lex_digits(lx, 10, false);
        } else {
            lx->p = save;
        }
    }
    if (lx->end - lx->p >= 3 && memcmp(lx->p, "deg", 3) == 0) {
        is_float = true;
        lx->p += 3;
    } else if (lx->p < lx->end && (*lx->p == 'f' || *lx->p == 'F' || *lx->p == 'd' || *lx->p == 'D')) {
        is_float = true;
        lx->p++;
    } else if (!is_float && lx->p < lx->end && (*lx->p == 'L' || *lx->p == 'l')) {
        lx->p++; // A long: 5L
    }
    return is_float ? T_FLOAT : T_INT;
}

// Reads text up to its closing quote or, in text with values, the `{` that
// starts one, and stands after it. Returns '"' or '{', or 0 after an error.
// `start` is where the token starts, for the error about a missing quote.
static char lex_text(lexer *lx, const bool values, const loc start)
{
    while (lx->p < lx->end && !is_line_end(lx->p, lx->end)) {
        const unsigned char ch = (unsigned char)*lx->p;
        if (ch == '"') {
            lx->p++;
            return '"';
        }
        if (values && ch == '{') {
            if (lx->p + 1 < lx->end && lx->p[1] == '{') { // {{ is a brace
                lx->p += 2;
                continue;
            }
            lx->p++;
            return '{';
        }
        if (values && ch == '}') {
            if (lx->p + 1 < lx->end && lx->p[1] == '}') {
                lx->p += 2;
                continue;
            }
            diag_error_purr(here(lx), "write '}}' for a '}' in text");
            lx->p++;
            return 0;
        }
        if (ch == '\\') {
            const char esc = lx->p + 1 < lx->end ? lx->p[1] : '\0';
            if (esc == '\0' || is_line_end(lx->p + 1, lx->end)) break;
            if (esc != '"' && esc != '\\' && esc != 'n' && esc != 'r' && esc != 't') {
                diag_error_purr(here(lx), "unknown escape '\\%c'; text can use \\\", \\\\, \\n, \\r and \\t", esc);
                lx->p += 2;
                return 0;
            }
            lx->p += 2;
            continue;
        }
        if (ch < ' ' || ch == 0x7F) {
            diag_error_purr(here(lx), "text can't hold control characters: use \\n for a new line and \\t for a tab");
            lx->p++;
            return 0;
        }
        if (ch >= 0x80) { // UTF-8: a lead byte and its continuation bytes
            const int more = ch >= 0xF0 && ch < 0xF5 ? 3 : ch >= 0xE0 ? 2 : ch >= 0xC2 && ch < 0xE0 ? 1 : -1;
            bool valid = more > 0 && ch < 0xF5;
            for (int i = 1; valid && i <= more; i++) {
                valid = lx->p + i < lx->end && ((unsigned char)lx->p[i] & 0xC0u) == 0x80u;
            }
            if (!valid) {
                diag_error_rule(here(lx), "text isn't valid UTF-8: save the file as UTF-8");
                lx->p++;
                return 0;
            }
            lx->p += 1 + more;
            continue;
        }
        lx->p++;
    }
    diag_error_purr(start, "text has no closing '\"'");
    return 0;
}

// The values open in text with values: their braces and parentheses, so a
// `}` of their own doesn't end them and a `:` inside parentheses isn't a format.
typedef struct text_value {
    int braces;
    int parens;
} text_value;

// ---------------------------------------------------------------------------
// Conditional compilation: #if, #elif, #else, #endif, #define and #undef, as in C#. A
// directive is a line of its own, and the lines it leaves out aren't read as
// code, only looked through for the directives that end them, so they can
// hold anything (code for another version of purr).

// An #if whose #endif hasn't come yet.
typedef struct cond {
    loc at;       // The #if
    bool taken;   // One of its branches was read, so the rest are left out
    bool in_else; // Past its #else
} cond;

typedef VEC(cond) cond_stack;

static void add_span(lex_spans *spans, const int first, const int last, const bool directive)
{
    if (!spans || last < first) return;
    const lex_span span = {first, last, directive};
    vec_push(*spans, span);
}

// Whether only spaces come before lx->p on its line.
static bool starts_line(const lexer *lx)
{
    for (const char *p = lx->line_start; p < lx->p; p++) {
        if (*p != ' ' && *p != '\t') return false;
    }
    return true;
}

// A directive's condition, read from `p` to `end` on the lexer's line.
typedef struct cond_reader {
    const char *p;
    const char *end;
    const lexer *lx;
    bool ok;
    const void *own; // The file's #defines and #undefs so far (file_symbols)
    // The build's symbol the last operand read was, when the build gave it a value, and that value: what an `==`
    // beside it can't compare
    str valued;
    const char *value;
} cond_reader;

// What a condition that reads a value is told to do instead.
static void cond_value_note(void)
{
    diag_note("read the value in code, 'const int SIDE = define(SIDE, 500);', or define a symbol for each choice, '#if "
              "SIDE_3'");
}

static loc cond_here(const cond_reader *c)
{
    return (loc){c->lx->line, (int)(c->p - c->lx->line_start) + 1, c->lx->file};
}

static void cond_space(cond_reader *c)
{
    while (c->p < c->end && (*c->p == ' ' || *c->p == '\t' || *c->p == '\r')) c->p++;
}

// PURR_0_3_OR_NEWER, or PURR_0_3_1_OR_NEWER: true in that version of purr and
// newer ones. Its numbers into `v`.
static bool version_symbol(const str name, int v[3])
{
    const char *p = name.ptr + 5;
    const char *end = name.ptr + name.len;
    if (name.len < 5 || memcmp(name.ptr, "PURR_", 5) != 0) return false;
    v[0] = v[1] = v[2] = 0;
    for (int part = 0; part < 3; part++) {
        if (p >= end || !isdigit((unsigned char)*p)) return part >= 2;
        int n = 0;
        while (p < end && isdigit((unsigned char)*p) && n < 100000) n = n * 10 + (*p++ - '0');
        v[part] = n;
        if (end - p == 9 && memcmp(p, "_OR_NEWER", 9) == 0) return part >= 1;
        if (p >= end || *p != '_') return false;
        p++;
    }
    return false;
}

// The symbols a build defines for every file:
// what its command line named, with a value if it gave one,
// DEBUG, and PACKAGE_<NAME> for each package the game builds with (and what
// answers PACKAGE_NAMED_<word>: whether the game's own Purr has it). And those
// of them conditions and code read, with what each was: builds that differ in
// one are different games.
typedef struct build_symbol {
    str name;
    const char *value; // NULL for none
} build_symbol;

static VEC(build_symbol) build_symbols;
static VEC(lex_symbol) read_symbols;
static lex_game_names *named_by;
static const void *named_context;

// Each file's own symbols, as its #define and #undef lines left them, for code
// that reads them once the file is lexed (lex_read_symbol): by the file's
// name, the last word standing.
typedef struct kept_symbol {
    int file; // As diag_add_source numbered it
    str name;
    bool defined;
} kept_symbol;

static VEC(kept_symbol) kept_symbols;

// Their arrays are the arena's, which whoever compiles again has reset: nothing of them is kept.
void lex_symbols_reset(void)
{
    memset(&build_symbols, 0, sizeof build_symbols);
    memset(&read_symbols, 0, sizeof read_symbols);
    memset(&kept_symbols, 0, sizeof kept_symbols);
    named_by = NULL;
    named_context = NULL;
}

// A file lexed again says its symbols again: what it said before goes.
static void forget_file_symbols(const int file)
{
    int kept = 0;
    for (int i = 0; i < kept_symbols.count; i++) {
        if (kept_symbols.items[i].file != file) kept_symbols.items[kept++] = kept_symbols.items[i];
    }
    kept_symbols.count = kept;
}

static bool reserved_symbol(const str name)
{
    return (name.len >= 5 && memcmp(name.ptr, "PURR_", 5) == 0) || (name.len >= 8 && memcmp(name.ptr, "PACKAGE_", 8) == 0);
}

bool lex_identifier_ok(const str name)
{
    if (!name.len || str_starts_with_c(name, "purr_")) return false;
    for (int i = 0; i < name.len; i++) {
        const unsigned char ch = (unsigned char)name.ptr[i];
        if (!(ch == '_' || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (i && ch >= '0' && ch <= '9'))) return false;
    }
    for (size_t i = 0; i < sizeof keywords / sizeof keywords[0]; i++) {
        if (str_eq_c(name, keywords[i].text)) return false;
    }
    return true;
}

bool lex_symbol_ok(const char *name)
{
    if (!is_ident_start(name[0])) return false;
    for (const char *p = name; *p; p++) {
        if (!is_ident_char(*p)) return false;
    }
    return strcmp(name, "true") != 0 && strcmp(name, "false") != 0 && !reserved_symbol((str){name, (int)strlen(name)});
}

int lex_define_name_length(const char *spec)
{
    const char *equals = strchr(spec, '=');
    return equals ? (int)(equals - spec) : (int)strlen(spec);
}

bool lex_define_ok(const char *spec)
{
    const int n = lex_define_name_length(spec);
    if (n == 0 || n > 255) return false;
    char name[256];
    memcpy(name, spec, (size_t)n);
    name[n] = '\0';
    return lex_symbol_ok(name);
}

static build_symbol *build_defines(const str name)
{
    for (int i = 0; i < build_symbols.count; i++) {
        if (str_eq(name, build_symbols.items[i].name)) return &build_symbols.items[i];
    }
    return NULL;
}

void lex_define(const char *spec)
{
    const int n = lex_define_name_length(spec);
    const build_symbol symbol = {{spec, n}, spec[n] == '=' ? spec + n + 1 : NULL};
    build_symbol *there = build_defines(symbol.name);
    if (there) there->value = symbol.value; // The later one, as a file's last #define or #undef stands
    else vec_push(build_symbols, symbol);
}

void lex_define_package(const char *package)
{
    const size_t n = strlen(package);
    char *name = arena_alloc(n + 9);
    memcpy(name, "PACKAGE_", 8);
    for (size_t i = 0; i < n; i++) {
        const unsigned char ch = (unsigned char)package[i];
        name[8 + i] = isalnum(ch) ? (char)toupper(ch) : '_';
    }
    name[8 + n] = '\0';
    lex_define(name);
}

void lex_define_named(lex_game_names *names, const void *context)
{
    named_by = names;
    named_context = context;
}

// Where a word is by itself in `len` bytes from `from` on, of the text that starts at `text`
static const char *text_name(const char *from, const size_t len, const str word, const char *text)
{
    const size_t n = (size_t)word.len;
    const char *const end = from + len;
    for (const char *at = from; n && (size_t)(end - at) >= n; at++) {
        at = memchr(at, word.ptr[0], (size_t)(end - at) - n + 1);
        if (!at) return NULL;
        if (memcmp(at, word.ptr, n) == 0 && (at == text || !is_ident_char(at[-1])) && (at + n == end || !is_ident_char(at[n]))) return at;
    }
    return NULL;
}

bool lex_text_names(const char *text, const size_t len, const str word) { return text_name(text, len, word, text) != NULL; }

// Whether what's at `at` in a text is under an `#if PACKAGE_<NAME>` of a package the build hasn't
static bool package_left_out(const char *text, const char *at)
{
    int depth = 0, out = 0; // How many #ifs it's in, and which of them leaves it out
    for (const char *line = text; line < at;) {
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        const char *next = memchr(line, '\n', (size_t)(at - line));
        if (*p == '#') {
            for (p++; *p == ' ' || *p == '\t'; p++) {}
            const char *word = p;
            while (p < at && is_ident_char(*p)) p++;
            const str is = {word, (int)(p - word)};
            if (str_eq_c(is, "if")) {
                depth++;
                while (*p == ' ' || *p == '\t') p++;
                const char *name = p;
                while (p < at && is_ident_char(*p)) p++;
                const str symbol = {name, (int)(p - name)};
                while (*p == ' ' || *p == '\t' || *p == '\r') p++;
                const bool alone = *p == '\n' || (*p == '/' && p[1] == '/');
                if (!out && alone && str_starts_with_c(symbol, "PACKAGE_") && !str_starts_with_c(symbol, "PACKAGE_NAMED_") && !build_defines(symbol)) out = depth;
            } else if (str_eq_c(is, "endif")) {
                if (out == depth) out = 0;
                depth--;
            } else if ((str_eq_c(is, "else") || str_eq_c(is, "elif")) && out == depth) {
                out = 0;
            }
        }
        if (!next) break;
        line = next + 1;
    }
    return out != 0;
}

bool lex_game_text_names(const char *text, const size_t len, const str word)
{
    const char *const end = text + len;
    for (const char *at = text; (at = text_name(at, (size_t)(end - at), word, text)) != NULL; at += word.len) {
        if (!package_left_out(text, at)) return true;
    }
    return false;
}

const lex_symbol *lex_symbols_read(int *count)
{
    *count = read_symbols.count;
    return read_symbols.items;
}

// What a condition or code reads a build's symbol as, noted by name, in order
// of the names, with its value: `*value`, when that's asked for.
static bool read_build_symbol(const str name, const char **value)
{
    static const char named[] = "PACKAGE_NAMED_";
    const int word = (int)sizeof named - 1;
    const build_symbol *symbol = build_defines(name);
    bool defined = symbol != NULL;
    if (value) *value = symbol ? symbol->value : NULL;
    int at = 0;
    for (; at < read_symbols.count; at++) {
        const char *other = read_symbols.items[at].name;
        const size_t other_len = strlen(other);
        const size_t shared = (size_t)name.len < other_len ? (size_t)name.len : other_len;
        int order = memcmp(name.ptr, other, shared);
        if (order == 0) order = (int)name.len - (int)other_len;
        if (order == 0) return read_symbols.items[at].defined;
        if (order < 0) break;
    }
    if (!defined && named_by && name.len > word && memcmp(name.ptr, named, (size_t)word) == 0)
        defined = named_by((str){name.ptr + word, name.len - word}, named_context);
    char *copy = arena_alloc((size_t)name.len + 1);
    memcpy(copy, name.ptr, (size_t)name.len);
    copy[name.len] = '\0';
    const lex_symbol read = {copy, defined, symbol ? symbol->value : NULL};
    vec_push(read_symbols, read);
    for (int i = read_symbols.count - 1; i > at; i--) read_symbols.items[i] = read_symbols.items[i - 1];
    read_symbols.items[at] = read;
    return defined;
}

// A file's own symbols: what its #define and #undef lines said, the last word standing.
typedef struct file_symbol {
    str name;
    bool defined;
} file_symbol;

typedef VEC(file_symbol) file_symbols;

int lex_read_symbol(const str name, const int file, const char **value, bool *own)
{
    *value = NULL;
    if (own) *own = false;
    int v[3];
    if (version_symbol(name, v)) return purr_version_at_least(v[0], v[1], v[2]) ? 1 : 0;
    if (name.len >= 5 && memcmp(name.ptr, "PURR_", 5) == 0) return -1;
    for (int i = kept_symbols.count - 1; i >= 0; i--) {
        const kept_symbol *k = &kept_symbols.items[i];
        if (k->file == file && str_eq(k->name, name)) {
            if (own) *own = true;
            return k->defined ? 1 : 0;
        }
    }
    return read_build_symbol(name, value) ? 1 : 0;
}

static bool cond_or(cond_reader *c);

static bool cond_primary(cond_reader *c)
{
    cond_space(c);
    c->valued = (str){NULL, 0};
    c->value = NULL;
    if (c->p >= c->end) {
        if (c->ok) {
            diag_error_purr(cond_here(c), "a condition is missing");
            diag_note("use a symbol, like '#if DEBUG' or '#if PURR_0_3_OR_NEWER', with !, && and ||");
        }
        c->ok = false;
        return false;
    }
    if (*c->p == '!' && !(c->p + 1 < c->end && c->p[1] == '=')) {
        c->p++;
        return !cond_primary(c);
    }
    if (*c->p == '(') {
        const loc open = cond_here(c);
        c->p++;
        const bool value = cond_or(c);
        cond_space(c);
        if (c->p < c->end && *c->p == ')') {
            c->p++;
        } else if (c->ok) {
            diag_error_purr(open, "this '(' has no ')'");
            c->ok = false;
        }
        c->valued = (str){NULL, 0}; // What's in parentheses is a condition, no symbol
        c->value = NULL;
        return value;
    }
    if (is_ident_start(*c->p)) {
        const loc at = cond_here(c);
        const char *start = c->p;
        while (c->p < c->end && is_ident_char(*c->p)) c->p++;
        const str name = {start, (int)(c->p - start)};
        const char *after = c->p;
        while (after < c->end && (*after == ' ' || *after == '\t')) after++;
        if (str_eq_c(name, "defined") && after < c->end && *after == '(') { // C's spelling, and code's
            if (c->ok) {
                const char *inner = after + 1;
                while (inner < c->end && (*inner == ' ' || *inner == '\t')) inner++;
                int len = 0;
                while (inner + len < c->end && is_ident_char(inner[len])) len++;
                const str symbol = len ? (str){inner, len} : str_from("DEBUG");
                diag_error_purr(at, "'#if' takes the symbol's name alone: '#if " STR_FMT "'", STR_ARG(symbol));
                diag_note("'defined(" STR_FMT ")' only works in code: 'const bool HAS = defined(" STR_FMT ");'",
                          STR_ARG(symbol), STR_ARG(symbol));
            }
            c->ok = false;
            c->p = c->end;
            return false;
        }
        if (str_eq_c(name, "true")) return true;
        if (str_eq_c(name, "false")) return false;
        int v[3];
        if (version_symbol(name, v)) return purr_version_at_least(v[0], v[1], v[2]);
        // PURR_ is purr's own: a version misspelled doesn't quietly leave code out
        if (name.len >= 5 && memcmp(name.ptr, "PURR_", 5) == 0) {
            if (c->ok) {
                diag_error_purr(at, "unknown symbol '" STR_FMT "'", STR_ARG(name));
                diag_note("for a version of purr, write PURR_0_3_OR_NEWER, which is true in 0.3 and newer");
            }
            c->ok = false;
            return false;
        }
        const file_symbols *own = c->own;
        for (int i = own ? own->count - 1 : -1; i >= 0; i--) {
            if (str_eq(own->items[i].name, name)) return own->items[i].defined;
        }
        const char *value = NULL;
        const bool defined = read_build_symbol(name, &value);
        if (value) {
            c->valued = name;
            c->value = value;
        }
        return defined;
    }
    if (c->ok) {
        diag_error_purr(cond_here(c), "a condition can't have '%c'", *c->p);
        diag_note("use symbols, like '#if DEBUG' or '#if PURR_0_3_OR_NEWER', with !, &&, ||, == and !=");
    }
    c->ok = false;
    c->p = c->end;
    return false;
}

// == and !=, both sides read whatever the first says, as with && and ||. They
// compare whether symbols are defined: a symbol's value is code's to read, so
// one beside a symbol the build gave a value is an error, as #if ARMY == Huge
// with --define ARMY=Huge would quietly compare two symbols' being defined.
static bool cond_equality(cond_reader *c)
{
    bool value = cond_primary(c);
    str valued = c->valued;
    const char *valued_value = c->value;
    for (;;) {
        cond_space(c);
        const bool eq = c->p + 1 < c->end && c->p[0] == '=' && c->p[1] == '=';
        const bool ne = c->p + 1 < c->end && c->p[0] == '!' && c->p[1] == '=';
        if (!eq && !ne) return value;
        const loc op = cond_here(c);
        c->p += 2;
        cond_space(c);
        if (c->p < c->end && (isdigit((unsigned char)*c->p) || *c->p == '"' || *c->p == '\'' || *c->p == '-' || *c->p == '.')) {
            if (c->ok) {
                diag_error_purr(cond_here(c), "'#if' can't read a symbol's value, only whether it's defined");
                cond_value_note();
            }
            c->ok = false;
            c->p = c->end;
            return false;
        }
        const bool other = cond_primary(c);
        if (!valued.len) {
            valued = c->valued;
            valued_value = c->value;
        }
        if (valued.len) {
            if (c->ok) {
                diag_error_purr(op, "'#if' can't read the value of '" STR_FMT "' ('%s'), only whether it's defined",
                           STR_ARG(valued), valued_value);
                cond_value_note();
            }
            c->ok = false;
            c->p = c->end;
            return false;
        }
        value = eq ? value == other : value != other;
    }
}

static bool cond_and(cond_reader *c)
{
    bool value = cond_equality(c);
    for (;;) {
        cond_space(c);
        if (!(c->p + 1 < c->end && c->p[0] == '&' && c->p[1] == '&')) return value;
        c->p += 2;
        const bool other = cond_equality(c);
        value = value && other;
    }
}

static bool cond_or(cond_reader *c)
{
    bool value = cond_and(c);
    for (;;) {
        cond_space(c);
        if (!(c->p + 1 < c->end && c->p[0] == '|' && c->p[1] == '|')) return value;
        c->p += 2;
        const bool other = cond_and(c);
        value = value || other;
    }
}

// The condition of #if or #elif, which is all that's left of its line.
static bool read_condition(cond_reader *c)
{
    const bool value = cond_or(c);
    cond_space(c);
    if (c->p < c->end && c->ok) {
        if (*c->p == '<' || *c->p == '>' || *c->p == '=') { // #if SIDE > 3, #if SIDE = 3: a value compared
            diag_error_purr(cond_here(c), "'#if' can't compare a symbol's value, only check whether it's defined");
            cond_value_note();
        } else {
            diag_error_purr(cond_here(c), "unexpected '%.*s' after the condition", (int)(c->end - c->p), c->p);
        }
        c->ok = false;
    }
    return value;
}

// The directive word after the '#' at `p`, and where what follows it starts.
static str directive_word(const char *p, const char *end, const char **after)
{
    p++;
    while (p < end && (*p == ' ' || *p == '\t')) p++;
    const char *word = p;
    while (p < end && is_ident_char(*p)) p++;
    *after = p;
    return (str){word, (int)(p - word)};
}

// Leaves out the lines after a directive, up to the #elif, #else or #endif
// of its #if, and stands at that directive's '#'; or at the end of the file,
// for lex_impl to say the #if never ended.
static void skip_branch(lexer *lx, lex_spans *spans)
{
    while (lx->p < lx->end && *lx->p != '\n') lx->p++;
    if (lx->p < lx->end) {
        lx->p++;
        lx->line++;
        lx->line_start = lx->p;
    }
    const int first = lx->line;
    int depth = 0; // #ifs inside what's left out
    while (lx->p < lx->end) {
        const char *q = lx->p;
        while (q < lx->end && (*q == ' ' || *q == '\t')) q++;
        if (q < lx->end && *q == '#') {
            const char *after;
            const str word = directive_word(q, lx->end, &after);
            const bool ends = str_eq_c(word, "endif");
            if (str_eq_c(word, "if")) {
                depth++;
            } else if ((ends || str_eq_c(word, "elif") || str_eq_c(word, "else")) && depth == 0) {
                add_span(spans, first, lx->line - 1, false);
                lx->p = q;
                return;
            } else if (ends) {
                depth--;
            }
        }
        while (lx->p < lx->end && *lx->p != '\n') lx->p++;
        if (lx->p < lx->end) {
            lx->p++;
            lx->line++;
            lx->line_start = lx->p;
        }
    }
    add_span(spans, first, lx->line, false);
}

// Reads the directive at lx->p (its '#'), to the end of its line, and leaves
// out what it says to. False after reporting an error.
static bool directive(lexer *lx, cond_stack *conds, lex_spans *spans, file_symbols *own, const bool before_code)
{
    const loc at = here(lx);
    const char *line_end = lx->p;
    while (line_end < lx->end && *line_end != '\n') line_end++;
    // A comment can follow it.
    const char *text_end = line_end;
    for (const char *q = lx->p; q + 1 < line_end; q++) {
        if (q[0] == '/' && q[1] == '/') {
            text_end = q;
            break;
        }
    }
    const char *after;
    const str word = directive_word(lx->p, text_end, &after);
    add_span(spans, at.line, at.line, true);
    cond_reader c = {after, text_end, lx, true, own, {NULL, 0}, NULL};
    cond *top = conds->count > 0 ? &conds->items[conds->count - 1] : NULL;
    bool skip = false;
    bool ok = true;
    if (str_eq_c(word, "if")) {
        const bool value = read_condition(&c);
        const cond pushed = {at, value, false};
        vec_push(*conds, pushed);
        skip = !value;
    } else if (str_eq_c(word, "elif") || str_eq_c(word, "else")) {
        const bool is_else = str_eq_c(word, "else");
        if (!top) {
            diag_error_purr(at, "'#" STR_FMT "' has no #if", STR_ARG(word));
            lx->p = line_end;
            return false;
        }
        if (top->in_else) {
            diag_error_purr(at, "'#" STR_FMT "' can't come after #else", STR_ARG(word));
            diag_note_at(top->at, "its #if is here");
            ok = false;
        }
        bool value = true;
        if (is_else) {
            top->in_else = true;
            cond_space(&c);
            if (c.p < c.end) {
                diag_error_purr(cond_here(&c), "#else can't have a condition: use #elif");
                ok = false;
            }
        } else {
            value = read_condition(&c);
        }
        skip = top->taken || !value;
        top->taken = top->taken || value;
    } else if (str_eq_c(word, "endif")) {
        if (!top) {
            diag_error_purr(at, "'#endif' has no #if");
            lx->p = line_end;
            return false;
        }
        cond_space(&c);
        if (c.p < c.end) {
            diag_error_purr(cond_here(&c), "#endif can't have anything after it");
            ok = false;
        }
        conds->count--;
    } else if (str_eq_c(word, "define") || str_eq_c(word, "undef")) {
        // A file's own symbol, for the whole file: so before any of its code, as in C#
        cond_space(&c);
        const loc name_at = cond_here(&c);
        const char *start = c.p;
        while (c.p < c.end && is_ident_char(*c.p)) c.p++;
        const str name = {start, (int)(c.p - start)};
        cond_space(&c);
        if (name.len == 0 || !is_ident_start(*start) || c.p < c.end) {
            diag_error_purr(name_at, "'#" STR_FMT "' takes one symbol, like '#" STR_FMT " FAST'", STR_ARG(word),
                       STR_ARG(word));
            diag_note("for a value, use a constant, 'const int SIDE = 500;', or '--define SIDE=500' and 'define(SIDE, "
                      "500)' in code");
            ok = false;
        } else if (str_eq_c(name, "true") || str_eq_c(name, "false")) {
            diag_error_purr(name_at, "a symbol can't be named '" STR_FMT "'", STR_ARG(name));
            ok = false;
        } else if (reserved_symbol(name)) {
            diag_error_purr(name_at, "'" STR_FMT "' can't be defined here: names starting with PURR_ or PACKAGE_ are "
                       "reserved", STR_ARG(name));
            ok = false;
        } else if (!before_code) {
            diag_error_purr(at, "'#" STR_FMT "' must come before the file's first declaration", STR_ARG(word));
            diag_note("move it to the top of the file, or use `purr build --define " STR_FMT "` for the whole game",
                      STR_ARG(name));
            ok = false;
        } else {
            const file_symbol said = {name, word.len == 6};
            vec_push(*own, said);
            const kept_symbol kept = {lx->file, name, word.len == 6}; // For code's defined(NAME), once the file is lexed
            vec_push(kept_symbols, kept);
        }
    } else {
        diag_error_purr(at, "unknown directive '#" STR_FMT "'", STR_ARG(word));
        diag_note("the directives are #if, #elif, #else, #endif, #define and #undef");
        lx->p = line_end;
        return false;
    }
    lx->p = line_end;
    if (skip) skip_branch(lx, spans);
    return ok && c.ok;
}

// Reads a character literal at lx->p (its opening quote) and stands after it:
// 'a', one character of UTF-8, or one of the escapes \' \" \\ \n \r \t and \0.
// False after reporting an error, standing where the line's lexing goes on.
static bool lex_char(lexer *lx, const loc start)
{
    const char *p = lx->p + 1;
    const char *line_end = p;
    while (line_end < lx->end && !is_line_end(line_end, lx->end)) line_end++;
    if (p < line_end && *p == '\'') {
        diag_error_purr(start, "a char can't be empty");
        diag_note("use '\\0' for no character, or \"\" for empty text");
        lx->p = p + 1;
        return false;
    }
    // The quote that would close it, for what's said of one that isn't one character: the next on the line
    const char *close = p + (p < line_end && *p == '\\' ? 2 : 1);
    while (close < line_end && *close != '\'') close++;
    int len = 0; // The character's bytes
    if (p < line_end && *p == '\\') {
        const char esc = p + 1 < line_end ? p[1] : '\0';
        if (esc && !strchr("'\"\\nrt0", esc)) {
            diag_error_purr(start, "unknown escape '\\%c'; a char can use \\', \\\", \\\\, \\n, \\r, \\t and \\0", esc);
            lx->p = close < line_end ? close + 1 : p + 2;
            return false;
        }
        len = esc ? 2 : 0;
    } else if (p < line_end) {
        const unsigned char ch = (unsigned char)*p;
        if (ch < ' ' || ch == 0x7F) {
            diag_error_purr(start, "write control characters in a char as escapes: '\\n' for a new line, '\\t' for a tab");
            lx->p = p + 1;
            return false;
        }
        len = 1;
        if (ch >= 0x80) { // UTF-8: a lead byte and its continuation bytes
            const int more = ch >= 0xF0 && ch < 0xF5 ? 3 : ch >= 0xE0 ? 2 : ch >= 0xC2 && ch < 0xE0 ? 1 : -1;
            bool valid = more > 0;
            uint32_t code = more == 3 ? ch & 0x07u : more == 2 ? ch & 0x0Fu : ch & 0x1Fu;
            for (int i = 1; valid && i <= more; i++) {
                valid = p + i < line_end && ((unsigned char)p[i] & 0xC0u) == 0x80u;
                if (valid) code = code << 6 | ((unsigned char)p[i] & 0x3Fu);
            }
            // A char is a character or none: not a longer form than the shortest, half of a UTF-16 pair, or a
            // number past the last one, which text's bytes can be but no char is
            if (valid && ((more == 2 && code < 0x800u) || (more == 3 && code < 0x10000u) || code > 0x10FFFFu
                          || (code >= 0xD800u && code < 0xE000u))) {
                valid = false;
            }
            if (!valid) {
                diag_error_rule(start, "this char isn't valid UTF-8: save the file as UTF-8");
                lx->p = p + 1;
                return false;
            }
            len = 1 + more;
        }
    }
    if (len == 0 || p + len >= line_end || p[len] != '\'') {
        if (len > 0 && close < line_end) { // 'ab': more than a character between the quotes
            diag_error_purr(start, "a char can only be one character");
            diag_note("for text, use double quotes: \"%.*s\"", (int)(close - p), p);
            lx->p = close + 1;
        } else {
            diag_error_purr(start, "this char has no closing quote");
            diag_note("write one character in single quotes, like 'a'");
            lx->p = p + len;
        }
        return false;
    }
    lx->p = p + len + 1;
    return true;
}

typedef VEC(token) token_list;

// The batch compiler only needs tokens until parse_file returns. In particular a multi-MB
// Unity scene shouldn't keep every size of its doubling token array for the whole build.
static void push_token(token_list *list, const token t, const bool temporary)
{
    if (!temporary) {
        vec_push(*list, t);
        return;
    }
    if (list->count == list->cap) {
        list->cap = list->cap ? list->cap * 2 : 256;
        list->items = realloc(list->items, (size_t)list->cap * sizeof *list->items);
        if (!list->items) {
            say_fatal("out of memory");
        }
    }
    list->items[list->count++] = t;
}

static token *lex_impl(const source *src, const bool tolerant, lex_spans *spans, const bool temporary)
{
    lexer lx = {src->text, src->text + src->len, 1, src->text, src->file};
    token_list toks = {0};
    bool ok = true;
    VEC(text_value) values = {0}; // Innermost last
    cond_stack conds = {0};       // #ifs not ended yet, innermost last
    file_symbols own = {0};       // The file's #defines and #undefs
    forget_file_symbols(src->file);

    // Editors on Windows often start UTF-8 files with a byte-order mark.
    if (src->len >= 3 && memcmp(src->text, "\xEF\xBB\xBF", 3) == 0) {
        lx.p += 3;
        lx.line_start = lx.p;
    }

    for (;;) {
        if (!skip_trivia(&lx)) {
            ok = false;
            const token eof = {.kind = T_EOF, .text = {lx.end, 0}, .at = here(&lx)};
            push_token(&toks, eof, temporary);
            break;
        }
        token t = {0};
        t.at = here(&lx);
        const char *start = lx.p;

        if (lx.p >= lx.end) {
            if (values.count > 0) {
                diag_error_purr(t.at, "this text has no closing '}' and quote");
                ok = false;
            }
            for (int i = 0; i < conds.count; i++) {
                diag_error_purr(conds.items[i].at, "this #if has no #endif");
                ok = false;
            }
            t.kind = T_EOF;
            t.text = (str){start, 0};
            push_token(&toks, t, temporary);
            break;
        }

        char c = *lx.p;
        char n = lx.p + 1 < lx.end ? lx.p[1] : '\0';

        if (c == '#' && values.count == 0 && starts_line(&lx)) {
            if (!directive(&lx, &conds, spans, &own, toks.count == 0)) ok = false;
            continue;
        }

        // @fail, @system: a name that may be one of the language's own words, as in C#
        if (c == '@' && is_ident_start(n)) {
            start = ++lx.p;
            t.escaped = true;
            while (lx.p < lx.end && is_ident_char(*lx.p)) lx.p++;
            t.kind = T_IDENT;
            t.text = (str){start, (int)(lx.p - start)};
            push_token(&toks, t, temporary);
            continue;
        }

        if (is_ident_start(c)) {
            while (lx.p < lx.end && is_ident_char(*lx.p)) lx.p++;
            t.kind = T_IDENT;
            t.text = (str){start, (int)(lx.p - start)};
            // After a '.' it can only be a member's name, whatever word it is: guard.system
            const bool member = toks.count > 0 && toks.items[toks.count - 1].kind == T_DOT;
            for (size_t i = 0; !member && i < sizeof keywords / sizeof keywords[0]; i++) {
                if (str_eq_c(t.text, keywords[i].text)) t.kind = keywords[i].kind;
            }
            push_token(&toks, t, temporary);
            continue;
        }

        // A number can start at its point, as in C#: .5f
        if (isdigit((unsigned char)c) || (c == '.' && lx.p + 1 < lx.end && isdigit((unsigned char)lx.p[1]))) {
            t.kind = lex_number(&lx);
            t.text = (str){start, (int)(lx.p - start)};
            // "0x" or "0b" with no digits after it.
            if (t.text.len == 2 && t.text.ptr[0] == '0' && strchr("xXbB", t.text.ptr[1])) {
                diag_error_purr(t.at, "'" STR_FMT "' needs digits after it", STR_ARG(t.text));
                diag_note("like 0x1F or 0b1010");
                ok = false;
                continue;
            }
            if (lx.p < lx.end && is_ident_char(*lx.p)) {
                diag_error_purr(t.at, "invalid number '%.*s'", (int)(lx.p - start) + 1, start);
                if (start[0] == '0' && lx.p - start >= 2 && (start[1] == 'b' || start[1] == 'B'))
                    diag_note("a binary integer can only have 0, 1, '_' between digits and an L suffix");
                else if (start[0] == '0' && lx.p - start >= 2 && (start[1] == 'x' || start[1] == 'X'))
                    diag_note("a hexadecimal integer can only have 0-9, A-F, '_' between digits and an L suffix");
                else
                    diag_note("put '_' only between digits, and use one suffix: L, f, d or deg");
                ok = false;
                lx.p++;
                continue;
            }
            push_token(&toks, t, temporary);
            continue;
        }

        // "text": UTF-8 on one line, with the escapes \" \\ \n \r and \t.
        if (c == '"') {
            lx.p++;
            if (lex_text(&lx, false, t.at) != '"') {
                ok = false;
                continue;
            }
            t.kind = T_STRING;
            t.text = (str){start + 1, (int)(lx.p - start) - 2};
            push_token(&toks, t, temporary);
            continue;
        }

        // 'a': one character.
        if (c == '\'') {
            if (!lex_char(&lx, t.at)) {
                ok = false;
                continue;
            }
            t.kind = T_CHAR;
            t.text = (str){start, (int)(lx.p - start)};
            push_token(&toks, t, temporary);
            continue;
        }

        // $"text with {values}": the text up to the first value, whose tokens follow.
        if (c == '$' && n == '"') {
            lx.p += 2;
            const char ended = lex_text(&lx, true, t.at);
            if (!ended) {
                ok = false;
                continue;
            }
            t.kind = T_INTERP;
            t.text = (str){start, (int)(lx.p - start)};
            push_token(&toks, t, temporary);
            if (ended == '{') {
                const text_value v = {0, 0};
                vec_push(values, v);
            }
            continue;
        }

        // In a value in text: `}` ends it, and `:` starts its format.
        if (values.count > 0) {
            text_value *v = &values.items[values.count - 1];
            if (c == '}' && v->braces == 0) {
                lx.p++;
                const char ended = lex_text(&lx, true, t.at);
                if (!ended) {
                    ok = false;
                    values.count--;
                    continue;
                }
                t.kind = T_INTERP_PART;
                t.text = (str){start, (int)(lx.p - start)};
                push_token(&toks, t, temporary);
                if (ended == '"') values.count--;
                continue;
            }
            if (c == ':' && v->braces == 0 && v->parens == 0) {
                while (lx.p < lx.end && *lx.p != '}' && *lx.p != '"' && !is_line_end(lx.p, lx.end)) lx.p++;
                t.kind = T_INTERP_FORMAT;
                t.text = (str){start, (int)(lx.p - start)};
                push_token(&toks, t, temporary);
                continue;
            }
            if (c == '{') v->braces++;
            if (c == '}') v->braces--;
            if (c == '(' || c == '[') v->parens++;
            if (c == ')' || c == ']') v->parens--;
        }

        int len = 1;
        switch (c) {
        case '{': t.kind = T_LBRACE; break;
        case '}': t.kind = T_RBRACE; break;
        case '(': t.kind = T_LPAREN; break;
        case ')': t.kind = T_RPAREN; break;
        case '[': t.kind = T_LBRACKET; break;
        case ']': t.kind = T_RBRACKET; break;
        case ';': t.kind = T_SEMI; break;
        case ',': t.kind = T_COMMA; break;
        case '.': t.kind = T_DOT; break;
        case '?': t.kind = n == '?' ? (len = 2, T_COALESCE) : T_QUESTION; break;
        case ':': t.kind = T_COLON; break;
        case '=': t.kind = n == '=' ? (len = 2, T_EQ) : n == '>' ? (len = 2, T_ARROW) : T_ASSIGN; break;
        case '!': t.kind = n == '=' ? (len = 2, T_NE) : T_NOT; break;
        case '<':
        case '>': {
            bool less = c == '<';
            char nn = lx.p + 2 < lx.end ? lx.p[2] : '\0';
            if (n == c && nn == '=') {
                t.kind = less ? T_SHL_ASSIGN : T_SHR_ASSIGN;
                len = 3;
            } else if (n == c) {
                t.kind = less ? T_SHL : T_SHR;
                len = 2;
            } else if (n == '=') {
                t.kind = less ? T_LE : T_GE;
                len = 2;
            } else {
                t.kind = less ? T_LT : T_GT;
            }
            break;
        }
        case '+': t.kind = n == '=' ? (len = 2, T_PLUS_ASSIGN) : n == '+' ? (len = 2, T_PLUS_PLUS) : T_PLUS; break;
        case '-': t.kind = n == '=' ? (len = 2, T_MINUS_ASSIGN) : n == '-' ? (len = 2, T_MINUS_MINUS) : T_MINUS; break;
        case '*': t.kind = n == '=' ? (len = 2, T_STAR_ASSIGN) : T_STAR; break;
        case '/': t.kind = n == '=' ? (len = 2, T_SLASH_ASSIGN) : T_SLASH; break;
        case '%': t.kind = n == '=' ? (len = 2, T_PERCENT_ASSIGN) : T_PERCENT; break;
        case '^': t.kind = n == '=' ? (len = 2, T_CARET_ASSIGN) : T_CARET; break;
        case '~': t.kind = T_TILDE; break;
        case '&': t.kind = n == '&' ? (len = 2, T_AND) : n == '=' ? (len = 2, T_AMP_ASSIGN) : T_AMP; break;
        case '|': t.kind = n == '|' ? (len = 2, T_OR) : n == '=' ? (len = 2, T_PIPE_ASSIGN) : T_PIPE; break;
        default:
            if ((unsigned char)c >= 0x80) {
                diag_error_purr(t.at, "only comments, text and chars can have non-ASCII characters: use letters, digits and "
                           "'_' in names");
                // Skip the rest of the UTF-8 sequence so one character is one error.
                lx.p++;
                while (lx.p < lx.end && ((unsigned char)*lx.p & 0xC0) == 0x80) lx.p++;
            } else {
                diag_error_purr(t.at, "unexpected character '%c'", c);
                lx.p++;
            }
            ok = false;
            continue;
        }
        lx.p += len;
        t.text = (str){start, len};
        push_token(&toks, t, temporary);
    }

    if (ok || tolerant) return toks.items;
    if (temporary) free(toks.items);
    return NULL;
}

token *lex_temporary(const source *src)
{
    return lex_impl(src, false, NULL, true);
}

token *lex(const source *src)
{
    return lex_impl(src, false, NULL, false);
}

token *lex_all(const source *src)
{
    return lex_impl(src, true, NULL, false);
}

token *lex_all_spans(const source *src, lex_spans *spans)
{
    return lex_impl(src, true, spans, false);
}

tok_kind compound_op(const tok_kind assign)
{
    switch (assign) {
    case T_PLUS_ASSIGN:
    case T_PLUS_PLUS: return T_PLUS;
    case T_MINUS_ASSIGN:
    case T_MINUS_MINUS: return T_MINUS;
    case T_STAR_ASSIGN: return T_STAR;
    case T_SLASH_ASSIGN: return T_SLASH;
    case T_PERCENT_ASSIGN: return T_PERCENT;
    case T_SHL_ASSIGN: return T_SHL;
    case T_SHR_ASSIGN: return T_SHR;
    case T_AMP_ASSIGN: return T_AMP;
    case T_PIPE_ASSIGN: return T_PIPE;
    case T_CARET_ASSIGN: return T_CARET;
    default: return assign;
    }
}

const char *tok_kind_name(const tok_kind kind)
{
    switch (kind) {
    case T_EOF: return "end of file";
    case T_IDENT: return "identifier";
    case T_INT: return "integer";
    case T_FLOAT: return "number";
    case T_STRING: return "text";
    case T_CHAR: return "character";
    case T_COMPONENT: return "'component'";
    case T_SINGLETON: return "'singleton'";
    case T_SYSTEM: return "'system'";
    case T_MUT: return "'mut'";
    case T_VAR: return "'var'";
    case T_WITH: return "'with'";
    case T_WITHOUT: return "'without'";
    case T_IF: return "'if'";
    case T_ELSE: return "'else'";
    case T_RETURN: return "'return'";
    case T_TRUE: return "'true'";
    case T_FALSE: return "'false'";
    case T_SWITCH: return "'switch'";
    case T_CASE: return "'case'";
    case T_DEFAULT: return "'default'";
    case T_BREAK: return "'break'";
    case T_WHILE: return "'while'";
    case T_FOR: return "'for'";
    case T_FOREACH: return "'foreach'";
    case T_PARALLEL: return "'parallel'";
    case T_INDEXED: return "'indexed'";
    case T_CONTINUE: return "'continue'";
    case T_THIS: return "'this'";
    case T_FAIL: return "'fail'";
    case T_TRY: return "'try'";
    case T_AWAIT: return "'await'";
    case T_IS: return "'is'";
    case T_NULL: return "'null'";
    case T_COALESCE: return "'?\?'";
    case T_PLUS_PLUS: return "'++'";
    case T_INTERP: return "text";
    case T_INTERP_PART: return "'}' after a value in text";
    case T_INTERP_FORMAT: return "a format";
    case T_MINUS_MINUS: return "'--'";
    case T_LBRACE: return "'{'";
    case T_RBRACE: return "'}'";
    case T_LPAREN: return "'('";
    case T_RPAREN: return "')'";
    case T_LBRACKET: return "'['";
    case T_RBRACKET: return "']'";
    case T_SEMI: return "';'";
    case T_COMMA: return "','";
    case T_DOT: return "'.'";
    case T_QUESTION: return "'?'";
    case T_COLON: return "':'";
    case T_ASSIGN: return "'='";
    case T_ARROW: return "'=>'";
    case T_PLUS_ASSIGN: return "'+='";
    case T_MINUS_ASSIGN: return "'-='";
    case T_STAR_ASSIGN: return "'*='";
    case T_SLASH_ASSIGN: return "'/='";
    case T_PERCENT_ASSIGN: return "'%='";
    case T_SHL_ASSIGN: return "'<<='";
    case T_SHR_ASSIGN: return "'>>='";
    case T_AMP_ASSIGN: return "'&='";
    case T_PIPE_ASSIGN: return "'|='";
    case T_CARET_ASSIGN: return "'^='";
    case T_EQ: return "'=='";
    case T_NE: return "'!='";
    case T_LT: return "'<'";
    case T_LE: return "'<='";
    case T_GT: return "'>'";
    case T_GE: return "'>='";
    case T_PLUS: return "'+'";
    case T_MINUS: return "'-'";
    case T_STAR: return "'*'";
    case T_SLASH: return "'/'";
    case T_PERCENT: return "'%'";
    case T_SHL: return "'<<'";
    case T_SHR: return "'>>'";
    case T_AMP: return "'&'";
    case T_PIPE: return "'|'";
    case T_CARET: return "'^'";
    case T_TILDE: return "'~'";
    case T_NOT: return "'!'";
    case T_AND: return "'&&'";
    case T_OR: return "'||'";
    }
    return "token";
}
