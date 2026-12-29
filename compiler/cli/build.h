#pragma once

#include <stdbool.h>

#include "stage.h"

struct asset_sizes;

typedef struct build_options {
    const char *project_packages; // Frontend project with the original purr.packages, outside the staged game
    const char *folder; // The game: every .purr file in it and its subfolders
    bool release;       // Optimized game code with symbols and readable diagnostics
    bool distribution;  // Shipping cuts; implies release
    bool dev;           // The game's `dev` declarations are in it (purrc --dev): purr run's default, purr build --dev
    const char *optimization; // -O0 through -O3, or NULL for the mode defaults; borrowed for watched rebuilds
    bool web;           // A web page, with clang's WebAssembly target: index.html, and the program and pack it downloads
    bool single_file;   // ...or one self-contained .html with them inside, which opens straight from disk
    bool android;       // purr unity alone: a Unity Android player's game, a library for each of Android's CPUs
    bool ios;           // purr unity alone: a Unity iOS player's game, as sources for its Xcode project
    bool linux_target;  // --linux: for Linux on x86-64, from whichever system purr runs on
    bool server;        // Native process with no player of its own, hosting independent matches.
    bool embedded_clients; // --embedded-clients: a server whose players run the game inside another engine (purr unity's)
    int tick_rate;      // --tick-rate: what a server's matches run at unless its own command line says; 0 for the game's
    int timeout;        // --timeout: seconds of silence before a server drops a player, in the same way
    bool server_strip_assets; // Explicit promise that custom C has no hidden asset dependencies.
    // --strip-assets: the same promise for a release or distribution build's pack, which a game with custom C or
    // libraries otherwise keeps whole (strip_game_assets)
    bool strip_assets;
    // --asset-sizes: gets what each asset declaration adds to the pack, from the build's last compile (asset_sizes.h)
    struct asset_sizes *asset_sizes;
    bool watch;         // A run nothing ends: rebuild as the game's files change
    const char *output; // Where the program goes; NULL for <folder>/.build/<name>
    // Internal (a purr run that ends by itself): `output` is in a folder that keeps what this build last made there,
    // so the program is linked again only when what it's made of changed
    bool keep_output;
    // Internal (a purr run that ends by itself): the pack beside the program is purrc's file as it is, where a release
    // build's is compressed for whoever it's handed to (purr/pack.h)
    bool run_pack;
    const char *report; // purr build --report: where the build's report goes (build_report.h), or NULL for none
    const char *title;  // The game's title, over its title setting; NULL for that, or else the folder's name
    // The symbols every file's #if conditions read as defined: --define's, and DEBUG without --release
    const char *const *defines; // Kept by the caller for the build and every watched rebuild
    int define_count;
    // DEBUG is among `defines` because the build isn't --release, not because the command line said it: it is no part
    // of the simulation's identity
    bool debug_implied;
    const char *scene; // Explicit startup override.
    bool unity; // For Unity's Purr package (purr unity): the game built for another program to run (purrc --embed)
    bool embed; // The game built for another program to run (purrc --embed), with its outline: purr unity, purr web
    const char *measured; // purr schedule --measured: a run's profiling report to set the schedule against
    // Frontends read a library before lowering the game: what it declares as JSON, with the files that tell GDScript,
    // TypeScript and Godot's C# of it (compiler/src/shared_api.h); with `bindings_csharp` alone, the C#
    bool bindings, bindings_csharp, bindings_gdscript, bindings_typescript;
    bool bindings_csharp_nodes; // ...where the components' nodes in Godot are C# scripts too
    const char *bindings_taken; // A file of the names their host has for itself (shared_api.h, shared_find), or NULL
    const char *stage; // ...whose own files are then put in this folder, for the match's build (stage.h), or NULL
    const char *const *leave_out; // ...and the folders of the project with none of them, by name or path
    int leave_out_count;
    bool schedule_json; // purr schedule --json: the schedule as an editor's window reads it (schedule.json)
    const char *schedule_to; // purr schedule --write: the file the schedule's text goes into, rather than being printed
    const char *unity_assets; // ...and the Unity project's Assets folder, whose prefabs and scenes it has (unity_assets.h)
    // purr unity --staged: the folder that gets what a player ships of the build and nothing else, each file under the
    // name a player looks for (unity_ship)
    const char *staged;
    // purr unity --declarations: the game's types alone (its systems, views, handlers and functions left out), for
    // the C# of its components while its code doesn't build. Run by purr unity itself, quietly.
    bool declarations;
    // purr unity --components: of those, how Unity saves the game's .purr components alone (components.json), into
    // `output`. Run by a build that finds the project's to be another game's (build.c, find_components), quietly.
    bool components;
    // purr unity --batch: a build nobody edits the project for (Unity's batch mode): a file the build would write for
    // Unity to compile (the Inspector's listeners, unity_listeners.inc) that is out of date is an error, not written
    bool batch;
} build_options;

