// `purr edits`: the one program behind every editor's and dev server's shared edits. An editor
// starts it beside the matches its games play, and carries lines between them: what a match is told (purr/share.h) comes
// in, and what it's to do goes out. This compares the project's build with the one a match runs, by what purr left beside
// each of what it was made of (built_of.h) and never by the project's files, which can be newer; joins two players'
// changes to one file, builds another's edit, checks that it is the simulation it has to be, puts libraries where the
// match takes them from, and has every sentence a person reads. The editor shows the question and the sentences.
//
// Lines are fields with a tab between, the first of them the match's name, the editor's own (none for a line of no
// match), and the second what it is. A line break inside a text is \v.
//
// In, but for the match's own (purr_embed_edits_next):
//   <match> over                       It ended, or its page went
//   <match> answer <yes, always or no>
//   <match> loaded <simulation>        A page has what `load` named beside what it runs...
//   <match> unloaded <simulation> <why>
//   answer <yes, always or no>         To a question of no one match, which is every match's
//   built <sources> <built into> <purr's further arguments>...
//                                      The project was built, now or before this started
//   always <1 or 0>                    What the person chose, in an editor that keeps it itself
//   over                               Nothing plays any more: this ends, as it does when its input does
// Out, but for the match's own (purr_embed_edits_take):
//   <match> ask <title> <question> <what it means> <yes> <always> <no> <what yes is> <what always is> <what no is>
//   <match> dismiss                    The question is no more
//   <match> note <text>                How it's going, "" for nothing more to say
//   <match> warn <text>                What needs the person
//   <match> load <simulation> <folder> For a page: the build in the folder, started beside the one that runs
//   <match> swap <simulation>          ...and the match goes on in it
// An editor with one window asks for all its matches at once: `ask`, `dismiss` and `answer` are of no match there.

#include "edits.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include "built_of.h"
#include "files.h"
#include "folders.h"
#include "json.h"
#include "purr/share.h"
#include "purr/text_merge.h"
#include "rtc.h"
#include "say.h"
#include "sys.h"

#define ID PURR_SHARE_IDENTITY
#define ONLY "and only the code inside methods can change while others are in the match"
#define EDIT_MOST (4u << 20)      // What an edit is sent in...
#define UNPACKED_MOST (32u << 20) // ...and what one that came may unpack to

// How long a virus scanner that looks at what was just written is waited for, in milliseconds
enum { KEPT_MOST = 8, SAID_MOST = 400, HELD_MOST = 2000 };

#if defined(_WIN32)
#define LIBRARY ".dll"
#elif defined(__APPLE__)
#define LIBRARY ".dylib"
#else
#define LIBRARY ".so"
#endif

// What each editor calls its own things
typedef struct engine {
    const char *name;
    const char *tool;    // What builds the project
    const char *again;   // How its person starts over...
    const char *join;    // ...and is in the match again
    const char *package; // What has to be the same version
    const char *data;    // What changed as the match's data did
    const char *level;   // ...and as what its scenes hold did
} engine;

static const engine engines[] = {
    {"unity", "editor", "stop Play and press it again", "stop Play, press it again and join", "the PurrNet Cheetah package",
     "a field, type, scene or prefab changed", "a scene changed"},
    {"godot", "editor", "stop the game and play again", "stop the game, play and join again", "the Cheetah addon",
     "the game's data changed (a field or a type)", "a scene's simulated nodes changed"},
    {"unreal", "editor", "stop Play and press it again", "stop Play, press it again and join", "the PurrNet Cheetah plugin",
     "the game's data changed (a UPROPERTY, a class, or an ON or COMMAND method)", "the level, or an asset the match reads, changed"},
    {"web", "dev server", "reload the page and start the match again", "reload the page and join again", "@purrnet/vite",
     "the game's data changed (a field or a type)", "a scene changed"},
};
enum { UNITY, GODOT, UNREAL, WEB };

static void *must(void *p)
{
    if (!p) abort();
    return p;
}

static char *copy(const char *s)
{
    const size_t n = strlen(s) + 1;
    return memcpy(must(malloc(n)), s, n);
}

static char *put(const char *format, ...) __attribute__((format(printf, 1, 2)));

// A text to free()
static char *put(const char *format, ...)
{
    va_list values, again;
    va_start(values, format);
    va_copy(again, values);
    const int n = vsnprintf(NULL, 0, format, values);
    va_end(values);
    char *out = must(malloc((size_t)(n < 0 ? 0 : n) + 1));
    out[0] = '\0';
    if (n > 0) vsnprintf(out, (size_t)n + 1, format, again);
    va_end(again);
    return out;
}

static void set(char **to, char *text)
{
    free(*to);
    *to = text;
}

static bool ends(const char *name, const char *with)
{
    const size_t n = strlen(name), m = strlen(with);
    return n >= m && strcmp(name + n - m, with) == 0;
}

// What a match can take in as it's edited: the game's code, and what the engine's editor authored beside it (bake.h)
static bool is_code(const char *name) { return ends(name, ".purr") || ends(name, ".purrbake"); }

// ---- Builds ----

typedef struct build {
    int refs;
    char identity[ID + 1]; // Its simulation's: what a match says it runs
    char *layout, *pack;   // What has to be as the match has it: how its data lies, and the assets
    char *scenes;          // ...and what godot.json says of the nodes every machine's scenes have
    text *nodes;           // godot.json itself, NULL for none
    files files;           // What it was built from...
    files rest;            // ...and what of that is no source, by its name in the record (built_of.h)
    char *from;            // The folder it was built into
    char *library, *assets; // ...and in it the game's library and pack: NULL for none
    bool kept;             // It's in the folder of its identity (keep)
    bool outside;          // The files made another simulation before: what changed isn't the project's own
} build;

typedef struct job job;
typedef struct match match;

static struct {
    const engine *is;
    int kind; // Which of `engines`
    char *home, *run, *kept, *scratch; // The folder all of it is in; in it this process's own, the builds', the edits'
    sys_lock *lock, *first;
    char *machine;
    char *always; // The file that says it, NULL where the editor keeps it
    bool always_on;
    const char *builder; // purr, or a test's own
    int limit;           // The longest a build may take, in seconds
    // The project's build, as the editor last said
    char *source, *out;
    char **args;
    int arg_count;
    build *newest;
    build *builds[KEPT_MOST * 4];
    int build_count;
    match *matches;
    job *jobs; // The first under way
    int made;
} the;

static build *build_keep(build *b)
{
    b->refs++;
    return b;
}

static void build_drop(build *b)
{
    if (!b || --b->refs) return;
    free(b->layout);
    free(b->pack);
    free(b->scenes);
    text_drop(b->nodes);
    drop_files(&b->files);
    drop_files(&b->rest);
    free(b->from);
    free(b->library);
    free(b->assets);
    free(b);
}

static bool is_identity(const char *s)
{
    for (int i = 0; i < (int)ID; i++) if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) return false;
    return true;
}

static void look_at_pack(void *user, const char *name, const bool is_dir)
{
    long *newest = user;
    if (is_dir || strncmp(name, "pack-", 5) != 0) return;
    char *rest = NULL;
    const long number = strtol(name + 5, &rest, 10);
    if (rest != name + 5 && !*rest && number > *newest) *newest = number;
}

