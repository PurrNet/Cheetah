#include "common.h"
#include "build_report.h"
#include "graph.h"
#include "host_words.h"
#include "lines_map.h"
#include "say.h"

#include <stdatomic.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#endif

// ---------------------------------------------------------------------------
// Memory

typedef struct arena_block {
    struct arena_block *next;
    size_t used;
    size_t cap;
    size_t dirty; // How much of it was given out once and taken back (arena_rewind): the rest is as calloc left it, zero
    _Alignas(16) char data[];
} arena_block;

static arena_block *arena_head;

// Other threads' blocks (arena_thread): each thread fills its own, with no lock but to list a new one, and all of
// them are let go of with the arena, by whoever resets it. A thread's last block is its own to forget.
static _Thread_local bool arena_other;
static _Thread_local arena_block *arena_mine;
static arena_block *arena_others;
static atomic_flag arena_listing = ATOMIC_FLAG_INIT;

// What lasts as long as the program (arena_keep): blocks of its own, listed apart from the arena's
static _Thread_local bool arena_keeping;
static arena_block *arena_kept;
static atomic_flag arena_keeping_lock = ATOMIC_FLAG_INIT;

void arena_keep(const bool keep)
{
    arena_keeping = keep;
}

static void *arena_alloc_kept(const size_t size)
{
    while (atomic_flag_test_and_set(&arena_keeping_lock)) {}
    if (!arena_kept || arena_kept->used + size > arena_kept->cap) {
        const size_t cap = size > 1u << 18 ? size : 1u << 18;
        arena_block *block = malloc(sizeof(arena_block) + cap);
        if (!block) {
            say_fatal("out of memory");
        }
        block->used = 0;
        block->cap = cap;
        block->next = arena_kept;
        arena_kept = block;
    }
    void *p = arena_kept->data + arena_kept->used;
    arena_kept->used += size;
    atomic_flag_clear(&arena_keeping_lock);
    memset(p, 0, size);
    return p;
}

void arena_thread(void)
{
    arena_other = true;
    arena_mine = NULL;
}

static void *arena_alloc_other(const size_t size)
{
    if (!arena_mine || arena_mine->used + size > arena_mine->cap) {
        const size_t cap = size > 1u << 20 ? size : 1u << 20;
        arena_block *block = malloc(sizeof(arena_block) + cap);
        if (!block) {
            say_fatal("out of memory");
        }
        block->used = 0;
        block->cap = cap;
        while (atomic_flag_test_and_set(&arena_listing)) {}
        block->next = arena_others;
        arena_others = block;
        atomic_flag_clear(&arena_listing);
        arena_mine = block;
    }
    void *p = arena_mine->data + arena_mine->used;
    arena_mine->used += size;
    memset(p, 0, size);
    return p;
}

void *arena_alloc(size_t size)
{
    size = (size + 15) & ~(size_t)15;
    if (arena_keeping) return arena_alloc_kept(size);
    if (arena_other) return arena_alloc_other(size);
    if (!arena_head || arena_head->used + size > arena_head->cap) {
        const size_t cap = size > 1u << 20 ? size : 1u << 20;
        arena_block *block = calloc(1, sizeof(arena_block) + cap); // The system's own zeroes, at this size: only what's used costs
        if (!block) {
            say_fatal("out of memory");
        }
        block->next = arena_head;
        block->cap = cap;
        arena_head = block;
    }
    char *p = arena_head->data + arena_head->used;
    if (arena_head->used < arena_head->dirty) memset(p, 0, size < arena_head->dirty - arena_head->used ? size : arena_head->dirty - arena_head->used);
    arena_head->used += size;
    return p;
}

static void sources_forget(void);

void arena_reset(void)
{
    sources_forget(); // They're the arena's: what's said next, before another compilation, has no file of the last one
    while (arena_head) {
        arena_block *next = arena_head->next;
        free(arena_head);
        arena_head = next;
    }
    while (arena_others) { // No other thread is at work when the arena is let go of
        arena_block *next = arena_others->next;
        free(arena_others);
        arena_others = next;
    }
}

void *arena_take(void)
{
    sources_forget();
    arena_block *all = arena_others; // No other thread is at work when the arena is let go of
    arena_others = NULL;
    if (arena_head) {
        arena_block *last = arena_head;
        while (last->next) last = last->next;
        last->next = all;
        all = arena_head;
        arena_head = NULL;
    }
    return all;
}

void arena_free_taken(void *blocks)
{
    for (arena_block *block = blocks; block;) {
        arena_block *next = block->next;
        free(block);
        block = next;
    }
}

arena_mark arena_checkpoint(void)
{
    return (arena_mark){arena_head, arena_head ? arena_head->used : 0};
}

void arena_rewind(const arena_mark mark)
{
    while (arena_head != mark.block) {
        arena_block *next = arena_head->next;
        free(arena_head);
        arena_head = next;
    }
    if (!arena_head) return;
    if (arena_head->dirty < arena_head->used) arena_head->dirty = arena_head->used;
    arena_head->used = mark.used;
}

void *vec_grow(void *items, const size_t old_cap, const size_t new_cap, const size_t elem_size)
{
    void *p = arena_alloc(new_cap * elem_size);
    if (items) memcpy(p, items, old_cap * elem_size);
    return p;
}

// ---------------------------------------------------------------------------
// Strings

str str_from(const char *cstr)
{
    return (str){cstr, (int)strlen(cstr)};
}

bool str_eq(const str a, const str b)
{
    // An empty str may have no pointer, which memcmp isn't to be given
    return a.len == b.len && (a.len == 0 || memcmp(a.ptr, b.ptr, (size_t)a.len) == 0);
}

