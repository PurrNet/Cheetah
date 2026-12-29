// Exercise the command's actual dispatch. The fixture builds and runs no game:
// its run entrypoints return a distinctive game exit code, and keep what the
// game's command line would have been.
#define main purr_command_main
#define sys_hidden fixture_hidden
#include "../main.c"
#undef sys_hidden
#undef main

static char calls[16];
int purr_unity(const char *root, const build_options *opts) { (void)root; (void)opts; return 0; }
int purr_web(const char *root, const build_options *opts) { (void)root; (void)opts; return 0; }
bool purr_register_can(const char *project, const bool fed) { (void)project; (void)fed; return true; }
int purr_register_built(const build_options *opts, const char *project, const bool fed) { (void)opts; (void)project; (void)fed; return 0; }
int purr_replay(const char *root, const build_options *opts, const char *simulation, const char *source) { (void)root; (void)opts; (void)simulation; (void)source; return 0; }
int purr_replay_again(const char *root, const build_options *opts) { (void)root; (void)opts; return 0; }
int purr_replay_unpack(const char *source, const char *to) { (void)source; (void)to; return 0; }
bool purr_is_source(const char *path) { (void)path; return false; }
static size_t call_count;
static const char *passed[128]; // What the last run was given for its game
static int passed_count;
static const char *passed_optimization;
static bool passed_release, passed_distribution, passed_debug;
static const char *passed_scene;

static void called(const char call)
{
    if (call_count + 1 >= sizeof calls) abort();
    calls[call_count++] = call;
    calls[call_count] = '\0';
}

// The folder of checkpoints a player's run was given, set aside from the rest: a copy, as the command frees its own
static char passed_checkpoints_copy[4096];
static const char *passed_checkpoints;

static void pass(const char *const *args)
{
    passed_count = 0;
    passed_checkpoints = NULL;
    for (int i = 0; args[i]; i++) {
        if (strcmp(args[i], "--checkpoints") == 0 && args[i + 1]) {
            snprintf(passed_checkpoints_copy, sizeof passed_checkpoints_copy, "%s", args[++i]);
            passed_checkpoints = passed_checkpoints_copy;
            continue;
        }
        if (passed_count >= (int)(sizeof passed / sizeof passed[0])) abort();
        passed[passed_count++] = args[i];
    }
}

bool fixture_hidden(void)
{
    // A run nothing ends is refused where nobody watches. Its fixture
    // entrypoint below returns immediately, without starting anything.
    return false;
}

int purr_run_native(const char *root, const build_options *opts, const char *const *args)
{
    (void)root;
    passed_optimization = opts->optimization;
    passed_release = opts->release;
    passed_distribution = opts->distribution;
    passed_debug = false;
    for (int i = 0; i < opts->define_count; i++)
        if (strcmp(opts->defines[i], "DEBUG") == 0) passed_debug = true;
    passed_scene = opts->scene;
    pass(args);
    called(opts->watch ? 'X' : 'N');
    return 13;
}

int purr_run_reloading(const char *root, const build_options *opts, const char *const *args)
{
    (void)root;
    pass(args);
    called(opts->watch ? 'W' : 'X');
    return 13;
}

int purr_run_web(const char *root, const build_options *opts, const bool open_page, const char *const *args)
{
    (void)root;
    (void)open_page;
    pass(args);
    called(opts->watch ? 'w' : 'b');
    return 13;
}

