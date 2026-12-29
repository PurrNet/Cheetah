// purr: builds and runs Purr games.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_sizes.h"
#include "build.h"
#include "edits.h"
#include "help.h"
#include "lexer.h"
#include "packages.h"
#include "packages_cmd.h"
#include "port.h"
#include "register.h"
#include "../unreal/command.h"
#include "runtimes.h"
#include "server_check.h"
#include "say.h"
#include "sys.h"
#include "toolchain.h"
#include "unity_assets.h"
#include "bake.h"
#include "graph.h"

#ifdef PURR_EMBEDDED_CLANG
#include "cc.h"
#endif

#ifndef PURR_VERSION
#define PURR_VERSION "0.0.0-dev"
#endif

// The installation: purr is in <root>/bin.
static char *install_root(void)
{
    char *bin = sys_exe_dir();
    char *root = path_dir(bin);
    free(bin);
    return root;
}

// `purr unity --kinds`: what the bake does with each kind of Unity's component a line of the input names, as JSON
// (unity_kinds), which Unity's package asks once for the editor's hint of an object.
// Reads nothing of a project and writes nothing.
static int unity_kinds_command(void)
{
    size_t size = 0, capacity = 4096;
    char *names = malloc(capacity);
    if (!names) abort();
    for (size_t got; (got = fread(names + size, 1, capacity - size - 1, stdin)) > 0;) {
        size += got;
        if (capacity - size < 2) {
            capacity *= 2;
            names = realloc(names, capacity);
            if (!names) abort();
        }
    }
    names[size] = '\0';
    char *answer = unity_kinds(names);
    fputs(answer, stdout);
    free(answer);
    free(names);
    return 0;
}

// `purr graph <file.purr>... [--replace]`, `purr graph <file.purr> -o <file.purrgraph>` and
// `purr graph --text <file.purrgraph>...`: .purr files made graphs, and graphs' Purr
static int graph_command(const int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[2], "--schema") == 0) { // What graph editors read of every kind of node (graph_schema.json)
        size_t len;
        const char *schema = graph_schema_text(&len);
        graph_binary_stdout();
        fwrite(schema, 1, len, stdout);
        return 0;
    }
    bool text = false, replace = false;
    const char *out = NULL;
    int files = 0;
    for (int i = 2; i < argc; i++) {
        if (strcmp(argv[i], "--text") == 0) text = true;
        else if (strcmp(argv[i], "--replace") == 0) replace = true;
        else if (strcmp(argv[i], "-o") == 0 && i + 1 < argc) out = argv[++i];
        else if (argv[i][0] == '-') {
            say_error("graph doesn't take '%s'; see `purr help graph`", argv[i]);
            return 2;
        } else files++;
    }
    if (!files || (out && (files != 1 || text || replace))) {
        say_error("graph takes .purr files (only one with -o), or --text and .purrgraph files; see "
                  "`purr help graph`");
        return 2;
    }
    for (int i = 2; i < argc; i++) {
        if (argv[i][0] == '-') {
            if (strcmp(argv[i], "-o") == 0) i++;
            continue;
        }
        const char *path = argv[i];
        diag_reset();
        sb result = {0};
        if (text) {
            if (!graph_is_path(path)) {
                say_error("'%s' isn't a graph; --text takes a .purrgraph file", path);
                return 2;
            }
            if (!graph_text_of(path, &result)) return 1;
            graph_binary_stdout();
            if (result.data) fputs(result.data, stdout);
            continue;
        }
        const size_t n = strlen(path);
        if (n < 5 || strcmp(path + n - 5, ".purr") != 0) {
            say_error("'%s' isn't a .purr file; graph takes one, like `purr graph enemy.purr`", path);
            return 2;
        }
        const char *why = NULL;
        if (!graph_from_purr(path, &result, &why)) {
            say_error("can't turn %s into a graph: %s", path, why ? why : "see above");
            return 1;
        }
        sb target = {0};
        if (out) sb_put(&target, out);
        else sb_printf(&target, "%.*s.purrgraph", (int)(n - 5), path);
        FILE *f = fopen(target.data, "wb");
        if (!f || fwrite(result.data, 1, result.len, f) != result.len || fclose(f) != 0) {
            say_error("can't write %s; check that the folder exists and is writable", target.data);
            return 1;
        }
        if (replace && remove(path) != 0) {
            say_error("wrote %s, but can't delete %s; delete it yourself", target.data, path);
            return 1;
        }
        if (replace) say_done("%s is now %s", path, target.data);
        else say_done("wrote %s; now delete it or %s, since the game builds both", target.data, path);
    }
    return 0;
}

// `purr bake <file.purrbake>...`: the Purr that content an engine's editor authored stands for, which a build reads
// it as
static int bake_command(const int argc, char **argv)
{
    if (argc < 3) {
        say_error("bake takes .purrbake files, like `purr bake animators.purrbake`");
        return 2;
    }
    diag_reset();
    graph_binary_stdout();
    for (int i = 2; i < argc; i++) {
        if (!bake_is_path(argv[i])) {
            say_error("'%s' isn't authored content; bake takes the .purrbake files an engine's editor writes", argv[i]);
            return 2;
        }
        sb text = {0};
        if (!bake_text_of(argv[i], &text)) return 1;
        if (text.data) fputs(text.data, stdout);
    }
    return 0;
}

