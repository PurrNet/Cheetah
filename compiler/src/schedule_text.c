#include "schedule_text.h"
#include "host_words.h"
#include "lines_map.h"
#include "say.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// The marked text, which is purrc's own from one step to the next and no tool's:
//
//   purr schedule 1
//   f <index> <game's 1, a package's 0> <path>       a source, a tab between each part
//   s <place> <kind> <name> <threads>                a system
//   v <place> <name>                                 a view
//   e <system's name> <place> <type's place> <type>  a change of another entity's component
//   u <place> <code's place> <code's name> <the reference> <hint>   a use of a reference nothing tested
//   =
//   the schedule's text, where a mark is START, a letter, its place, THEN, its words and END
//
// A place is <index>:<line>:<column>.
#define HEAD "purr schedule 1\n"
#define START '\x01'
#define THEN '\x02'
#define END '\x03'

static _Thread_local bool marking;

bool schedule_mark(const bool on)
{
    const bool was = marking;
    marking = on;
    return was;
}

static void put_at(sb *out, const loc written)
{
    const loc at = written.line > 0 ? diag_file_loc(written) : written; // A graph's, where its file has it
    sb_printf(out, "%d:%d:%d", at.line > 0 ? at.file : -1, at.line, at.col);
}

static void put_mark(sb *out, const char kind, const loc at, const str text)
{
    sb_printf(out, "%c%c", START, kind);
    put_at(out, at);
    sb_printf(out, "%c" STR_FMT "%c", THEN, STR_ARG(text), END);
}

void schedule_put_name(sb *out, const loc at, const str text)
{
    if (marking) put_mark(out, 'n', at, text);
    else sb_putn(out, text.ptr, (size_t)text.len);
}

static const char *base_name(const char *path)
{
    const char *name = path;
    for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') name = p + 1;
    return name;
}

void schedule_put_place(sb *out, const loc at)
{
    const source *src = diag_source(at.file);
    const char *name = src && src->path ? base_name(src->path) : "";
    sb text = {0};
    sb_printf(&text, "%s%s%d", name, *name ? ":" : "line ", at.line);
    if (marking) put_mark(out, 'p', at, (str){text.data, (int)text.len});
    else sb_put(out, text.data);
}

void schedule_put_line(sb *out, const loc at)
{
    char text[32];
    snprintf(text, sizeof text, "line %d", at.line);
    if (marking) put_mark(out, 'p', at, str_from(text));
    else sb_put(out, text);
}

void schedule_put_purr(sb *out, const loc of, const char *text)
{
    if (marking) put_mark(out, 'w', of, str_from(text));
    else sb_put(out, text);
}

void schedule_put_hints(sb *out, const char *name)
{
    if (marking) put_mark(out, 'h', (loc){0}, str_from(name));
}

void schedule_put_files(sb *facts)
{
    const int count = diag_source_count();
    for (int i = 0; i < count; i++) {
        const source *src = diag_source(i);
        if (src && src->path) sb_printf(facts, "f\t%d\t%d\t%s\n", i, src->package == NULL, src->path);
    }
}

void schedule_put_system(sb *facts, const loc at, const char *name, const char *kind, const char *threads)
{
    sb_put(facts, "s\t");
    put_at(facts, at);
    sb_printf(facts, "\t%s\t%s\t%s\n", kind, name, threads);
}

void schedule_put_view(sb *facts, const loc at, const char *name)
{
    sb_put(facts, "v\t");
    put_at(facts, at);
    sb_printf(facts, "\t%s\n", name);
}

void schedule_put_edit(sb *facts, const char *name, const loc at, const loc type_at, const char *type)
{
    sb_printf(facts, "e\t%s\t", name);
    put_at(facts, at);
    sb_put(facts, "\t");
    put_at(facts, type_at);
    sb_printf(facts, "\t%s\n", type);
}

void schedule_put_untested(sb *facts, const loc at, const loc code, const char *name, const char *named, const char *hint)
{
    sb_put(facts, "u\t");
    put_at(facts, at);
    sb_put(facts, "\t");
    put_at(facts, code);
    sb_printf(facts, "\t%s\t%s\t%s\n", name, named, hint);
}

