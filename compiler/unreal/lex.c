// C++ as tokens. What the preprocessor is told is left out, and with it what only an editor's build has (#if
// WITH_EDITOR...): macros aren't expanded, so one simulated code uses is an unknown name there.

#include "cpp.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool starts(const char *p, const char *end, const char *word)
{
    const size_t n = strlen(word);
    return (size_t)(end - p) >= n && memcmp(p, word, n) == 0;
}

static bool word_char(const char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

// ---------------------------------------------------------------------------
// #if: what it leaves out. A name's value is known where this file defines it, or where the match's code has one answer for
// it. Any other keeps both sides, as plain C++ has either, and its tokens say so (tok.under): simulated code can't have them

typedef enum truth { NO, YES, UNSURE } truth;

typedef struct number {
    truth known; // YES or UNSURE
    long long is;
    cond_why why;
} number;

typedef struct macro {
    str name;
    number is;
    bool gone; // #undef
} macro;

typedef struct branch {
    truth on;     // Whether the lines here are the C++'s
    bool taken;   // One before it is, or this one, for sure
    bool unsure;  // One before it may be
    cond_why why;
    const if_line *under, *outer;
} branch;

typedef VEC(macro) macros;
typedef VEC(branch) branches;

// The editor plays the match the game does, so what only it has is no part of simulated code
static const struct {
    const char *name;
    int is;
} everywhere[] = {
    {"WITH_EDITOR", 0}, {"WITH_EDITORONLY_DATA", 0}, {"UE_EDITOR", 0}, {"IS_PROGRAM", 0}, {"WITH_ENGINE", 1}, {"WITH_COREUOBJECT", 1}, {"ENGINE_MAJOR_VERSION", 5},
    {"__cplusplus", 202002},
};

// What one machine of a match may have otherwise than another
static const char *const builds[] = {"UE_BUILD_SHIPPING", "UE_BUILD_TEST", "UE_BUILD_DEVELOPMENT", "UE_BUILD_DEBUG", "DO_CHECK", "DO_GUARD_SLOW", "DO_ENSURE", "NO_LOGGING", "USE_LOGGING_IN_SHIPPING",
    "USE_CHECKS_IN_SHIPPING", "ENABLE_DRAW_DEBUG", "WITH_DEV_AUTOMATION_TESTS", "WITH_AUTOMATION_TESTS", "STATS", "NDEBUG", "_DEBUG"};
static const char *const machines[] = {"UE_SERVER", "UE_GAME", "UE_CLIENT", "WITH_SERVER_CODE", "IS_CLIENT_TARGET", "_WIN32", "_WIN64", "_MSC_VER", "__clang__", "__GNUC__", "__APPLE__", "__linux__", "__ANDROID__"};

static bool one_of(const str name, const char *const *all, const size_t count)
{
    for (size_t i = 0; i < count; i++)
        if (str_eq_c(name, all[i])) return true;
    return false;
}

static const macro *defined(const macros *all, const str name)
{
    for (int i = all->count; i-- > 0;)
        if (str_eq(all->items[i].name, name)) return &all->items[i];
    return NULL;
}

static cond_why why_unknown(const str name)
{
    if (one_of(name, builds, sizeof builds / sizeof *builds)) return COND_BUILD;
    return str_starts_with_c(name, "PLATFORM_") || one_of(name, machines, sizeof machines / sizeof *machines) ? COND_MACHINE : COND_UNKNOWN;
}

static number value_named(const macros *all, const str name, const bool whether)
{
    const macro *const m = defined(all, name);
    if (m && m->gone) return (number){YES, 0, 0};
    if (m) return whether ? (number){YES, 1, 0} : m->is;
    if (str_eq_c(name, "true")) return (number){YES, 1, 0};
    if (str_eq_c(name, "false")) return (number){YES, 0, 0};
    for (size_t i = 0; i < sizeof everywhere / sizeof *everywhere; i++)
        if (str_eq_c(name, everywhere[i].name)) return (number){YES, whether ? 1 : everywhere[i].is, 0};
    return (number){UNSURE, 0, why_unknown(name)};
}

static void past_space(const char **p, const char *end)
{
    while (*p < end && isspace((unsigned char)**p)) (*p)++;
}

static str word_at(const char **p, const char *end)
{
    past_space(p, end);
    const char *const from = *p;
    while (*p < end && word_char(**p)) (*p)++;
    return (str){from, (int)(*p - from)};
}

static number condition_of(const char **p, const char *end, const macros *all, int least);

static number one_value(const char **p, const char *end, const macros *all)
{
    past_space(p, end);
    if (*p >= end) return (number){UNSURE, 0, COND_UNKNOWN};
    if (**p == '!' || **p == '-' || **p == '+' || **p == '~') {
        const char sign = *(*p)++;
        number v = one_value(p, end, all);
        v.is = sign == '!' ? !v.is : sign == '-' ? -v.is : sign == '~' ? ~v.is : v.is;
        return v;
    }
    if (**p == '(') {
        (*p)++;
        const number v = condition_of(p, end, all, 1);
        past_space(p, end);
        if (*p < end && **p == ')') (*p)++;
        return v;
    }
    if (isdigit((unsigned char)**p)) {
        char *past;
        const long long is = strtoll(*p, &past, 0);
        *p = past;
        while (*p < end && (word_char(**p) || **p == '\'')) (*p)++; // Its L
        return (number){YES, is, 0};
    }
    const str name = word_at(p, end);
    if (!name.len) {
        *p = end;
        return (number){UNSURE, 0, COND_UNKNOWN};
    }
    if (str_eq_c(name, "defined")) {
        past_space(p, end);
        const bool in = *p < end && **p == '(';
        if (in) (*p)++;
        const number is = value_named(all, word_at(p, end), true);
        past_space(p, end);
        if (in && *p < end && **p == ')') (*p)++;
        return is;
    }
    past_space(p, end);
    if (*p < end && **p == '(') { // UE_VERSION_OLDER_THAN(5, 4, 0)
        for (int depth = 0; *p < end; (*p)++) {
            depth += (**p == '(') - (**p == ')');
            if (!depth) {
                (*p)++;
                break;
            }
        }
        return (number){UNSURE, 0, COND_UNKNOWN};
    }
    return value_named(all, name, false);
}

static number condition_of(const char **p, const char *end, const macros *all, const int least)
{
    static const struct {
        const char *sign;
        int binds;
    } signs[] = {{"||", 1}, {"&&", 2}, {"==", 6}, {"!=", 6}, {"<=", 7}, {">=", 7}, {"<<", 8}, {">>", 8}, {"<", 7}, {">", 7}, {"|", 3}, {"^", 4}, {"&", 5}, {"+", 9}, {"-", 9}, {"*", 10}, {"/", 10}, {"%", 10}};
    number a = one_value(p, end, all);
    for (;;) {
        past_space(p, end);
        size_t i = 0;
        while (i < sizeof signs / sizeof *signs && !starts(*p, end, signs[i].sign)) i++;
        if (i == sizeof signs / sizeof *signs || signs[i].binds < least) return a;
        const char *const s = signs[i].sign;
        *p += strlen(s);
        const number b = condition_of(p, end, all, signs[i].binds + 1);
        const bool and = strcmp(s, "&&") == 0;
        if (and || strcmp(s, "||") == 0) { // One side may say it alone
            if (a.known == YES && b.known == YES) a.is = and ? a.is && b.is : a.is || b.is;
            else if ((a.known == YES && !a.is == and) || (b.known == YES && !b.is == and)) a = (number){YES, !and, 0};
            else if (a.known == YES) a = b;
            continue;
        }
        if (a.known != YES || b.known != YES || ((*s == '/' || *s == '%') && !b.is)) {
            a = (number){UNSURE, 0, a.known != YES ? a.why : b.why};
            continue;
        }
        const long long x = a.is, y = b.is;
        a.is = !strcmp(s, "==") ? x == y : !strcmp(s, "!=") ? x != y : !strcmp(s, "<=") ? x <= y : !strcmp(s, ">=") ? x >= y : !strcmp(s, "<") ? x < y : !strcmp(s, ">") ? x > y
            : !strcmp(s, "<<") ? (long long)((unsigned long long)x << (y & 63)) : !strcmp(s, ">>") ? x >> (y & 63) : *s == '|' ? x | y : *s == '^' ? x ^ y : *s == '&' ? x & y
            : *s == '+' ? x + y : *s == '-' ? x - y : *s == '*' ? x * y : *s == '/' ? x / y : x % y;
    }
}

static truth on_now(const branches *in)
{
    truth on = YES;
    for (int i = 0; i < in->count && on != NO; i++)
        if (in->items[i].on != YES) on = in->items[i].on;
    return on;
}

// `line` with the lines it goes on in as one, and no comment
static char *directive_text(const char *p, const char *end)
{
    sb out = {0};
    sb_put(&out, "");
    while (p < end && *p != '\n') {
        if (*p == '\\' && p + 1 < end && (p[1] == '\n' || p[1] == '\r')) {
            while (*p != '\n') p++;
            p++;
            continue;
        }
        if (starts(p, end, "//")) break;
        if (starts(p, end, "/*")) {
            while (p < end && !starts(p, end, "*/")) p++;
            p = p < end ? p + 2 : end;
            continue;
        }
        if (*p != '\r') sb_putn(&out, p, 1);
        p++;
    }
    return out.data;
}

// The directive at `from` (after its '#'). `next`: the lines after it
static void directive(branches *in, macros *all, const char *from, const char *next, const char *file_end, const loc at)
{
    const char *line = directive_text(from, file_end), *p = line;
    const char *const end = line + strlen(line);
    const str word = word_at(&p, end);
    past_space(&p, end);
    if (str_eq_c(word, "define") || str_eq_c(word, "undef")) {
        const truth on = on_now(in);
        const str name = word_at(&p, end);
        if (on == NO || !name.len) return;
        macro m = {.name = name, .gone = word.ptr[0] == 'u'};
        const char *value = p;
        past_space(&value, end);
        m.is = p < end && *p == '(' ? (number){UNSURE, 0, COND_UNKNOWN} : condition_of(&value, end, all, 1);
        past_space(&value, end);
        if (value < end) m.is = (number){UNSURE, 0, COND_UNKNOWN}; // It's no number
        if (on == UNSURE) {
            m.is = (number){UNSURE, 0, in->items[in->count - 1].under ? in->items[in->count - 1].under->why : COND_UNKNOWN};
            m.gone = false;
        }
        vec_push(*all, m);
        return;
    }
    if (str_eq_c(word, "endif")) {
        if (in->count) in->count--;
        return;
    }
    const bool opens = str_eq_c(word, "if") || str_eq_c(word, "ifdef") || str_eq_c(word, "ifndef");
    const bool other = str_eq_c(word, "else");
    if (!opens && !other && !str_starts_with_c(word, "elif")) return;
    if (opens) vec_push(*in, ((branch){.outer = in->count ? in->items[in->count - 1].under : NULL}));
    if (!in->count) return;
    branch *const b = &in->items[in->count - 1];
    const bool named = word.len > 4 || str_eq_c(word, "ifdef"); // #ifdef, #ifndef, #elifdef
    number is = {YES, 1, 0};
    if (named && !other) {
        const char *q = p;
        const str name = word_at(&q, end);
        is = value_named(all, name, true);
        if (str_eq_c(word, "ifndef") || str_eq_c(word, "elifndef")) is.is = !is.is;
        if (str_eq_c(word, "ifndef") && is.known == UNSURE) { // #ifndef HERO_H, #define HERO_H: its own, whose first time this is
            while (next < file_end && isspace((unsigned char)*next)) next++;
            if (next < file_end && *next == '#') {
                const char *own = directive_text(next + 1, file_end);
                const char *const own_end = own + strlen(own);
                if (str_eq_c(word_at(&own, own_end), "define") && str_eq(word_at(&own, own_end), name)) is = (number){YES, 1, 0};
            }
        }
    } else if (!other) is = condition_of(&p, end, all, 1);
    b->under = b->outer;
    if (b->taken || (is.known == YES && !is.is)) {
        b->on = NO;
        return;
    }
    b->taken = is.known == YES;
    if (b->unsure || is.known == UNSURE) {
        if_line *c = NEW(if_line);
        *c = (if_line){.said = str_from(line), .at = at, .why = is.known == UNSURE ? is.why : b->why};
        b->under = c;
        b->on = UNSURE;
        b->why = c->why;
    } else b->on = YES;
    b->unsure |= is.known == UNSURE;
}

tok *cpp_lex(source *src)
{
    VEC(tok) out = {0};
    const char *p = src->text, *end = src->text + src->len, *line_start = p;
    int line = 1;
    bool fresh = true; // Nothing but space on this line yet
    truth on = YES; // What the #ifs around this line say of it
    const if_line *under = NULL;
    branches in = {0};
    macros defines = {0};
    if (starts(p, end, "\xEF\xBB\xBF")) p += 3;
    while (p < end) {
        if (*p == '\n') {
            p++;
            line++;
            line_start = p;
            fresh = true;
            continue;
        }
        if (isspace((unsigned char)*p)) {
            p++;
            continue;
        }
        const loc at = {line, (int)(p - line_start) + 1, src->file};
        if (*p == '#' && fresh) {
            const char *const from = p + 1;
            while (p < end && *p != '\n') {
                if (*p == '\\' && p + 1 < end && (p[1] == '\n' || p[1] == '\r')) {
                    while (*p != '\n') p++;
                    line++;
                    line_start = p + 1;
                }
                p++;
            }
            directive(&in, &defines, from, p, end, at);
            on = on_now(&in);
            under = in.count ? in.items[in.count - 1].under : NULL;
            continue;
        }
        fresh = false;
        if (starts(p, end, "//")) {
            while (p < end && *p != '\n') p++;
            continue;
        }
        if (starts(p, end, "/*")) {
            p += 2;
            while (p < end && !starts(p, end, "*/")) {
                if (*p == '\n') {
                    line++;
                    line_start = p + 1;
                }
                p++;
            }
            p = p < end ? p + 2 : end;
            continue;
        }
        if (on == NO) {
            while (p < end && *p != '\n') p++;
            continue;
        }
        const char *from = p;
        tok t = {.kind = T_PUNCT, .s = {p, 1}, .at = at, .under = under};
        if (isalpha((unsigned char)*p) || *p == '_') {
            while (p < end && word_char(*p)) p++;
            t.kind = T_NAME;
            static const char *const signs[][2] = {{"and", "&&"}, {"or", "||"}, {"not", "!"}, {"not_eq", "!="}, {"bitand", "&"}, {"bitor", "|"}, {"xor", "^"}, {"compl", "~"},
                {"and_eq", "&="}, {"or_eq", "|="}, {"xor_eq", "^="}};
            for (size_t i = 0; i < sizeof signs / sizeof *signs; i++) { // C++'s other words for its operators
                if (!str_eq_c((str){from, (int)(p - from)}, signs[i][0])) continue;
                t.kind = T_PUNCT;
                t.s = str_from(signs[i][1]);
            }
            if (t.kind == T_PUNCT) {
                vec_push(out, t);
                continue;
            }
        } else if (isdigit((unsigned char)*p) || (*p == '.' && p + 1 < end && isdigit((unsigned char)p[1]))) {
            const bool hex = starts(p, end, "0x") || starts(p, end, "0X");
            while (p < end && (word_char(*p) || *p == '.' || *p == '\'' || (!hex && (*p == '+' || *p == '-') && (p[-1] == 'e' || p[-1] == 'E')))) p++;
            t.kind = T_NUMBER;
        } else if (*p == '"' || *p == '\'') {
            const char quote = *p++;
            while (p < end && *p != quote && *p != '\n') p += *p == '\\' && p + 1 < end ? 2 : 1;
            t.kind = quote == '"' ? T_STRING : T_CHAR;
            t.s = (str){from + 1, (int)(p - from) - 1};
            if (p < end && *p == quote) p++;
            vec_push(out, t);
            continue;
        } else {
            static const char *const signs[] = {"<<=", ">>=", "...", "->", "::", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=", "|=",
                "^=", "==", "!=", "<=", ">=", "&&", "||", "<<"}; // Not >>, which closes two lists of types
            int n = 1;
            for (size_t i = 0; i < sizeof signs / sizeof *signs; i++) {
                if (starts(p, end, signs[i])) {
                    n = (int)strlen(signs[i]);
                    break;
                }
            }
            p += n;
        }
        t.s = (str){from, (int)(p - from)};
        vec_push(out, t);
    }
    const tok last = {.kind = T_EOF, .s = {end, 0}, .at = {line, (int)(end - line_start) + 1, src->file}};
    vec_push(out, last);
    // A UFUNCTION(BlueprintNativeEvent) M has its C++ body, and a C++ class's override, in M_Implementation: read as M,
    // so what a Blueprint, C++ and Super:: call is one virtual method
    static const char suffix[] = "_Implementation";
    const int n = (int)sizeof suffix - 1;
    for (int i = 0; i + 1 < out.count; i++) {
        str *s = &out.items[i].s;
        if (out.items[i].kind == T_NAME && s->len > n && memcmp(s->ptr + s->len - n, suffix, (size_t)n) == 0 && tok_is(&out.items[i + 1], "("))
            s->len -= n;
    }
    return out.items;
}
