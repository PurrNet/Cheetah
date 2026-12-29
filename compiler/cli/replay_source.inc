// Included by build.c. The source of a replay file (purr replay --source): the game's code as Purr, what a front end wrote
// of its scenes, its packages that don't come with purr, and the files its assets name, in one file a purr can build the
// match from again. purrnet.dev keeps it beside the replay file, to look into a match that went wrong, and so that a match
// played with an older Cheetah can be shown by a newer one (cameras, names) once a build of it is seen to run the same.
//
// It's a file of files.h's kind. The game and each of its packages are folders in it, laid out as they were from one
// another's files' point of view, each with a purr.packages of its own, so that unpacked it's a game like any other. What
// a folder can't say is in SOURCE_HEADER, a line each: the build's symbols, its texts from no file, in their order. The
// packages that come with purr aren't in it: whichever purr builds it has its own. No path of this machine is.
//
// Whether nothing is missing isn't guessed: the source is compiled as soon as it's written, and is the game's when it
// makes the very simulation the game's build has (source_check).

#include "lexer.h"

#define SOURCE_FORMAT "purr source 1"
#define SOURCE_HEADER "source"
#define SOURCE_MOST ((uint64_t)1 << 30) // What one can come to, unpacked: it's from whoever made it

typedef struct source_text { // What a front end gave the compiler as a file it has not written
    char *path, *package;    // `package` NULL for the game's
    char *text;
} source_text;

struct replay_source {
    char *simulation; // 64 hex digits
    char *version;    // The purr's that built the game
    char *scene;      // --scene, or NULL
    bool dev;
    file_list defines;
    source_text *texts;
    int text_count;
    file_list inputs;   // The .purr files the game's build compiled, as they were given to it
    file_list packages; // ...and the package of each, "" for the game's
    // Of one that was read, in the folder it was unpacked in:
    char *folder; // The game's
    char *at;     // Where its texts' paths are from. NULL where it has none
    file_list libraries;     // C libraries of other systems, which a build only counts: where each would be...
    uint8_t (*digests)[32]; // ...and its SHA-256
};

static void source_free(replay_source *s)
{
    for (int i = 0; i < s->text_count; i++) {
        free(s->texts[i].path);
        free(s->texts[i].package);
        free(s->texts[i].text);
    }
    free(s->texts);
    free(s->simulation);
    free(s->version);
    free(s->scene);
    free(s->folder);
    free(s->at);
    free(s->digests);
    free_files(&s->defines);
    free_files(&s->inputs);
    free_files(&s->packages);
    free_files(&s->libraries);
    *s = (replay_source){0};
}

static void source_add_text(replay_source *s, const char *path, const char *package, const char *text)
{
    s->texts = realloc(s->texts, sizeof *s->texts * (size_t)(s->text_count + 1));
    if (!s->texts) abort();
    s->texts[s->text_count++] = (source_text){copy_text(path), package && *package ? copy_text(package) : NULL, copy_text(text)};
}

// What a build is about to compile
static void source_take(replay_source *s, const compile_input *inputs, const int count)
{
    source_free(s);
    for (int i = 0; i < count; i++) {
        if (inputs[i].builtin_package) continue;
        if (inputs[i].text) {
            source_add_text(s, inputs[i].path, inputs[i].package, inputs[i].text);
            continue;
        }
        add_file(&s->inputs, inputs[i].path);
        add_file(&s->packages, inputs[i].package ? inputs[i].package : "");
    }
}

// ---------------------------------------------------------------------------
// Writing one

// The game's folder or a package's. What its files name can be outside it ("../shared/rules.h"), so it's put as many
// folders deep as the farthest of them is above it, under the names those folders have.
typedef struct source_root {
    char *folder; // Absolute, without dots, ending in '/'
    char name[16];
    int up;
} source_root;

typedef struct source_writer {
    const build *b;
    const replay_source *of;
    source_root *roots; // The game's, then its packages' in their order, with no folder for one that comes with purr
    file_list paths;    // Each file's, absolute and without dots...
    int *owners;        // ...whose it is, by root...
    bool *c_side;       // ...and whether it's there for the C alone
    files out;
    sb header;
    bool ok;
} source_writer;

static bool same_letter_of_path(char a, char b)
{
#ifdef _WIN32
    if (a >= 'A' && a <= 'Z') a = (char)(a - 'A' + 'a');
    if (b >= 'A' && b <= 'Z') b = (char)(b - 'A' + 'a');
#endif
    return a == b;
}

