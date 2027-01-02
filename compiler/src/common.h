#pragma once

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// ---------------------------------------------------------------------------
// Memory. Everything comes from one arena and is never freed individually.
// purrc runs once and exits; the language server resets the arena before each
// analysis, so nothing the compiler allocates may outlive one.

void *arena_alloc(size_t size); // Zeroed.
void arena_reset(void); // Frees everything arena_alloc returned.
// The same in two steps, for a thread that frees while the caller goes on (build_threads_release_arena): the arena is
// empty from the first, and what it returned is good until the second is given it.
void *arena_take(void);
void arena_free_taken(void *blocks);
// Says the calling thread is one that works beside the arena's own (build_threads.c says it for each thread it
// starts): what it allocates from here on is from blocks of its own, good until arena_reset as any allocation is.
// A checkpoint and a rewind are the arena's own thread's alone.
void arena_thread(void);
// While the calling thread keeps (arena_keep(true) until arena_keep(false)), what it allocates lasts as long as the
// program: no arena_reset or rewind lets go of it. For what's read once and the same each time (the graph schema).
void arena_keep(bool keep);

// A temporary allocation scope. Rewind invalidates everything allocated
// after the checkpoint: none of it may be kept in an object that survives.
// A checkpoint cannot outlive arena_reset or a rewind past its position.
typedef struct arena_mark {
    void *block;
    size_t used;
} arena_mark;

arena_mark arena_checkpoint(void);
void arena_rewind(arena_mark mark);

#define NEW(T) ((T *)arena_alloc(sizeof(T)))

// Growable array. Declare with `VEC(T) name;` zero-initialized.
#define VEC(T)                                                                 \
    struct {                                                                   \
        T *items;                                                              \
        int count;                                                             \
        int cap;                                                               \
    }

// Room for `n` more, which vec_push then puts in with the others where they are.
#define vec_room(v, n)                                                         \
    do {                                                                       \
        if ((v).count + (n) > (v).cap) {                                            \
            const int vec_old_cap_ = (v).cap;                                  \
            do (v).cap = (v).cap ? (v).cap * 2 : 8;                            \
            while ((v).count + (n) > (v).cap);                                 \
            (v).items = vec_grow((v).items, (size_t)vec_old_cap_, (size_t)(v).cap, sizeof(*(v).items)); \
        }                                                                      \
    } while (0)

#define vec_push(v, x)                                                         \
    do {                                                                       \
        vec_room(v, 1);                                                        \
        (v).items[(v).count++] = (x);                                          \
    } while (0)

// A bigger copy of `items`, from the arena.
void *vec_grow(void *items, size_t old_cap, size_t new_cap, size_t elem_size);

// ---------------------------------------------------------------------------
// Strings. Slices point into the source buffer or the arena.

typedef struct str {
    const char *ptr;
    int len;
} str;

#define STR_FMT "%.*s"
#define STR_ARG(s) (s).len, (s).ptr

str str_from(const char *cstr);
bool str_eq(str a, str b);
// Here, as it's asked of nearly every name against one that isn't it: it reads no further than where they differ
static inline bool str_eq_c(const str a, const char *cstr)
{
    for (int i = 0; i < a.len; i++) {
        if (a.ptr[i] != cstr[i] || !cstr[i]) return false;
    }
    return !cstr[a.len > 0 ? a.len : 0];
}
bool str_starts_with_c(str a, const char *prefix);
char *str_to_cstr(str s); // Arena copy, NUL-terminated.

// String builder that also counts lines, for #line directives.
typedef struct sb {
    char *data;
    size_t len;
    size_t cap;
    int line; // 1-based line the next character lands on.
} sb;

void sb_put(sb *b, const char *s);
void sb_putn(sb *b, const char *s, size_t n);
void sb_printf(sb *b, const char *fmt, ...);
void sb_vprintf(sb *b, const char *fmt, va_list args);

// ---------------------------------------------------------------------------
// Diagnostics.

