// What a Unity project's packages have (unity_packaged.inc): an instance of a prefab of one, a variant of it, a field that
// holds it, its materials and its models are read as the project's own are, wherever Unity has the package's files: in
// Packages, in a folder that manifest.json names, or in Library/PackageCache.

#if !defined(_WIN32)
#define _DEFAULT_SOURCE // fileno, dup
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr_test.h"
#include "say.h"
#include "sys.h"
#include "unity_assets.h"
#include "unity_twin_yaml.h"

#ifdef _WIN32
#include <io.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#else
#include <unistd.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#endif

#define ROOT PURR_UNITY_SCRATCH "_packaged"
#define PROJECT ROOT "/project"
#define ASSETS PROJECT "/Assets"

static const unity_package both[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};

// Where a package's files are, in turn
static const struct place {
    const char *what, *folder;
    const char *manifest; // What manifest.json says of it, where that's how Unity finds it
} places[] = {
    {"in Packages, in a folder of another name", PROJECT "/Packages/props-main", NULL},
    {"in a folder beside the project", ROOT "/beside/props", "file:../../beside/props"},
    {"in Library/PackageCache", PROJECT "/Library/PackageCache/com.studio.props@1f2e3d4c5b6a", "1.2.0"},
};
#define PLACES ((int)(sizeof places / sizeof places[0]))

typedef struct copying {
    const char *from, *to;
} copying;

static void copy_entry(void *user, const char *name, bool is_dir);

static void copy_tree(const char *from, const char *to)
{
    sys_mkdirs(to);
    copying c = {from, to};
    sys_list(from, copy_entry, &c);
}

static void copy_entry(void *user, const char *name, const bool is_dir)
{
    const copying *c = user;
    char from[1024], to[1024];
    snprintf(from, sizeof from, "%s/%s", c->from, name);
    snprintf(to, sizeof to, "%s/%s", c->to, name);
    if (is_dir) copy_tree(from, to);
    else sys_copy_file(from, to);
}

static void write_file(const char *path, const char *text)
{
    char folder[1024];
    snprintf(folder, sizeof folder, "%s", path);
    *strrchr(folder, '/') = '\0';
    sys_mkdirs(folder);
    PURR_CHECK(sys_write_text(path, text));
}

// `name` in `folder`, with its .meta
static void write_asset(const char *folder, const char *name, const char *guid, const char *text)
{
    char path[1024], meta[1200], said[128];
    snprintf(path, sizeof path, "%s/%s", folder, name);
    write_file(path, text);
    snprintf(meta, sizeof meta, "%s.meta", path);
    snprintf(said, sizeof said, "fileFormatVersion: 2\nguid: %s\n", guid);
    write_file(meta, said);
}

static void write_package(const struct place *at)
{
    char path[1024], text[512];
    snprintf(path, sizeof path, "%s/package.json", at->folder);
    write_file(path, "{\n  \"name\": \"com.studio.props\",\n  \"version\": \"1.2.0\"\n}\n");
    snprintf(text, sizeof text, "{\n  \"dependencies\": {\n%s%s%s    \"com.unity.ugui\": \"2.0.0\"\n  }\n}\n",
             at->manifest ? "    \"com.studio.props\": \"" : "", at->manifest ? at->manifest : "", at->manifest ? "\",\n" : "");
    write_file(PROJECT "/Packages/manifest.json", text);
}

// Moves one of the project's assets to a package
static void move_asset(const char *name, const struct place *at, const char *to)
{
    for (int meta = 0; meta < 2; meta++) {
        char from[1024], path[1024];
        snprintf(from, sizeof from, ASSETS "/%s%s", name, meta ? ".meta" : "");
        snprintf(path, sizeof path, "%s/%s%s", at->folder, to, meta ? ".meta" : "");
        char *text = sys_read_file(from, NULL);
        PURR_REQUIRE(text);
        write_file(path, text);
        free(text);
        PURR_CHECK(sys_remove(from));
    }
}