bool str_starts_with_c(const str a, const char *prefix)
{
    const size_t n = strlen(prefix);
    return (size_t)a.len >= n && memcmp(a.ptr, prefix, n) == 0;
}

char *str_to_cstr(const str s)
{
    char *p = arena_alloc((size_t)s.len + 1);
    if (s.len) memcpy(p, s.ptr, (size_t)s.len); // An empty one may have no text at all
    return p;
}

void sb_putn(sb *b, const char *s, const size_t n)
{
    if (b->line == 0) b->line = 1;
    if (b->len + n + 1 > b->cap) {
        // Most builders hold a name or a line of code, so a new one takes
        // little: the arena never frees, and code that makes thousands would
        // otherwise take pages for a few bytes each.
        size_t cap = b->cap ? b->cap * 2 : 64;
        while (cap < b->len + n + 1) cap *= 2;
        b->data = vec_grow(b->data, b->cap, cap, 1);
        b->cap = cap;
    }
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
    for (size_t i = 0; i < n; i++) {
        if (s[i] == '\n') b->line++;
    }
}

void sb_put(sb *b, const char *s)
{
    sb_putn(b, s, strlen(s));
}

static void sb_put_number(sb *b, unsigned long long n, const bool negative)
{
    char digits[24];
    size_t at = sizeof digits;
    do digits[--at] = (char)('0' + n % 10u);
    while ((n /= 10u) != 0);
    if (negative) digits[--at] = '-';
    sb_putn(b, digits + at, sizeof digits - at);
}

// The formats generated code is made of (%s, %.*s, %d, %u, %c, %%), without the C library's printf, which takes several
// times as long: a big game's C is a million of them. False, with nothing written, for a format with another in it.
static bool sb_printf_plain(sb *b, const char *fmt, va_list args)
{
    const sb was = *b;
    if (!*fmt) sb_putn(b, "", 0);
    for (const char *p = fmt;;) {
        const char *from = p;
        while (*p && *p != '%') p++;
        if (p > from) sb_putn(b, from, (size_t)(p - from));
        if (!*p) return true;
        p++;
        if (*p == 's' || (p[0] == '.' && p[1] == '*' && p[2] == 's')) {
            const int most = *p == 's' ? -1 : va_arg(args, int);
            const char *text = va_arg(args, const char *);
            if (!text) text = most < 0 || most > 5 ? "(null)" : "";
            const char *end = most < 0 ? NULL : memchr(text, 0, (size_t)most);
            sb_putn(b, text, end ? (size_t)(end - text) : most < 0 ? strlen(text) : (size_t)most);
            p += *p == 's' ? 1 : 3;
        } else if (*p == 'd') {
            const int n = va_arg(args, int);
            sb_put_number(b, n < 0 ? 0ull - (unsigned long long)n : (unsigned long long)n, n < 0);
            p++;
        } else if (*p == 'u') {
            sb_put_number(b, va_arg(args, unsigned), false);
            p++;
        } else if (*p == 'c') {
            const char c = (char)va_arg(args, int);
            sb_putn(b, &c, 1);
            p++;
        } else if (*p == '%') {
            sb_putn(b, "%", 1);
            p++;
        } else {
            if (was.data) { // (What it had was copied to where it is now, if it grew)
                b->len = was.len;
                b->line = was.line;
                b->data[b->len] = '\0';
            } else {
                *b = was;
            }
            return false;
        }
    }
}

void sb_vprintf(sb *b, const char *fmt, va_list args)
{
    char stack[1024];
    va_list again;
    va_copy(again, args);
    const bool plain = sb_printf_plain(b, fmt, again);
    va_end(again);
    if (plain) return;
    va_copy(again, args);
    const int n = vsnprintf(stack, sizeof stack, fmt, again);
    va_end(again);
    if (n < 0) return;
    if ((size_t)n < sizeof stack) {
        sb_putn(b, stack, (size_t)n);
        return;
    }
    char *heap = malloc((size_t)n + 1);
    va_copy(again, args);
    vsnprintf(heap, (size_t)n + 1, fmt, again);
    va_end(again);
    sb_putn(b, heap, (size_t)n);
    free(heap);
}

void sb_printf(sb *b, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    sb_vprintf(b, fmt, args);
    va_end(args);
}

// ---------------------------------------------------------------------------
// Diagnostics

static const source **sources; // As many as the program has files: it grows
static int source_count;
static int source_room;
static int error_count;
static bool rule_broken; // By code a front end lowered (front_ends_mistake)
static unsigned long warnings_said; // Warnings and infos said by every compilation so far: diag_reset leaves it
static diag_sink sink;
static void *sink_user;
static diag_suggestion_sink suggestion_sink;
static void *suggestion_user;

// What was said since diag_reset, a hash of each diagnostic's place, kind and
// message: one the checker reaches twice (a prefab's values are checked on
// their own and again at each Spawn of it) is said once. Its notes and
// suggestions go with it (`muted` until the next one).
static uint64_t *said;
static int said_count, said_room;
static int said_earlier; // How many of them the compile before this one of the same program said, and this one hasn't
static bool muted;
static bool silent; // diag_silent
static bool held;   // diag_hold
static int noted_file = -1; // The file of the diagnostic its notes are of (host_names_in)

// With PURRC_TIMES set in the environment, says on stderr how long each phase
// of a compile took: the time since the last call, under `what`.
static compile_progress_sink progress_sink;

void compile_set_progress(compile_progress_sink receiver)
{
    progress_sink = receiver;
}

static compile_written_sink written_sink;

void compile_set_written(const compile_written_sink receiver)
{
    written_sink = receiver;
}

void compile_written(const char *path)
{
    if (written_sink) written_sink(path);
}

static compile_read_sink read_sink;

void compile_set_read(const compile_read_sink receiver)
{
    read_sink = receiver;
}

