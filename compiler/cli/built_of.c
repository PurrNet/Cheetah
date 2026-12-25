#include "built_of.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "build_threads.h"
#include "folders.h"
#include "purr/pack.h"
#include "purr/sha256.h"
#include "sys.h"

#define ID 64
#define REST BUILT_OF "/rest"

// How long a virus scanner that looks at what was just written is waited for, in milliseconds
enum { HELD_MOST = 2000, READ_TRIES = 500 };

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

static bool ends(const char *name, const char *with)
{
    const size_t n = strlen(name), m = strlen(with);
    return n >= m && strcmp(name + n - m, with) == 0;
}

// Other programs read these as they're written again
static bool write_whole(const char *path, const void *bytes, const size_t size)
{
    char *fresh = put("%s.new", path);
    const bool ok = sys_write_file(fresh, bytes, size) && sys_rename_held(fresh, path, HELD_MOST);
    if (!ok) sys_remove(fresh);
    free(fresh);
    return ok;
}

static bool write_files(const char *path, const files *f)
{
    size_t size = 0;
    uint8_t *packed = pack_files(f, &size);
    const bool ok = write_whole(path, packed, size);
    free(packed);
    return ok;
}

// NULL for none. One that's there but can't be read is waited for.
static char *read_held(const char *path, size_t *size)
{
    char *bytes = sys_read_file(path, size);
    for (int tries = 0; !bytes && tries < READ_TRIES && sys_exists(path); tries++) {
        sys_sleep_ms(20);
        bytes = sys_read_file(path, size);
    }
    return bytes;
}

// The next of what `*rest` is left of, cut off at `end`: "" past the last
static char *next(char **rest, const char end)
{
    char *at = *rest, *stop = strchr(at, end);
    if (stop) *stop = '\0';
    *rest = stop ? stop + 1 : at + strlen(at);
    return at;
}

typedef struct lines { // What there can be thousands of
    char *text; // NULL for none
    size_t size, room;
} lines;

static void add_text(lines *to, const char *more)
{
    const size_t n = strlen(more);
    if (to->size + n >= to->room) to->text = must(realloc(to->text, to->room = 2 * to->room + n + 256));
    memcpy(to->text + to->size, more, n + 1);
    to->size += n;
}

static char *file_of(const char *out, const char *identity, const char *ending)
{
    return put("%s/" BUILT_OF "/%.*s%s", out, BUILT_NAME, identity, ending);
}

static text *read_nodes(const char *out)
{
    char *path = path_join(out, "godot.json");
    size_t size = 0;
    char *bytes = sys_read_file(path, &size);
    text *is = bytes ? text_of(bytes, size) : NULL;
    free(bytes);
    free(path);
    return is;
}

static bool same_nodes(const text *a, const text *b) { return a && b ? same_text(a, b) : a == b; }

static bool write_nodes(const char *out, const char *identity, const text *now)
{
    char *path = file_of(out, identity, ".nodes");
    size_t size = 0;
    char *bytes = sys_read_file(path, &size);
    text *had = bytes ? text_of(bytes, size) : NULL;
    const bool ok = same_nodes(had, now) || (now ? write_whole(path, now->bytes, now->size) : sys_remove(path));
    text_drop(had);
    free(bytes);
    free(path);
    return ok;
}

// ---- The build that's under way ----

typedef struct seen { // A file as it is at one time
    char *name;
    uint64_t stamp;
} seen;

typedef struct sight { // ...and all of them, by name
    seen *items;
    int count;
    size_t root; // How much of a path is the folder's
} sight;

struct built_of {
    char *out, *from;
    bool unity;
    sight before; // As the build began
    files sources;
    text *nodes;
    char identity[ID + 1];
    char *key;
    lines rest; // <simulation>.rest
    sys_thread *writer;
    bool compiled, written;
};

