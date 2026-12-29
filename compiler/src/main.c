#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "schedule_text.h"
#include "asset_sizes.h"
#include "say.h"
#include "compile.h"
#include "csharp_api.h"
#include "folders.h"
#include "lexer.h"
#include "graph.h"
#include "packages.h"
#include "sharing.h"
#include "objects.h"

static void usage(void)
{
    say_plain(
            "usage: purrc <file.purr>... -o <output-dir> [--name <name>] [--no-line] [--visualizers] [--layout] [--embed]\n"
            "             [--split-plumbing] [--code-optimized] [--split-code] [--define <SYMBOL>[=<value>]]...\n"
            "       purrc <file.purr>... --schedule [--name <name>] [--measured <profile.json>]\n"
            "       purrc <file.purr>... --outline\n"
            "       purrc <file.purr>... --local-uses\n"
            "       purrc --csharp-api <out.cs>\n"
            "       purrc --csharp-api-godot <out.cs>\n"
            "       purrc --words\n"
            "       purrc <file.purr>... --csharp-data\n"
            "\n"
            "Compiles a Purr program, one or more files, to <output-dir>/<name>.h and <name>.c.\n"
            "  @<list>        read the file names from a text file, one per line\n"
            "  --package <P>  the files after this belong to package P, until the next --package.\n"
            "                 Packages compile first, in the order given. Works in a list file too\n"
            "  --define <S>   define a symbol for #if, like DEBUG, or give it a value, like S=value,\n"
            "                 which code reads with define(S, default). Works in a list file too.\n"
            "                 PACKAGE_<NAME> is defined for each package\n"
            "  --packages <dir>  where the packages that come with purr are: the ones the files name are\n"
            "                 compiled with them, and what those need\n"
            "  --name <name>  base name of the generated files (default: the first file's name)");
    say_plain(
            "  --scene <name> start in this prefab or scene instead of settings.startScene\n"
            "  --no-line      don't map generated code back to .purr lines for debuggers\n"
            "  --visualizers  also write <name>.natvis and <name>_lldb.py, so debuggers show the game's values\n"
            "  --split-code   write the C as four code files, <name>_data.c and <name>_parts.txt;\n"
            "                 compile and link them with -flto=thin\n"
            "  --split-plumbing  write everything but the game's own code to <name>_plumbing.c, so a debug\n"
            "                 build can optimize it and leave <name>.c unoptimized\n"
            "  --code-optimized  with --split-plumbing, the game's own code is the plumbing's too: with\n"
            "                 --split-code in <name>_plumbing_code1.c on, a source file's in one of them\n"
            "  --layout       also describe the data layout, for hot reloading (as purr run does)\n"
            "  --embed        also write what another program needs to run the game (purr/embed.h), as purr unity does\n"
            "  --declarations only the game's types: no systems, views, handlers or functions. purr unity uses\n"
            "                 it while the code doesn't build\n"
            "  --dev          a dev build: keep 'dev' declarations\n"
            "  --strip-unused-assets  leave unreferenced assets out of the loaders and the pack\n"
            "  --strip-names          strip names from errors; write the private map <name>.names to read them\n"
            "  --server               a server build: keep the client's identity and write server metadata\n"
            "  --strip-server-assets  keep only simulation assets; safe only if C code loads no others\n"
            "  --game <dir>   the game's folder, where .purr/ keeps asset hashes and fetched URLs\n"
            "  --pack-c       also write the asset pack as C (<name>_pack.c: purr_game_pack), to embed it\n"
            "  --asset-sizes  also print what each asset adds to the pack, biggest first\n"
            "  --depfile <file> write the sources and assets the generated C depends on\n"
            "  --paths-from <dir> write file paths in the generated C relative to <dir>, so every checkout\n"
            "                 gets the same text and a compile cache can share it\n"
            "  --build-cc <cc>  the C compiler for the game's build code (clang). It needs --build-include\n"
            "                 <engine/include> and --build-engine <engine/src>. --build-flag <f> adds a flag\n"
            "                 to each compile and link, and --build-lib <l> a library to the link\n"
            "  --schedule     print which systems can run at the same time and why others wait,\n"
            "                 instead of generating code\n"
            "  --schedule-to <file>  with -o, also write that text to <file>\n"
            "  --schedule-json  print it as JSON: each line in pieces with where each name is written, each\n"
            "                 system's threads, and the hints of code that keeps one on one thread\n"
            "  --outline      print what the game declares, file by file, as JSON, instead of generating code\n"
            "  --local-uses   print which files read or write the local fields of components and singletons,\n"
            "                 as JSON, instead of generating code\n"
            "  --csharp-api <out.cs>  write every built-in as C# declarations for game code in C#.\n"
            "                 Takes no source files\n"
            "  --csharp-api-godot <out.cs>  the same in Godot's types, for its addon\n"
            "  --messages json  say everything as one JSON object a line, as `purr build --messages json` does\n"
            "  --words        print the names that aren't free in Purr, as JSON, for a front end that writes\n"
            "                 Purr. Takes no source files\n"
            "  --csharp-data  print the files' structs, enums and functions as C#, for game C# outside Unity\n"
            "                 (purr-cs --purr), instead of generating code. The files need no entry point");
}