static int version(const char *root)
{
    printf("purr %s\ninstalled in %s\n", PURR_VERSION, root);
#ifdef PURR_EMBEDDED_CLANG
    printf("clang:   built in (LLVM %s)\n", PURR_LLVM_VERSION);
#else
    char *clang = find_clang();
    char *web_clang = find_web_clang();
    char *wasm_ld = web_clang ? find_wasm_ld(web_clang) : NULL;
    printf("clang:   %s\n", clang ? clang : "not found (purr needs it to build games)");
    if (web_clang && clang && strcmp(web_clang, clang) != 0) printf("web:     %s\n", web_clang);
    printf("wasm-ld: %s\n", wasm_ld ? wasm_ld : "not found (needed for --web)");
#endif
    return 0;
}

// `purr --for <version>`: whether this purr is that version's, which an engine's package asks of a purr the developer
// named in place of its own: the two are halves of one release. A development build of the same numbers is one. One from
// before this answers that it has no such command, so its code says the same.
static int is_for(const char *wanted)
{
    printf("purr %s\n", PURR_VERSION);
    const int numbers = (int)strcspn(wanted, "-");
    char development[80];
    snprintf(development, sizeof development, "%.*s-dev", numbers, wanted);
    if (strcmp(PURR_VERSION, wanted) == 0 || strcmp(PURR_VERSION, development) == 0) return 0;
    say_error("this is purr %s, not purr %s", PURR_VERSION, wanted);
    return 1;
}

// The folder a package command works on, from `folder` (absolute, malloc'd): it, or in a Unity project the Assets
// folder it's in, which is the game there (packages.h).
static char *command_folder(char *folder)
{
    char *unity = packages_unity_game(folder);
    if (!unity) return folder;
    free(folder);
    const size_t n = strlen(unity);
    if (n > 1 && unity[n - 1] == '/') unity[n - 1] = '\0'; // As path_absolute gives a folder
    return unity;
}

// An engine's package builds the project's own .purr files beside what it lowered, from copies in the game's `shared`
// folder, and `purr schedule --bindings` reads that folder alone. The copy's .copy-of names the folder it's of, and what
// purr says of a file there is said of the developer's (say_copied).
static void name_copies(const char *folder)
{
    const char *const copies[] = {folder, path_join(folder, "shared")};
    for (int i = 0; i < 2; i++) {
        char *marker = path_join(copies[i], SAY_COPY_OF);
        char *of = sys_read_file(marker, NULL);
        if (of) {
            of[strcspn(of, "\r\n")] = '\0';
            if (of[0]) say_copied(copies[i], of);
        }
        free(of);
        free(marker);
    }
    free((char *)copies[1]);
}