void schedule_join(sb *out, const sb *facts, const sb *text)
{
    sb_put(out, HEAD);
    if (facts->data) sb_put(out, facts->data);
    sb_put(out, "=\n");
    if (text->data) sb_put(out, text->data);
}

// ---------------------------------------------------------------------------
// Read, and said in the developer's names

typedef struct made_file {
    const char *path;
    const char *own; // ...or the file it's a copy of, the one the developer wrote (say_copy_of)
    bool game; // Not a package's
    lines_map *map;
    diag_host host;
} made_file;

typedef struct made_place { // As a tool opens it: file NULL for none
    const char *file;
    int line, col;
} made_place;

typedef struct made_system {
    const char *name, *kind, *threads;
    const char *shown;
    made_place at;
    bool view;
    VEC(int) hints; // Of `made.hints`, those said of it
} made_system;

typedef struct made_hint {
    const char *id;      // "PCS0900"; "" for purrc's own
    bool asked;          // Only the schedule decides it: a compile of the C# alone didn't say it
    const char *message;
    made_place at;
    VEC(int) systems;    // Those the schedule keeps on one thread for it
} made_hint;

typedef struct made {
    VEC(made_file) files;
    diag_host host; // The game's: its first lowered file's
    VEC(made_system) systems; // ...and the views after them
    int *named, buckets;      // The systems by their names, a hash's: each one more than its index
    VEC(made_hint) hints;
    VEC(made_hint) mistakes; // A hint the C# alone said that the schedule contradicts
    sb *text, *json;
    sb plain;       // The JSON's span being made
    bool line_open; // ...and whether its line has a span already
    int head, stage; // The system whose stage line it is, by its index, and that stage: -1 for another line
} made;

static void put_json(sb *out, const char *s, const size_t n)
{
    sb_put(out, "\"");
    size_t from = 0;
    for (size_t i = 0; i < n; i++) {
        const unsigned char c = (unsigned char)s[i];
        if (c >= 0x20 && c != '"' && c != '\\') continue;
        sb_putn(out, s + from, i - from);
        from = i + 1;
        if (c < 0x20) sb_printf(out, "\\u%04x", c);
        else sb_printf(out, "\\%c", c);
    }
    sb_putn(out, s + from, n - from);
    sb_put(out, "\"");
}

static void put_json_place(sb *out, const made_place at)
{
    if (!at.file) return;
    sb_put(out, ", \"file\": ");
    put_json(out, at.file, strlen(at.file));
    sb_printf(out, ", \"line\": %d, \"column\": %d", at.line, at.col);
}

// One more span of the line. Text with no place joins what is before it.
static void put_span(made *m, const char *s, const size_t n, const made_place at, const char *tip)
{
    if (m->text) sb_putn(m->text, s, n);
    if (!m->json) return;
    if (!at.file && !tip) {
        sb_putn(&m->plain, s, n);
        return;
    }
    if (m->plain.len) {
        sb_put(m->json, m->line_open ? ", {\"text\": " : "{\"text\": ");
        put_json(m->json, m->plain.data, m->plain.len);
        sb_put(m->json, "}");
        m->plain.len = 0;
        m->line_open = true;
    }
    if (!n) return;
    sb_put(m->json, m->line_open ? ", {\"text\": " : "{\"text\": ");
    put_json(m->json, s, n);
    put_json_place(m->json, at);
    if (tip) {
        sb_put(m->json, ", \"tip\": ");
        put_json(m->json, tip, strlen(tip));
    }
    sb_put(m->json, "}");
    m->line_open = true;
}

static const made_file *made_file_of(const made *m, const loc at)
{
    return at.file >= 0 && at.file < m->files.count && m->files.items[at.file].path ? &m->files.items[at.file] : NULL;
}

// Where a line of the Purr is for the developer: in the code it was lowered from, or in the Purr where they wrote it.
// No place for what a front end or a package of purr's own wrote.
static made_place place_of(const made *m, const loc at)
{
    const made_file *f = at.line > 0 ? made_file_of(m, at) : NULL;
    if (!f) return (made_place){0};
    if (f->map && f->map->count) {
        const lines_place *from = lines_map_at(f->map, at.line);
        return from ? (made_place){from->file, from->line, from->col} : (made_place){0};
    }
    return f->game && f->path[0] != '<' ? (made_place){f->own, at.line, at.col} : (made_place){0};
}