static bool read_project(unity_sources *s, const unity_package *packages, const int count, char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(ASSETS, packages, count, s);
    fflush(stderr);
    test_dup2(saved, test_fileno(stderr));
    test_close(saved);
    rewind(capture);
    size_t n = 0;
    for (int c; (c = fgetc(capture)) != EOF;) {
        if (c != '\r' && n + 1 < capacity) said[n++] = (char)c;
    }
    said[n] = '\0';
    fclose(capture);
    return read;
}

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

// A copy of an asset's text without its own number: fewer assets are numbered where some are a package's
static char *unnumbered(const char *text)
{
    static const char *const before[] = {"Numbered(\"UnityEngine.Source\", ", "UnityEngine.Source { asset = "};
    const size_t size = strlen(text) + 1;
    char *copy = malloc(size);
    if (!copy) return NULL;
    memcpy(copy, text, size);
    for (size_t i = 0; i < sizeof before / sizeof before[0]; i++) {
        for (char *at = copy; (at = strstr(at, before[i])) != NULL;) {
            at += strlen(before[i]);
            char *end = at;
            while (*end >= '0' && *end <= '9') end++;
            memmove(at, end, strlen(end) + 1);
        }
    }
    return copy;
}

static bool same_text(const char *what, const char *of, const char *a, const char *b)
{
    char *x = a ? unnumbered(a) : NULL, *y = b ? unnumbered(b) : NULL;
    const bool same = x && y && strcmp(x, y) == 0;
    if (!same) {
        size_t at = 0;
        while (x && y && x[at] && x[at] == y[at]) at++;
        const size_t from = at > 200 ? at - 200 : 0;
        printf("    %s, %s is at byte %zu:\n%.400s\n    and was:\n%.400s\n", what, of, at, y ? y + from : "(missing)", x ? x + from : "(missing)");
    }
    free(x);
    free(y);
    return same;
}

// A project that Unity saved, with a scene of two instances of Crate.prefab, and a nested one: the same where the crate,
// what's nested and every physics material are a package's. And nothing of the package is an asset of the match's own.
PURR_TEST(unity_packaged_prefabs_and_materials_are_read_as_the_projects_own)
{
    static const char *const moved[] = {"Crate.prefab", "CrateNewer.prefab", "Dumbbell.prefab", "Chain.prefab", "Even.physicMaterial",
                                        "Felt.physicMaterial", "Glue.physicMaterial", "Ice.physicMaterial", "Rubber.physicMaterial"};
    static const char *const scenes[] = {"Assets/Fixture/Yard.unity", "Assets/Fixture/Shapes.unity", "Assets/Fixture/Joints.unity", "Assets/Fixture/Mass.unity"};
    static char said[1 << 16], own_said[1 << 16];
    sys_remove_tree(ROOT);
    copy_tree(PURR_UNITY_OWN_PHYSICS_FIXTURE "/project", PROJECT);
    unity_sources own, s;
    PURR_REQUIRE(read_project(&own, both, 2, own_said, sizeof own_said));
    for (int i = 0; i < PLACES; i++) {
        sys_remove_tree(ROOT);
        copy_tree(PURR_UNITY_OWN_PHYSICS_FIXTURE "/project", PROJECT);
        write_package(&places[i]);
        for (size_t k = 0; k < sizeof moved / sizeof moved[0]; k++) {
            char from[256], to[256];
            snprintf(from, sizeof from, "Fixture/%s", moved[k]);
            snprintf(to, sizeof to, "Runtime/%s", moved[k]);
            move_asset(from, &places[i], to);
        }
        const bool read = read_project(&s, both, 2, said, sizeof said);
        if (!read) printf("    %s:\n%s\n", places[i].what, said);
        PURR_CHECK(read);
        for (size_t k = 0; k < sizeof scenes / sizeof scenes[0]; k++) {
            PURR_CHECK(same_text(places[i].what, scenes[k], text_of(&own, scenes[k]), text_of(&s, scenes[k])));
        }
        for (int k = 0; k < s.count; k++) PURR_CHECK(lacks(s.items[k].path, ".prefab"));
        PURR_CHECK(lacks(s.map, "Packages/"));
        unity_sources_free(&s);
    }
    unity_sources_free(&own);
    sys_remove_tree(ROOT);
}