// A game's files as they're named, each with the package it's in.
typedef struct input_list {
    compile_input *items;
    int count;
    int room;
    const char *package; // What `--package` last said: the files after it are that package's
} input_list;

// The symbols `--define` named.
static const char *defines[256];
static int define_count;

static bool add_define(const char *name)
{
    if (!lex_define_ok(name)) {
        say_error("'%.*s' isn't a symbol name%s; write '--define FAST' or '--define SIDE=500'",
                lex_define_name_length(name), name, strncmp(name, "PURR_", 5) == 0 || strncmp(name, "PACKAGE_", 8) == 0
                ? " you can define (PURR_ and PACKAGE_ are reserved)" : "");
        return false;
    }
    if (define_count == 256) {
        say_error("--define takes at most 256 symbols; remove the ones you don't use");
        return false;
    }
    defines[define_count++] = name;
    return true;
}

static bool add_input(input_list *inputs, const char *path)
{
    if (inputs->count == inputs->room) {
        inputs->room = inputs->room ? inputs->room * 2 : 64;
        inputs->items = realloc(inputs->items, (size_t)inputs->room * sizeof(compile_input));
        if (!inputs->items) return false;
    }
    inputs->items[inputs->count++] = (compile_input){.path = path, .package = inputs->package};
    return true;
}

static void say_package(void *user, const char *where, const int line, const char *message, const char *note)
{
    (void)user;
    say_error_at(where, line > 0 ? line : 0, 0, "%s", message);
    if (note) say_note("%s", note);
}

static void add_package_file(void *user, const char *path)
{
    char *kept = malloc(strlen(path) + 1u);
    if (kept && add_input(user, strcpy(kept, path))) return;
    abort();
}

// The packages in `folder` that the files name, but those `--package` gave.
static bool add_named_packages(const char *folder, input_list *inputs)
{
    const char **files = malloc(((size_t)inputs->count + 1u) * sizeof *files);
    if (!files) return false;
    int count = 0;
    for (int i = 0; i < inputs->count; i++) {
        if (!inputs->items[i].package) files[count++] = inputs->items[i].path;
    }
    packages_set_symbols(defines, define_count);
    packages_set_builtin_folder(folder);
    static game_packages found; // Kept: the inputs have its names
    const bool ok = packages_resolve_files(files, count, &found, say_package, NULL);
    free(files);
    for (int i = 0; ok && i < found.count; i++) {
        bool given = false;
        for (int k = 0; k < inputs->count && !given; k++) {
            given = inputs->items[k].package && strcmp(inputs->items[k].package, found.items[i].name) == 0;
        }
        if (given) continue;
        const int first = inputs->count;
        inputs->package = found.items[i].name;
        folder_find_own(found.items[i].folder, ".purr", add_package_file, inputs);
        for (int k = first; k < inputs->count; k++) inputs->items[k].builtin_package = true;
    }
    return ok;
}

