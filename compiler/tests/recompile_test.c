#include "compile.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void diagnostic(void *user, diag_severity severity, loc at, const char *message)
{
    (void)at;
    (void)message;
    if (severity == DIAG_ERROR) (*(int *)user)++;
}

static char *generated(void)
{
    FILE *file = fopen(RECOMPILE_WORK "/game.c", "rb");
    if (!file) return NULL;
    fseek(file, 0, SEEK_END);
    const long size = ftell(file);
    rewind(file);
    if (size < 0) { fclose(file); return NULL; }
    char *text = malloc((size_t)size + 1);
    if (!text) { fclose(file); return NULL; }
    const size_t read = fread(text, 1, (size_t)size, file);
    fclose(file);
    if (read != (size_t)size) { free(text); return NULL; }
    text[read] = '\0';
    return text;
}

PURR_TEST(recompile_keeps_lane_analysis_inside_each_program)
{
    // Both helper memo tables must forget their arena storage. Alternate the
    // fields the same named helpers read/write, with a failed save between them.
    const char *bodies[] = {
        "void Move(mut Body b) { b.x = Math.Min(b.x + 1, 4); } "
        "float Read(Body b) { return b.x; } ",
        "void Move(mut Body b) { b.y = Math.Min(b.y + 2, 8); } "
        "float Read(Body b) { return b.y; } ",
        "void Move(mut Body b) { b.missing = 1; } "
        "float Read(Body b) { return b.missing; } "
    };
    char *expected[2] = {NULL, NULL};
    for (int pass = 0; pass < 18; pass++) {
        arena_reset();
        const int variant = pass % 3;
        sb source = {0};
        sb_put(&source, "component Body { float x; float y; float[16] spare; } ");
        sb_put(&source, bodies[variant]);
        sb_put(&source, "system Tick(mut Body b) { Move(b); } "
            "view Paint(Body b) { Debug.Log($\"{Read(b)}\"); } "
            "scene Main; event(EarlySpawned) Setup(with Main) { Spawn(Body {}); }");
        const compile_input input = {.path = "recompile.purr", .text = source.data};
        const codegen_options options = {.name = "game", .out_dir = RECOMPILE_WORK, .layout = true};
        int errors = 0;
        diag_set_sink(diagnostic, &errors);
        const bool ok = compile_inputs(&input, 1, &options, NULL);
        diag_set_sink(NULL, NULL);
        PURR_REQUIRE(ok == (variant != 2));
        PURR_CHECK((errors != 0) == (variant == 2));
        char *text = generated();
        PURR_REQUIRE(text);
        if (variant == 2) {
            PURR_CHECK(strcmp(text, expected[1]) == 0); // A failed save keeps the last C.
        } else if (!expected[variant]) {
            expected[variant] = text;
            text = NULL;
        } else {
            PURR_CHECK(strcmp(text, expected[variant]) == 0);
        }
        free(text);
    }
    PURR_CHECK(strcmp(expected[0], expected[1]) != 0);
    free(expected[0]);
    free(expected[1]);
    arena_reset();
}

// What's said once a compilation's memory is let go of, and before the next one starts, reads none of its files: a run
// that rebuilds a game reads what its engine's editor exported in between, and says what's wrong with that.
PURR_TEST(recompile_says_between_compilations_with_no_file_of_the_last_one)
{
    for (int taken = 0; taken < 2; taken++) {
        const compile_input input = {.path = "recompile.purr", .text = "scene Main { }\n"};
        const codegen_options options = {.name = "game", .out_dir = RECOMPILE_WORK};
        int errors = 0;
        diag_set_sink(diagnostic, &errors);
        PURR_CHECK(compile_inputs(&input, 1, &options, NULL) && !errors);
        PURR_CHECK(diag_source_count() > 0);
        if (taken) arena_free_taken(arena_take());
        else arena_reset();
        PURR_CHECK(diag_source_count() == 0);
        diag_error_rule((loc){1, 1, 0}, "the export at '%s' can't be read", "Boxer.json");
        PURR_CHECK(errors == 1);
        diag_set_sink(NULL, NULL);
        diag_reset();
    }
}