#define GUID_ENEMY "7e5700000000000000000000000000e1"
#define GUID_SPAWNER "7e5700000000000000000000000000e2"
#define GUID_WEAPON "7e5700000000000000000000000000e3"
#define GUID_WOLF "7e5700000000000000000000000000a1"
#define GUID_BONE "7e5700000000000000000000000000a2"
#define GUID_NAMED "7e5700000000000000000000000000a3"
#define GUID_UNUSED "7e5700000000000000000000000000a4"
#define GUID_ARROW "7e5700000000000000000000000000a5"
#define GUID_PROP "7e5700000000000000000000000000a6"
#define GUID_NEST "7e5700000000000000000000000000b1"
#define GUID_BIG "7e5700000000000000000000000000b2"
#define GUID_BOW "7e5700000000000000000000000000b3"
#define GUID_YARD "7e5700000000000000000000000000b4"
#define GUID_NO "7e5700000000000000000000000000ff"

#define HEAD "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
#define TO(id, guid) "{fileID: " #id ", guid: " guid ", type: 3}"
// An object with a script on it: 100 the object, 101 its Transform, 102 the script
#define AN_OBJECT(name, script, fields) \
    "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n" \
    "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " script ", type: 3}\n" fields
#define AN_INSTANCE(id, guid, changes) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:" changes "\n" \
    "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " guid ", type: 3}\n"
#define A_CHANGE(id, guid, field, value) \
    "\n    - target: " TO(id, guid) "\n      propertyPath: " field "\n      value: " value "\n      objectReference: {fileID: 0}"
#define A_FIELD(name, kind, shape, more) \
    "{\"name\": \"" name "\", \"key\": \"" name "\", \"formerly\": [], \"kind\": \"" kind "\", \"serialized\": true, \"lowered\": true, " \
    "\"shape\": " #shape ", \"default\": \"default\"" more "}"
#define MADE ", \"spawned\": {\"file\": \"Assets/Scripts/Spawner.cs\", \"line\": 12}"
#define A_CLASS(name, fields) \
    "{\"name\": \"" name "\", \"class\": \"" name "\", \"file\": \"Assets/Scripts/" name ".cs\", \"line\": 4, \"fields\": [" fields "], " \
    "\"requires\": [], \"methods\": [], \"commands\": []}"

