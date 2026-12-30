#ifndef _WIN32
#define _DEFAULT_SOURCE // stat under strict C
#endif

#include "packages.h"

#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bake.h"
#include "common.h"
#include "folders.h"
#include "version.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

static char *dup_n(const char *s, const size_t n)
{
    char *out = malloc(n + 1);
    if (!out) abort();
    memcpy(out, s, n);
    out[n] = '\0';
    return out;
}

static char *dup(const char *s)
{
    return dup_n(s, strlen(s));
}

static char *format(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(NULL, 0, fmt, args);
    va_end(args);
    char *out = malloc((size_t)(n > 0 ? n : 0) + 1);
    if (!out) abort();
    va_start(args, fmt);
    vsnprintf(out, (size_t)(n > 0 ? n : 0) + 1, fmt, args);
    va_end(args);
    return out;
}

static char *read_text(const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)(size > 0 ? size : 0) + 1);
    if (!text) abort();
    const size_t n = fread(text, 1, (size_t)(size > 0 ? size : 0), f);
    fclose(f);
    text[n] = '\0';
    return text;
}

// ---------------------------------------------------------------------------
// Paths, with forward slashes

static bool is_separator(const char c)
{
    return c == '/' || c == '\\';
}

static bool is_absolute(const char *path)
{
    return is_separator(path[0]) || (isalpha((unsigned char)path[0]) && path[1] == ':');
}

// `path` with forward slashes and its "." and ".." parts worked out, ending
// in '/'. malloc'd.
static char *normalize_folder(const char *path)
{
    const size_t n = strlen(path);
    char *out = malloc(n * 2 + 4); // Each part gains a '/', and a last ".." is "../"
    if (!out) abort();
    size_t len = 0;
    size_t root = 0; // What ".." can't go above: "/" or "D:/"
    const char *p = path;
    if (isalpha((unsigned char)p[0]) && p[1] == ':') {
        out[len++] = p[0];
        out[len++] = ':';
        p += 2;
    }
    if (is_separator(*p)) {
        out[len++] = '/';
        p++;
    }
    root = len;
    while (*p) {
        const char *end = p;
        while (*end && !is_separator(*end)) end++;
        const size_t part = (size_t)(end - p);
        if (part == 2 && p[0] == '.' && p[1] == '.') {
            // Back over the last part, unless there's none left to go back over
            size_t back = len;
            if (back > root) back--; // Its '/'
            while (back > root && out[back - 1] != '/') back--;
            const bool up = len > root && !(len - back == 3 && memcmp(out + back, "../", 3) == 0);
            if (up) {
                len = back;
            } else if (root == 0) { // A relative path keeps going up
                memcpy(out + len, "../", 3);
                len += 3;
            }
        } else if (part > 0 && !(part == 1 && p[0] == '.')) {
            memcpy(out + len, p, part);
            len += part;
            out[len++] = '/';
        }
        p = *end ? end + 1 : end;
    }
    if (len == 0) { // "." itself
        out[len++] = '.';
        out[len++] = '/';
    }
    out[len] = '\0';
    return out;
}

static bool same_path(const char *a, const char *b)
{
    for (;; a++, b++) {
        char x = *a == '\\' ? '/' : *a;
        char y = *b == '\\' ? '/' : *b;
#ifdef _WIN32
        x = (char)tolower((unsigned char)x); // Windows paths ignore case
        y = (char)tolower((unsigned char)y);
#endif
        if (x != y) return false;
        if (x == '\0') return true;
    }
}

static bool folder_exists(const char *folder)
{
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesA(folder);
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat info;
    return stat(folder, &info) == 0 && S_ISDIR(info.st_mode);
#endif
}

char *packages_relative(const char *from, const char *path)
{
    char *a = normalize_folder(from);
    char *b = normalize_folder(path);
    // The parts they share, whole ones only.
    size_t common = 0;
    for (size_t i = 0; a[i] && b[i]; i++) {
        char x = a[i];
        char y = b[i];
#ifdef _WIN32
        x = (char)tolower((unsigned char)x);
        y = (char)tolower((unsigned char)y);
#endif
        if (x != y) break;
        if (x == '/') common = i + 1;
    }
    if (common == 0) { // Another drive, or nothing in common
        free(a);
        size_t n = strlen(b);
        if (n > 1) b[n - 1] = '\0'; // Without its last '/'
        return b;
    }
    size_t ups = 0;
    for (const char *p = a + common; *p; p++) ups += *p == '/';
    const char *rest = b + common;
    char *out = malloc(ups * 3 + strlen(rest) + 3);
    if (!out) abort();
    size_t len = 0;
    if (ups == 0) {
        out[len++] = '.';
        out[len++] = '/';
    }
    for (size_t i = 0; i < ups; i++) {
        memcpy(out + len, "../", 3);
        len += 3;
    }
    memcpy(out + len, rest, strlen(rest) + 1);
    len += strlen(rest);
    if (len > 2 && out[len - 1] == '/') out[--len] = '\0'; // "../shared", not "../shared/"
    if (len == 2) out[1] = '\0';                              // ".", not "./"
    free(a);
    free(b);
    return out;
}

// ---------------------------------------------------------------------------
// Sources

bool packages_is_local(const char *source)
{
    return source[0] == '.' || is_absolute(source);
}