// The text in quotes that comes after `name`: NULL for none
static char *quoted(const char *in, const char *name)
{
    const char *at = in ? strstr(in, name) : NULL;
    if (!at) return NULL;
    at += strlen(name);
    while (*at == ' ' || *at == ':') at++;
    if (*at != '"') return NULL;
    const size_t n = strcspn(at + 1, "\"");
    return put("%.*s", (int)n, at + 1);
}

static char *scenes_of(const text *nodes)
{
    if (!nodes) return copy("");
    static const char *const keys[] = {"scene", "nodes", "scenes", "components"};
    const json *is = json_parse((const char *)nodes->bytes, nodes->size);
    jbuf out = {0};
    for (size_t i = 0; is && i < sizeof keys / sizeof *keys; i++) {
        const json *one = json_get(is, keys[i]);
        if (one) jb_json(&out, one);
        jb_put(&out, "\n");
    }
    json_release();
    char *text = copy(out.data ? out.data : "");
    jb_free(&out);
    return text;
}

// The build of `identity` in a folder that one was built into or kept in, or with NULL its newest. NULL where nothing says
// what it was made of: another machine's, or one whose folder was deleted since.
static build *read_build(const char *out, const char *identity)
{
    built is;
    if (!built_of_load(out, identity, the.newest ? &the.newest->files : NULL, the.newest ? &the.newest->rest : NULL, &is)) return NULL;
    build *b = must(calloc(1, sizeof *b));
    *b = (build){.refs = 1, .layout = is.layout, .pack = is.pack, .scenes = scenes_of(is.nodes), .nodes = is.nodes, .files = is.files,
                 .rest = is.rest, .from = copy(out), .library = is.library[0] ? path_join(out, is.library) : NULL,
                 .assets = is.assets[0] ? path_join(out, is.assets) : NULL};
    memcpy(b->identity, is.identity, sizeof b->identity);
    free(is.library);
    free(is.assets);
    return b;
}

// Why a match that runs `then` can't take `now` in, to free(): NULL where it can
static char *unlike(const build *now, const build *then)
{
    const char *is = NULL;
    static const struct { const char *name; bool level; } whole[] = {{"game.fields", false}, {"level.purr", true}};
    const file *a = find_file(&now->files, "purr.packages"), *b = find_file(&then->files, "purr.packages");
    if (the.kind == UNITY) {
        a = find_file(&now->files, "Assets/purr.packages");
        b = find_file(&then->files, "Assets/purr.packages");
    }
    if (!a != !b || (a && !same_text(a->is, b->is))) is = "the game's packages changed";
    else if (strcmp(now->layout, then->layout) != 0) is = the.is->data;
    for (size_t i = 0; !is && the.kind == UNREAL && i < sizeof whole / sizeof *whole; i++) {
        a = find_file(&now->files, whole[i].name);
        b = find_file(&then->files, whole[i].name);
        if (!a != !b || (a && !same_text(a->is, b->is))) is = whole[i].level ? the.is->level : the.is->data;
    }
    if (!is && strcmp(now->scenes, then->scenes) != 0) is = the.is->level;
    if (is) return put("%s, " ONLY, is);
    for (int i = 0; i < now->files.count; i++) {
        a = &now->files.items[i];
        b = find_file(&then->files, a->name);
        if (!b) return put("%s is new, " ONLY, a->name);
        if (!is_code(a->name) && !same_text(a->is, b->is)) return put("%s, an asset the match reads, changed, " ONLY, a->name);
    }
    for (int i = 0; i < then->files.count; i++)
        if (!find_file(&now->files, then->files.items[i].name)) return put("%s is gone, " ONLY, then->files.items[i].name);
    return strcmp(now->pack, then->pack) != 0 ? put("an asset the match reads changed, " ONLY) : NULL;
}

// ---- Builds kept, each in a folder of its identity, where this machine's other editors of the project find it too ----

static char *kept_at(const char *identity) { return put("%s/%.*s", the.kept, BUILT_NAME, identity); }

typedef struct copying {
    const char *from, *to;
    bool ok;
} copying;

// A page's program is several files
static void copy_page_file(void *user, const char *name, const bool is_dir)
{
    copying *c = user;
    const bool wanted = strcmp(name, "game.js") == 0 || (strncmp(name, "purr-", 5) == 0 && ends(name, ".js"))
        || (strncmp(name, "game-", 5) == 0 && (ends(name, ".wasm") || ends(name, ".pack")));
    if (is_dir || !wanted) return;
    char *from = path_join(c->from, name), *to = path_join(c->to, name);
    c->ok = sys_copy_file(from, to) && c->ok;
    free(from);
    free(to);
}

static bool in_use(const build *b);

static void forget_old(void)
{
    for (int i = 0; the.build_count > KEPT_MOST && i < the.build_count; i++) {
        build *old = the.builds[i];
        if (in_use(old)) continue;
        if (old->kept && the.first) {
            char *folder = kept_at(old->identity);
            sys_remove_tree(folder);
            free(folder);
        }
        memmove(the.builds + i, the.builds + i + 1, (size_t)(--the.build_count - i) * sizeof *the.builds);
        build_drop(old);
        i--;
    }
}

// Takes `b` in, for the one there is of its identity
static build *add(build *b)
{
    for (int i = 0; i < the.build_count; i++) {
        if (strcmp(the.builds[i]->identity, b->identity) != 0) continue;
        build *had = the.builds[i];
        b->kept = b->kept || had->kept;
        memmove(the.builds + i, the.builds + i + 1, (size_t)(--the.build_count - i) * sizeof *the.builds);
        build_drop(had);
        break;
    }
    if (the.build_count == (int)(sizeof the.builds / sizeof *the.builds)) build_drop(the.builds[0]), memmove(the.builds, the.builds + 1, (size_t)--the.build_count * sizeof *the.builds);
    the.builds[the.build_count++] = b;
    forget_old();
    return b;
}

// Whether the match can have it from here, whatever is built next
static bool keep(build *b)
{
    char *folder = kept_at(b->identity), *all = path_join(folder, BUILT_OF);
    b->kept = sys_exists(all); // Another editor of this project can have put it there, or taken it away
    if (!b->kept) {
        // Whole or not at all, whichever editor comes first
        char *part = put("%s.%u-%d", folder, (unsigned)sys_pid(), ++the.made), *to = path_join(part, "game" LIBRARY);
        copying c = {b->from, part, sys_mkdirs(part)};
        if (c.ok && the.kind == WEB) {
            sys_list(b->from, copy_page_file, &c);
            char *page = path_join(part, "game.js"), *facts = sys_read_file(page, NULL), *is = quoted(facts, "\n    simulation");
            c.ok = c.ok && is && strcmp(is, b->identity) == 0; // A later build of its folder has that file for its own
            free(is);
            free(facts);
            free(page);
        } else if (c.ok) {
            c.ok = b->library && sys_copy_file(b->library, to);
        }
        built is = {.layout = b->layout, .pack = b->pack, .nodes = b->nodes, .files = b->files, .rest = b->rest};
        memcpy(is.identity, b->identity, sizeof is.identity);
        c.ok = c.ok && built_of_save(&is, part, the.kind == WEB ? "" : "game" LIBRARY);
        b->kept = c.ok && (sys_exists(all) || sys_rename_held(part, folder, HELD_MOST) || sys_exists(all));
        if (sys_exists(part)) sys_remove_tree(part);
        free(to);
        free(part);
    }
    free(all);
    free(folder);
    return b->kept;
}