// Assets has a Nest, whose Spawner holds the package's Wolf; BigWolf, a variant of it; and Yard, with an instance of each
// of those two and of Wolf. In the package: Wolf, whose Enemy holds Bone; Enemy.prefab, which has its class's name; Arrow,
// which only Bow, a data asset of the project's, holds; and Unused, which nothing names.
static void enemies_project(const struct place *at, const char *nest, const char *yard)
{
    sys_remove_tree(ROOT);
    write_package(at);
    write_file(PROJECT "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        A_CLASS("Enemy", A_FIELD("hp", "state", 0, "") ", " A_FIELD("drop", "prefab", 1, MADE)) ", "
        A_CLASS("Spawner", A_FIELD("enemyPrefab", "prefab", 2, MADE) ", " A_FIELD("weapon", "state", 3, "")) "], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}, {\"form\": \"prefab\", \"type\": \"Prefab\"}, "
        "{\"form\": \"prefab\", \"type\": \"Prefab<Enemy>\", \"of\": \"Enemy\"}, {\"form\": \"data\", \"type\": \"Weapon\"}], \"enums\": [], "
        "\"data\": [{\"name\": \"Weapon\", \"class\": \"Weapon\", \"file\": \"Assets/Scripts/Weapon.cs\", \"line\": 5, \"fields\": ["
        "{\"name\": \"shot\", \"key\": \"shot\", \"spawned\": {\"file\": \"Assets/Scripts/Spawner.cs\", \"line\": 20}, \"shape\": 1}]}]}\n");
    write_asset(ASSETS, "Scripts/Enemy.cs", GUID_ENEMY, "");
    write_asset(ASSETS, "Scripts/Spawner.cs", GUID_SPAWNER, "");
    write_asset(ASSETS, "Scripts/Weapon.cs", GUID_WEAPON, "");
    write_asset(at->folder, "Prefabs/Wolf.prefab", GUID_WOLF, HEAD AN_OBJECT("Wolf", GUID_ENEMY, "  hp: 20\n  drop: " TO(100, GUID_BONE) "\n"));
    write_asset(at->folder, "Prefabs/Bone.prefab", GUID_BONE, HEAD AN_OBJECT("Bone", GUID_ENEMY, "  hp: 1\n  drop: {fileID: 0}\n"));
    write_asset(at->folder, "Prefabs/Enemy.prefab", GUID_NAMED, HEAD AN_OBJECT("Enemy", GUID_ENEMY, "  hp: 3\n  drop: {fileID: 0}\n"));
    write_asset(at->folder, "Arrow.prefab", GUID_ARROW, HEAD AN_OBJECT("Arrow", GUID_ENEMY, "  hp: 2\n  drop: {fileID: 0}\n"));
    write_asset(at->folder, "Prefabs/Unused.prefab", GUID_UNUSED, HEAD AN_OBJECT("Unused", GUID_ENEMY, "  hp: 4\n  drop: {fileID: 0}\n"));
    write_asset(at->folder, "Scenes/Demo.unity", "7e5700000000000000000000000000a9", HEAD AN_OBJECT("Demo", GUID_ENEMY, "  hp: 9\n"));
    write_asset(at->folder, "Data/Sling.asset", "7e5700000000000000000000000000aa", HEAD
        "--- !u!114 &11400000\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " GUID_WEAPON ", type: 3}\n  m_Name: Sling\n  shot: {fileID: 0}\n");
    write_asset(ASSETS, "Data/Bow.asset", GUID_BOW, HEAD
        "--- !u!114 &11400000\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " GUID_WEAPON ", type: 3}\n  m_Name: Bow\n  shot: " TO(100, GUID_ARROW) "\n");
    write_asset(ASSETS, "Nest.prefab", GUID_NEST, nest);
    write_asset(ASSETS, "BigWolf.prefab", GUID_BIG, HEAD AN_INSTANCE(500, GUID_WOLF, A_CHANGE(102, GUID_WOLF, "hp", "90") A_CHANGE(100, GUID_WOLF, "m_Name", "BigWolf")));
    write_asset(ASSETS, "Yard.unity", GUID_YARD, yard);
}

#define NEST(enemy, weapon) HEAD AN_OBJECT("Nest", GUID_SPAWNER, "  enemyPrefab: " enemy "\n  weapon: " weapon "\n")
#define YARD HEAD AN_INSTANCE(600, GUID_NEST, " []") AN_INSTANCE(601, GUID_BIG, " []") AN_INSTANCE(602, GUID_WOLF, A_CHANGE(102, GUID_WOLF, "hp", "7"))