// How much of `folder` (ending in '/') `path` starts with, in whole folders: 0 for another drive
static size_t shared_folders(const char *folder, const char *path)
{
    size_t shared = 0;
    for (size_t i = 0; folder[i] && path[i] && same_letter_of_path(folder[i], path[i]); i++) {
        if (folder[i] == '/') shared = i + 1;
    }
    return shared;
}

// Makes room for `path` (without dots) beside what `root` has
static bool source_reach(source_writer *w, const int root, const char *path)
{
    source_root *r = &w->roots[root];
    const size_t shared = shared_folders(r->folder, path);
    if (!shared) {
        say_error("%s is on another drive than %s, which reads it, so the game's source can't have it. Move it to the same drive",
                  path, r->folder);
        w->ok = false;
        return false;
    }
    int up = 0;
    for (const char *p = r->folder + shared; *p; p++) up += *p == '/';
    if (up > r->up) r->up = up;
    return true;
}

// A path from the working folder, whole and without dots. Links in it stay: the game's files name each other through them.
static char *source_whole_path(const char *path)
{
    if (path[0] == '/' || path[0] == '\\' || (path[0] && path[1] == ':')) return without_dots(path);
    char *here = path_absolute("."), *joined = path_join(here, path), *out = without_dots(joined);
    free(here);
    free(joined);
    return out;
}

static void source_file(source_writer *w, const int root, const char *path, const bool c_side)
{
    char *plain = source_whole_path(path);
    bool known = !source_reach(w, root, plain);
    for (int i = 0; i < w->paths.count && !known; i++) {
        known = w->owners[i] == root && strcmp(w->paths.items[i], plain) == 0;
        if (known) w->c_side[i] &= c_side;
    }
    if (!known) {
        add_file(&w->paths, plain);
        w->owners = realloc(w->owners, sizeof *w->owners * (size_t)w->paths.count);
        w->c_side = realloc(w->c_side, sizeof *w->c_side * (size_t)w->paths.count);
        if (!w->owners || !w->c_side) abort();
        w->owners[w->paths.count - 1] = root;
        w->c_side[w->paths.count - 1] = c_side;
    }
    free(plain);
}

// Where a file or a folder that was reached (source_reach) is in the source
static char *source_place(const source_writer *w, const int root, const char *path)
{
    const source_root *r = &w->roots[root];
    size_t base = strlen(r->folder);
    for (int up = 0; up < r->up; up++) {
        base--;
        while (base && r->folder[base - 1] != '/') base--;
    }
    return format("%s/%s", r->name, path + base);
}

// Which root a source file is of: the deepest folder it's in, as a package can be in the game's
static int source_owner(const source_writer *w, const char *path)
{
    char *plain = source_whole_path(path);
    int owner = 0;
    size_t most = 0;
    for (int i = 0; i <= w->b->packages.count; i++) {
        const char *folder = w->roots[i].folder;
        const size_t n = folder ? strlen(folder) : 0;
        if (n > most && shared_folders(folder, plain) == n) {
            most = n;
            owner = i;
        }
    }
    free(plain);
    return owner;
}

// Puts a map of a front end's lines without the paths of this machine: a file of the project is named from its folder
static void source_put_map(source_writer *w, const char *name, const char *text)
{
    sb out = {0};
    for (const char *p = text; *p;) {
        const size_t n = strcspn(p, "\t\n");
        const char *from = p;
        const bool rooted = n && (p[0] == '/' || p[0] == '\\' || (n > 1 && p[1] == ':'));
        for (size_t i = 0; rooted && i < n; i++) {
            if (p[i] == '/' || p[i] == '\\') from = p + i + 1;
        }
        sb_putn(&out, from, n - (size_t)(from - p));
        if (p[n]) sb_putn(&out, p + n, 1);
        p += n + (p[n] != '\0');
    }
    put_file(&w->out, name, text_of(out.data ? out.data : "", out.len));
}

static void source_put_file(source_writer *w, const int i)
{
    const char *path = w->paths.items[i];
    char *name = source_place(w, w->owners[i], path);
    size_t size = 0;
    char *bytes = sys_read_file(path, &size);
    if (!bytes) {
        say_error("can't read %s", path);
        w->ok = false;
    } else if (has_extension(path, ".map")) source_put_map(w, name, bytes);
    else if (!w->c_side[i] || !is_library(path) || lib_identify_file(path).platform == LIB_WEB)
        put_file(&w->out, name, text_of(bytes, size));
    else { // Another system's: no part of a replay file, but the game's identity counts its bytes
        uint8_t digest[32];
        purr_sha256_of(bytes, size, digest);
        sb_put(&w->header, "library\t");
        for (int k = 0; k < 32; k++) sb_printf(&w->header, "%02x", digest[k]);
        sb_printf(&w->header, "\t%s\n", name);
    }
    free(bytes);
    free(name);
}