// A file given as text, as `purr unity` gives Unity's lowered C# (unity_assets.c), with its `.map` beside it on disk:
// the C's #line still name the C# lines the map says (compile.c, read_lines_map)
PURR_TEST(given_text_takes_its_line_map)
{
    FILE *file = fopen(RECOMPILE_WORK "/given.purr.map", "wb");
    PURR_REQUIRE(file);
    fputs("2\tC:/Game/Assets/Body.cs\t40\t9\n", file);
    fclose(file);
    const compile_input input = {.path = RECOMPILE_WORK "/given.purr",
        .text = "component Body { float x; }\n"
                "system Tick(mut Body b) { b.x += 3.0f; }\n"
                "scene Main; event(EarlySpawned) Setup(with Main) { Spawn(Body {}); }\n"};
    const codegen_options options = {.name = "game", .out_dir = RECOMPILE_WORK, .line_directives = true};
    const bool ok = compile_inputs(&input, 1, &options, NULL);
    PURR_REQUIRE(ok);
    char *text = generated();
    PURR_REQUIRE(text);
    // The #line nearest before b.x += 3 names Body.cs:40
    const char *statement = strstr(text, "3.0f");
    PURR_REQUIRE(statement);
    const char *line = NULL;
    for (const char *p = strstr(text, "#line "); p && p < statement; p = strstr(p + 1, "#line ")) line = p;
    const char *said = "#line 40 \"C:/Game/Assets/Body.cs\"\n";
    PURR_CHECK(line && strncmp(line, said, strlen(said)) == 0);
    // Setup, which the map doesn't name, is no line of anyone's: not of the .purr, which nobody wrote
    for (const char *p = strstr(text, "#line "); p; p = strstr(p + 1, "#line ")) {
        const char *named = strstr(p, "given.purr\""), *end = strchr(p, '\n');
        PURR_CHECK(!named || !end || named > end);
    }
    free(text);
    remove(RECOMPILE_WORK "/given.purr.map");
    arena_reset();
}

// Padding crosses the compact-prefab threshold without changing the level. Compare
// all generated gameplay C, including both placements and inherited field overrides.
PURR_TEST(compact_prefab_matches_full_syntax)
{
    char *reference = NULL;
    for (int pass = 0; pass < 2; pass++) {
        arena_reset();
        sb level = {0};
        sb_put(&level, "prefab Part {\n"
            " entity Tip { Data { id = 5, tint = 255, pos = float3(-3.5, 0, 1), active = true }; }\n"
            " entity Base { Data { id = 5, tint = 255, pos = float3(-3.5, 0, 1), active = true }; }\n"
            "}\n"
            "prefab Track {\n"
            " entity A : Part { entity Tip { Data { id = 10, active = false }; } }\n"
            " entity B : Part { entity Tip { Data { id = 12 }; } }\n"
            " entity Old { Data { removed = 2, id = 6 }; }\n"
            " entity Link { Target { target = A.Tip, index = -3 }; }\n"
            "}\n");
        if (pass) while (level.len < 65536) sb_put(&level, "// padding\n");
        const compile_input inputs[] = {
            {.path = "main.purr", .text =
                "component Data { int id; byte tint; float3 pos; bool active; }\n"
                "component Target { Entity target; int index; }\n"
                "local singleton LocalProbe { LocalEntity root; }\n"
                "scene Main; event(EarlySpawned) Setup(with Main) { Spawn(Track); Spawn(Part); }\n"
                "view LocalSetup(mut LocalProbe probe) { probe.root = local Spawn(Part); }\n"},
            {.path = "Track.unity", .text = level.data}
        };
        const codegen_options options = {.name = "game", .out_dir = RECOMPILE_WORK, .layout = true};
        PURR_REQUIRE(compile_inputs(inputs, 2, &options, NULL));
        char *text = generated();
        PURR_REQUIRE(text);
        if (!pass) reference = text;
        else {
            PURR_CHECK(strcmp(reference, text) == 0);
            free(text);
        }
    }
    free(reference);
    arena_reset();
}