// A package's prefab that a field holds is a prefab of the match's, in a namespace of its package, with those its own
// fields hold, and one that only a data asset holds. None of the package's others is, nor a scene or the data of it.
PURR_TEST(unity_packaged_a_field_holds_a_packages_prefab)
{
    static char said[1 << 14];
    for (int i = 0; i < PLACES; i++) {
        unity_sources s;
        enemies_project(&places[i], NEST(TO(102, GUID_WOLF), "{fileID: 11400000, guid: " GUID_BOW ", type: 2}"), YARD);
        PURR_CHECK(read_project(&s, NULL, 0, said, sizeof said));
        PURR_CHECK(strcmp(said, "") == 0 || lacks(said, "\n"));
        PURR_CHECK(has(text_of(&s, "Assets/Nest.prefab"),
                       "Spawner { enemyPrefab = UnityEngine.Prefabs.Packages.com_studio_props.Prefabs.Wolf, weapon = Weapon.Bow };"));
        const char *wolf = text_of(&s, "Packages/com.studio.props/Prefabs/Wolf.prefab");
        PURR_CHECK(has(wolf, "namespace UnityEngine.Prefabs.Packages.com_studio_props.Prefabs;\n"));
        PURR_CHECK(has(wolf, "\nprefab Wolf\n"));
        // Enemy.prefab beside it has the class's name, so the text says it another way, as it does in Assets
        PURR_CHECK(has(wolf, "PurrGame.Enemy.Type { hp = 20, drop = UnityEngine.Prefabs.Packages.com_studio_props.Prefabs.Bone };"));
        PURR_CHECK(has(text_of(&s, "Packages/com.studio.props/Prefabs/Bone.prefab"), "\nprefab Bone\n"));
        PURR_CHECK(has(text_of(&s, "Packages/com.studio.props/Arrow.prefab"), "namespace UnityEngine.Prefabs.Packages.com_studio_props;\n"));
        PURR_CHECK(has(text_of(&s, UNITY_DATA_PATH), "shot = UnityEngine.Prefabs.Packages.com_studio_props.Arrow"));
        PURR_CHECK(!text_of(&s, "Packages/com.studio.props/Prefabs/Unused.prefab") && !text_of(&s, "Packages/com.studio.props/Scenes/Demo.unity"));
        PURR_CHECK(lacks(text_of(&s, UNITY_DATA_PATH), "Sling"));
        // ...and the variant and the instances are the project's own
        PURR_CHECK(has(text_of(&s, "Assets/BigWolf.prefab"), "Enemy { hp = 90, drop = UnityEngine.Prefabs.Packages.com_studio_props.Prefabs.Bone };"));
        PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "Enemy { hp = 90, drop"));
        PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "Enemy { hp = 7, drop"));
        // Unity's side finds each by its GUID
        PURR_CHECK(has(s.map, "{\"guid\": \"" GUID_WOLF "\", \"path\": \"Packages/com.studio.props/Prefabs/Wolf.prefab\", \"scene\": false"));
        PURR_CHECK(has(s.map, GUID_BONE) && has(s.map, GUID_ARROW) && lacks(s.map, GUID_UNUSED));
        unity_sources_free(&s);
        enemies_project(&places[i], NEST(TO(102, GUID_NAMED), "{fileID: 0}"), YARD);
        PURR_CHECK(read_project(&s, NULL, 0, said, sizeof said));
        PURR_CHECK(has(text_of(&s, "Packages/com.studio.props/Prefabs/Enemy.prefab"), "PurrGame.Enemy.Type { hp = 3, drop = default };"));
        PURR_CHECK(has(text_of(&s, UNITY_SOURCE_PATH), "namespace PurrGame.Enemy\n"));
        unity_sources_free(&s);
    }
    sys_remove_tree(ROOT);
}

// What no package has is an error that says so, and a package's data asset in a field one that says where it has to be
PURR_TEST(unity_packaged_what_is_in_none_is_said)
{
    static char said[1 << 14];
    unity_sources s;
    enemies_project(&places[0], NEST(TO(102, GUID_NO), "{fileID: 11400000, guid: 7e5700000000000000000000000000aa, type: 2}"),
                    HEAD AN_INSTANCE(600, GUID_NO, " []") AN_INSTANCE(602, GUID_WOLF, " []"));
    PURR_CHECK(!read_project(&s, NULL, 0, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.enemyPrefab is set to an asset that isn't in the project or "
                         "its packages (GUID " GUID_NO "), but the code instantiates that field (Assets/Scripts/Spawner.cs:12). Set it "
                         "to a prefab in the project\n"));
    PURR_CHECK(has(said, "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.weapon is set to Packages/com.studio.props/Data/Sling.asset, "
                         "but the match only has the data assets in the project's Assets folder. Set it to a Weapon asset in Assets, "
                         "like a copy of this one\n"));
    PURR_CHECK(has(said, "Assets/Yard.unity: error: this has an instance of a prefab that isn't in the project or its packages (GUID "
                         GUID_NO "). Delete the instance, or restore the prefab or its package\n"));
    unity_sources_free(&s);
    sys_remove_tree(ROOT);
}