// The build of a simulation, made here or by another editor of this project on this machine: NULL for none
static build *find(const char *identity)
{
    for (int i = 0; i < the.build_count; i++) if (strcmp(the.builds[i]->identity, identity) == 0) return the.builds[i];
    char *folder = kept_at(identity);
    build *b = read_build(folder, identity);
    free(folder);
    if (b) b->kept = true;
    else if (the.out) b = read_build(the.out, identity); // Before this heard of its first
    return b ? add(b) : NULL;
}

// ---- Lines ----

static sys_gate *gate; // Over `said_first`, `input_ended` and the worker's `done`

typedef struct line {
    struct line *next;
    char *text;
} line;

static line *said_first, **said_last = &said_first;
static bool input_ended;

static void read_input(void *user)
{
    (void)user;
    size_t size = 0, room = 1u << 16;
    char *held = must(malloc(room));
    for (;;) {
        if (room - size < (1u << 15)) held = must(realloc(held, room *= 2));
        const int64_t got = sys_read_input(held + size, room - size);
        if (got <= 0) break;
        const size_t before = size;
        size += (size_t)got;
        size_t start = 0;
        for (char *end = memchr(held + before, '\n', size - before); end; end = memchr(held + start, '\n', size - start)) {
            size_t n = (size_t)(end - held) - start;
            const size_t next = start + n + 1;
            if (n && held[start + n - 1] == '\r') n--;
            line *l = must(malloc(sizeof *l));
            *l = (line){NULL, must(malloc(n + 1))};
            memcpy(l->text, held + start, n);
            l->text[n] = '\0';
            sys_gate_lock(gate);
            *said_last = l;
            said_last = &l->next;
            sys_gate_wake(gate);
            sys_gate_unlock(gate);
            start = next;
        }
        memmove(held, held + start, size - start);
        size -= start;
    }
    free(held);
    sys_gate_lock(gate);
    input_ended = true;
    sys_gate_wake(gate);
    sys_gate_unlock(gate);
}

// The next field of a line that `*rest` is what's left of, "" past the last
static char *field(char **rest)
{
    char *at = *rest;
    char *end = strchr(at, '\t');
    if (end) *end = '\0';
    *rest = end ? end + 1 : at + strlen(at);
    return at;
}

static void to_text(char *s) // ...that's to be a field
{
    for (; *s; s++) {
        if (*s == '\n') *s = '\v';
        else if (*s == '\t' || *s == '\r') *s = ' ';
    }
}

static void put_line(const char *match, const char *format, ...) __attribute__((format(printf, 2, 3)));

static void put_line(const char *match, const char *format, ...)
{
    va_list values;
    va_start(values, format);
    fputs(match, stdout);
    fputc('\t', stdout);
    vfprintf(stdout, format, values);
    fputc('\n', stdout);
    fflush(stdout);
    va_end(values);
}

// A sentence to the person, taken: they start in small letters, for those that go into another
static void say(const char *match, const char *kind, char *sentence)
{
    to_text(sentence);
    if (sentence[0] >= 'a' && sentence[0] <= 'z') sentence[0] = (char)(sentence[0] - 'a' + 'A');
    put_line(match, "%s\t%s", kind, sentence);
    free(sentence);
}

// ---- Matches ----

typedef struct offer { // An edit of this project's, and the project's files it was made of
    char identity[ID + 1];
    files of;
} offer;

enum { OFFERS_MOST = 32 };

struct match {
    match *next;
    char *name;
    bool held, room, host; // It runs only what every machine in it has; with no host; with this machine for one
    char running[ID + 1];
    build *runs;           // ...which is this, NULL where nobody here built it
    files last;            // The project's files as they last were in it
    char looked[2 * ID + 1];
    char offered[ID + 1];  // This project's that isn't in yet...
    int unsaid;            // ...and how many offers the match hasn't answered
    char *over;            // ...and what another player changed the same lines of
    offer offers[OFFERS_MOST];
    int offer_count;
    char coming[ID + 1];   // Another's that isn't in yet, `sent` with its files
    bool sent;
    char swapping[ID + 1]; // The one it's taking in
    char swapped[ID + 1];  // The one its page's program began with, once it's in
    char loading[ID + 1];  // The one its page starts, and the offer to make once it has: NULL for another's
    char *load_offer;
    bool asking;
    int answer;            // purr_share_answer
    char *folder;          // Where it takes builds from while it's held, and the last library's and pack's number there
    int number;
    long pack;
};

struct job { // A build made apart from the project's
    job *next;
    match *of;
    char identity[ID + 1]; // Another's: what it has to come to. "" for this project's joined with what a match has.
    uint8_t *bytes;        // ...and what they sent
    uint32_t size;
    build *then, *now;     // What it's a change of, and the project's it has: NULL for another's
    files files;
    char *over;
    bool cancelled;
};

static bool in_use(const build *b)
{
    if (b == the.newest || b == the.builds[the.build_count - 1]) return true;
    for (const job *j = the.jobs; j; j = j->next) if (j->then == b || j->now == b || strcmp(j->identity, b->identity) == 0) return true;
    for (const match *m = the.matches; m; m = m->next)
        if (m->held && (m->runs == b || strcmp(m->offered, b->identity) == 0 || strcmp(m->coming, b->identity) == 0
            || strcmp(m->swapping, b->identity) == 0)) return true;
    return false;
}

static match *match_of(const char *name)
{
    for (match *m = the.matches; m; m = m->next) if (strcmp(m->name, name) == 0) return m;
    return NULL;
}

static void warn(const match *m, char *sentence) { say(m->name, "warn", sentence); }

static void waits(const match *m, char *why)
{
    warn(m, put("your edit waits and the match plays on without it: %s. It goes in once you are alone in the match, or in the next one.", why));
    free(why);
}

static void fails(const match *m, char *why)
{
    to_text(why);
    put_line(m->name, "say\tfailed\t%s", why);
    free(why);
}

// ---- The worker, which runs one build at a time ----

static struct {
    sys_thread *thread;
    const char **argv;
    bool cancel, done; // `cancel` atomic, `done` under the gate
    int code;
    char *said;
} worker;

static void work(void *user)
{
    (void)user;
    sys_process *p = sys_start_family(worker.argv);
    int code = -1;
    char *said = NULL;
    const int64_t late = sys_now_ms() + (int64_t)the.limit * 1000;
    while (p) {
        const int ended = sys_wait_any_timeout(&p, 1, 50, &code, &said);
        if (ended == 0) break;
        const bool over = sys_now_ms() > late;
        if (!over && !__atomic_load_n(&worker.cancel, __ATOMIC_ACQUIRE)) continue;
        sys_kill(p);
        code = -1;
        said = put("it didn't end in %d seconds and was stopped", the.limit);
        break;
    }
    if (!p) said = put("%s couldn't be run", worker.argv[0]);
    sys_gate_lock(gate);
    worker.code = code;
    worker.said = said;
    worker.done = true;
    sys_gate_wake(gate);
    sys_gate_unlock(gate);
}

