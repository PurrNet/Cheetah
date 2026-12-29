#if !defined(_WIN32) && !defined(__APPLE__)
#define _DEFAULT_SOURCE // isatty and getcwd under strict C
#endif

#include "say.h"

#include <ctype.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

// ---------------------------------------------------------------------------
// Text that grows. Its own, on the heap: messages are said by threads beside the arena's, and outlive it.

typedef struct chars {
    char *s;
    size_t n, room;
} chars;

static void putn(chars *c, const char *s, const size_t n)
{
    if (c->n + n + 1 > c->room) {
        size_t room = c->room ? c->room : 256;
        while (room < c->n + n + 1) room *= 2;
        char *grown = realloc(c->s, room);
        if (!grown) {
            fputs("out of memory\n", stderr);
            exit(1);
        }
        c->s = grown;
        c->room = room;
    }
    memcpy(c->s + c->n, s, n);
    c->n += n;
    c->s[c->n] = '\0';
}

static void put(chars *c, const char *s)
{
    putn(c, s, strlen(s));
}

static void putf(chars *c, const char *fmt, ...) SAY_FORMAT(2, 3);

static void putf(chars *c, const char *fmt, ...)
{
    char fixed[512];
    va_list args;
    va_start(args, fmt);
    const int n = vsnprintf(fixed, sizeof fixed, fmt, args);
    va_end(args);
    if (n < 0) return;
    if ((size_t)n < sizeof fixed) {
        putn(c, fixed, (size_t)n);
        return;
    }
    char *whole = malloc((size_t)n + 1);
    if (!whole) return;
    va_start(args, fmt);
    vsnprintf(whole, (size_t)n + 1, fmt, args);
    va_end(args);
    putn(c, whole, (size_t)n);
    free(whole);
}

static void clear(chars *c)
{
    c->n = 0;
    if (c->s) c->s[0] = '\0';
}

static const char *of(const chars *c)
{
    return c->s ? c->s : "";
}

static char *copy_of(const char *s, const size_t n)
{
    char *copy = malloc(n + 1);
    if (!copy) return NULL;
    memcpy(copy, s, n);
    copy[n] = '\0';
    return copy;
}

// How many bytes of `s` are one whole UTF-8 character: 0 where they're none (a path in another code page)
static size_t utf8_at(const unsigned char *s, const size_t left)
{
    if (s[0] < 0x80) return 1;
    const size_t n = s[0] >= 0xF0 && s[0] < 0xF5 ? 4 : s[0] >= 0xE0 && s[0] < 0xF0 ? 3 : s[0] >= 0xC2 && s[0] < 0xE0 ? 2 : 0;
    if (!n || n > left) return 0;
    for (size_t i = 1; i < n; i++) {
        if ((s[i] & 0xC0) != 0x80) return 0;
    }
    // Overlong, a surrogate, or past the last character
    if ((s[0] == 0xE0 && s[1] < 0xA0) || (s[0] == 0xED && s[1] > 0x9F) || (s[0] == 0xF0 && s[1] < 0x90) || (s[0] == 0xF4 && s[1] > 0x8F)) return 0;
    return n;
}

static void put_json(chars *c, const char *s, const size_t n)
{
    putn(c, "\"", 1);
    for (size_t i = 0; i < n;) {
        const unsigned char at = (unsigned char)s[i];
        const size_t whole = utf8_at((const unsigned char *)s + i, n - i);
        if (at == '"' || at == '\\') putf(c, "\\%c", at);
        else if (at == '\n') put(c, "\\n");
        else if (at == '\t') put(c, "\\t");
        else if (at < 0x20 || at == 0x7F) putf(c, "\\u%04x", at);
        else if (!whole) put(c, "\xEF\xBF\xBD");
        else putn(c, s + i, whole);
        i += whole ? whole : 1;
    }
    putn(c, "\"", 1);
}

static void put_json_field(chars *c, const char *name, const char *value)
{
    putf(c, ",\"%s\":", name);
    put_json(c, value, strlen(value));
}

// ---------------------------------------------------------------------------
// Who says it, and how

static const char *program = "purrc";
static bool json;
static atomic_flag saying = ATOMIC_FLAG_INIT; // A build's steps are said by the threads that take them

static void lock(void)
{
    while (atomic_flag_test_and_set_explicit(&saying, memory_order_acquire)) { }
}