// The same file of a package in two places is the one Unity takes: in Packages, before the copy it fetched
PURR_TEST(unity_packaged_one_in_the_project_goes_before_a_fetched_one)
{
    static char said[1 << 14];
    unity_sources s;
    enemies_project(&places[2], NEST("{fileID: 0}", "{fileID: 0}"), YARD);
    write_package(&places[0]);
    write_asset(places[0].folder, "Prefabs/Wolf.prefab", GUID_WOLF, HEAD AN_OBJECT("Wolf", GUID_ENEMY, "  hp: 20\n  drop: " TO(100, GUID_UNUSED) "\n"));
    write_asset(places[0].folder, "Prefabs/Unused.prefab", GUID_UNUSED, HEAD AN_OBJECT("Unused", GUID_ENEMY, "  hp: 4\n  drop: {fileID: 0}\n"));
    // ...and there is no Arrow in it
    write_asset(ASSETS, "Data/Bow.asset", GUID_BOW, HEAD
        "--- !u!114 &11400000\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " GUID_WEAPON ", type: 3}\n  m_Name: Bow\n  shot: {fileID: 0}\n");
    const bool read = read_project(&s, NULL, 0, said, sizeof said);
    if (!read) printf("%s\n", said);
    PURR_CHECK(read);
    PURR_CHECK(has(text_of(&s, "Assets/BigWolf.prefab"), "drop = UnityEngine.Prefabs.Packages.com_studio_props.Prefabs.Unused }"));
    unity_sources_free(&s);
    sys_remove_tree(ROOT);
}

// Exported by the editor, an instance of a package's model that adds to it is read as one of the project's own
PURR_TEST(unity_packaged_a_model)
{
    static char said[1 << 14];
    for (int i = 0; i < PLACES; i++) {
        unity_sources s;
        enemies_project(&places[i], NEST("{fileID: 0}", "{fileID: 0}"), HEAD
            "--- !u!1001 &400\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
            "    m_RemovedComponents: []\n    m_AddedComponents:\n    - targetCorrespondingSourceObject: " TO(100, GUID_PROP) "\n"
            "      addedObject: {fileID: 502}\n  m_SourcePrefab: {fileID: 100100000, guid: " GUID_PROP ", type: 3}\n"
            "--- !u!1 &501 stripped\nGameObject:\n  m_CorrespondingSourceObject: " TO(100, GUID_PROP) "\n  m_PrefabInstance: {fileID: 400}\n"
            "--- !u!114 &502\nMonoBehaviour:\n  m_GameObject: {fileID: 501}\n  m_Enabled: 1\n"
            "  m_Script: {fileID: 11500000, guid: " GUID_ENEMY ", type: 3}\n  hp: 11\n  drop: {fileID: 0}\n");
        write_asset(places[i].folder, "Models/Prop.fbx", GUID_PROP, "Kaydara FBX Binary");
        PURR_CHECK(read_project(&s, NULL, 0, said, sizeof said));
        PURR_CHECK(has(said, "Assets/Yard.unity: warning: this adds objects to the model Packages/com.studio.props/Models/Prop.fbx, which the "
                             "editor hasn't exported yet"));
        PURR_CHECK(has(s.meshes, GUID_PROP " 0 model\n"));
        unity_sources_free(&s);
        write_file(PROJECT "/Library/Purr/models/" GUID_PROP ".prefab", HEAD
            "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  m_Name: Prop\n  m_IsActive: 1\n"
            "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
            "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n");
        PURR_CHECK(read_project(&s, NULL, 0, said, sizeof said));
        PURR_CHECK(strcmp(said, "") == 0 || lacks(said, "\n"));
        PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "Enemy { hp = 11, drop = default };"));
        unity_sources_free(&s);
    }
    sys_remove_tree(ROOT);
}