static void drop_job(job *j)
{
    build_drop(j->then);
    build_drop(j->now);
    drop_files(&j->files);
    free(j->bytes);
    free(j->over);
    free(j);
}

// What was to be built for a match that has moved on. The one under way ends, and nothing is said of it.
static void cancel(const match *m)
{
    for (job **at = &the.jobs; *at;) {
        job *j = *at;
        if (j->of != m) {
            at = &j->next;
        } else if (j == the.jobs && worker.thread) {
            j->cancelled = true;
            j->of = NULL;
            __atomic_store_n(&worker.cancel, true, __ATOMIC_RELEASE);
            at = &j->next;
        } else {
            *at = j->next;
            drop_job(j);
        }
    }
}

static job *add_job(match *m, build *then)
{
    job *j = must(calloc(1, sizeof *j));
    j->of = m;
    j->then = build_keep(then);
    job **at = &the.jobs;
    while (*at) at = &(*at)->next;
    return *at = j;
}

// ---- This project's own edits ----

static char *offer_line(const build *code, const build *then, const char *bytes)
{
    return put("say\toffer\t%s\t%s\t%s", code->identity, then->identity, bytes);
}

// The page has the build to put in before others are told of it; a game's program finds it as a file
static void load(match *m, const build *b, char *offer)
{
    memcpy(m->loading, b->identity, ID + 1);
    set(&m->load_offer, offer);
    char *folder = kept_at(b->identity);
    put_line(m->name, "load\t%s\t%s", b->identity, folder);
    free(folder);
}

static void send_offer(match *m, const char *offer)
{
    m->unsaid++;
    put_line(m->name, "%s", offer);
}

// `code` to the match: made of the project's `now`, which can have others' changes joined with it. `over` is taken.
static void make_offer(match *m, build *code, const build *now, char *over)
{
    const build *then = m->runs;
    set(&m->over, over);
    if (!keep(code)) {
        // One was built since, which the editor says next
        if (code == now && !built_of_newest(now->from, now->identity, NULL) && built_of_newest(now->from, NULL, NULL)) return;
        waits(m, put("its files can't be copied to %s: check that the disk has room and that the folder can be written, and save again", the.kept));
        return;
    }
    char *why = unlike(code, then), *text = NULL; // Not sent then: in a room it goes in once everyone has it by themselves
    if (!why) {
        files changed = {0};
        for (int i = 0; i < code->files.count; i++) {
            const file *f = &code->files.items[i];
            if (!same_text(f->is, find_file(&then->files, f->name)->is)) put_file(&changed, f->name, text_keep(f->is));
        }
        size_t size = 0;
        uint8_t *packed = pack_files(&changed, &size);
        if (size <= EDIT_MOST) text = purr_share_text_of(packed, (uint32_t)size);
        drop_files(&changed);
        free(packed);
        if (!text) {
            waits(m, put("it is over %u MB", EDIT_MOST >> 20));
            return;
        }
    }
    free(why);
    memcpy(m->offered, code->identity, ID + 1);
    if (m->offer_count == OFFERS_MOST) {
        drop_files(&m->offers[0].of);
        memmove(m->offers, m->offers + 1, (size_t)--m->offer_count * sizeof *m->offers);
    }
    offer *o = &m->offers[m->offer_count++];
    memcpy(o->identity, code->identity, ID + 1);
    o->of = copy_files(&now->files);
    char *line = offer_line(code, then, text ? text : "");
    free(text);
    if (the.kind == WEB) {
        load(m, code, line);
        return;
    }
    send_offer(m, line);
    free(line);
}

// Taken back before every machine had it
static void undo(match *m)
{
    if (m->offered[0] && m->runs) {
        char *line = offer_line(m->runs, m->runs, "");
        send_offer(m, line);
        free(line);
    }
    m->offered[0] = '\0';
}

// Two changes to a file made one. What both changed is this project's, and is named in `over`.
static text *joined(const text *had, const text *mine, const text *theirs, const char *name, char **over)
{
    size_t size = 0;
    bool clean = true;
    uint8_t *merged = must(purr_text_merge(had->bytes, had->size, mine->bytes, mine->size, theirs->bytes, theirs->size, &size, &clean));
    text *is = text_of(merged, size);
    free(merged);
    if (clean) return is;
    // Without its ending: an assembly's name has dots of its own (Rooms.Game.purr). Its code and its bake are one name
    char *base = copy(path_base(name));
    char *ending = strrchr(base, '.');
    if (ending) *ending = '\0';
    char *also = put(" and %s", base);
    if (!*over) set(over, copy(base));
    else if (strcmp(*over, base) != 0 && !ends(*over, also)) set(over, put("%s%s", *over, also));
    free(also);
    free(base);
    return is;
}

// What the project has that the match hasn't goes to every machine in it: a match one of them hosts takes the host's
// alone. One that waits for something is looked at again when that comes.
static void look(match *m)
{
    build *now = the.newest, *then = m->runs;
    // In a room, one saved while the last waits for the players to agree may take its place, which is the match's to say
    if (!m->held || !now || (m->coming[0] && m->sent) || (!m->room && (!m->host || m->swapping[0]))) return;
    if (strncmp(m->looked, m->running, ID) == 0 && strcmp(m->looked + ID, now->identity) == 0) return;
    memcpy(m->looked, m->running, ID);
    memcpy(m->looked + ID, now->identity, ID + 1);
    cancel(m); // Another's was let go of above, so it's one joined of an older build
    if (strcmp(now->identity, m->running) == 0) {
        drop_files(&m->last);
        m->last = copy_files(&now->files);
        undo(m);
        return;
    }
    if (!then) {
        waits(m, put("this %s didn't build what the match runs: %s", the.is->tool, the.is->again));
        return;
    }
    char *why = unlike(now, then);
    if (why) {
        if (m->room) make_offer(m, now, now, NULL);
        else waits(m, copy(why));
        free(why);
        return;
    }
    if (!m->room || !m->last.count) {
        drop_files(&m->last);
        m->last = copy_files(&then->files);
    }
    files with = copy_files(&then->files);
    char *over = NULL;
    for (int i = 0; i < now->files.count; i++) {
        const char *name = now->files.items[i].name;
        text *mine = now->files.items[i].is;
        const text *theirs = find_file(&then->files, name)->is;
        const file *was = find_file(&m->last, name);
        const text *had = was ? was->is : theirs;
        if (same_text(mine, theirs)) put_file(&m->last, name, text_keep(mine));
        else if (!same_text(mine, had)) put_file(&with, name, same_text(theirs, had) ? text_keep(mine) : joined(had, mine, theirs, name, &over));
    }
    if (same_files(&with, &then->files)) {
        if ((now->outside || same_files(&now->files, &then->files)) && !m->offered[0])
            waits(m, put("a shared package's code changed, and only the project's own can while others are in the match"));
        undo(m);
        free(over);
    } else if (same_files(&with, &now->files)) {
        make_offer(m, now, now, over);
    } else {
        job *j = add_job(m, then);
        j->now = build_keep(now);
        j->files = with;
        j->over = over;
        return;
    }
    drop_files(&with);
}

// ---- Builds made apart ----