// Startup and unrelated commands have no work in this fixture. Abort if
// dispatch reaches an unrelated command, so an unexpected path cannot pass.
void packages_set_builtin_folder(const char *folder) { (void)folder; }
void packages_set_symbols(const char *const *names, const int count) { (void)names; (void)count; }
char *packages_unity_game(const char *folder) { (void)folder; abort(); }
char *find_clang(void) { abort(); }
char *find_web_clang(void) { abort(); }
char *find_wasm_ld(const char *clang) { (void)clang; abort(); }
int purr_add(const char *folder, const char *what) { (void)folder; (void)what; abort(); }
int purr_eject(const char *folder, const char *name) { (void)folder; (void)name; abort(); }
int purr_update(const char *folder, const char *const *names, const int count)
{
    (void)folder;
    (void)names;
    (void)count;
    abort();
}
int purr_fetch(const char *folder) { (void)folder; abort(); }
int purr_port(const int argc, char **argv) { (void)argc; (void)argv; abort(); }
int purr_runtime(const int argc, char **argv) { (void)argc; (void)argv; abort(); }
int purr_unreal(const int argc, char **argv) { (void)argc; (void)argv; abort(); }
int purr_edits(const int argc, char **argv) { (void)argc; (void)argv; abort(); }
int purr_register(const int argc, char **argv) { (void)argc; (void)argv; abort(); }
int purr_server_check(const int argc, char **argv) { (void)argc; (void)argv; abort(); }
void purr_register_take_token(void) { }
char *unity_kinds(const char *names) { (void)names; abort(); }
char *unity_csharp_saved_since(const char *assets) { (void)assets; return NULL; }
bool purr_schedule(const build_options *opts) { (void)opts; abort(); }
int purr_precompile_editor(const char *root, const char *ar) { (void)root; (void)ar; abort(); }
char *purr_build(const char *root, const build_options *opts) { (void)root; (void)opts; abort(); }

