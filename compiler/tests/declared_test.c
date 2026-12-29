// What a game's components are made of by its files' words (declared.h): which components there are, and which edits
// make them others.
#include <stdio.h>
#include <string.h>

#include "declared.h"
#include "purr_test.h"

typedef struct found {
    char names[256];
    char of[17];
} found;

// `purr` as the game's one file, `csharp` as its lowered C# (NULL for none)
static found read_as(const char *purr, const char *csharp, const codegen_options *opts)
{
    const compile_input inputs[] = {{.path = "Assets/Game.purr", .text = purr}, {.path = "Library/Purr/csharp/Game.purr", .text = csharp}};
    declared_components d;
    declared_read(inputs, csharp ? 2 : 1, 1, opts, false, &d);
    found f = {0};
    for (int i = 0; i < d.count; i++) {
        const size_t n = strlen(f.names);
        snprintf(f.names + n, sizeof f.names - n, "%s%s", i ? " " : "", d.names[i]);
    }
    snprintf(f.of, sizeof f.of, "%s", d.of);
    arena_reset();
    return f;
}

static found read_game(const char *purr, const char *csharp)
{
    return read_as(purr, csharp, &(codegen_options){0});
}

static bool same(const char *a, const char *b)
{
    const found x = read_game(a, NULL), y = read_game(b, NULL);
    PURR_CHECK(strlen(x.of) == 16 && strlen(y.of) == 16);
    return strcmp(x.of, y.of) == 0;
}

PURR_TEST(declared_names_each_component_with_its_namespaces)
{
    const found f = read_game("namespace Game;\n"
                              "component Health { int hp; }\n"
                              "[Sparse] component Burning { }\n"
                              "namespace Deep.Down { local singleton Fx { int n; } component Hold { float mass; } namespace More { component Last { } } }\n"
                              "// component Commented { }\n"
                              "string text = \"component Said { }\";\n"
                              "system Tick(mut Health health) { component = 3; }\n"
                              "prefab Crate { Health { hp = 3 }; }\n"
                              "component After { }\n", NULL);
    PURR_CHECK(strcmp(f.names, "Game.Health Game.Burning Game.Deep.Down.Hold Game.Deep.Down.More.Last Game.After") == 0);
}

PURR_TEST(declared_is_the_same_whatever_the_games_code_does)
{
    static const char game[] = "component Cargo { float mass = 1; int[SIZE] slots; Kind kind; }\nconst int SIZE = 4;\nenum Kind { Wood, Iron }\n";
    PURR_CHECK(same(game, "// A comment\ncomponent Cargo\n{\n    float mass = 7; // Another default\n    int[SIZE] slots;\n    Kind kind;\n}\n"
                          "const int SIZE = 4;\nenum Kind { Wood, Iron }\n"));
    // Another order of the same, as two files that changed places
    PURR_CHECK(same(game, "enum Kind { Wood, Iron }\nconst int SIZE = 4;\ncomponent Cargo { float mass; int[SIZE] slots; Kind kind; }\n"));
    // Code, in a component and out of it, and types its fields aren't made of
    PURR_CHECK(same(game, "component Cargo { float mass = 1; int[SIZE] slots; Kind kind; bool Heavy() { return mass > 3; } float Twice() => mass * 2; }\n"
                          "const int SIZE = 4;\nenum Kind { Wood, Iron }\n"
                          "struct Unused { int n; }\nconst int OTHER = 9;\nevent Dropped { int n; }\n"
                          "system Rust(mut Cargo cargo) { cargo.mass += 1; }\nfloat Weigh(Cargo cargo) { return cargo.mass; }\n"
                          "prefab Crate { Cargo { mass = 9 }; }\nscene Main { }\nsettings { tickRate = 30; }\n"));
}

PURR_TEST(declared_changes_with_what_a_components_fields_are)
{
    static const char game[] = "component Cargo { float mass; int[SIZE] slots; Hold hold; }\n"
                               "const int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n";
    static const char *const others[] = {
        // Another field, name, type, attribute and order
        "component Cargo { float mass; int[SIZE] slots; Hold hold; bool wet; }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        "component Cargo { float weight; int[SIZE] slots; Hold hold; }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        "component Cargo { int mass; int[SIZE] slots; Hold hold; }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        "component Cargo { [Hidden] float mass; int[SIZE] slots; Hold hold; }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        // The constant a length is, a struct's field, an enum's member and an alias's type, each a name further in
        "component Cargo { float mass; int[SIZE] slots; Hold hold; }\nconst int SIZE = 5;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        "component Cargo { float mass; int[SIZE] slots; Hold hold; }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; int n; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        "component Cargo { float mass; int[SIZE] slots; Hold hold; }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron, Gold }\nusing Vec = float3;\n",
        "component Cargo { float mass; int[SIZE] slots; Hold hold; }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float2;\n",
        // Another component, the same one in a namespace, and none
        "component Cargo { float mass; int[SIZE] slots; Hold hold; }\ncomponent More { }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        "namespace Game { component Cargo { float mass; int[SIZE] slots; Hold hold; } }\nconst int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
        "const int SIZE = 4;\nstruct Hold { Kind kind; Vec at; }\nenum Kind { Wood, Iron }\nusing Vec = float3;\n",
    };
    PURR_CHECK(same(game, game));
    for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) {
        if (same(game, others[i])) printf("    the same as:\n%s\n", others[i]);
        PURR_CHECK(!same(game, others[i]));
    }
}