// The order files compile in, which is the default order of systems: each
// package's, in the order the packages were first named, then the game's own,
// each by path (see path_compare), as purr gives them.
static const input_list *ordering;

static int package_rank(const char *package)
{
    if (!package) return ordering->count; // The game's own, after every package's
    for (int i = 0; i < ordering->count; i++) {
        const char *other = ordering->items[i].package;
        if (other && strcmp(other, package) == 0) return i;
    }
    return ordering->count;
}

static int input_order(const void *a, const void *b)
{
    const compile_input *x = a;
    const compile_input *y = b;
    const int rank = package_rank(x->package) - package_rank(y->package);
    return rank ? rank : path_compare(x->path, y->path);
}

// The files a list names, one per line, added to `inputs`: a game of thousands
// of files is more than a command line holds (32,767 characters on Windows).
// A line `--package <name>` says the files after it are that package's.
// False when the list can't be read.
static bool add_listed(const char *path, input_list *inputs)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        say_error("can't read the file list '%s'", path);
        return false;
    }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    char *text = malloc((size_t)(size > 0 ? size : 0) + 1u); // Kept: the inputs are its lines
    const size_t read = text && size > 0 ? fread(text, 1, (size_t)size, f) : 0u;
    fclose(f);
    if (!text) return false;
    text[read] = '\0';
    for (char *line = text; *line;) {
        char *end = line;
        while (*end && *end != '\n' && *end != '\r') end++;
        char *next = end;
        while (*next == '\n' || *next == '\r') next++;
        *end = '\0';
        if (strncmp(line, "--package ", 10) == 0) {
            inputs->package = line + 10;
        } else if (strncmp(line, "--define ", 9) == 0) {
            if (!add_define(line + 9)) return false;
        } else if (*line && !add_input(inputs, line)) {
            return false;
        }
        line = next;
    }
    return true;
}

// Make-style dependencies, consumed by CMake/Ninja. Windows separators are
// normalized before escaping; dollar signs, spaces, hashes and drive colons
// must remain part of a path rather than become build-language syntax.
static void dependency_path(FILE *file, const char *path)
{
    for (; *path; path++) {
        char c = *path;
#ifdef _WIN32
        if (c == '\\') c = '/';
#endif
        if (c == '$') fputc('$', file);
        else if (c == ' ' || c == '\t' || c == '#' || c == ':' || c == '\\') fputc('\\', file);
        fputc(c, file);
    }
}

// Written at every run, unlike the generated files (folder_write_kept): Ninja reads it once the run ends and
// deletes it (CMake's DEPFILE is `deps = gcc`), and keeps what it said, which is what a run without it would lose.
static bool write_dependencies(const char *path, const codegen_options *opts,
                               const input_list *inputs, const game_info *info)
{
    FILE *file = fopen(path, "wb");
    if (!file) {
        say_error("can't write dependency file '%s'; check its folder exists and is writable", path);
        return false;
    }
    sb target = {0};
    sb_printf(&target, "%s/%s.c", opts->out_dir, opts->name);
    dependency_path(file, target.data);
    fputc(':', file);
    for (int i = 0; i < inputs->count; i++) {
        fputs(" \\\n  ", file);
        dependency_path(file, inputs->items[i].path);
    }
    for (int i = 0; i < info->asset_count; i++) {
        fputs(" \\\n  ", file);
        dependency_path(file, info->asset_paths[i]);
    }
    fputc('\n', file);
    bool ok = !ferror(file);
    if (fclose(file) != 0) ok = false;
    if (!ok) say_error("can't finish writing dependency file '%s'; check free disk space and try again",
                     path);
    return ok;
}

