// Packages without the network: what purr.packages says, sources as people
// write them, git's lists of branches and tags, which commit a line follows,
// and a downloaded commit's files put where packages are kept.
// compiler/cli/tests/packages_test.cmake runs purr on games.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "fetch.h"
#include "packages.h"
#include "sys.h"
#include "purr_test.h"
#include "version.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

static bool parses(const char *text, const char *source, const char *ref)
{
    char *got_source = NULL;
    char *got_ref = NULL;
    const bool ok = packages_parse_source(text, &got_source, &got_ref);
    const bool same = ok && strcmp(got_source, source) == 0
                   && ((!ref && !got_ref) || (ref && got_ref && strcmp(got_ref, ref) == 0));
    if (!same) fprintf(stderr, "  '%s' -> '%s' @ '%s'\n", text, got_source ? got_source : "", got_ref ? got_ref : "");
    free(got_source);
    free(got_ref);
    return same;
}

static bool rejects(const char *text)
{
    char *source = NULL;
    char *ref = NULL;
    const bool ok = packages_parse_source(text, &source, &ref);
    free(source);
    free(ref);
    return !ok;
}

PURR_TEST(cli_packages_take_sources_as_people_write_them)
{
    PURR_CHECK(parses("github.com/owner/repo", "github.com/owner/repo", NULL));
    PURR_CHECK(parses("https://github.com/owner/repo", "github.com/owner/repo", NULL));
    PURR_CHECK(parses("https://github.com/owner/repo.git", "github.com/owner/repo", NULL));
    PURR_CHECK(parses("https://GitHub.com/Owner/Repo/", "github.com/Owner/Repo", NULL)); // Hosts ignore case
    PURR_CHECK(parses("git@github.com:owner/repo.git", "github.com/owner/repo", NULL));
    PURR_CHECK(parses("ssh://git@gitlab.com/group/sub/repo", "gitlab.com/group/sub/repo", NULL));
    PURR_CHECK(parses("github.com/owner/repo@dev", "github.com/owner/repo", "dev"));
    PURR_CHECK(parses("https://github.com/owner/repo.git@v1", "github.com/owner/repo", "v1"));
    PURR_CHECK(parses("github.com/owner/repo//packages/physics@v2.1", "github.com/owner/repo//packages/physics", "v2.1"));
    PURR_CHECK(parses("  ../shared  ", "../shared", NULL));
    PURR_CHECK(parses("..\\shared", "../shared", NULL));
    PURR_CHECK(parses("D:/games/shared", "D:/games/shared", NULL));
    PURR_CHECK(rejects("github.com/owner"));     // No repository
    PURR_CHECK(rejects("localhost/owner/repo")); // A host has a '.'
    PURR_CHECK(rejects("github.com/owner/repo@"));
    PURR_CHECK(rejects("github.com/owner/../repo"));
    PURR_CHECK(rejects("github.com/owner/repo//"));
    PURR_CHECK(rejects(""));
    // A name alone is a package that comes with purr. Its @ref is given, for the caller to refuse.
    PURR_CHECK(parses("box2d", "box2d", NULL));
    PURR_CHECK(parses("box2d@v1", "box2d", "v1"));
    PURR_CHECK(rejects("box2d@"));
    PURR_CHECK(rejects("Box2D"));
    PURR_CHECK(rejects("box-2d"));
    PURR_CHECK(rejects("2d"));
}

PURR_TEST(cli_packages_that_come_with_purr_are_names_alone)
{
    PURR_CHECK(packages_is_builtin("box2d"));
    PURR_CHECK(packages_is_builtin("a"));
    PURR_CHECK(!packages_is_builtin(""));
    PURR_CHECK(!packages_is_builtin("Box2D"));
    PURR_CHECK(!packages_is_builtin("2d"));
    PURR_CHECK(!packages_is_builtin("box_2d"));
    PURR_CHECK(!packages_is_builtin("box2d/joints"));
    PURR_CHECK(!packages_is_builtin("box2d.purr"));
    PURR_CHECK(!packages_is_builtin("./box2d")); // A folder
    PURR_CHECK(!packages_is_builtin("github.com"));
    PURR_CHECK(!packages_is_builtin("package")); // The words that start the file's other lines
    PURR_CHECK(!packages_is_builtin("purr"));
    PURR_CHECK(packages_is_builtin("purrs"));
}

static bool relative_is(const char *from, const char *path, const char *want)
{
    char *got = packages_relative(from, path);
    const bool same = strcmp(got, want) == 0;
    if (!same) fprintf(stderr, "  %s from %s: '%s'\n", path, from, got);
    free(got);
    return same;
}

PURR_TEST(cli_packages_write_folders_relative_to_the_game)
{
    PURR_CHECK(relative_is("D:/games/mine/", "D:/games/shared/", "../shared"));
    PURR_CHECK(relative_is("D:/games/mine/", "D:/games/mine/physics/", "./physics"));
    PURR_CHECK(relative_is("D:/games/mine/", "D:/games/mine/", "."));
    PURR_CHECK(relative_is("/home/a/game/", "/home/a/game/../lib/x/", "../lib/x"));
    PURR_CHECK(relative_is("/home/a/game/", "/opt/packages/x/", "../../../opt/packages/x"));
#ifdef _WIN32
    PURR_CHECK(relative_is("C:/games/", "D:/shared/", "D:/shared")); // Another drive
#endif
}