void compile_read(const char *path, const char *text, const size_t len)
{
    if (read_sink) read_sink(path, text, len);
}

static int progress_total, progress_done; // compile_progress_whole's

void compile_progress(const char *stage, const char *detail, const int completed, const int total)
{
    if (!progress_sink) return;
    if (progress_total > 0) progress_sink(stage, detail, progress_done, progress_total);
    else progress_sink(stage, detail, completed, total);
}

void compile_progress_whole(const int total)
{
    // The same count again (the game compiled again once build code has run) goes on from where it was
    if (total > 0 && total == progress_total) return;
    progress_total = total > 0 ? total : 0;
    progress_done = 0;
}

void compile_progress_reach(const int done)
{
    const int at = done < progress_total ? done : progress_total;
    if (at > progress_done) progress_done = at;
}

int compile_progress_total(void)
{
    return progress_total;
}

void diag_memory(const char *what)
{
    const char *set = getenv("PURRC_MEMORY");
    if (!set || !*set || *set == '0') return;
    const double mib = 1024.0 * 1024.0;
    size_t used = 0, workers = 0;
    for (const arena_block *b = arena_head; b; b = b->next) used += b->used;
    // Worker blocks stay live until arena_reset. Only the capacities are immutable.
    while (atomic_flag_test_and_set(&arena_listing)) {}
    for (const arena_block *b = arena_others; b; b = b->next) workers += b->cap;
    atomic_flag_clear(&arena_listing);
    char process[96] = "";
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters))
        snprintf(process, sizeof process, "  resident %8.1f MiB  peak %8.1f MiB", counters.WorkingSetSize / mib, counters.PeakWorkingSetSize / mib);
#endif
    say_plain("purrc memory: %-25s arena %8.1f MiB  workers %6.1f MiB%s", what, used / mib, workers / mib, process);
}

void diag_phase(const char *what)
{
    diag_memory(what ? what : "start");
    static int enabled = -1;
    static struct timespec last;
    if (enabled < 0) {
        const char *set = getenv("PURRC_TIMES");
        enabled = set && set[0] && set[0] != '0';
        timespec_get(&last, TIME_UTC);
    }
    // ...and for purr build --report (build_report.h), which keeps the phases by name
    if (!enabled && !build_report_current()) return;
    struct timespec now;
    timespec_get(&now, TIME_UTC);
    const double ms = (double)(now.tv_sec - last.tv_sec) * 1e3 + (double)(now.tv_nsec - last.tv_nsec) * 1e-6;
    if (what) build_report_phase(what, ms);
    if (what && enabled) say_plain("purrc: %-22s %9.1f ms", what, ms);
    last = now;
}

void diag_step(const char *what)
{
    if (what) diag_memory(what);
    static int enabled = -1;
    static struct timespec last;
    if (enabled < 0) {
        const char *set = getenv("PURRC_TIMES");
        enabled = set && set[0] && set[0] != '0';
    }
    if (!enabled) return;
    struct timespec now;
    timespec_get(&now, TIME_UTC);
    const double ms = (double)(now.tv_sec - last.tv_sec) * 1e3 + (double)(now.tv_nsec - last.tv_nsec) * 1e-6;
    if (what && (last.tv_sec || last.tv_nsec)) say_plain("purrc:   %-20s %9.1f ms", what, ms); // (The first only starts it)
    last = now;
}

static void lowered_forget(void);

static void sources_forget(void)
{
    lowered_forget();
    source_count = 0;
}

void diag_reset(void)
{
    sources_forget();
    error_count = 0;
    rule_broken = false;
    said_count = said_earlier = 0;
    muted = silent = held = false;
}

void diag_reset_again(void)
{
    const int earlier = said_count;
    diag_reset();
    said_count = said_earlier = earlier;
}

void diag_silent(const bool on)
{
    silent = on;
}

bool diag_hold(const bool hold)
{
    const bool was = held && silent;
    if (was) silent = false;
    held = hold;
    return was;
}

// Whether this diagnostic was said already; remembers it if not. `earlier`: by the compile before this one, and it's the
// first time here.
static bool said_before(const diag_severity severity, const loc at, const char *message, bool *earlier)
{
    uint64_t h = 1469598103934665603ull;
    const int place[4] = {(int)severity, at.file, at.line, at.col};
    for (size_t i = 0; i < sizeof place; i++) h = (h ^ ((const unsigned char *)place)[i]) * 1099511628211ull;
    for (const char *c = message; *c; c++) h = (h ^ (unsigned char)*c) * 1099511628211ull;
    for (int i = 0; i < said_count; i++) {
        if (said[i] != h) continue;
        *earlier = i < said_earlier;
        if (*earlier) { // Among this one's from here on
            said[i] = said[--said_earlier];
            said[said_earlier] = h;
        }
        return true;
    }
    if (said_count == said_room) {
        said_room = said_room ? said_room * 2 : 64;
        said = realloc(said, (size_t)said_room * sizeof *said);
        if (!said) {
            say_fatal("out of memory");
        }
    }
    said[said_count++] = h;
    return false;
}

void diag_add_source(source *src)
{
    if (source_count == source_room) {
        source_room = source_room ? source_room * 2 : 256;
        sources = realloc(sources, (size_t)source_room * sizeof *sources);
        if (!sources) {
            say_fatal("out of memory");
        }
    }
    src->file = source_count;
    sources[source_count++] = src;
}

const source *diag_source(const int file)
{
    return file >= 0 && file < source_count ? sources[file] : NULL;
}

int diag_source_count(void)
{
    return source_count;
}

void diag_set_sink(const diag_sink new_sink, void *user)
{
    sink = new_sink;
    sink_user = user;
}