static int compile_main(const int argc, char **argv)
{
    input_list inputs = {0};
    codegen_options opts = {0};
    asset_sizes sizes = {0};
    sharing_options sharing = {0};
    const char **build_cc = calloc(2, sizeof *build_cc);
    const char **build_flags = calloc((size_t)argc + 1u, sizeof *build_flags);
    const char **build_libs = calloc((size_t)argc + 1u, sizeof *build_libs);
    if (!build_cc || !build_flags || !build_libs) return 2;
    int build_flag_count = 0, build_lib_count = 0;
    opts.line_directives = true;
    bool schedule = false;
    bool pack_c = false;
    const char *depfile = NULL;
    const char *packages_folder_given = NULL;
    const char *schedule_file = NULL;
    sb schedule_marks = {0};

    // `purrc --graph-text <file.purrgraph>...`: the Purr each graph stands for
    if (argc >= 2 && strcmp(argv[1], "--graph-text") == 0) {
        if (argc < 3) {
            say_error("--graph-text takes .purrgraph files to print as Purr");
            return 2;
        }
        diag_reset();
        graph_binary_stdout();
        for (int i = 2; i < argc; i++) {
            sb text = {0};
            if (!graph_text_of(argv[i], &text)) return 1;
            if (text.data) fputs(text.data, stdout);
        }
        return 0;
    }

    // `purrc --csharp-api <out.cs>`: Purr's built-ins as C#
    const bool api_godot = argc >= 2 && strcmp(argv[1], "--csharp-api-godot") == 0; // ...in Godot's types, for its addon
    if (argc >= 2 && (api_godot || strcmp(argv[1], "--csharp-api") == 0)) {
        if (argc != 3) {
            say_error("%s takes one path, the .cs file to write, and no source files", argv[1]);
            return 2;
        }
        return (api_godot ? csharp_api_godot_write(argv[2]) : csharp_api_write(argv[2])) ? 0 : 1;
    }

    // `purrc --words`: the names that aren't free in Purr (tools/purr_words.mjs)
    if (argc >= 2 && strcmp(argv[1], "--words") == 0) {
        if (argc != 2) {
            say_error("--words takes no source files");
            return 2;
        }
        return purr_words_print() ? 0 : 1;
    }

    // `purrc --graph-schema`: what graph editors read of every kind of node and declaration (graph_schema.json)
    if (argc == 2 && strcmp(argv[1], "--graph-schema") == 0) {
        size_t len;
        const char *schema = graph_schema_text(&len);
        graph_binary_stdout();
        fwrite(schema, 1, len, stdout);
        return 0;
    }

    // `purrc --graph-roundtrip [-v] <file.purr>... | @<list>`: the test of graphs, each file made a graph and read back
    if (argc >= 2 && strcmp(argv[1], "--graph-roundtrip") == 0) {
        bool verbose = false;
        int failed = 0, files = 0, skipped = 0;
        for (int i = 2; i < argc; i++) {
            if (strcmp(argv[i], "-v") == 0) {
                verbose = true;
                continue;
            }
            if (argv[i][0] != '@') {
                const int result = graph_roundtrip(argv[i], verbose);
                failed += result == 1;
                skipped += result == 2;
                files++;
                continue;
            }
            FILE *list = fopen(argv[i] + 1, "rb");
            if (!list) {
                say_error("can't read the file list '%s'", argv[i] + 1);
                return 2;
            }
            char line[4096];
            while (fgets(line, sizeof line, list)) {
                size_t n = strlen(line);
                while (n && (line[n - 1] == '\n' || line[n - 1] == '\r' || line[n - 1] == ' ')) line[--n] = '\0';
                if (!n) continue;
                const int result = graph_roundtrip(line, verbose);
                failed += result == 1;
                skipped += result == 2;
                files++;
            }
            fclose(list);
        }
        say_error("%d of %d files are the same as graphs (%d skipped because they don't parse)", files -
                failed - skipped, files - skipped, skipped);
        return failed ? 1 : 0;
    }

    // `purrc --to-graph <file.purr> [-o <file.purrgraph>]`: the file as a graph, printed or written
    if (argc >= 2 && strcmp(argv[1], "--to-graph") == 0) {
        if (argc != 3 && !(argc == 5 && strcmp(argv[3], "-o") == 0)) {
            say_error("--to-graph takes one .purr file, and '-o <file.purrgraph>' to write it there");
            return 2;
        }
        diag_reset();
        sb json = {0};
        const char *why = NULL;
        if (!graph_from_purr(argv[2], &json, &why)) {
            if (why) say_error("can't convert '%s' to a graph: %s", argv[2], why);
            return 1;
        }
        if (argc == 3) {
            graph_binary_stdout();
            if (json.data) fputs(json.data, stdout);
            return 0;
        }
        if (!folder_write_kept(argv[4], json.data ? json.data : "", json.len)) { // A graph is a game's source: left alone when the same
            say_error("can't write '%s'; check its folder exists and is writable", argv[4]);
            return 1;
        }
        return 0;
    }

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) {
            opts.out_dir = argv[++i];
        } else if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) {
            opts.name = argv[++i];
        } else if (strcmp(argv[i], "--scene") == 0 && i + 1 < argc && !opts.scene) {
            opts.scene = argv[++i];
        } else if (strcmp(argv[i], "--strip-unused-assets") == 0) {
            opts.strip_unused_assets = true;
        } else if (strcmp(argv[i], "--dev") == 0) {
            opts.dev = true;
        } else if (strcmp(argv[i], "--strip-names") == 0) {
            opts.strip_names = true;
        } else if (strcmp(argv[i], "--server") == 0) {
            opts.server = true;
        } else if (strcmp(argv[i], "--strip-server-assets") == 0) {
            opts.server = opts.strip_server_assets = true;
        } else if (strcmp(argv[i], "--no-loop-indexes") == 0) { // Hidden: for differential tests and benchmarks
            opts.no_loop_indexes = true;
        } else if (strcmp(argv[i], "--no-call-merging") == 0) { // Hidden: for differential tests and benchmarks
            opts.no_call_merging = true;
        } else if (strcmp(argv[i], "--objects-stored") == 0) { // Hidden, the same: every object of the game's language in a store
            opts.objects = OBJECTS_STORED;
        } else if (strcmp(argv[i], "--objects") == 0) { // ...or those that are kept twice (objects_flow.h)
            opts.objects = OBJECTS_PROVED;
        } else if (strcmp(argv[i], "--objects-found") == 0 && i + 1 < argc) { // ...whose places are written there
            opts.objects = OBJECTS_PROVED;
            opts.objects_to = argv[++i];
        } else if (strcmp(argv[i], "--objects-marks") == 0 && i + 1 < argc) { // ...or those of the places a file lists (objects.h)
            opts.object_marks = argv[++i];
            opts.objects = OBJECTS_MARKED;
        } else if (strcmp(argv[i], "--sharing") == 0 && i + 1 < argc) { // Hidden: which places keep objects nobody else keeps
            sharing.out = argv[++i];
            opts.sharing = &sharing;
        } else if (strcmp(argv[i], "--sharing-values") == 0 && i + 1 < argc) { // ...and the structs that are plain values, `Row,Cell`
            sharing.values = argv[++i];
        } else if (strcmp(argv[i], "--no-cached") == 0) { // Hidden, the same
            opts.no_cached = true;
        } else if (strcmp(argv[i], "--keep-transforms") == 0) { // Hidden, the same: another layout, which plays with no other build
            opts.keep_transforms = true;
        } else if (strcmp(argv[i], "--no-line") == 0) {
            opts.line_directives = false;
        } else if (strcmp(argv[i], "--visualizers") == 0) {
            opts.visualizers = true;
        } else if (strcmp(argv[i], "--split-plumbing") == 0) {
            opts.split_plumbing = true;
        } else if (strcmp(argv[i], "--code-optimized") == 0) {
            opts.code_optimized = true;
        } else if (strcmp(argv[i], "--split-code") == 0) {
            opts.split_code = true;
        } else if (strcmp(argv[i], "--game") == 0 && i + 1 < argc) {
            opts.game_folder = argv[++i];
        } else if (strcmp(argv[i], "--paths-from") == 0 && i + 1 < argc) {
            opts.paths_from = argv[++i];
        } else if (strcmp(argv[i], "--build-cc") == 0 && i + 1 < argc) {
            build_cc[0] = argv[++i];
            opts.build_cc = build_cc;
        } else if (strcmp(argv[i], "--build-flag") == 0 && i + 1 < argc) {
            build_flags[build_flag_count++] = argv[++i];
            opts.build_flags = build_flags;
        } else if (strcmp(argv[i], "--build-lib") == 0 && i + 1 < argc) {
            build_libs[build_lib_count++] = argv[++i];
            opts.build_libs = build_libs;
        } else if (strcmp(argv[i], "--build-include") == 0 && i + 1 < argc) {
            opts.build_include = argv[++i];
        } else if (strcmp(argv[i], "--build-engine") == 0 && i + 1 < argc) {
            opts.build_engine = argv[++i];
        } else if (strcmp(argv[i], "--pack-c") == 0) {
            pack_c = true;
        } else if (strcmp(argv[i], "--asset-sizes") == 0) {
            opts.asset_size_out = asset_sizes_add;
            opts.asset_size_user = &sizes;
        } else if (strcmp(argv[i], "--depfile") == 0 && i + 1 < argc && !depfile) {
            depfile = argv[++i];
        } else if (strcmp(argv[i], "--layout") == 0) {
            opts.layout = true;
        } else if (strcmp(argv[i], "--embed") == 0) {
            opts.embed = true;
        } else if (strcmp(argv[i], "--embed-players") == 0) { // purr build --embedded-clients
            opts.embed_players = true;
        } else if (strcmp(argv[i], "--declarations") == 0) {
            opts.declarations_only = true;
        } else if (strcmp(argv[i], "--schedule") == 0) {
            schedule = true;
        } else if (strcmp(argv[i], "--schedule-json") == 0) {
            schedule = opts.schedule_json = true;
        } else if (strcmp(argv[i], "--schedule-to") == 0 && i + 1 < argc) {
            schedule_file = argv[++i];
            opts.schedule_to = &schedule_marks;
        } else if (strcmp(argv[i], "--measured") == 0 && i + 1 < argc) {
            opts.profile = argv[++i];
        } else if (strcmp(argv[i], "--csharp-data") == 0) {
            schedule = true;
            opts.csharp_data = true;
        } else if (strcmp(argv[i], "--outline") == 0) {
            schedule = true;
            opts.outline = true;
        } else if (strcmp(argv[i], "--local-uses") == 0) {
            schedule = true;
            opts.local_uses = true;
        } else if (strcmp(argv[i], "--package") == 0 && i + 1 < argc) {
            inputs.package = argv[++i];
        } else if (strcmp(argv[i], "--packages") == 0 && i + 1 < argc) {
            packages_folder_given = argv[++i];
        } else if (strcmp(argv[i], "--define") == 0 && i + 1 < argc) {
            if (!add_define(argv[++i])) return 2;
        } else if (argv[i][0] == '-') {
            static const char *const valued[] = {"-o", "--name", "--scene", "--game", "--depfile", "--schedule-to",
                                                "--package", "--packages", "--define", "--build-cc",
                                                "--build-flag", "--build-lib", "--build-include", "--build-engine"};
            bool takes_value = false;
            for (size_t j = 0; j < sizeof valued / sizeof valued[0]; j++) {
                if (strcmp(argv[i], valued[j]) == 0) takes_value = true;
            }
            if ((strcmp(argv[i], "--scene") == 0 && opts.scene) || (strcmp(argv[i], "--depfile") == 0 && depfile))
                say_error("'%s' can be given only once", argv[i]);
            else if (takes_value)
                say_error("'%s' needs a value after it", argv[i]);
            else
                say_error("unknown option '%s'; the options are listed below", argv[i]);
            usage();
            return 2;
        } else if (argv[i][0] == '@') {
            if (!add_listed(argv[i] + 1, &inputs)) return 2;
        } else if (!add_input(&inputs, argv[i])) {
            return 2;
        }
    }
    if (schedule_file && (schedule || !*schedule_file)) {
        say_error("--schedule-to needs a file and '-o <output-dir>', and can't be used with --schedule, "
                "--outline or --csharp-data");
        return 2;
    }
    if (inputs.count == 0 || (!opts.out_dir && !schedule) || (depfile && (schedule || !*depfile))) {
        if (inputs.count == 0)
            say_error("no source files; pass .purr files, or @<list> for a file that lists them");
        else if (!opts.out_dir && !schedule)
            say_error("no output folder; pass '-o <output-dir>', or pick an option that prints instead");
        else if (!*depfile)
            say_error("--depfile needs a file path");
        else
            say_error("--depfile needs '-o <output-dir>' and can't be used with an option that prints "
                    "instead");
        usage();
        return 2;
    }
    opts.defines = defines;
    opts.define_count = define_count;
    if (packages_folder_given && !add_named_packages(packages_folder_given, &inputs)) return 2;
    // By the order the packages were named in, which sorting would lose
    input_list named = inputs;
    named.items = malloc((size_t)inputs.count * sizeof(compile_input));
    if (!named.items) return 2;
    memcpy(named.items, inputs.items, (size_t)inputs.count * sizeof(compile_input));
    ordering = &named;
    qsort(inputs.items, (size_t)inputs.count, sizeof(compile_input), input_order);
    // The generated files are named after the game's first file, not a package's
    if (!opts.name) {
        for (int i = 0; i < inputs.count && !opts.name; i++) {
            if (!inputs.items[i].package) opts.name = path_stem(inputs.items[i].path);
        }
    }

    // The game's assets go beside the generated files as <name>.pack, and as C for a host that embeds them
    sb pack = {0}, pack_c_path = {0};
    if (opts.out_dir) {
        sb_printf(&pack, "%s/%s.pack", opts.out_dir, opts.name);
        sb_printf(&pack_c_path, "%s/%s_pack.c", opts.out_dir, opts.name);
        opts.pack = pack.data;
        if (pack_c) opts.pack_c = pack_c_path.data;
    }

    if (!schedule) {
        game_info info = {0};
        if (depfile) opts.info = &info;
        bool ok = compile_inputs(inputs.items, inputs.count, &opts, NULL);
        if (ok && depfile) ok = write_dependencies(depfile, &opts, &inputs, &info);
        if (ok && schedule_file) {
            FILE *f = fopen(schedule_file, "wb");
            sb text = {0};
            const bool written = f && schedule_made(schedule_marks.data, &text, NULL) && fwrite(text.data, 1, text.len, f) == text.len;
            if ((f && fclose(f) != 0) || !written) {
                say_error("can't write '%s'; check its folder exists and is writable", schedule_file);
                ok = false;
            }
        }
        if (ok) asset_sizes_print(stdout, &sizes);
        asset_sizes_free(&sizes);
        for (int i = 0; i < info.asset_count; i++) free(info.asset_paths[i]);
        free(info.asset_paths);
        return ok ? 0 : 1;
    }
    sb text = {0};
    if (!compile_inputs(inputs.items, inputs.count, &opts, &text)) return 1;
    if (text.data) fputs(text.data, stdout);
    return 0;
}

int main(int argc, char **argv)
{
    for (int i = 1; i + 1 < argc; i++) {
        if (strcmp(argv[i], "--messages") != 0 || strcmp(argv[i + 1], "json") != 0) continue;
        say_json();
        memmove(argv + i, argv + i + 2, (size_t)(argc - i - 1) * sizeof *argv); // With the NULL after the last
        argc -= 2;
        break;
    }
    const int code = compile_main(argc, argv);
    say_end(code);
    return code;
}