int main(void)
{
    struct {
        char *argv[6];
        int argc;
        const char *calls;
    } runs[] = {
        {{"purr", "run"}, 2, "W"},
        {{"purr", "run", "--size", "640", "480"}, 5, "W"},
        {{"purr", "run", "--data-dir", "test saves"}, 4, "W"},
        {{"purr", "run", "--frames", "1"}, 4, "N"},
        {{"purr", "run", "--frames", "1", "--profile", "report.json"}, 6, "N"},
        {{"purr", "run", "--profile", "report.json", "--script", "play.txt"}, 6, "N"},
        {{"purr", "run", "--interactive", "play.txt", "--profile", "report.json"}, 6, "N"},
        {{"purr", "run", "--script", "play.txt"}, 4, "N"},
        {{"purr", "run", "--interactive", "play.txt"}, 4, "N"},
        {{"purr", "run", "--replay-match", "match.purrrec"}, 4, "N"},
        {{"purr", "run", "--web", "--no-open"}, 4, "w"},
        {{"purr", "run", "--server", "--anonymous"}, 4, "N"},
        {{"purr", "run", "--server", "--frames", "2"}, 5, "N"},
    };
    for (size_t i = 0; i < sizeof runs / sizeof runs[0]; i++) {
        call_count = 0;
        calls[0] = '\0';
        const int code = purr_command_main(runs[i].argc, runs[i].argv);
        if (code != 13 || strcmp(calls, runs[i].calls) != 0) {
            fprintf(stderr, "run %zu: expected the run alone, and exit code 13; got calls '%s' and code %d\n", i, calls, code);
            return 1;
        }
    }
    puts("ok: native and web runs end with the game's exit code, with no work after them");

    // What a run or a build no longer takes is refused before anything is built: a window's and a sound device's
    // options, and an Android app of the game's own
    struct {
        char *argv[6];
        int argc;
    } gone[] = {
        {{"purr", "run", "--capture", "frame.png"}, 4},
        {{"purr", "run", "--capture-audio", "run.wav"}, 4},
        {{"purr", "run", "--record", "run.gif"}, 4},
        {{"purr", "run", "--microphone", "voice.wav"}, 4},
        {{"purr", "run", "--frames", "1", "--scale", "2"}, 6},
        {{"purr", "run", "--frames", "1", "--stats"}, 5},
        {{"purr", "run", "--frames", "1", "--debug-views"}, 5},
        {{"purr", "run", "--android"}, 3},
        {{"purr", "build", "--android"}, 3},
        {{"purr", "build", "--ios"}, 3},
    };
    for (size_t i = 0; i < sizeof gone / sizeof gone[0]; i++) {
        call_count = 0;
        calls[0] = '\0';
        if (purr_command_main(gone[i].argc, gone[i].argv) != 2 || call_count) {
            fprintf(stderr, "refusal %zu: `%s %s %s` must fail before building or running\n", i, gone[i].argv[0], gone[i].argv[1],
                    gone[i].argv[gone[i].argc - 1]);
            return 1;
        }
    }
    puts("ok: a window's options and an Android app are refused");

    const char *modes[] = {"--release", "--distribution"};
    for (int i = 0; i < 2; i++) {
        char *mode[] = {"purr", "run", "--frames", "1", (char *)modes[i]};
        call_count = 0;
        if (purr_command_main(5, mode) != 13 || !passed_release
            || passed_distribution != (i == 1) || passed_debug || passed_count != 2) {
            fputs("optimized mode must reach the build without DEBUG or a host argument\n", stderr);
            return 1;
        }
    }
    // A player's run keeps its checkpoints in the project's folder; a server's has none
    {
        char *player[] = {"purr", "run", "--frames", "1"};
        if (purr_command_main(4, player) != 13 || !passed_checkpoints
            || strcmp(passed_checkpoints + strlen(passed_checkpoints) - strlen("checkpoints"), "checkpoints") != 0) {
            fputs("a player's run must be given the project's checkpoints folder\n", stderr);
            return 1;
        }
        char *server[] = {"purr", "run", "--server", "--frames", "1"};
        if (purr_command_main(5, server) != 13 || passed_checkpoints) {
            fputs("a server's run takes no checkpoints folder\n", stderr);
            return 1;
        }
    }

    const char *levels[] = {"-O0", "-O1", "-O2", "-O3"};
    for (int i = 0; i < 4; i++) {
        char *level[] = {"purr", "run", "--frames", "1", (char *)levels[i]};
        call_count = 0;
        if (purr_command_main(5, level) != 13 || !passed_optimization
            || strcmp(passed_optimization, levels[i]) || passed_release || !passed_debug || passed_count != 2) {
            fputs("optimization override must preserve debug mode and stay out of host arguments\n", stderr);
            return 1;
        }
    }
    const char *invalid_levels[] = {"-O", "-O4", "-Ofast", "-Os", "-O33"};
    for (size_t i = 0; i < sizeof invalid_levels / sizeof invalid_levels[0]; i++) {
        char *level[] = {"purr", "run", "--frames", "1", (char *)invalid_levels[i]};
        call_count = 0;
        if (purr_command_main(5, level) != 2 || call_count) return 1;
    }
    char *duplicate[] = {"purr", "run", "--frames", "1", "-O2", "-O3"};
    call_count = 0;
    if (purr_command_main(6, duplicate) != 2 || call_count) return 1;

    struct {
        char *argv[10];
        int argc;
    } invalid_profiles[] = {
        {{"purr", "run", "--profile"}, 3},
        {{"purr", "run", "--profile", ""}, 4},
        {{"purr", "run", "--profile", "--frames", "1"}, 5},
        {{"purr", "run", "--profile", "report.json"}, 4},
        {{"purr", "run", "--frames", "1", "--profile", "one.json", "--profile", "two.json"}, 8},
        {{"purr", "run", "--frames", "1", "--profile-warmup", "0"}, 6},
        {{"purr", "run", "--frames", "1", "--profile", "report.json", "--profile-warmup"}, 7},
        {{"purr", "run", "--frames", "1", "--profile", "report.json", "--profile-warmup", "-1"}, 8},
        {{"purr", "run", "--frames", "1", "--profile", "report.json", "--profile-warmup", "1.5"}, 8},
        {{"purr", "run", "--frames", "1", "--profile", "report.json", "--profile-warmup", "1000000001"}, 8},
        {{"purr", "run", "--frames", "1", "--profile", "report.json", "--profile-warmup", "99999999999999999999"}, 8},
        {{"purr", "run", "--frames", "1", "--profile", "report.json", "--profile-warmup", "0", "--profile-warmup", "1"}, 10},
        {{"purr", "run", "--web", "--frames", "1", "--profile", "report.json"}, 7},
        {{"purr", "run", "--server", "--frames", "1", "--profile", "report.json"}, 7},
    };
    for (size_t i = 0; i < sizeof invalid_profiles / sizeof invalid_profiles[0]; i++) {
        call_count = 0;
        calls[0] = '\0';
        if (purr_command_main(invalid_profiles[i].argc, invalid_profiles[i].argv) != 2 || call_count) {
            fprintf(stderr, "profile refusal %zu must fail before building or running\n", i);
            return 1;
        }
    }
    const char *warmups[] = {"0", "1000000000"};
    for (size_t i = 0; i < sizeof warmups / sizeof warmups[0]; i++) {
        char *warmup[] = {"purr", "run", "--frames", "1", "--profile-warmup", (char *)warmups[i], "--profile", "report.json"};
        call_count = 0;
        if (purr_command_main(8, warmup) != 13 || passed_count != 6 || strcmp(passed[3], warmups[i])) return 1;
    }
    puts("ok: profiling requires a native run that ends by itself and validates warmup before building");

    // Every option of the game's own command line, each once, with the game's
    // folder after them: there's room for them all, and the game is given each
    // as it was typed, but for the files, which are where the command says
    // from here, as the game runs in its own folder.
    char *all[] = {"purr", "run", "--host", "7777", "--join", "K7QF2M", "--connect", "localhost",
                   "--script", "play.txt", "--interactive", "live play.txt", "--frames", "1",
                   "--players", "2", "--seed", "7", "--data-dir", "test saves", "--size", "640", "480",
                   "--profile", "test profile.json", "--profile-warmup", "60", "--frame-rate", "144", "--ticks-alongside", "--paced",
                   "--latency", "80", "--jitter", "10", "--loss", "5", "--latency", "2:120", "game"};
    const int all_count = (int)(sizeof all / sizeof all[0]);
    call_count = 0;
    calls[0] = '\0';
    passed_count = 0;
    const int code = purr_command_main(all_count, all);
    if (code != 13 || strcmp(calls, "N") != 0 || passed_count != all_count - 3) {
        fprintf(stderr, "every option once: expected a run with no window given %d arguments and exit code 13; got calls '%s', "
                        "%d arguments and code %d\n", all_count - 3, calls, passed_count, code);
        return 1;
    }
    for (int i = 0; i < passed_count; i++) {
        const char *typed = all[i + 2];
        const char *before = i > 0 ? all[i + 1] : "";
        const bool file = strcmp(before, "--script") == 0 || strcmp(before, "--interactive") == 0 ||
                          strcmp(before, "--data-dir") == 0 || strcmp(before, "--profile") == 0;
        const char *expected = file ? path_absolute(typed) : typed;
        if (strcmp(passed[i], expected) != 0) {
            fprintf(stderr, "every option once: argument %d should be '%s', not '%s'\n", i, expected, passed[i]);
            return 1;
        }
    }
    puts("ok: a run passes on every option of the game's command line, its files as paths from here");

    char *startup[] = {"purr", "run", "game", "--scene", "Levels.First", "--frames", "1"};
    call_count = 0;
    calls[0] = '\0';
    if (purr_command_main((int)(sizeof startup / sizeof startup[0]), startup) != 13
        || strcmp(calls, "N") || passed_count != 2 || strcmp(passed[0], "--frames") || strcmp(passed[1], "1")
        || !passed_scene || strcmp(passed_scene, "Levels.First")) {
        fputs("startup options must reach the compiler without entering the host command line\n", stderr);
        return 1;
    }
    {
        char *invalid[] = {"purr", "run", "--scene"};
        call_count = 0;
        calls[0] = '\0';
        if (purr_command_main(3, invalid) != 2 || calls[0]) {
            fputs("an incomplete startup option must fail before running\n", stderr);
            return 1;
        }
    }
    puts("ok: startup selection stays a compiler option");

    // More of them than that is said, never written past the room there is
    char *many[2 + 3 * 48] = {"purr", "run"};
    for (int i = 0; i < 48; i++) {
        many[2 + 3 * i] = "--size";
        many[3 + 3 * i] = "640";
        many[4 + 3 * i] = "480";
    }
    call_count = 0;
    calls[0] = '\0';
    const int refused = purr_command_main(2 + 3 * 48, many);
    if (refused != 2 || calls[0]) {
        fprintf(stderr, "an option given 48 times: expected exit code 2 and no run; got calls '%s' and code %d\n", calls, refused);
        return 1;
    }
    puts("ok: an option given over and over is refused");
    return 0;
}