// `is` where the file at `path` has it, or it's written: an antivirus or a build that was just ended can still have it open
static bool lay_file(const char *path, const text *is)
{
    size_t size = 0;
    char *had = sys_read_file(path, &size);
    const bool same = had && size == is->size && memcmp(had, is->bytes, size) == 0;
    free(had);
    if (same) return true;
    char *folder = path_dir(path);
    bool ok = sys_mkdirs(folder);
    free(folder);
    for (int tries = 0; ok; tries++) {
        if (sys_write_file(path, (const char *)is->bytes, is->size)) return true;
        if (tries == 100) ok = false;
        else sys_sleep_ms(20);
    }
    return false;
}

typedef struct laying {
    const files *files;
    size_t root;
} laying;

static void clear_file(void *user, const char *path, const unsigned long long size)
{
    (void)size;
    const laying *l = user;
    if (!find_file(l->files, path + l->root)) sys_remove(path);
}

// The folder a job's files are laid in: one named as the project's, which names the game
static char *lay_at(void)
{
    return the.kind == UNITY ? path_join(the.scratch, "out/inputs") : put("%s/in/%s", the.scratch, path_base(the.source));
}

// Why it can't be built, to free(), NULL where its files are where purr takes them from. purr's cache stays beside
// them from edit to edit.
static char *lay(job *j)
{
    if (j->identity[0]) {
        // What another machine sent: names, which are looked up, and their text
        files sent;
        if (!unpack_files(j->bytes, j->size, UNPACKED_MOST, &sent))
            return put("the edit can't be read: use the same version of %s on every machine", the.is->package);
        j->files = copy_files(&j->then->files);
        bool known = true;
        for (int i = 0; i < sent.count; i++) {
            const file *f = &sent.items[i];
            known = known && is_code(f->name) && find_file(&j->files, f->name);
            if (known) put_file(&j->files, f->name, text_keep(f->is));
        }
        drop_files(&sent);
        if (!known) return put("the edit changes a file this project doesn't have: sync both projects, and %s", the.is->join);
    }
    char *folder = lay_at(), *root = path_join(folder, "");
    laying l = {&j->files, strlen(root)};
    bool ok = sys_mkdirs(folder);
    folder_find_files(root, clear_file, &l);
    for (int i = 0; ok && i < j->files.count; i++) {
        char *path = path_join(folder, j->files.items[i].name);
        ok = lay_file(path, j->files.items[i].is);
        free(path);
    }
    free(root);
    free(folder);
    return ok ? NULL : put("the edit can't be written in %s: check that the disk has room and that the folder can be written", the.scratch);
}

static void ready(match *m, const build *b)
{
    if (the.kind == WEB) load(m, b, NULL);
    else put_line(m->name, "say\tready\t%s", b->identity); // Refused where the match has another by now
}

// The first job is over, and hasn't `made` what it was for where there's a `why`
static void end_job(build *made, char *why)
{
    job *j = the.jobs;
    the.jobs = j->next;
    j->next = NULL;
    match *m = j->of;
    if (m && j->identity[0]) {
        if (why) fails(m, why);
        else ready(m, made);
    } else if (m && why) {
        warn(m, put("your edit waits and the match plays on without it: with what the other players changed, %s. Get their changes "
                    "(pull them) and save again.", why));
        free(why);
    } else if (m) {
        make_offer(m, made, j->now, j->over);
        j->over = NULL;
    } else {
        free(why);
    }
    drop_job(j);
}

static void start_jobs(void)
{
    while (the.jobs && !worker.thread) {
        job *j = the.jobs;
        build *have = j->identity[0] ? find(j->identity) : NULL; // Another match here had it built meanwhile
        if (have && keep(have)) {
            end_job(have, NULL);
            continue;
        }
        char *why = lay(j);
        if (why) {
            end_job(NULL, why);
            continue;
        }
        static char *from, *out;
        free(from);
        free(out);
        from = the.kind == UNITY ? path_join(the.source, "Assets") : lay_at();
        out = path_join(the.scratch, "out");
        free((void *)worker.argv);
        const char **argv = must(calloc((size_t)the.arg_count + 11, sizeof *argv));
        int n = 0;
        argv[n++] = the.builder;
        argv[n++] = the.kind == WEB ? "web" : "unity";
        argv[n++] = from;
        argv[n++] = "-o";
        argv[n++] = out;
        argv[n++] = "--dev";
        argv[n++] = "--messages";
        argv[n++] = "json";
        for (int i = 0; i < the.arg_count; i++) argv[n++] = the.args[i];
        worker.argv = argv;
        worker.done = worker.cancel = false;
        worker.said = NULL;
        worker.thread = sys_thread_start(work, NULL);
        if (!worker.thread) end_job(NULL, put("this machine's %s couldn't start a build worker", the.is->tool));
    }
}

// What purr says went wrong (--messages json): its errors as a terminal shows them, or where it had no word of its own,
// as one that crashed, whatever it said
static char *errors_of(const char *said)
{
    jbuf errors = {0}, other = {0};
    for (const char *line = said ? said : ""; *line;) {
        const size_t n = strcspn(line, "\n");
        const json *is = line[0] == '{' ? json_parse(line, n) : NULL;
        const char *severity = json_str(json_get(is, "severity")), *shown = json_str(json_get(is, "shown"));
        if (!json_get(is, "event")) jb_printf(&other, "%.*s\n", (int)n, line);
        else if (severity && shown && strcmp(severity, "error") == 0) jb_printf(&errors, "%s\n", shown);
        json_release();
        line += n + (line[n] == '\n');
    }
    const char *at = errors.data ? errors.data : other.data ? other.data : "";
    at += strspn(at, " \r\n\t");
    size_t n = strlen(at);
    if (n > SAID_MOST - 50) {
        n = SAID_MOST - 50;
        while (n && ((unsigned char)at[n] & 0xc0u) == 0x80u) n--; // Between two characters
    }
    while (n && strchr(" \r\n\t", at[n - 1])) n--;
    char *why = n ? put("%.*s", (int)n, at) : put("purr said nothing of why");
    jb_free(&errors);
    jb_free(&other);
    return why;
}

static void made(void)
{
    sys_thread_join(worker.thread);
    worker.thread = NULL;
    job *j = the.jobs;
    build *b = NULL;
    char *why = NULL;
    if (j->cancelled) {
        // Whoever it was for is told nothing
    } else if (worker.code != 0) {
        char *error = errors_of(worker.said);
        why = put("the edit didn't build: %s", error);
        free(error);
    } else {
        char *out = path_join(the.scratch, "out");
        b = read_build(out, NULL);
        free(out);
        if (b && !b->nodes) { // The scenes are this project's
            b->nodes = j->then->nodes ? text_keep(j->then->nodes) : NULL;
            free(b->scenes);
            b->scenes = copy(j->then->scenes);
        }
        if (!b) {
            why = put("what it was built from can't be written in %s: check that the disk has room and that the folder can be written", the.scratch);
        } else if (j->identity[0] && strcmp(b->identity, j->identity) != 0) {
            why = put("the edit builds another simulation here: sync both projects (a package, an asset or another purr can differ), and %s", the.is->join);
        } else {
            why = unlike(b, j->then);
        }
        if (!why && !keep(b)) why = put("the edit can't be copied to %s: check that the disk has room and that the folder can be written", the.kept);
        if (!why) add(b);
        else build_drop(b);
    }
    free(worker.said);
    worker.said = NULL;
    end_job(b, why);
}

