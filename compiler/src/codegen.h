#pragma once

#include "ast.h"
#include "baked_shapes.h"

// What purr needs of the game's settings to build it, beyond its C.
typedef struct game_info {
    bool assets_affect_match; // Gameplay assets contribute to game identity; edits require a build, not only a new pack
    char simulation[65]; // Generated compatibility identity, as lowercase SHA-256.
    uint32_t max_players; // PURR_GAME_PLAYERS for the Unity player's build, including the default.
    bool fetched_assets; // An asset is a URL's: asked about at each build, and not among asset_paths
    // The files and folders its assets name (asset_files.h), for whoever
    // watches them: malloc'd, each path malloc'd, for the caller to free.
    char **asset_paths;
    int asset_count;
    double collision_bytes; // What the game's own collision meshes and terrain come to, cooked (collision_room_codegen.inc)
    // Every file its assets are made of (a glob's matches one by one, a .gltf's buffers, a fetched URL's copy) and its
    // .tweaks files, with codegen_options.list_read: malloc'd as asset_paths are, in pairs. The first of a pair is the
    // source file whose asset it is, "" for a file that is in the game's folder whichever source names it.
    char **read_files;
    int read_count; // Of both, twice as many as there are files
} game_info;

// What the CLI hashed of the game's C and of the symbols it builds with (compiler/cli/build.c), for the simulation's
// identity and the parts a refused join names (write_identity). NULL where nothing but the game's Purr counts.
typedef struct codegen_external_package {
    const char *name;   // The package's name; "" for the game's own C
    uint8_t digest[32]; // Its C files' names and bytes
} codegen_external_package;

typedef struct codegen_external {
    uint8_t identity[32]; // What the identity mixes in: every C file, and the symbols where they count
    uint8_t c[32];        // The C files alone
    uint8_t symbols[32];  // The symbols that count alone; zeros where none count
    bool symbols_count;   // The build's --define symbols count: C that isn't purr's own is among the files
    bool debug_implied;   // The build's DEBUG is its mode's (no --release), which counts for nobody's C
    const codegen_external_package *packages; // Each with C files, the game's own first
    int package_count;
} codegen_external;