// The package of the build that `line`, of a package whose folder is `base`, stands for: -1 for none
static int source_needed(const game_packages *packages, const package_line *line, const char *base)
{
    char *folder = packages_folder(line, base);
    int found = -1;
    for (int i = 0; i < packages->count && found < 0; i++) {
        const package *p = &packages->items[i];
        if ((folder && shared_folders(p->folder, folder) == strlen(p->folder) && strlen(folder) == strlen(p->folder))
            || (!line->local && p->line && strcmp(p->line->source, line->source) == 0)) found = i; // At the commit the game chose
    }
    free(folder);
    return found;
}

// Puts root `from`'s purr.packages line for package `to`
static void source_put_need(const source_writer *w, sb *out, const int from, const int to)
{
    const package *p = &w->b->packages.items[to];
    if (!w->roots[to + 1].folder) {
        sb_printf(out, "%s\n", p->line->source);
        return;
    }
    char *here = source_place(w, from, w->roots[from].folder), *there = source_place(w, to + 1, w->roots[to + 1].folder);
    for (const char *c = here; *c; c++) {
        if (*c == '/') sb_put(out, "../");
    }
    sb_printf(out, "%.*s\n", (int)strlen(there) - 1, there); // Without its last '/'
    free(here);
    free(there);
}

static void source_put_manifests(source_writer *w)
{
    const game_packages *packages = &w->b->packages;
    for (int root = 0; root <= packages->count; root++) {
        if (!w->roots[root].folder || (!root && !packages->count)) continue;
        sb out = {0};
        if (root) {
            const package *p = &packages->items[root - 1];
            sb_printf(&out, "package %s\n", p->name);
            for (int i = 0; i < p->file.count; i++) {
                const int need = source_needed(packages, &p->file.lines[i], p->folder);
                if (need >= 0 && need != root - 1) source_put_need(w, &out, root, need);
            }
        } else for (int i = 0; i < packages->count; i++) source_put_need(w, &out, 0, i);
        char *folder = source_place(w, root, w->roots[root].folder), *name = format("%s%s", folder, PACKAGES_FILE);
        put_file(&w->out, name, text_of(out.data, out.len));
        free(folder);
        free(name);
    }
}

static bool source_line_ok(const char *text) { return !strpbrk(text, "\t\r\n"); }