static int command_main(const int argc, char **argv)
{
    if (argc < 2) {
        purr_help(0, NULL, PURR_VERSION);
        return 2;
    }
    const char *command = argv[1];
    if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0 || strcmp(command, "-h") == 0)
        return purr_help(argc - 2, (const char *const *)argv + 2, PURR_VERSION);
    if (argc == 3 && (strcmp(argv[2], "--help") == 0 || strcmp(argv[2], "-h") == 0))
        return purr_help(1, &command, PURR_VERSION);
    if (argc == 3 && strcmp(command, "--for") == 0) return is_for(argv[2]);
    char *root = install_root();
    // The packages that come with purr are sources of the installation, like the engine's
    char *builtin = path_join(root, "src/packages");
    packages_set_builtin_folder(builtin);
    free(builtin);

    if (strcmp(command, "version") == 0 || strcmp(command, "--version") == 0) return version(root);

    if (argc == 3 && strcmp(command, "--precompile-editor") == 0) return purr_precompile_editor(root, argv[2]);

    if (strcmp(command, "add") == 0) {
        if (argc != 3 || argv[2][0] == '-') {
            say_error("add takes a package: a git repository like `purr add github.com/owner/repo`, a folder, "
                      "or a built-in name");
            return 2;
        }
        return purr_add(command_folder(path_absolute(".")), argv[2]);
    }

    if (strcmp(command, "update") == 0) {
        for (int i = 2; i < argc; i++) {
            if (argv[i][0] != '-') continue;
            say_error("update doesn't take '%s'; give package names, or none to update all", argv[i]);
            return 2;
        }
        return purr_update(command_folder(path_absolute(".")), (const char *const *)argv + 2, argc - 2);
    }

    if (strcmp(command, "eject") == 0) {
        if (argc != 3 || argv[2][0] == '-') {
            say_error("eject takes the name of one of the game's packages, like `purr eject box2d`");
            return 2;
        }
        return purr_eject(command_folder(path_absolute(".")), argv[2]);
    }

    if (strcmp(command, "fetch") == 0) {
        if (argc > 3 || (argc == 3 && argv[2][0] == '-')) {
            say_error("fetch takes one game folder, or none for the current one");
            return 2;
        }
        return purr_fetch(command_folder(path_absolute(argc == 3 ? argv[2] : ".")));
    }

    if (strcmp(command, "graph") == 0) return graph_command(argc, argv);

    if (strcmp(command, "bake") == 0) return bake_command(argc, argv);

    if (strcmp(command, "port") == 0) return purr_port(argc, argv);

    if (strcmp(command, "unreal") == 0) return purr_unreal(argc, argv);

    if (strcmp(command, "edits") == 0) return purr_edits(argc, argv);

    if (strcmp(command, "runtime") == 0) return purr_runtime(argc, argv);

    if (strcmp(command, "server-check") == 0) return purr_server_check(argc, argv);

    if (strcmp(command, "register") == 0) return purr_register(argc, argv);

    if (strcmp(command, "unity") == 0 && argc == 3 && strcmp(argv[2], "--kinds") == 0) return unity_kinds_command();

    const bool run = strcmp(command, "run") == 0;
    const bool build = strcmp(command, "build") == 0;
    const bool unity = strcmp(command, "unity") == 0;
    const bool page = strcmp(command, "web") == 0; // purr web: the game for a page whose own program shows it
    const bool schedule = strcmp(command, "schedule") == 0;
    const bool replay = strcmp(command, "replay") == 0; // purr replay: the file a Consensus match is watched with
    const char *simulation = NULL; // replay --simulation
    const char *source = NULL;     // ...--source: what the file is made of, in a file of its own
    const char *unpack = NULL;     // ...and --unpack: the folder the game a source has goes into
    const char *project = NULL;    // unity and web --project: the PurrNet project the build is registered with
    bool project_said = false, token_fed = false;
    if (!run && !build && !unity && !page && !schedule && !replay) {
        say_error("unknown command '%s'", command);
        say_note("see `purr help` for commands");
        return 2;
    }

    // There can be no more symbols than arguments, with room for DEBUG too.
    // Keep these outside the compiler's arena: a watched run resets it at every build.
    const char **defines = malloc((size_t)argc * sizeof *defines);
    const char **leave_out = NULL;
    if (!defines) abort();
    build_options opts = {.folder = ".", .defines = defines};
    int dev = -1; // --dev (1) or --no-dev (0); the default is the command's (opts.dev)
    asset_sizes sizes = {0}; // --asset-sizes'
    // What the game's own command line takes (purr/run.h), which run passes on: --host [port], --join <code> or
    // --connect <address>, its screen's size, its matches' seed, its data directory, a sharded game's regions, a
    // network made worse, profiling, and what ends the run. There is room for every option once, and
    // --latency, --jitter and --loss can say several players' too
    const char *game_args[128] = {NULL};
    int game_arg_count = 0;
    bool open_page = true; // run --web opens the page in a browser
    bool ends = false;    // --frames, --script, --interactive or --replay-match: the run ends by itself
    bool players = false; // --players: several players, which only such a run has
    bool sized = false;
    bool data_directory = false;
    bool server_args = false;
    bool profile = false, profile_warmup = false, profile_bounded = false;
    bool from = false; // --from: the match starts from a checkpoint
    // --record-match or --record-matches, the first of them, and --replay-match: a match kept in a file, and run again
    bool records = false, record_one = false, replays = false, replays_shown = false;
    for (int i = 2; i < argc; i++) {
        const char *a = argv[i];
        const int left = argc - i - 1; // Arguments after this one
        if (replay && a[0] == '-' && strcmp(a, "-o") && strcmp(a, "--simulation") && strcmp(a, "--source") && strcmp(a, "--unpack") && strcmp(a, "--assets") && strcmp(a, "--dev")
            && strcmp(a, "--define") && strcmp(a, "--project-packages")) {
            say_error("replay doesn't take '%s'; see `purr help replay`", a);
            free(defines);
            return 2;
        }
        if (run && game_arg_count > 124) { // Room for the longest of them yet, --size's 3, and the NULL after them
            say_error("run takes each of its options once");
            free(defines);
            return 2;
        }
        if (strcmp(a, "--server") == 0) {
            opts.server = true;
        } else if ((build || run) && strcmp(a, "--embedded-clients") == 0) {
            opts.server = opts.embedded_clients = true;
        } else if ((build || run) && strcmp(a, "--tick-rate") == 0) {
            char *end = NULL;
            const long rate = left >= 1 ? strtol(argv[i + 1], &end, 10) : 0;
            if (left < 1 || end == argv[i + 1] || *end || rate < 1 || rate > 1000) {
                say_error("--tick-rate takes the ticks per second a server's matches run at, from 1 to 1000, like "
                          "`--server --tick-rate 30`");
                free(defines);
                return 2;
            }
            opts.tick_rate = (int)rate;
            i++;
        } else if ((build || run) && strcmp(a, "--timeout") == 0) {
            char *end = NULL;
            const long seconds = left >= 1 ? strtol(argv[i + 1], &end, 10) : 0;
            if (left < 1 || end == argv[i + 1] || *end || seconds < 2 || seconds > 3600) {
                say_error("--timeout takes the whole seconds a server waits for a silent player, from 2 to 3600, like "
                          "`--server --timeout 10`");
                free(defines);
                return 2;
            }
            opts.timeout = (int)seconds;
            i++;
        } else if (strcmp(a, "--strip-server-assets") == 0) {
            opts.server = opts.server_strip_assets = true;
        } else if (build && strcmp(a, "--strip-assets") == 0) {
            opts.strip_assets = true;
        } else if (build && strcmp(a, "--asset-sizes") == 0) {
            opts.asset_sizes = &sizes;
        } else if (run && (strcmp(a, "--anonymous") == 0 || strcmp(a, "--udp-only") == 0 || strcmp(a, "--shard-verify") == 0
                          || strcmp(a, "--shard-seal") == 0 || strcmp(a, "--shard-upgrade") == 0)) {
            server_args = true;
            game_args[game_arg_count++] = a;
        } else if (run && (strcmp(a, "--port") == 0 || strcmp(a, "--max-matches") == 0
                          || strcmp(a, "--max-connections") == 0) && left >= 1) {
            server_args = true;
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
        } else if (run && (strcmp(a, "--shards") == 0 || strcmp(a, "--shard-width") == 0 || strcmp(a, "--shard-most") == 0)
                   && left >= 1) {
            // A sharded game's regions, for the game's own command line or its server; --shard-most splits a server's
            server_args |= strcmp(a, "--shard-most") == 0;
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
        } else if (run && strcmp(a, "--shard-journal") == 0) {
            if (left < 1 || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                say_error("--shard-journal takes the folder to save a sharded server's world in, like "
                          "`--shard-journal world`");
                free(defines);
                return 2;
            }
            server_args = true; // The server runs in its own folder: the folder is where the command says, from here
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = path_absolute(argv[++i]);
        } else if (run && (strcmp(a, "--record-match") == 0 || strcmp(a, "--replay-match") == 0 || strcmp(a, "--record-matches") == 0)) {
            const bool folder = a[14] != 0, replay = a[4] == 'p';
            if (left < 1 || !argv[i + 1][0] || argv[i + 1][0] == '-' || (replay ? replays : records)) {
                say_error(folder ? "--record-matches takes the folder to save a server's recordings in, like "
                                   "`--server --record-matches recordings`"
                          : replay ? "--replay-match takes one recording, like `--replay-match match.recording`"
                                   : "--record-match takes one file to save the match to, like "
                                     "`--record-match match.recording`");
                free(defines);
                return 2;
            }
            // The game runs in its own folder: the file is where the command says, from here
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = path_absolute(argv[++i]);
            if (replay) replays = ends = true; // It ends at the recording's last tick
            else records = true;
            server_args |= folder;
            record_one |= !folder && !replay;
        } else if (run && (strcmp(a, "--replay-side") == 0 || strcmp(a, "--replay-player") == 0)) {
            // Whose side --replay-match shows a recording from: a player's number, or the file their machine kept
            const bool side = a[9] == 's';
            if (left < 1 || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                say_error(side ? "--replay-side takes the .side file saved beside a recording, like "
                                 "`--replay-side match-2.side`"
                               : "--replay-player takes the number of the player to watch, like "
                                 "`--replay-player 2`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count] = side ? path_absolute(argv[i + 1]) : argv[i + 1];
            game_arg_count++;
            i++;
            replays_shown = true;
        } else if (run && strcmp(a, "--from") == 0) {
            // The game says what's wrong with a name
            if (left < 1 || !argv[i + 1][0] || argv[i + 1][0] == '-' || from) {
                say_error("--from takes one name from the project's checkpoints folder, like `--from boss-fight`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
            from = true;
        } else if (run && strcmp(a, "--force") == 0) {
            game_args[game_arg_count++] = a;
        } else if (run && strcmp(a, "--host") == 0) {
            game_args[game_arg_count++] = a;
            if (left >= 1 && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9') game_args[game_arg_count++] = argv[++i];
        } else if (run && (strcmp(a, "--join") == 0 || strcmp(a, "--connect") == 0) && left >= 1) {
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
        } else if (run && strcmp(a, "--data-dir") == 0) {
            if (left < 1 || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                say_error("--data-dir takes a folder, like `--data-dir test-saves`; write ./-name if its name starts with '-'");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = path_absolute(argv[++i]);
            data_directory = true;
        } else if (run && strcmp(a, "--profile") == 0) {
            if (left < 1 || !argv[i + 1][0] || argv[i + 1][0] == '-' || profile) {
                say_error("--profile takes one report path, like `--profile profile.json`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = path_absolute(argv[++i]);
            profile = true;
        } else if (run && strcmp(a, "--profile-warmup") == 0) {
            const char *number = left >= 1 ? argv[i + 1] : "";
            const char *c = number;
            uint64_t value = 0;
            for (; *c >= '0' && *c <= '9' && value <= 1000000000u; c++) value = value * 10u + (uint64_t)(*c - '0');
            if (profile_warmup || c == number || *c || value > 1000000000u) {
                say_error("--profile-warmup takes one whole number from 0 to 1000000000, like `--profile-warmup 60`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
            profile_warmup = true;
        } else if (run && (strcmp(a, "--script") == 0 || strcmp(a, "--interactive") == 0)) {
            if (left < 1) {
                say_error("%s takes a file, like `%s play.txt`", a, a);
                free(defines);
                return 2;
            }
            // The game runs in its own folder: the file is where the command says, from here
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = path_absolute(argv[++i]);
            ends = profile_bounded = true;
        } else if (run && strcmp(a, "--frames") == 0) {
            if (left < 1) {
                say_error("--frames takes a number, like `--frames 300`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
            ends = profile_bounded = true;
        } else if (run && strcmp(a, "--frame-rate") == 0) {
            // The game says what's wrong with a value
            if (left < 1) {
                say_error("--frame-rate takes the run's frames per second, like `--frame-rate 144`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
        } else if (run && (strcmp(a, "--ticks-alongside") == 0 || strcmp(a, "--paced") == 0)) {
            game_args[game_arg_count++] = a;
        } else if (run && (strcmp(a, "--latency") == 0 || strcmp(a, "--jitter") == 0 || strcmp(a, "--loss") == 0)) {
            // The game says what's wrong with a value: a player's (2:120) needs its --players
            if (left < 1) {
                say_error("%s takes %s", a,
                        a[3] == 'a' ? "the delay in milliseconds each way, like `--latency 80`"
                        : a[2] == 'j' ? "the most extra delay in milliseconds, like `--jitter 20`"
                                : "the percentage of packets to drop, like `--loss 5`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
        } else if (run && strcmp(a, "--players") == 0) {
            if (left < 1) {
                say_error("--players takes a number of players, like `--players 2`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
            players = true;
        } else if (run && strcmp(a, "--size") == 0) {
            if (left < 2) {
                say_error("--size takes the screen's width and height, like "
                          "`--size 1280 720`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
            game_args[game_arg_count++] = argv[++i];
            sized = true;
        } else if (run && strcmp(a, "--seed") == 0) {
            // Said before anything is built: the game would refuse it too
            const char *seed = left >= 1 ? argv[i + 1] : "";
            uint64_t value = 0;
            const char *c = seed;
            for (; *c >= '0' && *c <= '9' && value <= 2147483647u; c++) value = value * 10u + (uint64_t)(*c - '0');
            if (c == seed || *c || value > 2147483647u) {
                say_error("--seed takes a whole number from 0 to 2147483647, "
                          "like `--seed 7`");
                free(defines);
                return 2;
            }
            game_args[game_arg_count++] = a;
            game_args[game_arg_count++] = argv[++i];
        } else if (run && strcmp(a, "--no-open") == 0) open_page = false;
        else if (strcmp(a, "--release") == 0) opts.release = true;
        else if (strcmp(a, "--dev") == 0) dev = 1;
        else if (run && strcmp(a, "--no-dev") == 0) dev = 0;
        else if (strcmp(a, "--distribution") == 0) opts.distribution = opts.release = true;
        else if (strncmp(a, "-O", 2) == 0) {
            if (strlen(a) != 3 || a[2] < '0' || a[2] > '3' || opts.optimization) {
                say_error("choose one optimization level: -O0, -O1, -O2 or -O3; deterministic math stays enabled");
                free(defines);
                return 2;
            }
            opts.optimization = a;
        } else if (strcmp(a, "--web") == 0) opts.web = true;
        else if (build && strcmp(a, "--single-file") == 0) opts.single_file = true;
        else if (unity && strcmp(a, "--android") == 0) opts.android = true;
        else if (unity && strcmp(a, "--ios") == 0) opts.ios = true;
        else if ((build || unity) && strcmp(a, "--linux") == 0) opts.linux_target = true;
        else if (strcmp(a, "--define") == 0) {
            const char *name = left >= 1 ? argv[++i] : "";
            if (!lex_define_ok(name)) {
                say_error("--define takes a symbol, like `--define FAST`, or a symbol with a value, like "
                          "`--define ARMY_SIDE=500`%s",
                        strncmp(name, "PURR_", 5) == 0 || strncmp(name, "PACKAGE_", 8) == 0
                            ? ": PURR_ and PACKAGE_ prefixes are reserved by Purr; choose a different symbol"
                            : "");
                free(defines);
                return 2;
            }
            // A name said again says its value again: the later one, once, so C's -D says it once too
            const int length = lex_define_name_length(name);
            int same = 0;
            while (same < opts.define_count && !(lex_define_name_length(defines[same]) == length && strncmp(defines[same], name, (size_t)length) == 0)) same++;
            if (same < opts.define_count) defines[same] = name;
            else defines[opts.define_count++] = name;
        } else if ((build || run) && strcmp(a, "--scene") == 0) {
            if (!left || !argv[i + 1][0] || argv[i + 1][0] == '-' || opts.scene) {
                say_error("--scene takes one prefab or scene name with its namespace, like `--scene Levels.Start`");
                free(defines);
                return 2;
            }
            opts.scene = argv[++i];
        } else if (strcmp(a, "--title") == 0 && i + 1 < argc) opts.title = argv[++i];
        else if (strcmp(a, "-o") == 0 && i + 1 < argc && (build || unity || page || replay)) opts.output = argv[++i];
        else if (build && strcmp(a, "--report") == 0) {
            if (!left || !argv[i + 1][0] || argv[i + 1][0] == '-' || opts.report) {
                say_error("--report takes one file, like `--report build.json` or `--report build.txt`");
                free(defines);
                return 2;
            }
            opts.report = path_absolute(argv[++i]);
        }
        else if (unity && strcmp(a, "--staged") == 0 && left && argv[i + 1][0] != '-') opts.staged = argv[++i];
        else if ((unity || page) && strcmp(a, "--project") == 0 && left) {
            project = argv[++i]; // Whatever it is: one that isn't a key is said without repeating it
            project_said = true;
        }
        else if ((unity || page) && strcmp(a, "--token-stdin") == 0) token_fed = true;
        else if (unity && strcmp(a, "--batch") == 0) opts.batch = true;
        else if (unity && strcmp(a, "--declarations") == 0) opts.declarations = true;
        else if (unity && strcmp(a, "--components") == 0) opts.declarations = opts.components = true;
        else if (replay && strcmp(a, "--simulation") == 0 && left) simulation = argv[++i];
        else if (replay && strcmp(a, "--source") == 0 && left) source = argv[++i];
        else if (replay && strcmp(a, "--unpack") == 0 && left) unpack = argv[++i];
        else if ((unity || build || run || schedule || replay) && strcmp(a, "--assets") == 0 && i + 1 < argc) opts.unity_assets = argv[++i];
        else if ((unity || build || page || schedule || run || replay) && strcmp(a, "--project-packages") == 0) {
            if (!left || !argv[i + 1][0] || argv[i + 1][0] == '-' || opts.project_packages) {
                say_error("--project-packages takes one project folder containing purr.packages");
                free(defines);
                return 2;
            }
            opts.project_packages = path_absolute(argv[++i]);
        }
        else if (schedule && strcmp(a, "--bindings") == 0) opts.bindings = true;
        else if (schedule && strcmp(a, "--bindings-gdscript") == 0) opts.bindings = opts.bindings_gdscript = true;
        else if (schedule && strcmp(a, "--bindings-typescript") == 0) opts.bindings = opts.bindings_typescript = true;
        else if (schedule && strcmp(a, "--taken") == 0) {
            if (!left || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                say_error("--taken takes a file of the names a script's host has for itself, a line for each: `class Timer`");
                free(defines);
                return 2;
            }
            opts.bindings_taken = argv[++i];
        }
        else if (schedule && strcmp(a, "--stage") == 0) {
            if (!left || !argv[i + 1][0] || argv[i + 1][0] == '-' || opts.stage) {
                say_error("--stage takes one folder for a copy of the project's shared .purr files, like `--stage .purr/shared`");
                free(defines);
                return 2;
            }
            opts.stage = path_absolute(argv[++i]);
        }
        else if (schedule && strcmp(a, "--leave-out") == 0) {
            if (!left || !argv[i + 1][0] || argv[i + 1][0] == '-') {
                say_error("--leave-out takes a folder's name or path, like `--leave-out node_modules`");
                free(defines);
                return 2;
            }
            if (!opts.leave_out) opts.leave_out = leave_out = malloc((size_t)argc * sizeof *leave_out);
            if (!leave_out) abort();
            leave_out[opts.leave_out_count++] = argv[++i];
        }
        else if (schedule && strcmp(a, "--bindings-csharp") == 0) opts.bindings_csharp = true;
        else if (schedule && strcmp(a, "--bindings-csharp-nodes") == 0) opts.bindings = opts.bindings_csharp = opts.bindings_csharp_nodes = true;
        else if (schedule && strcmp(a, "--measured") == 0 && i + 1 < argc) opts.measured = path_absolute(argv[++i]);
        else if (schedule && strcmp(a, "--json") == 0) opts.schedule_json = true;
        else if (schedule && strcmp(a, "--write") == 0 && i + 1 < argc) opts.schedule_to = argv[++i];
        else if (a[0] != '-') opts.folder = a;
        else {
            // Recognized options with no value used to look like unknown options.
            const char *example = NULL;
            if (!left) {
                if (strcmp(a, "--title") == 0) example = "--title \"My Game\"";
                else if (strcmp(a, "--assets") == 0) example = "--assets Assets";
                else if ((build || unity) && strcmp(a, "-o") == 0) example = "-o output/game";
                else if (page && strcmp(a, "-o") == 0) example = "-o src/game";
                else if (replay && strcmp(a, "-o") == 0) example = "-o replay.prw";
                else if ((unity || page) && strcmp(a, "--project") == 0) example = "--project pk_pub_...";
                else if (unity && strcmp(a, "--staged") == 0) example = "--staged build/game";
                else if (strcmp(a, "--simulation") == 0) example = "--simulation <the first line of player.simulation>";
                else if (replay && strcmp(a, "--source") == 0) example = "--source game.prs";
                else if (replay && strcmp(a, "--unpack") == 0) example = "--unpack game";
                else if (run && strcmp(a, "--join") == 0) example = "--join K7QF2M";
                else if (run && strcmp(a, "--connect") == 0) example = "--connect 127.0.0.1:7777";
                else if (run && strcmp(a, "--port") == 0) example = "--port 7777";
                else if (run && strcmp(a, "--max-matches") == 0) example = "--max-matches 64";
                else if (run && strcmp(a, "--max-connections") == 0) example = "--max-connections 256";
                else if (run && strcmp(a, "--shards") == 0) example = "--shards 4";
                else if (run && strcmp(a, "--shard-width") == 0) example = "--shard-width 100";
                else if (run && strcmp(a, "--shard-most") == 0) example = "--shard-most 1000";
            }
            if (example) say_error("%s needs a value, like `%s`; see `purr help %s`", a, example, a);
            else say_error("%s doesn't take '%s'; see `purr help %s`", command, a, command);
            free(defines);
            return 2;
        }
    }

    if (opts.tick_rate && !opts.server) {
        say_error("--tick-rate only works with --server, like `purr %s --server --tick-rate %d`. Set another "
                  "game's rate in its own settings, 'settings { tickRate = %d; }'", command, opts.tick_rate, opts.tick_rate);
        free(defines);
        return 2;
    }

    if (opts.timeout && !opts.server) {
        say_error("--timeout only works with --server, like `purr %s --server --timeout %d`. Set another "
                  "game's timeout in its own settings, 'settings { timeout = %d; }'", command, opts.timeout, opts.timeout);
        free(defines);
        return 2;
    }

    // `dev` declarations: in what purr run builds, as a game is worked on, unless it says otherwise
    opts.dev = dev >= 0 ? dev == 1 : run && !opts.distribution;
    opts.watch = run && !ends && !opts.server; // A run nothing ends reloads as files change
    if (opts.staged && (opts.web || opts.android || opts.ios)) {
        say_error("--staged is for a desktop player; what purr writes for this one is already only what ships");
        free(defines);
        return 2;
    }
    opts.unity = unity;
    opts.embed = unity || page;
    if (page) {
        if (!opts.output || opts.server || opts.web) {
            if (!opts.output) {
                say_error("web needs an output folder, like `purr web -o src/game`");
            } else {
                say_error("web doesn't take %s; remove it",
                        opts.server ? "--server" : "--web");
            }
            free(defines);
            return 2;
        }
        opts.web = true;
    }
    if (unity && (!opts.output || opts.server)) {
        say_error(opts.output ? "unity doesn't take --server; use `purr build --server` for a dedicated server"
                              : "unity needs an output folder, like `purr unity -o Library/Purr`");
        free(defines);
        return 2;
    }
    if (opts.components && !opts.unity_assets) {
        say_error("--components needs --assets, like `purr unity Assets -o Library/Purr/components --components --assets Assets`");
        free(defines);
        return 2;
    }
    if (token_fed && !project_said) {
        say_error("--token-stdin goes with --project, the PurrNet project the build is registered with");
        free(defines);
        return 2;
    }
    if (project_said && (!opts.release || opts.declarations)) {
        say_error(opts.components ? "--components builds no game to register; remove --project"
                  : opts.declarations ? "--declarations builds no game to register; remove --project"
                                    : "--project registers a build that players get; add --release or --distribution");
        free(defines);
        return 2;
    }
    if (project_said && !purr_register_can(project, token_fed)) {
        free(defines);
        return 1;
    }
    const bool again = replay && purr_is_source(opts.folder);
    if (again || unpack) {
        const bool given = simulation || source || opts.unity_assets || opts.project_packages || opts.define_count || dev >= 0;
        if (!again || given || !opts.output == !unpack) {
            say_error(!again ? "--unpack takes a source `purr replay --source` wrote, like `purr replay game.prs --unpack game`"
                      : given ? "a source says what its game was built with; give `purr replay %s` only -o or --unpack"
                              : "a source needs a replay file to build, like `purr replay %s -o replay.prw`, or a folder to unpack into "
                                "with --unpack", opts.folder);
            free(defines);
            return 2;
        }
        opts.release = true;
    } else if (replay) {
        if ((!opts.output && !source) || !simulation || strlen(simulation) != 64 || strspn(simulation, "0123456789abcdef") != 64) {
            say_error("replay needs the built game's simulation, 64 hex digits (the first line of purr unity's "
                      "player.simulation, or `simulation` in purr web's game.js), and a file to write, like "
                      "`purr replay game --simulation <id> -o replay.prw`");
            free(defines);
            return 2;
        }
        opts.release = true;
    }
    // DEBUG is every build's but --release's, unless the command line said it already: --define DEBUG=3 keeps its value
    bool debug_said = false;
    for (int i = 0; i < opts.define_count; i++) {
        debug_said |= lex_define_name_length(defines[i]) == 5 && strncmp(defines[i], "DEBUG", 5) == 0;
    }
    if (!opts.release && !debug_said) {
        defines[opts.define_count++] = "DEBUG";
        opts.debug_implied = true;
    }
    // The game's purr.packages reads them too: its #if lines say which packages this build has
    packages_set_symbols(defines, opts.define_count);
    if (server_args && !opts.server) {
        say_error("--anonymous, --udp-only, --port, --record-matches, --shard-most, --shard-journal (with --shard-verify, "
                  "--shard-seal and --shard-upgrade) and server capacity options require --server");
        free(defines);
        return 2;
    }
    if (opts.server && record_one) {
        say_error("a server can't use --record-match; use `--server --record-matches <folder>`");
        free(defines);
        return 2;
    }
    if (replays_shown && !replays) {
        say_error("--replay-player and --replay-side need `--replay-match <file>`");
        free(defines);
        return 2;
    }
    if ((records || replays) && opts.web) {
        say_error("--record-match, --record-matches and --replay-match don't work with --web");
        free(defines);
        return 2;
    }
    if (opts.server) {
        for (int i = 0; i < game_arg_count; i++) {
            const char *a = game_args[i];
            if (a[0] != '-') continue;
            if (strcmp(a, "--anonymous") == 0 || strcmp(a, "--udp-only") == 0 || strcmp(a, "--shard-verify") == 0
                || strcmp(a, "--shard-seal") == 0 || strcmp(a, "--shard-upgrade") == 0) continue;
            if (strcmp(a, "--port") == 0 || strcmp(a, "--max-matches") == 0
                || strcmp(a, "--max-connections") == 0 || strcmp(a, "--frames") == 0 || strcmp(a, "--shards") == 0
                || strcmp(a, "--shard-width") == 0 || strcmp(a, "--shard-most") == 0 || strcmp(a, "--shard-journal") == 0
                || strcmp(a, "--record-matches") == 0 || strcmp(a, "--replay-match") == 0) { i++; continue; }
            say_error("--server doesn't take %s; remove one of them", a);
            free(defines);
            return 2;
        }
    }
    if (opts.server && (opts.web || sized || players)) {
        say_error("--server doesn't work with --web, --size or --players; remove them");
        free(defines);
        return 2;
    }
    if (opts.single_file && !opts.web) {
        say_error("--single-file needs --web");
        free(defines);
        return 2;
    }
    if (opts.web + opts.android + opts.ios + opts.linux_target > 1) {
        say_error("use only one of --web, --linux, --android and --ios");
        free(defines);
        return 2;
    }
    if (profile_warmup && !profile) {
        say_error("--profile-warmup needs --profile <report.json>");
        free(defines);
        return 2;
    }
    if (profile && opts.web) {
        say_error("--profile doesn't work with --web; profile a native run");
        free(defines);
        return 2;
    }
    if (profile && !profile_bounded) {
        say_error("--profile needs --frames <n>, --script <file> or --interactive <replay.txt> to end the run");
        free(defines);
        return 2;
    }
    if (players && !ends) {
        // Said before anything is built: the game would refuse it too
        say_error("--players needs --frames, --script or --interactive to end the run");
        free(defines);
        return 2;
    }
    if ((ends || sized) && opts.web) {
        say_error("%s with --web",
                ends ? "--frames, --script, --interactive and --replay-match don't work" : "--size doesn't work");
        free(defines);
        return 2;
    }
    if (data_directory && opts.web) {
        say_error("--data-dir doesn't work with --web; a page saves in browser storage");
        free(defines);
        return 2;
    }
    if (run && sys_hidden()) {
        // Nobody watches: the run has to end by itself, and no browser opens
        if (!ends && !opts.web) {
            say_error("with PURR_HIDDEN set, run needs --frames <n>, --script <file> or --interactive <file> to "
                      "end it");
            free(defines);
            return 2;
        }
        open_page = false;
    }
    if (from && (dev == 0 || opts.distribution || opts.server)) {
        say_error("--from needs a dev build; remove --no-dev, --distribution and --server");
        free(defines);
        return 2;
    }
    // A player's run keeps its checkpoints in the project's `checkpoints` folder, where they can be shared
    char *checkpoints = NULL;
    if (run && !opts.server && !opts.web) { // A page's go through purr run --web (answer_checkpoint)
        if (game_arg_count > 125) {
            say_error("run takes each of its options once");
            free(defines);
            return 2;
        }
        char *project = path_absolute(opts.folder);
        checkpoints = path_join(project, "checkpoints");
        free(project);
        game_args[game_arg_count++] = "--checkpoints";
        game_args[game_arg_count++] = checkpoints;
    }
    // The editor compiles before it builds; run by hand, nothing else says the C# played is an older one
    if (opts.unity_assets && (run || build || page)) {
        char *newer = unity_csharp_saved_since(opts.unity_assets);
        if (newer)
            say_warning("%s was saved after Unity last compiled this project, so this may play the C# from before. "
                        "purr plays what Unity's compile made of the scripts. Let the open Unity editor compile (focus its window), "
                        "or close it and run: Unity -batchmode -nographics -quit -projectPath <project> "
                        "-executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch", newer);
        free(newer);
    }
    name_copies(opts.folder);
    int code = 0;
    if (schedule) {
        code = purr_schedule(&opts) ? 0 : 1;
    } else if (run && !opts.web) {
        code = opts.watch ? purr_run_reloading(root, &opts, game_args) : purr_run_native(root, &opts, game_args);
    } else if (run) {
        code = purr_run_web(root, &opts, open_page, game_args);
    } else if (unity) {
        code = purr_unity(root, &opts);
    } else if (page) {
        code = purr_web(root, &opts);
    } else if (replay) {
        code = unpack ? purr_replay_unpack(opts.folder, unpack) : again ? purr_replay_again(root, &opts)
             : purr_replay(root, &opts, simulation, source);
    } else {
        char *program = purr_build(root, &opts);
        if (!program) code = 1;
        else {
            asset_sizes_print(stdout, &sizes);
            say_made("game", program);
            if (!say_is_json()) printf("Built %s\n", program);
        }
        asset_sizes_free(&sizes);
    }
    if (project_said && code == 0) code = purr_register_built(&opts, project, token_fed);
    free(checkpoints);
    free(leave_out);
    free(defines);
    return code;
}

// `--messages json`, wherever it is on the command line, which every command takes: taken out of `argv`, and purr says
// everything as JSON from here on (say.h). False after saying what's wrong with it.
static bool take_messages(int *argc, char **argv)
{
    int count = 0;
    const bool run = *argc > 1 && strcmp(argv[1], "run") == 0, help = *argc > 1 && strcmp(argv[1], "help") == 0;
    bool ok = true;
    for (int i = 0; i < *argc; i++) {
        const bool value = i + 1 < *argc && strcmp(argv[i + 1], "json") == 0;
        if (i == 0 || strcmp(argv[i], "--messages") != 0 || (help && !value)) { // `purr help --messages` asks what it is
            argv[count++] = argv[i];
            continue;
        }
        if (value) {
            say_json();
            sys_set_heard(say_output);
        }
        ok &= value;
        if (i + 1 < *argc && argv[i + 1][0] != '-') i++;
    }
    if (count < *argc) argv[count] = NULL;
    *argc = count;
    if (!ok) say_error("--messages takes json, like `purr build --messages json`");
    else if (run && say_is_json()) say_error("run doesn't take --messages, because its output is the game's; use `purr build --messages json`");
    else return true;
    return false;
}

int main(int argc, char **argv)
{
    purr_register_take_token();
#ifdef PURR_EMBEDDED_CLANG
    // purr is its own C compiler: `purr cc` is clang, which runs itself again
    // as `purr -cc1` when it compiles in another process.
    if (argc > 1 && (strcmp(argv[1], "cc") == 0 || strcmp(argv[1], "ld") == 0 || strcmp(argv[1], "-cc1") == 0)) {
        return purr_cc(argc, (const char **)argv);
    }
#endif
    const char *log_env = sys_env("PURR_BUILD_LOG");
    char *done_path = NULL, *log_path = NULL;
    if (log_env) {
        log_path = malloc(strlen(log_env) + 1);
        if (!log_path) abort();
        strcpy(log_path, log_env);
        sys_unset_env("PURR_BUILD_LOG");
        char *dir = path_dir(log_path);
        if (dir && *dir) sys_mkdirs(dir);
        free(dir);
        if (sys_redirect_output(log_path)) {
            done_path = malloc(strlen(log_path) + 6);
            if (done_path) snprintf(done_path, strlen(log_path) + 6, "%s.done", log_path);
        }
    }
    say_program("purr");
    const int code = take_messages(&argc, argv) ? command_main(argc, argv) : 2;
    say_end(code);
    free(log_path);
    if (done_path) {
        fflush(stdout);
        fflush(stderr);
        char buf[32];
        snprintf(buf, sizeof buf, "%d\n", code);
        char *tmp = malloc(strlen(done_path) + 5);
        if (tmp) {
            snprintf(tmp, strlen(done_path) + 5, "%s.tmp", done_path);
            if (sys_write_text(tmp, buf)) sys_replace(tmp, done_path);
            free(tmp);
        }
        free(done_path);
    }
    return code;
}