static char scratch_dir[1024];

static void remove_scratch(void)
{
    char dir[sizeof scratch_dir];
    snprintf(dir, sizeof dir, "%.*s", (int)strlen(scratch_dir) - 1, scratch_dir); // Without the slash it ends in
    sys_remove_tree(dir);
}

// This run's alone: two checkouts run these tests at once, and a folder both name is one's files under the other's
// test. Removed when the run ends, since a name with the process in it is never written over by the next run.
static const char *scratch(void)
{
    if (!scratch_dir[0]) {
        const char *base = sys_env("TEMP") ? sys_env("TEMP") : sys_env("TMPDIR") ? sys_env("TMPDIR") : "/tmp";
        snprintf(scratch_dir, sizeof scratch_dir, "%s/purr_packages_test_%u/", base, (unsigned)sys_pid());
        atexit(remove_scratch);
    }
    return scratch_dir;
}

static char *write_packages(const char *name, const char *text)
{
    char *dir = malloc(strlen(scratch()) + strlen(name) + 2);
    if (!dir) abort();
    snprintf(dir, strlen(scratch()) + strlen(name) + 2, "%s%s/", scratch(), name);
    PURR_CHECK(sys_mkdirs(dir));
    char *path = path_join(dir, PACKAGES_FILE);
    PURR_CHECK(sys_write_text(path, text));
    free(path);
    return dir;
}

typedef struct reports {
    int count;
    int last_line;
    char last[512];
} reports;

static void collect(void *user, const char *where, const int line, const char *message, const char *note)
{
    (void)where;
    (void)note;
    reports *r = user;
    r->count++;
    r->last_line = line;
    snprintf(r->last, sizeof r->last, "%s", message);
}

PURR_TEST(cli_packages_files_say_what_they_are)
{
    char *dir = write_packages("read", "# A package\r\n"
                                       "package PurrNet.Cheetah.Physics\r\n"
                                       "purr 0.3  # the oldest\r\n"
                                       "\r\n"
                                       "github.com/owner/math@v1 0123456789ABCDEF0123456789abcdef01234567\r\n"
                                       "gitlab.com/group/repo//sub/folder\r\n"
                                       "../shared  # A comment after a space\r\n");
    packages_file f;
    reports r = {0};
    PURR_CHECK(packages_read(dir, &f, collect, &r));
    PURR_CHECK(r.count == 0);
    PURR_CHECK(f.exists);
    PURR_CHECK(f.name && strcmp(f.name, "PurrNet.Cheetah.Physics") == 0);
    PURR_CHECK(f.purr[0] == 0 && f.purr[1] == 3 && f.purr[2] == 0 && f.purr_line == 3);
    PURR_REQUIRE(f.count == 3);
    PURR_CHECK(f.lines[0].line == 5 && !f.lines[0].local);
    PURR_CHECK(strcmp(f.lines[0].source, "github.com/owner/math") == 0 && strcmp(f.lines[0].ref, "v1") == 0);
    PURR_CHECK(strcmp(f.lines[0].commit, "0123456789abcdef0123456789abcdef01234567") == 0); // Written in lowercase
    PURR_CHECK(strcmp(f.lines[1].source, "gitlab.com/group/repo//sub/folder") == 0 && !f.lines[1].commit);
    PURR_CHECK(f.lines[2].local && strcmp(f.lines[2].source, "../shared") == 0);
    packages_free_file(&f);
    free(dir);

    dir = write_packages("mistakes", "package 3D\n"
                                     "purr three\n"
                                     "github.com/owner/repo 123\n"
                                     "../shared abc\n"
                                     "a b c\n"
                                     "../shared\n"
                                     "../shared/\n");
    r = (reports){0};
    PURR_CHECK(!packages_read(dir, &f, collect, &r));
    PURR_CHECK(r.count == 6);
    PURR_CHECK(r.last_line == 7 && strstr(r.last, "listed twice")); // ../shared and ../shared/ are one folder
    packages_free_file(&f);
    free(dir);

    // A folder with no purr.packages is a game with no packages.
    char none[1100];
    snprintf(none, sizeof none, "%snone_at_all/", scratch());
    PURR_CHECK(packages_read(none, &f, collect, &r));
    PURR_CHECK(!f.exists && f.count == 0 && !f.name);
    packages_free_file(&f);
}