// ---- What a match is told ----

static void dismiss(match *m)
{
    if (!m->asking) return;
    m->asking = false;
    if (the.kind == WEB) {
        put_line(m->name, "dismiss");
        return;
    }
    for (const match *other = the.matches; other; other = other->next) if (other->asking) return;
    put_line("", "dismiss");
}

static bool always(void)
{
    return the.always ? sys_exists(the.always) : the.always_on;
}

static void answered(match *m, const bool yes)
{
    m->asking = false;
    m->answer = yes ? PURR_SHARE_YES : PURR_SHARE_NO;
    put_line(m->name, yes ? "say\taccept" : "say\tdecline");
}

static void ask(match *m)
{
    if (always()) {
        answered(m, true);
        return;
    }
    bool shown = false; // One editor asks once for all the matches its games are in; each page has its own
    for (const match *other = the.matches; other; other = other->next) shown = shown || other->asking;
    m->asking = true;
    if (shown && the.kind != WEB) return;
    char *kept = the.always ? put("Everyone's, with nobody asked. Kept in %s: delete it to be asked again", the.always)
        : put("Everyone's, with nobody asked. To be asked again, turn off Take the host's edits in Project Settings > PurrNet Cheetah");
    put_line(the.kind == WEB ? m->name : "",
         "ask\t%s\t%s changed the game's code. Run their edits on this machine?\tOnly accept from someone you trust: this compiles and "
         "runs their code on this machine. Your project's files stay as they are.\tThis match\tAlways in this project\tNo\t"
         "Every edit in this match, until you leave it\t%s\tTheir edits wait, for every machine in the match, until you leave it",
         m->room ? "Players' edits" : "The host's edits", m->room ? "Another player" : "The host", kept);
    free(kept);
}

// Always, for the matches after this one too, in a folder the project may not have yet (Unreal's Saved/Purr)
static bool keep_always(void)
{
    char *folder = path_dir(the.always);
    const bool kept = sys_mkdirs(folder) && sys_write_text(the.always, "Written by PurrNet Cheetah: what other players in a match edit runs "
                                                                       "here with nobody asked. Delete this file to be asked again.\n");
    free(folder);
    return kept;
}

static void answer(match *m, const char *said)
{
    const bool forever = strcmp(said, "always") == 0, yes = forever || strcmp(said, "yes") == 0;
    if (forever) the.always_on = true;
    if (forever && the.always && !keep_always())
        say(m ? m->name : "", "warn", put("can't write %s, so you're asked again in the next match: check that the folder can be written", the.always));
    if (m && the.kind == WEB) {
        if (m->asking) answered(m, yes);
        return;
    }
    for (match *each = the.matches; each; each = each->next) if (each->asking) answered(each, yes);
}

static void forget(match *m)
{
    cancel(m);
    m->looked[0] = m->offered[0] = m->coming[0] = m->swapping[0] = m->loading[0] = '\0';
    m->sent = false;
    set(&m->over, NULL);
    set(&m->load_offer, NULL);
}

static void runs(match *m, const char *identity)
{
    memcpy(m->running, identity, ID);
    build *is = find(m->running);
    if (is) build_keep(is);
    build_drop(m->runs);
    m->runs = is;
}

// Another build runs: this project's changes that aren't in it are offered again, as changes of that
static void went(match *m, const char *identity)
{
    runs(m, identity);
    for (int i = 0; i < m->offer_count; i++) {
        if (strcmp(m->offers[i].identity, identity) != 0) continue;
        drop_files(&m->last);
        m->last = copy_files(&m->offers[i].of);
    }
    forget(m);
}

static void drop_offers(match *m)
{
    for (int i = 0; i < m->offer_count; i++) drop_files(&m->offers[i].of);
    m->offer_count = 0;
}

static void let_go(match *m)
{
    forget(m);
    dismiss(m);
    drop_offers(m);
    drop_files(&m->last);
    build_drop(m->runs);
    m->runs = NULL;
    m->held = false;
    m->answer = PURR_SHARE_UNASKED; // Whoever is met next is asked about anew
}

static void over(match *m)
{
    let_go(m);
    match **at = &the.matches;
    while (*at != m) at = &(*at)->next;
    *at = m->next;
    if (m->folder) sys_remove_tree(m->folder); // What its program still has open goes with this one's next start (sweep)
    free(m->folder);
    free(m->name);
    free(m);
}

static bool copy_in(const char *from, const char *folder, const char *name)
{
    char *to = path_join(folder, name), *part = put("%s.tmp", to); // Looked for by name, so it's there whole
    const bool ok = sys_copy_file(from, part) && sys_rename_held(part, to, HELD_MOST);
    if (!ok) sys_remove(part);
    free(part);
    free(to);
    return ok;
}

static bool copy_nodes(const match *m, const build *b)
{
    if (!b || !b->nodes) return true;
    char *to = path_join(m->folder, "godot.json");
    const bool ok = lay_file(to, b->nodes);
    free(to);
    return ok;
}

static void is_in(const match *m)
{
    say(m->name, "note", put("%s edit is in the match", m->host ? "your" : "the host's"));
}

static void hold(match *m, const char *identity, const char *whose)
{
    m->held = true;
    m->room = strcmp(whose, "room") == 0;
    m->host = strcmp(whose, "host") == 0;
    forget(m);
    drop_offers(m);
    runs(m, identity);
    drop_files(&m->last);
    if (m->runs) m->last = copy_files(&m->runs->files);
    if (the.kind == WEB) {
        if (strcmp(m->swapped, m->running) == 0) is_in(m);
        m->swapped[0] = '\0';
        return;
    }
    if (m->folder) sys_remove_tree(m->folder);
    free(m->folder);
    m->folder = put("%s/game-%d", the.run, ++the.made);
    m->number = 0;
    m->pack = 0;
    if (the.out) sys_list(the.out, look_at_pack, &m->pack); // The match counts on from the project's
    if (!sys_mkdirs(m->folder) || !copy_nodes(m, m->runs)) {
        waits(m, put("%s can't be written: check that the disk has room and that the folder can be written, and %s", m->folder, the.is->again));
        m->held = false;
        return;
    }
    put_line(m->name, "from\t%s", m->folder);
}

// Every machine has it, and it goes into the match
static void swap(match *m, const char *identity)
{
    build *is = find(identity);
    memcpy(m->swapping, identity, ID + 1);
    if (the.kind == WEB) {
        put_line(m->name, "swap\t%s", identity);
        return;
    }
    char *kept = kept_at(identity), *library = path_join(kept, "game" LIBRARY), *name = put("game-%d" LIBRARY, m->number + 1);
    // Only what isn't sent can have other assets: each machine's project has them by itself, in its newest build
    bool ok = is && copy_nodes(m, is);
    if (ok && m->runs && strcmp(is->pack, m->runs->pack) != 0) {
        char *pack = put("pack-%ld", m->pack + 1);
        ok = the.newest && strcmp(the.newest->pack, is->pack) == 0 && the.newest->assets && copy_in(the.newest->assets, m->folder, pack);
        m->pack += ok;
        free(pack);
    }
    ok = ok && copy_in(library, m->folder, name);
    free(kept);
    free(library);
    free(name);
    if (!ok) {
        m->swapping[0] = '\0';
        fails(m, put("the build can't be put in %s: check that the disk has room and that the folder can be written", m->folder));
        return;
    }
    m->number++;
    if (m->number > 2) { // Its program has the last two open at the most
        name = put("%s/game-%d" LIBRARY, m->folder, m->number - 2);
        sys_remove(name);
        free(name);
    }
    put_line(m->name, "look");
}

