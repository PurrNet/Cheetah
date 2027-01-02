// Unity's prefabs and scenes as Purr prefabs (unity_assets.h), from a project
// Unity itself wrote (tests/unity_project: MakeFixture.cs.txt made it): a
// prefab, a variant of it changing a field, a prefab holding the variant with
// a field of a part nested two prefabs deep changed and an entity reference to
// that part, and a scene placing the holder and changing the variant's field
// from there, with an entity of its own.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fileno, dup
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "purr_test.h"
#include "say.h"
#include "unity_assets.h"
#include "unity_twin_yaml.h"
#include "unity_yaml.h"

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

// Every type the declarations have in the namespace UnityEngine is one the bake knows as its own: a game's class of the
// name is hidden by it from an asset's text, and would be taken for it
static void own_names_known(const char *declared)
{
    static const char *const kinds[] = {"component ", "singleton ", "struct ", "enum ", "event ", "prefab ", "scene ", "input ", "data ", "using "};
    static const char opening[] = "namespace UnityEngine\n{\n";
    for (const char *block = declared; (block = strstr(block, opening));) {
        block += strlen(opening);
        while (*block && *block != '}') {
            const char *line = block;
            const size_t length = strcspn(line, "\n");
            block += length + (line[length] == '\n');
            if (strncmp(line, "    ", 4) != 0 || line[4] == ' ') continue;
            line += 4;
            if (*line == '[' && strcspn(line, "]") < length) line += strcspn(line, "]") + 2;
            for (size_t k = 0; k < sizeof kinds / sizeof kinds[0]; k++) {
                if (strncmp(line, kinds[k], strlen(kinds[k])) != 0) continue;
                char name[64];
                const char *from = line + strlen(kinds[k]);
                snprintf(name, sizeof name, "%.*s", (int)strcspn(from, " ;\n"), from);
                if (!unity_own_name(name)) printf("    %s isn't in unity_own (compiler/cli/unity_assets.c)\n", name);
                PURR_CHECK(unity_own_name(name));
            }
        }
    }
}

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) != 0) continue;
        if (s->items[i].text && strcmp(path, UNITY_SOURCE_PATH) == 0) own_names_known(s->items[i].text);
        return s->items[i].text;
    }
    return NULL;
}

// Whether `path`'s text is `expected`, saying how it isn't.
static bool reads_whole(const unity_sources *s, const char *path, const char *expected)
{
    const char *got = text_of(s, path);
    if (got && strcmp(got, expected) == 0) return true;
    printf("    %s is:\n%s\n    not:\n%s\n", path, got ? got : "(missing)", expected);
    return false;
}

// Whether an asset's text is `expected`, but for the line before its prefab that says what its numbers stand for, which it
// must have: `[Numbered(...)]` (unity_numbers_have_keys says what is in it)
static bool reads(const unity_sources *s, const char *path, const char *expected)
{
    if (strncmp(path, "Assets/", 7) != 0) return reads_whole(s, path, expected); // What the bake declares of its own
    const char *got = text_of(s, path), *at = got ? strstr(got, "\n[Numbered(\"UnityEngine.Source\", ") : NULL;
    const char *end = at ? strstr(at, ")]\nprefab ") : NULL;
    if (end && strncmp(got, expected, (size_t)(at + 1 - got)) == 0 && strcmp(end + 3, expected + (at + 1 - got)) == 0) return true;
    printf("    %s is:\n%s\n    not:\n%s\n", path, got ? got : "(missing)", expected);
    return false;
}

#define IDENTITY "localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1)"

// What an asset's number stands for, and its objects', by what stays theirs as others come and go: a GUID, and the file IDs
// in the asset. A match saved in one build finds each by them in the next (purrc's numberings.c)
PURR_TEST(unity_numbers_have_keys)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_FIXTURE, NULL, 0, &s));
    PURR_CHECK(strstr(text_of(&s, UNITY_SOURCE_PATH), "        [Number(\"UnityEngine.Source\")] int asset = -1; // -1: none, as of one that's gone\n"
                                                      "        [Number(\"UnityEngine.Source\", 0)] int node = -1; // Which of its objects\n") != NULL);
    PURR_CHECK(strstr(text_of(&s, "Assets/Fixture/Thing.prefab"),
        "[Numbered(\"UnityEngine.Source\", 2, \"ed8dfde44aa04c649914a9b528c7e94d\", \"Assets/Fixture/Thing.prefab\", "
        "\"9092295398739466983\", \"\", \"7807620799303381840\", \"Arm\", \"8958312922222202774\", \"Visual/Tip\")]\nprefab Thing\n") != NULL);
    // A scene's own entity, the first, is no object's. One of a prefab in it has the ID Unity gives it there
    PURR_CHECK(strstr(text_of(&s, "Assets/Fixture/Level.unity"),
        "[Numbered(\"UnityEngine.Source\", 1, \"7c0ecc96d1770dd498548e0f4150889b\", \"Assets/Fixture/Level.unity\", \"\", \"\", "
        "\"2540470618315421622\", \"Holder\", \"3794904147494127048\", \"Holder/Variant\", ") != NULL);
    unity_sources_free(&s);
}

PURR_TEST(unity_prefabs_and_scenes_as_purr_prefabs)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_FIXTURE, NULL, 0, &s));
    PURR_CHECK(s.count == 5); // UnityEngine.Source's declaration and the four assets
    // UnityEngine.Source, and the scenes the match has: Build Settings' first one on (Level) loaded as Main starts, and
    // the editor's command to have the scenes it has open
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_REQUIRE(declared != NULL);
    PURR_CHECK(strstr(declared, "    component Source\n") != NULL);
    PURR_CHECK(strstr(declared, "    event(EarlySpawned) Begin(with Main, mut SceneLoads.Scenes scenes)\n    {\n"
                                "        if (scenes.loaded.count > 0) return; // The editor's, opened before\n"
                                "        scenes.Beside(2);\n    }\n") != NULL);
    PURR_CHECK(strstr(declared, "    [HostOnly] command(int asset, bool only) OpenScene(mut SceneLoads.Scenes scenes, PlayerID sender)\n    {\n"
                                "        if (sender != default && !scenes.Starts(sender)) return;\n        if (only) scenes.UnloadOthers(asset + 1);\n"
                                "        scenes.Beside(asset + 1);\n    }\n") != NULL);
    PURR_CHECK(strstr(declared, "scene Thing") == NULL); // A prefab is no scene to open
    // A scene the machine that runs the match unloaded through the network the match is on (PurrNet's scene module): the
    // package sends none for a scene closed by hand, which stays that machine's own
    PURR_CHECK(strstr(declared, "    [HostOnly] command(int asset) CloseScene(mut SceneLoads.Scenes scenes, PlayerID sender)\n    {\n"
                                "        if (sender != default && !(scenes.started && sender == scenes.starter)) return;\n"
                                "        scenes.Unload(asset + 1);\n    }\n") != NULL);
    // A Unity scene is a Purr scene, whose entities are its prefab's, spawned into it as it loads
    PURR_CHECK(strstr(declared, "namespace UnityEngine.Scenes.Fixture\n{\n    [SceneNumber(2, \"7c0ecc96d1770dd498548e0f4150889b\", \"Assets/Fixture/Level.unity\")] scene Level { } // Level.unity\n}\n") != NULL);
    PURR_CHECK(strstr(declared, "    event(EarlySpawned) FillFixture_Level(with UnityEngine.Scenes.Fixture.Level)\n    {\n        Spawn(UnityEngine.SceneContents.Fixture.Level);\n    }\n") != NULL);
    // The Tip goes under Thing through Visual, which is no entity: Visual's placement (up 1, twice the size) is the
    // Tip's. The inactive Off isn't there.
    PURR_CHECK(reads(&s, "Assets/Fixture/Thing.prefab",
        "// From Assets/Fixture/Thing.prefab, as Purr's package for Unity writes it (PurrEntity)\n"
        "namespace UnityEngine.Prefabs.Fixture;\n\n"
        "prefab Thing\n{\n"
        "    UnityEngine.Source { asset = 2, node = 0 };\n"
        "    offered Transform { localPosition = float3(0, 0, 0), " IDENTITY " };\n"
        "    Health { hp = 10, armor = 1 };\n"
        "    entity Arm // Arm\n    {\n"
        "        UnityEngine.Source { asset = 2, node = 1 };\n"
        "        offered Transform { localPosition = float3(1, 0, 0), " IDENTITY " };\n"
        "        Part;\n    }\n"
        "    entity Tip // Tip\n    {\n"
        "        UnityEngine.Source { asset = 2, node = 2 };\n"
        "        offered Transform { localPosition = float3(0, 2, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(2, 2, 2) };\n"
        "        Part { length = 2 };\n    }\n"
        "}\n"));
    // The variant sets hp alone: armor is its prefab's
    const char *variant = text_of(&s, "Assets/Fixture/Variant.prefab");
    PURR_CHECK(variant && strstr(variant, "    Health { hp = 20, armor = 1 };\n"));
    // The scene: the Holder it places (first, as its SceneRoots say), moved, with the variant inside it, whose armor
    // the scene sets over the variant's hp; the Tip nested two prefabs deep, longer, as the Holder sets it; the
    // Holder's reference to that Tip as a path from the scene's own entity; the scene's own GameObject named M#1/k,
    // a name with '#' and '/' in it (an entity named M_1_k)
    PURR_CHECK(reads(&s, "Assets/Fixture/Level.unity",
        "// From Assets/Fixture/Level.unity, as Purr's package for Unity writes it (PurrEntity)\n"
        "namespace UnityEngine.SceneContents.Fixture;\n\n"
        "prefab Level\n{\n"
        "    UnityEngine.Source { asset = 1, node = 0 };\n"
        "    entity Holder // Holder\n    {\n"
        "        UnityEngine.Source { asset = 1, node = 1 };\n"
        "        offered Transform { localPosition = float3(2, 0, 0), " IDENTITY " };\n"
        "        Link { target = Holder.Variant.Tip, self = this };\n"
        "        entity Variant // Variant\n        {\n"
        "            UnityEngine.Source { asset = 1, node = 2 };\n"
        "            offered Transform { localPosition = float3(5, 0, 0), " IDENTITY " };\n"
        "            Health { hp = 20, armor = 5 };\n"
        "            entity Arm // Arm\n            {\n"
        "                UnityEngine.Source { asset = 1, node = 3 };\n"
        "                offered Transform { localPosition = float3(1, 0, 0), " IDENTITY " };\n"
        "                Part;\n            }\n"
        "            entity Tip // Tip\n            {\n"
        "                UnityEngine.Source { asset = 1, node = 4 };\n"
        "                offered Transform { localPosition = float3(0, 2, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(2, 2, 2) };\n"
        "                Part { length = 3 };\n            }\n"
        "        }\n"
        "    }\n"
        "    entity M_1_k // M#1/k\n    {\n"
        "        UnityEngine.Source { asset = 1, node = 5 };\n"
        "        offered Transform { localPosition = float3(0, 0, 7), " IDENTITY " };\n"
        "        Part { length = 9 };\n    }\n"
        "}\n"));
    const char *holder = text_of(&s, "Assets/Fixture/Holder.prefab");
    PURR_CHECK(holder && strstr(holder, "    Link { target = Variant.Tip, self = this };\n"));
    // Each node's GameObject, for Unity to show it through: a name's own '#' and '/' with a '\' before them
    PURR_CHECK(s.map && strstr(s.map, "\"path\": \"Assets/Fixture/Level.unity\", \"scene\": true, \"nodes\": "
                                      "[\"\", \"Holder\", \"Holder/Variant\", \"Holder/Variant/Arm\", \"Holder/Variant/Visual/Tip\", "
                                      "\"M\\\\#1\\\\/k\"]"));
    unity_sources_free(&s);
}

typedef struct copying {
    const char *from, *to;
} copying;

static void copy_entry(void *user, const char *name, bool is_dir);

// Every file under `from` into `to`.
static void copy_tree(const char *from, const char *to)
{
    sys_mkdirs(to);
    copying c = {from, to};
    sys_list(from, copy_entry, &c);
}

static void copy_entry(void *user, const char *name, bool is_dir)
{
    const copying *c = user;
    char from[1024], to[1024];
    snprintf(from, sizeof from, "%s/%s", c->from, name);
    snprintf(to, sizeof to, "%s/%s", c->to, name);
    if (is_dir) {
        copy_tree(from, to);
        return;
    }
    size_t size = 0;
    char *body = sys_read_file(from, &size);
    if (body) sys_write_file(to, body, size);
    free(body);
}

// A game whose C# loads scenes (SceneManager in simulated code): every enabled scene of
// Build Settings is the match's, one without simulated objects too (its entity alone), each by its buildIndex and its
// names, with the request SceneLoads takes; a constant name or index Build Settings lacks fails the build.
static void write_text(const char *path, const char *text)
{
    PURR_REQUIRE(sys_write_file(path, text, strlen(text)));
}

PURR_TEST(unity_scene_restart_before_assets)
{
    sys_remove_tree(PURR_UNITY_SCRATCH "_empty");
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "_empty/Assets"));
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "_empty/" UNITY_CSHARP_FOLDER));
    write_text(PURR_UNITY_SCRATCH "_empty/" UNITY_CSHARP_FOLDER "Game.purr",
               "void Restart()\n{\n    UnityEngine.LoadSceneAgain(0, 0);\n}\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "_empty/Assets", NULL, 0, &s));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && strstr(declared, "void LoadSceneAgain(int offset, int mode)") &&
               strstr(declared, "SceneAsked(mut SceneLoads.Scenes scenes") && !strstr(declared, "[SceneNumber("));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH "_empty");
}

PURR_TEST(unity_scene_loads_declared)
{
    const char *root = PURR_UNITY_SCRATCH "_loads";
    sys_remove_tree(root);
    copy_tree(PURR_UNITY_FIXTURE "/..", root);
    // A scene with plain objects alone, second in Build Settings
    write_text(PURR_UNITY_SCRATCH "_loads/Assets/Fixture/Over.unity",
               "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1 &1\nGameObject:\n  m_Name: Panel\n  m_Component: []\n");
    write_text(PURR_UNITY_SCRATCH "_loads/Assets/Fixture/Over.unity.meta",
               "fileFormatVersion: 2\nguid: 5ce0ce0ce0ce0ce0ce0ce0ce0ce0ce01\nDefaultImporter:\n  userData: \n");
    write_text(PURR_UNITY_SCRATCH "_loads/ProjectSettings/EditorBuildSettings.asset",
               "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1045 &1\nEditorBuildSettings:\n  m_Scenes:\n"
               "  - enabled: 1\n    path: Assets/Fixture/Level.unity\n    guid: 7c0ecc96d1770dd498548e0f4150889b\n"
               "  - enabled: 1\n    path: Assets/Fixture/Over.unity\n    guid: 5ce0ce0ce0ce0ce0ce0ce0ce0ce0ce01\n");
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "_loads/" UNITY_CSHARP_FOLDER));
    const char *game = PURR_UNITY_SCRATCH "_loads/" UNITY_CSHARP_FOLDER "Game.purr";
    write_text(game, "void Next(int i)\n{\n    UnityEngine.LoadSceneNamed(\"Over\", 0);\n    UnityEngine.LoadSceneAt(i, 1);\n"
                     "    UnityEngine.LoadSceneNamed(\"Fixture/Level\", 0);\n    UnityEngine.LoadSceneAt(1, 2);\n"
                     "    UnityEngine.LoadSceneAgain(0, 0);\n}\n");
    const char *assets = PURR_UNITY_SCRATCH "_loads/Assets";
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_REQUIRE(declared != NULL);
    // The active scene: Build Settings' first as a player starts, the editor's opened alone
    PURR_CHECK(strstr(declared, "        scenes.Beside(2);\n        scenes.current = 2;\n        scenes.loadedAt = time.now;\n") != NULL);
    PURR_CHECK(strstr(declared, "        if (only || scenes.current == 0)\n        {\n            scenes.current = asset + 1;\n"
                                "            scenes.loadedAt = time.now;\n        }\n") != NULL);
    // ...and the time the active scene was loaded alone at, the match's (Match.timeSinceLevelLoad)
    PURR_CHECK(strstr(declared, "event(SceneRequest request) SceneAsked(mut SceneLoads.Scenes scenes, Time time)") != NULL);
    PURR_CHECK(strstr(declared, "            scenes.Opened(scene, SceneLoads.Load(scene), time.now);\n") != NULL);
    // One the editor opened, which Build Settings doesn't have, is unloaded by its name
    PURR_CHECK(strstr(declared, "request.mode == 2 && request.index < 0) scene = LoadedSceneNamed(scenes, request.name);\n") != NULL);
    // What simulated code reads of the scenes: a Scene is its asset plus one, 0 (default) none; each one's name and
    // path, and those the match has loaded
    PURR_CHECK(strstr(declared, "        if (scene == 5) return \"Over\";\n") != NULL);
    PURR_CHECK(strstr(declared, "        if (scene == 5) return \"Assets/Fixture/Over.unity\";\n") != NULL);
    PURR_CHECK(strstr(declared, "    int ActiveScene(SceneLoads.Scenes scenes)\n    {\n        return scenes.current;\n    }\n") != NULL);
    PURR_CHECK(strstr(declared, "        return scenes.loaded.Has(scene);\n") != NULL);
    PURR_CHECK(strstr(declared, "        return SceneLoaded(scenes, scene) ? scene : 0;\n") != NULL);
    PURR_CHECK(strstr(declared, "    int BuildSceneCount()\n    {\n        return 2;\n    }\n") != NULL);
    PURR_CHECK(strstr(declared, "    int LoadedSceneAt(SceneLoads.Scenes scenes, int index)\n") != NULL);
    PURR_CHECK(strstr(declared, "    int LoadedSceneNamed(SceneLoads.Scenes scenes, string name)\n") != NULL);
    // Each by its index and by its names, the plain one too (asset 4, after the four the fixture has)
    PURR_CHECK(strstr(declared, "        if (index == 0) return 2;\n") != NULL);
    PURR_CHECK(strstr(declared, "        if (index == 1) return 5;\n") != NULL);
    PURR_CHECK(strstr(declared, "        if (name == \"Over\" || name == \"Assets/Fixture/Over.unity\" || name == \"Fixture/Over\") return 5;\n") != NULL);
    PURR_CHECK(strstr(declared, "namespace UnityEngine.Scenes.Fixture\n{\n    [SceneNumber(5, \"5ce0ce0ce0ce0ce0ce0ce0ce0ce0ce01\", \"Assets/Fixture/Over.unity\")] scene Over { } // Over.unity\n}\n") != NULL);
    // Its entity alone, whose Source the runner loads the Unity scene by
    const char *over = text_of(&s, "Assets/Fixture/Over.unity");
    PURR_CHECK(over && strstr(over, "prefab Over\n{\n    UnityEngine.Source { asset = 4, node = 0 };\n}\n"));
    PURR_CHECK(s.map && strstr(s.map, "\"path\": \"Assets/Fixture/Over.unity\", \"scene\": true, \"nodes\": [\"\"]"));
    unity_sources_free(&s);

    // A name and an index Build Settings doesn't have: the build fails
    write_text(game, "void Next()\n{\n    UnityEngine.LoadSceneNamed(\"Levle\", 0);\n}\n");
    PURR_CHECK(!unity_assets_read(assets, NULL, 0, &s));
    unity_sources_free(&s);
    write_text(game, "void Next()\n{\n    UnityEngine.LoadSceneAt(2, 0);\n}\n");
    PURR_CHECK(!unity_assets_read(assets, NULL, 0, &s));
    unity_sources_free(&s);

    // A game that only reads which scenes the match has declares it all too, as it can load nothing it doesn't name
    write_text(game, "int Count(SceneLoads.Scenes scenes)\n{\n    return UnityEngine.LoadedSceneCount(scenes);\n}\n");
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && strstr(declared, "int LoadedSceneCount(SceneLoads.Scenes scenes)") && strstr(declared, "scenes.loadedAt = time.now;"));
    PURR_CHECK(declared && !strstr(declared, "SceneContainer"));
    unity_sources_free(&s);

    // One that moves an object to another scene has each scene's own objects under one the match can tell
    // (Scene.Move), and the scene's entity by its number
    write_text(game, "void Move(Entity crate, SceneLoads.Scenes scenes)\n{\n    Scene.Move(crate, UnityEngine.LoadedSceneEntity(scenes, 2));\n}\n");
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && strstr(declared, "    [SceneContainer] component SceneContainer { }\n"));
    PURR_CHECK(declared && strstr(declared, "Spawn(UnityEngine.SceneContents.Fixture.Level, UnityEngine.SceneContainer { });"));
    PURR_CHECK(declared && strstr(declared, "        return scenes.loaded[scene];\n"));
    unity_sources_free(&s);

    // A game that loads none declares none of it, nor the plain scene
    write_text(game, "void Next()\n{\n}\n");
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && !strstr(declared, "SceneRequest") && !strstr(declared, "scene Over") && !strstr(declared, "scenes.current"));
    PURR_CHECK(text_of(&s, "Assets/Fixture/Over.unity") == NULL);
    unity_sources_free(&s);
    sys_remove_tree(root);
}

// A scene the editor hasn't saved its changes to: the copy it wrote of it as it is, at Play, in the project's
// Library/Purr/unsaved, is read in its place, and changes the stamp; the scene again once the copy's gone.
PURR_TEST(unity_unsaved_scene_read_from_the_editor_copy)
{
    sys_remove_tree(PURR_UNITY_SCRATCH);
    copy_tree(PURR_UNITY_FIXTURE "/..", PURR_UNITY_SCRATCH);
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    const unsigned long long saved = unity_assets_stamp(assets);
    size_t size = 0;
    char *scene = sys_read_file(PURR_UNITY_FIXTURE "/Fixture/Level.unity", &size);
    PURR_REQUIRE(scene != NULL);
    char *nine = strstr(scene, "values: length = 9");
    PURR_REQUIRE(nine != NULL);
    nine[strlen("values: length = ")] = '4'; // The editor's unsaved change: the length 9 is 4
    const char *copy = PURR_UNITY_SCRATCH "/" UNITY_UNSAVED_FOLDER "Assets/Fixture/Level.unity";
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_UNSAVED_FOLDER "Assets/Fixture"));
    PURR_REQUIRE(sys_write_file(copy, scene, size));
    free(scene);
    PURR_CHECK(unity_assets_stamp(assets) != saved);
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    const char *level = text_of(&s, "Assets/Fixture/Level.unity");
    PURR_CHECK(level && strstr(level, "        Part { length = 4 };\n") && !strstr(level, "length = 9"));
    unity_sources_free(&s);
    PURR_REQUIRE(sys_remove(copy));
    PURR_CHECK(unity_assets_stamp(assets) == saved);
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    level = text_of(&s, "Assets/Fixture/Level.unity");
    PURR_CHECK(level && strstr(level, "        Part { length = 9 };\n"));
    unity_sources_free(&s);

    // A scene the editor never saved: its copy is the scene UnityEngine.Scenes.Untitled, Unity's path for it ""
    scene = sys_read_file(PURR_UNITY_FIXTURE "/Fixture/Level.unity", &size);
    PURR_REQUIRE(scene != NULL);
    const char *untitled = PURR_UNITY_SCRATCH "/" UNITY_UNSAVED_FOLDER UNITY_UNTITLED_SCENE;
    PURR_REQUIRE(sys_write_file(untitled, scene, size));
    PURR_CHECK(unity_assets_stamp(assets) != saved);
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    const char *contents = text_of(&s, UNITY_UNTITLED_SCENE);
    PURR_CHECK(contents && strstr(contents, "\nprefab Untitled\n{\n")
               && strstr(contents, "    entity M_1_k // M#1/k\n"));
    PURR_CHECK(s.map && strstr(s.map, "\"path\": \"\", \"scene\": true"));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && strstr(declared, "] scene Untitled { } // Untitled.unity\n}\n"));
    unity_sources_free(&s);
    // ...whose name a saved Assets/Untitled.unity takes: an error that says what to do
    PURR_REQUIRE(sys_write_file(PURR_UNITY_SCRATCH "/Assets/Untitled.unity", scene, size));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Untitled.unity.meta",
                                "fileFormatVersion: 2\nguid: 5e1f0c2a9d3b4e6f8a7b6c5d4e3f2a1b\n"));
    free(scene);
    PURR_CHECK(!unity_assets_read(assets, NULL, 0, &s));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A Transform an object's PurrEntity lists is the entity's own, Unity's placement with what the PurrEntity says of it
// over it. One it doesn't list is the GameObject's, which Unity has on every object: written `offered`, and the
// entity has it only where the game's code can reach it (compiler/src/transform_kept.inc).
PURR_TEST(unity_transform_offered_unless_the_purr_entity_lists_it)
{
#define OBJECT(id, name, children, father) \
    "--- !u!1 &" id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " id "01}\n  - component: {fileID: " id "02}\n" \
    "  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" id "01\nTransform:\n  m_GameObject: {fileID: " id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: " id ", y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
    "  m_Father: {fileID: " father "}\n"
#define ENTITY(id, components) \
    "--- !u!114 &" id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n  components:\n" components "  references: []\n"
    sys_remove_tree(PURR_UNITY_SCRATCH);
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/Assets"));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        OBJECT("1", "Gate", "\n  - {fileID: 201}\n  - {fileID: 301}", "0")
        ENTITY("1", "  - type: Part\n    values: \n")
        OBJECT("2", "Bar", " []", "101")
        ENTITY("2", "  - type: Transform\n    values: localScale = float3(2, 2, 2)\n  - type: Part\n    values: length = 4\n")
        OBJECT("3", "Latch", " []", "101")
        ENTITY("3", "  - type: Transform\n    values: \n")));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n"));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, "Assets/Gate.prefab",
        "// From Assets/Gate.prefab, as Purr's package for Unity writes it (PurrEntity)\n"
        "namespace UnityEngine.Prefabs;\n\n"
        "prefab Gate\n{\n"
        "    UnityEngine.Source { asset = 0, node = 0 };\n"
        "    offered Transform { localPosition = float3(1, 0, 0), " IDENTITY " };\n"
        "    Part;\n"
        "    entity Bar // Bar\n    {\n"
        "        UnityEngine.Source { asset = 0, node = 1 };\n"
        "        Transform { localPosition = float3(2, 0, 0), localRotation = quaternion(0, 0, 0, 1), localScale = float3(2, 2, 2) };\n"
        "        Part { length = 4 };\n    }\n"
        "    entity Latch // Latch\n    {\n"
        "        UnityEngine.Source { asset = 0, node = 2 };\n"
        "        Transform { localPosition = float3(3, 0, 0), " IDENTITY " };\n    }\n"
        "}\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef OBJECT
#undef ENTITY
}

// The game's C#, as dev.purrnet.cheetah's analyzer lowered each assembly to Library/Purr/csharp/<assembly>.purr: each file is
// a source of the game's, after the assets', named by that path, in name order; a file there changes the stamp, and
// there's one (a project whose game is its C# alone has no .purr of its own)
PURR_TEST(unity_csharp_lowered_is_the_games)
{
    sys_remove_tree(PURR_UNITY_SCRATCH);
    copy_tree(PURR_UNITY_FIXTURE "/..", PURR_UNITY_SCRATCH);
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    const unsigned long long none = unity_csharp_stamp(assets);
    PURR_CHECK(!unity_csharp_any(assets));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    const int assets_only = s.count;
    unity_sources_free(&s);

    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game.purr", "component Score\n{\n    int points;\n}\n"));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Bots.purr", "component Bot { }\n"));
    PURR_CHECK(unity_csharp_any(assets));
    const unsigned long long two = unity_csharp_stamp(assets);
    PURR_CHECK(two != none);
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    PURR_CHECK(s.count == assets_only + 2);
    if (s.count == assets_only + 2) {
        PURR_CHECK(strcmp(s.items[assets_only].path, UNITY_CSHARP_FOLDER "Bots.purr") == 0);
        PURR_CHECK(strcmp(s.items[assets_only + 1].path, UNITY_CSHARP_FOLDER "Game.purr") == 0);
        PURR_CHECK(strcmp(s.items[assets_only + 1].text, "component Score\n{\n    int points;\n}\n") == 0);
        PURR_CHECK(s.items[assets_only + 1].package == NULL);
    }
    const char *game = text_of(&s, UNITY_CSHARP_FOLDER "Game.purr");
    PURR_CHECK(game && strstr(game, "component Score"));
    unity_sources_free(&s);

    // A file of another assembly's gone
    PURR_REQUIRE(sys_remove(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Bots.purr"));
    PURR_CHECK(unity_csharp_stamp(assets) != two);
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    PURR_CHECK(s.count == assets_only + 1);
    PURR_CHECK(text_of(&s, UNITY_CSHARP_FOLDER "Bots.purr") == NULL);
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// The game's own components (dev.purrnet.cheetah.generated's, as components.json says how they're serialized), from
// tests/unity_components, written as Unity writes them: a prefab's fields of each shape (a struct holding an entity,
// a set, a char, an array, a list of structs among them), a field the component no longer has and a component the
// game no longer has, both left out; and a scene's instance of it changing fields (an element of each list, a color's
// channel, its entity to one of the scene's own, a struct's field, an entity in a list's struct, a set's item, the
// char, and its mode to a number Mode has no member of, which leaves the field at its default) and removing a
// component. A `flags enum`'s field (components.json says "flags") is the number itself where it is no one member's:
// two members together in the prefab (5), and the Inspector's Everything in the scene, which Unity saves as -1.
PURR_TEST(unity_components_as_purr_components)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_COMPONENTS_FIXTURE, NULL, 0, &s));
    const char *ship = text_of(&s, "Assets/Ship.prefab");
    PURR_REQUIRE(ship != NULL);
    // Ship.prefab's own text means the prefab by `Ship`, so its component is written by PurrGame's name for it
    PURR_CHECK(strstr(ship, "    PurrGame.Ship.Type { speed = 2.5, heading = float3(0, 0, 1), tint = Color(1, 0.5, 0, 1), title = \"Flag \\\"one\\\"\", "
                            "crew = Pilot, marks = [1, 2], stops = [float2(1, 2), float2(3, 4)], mode = Mode.Fast, fixed = true, "
                            "cargo = Hold { mass = 12, owner = Pilot }, tags = [5, 6], initial = 'A', slots = [1, 2, 3], "
                            "holds = [Hold { mass = 1, owner = default }, Hold { mass = 2, owner = this }], sides = Sides(5) };\n"
                            "    entity Pilot // Pilot\n") != NULL);
    PURR_CHECK(strstr(ship, "        Cargo { mass = 4 };\n") != NULL);
    PURR_CHECK(strstr(ship, "Removed") == NULL && strstr(ship, "gone") == NULL);
    const char *fleet = text_of(&s, "Assets/Fleet.unity");
    PURR_REQUIRE(fleet != NULL);
    PURR_CHECK(strstr(fleet, "    entity Flagship // Flagship\n    {\n") != NULL);
    PURR_CHECK(strstr(fleet, "        Ship { speed = 7, heading = float3(0, 0, 1), tint = Color(1, 1, 0, 1), title = \"Flag \\\"one\\\"\", "
                             "crew = Dock, marks = [1, 2, 9], stops = [float2(1, 2), float2(3, 8)], "
                             "extra = float2(1, 2), fixed = true, cargo = Hold { mass = 20, owner = Flagship.Pilot }, tags = [5, 7], "
                             "initial = 'B', slots = [1, 2, 3], holds = [Hold { mass = 1, owner = Dock }, Hold { mass = 2, owner = this }], "
                             "sides = Sides(-1) };\n") != NULL);
    PURR_CHECK(strstr(fleet, "Cargo") == NULL);
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && strstr(declared, "\nnamespace PurrGame.Ship\n{\n    using Type = Ship;\n}\n"));
    unity_sources_free(&s);
}

// Box3D's and Box2D's own components on PurrEntity GameObjects, baked by their packages' unity.json
// (tests/unity_physics, whose components.json is as purr writes it: no [Native] field, as Body's id, and no field
// that's read back, as Joint's force): shapes by the GameObject's scale, as Unity's colliders' sizes are (a size
// without the scale's sign, an offset with it); the packages' own fields and components left out; a part's shapes
// where its GameObject is on its body, the body above it or the one it names, in 3D and 2D; a joint naming its
// bodies; a mesh's lists; and their Purr for a Unity project, each a source of its package's.
PURR_TEST(unity_physics_components_by_their_rules)
{
    const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_PHYSICS_FIXTURE, packages, 2, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_REQUIRE(yard != NULL);
    // A floor scaled (10, 1, 10): no id or stepType, which Unity has of it
    PURR_CHECK(strstr(yard, "        Box3D.Body { type = Box3D.BodyType.Static, gravityScale = 1 };\n"
                            "        Box3D.Box { size = float3(10, 1, 10), offset = float3(0, 0.25, 0), sensor = false };\n") != NULL);
    // A ball scaled (2, 3, 1)
    PURR_CHECK(strstr(yard, "        Box3D.Sphere { radius = 1.5, offset = float3(0, 1.5, 0), sensor = false };\n") != NULL);
    // A pillar scaled (2, 1.5, 1)
    PURR_CHECK(strstr(yard, "        Box3D.Capsule { radius = 1, height = 3, offset = float3(0, 0, 0), sensor = false };\n") != NULL);
    // A mirrored box, and no CircleMade, which is Box2D's own
    PURR_CHECK(strstr(yard, "        Box3D.Box { size = float3(2, 1, 1), offset = float3(-2, 0, 0), sensor = true };\n    }\n") != NULL);
    PURR_CHECK(strstr(yard, "CircleMade") == NULL && strstr(yard, "stepType") == NULL && strstr(yard, "id = 7") == NULL);
    // A cart turned upside down about z: its wheel, scaled 2, is a part of it with no body named, its sphere where the
    // wheel puts it on the cart; its fin, turned, names the cart, its box where it is but unturned
    PURR_CHECK(strstr(yard, "            Box3D.Sphere { radius = 0.5, offset = float3(1, -0.3, 0), sensor = false };\n"
                            "            Box3D.Part { of = default };\n") != NULL);
    PURR_CHECK(strstr(yard, "            Box3D.Box { size = float3(1, 1, 1), offset = float3(0, 0.5, -1), sensor = false };\n"
                            "            Box3D.Part { of = Cart };\n") != NULL);
    // A hinge between the cart and the ball, whose force is read back, never authored
    PURR_CHECK(strstr(yard, "        Box3D.Joint { a = Cart, b = Ball, anchorA = float3(0, 1, 0) };\n"
                            "        Box3D.RevoluteJoint { enableMotor = true };\n") != NULL);
    // A ramp's mesh: its triangle as Unity has it, its scale the GameObject's
    PURR_CHECK(strstr(yard, "        Box3D.MeshCollider { vertices = [float3(0, 0, 0), float3(0, 0, 1), float3(1, 0, 0)], "
                            "indices = [0, 1, 2], scale = float3(2, 1, 1), offset = float3(0, 0, 0) };\n") != NULL);
    // A kite in 2D, turned upside down: its tail's circle where the tail puts it, in the kite's frame
    PURR_CHECK(strstr(yard, "        Box2D.Body { type = Box2D.BodyType.Dynamic, gravityScale = 0.25 };\n"
                            "        Box2D.Box { size = float2(1, 2), offset = float2(0, 0) };\n") != NULL);
    PURR_CHECK(strstr(yard, "            Box2D.Circle { radius = 0.5, offset = float2(2, 1) };\n"
                            "            Box2D.Part { of = default };\n") != NULL);
    // Its fan, a part 3 up the kite, scaled (2, 1) and turned half a turn: a polygon's and a capsule's points times
    // the scale, turned and moved into the kite's frame, which points can be; their radii by the larger scale
    PURR_CHECK(strstr(yard, "            Box2D.Polygon { points = [float2(-2, 3), float2(0, 2), float2(2, 3)], radius = 0.2 };\n"
                            "            Box2D.Capsule { a = float2(0, 3.5), b = float2(0, 2.5), radius = 0.5 };\n") != NULL);
    // A ridge mirrored in x: its chain's points mirrored, in the other order, so its sides stay its sides
    PURR_CHECK(strstr(yard, "        Box2D.Chain { points = [float2(-2, 1), float2(-1, 0), float2(0, 0)], loop = false };\n") != NULL);
    const char *glue = text_of(&s, "Library/Purr/Unity.Box3D.purr");
    PURR_CHECK(glue && strstr(glue, "    system StartAtTransform(mut Body body, Transform transform, World world, without CharacterController)\n") != NULL
               && strstr(glue, "    system PartOfTheBodyAbove(mut Part part, World world)\n") != NULL);
    glue = text_of(&s, "Library/Purr/Unity.Box2D.purr");
    PURR_CHECK(glue && strstr(glue, "    system PartOfTheBodyAbove(mut Part part, World world)\n") != NULL);
    PURR_CHECK(s.items[s.count - 1].package && strcmp(s.items[s.count - 1].package, "Box2D") == 0);
    unity_sources_free(&s);
    // With no package's rules, every field Unity has, as it has it
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_PHYSICS_FIXTURE, NULL, 0, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(yard && strstr(yard, "Box3D.Box { size = float3(1, 1, 1), offset = float3(0, 0.25, 0), sensor = false };") != NULL
               && strstr(yard, "            Box3D.Sphere { radius = 0.25, offset = float3(0, 0.1, 0), sensor = false };\n") != NULL
               && strstr(yard, "Box2D.CircleMade;") != NULL);
    unity_sources_free(&s);
}

// A folder with no prefabs or scenes of PurrEntity objects: no prefabs, and a map of no assets.
PURR_TEST(unity_assets_none_without_purr_entities)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_FIXTURE "/../MissingFolder", NULL, 0, &s));
    PURR_CHECK(s.count == 0);
    PURR_CHECK(s.map && strstr(s.map, "\"assets\": [") != NULL);
    unity_sources_free(&s);
}

// What unity_assets_read says on stderr of the project whose Assets folder is `assets`, into `said` (its line ends
// '\n' alone), and whether it read it.
static bool read_saying(const char *assets, char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    unity_sources s;
    const bool read = unity_assets_read(assets, NULL, 0, &s);
    unity_sources_free(&s);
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

// Whether `said` is `expected`, saying how it isn't.
static bool says(const char *said, const char *expected)
{
    if (strcmp(said, expected) == 0) return true;
    printf("    said:\n%s\n    not:\n%s\n", said, expected);
    return false;
}

PURR_TEST(unity_scene_recreated_at_build_path)
{
    const char *root = PURR_UNITY_SCRATCH "_recreated";
    const char *assets = PURR_UNITY_SCRATCH "_recreated/Assets";
    sys_remove_tree(root);
    copy_tree(PURR_UNITY_FIXTURE "/..", root);
    // Recreating Level leaves the same path in the build list but gives the scene a new identity.
    write_text(PURR_UNITY_SCRATCH "_recreated/Assets/Fixture/Level.unity.meta",
               "fileFormatVersion: 2\nguid: 5ce0ce0ce0ce0ce0ce0ce0ce0ce0ce01\n");
    char said[1024];
    PURR_CHECK(!read_saying(assets, said, sizeof said));
    PURR_CHECK(strstr(said, "Assets/Fixture/Level.unity") && strstr(said, "GUID") && strstr(said, "add it again"));

    write_text(PURR_UNITY_SCRATCH "_recreated/ProjectSettings/EditorBuildSettings.asset",
               "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1045 &1\nEditorBuildSettings:\n  m_Scenes:\n"
               "  - enabled: 0\n    path: Assets/Fixture/Level.unity\n    guid: 7c0ecc96d1770dd498548e0f4150889b\n"
               "  - enabled: 1\n    path: Assets/Fixture/Level.unity\n    guid: 5ce0ce0ce0ce0ce0ce0ce0ce0ce0ce01\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && strstr(declared, "        scenes.Beside(2);\n") && strstr(declared, "[SceneNumber(2, \"5ce0ce0ce0ce0ce0ce0ce0ce0ce0ce01\", \"Assets/Fixture/Level.unity\")] scene Level { }"));
    unity_sources_free(&s);
    sys_remove_tree(root);
}

#define IDENTITIES PURR_UNITY_IDENTITIES_FIXTURE "/project"
#define AT_ORIGIN "offered Transform { localPosition = float3(0, 0, 0), " IDENTITY " };\n"

// Whether the bake's text of `path` is what tests/unity_identities/expected has for it (the path and ".txt"), saying
// how it isn't. With PURR_UNITY_EXPECTED_UPDATE in the environment the file is written from the bake's text instead,
// for its difference to be read through before it's kept.
static bool reads_as_expected(const unity_sources *s, const char *path)
{
    char file[512];
    snprintf(file, sizeof file, PURR_UNITY_IDENTITIES_FIXTURE "/expected/%s.txt", path);
    const char *got = text_of(s, path);
    if (got && getenv("PURR_UNITY_EXPECTED_UPDATE")) return sys_write_text(file, got);
    char *expected = sys_read_file(file, NULL);
    const bool same = reads_whole(s, path, expected ? expected : "(no file of what is expected)");
    free(expected);
    return same;
}

// Whether `text` has `part` in it, saying so where it hasn't.
static bool has(const char *text, const char *part)
{
    if (text && strstr(text, part)) return true;
    printf("    no '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

// Whether an asset's text declares the prefab of that name, in that namespace
static bool declares(const char *text, const char *space, const char *prefab)
{
    char head[200], name[200];
    snprintf(head, sizeof head, "namespace %s;\n\n[Numbered(\"UnityEngine.Source\", ", space);
    snprintf(name, sizeof name, ")]\nprefab %s\n{\n", prefab);
    return has(text, head) && has(text, name);
}

// The game's simulated classes, from C# to what the bake writes (tests/unity_identities/project). The classes are the
// project's own C# (Assets/Scripts, Assets/Refs, a package's Runtime); their facts and Purr in Library/Purr/csharp are
// what the lowering writes of that C#, byte for byte (compiler/cli/tests/unity_csharp_test.cmake lowers it again and
// compares; Refs' are written by hand, as Assets/Refs/Links.cs says); and the prefabs and scenes are the files Unity
// 6000.6.3f1 saved from that C# (MakeFixture.cs.txt beside the project made them). An object with a class is an entity
// with no PurrEntity beside it, and the class's fields Unity serializes that are the simulation's state are the
// component's values.
//
// Unit has a field of every form, each read into the type the lowering gives it: numbers, a char, texts of each kind
// (empty, quoted, of several lines, escaped, long, and one ending in a line break, whose closing quote Unity writes at
// its line's start), enums (one stored in a byte, one in a ushort, and a [Flags] one holding two members at once,
// which is the number itself: Game.Sides(5)), Unity's vectors on one line and Unity.Mathematics' over several, a
// quaternion of its under `value`, a Rect, Unity's matrix by its e<row><column> and Unity.Mathematics' by their
// columns, vectors of doubles, a struct, one holding a struct and a list, lists as hex with the letter that says their
// elements' size (bytes, two bytes for a char and the ushort's enum, four, eight for a long) and as items, and a list
// of matrices. A field Unity has no value of, one it doesn't serialize (an Entity, a set, a private one), a [Local]
// one and one of Unity's alone are left out, as is a script that is no simulated class (Plain's, so Plain is no
// entity; Deep, under it, is one at Plain's placement). Other has two simulated classes, one from a package's
// assembly, whose shapes are numbered from its own first; the root a generated component beside its class, and Links,
// whose references to a GameObject, a Transform and a component are each the entity of the object it is on. Deep's
// script is Pair, its file's class. (Pair.cs held a class before Pair and one inside it, to show the bake takes the
// file's own: the lowering refuses both now, PCS0526, so only the faults project's facts, kept by hand, name such.)
//
// A class in a C# namespace has its namespace in its Purr name, which nothing hides. One in none has a plain name,
// which a prefab's text means the prefab by where a prefab has it: Health in Sub, beside Health.prefab, and Renamed in
// Renamed.prefab are written by the names PurrGame gives them, which the declarations have, in name order.
// Enemy.prefab's Health is plain: Sub's prefab Health is not above it. Game/Enemy.prefab is Game.Enemy's namesake to
// the letter, its namespace UnityEngine.Prefabs.Game, and its Game.Enemy is still the class.
PURR_TEST(unity_simulated_classes_as_components)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(IDENTITIES "/Assets", NULL, 0, &s));
    PURR_CHECK(s.count == 13); // UnityEngine.Source's declaration, the nine assets with an entity, three assemblies' Purr
    PURR_CHECK(text_of(&s, "Assets/Decor.prefab") == NULL); // A script of the game's that is no simulated class
    static const char *const assets[] = {"Assets/Unit.prefab", "Assets/Enemy.prefab", "Assets/Game/Enemy.prefab",
                                         "Assets/Sub/Guard.prefab", "Assets/Sub/Health.prefab"};
    for (size_t i = 0; i < sizeof assets / sizeof assets[0]; i++) PURR_CHECK(reads_as_expected(&s, assets[i]));
    const char *unit = text_of(&s, "Assets/Unit.prefab");
    PURR_CHECK(has(unit, "    Game.Unit { aBool = true, anInt = -42, aLong = 9007199254740993, aFloat = 0.1, "
                         "aDouble = 0.33333333333333331d, bigDouble = 1.2345678901234567e+300d, wholeDouble = -3d, aChar = 'x', "));
    PURR_CHECK(has(unit, "fifteen sixteen seventeen\\n\", anEnum = Game.Kind.Second, aSmall = Game.Small.High, "
                         "aWide = Game.Wide.Far, sides = Game.Sides(5), aVector2 = float2(1.5, -2), "));
    PURR_CHECK(has(unit, ", anInt4 = int4(1, -2, 3, -4), aDouble2 = double2(0.10000000000000001d, -2d), "
                         "aDouble3 = double3(1d, 2.5d, 0.33333333333333331d), aDouble4 = double4(1d, 2d, 3d, 4d), "));
    PURR_CHECK(has(unit, ", area = Rect(1, 2, 3, 4.5), "
                         "matrix = float4x4(0, 1, 2, 3, 10, 11, 12, 13, 20, 21, 22, 23, 30, 31, 32, 33), "
                         "matrix2 = float2x2(float2(0, 10), float2(1, 11)), "
                         "matrix3 = float3x3(float3(0, 10, 20), float3(1, 11, 21), float3(2, 12, 22)), "
                         "matrix4 = float4x4(float4(0, 10, 20, 30), float4(1, 11, 21, 31), float4(2, 12, 22, 32), float4(3, 13, 23, 33)), "
                         "doubleMatrix2 = double2x2(double2(0.10000000000000001d, 10d), double2(1d, 11d)), "));
    PURR_CHECK(has(unit, ", aCrate = Game.Crate { first = Game.Item { count = 7, at = float3(8, 9, 10) }, counts = [4, 5], "
                         "kind = Game.Kind.Second }, anIntList = [1, 2, 3], anIntArray = [7, 8, 9], "));
    PURR_CHECK(has(unit, ", enums = [Game.Kind.First, Game.Kind.Second], smalls = [Game.Small.Mid, Game.Small.High, Game.Small.Low], "
                         "wides = [Game.Wide.Far, Game.Wide.Near], manySides = [Game.Sides.Left, Game.Sides(3)], "
                         "bools = [true, false, true], bytes = [0, 1, 127, 128, 254, 255], longs = [1, -1, 9007199254740993], "
                         "chars = ['a', '\xC3\xA9', '\xE2\x98\x83'], emptyList = [], "));
    PURR_CHECK(has(unit, ", privateSerialized = 11, AutoProperty = 12 };\n"));
    PURR_CHECK(has(unit, "    Game.Links { childObject = Child, aTransform = Child.GrandChild, otherComponent = Other, "
                         "objects = [Child, default, Deep], nullObject = default };\n"));
    PURR_CHECK(has(unit, "        Units.Turret { aim = float3(0, 0, 1), range = 12.5, loud = true };\n"));
    static const char *const left_out[] = {"anEntity", "aSet", "hidden", "view", "skin"};
    for (size_t i = 0; unit && i < sizeof left_out / sizeof left_out[0]; i++) PURR_CHECK(!strstr(unit, left_out[i]));
    const char *guard = text_of(&s, "Assets/Sub/Guard.prefab");
    PURR_CHECK(has(guard, "    Game.Enemy { speed = 4, kind = Game.Kind.First };\n    PurrGame.Health.Type { hp = 8 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Enemy.prefab"), "    Game.Enemy { speed = 2.5, kind = Game.Kind.First };\n    Health { hp = 30 };\n"));
    const char *namesake = text_of(&s, "Assets/Game/Enemy.prefab");
    PURR_CHECK(declares(namesake, "UnityEngine.Prefabs.Game", "Enemy"));
    PURR_CHECK(has(namesake, "    Game.Enemy { speed = 6, kind = Game.Kind.None };\n    Health { hp = 3 };\n"));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    static const char shared[] =
        "\n// The game's types that share a name with one of Unity's prefabs or scenes, or with one of the build's own: an\n"
        "// asset's text means that one by the name, and writes the game's by its name here\n"
        "namespace PurrGame.Health\n{\n    using Type = Health;\n}\n"
        "namespace PurrGame.Renamed\n{\n    using Type = Renamed;\n}\n";
    PURR_CHECK(has(declared, shared));
    // Each node's GameObject, which a message about an object names it by
    PURR_CHECK(s.map && strstr(s.map, "\"path\": \"Assets/Unit.prefab\", \"scene\": false, "
                                      "\"nodes\": [\"\", \"Child\", \"Child/GrandChild\", \"Other\", \"Plain/Deep\"]"));
    // The classes' own Purr, each assembly's a source of the game's
    PURR_CHECK(has(text_of(&s, UNITY_CSHARP_FOLDER "Units.purr"), "component Turret\n"));
    PURR_CHECK(has(text_of(&s, UNITY_CSHARP_FOLDER "Assembly-CSharp.purr"), "    component Unit\n"));
    PURR_CHECK(has(text_of(&s, UNITY_CSHARP_FOLDER "Refs.purr"), "    component Links\n"));
    unity_sources_free(&s);
}

// A prefab's text from its entity on, with no asset number: what two files of one object have alike
static char *entity_text(const char *text)
{
    const char *from = text ? strstr(text, "\nprefab ") : NULL;
    if (!from) return NULL;
    char *out = malloc(strlen(from) + 1);
    if (!out) abort();
    size_t n = 0;
    for (const char *c = from; *c; c++) {
        out[n++] = *c;
        if (strncmp(c, "asset = ", 8) != 0) continue;
        memcpy(out + n, c + 1, 7);
        n += 7;
        c += 7;
        while (c[1] >= '0' && c[1] <= '9') c++;
    }
    out[n] = '\0';
    return out;
}

// The same Unit as Unity 6000.0.85f2 saved it (Assets/Older/Unit.prefab): that editor ends no list of numbers with a
// letter, so each list's elements are of the size its type says, an enum's by what its facts say C# stores it in
// (`smalls: 01c800` is three of a byte's enum, `wides: 409c0000` two of a ushort's, `chars: 6100e9000326` three
// chars). Its entity is the one 6000.6's file has, value for value.
PURR_TEST(unity_simulated_classes_as_an_older_editor_saved_them)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(IDENTITIES "/Assets", NULL, 0, &s));
    PURR_CHECK(reads_as_expected(&s, "Assets/Older/Unit.prefab"));
    PURR_CHECK(declares(text_of(&s, "Assets/Older/Unit.prefab"), "UnityEngine.Prefabs.Older", "Unit"));
    char *older = entity_text(text_of(&s, "Assets/Older/Unit.prefab")), *newer = entity_text(text_of(&s, "Assets/Unit.prefab"));
    PURR_CHECK(older && newer && says(older, newer));
    free(older);
    free(newer);
    unity_sources_free(&s);
}

// A scene of that project. The Enemy prefab is in it twice: the first renamed, its classes' values changed there (one
// a reference, to the second one's Enemy), its Decoy's Health removed there, so the Decoy is no entity in the scene,
// and a package's simulated class added to it there; the second as the prefab has it. The scene's own Spawner names
// the first one's Enemy component, which the scene has as a stripped document: the entity of the object it is on. And
// the Unit prefab is in it once, with changes Unity saved by their property paths: an enum, one part of a Rect and of
// a matrix (the rest are the prefab's), an element of a list Unity wrote as hex and of one whose elements are a
// byte's enum, and a field of a struct in a struct.
PURR_TEST(unity_simulated_classes_through_a_prefab_in_a_scene)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(IDENTITIES "/Assets", NULL, 0, &s));
    PURR_CHECK(reads_as_expected(&s, "Assets/Level.unity"));
    const char *level = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(declares(level, "UnityEngine.SceneContents", "Level"));
    PURR_CHECK(has(level, "        Game.Spawner { target = Grunt, home = Base };\n"));
    PURR_CHECK(has(level,
        "    entity Grunt // Grunt\n    {\n"
        "        UnityEngine.Source { asset = 2, node = 3 };\n"
        "        offered Transform { localPosition = float3(3, 0, 0), " IDENTITY " };\n"
        "        Game.Enemy { speed = 9, kind = Game.Kind.First };\n"
        "        Health { hp = 45 };\n"
        "        Game.Aim { target = Enemy };\n"
        "        Units.Turret { aim = float3(1, 0, 0), range = 3, loud = false };\n    }\n"
        "    entity Enemy // Enemy\n    {\n"
        "        UnityEngine.Source { asset = 2, node = 4 };\n"
        "        offered Transform { localPosition = float3(-3, 0, 0), " IDENTITY " };\n"
        "        Game.Enemy { speed = 2.5, kind = Game.Kind.First };\n"
        "        Health { hp = 30 };\n"
        "        Game.Aim { target = default };\n"
        "        entity Decoy // Decoy\n        {\n"));
    PURR_CHECK(has(level, "    entity Placed // Placed\n    {\n"
                          "        UnityEngine.Source { asset = 2, node = 6 };\n"
                          "        offered Transform { localPosition = float3(0, 0, 4), " IDENTITY " };\n"
                          "        Game.Unit { aBool = true, "));
    PURR_CHECK(has(level, " aWide = Game.Wide.Far, sides = Game.Sides.Right, aVector2 = "));
    PURR_CHECK(has(level, ", area = Rect(1, 2, 30, 4.5), "));
    PURR_CHECK(has(level, ", matrix2 = float2x2(float2(0, 10), float2(1, 110)), "));
    PURR_CHECK(has(level, ", aCrate = Game.Crate { first = Game.Item { count = 70, at = float3(8, 9, 10) }, counts = [4, 5], "
                          "kind = Game.Kind.Second }, anIntList = [1, 20, 3], "));
    PURR_CHECK(has(level, ", smalls = [Game.Small.High, Game.Small.High, Game.Small.Low], "));
    PURR_CHECK(has(level, "        Game.Links { childObject = Placed.Child, aTransform = Placed.Child.GrandChild, "
                          "otherComponent = Placed.Other, objects = [Placed.Child, default, Placed.Deep], nullObject = default };\n"));
    PURR_CHECK(s.map && strstr(s.map, "\"path\": \"Assets/Level.unity\", \"scene\": true, "
                                      "\"nodes\": [\"\", \"Spawner\", \"Base\", \"Grunt\", \"Enemy\", \"Enemy/Decoy\", \"Placed\", "
                                      "\"Placed/Child\", \"Placed/Child/GrandChild\", \"Placed/Other\", \"Placed/Plain/Deep\"]"));
    unity_sources_free(&s);
}

// The objects at the top of a scene that the match can have without the scene, by their numbers in the map: those of a
// class whose code moves its objects to another scene (the facts' `movesScene`), and those of one that keeps its own. Not
// one under another, which goes where that one does, nor a prefab's, which every machine has.
PURR_TEST(unity_objects_that_outlive_their_scene)
{
    const char *root = PURR_UNITY_SCRATCH "_carried", *facts = PURR_UNITY_SCRATCH "_carried/Library/Purr/csharp/Assembly-CSharp.identities.json";
    static const char *const says[] = {"\"movesScene\": true,", "\"keeps\": { \"file\": \"Assets/Scripts/Enemy.cs\", \"line\": 13 },",
                                       "\"taken\": true,"}; // (one anywhere in its scene, as another object takes it)
    for (int k = 0; k < 3; k++) {
        sys_remove_tree(root);
        copy_tree(IDENTITIES, root);
        size_t size = 0;
        char *was = sys_read_file(facts, &size), *at = was ? strstr(was, k < 2 ? "\"name\": \"Game.Enemy\"" : "\"name\": \"Health\"") : NULL;
        PURR_REQUIRE(at);
        const size_t room = size + strlen(says[k]) + 1;
        char *now = malloc(room);
        PURR_REQUIRE(now);
        snprintf(now, room, "%.*s%s%s", (int)(at - was), was, says[k], at);
        write_text(facts, now);
        free(was);
        free(now);
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "_carried/Assets", NULL, 0, &s));
        PURR_CHECK(s.map && strstr(s.map, k < 2 ? "\"Placed/Other\", \"Placed/Plain/Deep\"], \"carried\": [3, 4]}"
                                                 : "\"Placed/Other\", \"Placed/Plain/Deep\"], \"carried\": [2, 3, 4, 5, 7, 8, 9]}"));
        const char *first = s.map ? strstr(s.map, "\"carried\"") : NULL;
        PURR_CHECK(first && !strstr(first + 1, "\"carried\""));
        unity_sources_free(&s);
    }
    sys_remove_tree(root);
}

// Fields renamed since Unity saved them ([FormerlySerializedAs], which the facts have as `formerly`, a class's field's
// and a struct's alike). Renamed.prefab and Renames.unity were saved while the class was as Renamed.v1.cs.txt has it:
// `oldName` (now `newName`, the second of its two former names), `pace` (now `speed`), a struct's `was` (now `now`),
// and the list `trail` (now `steps`). The prefab's values are read under the old names, and so are the changes the
// scene's first instance makes, each property path's every part by the name it had: `oldName`, `pace`, `step.was`
// and `trail.Array.data[1].was`. Unity 6000.0.85f2 and 6000.6.3f1 both load the scene with these values. `added`, a
// field the class didn't have then, is in no file: it starts at what its C# gives it.
PURR_TEST(unity_simulated_classes_fields_saved_under_former_names)
{
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(IDENTITIES "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, "Assets/Renamed.prefab",
        "// From Assets/Renamed.prefab, as Purr's package for Unity writes it (PurrEntity)\n"
        "namespace UnityEngine.Prefabs;\n\n"
        "prefab Renamed\n{\n"
        "    UnityEngine.Source { asset = 4, node = 0 };\n"
        "    " AT_ORIGIN
        "    PurrGame.Renamed.Type { newName = 5, speed = 2.5, step = Step { now = 2, kept = 3 }, "
        "steps = [Step { now = 4, kept = 5 }, Step { now = 6, kept = 7 }] };\n"
        "}\n"));
    PURR_CHECK(reads(&s, "Assets/Renames.unity",
        "// From Assets/Renames.unity, as Purr's package for Unity writes it (PurrEntity)\n"
        "namespace UnityEngine.SceneContents;\n\n"
        "prefab Renames\n{\n"
        "    UnityEngine.Source { asset = 5, node = 0 };\n"
        "    entity Changed // Changed\n    {\n"
        "        UnityEngine.Source { asset = 5, node = 1 };\n"
        "        " AT_ORIGIN
        "        Renamed { newName = 9, speed = 3.5, step = Step { now = 8, kept = 3 }, "
        "steps = [Step { now = 4, kept = 5 }, Step { now = 10, kept = 7 }] };\n    }\n"
        "    entity Renamed // Renamed\n    {\n"
        "        UnityEngine.Source { asset = 5, node = 2 };\n"
        "        offered Transform { localPosition = float3(2, 0, 0), " IDENTITY " };\n"
        "        Renamed { newName = 5, speed = 2.5, step = Step { now = 2, kept = 3 }, "
        "steps = [Step { now = 4, kept = 5 }, Step { now = 6, kept = 7 }] };\n    }\n"
        "}\n"));
    unity_sources_free(&s);
}

#define NEEDS_HEALTH " has Game.Enemy, which needs Health on the same object. Add Health to it"
#define OR_SAVE ", or open and save the prefab in Unity to add it\n"
#define NO_OBJECT_HAS_SIDEKICK ". Game.Sidekick is in Assets/Scripts/Enemy.cs, which isn't named after it, so Unity " \
                               "can't add it to objects. Move Game.Sidekick to its own file, named after it\n"

// What's wrong with an object's simulated classes (tests/unity_identities/faults, each asset wrong one way; its
// classes' facts are as the lowering wrote them of its C# before it refused three of these faults itself, at the C#
// line: PCS0526 and PCS0300, which purr_cli_unity_csharp holds; kept by hand since, as Refs' are), each said once, at the asset that makes it
// so, with the object as its name and its path in the asset as the map's nodes have it (JSON text, "" a prefab's
// root): a class without one it needs on its object (Transform, which every entity has, is never missing; an inactive
// object is no entity's); a needed class no object can have, as it isn't the class its file is named after, or is
// declared inside another class; a text with a tab; a value of a type the build has no reading of
// (Unity.Mathematics' bool3, which the lowering passed on once), with what to use in its place, and a list whose digits
// aren't its elements'; two of one class on an object; a
// reference to an object that hasn't the class the field is of, alone and in a list; a reference the prefab's text
// can't write, to an object saved off, which is in no match, and to a prefab, in a field the code reads as an entity (a field the
// code makes entities from takes a prefab: unity_simulated_class_prefab_field_is_the_prefabs_name).
// Nothing is said of Gun's reference to its prefab's root, which the text writes as `this.root`. The scene says what it adds: its own Guard, a second Health it gives Twice's root,
// the Health it takes from Good, and the Odd it takes from Trio (beside the Health Trio's prefab said it lacks), and
// not what Lone's, Twice's and Trio's prefabs said of themselves. Nothing is said of Good.prefab, which has what it
// needs, nor of Odd's mode, a number its enum has no member of: the field holds the number.
PURR_TEST(unity_simulated_classes_faults_name_the_object)
{
    char said[16384];
    PURR_CHECK(!read_saying(PURR_UNITY_IDENTITIES_FIXTURE "/faults/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Lone.prefab: error: Lone (\"\")" NEEDS_HEALTH OR_SAVE
        "Assets/Lone.prefab: error: Arm (\"Body/Arm\")" NEEDS_HEALTH OR_SAVE
        "Assets/Odd.prefab: error: Odd (\"\")'s Odd.note contains a tab (character 9), which simulated text can't "
        "hold. Remove it\n"
        "Assets/Odd.prefab: error: Part (\"Part\") sets Odd.flags, but the build can't read a Unity.Mathematics.bool3 "
        "from Unity's files yet. Use three bool fields instead, or keep the field out of the simulation\n"
        "Assets/Odd.prefab: error: Tinted (\"Part/Tinted\")'s Odd.codes is a list saved as '0100000000000000x', which "
        "doesn't match the field's type. Open the file in Unity and save it again\n"
        "Assets/Refs.prefab: error: Nest (\"Nest\")'s Game.Spawner.spawns is set to the prefab Assets/Good.prefab, "
        "but the code never instantiates it. Set it to an object in this prefab, or use `Instantiate(field)` in the "
        "code\n"
        "Assets/Squad.prefab: error: Squad (\"\") has Squad, which needs Game.Sidekick on the same object" NO_OBJECT_HAS_SIDEKICK
        "Assets/Squad.prefab: error: Squad (\"\") has Squad, which needs Game.Inner on the same object. Game.Inner is "
        "inside another class, Game.Enemy, so Unity can't add it to objects. Move Game.Inner to its own file, named "
        "after it\n"
        "Assets/Trio.prefab: error: Trio (\"\") has Trio, which needs Health on the same object. Add Health to it"
        OR_SAVE
        "Assets/Twice.prefab: error: Head (\"Body/Head\") has two Health components. An object can have only one, so "
        "remove one of them\n"
        "Assets/Wrong.prefab: error: Wrong (\"\")'s Game.Spawner.target is set to Door, which has no Game.Enemy. Add "
        "Game.Enemy to Door, or set the field to an object that has it\n"
        "Assets/Wrong.prefab: error: Wrong (\"\")'s Game.Spawner.others is set to Door, which has no Game.Enemy. Add "
        "Game.Enemy to Door, or set the field to an object that has it\n"
        "Assets/Wrong.prefab: error: Wrong (\"\")'s Game.Spawner.buddy is set to Foe, which has no Game.Sidekick" NO_OBJECT_HAS_SIDEKICK
        "Assets/Yard.unity: error: Guard (\"Camp/Guard\")" NEEDS_HEALTH "\nAssets/Yard.unity: error: Twice "
        "(\"Twice\") has two Health components. An object can have only one, so remove one of them\n"
        "Assets/Yard.unity: error: Good (\"Good\")" NEEDS_HEALTH "\nAssets/Yard.unity: error: Trio (\"Trio\") has "
        "Trio, which needs Odd on the same object. Add Odd to it\n"));
}

// A project of one simulated class, `name`, in the prefab of that name, with its facts as `facts` and, with `meta`,
// its script's .meta. Its one field's value is `value`, as Unity's YAML would have it after `size:`.
static void valued_project(const char *name, const char *facts, const bool meta, const char *value)
{
    char path[512], prefab[1024];
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    snprintf(path, sizeof path, PURR_UNITY_SCRATCH "/Assets/Scripts/%s.cs.meta", name);
    if (meta) sys_write_text(path, "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    snprintf(prefab, sizeof prefab,
        "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  m_Name: %s\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  size: %s\n", name, value);
    snprintf(path, sizeof path, PURR_UNITY_SCRATCH "/Assets/%s.prefab", name);
    sys_write_text(path, prefab);
    snprintf(path, sizeof path, PURR_UNITY_SCRATCH "/Assets/%s.prefab.meta", name);
    sys_write_text(path, "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
}

static void class_project(const char *name, const char *facts, const bool meta)
{
    valued_project(name, facts, meta, "4");
}

static void thing_project(const char *facts, const bool meta)
{
    class_project("Thing", facts, meta);
}

// Facts of one class, `name` (its C# class `class_name`), in `file`, with one field, `size`, of shape `shape`
#define FACTS(name, class_name, file, shape) \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"" name "\", " \
    "\"class\": \"" class_name "\", \"file\": \"" file "\", \"line\": 4, \"fields\": [{\"name\": \"size\", " \
    "\"key\": \"size\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"lowered\": true, " \
    "\"shape\": 0, \"default\": \"1\"}], \"requires\": [], \"methods\": [], \"commands\": []}], " \
    "\"shapes\": [" shape "], \"enums\": []}\n"
#define AN_INT "{\"form\": \"number\", \"type\": \"int\"}"
#define CLASS(name, file) FACTS(name, "Game." name, file, AN_INT)
#define THING(file) CLASS("Thing", file)

// The facts themselves: read where they're as this purr reads them and the class's script has its .meta; else an
// error that says what to do, at the file, or at the class's own line of C#: facts of another version, a file that
// isn't facts, a class in a file that isn't named after it (which Unity may save as another class's script, or not at
// all), a class declared inside another (which Unity gives no script whatever its file is called), and a script with
// no .meta, so no GUID objects would name it by.
PURR_TEST(unity_simulated_classes_facts_that_cannot_be_used)
{
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    char said[2048];
    thing_project(THING("Assets/Scripts/Thing.cs"), true);
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    const char *thing = text_of(&s, "Assets/Thing.prefab");
    PURR_CHECK(thing && strstr(thing, "    PurrGame.Thing.Type { size = 4 };\n"));
    unity_sources_free(&s);

    char *newer = sys_read_file(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, NULL);
    PURR_REQUIRE(newer != NULL && strstr(newer, "\"version\": 1") != NULL);
    strstr(newer, "\"version\": 1")[strlen("\"version\": ")] = '2';
    thing_project(newer, true);
    free(newer);
    PURR_CHECK(!read_saying(assets, said, sizeof said));
    PURR_CHECK(says(said, UNITY_CSHARP_FOLDER "Game.identities.json: error: this file is version 2, but this purr "
                          "reads version 1. Update purr and the project's package so their versions match\n"));

    thing_project("component Thing { }\n", true);
    PURR_CHECK(!read_saying(assets, said, sizeof said));
    PURR_CHECK(says(said, UNITY_CSHARP_FOLDER "Game.identities.json: error: this file has no valid list of simulated "
                          "classes (JSON \"identities\"). Recompile the project's C# in Unity\n"));

    thing_project(THING("Assets/Scripts/Things.cs"), true);
    PURR_CHECK(!read_saying(assets, said, sizeof said));
    PURR_CHECK(says(said, "Assets/Scripts/Things.cs:4: error: Thing is in a file that isn't named after it, so Unity "
                          "can't add it to objects. Move Thing to its own file, named after it\n"));

    thing_project(FACTS("Thing", "Game.Outer+Mid+Thing", "Assets/Scripts/Thing.cs", AN_INT), true);
    PURR_CHECK(!read_saying(assets, said, sizeof said));
    PURR_CHECK(says(said, "Assets/Scripts/Thing.cs:4: error: Thing is inside another class, Game.Outer.Mid, so Unity "
                          "can't add it to objects. Move Thing to its own file, named after it\n"));

    thing_project(THING("Assets/Scripts/Thing.cs"), false);
    PURR_CHECK(!read_saying(assets, said, sizeof said));
    PURR_CHECK(says(said, "Assets/Scripts/Thing.cs:4: error: Thing's file has no .meta with a GUID. Open the project "
                          "in Unity to create it, then build again\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A class's script is found where the facts say its file is, which is as Unity names the file to the compiler (Unity
// 6000.0.85f2 and 6000.6.3f1, each of the four ways): from the project's folder for a script under Assets, for one of
// a package in the project's Packages, and for one of a package Unity fetched, in Library/PackageCache (of another hash
// than the facts' too, where the package was updated and Unity had nothing to compile again); and by its
// whole path for one of a package in a folder outside the project.
PURR_TEST(unity_simulated_class_script_found_where_unity_names_it)
{
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    static const char meta[] = "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n";
    static const struct { const char *file, *folder, *facts; } places[] = {
        {"Packages/com.game.units/Runtime/Thing.cs", PURR_UNITY_SCRATCH "/Packages/com.game.units/Runtime",
         THING("Packages/com.game.units/Runtime/Thing.cs")},
        {"Library/PackageCache/com.game.cached@eb89172baa8a/Runtime/Thing.cs",
         PURR_UNITY_SCRATCH "/Library/PackageCache/com.game.cached@eb89172baa8a/Runtime",
         THING("Library/PackageCache/com.game.cached@eb89172baa8a/Runtime/Thing.cs")},
        {"another version's folder in Library/PackageCache", PURR_UNITY_SCRATCH "/Library/PackageCache/com.game.cached@0c5aa1f7d2e3/Runtime",
         THING("Library/PackageCache/com.game.cached@eb89172baa8a/Runtime/Thing.cs")},
        {"the whole path", PURR_UNITY_SCRATCH "_outside/Runtime", THING(PURR_UNITY_SCRATCH "_outside/Runtime/Thing.cs")},
    };
    for (size_t i = 0; i < sizeof places / sizeof places[0]; i++) {
        char path[512];
        thing_project(places[i].facts, false);
        sys_remove_tree(PURR_UNITY_SCRATCH "_outside");
        sys_mkdirs(places[i].folder);
        snprintf(path, sizeof path, "%s/Thing.cs.meta", places[i].folder);
        PURR_REQUIRE(sys_write_text(path, meta));
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
        if (!has(text_of(&s, "Assets/Thing.prefab"), "    PurrGame.Thing.Type { size = 4 };\n")) {
            printf("    for a script at %s\n", places[i].file);
            PURR_CHECK(false);
        }
        unity_sources_free(&s);
    }
    sys_remove_tree(PURR_UNITY_SCRATCH "_outside");
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A value of a C# type the bake has no reading of is an error that names the type, and what to use in its place where
// one thing plainly is. The lowering gives none of UnityEngine's four here a Purr type today (PCS0300), so these facts
// are written by hand, as it would write them: a literal of the type. (A LayerMask is read: its form is `layers`.)
PURR_TEST(unity_simulated_class_value_of_a_type_with_no_reading)
{
    static const struct { const char *facts, *type, *use; } types[] = {
#define OF_TYPE(cs, use) {FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs", "{\"form\": \"literal\", \"type\": \"int\", \"cs\": \"" cs "\"}"), cs, use}
        OF_TYPE("UnityEngine.Color32", "a Color"),
        OF_TYPE("UnityEngine.Bounds", "two Vector3 fields (its center and its size)"),
        OF_TYPE("UnityEngine.RectInt", "two Vector2Int fields (its position and its size)"),
        OF_TYPE("UnityEngine.BoundsInt", "two Vector3Int fields (its position and its size)"),
        OF_TYPE("Unity.Mathematics.bool2", "two bool fields"),
        OF_TYPE("Unity.Mathematics.bool4", "four bool fields"),
        OF_TYPE("UnityEngine.Hash128", "a supported type"),
#undef OF_TYPE
    };
    for (size_t i = 0; i < sizeof types / sizeof types[0]; i++) {
        char said[1024], expected[1024];
        thing_project(types[i].facts, true);
        PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
        snprintf(expected, sizeof expected,
                 "Assets/Thing.prefab: error: Thing (\"\") sets Thing.size, but the build can't read a %s from "
                 "Unity's files yet. Use %s instead, or keep the field out of the simulation\n",
                 types[i].type, types[i].use);
        PURR_CHECK(says(said, expected));
    }
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A list of numbers Unity wrote as hex is its elements' only where the digits' letter (Unity 6000.6's) says the size
// the elements' type has: an int's list ending in a long's letter, a byte's or a short's is no list of ints, nor are
// digits that aren't whole elements. Read: one ending in an int's or a uint's letter, or in none.
PURR_TEST(unity_simulated_class_list_by_its_digits_letter)
{
    static const char facts[] = FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs",
                                      "{\"form\": \"list\", \"type\": \"List<int>\", \"element\": 1}, " AN_INT);
    static const struct { const char *digits, *read; } lists[] = {
        {"0100000002000000i", "[1, 2]"}, {"01000000ffffffffu", "[1, -1]"}, {"0100000002000000", "[1, 2]"},
        {"0100000002000000l", NULL}, {"01000000y", NULL}, {"01000200s", NULL}, {"01000200t", NULL}, {"01n", NULL},
        {"0100000002000000q", NULL}, {"010000000200i", NULL}, {"0100000002000000z", NULL},
        // ...and as Unity 6000.6.0 wrote them, with the type's name
        {"{_typeName: int, _data: 0100000002000000}", "[1, 2]"}, {"{_typeName: unsigned int, _data: 01000000ffffffff}", "[1, -1]"},
        {"{_typeName: int, _data: }", "[]"},
    };
    for (size_t i = 0; i < sizeof lists / sizeof lists[0]; i++) {
        char said[1024], expected[1024];
        valued_project("Thing", facts, true, lists[i].digits);
        unity_sources s;
        if (lists[i].read) {
            PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
            snprintf(expected, sizeof expected, "    PurrGame.Thing.Type { size = %s };\n", lists[i].read);
            PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), expected));
            unity_sources_free(&s);
            continue;
        }
        PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
        snprintf(expected, sizeof expected,
                 "Assets/Thing.prefab: error: Thing (\"\")'s Thing.size is a list saved as '%s', which doesn't match "
                 "the field's type. Open the file in Unity and save it again\n", lists[i].digits);
        PURR_CHECK(says(said, expected));
    }
    // Floats have an item to a line in a file of either editor: digits with an int's letter aren't a list of them
    static const char floats[] = FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs",
                                       "{\"form\": \"list\", \"type\": \"List<float>\", \"element\": 1}, "
                                       "{\"form\": \"number\", \"type\": \"float\"}");
    char said[1024];
    valued_project("Thing", floats, true, "0000803fi");
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(has(said, "Thing.size is a list saved as '0000803fi', which doesn't match the field's type. Open the file in Unity and "
                         "save it again\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A struct's field the file has nothing of, as it was saved before the struct had it, is what the script's own value
// starts with (`public Stats size = new Stats();`, the facts' `starts`), as Unity's object keeps it: a number, a text with
// a comma and a brace in it, a struct inside, whole or in part, by the name the prefab's text has its type by. With no
// `starts` (`public Stats size;`), and in a list's element, it is left out, which is its zero.
PURR_TEST(unity_simulated_class_struct_saved_before_it_had_a_field)
{
#define STATS "{\"form\": \"struct\", \"type\": \"Stats\", \"fields\": [" \
        "{\"name\": \"hp\", \"key\": \"hp\", \"shape\": 1}, {\"name\": \"name\", \"key\": \"name\", \"shape\": 2}, " \
        "{\"name\": \"gear\", \"key\": \"gear\", \"shape\": 3}, {\"name\": \"plain\", \"key\": \"plain\", \"shape\": 1}]}, " AN_INT ", " \
        "{\"form\": \"string\", \"type\": \"string\"}, " \
        "{\"form\": \"struct\", \"type\": \"Thing\", \"fields\": [{\"name\": \"armor\", \"key\": \"armor\", \"shape\": 1}, " \
        "{\"name\": \"weight\", \"key\": \"weight\", \"shape\": 1}]}"
#define SIZED(shapes, starts) "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", " \
        "\"class\": \"Game.Thing\", \"file\": \"Assets/Scripts/Thing.cs\", \"line\": 4, \"fields\": [{\"name\": \"size\", " \
        "\"key\": \"size\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"shape\": 0" starts "}], " \
        "\"requires\": [], \"methods\": [], \"commands\": []}], \"shapes\": [" shapes "], \"enums\": []}\n"
#define STARTS ", \"starts\": \"Stats { hp = 3, name = \\\"a, {b}\\\", gear = Thing { armor = Rules_Start + Max(1, 2), weight = 4 } }\""
    static const char made[] = SIZED(STATS, STARTS), unset[] = SIZED(STATS, "");
    static const char listed[] = SIZED("{\"form\": \"list\", \"type\": \"List<Stats>\", \"element\": 4}, " AN_INT ", "
                                       "{\"form\": \"string\", \"type\": \"string\"}, " AN_INT ", "
                                       "{\"form\": \"struct\", \"type\": \"Stats\", \"fields\": [{\"name\": \"hp\", \"key\": \"hp\", \"shape\": 1}, "
                                       "{\"name\": \"plain\", \"key\": \"plain\", \"shape\": 1}]}", STARTS);
    static const struct { const char *facts, *saved, *read; } values[] = {
        {made, "\n    hp: 7\n    name: saved\n    gear:\n      armor: 0\n      weight: 1\n    plain: 2",
         "size = Stats { hp = 7, name = \"saved\", gear = PurrGame.Thing.Type { armor = 0, weight = 1 }, plain = 2 }"},
        {made, "\n    plain: 2", "size = Stats { hp = 3, name = \"a, {b}\", gear = PurrGame.Thing.Type { armor = Rules_Start + Max(1, 2), "
                                 "weight = 4 }, plain = 2 }"},
        {made, "\n    hp: 0\n    gear:\n      weight: 1", "size = Stats { hp = 0, name = \"a, {b}\", gear = PurrGame.Thing.Type { armor = "
                                                          "Rules_Start + Max(1, 2), weight = 1 } }"},
        {unset, "\n    plain: 2", "size = Stats { plain = 2 }"},
        {listed, "\n  - plain: 2", "size = [Stats { plain = 2 }]"},
    };
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        char expected[512];
        valued_project("Thing", values[i].facts, true, values[i].saved);
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
        snprintf(expected, sizeof expected, "    PurrGame.Thing.Type { %s };\n", values[i].read);
        PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), expected));
        unity_sources_free(&s);
    }
#undef STATS
#undef SIZED
#undef STARTS
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A class with two fields of its own kind (`Node { Node left, right; }`): its value has the objects Unity saved, as deep as
// they go, and the walks by its shape end where nothing was saved.
PURR_TEST(unity_simulated_class_object_with_its_own_kind_in_it)
{
    static const char node[] = FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs",
        "{\"form\": \"struct\", \"type\": \"Node\", \"fields\": [{\"name\": \"hp\", \"key\": \"hp\", \"shape\": 1}, "
        "{\"name\": \"left\", \"key\": \"left\", \"shape\": 0}, {\"name\": \"right\", \"key\": \"right\", \"shape\": 0}, "
        "{\"name\": \"kids\", \"key\": \"kids\", \"shape\": 2}]}, " AN_INT ", "
        "{\"form\": \"list\", \"type\": \"List<Node>\", \"element\": 0}");
    static const struct { const char *saved, *read; } values[] = {
        {"\n    hp: 7", "{ size = Node { hp = 7 } }"},
        {"\n    hp: 1\n    left:\n      hp: 2\n      right:\n        hp: 3\n        right:\n          hp: 4\n          left:\n"
         "            hp: 5\n            left:\n              kids:\n              - hp: 6\n    right:\n      hp: 8",
         "{ size = Node { hp = 1, left = Node { hp = 2, right = Node { hp = 3, right = Node { hp = 4, left = Node { hp = 5, "
         "left = Node { kids = [Node { hp = 6 }] } } } } }, right = Node { hp = 8 } } }"},
    };
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        char expected[512];
        valued_project("Thing", node, true, values[i].saved);
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
        snprintf(expected, sizeof expected, "    PurrGame.Thing.Type %s;\n", values[i].read);
        PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), expected));
        unity_sources_free(&s);
    }
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A float or a double Unity saved as infinity is the largest float, and its negative the lowest, as `Mathf.Infinity` is in
// the simulation's code: a field that starts at infinity is one value in an entity spawned by code and in one a prefab or
// a scene has, so a search that starts from the field finds what it is given in both. What is no number is 0.
PURR_TEST(unity_simulated_class_infinity_is_the_largest_float)
{
    static const char floats[] = FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs", "{\"form\": \"number\", \"type\": \"float\"}");
    static const char doubles[] = FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs", "{\"form\": \"number\", \"type\": \"double\"}");
    static const struct { const char *facts, *saved, *read; } values[] = {
        {floats, "Infinity", "3.4028235E+38"}, {floats, "-Infinity", "-3.4028235E+38"}, {floats, "NaN", "0"},
        {floats, "0.5", "0.5"}, {floats, "3.4028235e+38", "3.4028235e+38"}, {doubles, "Infinity", "3.4028235E+38"},
        {doubles, "-Infinity", "-3.4028235E+38"}, {doubles, "NaN", "0d"},
    };
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        char expected[256];
        valued_project("Thing", values[i].facts, true, values[i].saved);
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
        snprintf(expected, sizeof expected, "    PurrGame.Thing.Type { size = %s };\n", values[i].read);
        PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), expected));
        unity_sources_free(&s);
    }
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// The lowest int and the lowest long, as `int best = int.MinValue` starts in the Inspector: written as their bits, which
// Purr reads as an int, wherever a number is (a field, a list, a Vector2Int, an enum's). Purr's `-2147483648` is a long.
PURR_TEST(unity_simulated_class_lowest_whole_numbers)
{
#define A_LONG "{\"form\": \"number\", \"type\": \"long\"}"
#define THE(shape) FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs", shape)
    static const struct { const char *facts, *saved, *read; } values[] = {
        {THE(AN_INT), "-2147483648", "0x80000000"}, {THE(AN_INT), "-2147483647", "-2147483647"},
        {THE(A_LONG), "-9223372036854775808", "0x8000000000000000"}, {THE(A_LONG), "-2147483648", "0x80000000"},
        {THE(A_LONG), "-9223372036854775807", "-9223372036854775807"}, {THE(A_LONG), "2147483648", "2147483648"},
        {THE("{\"form\": \"list\", \"type\": \"List<int>\", \"element\": 1}, " AN_INT), "0000008001000000i", "[0x80000000, 1]"},
        {THE("{\"form\": \"list\", \"type\": \"List<long>\", \"element\": 1}, " A_LONG), "0000000000000080l", "[0x8000000000000000]"},
        {THE("{\"form\": \"int2\", \"type\": \"int2\"}"), "{x: -2147483648, y: 3}", "int2(0x80000000, 3)"},
        {"{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", "
         "\"class\": \"Game.Thing\", \"file\": \"Assets/Scripts/Thing.cs\", \"line\": 4, \"fields\": [{\"name\": \"size\", "
         "\"key\": \"size\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"lowered\": true, "
         "\"shape\": 0, \"default\": \"Mode.Idle\"}], \"requires\": [], \"methods\": [], \"commands\": []}], "
         "\"shapes\": [{\"form\": \"enum\", \"type\": \"Mode\", \"enum\": \"Mode\"}], "
         "\"enums\": [{\"name\": \"Mode\", \"members\": [\"Idle\"], \"values\": [0]}]}\n", "-2147483648", "Mode(0x80000000)"},
    };
    for (size_t i = 0; i < sizeof values / sizeof values[0]; i++) {
        char expected[256];
        valued_project("Thing", values[i].facts, true, values[i].saved);
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
        snprintf(expected, sizeof expected, "size = %s };\n", values[i].read);
        PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), expected));
        unity_sources_free(&s);
    }
#undef THE
#undef A_LONG
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A field of a type Unity writes as a map of numbers (a Rect), in a file that has another thing under its name (saved
// while the field was an int): Unity gives the field its default there, and so does the text, which says nothing of it.
PURR_TEST(unity_simulated_class_value_saved_as_another_type)
{
    valued_project("Thing", FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs",
                                  "{\"form\": \"literal\", \"type\": \"Rect\", \"cs\": \"UnityEngine.Rect\"}"), true, "4");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), "    PurrGame.Thing.Type;\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// The project read by another components.json than its own (unity_assets_set_components), as a build does where the
// project's is another game's: a component's fields are what the other says, one only the project's has is a component by
// its name alone, for the compile to say it's gone, and with none ("") the components are scripts of Unity's own. The
// kept bake is by the file it was read by. And which scripts a prefab or a scene holds, before any of it.
PURR_TEST(unity_components_read_by_another_list)
{
    static const char other[] = PURR_UNITY_SCRATCH "/components.json";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/kept"));
    PURR_REQUIRE(sys_write_text(other, "{\"components\": [{\"name\": \"Cargo\", \"guid\": \"22222222222222222222222222222222\", "
                                       "\"fields\": [{\"name\": \"weight\", \"key\": \"mass\", \"shape\": 0}]}], "
                                       "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}], \"enums\": []}\n"));
    unity_assets_set_kept(PURR_UNITY_SCRATCH "/kept", "this purr");
    for (int again = 0; again < 2; again++) { // Read, then as it was kept
        unity_sources s;
        unity_assets_set_components(other);
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_COMPONENTS_FIXTURE, NULL, 0, &s));
        const char *ship = text_of(&s, "Assets/Ship.prefab");
        PURR_CHECK(has(ship, "        Cargo { weight = 4 };\n"));
        PURR_CHECK(has(ship, "    PurrGame.Ship.Type;\n"));
        unity_sources_free(&s);
        unity_assets_set_components("");
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_COMPONENTS_FIXTURE, NULL, 0, &s));
        ship = text_of(&s, "Assets/Ship.prefab");
        PURR_CHECK(ship && !has(ship, "Cargo") && !has(ship, "PurrGame.Ship"));
        unity_sources_free(&s);
        unity_assets_set_components(NULL);
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_COMPONENTS_FIXTURE, NULL, 0, &s));
        PURR_CHECK(has(text_of(&s, "Assets/Ship.prefab"), "        Cargo { mass = 4 };\n"));
        unity_sources_free(&s);
    }
    unity_assets_set_kept(NULL, NULL);
    static const char held[][33] = {"0123456789abcdef0123456789abcdef", "22222222222222222222222222222222"};
    PURR_CHECK(unity_assets_hold(PURR_UNITY_COMPONENTS_FIXTURE, held, 2));
    PURR_CHECK(!unity_assets_hold(PURR_UNITY_COMPONENTS_FIXTURE, held, 1));
    PURR_CHECK(!unity_assets_hold(PURR_UNITY_COMPONENTS_FIXTURE, held, 0));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// An enum's member renamed in the C# since the last build, whose components.json still has it by its old name: the value
// is written by the name the C# has now, or the build would name a member that isn't there, and never get to write the
// file again.
PURR_TEST(unity_simulated_class_enum_member_renamed_since_the_last_build)
{
#define MODE(four) "\"enums\": [{\"name\": \"Mode\", \"members\": [\"Idle\", \"" four "\"], \"values\": [0, 4]}]"
    valued_project("Thing", "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", "
        "\"class\": \"Game.Thing\", \"file\": \"Assets/Scripts/Thing.cs\", \"line\": 4, \"fields\": [{\"name\": \"size\", "
        "\"key\": \"size\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"lowered\": true, "
        "\"shape\": 0, \"default\": \"Mode.Idle\"}], \"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"enum\", \"type\": \"Mode\", \"enum\": \"Mode\"}], " MODE("Hunt") "}\n", true, "4");
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_RECORDS_FOLDER));
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_COMPONENTS_FILE,
                   "{\"components\": [], \"shapes\": [], " MODE("Chase") "}\n");
#undef MODE
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), "Mode.Hunt };\n"));
    PURR_CHECK(!has(text_of(&s, "Assets/Thing.prefab"), "Chase"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A Unity enum the simulation holds as Unity's number (a Rigidbody2D's constraints, whose facts say "number":
// compiler/csharp/tests/identity-unity-enum-fields): the number Unity saved, a member's or members' together, as Purr
// has no enum of that name to write a member of.
PURR_TEST(unity_simulated_class_unity_enum_is_its_number)
{
    static const char facts[] = FACTS("Thing", "Game.Thing", "Assets/Scripts/Thing.cs",
                                      "{\"form\": \"number\", \"type\": \"int\", \"cs\": \"UnityEngine.RigidbodyConstraints2D\"}");
    static const char *const saved[] = {"4", "5", "7", "0"};
    for (size_t i = 0; i < sizeof saved / sizeof saved[0]; i++) {
        char expected[256];
        valued_project("Thing", facts, true, saved[i]);
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
        snprintf(expected, sizeof expected, "    PurrGame.Thing.Type { size = %s };\n", saved[i]);
        PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), expected));
        unity_sources_free(&s);
    }
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// Former names at their edges, in files written by hand (Unity's own are in the fixture): a value saved under the
// field's key and another under a name it had before is the key's; a changed path's part is a former name whole, not
// its start; and a reference an instance changed under a former name is the field's.
PURR_TEST(unity_simulated_class_former_names_whole_and_after_the_key)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", \"class\": \"Game.Thing\", "
        "\"file\": \"Assets/Scripts/Thing.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"size\", \"key\": \"size\", \"formerly\": [\"sizeBefore\"], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 0, \"default\": \"1\"}, "
        "{\"name\": \"target\", \"key\": \"target\", \"formerly\": [\"aimedAt\"], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 1, \"default\": \"default\"}], \"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [" AN_INT ", {\"form\": \"entity\", \"type\": \"Entity\"}], \"enums\": []}\n";
    valued_project("Thing", facts, true, "4\n  sizeBefore: 9");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &600\nGameObject:\n  m_Component:\n  - component: {fileID: 601}\n  - component: {fileID: 602}\n"
        "  m_Name: Other\n  m_IsActive: 1\n"
        "--- !u!4 &601\nTransform:\n  m_GameObject: {fileID: 600}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!114 &602\nMonoBehaviour:\n  m_GameObject: {fileID: 600}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  size: 2\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 100, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: m_Name\n      value: Placed\n      objectReference: {fileID: 0}\n"
        "    - target: {fileID: 102, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: sizeBef\n      value: 7\n      objectReference: {fileID: 0}\n"
        "    - target: {fileID: 102, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: aimedAt\n      value:\n      objectReference: {fileID: 600}\n"
        "    m_RemovedComponents: []\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 601}\n  - {fileID: 500}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Thing.prefab"), "    PurrGame.Thing.Type { size = 4 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "        Thing { size = 4, target = Other };\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A reference to the prefab's own root from an object under it is `this.root`, which a prefab's text has for it;
// from the root's own component it is `this`, and to an object under the
// root its path, as before. Files written by hand: the root Thing names Part, Part names the root, and Tip, under
// Part, names the root too and Part by its path. A scene with two of the prefab has each one's references as that
// one's own objects, by their paths in the scene.
PURR_TEST(unity_simulated_class_reference_to_its_prefabs_root)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", \"class\": \"Game.Thing\", "
        "\"file\": \"Assets/Scripts/Thing.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"target\", \"key\": \"target\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 0, \"default\": \"default\"}, "
        "{\"name\": \"other\", \"key\": \"other\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 0, \"default\": \"default\"}, "
        // A field typed by the class (C#'s `public Thing own;`, Purr's `Entity<Thing>`), as the lowering's facts say it
        "{\"name\": \"own\", \"key\": \"own\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 1, \"default\": \"default\"}], \"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"entity\", \"type\": \"Entity\"}, {\"form\": \"entity\", \"type\": \"Entity\", \"of\": \"Thing\"}], "
        "\"enums\": []}\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Thing.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define AN_OBJECT(id, name, children, father, fields) \
        "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  - component: {fileID: " #id "02}\n" \
        "  m_Name: " name "\n  m_IsActive: 1\n" \
        "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
        "  m_Father: {fileID: " father "}\n" \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n" fields
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rig.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Rig", "\n  - {fileID: 201}", "0", "  target: {fileID: 100}\n  other: {fileID: 200}\n  own: {fileID: 0}\n")
        AN_OBJECT(2, "Part", "\n  - {fileID: 301}", "101", "  target: {fileID: 100}\n  other: {fileID: 0}\n  own: {fileID: 102}\n")
        AN_OBJECT(3, "Tip", " []", "201", "  target: {fileID: 102}\n  other: {fileID: 200}\n  own: {fileID: 202}\n"));
#undef AN_OBJECT
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rig.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    // A scene with two of that prefab: its text has the instances' objects as entities of its own, so the same
    // references are each instance's own root by its path there (a scene's root is the bake's, which no object names)
#define AN_INSTANCE(id, name) \
        "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n" \
        "    - target: {fileID: 100, guid: 7e57000000000000000000000000beef, type: 3}\n" \
        "      propertyPath: m_Name\n      value: " name "\n      objectReference: {fileID: 0}\n" \
        "    m_RemovedComponents: []\n" \
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_INSTANCE(500, "First") AN_INSTANCE(600, "Second")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n  - {fileID: 600}\n");
#undef AN_INSTANCE
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *rig = text_of(&s, "Assets/Rig.prefab");
    PURR_CHECK(has(rig, "    Thing { target = this, other = Part, own = default };\n"));
    // A field typed by the class is written the same way: the root has a Thing, which the compiler holds it to
    PURR_CHECK(has(rig, "        Thing { target = this.root, other = default, own = this.root };\n"));
    // To the root's own component (its Thing) is to the root too
    PURR_CHECK(has(rig, "            Thing { target = this.root, other = Part, own = Part };\n"));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "        Thing { target = this, other = First.Part, own = default };\n"));
    PURR_CHECK(has(yard, "            Thing { target = First, other = default, own = First };\n"));
    PURR_CHECK(has(yard, "                Thing { target = First, other = First.Part, own = First.Part };\n"));
    PURR_CHECK(has(yard, "            Thing { target = Second, other = default, own = Second };\n"));
    PURR_CHECK(has(yard, "                Thing { target = Second, other = Second.Part, own = Second.Part };\n"));
    PURR_CHECK(!has(yard, "this.root"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// Arrays set in the Inspector: an array field of a
// simulated class is a list in its component, and Unity saves an array as it saves a List<T>, so each is filled from
// the object's own values: a [Serializable] class's (Wave, with an array of its own), references to Transforms and to
// another object's class, numbers as hex, floats and text an item to a line, and a private one with [SerializeField].
// One kept at a length ([Length(3)]) is the fixed array. An array the Inspector has emptied is empty in the match
// whatever the code declared it with (costs is declared { 10, 20, 30 }), and one the file has nothing of takes what
// the code declared. A private array Unity doesn't save is never looked for. The facts are the lowering's own for
// that class (purr-cs --assembly Game --project, 2026-12-05); the prefab is by hand, in the forms Unity's own
// Unit.prefab has for a list of each kind.
PURR_TEST(unity_simulated_class_arrays_set_in_the_inspector)
{
    static const char facts[] =
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [\n"
        "    { \"name\": \"Game.Lanes\", \"class\": \"Game.Lanes\", \"file\": \"Assets/Scripts/Lanes.cs\", \"line\": 16, \"transform\": false,\n"
        "      \"fields\": [\n"
        "        { \"name\": \"waves\", \"key\": \"waves\", \"kind\": \"state\", \"serialized\": true, \"shape\": 4 },\n"
        "        { \"name\": \"waypoints\", \"key\": \"waypoints\", \"kind\": \"state\", \"serialized\": true, \"shape\": 6 },\n"
        "        { \"name\": \"others\", \"key\": \"others\", \"kind\": \"state\", \"serialized\": true, \"shape\": 8 },\n"
        "        { \"name\": \"costs\", \"key\": \"costs\", \"kind\": \"state\", \"serialized\": true, \"shape\": 3, \"default\": \"[10, 20, 30]\" },\n"
        "        { \"name\": \"weights\", \"key\": \"weights\", \"kind\": \"state\", \"serialized\": true, \"shape\": 9 },\n"
        "        { \"name\": \"names\", \"key\": \"names\", \"kind\": \"state\", \"serialized\": true, \"shape\": 11 },\n"
        "        { \"name\": \"fixedLanes\", \"key\": \"fixedLanes\", \"kind\": \"state\", \"serialized\": true, \"shape\": 12 },\n"
        "        { \"name\": \"players\", \"key\": \"players\", \"kind\": \"state\", \"serialized\": true, \"shape\": 14, \"default\": \"[default, default]\", \"playerSlots\": true },\n"
        "        { \"name\": \"claimed\", \"key\": \"claimed\", \"kind\": \"state\", \"serialized\": true, \"shape\": 16, \"default\": \"[default, default]\" },\n"
        "        { \"name\": \"hidden\", \"key\": \"hidden\", \"kind\": \"state\", \"serialized\": true, \"shape\": 3 },\n"
        "        { \"name\": \"scratch\", \"key\": \"scratch\", \"kind\": \"state\", \"serialized\": false, \"shape\": 3 },\n"
        "        { \"name\": \"total\", \"key\": \"total\", \"kind\": \"state\", \"serialized\": true, \"shape\": 1 }\n"
        "      ],\n"
        "      \"requires\": [],\n"
        "      \"methods\": [{ \"purr\": \"Game.Lanes_Update\", \"method\": \"Update\", \"kind\": \"simulate\", \"line\": 30 }],\n"
        "      \"commands\": [] }\n"
        "  ],\n"
        "  \"shapes\": [\n"
        "    { \"form\": \"struct\", \"type\": \"Game.Wave\", \"fields\": [{ \"name\": \"count\", \"key\": \"count\", \"shape\": 1 }, "
        "{ \"name\": \"rate\", \"key\": \"rate\", \"shape\": 2 }, { \"name\": \"bonus\", \"key\": \"bonus\", \"shape\": 3 }] },\n"
        "    { \"form\": \"number\", \"type\": \"int\" },\n"
        "    { \"form\": \"number\", \"type\": \"float\" },\n"
        "    { \"form\": \"list\", \"type\": \"List<int>\", \"element\": 1 },\n"
        "    { \"form\": \"list\", \"type\": \"List<Game.Wave>\", \"element\": 0 },\n"
        "    { \"form\": \"entity\", \"type\": \"Entity\" },\n"
        "    { \"form\": \"list\", \"type\": \"List<Entity>\", \"element\": 5 },\n"
        "    { \"form\": \"entity\", \"type\": \"Entity\", \"of\": \"Game.Lanes\" },\n"
        "    { \"form\": \"list\", \"type\": \"List<Entity>\", \"element\": 7 },\n"
        "    { \"form\": \"list\", \"type\": \"List<float>\", \"element\": 2 },\n"
        "    { \"form\": \"string\", \"type\": \"string\" },\n"
        "    { \"form\": \"list\", \"type\": \"List<string>\", \"element\": 10 },\n"
        "    { \"form\": \"array\", \"type\": \"int[3]\", \"element\": 1, \"length\": 3 },\n"
        "    { \"form\": \"number\", \"type\": \"PlayerID\" },\n"
        "    { \"form\": \"list\", \"type\": \"List<PlayerID>\", \"element\": 13 },\n"
        "    { \"form\": \"bool\", \"type\": \"bool\" },\n"
        "    { \"form\": \"list\", \"type\": \"List<bool>\", \"element\": 15 }\n"
        "  ],\n"
        "  \"enums\": [] }\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Lanes.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
#define AN_OBJECT(id, name, children, father, fields) \
        "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  - component: {fileID: " #id "02}\n" \
        "  m_Name: " name "\n  m_IsActive: 1\n" \
        "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
        "  m_Father: {fileID: " father "}\n" \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n" fields
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Track.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Track", "\n  - {fileID: 201}\n  - {fileID: 301}", "0",
                  "  waves:\n  - count: 3\n    rate: 0.5\n    bonus: 0100000002000000\n  - count: 5\n    rate: 1\n    bonus: \n"
                  "  waypoints:\n  - {fileID: 201}\n  - {fileID: 0}\n  - {fileID: 300}\n"
                  "  others:\n  - {fileID: 202}\n  - {fileID: 302}\n"
                  "  costs: 070000000800000009000000\n  weights:\n  - 0.5\n  - 1.5\n  names:\n  - north\n  - \n"
                  "  players: []\n  claimed: 0001\n"
                  "  fixedLanes: 010000000200000003000000\n  hidden: 2a000000\n  scratch: 01000000\n  total: 4\n")
        // Nothing saved of any array: what the code declared
        AN_OBJECT(2, "Near", " []", "101", "  total: 1\n")
        // Every array emptied in the Inspector
        AN_OBJECT(3, "Far", " []", "101",
                  "  waves: []\n  waypoints: []\n  others: []\n  costs: \n  weights: []\n  names: []\n  hidden: \n  total: 2\n"));
#undef AN_OBJECT
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Track.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *track = text_of(&s, "Assets/Track.prefab");
    PURR_CHECK(has(track, "    Game.Lanes { waves = [Game.Wave { count = 3, rate = 0.5, bonus = [1, 2] }, Game.Wave { count = 5, rate = 1, "
                          "bonus = [] }], waypoints = [Near, default, Far], others = [Near, Far], costs = [7, 8, 9], "
                          "weights = [0.5, 1.5], names = [\"north\", \"\"], fixedLanes = [1, 2, 3], claimed = [false, true], hidden = [42], total = 4 };\n"));
    PURR_CHECK(has(track, "        Game.Lanes { total = 1 };\n"));
    PURR_CHECK(has(track, "        Game.Lanes { waves = [], waypoints = [], others = [], costs = [], weights = [], names = [], "
                          "hidden = [], total = 2 };\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// Unity's tags that the game's simulated C# names: each
// assembly's facts list the tags its code names, and the build declares each tag's component once for all of them
// (Game names Enemy and "Player 1" and sets Enemy; Other names Enemy again and sets Dead), with the function that
// gives an object a tag code sets, which takes every other tag off. An entity whose GameObject has a named tag has the
// component: Grunt (Enemy), Flag ("Player 1", whose name the lowering wrote as an identifier), and in the scene the
// prefab's instance, whose root the scene tagged Dead. An object under a tag no code names (Marker: Finish), or with
// no tag saved, has none. Decoy has the tag Enemy and nothing that makes it an entity: it stays none, and the build
// says so once for the prefab and once for the scene that instances it, with how to make it one. Lure is a second such
// object: the one warning names the first and says there is one more. Asleep is a third that is switched off, which
// is in no match and is not counted. Files by hand.
PURR_TEST(unity_tags_named_in_code)
{
    static const char game[] =
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [\n"
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n"
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n"
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n"
        "  ],\n"
        "  \"shapes\": [" AN_INT "],\n"
        "  \"enums\": [],\n"
        "  \"tags\": [\n"
        "    { \"tag\": \"Player 1\", \"component\": \"UnityEngine.Tags.Player_00201\", \"name\": \"Player_00201\" },\n"
        "    { \"tag\": \"Enemy\", \"component\": \"UnityEngine.Tags.Enemy\", \"name\": \"Enemy\", \"set\": true }\n"
        "  ] }\n";
    static const char other[] =
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"tags\": [\n"
        "    { \"tag\": \"Dead\", \"component\": \"UnityEngine.Tags.Dead\", \"name\": \"Dead\", \"set\": true },\n"
        "    { \"tag\": \"Enemy\", \"component\": \"UnityEngine.Tags.Enemy\", \"name\": \"Enemy\" }\n"
        "  ] }\n";
    static const char declared[] =
        "// Unity's tags that the game's C# names: an entity has a tag's component while it has the tag\n"
        "namespace UnityEngine.Tags\n{\n    [Sparse, TickEnd] component Dead { }\n    [Sparse, TickEnd] component Enemy { }\n    component Player_00201 { }\n}\n"
        "\n// `tag = \"...\"`: an object has one tag, so every other is taken off the entity\n"
        "namespace UnityEngine.SetTag\n{\n"
        "    void Dead(Entity entity)\n    {\n        entity.Remove(UnityEngine.Tags.Enemy);\n"
        "        entity.Remove(UnityEngine.Tags.Player_00201);\n        entity.Add(UnityEngine.Tags.Dead);\n    }\n"
        "\n    void Enemy(Entity entity)\n    {\n        entity.Remove(UnityEngine.Tags.Dead);\n"
        "        entity.Remove(UnityEngine.Tags.Player_00201);\n        entity.Add(UnityEngine.Tags.Enemy);\n    }\n}\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, game);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX, other);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    // No asset yet: the tags are declared all the same, as the code names them, and nothing else is
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, UNITY_SOURCE_PATH, declared));
    unity_sources_free(&s);
#define AN_OBJECT(id, name, tag, active, children, father) \
        "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" \
        "  m_Name: " name "\n" tag "  m_IsActive: " active "\n" \
        "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
        "  m_Father: {fileID: " father "}\n"
#define A_PLAIN(id, name, tag, children, father) AN_OBJECT(id, name, tag, "1", children, father)
#define A_UNIT(id, name, tag, children, father) \
        A_PLAIN(id, name, tag, children, father) \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  health: 3\n"
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Grunt.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_UNIT(1, "Grunt", "  m_TagString: Enemy\n",
               "\n  - {fileID: 201}\n  - {fileID: 301}\n  - {fileID: 401}\n  - {fileID: 501}\n  - {fileID: 601}\n  - {fileID: 701}", "0")
        A_UNIT(2, "Flag", "  m_TagString: Player 1\n", " []", "101")
        A_UNIT(3, "Marker", "  m_TagString: Finish\n", " []", "101")
        A_UNIT(4, "Bare", "", " []", "101")
        A_PLAIN(5, "Decoy", "  m_TagString: Enemy\n", " []", "101")
        A_PLAIN(6, "Lure", "  m_TagString: Enemy\n", " []", "101")
        AN_OBJECT(7, "Asleep", "  m_TagString: Enemy\n", "0", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Grunt.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 100, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: m_TagString\n      value: Dead\n      objectReference: {fileID: 0}\n"
        "    - target: {fileID: 200, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: m_TagString\n      value: Untagged\n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
#define NO_ENTITY ": warning: Decoy has the tag 'Enemy' but isn't in the simulation (and 1 more here), so simulated " \
                  "code can't find it. Give it a PurrEntity, or remove the tag\n"
    PURR_CHECK(says(said, "Assets/Grunt.prefab" NO_ENTITY "Assets/Yard.unity" NO_ENTITY));
#undef NO_ENTITY
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    component Source\n"));
    PURR_CHECK(all && strlen(all) > sizeof declared && strcmp(all + strlen(all) - (sizeof declared - 1), declared) == 0);
    const char *grunt = text_of(&s, "Assets/Grunt.prefab");
    PURR_CHECK(has(grunt, "prefab Grunt\n{\n    UnityEngine.Source { asset = 0, node = 0 };\n    UnityEngine.Tags.Enemy;\n"));
    PURR_CHECK(has(grunt, "    entity Flag // Flag\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n"
                          "        UnityEngine.Tags.Player_00201;\n"));
    PURR_CHECK(has(grunt, "    entity Marker // Marker\n    {\n        UnityEngine.Source { asset = 0, node = 2 };\n        offered Transform"));
    PURR_CHECK(has(grunt, "    entity Bare // Bare\n    {\n        UnityEngine.Source { asset = 0, node = 3 };\n        offered Transform"));
    PURR_CHECK(grunt && !strstr(grunt, "Decoy"));
    // The scene's instance: its root under the tag the scene gave it, and Flag under none
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "    entity Grunt // Grunt\n    {\n        UnityEngine.Source { asset = 1, node = 1 };\n"
                         "        UnityEngine.Tags.Dead;\n"));
    PURR_CHECK(has(yard, "        entity Flag // Flag\n        {\n            UnityEngine.Source { asset = 1, node = 2 };\n"
                         "            offered Transform"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// Unity's Untagged, where the code names it (`CompareTag("Untagged")`): a tag like any other for the entities, so Post,
// saved with no tag at all, and Rail, saved as Untagged, each have its component. Nothing is said of the objects that
// are no entities, Board (no tag saved) and Nail (Untagged): every object nobody tagged would be warned of. Nor of
// Stray, tagged Enemy, which no code names here.
PURR_TEST(unity_untagged_named_in_code)
{
    static const char game[] =
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [\n"
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n"
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n"
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n"
        "  ],\n"
        "  \"shapes\": [" AN_INT "],\n"
        "  \"enums\": [],\n"
        "  \"tags\": [{ \"tag\": \"Untagged\", \"component\": \"UnityEngine.Tags.Untagged\", \"name\": \"Untagged\" }] }\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, game);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_UNIT(1, "Post", "", "\n  - {fileID: 201}\n  - {fileID: 301}\n  - {fileID: 401}\n  - {fileID: 501}", "0")
        A_UNIT(2, "Rail", "  m_TagString: Untagged\n", " []", "101")
        A_PLAIN(3, "Board", "", " []", "101")
        A_PLAIN(4, "Nail", "  m_TagString: Untagged\n", " []", "101")
        A_PLAIN(5, "Stray", "  m_TagString: Enemy\n", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, UNITY_SOURCE_PATH), "namespace UnityEngine.Tags\n{\n    component Untagged { }\n}\n"));
    const char *post = text_of(&s, "Assets/Post.prefab");
    PURR_CHECK(has(post, "prefab Post\n{\n    UnityEngine.Source { asset = 0, node = 0 };\n    UnityEngine.Tags.Untagged;\n"));
    PURR_CHECK(has(post, "    entity Rail // Rail\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n"
                         "        UnityEngine.Tags.Untagged;\n"));
    PURR_CHECK(post && !strstr(post, "Board") && !strstr(post, "Nail") && !strstr(post, "Stray"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
// Objects saved off, where the game's simulated C# turns objects off (its facts' "active"):
// each is in the match, off, with its values. Sleeper is saved off with a Unit and has two children: Kid, on
// itself and off in the scene for its parent (Inactive alone), and Nap, saved off too (both). Awake is on (neither).
// Dozer, a prefab whose root is saved off, is off wherever it is made (both on the prefab's own entity). The scene's
// instance of Dozer takes Gone away, which is in no match though it is off too. The two components are declared once
// for every assembly. With no assembly saying so, the same files have none of it: what is saved off is left out, as it
// always was. Files by hand.
PURR_TEST(unity_objects_saved_off)
{
#define ACTIVE_FACTS(active) \
        "{ \"version\": 1, \"assembly\": \"Game\",\n" \
        "  \"identities\": [\n" \
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n" \
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n" \
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
        "  ],\n" \
        "  \"shapes\": [" AN_INT "],\n" \
        "  \"enums\": []" active " }\n"
#define DECLARED(events) \
        "// Unity's objects that are off: an entity has InactiveSelf while `activeSelf` is false, and Inactive while\n" \
        "// `activeInHierarchy` is (what Unity runs no method of); Unawoken while it was never on (Unity sent it no\n" \
        "// Awake). A turn sends it Enabling or Disabling where Unity's messages hear them\n" \
        "namespace UnityEngine\n{\n    [Sparse, TickEnd] component InactiveSelf { }\n    [TickEnd] component Inactive { }\n" \
        "    [Sparse] component Unawoken { }\n" events "}\n"
    // ...with the events each assembly's turns send (one Game's, the other Other's)
    static const char declared[] = DECLARED("    event Enabling { }\n    event Disabling { }\n");
#define AN_OFF_UNIT(id, name, active, children, father) \
        AN_OBJECT(id, name, "", active, children, father) \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  health: " #id "\n"
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, ACTIVE_FACTS(",\n  \"active\": true"));
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true }\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    // No asset yet: the components are declared all the same, as the code names them, and no event where no turn sends
    // one (purrc --embed hears every event, and says of one nothing sends that its handler never runs)
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, UNITY_SOURCE_PATH, DECLARED("")));
    unity_sources_free(&s);
    // ...and each event where an assembly's turns send it
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        ACTIVE_FACTS(",\n  \"active\": true,\n  \"enabling\": true"));
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true, \"disabling\": true }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, UNITY_SOURCE_PATH, declared));
    unity_sources_free(&s);
    // ...and Unstarted where an assembly makes an object off at once and holds its Start back (a pool filling itself)
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true, \"disabling\": true, "
        "\"unstarted\": true }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, UNITY_SOURCE_PATH, DECLARED("    [Sparse, TickEnd] component Unstarted { }\n    event Enabling { }\n    event Disabling { }\n")));
    unity_sources_free(&s);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true, \"disabling\": true }\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Dozer.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OFF_UNIT(1, "Dozer", "0", "\n  - {fileID: 201}", "0")
        AN_OFF_UNIT(2, "Gone", "1", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Dozer.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OFF_UNIT(3, "Awake", "1", " []", "0")
        AN_OFF_UNIT(4, "Sleeper", "0", "\n  - {fileID: 501}\n  - {fileID: 601}", "0")
        AN_OFF_UNIT(5, "Kid", "1", " []", "401")
        AN_OFF_UNIT(6, "Nap", "0", " []", "401")
        "--- !u!1001 &700\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
        "    m_RemovedComponents: []\n"
        "    m_RemovedGameObjects:\n    - {fileID: 200, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 301}\n  - {fileID: 401}\n  - {fileID: 700}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && strlen(all) > sizeof declared && strcmp(all + strlen(all) - (sizeof declared - 1), declared) == 0);
    const char *dozer = text_of(&s, "Assets/Dozer.prefab");
    PURR_CHECK(has(dozer, "prefab Dozer\n{\n    UnityEngine.Source { asset = 0, node = 0 };\n"
                          "    UnityEngine.InactiveSelf;\n    UnityEngine.Inactive;\n    UnityEngine.Unawoken;\n    offered Transform"));
    PURR_CHECK(has(dozer, "    Unit { health = 1 };\n"));
    PURR_CHECK(has(dozer, "    entity Gone // Gone\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n"
                          "        UnityEngine.Inactive;\n        UnityEngine.Unawoken;\n        offered Transform"));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    // On: never marked, as nothing of it waits to wake
    PURR_CHECK(has(yard, "    entity Awake // Awake\n    {\n        UnityEngine.Source { asset = 1, node = 1 };\n        offered Transform"));
    PURR_CHECK(has(yard, "    entity Sleeper // Sleeper\n    {\n        UnityEngine.Source { asset = 1, node = 2 };\n"
                         "        UnityEngine.InactiveSelf;\n        UnityEngine.Inactive;\n        UnityEngine.Unawoken;\n        offered Transform"));
    PURR_CHECK(has(yard, "        Unit { health = 4 };\n"));
    PURR_CHECK(has(yard, "        entity Kid // Kid\n        {\n            UnityEngine.Source { asset = 1, node = 3 };\n"
                         "            UnityEngine.Inactive;\n            UnityEngine.Unawoken;\n            offered Transform"));
    PURR_CHECK(has(yard, "        entity Nap // Nap\n        {\n            UnityEngine.Source { asset = 1, node = 4 };\n"
                         "            UnityEngine.InactiveSelf;\n            UnityEngine.Inactive;\n            UnityEngine.Unawoken;\n            offered Transform"));
    PURR_CHECK(has(yard, "    entity Dozer // Dozer\n    {\n        UnityEngine.Source { asset = 1, node = 5 };\n"
                         "        UnityEngine.InactiveSelf;\n        UnityEngine.Inactive;\n        UnityEngine.Unawoken;\n"));
    PURR_CHECK(yard && !strstr(yard, "Gone"));
    unity_sources_free(&s);
    // No assembly turns objects off: none of it, and what is saved off is left out
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, ACTIVE_FACTS(""));
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [] }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && !strstr(all, "Inactive"));
    dozer = text_of(&s, "Assets/Dozer.prefab");
    // (a prefab's one root is the prefab whatever it holds, and only the scene's instance takes Gone away)
    PURR_CHECK(dozer && !strstr(dozer, "Inactive") && !strstr(dozer, "Unawoken") && strstr(dozer, "prefab Dozer\n") && strstr(dozer, "entity Gone"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "    entity Awake // Awake\n"));
    PURR_CHECK(yard && !strstr(yard, "Inactive") && !strstr(yard, "Sleeper") && !strstr(yard, "Kid") && !strstr(yard, "Nap")
               && !strstr(yard, "Dozer"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef AN_OFF_UNIT
#undef DECLARED
#undef ACTIVE_FACTS
}
// Bodies of objects saved off, where the game's simulated C# turns objects off: out of the physics from the start, as
// Unity has a Rigidbody or a collider of an object saved off. The
// package's Off follows the Body of Crate (saved off, a Rigidbody), of Bolt (on itself, under Rack, saved off) and of
// Plank (saved off, a Rigidbody2D, whose box is given its Mass of 3 as one that's on is); Floor's static body, on, has none.
// With no assembly saying so, none of it. Files by hand.
PURR_TEST(unity_bodies_saved_off)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
#define AN_OFF_OBJECT(id, name, active, children, father) \
        "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" \
        "  m_Name: " name "\n  m_IsActive: " active "\n" \
        "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
        "  m_Father: {fileID: " father "}\n"
#define A_RIGIDBODY(id) \
        "--- !u!114 &" #id "02\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: " #id "00}\n  m_Mass: 1\n  m_UseGravity: 1\n" \
        "  m_IsKinematic: 0\n  m_ImplicitCom: 1\n  m_Constraints: 0\n  m_CollisionDetection: 0\n"
#define A_BOX_COLLIDER(id) \
        "--- !u!65 &" #id "03\nBoxCollider:\n  m_GameObject: {fileID: " #id "00}\n  m_IsTrigger: 0\n  m_Enabled: 1\n" \
        "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n"
#define A_RIGIDBODY2D(id) \
        "--- !u!114 &" #id "02\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: " #id "00}\n  m_BodyType: 0\n  m_Mass: 3\n" \
        "  m_GravityScale: 1\n  m_UseAutoMass: 0\n  m_SleepingMode: 1\n  m_CollisionDetection: 0\n  m_Constraints: 0\n"
#define A_BOX_COLLIDER2D(id) \
        "--- !u!61 &" #id "03\nBoxCollider2D:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n  m_IsTrigger: 0\n" \
        "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true }\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OFF_OBJECT(1, "Crate", "0", " []", "0") A_RIGIDBODY(1) A_BOX_COLLIDER(1)
        AN_OFF_OBJECT(2, "Rack", "0", "\n  - {fileID: 301}", "0")
        AN_OFF_OBJECT(3, "Bolt", "1", " []", "201") A_RIGIDBODY(3) A_BOX_COLLIDER(3)
        AN_OFF_OBJECT(4, "Floor", "1", " []", "0") A_BOX_COLLIDER(4)
        AN_OFF_OBJECT(5, "Plank", "0", " []", "0") A_RIGIDBODY2D(5) A_BOX_COLLIDER2D(5)
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 201}\n"
        "  - {fileID: 401}\n  - {fileID: 501}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 2, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    const char *crate = yard ? strstr(yard, "    entity Crate // Crate\n") : NULL;
    // Rack, empty, is in the match for Bolt's sake under it: it holds the flag that keeps Bolt off (unity_active.inc,
    // active_between)
    const char *rack = yard ? strstr(yard, "    entity Rack // Rack\n    {\n        UnityEngine.Source { asset = 0, node = 2 };\n"
                                           "        UnityEngine.InactiveSelf;\n        UnityEngine.Inactive;\n        UnityEngine.Unawoken;\n") : NULL;
    const char *bolt = yard ? strstr(yard, "        entity Bolt // Bolt\n") : NULL;
    const char *floor = yard ? strstr(yard, "    entity Floor // Floor\n") : NULL;
    const char *plank = yard ? strstr(yard, "    entity Plank // Plank\n") : NULL;
    PURR_REQUIRE(crate && rack && bolt && floor && plank && crate < rack && rack < bolt && bolt < floor && floor < plank);
    const char *body = "        Box3D.Body { angularDamping = 0.05, mass = 1 };\n        Box3D.Off;\n        Box3D.Box;\n";
    PURR_CHECK(has(crate, body) && strstr(crate, body) < rack);
    const char *under = "            Box3D.Body { angularDamping = 0.05, mass = 1 };\n            Box3D.Off;\n            Box3D.Box;\n";
    PURR_CHECK(has(bolt, under) && strstr(bolt, under) < floor); // On itself, under Rack, which is off
    PURR_CHECK(has(plank, "        Box2D.Body { angularDamping = 0.05 };\n        Box2D.Off;\n        Box2D.Box { density = 3"));
    bool floor_on = true;
    for (const char *c = floor; floor_on && c < plank; c++) floor_on = strncmp(c, ".Off;", 5) != 0;
    PURR_CHECK(floor_on);
    unity_sources_free(&s);
    // No assembly turns objects off: none of it, and what is saved off is left out
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [] }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 2, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "    entity Floor // Floor\n") && yard && !strstr(yard, ".Off;") && !strstr(yard, "Crate") && !strstr(yard, "Bolt"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef A_BOX_COLLIDER2D
#undef A_RIGIDBODY2D
#undef A_BOX_COLLIDER
#undef A_RIGIDBODY
#undef AN_OFF_OBJECT
}

// What reading the scratch project with the physics packages says on stderr, into `said`
static bool read_saying_with(const unity_package *packages, const int count, char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    unity_sources s;
    const bool read = unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, count, &s);
    unity_sources_free(&s);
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

// A collider of an object under a Rigidbody (a part of that body) saved off, or under an object saved off below the
// body, where the code turns objects off: its part is Off, so its shapes are out of the body until the object is on
// (unity_active.inc, active_body). One that is on isn't, and where no code turns objects off what is saved off is out of
// the match.
PURR_TEST(unity_a_collider_saved_off_in_a_body_is_out_of_it)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
#define A_YARD_OBJECT(id, name, active, children, father) \
        "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" \
        "  m_Name: " name "\n  m_IsActive: " active "\n" \
        "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
        "  m_Father: {fileID: " father "}\n"
#define A_RIGIDBODY(id) \
        "--- !u!114 &" #id "02\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: " #id "00}\n  m_Mass: 1\n  m_UseGravity: 1\n" \
        "  m_IsKinematic: 0\n  m_ImplicitCom: 1\n  m_Constraints: 0\n  m_CollisionDetection: 0\n"
#define A_BOX_COLLIDER(id) \
        "--- !u!65 &" #id "03\nBoxCollider:\n  m_GameObject: {fileID: " #id "00}\n  m_IsTrigger: 0\n  m_Enabled: 1\n" \
        "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n"
#define A_RIGIDBODY2D(id) \
        "--- !u!114 &" #id "02\n" PURR_RIGIDBODY_2D_YAML "  m_GameObject: {fileID: " #id "00}\n  m_BodyType: 0\n  m_Mass: 1\n" \
        "  m_GravityScale: 1\n  m_UseAutoMass: 0\n  m_SleepingMode: 1\n  m_CollisionDetection: 0\n  m_Constraints: 0\n"
#define A_BOX_COLLIDER2D(id) \
        "--- !u!61 &" #id "03\nBoxCollider2D:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n  m_IsTrigger: 0\n" \
        "  m_Offset: {x: 0, y: 0}\n  m_Size: {x: 1, y: 1}\n  m_EdgeRadius: 0\n"
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true }\n");
    // Cart's Rigidbody with Lid (saved off), Shelf (saved off, no collider) with Pin under it, and Wheel (on); Sled's
    // Rigidbody2D with Runner (saved off)
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_YARD_OBJECT(1, "Cart", "1", "\n  - {fileID: 201}\n  - {fileID: 301}\n  - {fileID: 501}", "0") A_RIGIDBODY(1) A_BOX_COLLIDER(1)
        A_YARD_OBJECT(2, "Lid", "0", " []", "101") A_BOX_COLLIDER(2)
        A_YARD_OBJECT(3, "Shelf", "0", "\n  - {fileID: 401}", "101")
        A_YARD_OBJECT(4, "Pin", "1", " []", "301") A_BOX_COLLIDER(4)
        A_YARD_OBJECT(5, "Wheel", "1", " []", "101") A_BOX_COLLIDER(5)
        A_YARD_OBJECT(6, "Sled", "1", "\n  - {fileID: 701}", "0") A_RIGIDBODY2D(6) A_BOX_COLLIDER2D(6)
        A_YARD_OBJECT(7, "Runner", "0", " []", "601") A_BOX_COLLIDER2D(7)
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 601}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00e\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 2, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    static const struct { const char *entity, *part; bool off; } parts[] = {
        {"entity Lid //", "Box3D.Part;\n", true}, {"entity Pin //", "Box3D.Part;\n", true},
        {"entity Wheel //", "Box3D.Part;\n", false}, {"entity Runner //", "Box2D.Part;\n", true}};
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++) {
        const char *at = yard ? strstr(yard, parts[i].entity) : NULL;
        const char *part = at ? strstr(at, parts[i].part) : NULL;
        PURR_REQUIRE(part);
        const char *next = part + strlen(parts[i].part); // The line after it
        next += strspn(next, " ");
        PURR_CHECK((strncmp(next, "Box3D.Off;", 10) == 0 || strncmp(next, "Box2D.Off;", 10) == 0) == parts[i].off);
    }
    unity_sources_free(&s);
    static char said[8192];
    PURR_REQUIRE(read_saying_with(packages, 2, said, sizeof said));
    PURR_CHECK(!strstr(said, "warning"));
    // No assembly turns objects off: what is saved off is out of the match
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [] }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 2, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(yard && !strstr(yard, ".Off;") && !strstr(yard, "Lid") && !strstr(yard, "Runner"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef A_BOX_COLLIDER2D
#undef A_RIGIDBODY2D
#undef A_BOX_COLLIDER
#undef A_RIGIDBODY
#undef A_YARD_OBJECT
}
// Objects under others, where the game's simulated C# turns objects off and asks what is under them (its facts'
// "settles"): the event a turn sends, the test of what is above an object and
// the handler that works out what is under it are the text the lowering writes for a folder's C#, the facts of
// identity-active-children's Game giving the same as its expected Purr; with the packages, each package's Off is added
// and taken away beside Inactive. Shelf, saved off with nothing of its own, is in the match for Pot's sake under it: it
// holds the flag that keeps Pot off. Cupboard, saved off over an empty object, is not. Files by hand, and the C# test's.
PURR_TEST(unity_objects_under_others_off)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}, {PURR_BOX2D_PACKAGE, "Box2D"}};
    char *purr = sys_read_file(PURR_CSHARP_TESTS "/identity-active-children/identity-active-children.purr.expected", NULL);
    const char *lowered = purr ? strstr(purr, "// Unity's objects that are off:") : NULL;
    PURR_REQUIRE(lowered && strstr(lowered, "    event Settle { Entity of; }\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    // The C# test's facts say what its turns send ("enabling", "disabling", "unstarted", "settles"), here said by two
    // assemblies between them
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true, \"enabling\": true, "
        "\"disabling\": true, \"unstarted\": true }\n");
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true, \"settles\": true }\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    const bool same = all && strlen(all) >= strlen(lowered) && strcmp(all + strlen(all) - strlen(lowered), lowered) == 0;
    if (!same) printf("    the build wrote:\n%s\n    not, at its end:\n%s\n", all ? all : "(nothing)", lowered);
    PURR_CHECK(same);
    unity_sources_free(&s);
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 2, &s));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "                    at.Send(Disabling { });\n                    at.Add(Inactive, Box3D.Off, Box2D.Off);\n"));
    PURR_CHECK(has(all, "                at.Send(Enabling { });\n                at.Remove(Inactive, Unawoken, Unstarted, Box3D.Off, Box2D.Off);\n"));
    unity_sources_free(&s);
    // Where no assembly's objects are under others: none of it
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    [Sparse, TickEnd] component InactiveSelf { }\n") && !strstr(all, "Settle"));
    unity_sources_free(&s);
    sys_remove(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX);
    free(purr);
#define AN_UNIT(id, name, active, children, father) \
        AN_OBJECT(id, name, "", active, children, father) \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  health: " #id "\n"
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [\n"
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n"
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n"
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n"
        "  ],\n"
        "  \"shapes\": [" AN_INT "],\n"
        "  \"enums\": [], \"active\": true, \"enabling\": true, \"settles\": true }\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Kitchen.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Shelf", "", "0", "\n  - {fileID: 201}", "0")
        AN_UNIT(2, "Pot", "1", " []", "101")
        AN_OBJECT(3, "Cupboard", "", "0", "\n  - {fileID: 401}", "0")
        AN_OBJECT(4, "Plate", "", "1", " []", "301")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 301}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Kitchen.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *kitchen = text_of(&s, "Assets/Kitchen.unity");
    PURR_CHECK(has(kitchen, "    entity Shelf // Shelf\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n"
                            "        UnityEngine.InactiveSelf;\n        UnityEngine.Inactive;\n        UnityEngine.Unawoken;\n        offered Transform"));
    PURR_CHECK(has(kitchen, "        entity Pot // Pot\n        {\n            UnityEngine.Source { asset = 0, node = 2 };\n"
                            "            UnityEngine.Inactive;\n            UnityEngine.Unawoken;\n            offered Transform"));
    PURR_CHECK(kitchen && !strstr(kitchen, "Cupboard") && !strstr(kitchen, "Plate"));
    unity_sources_free(&s);
    // No assembly turns objects off: Shelf, and Pot under it, are left out
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [\n"
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n"
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n"
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n"
        "  ],\n"
        "  \"shapes\": [" AN_INT "],\n"
        "  \"enums\": [] }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    kitchen = text_of(&s, "Assets/Kitchen.unity");
    PURR_CHECK(!kitchen || (!strstr(kitchen, "Shelf") && !strstr(kitchen, "Pot")));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef AN_UNIT
}
// Scripts saved disabled, where the game's simulated C# reads or writes a class's `enabled` (its facts' "disabled", the
// components that say a script of it is off): each in the match, off, with its
// values. Lit's Unit is enabled (neither), Dim's is saved disabled (both, after its component), and the scene's
// instance of Bulb, whose Unit is enabled on the prefab, disables it (both there, and none on the prefab). Glim's
// Lamp is saved disabled, and no code says a Lamp's `enabled`: it is in the match, on, and the bake says so. Files by
// hand.
PURR_TEST(unity_scripts_saved_disabled)
{
    static const char facts[] =
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [\n"
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n"
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n"
        "      \"requires\": [], \"methods\": [], \"commands\": [], \"disabled\": [\"Unit_Disabled\", \"Unit_Unstarted\"] },\n"
        "    { \"name\": \"Lamp\", \"class\": \"Lamp\", \"file\": \"Assets/Scripts/Lamp.cs\", \"line\": 4, \"transform\": false,\n"
        "      \"fields\": [], \"requires\": [], \"methods\": [], \"commands\": [] }\n"
        "  ],\n"
        "  \"shapes\": [" AN_INT "],\n"
        "  \"enums\": [] }\n";
#define A_SCRIPTED(id, name, guid, enabled, fields) \
        AN_OBJECT(id, name, "", "1", " []", "0") \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: " enabled "\n" \
        "  m_Script: {fileID: 11500000, guid: " guid ", type: 3}\n" fields
#define UNIT_GUID "7e57000000000000000000000000cafe"
#define LAMP_GUID "7e57000000000000000000000000f00f"
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: " UNIT_GUID "\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Lamp.cs.meta", "fileFormatVersion: 2\nguid: " LAMP_GUID "\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Bulb.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_SCRIPTED(1, "Bulb", UNIT_GUID, "1", "  health: 9\n"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Bulb.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Room.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_SCRIPTED(2, "Lit", UNIT_GUID, "1", "  health: 2\n")
        A_SCRIPTED(3, "Dim", UNIT_GUID, "0", "  health: 3\n")
        A_SCRIPTED(4, "Glim", LAMP_GUID, "0", "")
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 102, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: m_Enabled\n      value: 0\n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 201}\n  - {fileID: 301}\n"
        "  - {fileID: 401}\n  - {fileID: 500}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Room.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, "Assets/Room.unity: warning: Glim (\"Glim\") has its Lamp disabled in the Inspector, but it "
                          "still runs, because no simulated code uses its `enabled`. Enable or remove it, or turn it "
                          "on in code: `GetComponent<Lamp>().enabled = true;`\n"));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *bulb = text_of(&s, "Assets/Bulb.prefab");
    PURR_CHECK(has(bulb, "    Unit { health = 9 };\n"));
    PURR_CHECK(bulb && !strstr(bulb, "Unit_Disabled"));
    const char *room = text_of(&s, "Assets/Room.unity");
    PURR_CHECK(has(room, "        Unit { health = 2 };\n    }\n"));
    PURR_CHECK(has(room, "        Unit { health = 3 };\n        Unit_Disabled;\n        Unit_Unstarted;\n    }\n"));
    PURR_CHECK(has(room, "        Unit { health = 9 };\n        Unit_Disabled;\n        Unit_Unstarted;\n    }\n"));
    PURR_CHECK(has(room, "        Lamp;\n    }\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef LAMP_GUID
#undef UNIT_GUID
#undef A_SCRIPTED
}
// What is under an object, where the game's simulated C# asks it (its facts' "children").
// Unit's code asks what is under its own object: under Route's Unit are First, Second (with Pebble under
// it) and Third, none with a script, in Unity's order, which Route's m_Children says and the file's order does not; each
// is an entity, with its place, under the entity above it. In the scene Tower's Muzzle is one too, and Lone, with no
// entity above it, and Stone under Lone are not. With no class asking, the same files have none of it. With an assembly
// asking it of any object ("childrenOfAny") and Unit not, an object under any entity is one, and Lone and Stone still are
// not. Files by hand.
PURR_TEST(unity_children_asked_of_an_object)
{
#define CHILDREN_FACTS(children, any) \
        "{ \"version\": 1, \"assembly\": \"Game\",\n" \
        "  \"identities\": [\n" \
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n" \
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n" \
        children "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
        "  ],\n" \
        "  \"shapes\": [" AN_INT "],\n" \
        "  \"enums\": []" any " }\n"
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, CHILDREN_FACTS("      \"children\": true,\n", ""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Route.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_UNIT(1, "Route", "", "\n  - {fileID: 301}\n  - {fileID: 201}\n  - {fileID: 401}", "0")
        A_PLAIN(2, "Second", "", "\n  - {fileID: 501}", "101")
        A_PLAIN(3, "First", "", " []", "101")
        A_PLAIN(4, "Third", "", " []", "101")
        A_PLAIN(5, "Pebble", "", " []", "201"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Route.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_PLAIN(6, "Lone", "", "\n  - {fileID: 701}", "0")
        A_PLAIN(7, "Stone", "", " []", "601")
        A_UNIT(8, "Tower", "", "\n  - {fileID: 901}", "0")
        A_PLAIN(9, "Muzzle", "", " []", "801")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 601}\n  - {fileID: 801}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *route = text_of(&s, "Assets/Route.prefab");
    PURR_CHECK(has(route, "    entity First // First\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n"
                          "        offered Transform"));
    PURR_CHECK(has(route, "    entity Second // Second\n    {\n        UnityEngine.Source { asset = 0, node = 2 };\n"
                          "        offered Transform"));
    PURR_CHECK(has(route, "        entity Pebble // Pebble\n        {\n            UnityEngine.Source { asset = 0, node = 3 };\n"
                          "            offered Transform"));
    PURR_CHECK(has(route, "    entity Third // Third\n    {\n        UnityEngine.Source { asset = 0, node = 4 };\n"
                          "        offered Transform"));
    // Unity's order, Pebble under Second
    const char *first = route ? strstr(route, "entity First") : NULL, *second = route ? strstr(route, "entity Second") : NULL;
    const char *pebble = route ? strstr(route, "entity Pebble") : NULL, *third = route ? strstr(route, "entity Third") : NULL;
    PURR_CHECK(first && second && pebble && third && first < second && second < pebble && pebble < third);
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "        entity Muzzle // Muzzle\n"));
    PURR_CHECK(yard && !strstr(yard, "Lone") && !strstr(yard, "Stone"));
    unity_sources_free(&s);
    // No class asks: none of it
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, CHILDREN_FACTS("", ""));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    route = text_of(&s, "Assets/Route.prefab");
    PURR_CHECK(has(route, "prefab Route\n"));
    PURR_CHECK(route && !strstr(route, "First") && !strstr(route, "Second") && !strstr(route, "Pebble") && !strstr(route, "Third"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "    entity Tower // Tower\n"));
    PURR_CHECK(yard && !strstr(yard, "Muzzle") && !strstr(yard, "Lone") && !strstr(yard, "Stone"));
    unity_sources_free(&s);
    // Asked of any object, by another assembly: every object under an entity
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"childrenOfAny\": true }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    route = text_of(&s, "Assets/Route.prefab");
    PURR_CHECK(has(route, "        entity Pebble // Pebble\n"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "        entity Muzzle // Muzzle\n"));
    PURR_CHECK(yard && !strstr(yard, "Lone") && !strstr(yard, "Stone"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef CHILDREN_FACTS
}

// A canvas's panel in a field the simulation only turns on and off (the facts' "turned") is an entity with no Transform,
// as its layout places it and not what the file says: Unity's stays where it is. A plain object's field has one, and so
// has a panel another field asks the place of.
PURR_TEST(unity_a_panel_the_match_turns_stays_where_its_layout_has_it)
{
#define A_PANEL(id, name) \
        "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
        "--- !u!224 &" #id "01\nRectTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Game\",\n"
        "  \"identities\": [\n"
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n"
        "      \"fields\": [{ \"name\": \"over\", \"key\": \"over\", \"kind\": \"state\", \"serialized\": true, \"turned\": true, \"shape\": 0 },\n"
        "        { \"name\": \"blade\", \"key\": \"blade\", \"kind\": \"state\", \"serialized\": true, \"turned\": true, \"shape\": 0 },\n"
        "        { \"name\": \"menu\", \"key\": \"menu\", \"kind\": \"state\", \"serialized\": true, \"turned\": true, \"shape\": 0 },\n"
        "        { \"name\": \"anchor\", \"key\": \"anchor\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n"
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n"
        "  ],\n"
        "  \"shapes\": [{ \"form\": \"entity\", \"type\": \"Entity\" }], \"enums\": [], \"active\": true }\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OBJECT(1, "Referee", "", "1", " []", "0")
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n"
        "  over: {fileID: 200}\n  blade: {fileID: 300}\n  menu: {fileID: 400}\n  anchor: {fileID: 401}\n"
        A_PANEL(2, "Over") AN_OBJECT(3, "Blade", "", "1", " []", "0") A_PANEL(4, "Menu")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 201}\n"
        "  - {fileID: 301}\n  - {fileID: 401}\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "over = Over, blade = Blade, menu = Menu, anchor = Menu"));
    PURR_CHECK(has(yard, "    entity Over // Over\n    {\n        UnityEngine.Source { asset = 0, node = 2 };\n    }\n"));
    PURR_CHECK(has(yard, "    entity Blade // Blade\n    {\n        UnityEngine.Source { asset = 0, node = 3 };\n        offered Transform"));
    PURR_CHECK(has(yard, "    entity Menu // Menu\n    {\n        UnityEngine.Source { asset = 0, node = 4 };\n        offered Transform"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef A_PANEL
}

// An object a simulated field is set to is an entity (unity_referenced.inc), an empty one with nothing on it too: a
// Transform's and a GameObject's alike (the same reference), one of a list, one in a struct, one under an object that is
// none. A field only Unity's side reads (`panel`,
// kind "unity") makes none, an object no field names is none, and one taken out of the list is none at the next bake.
// With code that asks what is under any entity's object, what is under a referenced one is too. An object off, or under
// one that is, is in no match: an error that says which to turn on. Files by hand.
PURR_TEST(unity_objects_fields_are_set_to_are_entities)
{
#define REFERENCED_FACTS(any) \
        "{ \"version\": 1, \"assembly\": \"Game\",\n" \
        "  \"identities\": [\n" \
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n" \
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 },\n" \
        "        { \"name\": \"home\", \"key\": \"home\", \"kind\": \"state\", \"serialized\": true, \"shape\": 1 },\n" \
        "        { \"name\": \"points\", \"key\": \"points\", \"kind\": \"state\", \"serialized\": true, \"shape\": 2 },\n" \
        "        { \"name\": \"wave\", \"key\": \"wave\", \"kind\": \"state\", \"serialized\": true, \"shape\": 3 },\n" \
        "        { \"name\": \"panel\", \"key\": \"panel\", \"kind\": \"unity\", \"serialized\": true, \"shape\": 1 }],\n" \
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
        "  ],\n" \
        "  \"shapes\": [" AN_INT ", { \"form\": \"entity\", \"type\": \"Entity\" },\n" \
        "    { \"form\": \"list\", \"type\": \"List<Entity>\", \"element\": 1 },\n" \
        "    { \"form\": \"struct\", \"type\": \"Wave\", \"fields\": [{ \"name\": \"from\", \"key\": \"from\", \"shape\": 1 }] }],\n" \
        "  \"enums\": []" any " }\n"
#define REFERENCED_YARD(points, home) \
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" \
        A_UNIT(1, "Spawner", "", " []", "0") \
        "  home: {fileID: " home "}\n  points:\n" points "  wave:\n    from: {fileID: 601}\n  panel: {fileID: 700}\n" \
        A_PLAIN(2, "Points", "", "\n  - {fileID: 301}\n  - {fileID: 401}", "0") \
        A_PLAIN(3, "North", "", "\n  - {fileID: 501}", "201") \
        A_PLAIN(4, "South", "", " []", "201")
    // (In two parts: a literal is at most 4095 characters)
    static const char rest[] =
        A_PLAIN(5, "Pebble", "", " []", "301")
        A_PLAIN(6, "Gate", "", " []", "0")
        A_PLAIN(7, "Panel", "", " []", "0")
        AN_OBJECT(8, "Shed", "", "0", "\n  - {fileID: 901}", "0")
        A_PLAIN(9, "Hook", "", " []", "801")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 201}\n"
        "  - {fileID: 601}\n  - {fileID: 701}\n  - {fileID: 801}\n";
    static char yard_text[16384];
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, REFERENCED_FACTS(""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    snprintf(yard_text, sizeof yard_text, "%s%s", REFERENCED_YARD("  - {fileID: 301}\n  - {fileID: 401}\n", "200"), rest);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", yard_text);
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "home = Points, points = [Points.North, Points.South], wave = Wave { from = Gate } };\n"));
    PURR_CHECK(has(yard, "    entity Points // Points\n") && has(yard, "        entity North // North\n"));
    PURR_CHECK(has(yard, "        entity South // South\n") && has(yard, "    entity Gate // Gate\n"));
    PURR_CHECK(yard && !strstr(yard, "Pebble") && !strstr(yard, "Panel") && !strstr(yard, "Hook"));
    PURR_CHECK(s.objects && strstr(s.objects, "\"why\": [\"referenced\"]"));
    unity_sources_free(&s);
    // South is taken out of the list, and nothing names Points: North alone is one, at the scene's top
    snprintf(yard_text, sizeof yard_text, "%s%s", REFERENCED_YARD("  - {fileID: 301}\n", "0"), rest);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", yard_text);
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "points = [North], ") && has(yard, "    entity North // North\n"));
    PURR_CHECK(yard && !strstr(yard, "South") && !strstr(yard, "entity Points") && !strstr(yard, "Pebble"));
    unity_sources_free(&s);
    // Code asks what is under any entity's object: under North, Pebble
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, REFERENCED_FACTS(", \"childrenOfAny\": true"));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "        entity Pebble // Pebble\n") && yard && !strstr(yard, "South"));
    unity_sources_free(&s);
    // An object under one that is off: in the match, off, and the one above it, which is nothing of the match's, isn't
    snprintf(yard_text, sizeof yard_text, "%s%s", REFERENCED_YARD("  - {fileID: 901}\n", "0"), rest);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", yard_text);
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "points = [Hook], ") && yard && !strstr(yard, "entity Shed") && !strstr(yard, "InactiveSelf"));
    const char *hook = yard ? strstr(yard, "    entity Hook // Hook\n") : NULL;
    PURR_CHECK(has(hook, "        UnityEngine.Inactive;\n        UnityEngine.Dormant;\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef REFERENCED_FACTS
#undef REFERENCED_YARD
}

// An object saved off is in the match, off, where a simulated field is set to it, in a game that turns nothing off: with
// what is on under it (Blade) and not what is off (Rust) or what is beside it under the one that keeps it off (Coil),
// its body out of the physics, and its own fields gone through in turn (Turret's home is Nest, off too). One no field
// names stays out (Spare). An assembly that leaves such objects out of its code (`"leavesOff"`) has what it names
// declared whatever the assets hold. One a prefab's instance took away is in no match, and said.
PURR_TEST(unity_inactive_objects_fields_are_set_to_are_in_the_match_off)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
#define HELD_FACTS(more) \
        "{ \"version\": 1, \"assembly\": \"Game\",\n" \
        "  \"identities\": [\n" \
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n" \
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 },\n" \
        "        { \"name\": \"home\", \"key\": \"home\", \"kind\": \"state\", \"serialized\": true, \"shape\": 1 }],\n" \
        "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
        "  ],\n" \
        "  \"shapes\": [" AN_INT ", { \"form\": \"entity\", \"type\": \"Entity\" }],\n" \
        "  \"enums\": []" more " }\n"
#define AN_OFF_UNIT(id, name, active, home, children, father) \
        AN_OBJECT(id, name, "", active, children, father) \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  health: 3\n  home: {fileID: " home "}\n"
#define YARD(home) \
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" \
        AN_OFF_UNIT(1, "Spawner", "1", home, " []", "0") \
        AN_OBJECT(2, "Shed", "", "0", "\n  - {fileID: 301}\n  - {fileID: 601}", "0") \
        AN_OFF_UNIT(3, "Turret", "0", "801", "\n  - {fileID: 401}\n  - {fileID: 501}", "201") \
        "--- !u!65 &303\nBoxCollider:\n  m_GameObject: {fileID: 300}\n  m_IsTrigger: 0\n  m_Enabled: 1\n" \
        "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n" \
        AN_OFF_UNIT(4, "Blade", "1", "0", " []", "301")
    // (In two parts: a literal is at most 4095 characters)
    static const char rest[] =
        AN_OFF_UNIT(5, "Rust", "0", "0", " []", "301")
        AN_OFF_UNIT(6, "Coil", "1", "0", " []", "201")
        AN_OFF_UNIT(7, "Spare", "0", "0", " []", "0")
        AN_OBJECT(8, "Nest", "", "0", " []", "0")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 201}\n"
        "  - {fileID: 701}\n  - {fileID: 801}\n";
    static char text[16384];
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, HELD_FACTS(", \"leavesOff\": true"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    snprintf(text, sizeof text, "%s%s", YARD("300"), rest);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", text);
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 1, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_REQUIRE(yard);
    PURR_CHECK(has(yard, "        Unit { health = 3, home = Turret };\n") && has(yard, "        Unit { health = 3, home = Nest };\n"));
    const char *turret = strstr(yard, "    entity Turret // Turret\n"), *blade = strstr(yard, "        entity Blade // Blade\n");
    const char *nest = strstr(yard, "    entity Nest // Nest\n");
    PURR_REQUIRE(turret && blade && nest && turret < blade && blade < nest);
    static const char off[] = "        UnityEngine.InactiveSelf;\n        UnityEngine.Inactive;\n        UnityEngine.Dormant;\n";
    PURR_CHECK(has(turret, off) && strstr(turret, off) < blade && has(nest, off));
    PURR_CHECK(has(turret, "        Box3D.Off;\n") && strstr(turret, "        Box3D.Off;\n") < nest);
    // Blade's own flag is on: it is off by Turret's
    PURR_CHECK(has(blade, "            UnityEngine.Inactive;\n            UnityEngine.Dormant;\n") && strstr(blade, "InactiveSelf") > nest);
    PURR_CHECK(!strstr(yard, "Rust") && !strstr(yard, "Coil") && !strstr(yard, "Spare") && !strstr(yard, "entity Shed"));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(declared, "    [Sparse, TickEnd] component InactiveSelf { }\n    [TickEnd] component Inactive { }\n    [Sparse] component Dormant { }\n}\n"));
    PURR_CHECK(declared && !strstr(declared, "Unawoken"));
    PURR_CHECK(s.objects && strstr(s.objects, "\"why\": [\"referenced\", \"keptOff\"]"));
    unity_sources_free(&s);
    // No field is set to one: all of them out, and Unity's side has no InactiveSelf to look for each frame
    snprintf(text, sizeof text, "%s%s", YARD("0"), rest);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", text);
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 1, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(yard && !strstr(yard, "Turret") && !strstr(yard, "Nest") && !strstr(yard, "Inactive"));
    PURR_CHECK(has(declared, "namespace UnityEngine\n{\n    [TickEnd] component Inactive { }\n    [Sparse] component Dormant { }\n}\n"));
    unity_sources_free(&s);
    // Another assembly turns objects off: all of them in the match, as ones that can be turned on
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"active\": true }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 1, &s));
    yard = text_of(&s, "Assets/Yard.unity");
    declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(yard, "entity Spare // Spare\n") && has(yard, "UnityEngine.Unawoken;\n") && yard && !strstr(yard, "Dormant"));
    PURR_CHECK(has(declared, "    [Sparse] component Unawoken { }\n    [Sparse] component Dormant { }\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    // A prefab's own root is made on however it was saved, and an object of it a field is set to is off
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, HELD_FACTS(""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rig.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        AN_OFF_UNIT(1, "Rig", "0", "200", "\n  - {fileID: 201}\n  - {fileID: 301}", "0")
        AN_OBJECT(2, "Grip", "", "0", " []", "101")
        AN_OFF_UNIT(3, "Arm", "1", "0", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rig.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" AN_OFF_UNIT(1, "Spawner", "1", "0", " []", "0"));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 1, &s));
    const char *rig = text_of(&s, "Assets/Rig.prefab");
    const char *grip = rig ? strstr(rig, "    entity Grip // Grip\n") : NULL;
    const char *arm = rig ? strstr(rig, "    entity Arm // Arm\n") : NULL;
    PURR_REQUIRE(grip && arm && grip < arm);
    PURR_CHECK(strstr(rig, "Inactive") > grip && has(grip, off) && strstr(grip, off) < arm && !strstr(arm, "Inactive"));
    unity_sources_free(&s);
    // The scene's instance of it, on, takes Grip away
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &700\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 100, guid: 7e57000000000000000000000000beef, type: 3}\n      propertyPath: m_IsActive\n      value: 1\n"
        "      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n"
        "    m_RemovedGameObjects:\n    - {fileID: 200, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 700}\n");
    char said[2048];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, "Assets/Yard.unity: error: Rig (\"Rig\")'s Unit.home is set to Grip, which is removed from its prefab "
                          "instance, so it isn't in the simulation. Restore it, or set the field to another object\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef HELD_FACTS
#undef AN_OFF_UNIT
#undef YARD
}

// An object saved off is in the match, off, where the code's searches find it as Unity's do, in a game that turns nothing
// off: what is under an object whose children are asked (Muzzle, the Tip on it, and Arm), what `transform.Find`'s path names
// (Muzzle and its Tip) and every Unit where a search for them takes the ones that are off (`"findsOff"`: Arm, Spare, and
// Rust, which is off by its Shed's flag alone). What is under one that nothing finds stays out with it (Cell, under Spare),
// and so does what `GameObject.Find` names, which finds nothing that is off.
PURR_TEST(unity_inactive_objects_the_code_finds_are_in_the_match_off)
{
#define FOUND_FACTS(own, more) \
        "{ \"version\": 1, \"assembly\": \"Game\",\n" \
        "  \"identities\": [\n" \
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n" \
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n" \
        own "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
        "  ],\n" \
        "  \"shapes\": [" AN_INT "],\n" \
        "  \"enums\": [], \"leavesOff\": true" more " }\n"
#define A_SAVED_UNIT(id, name, active, children, father) \
        AN_OBJECT(id, name, "", active, children, father) \
        "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
        "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  health: 3\n"
    static const struct {
        const char *facts, *in[3], *out[6];
    } asked[] = {
        {FOUND_FACTS("", ""), {0}, {"Muzzle", "Tip", "Arm", "Spare", "Cell", "Rust"}},
        {FOUND_FACTS("      \"children\": true,\n", ""), {"Muzzle", "Tip", "Arm"}, {"Spare", "Cell", "Rust"}},
        {FOUND_FACTS("      \"finds\": true,\n", ", \"names\": [{ \"name\": \"Muzzle\", \"id\": \"Muzzle\" }, { \"name\": \"Tip\", \"id\": \"Tip\" }],\n"
             "  \"paths\": [{ \"path\": [\"Muzzle\", \"Tip\"] }, { \"path\": [\"Spare\"], \"scene\": true }]"),
         {"Muzzle", "Tip"}, {"Arm", "Spare", "Cell", "Rust"}},
        {FOUND_FACTS("", ", \"findsOff\": true"), {"Arm", "Spare", "Rust"}, {"Muzzle", "Tip", "Cell"}},
    };
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_SAVED_UNIT(1, "Spawner", "1", "\n  - {fileID: 201}\n  - {fileID: 401}", "0")
        AN_OBJECT(2, "Muzzle", "", "0", "\n  - {fileID: 301}", "101") AN_OBJECT(3, "Tip", "", "1", " []", "201")
        A_SAVED_UNIT(4, "Arm", "0", " []", "101")
        A_SAVED_UNIT(5, "Spare", "0", "\n  - {fileID: 601}", "0") AN_OBJECT(6, "Cell", "", "1", " []", "501")
        AN_OBJECT(7, "Shed", "", "0", "\n  - {fileID: 801}", "0") A_SAVED_UNIT(8, "Rust", "1", " []", "701")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 501}\n  - {fileID: 701}\n");
    for (size_t i = 0; i < sizeof asked / sizeof asked[0]; i++) {
        sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, asked[i].facts);
        unity_sources s;
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
        const char *yard = text_of(&s, "Assets/Yard.unity"), *declared = text_of(&s, UNITY_SOURCE_PATH);
        PURR_REQUIRE(yard && declared);
        char entity[64];
        for (int k = 0; k < 3 && asked[i].in[k]; k++) {
            snprintf(entity, sizeof entity, "entity %s // %s\n", asked[i].in[k], asked[i].in[k]);
            const char *found = strstr(yard, entity);
            PURR_REQUIRE(found);
            // Off by its own flag, but for the two whose own is on: each has the marks before the next entity's
            const char *next = strstr(found + 1, "entity "), *off = strstr(found, "UnityEngine.Inactive;"), *own = strstr(found, "UnityEngine.InactiveSelf;");
            const bool on = strcmp(asked[i].in[k], "Tip") == 0 || strcmp(asked[i].in[k], "Rust") == 0;
            PURR_CHECK(off && (!next || off < next) && has(off, "UnityEngine.Dormant;\n"));
            PURR_CHECK(on == (!own || (next && own > next)));
        }
        for (int k = 0; k < 6 && asked[i].out[k]; k++) {
            snprintf(entity, sizeof entity, "// %s\n", asked[i].out[k]);
            PURR_CHECK(!strstr(yard, entity));
        }
        PURR_CHECK(has(yard, "entity Spawner // Spawner\n") && has(declared, "    [Sparse] component Dormant { }\n"));
        PURR_CHECK((i > 0) == (strstr(declared, "component InactiveSelf") != NULL));
        unity_sources_free(&s);
    }
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef FOUND_FACTS
#undef A_SAVED_UNIT
}

// The objects the game's simulated C# finds by name (unity_names.inc): Unit finds under its own object
// (`transform.Find("Muzzle")`, `transform.Find("Body/Turret")`), and other code finds from the scene
// (`GameObject.Find("DropOff")`, `GameObject.Find("/Base/Pad")`). The objects on those paths are entities, an empty one
// too, each with its name's component; a same-named object off the path is not (Spare; Decoy's Base and Pad, under
// another top object; Lone's Muzzle, under no finder). A prefab's own top object is named as `Instantiate` names what
// it makes, "Gun(Clone)". The scene's own entity, which is no object, has SceneTop while a path is rooted, and the
// prefab's top object, an object, never. Without the class's `finds` nothing is found under it; with `findsOfAny` it is
// found under any entity; with no rooted path, no SceneTop; with no name found, none of it is in the bake. Where code asks
// what is above an object (`"sceneTop": true`), the scene's own entity has SceneTop with no name found, and an object in a
// plain GameObject of the scene has Grouped: one at its top hasn't, nor has one under an entity, nor any of a prefab.
static int times(const char *in, const char *what)
{
    int count = 0;
    for (const char *at = in ? strstr(in, what) : NULL; at; at = strstr(at + 1, what)) count++;
    return count;
}

PURR_TEST(unity_names_found_in_code)
{
#define NAMES_FACTS(finds, names) \
        "{ \"version\": 1, \"assembly\": \"Game\",\n" \
        "  \"identities\": [\n" \
        "    { \"name\": \"Unit\", \"class\": \"Unit\", \"file\": \"Assets/Scripts/Unit.cs\", \"line\": 4, \"transform\": false,\n" \
        "      \"fields\": [{ \"name\": \"health\", \"key\": \"health\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n" \
        finds "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
        "  ],\n" \
        "  \"shapes\": [" AN_INT "],\n" \
        "  \"enums\": []" names " }\n"
#define NAMES \
        ",\n  \"names\": [{ \"name\": \"Base\", \"id\": \"Base\" }, { \"name\": \"Body\", \"id\": \"Body\" },\n" \
        "    { \"name\": \"DropOff\", \"id\": \"DropOff\" }, { \"name\": \"Gun(Clone)\", \"id\": \"Gun_0028Clone_0029\" },\n" \
        "    { \"name\": \"Muzzle\", \"id\": \"Muzzle\" }, { \"name\": \"Pad\", \"id\": \"Pad\" }, { \"name\": \"Turret\", \"id\": \"Turret\" }]"
#define PATHS(more) \
        ",\n  \"paths\": [{ \"path\": [\"Muzzle\"] }, { \"path\": [\"Body\", \"Turret\"] }, { \"path\": [\"DropOff\"], \"scene\": true },\n" \
        "    { \"path\": [\"Base\", \"Pad\"], \"scene\": true, \"rooted\": true }" more "]"
    static const char declared[] =
        "// The names the game's C# finds Unity's objects by: an entity has a name's component where its object has the name\n"
        "namespace UnityEngine.Names\n{\n    component Base { }\n    component Body { }\n    component DropOff { }\n"
        "    component Gun_0028Clone_0029 { }\n    component Muzzle { }\n    component Pad { }\n    component Turret { }\n}\n"
        "\n// A scene's own entity, which is no object: the objects under it are at the top of the scene, but for those in a\n"
        "// GameObject the match has nothing of (Grouped)\n"
        "namespace UnityEngine\n{\n    component SceneTop { }\n    [Sparse] component Grouped { }\n}\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
                   NAMES_FACTS("      \"finds\": true,\n", NAMES PATHS("")));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gun.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_UNIT(1, "Gun", "", "\n  - {fileID: 201}\n  - {fileID: 401}\n  - {fileID: 501}", "0")
        A_PLAIN(2, "Body", "", "\n  - {fileID: 301}", "101")
        A_PLAIN(3, "Turret", "", " []", "201")
        A_PLAIN(4, "Muzzle", "", " []", "101")
        A_PLAIN(5, "Spare", "", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gun.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_PLAIN(6, "DropOff", "", " []", "0")
        A_PLAIN(7, "Base", "", "\n  - {fileID: 801}", "0")
        A_PLAIN(8, "Pad", "", " []", "701")
        A_PLAIN(9, "Decoy", "", "\n  - {fileID: 1001}", "0")
        A_PLAIN(10, "Base", "", "\n  - {fileID: 1101}", "901")
        A_PLAIN(11, "Pad", "", " []", "1001")
        A_UNIT(12, "Tower", "", "\n  - {fileID: 1301}", "0")
        A_PLAIN(13, "Muzzle", "", " []", "1201")
        A_PLAIN(14, "Lone", "", "\n  - {fileID: 1501}", "0")
        A_PLAIN(15, "Muzzle", "", " []", "1401")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 601}\n  - {fileID: 701}\n"
        "  - {fileID: 901}\n  - {fileID: 1201}\n  - {fileID: 1401}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && strlen(all) > sizeof declared && strcmp(all + strlen(all) - (sizeof declared - 1), declared) == 0);
    const char *gun = text_of(&s, "Assets/Gun.prefab");
    PURR_CHECK(has(gun, "prefab Gun\n{\n    UnityEngine.Source { asset = 0, node = 0 };\n    UnityEngine.Names.Gun_0028Clone_0029;\n"));
    PURR_CHECK(has(gun, "    entity Body // Body\n    {\n        UnityEngine.Source { asset = 0, node = 1 };\n"
                        "        UnityEngine.Names.Body;\n"));
    PURR_CHECK(has(gun, "        entity Turret // Turret\n        {\n            UnityEngine.Source { asset = 0, node = 2 };\n"
                        "            UnityEngine.Names.Turret;\n"));
    PURR_CHECK(has(gun, "    entity Muzzle // Muzzle\n    {\n        UnityEngine.Source { asset = 0, node = 3 };\n"
                        "        UnityEngine.Names.Muzzle;\n"));
    PURR_CHECK(gun && !strstr(gun, "Spare"));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "    entity DropOff // DropOff\n"));
    PURR_CHECK(has(yard, "UnityEngine.Names.DropOff;\n"));
    PURR_CHECK(has(yard, "    entity Base // Base\n"));
    PURR_CHECK(has(yard, "        entity Pad // Pad\n"));
    PURR_CHECK(has(yard, "        entity Muzzle // Muzzle\n"));
    PURR_CHECK(yard && !strstr(yard, "Decoy") && !strstr(yard, "Lone"));
    PURR_CHECK(times(yard, "entity Base") == 1 && times(yard, "entity Pad") == 1 && times(yard, "entity Muzzle") == 1);
    PURR_CHECK(has(yard, "prefab Yard\n{\n    UnityEngine.Source { asset = 1, node = 0 };\n    UnityEngine.SceneTop;\n"));
    PURR_CHECK(times(yard, "SceneTop") == 1 && gun && !strstr(gun, "SceneTop"));
    unity_sources_free(&s);
    // Unit doesn't find under its own: nothing is found under it, and the scene's paths are as they were. Found as
    // "Gun(Clone)/Muzzle" from the scene, the prefab's Muzzle is an entity, and Tower's isn't
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
                   NAMES_FACTS("", NAMES PATHS(", { \"path\": [\"Gun(Clone)\", \"Muzzle\"], \"scene\": true }")));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    gun = text_of(&s, "Assets/Gun.prefab");
    PURR_CHECK(has(gun, "    entity Muzzle // Muzzle\n"));
    PURR_CHECK(gun && !strstr(gun, "Body") && !strstr(gun, "Turret") && !strstr(gun, "Spare"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "    entity DropOff // DropOff\n"));
    PURR_CHECK(has(yard, "        entity Pad // Pad\n"));
    PURR_CHECK(yard && !strstr(yard, "Muzzle"));
    unity_sources_free(&s);
    // Another assembly finds under an object that may be any entity's: under Tower too, and still not under Lone
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, NAMES_FACTS("", NAMES PATHS("")));
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX,
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [], \"findsOfAny\": true }\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    gun = text_of(&s, "Assets/Gun.prefab");
    PURR_CHECK(has(gun, "        entity Turret // Turret\n"));
    PURR_CHECK(has(gun, "    entity Muzzle // Muzzle\n"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "        entity Muzzle // Muzzle\n"));
    PURR_CHECK(yard && !strstr(yard, "Lone") && times(yard, "entity Muzzle") == 1);
    unity_sources_free(&s);
    // No path from a scene's top: the scene's own entity has no SceneTop, and none is declared
    sys_remove(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
                   NAMES_FACTS("", NAMES ",\n  \"paths\": [{ \"path\": [\"DropOff\"], \"scene\": true }]"));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && strstr(all, "namespace UnityEngine.Names\n") && !strstr(all, "SceneTop"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "    entity DropOff // DropOff\n"));
    PURR_CHECK(yard && !strstr(yard, "SceneTop"));
    unity_sources_free(&s);
    // No code finds by a name: none of it, and nothing declared
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, NAMES_FACTS("      \"finds\": true,\n", ""));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && !strstr(all, "Names"));
    gun = text_of(&s, "Assets/Gun.prefab");
    PURR_CHECK(has(gun, "prefab Gun\n{\n    UnityEngine.Source { asset = 0, node = 0 };\n"));
    PURR_CHECK(gun && !strstr(gun, "Names") && !strstr(gun, "Muzzle") && !strstr(gun, "Body"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(yard && !strstr(yard, "Names") && !strstr(yard, "DropOff") && !strstr(yard, "Base") && !strstr(yard, "Muzzle"));
    PURR_CHECK(yard && !strstr(yard, "SceneTop"));
    unity_sources_free(&s);
    // ...and none, but code that asks an object's parent or root
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX,
                   NAMES_FACTS("", ",\n  \"sceneTop\": true"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_UNIT(6, "Tower", "", "\n  - {fileID: 701}", "0")
        A_PLAIN(7, "Floor", "", "\n  - {fileID: 801}", "601")
        A_UNIT(8, "Lamp", "", " []", "701")
        A_PLAIN(9, "Props", "", "\n  - {fileID: 1001}", "0")
        A_PLAIN(10, "Shelf", "", "\n  - {fileID: 1101}", "901")
        A_UNIT(11, "Vase", "", " []", "1001")
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 601}\n  - {fileID: 901}\n");
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(times(all, "component SceneTop { }") == 1 && times(all, "component Grouped { }") == 1 && !strstr(all, "Names\n{\n    component"));
    gun = text_of(&s, "Assets/Gun.prefab");
    PURR_CHECK(gun && !strstr(gun, "SceneTop") && !strstr(gun, "Grouped"));
    yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "prefab Yard\n{\n    UnityEngine.Source { asset = 1, node = 0 };\n    UnityEngine.SceneTop;\n"));
    PURR_CHECK(has(yard, "    entity Vase // Vase\n    {\n        UnityEngine.Source { asset = 1, node = 3 };\n        UnityEngine.Grouped;\n"));
    PURR_CHECK(times(yard, "SceneTop") == 1 && times(yard, "Grouped") == 1);
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef PATHS
#undef NAMES
#undef NAMES_FACTS
}
#undef A_UNIT
// A project whose Spawner makes entities from prefabs its fields hold (kind "prefab" in its facts, as the lowering
// writes a field handed to Instantiate): Wolf, in a folder, with an Enemy on its root; Pack, whose root has no class
// and whose Cub, under it, has an Enemy; Spark, with no simulated class on any object (an effect); a model, which is
// no prefab; and Nest, whose Spawner's fields are `fields`, with `scene` a scene's text beside them where it has one.
// Files written by hand, as Unity writes a reference to an asset's object: its ID there, the asset's GUID, type 3.
#define GUID_ENEMY "7e5700000000000000000000000000e1"
#define GUID_SPAWNER "7e5700000000000000000000000000e2"
#define GUID_WOLF "7e5700000000000000000000000000a1"
#define GUID_PACK "7e5700000000000000000000000000a2"
#define GUID_SPARK "7e5700000000000000000000000000a3"
#define GUID_MODEL "7e5700000000000000000000000000a4"
#define GUID_NEST "7e5700000000000000000000000000a5"
#define PREFAB_OBJECT(id, name, children, father, script) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  - component: {fileID: " #id "02}\n" \
    "  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
    "  m_Father: {fileID: " father "}\n" script
#define SCRIPT_OF(id, guid, fields) \
    "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " guid ", type: 3}\n" fields
#define YAML_HEAD "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
#define META(guid) "fileFormatVersion: 2\nguid: " guid "\n"
#define PREFAB_FIELD(name, shape, spawned) \
    "{\"name\": \"" name "\", \"key\": \"" name "\", \"formerly\": [], \"kind\": \"prefab\", \"serialized\": true, " \
    "\"lowered\": true, \"shape\": " #shape ", \"default\": \"default\"" spawned "}"
#define SPAWNED(line) ", \"spawned\": {\"file\": \"Assets/Scripts/Spawner.cs\", \"line\": " #line "}"

static void spawner_project(const char *fields, const char *scene)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Enemy\", \"class\": \"Enemy\", \"file\": \"Assets/Scripts/Enemy.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"hp\", \"key\": \"hp\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"lowered\": true, "
        "\"shape\": 0, \"default\": \"1\"}], \"requires\": [], \"methods\": [], \"commands\": []}, "
        "{\"name\": \"Spawner\", \"class\": \"Spawner\", \"file\": \"Assets/Scripts/Spawner.cs\", \"line\": 6, \"fields\": ["
        PREFAB_FIELD("enemyPrefab", 1, SPAWNED(12)) ", " PREFAB_FIELD("anyPrefab", 2, SPAWNED(13)) ", "
        PREFAB_FIELD("shotPrefab", 1, SPAWNED(14)) ", " PREFAB_FIELD("waves", 3, SPAWNED(15)) ", "
        "{\"name\": \"wave\", \"key\": \"wave\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 4, \"default\": \"default\"}, "
        "{\"name\": \"target\", \"key\": \"target\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 5, \"default\": \"default\"}], \"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}, "
        "{\"form\": \"prefab\", \"type\": \"Prefab<Enemy>\", \"of\": \"Enemy\"}, {\"form\": \"prefab\", \"type\": \"Prefab\"}, "
        "{\"form\": \"list\", \"type\": \"List<Prefab<Enemy>>\", \"element\": 1}, "
        "{\"form\": \"struct\", \"type\": \"Wave\", \"fields\": [{\"name\": \"what\", \"key\": \"what\", \"shape\": 1}, "
        "{\"name\": \"count\", \"key\": \"count\", \"shape\": 0}]}, "
        "{\"form\": \"entity\", \"type\": \"Entity<Enemy>\", \"of\": \"Enemy\"}], \"enums\": []}\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Enemies");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Enemy.cs.meta", META(GUID_ENEMY));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Spawner.cs.meta", META(GUID_SPAWNER));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Enemies/Wolf.prefab",
        YAML_HEAD PREFAB_OBJECT(1, "Wolf", " []", "0", SCRIPT_OF(1, GUID_ENEMY, "  hp: 20\n")));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Enemies/Wolf.prefab.meta", META(GUID_WOLF));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pack.prefab",
        YAML_HEAD PREFAB_OBJECT(1, "Pack", "\n  - {fileID: 201}", "0", "")
        PREFAB_OBJECT(2, "Cub", " []", "101", SCRIPT_OF(2, GUID_ENEMY, "  hp: 5\n")));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pack.prefab.meta", META(GUID_PACK));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Spark.prefab", YAML_HEAD PREFAB_OBJECT(1, "Spark", " []", "0", ""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Spark.prefab.meta", META(GUID_SPARK));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Model.fbx", "a model\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Model.fbx.meta", META(GUID_MODEL));
    char nest[4096];
    snprintf(nest, sizeof nest, "%s%s%s",
        YAML_HEAD PREFAB_OBJECT(1, "Nest", "\n  - {fileID: 201}", "0", SCRIPT_OF(1, GUID_SPAWNER, "")), fields,
        PREFAB_OBJECT(2, "Egg", " []", "101", SCRIPT_OF(2, GUID_ENEMY, "  hp: 1\n")));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Nest.prefab", nest);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Nest.prefab.meta", META(GUID_NEST));
    if (scene) {
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", scene);
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", META("7e5700000000000000000000000000a6"));
    }
}

// A key set in the Inspector (unity_keys.inc): a KeyCode field the game's code reads as a key is read through a
// function of its own with a `switch` over the keys it can be, which are the one it is declared with and those the
// code gives it by name (each assembly's facts: one that declares it, another that reads it and gives it a key) and
// those Unity saved for its objects in the prefabs and scenes. The functions are declared in Unity.purr once, as a
// folder's lowering writes them.
#define KEY_CODES \
    "  \"key_codes\": [[8, \"Backspace\", \"keyboard.backspace\"], [101, \"E\", \"keyboard.e\"], [102, \"F\", \"keyboard.f\"],\n" \
    "    [103, \"G\", \"keyboard.g\"], [324, \"Mouse1\", \"mouse.right\"], [337, \"JoystickButton7\", \"gamepad.start\"]]"
#define DOOR_FACTS(keys) \
    "{ \"version\": 1, \"assembly\": \"Game\",\n" \
    "  \"identities\": [\n" \
    "    { \"name\": \"Door\", \"class\": \"Door\", \"file\": \"Assets/Scripts/Door.cs\", \"line\": 4, \"transform\": false,\n" \
    "      \"fields\": [{ \"name\": \"useKey\", \"key\": \"useKey\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0, \"default\": \"101\" },\n" \
    "                 { \"name\": \"spareKey\", \"key\": \"spareKey\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0 }],\n" \
    "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
    "  ],\n" \
    "  \"shapes\": [" AN_INT "],\n" \
    "  \"enums\": [],\n" \
    "  \"keys\": [\n" keys "\n  ],\n" KEY_CODES " }\n"
#define A_DOOR(id, name, use, spare, children, father) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" \
    "  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
    "  m_Father: {fileID: " father "}\n" \
    "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  useKey: " use "\n  spareKey: " spare "\n"

static void keys_project(const char *game, const char *other)
{
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, game);
    if (other) sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX, other);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Door.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
}

PURR_TEST(unity_keys_set_in_the_inspector)
{
    // Game declares Door.useKey with E and gives it F, and reads it as it goes down; Other reads it held and gives it
    // the mouse's right button. Door.spareKey is read by none: no functions, whatever its objects hold
    static const char game[] = DOOR_FACTS(
        "    { \"class\": \"Door\", \"field\": \"spareKey\", \"functions\": \"UnityEngine.Keys.Door.spareKey\", \"declared\": 0, \"assigned\": [], \"reads\": [] },\n"
        "    { \"class\": \"Door\", \"field\": \"useKey\", \"functions\": \"UnityEngine.Keys.Door.useKey\", \"declared\": 101, \"assigned\": [102], \"reads\": [\"down\"] }");
    static const char other[] =
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"keys\": [\n"
        "    { \"class\": \"Door\", \"field\": \"useKey\", \"functions\": \"UnityEngine.Keys.Door.useKey\", \"assigned\": [324], \"reads\": [\"pressed\"] }\n"
        "  ],\n" KEY_CODES " }\n";
#define KEYS_HEAD \
    "// The keys a KeyCode field of a simulated class can be: the one it is declared with, those its code gives it and\n" \
    "// those the Inspector gives its objects, each read as Unity reads the key; any other is never held\n" \
    "namespace UnityEngine.Keys.Door.useKey\n{\n"
#define HELD_AND_DOWN(cases_held, cases_down) \
    "    bool Held(Devices devices, int key)\n    {\n        switch (key)\n        {\n" cases_held \
    "            default: return false;\n        }\n    }\n" \
    "\n    bool Down(Devices devices, int key)\n    {\n        switch (key)\n        {\n" cases_down \
    "            default: return false;\n        }\n    }\n}\n"
    static const char declared[] = KEYS_HEAD HELD_AND_DOWN(
        "            case 101: return devices.keyboard.e.pressed; // KeyCode.E\n"
        "            case 102: return devices.keyboard.f.pressed; // KeyCode.F\n"
        "            case 324: return devices.mouse.right.pressed; // KeyCode.Mouse1\n",
        "            case 101: return devices.keyboard.e.down; // KeyCode.E\n"
        "            case 102: return devices.keyboard.f.down; // KeyCode.F\n"
        "            case 324: return devices.mouse.right.down; // KeyCode.Mouse1\n");
    keys_project(game, other);
    // No asset yet: the keys the code names
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, UNITY_SOURCE_PATH, declared));
    unity_sources_free(&s);
    // A prefab whose root is opened with G and whose child with Backspace, and a scene whose instance of it is opened
    // with the pad's Start and has the child's key taken off (None, no key); spareKey's keys are no one's
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_DOOR(1, "Gate", "103", "296", "\n  - {fileID: 201}", "0")
        A_DOOR(2, "Wicket", "8", "0", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 102, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: useKey\n      value: 337\n      objectReference: {fileID: 0}\n"
        "    - target: {fileID: 202, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: useKey\n      value: 0\n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    static const char baked[] = KEYS_HEAD HELD_AND_DOWN(
        "            case 8: return devices.keyboard.backspace.pressed; // KeyCode.Backspace\n"
        "            case 101: return devices.keyboard.e.pressed; // KeyCode.E\n"
        "            case 102: return devices.keyboard.f.pressed; // KeyCode.F\n"
        "            case 103: return devices.keyboard.g.pressed; // KeyCode.G\n"
        "            case 324: return devices.mouse.right.pressed; // KeyCode.Mouse1\n"
        "            case 337: return devices.gamepad.start.pressed; // KeyCode.JoystickButton7\n",
        "            case 8: return devices.keyboard.backspace.down; // KeyCode.Backspace\n"
        "            case 101: return devices.keyboard.e.down; // KeyCode.E\n"
        "            case 102: return devices.keyboard.f.down; // KeyCode.F\n"
        "            case 103: return devices.keyboard.g.down; // KeyCode.G\n"
        "            case 324: return devices.mouse.right.down; // KeyCode.Mouse1\n"
        "            case 337: return devices.gamepad.start.down; // KeyCode.JoystickButton7\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    component Source\n"));
    PURR_CHECK(all && strlen(all) > sizeof baked && strcmp(all + strlen(all) - (sizeof baked - 1), baked) == 0);
    PURR_CHECK(all && !strstr(all, "spareKey"));
    // Each object has its key as Unity saved it, a number like any other
    const char *gate = text_of(&s, "Assets/Gate.prefab");
    PURR_CHECK(has(gate, "Door { useKey = 103, spareKey = 296 };"));
    PURR_CHECK(has(gate, "Door { useKey = 8, spareKey = 0 };"));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "Door { useKey = 337, spareKey = 296 };"));
    PURR_CHECK(has(yard, "Door { useKey = 0, spareKey = 0 };"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef HELD_AND_DOWN
#undef KEYS_HEAD
}

// What the build says of a key it can't send: one the Inspector gives an object that the devices have none for, and
// one an assembly gives while the game runs to a field another assembly reads as a key. The lowering says the same of
// what one assembly writes.
PURR_TEST(unity_keys_the_build_refuses)
{
    static const char game[] = DOOR_FACTS(
        "    { \"class\": \"Door\", \"field\": \"useKey\", \"functions\": \"UnityEngine.Keys.Door.useKey\", \"declared\": 101, \"assigned\": [], \"reads\": [\"down\"] }");
    static const char other[] =
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"keys\": [\n"
        "    { \"class\": \"Door\", \"field\": \"useKey\", \"functions\": \"UnityEngine.Keys.Door.useKey\", \"assigned\": [],"
        " \"reads\": [], \"chosen\": { \"file\": \"Assets/Other/Rebind.cs\", \"line\": 12, \"code\": \"door.useKey = picked\" } }\n"
        "  ],\n" KEY_CODES " }\n";
    keys_project(game, other);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" A_DOOR(1, "Gate", "296", "0", " []", "0"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    char said[2048];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Other/Rebind.cs:12: error: `door.useKey = picked` sets Door.useKey at runtime, but the code uses it "
        "as a key, which must be known when compiling. Set it to a constant (`useKey = KeyCode.F;`). For rebindable "
        "keys, read the key in plain C# and call a [Command]\n"
        "Assets/Gate.prefab: error: Gate has Door.useKey set to KeyCode 296 in the Inspector, which isn't supported. "
        "Use a keyboard key (letters, digits, arrows, F1 to F12, keypad, Shift, Ctrl, Alt or punctuation), Mouse0 to "
        "Mouse4, or JoystickButton0 to JoystickButton9, or None for no key\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
#undef A_DOOR
#undef DOOR_FACTS
#undef KEY_CODES

// A tag set in the Inspector (unity_keys.inc): a string field the game's code reads as a tag is asked and set through
// functions of its own that test its text against the tags it can be: the one it is declared with and those the code
// gives it by name (each assembly's facts; where the assembly that reads it isn't its class's, the field's default
// says the one it is declared with) and those Unity saved for its objects, each a tag the code names. Setting an
// object's tag to it makes each of its tags one the code sets.
#define A_STRING "{ \"form\": \"string\", \"type\": \"string\" }"
#define GUARD_FACTS(tags, fields) \
    "{ \"version\": 1, \"assembly\": \"Game\",\n" \
    "  \"identities\": [\n" \
    "    { \"name\": \"Guard\", \"class\": \"Guard\", \"file\": \"Assets/Scripts/Guard.cs\", \"line\": 4, \"transform\": false,\n" \
    "      \"fields\": [{ \"name\": \"targetTag\", \"key\": \"targetTag\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0, \"default\": \"\\\"Enemy\\\"\" },\n" \
    "                 { \"name\": \"alarm\", \"key\": \"alarm\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0, \"default\": \"\\\"Alert\\\"\" }],\n" \
    "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
    "  ],\n" \
    "  \"shapes\": [" A_STRING "],\n" \
    "  \"enums\": [],\n" \
    "  \"tags\": [" tags "],\n" \
    "  \"tag_fields\": [\n" fields "\n  ] }\n"
#define A_GUARD(id, name, target, alarm, children, father) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" \
    "  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n" \
    "  m_Father: {fileID: " father "}\n" \
    "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  targetTag: " target "\n  alarm: " alarm "\n"
#define TAG_OF(tag, set) "\n    { \"tag\": \"" tag "\", \"component\": \"UnityEngine.Tags." tag "\", \"name\": \"" tag "\"" set " }"

static void tag_fields_project(const char *game, const char *other)
{
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, game);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Other" UNITY_IDENTITIES_SUFFIX, other);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Guard.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
}

PURR_TEST(unity_tag_fields_set_in_the_inspector)
{
    // Game declares Guard.targetTag with "Enemy", gives it "Dead" and asks for it; Other names "Alert" and "Boss" and
    // sets objects' tags to Guard.alarm, which it doesn't declare: its default, "Alert", is the one it is declared with
    static const char game[] = GUARD_FACTS(TAG_OF("Dead", ", \"set\": true") "," TAG_OF("Enemy", ""),
        "    { \"class\": \"Guard\", \"field\": \"targetTag\", \"functions\": \"UnityEngine.TagFields.Guard.targetTag\", \"declared\": \"Enemy\", \"assigned\": [\"Dead\"], \"reads\": [\"has\"] }");
    static const char other[] =
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"tags\": [" TAG_OF("Alert", "") "," TAG_OF("Boss", "") "],\n"
        "  \"tag_fields\": [\n"
        "    { \"class\": \"Guard\", \"field\": \"alarm\", \"functions\": \"UnityEngine.TagFields.Guard.alarm\", \"assigned\": [], \"reads\": [\"set\"] }\n"
        "  ] }\n";
#define FIELDS_HEAD \
    "// The tags a string field of a simulated class read as a tag can be: the one it is declared with, those its code gives it\n" \
    "// and those the Inspector gives its objects; an entity has none of the others\n"
#define ALARM(boss) \
    "namespace UnityEngine.TagFields.Guard.alarm\n{\n    void Set(Entity entity, string tag)\n    {\n" \
    "        if (tag == \"Alert\") UnityEngine.SetTag.Alert(entity);\n" boss "    }\n}\n"
#define TARGET(boss) \
    "\nnamespace UnityEngine.TagFields.Guard.targetTag\n{\n    bool Has(World world, Entity entity, string tag)\n    {\n" boss \
    "        if (tag == \"Dead\") return world.Has<UnityEngine.Tags.Dead>(entity);\n" \
    "        if (tag == \"Enemy\") return world.Has<UnityEngine.Tags.Enemy>(entity);\n" \
    "        return false;\n    }\n}\n"
    static const char declared[] = FIELDS_HEAD ALARM("") TARGET("");
    tag_fields_project(game, other);
    // No asset yet: the tags the code names; Alert is one the code sets now, Boss still none
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *alone = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(alone && strlen(alone) > sizeof declared && strcmp(alone + strlen(alone) - (sizeof declared - 1), declared) == 0);
    PURR_CHECK(has(alone, "    [Sparse, TickEnd] component Alert { }\n    component Boss { }\n    [Sparse, TickEnd] component Dead { }\n    component Enemy { }\n"));
    unity_sources_free(&s);
    // A prefab whose root asks for "Boss" and sounds "Alert", and whose child asks for none (the empty text) and sounds
    // "Boss", which every object's tag can be set to from now on; a scene whose instance of it asks for "Enemy"
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_GUARD(1, "Post", "Boss", "Alert", "\n  - {fileID: 201}", "0")
        A_GUARD(2, "Lookout", "", "Boss", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 102, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "      propertyPath: targetTag\n      value: Enemy\n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n"
        "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef, type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    static const char baked[] = FIELDS_HEAD
        ALARM("        if (tag == \"Boss\") UnityEngine.SetTag.Boss(entity);\n")
        TARGET("        if (tag == \"Boss\") return world.Has<UnityEngine.Tags.Boss>(entity);\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all, "    component Source\n"));
    PURR_CHECK(all && strlen(all) > sizeof baked && strcmp(all + strlen(all) - (sizeof baked - 1), baked) == 0);
    PURR_CHECK(has(all, "    [Sparse, TickEnd] component Alert { }\n    [Sparse, TickEnd] component Boss { }\n"));
    PURR_CHECK(has(all, "    void Boss(Entity entity)\n    {\n"));
    // Each object has its text as Unity saved it
    const char *post = text_of(&s, "Assets/Post.prefab");
    PURR_CHECK(has(post, "Guard { targetTag = \"Boss\", alarm = \"Alert\" };"));
    PURR_CHECK(has(post, "Guard { targetTag = \"\", alarm = \"Boss\" };"));
    PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "Guard { targetTag = \"Enemy\", alarm = \"Alert\" };"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef TARGET
#undef ALARM
#undef FIELDS_HEAD
}

// What the build says of a tag a field read as a tag can't be: one an assembly gives it while the game runs, one it is
// declared with in another assembly that no code names, and one the Inspector gives an object that no code names
PURR_TEST(unity_tag_fields_the_build_refuses)
{
    static const char game[] = GUARD_FACTS(TAG_OF("Enemy", ""),
        "    { \"class\": \"Guard\", \"field\": \"targetTag\", \"functions\": \"UnityEngine.TagFields.Guard.targetTag\", \"declared\": \"Enemy\", \"assigned\": [], \"reads\": [\"has\"] }");
    static const char other[] =
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"tag_fields\": [\n"
        "    { \"class\": \"Guard\", \"field\": \"alarm\", \"functions\": \"UnityEngine.TagFields.Guard.alarm\", \"assigned\": [], \"reads\": [\"set\"],"
        " \"chosen\": { \"file\": \"Assets/Other/Panic.cs\", \"line\": 9, \"code\": \"guard.alarm = picked\" } }\n"
        "  ] }\n";
    tag_fields_project(game, other);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" A_GUARD(1, "Post", "Wizard", "", " []", "0"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    char said[4096];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Other/Panic.cs:9: error: `guard.alarm = picked` sets Guard.alarm at runtime, but the code uses it as "
        "a tag, which must be known when compiling. Set it to a constant (`alarm = \"Boss\";`), or store an enum and "
        "test each tag separately\nerror: Guard.alarm is declared with the tag \"Alert\", which no simulated code "
        "uses. Use it in code, like `CompareTag(\"Alert\")`, or declare the field with a tag the code uses: "
        "\"Enemy\"\nAssets/Post.prefab: error: Post has Guard.targetTag set to the tag \"Wizard\" in the Inspector, "
        "which no simulated code uses. Use it in code, like `CompareTag(\"Wizard\")`, or set the field to a tag the "
        "code uses: \"Enemy\"\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
// A field read as a tag whose class the reading assembly declares is kept as a number of the game's tags ("number":
// compiler/csharp/Lowering/Lowerer.Identity.TagSearch.cs): the build declares `UnityEngine.Tag` and its names, the
// field's functions `switch` on it, and each object's value is baked as the tag's member, `default` for none. A
// search by the field goes through the tags its assembly names ("searched"), which every value has to be one of.
PURR_TEST(unity_tag_fields_kept_as_numbers)
{
    static const char game[] = GUARD_FACTS(TAG_OF("Boss", "") "," TAG_OF("Dead", ", \"set\": true") "," TAG_OF("Enemy", ""),
        "    { \"class\": \"Guard\", \"field\": \"targetTag\", \"functions\": \"UnityEngine.TagFields.Guard.targetTag\", \"declared\": \"Enemy\", \"assigned\": [\"Dead\"],"
        " \"reads\": [\"has\"], \"number\": true, \"searched\": [\"Boss\", \"Dead\", \"Enemy\"] }");
    static const char other[] = "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [] }\n";
    tag_fields_project(game, other);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_GUARD(1, "Post", "Boss", "Alert", "\n  - {fileID: 201}", "0")
        A_GUARD(2, "Lookout", "", "Boss", " []", "101"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    char said[2048];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(all,
        "// A field read as a tag holds which of the tags the code names it is: a number, 0 for none\n"
        "namespace UnityEngine\n{\n    enum Tag\n    {\n        Boss = 1,\n        Dead,\n        Enemy,\n    }\n\n"
        "    // Its name, read as text: \"\" for none\n    string TagName(Tag tag)\n    {\n        switch (tag)\n        {\n"
        "            case Tag.Boss: return \"Boss\";\n            case Tag.Dead: return \"Dead\";\n            case Tag.Enemy: return \"Enemy\";\n"
        "        }\n        return \"\";\n    }\n}\n"));
    PURR_CHECK(has(all,
        "namespace UnityEngine.TagFields.Guard.targetTag\n{\n    bool Has(World world, Entity entity, UnityEngine.Tag tag)\n    {\n"
        "        switch (tag)\n        {\n"
        "            case UnityEngine.Tag.Boss: return world.Has<UnityEngine.Tags.Boss>(entity);\n"
        "            case UnityEngine.Tag.Dead: return world.Has<UnityEngine.Tags.Dead>(entity);\n"
        "            case UnityEngine.Tag.Enemy: return world.Has<UnityEngine.Tags.Enemy>(entity);\n"
        "        }\n        return false;\n    }\n}\n"));
    // Each object's value is the tag's member, the empty text none; a field no code reads as a tag is its text
    const char *post = text_of(&s, "Assets/Post.prefab");
    PURR_CHECK(has(post, "Guard { targetTag = UnityEngine.Tag.Boss, alarm = \"Alert\" };"));
    PURR_CHECK(has(post, "Guard { targetTag = default, alarm = \"Boss\" };"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// What the build says of a field kept as a number: given in the Inspector a tag a search by it doesn't go through (the
// searching assembly names it nowhere), and read as a tag by its class's assembly and as text by another's
PURR_TEST(unity_tag_fields_kept_as_numbers_the_build_refuses)
{
    static const char game[] = GUARD_FACTS(TAG_OF("Enemy", ""),
        "    { \"class\": \"Guard\", \"field\": \"targetTag\", \"functions\": \"UnityEngine.TagFields.Guard.targetTag\", \"declared\": \"Enemy\", \"assigned\": [],"
        " \"reads\": [], \"number\": true, \"searched\": [\"Enemy\"] },\n"
        "    { \"class\": \"Guard\", \"field\": \"alarm\", \"functions\": \"UnityEngine.TagFields.Guard.alarm\", \"declared\": \"Alert\", \"assigned\": [],"
        " \"reads\": [\"set\"], \"number\": true }");
    static const char other[] =
        "{ \"version\": 1, \"assembly\": \"Other\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"tags\": [" TAG_OF("Alert", "") "," TAG_OF("Boss", "") "],\n"
        "  \"tag_fields\": [\n"
        "    { \"class\": \"Guard\", \"field\": \"alarm\", \"functions\": \"UnityEngine.TagFields.Guard.alarm\", \"assigned\": [], \"reads\": [\"has\"] }\n"
        "  ] }\n";
    tag_fields_project(game, other);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" A_GUARD(1, "Post", "Boss", "Alert", " []", "0"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Post.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    char said[4096];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "error: Guard.alarm is used as a tag in two assemblies. Use it as a tag only in the assembly that declares "
        "Guard, and call a method there from the other one\n"
        "Assets/Post.prefab: error: Post has Guard.targetTag set to the tag \"Boss\" in the Inspector, but the "
        "assembly that searches by it (`FindGameObjectsWithTag`) doesn't use that tag. Use it there, like "
        "`CompareTag(\"Boss\")`, or set the field to one it uses: \"Enemy\"\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
#undef TAG_OF
#undef A_GUARD
#undef GUARD_FACTS
#undef A_STRING

// The project's own Input Manager (unity_input.inc): a name the game's code reads (`Input.GetAxisRaw("Strafe")`) is
// read through functions of its own, from every entry ProjectSettings/InputManager.asset gives it, or from Unity's
// defaults where the project has no such file. The functions are the ones a folder's lowering writes from the same file:
// the C# tests' identity-axes (the project's own names) and identity-input (Unity's defaults), each folder's facts read
// here as a Unity project's, its expected Purr the text this must write.
static void axes_project(const char *facts, const char *input_manager)
{
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets");
    sys_mkdirs(PURR_UNITY_SCRATCH "/ProjectSettings");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    if (input_manager) sys_write_text(PURR_UNITY_SCRATCH "/ProjectSettings/InputManager.asset", input_manager);
    // Each script the facts name has the .meta Unity writes beside it, a GUID of its own
    int n = 0;
    for (const char *at = facts; (at = strstr(at, "\"file\": \"")) != NULL; n++) {
        at += 9;
        const char *end = strchr(at, '"');
        if (!end || end - at > 200) break;
        char path[512], meta[128];
        snprintf(path, sizeof path, PURR_UNITY_SCRATCH "/%.*s.meta", (int)(end - at), at);
        snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: 7e57%028x\n", n + 1);
        sys_write_text(path, meta);
    }
}

// A C# test's functions of the names it reads, and of its fields read as names: from the lowering's header to the next
// part that is neither's (malloc'd)
static char *axes_written(const char *purr)
{
    const char *from = purr ? strstr(purr, "// The Input Manager's buttons and axes") : NULL;
    if (!from) return NULL;
    const char *to = from;
    while ((to = strstr(to + 1, "\n\n")) && (strncmp(to + 2, "namespace UnityEngine.Ax", 24) == 0 || strncmp(to + 2, "// The Input Manager's names", 28) == 0)) {
    }
    const size_t n = to ? (size_t)(to + 1 - from) : strlen(from);
    char *out = malloc(n + 1);
    if (!out) abort();
    memcpy(out, from, n);
    out[n] = '\0';
    return out;
}

// Whether the bake of a C# test's facts, with its folder's InputManager.asset or none, writes its expected functions
static bool axes_as_lowered(const char *test)
{
    char path[512];
    snprintf(path, sizeof path, PURR_CSHARP_TESTS "/%s/%s.identities.expected", test, test);
    char *facts = sys_read_file(path, NULL);
    snprintf(path, sizeof path, PURR_CSHARP_TESTS "/%s/ProjectSettings/InputManager.asset", test);
    char *input_manager = sys_read_file(path, NULL);
    snprintf(path, sizeof path, PURR_CSHARP_TESTS "/%s/%s.purr.expected", test, test);
    char *purr = sys_read_file(path, NULL);
    char *lowered = axes_written(purr);
    bool same = facts && lowered;
    if (same) {
        axes_project(facts, input_manager);
        unity_sources s;
        same = unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s) && has(text_of(&s, UNITY_SOURCE_PATH), lowered);
        unity_sources_free(&s);
    } else {
        printf("    %s has no facts or no names' functions\n", test);
    }
    free(facts);
    free(input_manager);
    free(purr);
    free(lowered);
    return same;
}

PURR_TEST(unity_axes_the_project_names)
{
    PURR_CHECK(axes_as_lowered("identity-axes")); // The project's file: names it added, and a default it changed
    PURR_CHECK(axes_as_lowered("identity-input")); // No file: Unity's defaults
    // A change to the file is a change the build sees
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    const unsigned long long before = unity_assets_stamp(assets);
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/ProjectSettings/InputManager.asset", "InputManager:\n  m_Axes: []\n"));
    PURR_CHECK(unity_assets_stamp(assets) != before);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// What the build says of a name it can't read: one the project has none of, an axis read as a button, and an entry
// that names what the simulation's devices have none of (a key, a joystick's axis, a second joystick), each said at the
// name's first read, as the lowering of a folder's C# says it.
PURR_TEST(unity_axes_the_build_refuses)
{
#define AXIS_READ(name, functions, read, line, code) \
    "    { \"name\": \"" name "\", \"functions\": \"UnityEngine.Axes." functions "\", \"reads\": [\"" read "\"], " \
    "\"file\": \"Assets/Scripts/Car.cs\", \"line\": " #line ", \"code\": \"" code "\" }"
#define AN_ENTRY(name, negative, positive, type, axis, joy) \
    "  - serializedVersion: 3\n    m_Name: " name "\n    descriptiveName: \n    negativeButton: " negative "\n" \
    "    positiveButton: " positive "\n    altNegativeButton: \n    altPositiveButton: \n    gravity: 3\n    dead: 0\n" \
    "    sensitivity: 1\n    snap: 0\n    invert: 0\n    type: " #type "\n    axis: " #axis "\n    joyNum: " #joy "\n"
    static const char facts[] =
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"axes\": [\n"
        AXIS_READ("Bad key", "Bad_0020key", "raw", 5, "Input.GetAxisRaw(\\\"Bad key\\\")") ",\n"
        AXIS_READ("Dash", "Dash", "down", 6, "Input.GetButtonDown(\\\"Dash\\\")") ",\n"
        AXIS_READ("Far", "Far", "raw", 7, "Input.GetAxisRaw(\\\"Far\\\")") ",\n"
        AXIS_READ("Second pad", "Second_0020pad", "raw", 8, "Input.GetAxisRaw(\\\"Second pad\\\")") ",\n"
        AXIS_READ("Strafe", "Strafe", "held", 9, "Input.GetButton(\\\"Strafe\\\")") "\n"
        "  ],\n"
        "  \"axis_keys\": [[\"q\", \"keyboard.q\"], [\"e\", \"keyboard.e\"]],\n"
        "  \"axis_parts\": [[2, 0, \"devices.gamepad.leftStick.x\", 1, false]],\n"
        "  \"axis_defaults\": [] }\n";
    axes_project(facts,
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!13 &1\nInputManager:\n  m_ObjectHideFlags: 0\n"
        "  serializedVersion: 2\n  m_Axes:\n"
        AN_ENTRY("Strafe", "q", "e", 0, 0, 0)
        AN_ENTRY("Bad key", "", "hyper", 0, 0, 0)
        AN_ENTRY("Far", "", "", 2, 7, 0)
        AN_ENTRY("Second pad", "", "", 2, 0, 2));
    char said[4096];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Scripts/Car.cs:5: error: ProjectSettings/InputManager.asset gives \"Bad key\" the button \"hyper\", "
        "which isn't supported. Use a Unity key name (\"a\", \"1\", \"space\", \"left shift\", \"page up\", \"f1\", "
        "or \"[1]\" for the keypad), \"mouse 0\" to \"mouse 4\", or \"joystick button 0\" to \"joystick button 9\"\n"
        "Assets/Scripts/Car.cs:6: error: `Input.GetButtonDown(\"Dash\")` reads \"Dash\", which isn't in "
        "ProjectSettings/InputManager.asset. Add it in Project Settings > Input Manager, or use one it has: "
        "\"Strafe\", \"Bad key\", \"Far\", \"Second pad\"\n"
        "Assets/Scripts/Car.cs:7: error: ProjectSettings/InputManager.asset gives \"Far\" the joystick's 8th axis, "
        "which isn't supported. Use X and Y (left stick), the 3rd (both triggers), the 4th and 5th (right stick), the "
        "6th and 7th (d-pad), or the 9th and 10th (left and right trigger)\n"
        "Assets/Scripts/Car.cs:8: error: ProjectSettings/InputManager.asset reads \"Second pad\" from joystick 2, but "
        "each player has one gamepad, on their own machine. Set its Joy Num to \"Get Motion from all Joysticks\"\n"
        "Assets/Scripts/Car.cs:9: error: `Input.GetButton(\"Strafe\")` reads \"Strafe\" as a button, but it's an axis "
        "in ProjectSettings/InputManager.asset. Use `Input.GetAxisRaw(\"Strafe\") > 0`\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef AN_ENTRY
#undef AXIS_READ
}

// How far the Input System's actions go (unity_actions.inc): each constant the code's input is held to is 1 where every
// binding of every action it is for stays within it, else the largest float.
#define AN_ACTION(name, id, processors) "{\"name\": \"" name "\", \"id\": \"" id "\", \"processors\": \"" processors "\"}"
#define A_BINDING(action, path, processors) \
    "{\"name\": \"\", \"path\": \"" path "\", \"processors\": \"" processors "\", \"action\": \"" action "\", \"isComposite\": false, \"isPartOfComposite\": false}"
#define A_COMPOSITE(action, path) "{\"name\": \"\", \"path\": \"" path "\", \"processors\": \"\", \"action\": \"" action "\", \"isComposite\": true, \"isPartOfComposite\": false}"
#define A_LIMIT(name, actions, fields) "    { \"name\": \"" name "\", \"actions\": [" actions "], \"fields\": [" fields "] }"

static bool limited(const unity_sources *s, const char *name, const bool within)
{
    char line[256];
    snprintf(line, sizeof line, "    const float %s = %s;\n    const int %s_whole = %s;\n", name, within ? "1.0" : "340282346638528859811704183484516925440.0",
             name, within ? "1" : "2147483647");
    const bool so = has(text_of(s, UNITY_SOURCE_PATH), line);
    if (!so) printf("    %s should be %s\n", name, within ? "within 1" : "any number");
    return so;
}

PURR_TEST(unity_actions_go_as_far_as_their_bindings)
{
    static const char facts[] =
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n  \"action_limits\": [\n"
        A_LIMIT("Move", "\"Move\"", "") ",\n" A_LIMIT("PlayerMove", "\"player/move\"", "") ",\n" A_LIMIT("Look", "\"Look\"", "") ",\n"
        A_LIMIT("Half", "\"Half\"", "") ",\n" A_LIMIT("Twice", "\"Twice\"", "") ",\n" A_LIMIT("Aimed", "\"Aimed\"", "") ",\n"
        A_LIMIT("Gas", "\"Gas\"", "") ",\n" A_LIMIT("Boost", "\"Boost\"", "") ",\n" A_LIMIT("Drag", "\"Drag\"", "") ",\n"
        A_LIMIT("Point", "\"Point\"", "") ",\n" A_LIMIT("Unbound", "\"Unbound\"", "") ",\n" A_LIMIT("Coded", "\"Coded\"", "") ",\n"
        A_LIMIT("Either", "\"Player/Move\", \"Player/Look\"", "") ",\n" A_LIMIT("Roll", "\"Barrel/Roll_Left\"", "") ",\n"
        A_LIMIT("Tracked", "\"Tracked\"", "") ",\n" A_LIMIT("Hand", "\"Hand\"", "") ",\n" A_LIMIT("Own", "\"Own\"", "") ",\n"
        A_LIMIT("steer", "", "\"steer\"") ",\n" A_LIMIT("aim", "", "\"aim\"") ",\n" A_LIMIT("old", "", "\"old\"") ",\n"
        A_LIMIT("inlined", "", "\"inlined\"") ",\n" A_LIMIT("inlinedLook", "", "\"inlinedLook\"") ",\n" A_LIMIT("property", "", "\"property\"") ",\n"
        A_LIMIT("inScene", "", "\"inScene\"") ",\n" A_LIMIT("unsaved", "", "\"unsaved\"") ",\n" A_LIMIT("untitled", "", "\"untitled\"") ",\n"
        A_LIMIT("changed", "", "\"changed\"") ",\n" A_LIMIT("elsewhere", "", "\"elsewhere\"") ",\n" A_LIMIT("nowhere", "", "\"nowhere\"") "\n  ] }\n";
    axes_project(facts, NULL);
    // Move's ID is the one of Unity's own project template, whose reference its scenes are saved with
    static const char asset[] =
        "\xEF\xBB\xBF{ \"name\": \"Controls\", \"maps\": [ { \"name\": \"Player\", \"id\": \"1\", \"actions\": ["
        AN_ACTION("Move", "351f2ccd-1f9f-44bf-9bec-d62ac5c5f408", "") "," AN_ACTION("Look", "6b444451-8a00-4d00-a97e-f47457f736a8", "") ","
        AN_ACTION("Half", "h", "scale(factor=0.5)") "," AN_ACTION("Twice", "t", "scale(factor=2)") "," AN_ACTION("Aimed", "a", "normalizeVector2") ","
        AN_ACTION("Gas", "g", "") "," AN_ACTION("Boost", "b", "") "," AN_ACTION("Drag", "d", "") ","
        AN_ACTION("Point", "c52c8e0b-8179-41d3-b8a1-d149033bbe86", "") "," AN_ACTION("Unbound", "u", "")
        "], \"bindings\": ["
        A_COMPOSITE("Move", "2DVector(mode=1)") "," A_BINDING("Move", "<Keyboard>/w", "") "," A_BINDING("Move", "<Keyboard>/s", "") ","
        A_BINDING("Move", "<Gamepad>/leftStick", "invertVector2,stickDeadzone(min=0.2)") "," A_BINDING("Move", "<Joystick>/stick", "") ","
        A_BINDING("Move", "*/{Primary2DMotion}", "") ","
        A_BINDING("Look", "<Gamepad>/rightStick", "") "," A_BINDING("Look", "<Mouse>/delta", "") ","
        A_BINDING("Half", "<Gamepad>/leftStick", "") "," A_BINDING("Twice", "<Gamepad>/leftStick", "") "," A_BINDING("Aimed", "<Mouse>/delta", "") ","
        A_COMPOSITE("Gas", "1DAxis(minValue=0,maxValue=1)") "," A_BINDING("Gas", "<Gamepad>/rightTrigger", "") ","
        A_COMPOSITE("Boost", "1DAxis(maxValue=3)") "," A_BINDING("Boost", "<Gamepad>/rightTrigger", "") ","
        A_COMPOSITE("Drag", "OneModifier") "," A_BINDING("Drag", "<Mouse>/leftButton", "") "," A_BINDING("Drag", "<Mouse>/delta", "") ","
        A_BINDING("Point", "<Mouse>/position", "") "," A_BINDING("Unbound", "", "") "] } ] }\n";
    static const char more[] =
        "{ \"name\": \"More\", \"maps\": [ { \"name\": \"Hands\", \"id\": \"3\", \"actions\": ["
        AN_ACTION("Tracked", "tr", "") "," AN_ACTION("Hand", "ha", "") "," AN_ACTION("Own", "ow", "myOwn") "], \"bindings\": ["
        A_BINDING("Tracked", "<XRController>{LeftHand}/thumbstick/x", "") "," A_BINDING("Tracked", "<XRController>/{Primary2DAxis}", "") ","
        A_BINDING("Hand", "<XRController>/devicePosition", "") "," A_BINDING("Own", "<Keyboard>/w", "")
        "] }, { \"name\": \"Barrel\", \"id\": \"2\", \"actions\": [" AN_ACTION("Roll Left", "r", "") "], \"bindings\": [" A_BINDING("Roll Left", "<Keyboard>/q", "") "] } ] }\n";
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Controls.inputactions", asset);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/More.inputactions", more);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Controls.inputactions.meta", "fileFormatVersion: 2\nguid: 7e5700000000000000000000000ac710\n");
#define A_REFERENCE(id) "{fileID: " id ", guid: 7e5700000000000000000000000ac710, type: 3}"
#define ITS_OWN(path) "\n    m_Name: Fire\n    m_Processors: \n    m_SingletonActionBindings:\n    - m_Name: \n      m_Path: " path "\n      m_Processors: \n      m_Action: Fire\n      m_Flags: 0\n    m_Flags: 0\n"
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rider.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11\nMonoBehaviour:\n  m_ObjectHideFlags: 0\n"
        "  steer: " A_REFERENCE("-1680190386980627800") "\n  aim: " A_REFERENCE("9182763809522325858") "\n"
        "  inlined:" ITS_OWN("<Gamepad>/leftStick") "  inlinedLook:" ITS_OWN("<Mouse>/delta")
        "  property:\n    m_UseReference: 0\n    m_Action:\n      m_Name: P\n      m_Processors: \n      m_SingletonActionBindings:\n"
        "      - m_Path: <Keyboard>/w\n        m_Processors: \n        m_Flags: 0\n    m_Reference: " A_REFERENCE("9182763809522325858") "\n"
        "  changed: " A_REFERENCE("-1680190386980627800") "\n  elsewhere: {fileID: 5, guid: 7e570000000000000000000000000bad, type: 3}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rider.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Config.asset",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1001 &12\nPrefabInstance:\n  m_Modification:\n    m_Modifications:\n"
        "    - target: {fileID: 11, guid: 7e57000000000000000000000000beef, type: 3}\n      propertyPath: changed\n      value: \n"
        "      objectReference: " A_REFERENCE("9182763809522325858") "\n");
    // A scene as it was saved, one the editor has changes of that aren't, and one it has no file of yet
#define A_SCENE(field, id) "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11\nMonoBehaviour:\n  " field ": " A_REFERENCE(id) "\n"
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Saved.unity", A_SCENE("inScene", "-1680190386980627800"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Changed.unity", A_SCENE("unsaved", "-1680190386980627800"));
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_UNSAVED_FOLDER "Assets");
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_UNSAVED_FOLDER "Assets/Changed.unity", A_SCENE("unsaved", "9182763809522325858"));
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_UNSAVED_FOLDER UNITY_UNTITLED_SCENE, A_SCENE("untitled", "-1680190386980627800"));
#undef A_SCENE
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(limited(&s, "Move", true)); // Keys, sticks, and what each device calls its first
    PURR_CHECK(limited(&s, "PlayerMove", true)); // As FindAction takes it, in any case
    PURR_CHECK(limited(&s, "Look", false)); // A mouse's movement beside a stick
    PURR_CHECK(limited(&s, "Half", true));
    PURR_CHECK(limited(&s, "Twice", false));
    PURR_CHECK(limited(&s, "Aimed", true)); // A movement made a direction
    PURR_CHECK(limited(&s, "Gas", true));
    PURR_CHECK(limited(&s, "Boost", false));
    PURR_CHECK(limited(&s, "Drag", false)); // A button that lets a mouse's movement through
    PURR_CHECK(limited(&s, "Point", false));
    PURR_CHECK(limited(&s, "Unbound", false)); // Bound as the game runs
    PURR_CHECK(limited(&s, "Coded", false)); // No asset's
    PURR_CHECK(limited(&s, "Either", false));
    PURR_CHECK(limited(&s, "Roll", true)); // "Roll Left", as the generated class names it
    PURR_CHECK(limited(&s, "Tracked", true));
    PURR_CHECK(limited(&s, "Hand", false));
    PURR_CHECK(limited(&s, "Own", false)); // A processor of the game's own
    PURR_CHECK(limited(&s, "steer", true)); // The Inspector's: Move
    PURR_CHECK(limited(&s, "aim", false)); // ...and Point
    PURR_CHECK(limited(&s, "inlined", true));
    PURR_CHECK(limited(&s, "inlinedLook", false));
    PURR_CHECK(limited(&s, "property", true)); // Its own action, not the reference beside it
    PURR_CHECK(limited(&s, "changed", false)); // Move, and Point in an instance
    PURR_CHECK(limited(&s, "inScene", true));
    PURR_CHECK(limited(&s, "unsaved", false)); // Point, in the editor's copy
    PURR_CHECK(limited(&s, "untitled", true));
    PURR_CHECK(limited(&s, "elsewhere", false)); // Another package's asset
    PURR_CHECK(limited(&s, "nowhere", false)); // Never saved
    unity_sources_free(&s);
    // Another binding is a change the build sees
    const unsigned long long before = unity_assets_stamp(PURR_UNITY_SCRATCH "/Assets");
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Controls.inputactions", "{ \"maps\": [] }\n"));
    PURR_CHECK(unity_assets_stamp(PURR_UNITY_SCRATCH "/Assets") != before);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef ITS_OWN
#undef A_REFERENCE
}
#undef A_LIMIT
#undef A_COMPOSITE
#undef A_BINDING
#undef AN_ACTION

// A stick read through the Input Manager alone (unity_input.inc): the runner reads a pad's sticks, triggers and d-pad
// by entries of its own, which the editor adds to the project's file itself (Editor/PurrJoystickAxes.cs), so the build
// says nothing of a stick, whether the file has them yet or not, a name of Unity's defaults ("Horizontal") or of the
// project's ("Look"). The name's function reads its joystick's axis as the pad's part, and whether the Input System
// reads the pad is no part of the build's stamp.
#define STICK_READ(name, functions, read, line) \
    "    { \"name\": \"" name "\", \"functions\": \"UnityEngine.Axes." functions "\", \"reads\": [\"" read "\"], " \
    "\"file\": \"Assets/Scripts/Kart.cs\", \"line\": " #line ", \"code\": \"Input.GetAxis(\\\"" name "\\\")\" }"
#define STICK_ENTRY(name, negative, positive, type, axis) \
    "  - serializedVersion: 3\n    m_Name: " name "\n    negativeButton: " negative "\n    positiveButton: " positive "\n" \
    "    altNegativeButton: \n    altPositiveButton: \n    dead: 0.19\n    sensitivity: 1\n    invert: 0\n" \
    "    type: " #type "\n    axis: " #axis "\n    joyNum: 0\n"
#define STICK_FILE "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!13 &1\nInputManager:\n  m_Axes:\n"

PURR_TEST(unity_axes_a_stick_says_nothing)
{
    static const char facts[] =
        "{ \"version\": 1, \"assembly\": \"Game\", \"identities\": [], \"shapes\": [], \"enums\": [],\n"
        "  \"axes\": [\n"
        STICK_READ("Look", "Look", "raw", 14) ",\n"
        STICK_READ("Horizontal", "Horizontal", "raw", 12) "\n"
        "  ],\n"
        "  \"axis_keys\": [[\"a\", \"keyboard.a\"], [\"d\", \"keyboard.d\"]],\n"
        "  \"axis_parts\": [[2, 0, \"devices.gamepad.leftStick.x\", 1, false], [2, 3, \"devices.gamepad.rightStick.x\", 1, false]],\n"
        "  \"axis_defaults\": [[\"Horizontal\", \"left\", \"right\", \"a\", \"d\", 0.001, 3, false, 0, 0, 0],\n"
        "                      [\"Horizontal\", \"\", \"\", \"\", \"\", 0.19, 1, false, 2, 0, 0]] }\n";
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    char said[4096];

    // The file without the runner's entries, as the project had it before the editor added them: nothing said
    axes_project(facts, STICK_FILE STICK_ENTRY("Horizontal", "a", "d", 0, 0) STICK_ENTRY("Horizontal", "", "", 2, 0)
                            STICK_ENTRY("Look", "", "", 2, 3));
    const size_t before = say_so_far();
    PURR_CHECK(read_saying(assets, said, sizeof said));
    PURR_CHECK(says(said, ""));
    PURR_CHECK(say_so_far() == before);
    // ...and the functions read the sticks
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(assets, NULL, 0, &s));
    const char *unity = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(has(unity, "devices.gamepad.leftStick.x"));
    PURR_CHECK(has(unity, "devices.gamepad.rightStick.x"));
    unity_sources_free(&s);

    // The Input System's package and Active Input Handling are no part of the stamp
    const unsigned long long stamp = unity_assets_stamp(assets);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Packages");
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Packages/manifest.json", "{\n  \"dependencies\": {\n    \"com.unity.inputsystem\": \"1.11.2\"\n  }\n}\n"));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/ProjectSettings/ProjectSettings.asset", "PlayerSettings:\n  activeInputHandler: 1\n"));
    PURR_CHECK(unity_assets_stamp(assets) == stamp);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
#undef STICK_FILE
#undef STICK_ENTRY
#undef STICK_READ

// A name set in the Inspector (unity_input.inc): a string field the code reads as one of the Input Manager's names
// (`Input.GetButtonDown(fireButton)`) is read through a function of the field's own that tests its text against the
// names it can be: the one it is declared with (here its default, the class being another assembly's than the code
// that reads it), those the code gives it and those Unity saved for its objects. A name the project has none of, and an
// axis read as a button, are refused where the Inspector gives them.
#define CAR_FACTS \
    "{ \"version\": 1, \"assembly\": \"Game\",\n" \
    "  \"identities\": [\n" \
    "    { \"name\": \"Car\", \"class\": \"Car\", \"file\": \"Assets/Scripts/Car.cs\", \"line\": 4, \"transform\": false,\n" \
    "      \"fields\": [{ \"name\": \"fireButton\", \"key\": \"fireButton\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0, \"default\": \"\\\"Fire1\\\"\" }],\n" \
    "      \"requires\": [], \"methods\": [], \"commands\": [] }\n" \
    "  ],\n" \
    "  \"shapes\": [{ \"form\": \"string\", \"type\": \"string\" }],\n" \
    "  \"enums\": [],\n" \
    "  \"axes\": [],\n" \
    "  \"axis_fields\": [\n" \
    "    { \"class\": \"Car\", \"field\": \"fireButton\", \"functions\": \"UnityEngine.AxisFields.Car.fireButton\", \"assigned\": [], \"reads\": [\"down\"],\n" \
    "      \"file\": \"Assets/Scripts/Driver.cs\", \"line\": 9, \"code\": \"Input.GetButtonDown(car.fireButton)\" }\n" \
    "  ],\n" \
    "  \"axis_keys\": [[\"left ctrl\", \"keyboard.leftCtrl\"], [\"space\", \"keyboard.space\"], [\"a\", \"keyboard.a\"], [\"d\", \"keyboard.d\"]],\n" \
    "  \"axis_parts\": [],\n" \
    "  \"axis_defaults\": [] }\n"
#define A_CAR(id, name, fire) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n" \
    "  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n" \
    "--- !u!114 &" #id "02\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: 7e57000000000000000000000000cafe, type: 3}\n  fireButton: " fire "\n"
#define CAR_ENTRY(name, negative, positive) \
    "  - serializedVersion: 3\n    m_Name: " name "\n    negativeButton: " negative "\n    positiveButton: " positive "\n" \
    "    altNegativeButton: \n    altPositiveButton: \n    dead: 0.001\n    sensitivity: 3\n    invert: 0\n    type: 0\n" \
    "    axis: 0\n    joyNum: 0\n"
#define CAR_INPUT_MANAGER \
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!13 &1\nInputManager:\n  m_Axes:\n" \
    CAR_ENTRY("Fire1", "", "left ctrl") CAR_ENTRY("Jump", "", "space") CAR_ENTRY("Steer", "a", "d")

static void car_project(const char *prefab)
{
    axes_project(CAR_FACTS, CAR_INPUT_MANAGER);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Car.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000cafe\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Cars.prefab", prefab);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Cars.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n");
}

PURR_TEST(unity_axes_named_in_the_inspector)
{
    // One car fires with Jump, another with no name at all (the empty text): Fire1, its default, and Jump
    car_project("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" A_CAR(1, "Racer", "Jump") A_CAR(2, "Wreck", ""));
    static const char baked[] =
        "// The Input Manager's names a string field of a simulated class read as one can be: the one it is declared with, those\n"
        "// its code gives it and those the Inspector gives its objects, each read as the name is; any other is never held\n"
        "namespace UnityEngine.AxisFields.Car.fireButton\n{\n    bool Down(Devices devices, string name)\n    {\n"
        "        if (name == \"Fire1\") return devices.keyboard.leftCtrl.down;\n"
        "        if (name == \"Jump\") return devices.keyboard.space.down;\n"
        "        return false;\n    }\n}\n";
    char said[4096];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *all = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(all && strlen(all) > sizeof baked && strcmp(all + strlen(all) - (sizeof baked - 1), baked) == 0);
    PURR_CHECK(has(text_of(&s, "Assets/Cars.prefab"), "Car { fireButton = \"Jump\" };"));
    unity_sources_free(&s);

    // A name the project has none of, and an axis read as a button
    car_project("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" A_CAR(1, "Racer", "Fyre1") A_CAR(2, "Wreck", "Steer"));
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Cars.prefab: error: Racer has Car.fireButton set to \"Fyre1\" in the Inspector, which isn't in "
        "ProjectSettings/InputManager.asset. Add it in Project Settings > Input Manager, or use one it has: "
        "\"Fire1\", \"Jump\", \"Steer\"\nAssets/Cars.prefab: error: Wreck has Car.fireButton set to \"Steer\" in the "
        "Inspector, which is an axis, but `Input.GetButtonDown(car.fireButton)` reads it as a button. Set it to a "
        "button, or use `Input.GetAxisRaw(...) > 0`\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
#undef CAR_INPUT_MANAGER
#undef CAR_ENTRY
#undef A_CAR
#undef CAR_FACTS

#define TO(id, guid) "{fileID: " #id ", guid: " guid ", type: 3}"

// A field that holds a prefab is the prefab's whole Purr name, its folders in it, which the prefab's own text declares:
// a field of a simulated class's type by the class's component on the prefab's root, a GameObject's by the root itself
// (Pack, whose root has no class: its entities are made whole), in a list, in a struct, and none where Unity has none.
// A scene's instance of Nest sets one over the prefab's, and the scene holds an instance of Wolf too: the field names
// the prefab, never the scene's copy of it.
PURR_TEST(unity_simulated_class_prefab_field_is_the_prefabs_name)
{
    spawner_project(
        "  enemyPrefab: " TO(102, GUID_WOLF) "\n  anyPrefab: " TO(100, GUID_PACK) "\n  shotPrefab: {fileID: 0}\n"
        "  waves:\n  - " TO(102, GUID_WOLF) "\n  - {fileID: 0}\n"
        "  wave:\n    what: " TO(102, GUID_WOLF) "\n    count: 3\n  target: {fileID: 202}\n",
        YAML_HEAD
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: " TO(102, GUID_NEST) "\n      propertyPath: anyPrefab\n      value: \n"
        "      objectReference: " TO(100, GUID_WOLF) "\n"
        "    - target: " TO(102, GUID_NEST) "\n      propertyPath: shotPrefab\n      value: \n"
        "      objectReference: " TO(100, GUID_WOLF) "\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " GUID_NEST ", type: 3}\n"
        "--- !u!1001 &600\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " GUID_WOLF ", type: 3}\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(declares(text_of(&s, "Assets/Enemies/Wolf.prefab"), "UnityEngine.Prefabs.Enemies", "Wolf"));
    PURR_CHECK(text_of(&s, "Assets/Spark.prefab") == NULL);
    PURR_CHECK(has(text_of(&s, "Assets/Nest.prefab"),
        "    Spawner { enemyPrefab = UnityEngine.Prefabs.Enemies.Wolf, anyPrefab = UnityEngine.Prefabs.Pack, "
        "shotPrefab = default, waves = [UnityEngine.Prefabs.Enemies.Wolf, default], "
        "wave = Wave { what = UnityEngine.Prefabs.Enemies.Wolf, count = 3 }, target = Egg };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"),
        "        Spawner { enemyPrefab = UnityEngine.Prefabs.Enemies.Wolf, anyPrefab = UnityEngine.Prefabs.Enemies.Wolf, "
        "shotPrefab = UnityEngine.Prefabs.Enemies.Wolf, waves = [UnityEngine.Prefabs.Enemies.Wolf, default], "
        "wave = Wave { what = UnityEngine.Prefabs.Enemies.Wolf, count = 3 }, target = Nest.Egg };\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// The Inspector has to agree with the code, and each way it doesn't is an error at the object, with the field, what
// Unity has in it and the line that makes an entity from it: an object of the file itself in a field the code hands to
// Instantiate, an effect's prefab, a prefab whose root hasn't the field's class, a model, an asset the project hasn't,
// an object inside a prefab (in a list, whose elements have no line of their own to name: the list's), and a prefab in
// a field the code reads as an entity.
PURR_TEST(unity_simulated_class_prefab_field_the_code_and_the_inspector_disagree)
{
    spawner_project(
        "  enemyPrefab: {fileID: 202}\n  anyPrefab: " TO(100, GUID_SPARK) "\n  shotPrefab: " TO(100, GUID_PACK) "\n"
        "  waves:\n  - " TO(4300000, GUID_MODEL) "\n  - " TO(100, "7e5700000000000000000000000000ff") "\n"
        "  - " TO(202, GUID_PACK) "\n  wave:\n    what: {fileID: 0}\n    count: 0\n  target: " TO(102, GUID_WOLF) "\n", NULL);
    char said[8192];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.enemyPrefab is set to Egg in this prefab, but the code "
        "instantiates that field (Assets/Scripts/Spawner.cs:12). Set it to a prefab from the Project window\n"
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.anyPrefab is set to the prefab Assets/Spark.prefab, which "
        "has no simulated class, but the code instantiates that field (Assets/Scripts/Spawner.cs:13). Add one to the "
        "prefab's root. For a visual effect, use a GameObject field in a `partial` class and don't keep the result: "
        "`Instantiate(hitEffect, transform.position, Quaternion.identity);`\n"
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.shotPrefab is set to the prefab Assets/Pack.prefab, whose "
        "root has no Enemy. Add Enemy to the root of Assets/Pack.prefab, or set the field to another prefab\n"
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.waves is set to Assets/Model.fbx, which isn't a prefab, but "
        "the code instantiates that field (Assets/Scripts/Spawner.cs:15). Set it to a prefab whose root has a "
        "simulated class\n"
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.waves is set to an asset that isn't in the project or its "
        "packages (GUID 7e5700000000000000000000000000ff), but the code instantiates that field "
        "(Assets/Scripts/Spawner.cs:15). Set it to a prefab in the project\n"
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.waves is set to an object inside the prefab "
        "Assets/Pack.prefab, but the code instantiates that field (Assets/Scripts/Spawner.cs:15). Set it to the "
        "prefab's root, or make that object its own prefab\n"
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.target is set to the prefab Assets/Enemies/Wolf.prefab, but "
        "the code never instantiates it. Set it to an object in this prefab, or use `Instantiate(field)` in the code\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A field that holds a prefab by a component of the packages' or of Unity's on its root (`public PurrRigidbody bodyPrefab;`):
// the prefab's Purr name as any other, by the component's own ID in the prefab's file. A prefab whose root hasn't that
// component is an error that names it, its kind of collider too.
PURR_TEST(unity_simulated_class_prefab_field_of_a_body_or_a_collider)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Enemy\", \"class\": \"Enemy\", \"file\": \"Assets/Scripts/Enemy.cs\", \"line\": 4, \"fields\": [], "
        "\"requires\": [], \"methods\": [], \"commands\": []}, "
        "{\"name\": \"Spawner\", \"class\": \"Spawner\", \"file\": \"Assets/Scripts/Spawner.cs\", \"line\": 6, \"fields\": ["
        PREFAB_FIELD("bodyPrefab", 0, SPAWNED(12)) ", " PREFAB_FIELD("boxPrefab", 1, SPAWNED(13)) "], "
        "\"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"prefab\", \"type\": \"Prefab<Box3D.Body>\", \"of\": \"PurrRigidbody\"}, "
        "{\"form\": \"prefab\", \"type\": \"Prefab\", \"of\": \"BoxCollider\"}], \"enums\": []}\n";
    static const char crate[] = YAML_HEAD PREFAB_OBJECT(1, "Crate", " []", "0", SCRIPT_OF(1, GUID_ENEMY, ""))
        "--- !u!65 &103\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_IsTrigger: 0\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n"
        "  m_Center: {x: 0, y: 0, z: 0}\n"
        "--- !u!114 &104\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_UseGravity: 1\n";
    spawner_project("  bodyPrefab: " TO(104, GUID_PACK) "\n  boxPrefab: " TO(103, GUID_PACK) "\n", NULL);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pack.prefab", crate);
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", packages, 1, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Nest.prefab"),
        "    Spawner { bodyPrefab = UnityEngine.Prefabs.Pack, boxPrefab = UnityEngine.Prefabs.Pack };\n"));
    unity_sources_free(&s);

    spawner_project("  bodyPrefab: " TO(102, GUID_WOLF) "\n  boxPrefab: " TO(102, GUID_WOLF) "\n", NULL);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    char said[8192];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.bodyPrefab is set to the prefab Assets/Enemies/Wolf.prefab, whose "
        "root has no PurrRigidbody. Add PurrRigidbody to the root of Assets/Enemies/Wolf.prefab, or set the field to another prefab\n"
        "Assets/Nest.prefab: error: Nest (\"\")'s Spawner.boxPrefab is set to the prefab Assets/Enemies/Wolf.prefab, whose "
        "root has no BoxCollider. Add BoxCollider to the root of Assets/Enemies/Wolf.prefab, or set the field to another prefab\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// Effect prefabs: a Barrel whose `blast` and `flash` the code makes effects of (kind
// "unity" with "effect" in its facts, as the lowering writes a field whose `Instantiate` is a shown line), and whose
// `sound` is Unity's alone. Shed.prefab's root is a Barrel, `fields` its script's values; under it Egg, an Enemy, and
// Lamp, no one's; `scene` is a scene's text beside them, or NULL. Wolf, Pack and Spark are spawner_project's.
#define GUID_BARREL "7e5700000000000000000000000000e3"
#define GUID_SHED "7e5700000000000000000000000000a7"
#define EFFECT_FIELD(name, line) \
    "{\"name\": \"" name "\", \"key\": \"" name "\", \"kind\": \"unity\", \"serialized\": true, " \
    "\"effect\": {\"file\": \"Assets/Scripts/Barrel.cs\", \"line\": " #line "}}"

static void effects_project(const char *fields, const char *scene)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Enemy\", \"class\": \"Game.Enemy\", \"file\": \"Assets/Scripts/Enemy.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"hp\", \"key\": \"hp\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"lowered\": true, "
        "\"shape\": 0, \"default\": \"1\"}], \"requires\": [], \"methods\": [], \"commands\": []}, "
        "{\"name\": \"Barrel\", \"class\": \"Barrel\", \"file\": \"Assets/Scripts/Barrel.cs\", \"line\": 6, \"fields\": ["
        "{\"name\": \"fuse\", \"key\": \"fuse\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 0, \"default\": \"3\"}, " EFFECT_FIELD("blast", 20) ", " EFFECT_FIELD("flash", 22) ", "
        "{\"name\": \"sound\", \"key\": \"sound\", \"kind\": \"unity\", \"serialized\": true}], "
        "\"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}], \"enums\": []}\n";
    spawner_project("", NULL);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Barrel.cs.meta", META(GUID_BARREL));
    sys_remove_tree(PURR_UNITY_SCRATCH "/Assets/Nest.prefab");
    sys_remove_tree(PURR_UNITY_SCRATCH "/Assets/Nest.prefab.meta");
    char shed[4096];
    snprintf(shed, sizeof shed, "%s%s%s",
        YAML_HEAD PREFAB_OBJECT(1, "Shed", "\n  - {fileID: 201}\n  - {fileID: 301}", "0", SCRIPT_OF(1, GUID_BARREL, "")),
        fields,
        PREFAB_OBJECT(2, "Egg", " []", "101", SCRIPT_OF(2, GUID_ENEMY, "  hp: 1\n")) PREFAB_OBJECT(3, "Lamp", " []", "101", ""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Shed.prefab", shed);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Shed.prefab.meta", META(GUID_SHED));
    if (scene) {
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", scene);
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", META("7e5700000000000000000000000000a6"));
    }
}

// What an effect field holds is no value of the match's: the Barrel's component has its `fuse` alone, whatever the
// Inspector sets `blast` and `flash` to, a prefab with no simulated class (Spark, its root or its Transform, as a field
// typed by one of Unity's components names it), an object of the file's own that is no one's (Lamp), or none; and a
// scene's instance that sets them over the prefab's is read the same. A field of Unity's the code makes no effect of
// (`sound`) is none of the bake's, as before, whatever it holds.
PURR_TEST(unity_effect_field_is_no_value_of_the_match)
{
    effects_project("  fuse: 3\n  blast: " TO(100, GUID_SPARK) "\n  flash: {fileID: 300}\n  sound: " TO(100, GUID_WOLF) "\n",
        YAML_HEAD
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: " TO(102, GUID_SHED) "\n      propertyPath: blast\n      value: \n"
        "      objectReference: {fileID: 0}\n"
        "    - target: " TO(102, GUID_SHED) "\n      propertyPath: flash\n      value: \n"
        "      objectReference: " TO(101, GUID_SPARK) "\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " GUID_SHED ", type: 3}\n");
    char said[8192];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Shed.prefab"), "    Barrel { fuse = 3 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Yard.unity"), "        Barrel { fuse = 3 };\n"));
    PURR_CHECK(text_of(&s, "Assets/Spark.prefab") == NULL);
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// ...and one that holds an object of the simulation's is an error at the object, with the field, what Unity has in it,
// the line that makes an effect of it and what to write: a prefab whose root is an Enemy (the field typed as the class,
// by its name in C#, for the line to make the entity), a prefab with an Enemy under its root (what it makes kept, for
// the line to make the prefab's entities), a component of that prefab, and an object of the file's own that is an Enemy.
PURR_TEST(unity_effect_field_holding_the_simulations_objects_is_an_error)
{
    effects_project("  fuse: 3\n  blast: {fileID: 200}\n  flash: " TO(202, GUID_PACK) "\n",
        YAML_HEAD
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: " TO(102, GUID_SHED) "\n      propertyPath: blast\n      value: \n"
        "      objectReference: " TO(100, GUID_WOLF) "\n"
        "    - target: " TO(102, GUID_SHED) "\n      propertyPath: flash\n      value: \n"
        "      objectReference: " TO(100, GUID_PACK) "\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " GUID_SHED ", type: 3}\n");
    char said[8192];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Shed.prefab: error: Shed (\"\")'s Barrel.blast is set to Egg, a simulated object in this prefab, but "
        "the code makes a visual effect from that field (Assets/Scripts/Barrel.cs:20). Set it to a prefab with no "
        "simulated class from the Project window\n"
        "Assets/Shed.prefab: error: Shed (\"\")'s Barrel.flash is set to the prefab Assets/Pack.prefab, which has "
        "simulated objects, but the code makes a visual effect from that field (Assets/Scripts/Barrel.cs:22). Set it "
        "to a prefab with no simulated class, or to simulate the prefab, keep the result in a field (`public "
        "GameObject made;` and `made = Instantiate(flash, ...);`)\n"
        "Assets/Yard.unity: error: Shed (\"Shed\")'s Barrel.blast is set to the prefab Assets/Enemies/Wolf.prefab, "
        "whose root is an Enemy, but the code makes a visual effect from that field (Assets/Scripts/Barrel.cs:20). "
        "Set it to a prefab with no simulated class, or to simulate the prefab, change the field's type: `public "
        "Enemy blast;`\n"
        "Assets/Yard.unity: error: Shed (\"Shed\")'s Barrel.flash is set to the prefab Assets/Pack.prefab, which has "
        "simulated objects, but the code makes a visual effect from that field (Assets/Scripts/Barrel.cs:22). Set it "
        "to a prefab with no simulated class, or to simulate the prefab, keep the result in a field (`public "
        "GameObject made;` and `made = Instantiate(flash, ...);`)\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
// A field the Inspector decides: Gun's `shot`, a GameObject whose
// `Instantiate` makes an object asked nothing, is a prefab's field with `"either": true` in its facts, written both
// ways by the lowering. Rack.prefab's root is a Gun, with Egg (an Enemy) and Lamp (no one's) under it; `scene` is a
// scene's text beside it.
#define GUID_GUN "7e5700000000000000000000000000e4"
#define GUID_RACK "7e5700000000000000000000000000a8"
#define RACK_INSTANCE(id, shot) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n" \
    "    - target: " TO(102, GUID_RACK) "\n      propertyPath: shot\n      value: \n      objectReference: " shot "\n" \
    "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " GUID_RACK ", type: 3}\n"
static void either_project(const char *shot, const char *scene)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Enemy\", \"class\": \"Enemy\", \"file\": \"Assets/Scripts/Enemy.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"hp\", \"key\": \"hp\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"lowered\": true, "
        "\"shape\": 0, \"default\": \"1\"}], \"requires\": [], \"methods\": [], \"commands\": []}, "
        "{\"name\": \"Gun\", \"class\": \"Gun\", \"file\": \"Assets/Scripts/Gun.cs\", \"line\": 11, \"fields\": ["
        "{\"name\": \"shot\", \"key\": \"shot\", \"kind\": \"prefab\", \"serialized\": true, "
        "\"spawned\": {\"file\": \"Assets/Scripts/Gun.cs\", \"line\": 25}, \"either\": true, \"shape\": 1}], "
        "\"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}, {\"form\": \"prefab\", \"type\": \"Prefab\"}], \"enums\": []}\n";
    spawner_project("", NULL);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Gun.cs.meta", META(GUID_GUN));
    sys_remove_tree(PURR_UNITY_SCRATCH "/Assets/Nest.prefab");
    sys_remove_tree(PURR_UNITY_SCRATCH "/Assets/Nest.prefab.meta");
    char rack[4096];
    snprintf(rack, sizeof rack, "%s  shot: %s\n%s",
        YAML_HEAD PREFAB_OBJECT(1, "Rack", "\n  - {fileID: 201}\n  - {fileID: 301}", "0", SCRIPT_OF(1, GUID_GUN, "")), shot,
        PREFAB_OBJECT(2, "Egg", " []", "101", SCRIPT_OF(2, GUID_ENEMY, "  hp: 1\n")) PREFAB_OBJECT(3, "Lamp", " []", "101", ""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rack.prefab", rack);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Rack.prefab.meta", META(GUID_RACK));
    if (scene) {
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", scene);
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", META("7e5700000000000000000000000000a9"));
    }
}

// Whether any text the bake writes has `part`
static bool any_has(const unity_sources *s, const char *part)
{
    for (int i = 0; i < s->count; i++) {
        if (strstr(s->items[i].text, part)) return true;
    }
    return false;
}

// What each Gun's `shot` holds, written as the line needs it: the prefab where what the Inspector set holds the
// simulation's objects (Wolf, an Enemy; Pack, an Enemy under its root), the mark of an effect where it holds none (Spark,
// by its root or its Transform; Lamp, an object of the file that is no one's), and nothing where it holds nothing; each
// in the prefab and at a scene's instances that set it over the prefab's. The mark is declared once, where a field the
// Inspector decides is in the facts, and nowhere else (an effect's field alone declares none).
PURR_TEST(unity_either_field_holds_the_prefab_or_the_mark_of_an_effect)
{
    either_project("{fileID: 300}",
        YAML_HEAD RACK_INSTANCE(500, TO(100, GUID_WOLF)) RACK_INSTANCE(600, TO(100, GUID_SPARK))
        RACK_INSTANCE(700, TO(101, GUID_SPARK)) RACK_INSTANCE(800, TO(100, GUID_PACK)) RACK_INSTANCE(900, "{fileID: 0}"));
    char said[8192];
    PURR_CHECK(read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, ""));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Rack.prefab"), "    Gun { shot = UnityEngine.Effect };\n"));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "        Gun { shot = UnityEngine.Prefabs.Enemies.Wolf };\n"));
    PURR_CHECK(has(yard, "        Gun { shot = UnityEngine.Prefabs.Pack };\n"));
    PURR_CHECK(has(yard, "        Gun { shot = default };\n"));
    int marks = 0;
    for (const char *at = yard; at && (at = strstr(at, "Gun { shot = UnityEngine.Effect }")) != NULL; at++) marks++;
    PURR_CHECK(marks == 2);
    PURR_CHECK(text_of(&s, "Assets/Spark.prefab") == NULL);
    PURR_CHECK(any_has(&s, "namespace UnityEngine\n{\n    prefab Effect { }\n}\n"));
    unity_sources_free(&s);
    effects_project("  fuse: 3\n  blast: " TO(100, GUID_SPARK) "\n", NULL);
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(!any_has(&s, "prefab Effect"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// ...and an object of the file that is the simulation's is no prefab to spawn and no effect: the spawn's error, at the
// object, with the line.
PURR_TEST(unity_either_field_holding_an_object_of_the_simulations_is_an_error)
{
    either_project("{fileID: 200}", NULL);
    char said[8192];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Rack.prefab: error: Rack (\"\")'s Gun.shot is set to Egg in this prefab, but the code instantiates "
        "that field (Assets/Scripts/Gun.cs:25). Set it to a prefab from the Project window\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}
#undef RACK_INSTANCE
#undef GUID_RACK
#undef GUID_GUN
#undef EFFECT_FIELD

// Classes under a class and an interface,
// as the lowering's facts have them: Unit, with Harvester and Soldier under it (each
// `"base": "Unit"`); Crate; all four implement IDamageable, which the code reaches entities through; Lever, which
// doesn't; and Gunner, whose `target` and `other` are typed by the interface and `ally` by the base. Unity saves a
// Harvester's every field, its Unit's too, in the one script's map. Worker.prefab's root is a Harvester; `scene` is a
// scene's text beside it, or NULL.
#define GUID_UNIT "7e5700000000000000000000000000b1"
#define GUID_HARVESTER "7e5700000000000000000000000000b2"
#define GUID_SOLDIER "7e5700000000000000000000000000b3"
#define GUID_CRATE "7e5700000000000000000000000000b4"
#define GUID_LEVER "7e5700000000000000000000000000b5"
#define GUID_GUNNER "7e5700000000000000000000000000b6"
#define GUID_WORKER "7e5700000000000000000000000000b7"
#define INT_FIELD(name) \
    "{\"name\": \"" name "\", \"key\": \"" name "\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, " \
    "\"lowered\": true, \"shape\": 0}"
#define REF_FIELD(name, shape) \
    "{\"name\": \"" name "\", \"key\": \"" name "\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, " \
    "\"lowered\": true, \"shape\": " #shape ", \"default\": \"default\"}"
// A field typed by the interface, which Unity doesn't save: Unity saves the object in the field the post-processor
// gives the class (`saved`), or saved it under the field's own name while it was typed by a class (`formerly`)
#define SAVED_FIELD(name, shape) \
    "{\"name\": \"" name "\", \"key\": \"" name "\", \"saved\": \"<" name ">k__BackingField\", \"formerly\": [\"" name "\"], " \
    "\"kind\": \"state\", \"serialized\": true, \"lowered\": true, \"shape\": " #shape ", \"default\": \"default\"}"
#define CLASS_OF(name, base, fields, requires, interfaces) \
    "{\"name\": \"" name "\", \"class\": \"" name "\"" base ", \"file\": \"Assets/Scripts/" name ".cs\", \"line\": 3, " \
    "\"fields\": [" fields "], \"requires\": [" requires "]," interfaces " \"methods\": [], \"commands\": []}"

static void tree_project(const char *scene)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        CLASS_OF("Crate", "", INT_FIELD("hp"), "", " \"interfaces\": [\"IDamageable\"],") ", "
        CLASS_OF("Gunner", "", SAVED_FIELD("target", 1) ", " SAVED_FIELD("other", 1) ", " REF_FIELD("ally", 2), "", "") ", "
        CLASS_OF("Harvester", ", \"base\": \"Unit\"", INT_FIELD("carried"), "\"Unit\"", " \"interfaces\": [\"IDamageable\"],") ", "
        CLASS_OF("Lever", "", INT_FIELD("pulls"), "", "") ", "
        CLASS_OF("Soldier", ", \"base\": \"Unit\"", INT_FIELD("rank"), "\"Unit\"", " \"interfaces\": [\"IDamageable\"],") ", "
        CLASS_OF("Unit", "", INT_FIELD("health") ", " INT_FIELD("hits"), "", " \"interfaces\": [\"IDamageable\"],") "], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}, {\"form\": \"entity\", \"type\": \"Entity\", \"of\": \"IDamageable\"}, "
        "{\"form\": \"entity\", \"type\": \"Entity\", \"of\": \"Unit\"}], \"enums\": []}\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", META(GUID_UNIT));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Harvester.cs.meta", META(GUID_HARVESTER));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Soldier.cs.meta", META(GUID_SOLDIER));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Crate.cs.meta", META(GUID_CRATE));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Lever.cs.meta", META(GUID_LEVER));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Gunner.cs.meta", META(GUID_GUNNER));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Worker.prefab",
        YAML_HEAD PREFAB_OBJECT(1, "Worker", " []", "0", SCRIPT_OF(1, GUID_HARVESTER, "  health: 20\n  hits: 1\n  carried: 3\n")));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Worker.prefab.meta", META(GUID_WORKER));
    if (scene) {
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", scene);
        sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", META("7e5700000000000000000000000000b8"));
    }
}

// An instance of a prefab in a scene: `changes` its m_Modifications' entries, `removed` its m_RemovedComponents'
#define WORKER_INSTANCE(id, name, changes, removed) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n" \
    "    - target: " TO(100, GUID_WORKER) "\n      propertyPath: m_Name\n      value: " name "\n" \
    "      objectReference: {fileID: 0}\n" changes "    m_RemovedComponents:" removed "\n" \
    "  m_SourcePrefab: {fileID: 100100000, guid: " GUID_WORKER ", type: 3}\n"
#define WORKER_CHANGE(path, value) \
    "    - target: " TO(102, GUID_WORKER) "\n      propertyPath: " path "\n      value: " value "\n" \
    "      objectReference: {fileID: 0}\n"

// A Harvester's object is a Unit: its script's map holds both classes' fields, and the bake writes the Harvester's
// component with its own and the Unit's with the Unit's, in a prefab, in a scene's object, and where a scene's instance
// changes a field of each. An instance that takes the Harvester away takes its Unit with it. A field typed by the base
// names an object of a class under it; one typed by an interface, an object of any class that implements it, read from
// the field Unity saves it in (`target`) or from the field's own name, where it was saved while typed by a class
// (`other`).
PURR_TEST(unity_simulated_class_under_another_is_both_components)
{
    tree_project(YAML_HEAD
        WORKER_INSTANCE(500, "First", WORKER_CHANGE("health", "25") WORKER_CHANGE("carried", "4"), " []")
        WORKER_INSTANCE(600, "Second", "", "\n    - " TO(102, GUID_WORKER))
        PREFAB_OBJECT(7, "Hand", " []", "0", SCRIPT_OF(7, GUID_HARVESTER, "  health: 30\n  hits: 0\n  carried: 2\n"))
        PREFAB_OBJECT(8, "Gun", " []", "0", SCRIPT_OF(8, GUID_GUNNER, "  <target>k__BackingField: {fileID: 902}\n  other: {fileID: 702}\n  ally: {fileID: 700}\n"))
        PREFAB_OBJECT(9, "Box", " []", "0", SCRIPT_OF(9, GUID_CRATE, "  hp: 9\n"))
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n  - {fileID: 600}\n"
        "  - {fileID: 701}\n  - {fileID: 801}\n  - {fileID: 901}\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *worker = text_of(&s, "Assets/Worker.prefab");
    PURR_CHECK(has(worker, "    Harvester { carried = 3 };\n    Unit { health = 20, hits = 1 };\n"));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "Harvester { carried = 4 };\n        Unit { health = 25, hits = 1 };\n"));
    PURR_CHECK(has(yard, "Harvester { carried = 2 };\n        Unit { health = 30, hits = 0 };\n"));
    PURR_CHECK(has(yard, "Gunner { target = Box, other = Hand, ally = Hand };\n"));
    PURR_CHECK(has(yard, "Crate { hp = 9 };\n"));
    PURR_CHECK(!strstr(yard, "entity Second"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// What the bake refuses of classes under a class and of an interface, each said at its object: a class's own script
// beside a class under it (Unit and Harvester), two classes under one (Harvester and Soldier), two classes that each
// implement an interface the code reaches through (Crate and Unit), and a field typed by the interface that names an
// object with no class that implements it (a Lever).
PURR_TEST(unity_simulated_class_under_another_the_bake_refuses)
{
    tree_project(YAML_HEAD
        PREFAB_OBJECT(1, "Twice", " []", "0", SCRIPT_OF(1, GUID_UNIT, "  health: 1\n  hits: 0\n")
            "--- !u!114 &103\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
            "  m_Script: {fileID: 11500000, guid: " GUID_HARVESTER ", type: 3}\n  health: 2\n  hits: 0\n  carried: 0\n")
        PREFAB_OBJECT(2, "Pair", " []", "0", SCRIPT_OF(2, GUID_HARVESTER, "  health: 1\n  hits: 0\n  carried: 0\n")
            "--- !u!114 &203\nMonoBehaviour:\n  m_GameObject: {fileID: 200}\n  m_Enabled: 1\n"
            "  m_Script: {fileID: 11500000, guid: " GUID_SOLDIER ", type: 3}\n  health: 2\n  hits: 0\n  rank: 1\n")
        PREFAB_OBJECT(3, "Both", " []", "0", SCRIPT_OF(3, GUID_CRATE, "  hp: 1\n")
            "--- !u!114 &303\nMonoBehaviour:\n  m_GameObject: {fileID: 300}\n  m_Enabled: 1\n"
            "  m_Script: {fileID: 11500000, guid: " GUID_UNIT ", type: 3}\n  health: 2\n  hits: 0\n")
        PREFAB_OBJECT(4, "Pull", " []", "0", SCRIPT_OF(4, GUID_LEVER, "  pulls: 0\n"))
        PREFAB_OBJECT(5, "Gun", " []", "0", SCRIPT_OF(5, GUID_GUNNER, "  <target>k__BackingField: {fileID: 402}\n  <other>k__BackingField: {fileID: 0}\n  ally: {fileID: 402}\n"))
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n  - {fileID: 201}\n"
        "  - {fileID: 301}\n  - {fileID: 401}\n  - {fileID: 501}\n");
    char said[8192];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Yard.unity: error: Twice (\"Twice\") has Unit and Harvester, but a Harvester is already a Unit. "
        "Remove Unit from that object\n"
        "Assets/Yard.unity: error: Pair (\"Pair\") has Harvester and Soldier, which both inherit from Unit. An object "
        "can have only one of them, so move one to another object\n"
        "Assets/Yard.unity: error: Both (\"Both\") has Crate and Unit, which both implement IDamageable, so the code "
        "can't tell which one to use. Move one to another object, or remove IDamageable from one\n"
        "Assets/Yard.unity: error: Gun (\"Gun\")'s Gunner.target is set to Pull, which has no class that implements "
        "IDamageable. Set it to an object that has one (Crate or Unit), or add one to Pull\n"
        "Assets/Yard.unity: error: Gun (\"Gun\")'s Gunner.ally is set to Pull, which has no Unit. Add Unit to Pull, "
        "or set the field to an object that has it\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A Harvester under a Unit whose simulated code reads its object's Rigidbody: the lowering says each class needs
// Box3D.Body (the Unit's [Simulate] method is lowered for the Harvester too, compiler/csharp/tests/identity-inherit-bodies),
// and a Rigidbody2D's Box2D.Body the same way. `rigidbody` is a Rigidbody's document on the object, or "".
static void rolling_project(const char *rigidbody)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        CLASS_OF("Harvester", ", \"base\": \"Unit\"", INT_FIELD("carried"), "\"Unit\", \"Box3D.Body\"", "") ", "
        CLASS_OF("Unit", "", INT_FIELD("health"), "\"Box3D.Body\"", "") "], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}], \"enums\": []}\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Unit.cs.meta", META(GUID_UNIT));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Harvester.cs.meta", META(GUID_HARVESTER));
    char scene[2048];
    snprintf(scene, sizeof scene, "%s%s%s",
             YAML_HEAD PREFAB_OBJECT(1, "Rolling", " []", "0", SCRIPT_OF(1, GUID_HARVESTER, "  health: 20\n  carried: 3\n")),
             rigidbody, "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity", scene);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", META("7e5700000000000000000000000000b8"));
}

// The Harvester's object with a Rigidbody is an entity with both classes' components and the body Unity's Rigidbody is
// baked to; without one it is refused once, at the class the object has (its script is the Harvester), with what to add.
PURR_TEST(unity_simulated_class_under_another_with_the_body_its_base_reads)
{
    static const unity_package box3d_package[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    rolling_project("--- !u!114 &103\n" PURR_RIGIDBODY_YAML "  m_GameObject: {fileID: 100}\n  serializedVersion: 4\n  m_Mass: 2\n"
                    "  m_UseGravity: 1\n  m_IsKinematic: 0\n");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", box3d_package, 1, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "Harvester { carried = 3 };\n"));
    PURR_CHECK(has(yard, "Unit { health = 20 };\n"));
    PURR_CHECK(has(yard, "Box3D.Body {"));
    unity_sources_free(&s);

    rolling_project("");
    char said[4096];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, "Assets/Yard.unity: error: Rolling (\"Rolling\") has Harvester, which needs a PurrRigidbody "
                          "on the same object. Add a PurrRigidbody to it\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A quoted text's closing quote alone on a line further out than its key is the text's end, as Unity writes a text
// that ends in a line break; another line that starts with a quote isn't, nor a quote of the other kind: the text is
// what there was of it, and the map goes on.
PURR_TEST(unity_yaml_text_closed_at_a_lines_start)
{
    yaml_file f;
    PURR_REQUIRE(yaml_read("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &1\nThing:\n  note: 'a\n\n'\n  size: 4\n", &f));
    PURR_REQUIRE(f.count == 1);
    PURR_CHECK(strcmp(yaml_text(f.documents[0].body, "note", ""), "a\n") == 0);
    PURR_CHECK(yaml_number(f.documents[0].body, "size", 0) == 4);
    yaml_free(&f);
    PURR_REQUIRE(yaml_read("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &1\nThing:\n  note: 'a\n  'b': 1\n  size: 4\n", &f));
    PURR_CHECK(strcmp(yaml_text(f.documents[0].body, "note", ""), "a") == 0);
    PURR_CHECK(yaml_number(f.documents[0].body, "size", 0) == 4);
    yaml_free(&f);
    PURR_REQUIRE(yaml_read("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &1\nThing:\n  note: \"a\n\n'\n  size: 4\n", &f));
    PURR_CHECK(strchr(yaml_text(f.documents[0].body, "note", ""), '\'') == NULL);
    yaml_free(&f);
}

// A reference Unity wrapped over two lines, as it does a long one: under a list's dash, as a list's item and as a map's
// value, each read whole, and what's after it still read
PURR_TEST(unity_yaml_reference_over_two_lines)
{
    yaml_file f;
    PURR_REQUIRE(yaml_read("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1001 &1\nPrefabInstance:\n  m_Modification:\n"
                           "    m_Modifications:\n"
                           "    - target: {fileID: 1234567890123456789, guid: 0123456789abcdef0123456789abcdef,\n        type: 3}\n"
                           "      propertyPath: m_Name\n      value: Player\n"
                           "    m_RemovedComponents:\n"
                           "    - {fileID: 1234567890123456789, guid: 0123456789abcdef0123456789abcdef,\r\n      type: 3}\r\n"
                           "    - {fileID: 7}\n"
                           "  m_SourcePrefab: {fileID: 100100000, guid: 7e57000000000000000000000000beef,\n    type: 3}\n"
                           "  m_After: 5\n", &f));
    PURR_REQUIRE(f.count == 1);
    const yaml_node *body = f.documents[0].body, *changes = yaml_get(body, "m_Modification");
    const yaml_node *set = yaml_get(changes, "m_Modifications"), *removed = yaml_get(changes, "m_RemovedComponents");
    PURR_REQUIRE(set && set->kind == YAML_SEQ && set->count == 1);
    PURR_CHECK(yaml_number(yaml_get(set->items[0], "target"), "type", 0) == 3);
    PURR_CHECK(strcmp(yaml_text(set->items[0], "value", ""), "Player") == 0);
    PURR_REQUIRE(removed && removed->kind == YAML_SEQ && removed->count == 2);
    PURR_CHECK(yaml_number(removed->items[0], "type", 0) == 3 && yaml_number(removed->items[1], "fileID", 0) == 7);
    char guid[33];
    yaml_reference(yaml_get(body, "m_SourcePrefab"), guid);
    PURR_CHECK(strcmp(guid, "7e57000000000000000000000000beef") == 0);
    PURR_CHECK(yaml_number(yaml_get(body, "m_SourcePrefab"), "type", 0) == 3 && yaml_number(body, "m_After", 0) == 5);
    yaml_free(&f);
}

// A list of lists, as Unity writes a PolygonCollider2D's paths: each list's first item on its dash's line after a
// second dash (`- - {x: 0, y: 0}`), the rest under it; a third list in a list as deep, and the map going on after
PURR_TEST(unity_yaml_list_of_lists)
{
    yaml_file f;
    PURR_REQUIRE(yaml_read("%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!60 &1\nPolygonCollider2D:\n  m_Points:\n"
                           "    m_Paths:\n    - - {x: 0, y: 0}\n      - {x: 3, y: 0}\n      - {x: 3, y: 1}\n"
                           "    - - {x: 5, y: 6}\n    - - - 7\n        - 8\n      - - 9\n  m_UseDelaunayMesh: 1\n", &f));
    PURR_REQUIRE(f.count == 1);
    const yaml_node *paths = yaml_get(yaml_get(f.documents[0].body, "m_Points"), "m_Paths");
    PURR_REQUIRE(paths && paths->kind == YAML_SEQ && paths->count == 3);
    PURR_REQUIRE(paths->items[0]->kind == YAML_SEQ && paths->items[0]->count == 3);
    PURR_CHECK(yaml_number(paths->items[0]->items[1], "x", 0) == 3 && yaml_number(paths->items[0]->items[2], "y", 0) == 1);
    PURR_REQUIRE(paths->items[1]->kind == YAML_SEQ && paths->items[1]->count == 1);
    PURR_CHECK(yaml_number(paths->items[1]->items[0], "y", 0) == 6);
    const yaml_node *deep = paths->items[2];
    PURR_REQUIRE(deep->kind == YAML_SEQ && deep->count == 2 && deep->items[0]->kind == YAML_SEQ && deep->items[0]->count == 2);
    PURR_CHECK(strcmp(deep->items[0]->items[1]->text, "8") == 0 && strcmp(deep->items[1]->items[0]->text, "9") == 0);
    PURR_CHECK(yaml_number(f.documents[0].body, "m_UseDelaunayMesh", 0) == 1);
    yaml_free(&f);
}

// A class named Type, in the prefab named after it: PurrGame's name for it is Named, as an alias can't have the name of
// what it is of.
PURR_TEST(unity_simulated_class_named_type)
{
    class_project("Type", CLASS("Type", "Assets/Scripts/Type.cs"), true);
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    const char *prefab = text_of(&s, "Assets/Type.prefab");
    PURR_CHECK(prefab && strstr(prefab, "    PurrGame.Type.Named { size = 4 };\n"));
    const char *declared = text_of(&s, UNITY_SOURCE_PATH);
    PURR_CHECK(declared && strstr(declared, "\nnamespace PurrGame.Type\n{\n    using Named = Type;\n}\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A class with the name of a type the build's own declarations have in UnityEngine (Source, which every entity of
// Unity's has, and Inactive, one that's off): the text of Unity's assets is inside UnityEngine, where the name means the
// build's own, so the class is written by PurrGame's name for it, wherever it is. One in a namespace has a name of its own.
PURR_TEST(unity_simulated_class_named_as_one_of_the_builds_own)
{
    static const char *const names[] = {"Source", "Inactive"};
    static const char *const facts[] = {CLASS("Source", "Assets/Scripts/Source.cs"), CLASS("Inactive", "Assets/Scripts/Inactive.cs")};
    unity_sources s;
    for (int i = 0; i < 2; i++) {
        char expected[256];
        class_project(names[i], facts[i], true);
        PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
        snprintf(expected, sizeof expected, "Assets/%s.prefab", names[i]);
        const char *prefab = text_of(&s, expected);
        PURR_CHECK(has(prefab, "    UnityEngine.Source { asset = 0, node = 0 };\n"));
        snprintf(expected, sizeof expected, "    PurrGame.%s.Type { size = 4 };\n", names[i]);
        PURR_CHECK(has(prefab, expected));
        snprintf(expected, sizeof expected, "namespace PurrGame.%s\n{\n    using Type = %s;\n}\n", names[i], names[i]);
        PURR_CHECK(has(text_of(&s, UNITY_SOURCE_PATH), expected));
        unity_sources_free(&s);
    }
    class_project("Source", FACTS("Game.Source", "Game.Source", "Assets/Scripts/Source.cs", AN_INT), true);
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Source.prefab"), "    UnityEngine.Source { asset = 0, node = 0 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Source.prefab"), "    Game.Source { size = 4 };\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A [Dev] class and a [Dev] command of another: a development build's bake has both, and a
// release's has neither, the object that holds nothing else being no entity.
PURR_TEST(unity_dev_classes_are_a_development_builds)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Game.Cheats\", \"class\": \"Game.Cheats\", \"dev\": true, \"file\": \"Assets/Scripts/Cheats.cs\", \"line\": 4, "
        "\"fields\": [{\"name\": \"size\", \"key\": \"size\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 0, \"default\": \"1\"}], \"requires\": [], \"methods\": [], \"commands\": []}, "
        "{\"name\": \"Game.Gun\", \"class\": \"Game.Gun\", \"file\": \"Assets/Scripts/Gun.cs\", \"line\": 4, \"fields\": [], "
        "\"requires\": [], \"methods\": [], \"commands\": [{\"purr\": \"Game.Gun_Give\", \"method\": \"Give\", \"dev\": true, \"payload\": [], \"line\": 6}, "
        "{\"purr\": \"Game.Gun_Fire\", \"method\": \"Fire\", \"payload\": [], \"line\": 7}]}], "
        "\"shapes\": [" AN_INT "], \"enums\": []}\n";
    static const char schema[] = "{\"abi\":1}";
    class_project("Cheats", facts, true);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Gun.cs.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000f00d\n");
    unity_sources s;
    uint32_t size = 0;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Cheats.prefab"), "{ size = 4 };\n"));
    unity_sources_free(&s);
    char *with = unity_identities_schema(PURR_UNITY_SCRATCH "/Assets", schema, (uint32_t)strlen(schema), &size);
    PURR_CHECK(says(with, "{\"abi\":1,\"identities\":["
                          "{\"name\":\"Game.Cheats\",\"class\":\"Game.Cheats\",\"assembly\":\"Game\",\"commands\":[]},"
                          "{\"name\":\"Game.Gun\",\"class\":\"Game.Gun\",\"assembly\":\"Game\",\"commands\":["
                          "{\"name\":\"Game.Gun_Give\",\"method\":\"Give\"},{\"name\":\"Game.Gun_Fire\",\"method\":\"Fire\"}]}]}"));
    free(with);

    unity_assets_set_dev(false);
    const bool read = unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s);
    with = unity_identities_schema(PURR_UNITY_SCRATCH "/Assets", schema, (uint32_t)strlen(schema), &size);
    unity_assets_set_dev(true);
    PURR_REQUIRE(read);
    for (int i = 0; i < s.count; i++) PURR_CHECK(!s.items[i].text || strcmp(s.items[i].path, UNITY_CSHARP_FOLDER "Game.purr") == 0 || !strstr(s.items[i].text, "Game.Cheats"));
    PURR_CHECK(text_of(&s, "Assets/Cheats.prefab") == NULL);
    unity_sources_free(&s);
    PURR_CHECK(says(with, "{\"abi\":1,\"identities\":["
                          "{\"name\":\"Game.Gun\",\"class\":\"Game.Gun\",\"assembly\":\"Game\",\"commands\":["
                          "{\"name\":\"Game.Gun_Fire\",\"method\":\"Fire\"}]}]}"));
    free(with);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// The schema Unity's side gets, with the project's simulated classes: each one's component, C# class and assembly,
// and its commands, each the schema's command and the class's method, in the files' order (an assembly's after
// another's, by name); the schema as it is for a project with none. A facts file changes the stamp purr builds by.
PURR_TEST(unity_schema_names_the_simulated_classes)
{
    static const char schema[] = "{\"abi\":1,\"scenes\":[]}";
    uint32_t size = 0;
    char *with = unity_identities_schema(IDENTITIES "/Assets", schema, (uint32_t)strlen(schema), &size);
    PURR_REQUIRE(with != NULL);
    static const char expected[] =
        "{\"abi\":1,\"scenes\":[],\"identities\":["
        "{\"name\":\"Game.Enemy\",\"class\":\"Game.Enemy\",\"assembly\":\"Assembly-CSharp\",\"commands\":["
        "{\"name\":\"Game.Enemy_Poison\",\"method\":\"Poison\"},{\"name\":\"Game.Enemy_Heal\",\"method\":\"Heal\"}]},"
        "{\"name\":\"Health\",\"class\":\"Health\",\"assembly\":\"Assembly-CSharp\",\"commands\":[]},"
        "{\"name\":\"Pair\",\"class\":\"Pair\",\"assembly\":\"Assembly-CSharp\",\"commands\":[]},"
        "{\"name\":\"Renamed\",\"class\":\"Renamed\",\"assembly\":\"Assembly-CSharp\",\"commands\":[]},"
        "{\"name\":\"Game.Unit\",\"class\":\"Game.Unit\",\"assembly\":\"Assembly-CSharp\",\"commands\":[]},"
        "{\"name\":\"Game.Aim\",\"class\":\"Game.Aim\",\"assembly\":\"Refs\",\"commands\":[]},"
        "{\"name\":\"Game.Links\",\"class\":\"Game.Links\",\"assembly\":\"Refs\",\"commands\":[]},"
        "{\"name\":\"Game.Spawner\",\"class\":\"Game.Spawner\",\"assembly\":\"Refs\",\"commands\":[]},"
        "{\"name\":\"Units.Turret\",\"class\":\"Units.Turret\",\"assembly\":\"Units\",\"commands\":[]}]}";
    PURR_CHECK(says(with, expected));
    PURR_CHECK(size == strlen(expected));
    free(with);
    with = unity_identities_schema(PURR_UNITY_FIXTURE, schema, (uint32_t)strlen(schema), &size);
    PURR_REQUIRE(with != NULL);
    PURR_CHECK(strcmp(with, schema) == 0 && size == strlen(schema));
    free(with);

    thing_project(THING("Assets/Scripts/Thing.cs"), true);
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    const unsigned long long one = unity_csharp_stamp(assets);
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, THING("Assets/Scripts/Moved/Thing.cs")));
    const unsigned long long changed = unity_csharp_stamp(assets);
    PURR_CHECK(changed != one);
    PURR_REQUIRE(sys_remove(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX));
    PURR_CHECK(unity_csharp_stamp(assets) != changed && unity_csharp_stamp(assets) != one);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A project whose game has a data type, TurretBlueprint (a ScriptableObject class of its C#: the facts' "data"), with
// a field of each kind the lowering gives one, and Builder, a simulated class whose fields name its assets: one alone,
// and a list. Its assets are written by hand as Unity 6000.0 writes a ScriptableObject's (`.asset`, the object a
// MonoBehaviour of the class's script, the file's asset 11400000; a reference to another asset its ID, its GUID and
// type 2; to one beside it in the file, its ID alone): Missile; Basic, which upgrades to Missile; and Pack, whose file
// holds two more beside it, one named Basic too and one named `with`, a word of Purr's, and which upgrades to the first
// of them. `faults` is Shop's Builder's fields where they aren't the good ones, and `extra` more of the facts' data
// types, after TurretBlueprint.
#define GUID_BUILDER "7e5700000000000000000000000000c1"
#define GUID_BLUEPRINT "7e5700000000000000000000000000c2"
#define GUID_MISSILE "7e5700000000000000000000000000b0"
#define GUID_BASIC "7e5700000000000000000000000000b1"
#define GUID_BUNDLE "7e5700000000000000000000000000b2"
#define DATA_FIELD(name, shape) "{\"name\": \"" name "\", \"key\": \"" name "\", \"shape\": " #shape "}"
#define BLUEPRINT(id, name, fields) \
    "--- !u!114 &" #id "\nMonoBehaviour:\n  m_ObjectHideFlags: 0\n  m_CorrespondingSourceObject: {fileID: 0}\n" \
    "  m_PrefabInstance: {fileID: 0}\n  m_PrefabAsset: {fileID: 0}\n  m_GameObject: {fileID: 0}\n  m_Enabled: 1\n" \
    "  m_EditorHideFlags: 0\n  m_Script: {fileID: 11500000, guid: " GUID_BLUEPRINT ", type: 3}\n  m_Name: " name "\n" \
    "  m_EditorClassIdentifier: \n" fields
#define ASSET_TO(id, guid) "{fileID: " #id ", guid: " guid ", type: 2}"

static const char *data_shapes = ""; // ...and more of the facts' shapes, from 12
static void data_project(const char *builder, const char *extra)
{
    char facts[8192];
    snprintf(facts, sizeof facts,
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Enemy\", \"class\": \"Enemy\", \"file\": \"Assets/Scripts/Enemy.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"hp\", \"key\": \"hp\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, \"lowered\": true, "
        "\"shape\": 0, \"default\": \"1\"}], \"requires\": [], \"methods\": [], \"commands\": []}, "
        "{\"name\": \"Builder\", \"class\": \"Builder\", \"file\": \"Assets/Scripts/Builder.cs\", \"line\": 6, \"fields\": ["
        "{\"name\": \"pick\", \"key\": \"pick\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 1, \"default\": \"default\"}, "
        "{\"name\": \"shop\", \"key\": \"shop\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 2, \"default\": \"[]\"}], \"requires\": [], \"methods\": [], \"commands\": []}], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}, {\"form\": \"data\", \"type\": \"TurretBlueprint\"}, "
        "{\"form\": \"list\", \"type\": \"List<TurretBlueprint>\", \"element\": 1}, {\"form\": \"prefab\", \"type\": \"Prefab\"}, "
        "{\"form\": \"enum\", \"type\": \"Tier\", \"enum\": \"Tier\"}, {\"form\": \"number\", \"type\": \"float\"}, "
        "{\"form\": \"struct\", \"type\": \"Coverage\", \"fields\": [" DATA_FIELD("range", 5) ", " DATA_FIELD("targets", 0) "]}, "
        "{\"form\": \"list\", \"type\": \"List<int>\", \"element\": 0}, "
        "{\"form\": \"struct\", \"type\": \"Stage\", \"fields\": [" DATA_FIELD("shots", 0) "]}, "
        "{\"form\": \"list\", \"type\": \"List<Stage>\", \"element\": 8}, {\"form\": \"string\", \"type\": \"string\"}, "
        "{\"form\": \"list\", \"type\": \"List<string>\", \"element\": 10}%s], "
        "\"enums\": [{\"name\": \"Tier\", \"members\": [\"Low\", \"High\"], \"values\": [0, 1]}], "
        "\"data\": [{\"name\": \"TurretBlueprint\", \"class\": \"TurretBlueprint\", \"file\": \"Assets/Scripts/TurretBlueprint.cs\", "
        "\"line\": 5, \"fields\": [" DATA_FIELD("cost", 0) ", "
        "{\"name\": \"prefab\", \"key\": \"prefab\", \"spawned\": {\"file\": \"Assets/Scripts/Builder.cs\", \"line\": 20}, "
        "\"shape\": 3}, " DATA_FIELD("tier", 4) ", " DATA_FIELD("coverage", 6) ", " DATA_FIELD("costs", 7) ", "
        DATA_FIELD("stages", 9) ", " DATA_FIELD("tags", 11) ", " DATA_FIELD("upgrade", 1) ", " DATA_FIELD("label", 10) "]}%s]}\n",
        data_shapes, extra);
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Enemies");
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Data");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Enemy.cs.meta", META(GUID_ENEMY));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Builder.cs.meta", META(GUID_BUILDER));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/TurretBlueprint.cs.meta", META(GUID_BLUEPRINT));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Enemies/Wolf.prefab",
        YAML_HEAD PREFAB_OBJECT(1, "Wolf", " []", "0", SCRIPT_OF(1, GUID_ENEMY, "  hp: 20\n")));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Enemies/Wolf.prefab.meta", META(GUID_WOLF));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Spark.prefab", YAML_HEAD PREFAB_OBJECT(1, "Spark", " []", "0", ""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Spark.prefab.meta", META(GUID_SPARK));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Missile.asset", YAML_HEAD BLUEPRINT(11400000, "Missile",
        "  cost: 150\n  prefab: " TO(100, GUID_WOLF) "\n  tier: 1\n  coverage:\n    range: 8.5\n    targets: 2\n"
        "  costs: 3c000000\n  stages:\n  - shots: 1\n  - shots: 3\n  tags:\n  - air\n  - splash\n  upgrade: {fileID: 0}\n"
        "  label: \"Fires: twice\"\n"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Missile.asset.meta", META(GUID_MISSILE));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Basic.asset", YAML_HEAD BLUEPRINT(11400000, "Basic",
        "  cost: 100\n  prefab: {fileID: 0}\n  tier: 0\n  coverage:\n    range: 3\n    targets: 1\n  costs: \n"
        "  stages: []\n  tags: []\n  upgrade: " ASSET_TO(11400000, GUID_MISSILE) "\n  label: \n"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Basic.asset.meta", META(GUID_BASIC));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Pack.asset", YAML_HEAD
        BLUEPRINT(11400000, "Pack", "  cost: 5\n  upgrade: {fileID: -4300000000000000000}\n")
        BLUEPRINT(-4300000000000000000, "Basic", "  cost: 6\n")
        BLUEPRINT(5, "with", "  cost: 7\n"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Pack.asset.meta", META(GUID_BUNDLE));
    // An asset that is no data type's, which isn't read as YAML
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Lighting.asset", YAML_HEAD "--- !u!850595691 &4890085278179872738\n"
        "LightingSettings:\n  m_Name: Lighting\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Lighting.asset.meta", META("7e5700000000000000000000000000b9"));
    char shop[4096];
    snprintf(shop, sizeof shop, "%s%s", YAML_HEAD PREFAB_OBJECT(1, "Shop", " []", "0", SCRIPT_OF(1, GUID_BUILDER, "")),
             builder);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Shop.prefab", shop);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Shop.prefab.meta", META(GUID_NEST));
}

// The data type's assets are its rows, in a source of their own (UNITY_DATA_PATH), ordered by their files' GUIDs and
// then their IDs in the file, whatever the files are called: Missile, Basic, then Pack's three, the one beside Pack
// with the most negative ID first. Each row has its name and the values Unity saved, each in its field's type: a
// number, a prefab by its Purr name, an enum's member, a struct, a list as Unity's hex and as items, a list of structs
// and of text, another row (one beside it in its file by the ID alone), and text with a colon in it. A field Unity
// has no value of is left to its default. A row's name is its asset's, made Purr's, with _2 after the second Basic
// and _ after `with`. Builder's fields name rows, alone and in a list; the map lists each type's rows in order, a
// value being its place from 1.
PURR_TEST(unity_data_assets_are_rows)
{
    data_project("  pick: " ASSET_TO(11400000, GUID_MISSILE) "\n  shop:\n  - " ASSET_TO(11400000, GUID_BASIC) "\n"
                 "  - " ASSET_TO(-4300000000000000000, GUID_BUNDLE) "\n  - {fileID: 0}\n", "");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(reads(&s, UNITY_DATA_PATH,
        "// The project's ScriptableObject assets, as Purr's package for Unity bakes them: each a row of its class's data "
        "type,\n// in the order of their files' GUIDs and their IDs in the file\n"
        "\n// Assets/Data/Missile.asset\n"
        "data TurretBlueprint Missile { name = \"Missile\", cost = 150, prefab = UnityEngine.Prefabs.Enemies.Wolf, "
        "tier = Tier.High, coverage = Coverage { range = 8.5, targets = 2 }, costs = [60], "
        "stages = [Stage { shots = 1 }, Stage { shots = 3 }], tags = [\"air\", \"splash\"], upgrade = default, "
        "label = \"Fires: twice\" }\n"
        "\n// Assets/Data/Basic.asset\n"
        "data TurretBlueprint Basic { name = \"Basic\", cost = 100, prefab = default, tier = Tier.Low, "
        "coverage = Coverage { range = 3, targets = 1 }, costs = [], stages = [], tags = [], "
        "upgrade = TurretBlueprint.Missile, label = \"\" }\n"
        "\n// Assets/Data/Pack.asset\n"
        "data TurretBlueprint Basic_2 { name = \"Basic\", cost = 6 }\n"
        "\n// Assets/Data/Pack.asset\n"
        "data TurretBlueprint with_ { name = \"with\", cost = 7 }\n"
        "\n// Assets/Data/Pack.asset\n"
        "data TurretBlueprint Pack { name = \"Pack\", cost = 5, upgrade = TurretBlueprint.Basic_2 }\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Shop.prefab"),
        "    Builder { pick = TurretBlueprint.Missile, shop = [TurretBlueprint.Basic, TurretBlueprint.Basic_2, default] };\n"));
    PURR_CHECK(has(s.map, ", \"data\": [\n    {\"type\": \"TurretBlueprint\", \"class\": \"TurretBlueprint\", \"rows\": ["
        "{\"guid\": \"" GUID_MISSILE "\", \"file\": 11400000, \"name\": \"Missile\"}, "
        "{\"guid\": \"" GUID_BASIC "\", \"file\": 11400000, \"name\": \"Basic\"}, "
        "{\"guid\": \"" GUID_BUNDLE "\", \"file\": -4300000000000000000, \"name\": \"Basic_2\"}, "
        "{\"guid\": \"" GUID_BUNDLE "\", \"file\": 5, \"name\": \"with_\"}, "
        "{\"guid\": \"" GUID_BUNDLE "\", \"file\": 11400000, \"name\": \"Pack\"}]}\n]}\n"));
    unity_sources_free(&s);

    // Where a prefab has the data type's name, an asset's text writes the type by PurrGame's, and the rows' own text as it is
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/TurretBlueprint.prefab", YAML_HEAD PREFAB_OBJECT(1, "TurretBlueprint", " []", "0", ""));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/TurretBlueprint.prefab.meta", META("7e5700000000000000000000000000ba"));
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Shop.prefab"), "    Builder { pick = PurrGame.TurretBlueprint.Type.Missile, shop = ["));
    PURR_CHECK(has(text_of(&s, UNITY_DATA_PATH), "upgrade = TurretBlueprint.Missile"));
    unity_sources_free(&s);

    // A project with no data type has no rows' source, and its map no "data"
    spawner_project("  enemyPrefab: {fileID: 0}\n", NULL);
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(text_of(&s, UNITY_DATA_PATH) == NULL);
    PURR_CHECK(s.map && !strstr(s.map, "\"data\"") && strcmp(s.map + strlen(s.map) - 4, "\n]}\n") == 0);
    unity_sources_free(&s);

    // A data type with no assets has a source with no rows; a change to an asset changes the assets' stamp
    data_project("", "");
    const char *assets = PURR_UNITY_SCRATCH "/Assets";
    const unsigned long long before = unity_assets_stamp(assets);
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Basic.asset", YAML_HEAD BLUEPRINT(11400000, "Basic",
        "  cost: 101\n")));
    PURR_CHECK(unity_assets_stamp(assets) != before);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// ScriptableObject classes that extend one another are one data type, the root's (the facts' `row`): each asset's row says by
// its class's `number` which it is of, and names a field that another class than the root declares as the facts do (`said`).
// The map has all of them under the root's class, by which Unity's side finds a derived class's too. A name is one asset's of
// the whole family. A class with no file of its own is one no asset is of, which stops no
// build; and a field of a derived class's type (`cs`) takes no asset of the root's.
PURR_TEST(unity_data_classes_that_extend_one_another)
{
    static const char kinds[] =
        ", {\"name\": \"Gear\", \"class\": \"Gear\", \"file\": \"Assets/Scripts/Parts.cs\", \"line\": 3, \"row\": \"Gear\", \"number\": 1, "
        "\"last\": 4, \"abstract\": true, \"fields\": [" DATA_FIELD("cost", 0) "]}"
        ", {\"name\": \"Blade\", \"class\": \"Blade\", \"file\": \"Assets/Scripts/Blade.cs\", \"line\": 3, \"row\": \"Gear\", \"number\": 2, "
        "\"last\": 3, \"fields\": [" DATA_FIELD("cost", 0) ", {\"name\": \"edge\", \"key\": \"edge\", \"said\": \"Blade_edge\", \"shape\": 0}, "
        "{\"name\": \"spare\", \"key\": \"spare\", \"said\": \"Blade_spare\", \"shape\": 12}]}"
        ", {\"name\": \"Unfiled\", \"class\": \"Unfiled\", \"file\": \"Assets/Scripts/Parts.cs\", \"line\": 9, \"row\": \"Gear\", \"number\": 3, "
        "\"last\": 3, \"fields\": [" DATA_FIELD("cost", 0) "]}"
        ", {\"name\": \"Shield\", \"class\": \"Shield\", \"file\": \"Assets/Scripts/Shield.cs\", \"line\": 3, \"row\": \"Gear\", \"number\": 4, "
        "\"last\": 4, \"fields\": [" DATA_FIELD("cost", 0) ", {\"name\": \"name\", \"key\": \"name\", \"said\": \"Shield_name\", \"shape\": 10}]}";
#define GEAR(script, name, fields) YAML_HEAD "--- !u!114 &11400000\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " script \
    ", type: 3}\n  m_Name: " name "\n" fields
#define GUID_BLADE "7e5700000000000000000000000000d1"
#define GUID_SHIELD "7e5700000000000000000000000000d2"
#define GUID_KNIFE "7e5700000000000000000000000000d3"
#define GUID_ROUND "7e5700000000000000000000000000d4"
    data_shapes = ", {\"form\": \"data\", \"type\": \"Gear\", \"cs\": \"Blade\"}";
    data_project("  pick: {fileID: 0}\n", kinds);
    data_shapes = "";
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Blade.cs.meta", META(GUID_BLADE));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Shield.cs.meta", META(GUID_SHIELD));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Knife.asset", GEAR(GUID_BLADE, "Basic",
        "  cost: 4\n  edge: 9\n  spare: " ASSET_TO(11400000, GUID_KNIFE) "\n"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Knife.asset.meta", META(GUID_KNIFE));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Round.asset", GEAR(GUID_SHIELD, "Basic", "  cost: 7\n  name: Round\n"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Round.asset.meta", META(GUID_ROUND));
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, UNITY_DATA_PATH),
        "data Gear Basic { name = \"Basic\", purrClass = 2, cost = 4, Blade_edge = 9, Blade_spare = Gear.Basic }\n"));
    PURR_CHECK(has(text_of(&s, UNITY_DATA_PATH),
        "data Gear Basic_2 { name = \"Basic\", purrClass = 4, cost = 7, Shield_name = \"Round\" }\n"));
    PURR_CHECK(has(s.map, "{\"type\": \"Gear\", \"class\": \"Gear\", \"rows\": [{\"guid\": \"" GUID_KNIFE "\", \"file\": 11400000, "
        "\"name\": \"Basic\"}, {\"guid\": \"" GUID_ROUND "\", \"file\": 11400000, \"name\": \"Basic_2\"}]}\n]}\n"));
    PURR_CHECK(!strstr(s.map, "\"class\": \"Blade\""));
    unity_sources_free(&s);

    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Knife.asset", GEAR(GUID_BLADE, "Knife", "  spare: " ASSET_TO(11400000, GUID_ROUND) "\n"));
    char said[2048];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said, "Assets/Data/Knife.asset: error: Knife's Blade.spare is set to Assets/Data/Round.asset, which is a Shield. "
        "Set it to a Blade asset\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef GEAR
#undef GUID_BLADE
#undef GUID_SHIELD
#undef GUID_KNIFE
#undef GUID_ROUND
}

// A Prefab Variant's own values for the fields that name rows, alone and in a list, go over its prefab's, which has
// neither; and a scene's instance of the variant has its own again: another asset in one, none in the other.
PURR_TEST(unity_data_assets_set_by_a_variant)
{
    data_project("  pick: {fileID: 0}\n  shop:\n  - " ASSET_TO(11400000, GUID_BASIC) "\n", "");
#define SHOP_INSTANCE(id, changes, prefab) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n" \
    changes "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " prefab ", type: 3}\n"
#define SHOP_CHANGE(id, prefab, path, value, object) \
    "    - target: " TO(id, prefab) "\n      propertyPath: " path "\n      value: " value "\n      objectReference: " object "\n"
#define GUID_VARIANT "7e5700000000000000000000000000bb"
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Variant.prefab", YAML_HEAD SHOP_INSTANCE(500,
        SHOP_CHANGE(100, GUID_NEST, "m_Name", "Variant", "{fileID: 0}")
        SHOP_CHANGE(102, GUID_NEST, "pick", "", ASSET_TO(11400000, GUID_MISSILE))
        SHOP_CHANGE(102, GUID_NEST, "shop.Array.size", "2", "{fileID: 0}")
        SHOP_CHANGE(102, GUID_NEST, "shop.Array.data[1]", "", ASSET_TO(-4300000000000000000, GUID_BUNDLE)), GUID_NEST));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Variant.prefab.meta", META(GUID_VARIANT));
    // The variant's Builder is 500 ^ 102 in its file
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Street.unity", YAML_HEAD
        SHOP_INSTANCE(600, SHOP_CHANGE(402, GUID_VARIANT, "pick", "", ASSET_TO(11400000, GUID_BASIC)), GUID_VARIANT)
        SHOP_INSTANCE(700, SHOP_CHANGE(402, GUID_VARIANT, "pick", "", "{fileID: 0}"), GUID_VARIANT)
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_ObjectHideFlags: 0\n  m_Roots:\n  - {fileID: 600}\n  - {fileID: 700}\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Street.unity.meta", META("7e5700000000000000000000000000bc"));
#undef SHOP_CHANGE
#undef SHOP_INSTANCE
#undef GUID_VARIANT
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Shop.prefab"), "Builder { pick = default, shop = [TurretBlueprint.Basic] };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Variant.prefab"),
        "Builder { pick = TurretBlueprint.Missile, shop = [TurretBlueprint.Basic, TurretBlueprint.Basic_2] };\n"));
    const char *street = text_of(&s, "Assets/Street.unity");
    PURR_CHECK(has(street, "Builder { pick = TurretBlueprint.Basic, shop = [TurretBlueprint.Basic, TurretBlueprint.Basic_2] };\n"));
    PURR_CHECK(has(street, "Builder { pick = default, shop = [TurretBlueprint.Basic, TurretBlueprint.Basic_2] };\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// What's wrong with the data, each said once where it is, with what to do: a ScriptableObject class in a file that
// isn't named after it, one declared inside another class, and one whose script has no .meta (Unity makes no asset of
// the first two, and no asset could name the third's script); a field that names an object of the prefab itself, an
// asset that is no row (a prefab), and one of another data type; and a row's prefab that has no simulated class (an
// effect), said at the row, with the line of the code that makes entities from it.
PURR_TEST(unity_data_faults_name_the_asset)
{
    data_project("  pick: {fileID: 102}\n  shop:\n  - " ASSET_TO(100100000, GUID_WOLF) "\n  - "
                 ASSET_TO(11400000, "7e5700000000000000000000000000b5") "\n",
                 ", {\"name\": \"Wave\", \"class\": \"Wave\", \"file\": \"Assets/Scripts/Blueprints.cs\", \"line\": 9, \"fields\": []}"
                 ", {\"name\": \"Deep\", \"class\": \"Outer+Deep\", \"file\": \"Assets/Scripts/Deep.cs\", \"line\": 3, \"fields\": []}"
                 ", {\"name\": \"Recipe\", \"class\": \"Recipe\", \"file\": \"Assets/Scripts/Recipe.cs\", \"line\": 2, \"fields\": []}"
                 ", {\"name\": \"Soup\", \"class\": \"Soup\", \"file\": \"Assets/Scripts/Soup.cs\", \"line\": 2, \"fields\": []}");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Soup.cs.meta", META("7e5700000000000000000000000000c3"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Stew.asset", YAML_HEAD
        "--- !u!114 &11400000\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: 7e5700000000000000000000000000c3, type: 3}\n"
        "  m_Name: Stew\n");
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Stew.asset.meta", META("7e5700000000000000000000000000b5"));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Basic.asset", YAML_HEAD BLUEPRINT(11400000, "Basic",
        "  cost: 100\n  prefab: " TO(100, GUID_SPARK) "\n"));
    char said[8192];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Scripts/Blueprints.cs:9: error: the ScriptableObject Wave is in a file that isn't named after it, so "
        "Unity can't make assets of it. Move Wave to its own file, named after it\n"
        "Assets/Scripts/Deep.cs:3: error: the ScriptableObject Deep is inside another class, Outer, so Unity can't "
        "make assets of it. Move Deep to its own file, named after it\n"
        "Assets/Scripts/Recipe.cs:2: error: Recipe's file has no .meta with a GUID. Open the project in Unity to "
        "create it, then build again\nAssets/Shop.prefab: error: Shop (\"\")'s Builder.pick is set to Shop in this "
        "prefab, but it needs an asset. Set it to a TurretBlueprint from the Project window\n"
        "Assets/Shop.prefab: error: Shop (\"\")'s Builder.shop is set to Assets/Enemies/Wolf.prefab, which isn't a "
        "TurretBlueprint asset saved as text in a .asset file. Set it to a TurretBlueprint asset\n"
        "Assets/Shop.prefab: error: Shop (\"\")'s Builder.shop is set to Assets/Data/Stew.asset, which is a Soup. Set "
        "it to a TurretBlueprint asset\n"
        "Assets/Data/Basic.asset: error: Basic's TurretBlueprint.prefab is set to the prefab Assets/Spark.prefab, "
        "which has no simulated class, but the code instantiates that field (Assets/Scripts/Builder.cs:20). Add one "
        "to the prefab's root. For a visual effect, use a GameObject field in a `partial` class and don't keep the "
        "result: `Instantiate(hitEffect, transform.position, Quaternion.identity);`\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// Unity's AnimationCurve and Gradient: a project whose data type, WaveSettings,
// has a curve and a gradient, and whose simulated class Car has a curve, each with the shapes the lowering gives them
// (compiler/csharp/Lowering/Lowerer.Unity.Curves.cs): a struct whose fields name the keys Unity saves it under. The
// asset and the prefab are written by hand as Unity 6000.0 writes them: a curve's keys with their tangents (Infinity
// on a stepped side), weights and modes, and its ends; a gradient's eight colors, its keys' times in 65535ths, its
// mode and how many keys of each kind it has. `mode` is the Waves gradient's m_Mode.
#define GUID_WAVES_SCRIPT "7e5700000000000000000000000000c4"
#define GUID_CAR "7e5700000000000000000000000000c5"
#define CURVE_FIELD(name, shape) DATA_FIELD(name, shape)
#define KEY_SHAPE(name, key, shape) "{\"name\": \"" name "\", \"key\": \"" key "\", \"shape\": " #shape "}"
#define UNITY_KEY(time, value, in, out, mode, inWeight, outWeight) \
    "    - serializedVersion: 3\n      time: " time "\n      value: " value "\n      inSlope: " in "\n      outSlope: " out "\n" \
    "      tangentMode: 0\n      weightedMode: " mode "\n      inWeight: " inWeight "\n      outWeight: " outWeight "\n"
#define UNITY_GRADIENT_UP_TO_MODE \
    "    serializedVersion: 2\n    key0: {r: 1, g: 0, b: 0, a: 1}\n    key1: {r: 0, g: 0, b: 1, a: 0}\n" \
    "    key2: {r: 0, g: 0, b: 0, a: 0}\n    key3: {r: 0, g: 0, b: 0, a: 0}\n    key4: {r: 0, g: 0, b: 0, a: 0}\n" \
    "    key5: {r: 0, g: 0, b: 0, a: 0}\n    key6: {r: 0, g: 0, b: 0, a: 0}\n    key7: {r: 0, g: 0, b: 0, a: 0}\n" \
    "    ctime0: 0\n    ctime1: 65535\n    ctime2: 0\n    ctime3: 0\n    ctime4: 0\n    ctime5: 0\n    ctime6: 0\n    ctime7: 0\n" \
    "    atime0: 0\n    atime1: 65535\n    atime2: 0\n    atime3: 0\n    atime4: 0\n    atime5: 0\n    atime6: 0\n    atime7: 0\n" \
    "    m_Mode: "
#define UNITY_GRADIENT_AFTER_MODE "\n    m_ColorSpace: -1\n    m_NumColorKeys: 2\n    m_NumAlphaKeys: 2\n"

static void curve_project(const char *mode)
{
    static const char facts[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
        "{\"name\": \"Car\", \"class\": \"Car\", \"file\": \"Assets/Scripts/Car.cs\", \"line\": 4, \"fields\": ["
        "{\"name\": \"steer\", \"key\": \"steer\", \"formerly\": [], \"kind\": \"state\", \"serialized\": true, "
        "\"lowered\": true, \"shape\": 4, \"default\": \"UnityAnimationCurve { }\"}], \"requires\": [], \"methods\": [], "
        "\"commands\": []}], "
        "\"shapes\": [{\"form\": \"number\", \"type\": \"float\"}, {\"form\": \"number\", \"type\": \"int\"}, "
        "{\"form\": \"struct\", \"type\": \"UnityKeyframe\", \"fields\": [" KEY_SHAPE("time", "time", 0) ", "
        KEY_SHAPE("value", "value", 0) ", " KEY_SHAPE("inSlope", "inSlope", 0) ", " KEY_SHAPE("outSlope", "outSlope", 0) ", "
        KEY_SHAPE("weightedMode", "weightedMode", 1) ", " KEY_SHAPE("inWeight", "inWeight", 0) ", "
        KEY_SHAPE("outWeight", "outWeight", 0) "]}, "
        "{\"form\": \"list\", \"type\": \"List<UnityKeyframe>\", \"element\": 2}, "
        "{\"form\": \"struct\", \"type\": \"UnityAnimationCurve\", \"fields\": [" KEY_SHAPE("keys", "m_Curve", 3) ", "
        KEY_SHAPE("before", "m_PreInfinity", 1) ", " KEY_SHAPE("after", "m_PostInfinity", 1) "]}, "
        "{\"form\": \"color\", \"type\": \"Color\", \"cs\": \"UnityEngine.Color\"}, "
        "{\"form\": \"struct\", \"type\": \"UnityGradient\", \"fields\": [" KEY_SHAPE("key0", "key0", 5) ", "
        KEY_SHAPE("key1", "key1", 5) ", " KEY_SHAPE("key7", "key7", 5) ", " KEY_SHAPE("ctime0", "ctime0", 1) ", "
        KEY_SHAPE("ctime1", "ctime1", 1) ", " KEY_SHAPE("atime1", "atime1", 1) ", " KEY_SHAPE("mode", "m_Mode", 1) ", "
        KEY_SHAPE("colors", "m_NumColorKeys", 1) ", " KEY_SHAPE("alphas", "m_NumAlphaKeys", 1) "]}], "
        "\"enums\": [], "
        "\"data\": [{\"name\": \"WaveSettings\", \"class\": \"WaveSettings\", \"file\": \"Assets/Scripts/WaveSettings.cs\", "
        "\"line\": 5, \"fields\": [" CURVE_FIELD("spawns", 4) ", " CURVE_FIELD("tint", 6) "]}]}\n";
    sys_remove_tree(PURR_UNITY_SCRATCH);
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts");
    sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Data");
    sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/WaveSettings.cs.meta", META(GUID_WAVES_SCRIPT));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Car.cs.meta", META(GUID_CAR));
    char asset[8192];
    snprintf(asset, sizeof asset, "%s%s%s", YAML_HEAD "--- !u!114 &11400000\nMonoBehaviour:\n  m_ObjectHideFlags: 0\n"
        "  m_Script: {fileID: 11500000, guid: " GUID_WAVES_SCRIPT ", type: 3}\n  m_Name: Waves\n"
        "  spawns:\n    serializedVersion: 2\n    m_Curve:\n"
        UNITY_KEY("0", "1", "0", "Infinity", "0", "0", "0.33333334")
        UNITY_KEY("0.5", "3", "-Infinity", "2", "2", "0.33333334", "0.75")
        UNITY_KEY("1", "2", "0", "0", "1", "0.25", "0")
        "    m_PreInfinity: 2\n    m_PostInfinity: 1\n    m_RotationOrder: 4\n  tint:\n" UNITY_GRADIENT_UP_TO_MODE, mode,
        UNITY_GRADIENT_AFTER_MODE);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Waves.asset", asset);
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Data/Waves.asset.meta", META(GUID_BASIC));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Racer.prefab", YAML_HEAD PREFAB_OBJECT(1, "Racer", " []", "0",
        SCRIPT_OF(1, GUID_CAR, "  steer:\n    serializedVersion: 2\n    m_Curve: []\n    m_PreInfinity: 0\n"
        "    m_PostInfinity: 2\n    m_RotationOrder: 4\n")));
    sys_write_text(PURR_UNITY_SCRATCH "/Assets/Racer.prefab.meta", META(GUID_NEST));
}

// A curve is its keys in their order, each with its tangents as slopes (Infinity the largest float), its weights and
// their mode, and its ends' numbers (0 back and forth, 1 again, 2 the end key's value); a curve with no keys is an
// empty list. A gradient is its colors, its keys' times and its mode and counts, by the fields the shape names.
PURR_TEST(unity_curves_are_their_keys)
{
    curve_project("0");
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, &s));
    PURR_CHECK(has(text_of(&s, UNITY_DATA_PATH),
        "data WaveSettings Waves { name = \"Waves\", spawns = UnityAnimationCurve { keys = ["
        "UnityKeyframe { time = 0, value = 1, inSlope = 0, outSlope = 3.4028235E+38, weightedMode = 0, inWeight = 0, "
        "outWeight = 0.33333334 }, "
        "UnityKeyframe { time = 0.5, value = 3, inSlope = -3.4028235E+38, outSlope = 2, weightedMode = 2, "
        "inWeight = 0.33333334, outWeight = 0.75 }, "
        "UnityKeyframe { time = 1, value = 2, inSlope = 0, outSlope = 0, weightedMode = 1, inWeight = 0.25, outWeight = 0 }"
        "], before = 2, after = 1 }, tint = UnityGradient { key0 = Color(1, 0, 0, 1), key1 = Color(0, 0, 1, 0), "
        "key7 = Color(0, 0, 0, 0), ctime0 = 0, ctime1 = 65535, atime1 = 65535, mode = 0, colors = 2, alphas = 2 } }\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Racer.prefab"),
        "    Car { steer = UnityAnimationCurve { keys = [], before = 0, after = 2 } };\n"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A gradient whose Mode is Perceptual Blend is refused where it is, with what to set instead
PURR_TEST(unity_curves_refuse_a_perceptual_blend)
{
    curve_project("2");
    char said[4096];
    PURR_CHECK(!read_saying(PURR_UNITY_SCRATCH "/Assets", said, sizeof said));
    PURR_CHECK(says(said,
        "Assets/Data/Waves.asset: error: Waves's WaveSettings.tint is a Gradient whose Mode is Perceptual Blend, which "
        "mixes its colors in a space of their own (Oklab) that the simulation's math doesn't carry: it works out Blend and "
        "Fixed. Set the gradient's Mode to Blend in the Inspector, with a key between two whose blend should look even\n"));
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// ---- The Inspector's listeners (unity_listeners.inc) ----
//
// A project made here: Health's `onHit`, a UnityEvent the simulation raises (`"listeners": true`), wired in the
// Inspector of a prefab, Pair (Health on its root, a Manager on its Boss under it), to the Manager's Score with 100,
// its Flag with true, its Score with the event's value, its Restart (a [Command] the facts refuse), an Off call, a
// call with no function, Unity's own SetActive, and a Score whose object is gone. The facts list the pairs the
// lowering compiled: what the file holds less `Score dynamic` until `heard_all`.

#define HEARD_HEALTH "7e57000000000000000000000000a001"
#define HEARD_MANAGER "7e57000000000000000000000000a002"
#define HEARD_PAIR "7e57000000000000000000000000a003"

static void heard_facts(const bool raised, const bool heard_all)
{
    static char facts[4096];
    snprintf(facts, sizeof facts,
         "{\"version\": 1, \"assembly\": \"Game\", \"identities\": ["
         "{\"name\": \"Health\", \"class\": \"Health\", \"file\": \"Assets/Scripts/Health.cs\", \"line\": 5, \"fields\": ["
         "{\"name\": \"ticks\", \"key\": \"ticks\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, "
         "{\"name\": \"onHit\", \"key\": \"onHit\", \"kind\": \"unity\", \"serialized\": true%s}], "
         "\"requires\": [], \"methods\": [], \"commands\": []}, "
         "{\"name\": \"Manager\", \"class\": \"Manager\", \"file\": \"Assets/Scripts/Manager.cs\", \"line\": 4, \"fields\": ["
         "{\"name\": \"score\", \"key\": \"score\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}], "
         "\"requires\": [], \"methods\": [], \"commands\": []}], "
         "\"shapes\": [{\"form\": \"number\", \"type\": \"int\"}], \"enums\": [], \"listeners\": ["
         "{\"pair\": \"Health.onHit -> Manager.Flag bool\", \"which\": 3, \"struct\": \"PurrHeard_Health_onHit\", \"kept\": \"on3\"}, "
         "{\"pair\": \"Health.onHit -> Manager.Restart void\", \"refused\": \"`Health.onHit`'s listener `Manager.Restart` is a [Command]: take [Command] off `Restart`\"}, "
         "%s"
         "{\"pair\": \"Health.onHit -> Manager.Score int\", \"which\": 6, \"struct\": \"PurrHeard_Health_onHit\", \"kept\": \"points6\"}]}\n",
         raised ? ", \"listeners\": true" : "",
         heard_all ? "{\"pair\": \"Health.onHit -> Manager.Score dynamic\", \"which\": 5, \"struct\": \"PurrHeard_Health_onHit\"}, " : "");
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts));
}

// A persistent call as Unity 6000.0 saves it
#define HEARD_CALL(target, type, method, mode, number, flag, state) \
    "      - m_Target: {fileID: " target "}\n" \
    "        m_TargetAssemblyTypeName: " type "\n" \
    "        m_MethodName: " method "\n" \
    "        m_Mode: " mode "\n" \
    "        m_Arguments:\n" \
    "          m_ObjectArgument: {fileID: 0}\n" \
    "          m_ObjectArgumentAssemblyTypeName: UnityEngine.Object, UnityEngine\n" \
    "          m_IntArgument: " number "\n" \
    "          m_FloatArgument: 0\n" \
    "          m_StringArgument: \n" \
    "          m_BoolArgument: " flag "\n" \
    "        m_CallState: " state "\n"

static void heard_project(const bool raised, const bool heard_all)
{
    sys_remove_tree(PURR_UNITY_SCRATCH);
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/Assets/Scripts"));
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER));
    heard_facts(raised, heard_all);
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Health.cs.meta", "fileFormatVersion: 2\nguid: " HEARD_HEALTH "\n"));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Scripts/Manager.cs.meta", "fileFormatVersion: 2\nguid: " HEARD_MANAGER "\n"));
    // (In parts: a literal is at most 4095 characters)
    static char prefab[8192];
    snprintf(prefab, sizeof prefab, "%s%s%s",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  m_Name: Pair\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 201}\n"
        "  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: " HEARD_HEALTH ", type: 3}\n  ticks: 0\n"
        "  onHit:\n    m_PersistentCalls:\n      m_Calls:\n"
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Score", "3", "100", "0", "2")
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Flag", "6", "0", "1", "1")
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Score", "0", "0", "0", "2")
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Restart", "1", "0", "0", "2"),
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Score", "3", "5", "0", "0")
        HEARD_CALL("0", "", "", "1", "0", "0", "2")
        HEARD_CALL("200", "UnityEngine.GameObject, UnityEngine.CoreModule", "SetActive", "6", "0", "0", "2")
        HEARD_CALL("999", "Manager, Assembly-CSharp", "Score", "3", "9", "0", "2"),
        "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  - component: {fileID: 202}\n"
        "  m_Name: Boss\n  m_IsActive: 1\n"
        "--- !u!4 &201\nTransform:\n  m_GameObject: {fileID: 200}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
        "  m_Father: {fileID: 101}\n"
        "--- !u!114 &202\nMonoBehaviour:\n  m_GameObject: {fileID: 200}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: " HEARD_MANAGER ", type: 3}\n  score: 0\n");
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", prefab));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pair.prefab.meta", "fileFormatVersion: 2\nguid: " HEARD_PAIR "\n"));
}

// What reading the project says, and its sources
static bool heard_read(char *said, const size_t capacity, unity_sources *s)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(PURR_UNITY_SCRATCH "/Assets", NULL, 0, s);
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

// `text` with its one `from` as `to` (malloc'd)
static char *heard_with(const char *text, const char *from, const char *to)
{
    const char *at = text ? strstr(text, from) : NULL;
    if (!at) return NULL;
    const size_t before = (size_t)(at - text), size = strlen(text) - strlen(from) + strlen(to) + 1;
    char *out = malloc(size);
    if (out) snprintf(out, size, "%.*s%s%s", (int)before, text, to, at + strlen(from));
    return out;
}

// What else names an object of the simulation's, which is an entity for that (unity_referenced.inc): the object the
// Inspector hands a listener the simulation calls and keeps (Health's onHit gives the Manager's Take the Prize, empty),
// where one whose facts keep none names nothing; and a value a PurrEntity lists, where a reference no value names, and
// an "@1" inside a text, are none.
PURR_TEST(unity_objects_listeners_and_purr_entities_name_are_entities)
{
#define TAKE_PAIR "{\"pair\": \"Health.onHit -> Manager.Take object UnityEngine.GameObject\", \"which\": 7, \"struct\": \"PurrHeard_Health_onHit\""
#define TAKE_BEFORE "        m_MethodName: Score\n        m_Mode: 3\n        m_Arguments:\n          m_ObjectArgument: {fileID: 0}\n" \
                    "          m_ObjectArgumentAssemblyTypeName: UnityEngine.Object, UnityEngine\n          m_IntArgument: 100\n"
#define TAKE_AFTER "        m_MethodName: Take\n        m_Mode: 2\n        m_Arguments:\n          m_ObjectArgument: {fileID: 300}\n" \
                   "          m_ObjectArgumentAssemblyTypeName: UnityEngine.GameObject, UnityEngine.CoreModule\n          m_IntArgument: 0\n"
    static char said[8192];
    unity_sources s;
    const char *facts_path = PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX;
    for (int kept = 1; kept >= 0; kept--) {
        heard_project(true, true);
        char *facts = sys_read_file(facts_path, NULL), *prefab = sys_read_file(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", NULL);
        char *taking = heard_with(facts, "\"listeners\": [", kept ? "\"listeners\": [" TAKE_PAIR ", \"kept\": \"object7\"}, "
                                                                  : "\"listeners\": [" TAKE_PAIR "}, ");
        char *handing = heard_with(prefab, TAKE_BEFORE, TAKE_AFTER);
        PURR_REQUIRE(taking && handing);
        char *listed = heard_with(handing, "  - {fileID: 201}\n", "  - {fileID: 201}\n  - {fileID: 301}\n");
        char *whole = heard_with(listed, "--- !u!1 &200\n",
            A_PLAIN(3, "Prize", "", " []", "101") "--- !u!1 &200\n");
        PURR_REQUIRE(whole != NULL);
        PURR_REQUIRE(sys_write_text(facts_path, taking) && sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", whole));
        PURR_REQUIRE(heard_read(said, sizeof said, &s));
        const char *pair = text_of(&s, "Assets/Pair.prefab");
        PURR_CHECK(has(pair, kept ? "{ who = Boss, which = 7, object7 = Prize }" : "{ who = Boss, which = 7 }"));
        PURR_CHECK(pair && (strstr(pair, "    entity Prize // Prize\n") != NULL) == (kept == 1));
        unity_sources_free(&s);
        // The listener's own object saved off: in the match, off, and called all the same, as Unity calls it
        char *boss = strstr(whole, "  m_Name: Boss\n"), *flag = boss ? strstr(boss, "m_IsActive: 1") : NULL;
        PURR_REQUIRE(flag != NULL);
        flag[strlen("m_IsActive: ")] = '0';
        PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", whole));
        PURR_REQUIRE(heard_read(said, sizeof said, &s));
        pair = text_of(&s, "Assets/Pair.prefab");
        PURR_CHECK(has(pair, "{ who = Boss, which = 7") && !strstr(said, "prefab instance"));
        PURR_CHECK(has(pair ? strstr(pair, "    entity Boss // Boss\n") : NULL, "        UnityEngine.InactiveSelf;\n        UnityEngine.Inactive;\n"));
        unity_sources_free(&s);
        free(facts);
        free(prefab);
        free(taking);
        free(handing);
        free(listed);
        free(whole);
    }
    sys_remove_tree(PURR_UNITY_SCRATCH);
    PURR_REQUIRE(sys_mkdirs(PURR_UNITY_SCRATCH "/Assets"));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        A_PLAIN(1, "Gate", "", "\n  - {fileID: 201}\n  - {fileID: 301}", "0")
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n"
        "  components:\n  - type: Link\n    values: target = @0, note = \"@1\"\n  references:\n  - {fileID: 200}\n  - {fileID: 300}\n"
        A_PLAIN(2, "Bolt", "", " []", "101")
        A_PLAIN(3, "Spare", "", " []", "101")));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Gate.prefab.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000beef\n"));
    PURR_REQUIRE(heard_read(said, sizeof said, &s));
    const char *gate = text_of(&s, "Assets/Gate.prefab");
    PURR_CHECK(has(gate, "    Link { target = Bolt, note = \"@1\" };\n") && has(gate, "    entity Bolt // Bolt\n"));
    PURR_CHECK(gate && !strstr(gate, "Spare"));
    unity_sources_free(&s);
    sys_remove_tree(PURR_UNITY_SCRATCH);
#undef TAKE_PAIR
#undef TAKE_BEFORE
#undef TAKE_AFTER
#undef A_PLAIN
#undef AN_OBJECT
}

#define HEARD_FILE PURR_UNITY_SCRATCH "/Assets/Scripts/PurrListeners.g.cs"
#define HEARD_TEXT \
    "// The listeners the Inspector wires to the UnityEvents of this folder's simulated scripts, which the simulation calls\n" \
    "// in the match. Purr's package for Unity writes this file from the scenes and the prefabs, and the build checks it\n" \
    "// against them: commit it with them, and don't edit it.\n" \
    "//\n" \
    "// Health.onHit -> Manager.Flag bool\n" \
    "// Health.onHit -> Manager.Restart void\n" \
    "// Health.onHit -> Manager.Score dynamic\n" \
    "// Health.onHit -> Manager.Score int\n"

// The editor's build: each object's calls the facts number, in the Inspector's order, with their arguments; the file
// of the folder's pairs written, each new one said; what isn't compiled said at the object
PURR_TEST(unity_listeners_the_editors_build_writes_the_calls_and_the_file)
{
    heard_project(true, false);
    unity_assets_set_listeners(true, false, false);
    static char said[16384];
    unity_sources s;
    PURR_CHECK(heard_read(said, sizeof said, &s));
    // Score(100) and Flag(true) are compiled; Score with the event's value isn't yet (the facts don't have it), the
    // [Command] is refused, and the rest are Unity's or call nothing
    PURR_CHECK(has(text_of(&s, "Assets/Pair.prefab"),
        "    Health { ticks = 0, onHit = [PurrHeard_Health_onHit { who = Boss, which = 6, points6 = 100 }, "
        "PurrHeard_Health_onHit { who = Boss, which = 3, on3 = true }] };\n"));
    char *file = sys_read_file(HEARD_FILE, NULL);
    PURR_CHECK(file && strcmp(file, HEARD_TEXT) == 0);
    free(file);
    char *written = sys_read_file(PURR_UNITY_SCRATCH "/Library/Purr/listeners.txt", NULL);
    PURR_CHECK(written && strcmp(written, "Assets/Scripts/PurrListeners.g.cs\n") == 0);
    free(written);
    PURR_CHECK(has(said, "Assets/Scripts/PurrListeners.g.cs: info: `Health.onHit` is now wired to `Manager.Score` in "
                         "the Inspector. Recompiling the simulation with it\n"));
    PURR_CHECK(has(said, "Assets/Pair.prefab: warning: Pair (\"\"): `Health.onHit`'s listener `Manager.Restart` is a [Command]: "
                         "take [Command] off `Restart`\n"));
    PURR_CHECK(has(said, "Assets/Pair.prefab: warning: Pair (\"\")'s Health.onHit calls `Manager.Score` in the "
                         "Inspector on a missing object, so nothing is called. Pick the object again, or remove the "
                         "listener"));
    PURR_CHECK(has(said, "Assets/Pair.prefab: warning: Pair (\"\")'s `Health.onHit` listener `Manager.Score` isn't in "
                         "the simulation yet. Until Unity compiles Assets/Scripts/PurrListeners.g.cs, it runs on each "
                         "machine outside the simulation\n"));
    PURR_CHECK(!strstr(said, "SetActive") && !strstr(said, "error"));
    unity_sources_free(&s);
    // Built again with the file as it is, nothing is written or said of it
    PURR_REQUIRE(sys_remove(PURR_UNITY_SCRATCH "/Library/Purr/listeners.txt"));
    PURR_CHECK(heard_read(said, sizeof said, &s));
    PURR_CHECK(!sys_exists(PURR_UNITY_SCRATCH "/Library/Purr/listeners.txt") && !strstr(said, "note:"));
    unity_sources_free(&s);
    unity_assets_set_listeners(false, false, false);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A batch run: the file as the scenes have it and the facts compiled from it build; a file out of date is an error
// and isn't written; a pair the facts don't have is one too
PURR_TEST(unity_listeners_a_batch_run_holds_the_project_to_its_file)
{
    heard_project(true, true);
    PURR_REQUIRE(sys_write_text(HEARD_FILE, HEARD_TEXT));
    unity_assets_set_listeners(false, true, true);
    static char said[16384];
    unity_sources s;
    PURR_CHECK(heard_read(said, sizeof said, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Pair.prefab"),
        "PurrHeard_Health_onHit { who = Boss, which = 3, on3 = true }, PurrHeard_Health_onHit { who = Boss, which = 5 }] };\n"));
    unity_sources_free(&s);
    // The file as it was before the Flag was wired: out of date, said, and left
    static const char older[] =
        "// The listeners...\n//\n// Health.onHit -> Manager.Gone void\n// Health.onHit -> Manager.Restart void\n"
        "// Health.onHit -> Manager.Score dynamic\n// Health.onHit -> Manager.Score int\n";
    PURR_REQUIRE(sys_write_text(HEARD_FILE, older));
    PURR_CHECK(!heard_read(said, sizeof said, &s));
    unity_sources_free(&s);
    PURR_CHECK(has(said, "Assets/Scripts/PurrListeners.g.cs: error: this file doesn't match the UnityEvent listeners "
                         "set in the Inspector (missing: `Health.onHit -> Manager.Flag bool` (wired in "
                         "Assets/Pair.prefab, Pair (\"\")); no longer used: `Health.onHit -> Manager.Gone void`). "
                         "Open the project in the Unity editor to update it, then commit it\n"));
    char *file = sys_read_file(HEARD_FILE, NULL);
    PURR_CHECK(file && strcmp(file, older) == 0);
    free(file);
    // The file as the scenes have it, and facts compiled before `Score dynamic` was: an error in a player's build
    heard_facts(true, false);
    PURR_REQUIRE(sys_write_text(HEARD_FILE, HEARD_TEXT));
    PURR_CHECK(!heard_read(said, sizeof said, &s));
    unity_sources_free(&s);
    PURR_CHECK(has(said, "Assets/Pair.prefab: error: Pair (\"\")'s `Health.onHit` listener `Manager.Score` isn't in "
                         "the simulation yet. Let Unity compile Assets/Scripts/PurrListeners.g.cs, then build again\n"));
    unity_assets_set_listeners(false, false, false);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// ---- What a click calls that changes the match (unity_wired.inc) ----

// Pair with a Button under it, Buy, whose OnClick the Inspector wires to methods the facts list as changing the match
// (`"changes"`): one that may be a [Command] itself, one that the simulation calls and a property's setter, each an error at
// the Button. Said of none: a call that's off, one on no object, a method the facts don't list, Unity's own, and
// Health's onHit, whose listeners the match calls. A scene's instance of Pair that wires another call is said once more
PURR_TEST(unity_wired_a_click_that_changes_the_match_is_an_error)
{
    heard_project(true, true);
    char *facts = sys_read_file(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, NULL);
    char *listed = heard_with(facts, "\"listeners\": [",
        "\"changes\": [{\"class\": \"Manager\", \"method\": \"Refill\", \"file\": \"Assets/Scripts/Manager.cs\", \"line\": 12, \"command\": true}, "
        "{\"class\": \"Manager\", \"method\": \"Score\", \"file\": \"Assets/Scripts/Manager.cs\", \"line\": 15}, "
        "{\"class\": \"Manager\", \"method\": \"set_Ready\", \"file\": \"Assets/Scripts/Manager.cs\", \"line\": 6}], \"listeners\": [");
    PURR_REQUIRE(listed && sys_write_text(PURR_UNITY_SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, listed));
    static char said[16384];
    unity_sources s;
    // Wired to nothing but what the match raises: nothing is wrong
    PURR_CHECK(heard_read(said, sizeof said, &s));
    PURR_CHECK(!strstr(said, "error"));
    unity_sources_free(&s);
    char *prefab = sys_read_file(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", NULL);
    char *under = heard_with(prefab, "  - {fileID: 201}\n", "  - {fileID: 201}\n  - {fileID: 301}\n");
    static char buttons[16384];
    snprintf(buttons, sizeof buttons, "%s%s%s%s", under ? under : "",
        "--- !u!1 &300\nGameObject:\n  m_Component:\n  - component: {fileID: 301}\n  - component: {fileID: 302}\n"
        "  m_Name: Buy\n  m_IsActive: 1\n"
        "--- !u!224 &301\nRectTransform:\n  m_GameObject: {fileID: 300}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
        "  m_Father: {fileID: 101}\n"
        "--- !u!114 &302\nMonoBehaviour:\n  m_GameObject: {fileID: 300}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: 4e29b1a8efbd4b44bb3f3716e73f07ff, type: 3}\n"
        "  m_OnClick:\n    m_PersistentCalls:\n      m_Calls:\n"
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Refill", "1", "0", "0", "2"),
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Score", "3", "5", "0", "1")
        HEARD_CALL("202", "Manager, Assembly-CSharp", "set_Ready", "6", "0", "1", "2")
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Refill", "1", "0", "0", "0")
        HEARD_CALL("0", "Manager, Assembly-CSharp", "Refill", "1", "0", "0", "2"),
        HEARD_CALL("202", "Manager, Assembly-CSharp", "Restart", "1", "0", "0", "2")
        HEARD_CALL("202", "ManagerOther, Assembly-CSharp", "Refill", "1", "0", "0", "2")
        HEARD_CALL("200", "UnityEngine.GameObject, UnityEngine.CoreModule", "SetActive", "6", "0", "0", "2"));
    PURR_REQUIRE(under && sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", buttons));
    PURR_CHECK(!heard_read(said, sizeof said, &s));
    unity_sources_free(&s);
    PURR_CHECK(has(said, "Assets/Pair.prefab: error: Buy (\"Buy\")'s OnClick calls `Manager.Refill` in the Inspector, which changes "
                         "simulation state, and this event runs only on this machine. Make `Refill` a [Command] (Manager.cs line 12)\n"));
    PURR_CHECK(has(said, "Assets/Pair.prefab: error: Buy (\"Buy\")'s OnClick calls `Manager.Score` in the Inspector, which changes "
                         "simulation state, and this event runs only on this machine. Wire a [Command] method that calls `Score` "
                         "instead (Manager.cs line 15)\n"));
    PURR_CHECK(has(said, "Assets/Pair.prefab: error: Buy (\"Buy\")'s OnClick sets `Manager.Ready` in the Inspector"));
    int errors = 0;
    for (const char *at = said; (at = strstr(at, "error:")) != NULL; at++) errors++;
    PURR_CHECK(errors == 3);
    // The prefab's own as it was, and a scene whose instance changes the Button's call
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", prefab));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Shop.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000a0f4\n"));
#define WIRED_CHANGE(path, value) "    - target: {fileID: 302, guid: " HEARD_PAIR ", type: 3}\n      propertyPath: m_OnClick.m_PersistentCalls.m_Calls.Array.data[0]" path "\n      value: " value "\n      objectReference: {fileID: 0}\n"
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Shop.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 100, guid: " HEARD_PAIR ", type: 3}\n      propertyPath: m_Name\n      value: Till\n      objectReference: {fileID: 0}\n"
        WIRED_CHANGE(".m_MethodName", "Refill") WIRED_CHANGE(".m_TargetAssemblyTypeName", "Manager, Assembly-CSharp")
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " HEARD_PAIR ", type: 3}\n"));
#undef WIRED_CHANGE
    PURR_CHECK(!heard_read(said, sizeof said, &s));
    unity_sources_free(&s);
    PURR_CHECK(has(said, "Assets/Shop.unity: error: Till's OnClick calls `Manager.Refill` in the Inspector"));
    free(facts);
    free(listed);
    free(prefab);
    free(under);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A scene with two of the prefab: each one's calls are its own, an instance's change of an argument its own
PURR_TEST(unity_listeners_a_prefabs_listeners_are_each_objects)
{
    heard_project(true, true);
    PURR_REQUIRE(sys_write_text(HEARD_FILE, HEARD_TEXT));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 100, guid: " HEARD_PAIR ", type: 3}\n      propertyPath: m_Name\n      value: First\n"
        "      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " HEARD_PAIR ", type: 3}\n"
        "--- !u!1001 &600\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
        "    - target: {fileID: 100, guid: " HEARD_PAIR ", type: 3}\n      propertyPath: m_Name\n      value: Second\n"
        "      objectReference: {fileID: 0}\n"
        "    - target: {fileID: 102, guid: " HEARD_PAIR ", type: 3}\n"
        "      propertyPath: onHit.m_PersistentCalls.m_Calls.Array.data[0].m_Arguments.m_IntArgument\n      value: 7\n"
        "      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " HEARD_PAIR ", type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n  - {fileID: 600}\n"));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000a004\n"));
    unity_assets_set_listeners(false, true, true);
    static char said[16384];
    unity_sources s;
    PURR_CHECK(heard_read(said, sizeof said, &s));
    const char *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(yard, "Health { ticks = 0, onHit = [PurrHeard_Health_onHit { who = First.Boss, which = 6, points6 = 100 }, "
                         "PurrHeard_Health_onHit { who = First.Boss, which = 3, on3 = true }, "
                         "PurrHeard_Health_onHit { who = First.Boss, which = 5 }] };\n"));
    PURR_CHECK(has(yard, "Health { ticks = 0, onHit = [PurrHeard_Health_onHit { who = Second.Boss, which = 6, points6 = 7 }, "
                         "PurrHeard_Health_onHit { who = Second.Boss, which = 3, on3 = true }, "
                         "PurrHeard_Health_onHit { who = Second.Boss, which = 5 }] };\n"));
    unity_sources_free(&s);
    unity_assets_set_listeners(false, false, false);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A listener on the prefab's own root, as a button's or a hitbox's is on what it's part of: Health on the Boss under it, the
// Manager on the root, which has no name in the prefab's own text and is `this.root` there. Called as any other's, spawned or
// placed in a scene, and by the root's own Health too
PURR_TEST(unity_listeners_on_their_prefabs_root)
{
    heard_project(true, true);
    PURR_REQUIRE(sys_write_text(HEARD_FILE, HEARD_TEXT));
    static char prefab[8192];
    int written = snprintf(prefab, sizeof prefab, "%s",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  - component: {fileID: 103}\n  m_Name: Pair\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n  - {fileID: 201}\n"
        "  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: " HEARD_MANAGER ", type: 3}\n  score: 0\n"
        "--- !u!1 &200\nGameObject:\n  m_Component:\n  - component: {fileID: 201}\n  - component: {fileID: 202}\n"
        "  m_Name: Boss\n  m_IsActive: 1\n"
        "--- !u!4 &201\nTransform:\n  m_GameObject: {fileID: 200}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
        "  m_Father: {fileID: 101}\n");
    for (int i = 0; i < 2; i++) { // The root's own Health, and the Boss's
        written += snprintf(prefab + written, sizeof prefab - (size_t)written,
            "--- !u!114 &%s\nMonoBehaviour:\n  m_GameObject: {fileID: %d00}\n  m_Enabled: 1\n"
            "  m_Script: {fileID: 11500000, guid: " HEARD_HEALTH ", type: 3}\n  ticks: 0\n"
            "  onHit:\n    m_PersistentCalls:\n      m_Calls:\n%s", i ? "202" : "103", i + 1,
            HEARD_CALL("102", "Manager, Assembly-CSharp", "Score", "3", "100", "0", "2")
            HEARD_CALL("102", "Manager, Assembly-CSharp", "Flag", "6", "0", "1", "2"));
    }
    PURR_REQUIRE(written > 0 && (size_t)written < sizeof prefab);
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Pair.prefab", prefab));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity",
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " HEARD_PAIR ", type: 3}\n"
        "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 500}\n"));
    PURR_REQUIRE(sys_write_text(PURR_UNITY_SCRATCH "/Assets/Yard.unity.meta", "fileFormatVersion: 2\nguid: 7e57000000000000000000000000a004\n"));
    unity_assets_set_listeners(true, false, false);
    static char said[16384];
    unity_sources s;
    PURR_CHECK(heard_read(said, sizeof said, &s));
#define HEARD_BY(who) "Health { ticks = 0, onHit = [PurrHeard_Health_onHit { who = " who ", which = 6, points6 = 100 }, " \
                      "PurrHeard_Health_onHit { who = " who ", which = 3, on3 = true }] };\n"
    const char *pair = text_of(&s, "Assets/Pair.prefab"), *yard = text_of(&s, "Assets/Yard.unity");
    PURR_CHECK(has(pair, "    " HEARD_BY("this"))); // (the root's own)
    PURR_CHECK(has(pair, "        " HEARD_BY("this.root")));
    PURR_CHECK(has(yard, HEARD_BY("this")) && has(yard, HEARD_BY("Pair")));
#undef HEARD_BY
    PURR_CHECK(!strstr(said, "isn't called") && !strstr(said, "error"));
    unity_sources_free(&s);
    unity_assets_set_listeners(false, false, false);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

// A project none of whose UnityEvents the simulation raises: nothing of them read, no file written, nothing said
PURR_TEST(unity_listeners_none_raised_writes_nothing)
{
    heard_project(false, false);
    unity_assets_set_listeners(true, false, false);
    static char said[16384];
    unity_sources s;
    PURR_CHECK(heard_read(said, sizeof said, &s));
    PURR_CHECK(has(text_of(&s, "Assets/Pair.prefab"), "    Health { ticks = 0 };\n"));
    PURR_CHECK(!sys_exists(HEARD_FILE) && !sys_exists(PURR_UNITY_SCRATCH "/Library/Purr/listeners.txt"));
    PURR_CHECK(said[0] == '\0' || !strstr(said, "onHit"));
    unity_sources_free(&s);
    unity_assets_set_listeners(false, false, false);
    sys_remove_tree(PURR_UNITY_SCRATCH);
}

PURR_TEST(unity_yaml_mismatched_sequence_closer_makes_progress)
{
    yaml_file f;
    PURR_REQUIRE(yaml_read("%YAML 1.1\n--- !u!114 &1\nThing:\n  values: [1, 2}\n  size: 2\n", &f));
    PURR_REQUIRE(f.count == 1);
    PURR_CHECK(yaml_number(f.documents[0].body, "size", 0) == 2);
    yaml_free(&f);
}

// Deep unrelated prefab chains (> DEPTH_MOST), cyclic unrelated prefabs, and binary assets:
// iterative relevant() terminates without stack overflow or excessive resident memory, ignores
// unrelated binary prefabs, and still reports binary prefabs instanced by a relevant asset.
PURR_TEST(unity_scan_deep_prefab_chain_cycle_and_binary)
{
    const char *root = PURR_UNITY_SCRATCH "_scan_deep";
    char path[1024], body[1024], guid[33], prev[33];
    sys_remove_tree(root);
    snprintf(path, sizeof path, "%s/Assets/Chain", root);
    PURR_REQUIRE(sys_mkdirs(path));
    for (int i = 0; i < 96; i++) {
        snprintf(guid, sizeof guid, "d0000000000040008000%012d", i);
        snprintf(path, sizeof path, "%s/Assets/Chain/Node_%03d.prefab.meta", root, i);
        snprintf(body, sizeof body, "fileFormatVersion: 2\nguid: %s\n", guid);
        write_text(path, body);
        snprintf(path, sizeof path, "%s/Assets/Chain/Node_%03d.prefab", root, i);
        if (i == 0) {
            write_text(path, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                             "--- !u!1 &100\nGameObject:\n  m_Name: Leaf\n  m_Component: []\n");
        } else {
            snprintf(prev, sizeof prev, "d0000000000040008000%012d", i - 1);
            snprintf(body, sizeof body,
                     "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n"
                     "--- !u!1001 &500\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n"
                     "  m_SourcePrefab: {fileID: 100100000, guid: %s, type: 3}\n", prev);
            write_text(path, body);
        }
    }
    // Unrelated cycle A <-> B
    snprintf(path, sizeof path, "%s/Assets/CycleA.prefab.meta", root);
    write_text(path, "fileFormatVersion: 2\nguid: c1c1e000000040008000000000000001\n");
    snprintf(path, sizeof path, "%s/Assets/CycleA.prefab", root);
    write_text(path, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                     "--- !u!1001 &1\nPrefabInstance:\n  m_SourcePrefab: {fileID: 100100000, guid: c1c1e000000040008000000000000002, type: 3}\n");
    snprintf(path, sizeof path, "%s/Assets/CycleB.prefab.meta", root);
    write_text(path, "fileFormatVersion: 2\nguid: c1c1e000000040008000000000000002\n");
    snprintf(path, sizeof path, "%s/Assets/CycleB.prefab", root);
    write_text(path, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                     "--- !u!1001 &1\nPrefabInstance:\n  m_SourcePrefab: {fileID: 100100000, guid: c1c1e000000040008000000000000001, type: 3}\n");
    // Unrelated binary prefab (must be skipped cleanly with no error)
    snprintf(path, sizeof path, "%s/Assets/Binary.prefab.meta", root);
    write_text(path, "fileFormatVersion: 2\nguid: b1a40000000040008000000000000001\n");
    snprintf(path, sizeof path, "%s/Assets/Binary.prefab", root);
    static const char bin_bytes[] = "\x00\x00\x00\x20" "UnityFS\x00" "binary_prefab_payload";
    PURR_REQUIRE(sys_write_file(path, bin_bytes, sizeof bin_bytes - 1));

    snprintf(path, sizeof path, "%s/Assets", root);
    unity_sources s;
    PURR_REQUIRE(unity_assets_read(path, NULL, 0, &s));
    PURR_CHECK(s.count == 0);
    unity_sources_free(&s);

    // A relevant prefab instancing the binary prefab should get serialization advice.
    snprintf(path, sizeof path, "%s/Assets/UsesBinary.prefab.meta", root);
    write_text(path, "fileFormatVersion: 2\nguid: b1a40000000040008000000000000002\n");
    snprintf(path, sizeof path, "%s/Assets/UsesBinary.prefab", root);
    write_text(path,
               "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
               "--- !u!1 &100\nGameObject:\n  m_Name: Root\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
               "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
               "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n"
               "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n  components: []\n  references: []\n"
               "--- !u!1001 &200\nPrefabInstance:\n  m_SourcePrefab: {fileID: 100100000, guid: b1a40000000040008000000000000001, type: 3}\n");
    snprintf(path, sizeof path, "%s/Assets", root);
    char said[4096];
    const int saved_err = test_dup(2);
    char log_path[1024];
    snprintf(log_path, sizeof log_path, "%s/err.txt", root);
    FILE *err_f = fopen(log_path, "wb");
    PURR_REQUIRE(err_f != NULL);
    fflush(stderr);
    test_dup2(test_fileno(err_f), 2);
    const bool ok = unity_assets_read(path, NULL, 0, &s);
    fflush(stderr);
    test_dup2(saved_err, 2);
    test_close(saved_err);
    fclose(err_f);
    char *logged = sys_read_file(log_path, NULL);
    snprintf(said, sizeof said, "%s", logged ? logged : "");
    free(logged);
    PURR_CHECK(!ok);
    PURR_CHECK(strstr(said, "Assets/Binary.prefab: error: this asset appears to be binary") != NULL);
    PURR_CHECK(strstr(said, "Force Text") != NULL);
    unity_sources_free(&s);
    sys_remove_tree(root);
}

// A material on one collider must not force an index of all textures, scripts and models.
// Exercise compaction past invalid headers in the parallel path, too.
PURR_TEST(unity_material_indexes_only_its_group)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    const char *root = PURR_UNITY_SCRATCH "_material";
    sys_remove_tree(root);
    char path[1024], meta[128];
    snprintf(path, sizeof path, "%s/Assets", root);
    PURR_REQUIRE(sys_mkdirs(path));
    for (int i = 0; i < 150; i++) {
        snprintf(path, sizeof path, "%s/Assets/File%d.%s.meta", root, i, i % 2 ? "png" : "FBX");
        snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: %032x\n", i + 1);
        write_text(path, meta);
        snprintf(path, sizeof path, "%s/Assets/Bad%d.prefab.meta", root, i);
        write_text(path, "missing guid\n");
    }
    snprintf(path, sizeof path, "%s/Assets/Floor.prefab", root);
    write_text(path, YAML_HEAD PREFAB_OBJECT(1, "Floor", " []", "0",
        "--- !u!65 &102\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Size: {x: 1, y: 1, z: 1}\n  m_Material: {fileID: 13400000, guid: " GUID_WOLF ", type: 2}\n"));
    snprintf(path, sizeof path, "%s/Assets/Floor.prefab.meta", root);
    write_text(path, META(GUID_NEST));
    const char *exts[] = {"physicMaterial", "PHYSICSMATERIAL", "custom"};
    for (int i = 0; i < 3; i++) {
        char material[1024], header[1024];
        snprintf(material, sizeof material, "%s/Assets/Ice.%s", root, exts[i]);
        snprintf(header, sizeof header, "%s/Assets/Ice.%s.meta", root, exts[i]);
        write_text(material, YAML_HEAD "--- !u!134 &13400000\nPhysicsMaterial:\n  m_Name: Ice\n  m_DynamicFriction: 0.25\n");
        write_text(header, META(GUID_WOLF));
        snprintf(path, sizeof path, "%s/Assets", root);
        unity_sources sources;
        PURR_REQUIRE(unity_assets_read(path, packages, 1, &sources));
        const char *floor = text_of(&sources, "Assets/Floor.prefab");
        PURR_CHECK(has(floor, "friction = 0.25"));
        PURR_CHECK(sources.indexed_metas == (i == 2 ? 302 : 152));
        unity_sources_free(&sources);
        sys_remove(material);
        sys_remove(header);
    }
    sys_remove_tree(root);
}

// Unity 2022 names a Physics Material's values otherwise than Unity 6, which reads both
PURR_TEST(unity_material_of_unity_2022)
{
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    static const char *const saved[] = {
        "PhysicMaterial:\n  m_Name: Ball\n  dynamicFriction: 0.25\n  staticFriction: 0.25\n  bounciness: 0.85\n  frictionCombine: 0\n  bounceCombine: 3\n",
        "PhysicsMaterial:\n  m_Name: Ball\n  m_DynamicFriction: 0.25\n  m_StaticFriction: 0.25\n  m_Bounciness: 0.85\n  m_FrictionCombine: 0\n  m_BounceCombine: 3\n",
    };
    const char *root = PURR_UNITY_SCRATCH "_material_2022";
    sys_remove_tree(root);
    char path[1024], text[1024];
    snprintf(path, sizeof path, "%s/Assets", root);
    PURR_REQUIRE(sys_mkdirs(path));
    snprintf(path, sizeof path, "%s/Assets/Floor.prefab", root);
    write_text(path, YAML_HEAD PREFAB_OBJECT(1, "Floor", " []", "0",
        "--- !u!65 &102\nBoxCollider:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Size: {x: 1, y: 1, z: 1}\n  m_Material: {fileID: 13400000, guid: " GUID_WOLF ", type: 2}\n"));
    snprintf(path, sizeof path, "%s/Assets/Floor.prefab.meta", root);
    write_text(path, META(GUID_NEST));
    snprintf(path, sizeof path, "%s/Assets/Ball.physicMaterial.meta", root);
    write_text(path, META(GUID_WOLF));
    for (size_t i = 0; i < sizeof saved / sizeof saved[0]; i++) {
        snprintf(path, sizeof path, "%s/Assets/Ball.physicMaterial", root);
        snprintf(text, sizeof text, "%s%s", YAML_HEAD "--- !u!134 &13400000\n", saved[i]);
        write_text(path, text);
        snprintf(path, sizeof path, "%s/Assets", root);
        unity_sources sources;
        PURR_REQUIRE(unity_assets_read(path, packages, 1, &sources));
        const char *floor = text_of(&sources, "Assets/Floor.prefab");
        PURR_CHECK(has(floor, "friction = 0.25"));
        PURR_CHECK(has(floor, "bounce = 0.85"));
        unity_sources_free(&sources);
    }
    sys_remove_tree(root);
}

// Deferred non-prefab .meta files load lazily when referenced (preserving exact asset-name diagnostics),
// a .meta whose guid appears after > 512 bytes still resolves via the fallback read, and duplicate
// Purr prefab names in one folder are still caught with the exact diagnostic.
PURR_TEST(unity_scan_deferred_metas_long_meta_and_duplicates)
{
    const char *root = PURR_UNITY_SCRATCH "_scan_meta";
    char path[1024];
    sys_remove_tree(root);
    snprintf(path, sizeof path, "%s/Assets/Props", root);
    PURR_REQUIRE(sys_mkdirs(path));

    // A non-prefab asset (.png) whose .meta is deferred and also has > 600 bytes before guid:
    char big_meta[1024];
    size_t pos = (size_t)snprintf(big_meta, sizeof big_meta, "fileFormatVersion: 2\n");
    while (pos < 600) pos += (size_t)snprintf(big_meta + pos, sizeof big_meta - pos, "# padding comment line for prefix fallback test\n");
    snprintf(big_meta + pos, sizeof big_meta - pos, "guid: 99990000000040008000000000000001\n");
    snprintf(path, sizeof path, "%s/Assets/Props/Tex.png.meta", root);
    write_text(path, big_meta);

    // A PurrEntity referencing that .png asset: triggers lazy deferred-meta load and names Assets/Props/Tex.png
    snprintf(path, sizeof path, "%s/Assets/Props/My Prop.prefab.meta", root);
    write_text(path, "fileFormatVersion: 2\nguid: 99990000000040008000000000000002\n");
    snprintf(path, sizeof path, "%s/Assets/Props/My Prop.prefab", root);
    write_text(path,
               "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
               "--- !u!1 &100\nGameObject:\n  m_Name: Prop\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
               "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
               "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n"
               "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n"
               "  components:\n  - type: Link\n    values: target = @0\n"
               "  references:\n  - {fileID: 2800000, guid: 99990000000040008000000000000001, type: 3}\n");
    // A second prefab in the same folder colliding in Purr name ("My Prop" vs "My_Prop")
    snprintf(path, sizeof path, "%s/Assets/Props/My_Prop.prefab.meta", root);
    write_text(path, "fileFormatVersion: 2\nguid: 99990000000040008000000000000003\n");
    snprintf(path, sizeof path, "%s/Assets/Props/My_Prop.prefab", root);
    write_text(path,
               "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
               "--- !u!1 &100\nGameObject:\n  m_Name: Prop\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
               "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
               "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n"
               "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n  components: []\n  references: []\n");

    snprintf(path, sizeof path, "%s/Assets", root);
    const unsigned long long stamp1 = unity_assets_stamp(path);
    const unsigned long long stamp2 = unity_assets_stamp(path);
    PURR_CHECK(stamp1 == stamp2);

    unity_sources s;
    char log_path[1024];
    snprintf(log_path, sizeof log_path, "%s/err.txt", root);
    const int saved_err = test_dup(2);
    FILE *err_f = fopen(log_path, "wb");
    PURR_REQUIRE(err_f != NULL);
    fflush(stderr);
    test_dup2(test_fileno(err_f), 2);
    const bool ok = unity_assets_read(path, NULL, 0, &s);
    fflush(stderr);
    test_dup2(saved_err, 2);
    test_close(saved_err);
    fclose(err_f);
    char *logged = sys_read_file(log_path, NULL);
    PURR_CHECK(!ok);
    PURR_CHECK(logged && strstr(logged, "Assets/Props/Tex.png") != NULL);
    PURR_CHECK(logged && strstr(logged, "has the same name in Purr, Props.My_Prop") != NULL);
    free(logged);
    unity_sources_free(&s);

    // Modifying a .meta file must change unity_assets_stamp
    snprintf(path, sizeof path, "%s/Assets/Props/My_Prop.prefab.meta", root);
    write_text(path, "fileFormatVersion: 2\nguid: 99990000000040008000000000000003\n# edited\n");
    snprintf(path, sizeof path, "%s/Assets", root);
    PURR_CHECK(unity_assets_stamp(path) != stamp1);
    sys_remove_tree(root);
}

// Single-pass unity_physics_packages detects box3d, box2d, animator, and chunks across prefabs and scenes
// while ignoring unrelated and binary assets.
PURR_TEST(unity_scan_single_pass_packages_discovery)
{
    const char *root = PURR_UNITY_SCRATCH "_scan_pkgs";
    char path[1024];
    sys_remove_tree(root);
    snprintf(path, sizeof path, "%s/Assets/Sub", root);
    PURR_REQUIRE(sys_mkdirs(path));
    snprintf(path, sizeof path, "%s/Assets/Plain.prefab", root);
    write_text(path, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!1 &1\nGameObject:\n  m_Name: Plain\n");
    snprintf(path, sizeof path, "%s/Assets/Bin.prefab", root);
    PURR_REQUIRE(sys_write_file(path, "\x00\x00\x00\x10" "Binary", 10));
    snprintf(path, sizeof path, "%s/Assets", root);
    const char *names[16] = {0};
    PURR_CHECK(unity_physics_packages(path, names) == 0);

    // Split both a header and a GUID across separate streaming reads. Include a line
    // longer than a block and enough files to split the work among several readers.
    for (int i = 0; i < 128; i++) {
        snprintf(path, sizeof path, "%s/Assets/Plain%d.prefab", root, i);
        write_text(path, "%YAML 1.1\n");
    }
    snprintf(path, sizeof path, "%s/Assets/Sub/Edges.prefab", root);
    char *edges = malloc(20000);
    PURR_REQUIRE(edges);
    memset(edges, 'x', 20000);
    memcpy(edges, "%YAML 1.1\n", 10);
    memcpy(edges + 8187, "\nBoxCollider:\r\n", 15);
    strcpy(edges + 16279, "guid: " PURR_ANIMATOR_GUID);
    write_text(path, edges);
    free(edges);
    snprintf(path, sizeof path, "%s/Assets", root);
    PURR_REQUIRE(unity_physics_packages(path, names) == 2);
    PURR_CHECK(strcmp(names[0], "box3d") == 0 && strcmp(names[1], "animator") == 0);

    snprintf(path, sizeof path, "%s/Assets/Sub/Phys.prefab", root);
    write_text(path, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                     "--- !u!65 &1\nBoxCollider:\n  m_Size: {x: 1, y: 1, z: 1}\n"
                     "--- !u!61 &2\nBoxCollider2D:\n  m_Size: {x: 1, y: 1}\n");
    snprintf(path, sizeof path, "%s/Assets/Sub/Anim.unity", root);
    write_text(path, "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
                     "--- !u!114 &3\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " PURR_ANIMATOR_GUID ", type: 3}\n"
                     "--- !u!114 &4\nMonoBehaviour:\n  m_Script: {fileID: 11500000, guid: " PURR_CHUNK_VIEWER_GUID ", type: 3}\n");
    snprintf(path, sizeof path, "%s/Assets", root);
    const int n = unity_physics_packages(path, names);
    PURR_REQUIRE(n == 4);
    PURR_CHECK(strcmp(names[0], "box3d") == 0);
    PURR_CHECK(strcmp(names[1], "box2d") == 0);
    PURR_CHECK(strcmp(names[2], "animator") == 0);
    PURR_CHECK(strcmp(names[3], "chunks") == 0);
    sys_remove_tree(root);
}