// Writes the source of the game `b` built last to `path`. False after saying why it can't be.
static bool source_write(const build *b, const replay_source *of, const char *path)
{
    source_writer w = {.b = b, .of = of, .ok = true};
    const int count = b->packages.count;
    w.roots = calloc((size_t)count + 1, sizeof *w.roots);
    if (!w.roots) abort();
    for (int i = 0; i <= count; i++) {
        const package *p = i ? &b->packages.items[i - 1] : NULL;
        if (p && p->line && p->line->builtin) continue;
        char *folder = path_join(p ? p->folder : b->folder, "");
        w.roots[i].folder = without_dots(folder);
        free(folder);
        if (i) snprintf(w.roots[i].name, sizeof w.roots[i].name, "package%d", i);
        else snprintf(w.roots[i].name, sizeof w.roots[i].name, "game");
    }

    // Its code, with the maps of what a front end wrote it from
    for (int i = 0; i < of->inputs.count; i++) {
        int root = 0;
        for (int k = 0; k < count; k++) {
            if (strcmp(b->packages.items[k].name, of->packages.items[i]) == 0) root = k + 1;
        }
        source_file(&w, root, of->inputs.items[i], false);
        char *map = format("%s.map", of->inputs.items[i], NULL);
        if (sys_exists(map)) source_file(&w, root, map, false);
        free(map);
    }
    char *here = of->text_count ? source_whole_path("") : NULL;
    if (here) source_reach(&w, 0, here);
    for (int i = 0; i < of->text_count; i++) {
        char *map = format("%s.map", of->texts[i].path, NULL);
        if (sys_exists(map)) source_file(&w, 0, map, false);
        free(map);
    }
    // Its C, and its packages'
    for (int i = 0; i <= count; i++) {
        if (!w.roots[i].folder) continue;
        file_list own = own_files_of(w.roots[i].folder, c_side_extensions);
        for (int k = 0; k < own.count; k++) source_file(&w, i, own.items[k], true);
        free_files(&own);
        c_outside outside = c_outside_of(w.roots[i].folder, c_side_extensions);
        for (int k = 0; k < outside.files.count; k++) source_file(&w, i, outside.files.items[k], true);
        free_c_outside(&outside);
    }
    // What its assets are made of
    for (int i = 0; i + 1 < b->info.read_count; i += 2) {
        const char *source = b->info.read_files[i];
        source_file(&w, *source ? source_owner(&w, source) : 0, b->info.read_files[i + 1], false);
    }

    sb_printf(&w.header, SOURCE_FORMAT "\npurr\t%s\nsimulation\t%s\n", PURR_VERSION, b->info.simulation);
    if (w.ok) { // Every file is known, and so how deep each folder goes
        char *folder = source_place(&w, 0, w.roots[0].folder);
        sb_printf(&w.header, "folder\t%s\n", folder);
        free(folder);
        for (int i = 0; i < w.paths.count && w.ok; i++) source_put_file(&w, i);
        source_put_manifests(&w);
    }
    if (w.ok && here) {
        char *at = source_place(&w, 0, here);
        sb_printf(&w.header, "at\t%s\n", at);
        free(at);
    }
    if (b->opts->dev) sb_put(&w.header, "dev\n");
    if (b->opts->scene) sb_printf(&w.header, "scene\t%s\n", b->opts->scene);
    for (int i = 0; i < b->opts->define_count; i++) sb_printf(&w.header, "define\t%s\n", b->opts->defines[i]);
    for (int i = 0; i < of->text_count && w.ok; i++) {
        const source_text *t = &of->texts[i];
        if (!source_line_ok(t->path)) {
            say_error("a file's name can't have a tab or a line break in it: %s", t->path);
            w.ok = false;
        }
        char name[32];
        snprintf(name, sizeof name, "texts/%d.purr", i);
        put_file(&w.out, name, text_of(t->text, strlen(t->text)));
        sb_printf(&w.header, "text\t%s\t%s\t%s\n", name, t->package ? t->package : "", t->path);
    }
    if (w.ok) {
        put_file(&w.out, SOURCE_HEADER, text_of(w.header.data, w.header.len));
        size_t size = 0;
        uint8_t *bytes = pack_files(&w.out, &size);
        w.ok = sys_write_file(path, (const char *)bytes, size);
        if (!w.ok) say_cant_write(path);
        free(bytes);
    }
    drop_files(&w.out);
    free(here);
    for (int i = 0; i <= count; i++) free(w.roots[i].folder);
    free(w.roots);
    free(w.owners);
    free(w.c_side);
    free_files(&w.paths);
    return w.ok;
}

// ---------------------------------------------------------------------------
// Reading one

// Whether a file's name stays in the folder it's unpacked in, on any system
static bool source_name_ok(const char *name)
{
    if (!*name || strpbrk(name, "\\:")) return false;
    for (const char *p = name;;) {
        const size_t n = strcspn(p, "/");
        if (!n || (n == 1 && p[0] == '.') || (n == 2 && p[0] == '.' && p[1] == '.')) return false;
        if (!p[n]) return true;
        p += n + 1;
    }
}

// A folder's, which ends in '/'
static char *source_folder(const char *work, const char *name)
{
    char *plain = copy_text(name);
    size_t n = strlen(plain);
    if (n && plain[n - 1] == '/') plain[--n] = '\0';
    char *out = source_name_ok(plain) ? path_join(work, plain) : NULL;
    free(plain);
    return out;
}

static bool source_digest(const char *text, uint8_t out[32])
{
    if (strlen(text) != 64 || strspn(text, "0123456789abcdef") != 64) return false;
    for (int i = 0; i < 32; i++) {
        const char pair[3] = {text[2 * i], text[2 * i + 1], '\0'};
        out[i] = (uint8_t)strtoul(pair, NULL, 16);
    }
    return true;
}