static void see(void *user, const char *path, const unsigned long long size)
{
    (void)size;
    static const char *const own[] = {".map", ".hints", ".tmp", ".identities.json", ".prw", ".asks"}; // This machine's own, not built from
    for (size_t i = 0; i < sizeof own / sizeof *own; i++) if (ends(path, own[i])) return;
    sight *s = user;
    s->items = must(realloc(s->items, (size_t)(s->count + 1) * sizeof *s->items));
    s->items[s->count++] = (seen){.name = copy(path + s->root)};
}

static int by_name(const void *a, const void *b) { return strcmp(((const seen *)a)->name, ((const seen *)b)->name); }

typedef struct stamping {
    const char *root;
    sight *s;
} stamping;

static void stamp_one(void *user, const uint32_t i)
{
    const stamping *of = user;
    char *path = put("%s%s", of->root, of->s->items[i].name);
    of->s->items[i].stamp = sys_file_stamp(path);
    free(path);
}

// `threads`: 0 for as many as there are processors. A thousand files' stamps are a twentieth of a second one by one.
static sight look(const built_of *of, const uint32_t threads)
{
    char *root = path_join(of->from, "");
    sight s = {.root = strlen(root)};
    if (of->unity) { // The game is Assets, where everything but its sources and this is Unity's
        char *packages = put("%sAssets/purr.packages", root);
        if (sys_exists(packages)) see(&s, packages, 0);
        free(packages);
    } else {
        folder_find_files(root, see, &s);
        if (s.count) qsort(s.items, (size_t)s.count, sizeof *s.items, by_name);
    }
    build_threads_each((uint32_t)s.count, threads, stamp_one, &(stamping){root, &s});
    free(root);
    return s;
}

static void drop_sight(sight *s)
{
    for (int i = 0; i < s->count; i++) free(s->items[i].name);
    free(s->items);
    *s = (sight){0};
}

built_of *built_of_start(const char *out, const char *from, const bool unity)
{
    built_of *of = must(calloc(1, sizeof *of));
    of->out = copy(out);
    of->from = copy(from);
    of->unity = unity;
    of->before = look(of, 0);
    of->nodes = read_nodes(out);
    return of;
}

void built_of_read(built_of *of, const char *name, const char *bytes, const size_t size)
{
    put_file(&of->sources, name, text_of(bytes, size));
}

// The next that is no source, from `*at` on: NULL past the last
static const seen *next_rest(const built_of *of, const sight *s, int *at)
{
    while (*at < s->count) {
        const seen *one = &s->items[(*at)++];
        if (!find_file(&of->sources, one->name)) return one;
    }
    return NULL;
}

// Whether what isn't a source is as it was before the build read any. Asked once the compile has read them all: one saved
// later is the next build's.
static bool rest_stands(const built_of *of)
{
    sight now = look(of, 1);
    bool same;
    const seen *was, *is;
    int a = 0, b = 0;
    do {
        was = next_rest(of, &of->before, &a);
        is = next_rest(of, &now, &b);
        same = !was == !is && (!was || (was->stamp && was->stamp == is->stamp && strcmp(was->name, is->name) == 0));
    } while (same && was);
    drop_sight(&now);
    return same;
}

// What isn't a source can be hundreds of megabytes, of which a build changes little: a file is copied once, by its stamp
static bool write_rest(built_of *of)
{
    char *folder = path_join(of->out, REST);
    bool ok = true;
    int at = 0;
    for (const seen *one; ok && (one = next_rest(of, &of->before, &at)) != NULL;) {
        uint64_t h = 0xCBF29CE484222325ull ^ one->stamp;
        for (const char *c = one->name; *c; c++) h = (h ^ (uint8_t)*c) * 0x100000001B3ull;
        char *line = put("%016llx\t%s\n", (unsigned long long)h, one->name), *to = put("%s/%.16s", folder, line);
        if (!sys_exists(to)) {
            char *from = path_join(of->from, one->name), *fresh = put("%s.new", to);
            ok = sys_mkdirs(folder) && sys_copy_file(from, fresh) && sys_file_stamp(from) == one->stamp && sys_rename_held(fresh, to, HELD_MOST);
            free(from);
            free(fresh);
        }
        add_text(&of->rest, line);
        free(to);
        free(line);
    }
    free(folder);
    return ok;
}