// A declaration's name for the developer, and where it is written
static const char *name_of(const made *m, const loc at, const str purr, made_place *place)
{
    *place = place_of(m, at);
    const made_file *f = made_file_of(m, at);
    const char *host = NULL;
    const lines_name *named = f ? lines_map_name(f->map, purr, &host) : NULL;
    if (named) {
        if (named->at.file[0]) *place = (made_place){named->at.file, named->at.line, named->at.col};
        return host;
    }
    char *own = str_to_cstr(purr);
    if (m->host == DIAG_HOST_PURR || (f && f->game && !f->map)) return own;
    // A core type, or a front end's own component for one of the engine's
    char type[256];
    return host_type_of(m->host, own, type, sizeof type) ? str_to_cstr(str_from(type)) : own;
}

static void put_place_of(made *m, const loc at, const char *text, const size_t n)
{
    const made_file *f = made_file_of(m, at);
    const made_place place = place_of(m, at);
    if (!f || !f->map || !place.file) {
        put_span(m, text, n, place, NULL);
        return;
    }
    sb shown = {0};
    sb_printf(&shown, "%s:%d", base_name(place.file), place.line);
    put_span(m, shown.data, shown.len, place, NULL);
}

// The place in made.named of the system called `name`, or the free one it would have
static int *system_slot(const made *m, const char *name, const size_t n)
{
    uint32_t hash = 2166136261u;
    for (size_t i = 0; i < n; i++) hash = (hash ^ (unsigned char)name[i]) * 16777619u;
    for (uint32_t at = hash;; at++) {
        int *slot = &m->named[at & (uint32_t)(m->buckets - 1)];
        const char *its = *slot ? m->systems.items[*slot - 1].name : NULL;
        if (!its || (strlen(its) == n && memcmp(its, name, n) == 0)) return slot;
    }
}

static void name_systems(made *m)
{
    m->buckets = 16;
    while (m->buckets < m->systems.count * 2) m->buckets *= 2;
    m->named = arena_alloc(sizeof *m->named * (size_t)m->buckets);
    memset(m->named, 0, sizeof *m->named * (size_t)m->buckets);
    for (int i = 0; i < m->systems.count; i++) {
        const char *name = m->systems.items[i].name;
        int *slot = m->systems.items[i].view ? NULL : system_slot(m, name, strlen(name));
        if (slot && !*slot) *slot = i + 1;
    }
}

static int system_named(const made *m, const char *name, const size_t n)
{
    return *system_slot(m, name, n) - 1;
}

static void put_hints_of(made *m, const char *name)
{
    const int i = system_named(m, name, strlen(name));
    const made_system *s = i < 0 ? NULL : &m->systems.items[i];
    m->head = i;
    for (int k = 0; s && k < s->hints.count; k++) {
        const made_hint *hint = &m->hints.items[s->hints.items[k]];
        const char *before = k ? ", " : "   <- hint: ";
        put_span(m, before, strlen(before), (made_place){0}, NULL);
        sb shown = {0}, tip = {0};
        sb_printf(&shown, "%s:%d", base_name(hint->at.file), hint->at.line);
        sb_printf(&tip, "%s%s%s", hint->id, *hint->id ? ": " : "", hint->message);
        put_span(m, shown.data, shown.len, hint->at, tip.data);
    }
}

// The number `*text` starts with, and `*text` after it. False where it starts with none. (Not sscanf, which looks for the
// end of the text first: that is the rest of the whole schedule, for each name and each line in it.)
static bool read_number(const char **text, int *out)
{
    char *end = NULL;
    const long n = strtol(*text, &end, 10);
    if (end == *text) return false;
    *text = end;
    *out = (int)n;
    return true;
}