void diag_set_suggestion_sink(const diag_suggestion_sink new_sink, void *user)
{
    suggestion_sink = new_sink;
    suggestion_user = user;
}

loc diag_file_loc(const loc at)
{
    const source *src = at.line > 0 ? diag_source(at.file) : NULL;
    if (!src || !src->graph || !src->graph->lowered) return at;
    const loc json = graph_json_at(src->graph, graph_id_at(src->graph, at));
    return json.line ? (loc){json.line, json.col, at.file} : (loc){1, 1, at.file};
}

// ---------------------------------------------------------------------------
// Purr lowered from a front end's code (Library/Purr/csharp/<assembly>.purr in a Unity project), which the developer
// never sees: what is said of a line of it is said at their line that wrote it, by the map the front end writes beside it
// (lines_map.h). Read once a compilation, at the first diagnostic of the file.

typedef struct lowered_file {
    int state; // 0 not looked at, 1 not lowered, 2 lowered
    lines_map *map;
    char *identities; // <assembly>.identities.json's text, read when a name is asked (NULL until then, "" for none)
    str *classes;     // The simulated classes' Purr names in it, read when one is asked for (diag_csharp_class)
    int class_count;
    bool classes_read;
} lowered_file;

static lowered_file *lowered_files;
static int lowered_room;

static unsigned char *file_hosts; // diag_host_of's, one more than each file's host; 0 not asked yet
static int file_hosts_room;

static void lowered_forget(void)
{
    free(file_hosts);
    file_hosts = NULL;
    file_hosts_room = 0;
    for (int i = 0; i < lowered_room; i++) {
        lines_map_free(lowered_files[i].map);
        free(lowered_files[i].identities);
        free(lowered_files[i].classes);
    }
    free(lowered_files);
    lowered_files = NULL;
    lowered_room = 0;
}

// The lowered code `file` is, or NULL for a file of Purr the developer wrote
static lowered_file *lowered_of(const int file)
{
    const source *src = diag_source(file);
    if (!src || !src->path || src->graph) return NULL;
    if (file >= lowered_room) {
        const int room = file + 16;
        lowered_file *grown = realloc(lowered_files, (size_t)room * sizeof *grown);
        if (!grown) return NULL;
        memset(grown + lowered_room, 0, (size_t)(room - lowered_room) * sizeof *grown);
        lowered_files = grown;
        lowered_room = room;
    }
    lowered_file *l = &lowered_files[file];
    if (l->state) return l->state == 2 ? l : NULL;
    l->state = 1;
    l->map = lines_map_read(src->path);
    if (!l->map) return NULL;
    l->state = 2;
    return l;
}

// The map's entry for `at`: its own, or the nearest before it. NULL where no code of the developer's wrote the line.
static const lines_place *lowered_entry_at(const loc at)
{
    const lowered_file *l = at.line > 0 ? lowered_of(at.file) : NULL;
    return l ? lines_map_at(l->map, at.line) : NULL;
}

diag_host diag_noted_host(void) { return diag_host_of((loc){.file = noted_file}); }

diag_host diag_host_of(const loc at)
{
    const source *src = diag_source(at.file);
    if (!src || !src->path || src->graph || at.file < 0) return DIAG_HOST_PURR;
    if (at.file >= file_hosts_room) {
        const int room = at.file + 16;
        unsigned char *grown = realloc(file_hosts, (size_t)room);
        if (!grown) return DIAG_HOST_PURR;
        memset(grown + file_hosts_room, 0, (size_t)(room - file_hosts_room));
        file_hosts = grown;
        file_hosts_room = room;
    }
    if (file_hosts[at.file]) return (diag_host)(file_hosts[at.file] - 1);
    const lowered_file *l = lowered_of(at.file);
    const diag_host host = lines_map_host(l ? l->map : NULL, src->path);
    file_hosts[at.file] = (unsigned char)(host + 1);
    return host;
}

diag_name diag_named(const loc at, const str purr)
{
    diag_name out = {0};
    const lowered_file *l = lowered_of(at.file);
    if (!l) return out;
    const lines_name *name = lines_map_name(l->map, purr, &out.name);
    const lines_place *from = name && name->at.file[0] ? &name->at : lowered_entry_at(at);
    if (from) {
        out.file = from->file;
        out.line = from->line;
        out.col = from->col;
    }
    return out;
}

bool diag_developers(const loc at)
{
    return !lowered_of(at.file) || lowered_entry_at(at);
}

bool diag_one_line(const loc a, const loc b)
{
    const lines_place *one = lowered_entry_at(a), *other = lowered_entry_at(b);
    return a.file == b.file && a.line != b.line && one && other && one->line == other->line && strcmp(one->file, other->file) == 0;
}

bool diag_one_place(const loc a, const loc b)
{
    return diag_one_line(a, b) && lowered_entry_at(a)->col == lowered_entry_at(b)->col;
}

bool diag_from_csharp(const loc at)
{
    return lowered_entry_at(at) != NULL;
}

bool diag_front_end_own(const loc at)
{
    return at.line > 0 && lowered_of(at.file) && !lowered_entry_at(at);
}

bool diag_from_package(const loc at)
{
    const lines_place *e = lowered_entry_at(at);
    return e && lines_path_packaged(e->file, diag_host_of(at));
}

// Whether `p` is at the JSON key `"key": "`, and where its string value starts
static const char *json_key(const char *p, const char *key)
{
    const size_t n = strlen(key);
    if (p[0] != '"' || strncmp(p + 1, key, n) != 0 || p[1 + n] != '"') return NULL;
    p += 2 + n;
    while (*p == ' ') p++;
    if (*p++ != ':') return NULL;
    while (*p == ' ') p++;
    return *p == '"' ? p + 1 : NULL;
}

