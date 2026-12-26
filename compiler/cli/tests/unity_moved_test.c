// Objects with physics on them that the game's code moves by their Transforms, baked (unity_moved.inc): a prefab as
// Unity saves it (tests/unity_moved, and unity_moved2d for 2D) with the facts of the C# test of the name
// (compiler/csharp/tests/identity-moved). What the bake writes is what the suites run with that test's lowered C#
// (compiler/tests/e2e/identity_moved_run_yard.tprefab). A game whose code moves none bakes byte for byte as it
// would with none of the package's "movedSource" at all.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "packages.h"
#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

static bool has(const char *text, const char *part)
{
    if (text && strstr(text, part)) return true;
    printf("    no '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

static bool lacks(const char *text, const char *part)
{
    if (text && !strstr(text, part)) return true;
    printf("    '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

// How many times `text` has `part`
static int times(const char *text, const char *part)
{
    int n = 0;
    for (const char *at = text; at && (at = strstr(at, part)); at += strlen(part)) n++;
    return n;
}

static bool put(const char *root, const char *file, const char *text)
{
    char *path = path_join(root, file);
    char *dir = path_dir(path);
    const bool wrote = sys_mkdirs(dir) && sys_write_text(path, text);
    free(dir);
    free(path);
    return wrote;
}

// A file's text without Windows' line ends, which a checkout may have given it (malloc'd)
static char *lines_of(const char *path)
{
    char *text = sys_read_file(path, NULL);
    size_t n = 0;
    for (const char *c = text; c && *c; c++) {
        if (*c != '\r') text[n++] = *c;
    }
    if (text) text[n] = '\0';
    return text;
}

// `text` with every `from` as `to` (malloc'd)
static char *with(const char *text, const char *from, const char *to)
{
    char *out = malloc(strlen(text) + (size_t)times(text, from) * strlen(to) + 1), *at = out;
    if (!out) abort();
    while (*text) {
        if (strncmp(text, from, strlen(from)) == 0) {
            at += sprintf(at, "%s", to);
            text += strlen(from);
        } else {
            *at++ = *text++;
        }
    }
    *at = '\0';
    return out;
}

// The facts of the C# test `test`, its files where a project has them
static char *facts_of(const char *test)
{
    char path[512];
    snprintf(path, sizeof path, PURR_CSHARP_TESTS "/%s/%s.identities.expected", test, test);
    char *facts = lines_of(path);
    if (!facts) return NULL;
    char *out = with(facts, "\"file\": \"", "\"file\": \"Assets/Scripts/");
    free(facts);
    return out;
}

static const char *const fixture_files[] = {"Yard.prefab", "Yard.prefab.meta", "Scripts/Door.cs.meta", "Scripts/Level.cs.meta", "Scripts/Poker.cs.meta"};

// The bake of the fixture `from` with the facts `facts`, in the scratch folder `name`
static bool baked(const char *name, const char *from, const char *facts, const unity_package *package, unity_sources *s)
{
    char *root = path_join(PURR_UNITY_MOVED_SCRATCH, name);
    sys_remove_tree(root);
    bool good = facts && put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    for (size_t i = 0; good && i < sizeof fixture_files / sizeof *fixture_files; i++) {
        char at[512], file[128];
        snprintf(at, sizeof at, "%s/Assets/%s", from, fixture_files[i]);
        snprintf(file, sizeof file, "Assets/%s", fixture_files[i]);
        char *text = lines_of(at);
        good = text && put(root, file, text);
        free(text);
    }
    char *assets = path_join(root, "Assets");
    good = good && unity_assets_read(assets, package, 1, s);
    free(assets);
    free(root);
    return good;
}

// The bake's prefab as a test's file has it: without its namespace and its lines that say which of Unity's objects each
// is, which a build with no Unity has nothing for, and with an object that makes it (malloc'd)
static char *yard_file(const char *yard)
{
    static const char head[] = "// What the build writes of the Yard: compiler/cli/tests/unity_moved_test.c holds this file to it, and writes it\n"
                               "// with PURR_UNITY_EXPECTED_UPDATE set.\n";
    static const char tail[] = "\nprefab Start\n{\n    Level { yard = Yard };\n}\n";
    char *out = malloc(strlen(yard) + sizeof head + sizeof tail);
    if (!out) abort();
    size_t n = (size_t)sprintf(out, "%s", head);
    for (const char *line = yard; *line;) {
        const char *end = strchr(line, '\n');
        const size_t length = end ? (size_t)(end + 1 - line) : strlen(line);
        const char *said = line + strspn(line, " ");
        if (strncmp(said, "UnityEngine.Source ", 19) != 0 && strncmp(said, "namespace ", 10) != 0) {
            memcpy(out + n, line, length);
            n += length;
        }
        line += length;
    }
    memcpy(out + n, tail, sizeof tail);
    return out;
}

// Whether the file the suites run is what the bake writes of the prefab. With PURR_UNITY_EXPECTED_UPDATE in the
// environment the file is written from it instead, for its difference to be read through before it's kept.
static bool kept_as_baked(const char *file, const char *yard)
{
    char path[512];
    snprintf(path, sizeof path, PURR_E2E_TESTS "/%s", file);
    if (!yard) return false;
    char *text = yard_file(yard);
    bool same;
    if (getenv("PURR_UNITY_EXPECTED_UPDATE")) {
        same = sys_write_text(path, text);
    } else {
        char *kept = lines_of(path);
        same = kept && strcmp(kept, text) == 0;
        if (!same) printf("    %s is:\n%s\n    not the bake's:\n%s\n", path, kept ? kept : "(missing)", text);
        free(kept);
    }
    free(text);
    return same;
}

PURR_TEST(unity_moved_parts)
{
    static const unity_package box3d = {PURR_BOX3D_PACKAGE, "Box3D"};
    char *facts = facts_of("identity-moved");
    unity_sources s;
    PURR_REQUIRE(baked("box3d", PURR_UNITY_MOVED_FIXTURE, facts, &box3d, &s));
    const char *yard = text_of(&s, "Assets/Yard.prefab"), *glue = text_of(&s, "Library/Purr/Unity.Box3D.purr");
    PURR_CHECK(kept_as_baked("identity_moved_run_yard.tprefab", yard));
    PURR_CHECK(has(glue, "BodyAtTransform") && has(glue, "PartBoxAtTransform"));
    unity_sources_free(&s);
    free(facts);
}

// ...and in 2D, where a part's box is a polygon, whose corners a Box2D.Box has no turn for
PURR_TEST(unity_moved_parts_2d)
{
    static const unity_package box2d = {PURR_BOX2D_PACKAGE, "Box2D"};
    char *facts = facts_of("identity-moved2d");
    unity_sources s;
    PURR_REQUIRE(baked("box2d", PURR_UNITY_MOVED_FIXTURE "2d", facts, &box2d, &s));
    const char *yard = text_of(&s, "Assets/Yard.prefab"), *glue = text_of(&s, "Library/Purr/Unity.Box2D.purr");
    PURR_CHECK(kept_as_baked("identity_moved2d_run_yard.tprefab", yard));
    PURR_CHECK(has(glue, "BodyAtTransform") && has(glue, "PartPolygonAtTransform"));
    unity_sources_free(&s);
    free(facts);
}

// A class that moves its own object takes the colliders at and under it alone; with no class that moves any, nothing is
// written of it, and the glue is the package's as it was
PURR_TEST(unity_moved_only_where_code_moves)
{
    static const unity_package box3d = {PURR_BOX3D_PACKAGE, "Box3D"};
    char *facts = facts_of("identity-moved");
    PURR_REQUIRE(facts);
    char *own = with(facts, ",\n  \"movesOthers\": true", "");
    unity_sources s;
    // The Poker moves its own object, which the stick is under, but that object is the body's; the Door is under one
    PURR_REQUIRE(baked("own", PURR_UNITY_MOVED_FIXTURE, own, &box3d, &s));
    const char *yard = text_of(&s, "Assets/Yard.prefab");
    PURR_CHECK(times(yard, "Box3D.BoxAt") == 1 && times(yard, "Box3D.SphereAt") == 1 && times(yard, "Box3D.CapsuleAt") == 1);
    unity_sources_free(&s);
    char *less = with(own, ",\n  \"movesTransforms\": true", ""), *none = with(less, "      \"movesTransform\": true,\n", "");
    PURR_REQUIRE(baked("none", PURR_UNITY_MOVED_FIXTURE, none, &box3d, &s));
    yard = text_of(&s, "Assets/Yard.prefab");
    PURR_CHECK(lacks(yard, "LeftAt") && times(yard, "Box3D.BoxAt") == 0 && times(yard, "Box3D.SphereAt") == 0);
    PURR_CHECK(lacks(text_of(&s, "Library/Purr/Unity.Box3D.purr"), "BodyAtTransform"));
    PURR_CHECK(lacks(text_of(&s, "Library/Purr/Unity.Box3D.purr"), "PartBoxAtTransform"));
    unity_sources_free(&s);
    free(facts);
    free(own);
    free(less);
    free(none);
}
