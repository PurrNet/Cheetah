// Objects with physics on them that the game's code moves by their Transforms, baked (unity_moved.inc): a prefab as
// Unity saves it (tests/unity_moved, and unity_moved2d for 2D) with the facts of the C# test of the name
// (compiler/csharp/tests/identity-moved). What the bake writes is what the suites run with that test's lowered C#
// (compiler/tests/e2e/identity_moved_run_yard.tprefab). A game whose code moves none bakes byte for byte as it
// would with none of the package's "movedSource" at all. And which objects of a scene are baked so, by the facts of
// identity-moved-who and identity-moved-any, which say whose Transforms code moves and whose it sizes.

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
            memcpy(at, to, strlen(to));
            at += strlen(to);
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

// A fixture has these, those of its classes among them
static const char *const fixture_files[] = {"Yard.prefab", "Yard.prefab.meta", "Scripts/Door.cs.meta", "Scripts/Level.cs.meta", "Scripts/Poker.cs.meta",
                                            "Scripts/Ball.cs.meta", "Scripts/Crouch.cs.meta", "Scripts/Meddler.cs.meta", "Scripts/Pill.cs.meta"};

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
        good = text ? put(root, file, text) : i > 1;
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
    size_t n = sizeof head - 1;
    memcpy(out, head, n);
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

// What bakes write of colliders whose own size code sets (tests/unity_sizes, unity_sizes2d), with the facts of the C# tests
// identity-sizes-run and identity-sizes-run2d: what the code reads and sets beside each shape, and the shape as it is before
// any scale, a sphere as short a capsule as it is
PURR_TEST(unity_sizes_kept)
{
    static const unity_package box3d = {PURR_BOX3D_PACKAGE, "Box3D"}, box2d = {PURR_BOX2D_PACKAGE, "Box2D"};
    char *facts = facts_of("identity-sizes-run"), *facts_2d = facts_of("identity-sizes-run2d");
    unity_sources s;
    PURR_REQUIRE(baked("sizes", PURR_UNITY_SIZES_FIXTURE, facts, &box3d, &s));
    PURR_CHECK(kept_as_baked("identity_sizes_run_yard.tprefab", text_of(&s, "Assets/Yard.prefab")));
    const char *glue = text_of(&s, "Library/Purr/Unity.Box3D.purr");
    PURR_CHECK(has(glue, "PartBoxAtTransform") && has(glue, "system OwnBox(") && lacks(glue, "BodyAtTransform"));
    unity_sources_free(&s);
    PURR_REQUIRE(baked("sizes2d", PURR_UNITY_SIZES_FIXTURE "2d", facts_2d, &box2d, &s));
    PURR_CHECK(kept_as_baked("identity_sizes2d_run_yard.tprefab", text_of(&s, "Assets/Yard.prefab")));
    glue = text_of(&s, "Library/Purr/Unity.Box2D.purr");
    PURR_CHECK(has(glue, "PartPolygonAtTransform") && has(glue, "system OwnBox(") && has(glue, "system OffsetPolygon("));
    unity_sources_free(&s);
    // A class that sizes its own object's takes those alone (the Meddler's are another's)...
    char *own = with(facts, ",\n  \"sizesEveryCollider\": true", ""), *own_2d = with(facts_2d, ",\n  \"sizesEveryCollider2D\": true", "");
    PURR_REQUIRE(baked("sizes-own", PURR_UNITY_SIZES_FIXTURE, own, &box3d, &s));
    const char *yard = text_of(&s, "Assets/Yard.prefab");
    PURR_CHECK(times(yard, "Box3D.BoxAt") == 1 && times(yard, "UnityBoxColliderShape") == 1 && times(yard, "UnityCapsuleColliderShape") == 1);
    unity_sources_free(&s);
    PURR_REQUIRE(baked("sizes-own2d", PURR_UNITY_SIZES_FIXTURE "2d", own_2d, &box2d, &s));
    yard = text_of(&s, "Assets/Yard.prefab");
    PURR_CHECK(times(yard, "Box2D.PolygonAt") == 1 && times(yard, "UnityBoxCollider2DShape") == 1 && times(yard, "UnityCapsuleCollider2DShape") == 1);
    unity_sources_free(&s);
    // ...and with no code that sizes one, nothing is written of it
    char *none = with(own, "\"UnityColliderSized\"", "");
    PURR_REQUIRE(baked("sizes-none", PURR_UNITY_SIZES_FIXTURE, none, &box3d, &s));
    PURR_CHECK(lacks(text_of(&s, "Assets/Yard.prefab"), "ColliderShape") && lacks(text_of(&s, "Assets/Yard.prefab"), "BoxAt"));
    PURR_CHECK(lacks(text_of(&s, "Library/Purr/Unity.Box3D.purr"), "OwnBox"));
    unity_sources_free(&s);
    free(facts);
    free(facts_2d);
    free(own);
    free(own_2d);
    free(none);
}