static void took(match *m, char *why)
{
    if (!m->swapping[0]) return;
    if (why[0]) {
        m->swapping[0] = '\0';
        fails(m, copy(why));
    } else if (!m->room) { // A room's players agree on its tick, and `runs` says it
        char now[ID + 1];
        memcpy(now, m->swapping, sizeof now);
        went(m, now);
        put_line(m->name, "say\tapplied");
        is_in(m);
    }
}

static void to_build(match *m, const char *identity, const char *bytes)
{
    cancel(m);
    memcpy(m->coming, identity, ID + 1);
    m->sent = bytes[0] != '\0';
    m->offered[0] = '\0';
    if (m->sent) m->looked[0] = '\0'; // Theirs goes in first, and then this project's as a change of that
    build *have = find(identity);
    if (have && keep(have)) {
        ready(m, have);
    } else if (!m->sent && m->room) {
        // More than code inside methods: it goes in as this project has the same, which its build says (look)
    } else if (!m->sent) {
        fails(m, put("the %s that built the edit isn't this one's: %s", the.is->tool, the.is->join));
    } else if (!m->runs || !the.source) {
        fails(m, put("this machine's %s didn't build what the match runs: %s", the.is->tool, the.is->join));
    } else {
        job *j = add_job(m, m->runs);
        memcpy(j->identity, identity, ID + 1);
        j->bytes = purr_share_bytes_of(bytes, &j->size);
        if (!j->bytes) j->bytes = must(calloc(1, 1)); // ...which can't be read, as `lay` says
    }
}

static void dropped(match *m, const char *identity)
{
    if (strcmp(m->swapping, identity) == 0) m->swapping[0] = '\0';
    if (strcmp(m->loading, identity) == 0) m->loading[0] = '\0';
    if (strcmp(m->offered, identity) == 0) m->offered[0] = '\0'; // This project's isn't tried again before a save
    if (strcmp(m->coming, identity) != 0) return;
    cancel(m);
    m->coming[0] = '\0';
    m->sent = false;
    if (!m->offered[0]) m->looked[0] = '\0'; // This project's, which waited for theirs
}

static void loaded(match *m, const char *identity, char *why)
{
    if (strcmp(m->loading, identity) != 0) return;
    m->loading[0] = '\0';
    char *offer = m->load_offer;
    m->load_offer = NULL;
    if (offer && why) {
        m->offered[0] = '\0';
        warn(m, put("your edit can't be started in this page: %s", why));
    } else if (offer) {
        send_offer(m, offer);
    } else if (why) {
        fails(m, copy(why));
    } else {
        put_line(m->name, "say\tready\t%s", identity);
    }
    free(offer);
}

static void said(match *m, const bool taken)
{
    if (m->unsaid) m->unsaid--;
    if (m->unsaid) return; // One came after it
    if (!taken) m->offered[0] = '\0'; // The match runs another by now, and says so next
    else if (m->over) warn(m, put("you and another player changed the same lines of %s, and the match takes yours. To have both, get "
                                  "their change (pull it) and save again.", m->over));
    set(&m->over, NULL);
}

static void hear_match(match *m, const char *what, char *rest)
{
    char *first = field(&rest);
    const bool named = strlen(first) == ID && is_identity(first);
    if (strcmp(what, "hold") == 0 && named) {
        hold(m, first, rest);
    } else if (strcmp(what, "release") == 0) {
        // A page runs one until it loads another, which is the edit it was told to go on in where its match never had it
        // again since, and an editor's game looks at what it's to run
        const char *now = m->swapping[0] ? m->swapping : m->running;
        const bool other = the.kind == WEB ? the.newest && now[0] && strcmp(now, the.newest->identity) != 0 : m->held;
        let_go(m);
        say(m->name, "note", put("%s", ""));
        if (other) put_line(m->name, "from\t"); // The project's newest build
    } else if (strcmp(what, "ask") == 0) {
        ask(m);
    } else if (strcmp(what, "answer") == 0) {
        answer(m, first);
    } else if (strcmp(what, "note") == 0 || strcmp(what, "warn") == 0) {
        say(m->name, what, copy(first));
    } else if (!m->held) {
        // The rest is of a match that takes only what every machine in it has
    } else if (strcmp(what, "build") == 0 && named) {
        to_build(m, first, rest);
    } else if (strcmp(what, "swap") == 0 && named) {
        swap(m, first);
    } else if (strcmp(what, "drop") == 0 && named) {
        dropped(m, first);
    } else if (strcmp(what, "runs") == 0 && named) {
        went(m, first);
    } else if (strcmp(what, "took") == 0) {
        took(m, first);
    } else if (strcmp(what, "said") == 0) {
        said(m, first[0] == '1');
    } else if (strcmp(what, "loaded") == 0 && named) {
        loaded(m, first, NULL);
    } else if (strcmp(what, "unloaded") == 0 && named) {
        loaded(m, first, rest);
    }
}

// ---- What the editor says ----

static void was_built(char *rest)
{
    set(&the.source, path_absolute(field(&rest)));
    set(&the.out, path_absolute(field(&rest)));
    for (int i = 0; i < the.arg_count; i++) free(the.args[i]);
    the.arg_count = 0;
    while (*rest) {
        the.args = must(realloc(the.args, (size_t)(the.arg_count + 1) * sizeof *the.args));
        the.args[the.arg_count++] = copy(field(&rest));
    }
    build *b = read_build(the.out, NULL);
    if (!b) return; // One saved as it was built, which is built again. A match that asks for this one says so
    bool known = false; // The same files made another simulation before: something outside the project changed
    for (int i = 0; i < the.build_count; i++) {
        const build *had = the.builds[i];
        if (strcmp(had->identity, b->identity) == 0) {
            known = true;
            b->outside = had->outside;
        } else if (!known && same_files(&had->files, &b->files)) {
            b->outside = true;
        }
    }
    build *last = the.newest;
    the.newest = build_keep(b);
    build_drop(last);
    add(b);
    for (match *m = the.matches; m; m = m->next) // One nobody here had built, or which was built before this one
        if (m->held && (!m->runs || strcmp(m->running, b->identity) == 0)) runs(m, m->running);
}