// Move the fields in memory without changing any declarations. Sharing of numeric
// initializers is visible in the graph from which multiplayer compatibility is computed.
PURR_TEST(compact_prefab_identity_is_independent_of_field_addresses)
{
    char reference[65] = {0};
    for (int pass = 0; pass < 4; pass++) {
        arena_reset();
        sb level = {0}, types[2] = {0};
        sb_put(&level, "prefab Track {\n");
        for (int i = 0; i < 32; i++) {
            sb_printf(&types[i / 16], "component C%d { int a; int b; int c; int d; }\n", i);
        }
        for (int i = 0; i < pass; i++) sb_put(&types[1], "// move fields!\n");
        for (int i = 0; i < 3; i++) {
            sb_printf(&level, " entity R%d {\n", i);
            for (int j = 0; j < 32; j++)
                sb_printf(&level, "  C%d { a = 1, b = 2, c = 3, d = 4 };\n", j);
            sb_put(&level, " }\n");
        }
        sb_put(&level, "}\n");
        while (level.len < 65536) sb_put(&level, "// padding\n");
        const compile_input inputs[] = {
            {.path = "left.purr", .text = types[0].data},
            {.path = "right.purr", .text = types[1].data},
            {.path = "Track.unity", .text = level.data},
            {.path = "main.purr", .text = "scene Main; event(EarlySpawned) Setup(with Main) { Spawn(Track); }\n"}
        };
        game_info info = {0};
        const codegen_options options = {.name = "game", .out_dir = RECOMPILE_WORK, .layout = true, .info = &info};
        PURR_REQUIRE(compile_inputs(inputs, 4, &options, NULL));
        PURR_REQUIRE(strlen(info.simulation) == 64);
        if (!pass) memcpy(reference, info.simulation, sizeof reference);
        else PURR_CHECK(strcmp(reference, info.simulation) == 0);
        free(info.asset_paths);
    }
    arena_reset();
}

// No timing assertions: the repeated default must occur once even if the last
// row changes a field. Nonuniform initializers must still get their own values.
PURR_TEST(repeated_prefab_rows_share_only_matching_fields)
{
    for (int pass = 0; pass < 3; pass++) {
        arena_reset();
        sb level = {0};
        sb_put(&level, "prefab Track {\n");
        for (int i = 0; i < 160; i++) {
            const char *fields = pass == 2 && i == 159 ? "id = 42, active = true"
                : pass == 1 && i == 159 ? "id = 42" : "id = 0";
            sb_printf(&level, " entity R%d { Data { %s }; }\n", i, fields);
        }
        sb_put(&level, "}\n");
        while (level.len < 65536) sb_put(&level, "// padding\n");
        const compile_input inputs[] = {
            {.path = "main.purr", .text =
                "component Data { int id; bool active; int weight = 12345; }\n"
                "scene Main; event(EarlySpawned) Setup(with Main) { Spawn(Track); }\n"},
            {.path = "Track.unity", .text = level.data}
        };
        const codegen_options options = {.name = "game", .out_dir = RECOMPILE_WORK, .layout = true};
        PURR_REQUIRE(compile_inputs(inputs, 2, &options, NULL));
        char *text = generated();
        PURR_REQUIRE(text);
        const char *first = strstr(text, ".id = 0, .weight = 12345");
        PURR_REQUIRE(first);
        PURR_CHECK((strstr(first + 1, ".id = 0, .weight = 12345") != NULL) == (pass == 2));
        PURR_CHECK((strstr(text, "values.Data.id = values[row].f0") != NULL) == (pass == 1));
        if (pass == 2) PURR_CHECK(strstr(text, ".id = 42, .active = true") != NULL);
        free(text);
    }
    arena_reset();
}