typedef struct names { // The first BUILT_NAME letters of each of some lines
    char (*items)[BUILT_NAME + 1];
    int count, room;
} names;

static int by_letters(const void *a, const void *b) { return strcmp(a, b); }

static void add_names(names *to, const char *of)
{
    for (const char *line = of; line && *line;) {
        if (to->count == to->room) to->items = must(realloc(to->items, (size_t)(to->room = 2 * to->room + 32) * sizeof *to->items));
        snprintf(to->items[to->count++], sizeof *to->items, "%.*s", (int)strcspn(line, "\n"), line);
        line = strchr(line, '\n');
        if (line) line++;
    }
}

typedef struct sweeping {
    char *folder;
    names kept; // What its files of a build that's kept begin with, in order
} sweeping;

// What no build names any more, and what one that was ended left half written. One that's being read goes the next time.
static void sweep(void *user, const char *name, const bool is_dir)
{
    const sweeping *s = user;
    if (is_dir || strcmp(name, "builds") == 0) return;
    char of[BUILT_NAME + 1];
    snprintf(of, sizeof of, "%.*s", (int)strcspn(name, "."), name);
    if (!ends(name, ".new") && s->kept.count && bsearch(of, s->kept.items, (size_t)s->kept.count, sizeof of, by_letters)) return;
    char *path = path_join(s->folder, name);
    sys_remove(path);
    free(path);
}

static void sweep_in(const char *out, const char *folder, const names kept)
{
    if (kept.count) qsort(kept.items, (size_t)kept.count, sizeof *kept.items, by_letters);
    sweeping of = {path_join(out, folder), kept};
    sys_list(of.folder, sweep, &of);
    free(of.folder);
    free(kept.items);
}

// What no build has any more of what isn't a source. One that goes from the list as this one comes has its own till the next.
static void sweep_rest(const built_of *of)
{
    char *path = path_join(of->out, BUILT_OF "/builds"), *builds = read_held(path, NULL), *last = NULL;
    names kept = {0}, rest = {0};
    add_names(&kept, builds);
    add_names(&rest, of->rest.text);
    bool all = builds || !sys_exists(path); // Or what one of them has isn't known, and all stay
    for (int i = 0; i < kept.count; i++) {
        free(path);
        path = file_of(of->out, kept.items[i], ".rest");
        char *is = kept.items[i][0] ? read_held(path, NULL) : NULL;
        if (is && !(last && strcmp(is, last) == 0)) add_names(&rest, is); // Most have the same as the one after
        if (!is) {
            all = all && !sys_exists(path);
            continue;
        }
        free(last);
        last = is;
    }
    free(last);
    free(path);
    free(builds);
    free(kept.items);
    if (all) sweep_in(of->out, REST, rest);
    else free(rest.items);
}

static void write_sources(void *user)
{
    built_of *of = user;
    char *folder = path_join(of->out, BUILT_OF), *path = path_join(folder, "sources.new"); // Its own once the build is whole
    of->written = sys_mkdirs(folder) && rest_stands(of) && write_rest(of) && write_files(path, &of->sources);
    if (of->written) sweep_rest(of);
    free(path);
    free(folder);
}

void built_of_compiled(built_of *of, const char *identity, const char *key)
{
    snprintf(of->identity, sizeof of->identity, "%s", identity);
    of->key = copy(key);
    text *nodes = read_nodes(of->out); // Its editor writes it after what purr builds from: one of another's says nothing
    of->compiled = strlen(of->identity) == ID && same_nodes(of->nodes, nodes);
    text_drop(nodes);
    if (!of->compiled) return;
    of->writer = sys_thread_start(write_sources, of);
    if (!of->writer) write_sources(of);
}

static void wait_writer(built_of *of)
{
    if (of->writer) sys_thread_join(of->writer);
    of->writer = NULL;
}