static loc read_at(const char *text)
{
    loc at = {.file = -1};
    const bool read = read_number(&text, &at.file) && *text++ == ':' && read_number(&text, &at.line) && *text++ == ':'
                      && read_number(&text, &at.col);
    return read ? at : (loc){.file = -1};
}

// Cuts `line` at its tabs into `parts`, the last with what is left: how many there are
static int cut(char *line, char **parts, const int most)
{
    int count = 0;
    for (char *p = line; p && count < most;) {
        parts[count++] = p;
        p = count < most ? strchr(p, '\t') : NULL;
        if (p) *p++ = 0;
    }
    return count;
}


#define ONE_THREAD "on one thread: "

static bool starts(const char *text, const char *with)
{
    return strncmp(text, with, strlen(with)) == 0;
}

// Whether a reason is the one a hint asks for: it begins with the words, where a `*` stands for any between two of them
static bool reason_is(const char *reason, const char *words)
{
    for (bool first = true;; first = false) {
        const size_t n = strcspn(words, "*");
        const char *part = str_to_cstr((str){.ptr = words, .len = (uint32_t)n});
        const char *at = first ? (starts(reason, part) ? reason : NULL) : strstr(reason, part);
        if (!at) return false;
        if (!words[n]) return true;
        reason = at + n;
        words += n + 1;
    }
}

static void add_hint(made *m, const made_hint hint)
{
    const int index = m->hints.count;
    vec_push(m->hints, hint);
    for (int i = 0; i < hint.systems.count; i++) {
        made_system *s = &m->systems.items[hint.systems.items[i]];
        vec_push(s->hints, index);
    }
}

// The hints a front end wrote beside its Purr (`<file>.purr.hints`), held to the schedule: what a line of the code
// costs its method is a claim about the whole game, which the front end made of one method. A line of the file is
// `asks` or `says`, the hint's id, its file, line and column, the methods it is about by their names in the Purr with
// commas between, the first words of the schedule's reason where it is true (a `*` for any between), and its message.
//   - One that asks is held where the schedule keeps one of its methods on one thread for that reason, and is said
//     nowhere else.
//   - One that says holds where the schedule names none of its methods, or keeps one of them on one thread. Where it
//     runs each of them across threads, or once, the front end's rule is wrong.
static void hold_hints(made *m, const char *purr_path)
{
    sb path = {0};
    sb_printf(&path, "%s.hints", purr_path);
    char *text = lines_read_whole(path.data);
    for (char *line = text; line && *line;) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *cr = strchr(line, '\r');
        if (cr) *cr = 0;
        char *p[8];
        const int count = cut(line, p, 8);
        line = next;
        const bool asks = strcmp(p[0], "asks") == 0;
        if (count != 8 || (!asks && strcmp(p[0], "says") != 0)) continue;
        made_hint hint = {.id = str_to_cstr(str_from(p[1])), .asked = asks, .message = str_to_cstr(str_from(p[7])),
                          .at = {str_to_cstr(str_from(p[2])), atoi(p[3]), atoi(p[4])}};
        int known = 0, contradicts = -1;
        for (const char *method = p[5]; *method;) {
            const size_t n = strcspn(method, ",");
            const int i = system_named(m, method, n);
            method += n + (method[n] == ',');
            if (i < 0) continue;
            known++;
            const char *threads = m->systems.items[i].threads;
            if (starts(threads, ONE_THREAD) && (!asks || reason_is(threads + strlen(ONE_THREAD), p[6]))) vec_push(hint.systems, i);
            else if (contradicts < 0) contradicts = i;
        }
        if (hint.systems.count || (!asks && !known)) {
            add_hint(m, hint);
        } else if (!asks) {
            vec_push(hint.systems, contradicts);
            vec_push(m->mistakes, hint);
        }
    }
    free(text);
}

// purrc's own hint, in the words of a host whose front end writes none: a change of another entity's component, by the
// line that makes it, where the component is a class of the game's, which can hear an event and make the change itself.
// Its id is one of the host's own codes, as the C# lowering's are PCS0904 to PCS0907.
static const char *edit_code(const diag_host host)
{
    switch (host) {
    case DIAG_HOST_GODOT: return "PGD0186";
    case DIAG_HOST_WEB: return "PTS0081";
    case DIAG_HOST_UNREAL: return "PUE0087";
    default: return "";
    }
}