static unsigned progress_seen;
static int progress_last; // The whole compilation's count so far: it never goes back

static void progress(const char *stage, const char *detail, const int completed, const int total)
{
    PURR_CHECK(completed >= 0 && total >= completed);
    if (strcmp(stage, "Parsing Purr") == 0 && detail && strstr(detail, "progress.purr")) {
        progress_seen |= 1;
        PURR_CHECK(total == 1);
        if (completed == 1) progress_seen |= 32;
        return;
    }
    // After parsing, one count: each of the two assets imported, then each packed
    PURR_CHECK(total == 4 || (total == 0 && strcmp(stage, "Checking Purr") == 0 && progress_last == 0));
    if (total == 4) {
        PURR_CHECK(completed >= progress_last);
        progress_last = completed;
    }
    if (strcmp(stage, "Checking Purr") == 0) progress_seen |= 2;
    if (strcmp(stage, "Importing asset") == 0 && detail && strstr(detail, "progress.txt")) {
        progress_seen |= 4;
        PURR_CHECK(completed < 2);
    }
    if (strcmp(stage, "Generating C") == 0 && completed == 2) progress_seen |= 64; // Both imported, none packed
    if (strcmp(stage, "Packing asset") == 0 && detail && strcmp(detail, "rules") == 0) {
        progress_seen |= 8;
        PURR_CHECK(completed >= 2);
        if (completed == 2) progress_seen |= 128;
    }
    if (strcmp(stage, "Packing assets") == 0 && completed == 4) progress_seen |= 256;
    if (strcmp(stage, "Generating C") == 0) progress_seen |= 16;
}

PURR_TEST(compile_progress_identifies_sources_and_assets)
{
    FILE *file = fopen(RECOMPILE_WORK "/progress.txt", "wb");
    PURR_REQUIRE(file);
    fputs("rules", file);
    fclose(file);
    file = fopen(RECOMPILE_WORK "/progress-other.txt", "wb");
    PURR_REQUIRE(file);
    fputs("more rules", file);
    fclose(file);
    const compile_input input = {.path = RECOMPILE_WORK "/progress.purr",
        .text = "asset string rules = \"progress.txt\"; asset List<string> allRules = \"progress*.txt\"; scene Main;"};
    const codegen_options options = {.name = "game", .out_dir = RECOMPILE_WORK,
        .pack = RECOMPILE_WORK "/progress.pack"};
    progress_seen = 0;
    progress_last = 0;
    compile_set_progress(progress);
    const bool ok = compile_inputs(&input, 1, &options, NULL);
    compile_set_progress(NULL);
    PURR_CHECK(ok);
    PURR_CHECK(progress_seen == 511);
    arena_reset();
}

static int whole_done, whole_total;

static void whole_progress(const char *stage, const char *detail, const int completed, const int total)
{
    (void)stage, (void)detail;
    whole_done = completed, whole_total = total;
}

// The game compiled again after build code ran counts the same: the count goes on from where it was, never back
PURR_TEST(compile_progress_whole_keeps_its_place_when_counted_again)
{
    compile_set_progress(whole_progress);
    compile_progress_whole(6);
    compile_progress_reach(4);
    compile_progress_whole(6);
    compile_progress_reach(2);
    compile_progress("Checking Purr", NULL, 0, 0);
    PURR_CHECK(whole_done == 4 && whole_total == 6);
    compile_progress_whole(8); // Another count starts over
    compile_progress("Checking Purr", NULL, 0, 0);
    PURR_CHECK(whole_done == 0 && whole_total == 8);
    compile_progress_whole(0);
    compile_progress("Checking Purr", NULL, 1, 3);
    PURR_CHECK(whole_done == 1 && whole_total == 3);
    compile_set_progress(NULL);
}