static void unlock(void)
{
    atomic_flag_clear_explicit(&saying, memory_order_release);
}

bool say_colored(void)
{
    static int enabled = -1;
    if (enabled >= 0) return enabled;
    enabled = 0;
    const char *off = getenv("NO_COLOR"); // no-color.org
    if (off && off[0]) return false;
#ifdef _WIN32
    const HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    DWORD mode;
    if (GetConsoleMode(err, &mode)) {
        enabled = (mode & ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0 ||
                  SetConsoleMode(err, mode | ENABLE_VIRTUAL_TERMINAL_PROCESSING) != 0;
    }
#else
    const char *term = getenv("TERM");
    enabled = isatty(STDERR_FILENO) && term && strcmp(term, "dumb") != 0;
#endif
    return enabled;
}

#define PLAIN "\x1b[0m"
#define BOLD "\x1b[1m"
#define DIM "\x1b[2m"
#define CYAN "\x1b[36m"

static const char *const kinds[] = {[SAY_ERROR] = "error", [SAY_WARNING] = "warning", [SAY_INFO] = "info"};
static const char *const kind_colors[] = {[SAY_ERROR] = "\x1b[1;31m", [SAY_WARNING] = "\x1b[1;33m", [SAY_INFO] = "\x1b[1;33m"};

// ---------------------------------------------------------------------------
// Paths

// Folders whose files are copies of another's (say_copied), each whole and with no slash at its end
static struct {
    char *copy, *of;
} *copied;
static int copied_count;

// The working directory, with no slash at its end ("" where the system won't say)
static const char *here(void)
{
    static char path[4096];
    static bool asked;
    if (!asked) {
        asked = true;
#ifdef _WIN32
        const DWORD n = GetCurrentDirectoryA(sizeof path, path);
        size_t length = n < sizeof path ? n : 0;
#else
        size_t length = getcwd(path, sizeof path) ? strlen(path) : 0;
#endif
        while (length > 0 && (path[length - 1] == '/' || path[length - 1] == '\\')) length--;
        path[length] = '\0';
    }
    return path;
}

static bool is_whole(const char *path)
{
    return path[0] == '/' || path[0] == '\\' || (isalpha((unsigned char)path[0]) && path[1] == ':');
}

static bool is_there(const char *path)
{
#ifdef _WIN32
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat s;
    return stat(path, &s) == 0;
#endif
}

// `base` and `path` as one path with forward slashes and no `.`, `..` or slash at its end
static char *joined(const char *base, const char *path)
{
    chars c = {0};
    if (*base) {
        put(&c, base);
        put(&c, "/");
    }
    put(&c, path);
    for (size_t i = 0; i < c.n; i++) {
        if (c.s[i] == '\\') c.s[i] = '/';
    }
    size_t root = 0; // What `..` can't go above: `/`, `C:/`, `//server/`
    if (c.n > 2 && c.s[1] == ':' && c.s[2] == '/') root = 3;
    else while (root < c.n && c.s[root] == '/') root++;
    size_t to = root;
    for (size_t i = root; i < c.n;) {
        size_t end = i;
        while (end < c.n && c.s[end] != '/') end++;
        const size_t n = end - i;
        if (n == 2 && c.s[i] == '.' && c.s[i + 1] == '.' && to > root && !(to >= root + 3 && strncmp(c.s + to - 3, "../", 3) == 0)) {
            to--; // Its slash, and the name before it
            while (to > root && c.s[to - 1] != '/') to--;
        } else if (n && !(n == 1 && c.s[i] == '.')) {
            memmove(c.s + to, c.s + i, n);
            to += n;
            c.s[to++] = '/';
        }
        i = end + 1;
    }
    if (to > root) to--;
    c.s[to] = '\0';
    return c.s;
}

static bool same_letter(char a, char b)
{
#ifdef _WIN32
    a = a == '\\' ? '/' : (char)tolower((unsigned char)a);
    b = b == '\\' ? '/' : (char)tolower((unsigned char)b);
#endif
    return a == b;
}

// What of `path` is in the folder `in`, or NULL
static const char *path_in(const char *path, const char *in)
{
    size_t n = 0;
    for (; in[n]; n++) {
        if (!path[n] || !same_letter(path[n], in[n])) return NULL;
    }
    return n && (path[n] == '/' || path[n] == '\\') ? path + n + 1 : NULL;
}

const char *say_shown_path(const char *path)
{
    const char *under = path_in(path, here());
    return under && *under ? under : path;
}

char *say_copy_of(const char *path)
{
    if (!copied_count) return NULL;
    char *whole = is_whole(path) ? joined("", path) : joined(here(), path);
    char *own = NULL;
    for (int i = 0; i < copied_count && !own; i++) {
        const char *under = path_in(whole, copied[i].copy);
        if (under) own = joined(copied[i].of, under);
    }
    free(whole);
    return own;
}

// A message's file as another program can open it: whole, and the one the developer wrote where it's a copy of that.
// One that's nowhere stays as it's said. Malloc'd.
static char *whole_path(const char *path)
{
    char *whole = NULL;
    if (is_whole(path)) whole = joined("", path);
    else {
        whole = joined(here(), path);
        if (!is_there(whole)) {
            free(whole);
            return joined("", path);
        }
    }
    char *own = say_copy_of(whole);
    if (own) free(whole);
    return own ? own : whole;
}

// `path` as text shows it: the same, unless it's a copy's. Malloc'd.
static char *shown_of(const char *path)
{
    char *own = say_copy_of(path);
    const char *shown = say_shown_path(own ? own : path);
    char *copy = copy_of(shown, strlen(shown));
    free(own);
    return copy;
}

// `text` with each place of a copy it names said as the file it's a copy of. Malloc'd.
static char *words_of(const char *text)
{
    chars out = {0};
    putn(&out, "", 0);
    for (const char *p = text; *p;) {
        const char *after = NULL;
        for (int i = 0; i < copied_count && !after; i++) {
            const char *const names[] = {copied[i].copy, say_shown_path(copied[i].copy)};
            for (int k = 0; k < 2 && !after; k++) {
                after = path_in(p, names[k]);
                if (!after) continue;
                put(&out, say_shown_path(copied[i].of));
                put(&out, "/");
            }
        }
        if (after) p = after;
        else putn(&out, p++, 1);
    }
    return out.s;
}

void say_program(const char *name)
{
    program = name;
}

void say_copied(const char *copy, const char *original)
{
    void *grown = realloc(copied, (size_t)(copied_count + 1) * sizeof *copied);
    if (!grown) return;
    copied = grown;
    copied[copied_count].copy = is_whole(copy) ? joined("", copy) : joined(here(), copy);
    copied[copied_count++].of = is_whole(original) ? joined("", original) : joined(here(), original);
}

// ---------------------------------------------------------------------------
// Messages. One is kept until whatever is said next, since its notes come after it: as text it's been printed by
// then, as JSON it's one line with its notes in it.

static struct {
    bool any, to_stdout, recorded;
    const char *by; // The thread that says it, whose notes are the ones that come after it
    say_severity severity;
    chars fields; // Its JSON, but for its notes and `shown`
    chars notes;  // Their texts, as JSON's strings with commas
    chars shown;  // What a terminal shows of it, with no colors
} now;
static _Thread_local char self; // Its address is this thread's own
static unsigned long warnings_count, errors_count;
static chars warnings; // Each as its JSON line (say_since)
static chars unsaid;   // What a program purr ran printed that is no message (say_output)

// The message's JSON line, whole
static void put_message(chars *line)
{
    put(line, of(&now.fields));
    if (now.notes.n) putf(line, ",\"notes\":[%s]", now.notes.s);
    size_t n = now.shown.n;
    while (n && now.shown.s[n - 1] == '\n') n--;
    put(line, ",\"shown\":");
    put_json(line, of(&now.shown), n);
    put(line, "}\n");
}

static void finish_message(void)
{
    if (!now.any) return;
    now.any = false;
    chars line = {0};
    if (json || now.recorded) put_message(&line);
    if (json) {
        fwrite(line.s, 1, line.n, stderr);
        fflush(stderr);
    }
    if (now.recorded) putn(&warnings, line.s, line.n);
    free(line.s);
}

static void finish_at_exit(void)
{
    finish_message();
}

void say_json(void)
{
    if (json) return;
    json = true;
    atexit(finish_at_exit);
}

bool say_is_json(void)
{
    return json;
}

// Whether `text` starts with a code of ours, `PUE0011: ` (docs' and an engine's pages name them), and how long it is
static size_t code_of(const char *text)
{
    size_t letters = 0, n;
    while (isupper((unsigned char)text[letters])) letters++;
    for (n = letters; isdigit((unsigned char)text[n]);) n++;
    return letters >= 2 && letters <= 4 && n - letters == 4 && text[n] == ':' && text[n + 1] == ' ' ? n : 0;
}

// Text, printed as it's said, and kept for the message
static void show(const char *colored, const char *plain)
{
    put(&now.shown, plain);
    if (json) return;
    fputs(colored, now.to_stdout ? stdout : stderr);
}

static void show_plain(const char *text)
{
    show(text, text);
}

static void show_in(const char *color, const char *text)
{
    if (json || !say_colored() || now.to_stdout) {
        show_plain(text);
        return;
    }
    fputs(color, stderr);
    show_plain(text);
    fputs(PLAIN, stderr);
}

// A new message, its place and text: how it starts as text is the caller's
static bool errors_alone, left_out; // say_errors_alone, and whether the last message was left out by it

void say_errors_alone(const bool on)
{
    lock();
    errors_alone = on;
    left_out = false;
    unlock();
}

static void begin_message(const say_severity severity, const say_place *at, const char *code, const size_t code_length, const char *text)
{
    finish_message();
    clear(&now.fields);
    clear(&now.notes);
    clear(&now.shown);
    now.any = true;
    now.by = &self;
    now.to_stdout = false;
    now.severity = severity;
    // An info with a place is about the code, as a warning is, and what's said again of a build that's kept has it too
    now.recorded = severity == SAY_WARNING || (severity == SAY_INFO && at && at->file);
    if (severity == SAY_WARNING) warnings_count++;
    if (severity == SAY_ERROR) errors_count++;
    putf(&now.fields, "{\"event\":\"message\",\"severity\":\"%s\"", kinds[severity]);
    if (code_length) {
        put(&now.fields, ",\"code\":");
        put_json(&now.fields, code, code_length);
    }
    if (at && at->file) {
        if (at->file[0] != '<') { // A text the compiler made, <purr-embed-events>, is no file
            char *whole = whole_path(at->file);
            put_json_field(&now.fields, "file", whole);
            free(whole);
        }
        if (at->line > 0) putf(&now.fields, ",\"line\":%d", at->line);
        if (at->line > 0 && at->column > 0) putf(&now.fields, ",\"column\":%d", at->column);
        if (at->element > 0) putf(&now.fields, ",\"element\":%d", at->element);
    }
    if (at && at->purr) {
        char *whole = whole_path(at->purr);
        put(&now.fields, ",\"purr\":{\"file\":");
        put_json(&now.fields, whole, strlen(whole));
        if (at->purr_line > 0) putf(&now.fields, ",\"line\":%d,\"column\":%d", at->purr_line, at->purr_column);
        put(&now.fields, "}");
        free(whole);
    }
    put_json_field(&now.fields, "text", text);
}

// The line a message is about, with a caret under its column in the color of what it's for
static void show_excerpt(const say_place *at, const char *color)
{
    const char *p = at->source;
    const char *end = at->source + at->source_length;
    if (at->source_length >= 3 && memcmp(p, "\xEF\xBB\xBF", 3) == 0) p += 3; // Byte-order mark
    for (int line = 1; line < at->line && p < end; p++) {
        if (*p == '\n') line++;
    }
    const char *line_end = p;
    while (line_end < end && *line_end != '\n' && *line_end != '\r') line_end++;
    put(&now.fields, ",\"source\":");
    put_json(&now.fields, p, (size_t)(line_end - p));
    chars c = {0};
    putf(&c, "%5d |", at->line);
    show_in(DIM, c.s);
    clear(&c);
    put(&c, " ");
    putn(&c, p, (size_t)(line_end - p));
    put(&c, "\n");
    show_plain(c.s);
    show_in(DIM, "      |");
    clear(&c);
    put(&c, " ");
    for (int i = 0; i < at->column - 1 && p + i < line_end; i++) putn(&c, p[i] == '\t' ? "\t" : " ", 1);
    show_plain(c.s);
    show_in(color, "^");
    show_plain("\n");
    free(c.s);
}

// How a message starts as text: its place, or who says it
static void show_place(const say_place *at, const char *otherwise)
{
    chars c = {0};
    if (at && at->file) {
        char *shown = shown_of(at->file);
        put(&c, shown);
        free(shown);
        if (at->element > 0) putf(&c, ":@%d", at->element);
        else if (at->line > 0 && at->brackets) putf(&c, "(%d,%d)", at->line, at->column);
        else if (at->line > 0) putf(&c, at->column > 0 ? ":%d:%d" : ":%d", at->line, at->column);
        put(&c, ":");
        show_in(BOLD, c.s);
        show_plain(" ");
    } else if (otherwise) {
        putf(&c, "%s: ", otherwise);
        show_plain(c.s);
    }
    free(c.s);
}

static void say_text(const say_severity severity, const say_place *at, const char *who, const bool kind, const char *text)
{
    lock();
    left_out = errors_alone && severity != SAY_ERROR;
    if (left_out) {
        unlock();
        return;
    }
    char *words = copied_count ? words_of(text) : NULL;
    if (words) text = words;
    const size_t code = code_of(text);
    begin_message(severity, at, text, code, text + (code ? code + 2 : 0));
    show_place(at, who);
    if (kind) {
        char named[16];
        snprintf(named, sizeof named, "%s:", kinds[severity]);
        show_in(kind_colors[severity], named);
        show_plain(" ");
    }
    show_in(at && (at->file || at->source) ? BOLD : "", text);
    show_plain("\n");
    if (at && at->source && at->line > 0) show_excerpt(at, kind_colors[severity]);
    free(words);
    unlock();
}

void say_at(const say_severity severity, const say_place *at, const char *text)
{
    say_text(severity, at, program, true, text);
}

static void note(const char *text, const char *indent)
{
    lock();
    if (left_out) {
        unlock();
        return;
    }
    char *words = copied_count ? words_of(text) : NULL;
    if (words) text = words;
    if (now.any && now.by == &self) {
        if (now.notes.n) put(&now.notes, ",");
        put_json(&now.notes, text, strlen(text));
    } else {
        begin_message(SAY_INFO, NULL, NULL, 0, text); // Something else was said since: one of its own, never lost
    }
    show_plain(indent);
    show_in(CYAN, "= note:");
    show_plain(" ");
    show_plain(text);
    show_plain("\n");
    free(words);
    unlock();
}

void say_note_under(const char *text)
{
    note(text, "      ");
}

// A message's text as the caller formats it, in `fixed` where it fits
#define FORMATTED(fmt, body)                                                   \
    do {                                                                       \
        chars text_ = {0};                                                     \
        va_list args_;                                                         \
        va_start(args_, fmt);                                                  \
        putv(&text_, fmt, args_);                                              \
        va_end(args_);                                                         \
        const char *text = of(&text_);                                         \
        body;                                                                  \
        free(text_.s);                                                         \
    } while (0)

// Not const: va_list is an array on some targets
static void putv(chars *c, const char *fmt, va_list args)
{
    va_list again;
    va_copy(again, args);
    const int n = vsnprintf(NULL, 0, fmt, args);
    if (n > 0) {
        char *whole = malloc((size_t)n + 1);
        if (whole) {
            vsnprintf(whole, (size_t)n + 1, fmt, again);
            putn(c, whole, (size_t)n);
            free(whole);
        }
    }
    va_end(again);
}

void say_error(const char *fmt, ...)
{
    FORMATTED(fmt, say_text(SAY_ERROR, NULL, program, false, text));
}

void say_warning(const char *fmt, ...)
{
    FORMATTED(fmt, say_text(SAY_WARNING, NULL, program, true, text));
}

void say_info(const char *fmt, ...)
{
    FORMATTED(fmt, say_text(SAY_INFO, NULL, program, false, text));
}

void say_cant_write(const char *path)
{
    say_error("can't write %s. Close any other program that has it open, and check that it isn't read-only, that its "
              "folder can be written to and that the disk has room", path);
}

void say_error_at(const char *file, const int line, const int column, const char *fmt, ...)
{
    const say_place at = {.file = file, .line = line, .column = column};
    FORMATTED(fmt, say_text(SAY_ERROR, &at, NULL, true, text));
}

void say_warning_at(const char *file, const int line, const int column, const char *fmt, ...)
{
    const say_place at = {.file = file, .line = line, .column = column};
    FORMATTED(fmt, say_text(SAY_WARNING, &at, NULL, true, text));
}

void say_info_at(const char *file, const int line, const int column, const char *fmt, ...)
{
    const say_place at = {.file = file, .line = line, .column = column};
    FORMATTED(fmt, say_text(SAY_INFO, &at, NULL, true, text));
}

void say_note(const char *fmt, ...)
{
    FORMATTED(fmt, note(text, "  "));
}

void say_refused(const char *code, const char *fmt, ...)
{
    chars text = {0};
    va_list args;
    va_start(args, fmt);
    putv(&text, fmt, args);
    va_end(args);
    lock();
    begin_message(SAY_ERROR, NULL, code, strlen(code), of(&text));
    now.to_stdout = !json;
    show_plain(code);
    show_plain(": ");
    show_plain(of(&text));
    show_plain("\n");
    unlock();
    free(text.s);
}

void say_done(const char *fmt, ...)
{
    chars text = {0};
    va_list args;
    va_start(args, fmt);
    putv(&text, fmt, args);
    va_end(args);
    lock();
    begin_message(SAY_INFO, NULL, NULL, 0, of(&text));
    now.to_stdout = !json;
    show_plain(program);
    show_plain(": ");
    show_plain(of(&text));
    show_plain("\n");
    unlock();
    free(text.s);
}

// ---------------------------------------------------------------------------
// How far a build is

static int64_t now_ms(void)
{
    struct timespec t;
    if (timespec_get(&t, TIME_UTC) != TIME_UTC) return 0;
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

void say_progress(const char *step, const char *detail, const int done, const int count, const char *text)
{
    lock();
    if (errors_alone) { // The steps are the ones it had
        unlock();
        return;
    }
    if (!json) {
        if (text) {
            finish_message();
            fprintf(stderr, "%s: %s\n", program, text);
            fflush(stderr);
        }
        unlock();
        return;
    }
    // A step's start is always said, and what it's at often enough to be watched: a build reads thousands of files
    static int64_t said_at;
    const int64_t at = now_ms();
    if ((detail || done > 0) && at - said_at < 100 && at >= said_at) {
        unlock();
        return;
    }
    said_at = at;
    if (now.by == &self) finish_message(); // Another thread's may have its notes to come
    chars line = {0};
    put(&line, "{\"event\":\"progress\"");
    put_json_field(&line, "step", step);
    if (detail && *detail) put_json_field(&line, "detail", detail);
    if (count > 0) putf(&line, ",\"done\":%d,\"of\":%d", done, count);
    put(&line, "}\n");
    fwrite(line.s, 1, line.n, stderr);
    fflush(stderr);
    free(line.s);
    unlock();
}

void say_plain(const char *fmt, ...)
{
    chars text = {0};
    va_list args;
    va_start(args, fmt);
    putv(&text, fmt, args);
    va_end(args);
    lock();
    begin_message(SAY_INFO, NULL, NULL, 0, of(&text));
    show_plain(of(&text));
    show_plain("\n");
    unlock();
    free(text.s);
}

// ---------------------------------------------------------------------------
// What a program purr ran printed

// A line of a compiler's or a linker's that starts a message: `<who>: [fatal ]error[ C123]: <text>`
typedef struct heard {
    const char *who, *text, *code;
    size_t who_length, code_length;
    say_severity severity;
    bool note;
} heard;

static bool hear(const char *line, const size_t length, heard *h)
{
    static const struct {
        const char *word;
        say_severity severity;
        bool note;
    } words[] = {{"fatal error", SAY_ERROR, false}, {"error", SAY_ERROR, false}, {"warning", SAY_WARNING, false},
                 {"remark", SAY_INFO, false}, {"note", SAY_INFO, true}};
    if (*line == ' ') return false; // The code a message shows under it
    for (size_t i = 0; i + 2 < length; i++) {
        if (line[i] != ':' || line[i + 1] != ' ') continue;
        const char *p = line + i + 2;
        const size_t left = length - i - 2;
        for (size_t w = 0; w < sizeof words / sizeof words[0]; w++) {
            const size_t n = strlen(words[w].word);
            if (left <= n || memcmp(p, words[w].word, n) != 0) continue;
            size_t end = n;
            const char *code = NULL;
            if (p[end] == ' ') { // `error CS0246: `
                const size_t from = ++end;
                while (end < left && isalnum((unsigned char)p[end])) end++;
                if (end == from || !isdigit((unsigned char)p[end - 1])) break;
                code = p + from;
            }
            if (end >= left || p[end] != ':') break;
            *h = (heard){.who = line, .who_length = i, .severity = words[w].severity, .note = words[w].note,
                         .code = code, .code_length = code ? (size_t)(p + end - code) : 0, .text = p + end + 1};
            while (*h->text == ' ') h->text++;
            return true;
        }
    }
    return false;
}

// `<file>:12:5`, `<file>:12` or `<file>(12,5)`: how long the file's name is, or 0 where it's no place but a program
static size_t place_in(const char *who, const size_t length, int *line, int *column)
{
    *line = *column = 0;
    size_t end = length;
    int numbers[2] = {0, 0}, count = 0;
    const bool brackets = length && who[length - 1] == ')';
    if (brackets) end--;
    while (end && count < 2) {
        size_t from = end;
        while (from && isdigit((unsigned char)who[from - 1])) from--;
        if (from == end || !from || end - from > 9) break;
        const char before = who[from - 1];
        if (before != (brackets ? count ? '(' : ',' : ':') && !(brackets && before == '(')) break;
        numbers[count++] = atoi(who + from);
        end = from - 1;
        if (before == '(') break;
    }
    if (!count || !end) return 0;
    *line = numbers[count - 1];
    *column = count == 2 ? numbers[0] : 0;
    return end;
}

void say_output(const char *said)
{
    if (!said || !*said) return;
    if (!json) {
        lock();
        finish_message();
        fputs(said, stderr);
        unlock();
        return;
    }
    lock();
    finish_message();
    chars before = {0}; // `In file included from`, which comes before the message it's about
    bool mine = false;  // A message of this text's is the one that's being said
    for (const char *line = said; *line;) {
        const char *end = strchr(line, '\n');
        const char *next = end ? end + 1 : line + strlen(line);
        size_t n = (size_t)((end ? end : next) - line);
        while (n && line[n - 1] == '\r') n--;
        char *own = copy_of(line, n);
        heard h;
        if (!own) break;
        const char *digits = own;
        while (isdigit((unsigned char)*digits)) digits++;
        if (digits != own && (strncmp(digits, " error", 6) == 0 || strncmp(digits, " warning", 8) == 0) && strstr(digits, "generated.")) {
            // clang's `2 warnings generated.`
        } else if (hear(own, n, &h)) {
            if (h.note && mine) {
                if (now.notes.n) put(&now.notes, ",");
                chars text = {0};
                putn(&text, h.who, h.who_length);
                putf(&text, ": %s", h.text);
                put_json(&now.notes, text.s, text.n);
                free(text.s);
            } else {
                int at_line, column;
                const size_t file = place_in(h.who, h.who_length, &at_line, &column);
                char *name = file ? copy_of(h.who, file) : NULL;
                const say_place at = {.file = name, .line = at_line, .column = column};
                // `[-Wunused-variable]` at the end of a warning is its code
                const size_t long_text = strlen(h.text);
                const char *flag = long_text && h.text[long_text - 1] == ']' ? strrchr(h.text, '[') : NULL;
                if (!h.code && flag && flag[1] == '-') {
                    h.code = flag + 1;
                    h.code_length = long_text - (size_t)(flag + 1 - h.text) - 1;
                }
                begin_message(h.severity, name ? &at : NULL, h.code, h.code_length, h.text);
                free(name);
                put(&now.shown, of(&before));
                clear(&before);
                mine = true;
            }
            put(&now.shown, own);
            put(&now.shown, "\n");
        } else if (strncmp(own, "In file included from ", 22) == 0) {
            put(&before, own);
            put(&before, "\n");
        } else {
            chars *to = mine ? &now.shown : &unsaid;
            put(to, own);
            put(to, "\n");
        }
        free(own);
        line = next;
    }
    put(&unsaid, of(&before));
    free(before.s);
    unlock();
}

// ---------------------------------------------------------------------------
// The end

static chars made, looked_at;

static void list(chars *c, const char *name, const char *value, const char *path)
{
    char *whole = is_whole(path) ? joined("", path) : joined(here(), path);
    put(c, c->n ? ",{\"file\":" : "{\"file\":");
    put_json(c, whole, strlen(whole));
    if (value) put_json_field(c, name, value);
    put(c, "}");
    free(whole);
}

void say_made(const char *kind, const char *file)
{
    if (json) list(&made, "kind", kind, file);
}

// The entries of looked_at by their hash: 0 for none
static uint64_t *read_once;
static size_t read_count, read_room;

static bool first_read(const char *entry, const size_t n)
{
    if (read_count * 2 >= read_room) {
        const size_t room = read_room ? read_room * 2 : 64;
        uint64_t *grown = calloc(room, sizeof *grown);
        if (!grown) say_fatal("out of memory");
        for (size_t i = 0; i < read_room; i++) {
            size_t at = (read_once[i] >> 32) & (room - 1);
            while (read_once[i] && grown[at]) at = (at + 1) & (room - 1);
            if (read_once[i]) grown[at] = read_once[i];
        }
        free(read_once);
        read_once = grown;
        read_room = room;
    }
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < n; i++) h = (h ^ (uint8_t)entry[i]) * 0x100000001B3ull;
    h |= 1;
    size_t at = (h >> 32) & (read_room - 1);
    for (; read_once[at]; at = (at + 1) & (read_room - 1)) if (read_once[at] == h) return false;
    read_once[at] = h;
    read_count++;
    return true;
}

void say_read(const char *path, const char *files)
{
    if (!json) return;
    chars one = {0};
    list(&one, "kinds", files, path);
    if (first_read(of(&one), one.n)) {
        if (looked_at.n) put(&looked_at, ",");
        put(&looked_at, of(&one));
    }
    free(one.s);
}

void say_end(const int result)
{
    if (!json) {
        lock();
        finish_message();
        unlock();
        return;
    }
    // Something purr ran failed in words nothing here knows, or none: said as they are, never nothing
    const char *words = of(&unsaid);
    while (*words == '\n') words++;
    if (result != 0 && !errors_count) {
        if (*words) say_error("this failed (exit code %d):\n%s", result, words);
        else say_error("this failed with exit code %d and gave no reason. Run the same command without `--messages json` in a "
                       "terminal, and report what it prints as a bug", result);
    }
    lock();
    finish_message();
    chars line = {0};
    putf(&line, "{\"event\":\"end\",\"result\":%d,\"errors\":%lu,\"warnings\":%lu,\"outputs\":[%s],\"reads\":[%s]}\n", result,
         errors_count, warnings_count, of(&made), of(&looked_at));
    fwrite(line.s, 1, line.n, stderr);
    fflush(stderr);
    free(line.s);
    unlock();
}

_Noreturn void say_fatal(const char *text)
{
    say_error("%s", text);
    say_end(1);
    exit(1);
}

// ---------------------------------------------------------------------------
// Warnings, kept

size_t say_so_far(void)
{
    lock();
    finish_message();
    unlock();
    return warnings.n;
}

char *say_since(const size_t so_far)
{
    lock();
    finish_message();
    char *copy = so_far <= warnings.n ? copy_of(of(&warnings) + so_far, warnings.n - so_far) : copy_of("", 0);
    unlock();
    return copy;
}

// A JSON string's text, from its first quote on. Ours alone (put_json's).
static void put_unquoted(chars *out, const char *p)
{
    for (p++; *p && *p != '"'; p++) {
        if (*p != '\\') {
            putn(out, p, 1);
            continue;
        }
        p++;
        unsigned code = 0;
        if (*p == 'n') putn(out, "\n", 1);
        else if (*p == 't') putn(out, "\t", 1);
        else if (*p == 'u' && sscanf(p + 1, "%4x", &code) == 1) {
            const char byte = (char)code;
            putn(out, &byte, 1);
            p += 4;
        } else if (*p) putn(out, p, 1);
        else break;
    }
}

void say_again(const char *kept)
{
    lock();
    finish_message();
    for (const char *line = kept; *line;) {
        const char *end = strchr(line, '\n');
        const size_t n = end ? (size_t)(end - line) + 1 : strlen(line);
        char *own = copy_of(line, n);
        if (!own) break;
        if (strstr(own, "\"severity\":\"warning\"")) warnings_count++;
        // `shown` is its last field, and a quote inside a text has a backslash before it
        const char *shown = strstr(own, ",\"shown\":\"");
        if (json) fputs(own, stderr);
        else if (shown) {
            chars text = {0};
            put_unquoted(&text, shown + 9);
            putn(&text, "\n", 1);
            fputs(of(&text), stderr);
            free(text.s);
        }
        putn(&warnings, own, n);
        free(own);
        line += n;
    }
    fflush(stderr);
    unlock();
}