// <assembly>.identities.json's text, beside the lowered Purr `at` is in: NULL where it's none
static const char *identities_of(const loc at)
{
    lowered_file *l = lowered_of(at.file);
    if (!l) return NULL;
    if (!l->identities) {
        // <assembly>.identities.json beside <assembly>.purr
        const char *path = diag_source(at.file)->path;
        const size_t n = strlen(path) - 5;
        char *name = malloc(n + 17);
        if (name) {
            memcpy(name, path, n);
            memcpy(name + n, ".identities.json", 17);
            l->identities = lines_read_whole(name);
            free(name);
        }
        if (!l->identities) l->identities = calloc(1, 1);
    }
    return l->identities;
}

// The value of `"key": "..."` in the entry `from` is in (up to its '}'), into `out`: false where it has none
static bool entry_string(const char *from, const char *key, char *out, const size_t room)
{
    for (const char *q = from; *q && *q != '}'; q++) {
        const char *value = json_key(q, key);
        if (!value) continue;
        const char *end = strchr(value, '"');
        if (!end) return false;
        snprintf(out, room, "%.*s", (int)(end - value), value);
        return true;
    }
    return false;
}

bool diag_csharp_class(const loc at, const str purr)
{
    if (!lowered_entry_at(at)) return false;
    lowered_file *l = lowered_of(at.file);
    const char *json = identities_of(at);
    if (!json) return false;
    if (!l->classes_read) {
        l->classes_read = true;
        // { "name": "Game.Walker", "class": "Game.Walker", ... }: a field's "name" has no "class" after it
        static const char name_key[] = "\"name\": \"", class_key[] = "\", \"class\": \"";
        for (const char *p = json; (p = strstr(p, name_key)) != NULL;) {
            p += sizeof name_key - 1;
            const char *end = strchr(p, '"');
            if (!end) break;
            if (strncmp(end, class_key, sizeof class_key - 1) == 0) {
                if (l->class_count % 64 == 0) {
                    str *grown = realloc(l->classes, (size_t)(l->class_count + 64) * sizeof *grown);
                    if (!grown) break;
                    l->classes = grown;
                }
                l->classes[l->class_count++] = (str){p, (int)(end - p)};
            }
            p = end;
        }
    }
    for (int i = 0; i < l->class_count; i++) {
        if (l->classes[i].len == purr.len && memcmp(l->classes[i].ptr, purr.ptr, (size_t)purr.len) == 0) return true;
    }
    return false;
}

bool diag_csharp_derives(const loc at, const str derived, const str base)
{
    const char *json = identities_of(at);
    if (!json || !json[0]) return false;
    char name[256];
    snprintf(name, sizeof name, STR_FMT, STR_ARG(derived));
    // { "name": "FlyerEnemy", "class": "FlyerEnemy", "base": "PlatformEnemy", ... }: up the bases, a few deep
    for (int depth = 0; depth < 16; depth++) {
        const char *entry = NULL;
        for (const char *p = json; *p && !entry; p++) {
            char own[256];
            const char *value = json_key(p, "name");
            if (value && entry_string(p, "name", own, sizeof own) && strcmp(own, name) == 0) entry = p;
        }
        char parent[256];
        if (!entry || !entry_string(entry, "base", parent, sizeof parent)) return false;
        if ((int)strlen(parent) == base.len && memcmp(parent, base.ptr, (size_t)base.len) == 0) return true;
        snprintf(name, sizeof name, "%s", parent);
    }
    return false;
}

bool diag_csharp_method(const loc at, const str purr, char *out, const size_t room)
{
    if (!room) return false;
    out[0] = 0;
    if (!lowered_entry_at(at)) return false;
    lowered_file *l = lowered_of(at.file);
    if (!identities_of(at)) return false;
    // { "class": "Game.Walker", ... "methods": [{ "purr": "Game.Walker_Walk", "method": "Walk", ... }] }: the
    // method whose Purr name is `purr` (or ends in "." and it), and the class before it
    const char *cls = NULL;
    for (const char *p = l->identities; *p; p++) {
        const char *value = json_key(p, "class");
        if (value) {
            cls = value;
            continue;
        }
        value = json_key(p, "purr");
        if (!value || !cls) continue;
        const char *end = strchr(value, '"');
        if (!end) break;
        const int len = (int)(end - value);
        if (!(len == purr.len || (len > purr.len && value[len - purr.len - 1] == '.'))
            || memcmp(end - purr.len, purr.ptr, (size_t)purr.len) != 0) continue;
        const char *method = NULL;
        for (const char *q = end; *q && *q != '}' && !method; q++) method = json_key(q, "method");
        if (!method) return false;
        const char *cls_end = strchr(cls, '"');
        const char *method_end = strchr(method, '"');
        if (!cls_end || !method_end) return false;
        // The class by its own name, as the C# writes it in its file
        const char *short_cls = cls;
        for (const char *c = cls; c < cls_end; c++) {
            if (*c == '.') short_cls = c + 1;
        }
        snprintf(out, room, "%.*s.%.*s", (int)(cls_end - short_cls), short_cls, (int)(method_end - method), method);
        // A class in another is `Outer+Inner` in metadata, and `Outer.Inner` in C#
        for (char *c = out; *c; c++) {
            if (*c == '+') *c = '.';
        }
        return true;
    }
    return false;
}

static void to_sink(const diag_severity severity, const loc at, const char *message)
{
    sink(sink_user, severity, at, message);
}

// Where a message is, as say.h's: at the code a front end lowered where a map says it's that (`Assets/Spawner.cs(6,18)`,
// as Unity's Console links a C# compiler's; the Purr it was lowered to is no line the developer wrote), else at the file
// itself. `path` and `text` are what the place borrows, to free once it's
// said.
typedef struct placed {
    say_place at;
    char *path, *text;
} placed;