typedef struct loc {
    int line;
    int col;
    int file; // Which source file: the index diag_add_source gave it
} loc;

typedef struct source {
    const char *path; // As given on the command line.
    const char *text;
    size_t len;
    int file;         // Set by diag_add_source
    const char *package; // The package the file is in (its name, which is its namespace); NULL for the game's own
    // A .purrgraph file's: where each part of `text`, the Purr it stands for, came from (graph.h); NULL for others
    const struct graph_map *graph;
    const char *graph_json; // ...and the file's own text, its JSON
    size_t graph_json_len;
    // Purr another front end lowered (Unity's C#, Godot's GDScript): where each of its lines came from, for the C's
    // #line and the messages its code says, read from `<file>.map` beside it (compile.c). NULL for Purr as it's written.
    // line_files[i] NULL, or past line_count: a line the lowering wrote itself
    const char **line_files;
    const char **line_names; // ...the same, as the map names it (a Unity project's own path): what a message says
    const int *line_numbers;
    int line_count;
    bool objects;  // Of a language whose lists, maps and classes are objects, as its last line says (objects.h)
    const char *plain; // ...and the structs that are plain values in it, by name with commas between them (objects_said)
    int values_at; // ...up to this line, `// plain code:`, after which it's Purr's own (objects_values_at). 0: all of it
    bool authored; // Game and third-party package sources, excluding generated text and built-in packages.
    bool games;    // Those, and the game's code that was given as text (compile_input.game_text): what its developers wrote
} source;

typedef enum diag_severity {
    DIAG_ERROR,
    DIAG_WARNING,
    DIAG_NOTE, // Belongs to the previous error or warning; `at` is zero, or where it points.
    DIAG_INFO, // A standalone informational diagnostic, without affecting compilation.
} diag_severity;

// Receives diagnostics instead of say.h, for tools such as the language server.
typedef void (*diag_sink)(void *user, diag_severity severity, loc at, const char *message);

// Forgets every source file and error, before compiling a program.
void diag_reset(void);

// ...and before compiling the same one again: what was said of it is counted again, and isn't said twice.
void diag_reset_again(void);

// Whether errors, warnings and notes are kept to oneself: errors are still counted.
void diag_silent(bool silent);

// Whether all from the next error on is kept to oneself, for a program that's compiled again in another way where it has one.
// True if one was since it was last said.
bool diag_hold(bool hold);