// A folder whose path has a space (a Windows user's name, "PurrNet Org") is written in quotes, and a `#` inside them is
// the path's, not a comment's
PURR_TEST(cli_packages_a_folder_with_spaces_is_quoted)
{
    char *dir = write_packages("quoted", "\"../my packages/physics\"\n"
                                         "\"E:/a b/#c\"  # a comment after it\n");
    packages_file f;
    reports r = {0};
    PURR_CHECK(packages_read(dir, &f, collect, &r));
    PURR_CHECK(r.count == 0);
    PURR_REQUIRE(f.count == 2);
    PURR_CHECK(f.lines[0].local && strcmp(f.lines[0].source, "../my packages/physics") == 0 && !f.lines[0].commit);
    PURR_CHECK(f.lines[1].local && strcmp(f.lines[1].source, "E:/a b/#c") == 0);
    packages_free_file(&f);
    free(dir);
}

// `purr = 0.5.0-nightly.12` named the one purr that built a game, which another purr fetched. This purr builds a game
// with itself, so the line is an error however it is written, and `purr 0.3` beside it is still read.
PURR_TEST(cli_packages_refuse_a_pinned_purr)
{
    char *dir = write_packages("pin", "# The game\n"
                                      "purr = v0.5.0-nightly.12  # everyone's\n"
                                      "purr = nightly\n"
                                      "purr = 0.5.0 0.6.0\n" // A word too many is the same line
                                      "purr =\n"
                                      "purr 0.3\n"
                                      "../shared\n");
    packages_file f;
    reports r = {0};
    PURR_CHECK(!packages_read(dir, &f, collect, &r));
    PURR_CHECK(r.count == 4);
    PURR_CHECK(r.last_line == 5 && strstr(r.last, "`purr = <version>` isn't supported"));
    PURR_CHECK(f.purr_line == 6 && f.purr[0] == 0 && f.purr[1] == 3);
    PURR_CHECK(f.count == 1);
    packages_free_file(&f);
    free(dir);
}

// Everything reported, a line each: "<line>: <message> (<note>)".
typedef struct said {
    char text[4096];
    size_t len;
} said;

static void say(void *user, const char *where, const int line, const char *message, const char *note)
{
    (void)where;
    said *s = user;
    if (s->len >= sizeof s->text) return;
    s->len += (size_t)snprintf(s->text + s->len, sizeof s->text - s->len, "%d: %s (%s)\n", line, message, note ? note : "");
}

static void put(const char *root, const char *file, const char *text);

// An installation's src/packages: dice (needs rolls), rolls, lonely (needs a
// folder beside it), and two folders that aren't packages.
static char *installation(void)
{
    char *root = path_join(scratch(), "installed");
    sys_remove_tree(root);
    put(root, "src/packages/dice/" PACKAGES_FILE, "package Dice\nrolls\n");
    put(root, "src/packages/rolls/" PACKAGES_FILE, "package Rolls\n");
    put(root, "src/packages/lonely/" PACKAGES_FILE, "package Lonely\n../rolls\n");
    put(root, "src/packages/empty/dice.purr", "namespace Empty;\n");
    put(root, "src/packages/Loud/" PACKAGES_FILE, "package Loud\n");
    return root;
}

// The packages a game with `code` in its game.purr, and `lines` in its purr.packages, is built with: "Rolls Dice"
static const char *built_with(const char *lines, const char *code)
{
    static char text[512];
    char *game = write_packages("naming_game", lines);
    put(game, "game.purr", code);
    game_packages g;
    said s = {0};
    PURR_CHECK(packages_resolve(game, &g, NULL, say, &s));
    PURR_CHECK(s.len == 0);
    text[0] = '\0';
    for (int i = 0; i < g.count; i++) snprintf(text + strlen(text), sizeof text - strlen(text), "%s%s", i ? " " : "", g.items[i].name);
    packages_free(&g);
    free(game);
    return text;
}