static void hint_edit(made *m, char **p)
{
    const int system = system_named(m, p[1], strlen(p[1]));
    const loc type_at = read_at(p[3]);
    const made_file *f = made_file_of(m, type_at);
    if (system < 0 || !f || !f->map) return;
    made_place at = place_of(m, read_at(p[2])), type_place;
    const char *type = name_of(m, type_at, str_from(p[4]), &type_place);
    if (!at.file || !type_place.file) return;
    const bool graph = strstr(type_place.file, "PurrBlueprints") != NULL; // An Unreal Blueprint's, whose code is a graph
    const char *words = host_text_in(m->host, graph ? HW_THREAD_EDIT_GRAPH : HW_THREAD_EDIT);
    if (!words[0]) return;
    char message[1024];
    snprintf(message, sizeof message, words, type, m->systems.items[system].shown, type);
    made_hint hint = {.id = edit_code(m->host), .asked = true, .message = str_to_cstr(str_from(message)), .at = at};
    vec_push(hint.systems, system);
    add_hint(m, hint);
}

static void put_json_hints(made *m, const char *key, const bool mistakes)
{
    sb_printf(m->json, ",\n\"%s\": [", key);
    const int count = mistakes ? m->mistakes.count : m->hints.count;
    for (int i = 0; i < count; i++) {
        const made_hint *hint = mistakes ? &m->mistakes.items[i] : &m->hints.items[i];
        sb_printf(m->json, "%s{\"id\": \"%s\", \"asked\": %s", i ? ",\n" : "\n", hint->id, hint->asked ? "true" : "false");
        put_json_place(m->json, hint->at);
        sb_put(m->json, ", \"message\": ");
        put_json(m->json, hint->message, strlen(hint->message));
        for (int purr = 0; purr < 2; purr++) {
            sb_put(m->json, purr ? "], \"purr\": [" : ", \"methods\": [");
            for (int k = 0; k < hint->systems.count; k++) {
                const made_system *s = &m->systems.items[hint->systems.items[k]];
                const char *name = purr ? s->name : s->shown;
                if (k) sb_put(m->json, ", ");
                put_json(m->json, name, strlen(name));
            }
        }
        sb_put(m->json, "]");
        if (mistakes && hint->systems.count) { // What the schedule says of the first
            const made_system *s = &m->systems.items[hint->systems.items[0]];
            sb said = {0};
            sb_printf(&said, "%s%s%s", s->kind, *s->threads ? ": " : strcmp(s->kind, "(per entity)") == 0 ? ": across threads" : "", s->threads);
            sb_put(m->json, ", \"schedule\": ");
            put_json(m->json, said.data, said.len);
        }
        sb_put(m->json, "}");
    }
    sb_put(m->json, count ? "\n]" : "]");
}

// A number for the lines `from` to `to` of a file's text, by what is on each but the space around it, or 0 where it has
// no such lines. The C# analyzer works out the same of the code as it is typed (Lowering/UntestedUses.cs)
static uint32_t lines_mark(const char *text, const int from, const int to)
{
    if (!text || from < 1 || to < from) return 0;
    if (strncmp(text, "\xef\xbb\xbf", 3) == 0) text += 3;
    uint32_t mark = 2166136261u;
    for (int line = 1; line <= to; line++) {
        const char *end = text + strcspn(text, "\n"), *a = text, *b = end;
        while (a < b && (*a == ' ' || *a == '\t' || *a == '\r')) a++;
        while (b > a && (b[-1] == ' ' || b[-1] == '\t' || b[-1] == '\r')) b--;
        for (; line >= from && a <= b; a++) mark = (mark ^ (a == b ? '\n' : (unsigned char)*a)) * 16777619u;
        if (!*end && line < to) return 0;
        text = end + (*end != 0);
    }
    return mark ? mark : 1;
}