// False where it's to end
static bool hear(char *text)
{
    char *rest = text;
    const char *name = field(&rest), *what = field(&rest);
    if (name[0]) {
        match *m = match_of(name);
        if (strcmp(what, "begin") == 0) {
            if (!m) {
                m = must(calloc(1, sizeof *m));
                m->name = copy(name);
                m->next = the.matches;
                the.matches = m;
            } else { // A page's next program goes on in it, with what its person said
                const int before = m->answer;
                memcpy(m->swapped, m->swapping, sizeof m->swapped);
                let_go(m);
                m->answer = before;
                if (m->swapped[0]) memcpy(m->running, m->swapped, sizeof m->running);
            }
            put_line(name, "share\t%s\t%d", the.machine, always() ? PURR_SHARE_YES : m->answer);
        } else if (m && strcmp(what, "over") == 0) {
            over(m);
        } else if (m) {
            hear_match(m, what, rest);
        }
    } else if (strcmp(what, "built") == 0) {
        was_built(rest);
    } else if (strcmp(what, "always") == 0) {
        the.always_on = field(&rest)[0] == '1';
        for (match *m = the.matches; m && the.always_on; m = m->next) // Yes after all
            if (m->asking || (m->held && m->answer == PURR_SHARE_NO)) {
                dismiss(m);
                answered(m, true);
            }
    } else if (strcmp(what, "answer") == 0) {
        answer(NULL, field(&rest));
    }
    return name[0] || strcmp(what, "over") != 0;
}

// ---- Its folder ----

typedef struct names {
    char **items;
    int count;
} names;

static void add_name(void *user, const char *name, const bool is_dir)
{
    (void)is_dir;
    names *n = user;
    n->items = must(realloc(n->items, (size_t)(n->count + 1) * sizeof *n->items));
    n->items[n->count++] = copy(name);
}

// Taken while a process settles in the folder: of two editors of a project that start together, as Unity's with its virtual
// players do, each could name the machine, and take the folder the other has just made for one left behind. NULL after ten
// seconds, or where the folder can't be written, which is said once something is written.
static sys_lock *start_alone(void)
{
    if (!sys_mkdirs(the.home)) return NULL;
    char *path = path_join(the.home, "start.lock");
    sys_lock *lock = sys_lock_file(path);
    for (const int64_t last = sys_now_ms() + 10000; !lock && sys_now_ms() < last; lock = sys_lock_file(path)) sys_sleep_ms(5);
    free(path);
    return lock;
}

// This process's own folder, with what others left behind gone: a program had it open still, or their editor was ended
static bool settle(void)
{
    the.kept = path_join(the.home, "kept");
    the.run = put("%s/run-%u-%llx", the.home, (unsigned)sys_pid(), (unsigned long long)sys_now_ms());
    char *lock = path_join(the.run, "lock");
    if (!sys_mkdirs(the.run) || !sys_mkdirs(the.kept) || !(the.lock = sys_lock_file(lock))) return false;
    free(lock);
    names in = {0};
    sys_list(the.home, add_name, &in);
    bool alone = true;
    for (int i = 0; i < in.count; i++) {
        char *folder = path_join(the.home, in.items[i]);
        if (strncmp(in.items[i], "run-", 4) == 0 && strcmp(folder, the.run) != 0) {
            char *its = path_join(folder, "lock");
            sys_lock *mine = sys_lock_file(its);
            if (mine) sys_unlock(mine);
            if (mine) sys_remove_tree(folder);
            else alone = false;
            free(its);
        }
        free(folder);
        free(in.items[i]);
    }
    free(in.items);
    if (alone) {
        sys_remove_tree(the.kept);
        sys_mkdirs(the.kept);
    }
    // purr's cache there makes the next edit quick, for one editor of the project at a time
    char *first = path_join(the.home, "build.lock");
    the.first = sys_lock_file(first);
    the.scratch = path_join(the.first ? the.home : the.run, "build");
    free(first);
    return sys_mkdirs(the.scratch);
}

// The same for every editor of this project on this machine, which take each other's builds with nobody asked, and no
// other's: one of a project that was copied to another place or machine is made anew
static void name_machine(void)
{
    char *path = path_join(the.home, "machine"), *computer = sys_machine_name(), *here = put("%s %s", computer, the.home);
    for (int tries = 0; !the.machine && tries < 3; tries++) {
        char *had = sys_read_file(path, NULL);
        if (had && strlen(had) > 33 && had[32] == ' ' && strcmp(had + 33, here) == 0) {
            the.machine = put("%.32s", had);
        } else {
            uint8_t random[16];
            if (!rtc_random(random, sizeof random)) abort();
            char name[33];
            for (size_t i = 0; i < sizeof random; i++) snprintf(name + 2 * i, 3, "%02x", random[i]);
            char *text = put("%s %s", name, here), *part = put("%s/machine", the.run);
            sys_write_text(part, text);
            if (!sys_rename(part, path) || tries == 2) the.machine = copy(name);
            free(text);
            free(part);
        }
        free(had);
    }
    free(path);
    free(computer);
    free(here);
}

int purr_edits(const int argc, char **argv)
{
    the.limit = 145; // A little under what a match waits for it (share.c)
    const char *home = NULL;
    for (int i = 2; i < argc; i++) {
        const char *next = i + 1 < argc ? argv[i + 1] : NULL;
        bool is = false;
        for (size_t e = 0; argv[i][0] == '-' && e < sizeof engines / sizeof *engines; e++) {
            if (strcmp(argv[i] + strspn(argv[i], "-"), engines[e].name) != 0) continue;
            the.is = &engines[e];
            the.kind = (int)e;
            is = true;
        }
        if (is) continue;
        if (next && strcmp(argv[i], "--always") == 0) the.always = path_absolute(argv[++i]);
        else if (next && strcmp(argv[i], "--builder") == 0) the.builder = argv[++i];
        else if (next && strcmp(argv[i], "--limit") == 0) the.limit = atoi(argv[++i]);
        else if (argv[i][0] != '-' && !home) home = argv[i];
        else home = "", i = argc;
    }
    if (!home || !home[0] || !the.is || the.limit <= 0) {
        say_error("an editor runs `purr edits` beside a match, to share edits in it: purr edits <folder> --unity, --godot, --unreal "
                  "or --web, and --always <file>");
        return 2;
    }
#ifdef _WIN32
    _setmode(_fileno(stdin), _O_BINARY);
    _setmode(_fileno(stdout), _O_BINARY);
#endif
    sys_close_inherited(); // The other end of its input may be among them, which it would wait for the end of
    if (!the.builder) the.builder = sys_exe_path();
    if (the.kind == UNITY) sys_set_env("PURR_PLAY_INPUTS", "1");
    the.home = path_absolute(home);
    sys_lock *start = start_alone();
    if (!settle()) {
        say_error("can't write in %s, so no edits are shared in matches: check that the disk has room and that the folder can be written", the.home);
        return 1;
    }
    name_machine();
    if (start) sys_unlock(start);
    gate = sys_gate_new();
    if (!sys_thread_start(read_input, NULL)) abort();
    for (;;) {
        sys_gate_lock(gate);
        while (!said_first && !input_ended && !(worker.thread && worker.done)) sys_gate_wait(gate);
        line *l = said_first;
        if (l && !(said_first = l->next)) said_last = &said_first;
        const bool done = worker.thread && worker.done;
        bool ended = !l && input_ended;
        sys_gate_unlock(gate);
        if (l) {
            ended = !hear(l->text);
            free(l->text);
            free(l);
        }
        if (ended) break;
        if (done) made();
        for (match *m = the.matches; m; m = m->next) look(m);
        start_jobs();
    }
    if (worker.thread) {
        __atomic_store_n(&worker.cancel, true, __ATOMIC_RELEASE);
        sys_thread_join(worker.thread);
    }
    sys_unlock(the.lock);
    sys_remove_tree(the.run); // What a match still has open goes at the next start
    return 0;
}