// The game's C# counts where a .purr component's field is of a type of its, and is nothing to a game with no such
// component: its own classes' fields are told by its facts, and change with every edit of them.
PURR_TEST(declared_counts_the_csharp_types_a_component_is_made_of)
{
    static const char purr[] = "component Cargo { Load load; }\n", none[] = "scene Main { }\n";
    static const char csharp[] = "struct Load { float mass; }\ncomponent Unit { int hp; }\n";
    const found was = read_game(purr, csharp);
    PURR_CHECK(strcmp(was.names, "Cargo") == 0);
    PURR_CHECK(strcmp(was.of, read_game(purr, "struct Load { float mass; }\ncomponent Unit { int hp; float speed; }\n").of) == 0);
    PURR_CHECK(strcmp(was.of, read_game(purr, "struct Load { float mass; int n; }\ncomponent Unit { int hp; }\n").of) != 0);
    PURR_CHECK(strcmp(read_game(none, csharp).of, read_game(none, "component Other { int n; }\n").of) == 0);
}

PURR_TEST(declared_reads_what_the_build_does)
{
    static const char game[] = "#if DEBUG\ncomponent Probe { int n; }\n#endif\ndev component Gun { int n; }\ncomponent Cargo { int n; }\n";
    static const char *const debug[] = {"DEBUG"};
    const found editor = read_as(game, NULL, &(codegen_options){.defines = debug, .define_count = 1, .dev = true});
    const found player = read_as(game, NULL, &(codegen_options){0});
    PURR_CHECK(strcmp(editor.names, "Probe Gun Cargo") == 0);
    PURR_CHECK(strcmp(player.names, "Cargo") == 0);
    PURR_CHECK(strcmp(editor.of, player.of) != 0);
}

// A package that comes with purr is its name to what the components are made of, and its components are named only where
// they're asked for; another's are the game's
PURR_TEST(declared_tells_purrs_packages_from_others)
{
    compile_input inputs[] = {
        {.path = "box3d.purr", .package = "Box3D", .builtin_package = true, .text = "namespace Box3D;\ncomponent Body { int n; }\n"},
        {.path = "kit.purr", .package = "Kit", .text = "namespace Kit;\ncomponent Tool { int n; }\n"},
        {.path = "Game.purr", .text = "#if PACKAGE_BOX3D\ncomponent Cargo { int n; }\n#endif\n"},
    };
    const codegen_options opts = {0};
    declared_components some, every, without;
    declared_read(inputs, 3, 3, &opts, false, &some);
    PURR_REQUIRE(some.count == 2);
    PURR_CHECK(strcmp(some.names[0], "Kit.Tool") == 0 && strcmp(some.names[1], "Cargo") == 0);
    declared_read(inputs, 3, 3, &opts, true, &every);
    PURR_REQUIRE(every.count == 3);
    PURR_CHECK(strcmp(every.names[0], "Box3D.Body") == 0 && strcmp(every.of, some.of) == 0);
    inputs[0].text = "namespace Box3D;\ncomponent Body { int n; int more; }\n"; // purr's version says what is in it
    declared_read(inputs, 3, 3, &opts, false, &every);
    PURR_CHECK(strcmp(every.of, some.of) == 0);
    declared_read(inputs + 1, 2, 2, &opts, false, &without);
    PURR_CHECK(without.count == 1 && strcmp(without.of, some.of) != 0);
    arena_reset();
}

// Half-typed and broken files end, say nothing and leave the compile to say what is wrong
PURR_TEST(declared_reads_broken_files_quietly)
{
    static const char *const broken[] = {"component", "component {", "component Cargo { int", "component Cargo { int[ slots; }", "}}} component Cargo { }",
                                         "namespace", "namespace A {", "namespace A { component B {", "#if X\ncomponent Cargo { }\n", "\"", "[", "[A", "using",
                                         "using A", "struct", "enum E {", "const int", "(", ")", "component Cargo { } }", "data", "data X", "$\"{", ""};
    for (size_t i = 0; i < sizeof broken / sizeof broken[0]; i++) {
        const found f = read_game(broken[i], broken[i]);
        PURR_CHECK(strlen(f.of) == 16);
        PURR_CHECK(diag_error_count() == 0);
    }
}
