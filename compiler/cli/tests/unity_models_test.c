// A model's instance that was never unpacked (unity_models.inc): an
// instance of a model that adds to it is expanded from the editor's export of the model's objects, as a prefab's, with
// the instance's changes; before the editor exported them it's said once and left out, and in a player's build it's an
// error; an instance that adds nothing of the match's (nothing, or only a script of this machine's) is the model's alone,
// neither exported nor read; and each model added to is listed for the editor.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "purr_test.h"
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

#define SCRATCH PURR_UNITY_SCRATCH "_models"
#define MODEL "b0de0000000000000000000000000001"   // Brawler.fbx
#define PLAIN "b0de0000000000000000000000000002"   // Rock.fbx: instanced, nothing added
#define BRAWLER "b0de0000000000000000000000000003" // Brawler.cs: a simulated class
#define PROP "b0de0000000000000000000000000004"    // Prop.fbx: instanced, a script of this machine's added
#define SPARKLE "b0de0000000000000000000000000005" // Sparkle.cs: a plain MonoBehaviour, no simulated class
#define CRATE "b0de0000000000000000000000000006"   // Crate.fbx: instanced, an object with a BoxCollider added under it
#define CRATE_ROOT_TRANSFORM "-4216859302048453862"
#define ROOT_OBJECT "919132149155446097"            // The model's root GameObject, as Unity's import numbers it
#define ROOT_TRANSFORM "-8679921383154817045"
#define HIPS_OBJECT "1453922683734421289"
#define HIPS_TRANSFORM "5317092410286712375"

