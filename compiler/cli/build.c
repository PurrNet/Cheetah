#include "build.h"

#include <ctype.h>
#include <limits.h>
#include <stdint.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "android.h"
#include "assets.h"
#include "asset_files.h"
#include "asset_sizes.h"
#include "build_report.h"
#include "built_of.h"
#include "common.h"
#include "compile.h"
#include "declared.h"
#include "fetch.h"
#include "json.h"
#include "folders.h"
#include "hulls.h"
#include "libraries.h"
#include "line.h"
#include "packages.h"
#include "packages_cmd.h"
#include "schedule_text.h"
#include "serve.h"
#include "server_check.h"
#include "say.h"
#include "sys.h"
#include "toolchain.h"
#include "unity_assets.h"
#include "unity_code.h"
#include "purr/pack.h"
#include "purr/sha256.h"
#include "purr/tweaks.h"
#include "build_threads.h"

#ifdef PURR_EMBEDDED_CLANG
#include <zlib.h>
#endif

#ifndef PURR_VERSION
#define PURR_VERSION "0.0.0-dev"
#endif

static struct {
    atomic_flag lock;
    char label[1024];
    char stage[128];
    bool build_program, succeeded;
    int game_generation;
    int completed, total;
    bool percent_only; // Parsing shows a percentage; C/C++ also shows its file count.
    int64_t started;
} feedback = {.lock = ATOMIC_FLAG_INIT};
static sys_activity *build_activity;

static void lock_feedback(void)
{
    while (atomic_flag_test_and_set_explicit(&feedback.lock, memory_order_acquire)) { }
}

static void unlock_feedback(void)
{
    atomic_flag_clear_explicit(&feedback.lock, memory_order_release);
}

static void draw_feedback_locked(const bool finished, const bool retain)
{
    char label[sizeof feedback.label];
    memcpy(label, feedback.label, sizeof label);
    const int completed = feedback.completed, total = feedback.total;
    const bool percent_only = feedback.percent_only;
    const int64_t elapsed = sys_now_ms() - feedback.started;
    // Fast stages leave no transient or completed row. Diagnostics are emitted separately.
    if (elapsed < 500) return;
    enum { WIDTH = 24, MARKER = 4, TRAVEL = WIDTH - MARKER, LABEL_WIDTH = 48 };
    char bar[WIDTH + 1];
    memset(bar, ' ', WIDTH);
    if (finished || total) {
        const int filled = finished ? WIDTH : completed * WIDTH / total;
        for (int i = 0; i < WIDTH; i++) bar[i] = i < filled ? '=' : i == filled ? '>' : ' ';
    } else {
        const int frame = (int)((elapsed / 100) % (TRAVEL * 2));
        const int at = frame <= TRAVEL ? frame : TRAVEL * 2 - frame;
        memcpy(bar + at, "====", MARKER);
    }
    bar[WIDTH] = '\0';
    char text[96];
    if (total && percent_only) snprintf(text, sizeof text, "[%s] %3d%%  %.1fs", bar, completed * 100 / total, (double)elapsed / 1000.0);
    else if (total) snprintf(text, sizeof text, "[%s] %3d%%  %d/%d  %.1fs", bar, completed * 100 / total,
                        completed, total, (double)elapsed / 1000.0);
    else snprintf(text, sizeof text, "[%s] %.1fs", bar, (double)elapsed / 1000.0);
    if (finished || retain) {
        char summary[384];
        if (finished) snprintf(summary, sizeof summary, "%-*.*s [%s] 100%%  in %.1fs", LABEL_WIDTH, LABEL_WIDTH, feedback.stage, bar, (double)elapsed / 1000.0);
        else snprintf(summary, sizeof summary, "%-*.*s %s", LABEL_WIDTH, LABEL_WIDTH, feedback.stage, text);
        line_clear();
        line_draw(summary);
        line_end();
    } else {
        char aligned[256];
        snprintf(aligned, sizeof aligned, "%-*.*s %s", LABEL_WIDTH, LABEL_WIDTH, label, text);
        line_draw(aligned);
    }
}

static void draw_build_feedback(void *user, const bool done)
{
    (void)user;
    lock_feedback();
    if (done) {
        // An error keeps its last observed progress.
        draw_feedback_locked(feedback.succeeded, true);
    } else draw_feedback_locked(false, false);
    unlock_feedback();
}

// Nested build steps share one display; the scope which starts it ends it.
static bool begin_build_feedback(void)
{
    if (build_activity || say_is_json() || !sys_is_terminal()) return false;
    (void)say_colored(); // Before stderr capture: preserve terminal diagnostics.
    feedback.stage[0] = '\0';
    feedback.percent_only = false;
    feedback.build_program = false;
    feedback.game_generation = 0;
    snprintf(feedback.label, sizeof feedback.label, "Preparing build");
    feedback.completed = feedback.total = 0;
    feedback.started = sys_now_ms();
    build_activity = sys_activity_begin(draw_build_feedback, NULL);
    return build_activity != NULL;
}

static void end_build_feedback(const bool succeeded)
{
    lock_feedback();
    feedback.succeeded = succeeded;
    unlock_feedback();
    sys_activity *activity = build_activity;
    build_activity = NULL;
    sys_activity_end(activity);
}

// Call with the feedback lock held. Detail changes within a stage keep its timer and row.
static void feedback_stage(const char *stage)
{
    if (strcmp(feedback.stage, stage) == 0) return;
    if (*feedback.stage) draw_feedback_locked(true, false);
    snprintf(feedback.stage, sizeof feedback.stage, "%s", stage);
    feedback.stage[0] = (char)toupper((unsigned char)feedback.stage[0]);
    feedback.started = sys_now_ms();
    feedback.completed = feedback.total = 0;
    feedback.percent_only = false;
}

// A step of the build: `step` in its report and redirected output, and `shown` (or `step`) in the terminal's
// display, a capital first, as its stages' labels are (purr_progress, build_progress).
static void build_step_shown(const char *step, const char *shown)
{
    build_report_stage(step);
    if (build_activity) {
        lock_feedback();
        char label[sizeof feedback.stage];
        snprintf(label, sizeof label, "%s", shown ? shown : step);
        label[0] = (char)toupper((unsigned char)label[0]);
        feedback_stage(label);
        snprintf(feedback.label, sizeof feedback.label, "%s", feedback.stage);
        unlock_feedback();
        return;
    }
    say_progress(step, NULL, 0, 0, sys_is_terminal() ? NULL : step);
}

static void build_step(const char *step)
{
    build_step_shown(step, NULL);
}

static void purr_progress(const char *stage, const char *detail, const int completed, const int total)
{
    if (!build_activity && !say_is_json()) return;
    // Keep the filename visible even when the source is an absolute path.
    if (detail) {
        for (const char *p = detail; *p; p++) {
            if (*p == '/' || *p == '\\') detail = p + 1;
        }
    }
    if (!build_activity) {
        say_progress(stage, detail, completed, total, NULL);
        return;
    }
    lock_feedback();
    if (strcmp(stage, "Running build code") == 0)
        feedback.build_program = detail && strcmp(detail, "making its program") == 0;
    if (strcmp(stage, "Checking Purr") == 0) feedback.build_program = false;
    if (strcmp(stage, "Generating C") == 0) {
        stage = feedback.build_program ? "Generating C for the asset build program"
              : ++feedback.game_generation == 1 ? "Generating game C" : "Generating asset data and finalizing game C";
    }
    const char *group = stage;
    // codegen reports packing and generation several times within this one program build.
    if (feedback.build_program) group = "Preparing asset build program";
    if (strcmp(stage, "Running build code") == 0 && !feedback.build_program) {
        group = detail ? "Compiling asset build program" : "Running asset build program";
        stage = group;
        detail = NULL;
    }
    // Checking imports assets as declarations are visited: keep those interleaved notifications together.
    if (strcmp(stage, "Checking Purr") == 0 || strcmp(stage, "Importing asset") == 0)
        group = "Checking Purr and importing assets";
    if (!feedback.build_program && strcmp(stage, "Packing asset") == 0) group = "Packing assets";
    feedback_stage(group);
    snprintf(feedback.label, sizeof feedback.label, "%s%s%s", stage, detail && *detail ? ": " : "", detail ? detail : "");
    // Other compiler counts cover importing plus packing, rather than this stage alone.
    feedback.completed = strcmp(stage, "Parsing Purr") == 0 ? completed : 0;
    feedback.total = strcmp(stage, "Parsing Purr") == 0 ? total : 0;
    feedback.percent_only = true;
    unlock_feedback();
}

static void build_progress(const int completed, const int total, const char *files)
{
    lock_feedback();
    feedback_stage("Compiling C/C++");
    snprintf(feedback.label, sizeof feedback.label, "%s%s%s", *files ? "Compiled C/C++" : "Compiling C/C++",
             *files ? ": " : "", files);
    feedback.completed = completed;
    feedback.total = total;
    feedback.percent_only = false; // Files
    unlock_feedback();
}

// A growable argv for sys_run, ending with NULL.
typedef struct args {
    const char **items;
    int count;
    int cap;
} args;

static void arg(args *a, const char *s)
{
    if (a->count + 2 > a->cap) {
        a->cap = a->cap * 2 + 16;
        a->items = realloc(a->items, sizeof(char *) * (size_t)a->cap);
        if (!a->items) abort();
    }
    a->items[a->count++] = s;
    a->items[a->count] = NULL;
}

static void arg_list(args *a, const char *const *list)
{
    for (int i = 0; list[i]; i++) arg(a, list[i]);
}

static char *format(const char *fmt, const char *a, const char *b)
{
    const size_t n = strlen(fmt) + strlen(a) + (b ? strlen(b) : 0) + 1;
    char *out = malloc(n);
    if (!out) abort();
    snprintf(out, n, fmt, a, b ? b : "");
    return out;
}

// ---------------------------------------------------------------------------
// The game's files

typedef struct file_list {
    char **items;
    int count;
} file_list;

static void add_file(void *user, const char *path)
{
    file_list *list = user;
    list->items = realloc(list->items, sizeof(char *) * (size_t)(list->count + 1));
    if (!list->items) abort();
    const size_t n = strlen(path) + 1;
    list->items[list->count] = malloc(n);
    if (!list->items[list->count]) abort();
    memcpy(list->items[list->count++], path, n);
}

static void free_files(file_list *list)
{
    for (int i = 0; i < list->count; i++) free(list->items[i]);
    free(list->items);
    *list = (file_list){0};
}

static int path_order(const void *a, const void *b)
{
    return path_compare(*(const char *const *)a, *(const char *const *)b);
}

// Only a single desktop Unity build shares this list. Each new invocation and
// every watched build discovers files afresh, including new package boundaries.
// Keep the folder walk's order within each extension for stamps and diagnostics.
static const char *const source_extensions[] = {".c", ".cpp", ".cc", ".cxx", NULL};
static const char *const game_extensions[] = {".purr", ".purrgraph", ".purrbake", ".tprefab", NULL};

static bool source_suffix(const char *dot, const char *extension)
{
#ifdef _WIN32
    return _stricmp(dot, extension) == 0; // As in folders.c
#else
    return strcmp(dot, extension) == 0;
#endif
}

static void index_source(void *user, const char *path)
{
    const char *dot = strrchr(path, '.');
    if (!dot || dot == path || dot[-1] == '/') return;
    bool keep = source_suffix(dot, ".tweaks");
    for (int i = 0; !keep && game_extensions[i]; i++) keep = source_suffix(dot, game_extensions[i]);
    for (int i = 0; !keep && source_extensions[i]; i++) keep = source_suffix(dot, source_extensions[i]);
    if (keep) add_file(user, path);
}

static void find_source(const file_list *index, const char *dir, const char *extension, const folder_file_fn found, void *user)
{
    if (!index) {
        folder_find_own(dir, extension, found, user);
        return;
    }
    for (int i = 0; i < index->count; i++) {
        const char *path = index->items[i];
        if (source_suffix(strrchr(path, '.'), extension)) found(user, path);
    }
}

// The .purr files in `folder` and its subfolders, but those of games and
// packages of their own (subfolders with a purr.packages), by path; in a game
// made in Unity, not those in folders Unity leaves out (packages.h).
static file_list purr_files(const char *folder, const file_list *index)
{
    file_list list = {0};
    char *dir = path_join(folder, "");
    for (int i = 0; game_extensions[i]; i++) find_source(index, dir, game_extensions[i], add_file, &list);
    if (packages_unity_assets(dir)) {
        int kept = 0;
        for (int i = 0; i < list.count; i++) {
            if (packages_unity_left_out(list.items[i] + strlen(dir))) free(list.items[i]);
            else list.items[kept++] = list.items[i];
        }
        list.count = kept;
    }
    free(dir);
    if (list.count > 0) qsort(list.items, (size_t)list.count, sizeof(char *), path_order);
    return list;
}

// The game's own files of other kinds (its C, its headers, its libraries):
// not in a hidden folder, like .purr/, where purr keeps what it makes, or
// .build/, where builds go (folder_find_own never looks in one).
typedef struct own_files {
    const char *const *extensions;
    file_list list;
} own_files;

static bool has_extension(const char *path, const char *extension)
{
    const size_t n = strlen(path);
    const size_t e = strlen(extension);
    if (n <= e) return false;
    for (size_t i = 0; i < e; i++) {
        char ch = path[n - e + i];
        if (ch >= 'A' && ch <= 'Z') ch = (char)(ch - 'A' + 'a'); // STEAM_API64.LIB
        if (ch != extension[i]) return false;
    }
    return true;
}

static void add_own_file(void *user, const char *path)
{
    own_files *o = user;
    bool wanted = false;
    for (int i = 0; o->extensions[i] && !wanted; i++) wanted = has_extension(path, o->extensions[i]);
    if (wanted) add_file(&o->list, path);
}

// None for a game made in Unity's Assets folder, whose C is only ever a
// package's (packages.h): Unity's plugins are there.
static file_list own_files_of(const char *folder, const char *const *extensions)
{
    if (packages_unity_assets(folder)) return (file_list){0};
    char *dir = path_join(folder, "");
    own_files o = {extensions, {0}};
    folder_find_own(dir, "", add_own_file, &o);
    free(dir);
    return o.list;
}

static const char *const cpp_extensions[] = {".cpp", ".cc", ".cxx", NULL};
// What C includes: .inc as well, which Box2D's and Box3D's packages keep parts of their C in
static const char *const header_extensions[] = {".h", ".hpp", ".hh", ".hxx", ".inl", ".inc", NULL};
static const char *const library_extensions[] = {".a", ".lib", ".so", ".dll", ".dylib", NULL};
// Whatever a build of the game reads, besides its .purr files: purr run builds
// again when one changes.
static const char *const c_side_extensions[] = {".c",   ".cpp", ".cc", ".cxx", ".h",  ".hpp", ".hh",
                                                ".hxx", ".inl", ".inc", ".a", ".lib", ".so", ".dll", ".dylib", NULL};

static bool is_library(const char *path)
{
    for (int i = 0; library_extensions[i]; i++) {
        if (has_extension(path, library_extensions[i])) return true;
    }
    return false;
}

static bool is_cpp(const char *path)
{
    for (int i = 0; cpp_extensions[i]; i++) {
        if (has_extension(path, cpp_extensions[i])) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Packages (packages.h): those from git are downloaded the first time a build
// needs them.

// Says what's wrong with a purr.packages, as purrc says what's wrong with code.
static void report_package(void *user, const char *where, const int line, const char *message, const char *note)
{
    (void)user;
    if (line > 0) say_error_at(where, line, 0, "%s", message);
    else say_error_at(where, 0, 0, "%s", message);
    if (note) say_note("%s", note);
}

// In a game made in Unity, C beside its .purr files, which purr doesn't build
// there (packages.h): a warning at each such file, which Unity's Console
// opens. Other C in Assets is Unity's plugins', and nothing to say.
static void warn_unity_c(const char *folder, const file_list *index)
{
    char *dir = path_join(folder, "");
    if (!packages_unity_assets(dir)) {
        free(dir);
        return;
    }
    file_list purrs = purr_files(dir, index);
    file_list sources = {0};
    for (int i = 0; source_extensions[i]; i++) find_source(index, dir, source_extensions[i], add_file, &sources);
    for (int i = 0; i < sources.count; i++) {
        const char *path = sources.items[i];
        const char *name = strrchr(path, '/');
        const size_t folder_len = name ? (size_t)(name - path) + 1 : 0;
        bool beside = false;
        for (int k = 0; k < purrs.count && !beside; k++) {
            const char *other = strrchr(purrs.items[k], '/');
            beside = other && (size_t)(other - purrs.items[k]) + 1 == folder_len && strncmp(purrs.items[k], path, folder_len) == 0;
        }
        if (!beside || packages_unity_left_out(path + strlen(dir))) continue;
        say_warning_at(path + strlen(dir), 1, 1, "purr doesn't build this file. In a Unity project, put C in a package");
        say_note("move it to its own folder with a purr.packages that says `package Name`");
    }
    free_files(&sources);
    free_files(&purrs);
    free(dir);
}

static void put_kinds(sb *to, const char *const *ends)
{
    for (int i = 0; ends[i]; i++) sb_printf(to, "%s%s", to->len ? " " : "", ends[i]);
}

// Says what a change to makes the game in `folder` an older one (say_read), for whoever watches it: its folder and each
// package's but purr's own, by the kinds of file purr takes there; its list of packages where that's elsewhere; and a
// Unity project's assets. Also of packages whose sources need fixing and, where they weren't all found (`resolved`), of
// the local ones with no manifest or a wrong one.
static void say_reads(const char *folder, const build_options *opts, const game_packages *packages, const bool resolved)
{
    if (!say_is_json()) return;
    const char *const with[] = {".tweaks", PACKAGES_FILE, NULL};
    const bool unity = packages_unity_assets(folder);
    sb kinds = {0};
    put_kinds(&kinds, game_extensions);
    put_kinds(&kinds, with);
    // A Unity project's C is a package's, and what a project's own files are declared from is their Purr
    const bool purr_alone = unity || opts->bindings || opts->bindings_csharp;
    if (purr_alone) say_read(folder, kinds.data);
    put_kinds(&kinds, c_side_extensions);
    if (!purr_alone) say_read(folder, kinds.data);
    if (opts->project_packages) {
        char *manifest = path_join(opts->project_packages, PACKAGES_FILE);
        say_read(manifest, NULL); // Also where there's none yet
        free(manifest);
    }
    for (int i = 0; i < packages->count; i++) {
        if (!packages->items[i].line->builtin) say_read(packages->items[i].folder, kinds.data);
    }
    for (int i = -1; !resolved && i < packages->count; i++) {
        // A downloaded package cannot add folders on this machine to the watch list.
        if (i >= 0 && !packages->items[i].line->local) continue;
        const packages_file *manifest = i < 0 ? &packages->file : &packages->items[i].file;
        for (int k = 0; k < manifest->count; k++) {
            if (!manifest->lines[k].local) continue;
            char *local = packages_folder(&manifest->lines[k], manifest->folder);
            say_read(local, kinds.data);
            free(local);
        }
    }
    if (opts->unity_assets) unity_assets_say_reads(opts->unity_assets);
}

// ...and the files its assets name: a folder's, whose path ends in a slash, is each file in it
static void say_reads_assets(char *const *paths, const int count)
{
    for (int i = 0; say_is_json() && i < count; i++) {
        const size_t n = strlen(paths[i]);
        say_read(paths[i], n && paths[i][n - 1] == '/' ? "" : NULL);
    }
}

// The packages of the game in `folder`, into `out`. False after saying
// what's wrong, which includes `folder` being a package rather than a game.
static bool find_packages(const char *folder, const build_options *opts, game_packages *out, const file_list *index)
{
    const char *project = opts->project_packages;
    packages_free(out);
    // A Unity project's game has the built-in packages its scenes' components need with no line for them
    const char *builtins[16];
    const int builtin_count = packages_unity_assets(folder) ? unity_physics_packages(folder, builtins) : 0;
    packages_set_unity_builtins(builtins, builtin_count);
    const bool resolved = packages_resolve_project(project ? project : folder, project ? folder : NULL,
                                                   index ? (const char *const *)index->items : NULL, index ? index->count : 0,
                                                   out, opts->bindings || opts->bindings_csharp ? fetch_package_quiet : fetch_package,
                                                   report_package, NULL);
    packages_set_unity_builtins(NULL, 0);
    say_reads(folder, opts, out, resolved);
    if (!resolved) return false;
    warn_unity_c(folder, index);
    if (out->file.name) {
        say_error("%s is package %s, not a game", project ? project : folder, out->file.name);
        say_note("to try it, make a game in another folder and list this folder in its purr.packages");
        return false;
    }
    return true;
}

// Every .purr file of the game, in the order they compile: each package's,
// in the packages' order, then the game's own, each by path. `paths` holds
// the paths. NULL after saying the game has no files of its own.
static compile_input *game_inputs(const char *folder, const game_packages *packages, file_list *paths, int *count, const bool bindings,
                                  const file_list *index)
{
    *paths = (file_list){0};
    compile_input *inputs = NULL;
    int game_start = 0;
    for (int p = 0; p <= packages->count; p++) {
        const char *name = p < packages->count ? packages->items[p].name : NULL;
        if (!name) game_start = paths->count;
        file_list files = purr_files(name ? packages->items[p].folder : folder, name ? NULL : index);
        inputs = realloc(inputs, sizeof *inputs * (size_t)(paths->count + files.count + 1));
        if (!inputs) abort();
        for (int i = 0; i < files.count; i++) {
            add_file(paths, files.items[i]);
            const int at = paths->count - 1;
            inputs[at] = (compile_input){.path = paths->items[at], .package = name,
                                         .builtin_package = name && packages->items[p].line->builtin};
        }
        free_files(&files);
    }
    // A Unity project's game may be its C# alone, which unity_assets_read adds as Unity's compile lowered it, or its
    // scenes alone (objects with Unity's own Rigidbody2D and colliders, and no script of the game's): the bake adds
    // them, the project's settings and the scene the match starts in
    const bool unity_alone = game_start == paths->count && packages_unity_assets(folder);
    // A project may use only packaged helpers and no loose .purr files.
    if (game_start == paths->count && !unity_alone && !bindings) {
        say_error("there are no .purr files in %s", folder);
        say_note("add one, like game.purr");
        free_files(paths);
        free(inputs);
        return NULL;
    }
    *count = paths->count;
    return inputs;
}

// The folder purr keeps its work for the game in `folder` in: <folder>/.purr,
// hidden like .git, and ignored by git. Made if it isn't there; malloc'd.
static char *purr_work_folder(const char *folder)
{
    char *purr_dir = path_join(folder, ".purr");
    sys_mkdirs(purr_dir);
    sys_hide(purr_dir);
    char *ignore = path_join(purr_dir, ".gitignore");
    if (!sys_exists(ignore)) sys_write_text(ignore, "# Made by purr; safe to delete.\n*\n");
    free(ignore);
    return purr_dir;
}

// Where a build with no -o puts `file`: the game's .build/, which git ignores,
// as it does .purr/. Hidden folders are no part of a game.
static char *default_output(const char *folder, const char *file)
{
    char *old = format("%s/build/%s", folder, file);
    if (sys_exists(old)) {
        say_warning("delete build/%s, left by an older purr; builds now go in .build/", file);
    }
    free(old);
    char *dir = path_join(folder, ".build");
    sys_mkdirs(dir);
    char *ignore = path_join(dir, ".gitignore");
    if (!sys_exists(ignore)) sys_write_text(ignore, "# Made by purr; safe to delete.\n*\n");
    free(ignore);
    char *output = path_join(dir, file);
    free(dir);
    return output;
}

// The folder's name: the game's, where it has no title of its own, and its files'.
static const char *game_name(const char *folder)
{
    const char *name = path_base(folder);
    return name[0] ? name : "game";
}

// `text` in a C string literal.
static void c_string(char *out, const size_t size, const char *text)
{
    size_t n = 0;
    for (const char *p = text; *p && n + 3 < size; p++) {
        if (*p == '"' || *p == '\\') out[n++] = '\\';
        out[n++] = *p;
    }
    out[n] = '\0';
}

// The game's title in a purr_run_desc: `.title = "..."` when --title gave
// one, which goes over the game's title setting, or else the game's name,
// which only stands in when the game has none.
static void title_field(char *out, const size_t size, const build_options *opts, const char *name)
{
    char escaped[512];
    c_string(escaped, sizeof escaped, opts->title ? opts->title : name);
    snprintf(out, size, "%s = \"%s\"", opts->title ? ".title" : ".game_name", escaped);
}

// The generated host: the game's own program, through purr/run.h. The same as
// purr_add_game's (cmake/Purr.cmake).
static bool write_main(const char *path, const build_options *opts, const char *name)
{
    if (opts->server) {
        char server[1024], escaped[512], rate[64] = "", timeout[64] = "";
        // What the server is started with, and no part of the game: its simulation is the same at any rate
        if (opts->tick_rate) snprintf(rate, sizeof rate, "#define PURR_SERVER_TICK_RATE %du\n", opts->tick_rate);
        if (opts->timeout) snprintf(timeout, sizeof timeout, "#define PURR_SERVER_TIMEOUT %du\n", opts->timeout);
        c_string(escaped, sizeof escaped, name);
        snprintf(server, sizeof server,
                 "// Generated by purr. Do not edit.\n#include \"game.h\"\n%s%s%s#include \"purr/server_run.h\"\n"
                 "int main(int argc, char **argv) { return purr_server_run(argc, argv, \"%s-server\"); }\n",
                 opts->dev ? "#define PURR_SERVER_CONSOLE 1\n" : "", rate, timeout, escaped);
        return sys_write_text(path, server);
    }
    char title[600];
    title_field(title, sizeof title, opts, name);
    char text[1024];
    snprintf(text, sizeof text,
             "// Generated by purr. Do not edit.\n"
             "#include \"game.h\"\n"
             "#include \"purr/run.h\"\n"
             "\n"
             "int main(int argc, char **argv)\n"
             "{\n"
             "    purr_run(&(purr_run_desc){%s, .argc = argc, .argv = argv});\n"
             "}\n",
             title);
    return sys_write_text(path, text);
}

// ---------------------------------------------------------------------------
// Compiler flags

// Determinism: no fast-math and no contraction.
static const char *const common_flags[] = {"-fno-fast-math", "-ffp-contract=off", "-w", NULL};
static const char *const c_flags[] = {"-std=c17", NULL};
// Where a struct over 16 bytes is passed in memory, clang 23 can change a caller's own struct as it puts a function that
// calls itself into it (cmake/PurrFlags.cmake)
#define OWN_CALLS "-fno-optimize-sibling-calls"
// C++ is the language alone: purr brings no C++ runtime, so no standard
// library (its headers aren't looked for, the system's neither, so the same
// code builds on every platform), no exceptions and no RTTI. A function's
// static with a constructor is made without the runtime's lock
// (__cxa_guard_acquire).
static const char *const cpp_flags[] = {"-std=c++20",      "-nostdinc++",             "-fno-exceptions",
                                        "-fno-rtti",       "-fno-threadsafe-statics", NULL};

// Whose C a file is, which decides its level in a debug build (a release has -O3 for all). The engine and packages'
// C are compiled once, or come compiled with purr (editor_libraries.inc), so they have the most. What is generated
// is compiled again at an edit, so it has a level that is quicker to make.
typedef enum c_kind {
    C_GAME,      // The game's own, left as written for its debugger
    C_GENERATED, // The generated plumbing, and with it code lowered from C# (splits_plumbing)
    C_ENGINE,    // The engine's and packages'
} c_kind;

static const char *const debug_levels[] = {[C_GAME] = "-O0", [C_GENERATED] = "-O2", [C_ENGINE] = "-O3"};

// Optimization is independent of symbols, assertions and shipping policy.
// Only -O0..3 reach opts->optimization; none relax floating-point rules. It
// replaces the level rather than following it, so a build told the level a
// file has already makes the same object (editor_key).
static void build_flags(args *a, const build_options *opts, const c_kind kind)
{
    arg(a, opts->optimization ? opts->optimization : opts->distribution || opts->release ? "-O3" : debug_levels[kind]);
    arg(a, opts->distribution ? "-DNDEBUG" : "-g");
}

// These compile flags are part of every object's stamp. The link runs on
// every build, so changing its collection policy cannot reuse an old program.
static const char *const release_sections[] = {"-ffunction-sections", "-fdata-sections", NULL};

#ifdef _WIN32
// Windows games use the MinGW-w64 target, whose C runtime comes with purr (as
// in cmake/mingw-toolchain.cmake): Microsoft's can't be redistributed. Its C
// library is the UCRT, part of Windows, so games need no DLLs of their own.
// The package holds exactly these libraries (platform/CMakeLists.txt).
#define NATIVE_TARGET "--target=x86_64-w64-windows-gnu"
#define NATIVE_RUNTIME "mingw"
static const char *const native_libs[] = {"-lmingw32", "-lmingwex", "-lmoldname", "-lmsvcrt", "-lkernel32",
                                          "-luser32", "-lgdi32", "-lshell32", "-ladvapi32", "-lws2_32",
                                          "-lsecur32", "-lole32", NULL};
#define EXE_SUFFIX ".exe"
#define LIBRARY_SUFFIX ".dll"
#elif defined(__APPLE__)
// What the platform layer links on macOS: Security, for TLS to the relay.
static const char *const native_libs[] = {"-framework", "CoreFoundation", "-framework", "Security", NULL};
#define EXE_SUFFIX ""
#define LIBRARY_SUFFIX ".dylib"
#else
#define native_libs linux_libs
#define EXE_SUFFIX ""
#define LIBRARY_SUFFIX ".so"
#endif

// Linux games, from any system (--linux), and on Linux itself: built against the C library that comes with purr
// (cmake/linux-toolchain.cmake), so they run on every system with that one's version or a newer. A purr of this
// repository's on Linux, installed without it, builds with the system's, for this machine.
#define LINUX_TARGET "--target=x86_64-unknown-linux-gnu"
#define LINUX_RUNTIME "linux"
static const char *const linux_libs[] = {"-lm", "-lpthread", "-ldl", "-lrt", NULL};

#ifdef __APPLE__
// The oldest macOS a game runs on: clang would take this machine's own version, and the game would start on no older.
// MACOSX_DEPLOYMENT_TARGET says another, as everywhere on a Mac.
#define MACOS_OLDEST "-mmacosx-version-min=12.0"
#endif

// What a build is for, where it isn't what purr runs on
static bool for_linux(const build_options *opts)
{
    if (opts->web || opts->android || opts->ios) return false;
#if defined(_WIN32) || defined(__APPLE__)
    return opts->linux_target;
#else
    return true;
#endif
}

static bool for_windows(const build_options *opts)
{
#ifdef _WIN32
    return !opts->web && !opts->android && !opts->ios && !opts->linux_target;
#else
    (void)opts;
    return false;
#endif
}

static bool for_macos(const build_options *opts)
{
#ifdef __APPLE__
    return !opts->web && !opts->android && !opts->ios && !opts->linux_target;
#else
    (void)opts;
    return false;
#endif
}

// Whether the game is another system's, so purr can neither run it nor load its library
static bool for_another_system(const build_options *opts)
{
#if defined(_WIN32) || defined(__APPLE__)
    return opts->linux_target;
#else
    (void)opts;
    return false;
#endif
}

// A Mac game that ships is for both of a Mac's CPUs in one file, whichever Mac built it: clang's driver compiles and
// links each and joins them. x86-64's takes OWN_CALLS, as its other systems' do.
static const char *const universal_cpus[] = {"-arch", "arm64", "-arch", "x86_64", NULL};
static const char *const universal_flags[] = {"-Xarch_x86_64", OWN_CALLS, NULL};

static const char *const *libs_of(const build_options *opts)
{
    return for_linux(opts) ? linux_libs : native_libs;
}

static const char *exe_suffix(const build_options *opts)
{
    return for_linux(opts) ? "" : EXE_SUFFIX;
}

static const char *library_suffix(const build_options *opts)
{
    return for_linux(opts) ? ".so" : LIBRARY_SUFFIX;
}

// Web builds: clang's own wasm target, with threads, and the package's
// wasi-libc (as in cmake/wasi-toolchain.cmake and PurrFlags.cmake). The page's
// JavaScript implements the functions the platform imports (the only
// functions a program may leave undefined: see page_imports_flag), and makes
// the memory, which it shares with workers when it can.
// Threads are spelled out (-pthread, --shared-memory) for an installed clang
// older than purr's, which doesn't take them from the target's name.
#define WASM32_MAX_MEMORY "-Wl,--max-memory=4294967296"
static const char *const web_link_flags[] = {"-Wl,-z,stack-size=1048576", "-Wl,--import-memory",
                                             "-Wl,--export-memory",       "-Wl,--shared-memory",
                                             WASM32_MAX_MEMORY, NULL};

// The target, when it isn't the system's: its C library comes with purr, in
// <root>/<runtime>/sysroot, and its compiler runtime is passed by path, since
// clang looks for it in its own installation.
typedef struct target {
    const char *flag;   // --target=..., or NULL for the system's
    char *sysroot_dir;  // <root>/<runtime>/sysroot
    char *sysroot_flag; // --sysroot=...
    char *builtins;     // The compiler runtime
} target;

static target build_target;

// Whether this installation has what Linux games are built against, the platform layer built against the same
static bool has_linux_runtime(const char *root)
{
    char *library = path_join(root, "lib/linux/libpurr_platform.a");
    const bool has = sys_exists(library);
    free(library);
    return has;
}

// Where the installation has the platform layer a native game links
static const char *native_lib_dir(const build_options *opts)
{
    return for_linux(opts) && build_target.flag ? "lib/linux" : "lib/native";
}

static bool find_target(const char *root, const build_options *opts)
{
    const char *runtime = NULL;
    if (opts->android) return true; // Each of its CPUs, as it's built (purr_unity_android)
    if (opts->ios) return true;     // Compiled by the Xcode project its sources go to (purr_unity_ios)
    if (opts->web) {
        build_target.flag = opts->server ? "--target=wasm32-wasip1" : "--target=wasm32-wasip1-threads";
        runtime = "wasi";
    }
    else if (for_linux(opts)) {
        if (!for_another_system(opts) && !has_linux_runtime(root)) return true; // The system's
        build_target.flag = LINUX_TARGET;
        runtime = LINUX_RUNTIME;
    }
#ifdef NATIVE_TARGET
    else {
        build_target.flag = NATIVE_TARGET;
        runtime = NATIVE_RUNTIME;
    }
#endif
    if (!runtime) return true;
    char *dir = path_join(root, runtime);
    build_target.sysroot_dir = path_join(dir, "sysroot");
    build_target.sysroot_flag = format("--sysroot=%s", build_target.sysroot_dir, NULL);
    build_target.builtins = opts->web ? path_join(dir, "libclang_rt.builtins.a")
                                      : path_join(dir, "libclang_rt.builtins-x86_64.a");
    const bool found = sys_exists(build_target.builtins) && (!for_linux(opts) || has_linux_runtime(root));
    if (!found) {
        say_error("this installation can't build %s games: %s is missing",
                opts->web ? "web" : for_linux(opts) ? "Linux" : "native", dir);
        say_note("reinstall purr, or build the %s preset if you're in purr's repo",
                opts->web ? "web-package" : for_linux(opts) ? "linux-release" : "mingw-release");
    }
    free(dir);
    if (!found) return false;
    if (opts->web) {
        char *platform_lib = path_join(root, opts->server ? "wasi/sysroot/lib/wasm32-wasip1/libc.a" : "lib/web/libpurr_platform.a");
        const bool has_platform = sys_exists(platform_lib);
        if (!has_platform) {
            say_error("this installation can't build web games: %s is missing", platform_lib);
            say_note("reinstall purr, or build the web-package preset if you're in purr's repo");
        }
        free(platform_lib);
        return has_platform;
    }
    return true;
}

// ---------------------------------------------------------------------------
// A build: what it needs, found once

struct compile_pump;

// What a Unity project's prefabs and scenes are read by for the game's .purr components (find_components)
typedef struct components_found {
    char *file;   // The components.json, NULL for the project's own (UNITY_COMPONENTS_FILE)
    char of[17];  // What the components are made of now (declared.h), which the project's will say
    uint64_t read; // hash_content of that file, 0 where no prefab or scene holds one of them (components_stand)
    bool unknown; // They're held by a prefab or a scene, and their fields couldn't be told
} components_found;

typedef struct replay_source replay_source; // What a replay file is built from (replay_source.inc)

typedef struct build {
    const char *root;
    const build_options *opts;
    bool library; // For interactive `purr run`: the game is a library, which a host reloads (see purr/host.h)
    bool replay_library; // Isolated distribution of the player's simulation for private replay
    replay_source *taken;        // purr replay --source: gets what its generate compiled
    const replay_source *source; // ...and a build from one has what no file of its folder says
    const char *play_cache; // Paired editor only: local build whose unchanged generated objects can be reused
    int abi;      // For a Unity Android player: which of Android's CPUs is being built (android_abis)
    bool universal; // For both of a Mac's CPUs (ships_universal)
    char *folder;
    const char *name;
    char *include;
    char *compiler;
    char *wasm_ld; // Web builds with an installed clang
    char *ld_lld;  // ld.lld beside clang (or purr itself with PURR_EMBEDDED_CLANG), for direct linking
    char *llvm_ar; // llvm-ar beside clang, for archiving engine objects once
    char *engine_archive;    // <cache>/engine/libengine.a when built
    file_list engine_direct; // Engine objects with constructors (memory.c.o, page.c.o), linked directly beside libengine.a
    char made_by_cached[96]; // made_by, worked out once for a build that asks it three times
    char *pch_path;          // <dir>/game.h.pch for debug split builds (splits_plumbing)
    char *pch_stamp_path;    // <dir>/game.h.pch.stamp
    char *pch_stamp;         // Expected stamp of game.h.pch for this generate
    bool pch_checked;        // prepare_pch ran for this generate
    bool pch_ready;          // game.h.pch on disk matches pch_stamp
    bool pch_build;          // game.h.pch is stale and should be built in parallel for future edits
    uint64_t plumbing_schema_stamp; // Non-zero when split plumbing is up to date and determines purr_unity_schema
    char *cache;   // <folder>/.purr/<configuration>
    uint64_t headers; // The installed headers, which every compiled file can include
    int jobs;         // How many files compile at once
    bool engine_built;
    bool editor_libraries;   // Native editor with the installed compiler's default options
    bool installed_engine;   // engine holds the shipped constructor objects and static archive
    bool generated_lto; // The current generated manifest contains ThinLTO partitions.
    // The game's own code starts compiling as soon as a generate has written it (game_written), into `early`:
    struct compiles *early;   // ...the build's list, NULL for a generate that compiles nothing ahead
    struct compile_pump *early_pump; // Active background compile pump during generate(), or NULL
    const char *early_gen;    // ...the generated files' folder
    char *early_object;       // ...game.c's object, NULL for a build that waits for the generate to end
    file_list early_queued;   // ...and the files looked at this way, by name: queue_game leaves them be
    game_info info; // Its settings, from its last generate
    char *externs;  // Owned by the build. One C function name per line, also needed by the web linker.
    file_list engine;       // The engine's objects
    game_packages packages; // Found again by each build of the game
    const file_list *unity_sources_index; // Source names in Assets for this invocation, excluding nested packages
    file_list sources;      // The .purr files its last generate compiled: what a notified run looks at (game_stamp)
    components_found components; // With opts->unity_assets: how its prefabs' and scenes' .purr components are read
    char *unity_map;        // With opts->unity_assets: the map of its UnityEngine.Source numbers, from its last generate (unity_assets.h)
    char *unity_objects;    // ...and what the simulation takes of each object, for the editor's hint (UNITY_OBJECTS_FILE)
    char *unity_meshes;     // ...and the meshes its MeshColliders name, for the editor to export (UNITY_MESHES_WANTED)
    char *outline;          // With opts->unity: what its last generate declared (print_outline), for outline.json
    char *local_uses;       // ...and what its code does with local fields (print_local_uses), for local-uses.json
    bool schedule_wanted;   // The build is an editor's or a dev server's: its generate gives the game's schedule too
    char *schedule;         // ...which is this, of its last generate that went well, marked (compiler/src/schedule_text.h)
    char *views;            // A debug native build's: its generate's folder, where purrc wrote game.natvis and game_lldb.py
    built_of *of;           // An editor's: what it's made of, for `purr edits`. NULL for others.
    char *layout;           // ...and how its data lies, as schema.json says it
} build;

static uint64_t header_stamp(const char *folder);
static uint64_t hash_text(uint64_t h, const char *text);

// By default game code stays unoptimized for debugging and the engine uses O3.
// Explicit optimization overrides preserve the selected mode's diagnostics.
static void config_flags(args *a, const build *b, const bool cpp, const c_kind kind)
{
    if (b->opts->server) arg(a, "-DPURR_SERVER_BUILD=1");
    if (build_target.flag) {
        arg(a, build_target.flag);
        arg(a, build_target.sysroot_flag);
    }
#ifdef __APPLE__
    if (for_macos(b->opts) && !getenv("MACOSX_DEPLOYMENT_TARGET")) arg(a, MACOS_OLDEST);
#endif
    if (b->opts->web) {
        if (!b->replay_library) arg(a, "-pthread");
        else arg(a, "-DPURR_REPLAY_REACTOR=1");
        arg(a, "-msimd128"); // WebAssembly's SIMD, the same on every machine (not relaxed SIMD)
    }
    if (b->universal) {
        arg_list(a, universal_cpus);
        arg_list(a, universal_flags);
    }
    arg_list(a, cpp ? cpp_flags : c_flags);
    arg_list(a, common_flags);
    if (b->opts->web || for_linux(b->opts) || b->opts->android) arg(a, OWN_CALLS);
    build_flags(a, b->opts, kind);
    // Every type the game declares, for its debug views: a type only the generated plumbing names
    // (a list's element, a map's entry) would otherwise be left out with the plumbing's debug info.
    // No columns: generated C's would point into .purr lines at places that mean nothing there.
    if (!b->opts->distribution && kind == C_GAME) {
        arg(a, "-fno-eliminate-unused-debug-types");
        arg(a, "-gno-column-info");
    }
    if (b->opts->release || b->opts->server) arg_list(a, release_sections);
    // A library's code works wherever it's loaded, and a Unity Android player's game is a library.
    // On Linux and Android, a function whose locals take more than a page
    // touches each page as it makes room for them (-fstack-clash-protection):
    // a stack that runs out, as recursion with no end does, then ends at its
    // guard page, and never past it in memory that's something else's.
    // Windows' targets check big frames by themselves.
    if (for_linux(b->opts) || b->opts->android) {
        if (b->library || b->opts->android) arg(a, "-fPIC");
        arg(a, "-fstack-clash-protection");
    }
    // Debug info Visual Studio's debugger reads, in a .pdb next to the game.
    if (for_windows(b->opts) && !b->opts->distribution) arg(a, "-gcodeview");
}

// The C compiler: an installed clang, or purr itself as `purr cc` when clang
// is built in (compiler/cli/llvm).
static void arg_compiler(args *a, const char *compiler)
{
    arg(a, compiler);
#ifdef PURR_EMBEDDED_CLANG
    arg(a, "cc");
#endif
}

// One line with everything that decides the engine objects, and the game's
// C and C++ ones, so a change in any of it rebuilds them.
static void c_defines(args *a, const build *b)
{
    for (int i = 0; i < b->opts->define_count; i++) {
        arg(a, "-D");
        arg(a, b->opts->defines[i]);
    }
}

static char *stamp_of(const build *b, const c_kind kind, const bool defines)
{
    args a = {0};
    config_flags(&a, b, false, kind);
    if (defines) c_defines(&a, b);
    arg_list(&a, cpp_flags);
    // clang also reads header paths and the macOS SDK from its environment.
    // Changing those must not reuse objects compiled against other headers.
    static const char *const names[] = {"SDKROOT", "CPATH", "C_INCLUDE_PATH", "CPLUS_INCLUDE_PATH",
                                      "MACOSX_DEPLOYMENT_TARGET"};
    char *environment[sizeof names / sizeof names[0]];
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        const char *value = getenv(names[i]);
        environment[i] = format("%s=%s", names[i], value);
        arg(&a, environment[i]);
        arg(&a, value ? "set" : "unset");
    }
    size_t n = strlen(b->compiler) + strlen(PURR_VERSION) + 40;
    for (int i = 0; i < a.count; i++) n += strlen(a.items[i]) + 1;
    char *stamp = malloc(n);
    if (!stamp) abort();
    snprintf(stamp, n, "%s %s %016llx %016llx", PURR_VERSION, b->compiler,
             (unsigned long long)sys_file_stamp(b->compiler), (unsigned long long)b->headers);
    for (int i = 0; i < a.count; i++) {
        strcat(stamp, " ");
        strcat(stamp, a.items[i]);
    }
    free(a.items);
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) free(environment[i]);
    return stamp;
}

// ---------------------------------------------------------------------------
// C++ with no runtime: what the compiler or the linker said for want of one,
// explained. clang's own words go to the terminal as they are; a link that
// failed runs once more for them as text, and a compile's are kept as it runs.

// What the program `argv` says, errors too. To free().
// Its exit code in `code`, -1 where it couldn't start.
static char *said(const char *const *argv, int *code)
{
    const size_t size = 1u << 16;
    char *text = malloc(size);
    if (!text) abort();
    *code = sys_capture_all(argv, text, size);
    if (*code == -1) text[0] = '\0';
    return text;
}

// The compiler or the linker ended with `code`, which isn't 0, and wrote `text`: where that is nothing, purr would end
// with a failure and no error, so this is the error. `file` is what it was making or reading, NULL for none to name.
static void explain_silence(const char *what, const char *file, const char *tool, const int code, const char *text)
{
    if (text && text[strspn(text, " \t\r\n")]) return;
    char number[24];
    // Windows' own codes are known by their hexadecimal form: 0xC0000005 is a program that crashed
    snprintf(number, sizeof number, code < 0 ? "0x%08X" : "%d", (unsigned)code);
    say_error("%s%s%s failed: %s ended with exit code %s and said nothing of why. Check that the disk isn't full and "
              "that antivirus isn't stopping it, then build again", what, file ? " " : "", file ? file : "", tool, number);
}

static bool says_any(const char *text, const char *const *words)
{
    for (int i = 0; words[i]; i++) {
        if (strstr(text, words[i])) return true;
    }
    return false;
}

#define NO_RUNTIME                                                                                                     \
    "a game's C++ can't use the C++ standard library, exceptions or RTTI. Put code that needs them in a prebuilt "     \
    "shared library with a C API"

// C's headers, which C++ also has under names of its own: <cstdint> is <stdint.h>.
static const char *const c_headers[] = {"assert", "ctype",  "errno",  "fenv",   "float",  "inttypes", "limits", "locale",
                                        "math",   "setjmp", "signal", "stdarg", "stddef", "stdint",   "stdio",  "stdlib",
                                        "string", "time",   "uchar",  "wchar",  "wctype", NULL};

// Whether a header that wasn't found is the C++ standard library's: those
// have no extension and no folder, like <vector>.
static bool standard_header(const char *name, const size_t len)
{
    for (size_t i = 0; i < len; i++) {
        if (!islower((unsigned char)name[i]) && !isdigit((unsigned char)name[i]) && name[i] != '_') return false;
    }
    return len > 0;
}

// A C++ file that didn't compile, by what the compiler said (`text`): a header
// of the standard library, which isn't there, or exceptions or RTTI, which
// are off.
static void explain_cpp_compile(const char *text)
{
    bool note = false;
    static const char not_found[] = "' file not found";
    for (const char *at = text; (at = strstr(at, not_found)); at += sizeof not_found - 1) {
        const char *name = at;
        while (name > text && name[-1] != '\'') name--;
        const size_t len = (size_t)(at - name);
        if (name == text || !standard_header(name, len)) continue;
        const char *c_header = NULL;
        for (int i = 0; c_headers[i] && !c_header; i++) {
            if (name[0] == 'c' && strlen(c_headers[i]) == len - 1 && memcmp(c_headers[i], name + 1, len - 1) == 0) {
                c_header = c_headers[i];
            }
        }
        say_error("<%.*s> is a C++ standard library header, which purr doesn't have", (int)len, name);
        if (c_header) say_note("include <%s.h> instead", c_header);
        else note = true;
    }
    if (strstr(text, "with exceptions disabled")) {
        say_error("a game's C++ builds without exceptions");
        note = true;
    }
    if (strstr(text, "requires -frtti")) {
        say_error("a game's C++ builds without RTTI (typeid and dynamic_cast)");
        note = true;
    }
    if (note) say_note(NO_RUNTIME);
}

// A link that failed for want of the C++ runtime: new and delete, which the
// game's C++ can define itself, or what a prebuilt library was built to need.
static void explain_cpp_link(const char *text)
{
    static const char *const allocation[] = {"operator new", "operator delete", "_Znw", "_Zna", "_Zdl", "_Zda", NULL};
    static const char *const runtime[] = {"std::",       "__cxa_guard_", "__cxa_throw",   "__cxa_begin_catch",
                                          "__cxa_allocate_exception",    "__gxx_personality", "_Unwind_",
                                          "typeinfo for", "__dynamic_cast", "__cxxabiv1", NULL};
    if (says_any(text, allocation)) {
        say_error("the game's C++ uses new or delete, but purr has no C++ runtime");
        say_note("define the ones the linker names in a .cpp file, like `void *operator new(size_t size) "
                 "{ return malloc(size); }` and `void operator delete(void *p) noexcept { free(p); }`. Virtual "
                 "destructors also need delete");
    }
    if (strstr(text, "__cxa_pure_virtual")) {
        say_error("pure virtual functions need __cxa_pure_virtual, but purr has no C++ runtime");
        say_note("define it in a .cpp file: `extern \"C\" void __cxa_pure_virtual() "
                 "{ abort(); }`");
    }
    if (says_any(text, runtime)) {
        say_error("a library the game links needs the C++ runtime, which purr doesn't have");
        say_note("use a shared library (.dll, .so or .dylib), or build it with -fno-exceptions, "
                 "-fno-rtti, -fno-threadsafe-statics and no standard library");
    }
}

// ---------------------------------------------------------------------------
// Compiling: a build's files, several at a time
//
// The files a build has to compile are listed first, in the order purr
// compiles them (the engine's, the game's generated C, its own C, then each
// package's), and then compiled as many at once as the machine has
// processors. What that leaves is what compiling them one after another in
// that order leaves:
// - What the compilers say is kept, and said a file at a time in the files'
//   order, up to the first file that didn't compile. Nothing is said for the
//   files after that one.
// - No file after that one is started once it's known, and the files before
//   it all compile. The ones already on their way finish, and keep what they
//   made: an object is good for its source whatever else failed.
// So a build that fails says the same thing every time, whichever compiler
// was the quicker.

typedef struct compile_job {
    args a;           // The compiler's command line
    char *made[4];    // ...and the parts of it made for this file
    bool cpp;
    bool first;       // Started ahead of its turn: the game's own code, which takes the longest
    bool engine;      // One of the engine's files, which have one stamp for them all (compiles.engine_stamp)
    bool pch;         // Compiled with -include-pch of game.h.pch, which clang may still refuse (run_compiles)
    int64_t size;     // Start large engine, package and generated files early
    char *stamp_path; // The file that says what the object was made of, NULL for a file with none of its own:
    char *stamp;      // gone while the file compiles, so a compile that's cut short leaves no object that passes, and written once it has
    bool started;
    bool done;
    double began; // When it started, for a build's report (build_report.h)
    double ended; // When it finished, when reaped before run_compiles
    int code;   // The compiler's exit code; -1 if it couldn't start
    char *said; // What it said
} compile_job;

typedef struct compiles {
    compile_job *items;
    int count;
    int cap;
    char *engine_stamp_path; // Written once each of the engine's files listed here has compiled; NULL when none is
    char *engine_stamp;
    bool engine_queued;
    bool packages_queued;
    int packages_begin, packages_end; // Bring these jobs back after generated C for diagnostics.
    file_list package_objects;
    sys_process *running[SYS_AT_ONCE];
    int job_of[SYS_AT_ONCE];
    int running_count;
} compiles;

static char *copy_text(const char *text)
{
    return format("%s", text, NULL);
}

// Small wrappers (e.g. SIMD specializations) can compile more slowly than
// the biggest C files. Count local implementation includes for scheduling
// only. The ordinary header stamps still determine which jobs are needed.
static int64_t source_compile_weight(const char *path)
{
    int64_t size = sys_file_size(path);
    if (size <= 0 || size > 4096) return size;
    FILE *f = fopen(path, "rb");
    if (!f) return size;
    char line[4096], name[4096];
    char *dir = path_dir(path);
    while (fgets(line, sizeof line, f)) {
        if (sscanf(line, " # include \"%4095[^\"]", name) != 1) continue;
        if (!has_extension(name, ".inl") && !has_extension(name, ".inc")) continue;
        char *file = path_join(dir, name);
        const int64_t extra = sys_file_size(file);
        if (extra > 0 && extra < INT64_MAX - size) size += extra;
        free(file);
    }
    free(dir);
    fclose(f);
    return size;
}

// Lists one C or C++ file to compile; `gen`, the generated files' folder, may
// be NULL. `optimized` takes the engine's flags (O2 in a debug build) for a
// file that isn't the engine's own: a package's C, the generated plumbing.
static compile_job *queue_compile_as(compiles *list, const build *b, const char *source, const char *object, const char *gen,
                                     const bool engine, const c_kind kind)
{
    if (list->count == list->cap) {
        list->cap = list->cap * 2 + 64;
        list->items = realloc(list->items, sizeof(compile_job) * (size_t)list->cap);
        if (!list->items) abort();
    }
    compile_job *job = &list->items[list->count++];
    *job = (compile_job){.cpp = is_cpp(source), .engine = engine,
                         .size = engine ? source_compile_weight(source) : 0};
    job->made[0] = copy_text(source);
    job->made[1] = copy_text(object);
    job->made[2] = format("-I%s", b->include, NULL);
    job->made[3] = gen ? format("-I%s", gen, NULL) : NULL;
    arg_compiler(&job->a, b->compiler);
    arg(&job->a, "-c");
    arg(&job->a, job->made[0]);
    arg(&job->a, "-o");
    arg(&job->a, job->made[1]);
    arg(&job->a, job->made[2]);
    if (job->made[3]) arg(&job->a, job->made[3]);
    config_flags(&job->a, b, job->cpp, kind);
    // The compiler's words are kept until its file's turn, so it can't see
    // that they're for a terminal: it's told. No part of an object's stamp.
    if (say_colored()) {
        arg(&job->a, "-fcolor-diagnostics");
#ifdef _WIN32
        arg(&job->a, "-fansi-escape-codes"); // As escape sequences, which a pipe carries, not calls to the console
#endif
    }
    return job;
}

static compile_job *queue_compile(compiles *list, const build *b, const char *source, const char *object, const char *gen,
                                  const bool engine)
{
    return queue_compile_as(list, b, source, object, gen, engine, engine ? C_ENGINE : C_GAME);
}

static void free_compiles(compiles *list)
{
    // Generation can fail while independent engine compiles are in flight.
    // Join their output readers before freeing commands or returning to a watcher.
    for (int i = 0; i < list->running_count; i++) sys_kill(list->running[i]);
    for (int i = 0; i < list->count; i++) {
        compile_job *job = &list->items[i];
        for (size_t m = 0; m < sizeof job->made / sizeof job->made[0]; m++) free(job->made[m]);
        free(job->a.items);
        free(job->stamp_path);
        free(job->stamp);
        free(job->said);
    }
    free(list->items);
    free_files(&list->package_objects);
    free(list->engine_stamp_path);
    free(list->engine_stamp);
    *list = (compiles){0};
}

// The next file before `stop`: explicitly prioritized jobs first, then larger
// engine and generated sources, then the remaining files in order. Diagnostics keep their
// original order independently. -1 when none is left.
static int next_compile(const compiles *list, const int stop)
{
    int next = -1;
    for (int i = 0; i < stop; i++) {
        const compile_job *job = &list->items[i];
        if (job->started) continue;
        if (job->first) return i;
        if (next < 0 || job->size > list->items[next].size) next = i;
    }
    return next;
}

static void start_compiles(compiles *list, const int at_once, int *stop)
{
    while (list->running_count < at_once) {
        const int next = next_compile(list, *stop);
        if (next < 0) break;
        compile_job *job = &list->items[next];
        job->started = true;
        job->began = build_report_clock_ms();
        if (job->stamp_path) sys_remove(job->stamp_path);
        sys_process *process = sys_start_kept(job->a.items);
        if (!process) {
            job->done = true;
            job->code = -1;
            *stop = next;
            continue;
        }
        list->running[list->running_count] = process;
        list->job_of[list->running_count++] = next;
    }
}

// Says what the compilers of the files that are done said, in the files'
// order: `shown` is how many have had their turn, which stops at the first
// that didn't compile.
static void show_compiles(const build *b, compiles *list, int *shown)
{
    while (*shown < list->count && list->items[*shown].done) {
        compile_job *job = &list->items[*shown];
        if (job->said) {
            // As the compiler would have printed it: a line ends once, and
            // stderr ends each as the system does.
            char *to = job->said;
            for (const char *from = job->said; *from; from++) {
                if (from[0] != '\r' || from[1] != '\n') *to++ = *from;
            }
            *to = '\0';
            say_output(job->said);
        }
        if (job->code == -1) {
            say_error("couldn't start %s; check that the compiler exists and can run", b->compiler);
        }
        else if (job->code != 0) {
            explain_silence("compiling", job->made[0] ? path_base(job->made[0]) : NULL, b->compiler, job->code, job->said);
            if (job->cpp) explain_cpp_compile(job->said ? job->said : "");
        }
        if (job->code != 0) {
            *shown = list->count; // Nothing after it has a turn
            return;
        }
        (*shown)++;
    }
}

// Only independent jobs are in the list while generation runs. The first
// generated source takes it back, including every still-running compiler.
// The scheduler below then resumes with the normal priorities and job cap.
typedef struct compile_pump {
    compiles *list;
    int workers;
    atomic_bool stop;
    sys_thread *thread;
} compile_pump;

static void pump_worker(void *user)
{
    compile_pump *p = user;
    compiles *list = p->list;
    int stop = list->count;
    while (!atomic_load_explicit(&p->stop, memory_order_acquire)) {
        start_compiles(list, p->workers, &stop);
        if (!list->running_count || next_compile(list, stop) < 0) break;
        int code;
        char *text = NULL;
        const int ended = sys_wait_any_timeout(list->running, list->running_count, 5, &code, &text);
        if (ended == -2) continue;
        if (ended < 0) break;
        const int which = list->job_of[ended];
        compile_job *job = &list->items[which];
        list->running_count--;
        list->running[ended] = list->running[list->running_count];
        list->job_of[ended] = list->job_of[list->running_count];
        job->done = true;
        job->code = code;
        job->said = text;
        job->ended = build_report_clock_ms();
        if (code != 0 && which < stop) stop = which;
        if (code == 0 && job->stamp_path) sys_write_text(job->stamp_path, job->stamp);
    }
}

static void pump_stop(compile_pump *p)
{
    if (!p || !p->thread) return;
    atomic_store_explicit(&p->stop, true, memory_order_release);
    sys_thread_join(p->thread);
    p->thread = NULL;
}

// A file that compiled, in a build's report: from the game's folder or the installation's where it's in one.
static void report_compiled_at(const build *b, const compile_job *job, const double ended_ms)
{
    if (!build_report_current()) return;
    const char *source = job->made[0];
    const char *const bases[] = {b->folder, b->root};
    for (size_t i = 0; i < sizeof bases / sizeof bases[0]; i++) {
        const size_t n = strlen(bases[i]);
        if (n && strncmp(source, bases[i], n) == 0 && (source[n] == '/' || source[n] == '\\')) {
            source += n + 1;
            break;
        }
    }
    const double ms = ended_ms >= job->began ? ended_ms - job->began : 0.0;
    build_report_compiled(source, ms, job->engine);
}

static void report_compiled(const build *b, const compile_job *job)
{
    report_compiled_at(b, job, build_report_clock_ms());
}

static void report_reused(void)
{
    build_report *r = build_report_current();
    if (r) r->reused++;
}

// Whether a compile with -include-pch failed because clang wouldn't take the PCH (a file it was made from has changed,
// it's from another clang, it can't be read), not for the code it compiled
static bool pch_refused(const char *said)
{
    return said && (strstr(said, "precompiled header") || strstr(said, "PCH file") || strstr(said, "AST file"));
}

static void drop_pch(compile_job *job)
{
    for (int i = 0; i + 1 < job->a.count; i++) {
        if (strcmp(job->a.items[i], "-include-pch") != 0) continue;
        memmove(&job->a.items[i], &job->a.items[i + 2], sizeof job->a.items[0] * (size_t)(job->a.count - i - 1));
        job->a.count -= 2;
        break;
    }
    job->pch = false;
}

#define COMPILING "compiling C/C++"

static void compiled_one(const int completed, const int count, const char *file)
{
    if (build_activity) {
        build_progress(completed, count, file);
        return;
    }
    char text[512];
    snprintf(text, sizeof text, "compiled [%d/%d] %s", completed, count, file);
    say_progress(COMPILING, file, completed, count, text);
}

// Compiles the files listed, and empties the list. False once it has said
// what's wrong with the first that didn't compile.
static bool run_compiles(build *b, compiles *list)
{
    const bool own_feedback = begin_build_feedback();
    if (list->count) build_report_stage(COMPILING);
    int completed = 0;
    if (list->count && build_activity) build_progress(0, list->count, "");
    else if (list->count) {
        char text[96];
        snprintf(text, sizeof text, "compiling %d C/C++ files (%d jobs)", list->count, b->jobs > 0 ? b->jobs : 1);
        say_progress(COMPILING, NULL, 0, list->count, text);
    } else build_step("C/C++ objects are up to date");
    int stop = list->count; // Files from here on aren't started: the first that failed
    int shown = 0;
    int engine_left = 0;
    bool engine_had = false;
    for (int i = 0; i < list->count; i++) {
        compile_job *job = &list->items[i];
        if (job->engine) {
            engine_had = true;
            if (!(job->done && job->code == 0)) engine_left++;
        }
        if (job->done && job->code != 0 && i < stop) stop = i;
    }
    for (int i = 0; i < list->count; i++) {
        compile_job *job = &list->items[i];
        if (!job->done || job->code != 0) continue;
        report_compiled_at(b, job, job->ended);
        completed++;
        compiled_one(completed, list->count, path_base(job->made[0]));
    }
    if (engine_had && engine_left == 0 && list->engine_stamp_path) {
        sys_write_text(list->engine_stamp_path, list->engine_stamp);
        b->engine_built = true;
    }
    const int at_once = b->jobs > 0 ? b->jobs : 1;
    for (;;) {
        start_compiles(list, at_once, &stop);
        show_compiles(b, list, &shown);
        if (list->running_count == 0) break;
        int code = 1;
        char *text = NULL;
        const int ended = sys_wait_any(list->running, list->running_count, &code, &text);
        if (ended < 0) {
            say_error("the system couldn't wait for the compiler");
            stop = -1;
            break;
        }
        const int which = list->job_of[ended];
        compile_job *job = &list->items[which];
        list->running_count--;
        list->running[ended] = list->running[list->running_count];
        list->job_of[ended] = list->job_of[list->running_count];
        job->done = true;
        job->code = code;
        job->said = text;
        if (code != 0 && job->pch && pch_refused(text)) {
            // game.h.pch isn't what clang takes (prepare_pch): the file compiles again without it, as do the rest,
            // and the next build makes it again
            if (b->pch_stamp_path) sys_remove(b->pch_stamp_path);
            b->pch_ready = false;
            for (int i = 0; i < list->count; i++) {
                compile_job *other = &list->items[i];
                if (other->pch && (!other->started || i == which)) drop_pch(other);
            }
            free(job->said);
            *job = (compile_job){.a = job->a, .made = {job->made[0], job->made[1], job->made[2], job->made[3]},
                                 .cpp = job->cpp, .first = true, .engine = job->engine,
                                 .size = job->size, .stamp_path = job->stamp_path, .stamp = job->stamp};
            continue;
        }
        if (code != 0) {
            if (which < stop) stop = which;
            continue;
        }
        if (job->stamp_path) sys_write_text(job->stamp_path, job->stamp);
        report_compiled(b, job);
        if (job->engine && --engine_left == 0) {
            sys_write_text(list->engine_stamp_path, list->engine_stamp);
            b->engine_built = true;
        }
        completed++;
        compiled_one(completed, list->count, path_base(job->made[0]));
    }
    const bool ok = stop == list->count;
    if (own_feedback) end_build_feedback(ok);
    free_compiles(list);
    return ok;
}

// Whether the build is for both of a Mac's CPUs: one that's handed to players, or a server put online. What runs here
// and now (an editor's Play, purr run) is for this Mac's alone, which compiles once. So is any build of an installation
// whose platform layer is for one: purr's own repository, which builds it for the machine.
static bool ships_universal(const build *b)
{
    const build_options *o = b->opts;
    if (!for_macos(o) || !(o->release || o->server) || o->watch || o->run_pack || (b->library && !o->unity)) return false;
    char *platform_lib = path_join(b->root, "lib/native/libpurr_platform.a");
    const unsigned cpus = lib_identify_file(platform_lib).cpus, both = LIB_ARM64 | LIB_X64;
    free(platform_lib);
    return (cpus & both) == both;
}

// Finds the compiler and makes the game's .purr folder. False after saying
// what's wrong.
static bool setup(build *b, const char *root, const build_options *opts, const bool library)
{
    b->root = root;
    b->opts = opts;
    b->library = library;
    b->folder = path_absolute(opts->folder);
    b->name = game_name(b->folder);
    b->include = path_join(root, "include");
    char *run_h = path_join(b->include, "purr/run.h");
    if (!sys_exists(run_h)) {
        say_error("the engine files are missing from %s", root);
        say_note("reinstall purr, or run `cmake --install` if you're in purr's repo");
        return false;
    }
    free(run_h);

#ifdef PURR_EMBEDDED_CLANG
    char *bin = sys_exe_dir();
    b->compiler = path_join(bin, "purr" EXE_SUFFIX);
    b->ld_lld = copy_text(b->compiler);
    free(bin);
#ifdef __APPLE__
    // macOS's headers and libraries come with Apple's command line tools,
    // which clang finds through SDKROOT.
    if (!opts->web && !opts->ios && !opts->linux_target && !find_macos_sdk()) {
        say_error("building for macOS needs Apple's command line tools");
        say_note("install them with `xcode-select --install`");
        return false;
    }
#endif
#else
    // An iOS player's sources are compiled elsewhere: this machine needs no compiler for them
    b->compiler = opts->ios ? format("%s", "clang", NULL) : opts->web ? find_web_clang() : find_clang();
    if (!b->compiler) {
        say_error("purr needs clang to build games, and it isn't installed");
        say_note("install LLVM (https://github.com/llvm/llvm-project/releases), add it to PATH, "
                 "or set LLVM_ROOT");
        return false;
    }
    if (opts->web) {
        b->wasm_ld = find_wasm_ld(b->compiler);
        if (!b->wasm_ld) {
            say_error("web builds need wasm-ld, which isn't next to clang");
            say_note("LLVM's releases include it. On Linux, install your distribution's lld; on macOS, "
                     "run `brew install llvm lld`");
            return false;
        }
    } else if (!opts->ios) {
        b->ld_lld = find_ld_lld(b->compiler);
        b->llvm_ar = find_llvm_ar(b->compiler);
    }
#endif
    if (!find_target(root, opts)) return false;
    b->universal = ships_universal(b);
    b->headers = header_stamp(b->include);
    // Files compile as many at once as the machine has processors, or as
    // PURR_JOBS says: for a machine short of memory, and for measuring.
    b->jobs = sys_processors();
    const char *asked = sys_env("PURR_JOBS");
    if (asked) {
        char *end = NULL;
        const long jobs = strtol(asked, &end, 10);
        if (end == asked || *end || jobs < 1) {
            say_error("PURR_JOBS is '%s', but it must be a whole number from 1", asked);
            say_note("it sets how many files compile at once; unset it to use every processor");
            return false;
        }
        b->jobs = jobs > SYS_AT_ONCE ? SYS_AT_ONCE : (int)jobs;
    }
    if (b->jobs > SYS_AT_ONCE) b->jobs = SYS_AT_ONCE;

    // Everything purr makes goes in <folder>/.purr/<configuration>.
    char *purr_dir = purr_work_folder(b->folder);
    char config[64];
    const bool elsewhere = for_another_system(opts);
    const char *what = opts->server && opts->web ? "replay"
                       : opts->server ? (opts->embedded_clients ? "server-embedded" : "server")
                       : opts->web ? "web" : opts->android ? "android" : opts->ios ? "ios"
                       : elsewhere ? "linux" : "native";
    snprintf(config, sizeof config, "%s%s-%s%s", opts->server && elsewhere ? "linux-" : "", what,
             opts->distribution ? "distribution" : opts->release ? "release" : "debug",
             opts->optimization ? opts->optimization : "");
    b->cache = path_join(purr_dir, config);
    free(purr_dir);
    if (opts->scene) {
        const uint64_t identity = hash_text(0xCBF29CE484222325ull, opts->scene);
        char selected[40];
        snprintf(selected, sizeof selected, "startup-%016llx", (unsigned long long)identity);
        char *cache = path_join(b->cache, selected);
        free(b->cache);
        b->cache = cache;
    }
    sys_mkdirs(b->cache);
    return true;
}

static bool build_setup(build *b, const char *root, const build_options *opts, const bool library)
{
    build_step("preparing build");
    return setup(b, root, opts, library);
}

// ---------------------------------------------------------------------------
// Engine objects, compiled once per configuration and kept

typedef struct engine_build {
    const build *b;
    const char *out_dir;
    bool rebuild;
    compiles *list;
    file_list objects;
} engine_build;

static void queue_engine_file(void *user, const char *source)
{
    engine_build *e = user;
    char name[512];
    snprintf(name, sizeof name, "%s.o", path_base(source));
    char *object = path_join(e->out_dir, name);
    if (e->rebuild || sys_mtime(object) < sys_mtime(source)) {
        queue_compile(e->list, e->b, source, object, NULL, true);
    } else report_reused();
    add_file(&e->objects, object);
    free(object);
}

static bool installed_library(const build *b, const char *name, file_list *objects);

// Lists the engine's files that have to compile: all of them when purr, the
// compiler or the flags changed, and otherwise those changed since their
// objects were made. Once for a list.
static void queue_engine(build *b, compiles *list)
{
    if (list->engine_queued) return;
    list->engine_queued = true;
    if (b->engine_built && !b->installed_engine) {
        for (int i = 0; i < b->engine.count; i++) report_reused();
        return;
    }
    free_files(&b->engine);
    free(b->engine_archive);
    b->engine_archive = NULL;
    free_files(&b->engine_direct);
    b->engine_built = false;
    b->installed_engine = b->editor_libraries && installed_library(b, "engine", &b->engine);
    if (b->installed_engine) {
        b->engine_built = true;
        return;
    }
    // Objects for a library have flags of their own (config_flags): kept apart,
    // so running and building don't rebuild each other's.
    char *engine_dir = path_join(b->cache, for_linux(b->opts) && b->library ? "engine-pic" : "engine");
    sys_mkdirs(engine_dir);
    char *stamp_path = path_join(engine_dir, "stamp");
    char *engine_src = path_join(b->root, "src/engine/");
    // Private headers affect engine objects alone; game and user C objects
    // keep their ordinary public-header stamp.
    char *common_stamp = stamp_of(b, C_ENGINE, false);
    char private_headers[17];
    snprintf(private_headers, sizeof private_headers, "%016llx", (unsigned long long)header_stamp(engine_src));
    char *stamp = format("%s %s", common_stamp, private_headers);
    free(common_stamp);
    char *old_stamp = sys_read_file(stamp_path, NULL);
    engine_build engine = {b, engine_dir, !old_stamp || strcmp(old_stamp, stamp) != 0, list, {0}};
    const int listed = list->count;
    folder_find(engine_src, ".c", queue_engine_file, &engine);
    free(engine_src);
    b->engine = engine.objects;
    if (list->count == listed) {
        b->engine_built = true; // Nothing of it to compile: its stamp stands
        free(stamp_path);
        free(stamp);
    } else {
        // Some objects may be replaced before a later compile fails. Reverting
        // sources, headers or flags must not make that partial rebuild look
        // complete: the stamp is back once every file listed has compiled.
        sys_remove(stamp_path);
        list->engine_stamp_path = stamp_path;
        list->engine_stamp = stamp;
    }
    free(old_stamp);
    free(engine_dir);
}

// ---------------------------------------------------------------------------
// The game's C: the .c and .cpp files in its folder, which define its extern
// functions, and the prebuilt libraries there that were built for the target
// (see libraries.h).

typedef struct c_side {
    file_list objects; // Its .c and .cpp files, compiled
    file_list link;    // Its libraries for the target, as the linker takes them
    file_list dynamic; // ...those the program loads as it starts, which go next to it
    file_list names;   // On Android, the name each of those goes in the player by
    file_list unsure;  // On Android, ELF libraries for its CPU left out as Linux's
    bool one_cpu;      // On a Mac, one of its libraries is for Apple silicon alone, and so is the game then
} c_side;

static void free_game_c(c_side *c)
{
    free_files(&c->objects);
    free_files(&c->link);
    free_files(&c->dynamic);
    free_files(&c->names);
    free_files(&c->unsure);
}

// Android's CPUs, in android_abis' order
static const unsigned android_cpus[ANDROID_ABIS] = {LIB_ARM64, LIB_X64};

static lib_platform target_platform(const build *b)
{
    if (b->opts->web) return LIB_WEB;
    if (b->opts->android) return LIB_ANDROID;
    return for_windows(b->opts) ? LIB_WINDOWS : for_macos(b->opts) ? LIB_MACOS : LIB_LINUX;
}

static unsigned target_cpu(const build *b)
{
    if (b->opts->web) return LIB_WASM32;
    if (b->opts->android) return android_cpus[b->abi];
    if (for_another_system(b->opts)) return LIB_X64; // LINUX_TARGET
#if defined(_WIN32) || defined(__x86_64__)
    return LIB_X64; // Windows games are always x86-64 (NATIVE_TARGET)
#elif defined(__aarch64__) || defined(__arm64__)
    return LIB_ARM64;
#else
    return LIB_OTHER_CPU;
#endif
}

// A second, as sys_time and sys_file_written count
#ifdef _WIN32
#define SYS_TIME_SECOND 10000000ull
#else
#define SYS_TIME_SECOND 1000000000ull
#endif

static uint64_t hash_text(uint64_t h, const char *text)
{
    for (const char *p = text; *p; p++) h = (h ^ (uint8_t)*p) * 0x100000001B3ull;
    return h;
}

// A file's path and its stamp, which changes whenever it does.
static uint64_t hash_file(const uint64_t h, const char *path)
{
    return (hash_text(h, path) ^ sys_file_stamp(path)) * 0x100000001B3ull;
}

// What a file has in it, whatever its path and its time. One that's gone is another than one with nothing in it.
static uint64_t hash_content(const char *path)
{
    size_t size = 0;
    char *text = sys_read_file(path, &size);
    uint64_t h = text ? 0xCBF29CE484222325ull : 1;
    for (size_t i = 0; text && i < size; i++) h = (h ^ (uint8_t)text[i]) * 0x100000001B3ull;
    free(text);
    return h;
}

#include "c_includes.inc"
#include "replay_source.inc"

static uint64_t header_stamp(const char *folder)
{
    file_list headers = own_files_of(folder, header_extensions);
    uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < headers.count; i++) h = hash_file(h, headers.items[i]);
    free_files(&headers);
    return h;
}

static bool splits_plumbing(const build *b);

// Precompiled header of game.h for debug split builds (splits_plumbing): game.c and its code parts spend most of their
// compile time re-parsing game.h and the engine/MinGW headers. On body-only edits game.h is unchanged, so a warm
// game.h.pch cuts compile time directly; when game.h changes, the new PCH is built in parallel with the rest of the
// batch at zero extra wall time so the next body edit hits it.
// Clang takes a PCH only while game.h has the size and modification time it had when the PCH was built, so the stamp
// holds those as well as game.h's text: game.h written again with an older text (A, then B whose PCH a build cut short
// never made, then A) has A's text and a newer time, and its PCH is made again instead of refused by every compile.
// A PCH clang refuses all the same is dropped where it's met (run_compiles).
static void prepare_pch(build *b, const char *gen, const char *out_dir)
{
    if (b->pch_checked) return;
    b->pch_checked = true;
    b->pch_ready = false;
    b->pch_build = false;
    // (clang makes no precompiled header for two CPUs at once)
    if (!splits_plumbing(b) || b->universal || b->opts->web || b->opts->android || b->opts->ios || sys_env("PURR_TEST_BUILD_EVENTS")) return;
    char *header_path = path_join(gen, "game.h");
    char *header = sys_read_file(header_path, NULL);
    const uint64_t written = sys_file_stamp(header_path);
    free(header_path);
    if (!header) return;
    char *flags = stamp_of(b, C_GAME, false);
    uint64_t h = hash_text(hash_text(hash_text(0xCBF29CE484222325ull, flags), "pch v2"), gen);
    h = hash_text(h, header);
    h = (h ^ written) * 0x100000001B3ull;
    free(flags);
    free(header);
    char stamp[32];
    snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)h);
    free(b->pch_path);
    free(b->pch_stamp_path);
    free(b->pch_stamp);
    b->pch_path = path_join(out_dir, "game.h.pch");
    b->pch_stamp_path = format("%s.stamp", b->pch_path, NULL);
    b->pch_stamp = copy_text(stamp);
    char *old = sys_read_file(b->pch_stamp_path, NULL);
    if (old && strcmp(old, stamp) == 0 && sys_exists(b->pch_path)) b->pch_ready = true;
    else b->pch_build = true;
    free(old);
}

static void queue_pch(const build *b, compiles *list, const char *gen)
{
    if (!b->pch_build || !b->pch_path || !b->pch_stamp_path || !b->pch_stamp) return;
    char *header_path = path_join(gen, "game.h");
    if (list->count == list->cap) {
        list->cap = list->cap * 2 + 64;
        list->items = realloc(list->items, sizeof(compile_job) * (size_t)list->cap);
        if (!list->items) abort();
    }
    compile_job *job = &list->items[list->count++];
    *job = (compile_job){0};
    job->made[0] = header_path;
    job->made[1] = copy_text(b->pch_path);
    job->made[2] = format("-I%s", b->include, NULL);
    job->made[3] = format("-I%s", gen, NULL);
    arg_compiler(&job->a, b->compiler);
    arg(&job->a, "-x");
    arg(&job->a, "c-header");
    arg(&job->a, "-c");
    arg(&job->a, job->made[0]);
    arg(&job->a, "-o");
    arg(&job->a, job->made[1]);
    arg(&job->a, job->made[2]);
    arg(&job->a, job->made[3]);
    config_flags(&job->a, b, false, C_GAME);
    job->stamp_path = copy_text(b->pch_stamp_path);
    job->stamp = copy_text(b->pch_stamp);
}

// A follower's first edit has a private output directory but the same generated plumbing as the project.
// Check the local compile stamp both sides of the copy, since another build removes it before writing.
static bool copy_play_object(const build *b, const char *object, const char *stamp, const char *stamp_path)
{
    char *local = path_join(b->play_cache, path_base(object));
    char *path = format("%s.stamp", local, NULL);
    char *before = sys_read_file(path, NULL);
    bool ok = before && strcmp(before, stamp) == 0 && sys_copy_file(local, object);
    if (ok) {
        char *after = sys_read_file(path, NULL);
        ok = after && strcmp(after, stamp) == 0 && sys_write_text(stamp_path, stamp);
        free(after);
    }
    free(before);
    free(path);
    free(local);
    return ok;
}

// Lists `source` when the stamp beside `object` isn't `h`, what it would be
// compiled from, `first` for the one to start ahead of its turn, `optimized`
// for the generated plumbing (C_GENERATED).
static void queue_unless_stamped(const build *b, compiles *list, const char *source, const char *object, const char *gen,
                                 const uint64_t h, const bool first, const bool optimized, const bool thin, const bool lean)
{
    char stamp[32];
    snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)h);
    char *stamp_path = format("%s.stamp", object, NULL);
    char *old = sys_read_file(stamp_path, NULL);
    const bool copied = !old && b->play_cache && optimized && copy_play_object(b, object, stamp, stamp_path);
    if (!copied && (!old || strcmp(old, stamp) != 0 || !sys_exists(object))) {
        // A failed compile may leave a partial object: never reuse it, even
        // if the source is then put back exactly as it was before the failure.
        // The stamp goes as the compile starts (run_compiles).
        compile_job *job = queue_compile_as(list, b, source, object, gen, false, optimized ? C_GENERATED : C_GAME);
        if (thin) arg(&job->a, "-flto=thin");
        if (thin || optimized) job->size = sys_file_size(source);
        // Every type the game declares is in game.o's debug info (config_flags): once is enough
        if (lean && !b->opts->distribution) arg(&job->a, "-feliminate-unused-debug-types");
        const char *base = path_base(source);
        if (b->pch_ready && b->pch_path && !optimized && !thin && (first || lean)
            && strcmp(base, "game_identity.c") != 0 && strcmp(base, "game_pack.c") != 0 && strcmp(base, "game_lines.c") != 0) {
            arg(&job->a, "-include-pch");
            arg(&job->a, b->pch_path);
            job->pch = true;
        }
        job->stamp_path = stamp_path;
        job->stamp = copy_text(stamp);
        job->first = first;
    } else {
        free(stamp_path);
        report_reused();
    }
    free(old);
}

// purrc still checks the whole game, and leaves a file it would write the same
// alone (folder_write_kept), so a part whose size and time are as they were
// is taken from parts.stamped unread. Keep generated objects by contents, not
// modification times: a C-only edit needn't compile the game or launcher.
// The generated header is shared by both, so a layout change rebuilds both.
// The simulation's identity isn't in it but in game_identity.c, a part of its
// own: an edit of the compiler that writes the same C compiles that part alone.
// Lists `source` when its object isn't what it would compile to, `first` for
// the one to start ahead of its turn, `plumbing` for the generated plumbing a
// debug build compiles as the engine (splits_plumbing). False when the
// generated files aren't there to read.
// (`header` is generated_header_hash's: a big game's header is over a megabyte, which every part's stamp has)
static bool generated_text_stamp(const build *b, const char *source, const uint64_t header, const bool plumbing, const bool thin,
                                 const bool lean, uint64_t *stamp)
{
    char *text = sys_read_file(source, NULL);
    if (!text) return false;
    char *flags = stamp_of(b, plumbing ? C_GENERATED : C_GAME, false);
    uint64_t h = hash_text(0xCBF29CE484222325ull, flags);
    if (thin) h = hash_text(h, "ThinLTO partitions v1");
    if (lean) h = hash_text(h, "a part of the code");
    // Test the generated bytes, header and flags against the path the editor's ordinary build used.
    char *local = b->play_cache && plumbing ? format("%s/gen/%s", b->play_cache, path_base(source)) : NULL;
    h = hash_text(hash_text(h, local ? local : source), text);
    free(local);
    free(flags);
    free(text);
    *stamp = (h ^ header) * 0x100000001B3ull;
    return true;
}

// The hash of the generated header, false where there's none to read
static bool generated_header_hash(const char *gen, uint64_t *hash)
{
    char *path = path_join(gen, "game.h");
    char *header = sys_read_file(path, NULL);
    free(path);
    if (!header) return false;
    *hash = hash_text(0xCBF29CE484222325ull, header);
    free(header);
    return true;
}

static bool queue_generated(const build *b, compiles *list, const char *source, const char *object, const char *gen,
                            const bool first, const bool plumbing, const bool thin, const bool lean)
{
    uint64_t h = 0, header = 0;
    if (!generated_header_hash(gen, &header) || !generated_text_stamp(b, source, header, plumbing, thin, lean, &h)) return false;
    queue_unless_stamped(b, list, source, object, gen, h, first, plumbing, thin, lean);
    return true;
}

// The stamps of a manifest's files, each on a thread: a big game's generated C is a hundred megabytes to read and
// hash, a third of a second one file after another.
typedef struct part_stamp {
    const build *b;
    uint64_t header; // generated_header_hash
    char *source;
    bool first, plumbing, thin, lean;
    bool wanted; // Not looked at already (game_written)
    bool ok;
    uint64_t stamp;
    // What the stamp was last time, for a file that is as it was then (parts_stamped): its size and time, and what
    // else the stamp is made of. A big game's plumbing is a hundred megabytes an edit of its code leaves alone.
    uint64_t file, with;
    bool known, settled;
    uint64_t known_stamp;
} part_stamp;

static void part_stamp_work(void *context, const uint32_t i)
{
    part_stamp *p = &((part_stamp *)context)[i];
    if (!p->wanted) return;
    p->file = sys_file_stamp(p->source);
    if (p->known && p->file) { // (p->known says the last file's size and time, and the rest, are these)
        p->stamp = p->known_stamp;
        p->ok = true;
        return;
    }
    const uint64_t before = sys_time();
    p->ok = generated_text_stamp(p->b, p->source, p->header, p->plumbing, p->thin, p->lean, &p->stamp);
    // Kept for next time where a later write would show: read two seconds or more after it was written, and the
    // same file after the read as before it
    const uint64_t written = sys_file_written(p->source);
    p->settled = p->ok && written && written <= before && before - written >= 2u * SYS_TIME_SECOND
              && sys_file_stamp(p->source) == p->file;
}

// What a part's stamp is made of besides its own text: the flags it compiles with, how it's cut, and the header.
static uint64_t part_stamp_with(const build *b, const part_stamp *p)
{
    char *flags = stamp_of(b, p->plumbing ? C_GENERATED : C_GAME, false);
    uint64_t h = hash_text(0xCBF29CE484222325ull, flags);
    free(flags);
    const char marks[] = {(char)('0' + p->thin), (char)('0' + p->lean), (char)('0' + p->first), (char)('0' + p->plumbing), 0};
    h = hash_text(hash_text(h, marks), p->source);
    return (h ^ p->header) * 0x100000001B3ull;
}

#define PARTS_STAMPED_FILE "parts.stamped"

// Fills each wanted part's `with`, and `known` where <gen>/parts.stamped has its stamp for the file as it is now.
static void parts_stamped_read(const build *b, const char *gen, part_stamp *stamps, const int count)
{
    for (int i = 0; i < count; i++) {
        if (stamps[i].wanted && stamps[i].source) stamps[i].with = part_stamp_with(b, &stamps[i]);
    }
    char *path = path_join(gen, PARTS_STAMPED_FILE);
    char *text = sys_read_file(path, NULL);
    free(path);
    for (char *line = text; line && *line;) {
        char *end = strchr(line, '\n');
        if (!end) break;
        *end = 0;
        unsigned long long file = 0, with = 0, stamp = 0;
        int at = 0;
        if (sscanf(line, "%llx %llx %llx %n", &file, &with, &stamp, &at) == 3 && at > 0) {
            for (int i = 0; i < count; i++) {
                part_stamp *p = &stamps[i];
                if (!p->wanted || !p->source || p->known || p->with != with || strcmp(path_base(p->source), line + at) != 0) continue;
                // The file's size and time are asked on the thread that would read it: here only what was kept
                p->known = sys_file_stamp(p->source) == file && file != 0;
                p->known_stamp = stamp;
            }
        }
        line = end + 1;
    }
    free(text);
}

// Keeps the stamps that may be kept (part_stamp.settled, and the ones taken as kept this time), where that differs
// from what's there.
static void parts_stamped_write(const char *gen, const part_stamp *stamps, const int count)
{
    char *path = path_join(gen, PARTS_STAMPED_FILE);
    char *was = sys_read_file(path, NULL);
    size_t len = 0, room = 256;
    char *text = malloc(room);
    if (!text) abort();
    text[0] = 0;
    for (int i = 0; i < count; i++) {
        const part_stamp *p = &stamps[i];
        if (!p->wanted || !p->source || !p->ok || !(p->known || p->settled)) continue;
        const char *name = path_base(p->source);
        const size_t need = strlen(name) + 64u;
        if (len + need > room) {
            room = (len + need) * 2u;
            text = realloc(text, room);
            if (!text) abort();
        }
        len += (size_t)snprintf(text + len, room - len, "%016llx %016llx %016llx %s\n", (unsigned long long)p->file,
                                (unsigned long long)p->with, (unsigned long long)p->stamp, name);
    }
    if (!was || strcmp(was, text) != 0) sys_write_text(path, text);
    free(was);
    free(text);
    free(path);
}

// Lists the .c and .cpp files of the game, or of one of its packages
// (`package`, its name), in `folder_path` to compile into a folder of the
// cache, each one again only when it, a header in that folder, or the flags
// changed: each object has a stamp of what made it. So does what its C
// includes from elsewhere (c_includes.inc), but for a package that comes with
// purr (`purrs_own`), which is whole. Objects for a library are kept apart on
// Linux, as the engine's are.
static void queue_c_files(const build *b, compiles *list, const char *folder_path, const char *package, const bool purrs_own,
                          file_list *objects, const char *gen)
{
    file_list sources = own_files_of(folder_path, source_extensions);
    if (sources.count == 0) return;
    char *dir = path_join(b->cache, for_linux(b->opts) && b->library ? "c-pic" : "c");
    if (package) {
        char sub[512];
        snprintf(sub, sizeof sub, "packages/%s", package);
        char *base = dir;
        dir = path_join(base, sub);
        free(base);
    }
    sys_mkdirs(dir);
    // A package's C is library code, as the engine's is: a debug build keeps
    // it optimized (with symbols), and only the game's own C at -O0
    const c_kind kind = package ? C_ENGINE : C_GAME;
    char *flags = stamp_of(b, kind, true);
    uint64_t common = hash_text(0xCBF29CE484222325ull, flags);
    free(flags);
    if (b->opts->server) {
        char *header = path_join(gen, "game.h");
        common = hash_file(common, header);
        free(header);
    }
    file_list headers = own_files_of(folder_path, header_extensions);
    for (int i = 0; i < headers.count; i++) common = hash_file(common, headers.items[i]);
    free_files(&headers);
    if (!purrs_own) common = hash_c_outside(common, folder_path, header_extensions);
    char *folder = path_join(folder_path, "");
    const size_t prefix = strlen(folder);
    free(folder);
    for (int i = 0; i < sources.count; i++) {
        char name[512]; // lib/noise.c: lib_noise.c.o
        snprintf(name, sizeof name, "%s.o", sources.items[i] + prefix);
        for (char *p = name; *p; p++) {
            if (*p == '/') *p = '_';
        }
        char *object = path_join(dir, name);
        char *stamp_path = format("%s.stamp", object, NULL);
        char stamp[32];
        snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)hash_file(common, sources.items[i]));
        char *old = sys_read_file(stamp_path, NULL);
        if (!old || strcmp(old, stamp) != 0 || !sys_exists(object)) {
            compile_job *job = queue_compile_as(list, b, sources.items[i], object, b->opts->server ? gen : NULL, false, kind);
            job->size = source_compile_weight(sources.items[i]);
            c_defines(&job->a, b);
            job->stamp_path = stamp_path;
            job->stamp = copy_text(stamp);
        } else {
            free(stamp_path);
        }
        add_file(objects, object);
        free(old);
        free(object);
    }
    free(dir);
    free_files(&sources);
}

#include "editor_libraries.inc"

static void queue_package_c(const build *b, compiles *list, int p, file_list *objects, const char *gen)
{
    const char *name = b->packages.items[p].name;
    if (b->editor_libraries && b->packages.items[p].line->builtin) {
        if (strcmp(name, "Box2D") == 0 && installed_library(b, "box2d", objects)) return;
        if (strcmp(name, "Box3D") == 0 && installed_library(b, "box3d", objects)) return;
    }
    queue_c_files(b, list, b->packages.items[p].folder, name, b->packages.items[p].line->builtin, objects, gen);
}

// Whether a build's generated C comes in two (codegen_options.split_plumbing):
// the game's code in game.c, compiled as the game's own C is, and everything
// else in game_plumbing.c, optimized (C_GENERATED). Only where the two
// differ: a debug build optimizes its plumbing and leaves the game's code as
// written, for its debugger.
static bool splits_plumbing(const build *b)
{
    return !b->opts->release && !b->opts->distribution && !b->opts->optimization;
}

// Whether a part the generate marks for ThinLTO is compiled for it. On a Mac it's an object as any other: Apple's
// linker and lipo read no bitcode of a newer LLVM than their own.
static bool takes_thin(const build *b)
{
    return !splits_plumbing(b) && !for_macos(b->opts);
}

// The game's C, and its packages'.
static void queue_game_c(const build *b, compiles *list, c_side *out, const char *gen)
{
    queue_c_files(b, list, b->folder, NULL, false, &out->objects, gen);
    if (list->packages_queued) {
        // Restore the original order of diagnostics and link inputs. The
        // running processes still belong to the same jobs after this move.
        const int begin = list->packages_begin, end = list->packages_end;
        const int packages = end - begin, game = list->count - end;
        if (packages && game) {
            compile_job *saved = malloc((size_t)packages * sizeof *saved);
            if (!saved) abort();
            memcpy(saved, list->items + begin, (size_t)packages * sizeof *saved);
            memmove(list->items + begin, list->items + end, (size_t)game * sizeof *saved);
            memcpy(list->items + begin + game, saved, (size_t)packages * sizeof *saved);
            free(saved);
            for (int i = 0; i < list->running_count; i++) {
                const int job = list->job_of[i];
                if (job >= begin) list->job_of[i] += job < end ? game : -packages;
            }
        }
        for (int i = 0; i < list->package_objects.count; i++) add_file(&out->objects, list->package_objects.items[i]);
    } else {
        for (int p = 0; p < b->packages.count; p++)
            queue_package_c(b, list, p, &out->objects, gen);
    }
}

// Lists what a build of the game is made of and isn't compiled yet: the
// engine, the game's generated C (`game_c`) and what starts it (`start_c`: its
// launcher, or its library's side of a host) into `objects`, and the game's
// own C and its packages', whose objects go in `c`.
static bool queue_game(build *b, compiles *list, const char *gen, const char *game_c, const char *start_c,
                       const file_list *objects, c_side *c)
{
    queue_engine(b, list);
    char *out_dir = path_dir(objects->items[0]);
    prepare_pch(b, gen, out_dir);
    free(out_dir);
    b->plumbing_schema_stamp = 0;
    char *manifest_path = path_join(gen, "game_parts.txt");
    char *manifest = sys_read_file(manifest_path, NULL);
    free(manifest_path);
    bool ok = true;
    b->generated_lto = false;
    part_stamp *stamps = NULL;
    int stamp_count = 0, at = 0;
    uint64_t plumbing_hash = 0xCBF29CE484222325ull;
    int plumbing_count = 0;
    if (manifest) {
        // Well-formed lines alone: the loop below says what's wrong with another
        for (const char *line = manifest; *line; line = strchr(line, '\n') ? strchr(line, '\n') + 1 : line + strlen(line)) stamp_count++;
        stamps = calloc((size_t)stamp_count + 1u, sizeof *stamps);
        if (!stamps) abort();
        uint64_t header = 0;
        const bool have_header = generated_header_hash(gen, &header);
        int n = 0;
        for (const char *line = manifest; *line && n < stamp_count; n++) {
            const char *end = strchr(line, '\n');
            const size_t len = end ? (size_t)(end - line) : strlen(line);
            char *name = len >= 10 ? malloc(len - 3) : NULL;
            if (name) {
                memcpy(name, line + 4, len - 4);
                name[len - 4] = 0;
            }
            if (name && (line[0] == '0' || line[0] == '1') && line[1] == ' ' && (line[2] == '0' || line[2] == '1') && line[3] == ' '
                && strncmp(name, "game", 4) == 0 && has_extension(name, ".c") && !strchr(name, '/') && !strchr(name, 92)
                && !strstr(name, "..")) {
                const bool plumbing = line[0] == '1', main = strcmp(name, "game.c") == 0;
                bool early = false;
                for (int i = 0; i < b->early_queued.count; i++) early = early || strcmp(b->early_queued.items[i], name) == 0;
                stamps[n] = (part_stamp){.b = b, .header = header, .source = path_join(gen, name), .first = main, .plumbing = plumbing,
                                         .thin = line[2] == '1' && takes_thin(b),
                                         .lean = !plumbing && !main && splits_plumbing(b), .wanted = !early && have_header};
            }
            free(name);
            line = end ? end + 1 : line + len;
        }
        parts_stamped_read(b, gen, stamps, stamp_count);
        build_threads_each((uint32_t)stamp_count, (uint32_t)(b->jobs > 0 ? b->jobs : 1), part_stamp_work, stamps);
        parts_stamped_write(gen, stamps, stamp_count);
        for (char *line = manifest; *line && ok; at++) {
            char *end = strchr(line, '\n');
            if (end) *end = '\0';
            if (strlen(line) < 10 || strncmp(line + 4, "game", 4) != 0 || !has_extension(line + 4, ".c")
                || (line[0] != '0' && line[0] != '1') || line[1] != ' '
                || (line[2] != '0' && line[2] != '1') || line[3] != ' '
                || strchr(line + 4, '/') || strchr(line + 4, '\\') || strstr(line + 4, "..")) {
                say_error("invalid generated C manifest; rebuild the game");
                ok = false;
                break;
            }
            const bool plumbing = line[0] == '1', thin = line[2] == '1' && takes_thin(b);
            const char *name = line + 4;
            const bool main = strcmp(name, "game.c") == 0;
            char *source = path_join(gen, name);
            char *stem = copy_text(objects->items[0]);
            if (has_extension(stem, ".o")) stem[strlen(stem) - 2] = '\0';
            char *suffix = copy_text(name + 4);
            if (has_extension(suffix, ".c")) suffix[strlen(suffix) - 2] = '\0';
            char *object = main ? copy_text(objects->items[0]) : format("%s%s.o", stem, suffix);
            free(stem);
            free(suffix);
            // A debug build's code beside game.c: its other parts, compiled as it is. (And any of them looked at
            // already, and compiling if it changed: game_written)
            bool early = false;
            for (int i = 0; i < b->early_queued.count; i++) early = early || strcmp(b->early_queued.items[i], name) == 0;
            if (!early) {
                ok = stamps[at].ok;
                if (ok) queue_unless_stamped(b, list, source, object, gen, stamps[at].stamp, main, plumbing, thin, stamps[at].lean);
            }
            if (ok && plumbing && strncmp(name, "game_plumbing_code", 18) != 0) { // (The game's own code writes no schema)
                plumbing_count++;
                plumbing_hash = (plumbing_hash ^ stamps[at].stamp) * 0x100000001B3ull;
            }
            if (!main) add_file(&c->objects, object);
            b->generated_lto = b->generated_lto || thin;
            free(source);
            free(object);
            line = end ? end + 1 : line + strlen(line);
        }
        if (ok && splits_plumbing(b) && plumbing_count > 0) {
            // Confirm generated C was actually split (not the "Not split" fallback stub) before trusting plumbing_hash
            char *p0 = path_join(gen, "game_plumbing.c");
            FILE *pf = fopen(p0, "rb");
            char head[64] = "";
            if (pf) {
                const size_t got = fread(head, 1, sizeof head - 1, pf);
                head[got] = '\0';
                fclose(pf);
            }
            free(p0);
            if (strncmp(head, "// Generated by purrc: this game's generated C is whole", 55) != 0) {
                b->plumbing_schema_stamp = plumbing_hash ? plumbing_hash : 1u;
            }
        }
        for (int i = 0; i < stamp_count; i++) free(stamps[i].source);
        free(stamps);
        free(manifest);
    } else {
        say_error("the generated C manifest for %s is missing; rebuild the game", game_c);
        ok = false;
    }
    if (ok) ok = queue_generated(b, list, start_c, objects->items[1], gen, false, false, false, false);
    free_files(&b->early_queued);
    if (!ok) {
        free_compiles(list);
        return false;
    }
    // The reactor links the same wasm32 objects as a web game. Only the
    // legacy native replay library excludes extensions.
    if (!b->replay_library || b->opts->web) queue_game_c(b, list, c, gen);
    if (b->pch_build && list->count > 0) queue_pch(b, list, gen);
    return true;
}

// Links to the ELF shared library at `path` by its name, so the program asks
// for it by name, wherever the two are put.
static void link_by_name(c_side *out, const char *path)
{
    char *dir = path_dir(path);
    char *search = format("-L%s", dir, NULL);
    char *name = format("-l:%s", path_base(path), NULL);
    add_file(&out->link, search);
    add_file(&out->link, name);
    free(dir);
    free(search);
    free(name);
}

// The pages of Android's newer phones: a library loads there when its
// segments are aligned to them (the game's own is: link_android).
#define ANDROID_PAGE_SIZE 16384

// A shared library for a Unity Android player: linked to, and put beside the
// game's library, which asks for it by its soname, or by its file's name when
// it has none. An Android app's libraries are named lib<name>.so, one of a
// name for each CPU. False after saying why it can't go in.
static bool add_android_library(const build *b, const char *path, const lib_info *info, c_side *out)
{
    const char *name = info->name[0] ? info->name : path_base(path);
    const size_t n = strlen(name);
    if (n < 7 || strncmp(name, "lib", 3) != 0 || strcmp(name + n - 3, ".so") != 0) {
        say_error("%s can't go in an Android app: it must be named lib<name>.so, not %s", path, name);
        say_note(info->name[0] ? "relink it with -Wl,-soname,lib<name>.so"
                               : "rename the file");
        return false;
    }
    if (strcmp(name, "libpurr_game.so") == 0) {
        say_error("%s can't go in an Android app: purr uses the name libpurr_game.so. Rename it", path);
        return false;
    }
    for (int i = 0; i < out->names.count; i++) {
        if (strcmp(out->names.items[i], name) != 0) continue;
        say_error("two libraries for %s are named %s: %s and %s", android_abis[b->abi], name,
                out->dynamic.items[i], path);
        say_note("rename or remove one of them");
        return false;
    }
    if (info->page_size && info->page_size < ANDROID_PAGE_SIZE) {
        say_warning("%s is aligned for %u KiB pages, and phones with 16 KiB pages may not load it",
                path, (unsigned)(info->page_size / 1024));
        say_note("Google Play requires this. Build the library with NDK r28 or newer, or link it with "
                 "-Wl,-z,max-page-size=16384");
    }
    add_file(&out->dynamic, path);
    add_file(&out->names, name);
    link_by_name(out, path);
    return true;
}

// The libraries in `folder` (the game's or a package's) built for the target:
// static ones (and Windows import libraries) are linked in, and dynamic ones
// are linked to and go next to the program, which finds them there (on
// Android, in the player). A library purr can't read is left out, saying so; one
// for another platform or CPU is left out quietly. False after saying why a
// library for the target can't be used.
static bool find_libraries_in(const build *b, const char *folder, c_side *out)
{
    file_list libraries = own_files_of(folder, library_extensions);
    const lib_platform platform = target_platform(b);
    const unsigned cpu = target_cpu(b);
    bool dynamic = false;
    bool ok = true;
    for (int i = 0; i < libraries.count && ok; i++) {
        const char *path = libraries.items[i];
        const lib_info info = lib_identify_file(path);
        if (info.platform == LIB_UNKNOWN) {
            say_warning("left out %s: can't tell its platform. Use a library built for this target", path);
            continue;
        }
        // Linux's and Android's are both ELF (see libraries.h): if the link
        // fails, one taken for Linux's may be why
        if (platform == LIB_ANDROID && info.platform == LIB_LINUX && (info.cpus & cpu)) add_file(&out->unsure, path);
        if (info.platform != platform || !(info.cpus & cpu)) continue;
        if (b->universal && !(info.cpus & LIB_X64)) {
            say_warning("%s has no x86_64 code, so this build won't run on Intel Macs", path);
            say_note("to support them, use a universal library: `lipo -create` joins an arm64 one and an x86_64 one");
            out->one_cpu = true;
        }
        if (!info.dynamic) {
            add_file(&out->link, path);
            continue;
        }
        if (platform == LIB_ANDROID) {
            ok = add_android_library(b, path, &info, out);
            continue;
        }
        add_file(&out->dynamic, path);
        dynamic = true;
        // Windows' is linked through its import library (a .lib, static above): the .dll only goes next to the game
        if (platform == LIB_MACOS) add_file(&out->link, path);
        else if (platform == LIB_LINUX) link_by_name(out, path); // So the program looks for it by name: next to itself
    }
    if (dynamic && platform == LIB_MACOS) add_file(&out->link, "-Wl,-rpath,@loader_path");
    else if (dynamic && platform == LIB_LINUX) add_file(&out->link, "-Wl,-rpath,$ORIGIN");
    free_files(&libraries);
    return ok;
}

// The game's libraries, and its packages'.
static bool find_libraries(const build *b, c_side *out)
{
    if (b->replay_library && !b->opts->web) return true;
    bool ok = find_libraries_in(b, b->folder, out);
    for (int p = 0; p < b->packages.count && ok; p++) ok = find_libraries_in(b, b->packages.items[p].folder, out);
    return ok;
}

// Copies the game's dynamic libraries into `dir`, next to its program. Ones
// already there and up to date stay: the running game may have them open.
static void copy_dynamic(const c_side *c, const char *dir)
{
    for (int i = 0; i < c->dynamic.count; i++) {
        const char *from = c->dynamic.items[i];
        char *to = path_join(dir, path_base(from));
        const bool current = sys_file_size(to) == sys_file_size(from) && sys_mtime(to) >= sys_mtime(from);
        if (strcmp(from, to) != 0 && !current) {
            size_t len = 0;
            char *data = sys_read_file(from, &len);
            if (!data || !sys_write_file(to, data, len)) {
                say_error("can't copy %s next to the game, to %s", from, to);
            }
            free(data);
        }
        free(to);
    }
}

static void write_import(void *user, const char *name, const size_t len)
{
    fprintf(user, "%.*s\n", (int)len, name);
}

// What a web program may leave for the page to define: the functions the
// prebuilt platform layer calls and doesn't define, which are purr.js's.
// Any other function nothing defines stops the link; allowing them
// all would leave it to fail when it's called. Lists them in a file next to
// `output`, and returns the linker's flag for it, to free().
static char *page_imports_flag(const char *output, const char *platform_lib)
{
    char *dir = path_dir(output);
    char *path = path_join(dir, "page-imports.txt");
    FILE *f = fopen(path, "wb");
    if (f) {
        size_t size = 0;
        char *archive = sys_read_file(platform_lib, &size);
        if (archive) wasm_archive_imports((const unsigned char *)archive, size, "env", write_import, f);
        free(archive);
        fclose(f);
    }
    char *flag = format("--allow-undefined-file=%s", path, NULL);
    free(dir);
    free(path);
    return flag;
}

// On the web, a C function of the game's that nothing defines: natively a
// library did, of a kind the web doesn't have.
static void explain_web_externs(const char *text, const char *externs)
{
    if (!externs) return;
    static const char undefined[] = "undefined symbol: ";
    bool missing = false;
    for (const char *line = externs; *line;) {
        const char *end = strchr(line, '\n');
        const size_t len = (size_t)(end - line);
        for (const char *at = text; (at = strstr(at, undefined));) {
            at += sizeof undefined - 1;
            if (strncmp(at, line, len) != 0 || (at[len] != '\n' && at[len] != '\r' && at[len] != '\0')) continue;
            say_error("nothing defines the C function %.*s for the web", (int)len, line);
            missing = true;
            break;
        }
        line = end + 1;
    }
    if (missing) {
        say_note("define it in a C file or a WebAssembly library (.a). If it's native only, add a "
                 "stand-in inside '#ifdef __wasm__'");
    }
}

// A link that failed, explained where purr knows more than the linker says.
static void explain_link(const build *b, const char *const *argv)
{
    int code;
    char *text = said(argv, &code);
    if (code != 0 && code != -1) explain_silence("linking", NULL, argv[0], code, text);
    explain_cpp_link(text);
    if (b->opts->web) explain_web_externs(text, b->externs);
    free(text);
}

// What a link is made of: its command line, and each file it names as it is
// now, but what it makes (after -o, and the .pdb), whatever that is named; and
// the debug views it puts in a .pdb.
static uint64_t link_stamp(const args *a, const build *b, const char *pdb_flag)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < a->count; i++) {
        if (a->items[i] == pdb_flag || (i > 0 && strcmp(a->items[i - 1], "-o") == 0)) continue;
        h = (hash_text(h, a->items[i]) ^ 0xFFu) * 0x100000001B3ull;
        h = (h ^ sys_file_stamp(a->items[i])) * 0x100000001B3ull;
    }
    if (b->views) {
        char *path = path_join(b->views, "game.natvis");
        char *natvis = sys_read_file(path, NULL);
        h = hash_text(h, natvis ? natvis : "");
        free(natvis);
        free(path);
    }
    return h;
}

// The same ThinLTO policy on native, web and Android links (none on a Mac: takes_thin). Cache keys include target and flags.
static void generated_lto_flags(args *a, const build *b, char **cache_flag, char **jobs_flag)
{
    if (!b->generated_lto) return;
    const build_options *opts = b->opts;
    char *lto_cache = NULL, *lto_jobs = NULL;
    arg(a, "-flto=thin");
    if (!opts->web) arg(a, "-fuse-ld=lld");
    char *cache = path_join(b->cache, "thinlto");
    sys_mkdirs(cache);
    lto_cache = format("--thinlto-cache-dir=%s", cache, NULL);
    arg(a, "-Xlinker");
    arg(a, lto_cache);
    char jobs[32];
    snprintf(jobs, sizeof jobs, "%d", b->jobs);
    lto_jobs = format("--thinlto-jobs=%s", jobs, NULL);
    arg(a, "-Xlinker");
    arg(a, lto_jobs);
    free(cache);
    *cache_flag = lto_cache;
    *jobs_flag = lto_jobs;
}

// Links `objects`, the game's C (`c`, NULL for purr run's host) and the
// engine's objects into `output`: a program, with the platform layer, or with
// `shared`, a library of the game for a host to load (see purr/host.h), whose
// debug info on Windows goes in `pdb`. With `kept`, only when it would make
// something other than what it made there last time: <output>.stamp says what
// that was made of.
// Runs a link whose arguments may be more than a command line holds (Windows': 32,767 characters, which a big
// game's objects' paths pass): then they go in a file, `<beside>.rsp`, that the compiler reads (@file), each quoted as
// its command line's reader takes it.
static int run_link(const char *const *items, const char *beside)
{
    size_t length = 0;
    int count = 0;
    for (; items[count]; count++) length += strlen(items[count]) + 3u;
#ifdef PURR_EMBEDDED_CLANG
    const int head = 2; // purr, cc
#else
    const int head = 1;
#endif
    if (length < 24000u || count <= head) return sys_run(items, NULL, false);
    size_t room = length * 2u + 16u, at = 0;
    char *text = malloc(room);
    if (!text) abort();
    for (int i = head; i < count; i++) {
        text[at++] = '"';
        for (const char *c = items[i]; *c;) {
#ifdef _WIN32
            // Backslashes are themselves but before a quote, or the closing one, where each is two
            size_t slashes = 0;
            while (c[slashes] == 92) slashes++;
            if (slashes) {
                const bool doubled = c[slashes] == '"' || !c[slashes];
                for (size_t k = 0; k < slashes * (doubled ? 2u : 1u); k++) text[at++] = 92;
                c += slashes;
                continue;
            }
#else
            if (*c == 92) text[at++] = 92;
#endif
            if (*c == '"') text[at++] = 92;
            text[at++] = *c++;
        }
        text[at++] = '"';
        text[at++] = 10;
    }
    text[at] = 0;
    char *file = format("%s.rsp", beside, NULL);
    char *named = format("@%s", file, NULL);
    int code = -1;
    if (sys_write_text(file, text)) {
        const char *run[4] = {items[0], head == 2 ? items[1] : named, head == 2 ? named : NULL, NULL};
        code = sys_run(run, NULL, false);
    }
    free(named);
    free(file);
    free(text);
    return code;
}

// Packs the engine objects without constructors into one static archive (<cache>/engine/libengine.a) once per
// engine build: linking a game library then pulls only the engine files it references (smaller DLL/PDB and faster
// link) while memory.c.o and page.c.o stay direct so their constructors always run.
static bool engine_object_has_constructor(const char *path)
{
    const char *base = path_base(path);
    return strcmp(base, "memory.c.o") == 0 || strcmp(base, "page.c.o") == 0;
}

static void ensure_engine_archive(build *b)
{
    // (Apple's linker takes no universal objects from an archive)
    if (b->installed_engine || b->universal || !b->llvm_ar || b->engine.count == 0 || b->opts->web || b->opts->android || b->opts->ios) return;
    char *engine_dir = path_dir(b->engine.items[0]);
    char *archive = path_join(engine_dir, "libengine.a");
    char *stamp_path = format("%s.stamp", archive, NULL);
    uint64_t h = hash_text(0xCBF29CE484222325ull, b->llvm_ar);
    file_list direct = {0}, members = {0};
    for (int i = 0; i < b->engine.count; i++) {
        h = hash_file(h, b->engine.items[i]);
        if (engine_object_has_constructor(b->engine.items[i])) add_file(&direct, b->engine.items[i]);
        else add_file(&members, b->engine.items[i]);
    }
    char stamp[32];
    snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)h);
    char *old = sys_read_file(stamp_path, NULL);
    bool ok = old && strcmp(old, stamp) == 0 && sys_exists(archive);
    free(old);
    if (!ok && members.count > 0) {
        sys_remove(stamp_path);
        sys_remove(archive);
        size_t room = 256;
        for (int i = 0; i < members.count; i++) room += strlen(members.items[i]) * 2u + 4u;
        char *rsp_text = malloc(room);
        if (!rsp_text) abort();
        size_t at = 0;
        for (int i = 0; i < members.count; i++) {
            rsp_text[at++] = '"';
            for (const char *c = members.items[i]; *c; c++) {
                if (*c == '\\' || *c == '"') rsp_text[at++] = '\\';
                rsp_text[at++] = *c;
            }
            rsp_text[at++] = '"';
            rsp_text[at++] = '\n';
        }
        rsp_text[at] = '\0';
        char *rsp = format("%s.rsp", archive, NULL);
        char *at_rsp = format("@%s", rsp, NULL);
        if (sys_write_text(rsp, rsp_text)) {
            const char *argv[] = {b->llvm_ar, "rcs", archive, at_rsp, NULL};
            ok = sys_run(argv, NULL, true) == 0 && sys_exists(archive);
            if (ok) sys_write_text(stamp_path, stamp);
        }
        sys_remove(rsp);
        free(at_rsp);
        free(rsp);
        free(rsp_text);
    }
    free_files(&members);
    free(stamp_path);
    free(engine_dir);
    if (ok) {
        free(b->engine_archive);
        b->engine_archive = archive;
        free_files(&b->engine_direct);
        b->engine_direct = direct;
    } else {
        free(archive);
        free_files(&direct);
    }
}

// What an earlier link of the same program left, which stands where this one would leave the same
typedef struct kept_link {
    char *stamp_path; // What that link was of
    const char *output, *pdb;
    bool same;        // It stands: nothing was linked
} kept_link;

static bool link_objects(build *b, const file_list *objects, const c_side *c, const char *output,
                         const bool shared, const char *pdb, kept_link *kept)
{
    const build_options *opts = b->opts;
    if (shared && !opts->web && !opts->android && !opts->ios) ensure_engine_archive(b);
    args a = {0};
    char *natvis = b->views ? format("-Xlink=-natvis:%s/game.natvis", b->views, NULL) : NULL;
    char *lto_cache = NULL, *lto_jobs = NULL;
    char *lib_dir = path_join(b->root, opts->web ? "lib/web" : native_lib_dir(opts));
    char *platform_lib = format("%s/lib%s.a", lib_dir, "purr_platform");
    char *pdb_flag = NULL;
    char *ld_flag = NULL;
    char *imports_flag = NULL;
    char *mingw_lib = NULL, *dllcrt = NULL, *crtbegin = NULL, *crtend = NULL, *mingw_L = NULL;
#ifdef _WIN32
    // Invoke ld.lld directly for Windows MinGW shared libraries (hot-reload game DLLs) to skip clang driver startup
    const bool direct_lld = shared && for_windows(opts) && !b->generated_lto && b->ld_lld
                            && build_target.flag && build_target.sysroot_dir && (!c || c->link.count == 0)
                            && !sys_env("PURR_TEST_BUILD_EVENTS");
#else
    const bool direct_lld = false;
#endif
    if (direct_lld) {
#ifdef PURR_EMBEDDED_CLANG
        arg(&a, b->ld_lld);
        arg(&a, "ld");
#else
        arg(&a, b->ld_lld);
#endif
        mingw_lib = path_join(build_target.sysroot_dir, "x86_64-w64-mingw32/lib");
        dllcrt = path_join(mingw_lib, "dllcrt2.o");
        crtbegin = path_join(mingw_lib, "crtbegin.o");
        crtend = path_join(mingw_lib, "crtend.o");
        mingw_L = format("-L%s", mingw_lib, NULL);
        arg(&a, build_target.sysroot_flag);
        arg(&a, "-m");
        arg(&a, "i386pep");
        arg(&a, "--shared");
        if (b->replay_library) {
            arg(&a, "-s");
            arg(&a, "--no-insert-timestamp"); // A trusted rebuild can compare the entire DLL byte for byte
        }
        arg(&a, "-Bdynamic");
        arg(&a, "-e");
        arg(&a, "DllMainCRTStartup");
        arg(&a, "--enable-auto-image-base");
        arg(&a, "-o");
        arg(&a, output);
        arg(&a, dllcrt);
        arg(&a, crtbegin);
        arg(&a, mingw_L);
        for (int i = 0; i < objects->count; i++) arg(&a, objects->items[i]);
        if (c) link_object_list(&a, &c->objects, true, true);
        if (b->engine_archive) {
            for (int i = 0; i < b->engine_direct.count; i++) arg(&a, b->engine_direct.items[i]);
            arg(&a, b->engine_archive);
        } else {
            link_object_list(&a, &b->engine, true, !b->llvm_ar);
        }
        if (natvis) arg(&a, natvis);
        if (pdb) {
            pdb_flag = format("--pdb=%s", pdb, NULL);
            arg(&a, pdb_flag);
        }
        arg_list(&a, native_libs);
        arg(&a, build_target.builtins);
        arg(&a, crtend);
    } else {
        arg_compiler(&a, b->compiler);
        if (build_target.flag) {
            arg(&a, build_target.flag);
            arg(&a, build_target.sysroot_flag);
        }
        if (b->universal && c && c->one_cpu) {
            arg(&a, "-arch"); // Its half of each object
            arg(&a, "arm64");
        } else if (b->universal) arg_list(&a, universal_cpus);
        if (shared) arg(&a, "-shared");
        generated_lto_flags(&a, b, &lto_cache, &lto_jobs);
        for (int i = 0; i < objects->count; i++) arg(&a, objects->items[i]);
        if (c) link_object_list(&a, &c->objects, false, true);
        for (int i = 0; c && i < c->link.count; i++) arg(&a, c->link.items[i]);
        if (shared && b->engine_archive) {
            for (int i = 0; i < b->engine_direct.count; i++) arg(&a, b->engine_direct.items[i]);
            arg(&a, b->engine_archive);
        } else {
            link_object_list(&a, &b->engine, false, !b->llvm_ar);
        }
        // The prebuilt platform layer (see platform/CMakeLists.txt). A library of
        // the game has none of it, as its host does: it's linked without the
        // library, so that nothing can come from it.
        if (!shared && !b->replay_library) arg(&a, platform_lib);
        arg(&a, "-o");
        arg(&a, output);
        // With an -O, clang runs any `wasm-opt` on PATH after a web link (clang 18 has no --no-wasm-opt)
        if (!opts->web) build_flags(&a, opts, b->generated_lto && splits_plumbing(b) ? C_GENERATED : C_GAME);
        // Hot-reload libraries keep their public symbols and their existing link
        // policy. Standalone releases only need code reachable from their entry;
        // distributions also strip their symbols.
        if (b->replay_library && !opts->web) arg(&a, "-Wl,-s,--no-insert-timestamp");
        else if ((opts->release || opts->server) && !opts->watch && !shared) {
            if (opts->web && opts->distribution) arg(&a, "-Wl,-s"); // wasm-ld already collects unused sections.
            else if (for_macos(opts)) arg(&a, opts->distribution ? "-Wl,-dead_strip,-S,-x,-no_exported_symbols" : "-Wl,-dead_strip");
            else if (!opts->web) arg(&a, opts->distribution ? "-Wl,--gc-sections,-s" : "-Wl,--gc-sections"); // ELF and Windows' MinGW lld.
        }
        if (opts->web) {
            if (b->replay_library) {
                // Private memory grows on demand up to the wasm32 address space.
                arg(&a, "-nostartfiles");
                arg(&a, "-Wl,-z,stack-size=1048576");
                arg(&a, "-Wl,--no-entry,--export-memory");
                arg(&a, WASM32_MAX_MEMORY);
            } else {
                arg_list(&a, web_link_flags);
                imports_flag = page_imports_flag(output, platform_lib);
                arg(&a, "-Xlinker"); // Not -Wl, which would split a path at its commas
                arg(&a, imports_flag);
            }
#ifndef PURR_EMBEDDED_CLANG
            ld_flag = format("-fuse-ld=%s", b->wasm_ld, NULL); // It may be elsewhere than clang, as with Homebrew
            arg(&a, ld_flag);
#endif
        } else {
#ifdef PURR_EMBEDDED_CLANG
            arg(&a, "-fuse-ld=lld"); // The built-in linker
#else
            if (build_target.flag) arg(&a, "-fuse-ld=lld"); // The machine's own may know nothing of the target
#endif
#ifdef __APPLE__
            if (for_macos(opts) && !getenv("MACOSX_DEPLOYMENT_TARGET")) arg(&a, MACOS_OLDEST);
#endif
            if (for_windows(opts)) {
                // The game's natvis goes in its .pdb, which Visual Studio, VS Code, CLion and WinDbg read it from
                if (natvis) {
                    arg(&a, "-Xlinker"); // Not -Wl, which would split a path at its commas
                    arg(&a, natvis);
                }
                if (shared) {
                    if (pdb) {
                        pdb_flag = format("-Wl,--pdb=%s", pdb, NULL);
                        arg(&a, pdb_flag);
                    }
                } else if (!opts->distribution) {
                    arg(&a, "-Wl,--pdb="); // A debug game gets its debug info in a .pdb
                }
            }
            // A C function nothing defines is said here, as Windows' linker does, and not where the game starts
            if (shared && for_linux(opts)) arg(&a, "-Wl,--no-undefined");
            arg_list(&a, libs_of(opts));
        }
        // A target's C library, when it comes with purr: its libraries by name
        // (on the web, just the C library) and the compiler runtime by path.
        if (build_target.flag) {
            arg(&a, "-nodefaultlibs");
            if (opts->web || for_linux(opts)) arg(&a, "-lc");
            arg(&a, build_target.builtins);
        }
    }
    const char *stamp_path = kept ? kept->stamp_path : NULL;
    char stamp[32] = "";
    bool same = false;
    if (stamp_path) {
        snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)link_stamp(&a, b, pdb_flag));
        char *old = sys_read_file(stamp_path, NULL);
        same = old && strcmp(old, stamp) == 0 && sys_exists(kept->output) && (!pdb || sys_exists(kept->pdb));
        kept->same = same;
        free(old);
        if (!same) sys_remove(stamp_path); // A link cut short leaves nothing that passes
    }
    // A ThinLTO link optimizes the generated C's parts as a whole first, which is most of its time
    build_step_shown(same ? "linked output is up to date" : "linking",
                     !same && b->generated_lto ? "optimizing across files and linking" : NULL);
    const int code = same ? 0 : run_link(a.items, output);
    if (code == 0 && stamp_path && !same) sys_write_text(stamp_path, stamp);
    if (code != 0 && code != -1) explain_link(b, a.items);
    free(a.items);
    free(lib_dir);
    free(platform_lib);
    free(pdb_flag);
    free(ld_flag);
    free(imports_flag);
    free(natvis);
    free(lto_cache);
    free(lto_jobs);
    free(mingw_lib);
    free(dllcrt);
    free(crtbegin);
    free(crtend);
    free(mingw_L);
    if (code == -1) say_error("couldn't start %s; check that the compiler exists and can run",
                              direct_lld ? b->ld_lld : b->compiler);
    return code == 0;
}

// ---------------------------------------------------------------------------
// The web page: the package's shell, with a <script> holding the program as
// base64 and purr.js, which runs it. The same as cmake/web_page.mjs.

static char *base64(const unsigned char *data, const size_t len)
{
    static const char digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char *out = malloc((len + 2) / 3 * 4 + 1);
    if (!out) abort();
    size_t n = 0;
    for (size_t i = 0; i < len; i += 3) {
        const unsigned v = (unsigned)data[i] << 16 | (i + 1 < len ? (unsigned)data[i + 1] << 8 : 0)
                         | (i + 2 < len ? data[i + 2] : 0);
        out[n++] = digits[v >> 18 & 63];
        out[n++] = digits[v >> 12 & 63];
        out[n++] = i + 1 < len ? digits[v >> 6 & 63] : '=';
        out[n++] = i + 2 < len ? digits[v & 63] : '=';
    }
    out[n] = '\0';
    return out;
}

// The installed compiler already links zlib for LLVM. Compress embedded
// release payloads before base64: the page's release runtime accepts gzip
// and raw bytes. Development builds need no additional dependency.
static char *page_payload(const char *data, const size_t len, const bool release)
{
#ifdef PURR_EMBEDDED_CLANG
    if (release && len && len <= UINT_MAX) {
        z_stream stream = {0};
        if (deflateInit2(&stream, 9, Z_DEFLATED, 15 + 16, 8, Z_DEFAULT_STRATEGY) == Z_OK) {
            const uLong bound = deflateBound(&stream, (uLong)len);
            if (bound <= UINT_MAX) {
                unsigned char *compressed = malloc((size_t)bound);
                if (!compressed) abort();
                // A stable header on every host: no timestamp or host OS.
                gz_header header = {0};
                header.os = 255;
                const int header_ok = deflateSetHeader(&stream, &header);
                stream.next_in = (Bytef *)(void *)data;
                stream.avail_in = (uInt)len;
                stream.next_out = compressed;
                stream.avail_out = (uInt)bound;
                if (header_ok == Z_OK && deflate(&stream, Z_FINISH) == Z_STREAM_END && stream.total_out < len) {
                    char *encoded = base64(compressed, (size_t)stream.total_out);
                    free(compressed);
                    deflateEnd(&stream);
                    return encoded;
                }
                free(compressed);
            }
            deflateEnd(&stream);
        }
    }
#else
    (void)release;
#endif
    return base64((const unsigned char *)data, len);
}

// The first line from `from` that's `marker` alone (indented or not), or NULL.
// `after` gets the start of the line after it.
static char *marker_line(char *from, const char *marker, char **after)
{
    const size_t n = strlen(marker);
    for (char *line = from; line && *line;) {
        char *text = line;
        while (*text == ' ' || *text == '\t') text++;
        char *end = text + n;
        if (strncmp(text, marker, n) == 0 && (*end == '\n' || (*end == '\r' && end[1] == '\n'))) {
            *after = end + (*end == '\r' ? 2 : 1);
            return line;
        }
        line = strchr(line, '\n');
        if (line) line++;
    }
    return NULL;
}

// Leaves out the lines purr.js has for purr run's hot reloading, from a
// `// <purr run>` line to a `// </purr run>` one: pages made to ship don't
// have them.
static void strip_reloading(char *script)
{
    char *after_start = NULL;
    char *after_end = NULL;
    for (char *start; (start = marker_line(script, "// <purr run>", &after_start));) {
        if (!marker_line(after_start, "// </purr run>", &after_end)) return;
        memmove(start, after_end, strlen(after_end) + 1);
    }
}

// The run's arguments as JavaScript strings. Quotes, backslashes and HTML
// delimiters aren't part of its session options and are left out.
static void page_arguments(char *text, const size_t size, const char *const *args)
{
    snprintf(text, size, "Purr.arguments = [");
    for (int i = 0; args && args[i]; i++) {
        size_t at = strlen(text);
        if (at + strlen(args[i]) + 8 >= size) break;
        text[at++] = i ? ',' : ' ';
        text[at++] = '"';
        for (const char *c = args[i]; *c; c++) {
            if (*c != '"' && *c != '\\' && *c != '<' && (unsigned char)*c >= ' ') text[at++] = *c;
        }
        text[at++] = '"';
        text[at] = '\0';
    }
    strcat(text, "];\n");
}

// The page around the game: the game's own shell.html, which replaces the
// package's (its loader, its look, or none), or the package's. NULL, said,
// for one that can't be read or has no {{{ SCRIPT }}} for the program.
static char *page_shell(const char *root, const char *folder)
{
    char *own = path_join(folder, "shell.html");
    const bool custom = sys_exists(own);
    char *path = custom ? own : path_join(root, "web/shell.html");
    if (!custom) free(own);
    char *shell = sys_read_file(path, NULL);
    if (!shell) {
        if (custom) say_error("can't read %s", path);
        else say_error("the web page's files are missing from %s/web; reinstall purr", root);
    } else if (!strstr(shell, "{{{ SCRIPT }}}")) {
        say_error("%s has no {{{ SCRIPT }}}; add it at the end of <body>, where the game's script goes",
                path);
        free(shell);
        shell = NULL;
    }
    free(path);
    return shell;
}

// The game's icon.png, as the page's icon and in the shell's loader
// (#purr-loading-logo): a <script> to put before the game's, "" for a game
// with none, NULL, said, for an icon that isn't a PNG.
static char *page_logo(const char *folder)
{
    char *path = path_join(folder, "icon.png");
    size_t size = 0;
    const bool has = sys_exists(path);
    char *png = has ? sys_read_file(path, &size) : NULL;
    char *out = NULL;
    if (!has) {
        out = format("%s", "", NULL);
    } else if (!png) {
        say_error("can't read %s", path);
    } else if (size < 8 || memcmp(png, "\x89PNG\r\n\x1a\n", 8) != 0) {
        say_error("%s isn't a PNG image", path);
    } else {
        char *encoded = base64((const unsigned char *)png, size);
        out = format("<script>\n{\n"
                     "    const src = 'data:image/png;base64,%s';\n"
                     "    const logo = document.getElementById('purr-loading-logo');\n"
                     "    if (logo) { logo.src = src; logo.hidden = false; }\n"
                     "    const icon = document.createElement('link');\n"
                     "    icon.rel = 'icon';\n"
                     "    icon.href = src;\n"
                     "    document.head.appendChild(icon);\n"
                     "}\n</script>\n",
                     encoded, NULL);
        free(encoded);
    }
    free(png);
    free(path);
    return out;
}

// A file of the page's beside it: the page's path with `extension` for its
// .html, or after it for a page named otherwise.
static char *page_sibling(const char *page, const char *extension)
{
    char *stem = format("%s", page, NULL);
    const size_t n = strlen(stem);
    if (n > 5 && strcmp(stem + n - 5, ".html") == 0) stem[n - 5] = '\0';
    char *file = format("%s.%s", stem, extension);
    free(stem);
    return file;
}

// Writes one of the page's files beside it, and gives the address the page
// downloads it at, which has the file's hash in its query, so a browser
// keeps it in its cache until another build changes it.
static bool page_file(const char *page, const char *extension, const char *data, const size_t size, char *url,
                      const size_t url_size)
{
    char *file = page_sibling(page, extension);
    const bool ok = sys_write_file(file, data, size);
    if (!ok) say_cant_write(file);
    uint8_t hash[32];
    purr_sha256_of(data, size, hash);
    // The name as an address: anything but letters, digits and -._~ escaped
    size_t at = 0;
    for (const char *c = path_base(file); *c && at + 4 < url_size; c++) {
        const unsigned char u = (unsigned char)*c;
        if (isalnum(u) || strchr("-._~", u)) url[at++] = (char)u;
        else at += (size_t)snprintf(url + at, url_size - at, "%%%02X", u);
    }
    url[at] = '\0';
    snprintf(url + at, url_size - at, "?v=%02x%02x%02x%02x%02x%02x%02x%02x", hash[0], hash[1], hash[2], hash[3],
             hash[4], hash[5], hash[6], hash[7]);
    free(file);
    return ok;
}

// The pack's pieces compressed on every processor (purr_pack_compress)
static void pack_each(const uint32_t count, void (*work)(void *context, uint32_t i), void *context)
{
    build_threads_each(count, 0u, work, context);
}

// Whether a build's pack ships compressed (purr/pack.h, A pack compressed): a release's or a distribution's,
// which is built to be handed on. A debug build's, a watched run's and a run's that ends by itself stay as purrc
// wrote them, copied with no pass over their bytes.
static bool pack_ships_compressed(const build_options *opts)
{
    return opts->release && !opts->watch && !opts->run_pack && !opts->unity;
}

// The page. Split (purr build --web): the program and its pack beside it, as
// <page>.wasm and <page>.pack, which it downloads, showing how much has come,
// and a browser caches between visits. Single (--single-file): both inside
// it as base64, gzipped in a release, so it opens straight from disk. With
// `compressed_pack`, a split page's pack is compressed (a single page's is
// gzipped with the rest of it, which makes fewer bytes of the pack as it is).
static bool make_page(const char *root, const char *folder, const char *program, const char *page, const char *pack,
                      const char *const *args, const bool release, const bool single_file, const bool compressed_pack)
{
    char *script_path = path_join(root, release ? "web/purr.release.js" : "web/purr.js");
    char *shell = page_shell(root, folder);
    char *logo = shell ? page_logo(folder) : NULL;
    char *script = sys_read_file(script_path, NULL);
    free(script_path);
    size_t wasm_len = 0;
    char *wasm = sys_read_file(program, &wasm_len);
    size_t pack_len = 0;
    char *packed = pack ? sys_read_file(pack, &pack_len) : NULL; // The game's assets
    if (packed && compressed_pack && !single_file) { // The file the page downloads (purr/pack.h, A pack compressed)
        size_t compressed_len = 0;
        char *compressed = (char *)purr_pack_compress((const uint8_t *)packed, pack_len, pack_each, &compressed_len);
        free(packed);
        packed = compressed;
        pack_len = compressed_len;
    }
    const char *slot = shell ? strstr(shell, "{{{ SCRIPT }}}") : NULL;
    bool ok = false;
    FILE *f = NULL;
    if (!shell || !logo) goto done;
    if (!script || !wasm) {
        say_error("the web page's files are missing from %s/web; reinstall purr", root);
        goto done;
    }
    strip_reloading(script);
    char program_url[600] = "", pack_url[600] = "";
    if (!single_file) {
        if (!page_file(page, "wasm", wasm, wasm_len, program_url, sizeof program_url)) goto done;
        if (packed && !page_file(page, "pack", packed, pack_len, pack_url, sizeof pack_url)) goto done;
        if (!packed) { // An older build's, which no page names now
            char *old = page_sibling(page, "pack");
            if (sys_exists(old)) sys_remove(old);
            free(old);
        }
    }
    f = fopen(page, "wb");
    if (!f) {
        say_cant_write(page);
        goto done;
    }
    fwrite(shell, 1, (size_t)(slot - shell), f);
    fputs(logo, f);
    if (single_file) {
        char *encoded = page_payload(wasm, wasm_len, release);
        fprintf(f, "<script>\nconst PURR_PROGRAM = \"%s\";\n", encoded);
        free(encoded);
        if (packed) {
            char *pack_encoded = page_payload(packed, pack_len, release);
            fprintf(f, "const PURR_PACK = \"%s\";\n", pack_encoded);
            free(pack_encoded);
        }
    } else {
        fprintf(f, "<script>\nconst PURR_FILES = {\n    program: { url: \"%s\", size: %zu },\n", program_url, wasm_len);
        if (packed) fprintf(f, "    pack: { url: \"%s\", size: %zu },\n", pack_url, pack_len);
        fputs("};\n", f);
    }
    if (args && args[0]) {
        char arguments[512];
        page_arguments(arguments, sizeof arguments, args);
        fputs(arguments, f);
    }
    fprintf(f, "%s</script>", script);
    fputs(slot + strlen("{{{ SCRIPT }}}"), f);
    ok = fclose(f) == 0;
    f = NULL;
done:
    if (f) fclose(f);
    free(shell);
    free(logo);
    free(script);
    free(wasm);
    free(packed);
    return ok;
}

// ---------------------------------------------------------------------------

// Finds the game's packages and generates its C. With `layout`, the generated
// code describes the data layout too, for hot reloading.
// The files and folders the game's assets name, as the last generate left
// them in its info: freed before the next.
static void free_asset_paths(game_info *info)
{
    for (int i = 0; i < info->asset_count; i++) free(info->asset_paths[i]);
    free(info->asset_paths);
    info->asset_paths = NULL;
    info->asset_count = 0;
    for (int i = 0; i < info->read_count; i++) free(info->read_files[i]);
    free(info->read_files);
    info->read_files = NULL;
    info->read_count = 0;
}

// Where the game's pack of assets lands with its generated C: game.pack in
// `gen`, or nothing for a game with no assets (purr/pack.h).
static char *pack_of(const char *gen)
{
    return path_join(gen, "game.pack");
}

static bool folder_has_c_code(const char *folder)
{
    file_list sources = own_files_of(folder, source_extensions);
    file_list libraries = own_files_of(folder, library_extensions);
    const bool found = sources.count || libraries.count;
    free_files(&sources);
    free_files(&libraries);
    return found;
}

// Only after find_packages: a dependency can bring its own native code.
static bool closed_game(const build *b)
{
    if (folder_has_c_code(b->folder)) return false;
    for (int i = 0; i < b->packages.count; i++) {
        if (folder_has_c_code(b->packages.items[i].folder)) return false;
    }
    return true;
}

// C and libraries can read pack entries by name without a Purr reference.
// Only a closed Purr game gives the compiler every root of its asset graph.
static bool strip_game_assets(const build *b, const bool layout)
{
    if (!b->opts->release || b->opts->watch || b->library || layout || b->replay_library) return false;
    return b->opts->strip_assets || closed_game(b);
}

static bool strip_server_assets(const build *b)
{
    return b->opts->server && (b->opts->server_strip_assets || closed_game(b));
}

// Whether a build writes how debuggers show the game's values (place_debug_views): a native one with debug info.
static bool debug_views(const build_options *opts)
{
    return !opts->web && !opts->android && !opts->distribution;
}

// ---------------------------------------------------------------------------
// A generate kept from one build to the next. Compiling a big game's Purr code
// and assets takes seconds though nothing changed, so a generate leaves
// <gen>/generation: what it was made of, and what purr needs of it besides the
// files. The next generate there is that one when everything is as it was:
// - its key: purr itself, the build's options, and the stamps of the game's
//   and its packages' files, the same ones a watching run looks at to build
//   again (game_stamp);
// - the files its assets name (asset_stamp), which that generate listed;
// - what purrc wrote.
// Stamps are of a file's size and last-write time, as a watching run's are.
// Not kept: a generate that said a warning (which is then said by every
// build, as before), and one with an asset from a URL (asked about at each
// build). A build that asks what a generate does (a report, asset sizes, the
// compiler's phases) generates, and leaves its record; Unity's and the
// editor's builds, whose generate gives more than its files, neither take
// nor leave one.

#define GENERATION_FILE "generation"
#define GENERATION_FORMAT "purr generation 3"

static uint64_t game_stamp(const build *b);
static uint64_t stamp_assets(char *const *paths, int count);
static void stamp_asset_file(void *user, const char *path, unsigned long long size);

// Whether a generate of this build leaves a record: one whose files are all it gives.
static bool records_generation(const build *b)
{
    const build_options *o = b->opts;
    return !o->unity && !o->unity_assets && !o->declarations;
}

// ...and whether this build takes the generate there: not one that asks what a generate does (its report, its
// assets' sizes, the compiler's phases)
static bool keeps_generation(const build *b)
{
    return records_generation(b) && !b->opts->asset_sizes && !build_report_current() && !sys_env("PURRC_TIMES") && !sys_env("PURRC_MEMORY");
}

static void key_text(purr_sha256 *h, const char *text)
{
    purr_sha256_add(h, text ? text : "", strlen(text ? text : "") + 1u);
}

static void key_number(purr_sha256 *h, const uint64_t n)
{
    purr_sha256_add(h, &n, sizeof n);
}

// What a generate is made of, but its assets' files: 64 hex digits. Empty when purr can't stamp itself.
static uint64_t tweaks_stamp(const build *b);

static void generation_key(const build *b, const char *gen, const bool layout, char out[65])
{
    out[0] = '\0';
    char *purr = sys_exe_path();
    const uint64_t self = sys_file_stamp(purr);
    free(purr);
    if (!self) return;
    const build_options *o = b->opts;
    purr_sha256 h;
    purr_sha256_init(&h);
    key_text(&h, GENERATION_FORMAT);
    key_text(&h, PURR_VERSION);
    key_number(&h, self); // Another purr is another compiler
    key_text(&h, b->root);
    key_number(&h, b->headers); // Build code's program is made with the installation's files
    key_text(&h, b->folder);
    key_text(&h, gen);
    const uint8_t flags[] = {layout, b->library, b->replay_library, (uint8_t)b->abi, o->release, o->distribution, o->web, o->single_file,
                             o->android, o->server, o->server_strip_assets, o->strip_assets, o->watch,
                             splits_plumbing(b), debug_views(o), strip_server_assets(b), strip_game_assets(b, layout),
                             o->dev};
    purr_sha256_add(&h, flags, sizeof flags);
    key_text(&h, o->optimization);
    key_text(&h, o->scene);
    key_number(&h, (uint64_t)o->define_count);
    for (int i = 0; i < o->define_count; i++) key_text(&h, o->defines[i]);
    key_number(&h, (uint64_t)b->packages.count);
    for (int i = 0; i < b->packages.count; i++) {
        key_text(&h, b->packages.items[i].name);
        key_text(&h, b->packages.items[i].folder); // One from git is in a folder named for its commit
    }
    key_number(&h, game_stamp(b));
    key_number(&h, tweaks_stamp(b)); // A new .tweaks file is no file the last generation watched
    uint8_t digest[32];
    purr_sha256_end(&h, digest);
    for (int i = 0; i < 32; i++) snprintf(out + i * 2, 3, "%02x", digest[i]);
}

// The stamps of what purrc writes in `gen` for purr: the header, the manifest and the parts it lists, the pack and
// the debugger's views. A file that isn't there stamps as none.
static uint64_t generated_stamp(const char *gen)
{
    static const char *const always[] = {"game.h", "game_parts.txt", "game.pack", "game.natvis", "game_lldb.py", "game.names"};
    uint64_t h = 0xCBF29CE484222325ull;
    for (size_t i = 0; i < sizeof always / sizeof always[0]; i++) {
        char *path = path_join(gen, always[i]);
        h = hash_file(h, path);
        free(path);
    }
    char *manifest_path = path_join(gen, "game_parts.txt");
    char *manifest = sys_read_file(manifest_path, NULL);
    free(manifest_path);
    for (char *line = manifest; line && *line;) {
        char *end = strchr(line, '\n');
        if (end) *end = '\0';
        if (strlen(line) > 4 && !strchr(line + 4, '/') && !strchr(line + 4, '\\')) {
            char *path = path_join(gen, line + 4);
            h = hash_file(h, path);
            free(path);
        }
        line = end ? end + 1 : line + strlen(line);
    }
    free(manifest);
    return h;
}

static void newest_file(void *user, const char *path, const unsigned long long size)
{
    (void)size;
    uint64_t *newest = user;
    const uint64_t written = sys_file_written(path);
    if (written > *newest) *newest = written;
}

// When the newest of the files the game's assets name was last written, in sys_time's units.
static uint64_t assets_newest(const build *b)
{
    uint64_t newest = 0;
    for (int i = 0; i < b->info.asset_count; i++) {
        const char *path = b->info.asset_paths[i];
        if (path[0] && path[strlen(path) - 1] == '/') folder_find_files(path, newest_file, &newest);
        else newest_file(&newest, path, 0);
    }
    return newest;
}

// A generate's record, as read: what it says its generate was made of, and what purr needs of it.
typedef struct generation {
    char *text;          // The file, which the other texts are in
    const char *key;     // generation_key's, then
    const char *assets;  // stamp_assets of its paths, as 16 hex digits
    const char *written; // generated_stamp, likewise
    const char *externs;
    game_info info;
} generation;

static void generation_free(generation *g)
{
    free(g->text);
    free_asset_paths(&g->info);
    *g = (generation){0};
}

// Leaves the record of the generate just made in `gen`. `assets` is stamp_assets of its paths, taken after it ran.
static void generation_keep(const build *b, const char *gen, const char *key, const uint64_t assets)
{
    char *path = path_join(gen, GENERATION_FILE);
    char *fresh = format("%s.new", path, NULL);
    FILE *f = fopen(fresh, "wb");
    bool ok = f != NULL;
    if (f) {
        const game_info *info = &b->info;
        const char *externs = b->externs ? b->externs : "";
        fprintf(f, "%s\n%s\n%016llx\n%016llx\n%d\n%u\n", GENERATION_FORMAT, key,
                (unsigned long long)assets,
                (unsigned long long)generated_stamp(gen), info->assets_affect_match, (unsigned)info->max_players);
        const char *const texts[] = {info->simulation, externs};
        for (size_t i = 0; i < sizeof texts / sizeof texts[0]; i++) fprintf(f, "%zu\n%s\n", strlen(texts[i]), texts[i]);
        fprintf(f, "%d\n", info->asset_count);
        for (int i = 0; i < info->asset_count; i++) fprintf(f, "%zu\n%s\n", strlen(info->asset_paths[i]), info->asset_paths[i]);
        ok = !ferror(f);
        if (fclose(f) != 0) ok = false;
    }
    if (!ok || !sys_replace(fresh, path)) sys_remove(fresh); // Without one, the next build generates
    free(fresh);
    free(path);
}

// The record's next line, ended in place: NULL at the text's end, or for a line cut short.
static char *record_line(char **at)
{
    char *line = *at;
    char *end = strchr(line, '\n');
    if (!end) return NULL;
    *end = '\0';
    *at = end + 1;
    return line;
}

// The record's next text: a line of its length, then its bytes and a line end. NULL when it isn't there whole.
static char *record_text(char **at, const char *limit)
{
    const char *line = record_line(at);
    if (!line) return NULL;
    char *end = NULL;
    const unsigned long long n = strtoull(line, &end, 10);
    if (end == line || *end || n >= (unsigned long long)(limit - *at) || (*at)[n] != '\n') return NULL;
    char *text = *at;
    text[n] = '\0';
    *at += n + 1;
    return text;
}

// Reads the record in `gen`. False, with nothing to free, when there's none or it isn't whole.
static bool generation_read(const char *gen, generation *g)
{
    *g = (generation){0};
    char *path = path_join(gen, GENERATION_FILE);
    size_t len = 0;
    g->text = sys_read_file(path, &len);
    free(path);
    if (!g->text) return false;
    char *at = g->text;
    const char *limit = g->text + len;
    game_info *info = &g->info;
    bool ok = false;
    do {
        const char *line = record_line(&at);
        if (!line || strcmp(line, GENERATION_FORMAT) != 0) break;
        g->key = record_line(&at);
        g->assets = g->key ? record_line(&at) : NULL;
        g->written = g->assets ? record_line(&at) : NULL;
        const char *flags = g->written ? record_line(&at) : NULL;
        if (!flags || strlen(flags) != 1) break;
        info->assets_affect_match = flags[0] == '1';
        line = record_line(&at);
        if (!line) break;
        info->max_players = (uint32_t)strtoul(line, NULL, 10);
        const char *simulation = record_text(&at, limit);
        g->externs = simulation ? record_text(&at, limit) : NULL;
        if (!g->externs || strlen(simulation) >= sizeof info->simulation) break;
        snprintf(info->simulation, sizeof info->simulation, "%s", simulation);
        line = record_line(&at);
        char *end = NULL;
        const long count = line ? strtol(line, &end, 10) : -1;
        if (count < 0 || end == line || *end || (unsigned long long)count > (unsigned long long)(limit - at)) break;
        info->asset_paths = calloc((size_t)count + 1u, sizeof *info->asset_paths);
        if (!info->asset_paths) abort();
        ok = true;
        for (long i = 0; i < count && ok; i++) {
            const char *asset = record_text(&at, limit);
            ok = asset != NULL;
            if (ok) info->asset_paths[info->asset_count++] = copy_text(asset);
        }
    } while (false);
    if (!ok) generation_free(g);
    return ok;
}

// Whether the generate `last` records in `gen` is the one `key` asks for, its assets' files and what purrc wrote as
// they were: then `b` has what that generate gave it (its settings, its externs' names, the paths its assets name),
// and `last` is empty.
static bool generation_kept(build *b, const char *gen, const char *key, generation *last, const uint64_t assets)
{
    if (!last->text || strcmp(last->key, key) != 0) return false;
    char stamp[32];
    snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)assets);
    if (strcmp(stamp, last->assets) != 0) return false;
    snprintf(stamp, sizeof stamp, "%016llx", (unsigned long long)generated_stamp(gen));
    if (strcmp(stamp, last->written) != 0) return false;
    // The .purr files it compiled, as a generate lists them
    file_list paths = {0};
    int count = 0;
    compile_input *inputs = game_inputs(b->folder, &b->packages, &paths, &count, false, b->unity_sources_index);
    if (!inputs) return false; // Its error is said: the generate that follows says it again, and fails
    free(inputs);
    arena_reset(); // What an earlier build compiled, when a run rebuilds the game
    free(b->externs);
    b->externs = *last->externs ? copy_text(last->externs) : NULL;
    free_asset_paths(&b->info);
    b->info = last->info;
    last->info = (game_info){0};
    free_files(&b->sources);
    b->sources = paths;
    free(b->views);
    b->views = debug_views(b->opts) ? format("%s", gen, NULL) : NULL;
    generation_free(last);
    return true;
}

// Whether the files the game's assets name stayed as they were while the generate that just ended ran: purrc read
// each at some point of it, and a record of a generate that read one before it changed would say the pack has what
// it hasn't. `last` is the record before that generate, whose paths' stamp then was `before`: with the same paths
// now, their stamp tells. Otherwise (a first generate, another asset declared) none may have been written since
// the generate started, at `started`.
// *now gets the paths' stamp as it is after the generate, for its record.
static bool assets_stayed(const build *b, const generation *last, const uint64_t before, const uint64_t started, uint64_t *now)
{
    bool same = last->text && last->info.asset_count == b->info.asset_count;
    for (int i = 0; same && i < b->info.asset_count; i++) same = strcmp(last->info.asset_paths[i], b->info.asset_paths[i]) == 0;
    *now = stamp_assets(b->info.asset_paths, b->info.asset_count);
    if (same) return before == *now;
    return assets_newest(b) < started;
}

// ---------------------------------------------------------------------------
// A Unity project's match starts in `scene Main`, as any game's does, and what purr writes of the project's scenes
// loads Unity's first one as Main starts (unity_assets.c: Begin). A game written in Unity as simulated classes on
// objects has no reason to know of it, so where no file of the game's declares a scene Main, purr declares it: a
// source of its own, UNITY_MAIN_PATH, an empty scene. A game that declares its own (to spawn what it starts with in
// 'event(EarlySpawned) Setup(with Main)') has its own, and this adds nothing.

#define UNITY_MAIN_PATH "Library/Purr/Main.purr"
#define UNITY_MAIN_FILE "Main.purr" // ...which is this beside the build, as Unity.purr is

static bool write_if_changed(const char *path, const char *text, size_t size);
static bool write_unity_wanted(const char *dir, const char *list);

static const char unity_main_text[] =
    "// Written by purr unity. The default start scene: it loads the first scene in Build Settings, or the open scenes\n"
    "// in the editor's Play. To use your own, declare `public struct Main : IScene { }` in C#. Purr then deletes\n"
    "// this file.\n"
    "scene Main { }\n";

// Whether Purr source `text` declares a scene named Main: the words `scene Main` outside comments and text.
static bool declares_main(const char *text)
{
    for (const char *at = text; *at;) {
        if (at[0] == '/' && at[1] == '/') {
            at += strcspn(at, "\n");
        } else if (at[0] == '/' && at[1] == '*') {
            const char *end = strstr(at + 2, "*/");
            at = end ? end + 2 : at + strlen(at);
        } else if (*at == '"') {
            for (at++; *at && *at != '"' && *at != '\n'; at++) {
                if (*at == '\\' && at[1]) at++;
            }
            if (*at == '"') at++;
        } else if ((*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') || *at == '_') {
            const char *word = at;
            while ((*at >= 'a' && *at <= 'z') || (*at >= 'A' && *at <= 'Z') || (*at >= '0' && *at <= '9') || *at == '_') at++;
            if (at - word != 5 || memcmp(word, "scene", 5) != 0) continue;
            const char *name = at + strspn(at, " \t\r\n");
            const size_t n = strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_");
            if (name != at && n == 4 && memcmp(name, "Main", 4) == 0) return true;
        } else {
            at++;
        }
    }
    return false;
}

// Whether one of the game's own `count` sources (not a package's) declares scene Main.
static bool game_declares_main(const compile_input *inputs, const int count)
{
    for (int i = 0; i < count; i++) {
        if (inputs[i].package) continue;
        char *read = inputs[i].text ? NULL : sys_read_file(inputs[i].path, NULL);
        const char *text = inputs[i].text ? inputs[i].text : read;
        const bool declared = text && declares_main(text);
        free(read);
        if (declared) return true;
    }
    return false;
}

// Adds the scene the match starts in to a Unity project's `inputs`, which have room for one more, where the game
// declares none and no other start was asked for (--scene: an entry point nobody asked for would be a second).
// True where it did.
static bool unity_add_main(compile_input *inputs, int *count, const build_options *opts)
{
    if (opts->scene || game_declares_main(inputs, *count)) return false;
    inputs[(*count)++] = (compile_input){.path = UNITY_MAIN_PATH, .text = unity_main_text};
    return true;
}

// A shared Play build is of the sources `purr edits` laid beside it, and none of the project's own that isn't there: one
// of this machine's that the match hasn't would make another simulation of it. Only names the project already compiles
// are looked for. Keep the original source path (diagnostics, package ownership and order), and never put a coworker's
// edit in Assets or the analyzer's output.
static bool play_inputs(const build *b, compile_input *inputs, int *count, file_list *owned)
{
    char *prefix = path_join(b->folder, "");
    bool ok = true;
    int kept = 0;
    for (int i = 0; i < *count && ok; i++) {
        inputs[kept++] = inputs[i];
        const char *name = inputs[i].path;
        if (inputs[i].package || !has_extension(name, ".purr")) continue;
        char *path = NULL;
        if (!inputs[i].text && strncmp(name, prefix, strlen(prefix)) == 0)
            path = format("%s/inputs/Assets/%s", b->opts->output, name + strlen(prefix));
        else if (strncmp(name, UNITY_CSHARP_FOLDER, strlen(UNITY_CSHARP_FOLDER)) == 0)
            path = format("%s/inputs/%s", b->opts->output, name);
        if (!path) continue;
        if (sys_exists(path)) {
            char *text = sys_read_file(path, NULL);
            if (text) {
                owned->items = realloc(owned->items, (size_t)(owned->count + 1) * sizeof *owned->items);
                if (!owned->items) abort();
                owned->items[owned->count++] = text;
                inputs[kept - 1].text = text;
            } else {
                say_error("can't read the editor's temporary copy of %s", name);
                ok = false;
            }
        } else {
            kept--;
        }
        free(path);
    }
    *count = kept;
    free(prefix);
    return ok;
}

// Only on Unity's fallback path. The current generated package can be from source control
// or a previous recovery, so the last successful build's outline is not authoritative here.
static bool unity_had_helpers(const char *assets)
{
    char *absolute = path_absolute(assets);
    char *project = path_dir(absolute);
    char *path = path_join(project, "Packages/dev.purrnet.cheetah.generated/PurrGameData.cs");
    char *data = sys_read_file(path, NULL);
    const bool had = data && strstr(data, "throw global::PurrNet.Cheetah.PlainCSharp.Simulated(");
    free(data);
    free(path);
    free(project);
    free(absolute);
    return had;
}

// These files give diagnostics a source to point at. Leave unchanged ones alone on a
// rebuild, including after a code-only edit. Remove obsolete names before writing
// new ones so case-only renames work on case-insensitive file systems.
typedef struct prefab_text {
    char *path;
    const char *text;
} prefab_text;

typedef struct prefab_texts {
    prefab_text *items;
    int count;
} prefab_texts;

static int prefab_text_order(const void *x, const void *y)
{
    return strcmp(((const prefab_text *)x)->path, ((const prefab_text *)y)->path);
}

static void remove_stale_prefab(void *user, const char *path)
{
    const prefab_texts *files = user;
    const prefab_text key = {.path = (char *)path};
    if (!bsearch(&key, files->items, (size_t)files->count, sizeof *files->items, prefab_text_order)) sys_remove(path);
}

static void write_prefab_texts(const char *dir, prefab_texts files)
{
    if (!files.count) {
        sys_remove_tree(dir);
        return;
    }
    qsort(files.items, (size_t)files.count, sizeof *files.items, prefab_text_order);
    folder_find(dir, ".tprefab", remove_stale_prefab, &files);
    char *last_dir = NULL;
    for (int i = 0; i < files.count; i++) {
        const prefab_text file = files.items[i];
        say_progress("reading Unity prefabs", NULL, i, files.count, NULL);
        char *parent = path_dir(file.path);
        if (!last_dir || strcmp(last_dir, parent) != 0) {
            sys_mkdirs(parent);
            free(last_dir);
            last_dir = parent;
        } else free(parent);
        write_if_changed(file.path, file.text, strlen(file.text));
        free(file.path);
    }
    free(last_dir);
}

// A build's steps, timed only for explicit profiling (PURRC_TIMES). 0: not timed.
static double generation_clock(void)
{
    const char *times = sys_env("PURRC_TIMES");
    return times && times[0] && times[0] != '0' ? build_report_clock_ms() : 0;
}

static void generation_time(const char *label, const double start)
{
    if (start) say_plain("purr time: %-24s %9.1f ms", label, build_report_clock_ms() - start);
}

// The game's own collision meshes and terrain, all its scenes' together, where they're past what a match can have, or
// past what a browser's tab or a phone can be trusted to have the memory for
#define COLLISION_MOST 1024.0
#define COLLISION_MOST_SMALL 512.0
static void collision_room_said(const build *b)
{
    const double mib = b->info.collision_bytes / 1048576.0;
    if (mib > COLLISION_MOST)
        say_warning("the game's collision meshes and terrain need about %.0f MiB, over the 1024 MiB limit, so some "
                    "may have no shape. Use simpler collision meshes or terrain of fewer heights", mib);
    else if (mib > COLLISION_MOST_SMALL && (b->opts->web || b->opts->android || b->opts->ios))
        say_warning("the game's collision meshes and terrain need about %.0f MiB, and a %s may not have the memory "
                    "for them. Use simpler collision meshes or terrain of fewer heights", mib,
                    b->opts->web ? "browser" : "phone");
}

static const char *path_under(const char *path, const char *base);

// What an editor's build is made of goes beside it as the compile reads it (built_of.h): what the project's own developer
// writes, by its name in Unity's project or the game's folder
static const build *reading_build;

static void game_read(const char *path, const char *text, const size_t len)
{
    const build *b = reading_build;
    const char *under = path_under(path, b->folder);
    if (!b->opts->unity_assets) {
        if (under) built_of_read(b->of, under, text, len);
    } else if (has_extension(path, ".purr")) {
        char *name = under ? path_join("Assets", under) : NULL;
        if (name || path_under(path, UNITY_CSHARP_FOLDER)) built_of_read(b->of, name ? name : path, text, len);
        free(name);
    }
}

static built_of *built_of_begin(const build *b, const char *dir)
{
    const build_options *o = b->opts;
    if (!o->dev || o->release || o->distribution || for_another_system(o)) return NULL;
    char *folder = path_absolute(o->unity_assets ? o->unity_assets : b->folder), *project = o->unity_assets ? path_dir(folder) : NULL;
    built_of *of = built_of_start(dir, project ? project : folder, project != NULL);
    free(project);
    free(folder);
    return of;
}

// What the game's packages say of their components in Unity (each one's unity.json). To free.
static unity_package *packages_for_unity(const build *b)
{
    unity_package *packages = calloc((size_t)b->packages.count + 1, sizeof *packages);
    if (!packages) abort();
    for (int i = 0; i < b->packages.count; i++) packages[i] = (unity_package){b->packages.items[i].folder, b->packages.items[i].name};
    return packages;
}

// The declarations of the game in `folder` alone, built into `dir` by another purr, which says nothing: `what` is
// --declarations or --components, `as` --release or --distribution, NULL for neither.
static void build_declarations(const build_options *opts, const char *folder, const char *dir, const char *what, const char *as)
{
    char *bin = sys_exe_dir();
    char *purr = path_join(bin, "purr" EXE_SUFFIX); // Itself: the compiler is clang where purr hasn't it built in
    free(bin);
    const int fixed = 13;
    const char **argv = calloc((size_t)(fixed + 2 * opts->define_count + 1), sizeof *argv);
    if (!argv) abort();
    int n = 0;
    argv[n++] = purr;
    argv[n++] = "unity";
    argv[n++] = folder;
    argv[n++] = "-o";
    argv[n++] = dir;
    argv[n++] = what;
    argv[n++] = "--assets";
    argv[n++] = opts->unity_assets;
    if (opts->project_packages) {
        argv[n++] = "--project-packages";
        argv[n++] = opts->project_packages;
    }
    if (as) argv[n++] = as;
    if (opts->dev) argv[n++] = "--dev"; // The same game, whose bake it takes (keep_unity_reads)
    if (opts->optimization) argv[n++] = opts->optimization;
    for (int i = 0; i < opts->define_count; i++) {
        if (strcmp(opts->defines[i], "DEBUG") == 0) continue; // Every build's but --release's, said again there
        argv[n++] = "--define";
        argv[n++] = opts->defines[i];
    }
    argv[n] = NULL;
    sys_run(argv, NULL, true);
    free(argv);
    free(purr);
}

// A prefab or a scene holds the game's .purr components as scripts of dev.purrnet.cheetah.generated, by their GUIDs, and
// the bake knows those scripts and their fields by UNITY_COMPONENTS_FILE. It's this build that writes that, after it has
// read them: in a new clone, or one that another commit's .purr files came to, the bake would take each such script for
// one of Unity's own, and the object would be in the match without the component. So the project's components.json is
// read by only where it says it's of the components as they are now, by the .purr files' own words.
// Where it isn't, and a prefab or a scene does hold one, the game's declarations are built first, for theirs alone
// (purr unity --components), into `work`, which stays for the builds after: a player's build never writes the project's.
static void find_components(const build_options *o, const char *folder, const game_packages *packages, const file_list *index,
                            const char *work, components_found *out)
{
    free(out->file);
    *out = (components_found){0};
    if (!o->unity_assets) return;
    file_list paths, csharp = {0};
    int purr = 0;
    compile_input *inputs = game_inputs(folder, packages, &paths, &purr, true, index);
    char *assets = path_absolute(o->unity_assets);
    char *project = path_dir(assets);
    char *lowered = path_join(project, UNITY_CSHARP_FOLDER);
    folder_find(lowered, ".purr", add_file, &csharp);
    inputs = realloc(inputs, sizeof *inputs * (size_t)(purr + csharp.count + 1));
    if (!inputs) abort();
    for (int i = 0; i < csharp.count; i++) inputs[purr + i] = (compile_input){.path = csharp.items[i]};
    const codegen_options opts = {.defines = o->defines, .define_count = o->define_count, .dev = o->dev};
    declared_components now;
    declared_read(inputs, purr + csharp.count, purr, &opts, false, &now);
    snprintf(out->of, sizeof out->of, "%s", now.of);
    char *packaged = path_join(project, UNITY_COMPONENTS_FILE), *found = path_join(work, "components.json");
    unity_components there = unity_code_read_components(packaged);
    bool held = true;
    if (o->components) {
        out->file = copy_text(""); // They are what this build is for
    } else if (strcmp(there.of, out->of) != 0) {
        unity_components kept = unity_code_read_components(found);
        bool have = strcmp(kept.of, out->of) == 0;
        if (!have && !o->declarations) { // (Those of a build that failed: it has looked already)
            // Any of the game's, or of what the project has of it, where a prefab may hold one that's gone
            declared_read(inputs, purr + csharp.count, purr, &opts, true, &now);
            const int count = now.count + there.count + 1;
            char (*scripts)[33] = calloc((size_t)count, sizeof *scripts);
            if (!scripts) abort();
            for (int i = 0; i < now.count; i++) unity_code_guid(now.names[i], scripts[i]);
            if (there.count) memcpy(scripts[now.count], there.guids, sizeof *scripts * (size_t)there.count);
            unity_code_guid("Owner", scripts[count - 1]); // Purr's own
            held = unity_assets_hold(o->unity_assets, (const char (*)[33])scripts, count);
            if (held) {
                build_step("reading the game's components");
                bool debug = false;
                for (int i = 0; i < o->define_count; i++) debug = debug || strcmp(o->defines[i], "DEBUG") == 0 || strncmp(o->defines[i], "DEBUG=", 6) == 0;
                build_declarations(o, folder, work, "--components", debug ? NULL : "--release");
                free(kept.guids);
                kept = unity_code_read_components(found);
                have = strcmp(kept.of, out->of) == 0;
                out->unknown = !have;
            }
            free(scripts);
        }
        if (have) {
            out->file = found;
            found = NULL;
        }
        free(kept.guids);
    }
    if (held) out->read = hash_content(out->file ? out->file : packaged);
    arena_reset();
    free(there.guids);
    free(found);
    free(packaged);
    free(lowered);
    free(project);
    free(assets);
    free(inputs);
    free_files(&csharp);
    free_files(&paths);
}

// Whether the project's components.json, as the build that's ending left it, is the one its prefabs and scenes were read
// by, so that the next build would read them the same. It is, unless another purr of the same version wrote the one before.
static bool components_stand(const build *b)
{
    if (!b->components.read || b->opts->release) return true; // (A player's build doesn't write the project's)
    char *assets = path_absolute(b->opts->unity_assets);
    char *project = path_dir(assets);
    char *packaged = path_join(project, UNITY_COMPONENTS_FILE);
    const bool same = hash_content(packaged) == b->components.read;
    free(packaged);
    free(project);
    free(assets);
    return same;
}

static bool generate_sources(build *b, const char *gen, const char *key, const bool layout)
{
    file_list paths;
    int count = 0;
    compile_input *inputs = game_inputs(b->folder, &b->packages, &paths, &count, b->source != NULL, b->unity_sources_index);
    if (!inputs) return false;
    if (b->source) inputs = source_inputs(b->source, inputs, &count);
    // A Unity project's prefabs and scenes, as the prefabs purr makes of them, after the game's own files
    unity_sources unity = {0};
    const bool profile = generation_clock() != 0;
    if (b->opts->unity_assets) {
        const double read_start = profile ? build_report_clock_ms() : 0;
        // ...as the game's packages say their components are baked there, with their Purr for a Unity project (each
        // package's unity.json)
        unity_package *packages = packages_for_unity(b);
        // The Inspector's listeners' files: the editor's build writes them, a batch run holds the project to them, a
        // player's build holds the compiled C# to them too (unity_assets.h); the declarations' build leaves them
        const build_options *o = b->opts;
        const bool player = o->release || o->web || o->android || o->ios;
        unity_assets_set_listeners(!o->batch && !o->declarations && !b->play_cache, o->batch, o->batch || player);
        unity_assets_set_dev(o->dev);
        unity_assets_set_meshes(player); // A player's build has every mesh exported (unity_meshes.inc)
        unity_assets_set_components(b->components.file);
        const bool read = unity_assets_read(b->opts->unity_assets, packages, b->packages.count, &unity);
        free(packages);
        generation_time("unity_assets_read", read_start);
        if (!read) {
            // A scene reference can need a model that the editor hasn't exported yet. The declarations
            // bake reads the same scene and fails too, so publish the requests even without a schema.
            if (o->unity && o->output && !player && unity.meshes && *unity.meshes)
                write_unity_wanted(o->output, unity.meshes);
            unity_sources_free(&unity);
            free(inputs);
            free_files(&paths);
            return false;
        }
        inputs = realloc(inputs, sizeof(compile_input) * (size_t)(count + unity.count + 2));
        if (!inputs) abort();
        for (int i = 0; i < unity.count; i++) inputs[count++] = (compile_input){.path = unity.items[i].path, .package = unity.items[i].package, .text = unity.items[i].text};
        // The scene the match starts in, where the game declares none: beside the build too, where a message that
        // names it finds it
        char *main_path = b->opts->unity && b->opts->output ? path_join(b->opts->output, UNITY_MAIN_FILE) : NULL;
        if (unity_add_main(inputs, &count, b->opts)) {
            if (main_path) write_if_changed(main_path, unity_main_text, sizeof unity_main_text - 1);
        } else if (main_path) {
            sys_remove(main_path);
        }
        free(main_path);
        // ...each as purr read it, beside the build, which its messages' lines are of
        const double write_start = profile ? build_report_clock_ms() : 0;
        char *prefabs = b->opts->unity && b->opts->output ? path_join(b->opts->output, "prefabs/") : NULL;
        prefab_texts files = {0};
        if (prefabs && unity.count) {
            files.items = malloc(sizeof *files.items * (size_t)unity.count);
            if (!files.items) abort();
        }
        for (int i = 0; prefabs && i < unity.count; i++) {
            // The game's lowered C# is where its messages say already
            if (strncmp(unity.items[i].path, UNITY_CSHARP_FOLDER, strlen(UNITY_CSHARP_FOLDER)) == 0) continue;
            // ...and the match's settings, the project's own file
            if (strcmp(unity.items[i].path, UNITY_MATCH_PATH) == 0) continue;
            if (strcmp(unity.items[i].path, UNITY_SOURCE_PATH) == 0 || strcmp(unity.items[i].path, UNITY_PROJECT_PATH) == 0
                || strcmp(unity.items[i].path, UNITY_MESHES_PATH) == 0 || strcmp(unity.items[i].path, UNITY_ANIMATORS_PATH) == 0
                || strcmp(unity.items[i].path, UNITY_NAVMESHES_PATH) == 0
                || unity.items[i].package) {
                // The declarations its own source makes (and a package's for a Unity project), where its messages say
                // they are, which purrls reads too
                char *declared = path_join(b->opts->output, unity.items[i].path + strlen("Library/Purr/"));
                if (unity.items[i].text) sys_write_text(declared, unity.items[i].text);
                free(declared);
                continue;
            }
            char *name = format("%s.tprefab", unity.items[i].path, NULL);
            files.items[files.count++] = (prefab_text){path_join(prefabs, name), unity.items[i].text};
            free(name);
        }
        if (prefabs) write_prefab_texts(prefabs, files);
        free(files.items);
        free(prefabs);
        generation_time("write_prefab_texts", write_start);
    }
    purr_sha256 external;
    purr_sha256_init(&external);
    bool has_external = false;
    // Every C file of the game and of its packages counts, byte for byte. The build's mode and optimization level
    // don't, for anyone's C: C is expected to compute the same in every build,
    // so an editor's debug build and a player's release play one match. If a game's C does
    // compute something else in debug, nobody is refused at Join: the hash check every tick finds it. The symbols a
    // build is given (--define) count where C that isn't purr's own is among the files, the game's or a package's that
    // doesn't come with purr: they are how a game makes two builds differ on purpose.
    bool symbols_count = false;
    // ...and beside it, for a refused join to name what differs (codegen_external): the C files alone, the symbols
    // alone, and each package's C, the game's own first
    purr_sha256 c_only, symbols_only;
    purr_sha256_init(&c_only);
    purr_sha256_init(&symbols_only);
    codegen_external external_parts = {0};
    codegen_external_package *package_parts = calloc((size_t)b->packages.count + 1u, sizeof *package_parts);
    if (!package_parts) abort();
    for (int k = 0; k <= b->packages.count; k++) {
        const char *folder = k == b->packages.count ? b->folder : b->packages.items[k].folder;
        const char *name = k == b->packages.count ? "game" : b->packages.items[k].name;
        const bool purrs_own = k < b->packages.count && b->packages.items[k].line && b->packages.items[k].line->builtin;
        file_list files = own_files_of(folder, c_side_extensions);
        if (b->source) source_libraries(b->source, folder, &files);
        if (files.count) qsort(files.items, (size_t)files.count, sizeof(char *), path_order);
        // ...then what it includes from elsewhere, by the name it includes it by: no path of this machine
        const int listed = files.count;
        c_outside outside = purrs_own ? (c_outside){0} : c_outside_of(folder, c_side_extensions);
        for (int i = 0; i < outside.files.count; i++) add_file(&files, outside.files.items[i]);
        purr_sha256 package_hash;
        purr_sha256_init(&package_hash);
        char *prefix = path_join(folder, "");
        for (int i = 0; i < files.count; i++) {
            size_t size;
            uint8_t digest[32];
            const bool counted = b->source && source_library_digest(b->source, files.items[i], digest);
            char *bytes = counted ? NULL : sys_read_file(files.items[i], &size);
            if (!bytes && !counted) { say_error("can't read %s",
                                    files.items[i]); free_files(&files); free_c_outside(&outside); free(prefix); free(package_parts); free(inputs); free_files(&paths); unity_sources_free(&unity); return false; }
            has_external = true;
            if (!purrs_own) symbols_count = true;
            // Source checkout line endings do not change C semantics. Binary
            // libraries remain exact bytes, including every target variant.
            if (!is_library(files.items[i])) {
                size_t written = 0;
                for (size_t at = 0; at < size; at++) {
                    if (bytes[at] == '\r' && at + 1u < size && bytes[at + 1u] == '\n') continue;
                    bytes[written++] = bytes[at];
                }
                size = written;
            }
            const char *relative = i < listed ? files.items[i] + strlen(prefix) : outside.names.items[i - listed];
            if (!counted) purr_sha256_of(bytes, size, digest);
            purr_sha256 *const into[] = {&external, &c_only, &package_hash};
            for (size_t h = 0; h < sizeof into / sizeof into[0]; h++) {
                purr_sha256_add(into[h], name, strlen(name) + 1u);
                purr_sha256_add(into[h], relative, strlen(relative) + 1u);
                purr_sha256_add(into[h], digest, sizeof digest);
            }
            free(bytes);
        }
        if (files.count) { // The game's own first, named "" (the sentence says "the game's own C")
            const bool own = k == b->packages.count;
            codegen_external_package *part = &package_parts[own ? 0 : external_parts.package_count + 1];
            part->name = own ? "" : name;
            purr_sha256_end(&package_hash, part->digest);
            external_parts.package_count++;
        }
        free(prefix);
        free_files(&files);
        free_c_outside(&outside);
    }
    if (external_parts.package_count && !(package_parts[0].name && !package_parts[0].name[0])) {
        // No C of the game's own: its packages' move up to the first place
        memmove(package_parts, package_parts + 1, sizeof *package_parts * (size_t)external_parts.package_count);
    }
    if (symbols_count) {
        for (int i = 0; i < b->opts->define_count; i++) {
            const char *symbol = b->opts->defines[i];
            // DEBUG that a build without --release has by itself is the mode, which doesn't count
            if (b->opts->debug_implied && strcmp(symbol, "DEBUG") == 0) continue;
            purr_sha256_add(&external, symbol, strlen(symbol) + 1u);
            purr_sha256_add(&symbols_only, symbol, strlen(symbol) + 1u);
        }
    }
    purr_sha256_end(&external, external_parts.identity);
    purr_sha256_end(&c_only, external_parts.c);
    purr_sha256_end(&symbols_only, external_parts.symbols);
    external_parts.symbols_count = symbols_count;
    external_parts.debug_implied = b->opts->debug_implied;
    external_parts.packages = package_parts;
    arena_reset(); // What an earlier build compiled, when a run rebuilds the game
    sb externs = {0};
    game_info next_info = {0};
    char *pack = pack_of(gen);
    // The game's folder is where its .purr/ is: the hashes of the files its assets name, and fetched URLs, are kept there
    sb outline = {0};
    sb local_uses = {0};
    sb schedule = {0}; // The schedule, of the same compile: what purr schedule prints of this folder
    if (b->opts->asset_sizes) asset_sizes_free(b->opts->asset_sizes); // This compile's alone
    free(b->views);
    b->views = debug_views(b->opts) ? format("%s", gen, NULL) : NULL;
    // Build code's program (compiler/src/build_code.h) is this machine's, whatever the game's target: built as a
    // native game's C is, with the engine's sources, and run as the game builds
    const char *build_cc[3] = {b->compiler, NULL, NULL};
#ifdef PURR_EMBEDDED_CLANG
    build_cc[1] = "cc";
#endif
    char *engine_src = path_join(b->root, "src/engine");
#ifdef _WIN32
    char *native_sysroot = format("--sysroot=%s/" NATIVE_RUNTIME "/sysroot", b->root, NULL);
    char *native_builtins = format("%s/" NATIVE_RUNTIME "/libclang_rt.builtins-x86_64.a", b->root, NULL);
    const char *native_flags[] = {NATIVE_TARGET, native_sysroot, NULL};
    VEC(const char *) native_link = {0};
    vec_push(native_link, "-fuse-ld=lld");
    vec_push(native_link, "-nodefaultlibs");
    for (int i = 0; native_libs[i]; i++) vec_push(native_link, native_libs[i]);
    vec_push(native_link, native_builtins);
    vec_push(native_link, NULL);
    const char *const *build_libs = native_link.items;
#else
    char *native_sysroot = NULL, *native_builtins = NULL;
    const char *const *native_flags = NULL;
    VEC(const char *) native_link = {0};
    bool own_runtime = false;
#ifdef __linux__
    const char *linux_flags[] = {LINUX_TARGET, NULL, NULL};
    own_runtime = has_linux_runtime(b->root); // purr's own C library: this machine may have no headers of one
    if (own_runtime) {
        native_sysroot = format("--sysroot=%s/" LINUX_RUNTIME "/sysroot", b->root, NULL);
        native_builtins = format("%s/" LINUX_RUNTIME "/libclang_rt.builtins-x86_64.a", b->root, NULL);
        linux_flags[1] = native_sysroot;
        native_flags = linux_flags;
        vec_push(native_link, "-nodefaultlibs");
    }
#endif
#ifdef PURR_EMBEDDED_CLANG
    vec_push(native_link, "-fuse-ld=lld");
#else
    if (own_runtime) vec_push(native_link, "-fuse-ld=lld");
#endif
    for (int i = 0; native_libs[i]; i++) vec_push(native_link, native_libs[i]);
    if (own_runtime) {
        vec_push(native_link, "-lc");
        vec_push(native_link, native_builtins);
    }
    vec_push(native_link, NULL);
    const char *const *build_libs = native_link.items;
#endif
    const codegen_options codegen = {.name = "game", .out_dir = gen, .line_directives = true, .layout = layout,
                                     .split_plumbing = splits_plumbing(b), .split_own_code = true,
                                     .code_optimized = b->opts->unity, // Its .purr is made: nobody steps through it
                                     .split_code = true, .split_code_min_bytes = b->opts->unity && splits_plumbing(b) ? 1024u * 1024u : 4u * 1024u * 1024u,
                                     .split_code_parts = splits_plumbing(b) ? 32 : 16, // A debug build: plain objects, more of them
                                     .split_code_part_bytes = splits_plumbing(b) ? 128u * 1024u : 512u * 1024u,
                                     .build_cc = build_cc, .build_flags = native_flags, .build_libs = build_libs,
                                     .build_include = b->include, .build_engine = engine_src,
                                     .visualizers = b->views != NULL,
                                     .embed = b->opts->embed, .embed_players = b->opts->embedded_clients,
                                     .externs = &externs,
                                     .outline_to = b->opts->embed ? &outline : NULL,
                                     .unity_helpers = b->opts->unity_assets != NULL,
                                     .require_unity_helpers = b->opts->declarations && b->opts->unity_assets &&
                                                              unity_had_helpers(b->opts->unity_assets),
                                     .local_uses_to = b->opts->embed ? &local_uses : NULL,
                                     .schedule_to = b->schedule_wanted ? &schedule : NULL,
                                     .schedule_name = game_name(b->folder),
                                     .info = &next_info, .list_read = b->taken != NULL, .game_folder = b->folder, .pack = pack,
                                     .simulation = b->source ? b->source->simulation : NULL,
                                     .asset_size_out = b->opts->asset_sizes ? asset_sizes_add : NULL,
                                     .asset_size_user = b->opts->asset_sizes,
                                     .server = b->opts->server,
                                     .strip_server_assets = strip_server_assets(b),
                                     .replay_reactor = b->replay_library && b->opts->web,
                                     .purr_lines = b->opts->web && !b->opts->unity,
                                     .strip_unused_assets = strip_game_assets(b, layout),
                                     .strip_names = b->replay_library || (b->opts->distribution && !b->opts->watch && !b->library && !layout),
                                     .defines = b->opts->defines, .define_count = b->opts->define_count,
                                     .external = has_external ? &external_parts : NULL,
                                     .scene = b->opts->scene,
                                     .baked_hulls = b->opts->unity_assets ? NULL : box3d_hull_of,
                                     .declarations_only = b->opts->declarations, .dev = b->opts->dev};
    compile_set_progress(purr_progress);
    reading_build = b;
    compile_set_read(b->of ? game_read : NULL);
    if (b->taken) source_take(b->taken, inputs, count);
    file_list edits = {0};
    const double compile_start = profile ? build_report_clock_ms() : 0;
    bool ok = (!b->play_cache || play_inputs(b, inputs, &count, &edits)) && compile_inputs(inputs, count, &codegen, NULL);
    generation_time("compile_inputs", compile_start);
    free_files(&edits);
    compile_set_progress(NULL);
    compile_set_read(NULL);
    if (ok && b->components.unknown) { // (Where the game doesn't compile, that is why, and said)
        ok = false;
        say_error("the prefabs and scenes hold components from the game's .purr files, but purr couldn't read what those "
                  "components are, so they would be missing from the match. Run `purr unity %s -o %s/components --components "
                  "--assets %s` to see why, then build again", b->folder, b->cache, b->opts->unity_assets);
    }
    free(engine_src);
    free(native_sysroot);
    free(native_builtins); // native_link is the arena's
    free(package_parts);
    if (ok) {
        free_asset_paths(&b->info);
        b->info = next_info;
        if (b->of) built_of_compiled(b->of, b->info.simulation, key);
        collision_room_said(b);
        // The generation record and web diagnostics outlive the compiler arena.
        free(b->externs);
        b->externs = externs.data ? copy_text(externs.data) : NULL;
        free(b->unity_map);
        b->unity_map = unity.map;
        free(b->unity_objects);
        b->unity_objects = unity.objects;
        unity.objects = NULL;
        free(b->unity_meshes);
        b->unity_meshes = unity.meshes;
        unity.meshes = NULL;
        free(b->outline);
        b->outline = outline.data ? format("%s", outline.data, NULL) : NULL; // The arena's goes with the next build
        free(b->local_uses);
        b->local_uses = local_uses.data ? format("%s", local_uses.data, NULL) : NULL;
        unity.map = NULL;
    }
    // The schedule is of the game this generate wrote, or of none: one that failed leaves no other game's
    free(b->schedule);
    b->schedule = ok && schedule.data ? format("%s", schedule.data, NULL) : NULL;
    if (!ok) {
        // A bad asset can be fixed without editing code: keep watching the
        // paths and rebuild policy of the last successful generation.
        free_asset_paths(&next_info);
    }
    free(pack);
    free(inputs);
    free_files(&b->sources);
    b->sources = paths;
    unity_sources_free(&unity);
    // All the outputs needed by native compilation and the next watch iteration
    // are owned by the build now. Drop the compiler's trees and generated text.
    if (ok) {
        build_threads_release_arena();
        diag_memory("after compiler release");
    }
    return ok;
}

// A generate has written a file of the game's own code whole (compile_written): a debug build's game.c and its
// parts, compiled at -O0, which take nothing the generate writes after them. One that changed starts compiling
// now, a compile more than are running, while the generate cuts the plumbing into its parts. Not when files
// compile one at a time (PURR_JOBS=1). Their objects are named as queue_game names them.
static build *early_build;

typedef struct embed_host_build {
    bool needed;
    char *library;
    char *stamp_path;
    char *source;
    char *object;
    uint64_t hash;
    char *linked;
    sys_process *linker;
} embed_host_build;

static void queue_embed_host(const build *b, compiles *list, const embed_host_build *h);

static void game_written(const char *path)
{
    build *b = early_build;
    const char *name = path_base(path);
    if (!b || !b->early || !b->early_object || b->jobs < 2 || !splits_plumbing(b)) return;
    if (strncmp(name, "game", 4) != 0 || strncmp(name, "game_plumbing", 13) == 0 || !has_extension(name, ".c")) return;
    const bool main = strcmp(name, "game.c") == 0;
    char *out_dir = path_dir(b->early_object);
    prepare_pch(b, b->early_gen, out_dir);
    free(out_dir);
    char *stem = copy_text(b->early_object);
    if (has_extension(stem, ".o")) stem[strlen(stem) - 2] = '\0';
    char *suffix = copy_text(name + 4);
    suffix[strlen(suffix) - 2] = '\0';
    char *object = main ? copy_text(b->early_object) : format("%s%s.o", stem, suffix);
    pump_stop(b->early_pump);
    const int before = b->early->count;
    if (queue_generated(b, b->early, path, object, b->early_gen, main, false, false, !main)) {
        add_file(&b->early_queued, name);
        if (b->early->count > before && b->early->running_count < b->jobs) {
            b->early->items[before].first = true; // Whichever it is, it starts now
            int stop = b->early->count;
            start_compiles(b->early, b->early->running_count + 1, &stop);
        }
    }
    free(stem);
    free(suffix);
    free(object);
}

// An embed's generate makes the outline and the local fields' uses besides C (codegen's outline_to, local_uses_to):
// a generate kept from an earlier build keeps them in its folder, where the next build reads them back
#define EMBED_OUTLINE_FILE "outline.json"
#define EMBED_LOCAL_USES_FILE "local-uses.json"

static bool embed_outline_write(const build *b, const char *gen)
{
    if (!b->opts->embed) return true;
    const char *const names[] = {EMBED_OUTLINE_FILE, EMBED_LOCAL_USES_FILE};
    const char *const texts[] = {b->outline, b->local_uses};
    bool ok = true;
    for (int i = 0; i < 2 && ok; i++) {
        char *path = path_join(gen, names[i]);
        ok = texts[i] ? sys_write_file(path, texts[i], strlen(texts[i])) : (sys_remove(path), true);
        free(path);
    }
    return ok; // Not written: the generate isn't kept, and the next build makes it again
}

// ...and whether they're there to read: a kept generate without them is made again
static bool embed_outline_read(build *b, const char *gen)
{
    if (!b->opts->embed) return true;
    char *outline_path = path_join(gen, EMBED_OUTLINE_FILE);
    char *uses_path = path_join(gen, EMBED_LOCAL_USES_FILE);
    char *outline = sys_read_file(outline_path, NULL);
    char *uses = outline ? sys_read_file(uses_path, NULL) : NULL;
    free(outline_path);
    free(uses_path);
    if (!outline) return false;
    free(b->outline);
    b->outline = outline;
    free(b->local_uses);
    b->local_uses = uses; // NULL when the game's had none
    return true;
}

static void made_by(const build *b, char out[96]);

// An editor's build keeps what it read of a Unity project beside itself, for the next (unity_assets_set_kept). A
// player's build reads the project whole: it's made once, for people who can't make it again.
static void keep_unity_reads(const build *b)
{
    const build_options *o = b->opts;
    const bool player = o->release || o->web || o->android || o->ios;
    if (!o->unity || !o->unity_assets || !o->output || player || b->play_cache) {
        unity_assets_set_kept(NULL, NULL);
        return;
    }
    char by[96];
    made_by(b, by);
    char *folder = path_absolute(o->output);
    unity_assets_set_kept(folder, by);
    // The declarations' build is in a folder of the build that failed (write_unity_declarations), which baked them
    char *failed = o->declarations ? path_dir(folder) : NULL;
    unity_assets_set_lender(failed);
    free(failed);
    free(folder);
}

static bool generate(build *b, const char *gen, const bool layout, compiles *ahead)
{
    const bool own_feedback = begin_build_feedback();
    keep_unity_reads(b);
    b->early = ahead;
    b->early_pump = NULL;
    b->early_gen = gen;
    b->pch_checked = false;
    b->pch_ready = false;
    b->pch_build = false;
    free_files(&b->early_queued);
    build_step("resolving packages");
    const bool resolved = find_packages(b->folder, b->opts, &b->packages, b->unity_sources_index);
    const bool packages = resolved && (!b->replay_library || b->opts->web || closed_game(b));
    if (packages && b->opts->unity_assets) { // Before the pump: another purr may compile the same engine
        const double start = generation_clock();
        char *work = path_join(b->cache, "components");
        find_components(b->opts, b->folder, &b->packages, b->unity_sources_index, work, &b->components);
        free(work);
        generation_time("the .purr components", start);
    }
    compile_pump pump = {0};
    if (packages && ahead && b->jobs >= 2) {
        // Independent engine, embed-host, and (non-server) package C objects need
        // no generated headers. Pump them on a helper thread while generation runs
        // on this thread, leaving CPU headroom for generation.
        queue_engine(b, ahead);
        if (b->packages.count && !b->opts->server && (!b->replay_library || b->opts->web)) {
            ahead->packages_begin = ahead->count;
            for (int p = 0; p < b->packages.count; p++) {
                queue_package_c(b, ahead, p, &ahead->package_objects, NULL);
            }
            ahead->packages_end = ahead->count;
            ahead->packages_queued = true;
        }
        if (ahead->count > 0) {
            pump.list = ahead;
            pump.workers = b->jobs > 4 ? b->jobs - 2 : b->jobs - 1;
            atomic_init(&pump.stop, false);
            pump.thread = sys_thread_start(pump_worker, &pump);
            if (pump.thread) b->early_pump = &pump;
            else {
                int stop = ahead->count;
                start_compiles(ahead, pump.workers < 4 ? pump.workers : 4, &stop);
            }
        }
    }
    // The generate there already, when nothing it was made of changed (GENERATION_FILE)
    char key[65] = "";
    if (packages && records_generation(b)) generation_key(b, gen, layout, key);
    generation last = {0};
    if (key[0]) generation_read(gen, &last);
    // The stamp of the files the last generate's assets named, as they are now: what says whether it stands, and
    // what they're compared with once this one has run. Asked for once: a thousand files' sizes and times.
    const uint64_t before = last.text ? stamp_assets(last.info.asset_paths, last.info.asset_count) : 0;
    const bool kept = key[0] && keeps_generation(b) && (!b->of || built_of_newest(b->opts->output, NULL, key))
                      && generation_kept(b, gen, key, &last, before)
                      && embed_outline_read(b, gen);
    if (kept) { // What the build before says it was made of stands
        built_of_free(b->of);
        b->of = NULL;
    }
    if (kept) build_step("Purr code and assets are up to date");
    else if (packages) build_step("compiling Purr code and assets");
    if (packages && !kept) { // What's there is no generate's until this one ends well
        char *record = path_join(gen, GENERATION_FILE);
        sys_remove(record);
        free(record);
    }
    const uint64_t started = sys_time();
    const size_t said = say_so_far();
    early_build = b;
    compile_set_written(game_written);
    const bool ok = packages && (kept || generate_sources(b, gen, key, layout));
    compile_set_written(NULL);
    early_build = NULL;
    pump_stop(&pump);
    b->early_pump = NULL;
    b->early = NULL;
    uint64_t after = 0;
    if (ok && !kept && key[0] && said == say_so_far() && !b->info.fetched_assets
        && assets_stayed(b, &last, before, started, &after) && embed_outline_write(b, gen))
        generation_keep(b, gen, key, after);
    generation_free(&last);
    if (ok) say_reads_assets(b->info.asset_paths, b->info.asset_count);
    if (!ok && ahead) free_compiles(ahead);
    if (own_feedback) end_build_feedback(ok);
    return ok;
}

// Puts the pack `from` at `to` when there is one, and takes away what was at
// `to` when there isn't: a game whose assets went has none left beside it.
static bool place_pack(const char *from, const char *to);

// Beside a debug native program or library: how debuggers show its values,
// as <stem>.natvis and <stem>_lldb.py (codegen_options.visualizers). A program
// on macOS (`dsym`) also gets a dSYM with the LLDB views in it, which LLDB
// loads by itself with `settings set target.load-script-from-symbol-file true`.
// A watched build's library goes without, so a reload waits for no dsymutil:
// LLDB reads its debug info from its objects, which stay in the game's cache.
static bool place_debug_views(const build *b, const char *output, const char *stem, const bool dsym)
{
    if (!b->views) {
        if (!b->opts->distribution || b->library) return true;
        // A distribution can replace a debug/release build at the same output path. Those
        // old sidecars describe the game's source even after its code is stripped.
        char *dir = path_dir(output);
        const char *const suffixes[] = {".pdb", ".natvis", "_lldb.py"};
        bool ok = true;
        for (size_t i = 0; i < sizeof suffixes / sizeof suffixes[0]; i++) {
            char *file = format("%s%s", stem, suffixes[i]);
            char *sidecar = path_join(dir, file);
            if (sys_exists(sidecar) && !sys_remove(sidecar)) {
                say_error("can't delete old debug file %s; close its debugger, or delete it before you ship the game",
                          sidecar);
                ok = false;
            }
            free(sidecar);
            free(file);
        }
#ifdef __APPLE__
        char *bundle = format("%s.dSYM", output, NULL);
        if (!sys_remove_tree(bundle)) {
            say_error("can't delete old debug bundle %s; delete it before you ship the game", bundle);
            ok = false;
        }
        free(bundle);
#endif
        free(dir);
        return ok;
    }
    char *dir = path_dir(output);
    char *natvis = path_join(b->views, "game.natvis");
    char *lldb = path_join(b->views, "game_lldb.py");
    char *natvis_to = format("%s/%s.natvis", dir, stem);
    char *lldb_to = format("%s/%s_lldb.py", dir, stem);
    bool ok = place_pack(natvis, natvis_to) && place_pack(lldb, lldb_to);
#ifdef __APPLE__
    // dsymutil, from the toolchain that built it, gathers the debug info out of the objects
    char *dsymutil = dsym && for_macos(b->opts) ? sys_which("dsymutil") : NULL;
    if (ok && dsymutil) {
        const char *argv[] = {dsymutil, output, NULL};
        if (sys_run(argv, NULL, true) == 0) {
            // LLDB loads Contents/Resources/Python/<the program's name, as a Python name>.py
            char *python = format("%s.dSYM/Contents/Resources/Python", output, NULL);
            char *module = format("%s", path_base(output), NULL);
            for (char *c = module; *c; c++) {
                if (!((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9'))) *c = '_';
            }
            char *script = format("%s/%s.py", python, module);
            ok = sys_mkdirs(python) && place_pack(lldb, script);
            free(python);
            free(module);
            free(script);
        }
    }
    free(dsymutil);
#else
    (void)dsym;
#endif
    free(dir);
    free(natvis);
    free(lldb);
    free(natvis_to);
    free(lldb_to);
    return ok;
}

// What a marker beside `from` says of its last copy to `to` (place_pack): where it went, and both files' stamps
// after it, and whether it went there compressed (place_file).
static char *placed_record(const char *from, const char *to, const bool compressed)
{
    char stamps[64];
    snprintf(stamps, sizeof stamps, "%s\n%016llx %016llx\n", compressed ? "\ncompressed" : "",
             (unsigned long long)sys_file_stamp(from), (unsigned long long)sys_file_stamp(to));
    return format("%s%s", to, stamps);
}

// The pack at `from` written compressed at `to`.
static bool write_compressed_pack(const char *from, const char *to)
{
    size_t size = 0, compressed_size = 0;
    char *bytes = sys_read_file(from, &size);
    if (!bytes) return false;
    build_step("compressing assets");
    uint8_t *compressed = purr_pack_compress((const uint8_t *)bytes, size, pack_each, &compressed_size);
    free(bytes);
    const bool ok = sys_write_file(to, (const char *)compressed, compressed_size);
    free(compressed);
    return ok;
}

static bool place_file(const char *from, const char *to, bool compressed);

static bool place_pack(const char *from, const char *to)
{
    return place_file(from, to, false);
}

// `from` copied to `to`, or with `compressed` (a pack) written there compressed.
static bool place_file(const char *from, const char *to, const bool compressed)
{
    // A big game's pack is hundreds of megabytes, which purrc leaves alone when it comes out the same: copied again
    // only when it or the copy changed since the last copy. A marker for each place it goes, so a build's copy and
    // a run's don't take each other's
    char place[32];
    snprintf(place, sizeof place, "%016llx", (unsigned long long)hash_text(0xCBF29CE484222325ull, to));
    char *marker = format("%s.placed-%s", from, place);
    char *record = placed_record(from, to, compressed);
    char *last = sys_read_file(marker, NULL);
    const bool same = last && strcmp(last, record) == 0 && sys_exists(to);
    free(last);
    free(record);
    if (same) {
        free(marker);
        return true;
    }
    sys_remove(marker);
    if (!sys_exists(from)) {
        free(marker);
        sys_remove(to);
        return true;
    }
    const bool ok = compressed ? write_compressed_pack(from, to) : sys_copy_file(from, to);
    if (!ok) say_cant_write(to);
    if (ok) {
        record = placed_record(from, to, compressed);
        sys_write_text(marker, record);
        free(record);
    }
    free(marker);
    return ok;
}

static void report_output(const char *path);
static void report_output_in(void *user, const char *name, bool is_dir);

// What a build's mode cut or kept, for its report (build_report.h): a line each.
static void report_cuts(const build *b)
{
    const build_options *o = b->opts;
    if (!build_report_current()) return;
    if (strip_game_assets(b, false)) {
        build_report_cut(o->strip_assets ? "assets that no Purr code names are left out (--strip-assets)"
                                         : "assets that nothing names are left out");
    } else if (o->release && folder_has_c_code(b->folder)) {
        build_report_cut("every asset is packed, since the game's C could read any by name (use --strip-assets if it doesn't)");
    }
    else if (o->release) {
        for (int i = 0; i < b->packages.count; i++) {
            if (!folder_has_c_code(b->packages.items[i].folder)) continue;
            char line[512];
            snprintf(line, sizeof line, "every asset is packed, since package %s has C that could read any by name (use --strip-assets if it doesn't)",
                     b->packages.items[i].name);
            build_report_cut(line);
            break;
        }
    } else build_report_cut("every asset is packed (--release leaves out unused ones)");
    if (o->server) {
        build_report_cut(strip_server_assets(b) ? "the server's pack has only the assets its match code reads"
                                                : "the server's pack has every asset, since custom C could read any by name (use --strip-server-assets if it doesn't)");
    }
    if ((o->release || o->server) && !o->watch) build_report_cut("unused code and data are left out");
    if (o->distribution) {
        build_report_cut("declaration names are left out (game.names in the build cache maps them)");
        build_report_cut("debug symbols are stripped");
        build_report_cut("C assertions are off (NDEBUG)");
        if (o->web) build_report_cut("the page is minified and compressed");
    } else {
        build_report_cut(o->release ? "debug info, names and C assertions are kept (--distribution removes them)"
                                    : "game code is unoptimized, with debug info, names and assertions");
    }
    if (o->optimization) {
        char line[64];
        snprintf(line, sizeof line, "optimization %s for all C", o->optimization);
        build_report_cut(line);
    }
}

static char *build_game(const char *root, const build_options *opts, const char *const *args)
{
    build b = {0};
    if (!build_setup(&b, root, opts, false)) return NULL;
    char *gen = path_join(b.cache, "gen");
    sys_mkdirs(gen);

    compiles list = {0};
    b.early_object = path_join(b.cache, "game.o");
    if (!generate(&b, gen, false, &list)) return NULL;
    report_cuts(&b);
    char *main_c = path_join(gen, "main.c");
    if (!write_main(main_c, opts, b.name)) { free_compiles(&list); return NULL; }

    char *game_c = path_join(gen, "game.c");
    file_list objects = {0};
    add_file(&objects, path_join(b.cache, "game.o"));
    add_file(&objects, path_join(b.cache, "main.o"));
    c_side c = {0};
    if (!queue_game(&b, &list, gen, game_c, main_c, &objects, &c)
        || !run_compiles(&b, &list) || !find_libraries(&b, &c)) return NULL;

    char *output;
    const char *suffix = opts->web ? ".html" : exe_suffix(opts);
    if (opts->output) {
        output = path_absolute(opts->output);
    } else {
        char file[512];
        snprintf(file, sizeof file, "%s%s%s", b.name, opts->server ? "-server" : "", suffix);
        // A page split into files has a folder of its own, ready to put online as it is
        output = default_output(b.folder, opts->web && !opts->single_file ? "web/index.html" : file);
    }
    char *output_dir = path_dir(output);
    sys_mkdirs(output_dir);
    // The new server takes the old one's place from here on, and mustn't run with the old one's check of who joins. A build
    // that failed before this leaves the old server whole
    if (opts->server && !opts->web && !server_check_clear(output)) return NULL;
    // Web builds link a .wasm, which then goes inside the page or beside it.
    char *program = output;
    if (opts->web) {
        char file[512];
        snprintf(file, sizeof file, "%s.wasm", b.name);
        program = path_join(b.cache, file);
    }
    kept_link kept = {format("%s.stamp", program, NULL), program, NULL, false};
    const bool linked = link_objects(&b, &objects, &c, program, false, NULL, opts->keep_output ? &kept : NULL);
    free(kept.stamp_path);
    if (!linked) return NULL;
    if (!opts->web) {
        char *stem = format("%s", path_base(program), NULL);
        char *dot = strrchr(stem, '.');
        if (dot && strcmp(dot, exe_suffix(opts)) == 0 && dot != stem) *dot = 0;
        const bool placed = place_debug_views(&b, program, stem, true);
        free(stem);
        if (!placed) return NULL;
    }
    char *pack = pack_of(gen);
    if (opts->web) {
        build_step("packaging web page");
        if (!make_page(root, b.folder, program, output, pack, args, opts->distribution && !opts->watch, opts->single_file,
                       pack_ships_compressed(opts))) {
            return NULL;
        }
    } else { // Beside the program, as <name>.pack, which purr/run.h loads
        char file[512];
        snprintf(file, sizeof file, "%s%s.pack", b.name, opts->server ? "-server" : "");
        char *beside = path_join(output_dir, file);
        const bool placed = place_file(pack, beside, pack_ships_compressed(opts));
        if (placed && sys_exists(beside)) say_made("pack", beside);
        free(beside);
        if (!placed) return NULL;
    }
    free(pack);
    char *identity = format("%s.simulation", output, NULL);
    const bool wrote_identity = sys_write_text(identity, b.info.simulation);
    free(identity);
    if (!wrote_identity) return NULL;
    copy_dynamic(&c, output_dir);
    for (int i = 0; i < c.dynamic.count; i++) {
        char *library = path_join(output_dir, path_base(c.dynamic.items[i]));
        say_made("library", library);
        free(library);
    }
    free_game_c(&c);
    if (build_report_current()) {
        // What a build put where it went: the program and what goes beside it. A page's own folder has only its files.
        report_output(output);
        if (opts->web && !opts->single_file) sys_list(output_dir, report_output_in, output_dir);
        else {
            const char *const beside[] = {".pack", "-server.pack", ".pdb", ".natvis", "_lldb.py"};
            char *stem = format("%s", output, NULL);
            char *dot = strrchr(stem, '.');
            if (dot && *exe_suffix(opts) && strcmp(dot, exe_suffix(opts)) == 0) *dot = 0;
            char *named = path_join(output_dir, b.name);
            for (size_t i = 0; i < sizeof beside / sizeof beside[0]; i++) {
                char *file = format("%s%s", i < 2 ? named : stem, beside[i]);
                report_output(file);
                free(file);
            }
            free(named);
            free(stem);
        }
    }
    return output;
}

static void report_output(const char *path)
{
    if (sys_exists(path) && !sys_is_dir(path)) build_report_output(path, sys_file_size(path));
}

static void report_output_in(void *user, const char *name, const bool is_dir)
{
    if (is_dir) return;
    char *path = path_join(user, name);
    report_output(path);
    free(path);
}

// The target a build's report names: what the build is for.
static const char *report_target(const build_options *o)
{
    if (o->web) return o->single_file ? "web (one file)" : "web";
    if (for_another_system(o)) return o->server ? "Linux server" : "Linux";
    if (o->server) return "native server";
    return "native";
}

static bool write_report(const build_options *o, const bool succeeded)
{
    const size_t n = strlen(o->report);
    const bool json = n >= 5 && strcmp(o->report + n - 5, ".json") == 0;
    char *folder = path_absolute(o->folder);
    const build_report_about about = {PURR_VERSION, path_base(folder), folder,
                                      o->distribution ? "distribution" : o->release ? "release" : "debug",
                                      report_target(o), succeeded};
    char *text = build_report_end(&about, json);
    free(folder);
    char *dir = path_dir(o->report);
    sys_mkdirs(dir);
    free(dir);
    const bool ok = text && sys_write_text(o->report, text);
    if (!ok) say_error("can't write the build report %s; check that its folder exists and is writable", o->report);
    free(text);
    return ok;
}

char *purr_build(const char *root, const build_options *opts)
{
    // A report is of one build: the one this command makes, not a build of purr run's inside another
    const bool report = opts->report && !build_report_current();
    if (report) build_report_begin();
    const bool own_feedback = begin_build_feedback();
    char *output = build_game(root, opts, NULL);
    if (own_feedback) end_build_feedback(output != NULL);
    if (report) {
        build_report_stage(NULL); // Nothing after the build is its time
        if (!write_report(opts, output != NULL) && output) {
            free(output);
            output = NULL;
        }
    }
    return output;
}

// ---------------------------------------------------------------------------
// Interactive `purr run`: the game as a library in a small host program, which swaps in
// each new build of it (see purr/host.h), and a new build whenever one of the
// game's files changes. Each run has a folder of its own in .purr/<configuration>/run/
// (open_run), so two runs of one game (a server and a client) never build over
// each other.

typedef struct run {
    build b;
    bool web;        // Each build is a web program the page starts, not a library
    char *dir;       // This run's folder
    char *gen;       // ...and its generated files
    uint32_t builds; // Made so far, game-1 to game-<builds>
    uint32_t packs;  // Packs of the game's assets written so far, pack-1 to pack-<packs>: with a build or a named file's change that made another
    uint64_t pack_stamp; // The generated pack's stamp when pack-<packs> was copied from it
    bool watch_folder; // dir is a watch-<n> folder, which runs one after another use (open_run)
    bool kept_folder;  // ...or a once-<n> one, which keeps what a run that ends by itself built there
    const char *host; // Initial native run only: compile its host in the game's batch
    // purr unity: the game as a player has it, built for its schema where that's another than the editor's
    // (find_player_schema), and that schema and its outline, NULL where the two are one game
    struct run *player;
    char *player_schema, *player_outline;
    // purr unity: which purr built the host Unity loads and wrote library.c (made_by)
    char made_by[96];
    bool embed_host; // purr unity: ensure purr_embed is built and overlapped with this library build
    file_list beside; // The libraries the game's C links that its last build put next to it, by name
} run;

static bool queue_host(run *r, compiles *list, file_list *objects);
static bool prepare_embed_host(run *r, embed_host_build *h);
static bool start_embed_host_link(run *r, embed_host_build *h);
static bool finish_embed_host_link(embed_host_build *h);
static void free_embed_host(embed_host_build *h);

static void made_by_file(void *user, const char *source)
{
    uint64_t *h = user;
    *h += hash_file(0xCBF29CE484222325ull, source); // Summed: in whichever order the folder lists them
}

// Which purr builds, as it is now: its version, and a number of what a build is made with, which are purr itself,
// its compiler, the installation's headers, the engine's sources and the platform layer's library. A host that
// loads games' libraries (purr run's, and the one Unity loads) and each library say it (purr/host.h's
// PURR_HOST_LIBRARY_MADE_BY), and a host loads only what its own purr built.
// Two purrs of one version (a development purr built again) are two, and so is one whose files changed under it.
static void made_by(const build *b, char out[96])
{
    if (b->made_by_cached[0]) {
        snprintf(out, 96, "%s", b->made_by_cached);
        return;
    }
    // purr itself as it was when this process first asked: one replaced on disk under a running purr is still the
    // old program here, and the purr started from the new file is another
    static uint64_t self;
    static bool stamped;
    if (!stamped) {
        char *purr = sys_exe_path();
        self = hash_file(0xCBF29CE484222325ull, purr);
        free(purr);
        stamped = true;
    }
    uint64_t h = (hash_text(0xCBF29CE484222325ull, PURR_VERSION) ^ self) * 0x100000001B3ull;
    h = hash_file(h, b->compiler); // clang where purr hasn't it built in
    h = (h ^ header_stamp(b->include)) * 0x100000001B3ull;
    char *engine_src = path_join(b->root, "src/engine/");
    uint64_t sources = header_stamp(engine_src);
    folder_find(engine_src, ".c", made_by_file, &sources);
    free(engine_src);
    h = (h ^ sources) * 0x100000001B3ull;
    char *lib_dir = path_join(b->root, native_lib_dir(b->opts));
    char *platform_lib = path_join(lib_dir, "libpurr_platform.a");
    free(lib_dir);
    h = hash_file(h, platform_lib);
    free(platform_lib);
    snprintf(out, 96, "%.60s (%016llx)", PURR_VERSION, (unsigned long long)h);
}

static bool write_if_changed(const char *path, const char *text, size_t size);

// The game's pack as the last generate left it, into the run's folder as the
// next pack-<n>, which the host loads (platform/src/reload.c). Nothing for a
// game with no assets, nor when the pack is the one the last pack-<n> was made
// of: purrc leaves its file alone when it comes out the same, and a big game's
// is over a gigabyte to copy, and for the running game to load again.
static bool write_pack(run *r)
{
    char *from = pack_of(r->gen);
    const uint64_t stamp = sys_file_stamp(from);
    if (!stamp || (r->packs && stamp == r->pack_stamp)) {
        free(from);
        return true;
    }
    char name[32];
    snprintf(name, sizeof name, "pack-%u", (unsigned)(r->packs + 1u));
    char *to = path_join(r->dir, name);
    // Under another name until it's whole: the host loads a pack-<n> as soon as it's there
    char *fresh = format("%s.tmp", to, NULL);
    const bool ok = sys_copy_file(from, fresh) && sys_rename(fresh, to);
    if (ok) {
        r->packs++;
        r->pack_stamp = stamp;
    } else {
        say_cant_write(to);
        sys_remove(fresh);
    }
    free(fresh);
    free(to);
    free(from);
    return ok;
}

static void stamp_file(void *user, const char *path);

static void stamp_asset_file(void *user, const char *path, const unsigned long long size)
{
    (void)size;
    stamp_file(user, path);
}

static void stamp_file(void *user, const char *path);

// Changes whenever a file the game's assets name does, or one comes or goes
// in a folder a glob names: the paths the last generate listed. And whenever
// one of the game's .tweaks files does, or one comes or goes (tweaks.c): a new
// one is read as the game's next values are worked out.
// The game's .tweaks files, in its folder and the folders in it: one made or removed changes it, as an edit does
static uint64_t tweaks_stamp(const build *b)
{
    uint64_t h = 0;
    char *dir = path_join(b->folder, "");
    find_source(b->unity_sources_index, dir, ".tweaks", stamp_file, &h);
    free(dir);
    return h;
}

static uint64_t asset_stamp(const build *b)
{
    return stamp_assets(b->info.asset_paths, b->info.asset_count) ^ tweaks_stamp(b);
}

// The same for the `count` paths a generate listed (game_info.asset_paths): a folder's ends in a slash.
// (Each file's stamp is asked of the system on a thread of its own turn: a big game names a thousand, a tenth of
// a second one after another, and a build asks before it generates and after. The stamp is what one thread makes.)
typedef struct asset_stamps {
    char *const *paths;
    uint64_t *stamps;
} asset_stamps;

static void asset_stamp_work(void *context, const uint32_t i)
{
    const asset_stamps *a = context;
    const char *path = a->paths[i];
    if (!(path[0] && path[strlen(path) - 1] == '/')) a->stamps[i] = sys_file_stamp(path);
}

static uint64_t stamp_assets(char *const *paths, const int count)
{
    uint64_t h = 0xCBF29CE484222325ull;
    asset_stamps a = {paths, calloc((size_t)count + 1u, sizeof *a.stamps)};
    if (!a.stamps) abort();
    build_threads_each((uint32_t)count, 0u, asset_stamp_work, &a);
    for (int i = 0; i < count; i++) {
        const char *path = paths[i];
        if (path[0] && path[strlen(path) - 1] == '/') {
            folder_find_files(path, stamp_asset_file, &h);
            continue;
        }
        for (const char *c = path; *c; c++) h = (h ^ (uint8_t)*c) * 0x100000001B3ull; // As stamp_file
        h = (h ^ a.stamps[i]) * 0x100000001B3ull;
    }
    free(a.stamps);
    return h;
}

// A file an asset names changed: the game's C stands, and its pack is made
// again, which the running game loads: a saved image is in it at once.
static void repack(run *r)
{
    if (generate(&r->b, r->gen, true, NULL)) write_pack(r);
    else say_info("the game keeps its current assets");
}

static char *build_path(const run *r, const uint32_t n, const char *suffix)
{
    char name[64];
    snprintf(name, sizeof name, "game-%u%s", (unsigned)n, suffix);
    return path_join(r->dir, name);
}

// Builds the game's next library (or web program), game-<builds + 1>, linked
// to another name and renamed once it's whole: the host (or the page) takes
// it as soon as it's there, and says what it did with it. A run's first in
// its watch-<n> folder (open_run), which nothing takes before the run starts
// the host or serves the page, links in place, and only when the last run
// there didn't leave the same one. False after saying what's wrong.
static bool build_library_work(run *r)
{
    embed_host_build embed = {0};
    if (r->embed_host && !prepare_embed_host(r, &embed)) {
        free_embed_host(&embed);
        return false;
    }
    compiles list = {0};
    free(r->b.early_object);
    r->b.early_object = path_join(r->dir, "game.o");
    if (embed.needed) queue_embed_host(&r->b, &list, &embed);
    double step = generation_clock();
    if (!generate(&r->b, r->gen, true, &list)) {
        free_embed_host(&embed);
        return false;
    }
    const char *suffix = r->web ? ".wasm" : library_suffix(r->b.opts);
    char *game_c = path_join(r->gen, "game.c");
    char *library_c = path_join(r->gen, r->web ? "main.c" : "library.c");
    file_list objects = {0};
    add_file(&objects, path_join(r->dir, "game.o"));
    add_file(&objects, path_join(r->dir, r->web ? "main.o" : "library.o"));
    c_side c = {0};
    file_list host_objects = {0};
    generation_time("generate", step);
    step = generation_clock();
    bool ok = queue_game(&r->b, &list, r->gen, game_c, library_c, &objects, &c);
    if (ok && r->host) ok = queue_host(r, &list, &host_objects);
    generation_time("what to compile", step);
    step = generation_clock();
    if (ok) ok = run_compiles(&r->b, &list) && find_libraries(&r->b, &c);
    else free_compiles(&list);
    if (ok && embed.needed) {
        ok = start_embed_host_link(r, &embed);
        if (ok && r->b.jobs < 2) ok = finish_embed_host_link(&embed);
    }
    if (ok) copy_dynamic(&c, r->dir); // Next to the host, which loads the game's library
    free_files(&r->beside);
    for (int i = 0; ok && i < c.dynamic.count; i++) add_file(&r->beside, path_base(c.dynamic.items[i]));
    const uint32_t n = r->builds + 1u;
    const bool in_place = n == 1 && r->watch_folder;
    char *linked = build_path(r, n, in_place ? suffix : ".tmp");
    char *pdb = build_path(r, n, ".pdb");
    char *library = build_path(r, n, suffix);
    // The newest again (a build that only wrote other files anew) is no build to take in: the newest stands
    char *newest = build_path(r, in_place ? n : r->builds, suffix), *newest_pdb = build_path(r, in_place ? n : r->builds, ".pdb");
    generation_time("compile", step);
    step = generation_clock();
    kept_link kept = {in_place ? format("%s.stamp", linked, NULL) : path_join(r->dir, "linked"), newest, newest_pdb, false};
    ok = ok && link_objects(&r->b, &objects, &c, linked, !r->web, r->b.opts->distribution || r->web ? NULL : pdb, &kept);
    if (embed.linker) ok = finish_embed_host_link(&embed) && ok;
    free_embed_host(&embed);
    if (ok && r->host) {
        kept_link host = {format("%s.stamp", r->host, NULL), r->host, NULL, false};
        ok = link_objects(&r->b, &host_objects, NULL, r->host, false, NULL, &host);
        free(host.stamp_path);
    }
    free_game_c(&c);
    generation_time("link", step);
    const bool stands = kept.same && !in_place;
    if (ok && !in_place && !stands && !sys_rename(linked, library)) {
        say_cant_write(library);
        ok = false;
    }
    if (ok && !r->web && !stands) ok = place_debug_views(&r->b, library, "game", false); // Each build's own natvis is in its .pdb
    if (ok) ok = write_pack(r);
    if (ok && !stands) {
        r->builds = n;
        // The one before the last is done with; if the host still has it, it
        // stays until the run ends.
        if (n > 2) {
            char *old = build_path(r, n - 2u, suffix);
            char *old_pdb = build_path(r, n - 2u, ".pdb");
            sys_remove(old);
            sys_remove(old_pdb);
            free(old);
            free(old_pdb);
        }
    }
    free(game_c);
    free(library_c);
    free_files(&objects);
    free_files(&host_objects);
    free(kept.stamp_path);
    free(newest);
    free(newest_pdb);
    free(linked);
    free(pdb);
    free(library);
    return ok;
}

static bool build_library(run *r)
{
    const bool own_feedback = begin_build_feedback();
    const bool ok = build_library_work(r);
    if (own_feedback) end_build_feedback(ok);
    return ok;
}

// The host: purr/host.h's loop, reloading the libraries in the run's folder.
static bool queue_host(run *r, compiles *list, file_list *objects)
{
    char title[600];
    char dir[2048];
    title_field(title, sizeof title, r->b.opts, r->b.name);
    c_string(dir, sizeof dir, r->dir);
    char text[4096];
    snprintf(text, sizeof text,
             "// Generated by purr. Do not edit.\n"
             "#include \"purr/host.h\"\n"
             "\n"
             "int main(int argc, char **argv)\n"
             "{\n"
             "    purr_host_run_library(&(purr_run_desc){%s, .argc = argc, .argv = argv, .made_by = \"%s\"},\n"
             "                          \"%s\");\n"
             "}\n",
             title, r->made_by, dir);
    char *host_c = path_join(r->gen, "host.c");
    add_file(objects, path_join(r->dir, "host.o"));
    // Compiled again only when it changed, or what it's compiled with: the run's folder keeps it (clear_run_entry)
    char *flags = stamp_of(&r->b, C_GAME, false);
    const uint64_t h = hash_text(hash_text(hash_text(0xCBF29CE484222325ull, flags), host_c), text);
    free(flags);
    bool ok = sys_write_text(host_c, text);
    if (ok) queue_unless_stamped(&r->b, list, host_c, objects->items[0], NULL, h, false, false, false, false);
    free(host_c);
    return ok;
}

// What the host loads from each library (see purr/host.h): the game, with its
// data layout.
static bool write_library(run *r)
{
    made_by(&r->b, r->made_by);
    char *path = path_join(r->gen, "library.c");
    char text[2048];
    snprintf(text, sizeof text,
             "// Generated by purr. Do not edit.\n"
             "#include \"game.h\"\n"
             "#include \"purr/run.h\"\n"
             "\n"
             "extern const purr_layout purr_game_layout;\n"
             "\n"
             "PURR_HOST_EXPORT const purr_host_game *purr_host_library(void)\n"
             "{\n"
             "    static purr_host_game game;\n"
             "    game = purr_host_game_api;\n"
             "    game.layout = &purr_game_layout;\n"
             "    return &game;\n"
             "}\n"
             "\n"
             "// How this build lays out what the host reads the game through\n"
             "PURR_HOST_EXPORT uint64_t purr_host_library_shape(void)\n"
             "{\n"
             "    return PURR_HOST_SHAPE;\n"
             "}\n"
             "\n"
             "// Which purr built it: the host that loads it was built by the same\n"
             "PURR_HOST_EXPORT const char *purr_host_library_made_by(void)\n"
             "{\n"
             "    return \"%s\";\n"
             "}\n",
             r->made_by);
    const bool ok = write_if_changed(path, text, strlen(text));
    free(path);
    return ok;
}

// The watched game built again, unless purr's installation changed since the run's host was built (purr installed
// again, or a development purr built again, while the game runs): a build made of the files as they are now
// is another purr's, which the host wouldn't load, and the host can't be built again while it runs.
static bool run_build(run *r)
{
    char now[96];
    made_by(&r->b, now);
    if (strcmp(now, r->made_by) != 0) {
        say_error("purr changed from %s to %s during this run, so the game can't reload\n"
                  "  = note: stop this run and start `purr run` again",
                r->made_by, now);
        return false;
    }
    return build_library(r);
}

// Removes the folders of runs whose purr has ended without cleaning up.
static void remove_ended_run(void *user, const char *name, const bool is_dir)
{
    const char *runs = user;
    char *end = NULL;
    const unsigned long pid = strtoul(name, &end, 10);
    if (!is_dir || end == name || *end || sys_process_alive((uint32_t)pid)) return;
    char *path = path_join(runs, name);
    sys_remove_tree(path);
    free(path);
}

static void stamp_file(void *user, const char *path)
{
    uint64_t *h = user;
    for (const char *p = path; *p; p++) *h = (*h ^ (uint8_t)*p) * 0x100000001B3ull;
    *h = (*h ^ sys_file_stamp(path)) * 0x100000001B3ull;
}

// Stamps the .purr files in `folder`, its C, headers and libraries, what its C
// includes from elsewhere, and its purr.packages.
static void stamp_folder(uint64_t *h, const char *folder, const file_list *index, const bool purrs_own)
{
    char *dir = path_join(folder, "");
    for (int i = 0; game_extensions[i]; i++) find_source(index, dir, game_extensions[i], stamp_file, h);
    char *packages = path_join(dir, PACKAGES_FILE);
    stamp_file(h, packages);
    free(packages);
    if (packages_unity_assets(dir)) folder_find(dir, PACKAGES_FILE, stamp_file, h); // A package folder made in it
    free(dir);
    file_list others = own_files_of(folder, c_side_extensions);
    for (int i = 0; i < others.count; i++) stamp_file(h, others.items[i]);
    free_files(&others);
    if (!purrs_own) *h = hash_c_outside(*h, folder, c_side_extensions);
}

// Changes whenever one of the game's .purr files does, or its C, headers and
// libraries, or one comes or goes; or its purr.packages, or the files of a
// package in a folder on this machine, or of one that comes with purr. Those
// from git, at their commits, never change.
static uint64_t game_stamp(const build *b)
{
    uint64_t h = 0xCBF29CE484222325ull;
    if (b->opts->project_packages) {
        char *manifest = path_join(b->opts->project_packages, PACKAGES_FILE);
        stamp_file(&h, manifest);
        free(manifest);
    }
    stamp_folder(&h, b->folder, b->unity_sources_index, false);
    if (b->opts->unity_assets) h = (h ^ unity_assets_stamp(b->opts->unity_assets)) * 0x100000001B3ull;
    // The game's C# as Unity's compile lowered it, which no asset import tells of: one small folder
    if (b->opts->unity_assets) h = (h ^ unity_csharp_stamp(b->opts->unity_assets)) * 0x100000001B3ull;
    // ...and the meshes the editor exported, which a bake reads where it reads a MeshCollider (unity_meshes.inc)
    if (b->opts->unity_assets) h = (h ^ unity_meshes_stamp(b->opts->unity_assets)) * 0x100000001B3ull;
    for (int p = 0; p < b->packages.count; p++) {
        const package_line *line = b->packages.items[p].line;
        if (line->local || line->builtin) stamp_folder(&h, b->packages.items[p].folder, NULL, line->builtin);
    }
    return h;
}

// A change is built once the files have stayed the same this long, as
// editors can save in steps.
#define SETTLE_MS 200

typedef struct run_folder {
    const char *dir;
    bool busy; // Something in it couldn't go: a program of a run that ended without its purr is still using it
} run_folder;

// Whether `path` + `suffix` + ".stamp" is there.
static bool stamped(const char *path, const size_t len, const char *suffix)
{
    char *stamp = malloc(len + strlen(suffix) + sizeof ".stamp");
    if (!stamp) abort();
    snprintf(stamp, len + strlen(suffix) + sizeof ".stamp", "%.*s%s.stamp", (int)len, path, suffix);
    const bool there = sys_exists(stamp);
    free(stamp);
    return there;
}

// Removes what a watching run made in its folder but its generated files and
// what was made of them with a stamp, objects and links (queue_unless_stamped,
// link_objects): the next run there makes them from the same paths, so what
// hasn't changed since isn't made again.
static void clear_run_entry(void *user, const char *name, const bool is_dir)
{
    run_folder *folder = user;
    char *path = path_join(folder->dir, name);
    const size_t n = strlen(path);
    const bool kept = is_dir ? strcmp(name, "gen") == 0
                             : (n > 6 && strcmp(path + n - 6, ".stamp") == 0) || stamped(path, n, "")
                                   || (n > 4 && strcmp(path + n - 4, ".pdb") == 0
                                       && (stamped(path, n - 4, EXE_SUFFIX) || stamped(path, n - 4, LIBRARY_SUFFIX)));
    if (!kept && !sys_remove_tree(path)) folder->busy = true;
    free(path);
}

// This run's folder, after removing those of runs that ended. A watching run
// takes the first watch-<n> no other run has, as it was left; a run that ends
// by itself the first once-<n>, with everything the last run there built (its
// program, and its pack, which a big game's run would otherwise copy each
// time); and a run that finds none free, one named for purr's process ID, made
// anew.
static void open_run(run *r, const bool watching)
{
    char *runs = path_join(r->b.cache, "run");
    sys_mkdirs(runs);
    sys_list(runs, remove_ended_run, (void *)runs);
    // A folder is a run's while its purr has <name>.lock, which the system lets go of however purr ends
    for (unsigned n = 1; !r->dir && n <= 64; n++) {
        char name[32];
        snprintf(name, sizeof name, "%s-%u", watching ? "watch" : "once", n);
        char *dir = path_join(runs, name);
        char *lock = format("%s.lock", dir, NULL);
        run_folder folder = {dir, false};
        if (!sys_lock_file(lock)) folder.busy = true; // Kept until purr ends
        else if (watching) sys_list(dir, clear_run_entry, &folder);
        else {
            // Its program still running, of a run that ended without its purr: it can't be linked over
            char file[512];
            snprintf(file, sizeof file, "%s%s", r->b.name, EXE_SUFFIX);
            char *program = path_join(dir, file);
            FILE *written = sys_exists(program) ? fopen(program, "r+b") : NULL;
            if (written) fclose(written);
            else if (sys_exists(program)) folder.busy = true;
            free(program);
        }
        if (folder.busy) free(dir);
        else r->dir = dir;
        free(lock);
    }
    r->watch_folder = watching && r->dir != NULL;
    r->kept_folder = !watching && r->dir != NULL;
    if (!r->dir) {
        char pid[32];
        snprintf(pid, sizeof pid, "%u", (unsigned)sys_pid());
        r->dir = path_join(runs, pid);
        sys_remove_tree(r->dir); // A run that ended with the same process ID
    }
    r->gen = path_join(r->dir, "gen");
    sys_mkdirs(r->gen);
    free(runs);
}

// Removes what the run made for itself alone, as it ends.
static void close_run(const run *r)
{
    run_folder folder = {r->dir, false};
    if (r->watch_folder) sys_list(r->dir, clear_run_entry, &folder);
    else sys_remove_tree(r->dir);
}

int purr_run_native(const char *root, const build_options *opts, const char *const *game_args)
{
    run r = {0};
    if (!build_setup(&r.b, root, opts, false)) return 1;
    open_run(&r, false);
    char file[512];
    snprintf(file, sizeof file, "%s%s", r.b.name, EXE_SUFFIX);
    char *output = path_join(r.dir, file);
    build_options standalone = *opts;
    standalone.output = output; // Another run never links over this one's executable
    standalone.keep_output = r.kept_folder;
    standalone.run_pack = true;
    char *program = purr_build(root, &standalone);
    int code = 1;
    if (program) {
        args a = {0};
        arg(&a, program);
        for (int i = 0; game_args[i]; i++) arg(&a, game_args[i]);
        build_step("starting game");
        code = sys_run(a.items, r.b.folder, false);
        if (code < 0) say_error("couldn't start %s", program);
        free(a.items);
    }
    if (!r.kept_folder) sys_remove_tree(r.dir); // A once-<n> folder keeps its program and pack for the next run
    free(output);
    free(program);
    return code < 0 ? 1 : code;
}

// Whether a line typed into purr's terminal asks to start the game over,
// saying so either way.
static bool typed_restart(void)
{
    char line[64];
    if (!sys_typed_line(line, sizeof line)) return false;
    const bool restart = strcmp(line, "r") == 0;
    if (restart) say_done("restarted");
    else if (line[0]) say_done("type r and press Enter to restart the game");
    fflush(stdout);
    return restart;
}

static int run_reloading(const char *root, const build_options *opts, const char *const *game_args)
{
    run r = {0};
    if (!build_setup(&r.b, root, opts, true)) return 1;
    open_run(&r, true);

    char file[512];
    snprintf(file, sizeof file, "%s%s", r.b.name, EXE_SUFFIX);
    char *program = path_join(r.dir, file);
    r.host = program;
    if (!write_library(&r) || !build_library(&r)) return 1;
    r.host = NULL;

    args a = {0};
    arg(&a, program);
    for (int i = 0; game_args[i]; i++) arg(&a, game_args[i]);
    build_step("starting game");
    end_build_feedback(true);
    sys_process *game = sys_start(a.items, r.b.folder);
    free(a.items);
    if (!game) {
        say_error("couldn't start %s", program);
        return 1;
    }
    int code = 0;
    say_done("save to reload; r + Enter to restart; Ctrl+C to stop");
    fflush(stdout);
    sys_read_lines();

    uint64_t stamp = game_stamp(&r.b);
    uint64_t assets = asset_stamp(&r.b);
    int64_t changed_at = -1, assets_changed_at = -1;
    while (!sys_wait(game, 250, &code)) {
        if (typed_restart()) {
            char *restart = path_join(r.dir, "restart");
            sys_write_text(restart, "");
            free(restart);
        }
        const uint64_t now = game_stamp(&r.b);
        if (now != stamp) {
            stamp = now;
            changed_at = sys_now_ms();
            continue;
        }
        const uint64_t assets_now = asset_stamp(&r.b);
        if (assets_now != assets) {
            assets = assets_now;
            assets_changed_at = sys_now_ms();
            continue;
        }
        if (changed_at >= 0 && sys_now_ms() - changed_at >= SETTLE_MS) {
            changed_at = -1;
            assets_changed_at = -1; // A build brings the pack as the files are now
            if (!run_build(&r)) say_info("the game keeps running its last build");
        } else if (assets_changed_at >= 0 && sys_now_ms() - assets_changed_at >= SETTLE_MS) {
            assets_changed_at = -1;
            if (r.b.info.assets_affect_match) {
                if (!run_build(&r)) say_info("the game keeps running its last build");
            } else {
                repack(&r);
            }
        }
    }
    close_run(&r);
    return code;
}

int purr_run_reloading(const char *root, const build_options *opts, const char *const *game_args)
{
    begin_build_feedback();
    const int code = run_reloading(root, opts, game_args);
    end_build_feedback(code == 0);
    return code;
}

// ---------------------------------------------------------------------------
// `purr unity`: the game for Unity's Purr package (unity/dev.purrnet.cheetah), which
// runs it inside the editor through purr/embed.h. Into the folder it's given
// (the project's Library/Purr) go the host Unity loads, purr_embed, once, then
// the game's libraries and packs, as purr run writes them for its host.

static const char *embed_library(const build_options *opts)
{
    return for_windows(opts) ? "purr_embed.dll" : for_macos(opts) ? "libpurr_embed.dylib" : "libpurr_embed.so";
}

// What purr/embed.h's host gives the program that loads it: every function the header declares, in its order, but
// purr_embed_made_by, which the host calls itself as it's loaded (build_embed_host)
static const char *const embed_exports[] = {
    // <embed_api exports>
    "purr_embed_abi", "purr_embed_create", "purr_embed_destroy", "purr_embed_frame", "purr_embed_frame_begin",
    "purr_embed_frame_ready", "purr_embed_player_camera", "purr_embed_status_of", "purr_embed_view",
    "purr_embed_view_want", "purr_embed_view_again", "purr_embed_hear_again", "purr_embed_view_more",
    "purr_embed_inspect", "purr_embed_late_views", "purr_embed_view_pass", "purr_embed_view_passes",
    "purr_embed_view_verified", "purr_embed_schema", "purr_embed_log_next", "purr_embed_problems",
    "purr_embed_built_by", "purr_embed_reload_check", "purr_embed_edits_next", "purr_embed_edits_take",
    "purr_embed_carry", "purr_embed_carried", "purr_embed_input_kept", "purr_embed_input_again",
    "purr_embed_console", "purr_embed_command", "purr_embed_host_command", "purr_embed_refused",
    "purr_embed_opening", "purr_embed_opening_take", "purr_embed_local_object", "purr_embed_local_value",
    "purr_embed_local_field", "purr_embed_read_local_field", "purr_embed_workers_create",
    "purr_embed_workers_frame", "purr_embed_work", "purr_embed_work_again", "purr_embed_work_result",
    "purr_embed_work_next", "purr_embed_work_end", "purr_embed_work_priority", "purr_embed_request",
    "purr_embed_session_next", "purr_embed_player_at", "purr_embed_packet_type", "purr_embed_hear_packets",
    "purr_embed_send_packet", "purr_embed_packet_next", "purr_embed_words", "purr_embed_travel_of",
    "purr_embed_travel_keep", "purr_embed_pause", "purr_embed_step", "purr_embed_show", "purr_embed_continue",
    "purr_embed_match_field", "purr_embed_recording", "purr_embed_replay", "purr_embed_replay_end",
    "purr_embed_checkpoint_save", "purr_embed_checkpoint_go", "purr_embed_checkpoint_save_bytes",
    "purr_embed_checkpoint_load_bytes", "purr_embed_background", "purr_embed_profile", "purr_embed_profile_window",
    "purr_embed_profile_clear", "purr_embed_profile_of", "purr_embed_desync_check",
    "purr_embed_correction_smoothing", "purr_embed_network_supply", "purr_embed_tick_rate", "purr_embed_timeout",
    "purr_embed_late_join", "purr_embed_network_says_lost", "purr_embed_network_reliable",
    "purr_embed_network_takes_codes", "purr_embed_consensus_room", "purr_embed_consensus_roster",
    "purr_embed_consensus_registers", "purr_embed_consensus_unregistered", "purr_embed_consensus_registered",
    "purr_embed_consensus_refusal", "purr_embed_network_of", "purr_embed_network_address",
    "purr_embed_network_peer", "purr_embed_network_failed", "purr_embed_network_place", "purr_embed_network_self",
    "purr_embed_network_in", "purr_embed_network_out", "purr_embed_authenticates", "purr_embed_proof_wanted",
    "purr_embed_prove", "purr_embed_prove_failed", "purr_embed_check_next", "purr_embed_check_answer",
    // </embed_api>
    NULL};

typedef struct numbered {
    const char *prefix, *suffix;
    uint32_t most;
} numbered;

static void count_numbered(void *user, const char *name, const bool is_dir)
{
    numbered *n = user;
    const size_t size = strlen(name), prefix = strlen(n->prefix), suffix = strlen(n->suffix);
    if (is_dir || size <= prefix + suffix || strncmp(name, n->prefix, prefix) != 0 || strcmp(name + size - suffix, n->suffix) != 0) return;
    uint64_t value = 0;
    size_t i = prefix;
    for (; i < size - suffix && name[i] >= '0' && name[i] <= '9' && value <= UINT32_MAX; i++) value = value * 10u + (uint64_t)(name[i] - '0');
    if (i == size - suffix && value > n->most && value <= UINT32_MAX) n->most = (uint32_t)value;
}

// The highest n of a `<prefix><n><suffix>` in `dir`, or 0: where its numbers go on from.
static uint32_t highest_numbered(const char *dir, const char *prefix, const char *suffix)
{
    numbered n = {prefix, suffix, 0};
    sys_list(dir, count_numbered, &n);
    return n.most;
}

// What each library loads the game through: purr/run.h's table, with what --embed generated and the layout, and
// which purr built it, as it is now (`r->made_by`). Written only where it changes: a build compiles what did.
static bool write_unity_library(run *r)
{
    made_by(&r->b, r->made_by);
    char *path = path_join(r->gen, "library.c");
    char text[2048];
    snprintf(text, sizeof text,
             "// Generated by purr. Do not edit.\n"
             "#define PURR_HAS_EMBED 1 // purr/run.h's table has purr_game_embed and the layout\n"
             "#include \"game.h\"\n"
             "#include \"purr/run.h\"\n"
             "\n"
             "PURR_HOST_EXPORT const purr_host_game *purr_host_library(void)\n"
             "{\n"
             "    return &purr_host_game_api;\n"
             "}\n"
             "\n"
             "// How this build lays out what the host reads the game through\n"
             "PURR_HOST_EXPORT uint64_t purr_host_library_shape(void)\n"
             "{\n"
             "    return PURR_HOST_SHAPE;\n"
             "}\n"
             "\n"
             "// Which purr built it: the host that loads it was built by the same\n"
             "PURR_HOST_EXPORT const char *purr_host_library_made_by(void)\n"
             "{\n"
             "    return \"%s\";\n"
             "}\n"
             "\n"
             "// The schema, for purr to write beside the build: what Unity's package binds the game by\n"
             "PURR_HOST_EXPORT uint32_t purr_unity_schema(char *out, uint32_t capacity)\n"
             "{\n"
             "    return purr_game_embed.schema(out, capacity);\n"
             "}\n",
             r->made_by);
    const bool ok = write_if_changed(path, text, strlen(text));
    free(path);
    return ok;
}

static void free_embed_host(embed_host_build *h)
{
    free(h->library);
    free(h->stamp_path);
    free(h->source);
    free(h->object);
    free(h->linked);
    *h = (embed_host_build){0};
}

// Prepares purr_embed for compilation/linking if missing or stale (installation, flags, or dev mode changed).
// Skipped when purr_embed is already on disk with a matching installation and flags stamp.
static bool prepare_embed_host(run *r, embed_host_build *h)
{
    *h = (embed_host_build){0};
    char *library = path_join(r->dir, embed_library(r->b.opts));
    char *stamp_path = path_join(r->dir, "purr_embed.stamp");
    char *host_flags = stamp_of(&r->b, C_GAME, false);
    char *engine_flags = stamp_of(&r->b, C_ENGINE, false);
    uint64_t hash = hash_text(0xCBF29CE484222325ull, r->made_by);
    hash = hash_text(hash, host_flags);
    hash = hash_text(hash, engine_flags);
    hash = hash_text(hash, library);
    hash = hash_text(hash, r->b.opts->dev ? "console" : "");
    free(host_flags);
    free(engine_flags);
    const uint64_t lib_stamp = sys_file_stamp(library);
    if (lib_stamp) {
        char expected[64];
        snprintf(expected, sizeof expected, "%016llx %016llx\n", (unsigned long long)hash, (unsigned long long)lib_stamp);
        char *old = sys_read_file(stamp_path, NULL);
        const bool same = old && strcmp(old, expected) == 0;
        free(old);
        if (same) {
            free(stamp_path);
            free(library);
            return true;
        }
    }
    sys_remove(stamp_path);
    char *source = path_join(r->gen, "embed_host.c");
    char *object = path_join(r->dir, "embed_host.o");
    char text[1024];
    snprintf(text, sizeof text,
             "// Generated by purr. Do not edit. The host is the platform layer's purr/embed.h\n"
             "#include \"purr/embed.h\"\n"
             "\n"
             "// Which purr built this host, said as it's loaded: a game's library another purr built isn't loaded\n"
             "__attribute__((constructor)) static void made_by(void)\n"
             "{\n"
             "    purr_embed_made_by(\"%s\");\n"
             "}\n",
             r->made_by);
    const bool ok = write_if_changed(source, text, strlen(text));
    if (!ok) {
        free(library);
        free(stamp_path);
        free(source);
        free(object);
        return false;
    }
    *h = (embed_host_build){.needed = true, .library = library, .stamp_path = stamp_path,
                            .source = source, .object = object, .hash = hash};
    return true;
}

static void queue_embed_host(const build *b, compiles *list, const embed_host_build *h)
{
    if (!h || !h->needed) return;
    compile_job *job = queue_compile(list, b, h->source, h->object, NULL, false);
    job->size = sys_file_size(h->source);
}

// The two libraries use the same finished objects. Start the host linker first
// and collect its diagnostics on the calling thread, even if the game link fails.
static bool start_embed_host_link(run *r, embed_host_build *h)
{
    h->linked = format("%s.tmp", h->library, NULL);
    char *exports = path_join(r->gen, "purr_embed.def");
    char *lib_dir = path_join(r->b.root, native_lib_dir(r->b.opts));
    char *platform_lib = format("%s/lib%s.a", lib_dir, "purr_platform");
    args a = {0};
    file_list keep = {0};
    bool ok = true;
    arg_compiler(&a, r->b.compiler);
    if (build_target.flag) {
        arg(&a, build_target.flag);
        arg(&a, build_target.sysroot_flag);
    }
    if (r->b.universal) arg_list(&a, universal_cpus);
    arg(&a, "-shared");
    arg(&a, h->object);
    link_object_list(&a, &r->b.engine, false, true);
    arg(&a, platform_lib);
    if (for_windows(r->b.opts)) { // A MinGW DLL exports what a module definition file lists
        char *def = format("%s\n", "EXPORTS", NULL);
        for (int i = 0; embed_exports[i]; i++) {
            if (!r->b.opts->dev && !strcmp(embed_exports[i], "purr_embed_console")) continue;
            char *longer = format("%s    %s\n", def, embed_exports[i]);
            free(def);
            def = longer;
        }
        ok = write_if_changed(exports, def, strlen(def));
        free(def);
        arg(&a, exports);
    }
    // Each from the platform layer's library, which links only what's asked for
    for (int i = 0; embed_exports[i]; i++) {
        if (!r->b.opts->dev && !strcmp(embed_exports[i], "purr_embed_console")) continue;
        char *flag = format(for_macos(r->b.opts) ? "-Wl,-u,_%s" : "-Wl,-u,%s", embed_exports[i], NULL);
        add_file(&keep, flag);
        free(flag);
    }
    for (int i = 0; i < keep.count; i++) arg(&a, keep.items[i]);
    arg(&a, "-o");
    arg(&a, h->linked);
    build_flags(&a, r->b.opts, C_GAME);
#ifdef PURR_EMBEDDED_CLANG
    arg(&a, "-fuse-ld=lld");
#else
    if (build_target.flag) arg(&a, "-fuse-ld=lld");
#endif
#ifdef __APPLE__
    if (for_macos(r->b.opts) && !getenv("MACOSX_DEPLOYMENT_TARGET")) arg(&a, MACOS_OLDEST);
#endif
    if (for_linux(r->b.opts)) arg(&a, "-Wl,--no-undefined");
    arg_list(&a, libs_of(r->b.opts));
    if (build_target.flag) {
        arg(&a, "-nodefaultlibs");
        if (for_linux(r->b.opts)) arg(&a, "-lc");
        arg(&a, build_target.builtins);
    }
    if (ok) {
        h->linker = sys_start_kept(a.items);
        if (!h->linker) say_error("couldn't start %s; check that the compiler exists and can run", r->b.compiler);
    }
    free(a.items);
    free_files(&keep);
    free(exports);
    free(lib_dir);
    free(platform_lib);
    return h->linker != NULL;
}

static bool finish_embed_host_link(embed_host_build *h)
{
    int code = -1;
    char *text = NULL;
    const bool waited = sys_wait_any(&h->linker, 1, &code, &text) >= 0;
    if (!waited) {
        sys_kill(h->linker);
        say_error("the system couldn't wait for the host linker");
    }
    h->linker = NULL;
    if (text) {
        say_output(text);
        if (code > 0) explain_cpp_link(text);
    }
    if (waited && code != 0) explain_silence("linking", path_base(h->library), "the linker", code, text);
    free(text);
    if (code != 0) return false;
    if (!sys_replace(h->linked, h->library)) {
        say_error("can't write %s because another program has it open; close that program (a debugger "
                  "or file viewer) and build again", h->library);
        return false;
    }
    const uint64_t stamp = sys_file_stamp(h->library);
    if (stamp) {
        char record[64];
        snprintf(record, sizeof record, "%016llx %016llx\n", (unsigned long long)h->hash, (unsigned long long)stamp);
        sys_write_text(h->stamp_path, record);
    }
    return true;
}

// Writes `text` to `path` unless it holds it already: Unity, and purr, compile again for what changes.
static bool write_if_changed(const char *path, const char *text, const size_t size)
{
    size_t had = 0;
    char *old = sys_read_file(path, &had);
    const bool same = old && had == size && memcmp(old, text, size) == 0;
    free(old);
    return same || sys_write_file(path, text, size);
}

// ---------------------------------------------------------------------------
// The game as a player has it, where that's another game than the editor's
//
// The editor's game is built with DEBUG and a player's without, so a game whose data differs between the two (a
// field inside #if DEBUG) is laid out otherwise in a player. Its C# in the project goes into the player too, and
// has to read that layout there. So where the two differ, purr also builds the game as a player has it, for its
// schema alone, and writes the game's C# for both: each file's text for the editor inside #if UNITY_EDITOR and
// the player's after its #else, which Unity compiles one of.

// Whether a file of the game's says DEBUG anywhere: without it, the two are one game, and nothing more is asked.
static bool mentions_debug(const char *path)
{
    size_t size = 0;
    char *text = sys_read_file(path, &size);
    const bool found = text && strstr(text, "DEBUG") != NULL;
    free(text);
    return found;
}

// The schema of the build's newest library, as it gives it (purr_unity_schema): malloc'd, NULL where it has none.
static char *read_unity_schema(const run *r, uint32_t *size)
{
    char *library_path = build_path(r, r->builds, library_suffix(r->b.opts));
    void *library = sys_library_open(library_path);
    typedef uint32_t (*schema_fn)(char *, uint32_t);
    schema_fn schema = NULL;
    void (*found)(void) = sys_library_find(library, "purr_unity_schema");
    if (found) memcpy(&schema, &found, sizeof schema);
    char *text = NULL;
    if (schema) {
        *size = schema(NULL, 0);
        text = malloc((size_t)*size + 1u);
        if (!text) abort();
        schema(text, *size + 1u);
    }
    sys_library_close(library);
    free(library_path);
    return text;
}

// The hash of a generated game's types, as 16 hex digits: false where its C has none. It is the schema's "typesHash",
// of the structs, enums, events, components and singletons the game's C# is written from (codegen.c, gen.types_hash),
// and not the game's own hash, which is another as soon as an object of a scene has another set of components. Read
// from the C, since the game it is of isn't always built: the line is in game.c, or in game_plumbing.c where the
// build's C comes in two (splits_plumbing: a debug build's, as the editor's game is).
static bool game_types_in(const char *gen, char hash[17])
{
    static const char *const files[] = {"game.c", "game_plumbing.c"};
    int n = 0;
    for (int f = 0; n != 16 && f < 2; f++) {
        char *game_c = path_join(gen, files[f]);
        size_t size = 0;
        char *text = sys_read_file(game_c, &size);
        static const char field[] = "purr_game_types_hash = 0x";
        const char *at = text ? strstr(text, field) : NULL;
        n = 0;
        if (at) {
            at += sizeof field - 1;
            for (; n < 16 && ((at[n] >= '0' && at[n] <= '9') || (at[n] >= 'A' && at[n] <= 'F') || (at[n] >= 'a' && at[n] <= 'f')); n++) {
                hash[n] = at[n] >= 'a' ? (char)(at[n] - 'a' + 'A') : at[n];
            }
        }
        free(text);
        free(game_c);
    }
    hash[n == 16 ? 16 : 0] = '\0';
    return n == 16;
}

// A build's schema as schema.json has it: with the Unity project's simulated classes (unity_identities_schema), so
// Unity's side finds the game's own class of each by name, and the package's C# is written without a component script
// for it (unity_code.h). Takes `schema`, `size` bytes of it, and gives the text to free in its place, with its size.
static char *with_identities(const run *r, char *schema, uint32_t *size)
{
    if (!r->b.opts->unity_assets) return schema;
    char *whole = unity_identities_schema(r->b.opts->unity_assets, schema, *size, size);
    free(schema);
    return whole;
}

// Sets r->player_schema (and its outline) to the schema of the game as a player has it, or to NULL where that's the
// editor's game: after the editor's build, which r->gen holds. A game that doesn't build without DEBUG gets a
// warning and none: its player build says the errors.
static void find_player_schema(run *r)
{
    free(r->player_schema);
    free(r->player_outline);
    r->player_schema = r->player_outline = NULL;
    if (!r->b.opts->unity_assets || r->b.opts->release || r->b.opts->declarations) return; // Already a player's game
    bool mentioned = false;
    for (int i = 0; !mentioned && i < r->b.sources.count; i++) mentioned = mentions_debug(r->b.sources.items[i]);
    char *packages = path_join(r->b.folder, "purr.packages");
    mentioned = mentioned || mentions_debug(packages);
    free(packages);
    if (!mentioned) return;
    if (!r->player) {
        // The same build, but for DEBUG, into a folder of its own beside the editor's
        r->player = calloc(1, sizeof *r->player);
        build_options *opts = malloc(sizeof *opts);
        const char **defines = malloc(sizeof *defines * (size_t)(r->b.opts->define_count + 1));
        if (!r->player || !opts || !defines) abort();
        *opts = *r->b.opts;
        opts->define_count = 0;
        for (int i = 0; i < r->b.opts->define_count; i++) { // DEBUG, with a value or not
            const char *d = r->b.opts->defines[i];
            if (strncmp(d, "DEBUG", 5) != 0 || (d[5] != '\0' && d[5] != '=')) defines[opts->define_count++] = d;
        }
        opts->defines = defines;
        opts->output = path_join(r->dir, "player");
        opts->watch = false;
        if (!build_setup(&r->player->b, r->b.root, opts, true)) {
            free(r->player);
            r->player = NULL;
            return;
        }
        r->player->dir = path_absolute(opts->output);
        r->player->gen = path_join(r->player->dir, "gen");
    }
    run *p = r->player;
    char ours[17], theirs[17];
    if (!sys_mkdirs(p->gen) || !generate(&p->b, p->gen, true, NULL) || !game_types_in(r->gen, ours) || !game_types_in(p->gen, theirs)) {
        say_warning("the game doesn't build without DEBUG, as a player build needs; build a player "
                    "to see the errors");
        return;
    }
    if (strcmp(ours, theirs) == 0) return; // The same types, laid out alike: one game's C# reads both
    p->builds = 0; // game-1 again each time: nothing runs it
    if (!write_unity_library(p) || !build_library(p)) {
        say_warning("the game doesn't build without DEBUG, as a player build needs; build a player "
                    "to see the errors");
        return;
    }
    uint32_t size = 0;
    r->player_schema = read_unity_schema(p, &size);
    if (r->player_schema) r->player_schema = with_identities(r, r->player_schema, &size);
    if (r->player_schema && p->b.outline) {
        const size_t n = strlen(p->b.outline) + 1;
        r->player_outline = malloc(n);
        if (!r->player_outline) abort();
        memcpy(r->player_outline, p->b.outline, n);
    }
}

// Two folders of the game's C#, the editor's game's and a player's, into the package's: a file that's the same in
// both as it is, and one that differs as both, each inside the #if Unity compiles it by. What isn't C# (the scripts'
// metas) is the editor's.
typedef struct code_merge {
    const char *editor, *player, *into, *under; // The three folders, and the folder inside them being gone through
    bool from_player;                           // Going through the player's, for what the editor's hasn't
    bool failed;
} code_merge;

static bool ends_with(const char *name, const char *suffix)
{
    const size_t n = strlen(name), s = strlen(suffix);
    return n >= s && strcmp(name + n - s, suffix) == 0;
}

static void merge_code_entry(void *user, const char *name, const bool is_dir)
{
    code_merge *m = user;
    char *relative = m->under[0] ? path_join(m->under, name) : path_join("", name);
    if (is_dir) {
        code_merge inner = *m;
        inner.under = relative;
        char *from = path_join(m->from_player ? m->player : m->editor, relative);
        char *to = path_join(m->into, relative);
        sys_mkdirs(to);
        sys_list(from, merge_code_entry, &inner);
        m->failed = m->failed || inner.failed;
        free(from);
        free(to);
        free(relative);
        return;
    }
    char *editor = path_join(m->editor, relative), *player = path_join(m->player, relative), *into = path_join(m->into, relative);
    size_t editor_size = 0, player_size = 0;
    char *a = sys_read_file(editor, &editor_size), *b = sys_read_file(player, &player_size);
    if (m->from_player && a) {
        // Done with the editor's
    } else if (!ends_with(name, ".cs")) {
        const char *text = a ? a : b;
        if (text && !write_if_changed(into, text, a ? editor_size : player_size)) m->failed = true;
    } else if (a && b && editor_size == player_size && memcmp(a, b, editor_size) == 0) {
        if (!write_if_changed(into, a, editor_size)) m->failed = true;
    } else {
        sb both = {0};
        sb_put(&both, UNITY_CODE_WORDS "// The game's data differs between the editor and a player (DEBUG), so this has C# for each.\n");
        if (a && b) {
            sb_put(&both, "#if UNITY_EDITOR\n");
            sb_putn(&both, a, editor_size);
            sb_put(&both, "#else\n");
            sb_putn(&both, b, player_size);
            sb_put(&both, "#endif\n");
        } else {
            sb_put(&both, a ? "#if UNITY_EDITOR\n" : "#if !UNITY_EDITOR\n");
            sb_putn(&both, a ? a : b, a ? editor_size : player_size);
            sb_put(&both, "#endif\n");
        }
        if (!write_if_changed(into, both.data, both.len)) m->failed = true; // The builder's text is the arena's
    }
    free(a);
    free(b);
    free(editor);
    free(player);
    free(into);
    free(relative);
}

// A component's script in the package that neither game has any more goes, with its meta
typedef struct code_sweep {
    const code_merge *m;
    const char *under;
} code_sweep;

static void sweep_code_entry(void *user, const char *name, const bool is_dir)
{
    const code_sweep *s = user;
    char *relative = path_join(s->under, name);
    char *into = path_join(s->m->into, relative);
    if (is_dir) {
        const code_sweep inner = {s->m, relative};
        sys_list(into, sweep_code_entry, (void *)&inner);
    } else {
        char *editor = path_join(s->m->editor, relative), *player = path_join(s->m->player, relative);
        if (!sys_exists(editor) && !sys_exists(player)) sys_remove(into);
        free(editor);
        free(player);
    }
    free(into);
    free(relative);
}

static bool merge_code(const char *editor, const char *player, const char *into)
{
    code_merge m = {editor, player, into, "", false, false};
    sys_list(editor, merge_code_entry, &m);
    m.from_player = true;
    sys_list(player, merge_code_entry, &m);
    const code_sweep s = {&m, "Components"};
    char *components = path_join(into, "Components");
    sys_list(components, sweep_code_entry, (void *)&s);
    free(components);
    return !m.failed;
}

// The project's Packages/dev.purrnet.cheetah.generated, an embedded package of the assembly PurrNet.Cheetah.Game: the
// game's C# made of its schema (unity_code.h: its components as PurrComponents, and its other types), each file written
// only where it changed, so Unity compiles only then. Made from the project of opts->unity_assets, as each build's
// schema changes; meant for source control, so a clone compiles before purr has built anything. What purr itself keeps
// of it is beside the build, on each machine (UNITY_RECORDS_FOLDER). False after
// saying what's wrong.
// Writes `text` to `path` atomically (via .tmp + rename) unless `path` already holds those exact bytes.
static bool write_atomic_if_changed(const char *path, const char *text, const size_t size)
{
    size_t had = 0;
    char *old = sys_read_file(path, &had);
    const bool same = old && had == size && memcmp(old, text, size) == 0;
    free(old);
    if (same) return true;
    char *written = format("%s.tmp", path, NULL);
    const bool ok = sys_write_file(written, text, size) && sys_replace(written, path);
    if (!ok) sys_remove(written);
    free(written);
    return ok;
}

static bool write_unity_wanted(const char *dir, const char *list)
{
    char *folder = path_join(dir, "meshes");
    char *path = path_join(dir, UNITY_MESHES_WANTED);
    const bool ok = sys_mkdirs(folder) && write_atomic_if_changed(path, list, strlen(list));
    if (!ok) say_cant_write(path);
    free(folder);
    free(path);
    return ok;
}

static uint64_t generated_package_stamp(const char *dir)
{
    file_list files = {0};
    char *folder = path_join(dir, "");
    static const char *const kinds[] = {".cs", ".json", ".asmdef"};
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) folder_find(folder, kinds[i], add_file, &files);
    if (files.count) qsort(files.items, (size_t)files.count, sizeof(char *), path_order);
    uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < files.count; i++) h = hash_file(h, files.items[i]);
    free_files(&files);
    free(folder);
    char *packages = path_dir(dir), *project = path_dir(packages); // ...and what's kept of it
    static const char *const records[] = {UNITY_SCHEMA_FILE, UNITY_COMPONENTS_FILE};
    for (size_t i = 0; i < sizeof records / sizeof records[0]; i++) {
        char *path = path_join(project, records[i]);
        h = hash_file(h, path);
        free(path);
    }
    free(packages);
    free(project);
    return h;
}

// Whether the generated package in `dir` is as the last build of the game itself wrote it, by this same purr: what
// that build left in the folder above, of which this one is the declarations' build (write_unity_declarations)
static bool last_build_wrote(const run *r, const char *dir)
{
    char *above = path_dir(r->dir);
    char *stamp_path = path_join(above, "package.stamp"), *by_path = path_join(above, "made-by");
    char *stamp = sys_read_file(stamp_path, NULL), *by = sys_read_file(by_path, NULL);
    char now[96], written[32];
    made_by(&r->b, now);
    snprintf(written, sizeof written, " %016llx\n", (unsigned long long)generated_package_stamp(dir));
    const char *at = stamp ? strchr(stamp, ' ') : NULL;
    const bool same = at && strcmp(at, written) == 0 && by && strcmp(by, now) == 0;
    free(by);
    free(stamp);
    free(by_path);
    free(stamp_path);
    free(above);
    return same;
}

// ...and has all the declarations declare, `was` its schema and `now` theirs
static bool declarations_written(const run *r, const char *dir, const char *was, const char *now)
{
    if (!last_build_wrote(r, dir)) return false;
    char *above = path_dir(r->dir);
    char *path = path_join(above, "outline.json");
    char *outline = sys_read_file(path, NULL); // What the last build's was written of
    const bool all = unity_code_covers(was, outline, now, r->b.outline);
    free(outline);
    free(path);
    free(above);
    return all;
}

// Unity's editor builds the game while it loads its scripts, which is a part of a refresh of its assets: a script that
// appears then is imported and left out of its assembly's, whose others don't compile without it. So purr asks before
// it writes the C#: with a file the editor names, which it removes once it neither refreshes nor compiles.
static void ask_to_write(void)
{
    const char *path = sys_env("PURR_ASKS_TO_WRITE");
    if (!path || !sys_write_text(path, "")) return;
    const int step = 10, limit = 120000; // An editor that doesn't answer is gone, or busy for longer than anybody waits
    for (int waited = 0; sys_exists(path) && waited < limit; waited += step) sys_sleep_ms(step);
    sys_remove(path);
}

// What purr wrote into the package before, and doesn't now: the stub that named the schema's hash for the source
// generator, and what it keeps of the C# there, which is in UNITY_RECORDS_FOLDER. Each with the .meta Unity made of it.
static void remove_old_files(const char *dir)
{
    static const char *const names[] = {"PurrGameSchema.cs", "PurrGameSchema.cs.meta", "schema.json", "schema.json.meta",
                                        "components.json", "components.json.meta"};
    for (size_t i = 0; i < sizeof names / sizeof names[0]; i++) {
        char *path = path_join(dir, names[i]);
        sys_remove(path);
        free(path);
    }
}

static bool write_unity_package(const run *r, const char *schema, const uint32_t size)
{
    if (!r->b.opts->unity_assets) return true;
    if (r->b.opts->components) { // For the build that asked (find_components), and not the project's
        unity_package *packages = packages_for_unity(&r->b);
        const bool written = unity_code_components(r->dir, schema, r->b.outline, packages, r->b.packages.count, r->b.components.of);
        free(packages);
        return written;
    }
    // A player's build (--release) leaves the project's C# as the editor's build wrote it, for both games: what
    // Unity compiles into the player is what it had as the build began, which the package checks against game-hash
    if (r->b.opts->release) return true;
    char *assets = path_absolute(r->b.opts->unity_assets);
    char *project = path_dir(assets);
    char *dir = path_join(project, "Packages/dev.purrnet.cheetah.generated");
    bool ok = sys_mkdirs(dir);
    // The schema the C# there was written from, for the record of what became of its names
    char *was_path = path_join(project, UNITY_SCHEMA_FILE);
    size_t was_size = 0;
    char *was = sys_read_file(was_path, &was_size);
    // (The Package Manager lists packages under their author's name: the package itself under PurrNet's, "PurrNet
    // Team", and this one, which nobody wrote, under "Generated" and not among the project's packages with no author)
    static const char package[] = "{\n  \"name\": \"dev.purrnet.cheetah.generated\",\n  \"displayName\": \"PurrNet Cheetah game types\",\n  \"version\": \"0.0.0\",\n"
                                  "  \"author\": {\n    \"name\": \"Generated\"\n  },\n"
                                  "  \"description\": \"Generated by purr: the C# for the game's components and types. Keep "
                                  "it in source control.\"\n}\n";
    static const char asmdef[] = "{\n    \"name\": \"PurrNet.Cheetah.Game\",\n    \"rootNamespace\": \"PurrNet.Cheetah.Game\",\n"
                                 "    \"references\": [\n        \"PurrNet.Cheetah.Runtime\",\n        \"PurrNet.Cheetah.Runtime.CSharp\",\n        \"PurrNet.Cheetah.Api\",\n        \"Unity.Mathematics\",\n        \"PurrNet.Runtime\"\n    ],\n    \"allowUnsafeCode\": true,\n"
                                 "    \"autoReferenced\": true\n}\n";
    // That schema is kept without the game's own hash (its first member after "abi", as purr_schema_json writes it): it's
    // the record of what the C# was written from, which is the game's types, whose hash stays ("typesHash"). With the
    // game's, the C# would be written again each time an object of a scene got another set of components
    char *typed = malloc((size_t)size + 1u);
    if (!typed) abort();
    memcpy(typed, schema, size);
    size_t typed_size = size;
    static const char hash_key[] = "\"hash\":\"";
    const size_t hash_member = sizeof hash_key - 1 + 16 + 2; // The key, 16 hex digits, the quote and the comma
    for (size_t i = 0; i < 24 && i + hash_member < typed_size; i++) {
        if (memcmp(typed + i, hash_key, sizeof hash_key - 1) != 0) continue;
        if (typed[i + hash_member - 2] != '"' || typed[i + hash_member - 1] != ',') break;
        memmove(typed + i, typed + i + hash_member, typed_size - i - hash_member);
        typed_size -= hash_member;
        break;
    }
    typed[typed_size] = '\0';
    // Fast path: when schema types, outline, player schema, packages, purr and every file in the generated package are
    // unchanged since the last write, skip regenerating and comparing every C# file and renamed.json.
    char *pkg_stamp_path = path_join(r->dir, "package.stamp");
    char by[96];
    made_by(&r->b, by); // Another purr may write other C# of the same types
    uint64_t pkg_key = hash_text(hash_text(0xCBF29CE484222325ull, by), typed);
    pkg_key = hash_text(pkg_key, r->b.outline ? r->b.outline : "");
    pkg_key = hash_text(pkg_key, r->player_schema ? r->player_schema : "");
    pkg_key = hash_text(pkg_key, r->player_outline ? r->player_outline : "");
    pkg_key = hash_text(pkg_key, r->b.opts->declarations ? "decl" : "full");
    pkg_key = hash_text(pkg_key, r->b.components.of);
    for (int i = 0; i < r->b.packages.count; i++) {
        pkg_key = hash_text(pkg_key, r->b.packages.items[i].name);
        pkg_key = hash_text(pkg_key, r->b.packages.items[i].folder);
        char *pj = path_join(r->b.packages.items[i].folder, "unity.json");
        pkg_key = hash_file(pkg_key, pj);
        free(pj);
    }
    if (ok && was && was_size == typed_size && memcmp(was, typed, typed_size) == 0) {
        const uint64_t out_stamp = generated_package_stamp(dir);
        char expected[64];
        snprintf(expected, sizeof expected, "%016llx %016llx\n", (unsigned long long)pkg_key, (unsigned long long)out_stamp);
        char *old_pkg = sys_read_file(pkg_stamp_path, NULL);
        const bool same_pkg = old_pkg && strcmp(old_pkg, expected) == 0;
        free(old_pkg);
        if (same_pkg) {
            free(pkg_stamp_path);
            free(was_path);
            free(typed);
            free(was);
            free(dir);
            free(project);
            free(assets);
            return true;
        }
    }
    // The declarations of a game whose code doesn't build, where the C# is still as the game's last build, by this same
    // purr, left it, and has all they declare: it stays that game's, which the editor still runs. Written of the
    // declarations alone it would be other C# for Unity to compile and load, and again with the build that works, and a
    // components.json that has the bake read the project again at each
    if (ok && was && r->b.opts->declarations && declarations_written(r, dir, was, typed)) {
        free(pkg_stamp_path);
        free(was_path);
        free(typed);
        free(was);
        free(dir);
        free(project);
        free(assets);
        return true;
    }
    ask_to_write();
    sys_remove(pkg_stamp_path);
    const char *const names[] = {"package.json", "PurrNet.Cheetah.Game.asmdef"};
    const char *const texts[] = {package, asmdef};
    const size_t sizes[] = {sizeof package - 1, sizeof asmdef - 1};
    for (int i = 0; ok && i < 2; i++) {
        char *path = path_join(dir, names[i]);
        ok = write_if_changed(path, texts[i], sizes[i]);
        if (!ok) say_cant_write(path);
        free(path);
    }
    remove_old_files(dir);
    unity_package *packages = packages_for_unity(&r->b);
    // ...and from the declarations alone, taking none away: components only the game's code gives entities aren't in them
    if (r->player_schema && !r->b.opts->declarations) {
        // The C# of each game into a folder of its own (as deep in the project as the package's, which is how the
        // writer finds the project), then both into the package's
        char *library = path_join(project, "Library");
        char *editor_code = path_join(library, "Purr.editor-code"), *player_code = path_join(library, "Purr.player-code");
        remove_old_files(editor_code); // As a purr before left them there, which would go into the package's
        remove_old_files(player_code);
        ok = ok && sys_mkdirs(editor_code) && sys_mkdirs(player_code)
            && unity_code_write(editor_code, schema, r->b.outline, packages, r->b.packages.count)
            && unity_code_write(player_code, r->player_schema, r->player_outline ? r->player_outline : r->b.outline, packages,
                                r->b.packages.count)
            && merge_code(editor_code, player_code, dir);
        free(editor_code);
        free(player_code);
        free(library);
    } else {
        ok = ok && (r->b.opts->declarations ? unity_code_add : unity_code_write)(dir, schema, r->b.outline, packages, r->b.packages.count);
    }
    // ...and what became of the names the C# had, in Library/Purr, for dev.purrnet.cheetah to explain a script's error on one
    if (ok) {
        char *record = path_join(r->dir, "renamed.json");
        ok = unity_code_record(record, was, schema, r->b.outline, dir, packages, r->b.packages.count, !r->b.opts->declarations);
        free(record);
    }
    // ...and what the package is now, once it is: how its components are saved, and the schema it was written from
    if (ok) {
        char *records = path_join(project, UNITY_RECORDS_FOLDER);
        ok = sys_mkdirs(records) && unity_code_components(records, schema, r->b.outline, packages, r->b.packages.count, r->b.components.of);
        free(records);
        if (ok && !write_if_changed(was_path, typed, typed_size)) {
            say_cant_write(was_path);
            ok = false;
        }
    }
    free(typed);
    free(was_path);
    if (ok) {
        const uint64_t out_stamp = generated_package_stamp(dir);
        char record[64];
        snprintf(record, sizeof record, "%016llx %016llx\n", (unsigned long long)pkg_key, (unsigned long long)out_stamp);
        sys_write_text(pkg_stamp_path, record);
    }
    free(pkg_stamp_path);
    free(was);
    free(packages);
    free(dir);
    free(project);
    free(assets);
    return ok;
}

static void put_json_text(sb *o, const char *s)
{
    sb_put(o, "\"");
    for (; s && *s; s++) {
        if (*s == '"' || *s == '\\') sb_printf(o, "\\%c", *s);
        else if ((unsigned char)*s < 0x20) sb_printf(o, "\\u%04x", (unsigned char)*s);
        else sb_putn(o, s, 1);
    }
    sb_put(o, "\"");
}

// What the game is, for the Unity package's inspectors: its packages as purr found them (each one's folder, and the
// game's line for it: none, line 0, for a folder of Assets found by its `package` line), then what its files
// declare (print_outline). outline.json, beside schema.json.
static bool write_unity_outline(const run *r)
{
    sb o = {0};
    sb_put(&o, "{\"packages\": [");
    const game_packages *g = &r->b.packages;
    for (int i = 0; i < g->count; i++) {
        const package *p = &g->items[i];
        const package_line *line = p->line;
        sb_put(&o, i ? ",\n  {\"name\": " : "\n  {\"name\": ");
        put_json_text(&o, p->name);
        sb_put(&o, ", \"folder\": ");
        put_json_text(&o, p->folder);
        if (line) {
            const char *kind = line->builtin ? "builtin" : line->local ? line->line == 0 ? "found" : "local" : "git";
            sb_printf(&o, ", \"kind\": \"%s\", \"line\": %d, \"source\": ", kind, line->line);
            put_json_text(&o, line->source);
            if (line->ref) {
                sb_put(&o, ", \"ref\": ");
                put_json_text(&o, line->ref);
            }
            if (line->commit) {
                sb_put(&o, ", \"commit\": ");
                put_json_text(&o, line->commit);
            }
        }
        sb_put(&o, "}");
    }
    sb_put(&o, g->count ? "\n],\n" : "],\n");
    // The packages that come with purr, which `purr add` takes by name
    char **builtin = NULL;
    const int builtin_count = packages_builtin_names(&builtin);
    sb_put(&o, "\"builtin\": [");
    for (int i = 0; i < builtin_count; i++) {
        if (i) sb_put(&o, ", ");
        put_json_text(&o, builtin[i]);
    }
    sb_put(&o, "],\n");
    packages_free_names(builtin, builtin_count);
    // ...and the declarations, after the outline's own opening brace
    const char *declared = r->b.outline ? r->b.outline : "{\"declarations\": []}\n";
    sb_put(&o, declared + 1);
    char *path = path_join(r->dir, "outline.json");
    const bool ok = write_atomic_if_changed(path, o.data, o.len);
    if (!ok) say_cant_write(path);
    free(path);
    return ok;
}

// What the game's code does with each local field of its components and singletons, file by file
// (print_local_uses): local-uses.json, beside outline.json. Unity's own C# reads and writes the `[Local]` fields of
// the game's C# classes outside the simulation, and the package's post-processor goes by this for what the game's
// `.purr` files do with one. Of the game the editor runs: a player's build (--release) and one of
// the declarations alone, whose bodies were not all checked, leave the file as it is. Written only where it
// changes, so the package can tell a build that changed it by its time.
static bool write_unity_local_uses(const run *r)
{
    if (r->b.opts->release || r->b.opts->declarations || !r->b.local_uses) return true;
    char *path = path_join(r->dir, "local-uses.json");
    const bool ok = write_if_changed(path, r->b.local_uses, strlen(r->b.local_uses));
    if (!ok) say_cant_write(path);
    free(path);
    return ok;
}

// The hash of the game's types (game_types_in, of its generated C in `gen`: its schema's "typesHash"), as 16 hex
// digits in <dir>/game-hash. A player's build writes it, so Unity's package can tell that the game's C# in the
// project, which goes into the player, was made from this game's types and not from an earlier build's.
static void write_game_hash(const char *gen, const char *dir)
{
    char *out = path_join(dir, "game-hash");
    char hash[17];
    if (game_types_in(gen, hash)) write_if_changed(out, hash, 16);
    else sys_remove(out); // None is better than another build's
    free(out);
}

// A player's exact simulation and capacity for hosted registration. The editor cannot
// load a cross-built library. Bind this file to made-by so an older purr cannot leave a
// previous build's identity beside its own. Unity caches the whole build (unity_built_same).
#define UNITY_PLAYER_SIMULATION "player.simulation"
static bool write_player_simulation(const build *b, const char *dir, const char *by)
{
    const game_info *info = &b->info;
    char text[192];
    snprintf(text, sizeof text, "%s\n%u\n%s", info->simulation, (unsigned)info->max_players, by);
    char *path = path_join(dir, UNITY_PLAYER_SIMULATION);
    const bool ok = write_if_changed(path, text, strlen(text));
    if (!ok) say_cant_write(path);
    free(path);
    return ok;
}

// Which purr built the game (made_by), as <dir>/made-by: what a player's game says of itself
// (purr_host_library_made_by), for Unity's package to put beside it in the player, where the game's library is
// checked against it before it's run. Written only where it changes.
static bool write_unity_identity(const build *b, const char *dir, bool player)
{
    char by[96];
    made_by(b, by);
    char *out = path_join(dir, "made-by");
    const bool ok = write_if_changed(out, by, strlen(by));
    if (!ok) say_cant_write(out);
    free(out);
    return ok && (!player || write_player_simulation(b, dir, by));
}

// ---------------------------------------------------------------------------
// purr unity, asked again with nothing changed
//
// Unity's package asks for a once-build before each player's build, at each compile in batch mode and at a Play
// with no purr watching, and most of them find the game as the last one left it. So a once-build that ends well
// leaves a record, <-o>/built: what it was made of (generation_key's, which the Unity project's prefabs, scenes
// and lowered C# are in; which purr built it, and with which compiler; the stamp of the files its assets name),
// and the stamp of each file it left. The next once-build there that finds all of it the same writes nothing and
// says so: nothing of its inputs changed, and what it would write is there.
// Its warnings are in the record, and said again by a build that takes it (say_again): with them the stamp of the maps
// that place them in the developer's files (<file>.purr.map), since a line can move there with the Purr as it was.
// URL assets and inputs written during the build still require another build.

#define UNITY_BUILT_FILE "built"
#define UNITY_BUILT_FORMAT "purr unity built 4"

typedef struct unity_built {
    char *path;             // <-o>/built
    char key[65];           // What the build is made of, but the files its assets name: empty where purr can't tell
    size_t warnings;        // Where its own start (say_since)
    uint64_t started;       // ...which was then, in sys_time's units
    file_list outputs;      // What it leaves, by path: said by the build as it ends well (unity_built_output)
} unity_built;

static void quiet_package(void *user, const char *where, const int line, const char *message, const char *note)
{
    (void)user;
    (void)where;
    (void)line;
    (void)message;
    (void)note;
}

static void stamp_c_source(void *user, const char *path, const unsigned long long size)
{
    (void)size;
    const char *dot = strrchr(path, '.');
    for (int i = 0; dot && source_extensions[i]; i++) {
        if (strcmp(dot, source_extensions[i]) != 0) continue;
        stamp_file(user, path);
        return;
    }
}

// What a once-build of `b` into `dir` is made of, but the files its assets name: `kind` is which of purr unity's
// builds, and `with` what else that one is made with (Android's NDK). Empty where it can't be told: the game's
// packages don't resolve as they are (the build that follows says why, and fetches what isn't here yet).
static void unity_built_key(const build *b, const char *gen, const char *dir, const char *kind, const char *with, char out[65])
{
    out[0] = '\0';
    build probe = *b;
    probe.packages = (game_packages){0};
    char generated[65] = "";
    const char *project = b->opts->project_packages;
    const file_list *index = b->unity_sources_index;
    if (packages_resolve_project(project ? project : b->folder, project ? b->folder : NULL,
                                 index ? (const char *const *)index->items : NULL, index ? index->count : 0,
                                 &probe.packages, NULL, quiet_package, NULL) && !probe.packages.file.name) {
        generation_key(&probe, gen, true, generated);
        say_reads(b->folder, b->opts, &probe.packages, true);
    }
    packages_free(&probe.packages);
    if (!generated[0]) return;
    char by[96];
    made_by(b, by);
    const build_options *o = b->opts;
    purr_sha256 h;
    purr_sha256_init(&h);
    key_text(&h, UNITY_BUILT_FORMAT);
    key_text(&h, generated);
    key_text(&h, by);
    key_text(&h, kind);
    key_text(&h, with);
    key_text(&h, dir);
    key_text(&h, o->unity_assets);
    key_text(&h, b->compiler);
    key_number(&h, sys_file_stamp(b->compiler));
    const uint8_t flags[] = {o->unity, o->ios, o->declarations, b->universal};
    purr_sha256_add(&h, flags, sizeof flags);
    // C in a Unity project's Assets, which purr builds none of and warns of beside the game's .purr files
    // (warn_unity_c): no stamp of the game's has it, and one that came is a warning the next build says
    uint64_t c = 0xCBF29CE484222325ull;
    char *folder = path_join(b->folder, "");
    if (packages_unity_assets(folder)) folder_find_files(folder, stamp_c_source, &c);
    free(folder);
    key_number(&h, c);
    uint8_t digest[32];
    purr_sha256_end(&h, digest);
    for (int i = 0; i < 32; i++) snprintf(out + i * 2, 3, "%02x", digest[i]);
}

static uint64_t stamp_maps(const build *b)
{
    if (b->opts->unity_assets) return unity_csharp_maps_stamp(b->opts->unity_assets);
    uint64_t h = 0xCBF29CE484222325ull;
    char *dir = path_join(b->folder, "");
    folder_find(dir, ".map", stamp_file, &h);
    free(dir);
    return h;
}

static uint64_t stamp_outputs(char *const *paths, const int count)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < count; i++) h = hash_file(h, paths[i]);
    return h;
}

// Whether the once-build of `b` into `dir` is the one the record there tells of, with the files its assets name
// and what it left as they were then. Either way `u` is the build that begins now, for unity_built_keep; and where
// it isn't, no record is left there until this build ends well.
static bool unity_built_same(const build *b, const char *gen, const char *dir, const char *kind, const char *with, unity_built *u)
{
    *u = (unity_built){.path = path_join(dir, UNITY_BUILT_FILE), .warnings = say_so_far(), .started = sys_time()};
    unity_built_key(b, gen, dir, kind, with, u->key);
    size_t len = 0;
    // Asked to check what's kept (unity_kept.inc), the build is made: the record would answer before anything's looked at
    const char *check = sys_env("PURR_KEPT_CHECK");
    char *text = u->key[0] && !(check && check[0] != '0') ? sys_read_file(u->path, &len) : NULL;
    bool same = false;
    char *at = text;
    const char *limit = text ? text + len : NULL;
    do {
        const char *line = text ? record_line(&at) : NULL;
        if (!line || strcmp(line, UNITY_BUILT_FORMAT) != 0) break;
        const char *key = record_line(&at);
        const char *said[2] = {key ? record_line(&at) : NULL, NULL};
        said[1] = said[0] ? record_line(&at) : NULL;
        if (!said[1] || strcmp(key, u->key) != 0) break;
        bool ok = true;
        for (int list = 0; list < 2 && ok; list++) { // The files its assets name, then what it left
            line = record_line(&at);
            char *end = NULL;
            const long count = line ? strtol(line, &end, 10) : -1;
            ok = count >= 0 && end != line && !*end;
            file_list paths = {0};
            for (long i = 0; i < count && ok; i++) {
                const char *path = record_text(&at, limit);
                ok = path != NULL;
                if (ok) add_file(&paths, path);
                if (ok && list == 1) add_file(&u->outputs, path);
            }
            char stamp[32];
            snprintf(stamp, sizeof stamp, "%016llx",
                     (unsigned long long)(list == 0 ? stamp_assets(paths.items, paths.count) : stamp_outputs(paths.items, paths.count)));
            ok = ok && strcmp(stamp, said[list]) == 0;
            if (ok && list == 0) say_reads_assets(paths.items, paths.count);
            free_files(&paths);
        }
        const char *maps = ok ? record_line(&at) : NULL;
        const char *messages = maps ? record_text(&at, limit) : NULL;
        if (!messages || at != limit) break;
        char placed[32];
        snprintf(placed, sizeof placed, "%016llx", (unsigned long long)stamp_maps(b));
        if (messages[0] && strcmp(placed, maps) != 0) break;
        say_again(messages); // Once every input and output has passed validation
        same = true;
    } while (false);
    free(text);
    if (!same) {
        sys_remove(u->path);
        free_files(&u->outputs);
    }
    return same;
}

// A file the build that's ending leaves: `name` in `dir`, or a whole path where `dir` is NULL
static void unity_built_output(unity_built *u, const char *dir, const char *name)
{
    char *path = dir ? path_join(dir, name) : NULL;
    add_file(&u->outputs, path ? path : name);
    free(path);
}

// Leaves the record of the once-build of `b` that just ended well, with what it said it leaves.
static void unity_built_keep(const build *b, unity_built *u)
{
    const bool kept = u->key[0] && !b->info.fetched_assets && assets_newest(b) < u->started;
    char *messages = kept ? say_since(u->warnings) : NULL;
    char *fresh = format("%s.new", u->path, NULL);
    FILE *f = kept ? fopen(fresh, "wb") : NULL;
    bool ok = f != NULL;
    if (f) {
        fprintf(f, "%s\n%s\n%016llx\n%016llx\n", UNITY_BUILT_FORMAT, u->key,
                (unsigned long long)stamp_assets(b->info.asset_paths, b->info.asset_count),
                (unsigned long long)stamp_outputs(u->outputs.items, u->outputs.count));
        fprintf(f, "%d\n", b->info.asset_count);
        for (int i = 0; i < b->info.asset_count; i++) fprintf(f, "%zu\n%s\n", strlen(b->info.asset_paths[i]), b->info.asset_paths[i]);
        fprintf(f, "%d\n", u->outputs.count);
        for (int i = 0; i < u->outputs.count; i++) fprintf(f, "%zu\n%s\n", strlen(u->outputs.items[i]), u->outputs.items[i]);
        fprintf(f, "%016llx\n%zu\n%s\n", (unsigned long long)stamp_maps(b), strlen(messages), messages);
        ok = !ferror(f);
        if (fclose(f) != 0) ok = false;
    }
    free(messages);
    if (!ok || !sys_replace(fresh, u->path)) sys_remove(fresh); // Without one, the next build builds
    free(fresh);
}

static void unity_built_free(unity_built *u)
{
    free(u->path);
    free_files(&u->outputs);
    *u = (unity_built){0};
}

// The outputs of a build whose folder is what a player ships as it is (a page's, Android's, iOS's), for the command's end
static void unity_built_made(const unity_built *u)
{
    static const char *const kinds[][2] = {{"purr-game.js", "game"}, {"libpurr_game.so", "game"}, {"sources.txt", "game"}, {"pack", "pack"},
                                           {"unity.json", "map"}, {"made-by", "made-by"}};
    for (int i = 0; i < u->outputs.count; i++) {
        const char *file = u->outputs.items[i], *kind = has_extension(file, ".so") ? "library" : NULL;
        for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
            if (strcmp(path_base(file), kinds[k][0]) == 0) kind = kinds[k][1];
        }
        if (kind && sys_exists(file)) say_made(kind, file);
    }
}

// What an unchanged once-build says in place of building
static int unity_built_said(unity_built *u, const char *what, const char *dir)
{
    say_done("nothing changed since the last build: %s in %s is up to date", what, dir);
    unity_built_free(u);
    return 0;
}

// Which GameObject shows each entity of the Unity project's prefabs and scenes (unity.json)
static bool write_unity_map(const run *r)
{
    char *path = path_join(r->dir, "unity.json");
    const char *map = r->b.unity_map ? r->b.unity_map : "{\"assets\": []}\n";
    const bool ok = write_atomic_if_changed(path, map, strlen(map));
    if (!ok) say_cant_write(path);
    free(path);
    return ok;
}

// The hash a schema says, which two builds whose data lies the same way share
static char *schema_hash(const char *schema)
{
    static const char name[] = "\"hash\"";
    const char *at = strstr(schema, name);
    at = at ? strchr(at + sizeof name - 1, '"') : NULL;
    char *hash = copy_text(at ? at + 1 : "");
    hash[strcspn(hash, "\"")] = '\0';
    return hash;
}

// The newest build's schema, from the build itself, as schema.json beside it: what the package's C# bindings are
// generated from before anything runs. In a debug split build where game.h and the plumbing parts are unchanged from
// the last schema read, reuse the cached raw schema bytes without opening the newly linked library (which triggers a
// fresh DLL load/scan on Windows). False after saying what's wrong.
static bool write_unity_schema(run *r)
{
    // A library for another system can't be loaded here to ask. Nothing of a player's reads schema.json: its runner
    // asks the host it loaded, as on Android
    if (for_another_system(r->b.opts)) return write_unity_map(r);
    char *library_path = build_path(r, r->builds, library_suffix(r->b.opts));
    char *raw_path = path_join(r->dir, "schema.raw");
    char *raw_stamp_path = path_join(r->dir, "schema.raw.stamp");
    char raw_expected[64] = "";
    char *text = NULL;
    uint32_t size = 0;
    const bool cacheable = r->b.plumbing_schema_stamp != 0 && !sys_env("PURR_TEST_UNITY_SCHEMA") && !sys_env("PURR_TEST_BUILD_EVENTS");
    if (cacheable) {
        uint64_t h = hash_text(r->b.plumbing_schema_stamp, r->made_by);
        snprintf(raw_expected, sizeof raw_expected, "%016llx\n", (unsigned long long)h);
        char *old_stamp = sys_read_file(raw_stamp_path, NULL);
        if (old_stamp && strcmp(old_stamp, raw_expected) == 0) {
            size_t cached_size = 0;
            char *cached = sys_read_file(raw_path, &cached_size);
            if (cached && cached_size > 0 && cached_size <= UINT32_MAX) {
                text = cached;
                size = (uint32_t)cached_size;
            } else {
                free(cached);
            }
        }
        free(old_stamp);
    }
    bool ok = text != NULL;
    if (!ok) {
        sys_remove(raw_stamp_path);
        void *library = sys_library_open(library_path);
        typedef uint32_t (*schema_fn)(char *, uint32_t);
        schema_fn schema = NULL;
        void (*found)(void) = sys_library_find(library, "purr_unity_schema");
        if (found) memcpy(&schema, &found, sizeof schema);
        ok = schema != NULL;
        if (ok) {
            size = schema(NULL, 0);
            text = malloc((size_t)size + 1u);
            if (!text) abort();
            schema(text, size + 1u);
            if (cacheable && sys_write_file(raw_path, text, size)) sys_write_text(raw_stamp_path, raw_expected);
        } else {
            say_error("can't read the schema of %s", library_path);
        }
        sys_library_close(library);
    }
    free(raw_path);
    free(raw_stamp_path);
    if (ok) {
        text = with_identities(r, text, &size);
        free(r->b.layout);
        r->b.layout = schema_hash(text);
        char *path = path_join(r->dir, "schema.json");
        ok = write_atomic_if_changed(path, text, size);
        if (!ok) say_error("can't write the schema of %s", library_path);
        // The game as a player has it, where that's another: its C# is written with this one's
        if (ok && !r->b.play_cache) find_player_schema(r);
        // The outline first: the package regenerates its C# when dev.purrnet.cheetah.generated's schema changes, and reads it
        if (!r->b.play_cache) ok = ok && write_unity_outline(r) && write_unity_local_uses(r) && write_unity_package(r, text, size);
        free(path);
        free(text);
    }
    free(library_path);
    ok = ok && write_unity_map(r);
    // ...and what the simulation takes of each of their objects, for the editor's hint (unity_hints.inc): the editor's
    // alone, so not of a player's build (--release), whose folder Unity's package copies named files from
    if (ok && !r->b.opts->release && r->b.unity_objects) {
        char *path = path_join(r->dir, UNITY_OBJECTS_FILE);
        ok = write_atomic_if_changed(path, r->b.unity_objects, strlen(r->b.unity_objects));
        if (!ok) say_cant_write(path);
        free(path);
    }
    // ...and the meshes its MeshColliders name, which the editor exports before its next build (unity_meshes.inc)
    if (ok && !r->b.opts->release && r->b.unity_meshes) ok = write_unity_wanted(r->dir, r->b.unity_meshes);
    return ok;
}

// Purr's program in a page whose own program shows the game (a Unity WebGL player's, a Three.js page's):
// purr/embed.h's host with the game linked in, its frames run by the page's through purr.js's `pageFrames`, and what
// the page calls, purr_page_* (Unity's Purr.jslib, @purrnet/cheetah). One program for every such page.
// A development build's alone: the console, and where the match's time goes (purr/embed.h, purr_embed_profile)
static const char page_dev_exports[] =
    "PURR_PAGE_EXPORT(purr_page_console) const char *purr_page_console(const char *line, uint32_t complete)\n"
    "{\n"
    "    return purr_embed_console(page_embed, line, complete);\n"
    "}\n"
    "static uint32_t page_profile_size;\n"
    "PURR_PAGE_EXPORT(purr_page_profile) void purr_page_profile(int on) { purr_embed_profile(page_embed, on != 0); }\n"
    "PURR_PAGE_EXPORT(purr_page_profile_clear) void purr_page_profile_clear(void) { purr_embed_profile_clear(page_embed); }\n"
    "PURR_PAGE_EXPORT(purr_page_profile_window) const uint8_t *purr_page_profile_window(float seconds)\n"
    "{\n"
    "    return purr_embed_profile_window(page_embed, seconds, &page_profile_size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_profile_window_size) uint32_t purr_page_profile_window_size(void) { return page_profile_size; }\n";

static const char page_main[] =
    "// Generated by purr. Do not edit. Purr's program beside the page's own on the web (purr unity --web, purr web):\n"
    "// purr/embed.h's host with the game linked in, its frames run by the page's (through purr.js's pageFrames) while\n"
    "// the page is shown, and by purr.js's worker while it's hidden. The page copies its input in and the view\n"
    "// packet, schema and status out through these exports.\n"
    "#define PURR_HAS_EMBED 1\n"
    "#include \"game.h\"\n"
    "#include \"purr/run.h\"\n"
    "#include \"purr/embed.h\"\n"
    "#include \"purr/platform.h\"\n"
    "\n"
    "#include <stdlib.h>\n"
    "#include <string.h>\n"
    "\n"
    "#define PURR_PAGE_EXPORT(name) __attribute__((export_name(#name)))\n"
    "\n"
    "static purr_embed *page_embed, *page_workers;\n"
    "PURR_PAGE_EXPORT(purr_page_workers_create) int purr_page_workers_create(void)\n"
    "{\n"
    "    if (!page_workers) page_workers = purr_embed_workers_create(&purr_host_game_api, PURR_HOST_SHAPE);\n"
    "    return page_workers != NULL;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_workers_frame) void purr_page_workers_frame(void) { purr_embed_workers_frame(page_workers); }\n"
    "PURR_PAGE_EXPORT(purr_page_workers_destroy) void purr_page_workers_destroy(void)\n"
    "{\n"
    "    purr_embed_destroy(page_workers);\n"
    "    page_workers = NULL;\n"
    "}\n"
    "static purr_embed_input page_input;\n"
    "static bool page_fresh; // Unity gave this frame's input: a frame without it (the page hidden) has none\n"
    "static float page_width = 960.0f, page_height = 540.0f;\n"
    "static purr_embed_status page_status;\n"
    "static uint32_t page_view_size, page_verified_size, page_schema_size;\n"
    "static uint8_t *page_scratch;\n"
    "static uint32_t page_scratch_size;\n"
    "\n"
    "static int page_frame(void *user, const float seconds)\n"
    "{\n"
    "    (void)user;\n"
    "    if (!page_fresh) {\n"
    "        // The page is hidden: a start held for the scenes it has open (--start-held) waits till it says them\n"
    "        purr_embed_status_of(page_embed, &page_status);\n"
    "        if (page_status.start_held) return PURR_KEEP_RUNNING;\n"
    "        memset(&page_input, 0, sizeof page_input);\n"
    "    }\n"
    "    page_fresh = false;\n"
    "    purr_embed_frame(page_embed, seconds, &page_input, page_width, page_height);\n"
    "    return PURR_KEEP_RUNNING;\n"
    "}\n"
    "\n"
    "int main(int argc, char **argv)\n"
    "{\n"
    "    bool held = false; // --start-held, the page's own word: no option of the game's\n"
    "    int kept = 0;\n"
    "    for (int i = 0; i < argc; i++) {\n"
    "        if (i && !strcmp(argv[i], \"--start-held\")) held = true;\n"
    "        else argv[kept++] = argv[i];\n"
    "    }\n"
    "    argc = kept;\n"
    "    size_t pack_size = 0;\n"
    "    uint8_t *pack = purr_platform_pack(&pack_size); // The page's (PURR_PACK)\n"
    "    page_embed = purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .pack = pack, .pack_size = pack_size,\n"
    "                                                       .argc = argc, .argv = argv, .game_name = \"%s\", .start_held = held});\n"
    "    free(pack);\n"
    "    if (!page_embed) return 1;\n"
    "    // A run with nothing of its own on screen, which Unity's page ends: its frames are the page's\n"
    "    purr_platform_open_headless(&(purr_headless_desc){.ends = true});\n"
    "    purr_platform_run(page_frame, NULL);\n"
    "}\n";

// ...and what the page calls
static const char page_exports[] =
    "\n"
    "PURR_PAGE_EXPORT(purr_page_ready) int purr_page_ready(void) { return page_embed != NULL; }\n"
    "PURR_PAGE_EXPORT(purr_page_input) purr_embed_input *purr_page_input(void) { return &page_input; }\n"
    "\n"
    "// The page's clock times frames, the worker's too: Unity's seconds aren't needed\n"
    "PURR_PAGE_EXPORT(purr_page_frame_info) void purr_page_frame_info(float seconds, float width, float height)\n"
    "{\n"
    "    (void)seconds;\n"
    "    page_fresh = true;\n"
    "    page_width = width;\n"
    "    page_height = height;\n"
    "}\n"
    "\n"
    "PURR_PAGE_EXPORT(purr_page_status) const purr_embed_status *purr_page_status(void)\n"
    "{\n"
    "    purr_embed_status_of(page_embed, &page_status);\n"
    "    return &page_status;\n"
    "}\n"
    "\n"
    "PURR_PAGE_EXPORT(purr_page_view) const uint8_t *purr_page_view(void) { return purr_embed_view(page_embed, &page_view_size); }\n"
    "PURR_PAGE_EXPORT(purr_page_view_size) uint32_t purr_page_view_size(void) { return page_view_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_view_verified) const uint8_t *purr_page_view_verified(void) { return purr_embed_view_verified(page_embed, &page_verified_size); }\n"
    "PURR_PAGE_EXPORT(purr_page_view_verified_size) uint32_t purr_page_view_verified_size(void) { return page_verified_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_schema) const char *purr_page_schema(int standalone) { return purr_embed_schema(standalone ? page_workers : page_embed, &page_schema_size); }\n"
    "PURR_PAGE_EXPORT(purr_page_schema_size) uint32_t purr_page_schema_size(void) { return page_schema_size; }\n"
    "// Where the page puts what it passes in (a request's text, a command's value): `size` bytes, till the next call\n"
    "PURR_PAGE_EXPORT(purr_page_buffer) uint8_t *purr_page_buffer(const uint32_t size)\n"
    "{\n"
    "    if (size > (64u << 20)) return NULL;\n"
    "    if (size > page_scratch_size) {\n"
    "        uint8_t *grown = realloc(page_scratch, size);\n"
    "        if (!grown) return NULL;\n"
    "        page_scratch = grown;\n"
    "        page_scratch_size = size;\n"
    "    }\n"
    "    return page_scratch;\n"
    "}\n"
    "\n"
    "PURR_PAGE_EXPORT(purr_page_request) uint32_t purr_page_request(uint32_t kind, const char *text, uint32_t port)\n"
    "{\n"
    "    return purr_embed_request(page_embed, (purr_session_request_kind)kind, text, port);\n"
    "}\n"
    "\n"
    "PURR_PAGE_EXPORT(purr_page_command) int purr_page_command(uint32_t type, uint32_t birth_low, uint32_t birth_high, uint32_t lineage_low, uint32_t lineage_high,\n"
    "                                                             const void *value, uint32_t size)\n"
    "{\n"
    "    return purr_embed_command(page_embed, type, (uint64_t)birth_low | (uint64_t)birth_high << 32, (uint64_t)lineage_low | (uint64_t)lineage_high << 32, value, size);\n"
    "}\n"
    "\n"
    "PURR_PAGE_EXPORT(purr_page_opening) int purr_page_opening(uint32_t type, const void *value, uint32_t size)\n"
    "{\n"
    "    return purr_embed_opening(page_embed, type, value, size);\n"
    "}\n"
    "\n"
    "PURR_PAGE_EXPORT(purr_page_host_command) int purr_page_host_command(uint32_t type, const void *value, uint32_t size)\n"
    "{\n"
    "    return purr_embed_host_command(page_embed, type, value, size);\n"
    "}\n"
    "\n";

// ...the calls of plain values, passed on as they are
static const char *const page_plain_exports[] = {
    // <embed_api page>
    "PURR_PAGE_EXPORT(purr_page_player_camera) void purr_page_player_camera(double x, double y, double z, double pitch, double yaw, double roll, float field_of_view, float aspect, float near_clip, float far_clip, float half_height, int orthographic) { purr_embed_player_camera(page_embed, x, y, z, pitch, yaw, roll, field_of_view, aspect, near_clip, far_clip, half_height, orthographic != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_view_again) int purr_page_view_again(void) { return purr_embed_view_again(page_embed); }\n",
    "PURR_PAGE_EXPORT(purr_page_view_pass) int purr_page_view_pass(uint32_t pass) { return purr_embed_view_pass(page_embed, pass); }\n",
    "PURR_PAGE_EXPORT(purr_page_player_at) uint32_t purr_page_player_at(uint32_t place) { return purr_embed_player_at(page_embed, place); }\n",
    "PURR_PAGE_EXPORT(purr_page_travel_keep) void purr_page_travel_keep(float seconds) { purr_embed_travel_keep(page_embed, seconds); }\n",
    "PURR_PAGE_EXPORT(purr_page_pause) int purr_page_pause(int paused) { return purr_embed_pause(page_embed, paused != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_step) int purr_page_step(void) { return purr_embed_step(page_embed); }\n",
    "PURR_PAGE_EXPORT(purr_page_show) int purr_page_show(uint32_t tick) { return purr_embed_show(page_embed, tick); }\n",
    "PURR_PAGE_EXPORT(purr_page_continue) int purr_page_continue(void) { return purr_embed_continue(page_embed); }\n",
    "PURR_PAGE_EXPORT(purr_page_replay_end) void purr_page_replay_end(void) { purr_embed_replay_end(page_embed); }\n",
    "PURR_PAGE_EXPORT(purr_page_background) void purr_page_background(int on) { purr_embed_background(page_embed, on != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_desync_check) void purr_page_desync_check(int on) { purr_embed_desync_check(page_embed, on != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_correction_smoothing) void purr_page_correction_smoothing(float scale) { purr_embed_correction_smoothing(page_embed, scale); }\n",
    "PURR_PAGE_EXPORT(purr_page_network_supply) void purr_page_network_supply(int supplied, uint32_t datagram) { purr_embed_network_supply(page_embed, supplied != 0, datagram); }\n",
    "PURR_PAGE_EXPORT(purr_page_tick_rate) void purr_page_tick_rate(uint32_t rate) { purr_embed_tick_rate(page_embed, rate); }\n",
    "PURR_PAGE_EXPORT(purr_page_timeout) void purr_page_timeout(uint32_t seconds) { purr_embed_timeout(page_embed, seconds); }\n",
    "PURR_PAGE_EXPORT(purr_page_late_join) void purr_page_late_join(int32_t how) { purr_embed_late_join(page_embed, how); }\n",
    "PURR_PAGE_EXPORT(purr_page_network_says_lost) void purr_page_network_says_lost(int says) { purr_embed_network_says_lost(page_embed, says != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_network_reliable) void purr_page_network_reliable(uint32_t serial, int reliable) { purr_embed_network_reliable(page_embed, serial, reliable != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_network_takes_codes) void purr_page_network_takes_codes(int takes) { purr_embed_network_takes_codes(page_embed, takes != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_network_peer) int purr_page_network_peer(uint32_t serial, uint32_t peer, int connected) { return purr_embed_network_peer(page_embed, serial, peer, connected != 0); }\n",
    "PURR_PAGE_EXPORT(purr_page_network_self) void purr_page_network_self(uint32_t number) { purr_embed_network_self(page_embed, number); }\n",
    "PURR_PAGE_EXPORT(purr_page_authenticates) void purr_page_authenticates(int who) { purr_embed_authenticates(page_embed, (uint8_t)who); }\n",
    "PURR_PAGE_EXPORT(purr_page_proof_wanted) int purr_page_proof_wanted(void) { return purr_embed_proof_wanted(page_embed); }\n",
    // </embed_api>
};

// ...and the objects and values of Unity's own that the game's local state takes
static const char page_asset_exports[] =
    "\n"
    "// An object of Unity's (a mesh, a material, a clip) into a local field of the game's: its number in Unity's list\n"
    "PURR_PAGE_EXPORT(purr_page_local_object) int purr_page_local_object(uint32_t type, uint32_t offset, uint32_t birth_low, uint32_t birth_high,\n"
    "                                                                       uint32_t lineage_low, uint32_t lineage_high, uint32_t object)\n"
    "{\n"
    "    return purr_embed_local_object(page_embed, type, offset, (uint64_t)birth_low | (uint64_t)birth_high << 32,\n"
    "                                   (uint64_t)lineage_low | (uint64_t)lineage_high << 32, object);\n"
    "}\n"
    "\n"
    "// A value of Unity's into the game's local state (purr_embed_local_value): its bytes, which the page copied in\n"
    "PURR_PAGE_EXPORT(purr_page_local_value) int purr_page_local_value(uint32_t type, uint32_t birth_low, uint32_t birth_high, uint32_t lineage_low,\n"
    "                                                                     uint32_t lineage_high, const void *value, uint32_t size)\n"
    "{\n"
    "    return purr_embed_local_value(page_embed, type, (uint64_t)birth_low | (uint64_t)birth_high << 32,\n"
    "                                  (uint64_t)lineage_low | (uint64_t)lineage_high << 32, value, size);\n"
    "}\n"
    "\n"
    "// A single field of Unity's into the game's local state (purr_embed_local_field)\n"
    "PURR_PAGE_EXPORT(purr_page_local_field) int purr_page_local_field(uint32_t type, uint32_t offset, uint32_t birth_low, uint32_t birth_high,\n"
    "                                                                     uint32_t lineage_low, uint32_t lineage_high, const void *value, uint32_t size)\n"
    "{\n"
    "    return purr_embed_local_field(page_embed, type, offset, (uint64_t)birth_low | (uint64_t)birth_high << 32,\n"
    "                                  (uint64_t)lineage_low | (uint64_t)lineage_high << 32, value, size);\n"
    "}\n"
    "\n"
    "// A single field read back from the game's local state (purr_embed_read_local_field)\n"
    "static uint32_t page_local_field_size;\n"
    "PURR_PAGE_EXPORT(purr_page_read_local_field) const uint8_t *purr_page_read_local_field(uint32_t type, uint32_t offset, uint32_t birth_low,\n"
    "                                                                                          uint32_t birth_high, uint32_t lineage_low, uint32_t lineage_high)\n"
    "{\n"
    "    return purr_embed_read_local_field(page_embed, type, offset, (uint64_t)birth_low | (uint64_t)birth_high << 32,\n"
    "                                       (uint64_t)lineage_low | (uint64_t)lineage_high << 32, &page_local_field_size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_read_local_field_size) uint32_t purr_page_read_local_field_size(void) { return page_local_field_size; }\n";

// Long work the page starts on the game's worker threads (purr_embed_work and the rest). A work's number is 64 bits
// and a page's numbers 32, so it goes in two halves: the low one returned or passed, the high one asked for after.
static const char page_work_exports[] =
    "\n"
    "static uint64_t page_work_number;\n"
    "static const uint8_t *page_work_bytes;\n"
    "static uint32_t page_work_size;\n"
    "PURR_PAGE_EXPORT(purr_page_work) uint32_t purr_page_work(uint32_t worker, uint32_t priority, const void *value, uint32_t size, int standalone)\n"
    "{\n"
    "    page_work_number = purr_embed_work(standalone ? page_workers : page_embed, worker, priority, size ? value : NULL, size);\n"
    "    return (uint32_t)page_work_number;\n"
    "}\n"
    "// What was pending in the program this one replaces: its worker's name (text at `worker`) and shape there\n"
    "PURR_PAGE_EXPORT(purr_page_work_again) uint32_t purr_page_work_again(const char *worker, uint32_t shape_low, uint32_t shape_high,\n"
    "                                                                     uint32_t priority, const void *value, uint32_t size)\n"
    "{\n"
    "    page_work_number = purr_embed_work_again(page_embed, worker, (uint64_t)shape_low | (uint64_t)shape_high << 32, priority,\n"
    "                                             size ? value : NULL, size);\n"
    "    return (uint32_t)page_work_number;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_work_next) uint32_t purr_page_work_next(int standalone)\n"
    "{\n"
    "    page_work_number = purr_embed_work_next(standalone ? page_workers : page_embed);\n"
    "    return (uint32_t)page_work_number;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_work_high) uint32_t purr_page_work_high(void) { return (uint32_t)(page_work_number >> 32); }\n"
    "PURR_PAGE_EXPORT(purr_page_work_result) uint32_t purr_page_work_result(uint32_t low, uint32_t high, int standalone)\n"
    "{\n"
    "    page_work_bytes = NULL;\n"
    "    page_work_size = 0;\n"
    "    return (uint32_t)purr_embed_work_result(standalone ? page_workers : page_embed, (uint64_t)low | (uint64_t)high << 32, &page_work_bytes, &page_work_size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_work_result_bytes) const uint8_t *purr_page_work_result_bytes(void) { return page_work_bytes; }\n"
    "PURR_PAGE_EXPORT(purr_page_work_result_size) uint32_t purr_page_work_result_size(void) { return page_work_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_work_end) void purr_page_work_end(uint32_t low, uint32_t high, int standalone)\n"
    "{\n"
    "    purr_embed_work_end(standalone ? page_workers : page_embed, (uint64_t)low | (uint64_t)high << 32);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_work_priority) void purr_page_work_priority(uint32_t low, uint32_t high, uint32_t priority, int standalone)\n"
    "{\n"
    "    purr_embed_work_priority(standalone ? page_workers : page_embed, (uint64_t)low | (uint64_t)high << 32, priority);\n"
    "}\n";

// ...and time travel's (purr/embed.h): its status, and what the jslib asks of it
// What the page reads of the match (purr_embed_view_want, _again): a string of its own, as one literal holds 4,095
// characters
static const char page_read_exports[] =
    "\n"
    "// What the page reads of the match: `types` bits at `bits` (purr_page_buffer's, so aligned), or none for everything;\n"
    "// as many again after them, the local entities it shows; then `prefabs` bits, those shown by their prefab\n"
    "PURR_PAGE_EXPORT(purr_page_view_want) void purr_page_view_want(const uint64_t *bits, uint32_t types, uint32_t prefabs)\n"
    "{\n"
    "    const uint32_t words = (types + 63u) / 64u;\n"
    "    purr_embed_view_want(page_embed, bits, types, bits ? bits + words : NULL, bits && prefabs ? bits + 2u * words : NULL,\n"
    "                         bits ? prefabs : 0u);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_hear_again) void purr_page_hear_again(const uint32_t *events, uint32_t size)\n"
    "{\n"
    "    purr_embed_hear_again(page_embed, events, size / sizeof *events);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_late_views) int purr_page_late_views(const purr_entity *entities, uint32_t count, int rebuild)\n"
    "{\n"
    "    return purr_embed_late_views(page_embed, entities, count, rebuild != 0);\n"
    "}\n"
    "\n"
    "// What changed of what a Godot game's page shows, as one block of bytes: `reads` is purr_page_buffer's\n"
    "#ifdef PURR_PAGE_SHOWN // game.h\n"
    "#include \"purr/embed_shown.h\"\n"
    "static purr_step *page_step;\n"
    "static uint32_t page_step_size;\n"
    "PURR_PAGE_EXPORT(purr_page_shown_follow) int purr_page_shown_follow(const purr_step_read *reads, uint32_t size, uint32_t flags)\n"
    "{\n"
    "    uint32_t schema_size = 0;\n"
    "    const char *schema = purr_embed_schema(page_embed, &schema_size);\n"
    "    if (!page_step) page_step = purr_step_new();\n"
    "    return purr_step_follow(page_step, schema, schema_size, reads, size / sizeof *reads, flags);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_shown_step) const uint8_t *purr_page_shown_step(void)\n"
    "{\n"
    "    uint32_t size = 0;\n"
    "    const uint8_t *view = purr_embed_view(page_embed, &size);\n"
    "    page_step_size = 0;\n"
    "    return view ? purr_step_take(page_step, view, size, &page_step_size) : NULL;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_shown_step_size) uint32_t purr_page_shown_step_size(void) { return page_step_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_shown_let_go) void purr_page_shown_let_go(uint32_t slot) { purr_step_let_go(page_step, slot); }\n"
    "#endif\n";

static const char page_travel_exports[] =
    "\n"
    "// Time travel (purr/embed.h): its status, and what the jslib asks of it\n"
    "static purr_embed_travel page_travel;\n"
    "static uint32_t page_recording_size;\n"
    "static uint32_t page_inspect_size;\n"
    "static uint32_t page_checkpoint_size, page_input_size;\n"
    "static purr_embed_checkpoint page_checkpoint;\n"
    "PURR_PAGE_EXPORT(purr_page_travel) const purr_embed_travel *purr_page_travel(void)\n"
    "{\n"
    "    purr_embed_travel_of(page_embed, &page_travel);\n"
    "    return &page_travel;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_recording) const uint8_t *purr_page_recording(void)\n"
    "{\n"
    "    return purr_embed_recording(page_embed, &page_recording_size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_recording_size) uint32_t purr_page_recording_size(void) { return page_recording_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_replay) int purr_page_replay(const uint8_t *data, uint32_t size)\n"
    "{\n"
    "    return purr_embed_replay(page_embed, data, size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_inspect) const uint8_t *purr_page_inspect(void)\n"
    "{\n"
    "    return purr_embed_inspect(page_embed, &page_inspect_size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_inspect_size) uint32_t purr_page_inspect_size(void) { return page_inspect_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_checkpoint_save) const uint8_t *purr_page_checkpoint_save(void)\n"
    "{\n"
    "    return purr_embed_checkpoint_save_bytes(page_embed, &page_checkpoint_size, &page_checkpoint);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_checkpoint_size) uint32_t purr_page_checkpoint_size(void) { return page_checkpoint_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_checkpoint_load) int purr_page_checkpoint_load(const uint8_t *data, uint32_t size)\n"
    "{\n"
    "    return purr_embed_checkpoint_load_bytes(page_embed, data, size, &page_checkpoint);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_checkpoint) const purr_embed_checkpoint *purr_page_checkpoint(void) { return &page_checkpoint; }\n"
    "PURR_PAGE_EXPORT(purr_page_input_kept) const uint8_t *purr_page_input_kept(void) { return purr_embed_input_kept(page_embed, &page_input_size); }\n"
    "PURR_PAGE_EXPORT(purr_page_input_kept_size) uint32_t purr_page_input_kept_size(void) { return page_input_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_input_again) int purr_page_input_again(const uint8_t *data, uint32_t size) { return purr_embed_input_again(page_embed, data, size); }\n";

// ...and why a call did nothing, what became of the session, and the words every engine shows (purr/embed.h)
static const char page_says_exports[] =
    "\nstatic purr_embed_session_event page_session_event;\n"
    "PURR_PAGE_EXPORT(purr_page_refused) const char *purr_page_refused(void) { return purr_embed_refused(page_embed); }\n"
    "PURR_PAGE_EXPORT(purr_page_words) const char *purr_page_words(uint32_t kind) { return purr_embed_words(page_embed, (purr_embed_words_kind)kind); }\n"
    "PURR_PAGE_EXPORT(purr_page_session_next) const purr_embed_session_event *purr_page_session_next(void)\n"
    "{\n"
    "    return purr_embed_session_next(page_embed, &page_session_event) ? &page_session_event : NULL;\n"
    "}\n"
    "// Packets between players' machines. The next that came is its sender, its type and its bytes, in one\n"
    "static struct { uint32_t sender, type; uint8_t data[PURR_PACKET_BYTES]; } page_packet;\n"
    "static uint32_t page_packet_size;\n"
    "PURR_PAGE_EXPORT(purr_page_packet_type) uint32_t purr_page_packet_type(const char *name, const char *shape) { return purr_embed_packet_type(page_embed, name, shape); }\n"
    "PURR_PAGE_EXPORT(purr_page_hear_packets) int purr_page_hear_packets(const uint32_t *types, uint32_t count) { return purr_embed_hear_packets(page_embed, types, count); }\n"
    "PURR_PAGE_EXPORT(purr_page_send_packet) int purr_page_send_packet(uint32_t type, const uint32_t *players, uint32_t count, const void *data, uint32_t size)\n"
    "{\n"
    "    return purr_embed_send_packet(page_embed, type, players, count, data, size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_packet_next) const void *purr_page_packet_next(void)\n"
    "{\n"
    "    uint32_t size = 0;\n"
    "    const uint8_t *data = purr_embed_packet_next(page_embed, &page_packet.sender, &page_packet.type, &size);\n"
    "    if (!data) return NULL;\n"
    "    memcpy(page_packet.data, data, size);\n"
    "    page_packet_size = 2u * (uint32_t)sizeof(uint32_t) + size;\n"
    "    return &page_packet;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_packet_size) uint32_t purr_page_packet_size(void) { return page_packet_size; }\n";

// ...and for a dev server's page alone, edits shared with everyone in its match, a match that goes on in the
// page's next build, and a build registered for its Consensus room (purr/embed.h)
static const char page_share_exports[] =
    "\n"
    "static uint32_t page_carry_size;\n"
    "PURR_PAGE_EXPORT(purr_page_carry) const uint8_t *purr_page_carry(void) { return purr_embed_carry(page_embed, &page_carry_size); }\n"
    "PURR_PAGE_EXPORT(purr_page_carry_size) uint32_t purr_page_carry_size(void) { return page_carry_size; }\n"
    "PURR_PAGE_EXPORT(purr_page_carried) int purr_page_carried(const uint8_t *data, uint32_t size) { return purr_embed_carried(page_embed, data, size); }\n"
    "PURR_PAGE_EXPORT(purr_page_edits_next) const char *purr_page_edits_next(void) { return purr_embed_edits_next(page_embed); }\n"
    "PURR_PAGE_EXPORT(purr_page_edits_take) int purr_page_edits_take(const char *line) { return purr_embed_edits_take(page_embed, line); }\n"
    "\n"
    "// A Consensus room of a build its project doesn't know: the dev server registers it\n"
    "static struct { uint8_t simulation[32]; uint32_t players; } page_unregistered;\n"
    "PURR_PAGE_EXPORT(purr_page_consensus_registers) void purr_page_consensus_registers(int on) { purr_embed_consensus_registers(page_embed, on != 0); }\n"
    "PURR_PAGE_EXPORT(purr_page_consensus_unregistered) const void *purr_page_consensus_unregistered(void)\n"
    "{\n"
    "    return purr_embed_consensus_unregistered(page_embed, page_unregistered.simulation, &page_unregistered.players) ? &page_unregistered : NULL;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_consensus_registered) void purr_page_consensus_registered(const char *why) { purr_embed_consensus_registered(page_embed, why); }\n";

// ...and the match's network from Unity (purr/embed.h): what Unity's transport is asked for, and the batches of
// datagrams each way, which the jslib copies between the two programs' memories
static const char page_network_exports[] =
    "\n"
    "// The match's network from Unity (purr/embed.h): its state, and the batches of datagrams each way\n"
    "static purr_embed_network page_network;\n"
    "static uint32_t page_network_out_size;\n"
    "PURR_PAGE_EXPORT(purr_page_network) const purr_embed_network *purr_page_network(void)\n"
    "{\n"
    "    purr_embed_network_of(page_embed, &page_network);\n"
    "    return &page_network;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_network_address) void purr_page_network_address(uint32_t serial, const char *text)\n"
    "{\n"
    "    purr_embed_network_address(page_embed, serial, text);\n"
    "}\n"
    "// The Consensus room of a match on it, which the page reaches by itself, and who is in it\n"
    "static struct { uint64_t players[2]; uint32_t way; } page_roster;\n"
    "PURR_PAGE_EXPORT(purr_page_consensus_room) int purr_page_consensus_room(uint32_t serial, const char *route, uint32_t port, int create)\n"
    "{\n"
    "    return purr_embed_consensus_room(page_embed, serial, route, port, create != 0);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_consensus_roster) const void *purr_page_consensus_roster(void)\n"
    "{\n"
    "    page_roster.way = purr_embed_consensus_roster(page_embed, page_roster.players);\n"
    "    return &page_roster;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_network_failed) int purr_page_network_failed(uint32_t serial, uint32_t reason, const char *message)\n"
    "{\n"
    "    return purr_embed_network_failed(page_embed, serial, reason, message);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_network_place) int purr_page_network_place(uint32_t serial, uint32_t peer, const char *where)\n"
    "{\n"
    "    return purr_embed_network_place(page_embed, serial, peer, where);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_network_in) uint32_t purr_page_network_in(uint32_t serial, const uint8_t *records, uint32_t size)\n"
    "{\n"
    "    return purr_embed_network_in(page_embed, serial, records, size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_network_out) const uint8_t *purr_page_network_out(void)\n"
    "{\n"
    "    return purr_embed_network_out(page_embed, &page_network_out_size);\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_network_out_size) uint32_t purr_page_network_out_size(void) { return page_network_out_size; }\n";

// Who the players are (purr/embed.h's check of them), for a page with an authenticator. A check's number stays under
// 2^32: each is the next.
static const char page_auth_exports[] =
    "\nstatic purr_embed_check page_check;\n"
    "PURR_PAGE_EXPORT(purr_page_prove) void purr_page_prove(const uint8_t *proof, uint32_t size) { purr_embed_prove(page_embed, proof, size); }\n"
    "PURR_PAGE_EXPORT(purr_page_prove_failed) void purr_page_prove_failed(const char *message) { purr_embed_prove_failed(page_embed, message); }\n"
    "PURR_PAGE_EXPORT(purr_page_check_next) uint32_t purr_page_check_next(void)\n"
    "{\n"
    "    return purr_embed_check_next(page_embed, &page_check) ? (uint32_t)page_check.id : 0;\n"
    "}\n"
    "PURR_PAGE_EXPORT(purr_page_check_proof) const uint8_t *purr_page_check_proof(void) { return page_check.proof; }\n"
    "PURR_PAGE_EXPORT(purr_page_check_size) uint32_t purr_page_check_size(void) { return page_check.size; }\n"
    "PURR_PAGE_EXPORT(purr_page_check_answer) int purr_page_check_answer(uint32_t id, const uint8_t *account, uint32_t size, const char *message)\n"
    "{\n"
    "    return purr_embed_check_answer(page_embed, id, account, size, message);\n"
    "}\n";

// purr-game.js, for the page: the Purr config purr.js reads (the program waits for Unity's PurrRunner to start
// it, and its frames are Unity's), the program and its pack as base64, and purr.js. False after saying what's
// wrong.
static bool write_unity_script(const char *root, const char *program, const char *script_path, const char *pack, const bool release)
{
    char *runtime_path = path_join(root, release ? "web/purr.release.js" : "web/purr.js");
    char *runtime = sys_read_file(runtime_path, NULL);
    free(runtime_path);
    size_t wasm_len = 0, pack_len = 0;
    char *wasm = sys_read_file(program, &wasm_len);
    char *packed = pack ? sys_read_file(pack, &pack_len) : NULL;
    bool ok = false;
    FILE *f = NULL;
    if (!runtime || !wasm) {
        say_error("the web page's files are missing from %s/web; reinstall purr", root);
        goto done;
    }
    strip_reloading(runtime);
    f = fopen(script_path, "wb");
    if (!f) {
        say_cant_write(script_path);
        goto done;
    }
    fputs("// Generated by purr unity --web. Purr's program for a Unity WebGL player's page, which Purr's package for Unity\n"
          "// puts in it before Unity's own: it runs as the player's PurrRunner says (Purr.jslib).\n"
          "var Purr = window.Purr = Object.assign(window.Purr || {}, {\n"
          "    wait: true, pageFrames: true,\n"
          "});\n", f);
    char *encoded = page_payload(wasm, wasm_len, release);
    fprintf(f, "const PURR_PROGRAM = \"%s\";\n", encoded);
    free(encoded);
    if (packed) {
        char *pack_encoded = page_payload(packed, pack_len, release);
        fprintf(f, "const PURR_PACK = \"%s\";\n", pack_encoded);
        free(pack_encoded);
    }
    fputs(runtime, f);
    ok = fclose(f) == 0;
    f = NULL;
    if (!ok) say_cant_write(script_path);
done:
    if (f) fclose(f);
    free(runtime);
    free(wasm);
    free(packed);
    return ok;
}

static bool write_wasm_main(const build *b, const char *main_c, const bool shares)
{
    if (b->replay_library) return sys_write_text(main_c, "#include \"game.h\"\n#include \"purr/consensus_replay.h\"\n");
    char escaped[512];
    c_string(escaped, sizeof escaped, b->name);
    size_t capacity = sizeof page_main + sizeof page_dev_exports + strlen(escaped) + sizeof page_exports + sizeof page_work_exports + sizeof page_read_exports
                        + sizeof page_asset_exports + sizeof page_travel_exports
                        + sizeof page_network_exports + sizeof page_share_exports + sizeof page_auth_exports
                        + sizeof page_says_exports;
    const size_t plain = sizeof page_plain_exports / sizeof page_plain_exports[0];
    for (size_t i = 0; i < plain; i++) capacity += strlen(page_plain_exports[i]);
    char *text = malloc(capacity);
    if (!text) abort();
    snprintf(text, capacity, page_main, escaped);
    strcat(text, page_exports);
    for (size_t i = 0; i < plain; i++) strcat(text, page_plain_exports[i]);
    if (b->opts->dev) strcat(text, page_dev_exports);
    strcat(text, page_work_exports);
    strcat(text, page_read_exports);
    strcat(text, page_asset_exports);
    strcat(text, page_travel_exports);
    strcat(text, page_network_exports);
    if (shares) strcat(text, page_share_exports);
    strcat(text, page_auth_exports);
    strcat(text, page_says_exports);
    const bool wrote = sys_write_text(main_c, text);
    free(text);
    return wrote;
}

// The WebAssembly program with the game in it, from the game's C generated into `gen`, linked into `program`.
// `prefix` names its objects in the cache. `shares`: for a dev server, with page_share_exports.
static bool build_page_program(build *b, const char *gen, const char *program, const char *prefix, const bool shares)
{
    bool ok = false;
    char *main_c = path_join(gen, "main.c");
    char *game_c = path_join(gen, "game.c");
    file_list objects = {0};
    c_side c = {0};
    compiles list = {0};
    if (!generate(b, gen, false, &list) || !write_wasm_main(b, main_c, shares)) goto done;
    char object[64];
    snprintf(object, sizeof object, "%s-game.o", prefix);
    add_file(&objects, path_join(b->cache, object));
    snprintf(object, sizeof object, "%s-main.o", prefix);
    add_file(&objects, path_join(b->cache, object));
    ok = queue_game(b, &list, gen, game_c, main_c, &objects, &c) && run_compiles(b, &list) && find_libraries(b, &c)
         && link_objects(b, &objects, &c, program, false, NULL, NULL);
done:
    free_compiles(&list);
    free_game_c(&c);
    free_files(&objects);
    free(game_c);
    free(main_c);
    return ok;
}

// purr unity --web: the game as Purr's program for a Unity WebGL player (purr-game.js), with unity.json. Once.
static int purr_unity_web(const char *root, const build_options *opts)
{
    build b = {0};
    if (!build_setup(&b, root, opts, false)) return 1;
    char *dir = path_absolute(opts->output);
    char *gen = path_join(b.cache, "gen-unity");
    sys_mkdirs(dir);
    sys_mkdirs(gen);
    int code = 1;
    char *program = path_join(b.cache, "unity.wasm");
    char *script = path_join(dir, "purr-game.js");
    char *map = path_join(dir, "unity.json");
    char *pack = NULL;
    unity_built built = {0};
    if (unity_built_same(&b, gen, dir, "web", NULL, &built)) {
        unity_built_made(&built);
        return unity_built_said(&built, "the game for Unity's WebGL player", dir);
    }
    if (!build_page_program(&b, gen, program, "unity", false)) goto done;
    pack = pack_of(gen);
    if (!write_unity_script(root, program, script, pack, opts->distribution)) goto done;
    const char *mapped = b.unity_map ? b.unity_map : "{\"assets\": []}\n";
    if (!sys_write_file(map, mapped, strlen(mapped))) {
        say_cant_write(map);
        goto done;
    }
    write_game_hash(gen, dir);
    if (!write_unity_identity(&b, dir, opts->release)) goto done;
    static const char *const left[] = {"purr-game.js", "unity.json", "game-hash", "made-by"};
    for (size_t i = 0; i < sizeof left / sizeof left[0]; i++) unity_built_output(&built, dir, left[i]);
    if (opts->release) unity_built_output(&built, dir, UNITY_PLAYER_SIMULATION);
    unity_built_keep(&b, &built);
    unity_built_made(&built);
    say_done("built the game for Unity's WebGL player in %s", dir);
    code = 0;
done:
    unity_built_free(&built);
    free(pack);
    free(map);
    free(script);
    free(program);
    free(gen);
    free(dir);
    return code;
}

#include "web_module.inc"

static bool link_android(const build *b, const file_list *objects, const c_side *c, const char *output);

// A Unity Android player's game: for each of Android's CPUs, one library, libpurr_game.so, which Unity's package
// loads by its name. It's the game with purr/embed.h's host in it (one copy of the engine, as a page's program has),
// and the game's pack inside it, read where the system maps the library, as a player's files are inside its APK. Into
// <-o>/android/<abi>, with the libraries the game's own C links beside it, and the map of Unity's prefabs and scenes
// in <-o>/unity.json. The package's build processor puts them in the player.
static const char unity_android_library[] =
    "// Generated by purr. Do not edit.\n"
    "#define PURR_HAS_EMBED 1 // purr/run.h's table has purr_game_embed and the layout\n"
    "#include \"game.h\"\n"
    "#include \"purr/run.h\"\n"
    "\n"
    "PURR_HOST_EXPORT const purr_host_game *purr_host_library(void)\n"
    "{\n"
    "    return &purr_host_game_api;\n"
    "}\n"
    "\n"
    "// How this build lays out what the host reads the game through\n"
    "PURR_HOST_EXPORT uint64_t purr_host_library_shape(void)\n"
    "{\n"
    "    return PURR_HOST_SHAPE;\n"
    "}\n"
    "\n"
    "// The platform layer's library names a program's main, which this library has none of: its process is Unity's,\n"
    "// so nothing calls this one\n"
    "__attribute__((visibility(\"hidden\"))) int main(void)\n"
    "{\n"
    "    return 0;\n"
    "}\n"
    "\n";

typedef struct other_libraries {
    const char *folder;
    const file_list *made; // What this build put there
    bool ok;
} other_libraries;

static void remove_other_library(void *user, const char *name, const bool is_dir)
{
    other_libraries *o = user;
    if (is_dir || !has_extension(name, ".so")) return;
    char *path = path_join(o->folder, name);
    bool made = false;
    for (int i = 0; i < o->made->count && !made; i++) made = path_compare(o->made->items[i], path) == 0;
    if (!made && !sys_remove(path)) {
        say_error("can't delete %s, which the game no longer has; close what has it open and build again", path);
        o->ok = false;
    }
    free(path);
}

static int purr_unity_android(const char *root, const build_options *opts)
{
    build b = {0};
    if (!build_setup(&b, root, opts, false)) return 1;
    android_ndk ndk;
    if (!android_find_ndk(root, &ndk)) return 1;
    char *dir = path_absolute(opts->output);
    char *gen = path_join(b.cache, "gen-unity");
    sys_mkdirs(dir);
    sys_mkdirs(gen);
    unity_built built = {0};
    if (unity_built_same(&b, gen, dir, "android", ndk.sysroot, &built)) {
        unity_built_made(&built);
        return unity_built_said(&built, "the game for Unity's Android player", dir);
    }
    if (!generate(&b, gen, true, NULL)) return 1;
    // The library's own C: the game's table, and its pack's bytes. The pack's stamp is in the text, so a pack that
    // changed is compiled in again.
    char *pack = pack_of(gen);
    char *main_c = path_join(gen, "library.c");
    char *game_c = path_join(gen, "game.c");
    const bool packed = sys_exists(pack);
    char escaped[4096];
    c_string(escaped, sizeof escaped, pack);
    for (char *at = escaped; *at; at++) {
        if (*at == '\\' && at[1] == '\\') { // The assembler takes a path with forward slashes on any system
            *at = '/';
            memmove(at + 1, at + 2, strlen(at + 2) + 1);
        }
    }
    const size_t room = sizeof unity_android_library + strlen(escaped) * 2 + 1024;
    char *text = malloc(room);
    if (!text) abort();
    if (packed) {
        snprintf(text, room,
                 "%s"
                 "// The game's pack (stamp %016llx), as the build made it\n"
                 "__asm__(\".section .rodata.purr_pack,\\\"a\\\"\\n\"\n"
                 "        \".balign 16\\n\"\n"
                 "        \".globl purr_unity_pack_start\\n\"\n"
                 "        \".hidden purr_unity_pack_start\\n\"\n"
                 "        \"purr_unity_pack_start:\\n\"\n"
                 "        \".incbin \\\"%s\\\"\\n\"\n"
                 "        \".globl purr_unity_pack_end\\n\"\n"
                 "        \".hidden purr_unity_pack_end\\n\"\n"
                 "        \"purr_unity_pack_end:\\n\"\n"
                 "        \".byte 0\\n\"\n"
                 "        \".text\\n\");\n"
                 "extern const uint8_t purr_unity_pack_start[], purr_unity_pack_end[];\n"
                 "\n"
                 "PURR_HOST_EXPORT const uint8_t *purr_host_library_pack(uint64_t *size)\n"
                 "{\n"
                 "    *size = (uint64_t)(purr_unity_pack_end - purr_unity_pack_start);\n"
                 "    return purr_unity_pack_start;\n"
                 "}\n",
                 unity_android_library, (unsigned long long)sys_file_stamp(pack), escaped);
    } else {
        snprintf(text, room,
                 "%s"
                 "// A game with no assets has no pack\n"
                 "PURR_HOST_EXPORT const uint8_t *purr_host_library_pack(uint64_t *size)\n"
                 "{\n"
                 "    *size = 0;\n"
                 "    return NULL;\n"
                 "}\n",
                 unity_android_library);
    }
    const bool wrote = sys_write_text(main_c, text);
    free(text);
    if (!wrote) {
        say_cant_write(main_c);
        return 1;
    }
    char *cache = b.cache;
    char *out = path_join(dir, "android");
    for (int abi = 0; abi < ANDROID_ABIS; abi++) {
        char target_flag[64];
        snprintf(target_flag, sizeof target_flag, "--target=%s-linux-android" ANDROID_API, android_arches[abi]);
        build_target.flag = target_flag;
        build_target.sysroot_flag = format("--sysroot=%s", ndk.sysroot, NULL);
        build_target.builtins = ndk.builtins[abi];
        b.abi = abi;
        char *abi_cache = path_join(cache, "unity");
        b.cache = path_join(abi_cache, android_abis[abi]);
        free(abi_cache);
        sys_mkdirs(b.cache);
        b.engine_built = false;
        b.engine = (file_list){0};
        file_list objects = {0};
        add_file(&objects, path_join(b.cache, "game.o"));
        add_file(&objects, path_join(b.cache, "library.o"));
        compiles list = {0};
        c_side c = {0};
        char *into = path_join(out, android_abis[abi]);
        sys_mkdirs(into);
        char *library = path_join(into, "libpurr_game.so");
        const bool ok = queue_game(&b, &list, gen, game_c, main_c, &objects, &c) && run_compiles(&b, &list) && find_libraries(&b, &c)
            && link_android(&b, &objects, &c, library);
        unity_built_output(&built, NULL, library);
        if (ok) {
            copy_dynamic(&c, into);
            for (int i = 0; i < c.dynamic.count; i++) unity_built_output(&built, into, path_base(c.dynamic.items[i]));
            // Unity's package puts every library here in the app: one an earlier build linked and this one doesn't goes
            other_libraries others = {into, &built.outputs, true};
            sys_list(into, remove_other_library, &others);
            if (!others.ok) return 1;
        }
        free(library);
        free(into);
        free_game_c(&c);
        free_files(&objects);
        if (!ok) {
            build_target = (target){0};
            return 1;
        }
    }
    build_target = (target){0};
    char *map = path_join(dir, "unity.json");
    const char *mapped = b.unity_map ? b.unity_map : "{\"assets\": []}\n";
    if (!sys_write_file(map, mapped, strlen(mapped))) {
        say_cant_write(map);
        return 1;
    }
    free(map);
    write_game_hash(gen, dir);
    if (!write_unity_identity(&b, dir, opts->release)) return 1;
    static const char *const left[] = {"unity.json", "game-hash", "made-by"};
    for (size_t i = 0; i < sizeof left / sizeof left[0]; i++) unity_built_output(&built, dir, left[i]);
    if (opts->release) unity_built_output(&built, dir, UNITY_PLAYER_SIMULATION);
    unity_built_keep(&b, &built);
    unity_built_made(&built);
    unity_built_free(&built);
    free(out);
    free(pack);
    free(main_c);
    free(game_c);
    say_done("built the game for Unity's Android player in %s", dir);
    return 0;
}

// ---------------------------------------------------------------------------
// purr unity --ios: a Unity iOS player's game, as sources. An iOS game is linked into the player (a static library:
// iOS loads no library of an app's by name), and what compiles for iOS is Xcode's clang with Apple's SDK, on a Mac. So
// purr compiles nothing here, on any system: into <-o>/ios/Purr go the game's generated C, its packages' C, the
// engine's sources and the platform layer's (src/platform/src: purr/embed.h's host, files, UDP and rooms), and
// <-o>/ios/Purr/sources.txt lists each file to compile with its flags, the determinism flags
// among them, as purr would compile it. Unity's package adds them to the Xcode project it exports (PurrIosBuild), which
// then builds on a Mac that has no purr. The game's pack goes to <-o>/ios/pack, a file in the app.
//
// sources.txt: `purr sources 1`, then a line each, tab-separated:
//   framework <name>           a system framework to link
//   source <path> <flags>      a file to compile, from the folder's root, with its flags; `@` in a flag is the folder
// Nothing in it is iOS's but the frameworks: a console's project would take the same folder.

typedef struct tree_copy {
    const char *from, *to;
    const char *const *extensions; // NULL for every file
    bool ok;
} tree_copy;

static void copy_tree_entry(void *user, const char *name, const bool is_dir)
{
    tree_copy *t = user;
    if (!t->ok || name[0] == '.') return;
    char *from = path_join(t->from, name), *to = path_join(t->to, name);
    if (is_dir) {
        tree_copy inner = {from, to, t->extensions, true};
        sys_list(from, copy_tree_entry, &inner);
        t->ok = inner.ok;
    } else {
        bool wanted = !t->extensions;
        for (int i = 0; !wanted && t->extensions[i]; i++) wanted = has_extension(name, t->extensions[i]);
        if (wanted) {
            sys_mkdirs(t->to);
            if (!sys_copy_file(from, to)) {
                say_error("can't copy %s to %s", from, to);
                t->ok = false;
            }
        }
    }
    free(from);
    free(to);
}

// Copies the files of `from` and its folders that have one of `extensions` into `to`, laid out the same.
static bool copy_tree(const char *from, const char *to, const char *const *extensions)
{
    tree_copy t = {from, to, extensions, true};
    sys_list(from, copy_tree_entry, &t);
    return t.ok;
}

static bool is_slash(const char c)
{
    return c == '/' || c == '\\';
}

// What follows `base` in `path`, when `path` is inside it, whichever way their slashes lean; else NULL.
static const char *path_under(const char *path, const char *base)
{
    size_t i = 0;
    for (; base[i]; i++) {
        if (is_slash(base[i]) ? !is_slash(path[i]) : path[i] != base[i]) return NULL;
    }
    if (i && is_slash(base[i - 1])) return path + i;
    return is_slash(path[i]) ? path + i + 1 : NULL;
}

static void put_slashed(sb *out, const char *path)
{
    for (; *path; path++) sb_printf(out, "%c", *path == '\\' ? '/' : *path);
}

// A file purr would compile, as a line of sources.txt: where it is in the folder (`placed`), and of its compiler's
// arguments the ones that say how its code is made (the language, the determinism flags, the optimization, macros and
// the two folders of headers), not this machine's target, debugger or paths.
static void put_source(sb *out, const build *b, const compile_job *job, const char *placed)
{
    static const char *const kept[] = {"-fno-fast-math", "-ffp-contract=off", "-w", "-nostdinc++", "-fno-exceptions",
                                       "-fno-rtti", "-fno-threadsafe-statics", NULL};
    sb_put(out, "source\t");
    put_slashed(out, placed);
    sb_put(out, "\t");
    bool first = true;
    for (int i = 0; i < job->a.count; i++) {
        const char *a = job->a.items[i];
        const char *flag = NULL;
        char macro[1024];
        if (strncmp(a, "-std=", 5) == 0 || (a[0] == '-' && a[1] == 'O')) flag = a;
        else if (strcmp(a, "-D") == 0 && i + 1 < job->a.count) {
            snprintf(macro, sizeof macro, "-D%s", job->a.items[++i]);
            flag = macro;
        } else if (strncmp(a, "-D", 2) == 0) flag = a;
        else if (strncmp(a, "-I", 2) == 0) flag = strcmp(a + 2, b->include) == 0 ? "-I@/include" : "-I@/game";
        for (int k = 0; !flag && kept[k]; k++) {
            if (strcmp(a, kept[k]) == 0) flag = a;
        }
        if (!flag) continue;
        sb_printf(out, "%s%s", first ? "" : " ", flag);
        first = false;
    }
    sb_put(out, "\n");
}

typedef struct platform_sources {
    sb *out;
    bool dev;
    const char *base; // <root>/src/platform
} platform_sources;

static void put_platform_source(void *user, const char *source)
{
    const platform_sources *p = user;
    const char *rest = path_under(source, p->base);
    if (!rest) return;
    sb_put(p->out, "source\tplatform/");
    put_slashed(p->out, rest);
    sb_put(p->out, "\t");
    if (!p->dev && strstr(rest, "embed_console.c")) sb_put(p->out, "-DPURR_NO_CONSOLE ");
    sb_put(p->out, "-std=c17 -fno-fast-math -ffp-contract=off -w -O2 -I@/include -I@/platform/src\n");
}

static int purr_unity_ios(const char *root, const build_options *opts)
{
    build b = {0};
    if (!build_setup(&b, root, opts, false)) return 1;
    char *platform = path_join(root, "src/platform");
    char *embedded = path_join(platform, "src/embed.c");
    if (!sys_exists(embedded)) {
        say_error("this installation can't build iOS games: %s is missing", platform);
        say_note("reinstall purr, or build the package preset if you're in purr's repo");
        return 1;
    }
    free(embedded);
    char *dir = path_absolute(opts->output);
    char *gen = path_join(b.cache, "gen-unity");
    sys_mkdirs(dir);
    sys_mkdirs(gen);
    unity_built built = {0};
    if (unity_built_same(&b, gen, dir, "ios", NULL, &built)) {
        unity_built_made(&built);
        return unity_built_said(&built, "the game for Unity's iOS player", dir);
    }
    if (!generate(&b, gen, true, NULL)) return 1;
    char *main_c = path_join(gen, "library.c");
    char *game_c = path_join(gen, "game.c");
    if (!sys_write_text(main_c, "// Generated by purr. Do not edit.\n"
                                "#define PURR_HAS_EMBED 1 // purr/run.h's table has purr_game_embed and the layout\n"
                                "#include \"game.h\"\n"
                                "#include \"purr/run.h\"\n"
                                "\n"
                                "// The game, linked into the program that runs it (purr_embed_desc.game)\n"
                                "PURR_HOST_EXPORT const purr_host_game *purr_host_library(void)\n"
                                "{\n"
                                "    return &purr_host_game_api;\n"
                                "}\n"
                                "PURR_HOST_EXPORT uint64_t purr_host_library_shape(void) { return PURR_HOST_SHAPE; }\n")) {
        say_cant_write(main_c);
        return 1;
    }
    // Every file of the build, as purr would compile it: nothing here was compiled before, so each is listed
    char *cache = b.cache;
    b.cache = path_join(cache, "unity-ios");
    sys_remove_tree(b.cache);
    sys_mkdirs(b.cache);
    file_list objects = {0};
    add_file(&objects, path_join(b.cache, "game.o"));
    add_file(&objects, path_join(b.cache, "library.o"));
    compiles list = {0};
    c_side c = {0};
    if (!queue_game(&b, &list, gen, game_c, main_c, &objects, &c)) return 1;
    char *out = path_join(dir, "ios");
    char *purr = path_join(out, "Purr");
    sys_remove_tree(out);
    sys_mkdirs(purr);
    char *engine = path_join(root, "src/engine");
    static const char *const code[] = {".c", ".cpp", ".cc", ".cxx", ".h", ".hpp", ".hh", ".hxx", ".inl", ".inc", NULL};
    char *to_include = path_join(purr, "include"), *to_engine = path_join(purr, "engine"), *to_game = path_join(purr, "game");
    char *to_platform = path_join(purr, "platform");
    bool ok = copy_tree(b.include, to_include, NULL) && copy_tree(engine, to_engine, code) && copy_tree(gen, to_game, code)
        && copy_tree(platform, to_platform, code);
    sb text = {0};
    sb_put(&text, "purr sources 1\nframework\tSecurity\nframework\tCoreFoundation\n");
    for (int i = 0; i < list.count && ok; i++) {
        const compile_job *job = &list.items[i];
        const char *source = job->made[0], *rest;
        char *placed = NULL;
        if ((rest = path_under(source, engine))) placed = format("engine/%s", rest, NULL);
        else if ((rest = path_under(source, gen))) placed = format("game/%s", rest, NULL);
        for (int p = 0; !placed && p < b.packages.count; p++) {
            if (!(rest = path_under(source, b.packages.items[p].folder))) continue;
            // Its C with the headers beside it, once for the package
            char *sub = format("packages/%s", b.packages.items[p].name, NULL);
            char *to = path_join(purr, sub);
            if (!sys_exists(to)) ok = copy_tree(b.packages.items[p].folder, to, code);
            placed = format("%s/%s", sub, rest);
            free(to);
            free(sub);
        }
        if (!placed && (rest = path_under(source, b.folder))) {
            char *to = path_join(purr, "own");
            if (!sys_exists(to)) ok = copy_tree(b.folder, to, code);
            placed = format("own/%s", rest, NULL);
            free(to);
        }
        if (!placed) {
            say_error("can't add %s to an iOS player: it's outside the game, its packages and purr", source);
            ok = false;
            break;
        }
        put_source(&text, &b, job, placed);
        free(placed);
    }
    platform_sources listed = {&text, opts->dev, platform};
    char *platform_folder = path_join(platform, ""); // Ending in a slash, as folder_find takes one
    if (ok) folder_find(platform_folder, ".c", put_platform_source, &listed);
    free(platform_folder);
    // Prebuilt libraries are the project's own to add: purr can't tell an iOS one from a Mac's
    file_list libraries = own_files_of(b.folder, library_extensions);
    for (int p = 0; p < b.packages.count; p++) {
        file_list more = own_files_of(b.packages.items[p].folder, library_extensions);
        for (int i = 0; i < more.count; i++) add_file(&libraries, more.items[i]);
        free_files(&more);
    }
    for (int i = 0; i < libraries.count; i++) {
        say_warning_at(libraries.items[i], 1, 1,
                       "purr doesn't add libraries to iOS players. If the game's C needs it, add an iOS "
                       "build of it to the Xcode project");
    }
    free_files(&libraries);
    char *manifest = path_join(purr, "sources.txt");
    if (ok && !sys_write_file(manifest, text.data ? text.data : "", text.len)) {
        say_cant_write(manifest);
        ok = false;
    }
    char *pack = pack_of(gen), *packed = path_join(out, "pack");
    if (ok && sys_exists(pack) && !sys_copy_file(pack, packed)) {
        say_error("can't copy %s to %s", pack, packed);
        ok = false;
    }
    char *map = path_join(dir, "unity.json");
    const char *mapped = b.unity_map ? b.unity_map : "{\"assets\": []}\n";
    if (ok && !sys_write_file(map, mapped, strlen(mapped))) {
        say_cant_write(map);
        ok = false;
    }
    if (ok) ok = write_unity_identity(&b, dir, opts->release);
    if (ok) {
        write_game_hash(gen, dir);
        // The sources are a tree: its list, which is written last of it, and the files beside the tree stand for it
        static const char *const left[] = {"ios/Purr/sources.txt", "ios/pack", "unity.json", "game-hash", "made-by"};
        for (size_t i = 0; i < sizeof left / sizeof left[0]; i++) unity_built_output(&built, dir, left[i]);
        if (opts->release) unity_built_output(&built, dir, UNITY_PLAYER_SIMULATION);
        unity_built_keep(&b, &built);
        unity_built_made(&built);
        say_done("wrote the game for Unity's iOS player in %s", dir);
    }
    unity_built_free(&built);
    free_compiles(&list);
    free_game_c(&c);
    free_files(&objects);
    free(b.cache);
    b.cache = cache;
    return ok ? 0 : 1;
}

// While the game's code doesn't build, the C# of its components still comes: a project starts with code that spawns a
// Unity prefab, which doesn't build until the prefab is made, which needs the component the code declares. So after a
// build that failed, purr unity builds the game's declarations alone (--declarations, quietly: the errors are the
// build's own) into <-o>/declared, which writes the project's Packages/dev.purrnet.cheetah.generated from them. Nothing runs that
// build: the editor's game goes on with its last, and the next build that works writes the C# again.
static void write_unity_declarations(const run *r)
{
    const build_options *opts = r->b.opts;
    if (!opts->unity_assets) return;
    char *dir = path_join(r->dir, "declared");
    // The meshes, terrains and AnimatorControllers its scenes name, which the editor exports before its next build,
    // are listed by this build where the editor reads them (UNITY_MESHES_WANTED beside the build's own): on a fresh
    // Library the build fails until they're exported, so a list left in declared/ alone would never be exported
    char *declared = path_join(dir, UNITY_MESHES_WANTED);
    sys_remove(declared);
    build_declarations(opts, r->b.folder, dir, "--declarations", opts->distribution ? "--distribution" : opts->release ? "--release" : NULL);
    if (!opts->release) {
        char *list = sys_read_file(declared, NULL);
        if (list) {
            write_unity_wanted(r->dir, list);
            free(list);
        }
    }
    free(declared);
    free(dir);
}

// The game's schedule beside an editor's build (schedule.json), for its Schedule window, its hints and its profiler to
// read with nothing started: what `purr schedule <folder> --assets <assets> --json` prints of the game this build is of.
// The build's own compile writes it as it checks the game (codegen_options.schedule_to, build.schedule): one front end,
// and the schedule is of the very game the library is of (with what its build code made, and without its `dev`
// declarations, which a build that isn't a dev one leaves out and purr schedule shows). A player's game (--release) has
// none.
//
// Its names and places are the developer's, by the maps the front ends wrote beside their Purr, and a map can change
// with the Purr as it was: a line added over a method in C#. Such a compile builds nothing, so what purrc said of the
// game is kept beside it (gen/schedule.marks) and the file is made of that again.
#define SCHEDULE_FILE "schedule.json"
#define SCHEDULE_MARKS "schedule.marks"

// The file made of `marked`, left alone where it says what the file says. Whether it's there.
static bool write_schedule(const char *dir, const char *marked)
{
    sb json = {0}; // The arena's
    char *to = path_join(dir, SCHEDULE_FILE);
    const bool written = schedule_made(marked, NULL, &json) && write_if_changed(to, json.data, json.len);
    if (!written) sys_remove(to);
    free(to);
    return written;
}

// Into place once the build is done, where the game built, and no file otherwise, so a window never shows another
// game's schedule as this one's: with none to read it asks purr itself, which says what is wrong
static void keep_schedule(const char *dir, const char *gen, const char *marked)
{
    char *marks = path_join(gen, SCHEDULE_MARKS);
    if (marked && write_schedule(dir, marked)) {
        write_if_changed(marks, marked, strlen(marked));
    } else {
        sys_remove(marks);
        char *file = path_join(dir, SCHEDULE_FILE);
        sys_remove(file);
        free(file);
    }
    free(marks);
}

// A build that found the game as the last left it: a compile of the developer's code can have written a map or its hints
// again and left the Purr as it was, so the file is made again. (Not by the files' times: one put back has its old one.)
static void renew_schedule(const char *dir, const char *gen)
{
    char *marks = path_join(gen, SCHEDULE_MARKS);
    size_t len = 0;
    char *marked = sys_read_file(marks, &len);
    if (marked) write_schedule(dir, marked);
    free(marked);
    free(marks);
}

static void built_of_left(void *user, const char *path) { unity_built_output(user, NULL, path); }

// What an editor's library was made of, beside it. False where that isn't known, as a file was saved while it was built:
// it has the record of no build then, and the next one builds again.
static bool built_of_library(run *r, unity_built *u)
{
    if (!r->b.of) return true;
    char library[64], pack[64] = "";
    snprintf(library, sizeof library, "game-%u%s", (unsigned)r->builds, library_suffix(r->b.opts));
    if (r->packs) snprintf(pack, sizeof pack, "pack-%u", (unsigned)r->packs);
    const double step = generation_clock();
    const bool known = built_of_end(r->b.of, r->b.layout ? r->b.layout : "", NULL, library, pack, u ? built_of_left : NULL, u);
    generation_time("what it was made of", step);
    built_of_free(r->b.of);
    r->b.of = NULL;
    return known;
}

// What a once-build of the game's library for Unity leaves (purr_unity), for its record: the newest library and
// pack, the host, what Unity's package reads beside them, and the C# written of the game into the project, which
// a build that writes nothing must find as it left it (a player's build, --release, writes none).
static void unity_library_outputs(const run *r, unity_built *u)
{
    char name[64];
    snprintf(name, sizeof name, "game-%u%s", (unsigned)r->builds, library_suffix(r->b.opts));
    unity_built_output(u, r->dir, name);
    if (r->packs) {
        snprintf(name, sizeof name, "pack-%u", (unsigned)r->packs);
        unity_built_output(u, r->dir, name);
    }
    const char *const beside[] = {embed_library(r->b.opts), "schema.json", "unity.json", "outline.json", "local-uses.json",
                                         "game-hash", "made-by"};
    for (size_t i = 0; i < sizeof beside / sizeof beside[0]; i++) unity_built_output(u, r->dir, beside[i]);
    for (int i = 0; i < r->beside.count; i++) unity_built_output(u, r->dir, r->beside.items[i]);
    if (r->b.opts->release) unity_built_output(u, r->dir, UNITY_PLAYER_SIMULATION);
    if (!r->b.opts->release && r->b.unity_objects) unity_built_output(u, r->dir, UNITY_OBJECTS_FILE); // The editor's hint's
    if (!r->b.opts->release && r->b.unity_meshes) unity_built_output(u, r->dir, UNITY_MESHES_WANTED); // ...and its exports' list
    if (!r->b.opts->unity_assets || r->b.opts->release) return;
    char *assets = path_absolute(r->b.opts->unity_assets);
    char *project = path_dir(assets);
    char *package = path_join(project, "Packages/dev.purrnet.cheetah.generated/");
    static const char *const kinds[] = {".cs", ".json", ".asmdef"}; // Not Unity's own .meta of each
    for (size_t i = 0; i < sizeof kinds / sizeof kinds[0]; i++) folder_find(package, kinds[i], add_file, &u->outputs);
    unity_built_output(u, project, UNITY_SCHEMA_FILE); // ...and what's kept of it
    unity_built_output(u, project, UNITY_COMPONENTS_FILE);
    free(package);
    free(project);
    free(assets);
}

// What a file of a once-build's is to a player that ships it, and what the player calls it: the newest library and pack
// without their numbers, the host, the libraries the game's C links, what the map and the schema are read from, and
// which purr built it. False for what is the editor's alone.
static bool ships_as(const build *b, const char *name, char as[256], const char **kind)
{
    const char *suffix = library_suffix(b->opts);
    snprintf(as, 256, "%s", name);
    if (strncmp(name, "game-", 5) == 0 && has_extension(name, suffix)) {
        *kind = "game";
        snprintf(as, 256, "game%s", suffix);
    } else if (strncmp(name, "pack-", 5) == 0) {
        *kind = "pack";
        snprintf(as, 256, "pack");
    } else if (strcmp(name, embed_library(b->opts)) == 0) *kind = "host";
    else if (strcmp(name, "schema.json") == 0) *kind = "schema";
    else if (strcmp(name, "made-by") == 0) *kind = "made-by";
    else if (strcmp(name, "unity.json") == 0 && b->opts->unity_assets) *kind = "map";
    else if (has_extension(name, suffix)) *kind = "library";
    else return false;
    return true;
}

// The build `u` tells of, given to whoever ships it: said as the command's outputs, and with --staged put in that
// folder under the names a player loads them by. A file is written only where it differs from what the last build put
// there, and one of the last's that this one hasn't goes: <-o>/staged.txt lists them, so nothing else there is touched.
// False after saying what's wrong.
#define UNITY_STAGED_FILE "staged.txt"

static bool unity_ship(const build *b, const char *dir, const unity_built *u)
{
    char *staged = b->opts->staged ? path_absolute(b->opts->staged) : NULL;
    char *list = path_join(dir, UNITY_STAGED_FILE);
    char *had = staged ? sys_read_file(list, NULL) : NULL;
    sb now = {0};
    bool ok = !staged || sys_mkdirs(staged);
    if (!ok) say_error("can't make %s", staged);
    if (staged) sb_printf(&now, "%s\n", staged);
    const bool there = had && now.data && strncmp(had, now.data, now.len) == 0;
    for (int i = 0; i < u->outputs.count && ok; i++) {
        const char *from = u->outputs.items[i], *kind = NULL;
        char *folder = path_dir(from);
        char as[256];
        const bool ships = path_compare(folder, dir) == 0 && sys_exists(from) && ships_as(b, path_base(from), as, &kind);
        free(folder);
        if (!ships) continue;
        if (!staged) {
            say_made(kind, from);
            continue;
        }
        char *to = path_join(staged, as);
        char line[320];
        snprintf(line, sizeof line, "%s\t%016llx\t%016llx\n", as, (unsigned long long)sys_file_stamp(from), (unsigned long long)sys_file_stamp(to));
        if (!there || !strstr(had, line)) {
            ok = sys_copy_file(from, to);
            if (!ok) say_error("can't copy %s to %s; check that nothing has it open and the disk has room", from, to);
            snprintf(line, sizeof line, "%s\t%016llx\t%016llx\n", as, (unsigned long long)sys_file_stamp(from), (unsigned long long)sys_file_stamp(to));
        }
        sb_put(&now, line);
        if (ok) say_made(kind, to);
        free(to);
    }
    // What the last build put there and this one hasn't
    for (char *line = ok && there ? strchr(had, '\n') : NULL; line && line[1];) {
        char *name = line + 1, *tab = strchr(name, '\t');
        line = strchr(name, '\n');
        if (!tab || !line || tab > line) break;
        *tab = '\0';
        char *still = format("\n%s\t", name, NULL);
        char *gone = path_join(staged, name);
        if (!strstr(now.data, still)) ok = sys_remove(gone) || !sys_exists(gone);
        if (!ok) say_error("can't delete %s, which the game no longer has; close what has it open and build again", gone);
        free(gone);
        free(still);
    }
    if (staged && !(ok && sys_write_text(list, now.data))) sys_remove(list); // Without it, the next build copies each again
    free(had);
    free(list);
    free(staged);
    return ok;
}

typedef struct older_builds {
    uint32_t builds, packs;
    file_list names;
} older_builds;

static void find_older_build(void *user, const char *name, const bool is_dir)
{
    older_builds *o = user;
    const bool pack = strncmp(name, "pack-", 5) == 0;
    if (is_dir || (!pack && strncmp(name, "game-", 5) != 0)) return;
    uint64_t n = 0;
    const char *at = name + 5;
    for (; *at >= '0' && *at <= '9' && n <= UINT32_MAX; at++) n = n * 10u + (uint64_t)(*at - '0');
    // game-<n>.<what a build leaves beside its library>, pack-<n>: no other name (game-hash, a link's game-<n>.tmp
    // is of a build past the newest)
    if (at == name + 5 || (pack ? *at != '\0' : *at != '.') || n >= (pack ? o->packs : o->builds)) return;
    add_file(&o->names, name);
}

// After a once-build: the libraries and packs before the newest, which nothing will load again, go. A watching
// purr keeps the one before its newest for the game that may still be starting with it; a once-build's reader
// takes the newest as it finds it. One a running game has loaded can't go on Windows and stays, for the next
// once-build to take away; elsewhere it goes, and the game that runs it keeps what it loaded.
static void remove_older_builds(const run *r)
{
    older_builds o = {r->builds, r->packs, {0}};
    sys_list(r->dir, find_older_build, &o);
    for (int i = 0; i < o.names.count; i++) {
        char *path = path_join(r->dir, o.names.items[i]);
        sys_remove(path);
        free(path);
    }
    free_files(&o.names);
}

// purr unity --declarations: the game's types alone, and the C# made of them (write_unity_declarations).
static int purr_unity_declared(const char *root, const build_options *opts)
{
    run r = {0};
    r.b.editor_libraries = editor_defaults(opts); // Before setup, as the build it's for has it: one engine, compiled once
    if (!build_setup(&r.b, root, opts, true)) return 1;
    if (!opts->watch) made_by(&r.b, r.b.made_by_cached); // One installation stamp for the whole build
    r.dir = path_absolute(opts->output);
    r.gen = path_join(r.dir, "gen");
    if (!sys_mkdirs(r.gen)) return 1;
    r.builds = highest_numbered(r.dir, "game-", library_suffix(opts));
    r.packs = highest_numbered(r.dir, "pack-", "");
    return write_unity_library(&r) && build_library(&r) && write_unity_schema(&r) ? 0 : 1;
}

// The Editor requests this only for an authorized player build, in a fresh
// private folder. Never take the staged DLL, which contains debug paths.
// No pack or other native dependency is part of this single-file format.
static bool replay_library(run *r, const char *simulation)
{
    if (!for_windows(r->b.opts) || r->builds || r->packs) return false;
    r->b.replay_library = true;
    if (!write_unity_library(r) || !build_library(r) || r->builds != 1 || r->packs ||
        strcmp(simulation, r->b.info.simulation) || !write_unity_identity(&r->b, r->dir, true)) return false;
    char *source = build_path(r, 1, ".dll");
    char *target = path_join(r->dir, "replay.dll");
    const bool ok = sys_rename(source, target);
    free(source);
    free(target);
    return ok;
}

// What a replay file is built with, whatever it's built of
static build_options replay_options(const build_options *said)
{
    build_options opts = *said;
    opts.output = NULL;
    opts.web = opts.unity = opts.embed = true;
    opts.release = opts.distribution = true;
    opts.server = opts.server_strip_assets = true;
    opts.batch = true; // Nothing of the project is written: the game's own build did
    return opts;
}

// Whether what was compiled is the simulation the game's build has (NULL for any): else says so
static bool replay_is(const build *b, const char *simulation)
{
    if (!simulation || strcmp(simulation, b->info.simulation) == 0) return true;
    say_error("the game in %s is simulation %s, not %s, so nothing was written. Build the game again, "
              "then run purr replay with the same purr, folder, packages, --define and --dev as that build",
              b->folder, b->info.simulation, simulation);
    return false;
}

// purr replay: the file a Consensus match is watched with after it ends. Its format is
// purrnet.dev's: "PRW1", the program's and the pack's sizes, then both. The program is WebAssembly with the match alone
// in it, so one file is every engine's and every system's. Server codegen takes the simulation's asset graph once that
// identity is fixed. Everything it is made with stays in the build's cache, and a build that isn't of the wanted
// simulation (NULL for any) leaves no file.
static bool replay_file(build *b, const char *root, const build_options *opts, const char *simulation, const char *output)
{
    bool ok = false;
    char *gen = NULL, *program = NULL, *pack = NULL, *wasm = NULL, *packed = NULL, *file = NULL, *fresh = NULL;
    size_t wasm_len = 0, pack_len = 0;
    if (sys_exists(output) && !sys_remove(output)) { // Never an older game's file after a build that failed
        say_error("can't replace %s; close what has it open", output);
        goto done;
    }
    if (!build_setup(b, root, opts, false)) goto done;
    gen = path_join(b->cache, "gen");
    program = path_join(b->cache, "replay.wasm");
    pack = pack_of(gen);
    if (!sys_mkdirs(gen) || (sys_exists(pack) && !sys_remove(pack))) {
        say_error("can't write in %s", gen);
        goto done;
    }
    if (!build_page_program(b, gen, program, "replay", false) || !replay_is(b, simulation)) goto done;
    wasm = sys_read_file(program, &wasm_len);
    packed = sys_exists(pack) ? sys_read_file(pack, &pack_len) : NULL;
    if (!wasm || (sys_exists(pack) && !packed)) {
        say_error("can't read %s", wasm ? pack : program);
        goto done;
    }
    if (wasm_len > UINT32_MAX || pack_len > UINT32_MAX || wasm_len > SIZE_MAX - 12u - pack_len) {
        say_error("the match and its assets are 4 GB or more, which a replay file can't hold");
        goto done;
    }
    file = malloc(12u + wasm_len + pack_len);
    if (!file) abort();
    memcpy(file, "PRW1", 4);
    for (int i = 0; i < 4; i++) {
        file[4 + i] = (char)(uint8_t)(wasm_len >> (8 * i));
        file[8 + i] = (char)(uint8_t)(pack_len >> (8 * i));
    }
    memcpy(file + 12, wasm, wasm_len);
    if (pack_len) memcpy(file + 12 + wasm_len, packed, pack_len);
    char *folder = path_dir(output);
    const bool made = sys_mkdirs(folder);
    free(folder);
    fresh = path_join(b->cache, "replay.prw");
    if (!made || !sys_write_file(fresh, file, 12u + wasm_len + pack_len) || !sys_copy_file(fresh, output)) {
        sys_remove(output);
        say_cant_write(output);
        goto done;
    }
    say_done("built the match's replay file, %s", output);
    say_made("replay", output);
    ok = true;
done:
    free(fresh);
    free(file);
    free(packed);
    free(wasm);
    free(pack);
    free(program);
    free(gen);
    return ok;
}

// The working folder of a build from a source is the one its texts' paths are from: back out of it before it's removed
typedef struct source_visit {
    char *work, *from;
    replay_source source;
    build_options opts;
} source_visit;

static bool source_enter(source_visit *v, const char *path, const build_options *opts)
{
    *v = (source_visit){.work = fetch_work_folder(), .from = path_absolute("."), .opts = *opts};
    if (!source_read(path, v->work, &v->source)) return false;
    v->opts.folder = v->source.folder;
    v->opts.unity_assets = v->opts.project_packages = NULL; // What they gave is in the source
    v->opts.scene = v->source.scene;
    v->opts.dev = v->source.dev;
    v->opts.defines = (const char *const *)v->source.defines.items;
    v->opts.define_count = v->source.defines.count;
    asset_files_use_fetched(true);
    if (sys_enter(v->source.at ? v->source.at : v->work)) return true;
    say_cant_write(v->work);
    return false;
}

static void source_leave(source_visit *v)
{
    asset_files_use_fetched(false);
    sys_enter(v->from);
    sys_remove_tree(v->work);
    source_free(&v->source);
    free(v->from);
    free(v->work);
}

// Compiles the game with none of its C, which is all a source is made of
static bool replay_compiled(build *b, const char *root, const build_options *opts)
{
    if (!build_setup(b, root, opts, false)) return false;
    char *gen = path_join(b->cache, "gen");
    bool ok = sys_mkdirs(gen);
    if (!ok) say_error("can't write in %s", gen);
    ok = ok && generate(b, gen, false, NULL);
    free(gen);
    return ok;
}

// Whether the source at `path` is of the simulation `b` is: the game compiled again, of what's in it alone. False after
// saying what's wrong.
static bool source_check(const char *root, const build *of, const char *path)
{
    source_visit v;
    build_step("checking the game's source");
    bool ok = source_enter(&v, path, of->opts);
    say_errors_alone(true); // Its warnings are said
    if (ok) {
        build b = {.replay_library = true, .source = &v.source};
        ok = replay_compiled(&b, root, &v.opts);
        if (ok && strcmp(b.info.simulation, of->info.simulation) != 0) {
            say_error("the game built from its source is simulation %s, not %s", b.info.simulation, of->info.simulation);
            ok = false;
        }
        free_asset_paths(&b.info);
    }
    say_errors_alone(false);
    source_leave(&v);
    return ok;
}

int purr_replay(const char *root, const build_options *said, const char *simulation, const char *source)
{
    char *output = said->output ? path_absolute(said->output) : NULL, *source_output = source ? path_absolute(source) : NULL;
    const build_options opts = replay_options(said);
    replay_source taken = {0};
    build b = {.replay_library = true, .taken = source ? &taken : NULL};
    bool ok = false;
    if (source && sys_exists(source_output) && !sys_remove(source_output)) {
        say_error("can't replace %s; close what has it open", source_output);
        goto done;
    }
    if (output ? !replay_file(&b, root, &opts, simulation, output) : !replay_compiled(&b, root, &opts) || !replay_is(&b, simulation)) goto done;
    if (source) {
        char *folder = path_dir(source_output), *fresh = path_join(b.cache, "replay.prs");
        ok = source_write(&b, &taken, fresh) && source_check(root, &b, fresh);
        if (ok && (!sys_mkdirs(folder) || !sys_copy_file(fresh, source_output))) {
            sys_remove(source_output);
            say_cant_write(source_output);
            ok = false;
        }
        free(folder);
        free(fresh);
        if (!ok) goto done;
        say_done("wrote what a replay file is made of, %s", source_output);
        say_made("source", source_output);
    }
    ok = true;
done:
    source_free(&taken);
    free(output);
    free(source_output);
    return ok ? 0 : 1;
}

bool purr_is_source(const char *path)
{
    return has_extension(path, ".prs") && !sys_is_dir(path);
}

int purr_replay_again(const char *root, const build_options *said)
{
    char *output = path_absolute(said->output), *path = path_absolute(said->folder);
    const build_options opts = replay_options(said);
    source_visit v;
    bool ok = source_enter(&v, path, &opts);
    if (ok) {
        build b = {.replay_library = true, .source = &v.source};
        ok = replay_file(&b, root, &v.opts, NULL, output);
    }
    source_leave(&v);
    free(output);
    free(path);
    return ok ? 0 : 1;
}

static void source_count_entry(void *user, const char *name, const bool is_dir)
{
    (void)name;
    (void)is_dir;
    ++*(int *)user;
}

int purr_replay_unpack(const char *source, const char *to)
{
    char *folder = path_absolute(to);
    int there = 0;
    if (sys_is_dir(folder)) sys_list(folder, source_count_entry, &there);
    if (there || (sys_exists(folder) && !sys_is_dir(folder))) {
        say_error("%s isn't an empty folder. Name one that is, or that isn't there yet", folder);
        free(folder);
        return 1;
    }
    replay_source s;
    bool ok = sys_mkdirs(folder) && source_read(source, folder, &s);
    // What a front end gave as text too, each where its path says, for whoever reads it
    for (int i = 0; ok && i < s.text_count; i++) {
        const char *name = s.texts[i].path;
        char *path = NULL;
        if (source_name_ok(name)) path = path_join(s.at, name);
        else {
            char other[32];
            snprintf(other, sizeof other, "texts/%d.purr", i);
            path = path_join(folder, other);
        }
        char *in = path_dir(path);
        ok = sys_mkdirs(in) && sys_write_text(path, s.texts[i].text);
        if (!ok) say_cant_write(path);
        free(in);
        free(path);
    }
    if (ok) {
        say_done("unpacked the game of simulation %s, built with purr %s, in %s", s.simulation, s.version, folder);
        say_made("folder", folder);
        source_free(&s);
    }
    free(folder);
    return ok ? 0 : 1;
}

static int unity_desktop(const char *root, const build_options *opts, file_list *index);

int purr_unity(const char *root, const build_options *opts)
{
    if (opts->web) return purr_unity_web(root, opts);
    if (opts->android) return purr_unity_android(root, opts);
    if (opts->ios) return purr_unity_ios(root, opts);
    // One run of purr is one look at the project: what each step asks of its files is answered from the walk made here
    if (opts->unity_assets) unity_assets_walk_begin(opts->unity_assets);
    file_list index = {0};
    const int result = opts->declarations ? purr_unity_declared(root, opts) : unity_desktop(root, opts, &index);
    free_files(&index);
    if (opts->unity_assets) unity_assets_walk_end();
    return result;
}

static int unity_desktop(const char *root, const build_options *opts, file_list *index)
{
    run r = {0};
    double step = generation_clock();
    r.b.editor_libraries = editor_defaults(opts); // Before setup selects the default Apple SDK
    if (!build_setup(&r.b, root, opts, true)) return 1;
    generation_time("setup", step);
    step = generation_clock();
    made_by(&r.b, r.b.made_by_cached); // One installation stamp for the whole build
    generation_time("purr's stamp", step);
    r.dir = path_absolute(opts->output);
    r.gen = path_join(r.dir, "gen");
    if (!sys_mkdirs(r.gen)) {
        say_error("can't make %s", r.gen);
        return 1;
    }
    // A running game swaps in a build numbered past the one it runs: go on from what's there
    r.builds = highest_numbered(r.dir, "game-", library_suffix(opts));
    r.packs = highest_numbered(r.dir, "pack-", "");
    if (opts->unity_assets && opts->distribution) {
        const char *simulation = sys_env("PURR_CONSENSUS_PLAYER");
        if (simulation) {
            if (replay_library(&r, simulation)) return 0;
            say_error("private replay requires a matching self-contained Windows simulation without a pack or native extensions");
            return 1;
        }
    }
    // A follower's private scratch build has different inputs on every edit. Never use or populate the project's
    // once-build cache, regenerate scripts, or fall back to a declarations build on an error.
    if (opts->unity_assets && !opts->release && sys_env("PURR_PLAY_INPUTS")) {
        char *cache = path_absolute("Library/Purr");
        if (strcmp(cache, r.dir) == 0) {
            say_error("use a private output folder for a shared Play build");
            free(cache);
            return 1;
        }
        r.b.play_cache = cache;
        r.b.of = built_of_begin(&r.b, r.dir);
        const bool ok = write_unity_library(&r) && build_library(&r) && write_unity_schema(&r);
        if (ok) built_of_library(&r, NULL);
        else built_of_free(r.b.of);
        free(cache);
        return ok ? 0 : 1;
    }
    if (packages_unity_assets(r.b.folder)) {
        step = generation_clock();
        char *dir = path_join(r.b.folder, "");
        folder_find_own(dir, "", index_source, index);
        free(dir);
        r.b.unity_sources_index = index;
        generation_time("the project's files", step);
    }
    // A build of a project as the last one left it writes nothing
    unity_built built = {0};
    step = generation_clock();
    if (unity_built_same(&r.b, r.gen, r.dir, for_another_system(opts) ? "linux" : "library", NULL, &built)) {
        if (!opts->release) renew_schedule(r.dir, r.gen);
        built_of_stands(r.dir);
        const bool shipped = unity_ship(&r.b, r.dir, &built);
        const int code = unity_built_said(&built, "the game for Unity", r.dir);
        return shipped ? code : 1;
    }
    generation_time("whether it's built", step);
    if (!write_unity_library(&r)) return 1;
    r.embed_host = true;
    r.b.schedule_wanted = !opts->release;
    r.b.of = built_of_begin(&r.b, r.dir);
    if (!build_library(&r) || !write_unity_schema(&r)) {
        built_of_free(r.b.of);
        write_unity_declarations(&r);
        keep_schedule(r.dir, r.gen, NULL);
        return 1;
    }
    step = generation_clock();
    write_game_hash(r.gen, r.dir);
    if (!write_unity_identity(&r.b, r.dir, opts->release)) return 1;
    remove_older_builds(&r);
    keep_schedule(r.dir, r.gen, r.b.schedule);
    if (r.b.schedule) unity_built_output(&built, r.gen, SCHEDULE_MARKS); // (The file made of it follows the maps too)
    unity_library_outputs(&r, &built);
    if (built_of_library(&r, &built) && components_stand(&r.b)) unity_built_keep(&r.b, &built);
    const bool shipped = unity_ship(&r.b, r.dir, &built);
    unity_built_free(&built);
    generation_time("the build's record", step);
    if (!shipped) return 1;
    say_done("built the game for Unity in %s", r.dir);
    return 0;
}

// ---------------------------------------------------------------------------
// `purr run --web`: purr serves the game's page on this machine, which asks
// it for the newest build four times a second and starts each new one in the
// running one's place (platform/web/purr.js).

typedef struct web_run {
    run r;
    char *page;
    uint32_t restarts; // Times `r` was typed: the page starts the game over when it changes
    char status[48];
    char *program; // The newest build, read when first asked for
    size_t program_size;
    uint32_t program_build;
    char *pack;    // The newest pack of assets, likewise
    size_t pack_size;
    uint32_t pack_number;
    char *tweaks; // A dev build's tweaks as purrc last worked them out (<gen>/game_tweaks.bin), and a hash of them
    size_t tweaks_size;
    uint32_t tweaks_stamp;
    char *checkpoint; // The checkpoint the page last asked for, and the game's checkpoints' names, a line each
    size_t checkpoint_size;
    char *checkpoint_names;
    // Without watching, the built page's program and pack beside it, and their paths
    char *files[2];
    size_t file_sizes[2];
    char *file_paths[2];
} web_run;

// The game's program for the page: purr/host.h's loop, going on from where
// the last build left it.
static bool write_web_main(const run *r)
{
    char title[600];
    title_field(title, sizeof title, r->b.opts, r->b.name);
    char text[2048];
    snprintf(text, sizeof text,
             "// Generated by purr. Do not edit.\n"
             "#include \"game.h\"\n"
             "#include \"purr/run.h\"\n"
             "\n"
             "extern const purr_layout purr_game_layout;\n"
             "\n"
             "int main(int argc, char **argv)\n"
             "{\n"
             "    static purr_host_game game;\n"
             "    game = purr_host_game_api;\n"
             "    game.layout = &purr_game_layout;\n"
             "    purr_host_run_web(&(purr_run_desc){%s, .argc = argc, .argv = argv}, &game);\n"
             "}\n",
             title);
    char *path = path_join(r->gen, "main.c");
    const bool ok = sys_write_text(path, text);
    free(path);
    return ok;
}

// The page: the package's shell, and purr.js as it is, hot reloading and all,
// which loads the program from purr. `args` (--host, --join, --connect, ending with NULL)
// go to the game.
static char *web_page(const char *root, const char *folder, const char *const *args)
{
    char *script_path = path_join(root, "web/purr.js");
    char *shell = page_shell(root, folder);
    char *logo = shell ? page_logo(folder) : NULL;
    char *script = sys_read_file(script_path, NULL);
    free(script_path);
    const char *slot = shell ? strstr(shell, "{{{ SCRIPT }}}") : NULL;
    if (!slot || !logo || !script) {
        if (slot && logo) say_error("the web page's files are missing from %s/web; reinstall purr", root);
        free(shell);
        free(logo);
        free(script);
        return NULL;
    }
    char arguments[512];
    page_arguments(arguments, sizeof arguments, args);
    char before[600];
    snprintf(before, sizeof before, "<script>\nPurr.reload = true;\n%s", arguments);
    const char *after = "</script>";
    const size_t n = (size_t)(slot - shell) + strlen(logo) + strlen(before) + strlen(script) + strlen(after)
                   + strlen(slot + strlen("{{{ SCRIPT }}}")) + 1;
    char *page = malloc(n);
    if (!page) abort();
    snprintf(page, n, "%.*s%s%s%s%s%s", (int)(slot - shell), shell, logo, before, script, after,
             slot + strlen("{{{ SCRIPT }}}"));
    free(shell);
    free(logo);
    free(script);
    return page;
}

// What a query's `key=` holds, %-decoded, into `out`: false if it isn't there or doesn't fit
static bool query_value(const char *query, const char *key, char *out, const size_t size)
{
    const size_t n = strlen(key);
    for (const char *at = query; at && *at; at = strchr(at, '&') ? strchr(at, '&') + 1 : NULL) {
        if (strncmp(at, key, n) != 0 || at[n] != '=') continue;
        size_t o = 0;
        for (const char *c = at + n + 1; *c && *c != '&'; c++) {
            int byte = (unsigned char)*c;
            if (byte == '%' && isxdigit((unsigned char)c[1]) && isxdigit((unsigned char)c[2])) {
                const char hex[3] = {c[1], c[2], '\0'};
                byte = (int)strtol(hex, NULL, 16);
                c += 2;
            } else if (byte == '+') {
                byte = ' ';
            }
            if (o + 1 >= size) return false;
            out[o++] = (char)byte;
        }
        out[o] = '\0';
        return true;
    }
    return false;
}

// The dev menu of a page, which has no files of this machine, writing a tweak's value into its .tweaks file:
// `/tweak?file=...&name=...&value=...`. The file is a .tweaks file in the game's folder, the name a tweak's, and
// the value one expression, as purr_tweaks_save writes it; the watch loop then works the tweaks out again.
static bool write_page_tweak(const web_run *w, const char *query)
{
    char file[1024], name[256], value[512];
    if (!query_value(query, "file", file, sizeof file) || !query_value(query, "name", name, sizeof name)
        || !query_value(query, "value", value, sizeof value))
        return false;
    const size_t n = strlen(file);
    if (n < 8 || strcmp(file + n - 7, ".tweaks") != 0 || strstr(file, "..") || !asset_path_under(file, w->r.b.folder))
        return false;
    for (const char *c = name; *c; c++)
        if (!isalnum((unsigned char)*c) && *c != '_' && *c != '.') return false;
    for (const char *c = value; *c; c++)
        if (*c == ';' || *c == '\n' || *c == '\r' || *c == '/') return false; // One value, with nothing after it
    return purr_tweaks_write(file, name, value);
}

// The tweaks' values file purrc last wrote, read again when it changed: its stamp, 0 for none
static uint32_t read_page_tweaks(web_run *w)
{
    char *path = path_join(w->r.gen, "game_tweaks.bin");
    size_t size = 0;
    char *bytes = sys_read_file(path, &size);
    free(path);
    if (!bytes) return w->tweaks_stamp = 0;
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < size; i++) h = (h ^ (uint8_t)bytes[i]) * 16777619u;
    h |= 1u;
    free(w->tweaks);
    w->tweaks = bytes;
    w->tweaks_size = size;
    return w->tweaks_stamp = h;
}

// A dev build's checkpoints for a page, which has no files of this machine (purr/checkpoint.h): in the game's
// `checkpoints` folder, named by letters, digits, '-', '_' and '.' (not first)
static bool page_checkpoint_name(const char *query, char *name, const size_t size)
{
    if (!query_value(query, "name", name, size) || !name[0] || strlen(name) >= 64u) return false;
    for (const char *c = name; *c; c++)
        if (!isalnum((unsigned char)*c) && *c != '-' && *c != '_' && (*c != '.' || c == name)) return false;
    return true;
}

typedef struct page_checkpoint {
    char name[64];
    int64_t when;
} page_checkpoint;

// Which kind a query asks for: a checkpoint's file (no kind, or `kind=checkpoint`) or a recording's
// (`kind=recording`), by its extension; NULL for another
static const char *page_checkpoint_kind(const char *query)
{
    char kind[32];
    if (!query || !query_value(query, "kind", kind, sizeof kind) || strcmp(kind, "checkpoint") == 0) return ".checkpoint";
    return strcmp(kind, "recording") == 0 ? ".recording" : NULL;
}

typedef struct page_checkpoints {
    const char *folder;
    const char *extension;
    page_checkpoint *found;
    size_t count, capacity;
} page_checkpoints;

static void page_checkpoint_found(void *user, const char *file, const bool is_dir)
{
    page_checkpoints *l = user;
    const size_t n = strlen(file), suffix = strlen(l->extension);
    if (is_dir || n <= suffix || n - suffix >= 64u || strcmp(file + n - suffix, l->extension) != 0) return;
    if (l->count == l->capacity) {
        l->capacity = l->capacity ? l->capacity * 2u : 16u;
        l->found = realloc(l->found, l->capacity * sizeof *l->found);
        if (!l->found) abort();
    }
    page_checkpoint *c = &l->found[l->count++];
    memcpy(c->name, file, n - suffix);
    c->name[n - suffix] = '\0';
    char *path = path_join(l->folder, file);
    c->when = sys_mtime(path);
    free(path);
}

static int page_checkpoint_newest(const void *a, const void *b)
{
    const page_checkpoint *x = a, *y = b;
    if (x->when != y->when) return x->when > y->when ? -1 : 1;
    return strcmp(x->name, y->name);
}

// `/checkpoints`: their names, newest first, a line each; `/checkpoint?name=...`: one's bytes; a POST to it saves one.
// With `kind=recording`, a recording's (a match's ticks) beside them instead.
static bool answer_checkpoint(web_run *w, const char *path, const uint8_t *body, const size_t size, serve_reply *reply)
{
    const char *query = strchr(path, '?');
    const char *extension = page_checkpoint_kind(query ? query + 1 : NULL);
    if (!extension) return false;
    char *folder = path_join(w->r.b.folder, "checkpoints");
    char name[64];
    bool answered = true;
    if (!body && (strcmp(path, "/checkpoints") == 0 || strncmp(path, "/checkpoints?", 13) == 0)) {
        page_checkpoints l = {folder, extension, NULL, 0, 0};
        sys_list(folder, page_checkpoint_found, &l);
        if (l.count) qsort(l.found, l.count, sizeof *l.found, page_checkpoint_newest);
        free(w->checkpoint_names);
        const size_t capacity = l.count * sizeof l.found[0].name + 1u;
        w->checkpoint_names = malloc(capacity);
        if (!w->checkpoint_names) abort();
        size_t at = 0;
        for (size_t i = 0; i < l.count; i++) {
            const size_t length = strlen(l.found[i].name);
            memcpy(w->checkpoint_names + at, l.found[i].name, length);
            at += length;
            w->checkpoint_names[at++] = '\n';
        }
        w->checkpoint_names[at] = '\0';
        free(l.found);
        *reply = (serve_reply){200, "text/plain; charset=utf-8", w->checkpoint_names, at};
    } else if (strncmp(path, "/checkpoint?", 12) == 0 && page_checkpoint_name(path + 12, name, sizeof name)) {
        char file[96];
        snprintf(file, sizeof file, "%s%s", name, extension);
        char *at = path_join(folder, file);
        if (body) {
            // Written whole beside it, then in its place, as a native run writes one
            char *part = path_join(folder, "saving.part");
            const bool saved = sys_mkdirs(folder) && sys_write_file(part, (const char *)body, size) && sys_replace(part, at);
            if (saved) *reply = (serve_reply){200, "text/plain; charset=utf-8", "", 0};
            else say_error("can't write the page's checkpoint %s to %s", name, at);
            free(part);
        } else {
            free(w->checkpoint);
            w->checkpoint = sys_read_file(at, &w->checkpoint_size);
            if (w->checkpoint) *reply = (serve_reply){200, "application/octet-stream", w->checkpoint, w->checkpoint_size};
        }
        free(at);
    } else {
        answered = false;
    }
    free(folder);
    return answered;
}

static void answer_web(void *user, const char *path, const uint8_t *body, const size_t size, serve_reply *reply)
{
    web_run *w = user;
    if (w->r.b.opts->watch && answer_checkpoint(w, path, body, size, reply)) return;
    if (body) return; // No other POST
    char newest[64], pack[64];
    snprintf(newest, sizeof newest, "/game-%u.wasm", (unsigned)w->r.builds);
    snprintf(pack, sizeof pack, "/pack-%u", (unsigned)w->r.packs);
    if (strcmp(path, "/") == 0) {
        *reply = (serve_reply){200, "text/html; charset=utf-8", w->page, strlen(w->page)};
        return;
    }
    for (int i = 0; i < 2; i++) { // A built page's program and pack
        if (w->files[i] && path[0] == '/' && strcmp(path + 1, path_base(w->file_paths[i])) == 0) {
            *reply = (serve_reply){200, i ? "application/octet-stream" : "application/wasm", w->files[i], w->file_sizes[i]};
            return;
        }
    }
    if (w->r.b.opts->watch && strcmp(path, "/build") == 0) {
        // The newest build, how often to start over, the newest pack of assets (0 for none), and the tweaks' values
        // (0 for none)
        snprintf(w->status, sizeof w->status, "%u %u %u %u", (unsigned)w->r.builds, (unsigned)w->restarts,
                 (unsigned)w->r.packs, (unsigned)read_page_tweaks(w));
        *reply = (serve_reply){200, "text/plain; charset=utf-8", w->status, strlen(w->status)};
    } else if (w->r.b.opts->watch && strcmp(path, "/tweaks") == 0) {
        if (w->tweaks) *reply = (serve_reply){200, "application/octet-stream", w->tweaks, w->tweaks_size};
    } else if (w->r.b.opts->watch && strncmp(path, "/tweak?", 7) == 0) {
        if (write_page_tweak(w, path + 7)) *reply = (serve_reply){200, "text/plain; charset=utf-8", "", 0};
        else say_error("can't write the page's tweak");
    } else if (w->r.packs && strcmp(path, pack) == 0) {
        if (w->pack_number != w->r.packs) {
            char *file = path_join(w->r.dir, pack + 1);
            free(w->pack);
            w->pack = sys_read_file(file, &w->pack_size);
            w->pack_number = w->pack ? w->r.packs : 0;
            free(file);
        }
        if (w->pack) *reply = (serve_reply){200, "application/octet-stream", w->pack, w->pack_size};
    } else if (w->r.b.opts->watch && strcmp(path, newest) == 0) {
        if (w->program_build != w->r.builds) {
            char *file = build_path(&w->r, w->r.builds, ".wasm");
            free(w->program);
            w->program = sys_read_file(file, &w->program_size);
            w->program_build = w->program ? w->r.builds : 0;
            free(file);
        }
        if (w->program) *reply = (serve_reply){200, "application/wasm", w->program, w->program_size};
    }
}

static int run_web(const char *root, const build_options *opts, const bool open_page, const char *const *args)
{
    web_run w = {0};
    run *r = &w.r;
    r->web = true;
    if (opts->watch) {
        if (!build_setup(&r->b, root, opts, false)) return 1;
        open_run(r, true);
        w.page = web_page(root, r->b.folder, args);
        if (!w.page || !write_web_main(r) || !build_library(r)) return 1;
    } else {
        char *page = build_game(root, opts, args);
        if (!page) return 1;
        w.page = sys_read_file(page, NULL);
        if (!opts->single_file) { // ...and what it downloads
            w.file_paths[0] = page_sibling(page, "wasm");
            w.file_paths[1] = page_sibling(page, "pack");
            for (int i = 0; i < 2; i++) w.files[i] = sys_read_file(w.file_paths[i], &w.file_sizes[i]);
        }
        free(page);
        if (!w.page) return 1;
        r->b.opts = opts;
    }

    uint16_t port = 0;
    serve *server = serve_open(&port);
    if (!server) {
        say_error("can't start a local server for the game's page");
        return 1;
    }
    char url[64];
    snprintf(url, sizeof url, "http://127.0.0.1:%u/", (unsigned)port);
    end_build_feedback(true);
    say_done("the game is at %s", url); // The VS Code extension reads the address from this line
    if (opts->watch) say_done("save to reload; r + Enter to restart; Ctrl+C to stop");
    else say_done("Ctrl+C stops serving the page");
    fflush(stdout);
    if (open_page && !sys_open_in_browser(url)) say_error("couldn't open a browser; open %s yourself", url);
    if (opts->watch) sys_read_lines();

    uint64_t stamp = opts->watch ? game_stamp(&r->b) : 0;
    uint64_t assets = opts->watch ? asset_stamp(&r->b) : 0;
    int64_t changed_at = -1, assets_changed_at = -1;
    for (;;) {
        serve_poll(server, 250, answer_web, &w);
        if (!opts->watch) continue;
        if (typed_restart()) w.restarts++;
        const uint64_t now = game_stamp(&r->b);
        if (now != stamp) {
            stamp = now;
            changed_at = sys_now_ms();
            continue;
        }
        const uint64_t assets_now = asset_stamp(&r->b);
        if (assets_now != assets) {
            assets = assets_now;
            assets_changed_at = sys_now_ms();
            continue;
        }
        if (changed_at >= 0 && sys_now_ms() - changed_at >= SETTLE_MS) {
            changed_at = -1;
            assets_changed_at = -1;
            if (build_library(r)) say_done("rebuilt; the page is reloading");
            else say_info("the page keeps running its last build");
            fflush(stdout);
        } else if (assets_changed_at >= 0 && sys_now_ms() - assets_changed_at >= SETTLE_MS) {
            assets_changed_at = -1;
            if (r->b.info.assets_affect_match) {
                if (build_library(r)) say_done("rebuilt; the page is reloading");
                else say_info("the page keeps running its last build");
                fflush(stdout);
            } else {
                repack(r);
            }
        }
    }
}

int purr_run_web(const char *root, const build_options *opts, const bool open_page, const char *const *args)
{
    begin_build_feedback();
    const int code = run_web(root, opts, open_page, args);
    end_build_feedback(code == 0);
    return code;
}

// ---------------------------------------------------------------------------
// Android: the library a Unity Android player loads (purr_unity_android), linked for one of Android's CPUs. It is
// the game with the platform layer, built for Android in the package (lib/android/<abi>), the game's libraries
// for that CPU, and Android's own. purr/embed.h's functions are kept in it for Unity's package to call; the process
// and its exit are Unity's.
static bool link_android(const build *b, const file_list *objects, const c_side *c, const char *output)
{
    char step[80], shown[96];
    snprintf(step, sizeof step, "linking Android %s", android_abis[b->abi]);
    snprintf(shown, sizeof shown, "optimizing across files and linking Android %s", android_abis[b->abi]);
    build_step_shown(step, b->generated_lto ? shown : NULL);
    char *lib_dir = path_join(b->root, "lib/android");
    char *abi_dir = path_join(lib_dir, android_abis[b->abi]);
    char *platform_lib = path_join(abi_dir, "libpurr_platform.a");
    free(lib_dir);
    if (!sys_exists(platform_lib)) {
        say_error("this installation can't build Android games: %s is missing", abi_dir);
        say_note("reinstall purr, or build the android-package presets if you're in purr's repo");
        free(abi_dir);
        free(platform_lib);
        return false;
    }
    args a = {0};
    arg_compiler(&a, b->compiler);
    arg(&a, build_target.flag);
    arg(&a, build_target.sysroot_flag);
    arg(&a, "-shared");
    char *lto_cache = NULL, *lto_jobs = NULL;
    generated_lto_flags(&a, b, &lto_cache, &lto_jobs);
    for (int i = 0; i < objects->count; i++) arg(&a, objects->items[i]);
    for (int i = 0; i < c->objects.count; i++) arg(&a, c->objects.items[i]);
    for (int i = 0; i < c->link.count; i++) arg(&a, c->link.items[i]);
    for (int i = 0; i < b->engine.count; i++) arg(&a, b->engine.items[i]);
    arg(&a, platform_lib);
    arg(&a, "-o");
    arg(&a, output);
    build_flags(&a, b->opts, b->generated_lto && splits_plumbing(b) ? C_GENERATED : C_GAME);
    // A release and a distribution collect unused sections
    if (b->opts->release || b->opts->distribution) arg(&a, "-Wl,--gc-sections");
    // A C function nothing defines fails here, not when the player starts; pages of 16 KiB, as Android 15's
    // devices can have.
    static const char *const flags[] = {"-fuse-ld=lld", "-Wl,--no-undefined",
                                        "-Wl,-z,max-page-size=16384", "-nodefaultlibs", "-lc", "-lm", "-ldl",
                                        "-landroid", "-llog", NULL};
    // Each of the embed's functions, from the platform layer's library, which links only what's asked for
    file_list keep = {0};
    for (int i = 0; embed_exports[i]; i++) {
        if (!b->opts->dev && !strcmp(embed_exports[i], "purr_embed_console")) continue;
        char *flag = format("-Wl,-u,%s", embed_exports[i], NULL);
        add_file(&keep, flag);
        free(flag);
    }
    for (int i = 0; i < keep.count; i++) arg(&a, keep.items[i]);
    arg_list(&a, flags);
    arg(&a, build_target.builtins);
    char *beside = path_join(b->cache, "libpurr_game.so"); // What the output's folder has goes in the app
    const int code = run_link(a.items, beside);
    free(beside);
    free_files(&keep);
    free(abi_dir);
    free(platform_lib);
    if (code == -1) say_error("couldn't start %s; check that the compiler exists and can run", b->compiler);
    // What the link may have lacked: a library that doesn't say it's Android's
    for (int i = 0; code > 0 && i < c->unsure.count; i++) {
        const char *path = c->unsure.items[i];
        if (has_extension(path, ".so")) {
            say_note("left out %s because it looks built for Linux (no .note.android.ident); build it "
                     "with the Android NDK", path);
        } else {
            say_note("left out %s because it may be built for Linux; use a shared library (.so) built "
                     "with the Android NDK", path);
        }
    }
    if (code != 0 && code != -1) explain_link(b, a.items);
    free(a.items);
    free(lto_cache);
    free(lto_jobs);
    return code == 0;
}

// A project's shared files as the index of its sources that game_inputs and find_packages look in
static file_list shared_index(const stage_paths *paths)
{
    file_list index = {0};
    for (int i = 0; i < paths->count; i++) add_file(&index, paths->items[i]);
    return index;
}

char *purr_unreal_headers(const char *project, const char *sources, stage_paths *own)
{
    char *manifest = path_join(project, PACKAGES_FILE);
    const bool lists = sys_exists(manifest);
    free(manifest);
    const build_options opts = {.folder = sources, .project_packages = lists ? project : NULL, .bindings = true};
    char *under = path_join(sources, "");
    *own = stage_find(under, NULL, 0);
    free(under);
    if (!lists && !own->count) return format("%s", "", NULL);
    file_list index = shared_index(own), paths;
    game_packages packages = {0};
    sb text = {0};
    bool ok = find_packages(sources, &opts, &packages, &index);
    if (ok) {
        int count = 0;
        compile_input *inputs = game_inputs(sources, &packages, &paths, &count, true, &index);
        bool shared = false; // The packages purr has of its own are the plugin's to show
        for (int i = 0; i < count; i++) shared |= !inputs[i].builtin_package;
        const codegen_options codegen = {.name = "Game", .line_directives = true, .game_folder = sources, .bindings = true, .unreal_api = true};
        ok = !shared || compile_inputs(inputs, count, &codegen, &text);
        free(inputs); // `paths` stays: the sources that stage_put takes the text of are called by them
    }
    free_files(&index);
    packages_free(&packages);
    return ok ? format("%s", text.data ? text.data : "", NULL) : NULL;
}

bool purr_schedule(const build_options *opts)
{
    char *folder = path_absolute(opts->folder);
    game_packages packages = {0};
    file_list paths;
    int count = 0;
    const bool bindings = opts->bindings || opts->bindings_csharp;
    stage_paths own = {0};
    file_list index = {0};
    char *under = path_join(folder, "");
    if (bindings) {
        own = stage_find(under, opts->leave_out, opts->leave_out_count);
        index = shared_index(&own);
    }
    const bool resolved = find_packages(folder, opts, &packages, bindings ? &index : NULL);
    if (!resolved) return false;
    compile_input *inputs = game_inputs(folder, &packages, &paths, &count, bindings, bindings ? &index : NULL);
    if (!inputs) return false;
    // A Unity project's prefabs and scenes, and its packages' Purr for Unity, as purr unity has them
    unity_sources unity = {0};
    if (opts->unity_assets) {
        char *kept = purr_work_folder(folder), *work = path_join(kept, "components");
        components_found components = {0};
        find_components(opts, folder, &packages, NULL, work, &components);
        if (components.unknown) { // (Where the game doesn't compile, what it says next is why)
            say_warning("the prefabs and scenes hold components from the game's .purr files, but purr couldn't read what "
                        "those components are, so this schedule leaves them out");
        }
        unity_assets_set_components(components.file);
        free(components.file);
        free(work);
        free(kept);
        unity_package *listed = calloc((size_t)packages.count + 1, sizeof *listed);
        if (!listed) abort();
        for (int i = 0; i < packages.count; i++) listed[i] = (unity_package){packages.items[i].folder, packages.items[i].name};
        unity_assets_set_listeners(false, false, false); // The schedule reads them and leaves their files alone
        unity_assets_set_dev(opts->dev);
        unity_assets_set_meshes(false);
        const bool read = unity_assets_read(opts->unity_assets, listed, packages.count, &unity);
        free(listed);
        if (!read) {
            unity_sources_free(&unity);
            free(inputs);
            return false;
        }
        inputs = realloc(inputs, sizeof(compile_input) * (size_t)(count + unity.count + 2));
        if (!inputs) abort();
        for (int i = 0; i < unity.count; i++) inputs[count++] = (compile_input){.path = unity.items[i].path, .package = unity.items[i].package, .text = unity.items[i].text};
        unity_add_main(inputs, &count, opts); // As purr unity has it
    }
    // What a game has at most, its `dev` declarations among it, as purr run runs it. A Unity project's (--assets)
    // is the game purr unity builds of it, which is a dev build only with --dev: the text the editor's build
    // leaves (schedule.json, keep_schedule) is this schedule, of one game, with nothing in it the editor doesn't run. Its
    // game is for another program, as the editor's build is: an [Embed] local handler is a tap, which no schedule's
    // text lists, and not a local handler of the game's (check_embed_attribute)
    const codegen_options codegen = {.name = game_name(folder), .line_directives = true, .game_folder = folder,
                                     .defines = opts->defines, .define_count = opts->define_count,
                                     .profile = opts->measured, .dev = opts->unity_assets ? opts->dev : !bindings,
                                     .bindings = bindings, .csharp_data = bindings && !opts->bindings,
                                     .bindings_gdscript = opts->bindings_gdscript, .bindings_typescript = opts->bindings_typescript, .bindings_taken = opts->bindings_taken,
                                     .bindings_csharp = opts->bindings_csharp, .bindings_csharp_nodes = opts->bindings_csharp_nodes,
                                     .embed = opts->unity_assets != NULL};
    sb text = {0};
    codegen_options asked = codegen;
    asked.schedule_json = opts->schedule_json;
    const bool ok = compile_inputs(inputs, count, &asked, &text);
    unity_sources_free(&unity);
    free(inputs);
    if (!ok || (opts->stage && !stage_put(under, &own, opts->stage))) return false;
    free(under);
    if (opts->schedule_to) {
        if (write_if_changed(opts->schedule_to, text.data ? text.data : "", text.data ? strlen(text.data) : 0)) return true;
        say_cant_write(opts->schedule_to);
        return false;
    }
    fputs(text.data, stdout);
    return true;
}