static placed place_of(const loc at)
{
    placed p = {0};
    const source *src = diag_source(at.file);
    if (!src) return p;
    const lines_place *e = lowered_entry_at(at);
    if (e) {
        p.path = lines_map_path(lowered_of(at.file)->map, e);
        p.text = p.path ? lines_read_whole(p.path) : NULL;
        p.at = (say_place){.file = p.path ? p.path : e->file, .line = e->line, .column = e->col, .brackets = true, .source = p.text,
                           .source_length = p.text ? strlen(p.text) : 0, .purr = src->path, .purr_line = at.line,
                           .purr_column = at.col};
        return p;
    }
    // A graph's: the element it's about, by its id
    const int element = src->graph && at.line > 0
                            ? (src->graph->lowered ? graph_id_at(src->graph, at) : graph_id_at_json(src->graph, at)) : 0;
    p.at = (say_place){.file = src->path, .line = at.line, .column = at.col, .element = element,
                       .source = at.line > 0 && src->len ? src->text : NULL, .source_length = src->len};
    return p;
}

static void report(const loc at, const diag_severity severity, const char *message)
{
    placed p = place_of(at);
    say_at(severity == DIAG_ERROR ? SAY_ERROR : severity == DIAG_WARNING ? SAY_WARNING : SAY_INFO, &p.at, message);
    free(p.path);
    free(p.text);
}

// `message` with each 'name' its file's map names (a `name` line) as the front end has it: Godot's
// 'Scorer._on_round_over' for the lowering's 'Scorer__on_round_over'. Malloc'd, or NULL where nothing is named so.
static char *host_names_in(const int file, const char *message)
{
    const lowered_file *l = file >= 0 ? lowered_of(file) : NULL;
    if (!l || !l->map->name_count || !strchr(message, '\'')) return NULL;
    sb out = {0};
    bool changed = false;
    for (const char *p = message; *p;) {
        const char *close = *p == '\'' ? strchr(p + 1, '\'') : NULL;
        const char *named = NULL;
        if (close) (void)lines_map_name(l->map, (str){p + 1, (int)(close - p - 1)}, &named);
        if (named) {
            sb_printf(&out, "'%s'", named);
            changed = true;
            p = close + 1;
        } else {
            sb_putn(&out, p, 1);
            p++;
        }
    }
    if (!changed) return NULL; // (a builder's text is the arena's)
    char *copy = malloc(out.len + 1);
    if (copy) memcpy(copy, out.data, out.len + 1);
    return copy;
}

// `message` as the front end that wrote `file` says it: its names, and the language's types and math (host_words.h).
// `fixed` is the caller's own room, not to free.
static char *in_host_words(const int file, char *message, const char *fixed)
{
    char *named = host_names_in(file, message);
    if (named) {
        if (message != fixed) free(message);
        message = named;
    }
    char *said = host_language(diag_host_of((loc){1, 1, file}), message);
    if (!said) return message;
    if (message != fixed) free(message);
    return said;
}

// A function made for the calls of another `at` an entity (given.inc) goes by that one's name: 'Hit' for 'purrAt_Hit'
static void name_called(char *message)
{
    char *to = message;
    for (const char *p = message; *p; *to++ = *p++) {
        if (*p != 'p' || (p > message && (isalnum((unsigned char)p[-1]) || p[-1] == '_'))) continue;
        const char *end = strncmp(p, "purrAt", 6) == 0 ? p + 6 : strncmp(p, "purrWhere", 9) == 0 ? p + 9 : NULL;
        while (end && isalnum((unsigned char)*end)) end++;
        if (end && *end == '_' && end[1]) p = end + 1;
    }
    *to = '\0';
}

// A diagnostic's message, in `fixed` where it fits, else malloc'd. Not const: va_list is an array on some targets.
static char *message_of(char *fixed, const size_t room, const char *fmt, va_list args)
{
    va_list again;
    va_copy(again, args);
    const int n = vsnprintf(fixed, room, fmt, args);
    char *message = fixed;
    if (n >= 0 && (size_t)n >= room) {
        message = malloc((size_t)n + 1u);
        if (message) vsnprintf(message, (size_t)n + 1u, fmt, again);
        else message = fixed;
    }
    va_end(again);
    name_called(message);
    return message;
}

typedef enum said_when { SAID_ALREADY, SAID_EARLIER, SAID_NOW } said_when;

// Says a diagnostic, unless it was said already, with its notes muted then.
static said_when diagnose(const diag_severity severity, const loc at, const char *fmt, va_list args)
{
    char fixed[1024];
    char *message = message_of(fixed, sizeof fixed, fmt, args);
    noted_file = at.file;
    message = in_host_words(at.file, message, fixed);
    bool earlier = false;
    muted = said_before(severity, at, message, &earlier);
    if (!muted) {
        if (sink) to_sink(severity, at, message);
        else report(at, severity, message);
    }
    if (message != fixed) free(message);
    return !muted ? SAID_NOW : earlier ? SAID_EARLIER : SAID_ALREADY;
}

// Whether an error isn't to be said, and its notes with it. Purr's own text has no mistake by itself: one after another
// error only echoes it (a game's own WebRequest)
static bool unsaid(const loc at)
{
    silent |= held;
    const source *src = error_count > 0 && !silent ? diag_source(at.file) : NULL;
    const bool echoes = src && src->path && strncmp(src->path, "<purr", 5) == 0;
    if (!silent && !echoes) return false;
    error_count += silent; // (diag_silent)
    return muted = true;
}

// The line `p` begins, with no space around it
static str line_of(const char *p, const char *stop)
{
    const char *end = p;
    while (end < stop && *end != '\n') end++;
    while (p < end && isspace((unsigned char)*p)) p++;
    while (end > p && isspace((unsigned char)end[-1])) end--;
    return (str){p, (int)(end - p)};
}

