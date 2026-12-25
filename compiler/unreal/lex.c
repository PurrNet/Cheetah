// C++ as tokens. What the preprocessor is told is left out, and with it what only an editor's build has (#if
// WITH_EDITOR...): macros aren't expanded, so one simulated code uses is an unknown name there.

#include "cpp.h"

#include <ctype.h>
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

typedef struct skips {
    int depth;   // #ifs open
    int off;     // The depth of the one whose lines are left out, 0 for none
} skips;

// The directive at `p` (after its '#'): whether the lines after it are left out
static void directive(skips *s, const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t')) p++;
    if (starts(p, end, "if")) {
        s->depth++;
        const char *line = p;
        while (p < end && *p != '\n') p++;
        const char *c = line + 2;
        while (c < p && (*c == ' ' || *c == '\t')) c++;
        if (!s->off && (starts(c, p, "WITH_EDITOR") || (starts(c, p, "0") && !word_char(c[1])))) s->off = s->depth;
    } else if (starts(p, end, "el")) {
        if (s->off == s->depth) s->off = 0;
    } else if (starts(p, end, "endif")) {
        if (s->off == s->depth) s->off = 0;
        if (s->depth) s->depth--;
    }
}

tok *cpp_lex(source *src)
{
    VEC(tok) out = {0};
    const char *p = src->text, *end = src->text + src->len, *line_start = p;
    int line = 1;
    bool fresh = true; // Nothing but space on this line yet
    skips s = {0};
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
            directive(&s, p + 1, end);
            while (p < end && *p != '\n') {
                if (*p == '\\' && p + 1 < end && (p[1] == '\n' || p[1] == '\r')) {
                    while (*p != '\n') p++;
                    line++;
                    line_start = p + 1;
                }
                p++;
            }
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
        if (s.off) {
            while (p < end && *p != '\n') p++;
            continue;
        }
        const char *from = p;
        tok t = {.kind = T_PUNCT, .s = {p, 1}, .at = at};
        if (isalpha((unsigned char)*p) || *p == '_') {
            while (p < end && word_char(*p)) p++;
            t.kind = T_NAME;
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