// Packaging only: build the desktop editor libraries with the staged compiler.
int purr_precompile_editor(const char *root, const char *ar);

// Builds a game with the engine files installed in `root`.
// Returns the program's path (malloc'd), or NULL after reporting
// what went wrong.
char *purr_build(const char *root, const build_options *opts);

// Builds a standalone program and runs it once (a run that ends by itself: --frames,
// --script, --interactive). `args` go to the game (those, and --host, --join,
// --connect, --size), ending with NULL. Returns the game's exit code.
int purr_run_native(const char *root, const build_options *opts, const char *const *args);

// `purr unity`: builds the game for another engine's package into opts->output: the
// host it loads (purr_embed, purr/embed.h), then the game's library (game-<n>,
// with its pack-<n>), numbered on from what's there, which a running game swaps
// in. Once. Returns its exit code.
int purr_unity(const char *root, const build_options *opts);

// purr web: the game for a page whose own program shows it (Three.js through @purrnet/cheetah): the page program
// (game.wasm, its pack, purr.js) and the module the page imports (game.js, game.d.ts), into opts->output. Once.
int purr_web(const char *root, const build_options *opts);

// purr replay: the match alone, as the one file purrnet.dev plays a Consensus match again with, into opts->output. For
// a game built with purr unity or purr web, from the same folder with the same packages, symbols and --dev; refused
// where that isn't `simulation` (64 hex digits). With `source`, also writes there what the file is made of (replay_source.inc),
// once it has seen that the same game can be built of it; 1 where it can't, with the file itself in opts->output. Either
// alone does. Once.
int purr_replay(const char *root, const build_options *opts, const char *simulation, const char *source);
// The same file from a source, opts->folder, by whichever purr this is. It says it's the build the source is of, and may
// not run its matches the same: whoever has the file that build was sent with compares them, tick by tick.
int purr_replay_again(const char *root, const build_options *opts);
bool purr_is_source(const char *path); // Whether there's a source at `path`, and not a game's folder
// purr replay --unpack: the game a source has, as a folder like any other's. `to` can't be there yet, or is empty.
int purr_replay_unpack(const char *source, const char *to);

// Watching run: the game is a library in a small host program, rebuilt whenever
// one of its files changes and swapped into the running game (see purr/host.h).
// `args` go to the game, as for purr_run_native. Returns the game's exit code.
int purr_run_reloading(const char *root, const build_options *opts, const char *const *args);

// The same on the web (`purr run --web`): purr serves the game's page on this
// machine and opens it in a browser if `open_page`. With opts->watch, builds
// the game again whenever one of its files changes, which the page starts in the
// running build's place (see platform/web/purr.js). Otherwise serves one
// standalone build. `args` go to the game. Runs until it's stopped.
int purr_run_web(const char *root, const build_options *opts, bool open_page, const char *const *args);

// What an Unreal project shares with it from Purr, the .purr files under `sources` and the packages `project`'s
// purr.packages lists, as C++ headers (unreal_api_print's text), malloc'd: "" where there are none of either, NULL after
// saying what's wrong. `own` gets the files under `sources`.
char *purr_unreal_headers(const char *project, const char *sources, stage_paths *own);

// Prints the schedule of the game in `opts->folder` (see purrc --schedule), as a
// build with these options has it.
bool purr_schedule(const build_options *opts);