// Which of purr's packages a game needs, and whether its assets have a script, look in the packages' prefabs that the
// project's name: one it has an instance of, one under that, and one a field holds, and never one that none does
PURR_TEST(unity_packaged_prefabs_ask_for_what_they_need)
{
    for (int i = 0; i < PLACES; i++) {
        const char *names[16];
        const char scripts[][33] = {GUID_UNUSED, GUID_SPAWNER};
        sys_remove_tree(ROOT);
        write_package(&places[i]);
        write_asset(ASSETS, "Yard.unity", GUID_YARD, HEAD AN_OBJECT("Lamp", GUID_NO, "  light: {fileID: 0}\n"));
        write_asset(places[i].folder, "Crate.prefab", GUID_PROP, HEAD "--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n");
        write_asset(places[i].folder, "Nest.prefab", GUID_NEST, HEAD AN_OBJECT("Nest", GUID_SPAWNER, "  weapon: {fileID: 0}\n"));
        write_asset(places[i].folder, "Pile.prefab", GUID_BIG, HEAD AN_INSTANCE(500, GUID_PROP, " []") AN_INSTANCE(501, GUID_NEST, " []"));
        PURR_CHECK(unity_physics_packages(ASSETS, names) == 0);
        PURR_CHECK(!unity_assets_hold(ASSETS, scripts, 2));
        static const char *const yards[] = {HEAD AN_INSTANCE(600, GUID_BIG, " []"), HEAD AN_OBJECT("Lamp", GUID_NO, "  pile: " TO(100, GUID_BIG) "\n")};
        for (int k = 0; k < 2; k++) {
            write_asset(ASSETS, "Yard.unity", GUID_YARD, yards[k]);
            PURR_CHECK(unity_physics_packages(ASSETS, names) == 1 && strcmp(names[0], "box3d") == 0);
            PURR_CHECK(unity_assets_hold(ASSETS, scripts, 2) && !unity_assets_hold(ASSETS, scripts, 1));
        }
        // ...one that only an asset of a ScriptableObject does
        write_asset(ASSETS, "Yard.unity", GUID_YARD, HEAD AN_OBJECT("Lamp", GUID_NO, "  light: {fileID: 0}\n"));
        PURR_CHECK(unity_physics_packages(ASSETS, names) == 0);
        write_asset(ASSETS, "Piles.asset", GUID_BOW, HEAD "--- !u!114 &11400000\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: "
                    GUID_WEAPON ", type: 3}\n  m_Name: Piles\n  shot: " TO(100, GUID_BIG) "\n");
        PURR_CHECK(unity_physics_packages(ASSETS, names) == 1 && strcmp(names[0], "box3d") == 0);
        PURR_CHECK(unity_assets_hold(ASSETS, scripts, 2) && !unity_assets_hold(ASSETS, scripts, 1));
        PURR_CHECK(sys_remove(ASSETS "/Piles.asset") && unity_physics_packages(ASSETS, names) == 0);
        // ...a scene larger than what's read of a file at a time, which names it at its end
        char *large = malloc(200000);
        PURR_REQUIRE(large);
        size_t n = (size_t)snprintf(large, 200000, "%s", HEAD "--- !u!114 &7\nMonoBehaviour:\n");
        while (n < 150000) n += (size_t)snprintf(large + n, 200000 - n, "  line%zu: {fileID: 11500000, guid: " GUID_NO ", type: 3}\n", n);
        snprintf(large + n, 200000 - n, "%s", AN_INSTANCE(600, GUID_BIG, " []"));
        write_asset(ASSETS, "Yard.unity", GUID_YARD, large);
        free(large);
        PURR_CHECK(unity_physics_packages(ASSETS, names) == 1 && strcmp(names[0], "box3d") == 0);
    }
    sys_remove_tree(ROOT);
}

static bool stamp_moved(unsigned long long *stamp)
{
    const unsigned long long was = *stamp;
    *stamp = unity_assets_stamp(ASSETS);
    return *stamp != was;
}