// Says `message` once for each line of the developer's, wherever in its Purr it's found, or with `each` once for each
// place in it: true where that's now
static bool said_of_line(const loc at, const char *message, const bool each)
{
    const lines_place *e = lowered_entry_at(at);
    char where[1200];
    snprintf(where, sizeof where, "%s\t%d\t%d\t%s", e ? e->file : "", e ? e->line : 0, e && each ? e->col : 0, message);
    noted_file = at.file;
    bool earlier = false;
    if (said_before(DIAG_ERROR, (loc){e ? 0 : at.line, 0, at.file}, where, &earlier)) {
        error_count += earlier;
        return false;
    }
    if (sink) to_sink(DIAG_ERROR, at, message);
    else report(at, DIAG_ERROR, message);
    error_count++;
    return true;
}

static void note_as_is(const char *text)
{
    if (sink) to_sink(DIAG_NOTE, (loc){0, 0, 0}, text);
    else say_note_under(text);
}

// `message`, purrc's of Purr that isn't right, where a front end wrote it: said as a line it didn't expect. What the
// Purr is and what's wrong with it is for the report, and the developer's line is where to go around it. Nothing once their
// code breaks a rule, which is theirs to fix first: what has no prefab, or a name that's hidden, is wrong again wherever it's used.
static void front_ends_mistake(const loc at, const char *message)
{
    if (rule_broken) {
        error_count++; // Said or not, what it's of has one (diag_error_count)
        muted = true;
        return;
    }
    const bool said_now = said_of_line(at, "PUR0002: Unexpected line. Write it another way, and please report it with the text below.", false);
    if (said_now) {
        const source *src = diag_source(at.file);
        const char *p = src->text, *stop = p ? p + src->len : p;
        for (int k = 1; k < at.line && p < stop; p++) k += *p == '\n';
        const str purr = line_of(p, stop);
        char text[2048]; // As Purr has it: in no host's words
        snprintf(text, sizeof text, "%s:%d:%d: %s", say_shown_path(src->path), at.line, at.col, message);
        note_as_is(text);
        snprintf(text, sizeof text, "its Purr: " STR_FMT, STR_ARG(purr));
        note_as_is(text);
    } else error_count++;
    muted = true; // What else is said of it is how to write Purr
}

int diag_lost_lines(const int file)
{
    const source *src = diag_source(file);
    if (!src || !src->text || !strstr(src->text, DIAG_LOST)) return 0; // (with no line map, it's said of the Purr)
    int lost = 0, line = 1;
    for (const char *p = src->text, *stop = p + src->len; p < stop; line++) {
        const char *end = memchr(p, '\n', (size_t)(stop - p));
        const char *next = end ? end + 1 : stop;
        if (str_eq_c(line_of(p, stop), DIAG_LOST)) {
            const loc at = {line, 1, file};
            said_of_line(at, "PUR0001: Unexpected line. Write it another way, and please report it.", true);
            lost++;
        }
        p = next;
    }
    return lost;
}

bool diag_said_read(const loc at, const str name)
{
    const source *src = diag_source(at.file);
    if (!src || !src->text || !strstr(src->text, DIAG_READ)) return false;
    const int mark = (int)strlen(DIAG_READ);
    bool read = false;
    int line = 1;
    for (const char *p = src->text, *stop = p + src->len; p < stop; line++) {
        const str text = line_of(p, stop);
        if (text.len == 0) { // Front ends leave a line empty between two functions, and none inside one
            if (line > at.line) break;
            read = false;
        } else if (text.len > mark && memcmp(text.ptr, DIAG_READ, (size_t)mark) == 0) {
            for (int i = mark, end; i < text.len; i = end + 1) {
                for (end = i; end < text.len && text.ptr[end] != ' ';) end++;
                read = read || str_eq((str){text.ptr + i, end - i}, name);
            }
        }
        const char *end = memchr(p, '\n', (size_t)(stop - p));
        p = end ? end + 1 : stop;
    }
    return read;
}

void diag_error_purr(const loc at, const char *fmt, ...)
{
    if (unsaid(at)) return;
    va_list args;
    va_start(args, fmt);
    if (at.line > 0 && lowered_of(at.file)) {
        char fixed[1024];
        char *message = message_of(fixed, sizeof fixed, fmt, args);
        front_ends_mistake(at, message);
        if (message != fixed) free(message);
    } else if (diagnose(DIAG_ERROR, at, fmt, args) != SAID_ALREADY) error_count++;
    va_end(args);
}

void diag_error_rule(const loc at, const char *fmt, ...)
{
    if (unsaid(at)) return;
    va_list args;
    va_start(args, fmt);
    if (diagnose(DIAG_ERROR, at, fmt, args) != SAID_ALREADY) {
        error_count++;
        rule_broken |= at.line > 0 && lowered_of(at.file);
    }
    va_end(args);
}

static bool quiet_warnings; // diag_quiet_warnings

bool diag_quiet_warnings(const bool quiet)
{
    const bool was = quiet_warnings;
    quiet_warnings = quiet;
    return was;
}

void diag_warning(const loc at, const char *fmt, ...)
{
    if (quiet_warnings || silent) {
        muted = true; // Its notes too
        return;
    }
    va_list args;
    va_start(args, fmt);
    if (diagnose(DIAG_WARNING, at, fmt, args) == SAID_NOW) warnings_said++;
    va_end(args);
}

void diag_info(const loc at, const char *fmt, ...)
{
    if (quiet_warnings || silent) {
        muted = true;
        return;
    }
    va_list args;
    va_start(args, fmt);
    if (diagnose(DIAG_INFO, at, fmt, args) == SAID_NOW) warnings_said++;
    va_end(args);
}