typedef struct codegen_options {
    const char *name;        // Base name of the generated files.
    const char *out_dir;
    bool line_directives;    // Map generated code back to .purr lines for debuggers.
    // If set, the folder the generated C is compiled in: the files its text names (#line, its first comment, the
    // profile's sources) are named by their path from it, so a game's C is the same text in every checkout and a
    // compile cache shares it (--paths-from). NULL: as purrc was given them
    const char *paths_from;
    // With line_directives: write the plumbing, all but the game's own code, as <name>_plumbing.c, for a debug build
    // to compile optimized while the game's code (<name>.c) stays as it was written (plumbing_split.inc).
    bool split_plumbing;
    bool split_own_code;           // With split_plumbing and split_code: the game's own code in parts too, as the plumbing is
    // With split_plumbing: the game's own code is the plumbing's too, for a build whose .purr nobody steps through, as an
    // engine's is (its developers write C# or GDScript). Each of its source files' code is in one of a few files of its own,
    // <name>_plumbing_code1.c on, so that an edit, which moves the lines after it, compiles that one
    bool code_optimized;
    bool split_code; // Stable generated C partitions, listed in <name>_parts.txt.
    size_t split_code_min_bytes; // Smaller files stay whole (CLI only; purrc splits explicitly).
    int split_code_parts;          // The most parts of the code: a power of two up to 32 (0: 4).
    size_t split_code_part_bytes;  // Fewer parts where they'd have less code than this each (0: always the most).
    bool visualizers;        // Also write <name>.natvis and <name>_lldb.py: how debuggers show the game's values.
    bool layout;             // Describe the data layout as purr_game_layout (purr/layout.h), for hot reloading.
    bool embed;              // ...and purr_game_embed (purr/embed_game.h), for another program to run it (purr/embed.h): implies layout.
    bool embed_players;      // A build whose clients are another program's (purr build --server --embedded-clients):
                             // the match has what embed adds to it (add_embed_players), so the two are one simulation.
    bool strip_unused_assets; // Closed release games only: exclude assets never referenced by checked Purr code/defaults.
    bool strip_names;        // Omit diagnostic/source names; keep a private <name>.names map beside generated C.
    bool purr_lines;         // The C names the lines of the Purr, lowered or not: a web page's program, whose package looks
                             // them up in the map as it is now (an edit that only moves the TypeScript builds nothing).
    bool replay_reactor;     // No page exports, refusal diagnostics or application metadata in a private replay.
    bool no_loop_indexes;    // Every loop gone through plainly, none through an index: for comparisons.
    bool no_call_merging;    // Every call as written, a pure function's repeated ones too: for comparisons.
    int objects;             // Every list, map and class of the game's languages is an object in a store: for comparisons.
    const char *object_marks; // ...or those of the places this file lists (object_marks_read)
    const struct object_marks *marks; // ...or these: what compiling it the first time found
    const struct object_marks *shared_marks; // With OBJECTS_STORED: the same, whose objects can't be left plain values
    const struct names *names; // ...and the locals that are names for places (names.h)
    const struct sharing_found *proof; // ...and all the proof found (sharing.h)
    bool again; // It's that second time
    const char *objects_to;  // Where that is written, for tests: "-" for standard output
    const struct sharing_options *sharing; // If set, which places keep objects nobody else keeps is written there (sharing.h)
    bool no_cached;          // `cached` functions run every time they're called, remembering nothing: for comparisons.
    bool keep_transforms;    // Every Transform a prefab offers is kept, reached or not (transform_kept.inc): for comparisons.
    bool server; // Preserve the client compatibility identity; emit server build metadata.
    bool strip_server_assets; // Explicit closed-world promise for the simulation asset closure.
    sb *externs;             // If set, gets the C function of each extern function, a line each (for purr's checks).
    game_info *info;         // If set, gets what purr needs of the game's settings.
    bool list_read;          // ...with the files it's made of (game_info.read_files), for its source (purr replay --source)
    // The identity the program says in place of its own, 64 hex digits: a match built again from its source is the
    // match it was, whichever purr builds it. `info` still gets its own.
    const char *simulation;
    bool outline;            // Instead of the schedule, print what it declares, as JSON (purrc --outline: print_outline).
    sb *outline_to;          // If set, gets that JSON too as the game generates, once it's checked.
    bool local_uses;         // Instead of the schedule, print what the code does with local fields, as JSON (purrc --local-uses: print_local_uses).
    sb *local_uses_to;       // If set, gets that JSON too as the game generates, once it's checked.
    bool schedule_json;      // The schedule as an editor reads it, in the place of its text (purrc --schedule-json).
    // If set, gets the schedule too as the game generates, marked, for schedule_made (schedule_text.h) to make what
    // purrc --schedule prints of the same files, byte for byte, of the game its C is written of (after build code ran,
    // and with no word of --embed's own handlers). The C is the same with it and without. `schedule_name` is what its
    // first line calls the game, where that isn't `name`.
    sb *schedule_to;
    const char *schedule_name;
    // Says which of the colliders the program is written with collide with nothing (baked_shapes.h), with this for its
    // hulls. NULL: says nothing, as a Unity project's bake says its own (compiler/cli/unity_meshes.inc)
    baked_hull_of baked_hulls;
    const char *profile;     // With the schedule: a run's report to set it against (purrc --schedule --measured).
    const char *game_folder; // Where the game's .purr/ is, for its asset hashes and fetched URLs; NULL where nothing says
    const char *pack;        // Where to write the pack of the game's assets (purr/pack.h), or NULL
    const char *pack_c;      // Where to write the pack as a C array (purr_game_pack), for hosts that embed it, or NULL
    // If set, called as the pack is built with each asset declaration in it (after pruning): its qualified name, what
    // it is ("Grid2<Color> 512x512", "List<Mesh<Vertex3>> 4 files"), and the bytes of the pack it added. A
    // block two declarations share is counted with the first (purrc --asset-sizes, purr build --asset-sizes).
    void (*asset_size_out)(void *user, const char *name, const char *what, uint64_t bytes);
    void *asset_size_user;
    const char *const *defines; // The symbols the build defines for every file's #if (`--define FAST`, DEBUG), or NULL
    int define_count;
    const codegen_external *external; // The game's C and its symbols, as the identity counts them, or NULL
    const char *scene; // Explicit startup prefab or scene, overriding settings.startScene and Main.
    // The game's types alone: its systems, views, handlers, functions, frags and verts are left out before checking,
    // so code that doesn't build yet doesn't keep its types from building (purr unity --declarations)
    bool declarations_only;
    // What the files declare as C# for game C# outside Unity (purrc --csharp-data: csharp_data_print), instead of
    // generating code: they're declarations another program uses, with no entry point of their own
    bool csharp_data;
    bool require_unity_helpers; // A failed declaration pass must leave the last good generated API alone.
    bool unreal_api; // With `bindings`: as C++ headers for Unreal instead (unreal_api.h)
    bool bindings, unity_helpers; // Checked signatures for other frontends, or C# helpers with the Unity outline.
    // With `bindings`: the host's languages, whose files of what the libraries declare go with the signatures (shared_api.h)
    bool bindings_gdscript, bindings_typescript, bindings_csharp;
    bool bindings_csharp_nodes; // Godot's nodes of the components are C# scripts, in place of GDScript's
    const char *bindings_taken; // A file of the names the script's host has for itself (shared_api.h, shared_find), or NULL
    // A dev build (purrc --dev): `dev` declarations are in it. Without it they're left out; code without `dev` can't
    // use them either way
    bool dev;
    // Build code (build_code.h): how its program is compiled, which a build that has none can't run. The C compiler,
    // as a command (NULL-terminated: {"clang"}, or {"purr", "cc"}), with flags for every compile and link (a target,
    // a sysroot) and for the link alone (its libraries), each NULL-terminated or NULL; and where the engine's
    // headers and sources are, which the program is built with
    const char *const *build_cc;
    const char *const *build_flags;
    const char *const *build_libs;
    const char *build_include;
    const char *build_engine;
    bool build_program; // Instead of the game, the program that runs its build code, its main and all (build_code.c)
} codegen_options;

// Writes <out_dir>/<name>.h and <out_dir>/<name>.c (and <name>_plumbing.c). Returns false on I/O errors.
bool codegen(program *prog, const codegen_options *opts);