// One line of the header, split at its tabs
static bool source_read_line(replay_source *s, const files *held, const char *work, char *line)
{
    char *parts[4] = {line, "", "", ""};
    int count = 1;
    for (char *tab; count < 4 && (tab = strchr(parts[count - 1], '\t'));) {
        *tab = '\0';
        parts[count++] = tab + 1;
    }
    if (count == 1 && strcmp(line, "dev") == 0) {
        s->dev = true;
        return true;
    }
    if (count == 2) {
        if (strcmp(line, "define") == 0) {
            if (!lex_define_ok(parts[1])) return false;
            add_file(&s->defines, parts[1]);
            return true;
        }
        const bool folder = strcmp(line, "folder") == 0, at = strcmp(line, "at") == 0;
        char **into = folder ? &s->folder : at ? &s->at : strcmp(line, "purr") == 0 ? &s->version
                    : strcmp(line, "simulation") == 0 ? &s->simulation : strcmp(line, "scene") == 0 ? &s->scene : NULL;
        if (!into || *into) return false;
        *into = folder || at ? source_folder(work, parts[1]) : copy_text(parts[1]);
        uint8_t digest[32];
        return *into && (into != &s->simulation || source_digest(parts[1], digest));
    }
    if (count == 3 && strcmp(line, "library") == 0) {
        s->digests = realloc(s->digests, sizeof *s->digests * (size_t)(s->libraries.count + 1));
        if (!s->digests) abort();
        if (!source_name_ok(parts[2]) || !source_digest(parts[1], s->digests[s->libraries.count])) return false;
        char *path = path_join(work, parts[2]);
        add_file(&s->libraries, path);
        free(path);
        return true;
    }
    if (count == 4 && strcmp(line, "text") == 0) {
        const file *f = find_file(held, parts[1]);
        if (!f) return false;
        source_add_text(s, parts[3], parts[2], (const char *)f->is->bytes);
        return true;
    }
    return false;
}

// Unpacks the source at `path` into `work`, an empty folder. False after saying what's wrong.
static bool source_read(const char *path, const char *work, replay_source *s)
{
    *s = (replay_source){0};
    size_t size = 0;
    char *bytes = sys_read_file(path, &size);
    if (!bytes) {
        say_error("can't read %s", path);
        return false;
    }
    files held = {0};
    const bool unpacked = unpack_files((const uint8_t *)bytes, size, SOURCE_MOST, &held);
    free(bytes);
    const file *header = unpacked ? find_file(&held, SOURCE_HEADER) : NULL;
    const size_t format_size = strlen(SOURCE_FORMAT "\n");
    bool ok = header && header->is->size > format_size;
    if (ok && memcmp(header->is->bytes, SOURCE_FORMAT "\n", format_size) != 0) {
        say_error("%s was made by a newer Cheetah. Update Cheetah and try again", path);
        drop_files(&held);
        return false;
    }
    char *text = ok ? copy_text((const char *)header->is->bytes + format_size) : NULL;
    for (char *line = text; ok && line && *line;) {
        char *end = strchr(line, '\n');
        if (end) *end = '\0';
        ok = source_read_line(s, &held, work, line);
        line = end ? end + 1 : NULL;
    }
    free(text);
    ok = ok && s->folder && s->simulation && s->version && (s->at || !s->text_count);
    for (int i = 0; ok && i < held.count; i++) ok = source_name_ok(held.items[i].name);
    if (!ok) say_error("%s isn't a source `purr replay --source` wrote, or it's cut short", path);
    for (int i = 0; ok && i < held.count; i++) {
        if (strncmp(held.items[i].name, "texts/", 6) == 0) continue;
        char *to = path_join(work, held.items[i].name), *folder = path_dir(to);
        ok = sys_mkdirs(folder) && sys_write_file(to, (const char *)held.items[i].is->bytes, held.items[i].is->size);
        if (!ok) say_cant_write(to);
        free(folder);
        free(to);
    }
    if (ok) ok = sys_mkdirs(s->folder) && (!s->at || sys_mkdirs(s->at));
    drop_files(&held);
    return ok;
}

// The texts of a source, after the game's own files as its build had them
static compile_input *source_inputs(const replay_source *s, compile_input *inputs, int *count)
{
    inputs = realloc(inputs, sizeof *inputs * (size_t)(*count + s->text_count + 1));
    if (!inputs) abort();
    for (int i = 0; i < s->text_count; i++)
        inputs[(*count)++] = (compile_input){.path = s->texts[i].path, .package = s->texts[i].package, .text = s->texts[i].text};
    return inputs;
}

// The libraries under `folder` a source only counts, beside the files that are there
static void source_libraries(const replay_source *s, const char *folder, file_list *out)
{
    char *prefix = path_join(folder, "");
    for (int i = 0; i < s->libraries.count; i++) {
        if (strncmp(s->libraries.items[i], prefix, strlen(prefix)) == 0) add_file(out, s->libraries.items[i]);
    }
    free(prefix);
}

static bool source_library_digest(const replay_source *s, const char *path, uint8_t out[32])
{
    for (int i = 0; i < s->libraries.count; i++) {
        if (strcmp(s->libraries.items[i], path) != 0) continue;
        memcpy(out, s->digests[i], 32);
        return true;
    }
    return false;
}