// What says whether two packs are the same: the digest a pack's header has (purr/pack.h), or its bytes'
static char *pack_said(const char *out, const char *assets)
{
    if (!assets[0]) return copy("");
    char *path = path_join(out, assets);
    purr_pack_header head;
    FILE *f = fopen(path, "rb");
    const bool whole = f && fread(&head, sizeof head, 1, f) == 1 && memcmp(head.magic, PURR_PACK_MAGIC, sizeof head.magic) == 0;
    if (f) fclose(f);
    uint8_t digest[32];
    if (whole) {
        memcpy(digest, head.digest, sizeof digest);
    } else {
        size_t size = 0;
        char *bytes = sys_read_file(path, &size);
        purr_sha256_of(bytes ? bytes : "", size, digest);
        free(bytes);
    }
    free(path);
    char *said = must(malloc(2 * sizeof digest + 1));
    for (size_t i = 0; i < sizeof digest; i++) snprintf(said + 2 * i, 3, "%02x", digest[i]);
    return said;
}

bool built_of_end(built_of *of, const char *layout, const char *pack, const char *library, const char *assets, const built_of_file left, void *user)
{
    wait_writer(of);
    char *path = path_join(of->out, BUILT_OF "/builds"), *had = sys_read_file(path, NULL);
    lines builds = {0};
    char *fresh = path_join(of->out, BUILT_OF "/sources.new"), *sources = file_of(of->out, of->identity, ".files"), *rest = file_of(of->out, of->identity, ".rest");
    bool known = of->compiled && of->written && sys_rename_held(fresh, sources, HELD_MOST)
              && (of->rest.text ? write_whole(rest, of->rest.text, of->rest.size) : !sys_exists(rest) || sys_remove(rest))
              && write_nodes(of->out, of->identity, of->nodes);
    if (known) {
        char *said = pack ? copy(pack) : pack_said(of->out, assets), *line = put("%s\t%s\t%s\t%s\t%s\t%s", of->identity, of->key, layout, said, library, assets);
        add_text(&builds, line);
        free(line);
        free(said);
    }
    add_text(&builds, "\n");
    int count = 1;
    for (char *more = had; more && *more && count < BUILT_OF_MOST;) {
        const char *line = next(&more, '\n');
        if (!line[0] || strncmp(line, of->identity, ID) == 0) continue;
        add_text(&builds, line);
        add_text(&builds, "\n");
        count++;
    }
    if (!sys_exists(path) && !known) { // Nothing is what this says of it
    } else if (!write_whole(path, builds.text, builds.size)) {
        sys_remove(path); // Or the one before would be the newest
        known = false;
    }
    names kept = {0};
    add_names(&kept, builds.text);
    sweep_in(of->out, BUILT_OF, kept);
    if (known && left) {
        left(user, path);
        left(user, sources);
        if (of->rest.text) left(user, rest);
    }
    free(builds.text);
    free(had);
    free(path);
    free(fresh);
    free(sources);
    free(rest);
    return known;
}

void built_of_free(built_of *of)
{
    if (!of) return;
    wait_writer(of);
    free(of->out);
    free(of->from);
    free(of->key);
    free(of->rest.text);
    drop_sight(&of->before);
    drop_files(&of->sources);
    text_drop(of->nodes);
    free(of);
}

// ---- Whoever reads it ----

// The line of `identity`'s build, or with NULL the newest's: NULL for none
static char *line_of(const char *out, const char *identity)
{
    char *path = path_join(out, BUILT_OF "/builds"), *lines = read_held(path, NULL), *found = NULL;
    free(path);
    for (char *rest = lines; rest && *rest && !found;) {
        const char *line = next(&rest, '\n');
        if (strlen(line) > ID && (!identity || strncmp(line, identity, ID) == 0)) found = copy(line);
        if (!identity) break;
    }
    free(lines);
    return found;
}

bool built_of_newest(const char *out, const char *identity, const char *key)
{
    char *line = line_of(out, NULL), *rest = line;
    const char *is = line ? next(&rest, '\t') : "", *with = line ? next(&rest, '\t') : "";
    const bool same = line && (!identity || strcmp(is, identity) == 0) && (!key || strcmp(with, key) == 0);
    free(line);
    return same;
}