// A game has the packages that come with purr its code names, with no line for them: whatever front end wrote the code
PURR_TEST(cli_packages_a_game_names_come_with_no_line)
{
    char *root = installation();
    char *builtin = path_join(root, "src/packages");
    packages_set_builtin_folder(builtin);
    PURR_CHECK(strcmp(built_with("", "scene Main { }\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "component Hand { Dice.Cup cup; }\n"), "Rolls Dice") == 0); // ...and what it needs
    PURR_CHECK(strcmp(built_with("", "using Rolls;\n"), "Rolls") == 0);
    PURR_CHECK(strcmp(built_with("rolls\n", "component Hand { Rolls.One one; }\n"), "Rolls") == 0); // Once
    // Not a longer name, a member, a comment, or text; but a value in text is code
    PURR_CHECK(strcmp(built_with("", "component MyDice { int Dicey; }\nint Of(Hand h) { return h.Dice.count + MyDice.Two; }\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "// Dice.Cup\n/* Dice.Cup\n Dice.Cup */ string a = \"Dice.Cup \\\" Dice.Cup\"; int c = '\"'; // Dice.x\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "string a = $\"Dice.Cup {{Dice.Cup}} {Of(\"Rolls.Two\")} Dice.Cup\";\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "string a = $\"the {Rolls.Sum(new Pair { a = 1 })} Dice.Cup\";\n"), "Rolls") == 0);
    // The game's own of that name
    PURR_CHECK(strcmp(built_with("", "namespace Dice;\nenum Side { One }\nint a = Dice.Side.One;\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "namespace Dice { enum Side { One } }\nDice.Cup cup;\n"), "Rolls Dice") == 0); // ...and one that adds to it
    PURR_CHECK(strcmp(built_with("", "enum Dice { One }\nint a = Dice.One;\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "data Dice { int sides; }\ndata Dice Six { sides = 6 }\nint a = Dice.Six.sides;\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "data Dice.Kind Six { sides = 6 }\n"), "Rolls Dice") == 0); // (a row of the package's type)
    PURR_CHECK(strcmp(built_with("", "enum Toy { Dice, Rolls }\nToy a = Toy.Dice;\nint b = Dice.Count();\n"), "Rolls Dice") == 0);
    // Lines the build leaves out, and lines for a game that has the package
    PURR_CHECK(strcmp(built_with("", "#if NEVER\nint a = Dice.One;\n#endif\nint b;\n"), "") == 0);
    PURR_CHECK(strcmp(built_with("", "#if DEBUG\nint a = Rolls.One;\n#else\nint a = Dice.One;\n#endif\n"), "Rolls") == 0);
    PURR_CHECK(strcmp(built_with("", "#define FAST\n#if FAST && !NEVER\nint a = Rolls.One;\n#endif\n"), "Rolls") == 0);
    PURR_CHECK(strcmp(built_with("", "#if PACKAGE_DICE\nint a = Dice.One;\n#elif !PACKAGE_DICE\nint a = Dice.Two;\n#endif\n"), "") == 0);
    // A package lists its own needs
    char *mine = path_join(root, "mine");
    put(root, "mine/" PACKAGES_FILE, "package Mine\n");
    put(root, "mine/mine.purr", "namespace Mine;\nint a = Rolls.One;\n");
    game_packages g;
    said s = {0};
    PURR_CHECK(packages_resolve(mine, &g, NULL, say, &s) && g.count == 0);
    packages_free(&g);
    // purrc's own --packages: files with no folder of their own
    char *file = path_join(mine, "mine.purr");
    const char *files[] = {file};
    PURR_CHECK(packages_resolve_files(files, 1, &g, say, &s));
    PURR_CHECK(g.count == 1 && strcmp(g.items[0].name, "Rolls") == 0 && s.len == 0);
    packages_free(&g);
    // A build that has the list of the game's files already: only those are read, and of them its code
    char *game = write_packages("naming_game", "");
    put(game, "a.purr", "int a = Rolls.One;\n");
    put(game, "b.purr", "int b = Dice.One;\n");
    put(game, "c.c", "int c = Dice.One;\n");
    char *a = path_join(game, "a.purr");
    char *c = path_join(game, "c.c");
    const char *own[] = {a, c};
    PURR_CHECK(packages_resolve_project(game, NULL, own, 2, &g, NULL, say, &s));
    PURR_CHECK(g.count == 1 && strcmp(g.items[0].name, "Rolls") == 0 && s.len == 0);
    packages_free(&g);
    // What an engine's editor authored is made with its kind's package, which only the file says (bake.h)
    put(root, "src/packages/animator/" PACKAGES_FILE, "package Animator\n");
    put(root, "src/packages/animator/animator.purr", "namespace Animator;\n");
    put(game, "b.purr", "int b;\n");
    put(game, "rigs.purrbake", "{ \"purrbake\": 1, \"animators\" : { \"controllers\": [] } }");
    PURR_CHECK(packages_resolve(game, &g, NULL, say, &s));
    PURR_CHECK(g.count == 2 && strcmp(g.items[0].name, "Animator") == 0 && strcmp(g.items[1].name, "Rolls") == 0 && s.len == 0);
    packages_free(&g);
    put(game, "rigs.purrbake", "{ \"purrbake\": 1, \"host\": \"animators\" }");
    PURR_CHECK(packages_resolve(game, &g, NULL, say, &s) && g.count == 1);
    packages_free(&g);
    free(a);
    free(c);
    free(game);
    packages_set_builtin_folder(NULL);
    free(file);
    free(mine);
    free(builtin);
    free(root);
}

PURR_TEST(cli_packages_that_come_with_purr_are_in_one_folder)
{
    char *root = installation();
    char *builtin = path_join(root, "src/packages");
    char **names = NULL;
    PURR_CHECK(packages_builtin_names(&names) == 0 && !names);
    PURR_CHECK(!packages_builtin_exists("dice"));

    packages_set_builtin_folder(builtin);
    PURR_REQUIRE(packages_builtin_names(&names) == 3);
    PURR_CHECK(strcmp(names[0], "dice") == 0 && strcmp(names[1], "lonely") == 0 && strcmp(names[2], "rolls") == 0);
    packages_free_names(names, 3);
    PURR_CHECK(packages_builtin_exists("dice"));
    PURR_CHECK(!packages_builtin_exists("empty"));
    PURR_CHECK(!packages_builtin_exists("nope"));

    char *game = write_packages("builtin_game", "dice\nrolls\n");
    game_packages g;
    said s = {0};
    PURR_CHECK(packages_resolve(game, &g, NULL, say, &s));
    PURR_CHECK(s.len == 0);
    PURR_REQUIRE(g.count == 2);
    PURR_CHECK(g.file.lines[0].builtin && !g.file.lines[0].local && !g.file.lines[0].commit);
    PURR_CHECK(strcmp(g.items[0].name, "Rolls") == 0 && strcmp(g.items[1].name, "Dice") == 0);
    char *want = path_join(builtin, "dice/");
    char *relative = packages_relative(want, g.items[1].folder);
    PURR_CHECK(strcmp(relative, ".") == 0); // The same folder, however each is written
    free(relative);
    free(want);
    packages_free(&g);
    free(game);

    // A staged frontend infers dice. The project already selected a local copy of
    // Dice relative to its own root, and also needs the built-in Rolls.
    game = write_packages("frontend", "./mine\n");
    put(game, "mine/" PACKAGES_FILE, "package Dice\n");
    char *staged = write_packages("staged", "dice\nrolls\n");
    s = (said){0};
    PURR_CHECK(packages_resolve_project(game, staged, NULL, 0, &g, NULL, say, &s));
    PURR_REQUIRE(g.count == 2);
    PURR_CHECK(strcmp(g.items[0].name, "Dice") == 0 && g.items[0].line->local);
    PURR_CHECK(strcmp(g.items[1].name, "Rolls") == 0 && g.items[1].line->builtin);
    PURR_CHECK(s.len == 0);
    packages_free(&g);
    free(staged);
    free(game);

    // What a package needs comes from its own line, which the game needn't list
    game = write_packages("builtin_needs", "dice\n");
    s = (said){0};
    PURR_CHECK(packages_resolve(game, &g, NULL, say, &s));
    PURR_CHECK(s.len == 0);
    PURR_REQUIRE(g.count == 2);
    PURR_CHECK(strcmp(g.items[0].name, "Rolls") == 0 && strcmp(g.items[1].name, "Dice") == 0);
    PURR_CHECK(g.items[0].line->builtin && strcmp(g.items[0].line->source, "rolls") == 0);
    PURR_CHECK(strcmp(g.items[0].listed_in, g.items[1].file.path) == 0); // Dice's line for it
    PURR_CHECK(strcmp(g.items[1].listed_in, g.file.path) == 0);
    packages_free(&g);
    free(game);

    game = write_packages("builtin_unknown", "dise\nshared\n");
    char *shared = path_join(game, "shared");
    PURR_CHECK(sys_mkdirs(shared));
    free(shared);
    s = (said){0};
    PURR_CHECK(!packages_resolve(game, &g, NULL, say, &s));
    PURR_CHECK(strstr(s.text, "1: no package called dise comes with this purr "
                              "(did you mean 'dice'? It comes with dice, lonely and rolls)"));
    PURR_CHECK(strstr(s.text, "2: no package called shared comes with this purr "
                              "(it comes with dice, lonely and rolls; a folder is written as a path, like ./shared)"));
    packages_free(&g);
    free(game);

    game = write_packages("builtin_folder", "lonely\nrolls\n");
    s = (said){0};
    PURR_CHECK(!packages_resolve(game, &g, NULL, say, &s));
    PURR_CHECK(strstr(s.text, "2: a package that comes with purr can't use a folder on this machine (../rolls)"));
    packages_free(&g);
    free(game);

    char *folder = write_packages("builtin_user", "package User\ndice\n");
    free(folder);
    game = write_packages("builtin_through", "../builtin_user\ndice\nrolls\n");
    s = (said){0};
    PURR_CHECK(packages_resolve(game, &g, NULL, say, &s));
    PURR_REQUIRE(g.count == 3);
    PURR_CHECK(strcmp(g.items[0].name, "Rolls") == 0 && strcmp(g.items[1].name, "Dice") == 0);
    PURR_CHECK(strcmp(g.items[2].name, "User") == 0);
    packages_free(&g);
    free(game);

    char *none = path_join(root, "src/none");
    packages_set_builtin_folder(none);
    char *note = packages_builtin_unknown("dice", NULL);
    PURR_CHECK(strcmp(note, "it comes with none") == 0);
    free(note);
    free(none);

    packages_set_builtin_folder(NULL);
    sys_remove_tree(root);
    free(builtin);
    free(root);
}

PURR_TEST(cli_a_line_for_a_package_that_comes_with_purr_is_its_name_alone)
{
    char *dir = write_packages("builtin_lines", "box2d  # The version this purr came with\n"
                                                "./box2d\n"
                                                "github.com/owner/box2d 0123456789abcdef0123456789abcdef01234567\n");
    packages_file f;
    said s = {0};
    PURR_CHECK(packages_read(dir, &f, say, &s));
    PURR_REQUIRE(f.count == 3);
    PURR_CHECK(f.lines[0].builtin && !f.lines[0].local && !f.lines[0].commit && !f.lines[0].ref);
    PURR_CHECK(strcmp(f.lines[0].source, "box2d") == 0);
    PURR_CHECK(f.lines[1].local && !f.lines[1].builtin); // A folder of the same name is still a folder
    PURR_CHECK(!f.lines[2].local && !f.lines[2].builtin);
    char *folder = packages_folder(&f.lines[0], f.folder);
    PURR_CHECK(!folder);
    packages_free_file(&f);
    free(dir);

    dir = write_packages("builtin_mistakes", "box2d 0123456789abcdef0123456789abcdef01234567\n"
                                             "box2d@v1\n"
                                             "box2d\n"
                                             "box2d\n"
                                             "package\n"
                                             "purr\n"
                                             "Box2D\n");
    s = (said){0};
    PURR_CHECK(!packages_read(dir, &f, say, &s));
    PURR_CHECK(f.count == 1);
    PURR_CHECK(strstr(s.text, "1: a package that comes with purr needs no commit (write just `box2d` to use the version "
                              "that came with this purr)"));
    PURR_CHECK(strstr(s.text, "2: a package that comes with purr has no branch or version to pick"));
    PURR_CHECK(strstr(s.text, "4: box2d is listed twice"));
    PURR_CHECK(strstr(s.text, "5: `package` needs a name"));
    PURR_CHECK(strstr(s.text, "6: `purr` needs a version"));
    PURR_CHECK(strstr(s.text, "7: 'Box2D' isn't a package"));
    packages_free_file(&f);
    free(dir);
}

// Git's list as a host sends it: the service, then each ref, the first with
// what the server can do after a NUL, and annotated tags with the commit
// they're on after them.
static const char REFS[] = "001e# service=git-upload-pack\n"
                           "0000"
                           "0064aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa HEAD\0multi_ack symref=HEAD:refs/heads/main agent=git/x\n"
                           "003daaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa refs/heads/main\n"
                           "003cbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb refs/heads/dev\n"
                           "003e1111111111111111111111111111111111111111 refs/tags/v1.0.0\n"
                           "00411010101010101010101010101010101010101010 refs/tags/v1.0.0^{}\n"
                           "003e2222222222222222222222222222222222222222 refs/tags/v1.2.0\n"
                           "003f3333333333333333333333333333333333333333 refs/tags/v1.10.1\n"
                           "00444444444444444444444444444444444444444444 refs/tags/v1.11.0-rc.1\n"
                           "003d5555555555555555555555555555555555555555 refs/tags/2.0.0\n"
                           "003b6666666666666666666666666666666666666666 refs/tags/dev\n"
                           "0000";

PURR_TEST(cli_packages_read_gits_list_of_branches_and_tags)
{
    git_refs refs;
    PURR_REQUIRE(git_refs_parse(REFS, sizeof REFS - 1, &refs));
    PURR_CHECK(refs.head && strcmp(refs.head, "refs/heads/main") == 0);
    PURR_CHECK(refs.count == 9); // HEAD, 2 branches and 6 tags; the peeled line is the tag before it

    const char *name = NULL;
    PURR_CHECK(strcmp(git_refs_resolve(&refs, NULL, &name), "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa") == 0);
    PURR_CHECK(strcmp(name, "refs/heads/main") == 0);
    // A branch wins over a tag of the same name
    PURR_CHECK(strcmp(git_refs_resolve(&refs, "dev", &name), "bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb") == 0);
    // A version picks the newest matching tag by number, skipping pre-releases
    PURR_CHECK(strcmp(git_refs_resolve(&refs, "v1", &name), "3333333333333333333333333333333333333333") == 0);
    PURR_CHECK(strcmp(name, "refs/tags/v1.10.1") == 0);
    PURR_CHECK(strcmp(git_refs_resolve(&refs, "v1.2", &name), "2222222222222222222222222222222222222222") == 0);
    PURR_CHECK(strcmp(git_refs_resolve(&refs, "2", &name), "5555555555555555555555555555555555555555") == 0); // Without the v
    // An annotated tag is the commit it's on.
    PURR_CHECK(strcmp(git_refs_resolve(&refs, "v1.0.0", &name), "1010101010101010101010101010101010101010") == 0);
    PURR_CHECK(git_refs_resolve(&refs, "v3", &name) == NULL && name == NULL);
    PURR_CHECK(git_refs_resolve(&refs, "nope", &name) == NULL);
    git_refs_free(&refs);

    static const char BARE[] = "0032cccccccccccccccccccccccccccccccccccccccc HEAD\n0000";
    PURR_REQUIRE(git_refs_parse(BARE, sizeof BARE - 1, &refs));
    PURR_CHECK(strcmp(git_refs_resolve(&refs, NULL, &name), "cccccccccccccccccccccccccccccccccccccccc") == 0);
    git_refs_free(&refs);
    PURR_CHECK(!git_refs_parse("<html>not found</html>", 22, &refs));
    PURR_CHECK(!git_refs_parse("00ffshort", 9, &refs));
}

static void put(const char *root, const char *file, const char *text)
{
    char *path = path_join(root, file);
    char *dir = path_dir(path);
    PURR_CHECK(sys_mkdirs(dir));
    PURR_CHECK(sys_write_text(path, text));
    free(dir);
    free(path);
}

static bool says(const char *root, const char *file, const char *text)
{
    char *path = path_join(root, file);
    char *got = sys_read_file(path, NULL);
    const bool same = got && strcmp(got, text) == 0;
    free(got);
    free(path);
    return same;
}

// `files` gets where a commit is unpacked, `dir` where it goes (ending in '/').
static const char *place_folders(const char *name, char files[1200], char dir[1200])
{
    static char work[1100];
    snprintf(work, sizeof work, "%s%s", scratch(), name);
    sys_remove_tree(work);
    snprintf(files, 1200, "%s/.downloads/1/files", work);
    snprintf(dir, 1200, "%s/github.com/test/physics/0123456789abcdef0123456789abcdef01234567/", work);
    return work;
}

static void unpack(const char *files)
{
    put(files, "README.md", "Physics\n");
    put(files, "packages/physics/purr.packages", "package Physics\n");
    put(files, "packages/physics/body.purr", "namespace Physics;\n");
    put(files, "packages/physics/joints/hinge.purr", "namespace Physics.Joints;\n");
}

static void check_placed(const char *dir)
{
    PURR_CHECK(packages_fetched(dir));
    PURR_CHECK(says(dir, "README.md", "Physics\n"));
    PURR_CHECK(says(dir, "packages/physics/purr.packages", "package Physics\n"));
    PURR_CHECK(says(dir, "packages/physics/body.purr", "namespace Physics;\n"));
    PURR_CHECK(says(dir, "packages/physics/joints/hinge.purr", "namespace Physics.Joints;\n"));
}

PURR_TEST(cli_a_package_is_fetched_once_its_last_file_is_in)
{
    char files[1200], dir[1200], failed[1024];
    const char *work = place_folders("place", files, dir);
    unpack(files);
    // A repository file with the marker's name doesn't count as the marker.
    put(files, PACKAGES_FETCHED, "the repository's");
    PURR_CHECK(!packages_fetched(dir));
    PURR_CHECK(fetch_place(files, dir, failed, sizeof failed));
    PURR_CHECK(failed[0] == '\0');
    check_placed(dir);
    PURR_CHECK(says(dir, PACKAGES_FETCHED, ""));
    sys_remove_tree(work);
}

PURR_TEST(cli_a_fetch_goes_on_from_one_that_stopped)
{
    char files[1200], dir[1200], failed[1024];
    const char *work = place_folders("stopped", files, dir);
    put(dir, "README.md", "Physics\n");
    put(dir, "packages/physics/body.purr", "namespace Physics;\n");
    PURR_CHECK(!packages_fetched(dir));
    unpack(files);
    PURR_CHECK(fetch_place(files, dir, failed, sizeof failed));
    check_placed(dir);
    unpack(files);
    PURR_CHECK(fetch_place(files, dir, failed, sizeof failed));
    check_placed(dir);
    sys_remove_tree(work);
}

#ifdef _WIN32

// Only Windows keeps a folder from moving while a program has a file in it
// open, however the program shares the file.
PURR_TEST(cli_a_fetch_gets_past_a_file_antivirus_has_open)
{
    char files[1200], dir[1200], failed[1024];
    const char *work = place_folders("scanned", files, dir);
    unpack(files);
    // A file as antivirus reads one that was just written: sharing everything.
    char *scanned = path_join(files, "packages/physics/body.purr");
    const DWORD everything = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    const HANDLE antivirus = CreateFileA(scanned, GENERIC_READ, everything, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    PURR_REQUIRE(antivirus != INVALID_HANDLE_VALUE);
    char *moved = path_join(work, "moved");
    PURR_CHECK(!sys_rename(files, moved));
    PURR_CHECK(fetch_place(files, dir, failed, sizeof failed));
    check_placed(dir);
    CloseHandle(antivirus);
    free(moved);
    free(scanned);
    sys_remove_tree(work);
}

PURR_TEST(cli_a_fetch_that_cant_move_a_file_says_which_and_isnt_fetched)
{
    char files[1200], dir[1200], failed[1024];
    const char *work = place_folders("held", files, dir);
    unpack(files);
    char *held = path_join(files, "packages/physics/body.purr");
    const HANDLE program = CreateFileA(held, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    PURR_REQUIRE(program != INVALID_HANDLE_VALUE);
    PURR_CHECK(!fetch_place(files, dir, failed, sizeof failed));
    PURR_CHECK(strstr(failed, "packages/physics/body.purr") != NULL);
    PURR_CHECK(!packages_fetched(dir));
    CloseHandle(program);

    unpack(files);
    PURR_CHECK(fetch_place(files, dir, failed, sizeof failed));
    check_placed(dir);
    free(held);
    sys_remove_tree(work);
}

#endif

PURR_TEST(cli_packages_compare_purr_versions_by_their_numbers)
{
    int v[3];
    PURR_CHECK(purr_version_parse("0.3", 3, v) && v[0] == 0 && v[1] == 3 && v[2] == 0);
    PURR_CHECK(purr_version_parse("1.20.4", 6, v) && v[1] == 20 && v[2] == 4);
    PURR_CHECK(!purr_version_parse("1", 1, v));
    PURR_CHECK(!purr_version_parse("1.2.3.4", 7, v));
    PURR_CHECK(!purr_version_parse("1.x", 3, v));
    PURR_CHECK(!purr_version_parse("1.", 2, v));
    PURR_CHECK(purr_version_at_least(0, 0, 0)); // Any purr is: the first release is counted up from 0.0.0
    PURR_CHECK(!purr_version_at_least(999, 0, 0));
}

// Two folders' paths alike but for slashes (TEMP has Windows' own) and, on Windows, case
// Compared resolved: macOS's temporary folder is reached through a link
// (/var is /private/var), and what's found is the resolved path.
static bool same_folder(const char *a, const char *b)
{
    char *const ra = path_absolute(a);
    char *const rb = path_absolute(b);
    size_t na = strlen(ra), nb = strlen(rb);
    while (na > 1 && (ra[na - 1] == '/' || ra[na - 1] == (char)92)) na--;
    while (nb > 1 && (rb[nb - 1] == '/' || rb[nb - 1] == (char)92)) nb--;
    bool same = na == nb;
    for (size_t i = 0; same && i < na; i++) {
        char x = ra[i] == (char)92 ? '/' : ra[i];
        char y = rb[i] == (char)92 ? '/' : rb[i];
#ifdef _WIN32
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
#endif
        same = x == y;
    }
    free(ra);
    free(rb);
    return same;
}

PURR_TEST(cli_a_unity_projects_assets_is_a_game_whose_packages_are_found)
{
    char *project = path_join(scratch(), "unity_project");
    sys_remove_tree(project);
    put(project, "ProjectSettings/ProjectVersion.txt", "m_EditorVersion: 6000.6.0f1\n");
    put(project, "Assets/Game/game.purr", "scene Main { }\n");
    put(project, "Assets/Physics/" PACKAGES_FILE, "package Physics\n");
    put(project, "Assets/Physics/Inner/" PACKAGES_FILE, "package Inner\n"); // A package's own folders are its business
    put(project, "Assets/Kit/Tools/" PACKAGES_FILE, "package Tools\n");
    put(project, "Assets/Samples~/Extra/" PACKAGES_FILE, "package Extra\n"); // Folders Unity leaves out
    put(project, "Assets/.hidden/" PACKAGES_FILE, "package Hidden\n");
    char *assets = path_join(project, "Assets/");
    char *game = path_join(project, "Assets/Game/");
    char *physics = path_join(project, "Assets/Physics/");
    PURR_CHECK(packages_unity_assets(assets));
    PURR_CHECK(!packages_unity_assets(game));
    PURR_CHECK(!packages_unity_assets(project));

    // A command run in a folder of it works on Assets, unless that's a package's own folder
    char *found = packages_unity_game(game);
    PURR_CHECK(found && same_folder(found, assets));
    free(found);
    found = packages_unity_game(assets);
    PURR_CHECK(found && same_folder(found, assets));
    free(found);
    PURR_CHECK(!packages_unity_game(physics));
    PURR_CHECK(!packages_unity_game(project));

    PURR_CHECK(packages_unity_left_out("Samples~/a.purr"));
    PURR_CHECK(packages_unity_left_out(".purr/web/a.purr"));
    PURR_CHECK(packages_unity_left_out("Game/Docs~/a.purr"));
    PURR_CHECK(!packages_unity_left_out("Game/a~.purr")); // A file's own name isn't a folder
    PURR_CHECK(!packages_unity_left_out("Game/a.purr"));

    game_packages g;
    said s = {0};
    PURR_CHECK(packages_resolve(assets, &g, NULL, say, &s));
    PURR_CHECK(s.len == 0);
    PURR_REQUIRE(g.count == 2);
    PURR_CHECK(strcmp(g.items[0].name, "Physics") == 0 && same_folder(g.items[0].folder, physics));
    PURR_CHECK(strcmp(g.items[1].name, "Tools") == 0);
    PURR_CHECK(!g.file.exists && !g.file.name);
    packages_free(&g);

    put(project, "Assets/" PACKAGES_FILE, "./Physics/\n");
    PURR_CHECK(packages_resolve(assets, &g, NULL, say, &s));
    PURR_CHECK(g.count == 2 && g.file.count == 2);
    packages_free(&g);

    put(project, "Assets/Game/" PACKAGES_FILE, "# Made in the wrong folder\n");
    PURR_CHECK(!packages_resolve(assets, &g, NULL, say, &s));
    PURR_CHECK(strstr(s.text, "the whole Assets folder is the game") && strstr(s.text, "move it to the Assets folder"));
    packages_free(&g);

    free(physics);
    free(game);
    free(assets);
    sys_remove_tree(project);
    free(project);
}