unsigned long diag_warnings_said(void)
{
    return warnings_said;
}

// Not const: va_list is an array on some targets, and vfprintf takes it as is.
static void note(const loc at, const char *fmt, va_list args)
{
    if (muted) return; // The diagnostic's said already, with its notes
    char fixed[1024];
    char *message = message_of(fixed, sizeof fixed, fmt, args);
    message = in_host_words(at.line > 0 ? at.file : noted_file, message, fixed);
    if (sink) to_sink(DIAG_NOTE, at, message);
    else say_note_under(message);
    if (message != fixed) free(message);
}

void diag_note(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    note((loc){0, 0, 0}, fmt, args);
    va_end(args);
}

void diag_note_purr(const char *fmt, ...)
{
    if (lowered_of(noted_file)) return;
    va_list args;
    va_start(args, fmt);
    note((loc){0, 0, 0}, fmt, args);
    va_end(args);
}

void diag_note_at(const loc at, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    note(at, fmt, args);
    va_end(args);
}

int diag_error_count(void)
{
    return error_count;
}

// ---------------------------------------------------------------------------
// Suggestions

suggestion suggest_start(const str wrong)
{
    return (suggestion){wrong, {NULL, 0}, 1 << 30, {NULL, 0}, 2};
}

static char lower(const char c)
{
    return c >= 'A' && c <= 'Z' ? (char)(c - 'A' + 'a') : c;
}

static bool upper_or_digit(const char c)
{
    return (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

// Where `wrong` is a whole word of `candidate`, ignoring case: 0 when it's the
// first word (`right` of rightArrow), 1 when it's a later one (`shift` of
// leftShift, `up` of pageUp), 2 when it's neither. A word starts the name, or
// starts at a capital or after a '_', and ends at the name's end, a capital,
// a digit or a '_'.
static int word_rank(const str wrong, const str candidate)
{
    if (wrong.len < 2 || candidate.len <= wrong.len) return 2;
    for (int at = 0; at + wrong.len <= candidate.len; at++) {
        if (at > 0 && !upper_or_digit(candidate.ptr[at]) && candidate.ptr[at - 1] != '_') continue;
        bool same = true;
        for (int i = 0; i < wrong.len && same; i++) same = lower(candidate.ptr[at + i]) == lower(wrong.ptr[i]);
        if (!same) continue;
        const int end = at + wrong.len;
        if (end < candidate.len && !upper_or_digit(candidate.ptr[end]) && candidate.ptr[end] != '_') continue;
        return at == 0 ? 0 : 1;
    }
    return 2;
}

// Edits (insert, delete, replace, swap two neighbors) between two names,
// ignoring case. Names are short, so the table fits on the stack.
static int distance(const str a, const str b)
{
    enum { MAX = 64 };
    if (a.len >= MAX || b.len >= MAX) return 1 << 30;
    int d[MAX][MAX];
    for (int i = 0; i <= a.len; i++) d[i][0] = i;
    for (int j = 0; j <= b.len; j++) d[0][j] = j;
    for (int i = 1; i <= a.len; i++) {
        for (int j = 1; j <= b.len; j++) {
            const int cost = lower(a.ptr[i - 1]) != lower(b.ptr[j - 1]);
            int best = d[i - 1][j - 1] + cost;
            if (d[i - 1][j] + 1 < best) best = d[i - 1][j] + 1;
            if (d[i][j - 1] + 1 < best) best = d[i][j - 1] + 1;
            if (i > 1 && j > 1 && lower(a.ptr[i - 1]) == lower(b.ptr[j - 2]) && lower(a.ptr[i - 2]) == lower(b.ptr[j - 1])
                && d[i - 2][j - 2] + 1 < best) {
                best = d[i - 2][j - 2] + 1;
            }
            d[i][j] = best;
        }
    }
    return d[a.len][b.len];
}

void suggest_consider(suggestion *s, const str candidate)
{
    if (candidate.len == 0 || str_eq(candidate, s->wrong)) return;
    const int d = distance(s->wrong, candidate);
    if (d < s->distance) {
        s->distance = d;
        s->best = candidate;
    }
    const int rank = word_rank(s->wrong, candidate);
    if (rank < s->word_rank) {
        s->word_rank = rank;
        s->word = candidate;
    }
}

void suggest_consider_c(suggestion *s, const char *candidate)
{
    suggest_consider(s, str_from(candidate));
}

bool suggest_close(const suggestion *s)
{
    // One typo in a short name, two in a longer one. Beyond that it's a guess.
    const int allowed = s->wrong.len <= 4 ? 1 : 2;
    return s->best.len > 0 && s->distance <= allowed;
}

void suggest_note(const suggestion *s)
{
    // A close name, unless it's shorter and a word of another fits: `up` is
    // upArrow, not u.
    const bool word = s->word.len > 0 && (!suggest_close(s) || s->best.len < s->wrong.len);
    const str meant = word ? s->word : suggest_close(s) ? s->best : (str){NULL, 0};
    if (meant.len == 0) return;
    diag_note("did you mean '" STR_FMT "'?", STR_ARG(meant));
    if (suggestion_sink && !muted) suggestion_sink(suggestion_user, s->wrong, meant);
}

void suggest_replacement(const str wrong, const char *instead)
{
    if (suggestion_sink && !muted) suggestion_sink(suggestion_user, wrong, str_from(instead));
}

int path_compare(const char *a, const char *b)
{
    for (;; a++, b++) {
        const char x = *a == '\\' ? '/' : *a;
        const char y = *b == '\\' ? '/' : *b;
        if (x != y || x == '\0') return (unsigned char)x - (unsigned char)y;
    }
}