// Reads the project with what's kept, and says whether the last bake was taken. It's the one nothing is kept of.
static bool taken(const char *what)
{
    static char said[1 << 14], alone_said[1 << 14];
    unity_sources s, alone;
    unity_assets_set_kept(ROOT "/out", "purr one");
    const bool read = read_project(&s, NULL, 0, said, sizeof said);
    unity_assets_set_kept(NULL, NULL);
    const bool alone_read = read_project(&alone, NULL, 0, alone_said, sizeof alone_said);
    bool same = read == alone_read && strcmp(said, alone_said) == 0 && s.count == alone.count;
    for (int i = 0; same && i < s.count; i++) same = strcmp(s.items[i].path, alone.items[i].path) == 0 && strcmp(s.items[i].text, alone.items[i].text) == 0;
    if (!same) printf("    %s: what's kept isn't the project: read %d and %d\n%s\n%s\n", what, read, alone_read, said, alone_said);
    PURR_CHECK(same);
    const bool kept = s.indexed_metas == 0;
    unity_sources_free(&s);
    unity_sources_free(&alone);
    return kept;
}

// A change of a package's file is a change of the project, for a bake that's kept and for whoever asks whether a build is
// due; and so is a package that comes, goes or is another version
PURR_TEST(unity_packaged_a_change_in_a_package_is_the_projects)
{
    for (int i = 0; i < PLACES; i++) {
        enemies_project(&places[i], NEST(TO(102, GUID_WOLF), "{fileID: 0}"), YARD);
        sys_mkdirs(ROOT "/out");
        unsigned long long stamp = unity_assets_stamp(ASSETS);
        PURR_CHECK(!taken("the first") && taken("nothing changed") && !stamp_moved(&stamp));
        if (!places[i].manifest || strncmp(places[i].manifest, "file:", 5) == 0) {
            write_asset(places[i].folder, "Prefabs/Bone.prefab", GUID_BONE, HEAD AN_OBJECT("Bone", GUID_ENEMY, "  hp: 1234\n  drop: {fileID: 0}\n"));
            PURR_CHECK(!taken("a prefab changed") && taken("a prefab changed") && stamp_moved(&stamp));
            write_asset(places[i].folder, "Prefabs/More.prefab", "7e5700000000000000000000000000ab", HEAD AN_OBJECT("More", GUID_ENEMY, "  hp: 1\n"));
            PURR_CHECK(!taken("a prefab more") && taken("a prefab more") && stamp_moved(&stamp));
        } else {
            // Another version, in a folder of its own
            copy_tree(places[i].folder, PROJECT "/Library/PackageCache/com.studio.props@aabbccddeeff");
            sys_remove_tree(places[i].folder);
            write_asset(PROJECT "/Library/PackageCache/com.studio.props@aabbccddeeff", "Prefabs/Bone.prefab", GUID_BONE,
                        HEAD AN_OBJECT("Bone", GUID_ENEMY, "  hp: 1234\n  drop: {fileID: 0}\n"));
            PURR_CHECK(!taken("another version") && taken("another version") && stamp_moved(&stamp));
        }
        // A package of no matter to the match, which may yet have what it asks for
        write_file(PROJECT "/Packages/com.studio.other/package.json", "{ \"name\": \"com.studio.other\" }\n");
        PURR_CHECK(!taken("a package more") && taken("a package more") && stamp_moved(&stamp));
        // What a build itself writes is none
        write_file(PROJECT "/Packages/dev.purrnet.cheetah.generated/package.json", "{ \"name\": \"dev.purrnet.cheetah.generated\" }\n");
        unity_assets_stamp(ASSETS);
        write_asset(PROJECT "/Packages/dev.purrnet.cheetah.generated", "Made.asset", "7e5700000000000000000000000000ac", HEAD);
        PURR_CHECK(!stamp_moved(&stamp));
        // Gone, the bake fails, as nothing has Wolf
        sys_remove_tree(i == 2 ? PROJECT "/Library/PackageCache" : places[i].folder);
        PURR_CHECK(stamp_moved(&stamp) && !taken("the package gone"));
    }
    sys_remove_tree(ROOT);
}