// A class that moves its own object takes the colliders at and under it alone; with no class that moves any, nothing is
// written of it, and the glue is the package's as it was
PURR_TEST(unity_moved_only_where_code_moves)
{
    static const unity_package box3d = {PURR_BOX3D_PACKAGE, "Box3D"};
    char *facts = facts_of("identity-moved");
    PURR_REQUIRE(facts);
    char *own = with(facts, ",\n  \"movesHeld\": true", "");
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

#define SCENE_BYTES 16384

// An object of a scene, its Transform's fileID its own and one more, with `components`, each a document whose class number
// and text are given and whose fileIDs go on from there, under the object `parent` (0 for none), with one under it (`kid`)
static void object(char *scene, const int id, const char *name, const int parent, const int kid, const char *turn, const char *scale,
                   const char *const *components)
{
    char *at = scene + strlen(scene), *const end = scene + SCENE_BYTES;
    at += snprintf(at, (size_t)(end - at), "--- !u!1 &%d\nGameObject:\n  m_Component:\n  - component: {fileID: %d}\n", id, id + 1);
    for (int i = 0; components[2 * i]; i++) at += snprintf(at, (size_t)(end - at), "  - component: {fileID: %d}\n", id + 2 + i);
    at += snprintf(at, (size_t)(end - at), "  m_Layer: 0\n  m_Name: %s\n  m_TagString: Untagged\n  m_IsActive: 1\n--- !u!4 &%d\nTransform:\n"
                      "  m_GameObject: {fileID: %d}\n  m_LocalRotation: %s\n  m_LocalPosition: {x: 1, y: 0, z: 0}\n  m_LocalScale: %s\n  m_Children:",
                  name, id + 1, id, turn, scale);
    if (kid) at += snprintf(at, (size_t)(end - at), "\n  - {fileID: %d}\n", kid + 1);
    else at += snprintf(at, (size_t)(end - at), " []\n");
    at += snprintf(at, (size_t)(end - at), "  m_Father: {fileID: %d}\n", parent ? parent + 1 : 0);
    for (int i = 0; components[2 * i]; i++) {
        const char *type = components[2 * i + 1], *line = strchr(type, '\n') + 1;
        at += snprintf(at, (size_t)(end - at), "--- !u!%s &%d\n%.*s  m_GameObject: {fileID: %d}\n%s", components[2 * i], id + 2 + i, (int)(line - type), type, id, line);
    }
}

// What a scene's text has of its object `name`, up to the next object's (malloc'd); NULL where it has none
static char *object_text(const char *scene, const char *name)
{
    char from[64];
    snprintf(from, sizeof from, "entity %s ", name);
    const char *at = scene ? strstr(scene, from) : NULL;
    if (!at) return NULL;
    const char *end = strstr(at + 1, " entity ");
    const size_t n = end ? (size_t)(end - at) : strlen(at);
    char *text = malloc(n + 1);
    if (!text) abort();
    memcpy(text, at, n);
    text[n] = '\0';
    return text;
}

#define PLAIN "{x: 0, y: 0, z: 0, w: 1}"
#define ONE "{x: 1, y: 1, z: 1}"
#define SCRIPT(guid, fields) "MonoBehaviour:\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " guid ", type: 3}\n" fields
#define PLAYER "7e570000000000000000000000000011"
#define WALKER "7e570000000000000000000000000012"
#define CRANE "7e570000000000000000000000000013"
#define BODY "f8e2000234d74842ac12187a75f5c70d"
#define BODY_2D "82bcb3f7a75f468da94d804f0c34d8e4"

// The scene `who` with the facts of the C# test `test`, with `without` left out of them (NULL for none), in `s`
static bool scene_baked(const char *name, const char *test, const char *without, unity_sources *s)
{
    static const unity_package both[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
    static const char *const box[] = {"65", "BoxCollider:\n  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Size: {x: 2, y: 1, z: 1}\n  m_Center: {x: 0, y: 1, z: 0}\n", NULL};
    static const char *const pill[] = {"136", "CapsuleCollider:\n  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Radius: 0.5\n  m_Height: 0.5\n  m_Direction: 0\n  m_Center: {x: 0, y: 0, z: 0}\n", NULL};
    static const char *const player[] = {"114", SCRIPT(PLAYER, "  blade: {fileID: 1101}\n  swings: 0\n"), NULL};
    static const char *const walker[] = {"114", SCRIPT(WALKER, ""), box[0], box[1], NULL};
    static const char *const crane[] = {"114", SCRIPT(CRANE, ""), NULL};
    static const char *const crate[] = {"114", SCRIPT(BODY, "  m_Mass: 1\n"), box[0], box[1], NULL};
    static const char *const flat[] = {"114", SCRIPT(BODY_2D, "  m_BodyType: 0\n"), "61", "BoxCollider2D:\n  m_Enabled: 1\n  m_Size: {x: 2, y: 1}\n  m_Offset: {x: 0, y: 1}\n", NULL};
    static char scene[SCENE_BYTES];
    strcpy(scene, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n");
    object(scene, 1000, "Player", 0, 0, PLAIN, ONE, player);
    object(scene, 1100, "Blade", 0, 0, PLAIN, ONE, box);
    object(scene, 1200, "Wall", 0, 0, PLAIN, ONE, box);
    object(scene, 1300, "Walker", 0, 1400, PLAIN, "{x: 2, y: 3, z: 1}", walker);
    object(scene, 1400, "Nose", 1300, 0, PLAIN, ONE, pill);
    object(scene, 1500, "Crane", 0, 1600, PLAIN, ONE, crane);
    object(scene, 1600, "Hook", 1500, 0, PLAIN, ONE, box);
    object(scene, 1700, "Bud", 0, 0, PLAIN, "{x: 0, y: 0, z: 0}", walker);
    object(scene, 1800, "Wide", 0, 1900, PLAIN, "{x: 3, y: 1, z: 0.5}", crane);
    object(scene, 1900, "Skewed", 1800, 0, PLAIN, ONE, crate);
    object(scene, 2000, "Wider", 0, 2100, PLAIN, "{x: 3, y: 1, z: 0.5}", crane);
    object(scene, 2100, "Leaning", 2000, 0, PLAIN, ONE, flat);
    object(scene, 2200, "Mirror", 0, 2300, PLAIN, "{x: -2, y: 2, z: 2}", crane);
    object(scene, 2300, "Even", 2200, 0, PLAIN, ONE, crate);
    char *root = path_join(PURR_UNITY_MOVED_SCRATCH, name), *facts = facts_of(test);
    sys_remove_tree(root);
    char *said = facts ? with(facts, without ? without : "\r", "") : NULL;
    bool good = said && put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, said) && put(root, "Assets/Who.unity", scene)
        && put(root, "Assets/Who.unity.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000010\n")
        && put(root, "Assets/Scripts/Player.cs.meta", "fileFormatVersion: 2\nguid: " PLAYER "\n")
        && put(root, "Assets/Scripts/Walker.cs.meta", "fileFormatVersion: 2\nguid: " WALKER "\n")
        && put(root, "Assets/Scripts/Crane.cs.meta", "fileFormatVersion: 2\nguid: " CRANE "\n");
    // Each other class of the two tests, which nothing here has
    static const char *const others[] = {"Badge", "Door", "Gun", "Lever", "Reader", "Shrinker", "Teleport"};
    for (int i = 0; good && i < (int)(sizeof others / sizeof *others); i++) {
        char file[64], meta[80];
        snprintf(file, sizeof file, "Assets/Scripts/%s.cs.meta", others[i]);
        snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: 7e57000000000000000000000000002%d\n", i);
        good = put(root, file, meta);
    }
    char *assets = path_join(root, "Assets");
    const bool read = good && unity_assets_read(assets, both, 2, s);
    free(assets);
    free(said);
    free(facts);
    free(root);
    return read;
}

static bool object_has(const char *scene, const char *name, const char *part, const bool wanted)
{
    char *text = object_text(scene, name);
    const bool good = text && (wanted ? has(text, part) : lacks(text, part));
    if (!text) printf("    no object %s in:\n%s\n", name, scene ? scene : "(missing)");
    free(text);
    return good;
}

// Scenery, a collider with no body of its own to move, has a Transform for its body to go by only where code may move it: a
// field is set to it, or a class moves what is under its object. And what code sizes has its size before any scale
PURR_TEST(unity_moved_scenery)
{
    unity_sources s;
    PURR_REQUIRE(scene_baked("who", "identity-moved-who", NULL, &s));
    const char *scene = text_of(&s, "Assets/Who.unity");
    PURR_CHECK(object_has(scene, "Blade", " Transform {", true) && object_has(scene, "Hook", " Transform {", true));
    PURR_CHECK(object_has(scene, "Wall", " Transform {", false));
    PURR_CHECK(object_has(scene, "Blade", "BoxAt", false));
    // Turned around by its scale (Walker): both it and what is under it. A box 2 by 1 by 1, a meter up, at 2 3 1; and a
    // capsule no longer than it's wide is one still, as another scale may make it longer
    PURR_CHECK(object_has(scene, "Walker", "Box3D.Box { size = float3(4, 3, 1), offset = float3(0, 3, 0)", true));
    PURR_CHECK(object_has(scene, "Walker", "Box3D.BoxAt { center = float3(0, 1, 0), size = float3(2, 1, 1) }", true));
    PURR_CHECK(object_has(scene, "Nose", "Box3D.Capsule {", true) && object_has(scene, "Nose", "radius = 0.5, height = 0.5 }", true));
    // One saved at no size at all, which code grows: as large as it's to be at 1
    PURR_CHECK(object_has(scene, "Bud", "localScale = float3(0, 0, 0)", true));
    PURR_CHECK(object_has(scene, "Bud", "Box3D.BoxAt { center = float3(0, 1, 0), size = float3(2, 1, 1) }", true));
    unity_sources_free(&s);
    // With nothing sized, none of it
    PURR_REQUIRE(scene_baked("unsized", "identity-moved-who", "      \"scalesTransform\": true,\n", &s));
    scene = text_of(&s, "Assets/Who.unity");
    PURR_CHECK(object_has(scene, "Walker", "BoxAt", false) && object_has(scene, "Nose", "Box3D.Sphere", true));
    unity_sources_free(&s);
    // And where code finds objects by what they are, any of them
    PURR_REQUIRE(scene_baked("any", "identity-moved-any", NULL, &s));
    scene = text_of(&s, "Assets/Who.unity");
    PURR_CHECK(object_has(scene, "Wall", " Transform {", true) && object_has(scene, "Wall", "Box3D.BoxAt { center = float3(0, 1, 0), size = float3(2, 1, 1) }", true));
    unity_sources_free(&s);
}

// A PurrRigidbody that code turns under an object scaled unevenly: a turn there makes another shape of its box, which is told
// where it is on its own object, and how that was turned as the shape was made (ShapedAt), as the physics turning it makes
// none. Under one scaled the same along each axis, flipped or not, there's nothing of the kind
PURR_TEST(unity_moved_under_uneven)
{
    unity_sources s;
    PURR_REQUIRE(scene_baked("uneven", "identity-moved-who", NULL, &s));
    const char *scene = text_of(&s, "Assets/Who.unity");
    PURR_CHECK(object_has(scene, "Skewed", "Box3D.LeftAt;", true) && object_has(scene, "Skewed", "Box3D.ShapedAt;", true));
    PURR_CHECK(object_has(scene, "Skewed", "Box3D.BoxAt { center = float3(0, 1, 0), size = float3(2, 1, 1) }", true));
    PURR_CHECK(object_has(scene, "Leaning", "Box2D.LeftAt;", true) && object_has(scene, "Leaning", "Box2D.ShapedAt;", true));
    PURR_CHECK(object_has(scene, "Leaning", "Box2D.PolygonAt { points = [", true));
    PURR_CHECK(object_has(scene, "Even", "Box3D.LeftAt;", true) && object_has(scene, "Even", "ShapedAt", false));
    unity_sources_free(&s);
    // ...and the same where no code sizes any, whose boxes keep their size
    PURR_REQUIRE(scene_baked("uneven-unsized", "identity-moved-who", "      \"scalesTransform\": true,\n", &s));
    scene = text_of(&s, "Assets/Who.unity");
    PURR_CHECK(object_has(scene, "Skewed", "Box3D.ShapedAt;", true) && object_has(scene, "Skewed", "Box3D.BoxAt { center = float3(0, 1, 0)", true));
    PURR_CHECK(object_has(scene, "Leaning", "Box2D.ShapedAt;", true));
    PURR_CHECK(object_has(scene, "Even", "ShapedAt", false) && object_has(scene, "Even", "BoxAt", false));
    unity_sources_free(&s);
}

// A box of a body of its own, the Rider, under the Walker's object, as a prefab, with the facts `facts`, in `s`. With
// `controller` the Walker is a CharacterController's
static bool rider_baked(const char *name, const bool controller, const char *facts, unity_sources *s)
{
    static const unity_package box3d = {PURR_BOX3D_PACKAGE, "Box3D"};
    static const char *const walks[] = {"114", SCRIPT(WALKER, ""), "143",
                                        "CharacterController:\n  m_Enabled: 1\n  m_Height: 2\n  m_Radius: 0.5\n  m_SlopeLimit: 45\n  m_StepOffset: 0.3\n"
                                        "  m_SkinWidth: 0.08\n  m_MinMoveDistance: 0.001\n  m_Center: {x: 0, y: 0, z: 0}\n", NULL};
    static const char *const stands[] = {"114", SCRIPT(WALKER, ""), NULL};
    static const char *const rides[] = {"114", SCRIPT(PURR_RIGIDBODY_GUID, "  m_Mass: 1\n  m_IsKinematic: 1\n"),
                                        "65", "BoxCollider:\n  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n", NULL};
    static char prefab[SCENE_BYTES];
    strcpy(prefab, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n");
    object(prefab, 1000, "Walker", 0, 1100, PLAIN, ONE, controller ? walks : stands);
    object(prefab, 1100, "Rider", 1000, 0, PLAIN, ONE, rides);
    char *root = path_join(PURR_UNITY_MOVED_SCRATCH, name), *assets = path_join(root, "Assets");
    sys_remove_tree(root);
    const bool good = put(root, UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts) && put(root, "Assets/Walker.prefab", prefab)
        && put(root, "Assets/Walker.prefab.meta", "fileFormatVersion: 2\nguid: 7e570000000000000000000000000010\n")
        && put(root, "Assets/Scripts/Walker.cs.meta", "fileFormatVersion: 2\nguid: " WALKER "\n") && unity_assets_read(assets, &box3d, 1, s);
    free(assets);
    free(root);
    return good;
}

// A body under another object goes where that does, also in a game whose code writes no Transform: under a
// CharacterController, which Move moves, under what code sizes, and where code gives objects a parent. Under one nothing
// moves, neither it nor the glue has anything of it
PURR_TEST(unity_moved_what_a_body_is_under)
{
    static const char facts[] = "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [{ \"name\": \"Walker\", \"class\": \"Walker\", "
                                "\"file\": \"Assets/Scripts/Walker.cs\", \"line\": 5, \"transform\": true, \"fields\": [], \"requires\": [], %s"
                                "\"methods\": [], \"commands\": [] }], \"shapes\": [], \"enums\": []%s }\n";
    static const struct {
        const char *name, *own, *all;
        bool controller, goes;
    } games[] = {{"stands", "", "", false, false}, {"walks", "", "", true, true}, {"sized", "\"scalesTransform\": true, ", "", false, true},
                 {"parents", "", ", \"setsParents\": true", false, true}};
    for (size_t i = 0; i < sizeof games / sizeof *games; i++) {
        char said[512];
        snprintf(said, sizeof said, facts, games[i].own, games[i].all);
        unity_sources s;
        printf("    %s\n", games[i].name);
        PURR_REQUIRE(rider_baked(games[i].name, games[i].controller, said, &s));
        const char *glue = text_of(&s, "Library/Purr/Unity.Box3D.purr");
        PURR_CHECK(times(text_of(&s, "Assets/Walker.prefab"), "Box3D.LeftAt;") == games[i].goes);
        PURR_CHECK(games[i].goes ? has(glue, "system BodyUnderAtTransform(") : lacks(glue, "system BodyUnderAtTransform("));
        unity_sources_free(&s);
    }
}