// A part of a git source: a host, owner, repository or folder name.
static bool valid_part(const char *p, const size_t n)
{
    if (n == 0 || (n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return false;
    for (size_t i = 0; i < n; i++) {
        const char c = p[i];
        if (!isalnum((unsigned char)c) && c != '.' && c != '_' && c != '-') return false;
    }
    return true;
}

// Whether `text` (`n` long) is parts with one '/' between them, at least
// `min` of them.
static bool valid_parts(const char *text, const size_t n, const int min)
{
    int parts = 0;
    size_t start = 0;
    for (size_t i = 0; i <= n; i++) {
        if (i < n && text[i] != '/') continue;
        if (!valid_part(text + start, i - start)) return false;
        parts++;
        start = i + 1;
    }
    return parts >= min;
}

// github.com/owner/repo, maybe with //sub/folder: a host (with a '.'), then
// at least an owner and a repository.
static bool valid_git_source(const char *source)
{
    const char *sub = strstr(source, "//");
    const size_t repo = sub ? (size_t)(sub - source) : strlen(source);
    const char *slash = memchr(source, '/', repo);
    if (!slash || !memchr(source, '.', (size_t)(slash - source))) return false;
    if (!valid_parts(source, repo, 3)) return false;
    return !sub || valid_parts(sub + 2, strlen(sub + 2), 1);
}

char *packages_repo(const char *source)
{
    const char *sub = strstr(source, "//");
    return sub ? dup_n(source, (size_t)(sub - source)) : dup(source);
}

static bool starts_with(const char *s, const char *prefix)
{
    return strncmp(s, prefix, strlen(prefix)) == 0;
}

bool packages_is_builtin(const char *source)
{
    if (source[0] < 'a' || source[0] > 'z') return false;
    for (const char *c = source; *c; c++) {
        if (!(*c >= 'a' && *c <= 'z') && !(*c >= '0' && *c <= '9')) return false;
    }
    // The words that start purr.packages's other lines are no package's name
    return strcmp(source, "package") != 0 && strcmp(source, "purr") != 0;
}

bool packages_parse_source(const char *text, char **source, char **ref)
{
    *source = NULL;
    *ref = NULL;
    while (isspace((unsigned char)*text)) text++;
    size_t n = strlen(text);
    while (n > 0 && isspace((unsigned char)text[n - 1])) n--;
    if (n == 0) return false;
    char *s = dup_n(text, n);
    if (packages_is_local(s)) {
        for (char *c = s; *c; c++) {
            if (*c == '\\') *c = '/';
        }
        *source = s;
        return true;
    }
    // The name of one that comes with purr, alone: nothing of a path or a URL
    // (git@github.com:owner/repo starts like a name too).
    if (!strpbrk(s, "/\\:")) {
        char *at = strchr(s, '@');
        if (at) *at = '\0';
        if (packages_is_builtin(s) && (!at || at[1])) {
            if (at) *ref = dup(at + 1);
            *source = s;
            return true;
        }
        if (at) *at = '@';
    }

    // https://, ssh://git@ and git@host:owner/repo (scp's way of writing it)
    const char *p = s;
    static const char *const schemes[] = {"https://", "http://", "git://", "ssh://"};
    for (size_t i = 0; i < sizeof schemes / sizeof schemes[0]; i++) {
        if (starts_with(p, schemes[i])) p += strlen(schemes[i]);
    }
    const bool scp = starts_with(p, "git@");
    if (scp) p += 4;
    char *rest = dup(p);
    free(s);
    if (scp) {
        char *colon = strchr(rest, ':');
        if (colon && (!strchr(rest, '/') || colon < strchr(rest, '/'))) *colon = '/';
    }
    // @ref, after the host
    char *slash = strchr(rest, '/');
    char *at = slash ? strrchr(slash, '@') : NULL;
    if (at) {
        *at = '\0';
        if (!at[1]) {
            free(rest);
            return false;
        }
        *ref = dup(at + 1);
    }
    // The repository without .git or a '/' at the end, and its folder
    char *sub = strstr(rest, "//");
    char *sub_text = NULL;
    if (sub) {
        sub_text = dup(sub + 2);
        *sub = '\0';
        size_t m = strlen(sub_text);
        while (m > 0 && sub_text[m - 1] == '/') sub_text[--m] = '\0';
        if (m == 0) { // "//" and no folder after it
            free(sub_text);
            free(rest);
            free(*ref);
            *ref = NULL;
            return false;
        }
    }
    size_t m = strlen(rest);
    while (m > 0 && rest[m - 1] == '/') rest[--m] = '\0';
    if (m > 4 && strcmp(rest + m - 4, ".git") == 0) rest[m - 4] = '\0';
    for (char *c = rest; *c && *c != '/'; c++) *c = (char)tolower((unsigned char)*c); // Hosts ignore case
    char *joined = sub_text && sub_text[0] ? format("%s//%s", rest, sub_text) : dup(rest);
    free(rest);
    free(sub_text);
    if (!valid_git_source(joined)) {
        free(joined);
        free(*ref);
        *ref = NULL;
        return false;
    }
    *source = joined;
    return true;
}

static bool valid_commit(const char *text)
{
    const size_t n = strlen(text);
    if (n != 40 && n != 64) return false; // SHA-1, or SHA-256 repositories'
    for (size_t i = 0; i < n; i++) {
        if (!isxdigit((unsigned char)text[i])) return false;
    }
    return true;
}

// Package names are namespaces: Physics, or PurrNet.Cheetah.Physics.
static bool valid_name(const char *name)
{
    bool start = true;
    for (const char *c = name; *c; c++) {
        if (start && !(isalpha((unsigned char)*c) || *c == '_')) return false;
        if (*c == '.') {
            start = true;
            continue;
        }
        if (!isalnum((unsigned char)*c) && *c != '_') return false;
        start = false;
    }
    return !start;
}

// ---------------------------------------------------------------------------
// purr.packages

static void report_at(const packages_report_fn report, void *user, const char *where, const int line,
                      const char *note, const char *fmt, ...)
{
    if (!report) return;
    va_list args;
    va_start(args, fmt);
    char message[1024];
    vsnprintf(message, sizeof message, fmt, args);
    va_end(args);
    report(user, where, line, message, note);
}

void packages_free_file(packages_file *f)
{
    for (int i = 0; i < f->count; i++) {
        free(f->lines[i].source);
        free(f->lines[i].ref);
        free(f->lines[i].commit);
    }
    for (int i = 0; i < f->off_count; i++) {
        free(f->off[i].source);
        free(f->off[i].ref);
        free(f->off[i].commit);
    }
    free(f->off);
    free(f->lines);
    free(f->path);
    free(f->folder);
    free(f->name);
    memset(f, 0, sizeof *f);
}

// Its words, up to `max`: false if there are more. A word in double quotes, `"../my packages/physics"`, keeps its
// spaces and loses its quotes.
static int split_words(char *line, char **words, const int max)
{
    int n = 0;
    for (char *p = line; *p;) {
        while (*p && isspace((unsigned char)*p)) p++;
        if (!*p) break;
        if (n == max) return max + 1;
        if (*p == '"') {
            words[n++] = ++p;
            while (*p && *p != '"') p++;
        } else {
            words[n++] = p;
            while (*p && !isspace((unsigned char)*p)) p++;
        }
        if (*p) *p++ = '\0';
    }
    return n;
}

// ---------------------------------------------------------------------------
// #if lines

static const char *const debug_alone[] = {"DEBUG"};
static const char *const *symbols = debug_alone;
static int symbol_count = 1;

void packages_set_symbols(const char *const *names, const int count)
{
    symbols = names ? names : debug_alone;
    symbol_count = names ? count : 1;
}

// A file of code's own `#define` and `#undef` lines, which its conditions read before the build's symbols; none while a
// purr.packages is read, which has no such line
typedef struct own_symbol {
    const char *name;
    int len;
    bool defined;
} own_symbol;

static own_symbol own_symbols[64];
static int own_symbol_count;

// A condition being read: what's wrong with it is said once, in `wrong`.
typedef struct condition {
    const char *p;
    char wrong[160];
    bool packages; // It read a PACKAGE_ symbol
    // The symbol the last operand read was, when the build gave it a value (--define STEAM=480): what an `==` beside
    // it can't compare
    const char *valued;
    int valued_len;
} condition;

static bool condition_or(condition *c);

static void condition_space(condition *c)
{
    while (*c->p == ' ' || *c->p == '\t' || *c->p == '\r') c->p++;
}

static void condition_wrong(condition *c, const char *fmt, const int len, const char *text)
{
    if (!c->wrong[0]) snprintf(c->wrong, sizeof c->wrong, fmt, len, text);
}

// PURR_0_3_OR_NEWER, or PURR_0_3_1_OR_NEWER: its numbers into `v`.
static bool version_symbol(const char *name, const int len, int v[3])
{
    const char *p = name + 5;
    const char *end = name + len;
    v[0] = v[1] = v[2] = 0;
    for (int part = 0; part < 3; part++) {
        if (p >= end || !isdigit((unsigned char)*p)) return false;
        int n = 0;
        while (p < end && isdigit((unsigned char)*p) && n < 100000) n = n * 10 + (*p++ - '0');
        v[part] = n;
        if (end - p == 9 && memcmp(p, "_OR_NEWER", 9) == 0) return part >= 1;
        if (p >= end || *p != '_') return false;
        p++;
    }
    return false;
}

static bool condition_primary(condition *c)
{
    condition_space(c);
    c->valued = NULL;
    c->valued_len = 0;
    if (*c->p == '!' && c->p[1] != '=') {
        c->p++;
        return !condition_primary(c);
    }
    if (*c->p == '(') {
        c->p++;
        const bool value = condition_or(c);
        condition_space(c);
        if (*c->p == ')') c->p++;
        else condition_wrong(c, "a '(' in the condition is missing its ')'%.*s", 0, "");
        c->valued = NULL; // What's in parentheses is a condition, no symbol
        c->valued_len = 0;
        return value;
    }
    if (isalpha((unsigned char)*c->p) || *c->p == '_') {
        const char *name = c->p;
        while (isalnum((unsigned char)*c->p) || *c->p == '_') c->p++;
        const int len = (int)(c->p - name);
        const char *after = c->p;
        while (*after == ' ' || *after == '\t') after++;
        if (len == 7 && memcmp(name, "defined", 7) == 0 && *after == '(') { // C's spelling, and Purr code's
            condition_wrong(c, "write the symbol's name alone: '#if STEAM', not 'defined(STEAM)'%.*s", 0, "");
            while (*c->p) c->p++;
            return false;
        }
        if (len == 4 && memcmp(name, "true", 4) == 0) return true;
        if (len == 5 && memcmp(name, "false", 5) == 0) return false;
        if (len >= 5 && memcmp(name, "PURR_", 5) == 0) {
            int v[3];
            if (version_symbol(name, len, v)) return purr_version_at_least(v[0], v[1], v[2]);
            condition_wrong(c, "'%.*s' isn't a symbol Purr knows; write a purr version like PURR_0_3_OR_NEWER", len, name);
            return false;
        }
        if (len >= 8 && memcmp(name, "PACKAGE_", 8) == 0) {
            c->packages = true;
            condition_wrong(c, "'%.*s' comes from this file's packages, so a condition here can't use it", len, name);
            return false;
        }
        for (int i = own_symbol_count - 1; i >= 0; i--) {
            if (own_symbols[i].len == len && memcmp(own_symbols[i].name, name, (size_t)len) == 0) return own_symbols[i].defined;
        }
        for (int i = 0; i < symbol_count; i++) { // NAME, or NAME=value: defined either way
            const char *equals = strchr(symbols[i], '=');
            const int named = equals ? (int)(equals - symbols[i]) : (int)strlen(symbols[i]);
            if (named != len || memcmp(symbols[i], name, (size_t)len) != 0) continue;
            if (equals) {
                c->valued = name;
                c->valued_len = len;
            }
            return true;
        }
        return false;
    }
    if (!*c->p) condition_wrong(c, "the condition is missing; write one like '#if DEBUG'%.*s", 0, "");
    else condition_wrong(c, "'%.*s' can't go in a condition; use symbols with !, &&, ||, == and !=", 1, c->p);
    while (*c->p) c->p++;
    return false;
}

static int trimmed(const char *text);

// == and != compare whether symbols are defined, as the lexer's do: never a value (`#if STEAM == 480`), and not a
// symbol the build gave one, which they'd quietly read as defined.
static bool condition_equality(condition *c)
{
    bool value = condition_primary(c);
    const char *valued = c->valued;
    int valued_len = c->valued_len;
    for (;;) {
        condition_space(c);
        const bool eq = c->p[0] == '=' && c->p[1] == '=';
        const bool ne = c->p[0] == '!' && c->p[1] == '=';
        if (!eq && !ne) return value;
        c->p += 2;
        condition_space(c);
        if (isdigit((unsigned char)*c->p) || *c->p == '"' || *c->p == '\'' || *c->p == '-' || *c->p == '.') {
            condition_wrong(c, "conditions check whether symbols are defined, not their values, so this can't compare "
                               "'%.*s'", trimmed(c->p), c->p);
            while (*c->p) c->p++;
            return false;
        }
        const bool other = condition_primary(c);
        if (!valued) {
            valued = c->valued;
            valued_len = c->valued_len;
        }
        if (valued) {
            condition_wrong(c, "'%.*s' has a value in this build, but conditions only check whether a symbol is "
                               "defined; define a symbol for each choice", valued_len, valued);
            while (*c->p) c->p++;
            return false;
        }
        value = eq ? value == other : value != other;
    }
}

// What's left of a condition's line once it's read: nothing, or what's wrong.
static void condition_end(condition *c)
{
    condition_space(c);
    if (*c->p == '#') *((char *)c->p) = '\0'; // A comment after it
    if (*c->p == '<' || *c->p == '>' || *c->p == '=') { // #if STEAM > 400
        condition_wrong(c, "conditions check whether symbols are defined, not their values, so this can't compare "
                           "'%.*s'", trimmed(c->p), c->p);
    } else if (*c->p) {
        condition_wrong(c, "unexpected '%.*s' after the condition", trimmed(c->p), c->p);
    }
}

static bool condition_and(condition *c)
{
    bool value = condition_equality(c);
    for (;;) {
        condition_space(c);
        if (c->p[0] != '&' || c->p[1] != '&') return value;
        c->p += 2;
        const bool other = condition_equality(c);
        value = value && other;
    }
}

static bool condition_or(condition *c)
{
    bool value = condition_and(c);
    for (;;) {
        condition_space(c);
        if (c->p[0] != '|' || c->p[1] != '|') return value;
        c->p += 2;
        const bool other = condition_and(c);
        value = value || other;
    }
}

// An #if being read: whether its lines count now, whether one of its
// branches has, and where it is.
typedef struct branch {
    bool on;     // This branch's lines are the build's, the #ifs around it allowing
    bool taken;  // A branch of it held already, so no later one does
    bool closed; // Its #else came
    int line;
} branch;

#define PACKAGES_DEPTH 32

// How long `text` is without the spaces at its end, a "\r" among them.
static int trimmed(const char *text)
{
    size_t n = strlen(text);
    while (n > 0 && isspace((unsigned char)text[n - 1])) n--;
    return (int)n;
}

// The directive a line is, if it's one: `#if`, `#elif`, `#else` or `#endif`
// at its start, then a space or the line's end. Any other `#` line is a comment.
static const char *directive(const char *line, const char **rest)
{
    static const char *const words[] = {"ifdef", "ifndef", "if", "elif", "else", "endif"}; // The first two to say they're C's
    while (*line == ' ' || *line == '\t') line++;
    if (*line != '#') return NULL;
    line++;
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++) {
        const size_t n = strlen(words[i]);
        if (strncmp(line, words[i], n) != 0) continue;
        if (line[n] && !isspace((unsigned char)line[n]) && line[n] != '(' && line[n] != '!') continue;
        *rest = line + n;
        return words[i];
    }
    return NULL;
}

bool packages_read(const char *folder, packages_file *out, const packages_report_fn report, void *user)
{
    memset(out, 0, sizeof *out);
    out->folder = normalize_folder(folder);
    out->path = format("%s%s", out->folder, PACKAGES_FILE);
    char *text = read_text(out->path);
    if (!text) return true;
    out->exists = true;
    bool ok = true;
    const char *path = out->path;
    int number = 0;
    branch open[PACKAGES_DEPTH];
    int depth = 0;
    for (char *line = text; *line;) {
        number++;
        char *end = line + strcspn(line, "\n");
        char *next = *end ? end + 1 : end;
        *end = '\0';
        const char *rest = NULL;
        const char *word = directive(line, &rest);
        if (word && (strcmp(word, "ifdef") == 0 || strcmp(word, "ifndef") == 0)) {
            line = next;
            report_at(report, user, path, number,
                      word[2] == 'd' ? "write `#if SYMBOL`" : "write `#if !SYMBOL`", "`#%s` isn't supported here", word);
            ok = false;
            continue;
        }
        if (word) {
            line = next;
            const bool around = depth < 2 || open[depth - 2].on; // The #ifs around the one being read hold
            if (strcmp(word, "if") == 0) {
                if (depth == PACKAGES_DEPTH) {
                    report_at(report, user, path, number, NULL, "#if lines can only go %d deep", PACKAGES_DEPTH);
                    ok = false;
                    continue;
                }
                condition c = {.p = rest};
                bool holds = condition_or(&c);
                condition_end(&c);
                if (c.wrong[0]) {
                    report_at(report, user, path, number, "conditions are symbols, like `#if DEBUG` or `#if STEAM && !DEMO`", "%s",
                              c.wrong);
                    ok = false;
                    holds = false;
                }
                const bool outer = depth == 0 || open[depth - 1].on;
                open[depth++] = (branch){outer && holds, holds, false, number};
                continue;
            }
            if (depth == 0) {
                report_at(report, user, path, number, "an `#if SYMBOL` line starts one", "this #%s has no #if before it", word);
                ok = false;
                continue;
            }
            branch *b = &open[depth - 1];
            if (strcmp(word, "endif") == 0) {
                depth--;
                continue;
            }
            if (b->closed) {
                report_at(report, user, path, number, "move it before the #else",
                          "this #%s comes after the #else of the #if on line %d", word, b->line);
                ok = false;
                continue;
            }
            if (strcmp(word, "else") == 0) {
                b->on = around && !b->taken;
                b->taken = true;
                b->closed = true;
                continue;
            }
            condition c = {.p = rest}; // #elif
            bool holds = condition_or(&c);
            condition_end(&c);
            if (c.wrong[0]) {
                report_at(report, user, path, number, "conditions are symbols, like `#elif DEBUG` or `#elif STEAM && !DEMO`", "%s",
                          c.wrong);
                ok = false;
                holds = false;
            }
            b->on = around && !b->taken && holds;
            b->taken |= holds;
            continue;
        }
        const bool counts = depth == 0 || open[depth - 1].on;
        // A comment starts the line, or follows a space, outside quotes
        bool quoted = false;
        for (char *c = line; *c; c++) {
            if (*c == '"') quoted = !quoted;
            else if (!quoted && *c == '#' && (c == line || isspace((unsigned char)c[-1]))) {
                *c = '\0';
                break;
            }
        }
        char *words[4];
        const int count = split_words(line, words, 3);
        line = next;
        if (count == 0) continue;
        if (strcmp(words[0], "purr") == 0 && count >= 2 && strcmp(words[1], "=") == 0) {
            // `purr = 0.5.0-nightly.12` named the one purr that built a game, which another purr fetched
            report_at(report, user, path, number, "remove the line, or write the oldest version it builds with, like "
                                                  "`purr 0.5`",
                      "`purr = <version>` isn't supported");
            ok = false;
            continue;
        }
        if (count > 2) {
            report_at(report, user, path, number, "write a package and its commit, `package Name`, or `purr 0.3`",
                      "this line has more than two words");
            ok = false;
            continue;
        }
        if (depth > 0 && (strcmp(words[0], "package") == 0 || strcmp(words[0], "purr") == 0)) {
            report_at(report, user, path, number, "move it above the first #if",
                      "a `%s` line can't be inside an #if", words[0]);
            ok = false;
            continue;
        }
        if (strcmp(words[0], "package") == 0) {
            if (count != 2 || !valid_name(words[1])) {
                report_at(report, user, path, number, "write one like `package Physics`",
                          "`package` needs a name");
                ok = false;
            } else if (out->name) {
                report_at(report, user, path, number, NULL, "this package is already called %s", out->name);
                ok = false;
            } else {
                out->name = dup(words[1]);
            }
            continue;
        }
        if (strcmp(words[0], "purr") == 0) {
            int version[3];
            if (count != 2 || !purr_version_parse(words[1], (int)strlen(words[1]), version)) {
                report_at(report, user, path, number, "write the oldest one it builds with, like `purr 0.3`",
                          "`purr` needs a version");
                ok = false;
            } else if (out->purr_line) {
                report_at(report, user, path, number, NULL, "the purr version is already given on line %d",
                          out->purr_line);
                ok = false;
            } else {
                memcpy(out->purr, version, sizeof version);
                out->purr_line = number;
            }
            continue;
        }

        package_line l = {number, NULL, NULL, NULL, packages_is_local(words[0]), false};
        if (l.local) {
            if (count == 2) {
                report_at(report, user, path, number, "remove the commit; the folder's files are used as they are",
                          "a folder on this machine needs no commit");
                ok = false;
                continue;
            }
            l.source = dup(words[0]);
            for (char *c = l.source; *c; c++) {
                if (*c == '\\') *c = '/';
            }
        } else {
            char *source = NULL;
            char *ref = NULL;
            if (!packages_parse_source(words[0], &source, &ref)) {
                report_at(report, user, path, number,
                          "write a git repository and its commit, like `github.com/owner/repo 0123abc...`, a folder, "
                          "like `../shared`, or a package that comes with purr",
                          "'%s' isn't a package", words[0]);
                ok = false;
                continue;
            }
            l.source = source;
            l.ref = ref;
            l.builtin = packages_is_builtin(source);
            if (l.builtin && (ref || count == 2)) {
                char note[600];
                snprintf(note, sizeof note,
                         "write just `%s` to use the version that came with this purr",
                         source);
                report_at(report, user, path, number, note,
                          ref ? "a package that comes with purr has no branch or version to pick"
                              : "a package that comes with purr needs no commit");
                free(source);
                free(ref);
                ok = false;
                continue;
            }
            if (count == 2) {
                if (!valid_commit(words[1])) {
                    report_at(report, user, path, number, "write all 40 hex digits",
                              "'%s' isn't a commit", words[1]);
                    ok = false;
                } else {
                    l.commit = dup(words[1]);
                    for (char *c = l.commit; *c; c++) *c = (char)tolower((unsigned char)*c);
                }
            }
        }
        if (!counts) { // Left out of this build: kept for the commands that change every line
            out->off = realloc(out->off, sizeof(package_line) * (size_t)(out->off_count + 1));
            if (!out->off) abort();
            out->off[out->off_count++] = l;
            continue;
        }
        bool repeated = false;
        for (int i = 0; i < out->count && !repeated; i++) {
            if (l.local && out->lines[i].local) { // ../shared and ../shared/ are one folder
                char *a = normalize_folder(out->lines[i].source);
                char *b = normalize_folder(l.source);
                repeated = same_path(a, b);
                free(a);
                free(b);
            } else {
                repeated = !l.local && !out->lines[i].local && strcmp(out->lines[i].source, l.source) == 0;
            }
            if (repeated) {
                char note[64];
                snprintf(note, sizeof note, "remove it, or the one on line %d", out->lines[i].line);
                report_at(report, user, path, number, note, "%s is listed twice", l.source);
            }
        }
        if (repeated) {
            free(l.source);
            free(l.ref);
            free(l.commit);
            ok = false;
            continue;
        }
        out->lines = realloc(out->lines, sizeof(package_line) * (size_t)(out->count + 1));
        if (!out->lines) abort();
        out->lines[out->count++] = l;
    }
    if (depth > 0) {
        report_at(report, user, path, open[depth - 1].line, "add a `#endif` line", "this #if never ends");
        ok = false;
    }
    free(text);
    return ok;
}

// ---------------------------------------------------------------------------
// Where packages are

char *packages_cache(void)
{
    const char *custom = getenv("PURR_PACKAGES");
    char *dir;
    if (custom && custom[0]) {
        dir = dup(custom);
    } else {
#ifdef _WIN32
        const char *base = getenv("LOCALAPPDATA");
        dir = format("%s/Purr/packages", base && base[0] ? base : ".");
#else
        const char *home = getenv("HOME");
        dir = format("%s/.purr/packages", home && home[0] ? home : ".");
#endif
    }
    char *out = normalize_folder(dir);
    free(dir);
    return out;
}

char *packages_repo_dir(const package_line *line)
{
    if (line->local || !line->commit) return NULL;
    char *cache = packages_cache();
    char *repo = packages_repo(line->source);
    char *dir = format("%s%s/%s/", cache, repo, line->commit);
    free(cache);
    free(repo);
    return dir;
}

bool packages_fetched(const char *dir)
{
    const size_t n = strlen(dir);
    char *marker = format("%s%s" PACKAGES_FETCHED, dir, n > 0 && is_separator(dir[n - 1]) ? "" : "/");
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesA(marker);
    const bool there = attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat info;
    const bool there = stat(marker, &info) == 0 && S_ISREG(info.st_mode);
#endif
    free(marker);
    return there;
}

// ---------------------------------------------------------------------------
// The packages that come with purr

static char *builtin_dir; // The folder they're in, ending in '/', or NULL before anything said which

void packages_set_builtin_folder(const char *folder)
{
    free(builtin_dir);
    builtin_dir = folder && folder[0] ? normalize_folder(folder) : NULL;
}

static bool file_exists(const char *path)
{
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat info;
    return stat(path, &info) == 0 && S_ISREG(info.st_mode);
#endif
}

bool packages_builtin_exists(const char *name)
{
    if (!builtin_dir || !packages_is_builtin(name)) return false;
    char *file = format("%s%s/" PACKAGES_FILE, builtin_dir, name);
    const bool there = file_exists(file);
    free(file);
    return there;
}

static int name_order(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

typedef struct name_list {
    char **items;
    int count;
} name_list;

// Whatever else is in that folder isn't one.
static void add_builtin_name(name_list *names, const char *name)
{
    if (!packages_builtin_exists(name)) return;
    names->items = realloc(names->items, sizeof(char *) * (size_t)(names->count + 1));
    if (!names->items) abort();
    names->items[names->count++] = dup(name);
}

int packages_builtin_names(char ***out)
{
    name_list names = {0};
    *out = NULL;
    if (!builtin_dir) return 0;
#ifdef _WIN32
    char *pattern = format("%s*", builtin_dir);
    WIN32_FIND_DATAA entry;
    const HANDLE search = FindFirstFileA(pattern, &entry);
    free(pattern);
    if (search == INVALID_HANDLE_VALUE) return 0;
    do add_builtin_name(&names, entry.cFileName);
    while (FindNextFileA(search, &entry));
    FindClose(search);
#else
    DIR *dir = opendir(builtin_dir);
    if (!dir) return 0;
    for (const struct dirent *entry; (entry = readdir(dir));) add_builtin_name(&names, entry->d_name);
    closedir(dir);
#endif
    if (names.count > 1) qsort(names.items, (size_t)names.count, sizeof(char *), name_order);
    *out = names.items;
    return names.count;
}

void packages_free_names(char **names, const int count)
{
    for (int i = 0; i < count; i++) free(names[i]);
    free(names);
}

// ---------------------------------------------------------------------------
// Those a game's code names

typedef struct named_package {
    char *name;  // As purr.packages writes it: geometry
    char *space; // Its namespace: Geometry
    size_t space_len;
    bool named, declared;
} named_package;

typedef struct named_packages {
    named_package *items;
    int count;
} named_packages;

static bool word_char(const char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

static bool word_is_one_of(const char *word, const size_t n, const char *const *of)
{
    for (; *of; of++) {
        if (strlen(*of) == n && memcmp(*of, word, n) == 0) return true;
    }
    return false;
}

// Past text's closing quote, or past the '{' of a value in it, and then `*value`: code is read up to its '}'.
static const char *past_text(const char *p, const bool values, bool *value)
{
    *value = false;
    for (; *p && *p != '\n'; p++) {
        if (*p == '\\' && p[1]) p++;
        else if (*p == '"') return p + 1;
        else if (values && (*p == '{' || *p == '}') && p[1] == *p) p++;
        else if (values && *p == '{') {
            *value = true;
            return p + 1;
        }
    }
    return p;
}

// Which of the packages' namespaces a file's code names, `Geometry.Mesh` or `using Geometry`, and which it declares as
// its own: a type of that name, or a file `namespace Geometry;`, while a block `namespace Box3D { ... }` adds to the
// package's, as the front ends' does. Not what's in comments, in text, or in lines the build has no code from: an #if
// that asks whether a package is there (PACKAGE_BOX3D) doesn't bring it.
static void names_in(const char *text, named_packages *out)
{
    static const char *const declaring[] = {"component", "struct", "enum", "tag", "event", "command", "scene",
                                            "singleton", "data", "input", NULL};
    branch open[PACKAGES_DEPTH];
    int depth = 0;
    int holes[PACKAGES_DEPTH]; // The braces open where each value in text began
    int hole = 0, braces = 0;
    const char *before = text; // The word before, or the character
    size_t before_len = 0;
    bool line_start = true;
    own_symbol_count = 0;
    for (const char *p = text; *p;) {
        if (line_start) {
            line_start = false;
            const char *line = p + strspn(p, " \t\r");
            const char *next = p + strcspn(p, "\n");
            if (*line == '#') {
                const char *rest = NULL;
                char read[512];
                snprintf(read, sizeof read, "%.*s", (int)(next - line), line);
                char *comment = strstr(read, "//");
                if (comment) *comment = '\0';
                const char *word = directive(read, &rest);
                const bool on = depth == 0 || open[depth - 1].on;
                if (word && (strcmp(word, "if") == 0 || strcmp(word, "elif") == 0)) {
                    condition c = {.p = rest};
                    const bool holds = condition_or(&c) && !c.packages;
                    if (strcmp(word, "if") == 0 && depth < PACKAGES_DEPTH) {
                        open[depth++] = (branch){on && holds, holds || c.packages, false, 0};
                    } else if (strcmp(word, "elif") == 0 && depth > 0) {
                        branch *b = &open[depth - 1];
                        b->on = (depth < 2 || open[depth - 2].on) && !b->taken && holds;
                        b->taken |= holds || c.packages;
                    }
                } else if (word && strcmp(word, "else") == 0 && depth > 0) {
                    branch *b = &open[depth - 1];
                    b->on = (depth < 2 || open[depth - 2].on) && !b->taken;
                } else if (word && strcmp(word, "endif") == 0 && depth > 0) {
                    depth--;
                } else if (!word && on && own_symbol_count < (int)(sizeof own_symbols / sizeof own_symbols[0])) {
                    const bool defined = strncmp(line, "#define", 7) == 0;
                    if (defined || strncmp(line, "#undef", 6) == 0) {
                        const char *name = line + (defined ? 7 : 6);
                        name += strspn(name, " \t");
                        int n = 0;
                        while (word_char(name[n])) n++;
                        own_symbols[own_symbol_count++] = (own_symbol){name, n, defined};
                    }
                }
                p = next;
                continue;
            }
            if (depth > 0 && !open[depth - 1].on) {
                p = next;
                line_start = *p == '\n';
                p += *p == '\n';
                continue;
            }
        }
        const char c = *p;
        bool value = false;
        if (c == '\n') {
            line_start = true;
            p++;
        } else if (isspace((unsigned char)c)) {
            p++;
        } else if (c == '/' && p[1] == '/') {
            p += strcspn(p, "\n");
        } else if (c == '/' && p[1] == '*') {
            const char *end = strstr(p + 2, "*/");
            p = end ? end + 2 : p + strlen(p);
        } else if (c == '\'') { // A char: '"', '\\', '\''
            p++;
            while (*p && *p != '\'' && *p != '\n') p += *p == '\\' && p[1] ? 2 : 1;
            p += *p == '\'';
        } else if (c == '"' || (c == '$' && p[1] == '"')) {
            p = past_text(p + (c == '$' ? 2 : 1), c == '$', &value);
        } else if (c == '}' && hole > 0 && holes[hole - 1] == braces) {
            hole--;
            p = past_text(p + 1, true, &value);
        } else if (isalpha((unsigned char)c) || c == '_') {
            size_t n = 1;
            while (word_char(p[n])) n++;
            const bool member = before_len == 1 && (*before == '.' || *before == '@');
            // Unity's Physics2D.IgnoreLayerCollision and IgnoreCollision, as lowered C# has them: the build declares
            // UnityEngine.Physics2DStatics with the systems that tell Box2D of it (unity_physics2d.inc)
            const bool statics = n == 16 && memcmp(p, "Physics2DStatics", n) == 0;
            for (int i = 0; statics && i < out->count; i++) {
                if (strcmp(out->items[i].space, "Box2D") == 0) out->items[i].named = true;
            }
            for (int i = 0; !member && i < out->count; i++) {
                named_package *k = &out->items[i];
                if (k->space_len != n || memcmp(k->space, p, n) != 0) continue;
                const char after = p[n + strspn(p + n, " \t\r\n")];
                const bool whole_file = before_len == 9 && memcmp(before, "namespace", 9) == 0 && after == ';';
                if (whole_file || (after != '.' && word_is_one_of(before, before_len, declaring))) k->declared = true;
                else if (after == '.' || (before_len == 5 && memcmp(before, "using", 5) == 0)) k->named = true;
            }
            before = p;
            before_len = n;
            p += n;
        } else {
            braces += (c == '{') - (c == '}');
            before = p;
            before_len = 1;
            p++;
        }
        if (value && hole < PACKAGES_DEPTH) holes[hole++] = braces;
    }
    own_symbol_count = 0;
}

static void named_begin(named_packages *out)
{
    char **names = NULL;
    out->count = packages_builtin_names(&names);
    out->items = calloc((size_t)out->count + 1u, sizeof *out->items);
    if (!out->items) abort();
    for (int i = 0; i < out->count; i++) {
        char *dir = format("%s%s/", builtin_dir, names[i]);
        packages_file own;
        packages_read(dir, &own, NULL, NULL);
        free(dir);
        out->items[i] = (named_package){.name = names[i], .space = dup(own.name ? own.name : ""),
                                        .space_len = own.name ? strlen(own.name) : 0};
        packages_free_file(&own);
    }
    free(names);
}

static void named_free(named_packages *named)
{
    for (int i = 0; i < named->count; i++) {
        free(named->items[i].name);
        free(named->items[i].space);
    }
    free(named->items);
}

// A visual script's, whose code is its JSON's texts (graph.h)
static void names_in_graph(const char *json, named_packages *out)
{
    for (const char *p = json; (p = strchr(p, '.')); p++) {
        const char *word = p;
        while (word > json && word_char(word[-1])) word--;
        if (word > json && word[-1] == '.') continue;
        for (int i = 0; i < out->count; i++) {
            named_package *k = &out->items[i];
            if (k->space_len && k->space_len == (size_t)(p - word) && memcmp(k->space, word, k->space_len) == 0) k->named = true;
        }
    }
}

// What an engine's editor authored, which is Purr of a package's once it's read (bake.h)
static void names_in_bake(const char *json, named_packages *out)
{
    for (int i = 0; i < out->count; i++)
        if (out->items[i].space && bake_is_with(json, out->items[i].space)) out->items[i].named = true;
}

static void names_in_file(void *user, const char *path)
{
    char *text = read_text(path);
    const size_t n = strlen(path);
    if (text && n > 10 && strcmp(path + n - 10, ".purrgraph") == 0) names_in_graph(text, user);
    else if (text && bake_is_path(path)) names_in_bake(text, user);
    else if (text) names_in(text, user);
    free(text);
}

char *packages_builtin_unknown(const char *name, const char *folder)
{
    char **names = NULL;
    const int count = packages_builtin_names(&names);
    suggestion guess = suggest_start(str_from(name));
    for (int i = 0; i < count; i++) suggest_consider_c(&guess, names[i]);

    char text[2048];
    size_t n = 0;
    if (suggest_close(&guess)) {
        n += (size_t)snprintf(text, sizeof text, "did you mean '" STR_FMT "'? It", STR_ARG(guess.best));
    } else {
        n += (size_t)snprintf(text, sizeof text, "it");
    }
    if (count == 0) n += (size_t)snprintf(text + n, sizeof text - n, " comes with none");
    for (int i = 0; i < count && n < sizeof text; i++) {
        n += (size_t)snprintf(text + n, sizeof text - n, "%s%s", i == 0 ? " comes with " : i + 1 == count ? " and " : ", ",
                              names[i]);
    }
    // A folder of that name beside the file is likely what was meant
    char *beside = folder ? format("%s%s", folder, name) : NULL;
    if (beside && folder_exists(beside) && n < sizeof text) {
        snprintf(text + n, sizeof text - n, "; a folder is written as a path, like ./%s", name);
    }
    free(beside);
    packages_free_names(names, count);
    return dup(text);
}

char *packages_folder(const package_line *line, const char *base)
{
    if (line->builtin) return builtin_dir ? format("%s%s/", builtin_dir, line->source) : NULL;
    if (line->local) {
        if (is_absolute(line->source)) return normalize_folder(line->source);
        char *joined = format("%s%s", base, line->source);
        char *out = normalize_folder(joined);
        free(joined);
        return out;
    }
    char *dir = packages_repo_dir(line);
    const char *sub = strstr(line->source, "//");
    if (!dir || !sub) return dir;
    char *joined = format("%s%s", dir, sub + 2);
    free(dir);
    char *out = normalize_folder(joined);
    free(joined);
    return out;
}

// ---------------------------------------------------------------------------
// Games made in Unity

static bool same_package(const package_line *a, const char *a_base, const package_line *b, const char *b_base);

bool packages_unity_assets(const char *folder)
{
    char *dir = normalize_folder(folder);
    const size_t n = strlen(dir);
    bool is = n >= 7 && strcmp(dir + n - 7, "Assets/") == 0 && (n == 7 || dir[n - 8] == '/');
    if (is) {
        char *version = format("%.*sProjectSettings/ProjectVersion.txt", (int)(n - 7), dir);
        is = file_exists(version);
        free(version);
    }
    free(dir);
    return is;
}

char *packages_unity_game(const char *folder)
{
    char *dir = normalize_folder(folder);
    while (is_absolute(dir)) {
        if (packages_unity_assets(dir)) return dir;
        char *file = format("%s" PACKAGES_FILE, dir);
        const bool own = file_exists(file);
        free(file);
        if (own) break;
        size_t up = strlen(dir) - 1; // From its last '/' back over its last part
        while (up > 0 && dir[up - 1] != '/') up--;
        if (up == 0) break; // The root: nothing above
        dir[up] = '\0';
    }
    free(dir);
    return NULL;
}

bool packages_unity_left_out(const char *relative)
{
    const char *part = relative;
    for (const char *p = relative;; p++) {
        if (*p != '/' && *p != '\\' && *p) continue;
        if (!*p) return false; // The file's own name
        if (p > part && (part[0] == '.' || p[-1] == '~')) return true;
        part = p + 1;
    }
}

typedef struct folder_names {
    char **items;
    int count, capacity;
} folder_names;

static void add_folder_name(void *user, const folder_entry_info *entry)
{
    folder_names *in = user;
    if (!entry->is_folder || entry->is_link) return;
    if (in->count == in->capacity) {
        in->capacity = in->capacity ? in->capacity * 2 : 16;
        in->items = realloc(in->items, sizeof *in->items * (size_t)in->capacity);
        if (!in->items) abort();
    }
    in->items[in->count++] = dup(entry->name);
}

// Adds a line to `game` for each folder in `dir` (ending in '/', in the Assets
// folder `game` is) whose purr.packages says `package Name`, but those it
// lists already, and the folders in it; a folder with a purr.packages of a
// game is an error, as the game is all of Assets.
static bool add_unity_packages(packages_file *game, const char *dir, const packages_report_fn report, void *user)
{
    folder_names in = {0};
    folder_entries(dir, add_folder_name, &in);
    char **subs = in.items;
    const int count = in.count;
    if (count > 1) qsort(subs, (size_t)count, sizeof(char *), name_order);
    bool ok = true;
    for (int i = 0; i < count; i++) {
        const char *name = subs[i];
        const size_t n = strlen(name);
        if (name[0] == '.' || name[n - 1] == '~') continue; // Hidden, or one Unity leaves out
        char *sub = format("%s%s/", dir, name);
        char *file = format("%s" PACKAGES_FILE, sub);
        if (!folder_has_file(sub, PACKAGES_FILE)) {
            ok = add_unity_packages(game, sub, report, user) && ok;
        } else {
            packages_file own;
            packages_read(sub, &own, NULL, NULL);
            if (!own.name) {
                report_at(report, user, file, 0,
                          "move it to the Assets folder, or start it with `package Name` to make this folder a package",
                          "this folder can't be a game; in a Unity project, the whole Assets folder is the game");
                ok = false;
            } else {
                char *source = format("./%.*s", (int)(strlen(sub) - strlen(game->folder) - 1), sub + strlen(game->folder));
                const package_line line = {0, source, NULL, NULL, true, false};
                bool listed = false;
                for (int k = 0; k < game->count && !listed; k++) {
                    listed = same_package(&line, game->folder, &game->lines[k], game->folder);
                }
                if (listed) {
                    free(source);
                } else {
                    game->lines = realloc(game->lines, sizeof(package_line) * (size_t)(game->count + 1));
                    if (!game->lines) abort();
                    game->lines[game->count++] = line;
                }
            }
            packages_free_file(&own);
        }
        free(file);
        free(sub);
    }
    for (int i = 0; i < count; i++) free(subs[i]);
    free(subs);
    return ok;
}

// The same package, as two lines name it: the same folder, or the same
// source, which for one that comes with purr is its name. `a_base` and
// `b_base` are where each line's folder is from.
static bool same_package(const package_line *a, const char *a_base, const package_line *b, const char *b_base)
{
    if (a->local != b->local || a->builtin != b->builtin) return false;
    if (!a->local) return strcmp(a->source, b->source) == 0;
    char *x = packages_folder(a, a_base);
    char *y = packages_folder(b, b_base);
    const bool same = same_path(x, y);
    free(x);
    free(y);
    return same;
}

// The text of a line for `line` in the file in `folder`: how purr.packages
// writes it.
static char *line_text(const package_line *line, const char *line_base, const char *folder)
{
    if (line->local) {
        char *target = packages_folder(line, line_base);
        char *out = packages_relative(folder, target);
        free(target);
        return out;
    }
    return format("%s%s%s%s%s", line->source, line->ref ? "@" : "", line->ref ? line->ref : "", line->commit ? " " : "",
                  line->commit ? line->commit : "");
}

void packages_free(game_packages *g)
{
    for (int i = 0; i < g->count; i++) {
        free(g->items[i].name);
        free(g->items[i].folder);
        packages_free_file(&g->items[i].file);
    }
    free(g->items);
    packages_free_file(&g->file);
    memset(g, 0, sizeof *g);
}

// A line of a package the build has: the game's, or one a package needs that
// the game's file doesn't list.
typedef struct wanted {
    const package_line *line;
    const char *base;  // The folder its line's path is from
    const char *where; // The purr.packages it's in
    int by;            // The package in out->items that needs it; -1 for the game's own
    int item;          // Its own package in out->items; -1 while it isn't one
} wanted;

// Package `from` (in out->items) needing what wanted[to] is.
typedef struct need_edge {
    int from;
    int to;
} need_edge;

static const char *const *unity_builtins;
static int unity_builtin_count;

void packages_set_unity_builtins(const char *const *names, const int count)
{
    unity_builtins = names;
    unity_builtin_count = names ? count : 0;
}

// The `package` name of the folder a line is of, or NULL. malloc'd.
static char *package_name_of(const package_line *line, const char *base)
{
    char *dir = packages_folder(line, base);
    if (!dir) return NULL;
    packages_file own;
    packages_read(dir, &own, NULL, NULL);
    char *name = own.name ? dup(own.name) : NULL;
    packages_free_file(&own);
    free(dir);
    return name;
}

// A host may infer a built-in also listed explicitly or ejected as a local package.
// Keep the game's chosen copy in that case.
static void add_builtin(packages_file *game, const char *source)
{
    const package_line wanted = {0, (char *)source, NULL, NULL, false, true};
    char *name = package_name_of(&wanted, game->folder);
    bool listed = false;
    for (int k = 0; k < game->count && !listed; k++) {
        listed = game->lines[k].builtin && strcmp(game->lines[k].source, source) == 0;
        char *other = listed || !name ? NULL : package_name_of(&game->lines[k], game->folder);
        listed = listed || (other && strcmp(other, name) == 0);
        free(other);
    }
    free(name);
    if (listed) return;
    game->lines = realloc(game->lines, sizeof(package_line) * (size_t)(game->count + 1));
    if (!game->lines) abort();
    game->lines[game->count++] = (package_line){0, dup(source), NULL, NULL, false, true};
}

static void add_named(packages_file *game, named_packages *named)
{
    for (int i = 0; i < named->count; i++) {
        if (named->items[i].named && !named->items[i].declared) add_builtin(game, named->items[i].name);
    }
    named_free(named);
}

typedef struct own_code {
    const char *folder; // The game's, ending in '/'
    named_packages *named;
} own_code;

static void own_code_names(void *user, const char *path)
{
    static const char *const code[] = {".purr", ".purrbake", ".purrgraph", ".tprefab"};
    const own_code *own = user;
    bool is_code = false;
    for (size_t i = 0; i < sizeof code / sizeof code[0]; i++) is_code |= folder_ends_with(path, code[i]);
    if (!is_code) return;
    const size_t folder = strlen(own->folder);
    if (!packages_unity_left_out(strncmp(path, own->folder, folder) == 0 ? path + folder : path)) names_in_file(own->named, path);
}

static bool resolve_lines(game_packages *out, bool ok, packages_fetch_fn fetch, packages_report_fn report, void *user);

bool packages_resolve_files(const char *const *files, const int count, game_packages *out, const packages_report_fn report, void *user)
{
    memset(out, 0, sizeof *out);
    out->file.folder = dup("");
    out->file.path = dup(PACKAGES_FILE);
    named_packages named;
    named_begin(&named);
    for (int i = 0; i < count; i++) names_in_file(&named, files[i]);
    add_named(&out->file, &named);
    return resolve_lines(out, true, NULL, report, user);
}

bool packages_resolve(const char *folder, game_packages *out, const packages_fetch_fn fetch,
                      const packages_report_fn report, void *user)
{
    return packages_resolve_project(folder, NULL, NULL, 0, out, fetch, report, user);
}

bool packages_resolve_project(const char *folder, const char *staged, const char *const *files, const int file_count,
                              game_packages *out, const packages_fetch_fn fetch, const packages_report_fn report, void *user)
{
    memset(out, 0, sizeof *out);
    bool ok = packages_read(folder, &out->file, report, user);
    if (packages_unity_assets(out->file.folder)) {
        ok = add_unity_packages(&out->file, out->file.folder, report, user) && ok;
        for (int i = 0; i < unity_builtin_count; i++) add_builtin(&out->file, unity_builtins[i]);
    }
    if (staged) {
        if (!out->file.exists) {
            report_at(report, user, out->file.path, 0, NULL, "can't read the project manifest; check the project path");
            ok = false;
        }
        packages_file host;
        ok = packages_read(staged, &host, report, user) && ok;
        for (int i = 0; i < host.count; i++) {
            const package_line *line = &host.lines[i];
            if (line->builtin) add_builtin(&out->file, line->source);
            else {
                report_at(report, user, host.path, line->line, NULL,
                          "put %s in the project manifest %s so its path is relative to the project", line->source, out->file.path);
                ok = false;
            }
        }
        packages_free_file(&host);
    }
    if (!out->file.name && builtin_dir) { // A game: a package lists what it needs
        named_packages named;
        named_begin(&named);
        char *code = staged ? normalize_folder(staged) : dup(out->file.folder);
        own_code own = {code, &named};
        if (!files) folder_find_own(code, "", own_code_names, &own);
        for (int i = 0; files && i < file_count; i++) own_code_names(&own, files[i]);
        if (packages_unity_assets(code)) { // ...and its C#, as Unity's compile lowered it
            char *lowered = format("%.*sLibrary/Purr/csharp/", (int)(strlen(code) - 7), code);
            folder_find(lowered, ".purr", names_in_file, &named);
            free(lowered);
        }
        free(code);
        add_named(&out->file, &named);
    }
    return resolve_lines(out, ok, fetch, report, user);
}

// The packages of the game whose lines are in `out`, and what they need. `ok` is false where its file had something wrong.
static bool resolve_lines(game_packages *out, bool ok, const packages_fetch_fn fetch, const packages_report_fn report, void *user)
{
    const packages_file *game = &out->file;
    if (game->purr_line && !purr_version_at_least(game->purr[0], game->purr[1], game->purr[2])) {
        report_at(report, user, game->path, game->purr_line, "update purr to build it",
                  "this needs purr %d.%d or newer, and this is %s", game->purr[0], game->purr[1], purr_version_text());
        ok = false;
    }
    if (game->count == 0) return ok;

    // The game's lines first, so that a package's need of one the game lists
    // is always the game's line; then what packages need, as it's found.
    int wanted_count = game->count;
    int wanted_size = game->count;
    wanted *want = malloc(sizeof(wanted) * (size_t)wanted_size);
    if (!want) abort();
    for (int i = 0; i < game->count; i++) want[i] = (wanted){&game->lines[i], game->folder, game->path, -1, -1};
    need_edge *edges = NULL;
    int edge_count = 0;
    int edge_size = 0;

    for (int w = 0; w < wanted_count; w++) {
        const package_line *line = want[w].line;
        const char *base = want[w].base;
        const char *where = want[w].where;
        if (!line->local && !line->builtin && !line->commit) { // Only the game's: a package's is refused below
            char note[600];
            snprintf(note, sizeof note, "run `purr update %s` to use the newest commit%s%s", line->source,
                     line->ref ? " of " : "", line->ref ? line->ref : "");
            report_at(report, user, where, line->line, note, "%s has no commit", line->source);
            ok = false;
            continue;
        }
        if (line->builtin && !packages_builtin_exists(line->source)) {
            char *note = packages_builtin_unknown(line->source, base);
            report_at(report, user, where, line->line, note, "no package called %s comes with this purr", line->source);
            free(note);
            ok = false;
            continue;
        }
        char *dir = packages_folder(line, base);
        if (!line->local && !line->builtin) {
            char *repo = packages_repo_dir(line);
            bool here = packages_fetched(repo);
            if (!here && fetch) here = fetch(user, line, repo);
            free(repo);
            if (!here) { // fetch said why; purrls, with nothing to get it with, leaves it out
                ok = false;
                free(dir);
                continue;
            }
        }
        if (!folder_exists(dir)) {
            report_at(report, user, where, line->line, NULL, "%s isn't a folder%s", line->source,
                      line->local ? "" : " of that commit");
            ok = false;
            free(dir);
            continue;
        }
        packages_file pf;
        if (!packages_read(dir, &pf, report, user)) ok = false;
        if (!pf.name) {
            report_at(report, user, where, line->line,
                      "start its purr.packages with a line like `package Physics`",
                      pf.exists ? "%s isn't a package: its purr.packages has no `package` line"
                                : "%s isn't a package: it has no purr.packages",
                      line->source);
            ok = false;
            packages_free_file(&pf);
            free(dir);
            continue;
        }
        if (pf.purr_line && !purr_version_at_least(pf.purr[0], pf.purr[1], pf.purr[2])) {
            char note[600] = "update purr";
            if (!line->local && !line->builtin) {
                snprintf(note, sizeof note, "update purr, or use a commit of %s made for purr %s", line->source,
                         purr_version_text());
            }
            report_at(report, user, where, line->line, note, "%s needs purr %d.%d or newer, and this is %s", pf.name,
                      pf.purr[0], pf.purr[1], purr_version_text());
            ok = false;
        }
        bool taken = false;
        for (int k = 0; k < out->count && !taken; k++) {
            taken = strcmp(out->items[k].name, pf.name) == 0;
            if (taken) {
                report_at(report, user, where, line->line, "rename one, or remove one",
                          "%s and %s are both called %s", out->items[k].line->source, line->source, pf.name);
            }
        }
        if (taken) {
            ok = false;
            packages_free_file(&pf);
            free(dir);
            continue;
        }
        out->items = realloc(out->items, sizeof(package) * (size_t)(out->count + 1));
        if (!out->items) abort();
        const int k = out->count++;
        out->items[k] = (package){dup(pf.name), dir, line, where, pf};
        want[w].item = k;

        // What it needs: the game's line for it, or else the line of a package
        // that needs it already, or else its own.
        const packages_file *own = &out->items[k].file;
        for (int r = 0; r < own->count; r++) {
            const package_line *need = &own->lines[r];
            if (need->local && !line->local) {
                if (line->builtin) {
                    report_at(report, user, own->path, need->line,
                              "name it by its git repository and commit, or just its name if it comes with purr",
                              "a package that comes with purr can't use a folder on this machine (%s)", need->source);
                } else {
                    report_at(report, user, own->path, need->line,
                              "name it by its git repository and commit",
                              "a package from git can't use a folder on this machine (%s)", need->source);
                }
                ok = false;
                continue;
            }
            int match = -1;
            for (int g = 0; g < game->count && match < 0; g++) {
                if (same_package(need, own->folder, &game->lines[g], game->folder)) match = g;
            }
            if (match < 0 && !need->local && !need->builtin && !need->commit) {
                report_at(report, user, own->path, need->line,
                          "run `purr update` in the package's folder, or list it with a commit in the game's "
                          "purr.packages",
                          "%s has no commit", need->source);
                ok = false;
                continue;
            }
            for (int m = game->count; m < wanted_count && match < 0; m++) {
                if (!same_package(need, own->folder, want[m].line, want[m].base)) continue;
                match = m;
                const char *before = want[m].line->commit;
                if (before && need->commit && strcmp(before, need->commit) != 0) {
                    // Two commits of one package can't both be built: the game says which
                    char *text = line_text(want[m].line, want[m].base, game->folder);
                    char note[1400];
                    snprintf(note, sizeof note,
                             "choose the commit in %s, like `%s`",
                             game->path, text);
                    free(text);
                    report_at(report, user, own->path, need->line, note, "%s needs %s at %.7s, but %s needs it at %.7s",
                              out->items[k].name, need->source, need->commit, out->items[want[m].by].name, before);
                    ok = false;
                }
            }
            if (match < 0) {
                if (wanted_count == wanted_size) {
                    wanted_size *= 2;
                    want = realloc(want, sizeof(wanted) * (size_t)wanted_size);
                    if (!want) abort();
                }
                want[wanted_count] = (wanted){need, own->folder, own->path, k, -1};
                match = wanted_count++;
            }
            if (edge_count == edge_size) {
                edge_size = edge_size ? edge_size * 2 : 16;
                edges = realloc(edges, sizeof(need_edge) * (size_t)edge_size);
                if (!edges) abort();
            }
            edges[edge_count++] = (need_edge){k, match};
        }
    }

    // needs[k * found + j] when package k needs package j.
    const int found = out->count;
    bool *needs = calloc((size_t)found * (size_t)found + 1, sizeof(bool));
    if (!needs) abort();
    for (int e = 0; e < edge_count; e++) {
        const int j = want[edges[e].to].item;
        if (j >= 0 && j != edges[e].from) needs[edges[e].from * found + j] = true;
    }
    free(edges);
    free(want);

    // Each after the packages it needs; of those that could go next, the
    // first by name; and in a circle of needs, the first of it by name.
    package *ordered = calloc((size_t)found + 1, sizeof(package));
    bool *placed = calloc((size_t)found + 1, sizeof(bool));
    if (!ordered || !placed) abort();
    for (int n = 0; n < found; n++) {
        int pick = -1;
        for (int pass = 0; pass < 2 && pick < 0; pass++) {
            for (int k = 0; k < found; k++) {
                if (placed[k]) continue;
                bool ready = true;
                for (int j = 0; j < found && ready && pass == 0; j++) ready = placed[j] || !needs[k * found + j];
                if (ready && (pick < 0 || strcmp(out->items[k].name, out->items[pick].name) < 0)) pick = k;
            }
        }
        placed[pick] = true;
        ordered[n] = out->items[pick];
    }
    if (found > 0) memcpy(out->items, ordered, sizeof(package) * (size_t)found);
    free(ordered);
    free(placed);
    free(needs);
    return ok;
}