// The uses of a reference nothing tested, each where the developer wrote it (untested.h). `ide`, of a C# one: a line of
// the file an IDE's analysis is handed (Lowering/UntestedUses.cs), which says the hint while the method is as it was up to it
static void put_json_untested(made *m, char *const *lines, const int count)
{
    sb_put(m->json, ",\n\"untested\": [");
    bool any = false;
    const char *read = NULL; // The file `text` is of
    char *text = NULL;
    for (int i = 0; i < count; i++) {
        char *p[6];
        if (cut(lines[i], p, 6) != 6) continue;
        const made_place at = place_of(m, read_at(p[1]));
        if (!at.file) continue;
        made_place code_at;
        const char *code = name_of(m, read_at(p[2]), str_from(p[3]), &code_at);
        sb_put(m->json, any ? ",\n{\"name\": " : "\n{\"name\": ");
        any = true;
        put_json(m->json, p[4], strlen(p[4]));
        put_json_place(m->json, at);
        sb_put(m->json, ", \"method\": ");
        put_json(m->json, code, strlen(code));
        sb_printf(m->json, ", \"methodLine\": %d, \"message\": ", code_at.line);
        put_json(m->json, p[5], strlen(p[5]));
        if ((m->host == DIAG_HOST_UNITY || m->host == DIAG_HOST_GODOT_CSHARP) && code_at.file && strcmp(code_at.file, at.file) == 0) {
            if (!read || strcmp(read, at.file) != 0) {
                free(text);
                text = lines_read_whole(at.file);
                read = at.file;
            }
            const uint32_t mark = lines_mark(text, code_at.line, at.line);
            const char *dot = strrchr(code, '.');
            sb line = {0};
            sb_printf(&line, "untested\t%s\t%s\t%d\t%d\t%u\t%s\t%s", at.file, dot ? dot + 1 : code, code_at.line, at.line - code_at.line, mark, p[4], p[5]);
            if (mark) {
                sb_put(m->json, ", \"ide\": ");
                put_json(m->json, line.data, line.len);
            }
        }
        sb_put(m->json, "}");
    }
    free(text);
    sb_put(m->json, any ? "\n]" : "]");
}

static void put_json_systems(made *m)
{
    sb_put(m->json, ",\n\"systems\": [");
    for (int i = 0; i < m->systems.count; i++) {
        const made_system *s = &m->systems.items[i];
        sb_put(m->json, i ? ",\n{\"name\": " : "\n{\"name\": ");
        put_json(m->json, s->shown, strlen(s->shown));
        put_json_place(m->json, s->at);
        sb_put(m->json, ", \"purr\": ");
        put_json(m->json, s->name, strlen(s->name));
        sb_put(m->json, ", \"kind\": ");
        put_json(m->json, s->kind, strlen(s->kind));
        sb_put(m->json, ", \"threads\": ");
        put_json(m->json, s->threads, strlen(s->threads));
        sb_put(m->json, "}");
    }
    sb_put(m->json, m->systems.count ? "\n]" : "]");
}

static void end_line(made *m)
{
    if (m->text) sb_put(m->text, "\n");
    if (!m->json) return;
    if (m->plain.len) {
        sb_put(m->json, m->line_open ? ", {\"text\": " : "{\"text\": ");
        put_json(m->json, m->plain.data, m->plain.len);
        sb_put(m->json, "}");
        m->plain.len = 0;
    }
    m->line_open = false;
    sb_put(m->json, "]");
    if (m->head >= 0) sb_printf(m->json, ", \"system\": %d, \"stage\": %d", m->head, m->stage);
    sb_put(m->json, "}");
}