// With PURRC_TIMES set in the environment, says on stderr how long the phase
// that just ended took (the time since the last call), under `what`; NULL
// starts the clock.
void diag_phase(const char *what);
// With PURRC_MEMORY, measure compiler storage between passes on the main thread.
void diag_memory(const char *what);
// A step inside a phase, said under PURRC_TIMES alone (a build's report keeps
// the phases): the time since the last call, or with NULL, only starts it.
void diag_step(const char *what);
// Optional synchronous build feedback. Counts are completed items in this stage;
// total == 0 means indeterminate. The receiver copies borrowed strings.
typedef void (*compile_progress_sink)(const char *stage, const char *detail, int completed, int total);
void compile_set_progress(compile_progress_sink sink);
// Told as soon as a generated C file that takes nothing written after it is
// whole (codegen: the game's own code of a build whose plumbing is apart), so
// its compile can start while the rest is made. No receiver: nothing.
typedef void (*compile_written_sink)(const char *path);
void compile_set_written(compile_written_sink sink);
void compile_written(const char *path);
// Told each source's text as the compile reads it, before anything is made of it (a build's record of what it was made
// of, compiler/cli/built_of.h). Build code can have the game read again: the last a file is told with is what counts.
typedef void (*compile_read_sink)(const char *path, const char *text, size_t len);
void compile_set_read(compile_read_sink sink);
void compile_read(const char *path, const char *text, size_t len);
void compile_progress(const char *stage, const char *detail, int completed, int total);
// From compile_progress_whole(total) on (0 ends it), every notification carries the count of the whole compilation
// instead of its stage's: compile_progress_reach(done) moves it on, never back. A bar that follows it fills once,
// however its labels change. The same total again (the game compiled again after build code ran) keeps its place.
void compile_progress_whole(int total);
void compile_progress_reach(int done);
int compile_progress_total(void);
// Where a place in a source is in its file as the file is: a graph's (graph.h) is the place of the element its
// Purr came from, in the file's JSON; any other's is the place itself. For what tools and debuggers show.
loc diag_file_loc(loc at);
// Whether `at` is in Purr lowered from a Unity project's C# (Library/Purr/csharp/<assembly>.purr, with the
// <assembly>.purr.map the lowering writes beside it) at a line its C# wrote: what is said of it is said at that C#
// line, and a message for one should be in C#'s words, with the fix in C#.
bool diag_from_csharp(loc at);
// Whether `at` is in Purr a front end lowered (a file with a map) at a line no source of it wrote: the front end's own
// code (Godot's Godot_Pixels), which a developer can't change and isn't told of
bool diag_front_end_own(loc at);
// Whether `at` is in Purr lowered from a file of a package or an addon of the project's, not of the game's own
// (lines_path_packaged): Unity's PlayerSpawner, in a game with none
bool diag_from_package(loc at);
// The C# method (`Walker.Walk`, the class by its own name) the lowering named `purr` (a system's or a command's name),
// by the <assembly>.identities.json beside the lowered Purr `at` is in, into `out`. False where it's none of them.
bool diag_csharp_method(loc at, str purr, char *out, size_t room);
// What the developer calls the declaration at `at`, whose name in Purr is `purr`, and where they wrote it, by the map of a
// front end's Purr (lines_map.h). `name` NULL where the map calls it nothing; `file` NULL where no code of theirs wrote it.
typedef struct diag_name {
    const char *name;
    const char *file;
    int line, col;
} diag_name;
diag_name diag_named(loc at, str purr);
// Whether the developer wrote the line at `at`: in Purr of their own, or in code a front end lowered, whose map places it
bool diag_developers(loc at);
// Whether two lines a front end lowered are of one line the developer wrote: `Destroy(Find("Gate"))`, whose object the
// front end keeps in a local first
bool diag_one_line(loc a, loc b);
// ...and of one place in it: a front end's copies of one function (a base's tick, for each class that overrides what it calls)
bool diag_one_place(loc a, loc b);
// Whether the component `purr`, declared at `at`, is a simulated class of a Unity project's C#, by the same file
bool diag_csharp_class(loc at, str purr);
// Whether lowered C#'s class `derived` derives from `base`, by <assembly>.identities.json beside its Purr
bool diag_csharp_derives(loc at, str derived, str base);
// The front end a file of Purr was lowered by, by its id in frontends/registry.json: `host <id>` as the first
// line of `<file>.map`, else the languages of the files the map names, else where the file is (Unity's
// Library/Purr/csharp/, Godot's .godot/purr/, the web's node_modules/.purr/). DIAG_HOST_PURR for Purr written by hand.
// What a host does with it: host_words.h.
typedef enum diag_host {
    DIAG_HOST_PURR,
    DIAG_HOST_UNITY,        // "unity": Unity's C#
    DIAG_HOST_GODOT,        // "godot": GDScript
    DIAG_HOST_GODOT_CSHARP, // "godot-csharp"
    DIAG_HOST_WEB,          // "web": TypeScript
    DIAG_HOST_UNREAL,       // "unreal": C++
    DIAG_HOST_COUNT
} diag_host;
diag_host diag_host_of(loc at);
diag_host diag_noted_host(void); // ...of the error or warning said last, which a note is of
// A front end's id in frontends/registry.json, as a host; DIAG_HOST_PURR for any other
diag_host diag_host_named(const char *id);
// Registers a source file and sets src->file: locations in it carry that index.
void diag_add_source(source *src);
const source *diag_source(int file);
int diag_source_count(void);
void diag_set_sink(diag_sink sink, void *user); // NULL says them again (say.h).
// An error says whose it is, by what it's about. Could a game in any language break it? Then it's a rule.
//
// A rule: what the game's own code did. What a view can't do, a limit it goes over, an asset that isn't there. It's said as
// it is, wherever the code was lowered from, so write it for a developer who never saw Purr.
void diag_error_rule(loc at, const char *fmt, ...);
// Purr that isn't right as Purr: a name, a type, a word. In Purr a front end lowered no developer can have written that,
// so there it's said as a line Cheetah didn't expect, at theirs, with what Purr says of it for the report (PUR0002).
void diag_error_purr(loc at, const char *fmt, ...);
// Neither of the two doesn't compile
#define diag_error(...) _Static_assert(0, "say whose error it is: diag_error_rule or diag_error_purr (common.h)")
// The lines of `file`, one a front end lowered, that say `//purr:lost` (DIAG_LOST): the front end wrote it where a statement
// of the developer's gave no Purr, and neither an error nor a reason was given. Each is an error at their line
// (PUR0001). How many there are.
#define DIAG_LOST "//purr:lost"
int diag_lost_lines(int file);
// Whether the function around `at` says `//purr:read` (DIAG_READ) of this local, as a front end does where the game's own
// code reads one in a call that its language leaves out, so that no Purr reads it: `//purr:read was gold`
#define DIAG_READ "//purr:read "
bool diag_said_read(loc at, str name);
void diag_warning(loc at, const char *fmt, ...);
void diag_info(loc at, const char *fmt, ...);
// While true, warnings and infos aren't said (nor their notes): code checked for its errors alone, as a generic nothing
// instantiates is. The quiet there was before, to put back.
bool diag_quiet_warnings(bool quiet);
void diag_note(const char *fmt, ...); // Attaches to the previous error or warning.
void diag_note_purr(const char *fmt, ...); // How it's written in Purr: not said of code a front end lowered
// A note about another place in the code, which its text names too: a sink
// gets `at`, where diag_note gives it none.
void diag_note_at(loc at, const char *fmt, ...);
int diag_error_count(void);
// How many warnings and infos were said since the program started, whatever compilations they were of: a caller
// that takes it before and after a compilation knows whether that one said any (purr keeps a generation that said
// none: compiler/cli/build.c).
unsigned long diag_warnings_said(void);
// "did you mean ...?" for a misspelled name: offer every name that would have
// been right, then suggest_note adds a note naming the closest one, if any is
// close enough (the same letters in another case, or a typo or two away).
typedef struct suggestion {
    str wrong;
    str best;
    int distance;
    // The first name with `wrong` as a whole word of it, for when none is
    // close: `right` for rightArrow, `shift` for leftShift. One it starts
    // (word_rank 0) wins over one where it's a later word (1).
    str word;
    int word_rank;
} suggestion;

suggestion suggest_start(str wrong);
void suggest_consider(suggestion *s, str candidate);
void suggest_consider_c(suggestion *s, const char *candidate);
void suggest_note(const suggestion *s);
// Whether the closest name offered (`best`) is close enough to suggest, for a
// "did you mean" that isn't a diagnostic's note.
bool suggest_close(const suggestion *s);

// What to write in place of `wrong` (a slice of the source), which the last
// diagnostic's note said in its own words: editors offer the change, as they
// do a "did you mean".
void suggest_replacement(str wrong, const char *instead);

// Receives the name each "did you mean" note suggests, after the note, with
// the name written (a slice of the source, where it's the source's): for
// editors, to offer the change. The note belongs to the previous diagnostic.
typedef void (*diag_suggestion_sink)(void *user, str wrong, str best);
void diag_set_suggestion_sink(diag_suggestion_sink sink, void *user); // NULL for none

// The order of a game's files, which decides the default order of its systems:
// byte by byte, with backslashes as forward slashes, so it's the same on every
// platform. Returns like strcmp.
int path_compare(const char *a, const char *b);