// The scene: an instance of Brawler.fbx that adds Brawler to its root and moves it 3 along x, an instance of Rock.fbx
// that adds nothing, and one of Prop.fbx that adds only Sparkle, a script of this machine's
static const char scene[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
    "--- !u!1001 &400\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n"
    "    serializedVersion: 3\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
    "    - target: {fileID: " ROOT_TRANSFORM ", guid: " MODEL ", type: 3}\n      propertyPath: m_LocalPosition.x\n"
    "      value: 3\n      objectReference: {fileID: 0}\n"
    "    - target: {fileID: " ROOT_OBJECT ", guid: " MODEL ", type: 3}\n      propertyPath: m_Name\n"
    "      value: Hero\n      objectReference: {fileID: 0}\n"
    "    m_RemovedComponents: []\n    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
    "    - targetCorrespondingSourceObject: {fileID: " ROOT_OBJECT ", guid: " MODEL ", type: 3}\n"
    "      insertIndex: -1\n      addedObject: {fileID: 502}\n"
    "  m_SourcePrefab: {fileID: 100100000, guid: " MODEL ", type: 3}\n"
    "--- !u!1 &501 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: " ROOT_OBJECT ", guid: " MODEL ", type: 3}\n"
    "  m_PrefabInstance: {fileID: 400}\n  m_PrefabAsset: {fileID: 0}\n"
    "--- !u!114 &502\nMonoBehaviour:\n  m_GameObject: {fileID: 501}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " BRAWLER ", type: 3}\n"
    "--- !u!1001 &600\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n"
    "    serializedVersion: 3\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n"
    "    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents: []\n"
    "  m_SourcePrefab: {fileID: 100100000, guid: " PLAIN ", type: 3}\n"
    "--- !u!1001 &700\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n"
    "    serializedVersion: 3\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n"
    "    m_RemovedGameObjects: []\n    m_AddedGameObjects: []\n    m_AddedComponents:\n"
    "    - targetCorrespondingSourceObject: {fileID: " ROOT_OBJECT ", guid: " PROP ", type: 3}\n"
    "      insertIndex: -1\n      addedObject: {fileID: 702}\n"
    "  m_SourcePrefab: {fileID: 100100000, guid: " PROP ", type: 3}\n"
    "--- !u!1 &701 stripped\nGameObject:\n  m_CorrespondingSourceObject: {fileID: " ROOT_OBJECT ", guid: " PROP ", type: 3}\n"
    "  m_PrefabInstance: {fileID: 700}\n  m_PrefabAsset: {fileID: 0}\n"
    "--- !u!114 &702\nMonoBehaviour:\n  m_GameObject: {fileID: 701}\n  m_Enabled: 1\n"
    "  m_Script: {fileID: 11500000, guid: " SPARKLE ", type: 3}\n"
    "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 400}\n  - {fileID: 600}\n"
    "  - {fileID: 700}\n";

// Another scene: an instance of Crate.fbx that adds an object under its root, Hitbox, with a BoxCollider
static const char yard[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
    "--- !u!1001 &800\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n  m_Modification:\n"
    "    serializedVersion: 3\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n    m_RemovedComponents: []\n"
    "    m_RemovedGameObjects: []\n    m_AddedGameObjects:\n"
    "    - targetCorrespondingSourceObject: {fileID: " CRATE_ROOT_TRANSFORM ", guid: " CRATE ", type: 3}\n"
    "      insertIndex: -1\n      addedObject: {fileID: 802}\n    m_AddedComponents: []\n"
    "  m_SourcePrefab: {fileID: 100100000, guid: " CRATE ", type: 3}\n"
    "--- !u!4 &801 stripped\nTransform:\n  m_CorrespondingSourceObject: {fileID: " CRATE_ROOT_TRANSFORM ", guid: " CRATE
    ", type: 3}\n  m_PrefabInstance: {fileID: 800}\n  m_PrefabAsset: {fileID: 0}\n"
    "--- !u!1 &803\nGameObject:\n  m_Component:\n  - component: {fileID: 802}\n  - component: {fileID: 804}\n"
    "  m_Layer: 0\n  m_Name: Hitbox\n  m_TagString: Untagged\n  m_IsActive: 1\n"
    "--- !u!4 &802\nTransform:\n  m_GameObject: {fileID: 803}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n"
    "  m_Father: {fileID: 801}\n"
    "--- !u!65 &804\nBoxCollider:\n  m_GameObject: {fileID: 803}\n  m_Enabled: 1\n  m_IsTrigger: 0\n"
    "  m_Size: {x: 1, y: 1, z: 1}\n  m_Center: {x: 0, y: 0, z: 0}\n"
    "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 800}\n";

// The model's objects as the editor exports them (PurrModels.cs): Brawler, and Hips under it
static const char exported[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
    "--- !u!1 &" ROOT_OBJECT "\nGameObject:\n  m_Component:\n  - component: {fileID: " ROOT_TRANSFORM "}\n  m_Layer: 0\n"
    "  m_Name: Brawler\n  m_TagString: Untagged\n  m_IsActive: 1\n"
    "--- !u!4 &" ROOT_TRANSFORM "\nTransform:\n  m_GameObject: {fileID: " ROOT_OBJECT "}\n"
    "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n"
    "  m_Children:\n  - {fileID: " HIPS_TRANSFORM "}\n  m_Father: {fileID: 0}\n"
    "--- !u!1 &" HIPS_OBJECT "\nGameObject:\n  m_Component:\n  - component: {fileID: " HIPS_TRANSFORM "}\n  m_Layer: 0\n"
    "  m_Name: Hips\n  m_TagString: Untagged\n  m_IsActive: 1\n"
    "--- !u!4 &" HIPS_TRANSFORM "\nTransform:\n  m_GameObject: {fileID: " HIPS_OBJECT "}\n"
    "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 1, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n"
    "  m_Children: []\n  m_Father: {fileID: " ROOT_TRANSFORM "}\n";

// Crate.fbx's objects as the editor exports them: its root alone
static const char crate_exported[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
    "--- !u!1 &" ROOT_OBJECT "\nGameObject:\n  m_Component:\n  - component: {fileID: " CRATE_ROOT_TRANSFORM "}\n  m_Layer: 0\n"
    "  m_Name: Crate\n  m_TagString: Untagged\n  m_IsActive: 1\n"
    "--- !u!4 &" CRATE_ROOT_TRANSFORM "\nTransform:\n  m_GameObject: {fileID: " ROOT_OBJECT "}\n"
    "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n"
    "  m_Children: []\n  m_Father: {fileID: 0}\n";

#define FACTS \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Brawler\", \"class\": \"Brawler\", " \
    "\"file\": \"Assets/Brawler.cs\", \"line\": 1, \"fields\": [], \"requires\": [], \"methods\": [], \"commands\": []}]}\n"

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

static int times(const char *text, const char *part)
{
    int n = 0;
    for (const char *at = text; at && (at = strstr(at, part)) != NULL; at += strlen(part)) n++;
    return n;
}

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

static void write_asset(const char *name, const char *guid, const char *body)
{
    char path[512], meta[512], text[256];
    snprintf(path, sizeof path, SCRATCH "/Assets/%s", name);
    sys_write_text(path, body);
    snprintf(meta, sizeof meta, "%s.meta", path);
    snprintf(text, sizeof text, "fileFormatVersion: 2\nguid: %s\n", guid);
    sys_write_text(meta, text);
}

static void make_project_with_source(const char *model, const char *body, const bool exported_yet)
{
    sys_remove_tree(SCRATCH);
    sys_mkdirs(SCRATCH "/Assets");
    sys_mkdirs(SCRATCH "/Library/Purr/models");
    sys_mkdirs(SCRATCH "/" UNITY_CSHARP_FOLDER);
    write_asset(model, MODEL, body);
    write_asset("Rock.fbx", PLAIN, "Kaydara FBX Binary  \x00\x1a\x00");
    write_asset("Prop.fbx", PROP, "Kaydara FBX Binary  \x00\x1a\x00");
    write_asset("Crate.fbx", CRATE, "Kaydara FBX Binary  \x00\x1a\x00");
    write_asset("Sparkle.cs", SPARKLE, "public class Sparkle : MonoBehaviour { }\n");
    write_asset("Brawler.cs", BRAWLER, "public class Brawler : SimulatedIdentity { }\n");
    sys_write_text(SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, FACTS);
    write_asset("Arena.unity", "b0de0000000000000000000000000100", scene);
    if (exported_yet) sys_write_text(SCRATCH "/Library/Purr/models/" MODEL ".prefab", exported);
    if (exported_yet) sys_write_text(SCRATCH "/Library/Purr/models/" CRATE ".prefab", crate_exported);
}

static void make_project(const bool exported_yet)
{
    make_project_with_source("Brawler.fbx", "Kaydara FBX Binary  ", exported_yet);
}

static bool bake_saying(unity_sources *s, char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(SCRATCH "/Assets", NULL, 0, s);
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

// Exported: the instance is the model's objects with its changes and what it adds, an entity of the class; the model
// listed for the editor, the one nothing is added to not; nothing said
PURR_TEST(unity_models_an_instance_added_to_is_expanded)
{
    make_project(true);
    unity_sources s;
    static char said[8192];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    const char *text = text_of(&s, "Assets/Arena.unity");
    PURR_CHECK(has(text, "entity Hero // Hero\n"));
    PURR_CHECK(has(text, "Brawler"));
    PURR_CHECK(has(text, "localPosition = float3(3, 0, 0)"));
    PURR_CHECK(lacks(said, "warning") && lacks(said, "error"));
    PURR_CHECK(times(s.meshes, MODEL " 0 model\n") == 1);
    PURR_CHECK(lacks(s.meshes, PLAIN));
    PURR_CHECK(lacks(s.meshes, PROP)); // Prop's Sparkle is this machine's alone
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}

// Not exported yet: said once at the file, left out, listed for the editor; in a player's build an error
PURR_TEST(unity_models_an_instance_not_exported_is_said)
{
    make_project(false);
    unity_sources s;
    static char said[8192];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Arena.unity: warning: this adds objects to the model Assets/Brawler.fbx, which the "
                         "editor hasn't exported yet, so they're left out of this build. The editor will export it "
                         "and rebuild. If you use purr alone, build in the editor first"));
    PURR_CHECK(times(said, "Brawler.fbx") == 1 && lacks(said, "Rock.fbx") && lacks(said, "binary"));
    PURR_CHECK(lacks(said, "Prop.fbx") && lacks(s.meshes, PROP));
    const char *left = text_of(&s, "Assets/Arena.unity"); // No entity: no source of the scene, or one without it
    PURR_CHECK(!left || lacks(left, "entity Hero"));
    PURR_CHECK(times(s.meshes, MODEL " 0 model\n") == 1);
    unity_sources_free(&s);
    unity_assets_set_meshes(true);
    const bool read = bake_saying(&s, said, sizeof said);
    unity_assets_set_meshes(false);
    PURR_CHECK(!read);
    PURR_CHECK(has(said, "Assets/Arena.unity: error: this uses the model Assets/Brawler.fbx, which the editor hasn't "
                         "exported. Build the game in the editor, then build the player again (on a build server, "
                         "first run the editor with -executeMethod PurrNet.Cheetah.Editor.PurrBuild.Batch)"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}

// What an instance adds is read where it holds something of the match's: an object added under the crate's root with a
// BoxCollider is, and the crate is listed for the editor and expanded from its export (its collider then said, as this
// project's build has no physics package); before the export, the crate said. Prop's Sparkle is this machine's alone:
// Prop is never listed, read or said
PURR_TEST(unity_models_only_what_the_match_has_is_read)
{
    make_project(true);
    write_asset("Yard.unity", "b0de0000000000000000000000000101", yard);
    unity_sources s;
    static char said[8192];
    unity_assets_set_meshes(false);
    bake_saying(&s, said, sizeof said);
    PURR_CHECK(times(s.meshes, CRATE " 0 model\n") == 1 && lacks(s.meshes, PROP));
    PURR_CHECK(has(said, "Assets/Yard.unity: error: Hitbox (\"Crate/Hitbox\") has a BoxCollider"));
    PURR_CHECK(lacks(said, "Prop") && lacks(said, "Sparkle"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH "/Library/Purr/models/" CRATE ".prefab");
    bake_saying(&s, said, sizeof said);
    PURR_CHECK(has(said, "Assets/Yard.unity: warning: this adds objects to the model Assets/Crate.fbx, which the "
                         "editor hasn't exported yet, so they're left out of this build. The editor will export it "
                         "and rebuild. If you use purr alone, build in the editor first"));
    PURR_CHECK(times(s.meshes, CRATE " 0 model\n") == 1 && lacks(s.meshes, PROP) && lacks(said, "Prop"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}

// Neither the GLB header nor the glTF JSON is Unity YAML. Both need the editor's hierarchy and file IDs.
PURR_TEST(unity_models_gltf_requests_then_expands_the_editor_export)
{
    static const struct { const char *path, *body; } models[] = {
        {"Character.glb", "glTF\x02"}, {"Character.glTF", "{\"asset\":{\"version\":\"2.0\"}}"}
    };
    unity_assets_set_meshes(false);
    for (size_t i = 0; i < sizeof models / sizeof models[0]; i++) {
        make_project_with_source(models[i].path, models[i].body, false);
        unity_sources s;
        char said[4096];
        PURR_REQUIRE(bake_saying(&s, said, sizeof said));
        PURR_CHECK(has(said, models[i].path) && has(said, "editor hasn't exported yet") && lacks(said, "Force Text"));
        PURR_CHECK(times(s.meshes, MODEL " 0 model\n") == 1);
        unity_sources_free(&s);

        PURR_REQUIRE(sys_write_text(SCRATCH "/Library/Purr/models/" MODEL ".prefab", exported));
        PURR_REQUIRE(bake_saying(&s, said, sizeof said));
        const char *text = text_of(&s, "Assets/Arena.unity");
        PURR_CHECK(has(text, "entity Hero // Hero\n") && has(text, "Brawler"));
        PURR_CHECK(has(text, "localPosition = float3(3, 0, 0)"));
        PURR_CHECK(!said[0]);
        unity_sources_free(&s);
        sys_remove_tree(SCRATCH);
    }
}

PURR_TEST(unity_models_unrecognized_sources_do_not_suggest_force_text)
{
    unity_sources s;
    char said[4096];
    unity_assets_set_meshes(false);
    make_project_with_source("Character.custom", "", false);
    static const char bytes[] = "model\0data";
    PURR_REQUIRE(sys_write_file(SCRATCH "/Assets/Character.custom", bytes, sizeof bytes - 1));
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Character.custom: error:") && has(said, "Prefab > Unpack"));
    PURR_CHECK(lacks(said, "Force Text"));
    unity_sources_free(&s);

    make_project_with_source("Broken.prefab", "not a Unity prefab", false);
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Broken.prefab: error:") && has(said, "Unity YAML"));
    PURR_CHECK(lacks(said, "binary") && lacks(said, "Force Text"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}