static void put_body(made *m, char *body)
{
    bool first = true;
    if (m->json) sb_put(m->json, "\"lines\": [");
    for (char *p = body; *p;) {
        if (m->json) sb_put(m->json, first ? "\n{\"spans\": [" : ",\n{\"spans\": [");
        first = false;
        m->head = -1;
        m->stage = 0;
        const char *number = p + 6;
        if (strncmp(p, "stage ", 6) != 0 || !read_number(&number, &m->stage)) m->stage = 0;
        while (*p && *p != '\n') {
            if (*p != START) {
                static const char ends[] = {START, '\n', 0};
                const size_t n = strcspn(p, ends);
                put_span(m, p, n, (made_place){0}, NULL);
                p += n;
                continue;
            }
            const char kind = p[1];
            char *then = strchr(p, THEN), *end = then ? strchr(then, END) : NULL;
            if (!end) return; // No text of schedule_join's
            const loc at = read_at(p + 2);
            const char *text = then + 1;
            const size_t n = (size_t)(end - text);
            *end = 0;
            p = end + 1;
            if (kind == 'n') {
                made_place place;
                const char *name = name_of(m, at, (str){text, (int)n}, &place);
                put_span(m, name, strlen(name), place, NULL);
            } else if (kind == 'p') {
                put_place_of(m, at, text, n);
            } else if (kind == 'h') {
                put_hints_of(m, text);
            } else if (!made_file_of(m, at) || !made_file_of(m, at)->map) { // 'w': Purr to write, for who writes Purr
                put_span(m, text, n, (made_place){0}, NULL);
            }
        }
        const bool ended = *p == '\n';
        if (ended) p++;
        else if (m->text) { // The text ends as it was given
            sb *text = m->text;
            m->text = NULL;
            end_line(m);
            m->text = text;
            break;
        }
        end_line(m);
    }
    if (m->json) sb_put(m->json, first ? "]" : "\n]");
}

static char *body_of(char *text)
{
    char *body = strncmp(text, HEAD, sizeof HEAD - 1) == 0 ? strstr(text, "\n=\n") : NULL;
    if (!body) return NULL;
    body[1] = 0;
    return body + 3;
}

bool schedule_made(const char *marked, sb *text, sb *json)
{
    char *copy = str_to_cstr(str_from(marked));
    char *body = body_of(copy);
    if (!body) return false;
    made m = {.text = text, .json = json};
    VEC(char *) edits = {0};
    VEC(char *) untested = {0};
    for (char *line = copy + sizeof HEAD - 1; *line;) {
        char *next = strchr(line, '\n');
        if (next) *next++ = 0;
        char *p[5];
        if (line[0] == 'f' && cut(line, p, 4) == 4) {
            const int index = atoi(p[1]);
            while (m.files.count <= index) vec_push(m.files, (made_file){0});
            made_file *f = &m.files.items[index];
            *f = (made_file){.path = p[3], .game = p[2][0] == '1', .map = lines_map_read(p[3])};
            char *own = say_copy_of(f->path);
            f->own = own ? str_to_cstr(str_from(own)) : f->path;
            free(own);
            f->host = lines_map_host(f->map, f->path);
            if (m.host == DIAG_HOST_PURR && f->map) m.host = f->host;
        } else if (line[0] == 's' && cut(line, p, 5) == 5) {
            made_system s = {.name = p[3], .kind = p[2], .threads = p[4]};
            s.shown = name_of(&m, read_at(p[1]), str_from(s.name), &s.at);
            vec_push(m.systems, s);
        } else if (line[0] == 'v' && cut(line, p, 3) == 3) {
            made_system s = {.name = p[2], .kind = "(a view)", .threads = "", .view = true};
            s.shown = name_of(&m, read_at(p[1]), str_from(s.name), &s.at);
            vec_push(m.systems, s);
        } else if (line[0] == 'e') {
            vec_push(edits, line);
        } else if (line[0] == 'u') {
            vec_push(untested, line);
        }
        if (!next) break;
        line = next;
    }
    name_systems(&m);
    for (int i = 0; i < m.files.count; i++) {
        if (m.files.items[i].map) hold_hints(&m, m.files.items[i].path);
    }
    for (int i = 0; i < edits.count; i++) {
        char *p[5];
        if (cut(edits.items[i], p, 5) == 5) hint_edit(&m, p);
    }
    if (json) sb_printf(json, "{\"format\": 1, \"host\": \"%s\",\n", diag_host_id(m.host));
    put_body(&m, body);
    if (json) {
        put_json_systems(&m);
        put_json_hints(&m, "hints", false);
        put_json_hints(&m, "mistakes", true);
        put_json_untested(&m, untested.items, untested.count);
        sb_put(json, "}\n");
    }
    for (int i = 0; i < m.files.count; i++) lines_map_free(m.files.items[i].map);
    return true;
}