void built_of_stands(const char *out)
{
    text *nodes = read_nodes(out);
    char *line = nodes ? line_of(out, NULL) : NULL;
    if (line) {
        line[ID] = '\0';
        write_nodes(out, line, nodes);
    }
    free(line);
    text_drop(nodes);
}

static text *read_text(const char *path)
{
    size_t size = 0;
    char *bytes = read_held(path, &size);
    text *is = bytes ? text_of(bytes, size) : NULL;
    free(bytes);
    return is;
}

bool built_of_load(const char *out, const char *identity, const files *had, const files *had_rest, built *b)
{
    *b = (built){0};
    char *line = line_of(out, identity);
    if (!line) return false;
    char *fields = line;
    snprintf(b->identity, sizeof b->identity, "%s", next(&fields, '\t'));
    next(&fields, '\t'); // The key
    b->layout = copy(next(&fields, '\t'));
    b->pack = copy(next(&fields, '\t'));
    b->library = copy(next(&fields, '\t'));
    b->assets = copy(next(&fields, '\t'));
    free(line);
    char *path = file_of(out, b->identity, ".files");
    size_t size = 0;
    char *bytes = read_held(path, &size);
    bool ok = bytes && unpack_files((const uint8_t *)bytes, size, UINT64_MAX, &b->files);
    free(bytes);
    free(path);
    for (int i = 0; had && i < b->files.count; i++) {
        const file *same = find_file(had, b->files.items[i].name);
        if (same && same_text(same->is, b->files.items[i].is)) put_file(&b->files, same->name, text_keep(same->is));
    }
    path = file_of(out, b->identity, ".rest");
    char *names = read_held(path, NULL);
    free(path);
    for (char *rest = names; ok && rest && *rest;) {
        const char *in = next(&rest, '\t'), *name = next(&rest, '\n');
        const file *same = had_rest ? find_file(had_rest, in) : NULL;
        path = put("%s/" REST "/%s", out, in);
        text *is = same ? text_keep(same->is) : read_text(path);
        free(path);
        ok = is != NULL;
        if (!ok) break;
        put_file(&b->rest, in, text_keep(is));
        put_file(&b->files, name, is);
    }
    free(names);
    path = file_of(out, b->identity, ".nodes");
    if (ok) b->nodes = read_text(path);
    free(path);
    if (!ok) built_drop(b);
    return ok;
}

bool built_of_save(const built *b, const char *out, const char *library)
{
    char *folder = path_join(out, REST);
    lines rest = {0};
    bool ok = sys_mkdirs(folder);
    files sources = {0};
    for (int i = 0; ok && i < b->files.count; i++) {
        const file *f = &b->files.items[i], *in = NULL;
        for (int k = 0; k < b->rest.count && !in; k++) if (b->rest.items[k].is == f->is) in = &b->rest.items[k];
        if (!in) {
            put_file(&sources, f->name, text_keep(f->is));
            continue;
        }
        char *path = path_join(folder, in->name), *line = put("%s\t%s\n", in->name, f->name);
        ok = sys_write_file(path, (const char *)in->is->bytes, in->is->size);
        add_text(&rest, line);
        free(line);
        free(path);
    }
    free(folder);
    char *path = file_of(out, b->identity, ".files");
    ok = ok && write_files(path, &sources);
    drop_files(&sources);
    free(path);
    path = file_of(out, b->identity, ".rest");
    ok = ok && (!rest.text || sys_write_text(path, rest.text)) && write_nodes(out, b->identity, b->nodes);
    free(path);
    free(rest.text);
    char *line = put("%s\t\t%s\t%s\t%s\t\n", b->identity, b->layout, b->pack, library);
    path = path_join(out, BUILT_OF "/builds");
    ok = ok && sys_write_text(path, line);
    free(path);
    free(line);
    return ok;
}

void built_drop(built *b)
{
    free(b->layout);
    free(b->pack);
    free(b->library);
    free(b->assets);
    text_drop(b->nodes);
    drop_files(&b->files);
    drop_files(&b->rest);
    *b = (built){0};
}
