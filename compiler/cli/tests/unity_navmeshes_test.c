// The NavMeshes baked in Unity's editor (unity_navmeshes.inc), for simulated code that asks them: what the bake writes of
// each NavMeshSurface's of a scene, a prefab and a prefab placed in a scene and baked there, and of the one the older
// Navigation window baked for a scene; what it says of each it leaves out and why, and in a player's build; the ones it
// lists for the editor to export; the calls that ask an agent type no NavMesh is for; and none of it where no code asks. And
// the package's PurrNavMeshAgent, which walks them.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fileno, dup, utime's time_t
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sys.h"
#include "purr_test.h"
#include "unity_assets.h"

#ifdef _WIN32
#include <io.h>
#include <sys/utime.h>
#define test_dup _dup
#define test_dup2 _dup2
#define test_fileno _fileno
#define test_close _close
#define test_utime _utime
#define test_utimbuf _utimbuf
#else
#include <unistd.h>
#include <utime.h>
#define test_dup dup
#define test_dup2 dup2
#define test_fileno fileno
#define test_close close
#define test_utime utime
#define test_utimbuf utimbuf
#endif

#define SCRATCH PURR_UNITY_SCRATCH "_navmeshes"
#define EXPORTS SCRATCH "/Library/Purr/meshes/"
// NavMesh assets
#define FLOOR "aaf10000000000000000000000000001"  // Humanoid's
#define LARGE "aaf10000000000000000000000000002"  // Large's
#define OLDER "aaf10000000000000000000000000003"  // The scene's own, baked by the older window
#define ISLE "aaf10000000000000000000000000004"   // The prefab's
#define PLACED "aaf10000000000000000000000000005" // The prefab's where a scene has it, baked there
#define UNSEEN "aaf10000000000000000000000000006" // Not exported
#define BROKEN "aaf10000000000000000000000000007" // Exported as no NavMesh is
#define EMPTY "aaf10000000000000000000000000008"  // Nowhere to walk
#define AGED "aaf10000000000000000000000000009"   // Exported before it was baked again
#define THING "aaf1000000000000000000000000cafe"  // Thing.cs: a simulated class
#define PREFAB "aaf1000000000000000000000000beef" // Island.prefab

#define DATA(guid) "{fileID: 23800000, guid: " guid ", type: 2}"
#define AT(guid) guid "_23800000"
// A GameObject `id` (its documents id00, id01...) at `at`, `active` or not, under `father` (0 for none)
#define NODE(id, name, active, at, father, children) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: " active "\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: " at "\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:" children "\n  m_Father: {fileID: " #father "}\n"
#define ZERO "{x: 0, y: 0, z: 0}"
#define OBJECT(id, name) NODE(id, name, "1", ZERO, 0, " []")
#define SURFACE(id, n, enabled, data) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: " enabled "\n" \
    "  m_Script: {fileID: 11500000, guid: " NAVMESH_SURFACE_GUID ", type: 3}\n  m_AgentTypeID: 0\n  m_NavMeshData: " data "\n"
#define SIMULATED(id, n) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " THING ", type: 3}\n"
// A PurrNavMeshAgent, `fields` being what isn't as it starts
#define AGENT(id, n, enabled, fields) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: " enabled "\n" \
    "  m_Script: {fileID: 11500000, guid: " PURR_NAVMESH_AGENT_GUID ", type: 3}\n" fields
#define BODY(id, n, kinematic) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " PURR_RIGIDBODY_GUID ", type: 3}\n  m_Mass: 1\n  m_IsKinematic: " kinematic "\n"
#define BOX(id, n) "--- !u!65 &" #id "0" #n "\nBoxCollider:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n  m_Size: {x: 1, y: 1, z: 1}\n"
#define WINDOW(data) "--- !u!196 &4\nNavMeshSettings:\n  serializedVersion: 2\n  m_NavMeshData: " data "\n"
#define ISLAND(id, modifications) \
    "--- !u!1001 &" #id "\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:" modifications "\n" \
    "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " PREFAB ", type: 3}\n"

static const char *const level[] = {
    WINDOW(DATA(OLDER)),
    // The ground: a surface for each agent type
    OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)) SURFACE(10, 3, "1", DATA(LARGE)),
    // An entity with a surface of its own, one under it that's off, and one it's under
    NODE(11, "Lift", "1", "{x: 5, y: 0, z: 0}", 0, "\n  - {fileID: 1201}\n  - {fileID: 1301}") SIMULATED(11, 2) SURFACE(11, 3, "1", DATA(FLOOR)),
    NODE(12, "Deck", "1", "{x: 0, y: 2, z: 0}", 1101, " []") SURFACE(12, 2, "1", DATA(LARGE)),
    NODE(13, "Shut", "0", "{x: 0, y: 4, z: 0}", 1101, " []") SURFACE(13, 2, "1", DATA(FLOOR)),
    // The prefab as it is, and baked again where it's placed
    ISLAND(500, " []"),
    ISLAND(501, "\n    - target: {fileID: 103, guid: " PREFAB ", type: 3}\n      propertyPath: m_NavMeshData\n      value:\n"
                "      objectReference: " DATA(PLACED)),
    // Disabled: nothing of it, and nothing said
    OBJECT(14, "Unused") SURFACE(14, 2, "0", DATA(UNSEEN)),
    NULL,
};

static const char *const left_out[] = {
    OBJECT(20, "Unbaked") SURFACE(20, 2, "1", "{fileID: 0}"),
    OBJECT(21, "Unseen") SURFACE(21, 2, "1", DATA(UNSEEN)),
    OBJECT(22, "Broken") SURFACE(22, 2, "1", DATA(BROKEN)),
    OBJECT(23, "Nowhere") SURFACE(23, 2, "1", DATA(EMPTY)),
    OBJECT(24, "Aged") SURFACE(24, 2, "1", DATA(AGED)),
    NULL,
};

static const char island[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(1, "Island", "1", ZERO, 0, " []") SIMULATED(1, 2) SURFACE(1, 3, "1", DATA(ISLE));

static const char settings[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!126 &1\nNavMeshProjectSettings:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n"
    "  areas:\n  - name: Walkable\n    cost: 1\n  - name: Not Walkable\n    cost: 1\n  - name: Jump\n    cost: 2\n  - name: Mud\n    cost: 5\n"
    "  m_LastAgentTypeID: -887442657\n  m_Settings:\n  - serializedVersion: 3\n    agentTypeID: 0\n    agentRadius: 0.5\n    agentClimb: 0.75\n"
    "  - serializedVersion: 3\n    agentTypeID: -1372625422\n    agentRadius: 1.5\n    agentClimb: 1.25\n"
    "  m_SettingNames:\n  - Humanoid\n  - Large\n";

// The game's facts: Thing, and the calls that ask a baked NavMesh
#define FACTS(asks) \
    "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", \"class\": \"Thing\", " \
    "\"file\": \"Assets/Thing.cs\", \"line\": 1, \"fields\": [], \"requires\": [], \"methods\": [], \"commands\": []}], " \
    "\"navigation\": [" asks "]}\n"
#define ASK(said, agent, line) "{\"said\": \"" said "\", \"agent\": " agent ", \"file\": \"Assets/Thing.cs\", \"line\": " line "}"
#define FIND ASK("Navigation.FindPath", "\"\"", "5")

static bool has(const char *text, const char *part)
{
    if (text && strstr(text, part)) return true;
    printf("    no '%s' in:\n%s\n", part, text ? text : "(missing)");
    return false;
}

static bool lacks(const char *text, const char *part)
{
    if (!text || !strstr(text, part)) return true;
    printf("    '%s' in:\n%s\n", part, text);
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
    char path[512], meta[512];
    snprintf(path, sizeof path, SCRATCH "/Assets/%s", name);
    sys_write_text(path, body);
    snprintf(path, sizeof path, SCRATCH "/Assets/%s.meta", name);
    snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: %s\n", guid);
    sys_write_text(path, meta);
}

static void write_scene(const char *const *parts)
{
    static const char head[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    size_t size = sizeof head;
    for (int i = 0; parts[i]; i++) size += strlen(parts[i]);
    char *whole = malloc(size);
    if (!whole) abort();
    strcpy(whole, head);
    for (int i = 0; parts[i]; i++) strcat(whole, parts[i]);
    write_asset("Level.unity", "aaf1000000000000000000000000f001", whole);
    free(whole);
}

// A NavMesh asset, and its export as the editor writes one: a square of `side`, its second triangle mud
static void write_navmesh(const char *name, const char *guid, const char *agent, const char *place, const int side)
{
    char text[1024];
    snprintf(text, sizeof text, "%s.asset", name);
    write_asset(text, guid, "%YAML 1.1\n");
    if (!agent) return;
    char path[512];
    snprintf(path, sizeof path, EXPORTS "%s_23800000.navmesh", guid);
    if (side) {
        snprintf(text, sizeof text, "{ \"purrnavmesh\": 1, \"agentTypeID\": %s, %s,\n\"vertices\": [0,0,0,0,0,%d,%d,0,0,%d,0,%d],\n"
                 "\"indices\": [0,1,2,2,1,3],\n\"areas\": [0,3] }\n", agent, place, side, side, side, side);
    } else {
        snprintf(text, sizeof text, "{ \"purrnavmesh\": 1, \"agentTypeID\": %s, %s,\n\"vertices\": [],\n\"indices\": [],\n\"areas\": [] }\n", agent, place);
    }
    sys_write_text(path, text);
}

#define HERE "\"position\": [0,0,0], \"rotation\": [0,0,0,1]"

static void make_project(const char *const *scene, const char *facts)
{
    sys_remove_tree(SCRATCH);
    sys_mkdirs(SCRATCH "/Assets");
    sys_mkdirs(SCRATCH "/ProjectSettings");
    sys_mkdirs(EXPORTS);
    sys_mkdirs(SCRATCH "/" UNITY_CSHARP_FOLDER);
    sys_write_text(SCRATCH "/ProjectSettings/NavMeshAreas.asset", settings);
    write_navmesh("Floor", FLOOR, "0", HERE, 4);
    write_navmesh("Large", LARGE, "-1372625422", HERE, 6);
    write_navmesh("Older", OLDER, "0", "\"position\": [1,2,3], \"rotation\": [0,0.7071068,0,0.7071068]", 8);
    write_navmesh("Isle", ISLE, "0", "\"position\": [40,0,0], \"rotation\": [0,0,0,1]", 10);
    write_navmesh("Placed", PLACED, "0", "\"position\": [50,0,0], \"rotation\": [0,0,0,1]", 12);
    write_navmesh("Unseen", UNSEEN, NULL, NULL, 0);
    write_navmesh("Broken", BROKEN, "\"none\"", HERE, 2);
    write_navmesh("Empty", EMPTY, "0", HERE, 0);
    write_navmesh("Aged", AGED, "0", HERE, 14);
    // ...the aged one exported an hour before it was baked again
    const int64_t saved = sys_mtime(SCRATCH "/Assets/Aged.asset");
    struct test_utimbuf before = {(time_t)(saved - 3600), (time_t)(saved - 3600)};
    test_utime(EXPORTS AT(AGED) ".navmesh", &before);
    write_asset("Thing.cs", THING, "public class Thing : SimulatedIdentity { }\n");
    write_asset("Island.prefab", PREFAB, island);
    sys_write_text(SCRATCH "/" UNITY_CSHARP_FOLDER "Game" UNITY_IDENTITIES_SUFFIX, facts);
    write_scene(scene);
}

static bool bake_saying(unity_sources *s, char *said, const size_t capacity)
{
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    static const unity_package packages[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    const bool read = unity_assets_read(SCRATCH "/Assets", packages, 1, s);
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

#define BAKED(guid) "Navigation.Surface { baked = Navigation.Baked.N_" AT(guid)

// A scene's surfaces are its own entity's, but for those on or under a simulated object, which are that one's, each where
// it is under it; and the data are declared once each, as the project's settings have their agent type and areas
PURR_TEST(unity_navmeshes_carried)
{
    make_project(level, FACTS(FIND ", " ASK("Navigation.For(\\\"Large\\\").Raycast", "\"Large\"", "6")));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    const char *text = text_of(&s, "Assets/Level.unity");
    // The older window's where it was baked, and the ground's two agent types
    PURR_CHECK(has(text, "    UnityEngine.Source { asset = 1, node = 0 };\n"
                         "    Navigation.Surfaces { all = [" BAKED(OLDER) ", position = float3(1, 2, 3), rotation = quaternion(0, 0.7071068, 0, 0.7071068) }, "
                         BAKED(FLOOR) " }, " BAKED(LARGE) " }] };\n"));
    // The lift's, and what's under it that's on
    PURR_CHECK(has(text, "        Navigation.Surfaces { all = [" BAKED(FLOOR) " }, " BAKED(LARGE) ", position = float3(0, 2, 0) }] };\n"));
    // The prefab's own, and where the scene baked it again, that
    PURR_CHECK(has(text, "        Navigation.Surfaces { all = [" BAKED(ISLE) " }] };\n") && has(text, "        Navigation.Surfaces { all = [" BAKED(PLACED) " }] };\n"));
    PURR_CHECK(times(text, "Navigation.Surfaces {") == 4 && lacks(text, UNSEEN));
    PURR_CHECK(has(text_of(&s, "Assets/Island.prefab"), "    Navigation.Surfaces { all = [" BAKED(ISLE) " }] };\n"));
    const char *rows = text_of(&s, UNITY_NAVMESHES_PATH);
    PURR_CHECK(times(rows, "data Navigation.Baked N_") == 5 && times(rows, "agent = \"Humanoid\", first = true\n") == 4 && times(rows, "agent = \"Large\"\n") == 1);
    PURR_CHECK(has(rows, "data Navigation.Baked N_" AT(FLOOR) "\n{\n    mesh = Navigation.NavMesh { vertices = [float3(0, 0, 0), float3(0, 0, 4), float3(4, 0, 0), "
                         "float3(4, 0, 4)], indices = [0, 1, 2, 2, 1, 3], areas = [0, 3], costs = [1, 1, 2, 5], neighbors = [-1, 1, -1, 0, -1, -1]"));
    // Each the bake met, for the editor to export
    PURR_CHECK(times(s.meshes, " 23800000 navmesh\n") == 5 && has(s.meshes, FLOOR " 23800000 navmesh\n") && lacks(s.meshes, UNSEEN));
    PURR_CHECK(!said[0] || lacks(said, "a"));
    unity_sources_free(&s);
}

// Each left out, or not as it's now, is said with what to do about it; and those not exported are listed
PURR_TEST(unity_navmeshes_left_out)
{
    make_project(left_out, FACTS(FIND));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Unbaked (\"Unbaked\") has a NavMeshSurface that isn't baked, so simulated code finds no path on it. "
                         "Press Bake on it in the editor and save, or disable it\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Unseen (\"Unseen\") has a NavMesh (Assets/Unseen.asset) the editor hasn't exported yet, so it's left out "
                         "of this build. The editor will export it and rebuild. If you use purr alone, build in the editor first\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Broken (\"Broken\") has a NavMesh (Assets/Broken.asset) purr can't read as the editor exported it, so it's "
                         "left out of this build."));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Nowhere (\"Nowhere\") has a NavMesh (Assets/Empty.asset) with nowhere to walk, so simulated code finds no "
                         "path on it. Bake it over ground its agent type fits on, or disable its NavMeshSurface\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Aged (\"Aged\") has a NavMesh (Assets/Aged.asset) that was baked again since the editor exported it, so "
                         "simulated code walks the old one. Build in the editor to update it\n"));
    PURR_CHECK(times(said, "warning") == 5 && lacks(said, "error"));
    PURR_CHECK(has(text_of(&s, "Assets/Level.unity"), "    Navigation.Surfaces { all = [" BAKED(EMPTY) " }, " BAKED(AGED) " }] };\n"));
    PURR_CHECK(has(s.meshes, UNSEEN " 23800000 navmesh\n") && has(s.meshes, BROKEN " 23800000 navmesh\n"));
    unity_sources_free(&s);

    // A player's build has them all, or none is made
    unity_assets_set_meshes(true);
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    unity_assets_set_meshes(false);
    PURR_CHECK(has(said, "Assets/Level.unity: error: Unseen (\"Unseen\") has a NavMesh (Assets/Unseen.asset) the editor hasn't exported. Build the game in the "
                         "editor, then build the player again (on a build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)\n"));
    unity_sources_free(&s);
}

// A NavMesh kept in the scene itself has no asset for the editor to export
PURR_TEST(unity_navmeshes_saved_inside_the_scene)
{
    static const char *const inside[] = {OBJECT(20, "Inside") SURFACE(20, 2, "1", "{fileID: 1234}"), NULL};
    make_project(inside, FACTS(FIND));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Inside (\"Inside\") has a NavMeshSurface whose NavMesh is saved inside the scene or prefab, where the editor "
                         "can't export it. Press Clear and then Bake on it, which saves the NavMesh as its own asset\n"));
    unity_sources_free(&s);
}

// A prefab's surface that isn't baked is said, unless a scene that has the prefab baked it there
PURR_TEST(unity_navmeshes_of_a_prefab_not_baked)
{
    static const char unbaked[] =
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(1, "Island", "1", ZERO, 0, " []") SIMULATED(1, 2) SURFACE(1, 3, "1", "{fileID: 0}");
    static const char *const nowhere[] = {OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)), NULL};
    unity_sources s;
    static char said[32768];
    make_project(nowhere, FACTS(FIND));
    write_asset("Island.prefab", PREFAB, unbaked);
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Island.prefab: warning: Island (\"\") has a NavMeshSurface that isn't baked, so simulated code finds no path on it where the "
                         "match spawns the prefab. Open the prefab, press Bake on it and save, or disable it\n"));
    PURR_CHECK(times(said, "warning") == 1);
    unity_sources_free(&s);
    // Placed twice and baked in one of the places: the other is said, in the scene
    make_project(level, FACTS(FIND));
    write_asset("Island.prefab", PREFAB, unbaked);
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(times(said, "warning") == 1 && has(said, "Assets/Level.unity: warning: Island (\"Island\") has a NavMeshSurface that isn't baked, "));
    PURR_CHECK(has(text_of(&s, "Assets/Level.unity"), BAKED(PLACED)));
    unity_sources_free(&s);
}

// Code that asks for an agent type that no NavMesh of the match is for finds no path anywhere: an error at its line. Not
// while a NavMesh is still to be exported, whose agent type isn't known
PURR_TEST(unity_navmeshes_asked_for_an_agent_type_there_is_none_for)
{
    static const char *const ground[] = {OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)), NULL};
    static const char *const none[] = {OBJECT(10, "Ground"), NULL};
    static const char *const unseen[] = {OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(UNSEEN)), NULL};
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    make_project(ground, FACTS(FIND ", " ASK("Navigation.For(\\\"Lareg\\\").FindPath", "\"Lareg\"", "9") ", " ASK("Navigation.For", "null", "12")));
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Thing.cs:9: error: Navigation.For(\"Lareg\").FindPath ") && has(said, "\"Humanoid\""));
    PURR_CHECK(times(said, "error") == 1);
    unity_sources_free(&s);
    make_project(none, FACTS(FIND));
    sys_remove(SCRATCH "/Assets/Island.prefab");
    sys_remove(SCRATCH "/Assets/Island.prefab.meta");
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Thing.cs:5: error: Navigation.FindPath asks a baked NavMesh, and the match has none. Add a NavMeshSurface to a scene or "
                         "prefab of the match, press Bake on it and save, or give an object ground made in code with Navigation.SetGround\n"));
    unity_sources_free(&s);
    make_project(none, FACTS(FIND "], \"navigation_ground\": [\"Raft\"], \"unused\": [")); // Which such a call walks too
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    unity_sources_free(&s);
    make_project(unseen, FACTS(ASK("Navigation.For(\\\"Large\\\").FindPath", "\"Large\"", "9")));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && lacks(said, "error"));
    unity_sources_free(&s);
}

// Where no code asks a baked NavMesh, none is of the match, and nothing is said of one
PURR_TEST(unity_navmeshes_nobody_asks)
{
    make_project(left_out, FACTS(""));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(!said[0] && !text_of(&s, UNITY_NAVMESHES_PATH) && lacks(s.meshes, "navmesh"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Level.unity"), "Navigation") && lacks(text_of(&s, "Assets/Island.prefab"), "Navigation"));
    unity_sources_free(&s);
}

// An object saved off, where the game's code turns objects off, has its NavMesh, off until the object is on
PURR_TEST(unity_navmeshes_of_an_object_thats_off)
{
    static const char *const bridge[] = {NODE(11, "Bridge", "0", ZERO, 0, " []") SIMULATED(11, 2) SURFACE(11, 3, "1", DATA(FLOOR)), NULL};
    make_project(bridge, FACTS(FIND "], \"active\": true, \"unused\": ["));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(text_of(&s, "Assets/Level.unity"), "        Navigation.Surfaces { all = [" BAKED(FLOOR) " }] };\n        Navigation.Off;\n"));
    unity_sources_free(&s);
}

// A project that never opened the Navigation window has no settings file: Unity's one agent type, and areas that cost 1
PURR_TEST(unity_navmeshes_without_settings)
{
    static const char *const ground[] = {OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)), NULL};
    make_project(ground, FACTS(ASK("Navigation.For(\\\"Humanoid\\\").FindPath", "\"Humanoid\"", "9")));
    sys_remove(SCRATCH "/ProjectSettings/NavMeshAreas.asset");
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(has(text_of(&s, UNITY_NAVMESHES_PATH), "areas = [0, 3], neighbors") && has(text_of(&s, UNITY_NAVMESHES_PATH), "agent = \"Humanoid\", first = true"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}

// ---- The agents that walk them ----

#define AGENTS(more) FACTS("], \"navigation_agents\": true" more ", \"unused\": [")

// A PurrNavMeshAgent is the package's Agent, with what isn't as that starts: its agent type by its name, and its areas'
// bits whichever way they were saved
PURR_TEST(unity_agents_carried)
{
    static const char *const agents[] = {
        OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)) SURFACE(10, 3, "1", DATA(LARGE)),
        OBJECT(11, "Plain") AGENT(11, 2, "1", "  m_AgentTypeID: 0\n  m_BaseOffset: 0\n  m_Speed: 3.5\n  m_AngularSpeed: 120\n  m_Acceleration: 8\n"
                                  "  m_StoppingDistance: 0\n  m_AutoBraking: 1\n  m_Radius: 0.5\n  m_Height: 2\n  m_WalkableMask: -1\n"
                                  "  m_UpdatePosition: 1\n  m_UpdateRotation: 1\n"),
        OBJECT(12, "Troll") SIMULATED(12, 2) AGENT(12, 3, "1", "  m_AgentTypeID: -1372625422\n  m_BaseOffset: 0.25\n  m_Speed: 2\n  m_AngularSpeed: 90\n"
                                                   "  m_Acceleration: 4\n  m_StoppingDistance: 1.5\n  m_AutoBraking: 0\n  m_Radius: 1.5\n  m_Height: 4\n"
                                                   "  m_WalkableMask: 4294967287\n  m_UpdatePosition: 0\n  m_UpdateRotation: 0\n"),
        OBJECT(13, "Asleep") AGENT(13, 2, "0", "  m_WalkableMask: 9\n"),
        OBJECT(14, "Cart") BODY(14, 2, "1") AGENT(14, 3, "1", ""),
        OBJECT(15, "Crate") BODY(15, 2, "0") BOX(15, 4) AGENT(15, 3, "1", "  m_UpdatePosition: 0\n"),
        OBJECT(16, "Last") AGENT(16, 2, "1", "  m_WalkableMask: 2147483648\n"), // Area 31 alone, the lowest int as its bits
        NULL,
    };
    make_project(agents, AGENTS(""));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(times(text, "        Navigation.Agent;\n") == 2 && times(text, "Navigation.Agent") == 6);
    PURR_CHECK(has(text, "        Navigation.Agent { way = Navigation.Walker { type = \"Large\", mask = -9 }, speed = 2, angularSpeed = 90, acceleration = 4, "
                         "stoppingDistance = 1.5, autoBraking = false, baseOffset = 0.25, radius = 1.5, height = 4, updatePosition = false, "
                         "updateRotation = false };\n"));
    PURR_CHECK(has(text, "        Navigation.Agent { way = Navigation.Walker { mask = 9 }, enabled = false };\n"));
    PURR_CHECK(has(text, "        Navigation.Agent { updatePosition = false };\n"));
    PURR_CHECK(has(text, "        Navigation.Agent { way = Navigation.Walker { mask = 0x80000000 } };\n"));
    // The NavMeshes are the match's for them, though no call asks one
    PURR_CHECK(has(text, "    Navigation.Surfaces { all = [" BAKED(FLOOR) " }, " BAKED(LARGE) " }] };\n"));
    PURR_CHECK(has(s.meshes, FLOOR " 23800000 navmesh\n"));
    unity_sources_free(&s);
}

// How well it goes around others and who matters more, as its Inspector has them, and as a scene changes a prefab's
PURR_TEST(unity_agents_avoiding)
{
    static const char wolf[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(1, "Wolf", "1", ZERO, 0, " []") SIMULATED(1, 2)
        AGENT(1, 3, "1", "  m_ObstacleAvoidanceType: 2\n  m_AvoidancePriority: 20\n");
    static const char *const pack[] = {
        OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)),
        OBJECT(11, "Plain") AGENT(11, 2, "1", "  m_ObstacleAvoidanceType: 4\n  m_AvoidancePriority: 50\n"),
        OBJECT(12, "Boss") AGENT(12, 2, "1", "  m_ObstacleAvoidanceType: 0\n  m_AvoidancePriority: 0\n"),
        OBJECT(13, "Crowd") AGENT(13, 2, "1", "  m_ObstacleAvoidanceType: 1\n  m_AvoidancePriority: 99\n"),
        OBJECT(14, "Guard") AGENT(14, 2, "1", "  m_ObstacleAvoidanceType: 3\n"),
        ISLAND(500, " []"),
        ISLAND(501, "\n    - target: {fileID: 103, guid: " PREFAB ", type: 3}\n      propertyPath: m_AvoidancePriority\n      value: 5\n"
                    "      objectReference: {fileID: 0}"),
        NULL,
    };
    make_project(pack, AGENTS(""));
    write_asset("Island.prefab", PREFAB, wolf);
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(times(text, "Navigation.Agent;\n") == 1);
    PURR_CHECK(has(text, "Navigation.Agent { avoidance = Navigation.Avoidance.None, priority = 0 };\n"));
    PURR_CHECK(has(text, "Navigation.Agent { avoidance = Navigation.Avoidance.Low, priority = 99 };\n"));
    PURR_CHECK(has(text, "Navigation.Agent { avoidance = Navigation.Avoidance.Good };\n"));
    PURR_CHECK(has(text, "Navigation.Agent { avoidance = Navigation.Avoidance.Medium, priority = 5 };\n"));
    PURR_CHECK(has(text_of(&s, "Assets/Island.prefab"), "Navigation.Agent { avoidance = Navigation.Avoidance.Medium, priority = 20 };\n"));
    unity_sources_free(&s);
}

// One saved off is out of the walk until it's on
PURR_TEST(unity_agents_of_an_object_thats_off)
{
    static const char *const off[] = {
        OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)),
        NODE(11, "Late", "0", ZERO, 0, " []") SIMULATED(11, 2) AGENT(11, 3, "1", "") SURFACE(11, 4, "1", DATA(FLOOR)),
        NODE(12, "Later", "0", ZERO, 0, " []") SIMULATED(12, 2) AGENT(12, 3, "1", ""), NULL,
    };
    make_project(off, AGENTS(", \"active\": true"));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "        Navigation.Agent;\n        Navigation.Surfaces { all = [" BAKED(FLOOR) " }] };\n        Navigation.Off;\n"));
    PURR_CHECK(has(text, "        Navigation.Agent;\n        Navigation.Off;\n") && times(text, "Navigation.Off;") == 2);
    unity_sources_free(&s);
}

// What an agent can't do is an error with what to do: nothing to walk for its agent type, an agent type that's gone, and a
// body the physics moves. And a class whose code reaches its own object's needs one there
PURR_TEST(unity_agents_that_cant_walk)
{
    static const char *const wrong[] = {
        OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR)),
        OBJECT(11, "Troll") AGENT(11, 2, "1", "  m_AgentTypeID: -1372625422\n"),
        OBJECT(12, "Troll two") AGENT(12, 2, "1", "  m_AgentTypeID: -1372625422\n"),
        OBJECT(13, "Lost") AGENT(13, 2, "1", "  m_AgentTypeID: 77\n"),
        OBJECT(14, "Crate") BODY(14, 2, "0") BOX(14, 4) AGENT(14, 3, "1", ""),
        OBJECT(15, "Crate off") BODY(15, 2, "0") BOX(15, 4) AGENT(15, 3, "0", ""),
        NULL,
    };
    unity_sources s;
    static char said[32768];
    make_project(wrong, AGENTS(""));
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Troll (\"Troll\") has a PurrNavMeshAgent that walks the NavMesh of the agent type \"Large\", and the match "
                         "has none baked for it. The match has \"Humanoid\". Use one of those, or bake a NavMesh for \"Large\"\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Lost (\"Lost\") has a PurrNavMeshAgent whose agent type isn't in the Navigation window any more, so no "
                         "NavMesh is for it. Pick another Agent Type in its Inspector\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Crate (\"Crate\") has a PurrNavMeshAgent and a PurrRigidbody that isn't kinematic, and both would move it. "
                         "Turn on Is Kinematic on the PurrRigidbody, or turn off Update Position on the PurrNavMeshAgent and move the object to its "
                         "`nextPosition` in a [Simulate] method\n"));
    PURR_CHECK(times(said, "error") == 3);
    unity_sources_free(&s);
    // Any agent walks the ground the game's code makes
    static const char *const alone[] = {OBJECT(11, "Troll") AGENT(11, 2, "1", "  m_AgentTypeID: -1372625422\n"), NULL};
    make_project(alone, AGENTS(", \"navigation_ground\": [\"Raft\"]"));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    unity_sources_free(&s);
    make_project(alone, AGENTS(""));
    sys_remove(SCRATCH "/Assets/Island.prefab");
    sys_remove(SCRATCH "/Assets/Island.prefab.meta");
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Troll (\"Troll\") has a PurrNavMeshAgent that walks a baked NavMesh, and the match has none. Add a "
                         "NavMeshSurface to a scene or prefab of the match, press Bake on it and save, or give an object ground made in code with "
                         "Navigation.SetGround\n"));
    unity_sources_free(&s);
}

PURR_TEST(unity_agents_a_class_needs)
{
    static const char needs[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", \"class\": \"Thing\", "
        "\"file\": \"Assets/Thing.cs\", \"line\": 1, \"fields\": [], \"requires\": [\"Navigation.Agent\"], \"methods\": [], \"commands\": []}], "
        "\"navigation_agents\": true, \"navigation_ground\": [null]}\n";
    static const char *const without[] = {
        OBJECT(11, "Bare") SIMULATED(11, 2),
        OBJECT(12, "Unitys") SIMULATED(12, 2) "--- !u!195 &1203\nNavMeshAgent:\n  m_GameObject: {fileID: 1200}\n  m_Enabled: 1\n  m_Speed: 3.5\n",
        OBJECT(13, "Has") SIMULATED(13, 2) AGENT(13, 3, "0", ""), NULL,
    };
    unity_sources s;
    static char said[32768];
    make_project(without, needs);
    sys_remove(SCRATCH "/Assets/Island.prefab");
    sys_remove(SCRATCH "/Assets/Island.prefab.meta");
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Bare (\"Bare\") has Thing, which needs a PurrNavMeshAgent on the same object. Add a PurrNavMeshAgent to it\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Unitys (\"Unitys\") has Thing, which needs a PurrNavMeshAgent on the same object. Its NavMeshAgent is Unity's "
                         "own. To convert it, right-click it in the Inspector and pick Make Simulated (PurrNavMeshAgent)\n"));
    PURR_CHECK(times(said, "error") == 2);
    unity_sources_free(&s);
}

// Where no simulated code uses an agent, nobody sends it: it's left out, and said
PURR_TEST(unity_agents_nobody_sends)
{
    static const char *const idle[] = {OBJECT(11, "Idle") AGENT(11, 2, "1", ""), NULL};
    make_project(idle, FACTS(""));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Idle (\"Idle\") has a PurrNavMeshAgent, and no simulated code sends one anywhere, so it stays where it is. "
                         "Call SetDestination on it in a [Simulate] method of a simulated class\n"));
    PURR_CHECK(lacks(text_of(&s, "Assets/Level.unity"), "Navigation") && has(text_of(&s, "Assets/Level.unity"), "Idle"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}

// ---- What's in their way ----

// Unity's NavMeshObstacle, `fields` being what isn't as it starts. Its file has half of its size
#define OBSTACLE(id, n, enabled, fields) \
    "--- !u!208 &" #id "0" #n "\nNavMeshObstacle:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: " enabled "\n" fields
#define UNITY_BODY(id, n, kinematic) \
    "--- !u!54 &" #id "0" #n "\nRigidbody:\n  m_GameObject: {fileID: " #id "00}\n  m_Mass: 1\n  m_UseGravity: 1\n  m_IsKinematic: " kinematic "\n"
#define WALKED OBJECT(10, "Ground") SURFACE(10, 2, "1", DATA(FLOOR))
#define OBSTACLES(more) AGENTS(", \"navigation_obstacles\": true" more)

// A NavMeshObstacle is the package's Obstacle where it stands, on scenery the match has nothing else of too, with what isn't
// as that starts
PURR_TEST(unity_obstacles_carried)
{
    static const char *const scene[] = {
        WALKED,
        OBJECT(11, "Plain") OBSTACLE(11, 2, "1", "  serializedVersion: 3\n  m_Shape: 1\n  m_Extents: {x: 0.5, y: 0.5, z: 0.5}\n  m_MoveThreshold: 0.1\n"
                                     "  m_Carve: 0\n  m_CarveOnlyStationary: 1\n  m_Center: {x: 0, y: 0, z: 0}\n  m_TimeToStationary: 0.5\n"),
        NODE(12, "Crate", "1", "{x: 5, y: 0, z: 2}", 0, " []")
            OBSTACLE(12, 2, "1", "  m_Shape: 1\n  m_Extents: {x: 1, y: 0.75, z: 0.25}\n  m_Carve: 1\n  m_Center: {x: 0, y: 0.75, z: -1}\n") BOX(12, 3),
        OBJECT(13, "Pillar") OBSTACLE(13, 2, "1", "  m_Shape: 0\n  m_Extents: {x: 0.75, y: 1, z: 0.75}\n  m_MoveThreshold: 0.25\n  m_Carve: 1\n"
                                                  "  m_CarveOnlyStationary: 0\n  m_TimeToStationary: 2\n"),
        OBJECT(14, "Door") SIMULATED(14, 2) OBSTACLE(14, 3, "1", "  m_Carve: 1\n"),
        // Under scenery, where that puts it
        NODE(15, "Yard", "1", "{x: 10, y: 0, z: 0}", 0, "\n  - {fileID: 1601}"),
        NODE(16, "Cart", "1", "{x: 0, y: 0, z: 3}", 1501, " []") OBSTACLE(16, 2, "1", ""),
        NULL,
    };
    make_project(scene, AGENTS(""));
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(times(text, "        Navigation.Obstacle;\n") == 2 && times(text, "Navigation.Obstacle") == 5 + 1);
    PURR_CHECK(has(text, "        Navigation.Obstacle { center = float3(0, 0.75, -1), size = float3(2, 1.5, 0.5), radius = 1, height = 1.5, carves = true };\n"));
    PURR_CHECK(has(text, "        Navigation.Obstacle { shape = Navigation.ObstacleShape.Round, size = float3(1.5, 2, 1.5), radius = 0.75, height = 2, carves = true, "
                         "onlyStationary = false, moveThreshold = 0.25, timeToStationary = 2 };\n"));
    PURR_CHECK(has(text, "        Navigation.Obstacle { carves = true };\n"));
    PURR_CHECK(has(text, "localPosition = float3(5, 0, 2)") && has(text, "localPosition = float3(10, 0, 3)"));
    unity_sources_free(&s);
}

// As a prefab has it, one inside another, and as a scene changes it where it places the prefab
PURR_TEST(unity_obstacles_of_prefabs)
{
#define YARD "aaf1000000000000000000000000dead" // Yard.prefab, which has Island.prefab in it
    static const char crate[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(1, "Crate", "1", ZERO, 0, " []")
        OBSTACLE(1, 2, "1", "  m_Extents: {x: 1, y: 0.5, z: 1}\n  m_Carve: 1\n");
    static const char yard[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(2, "Yard", "1", ZERO, 0, " []") SIMULATED(2, 2)
        "--- !u!1001 &300\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 201}\n    m_Modifications:\n"
        "    - target: {fileID: 102, guid: " PREFAB ", type: 3}\n      propertyPath: m_TimeToStationary\n      value: 3\n      objectReference: {fileID: 0}\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " PREFAB ", type: 3}\n";
#define CHANGED(path, value) "\n    - target: {fileID: 102, guid: " PREFAB ", type: 3}\n      propertyPath: " path "\n      value: " value "\n      objectReference: {fileID: 0}"
    static const char *const scene[] = {
        WALKED, ISLAND(500, " []"), ISLAND(501, CHANGED("m_Extents.z", "2") CHANGED("m_Shape", "0") CHANGED("m_CarveOnlyStationary", "0")),
        ISLAND(502, CHANGED("m_Enabled", "0")),
        "--- !u!1001 &503\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
        "    m_RemovedComponents: []\n  m_SourcePrefab: {fileID: 100100000, guid: " YARD ", type: 3}\n",
        "--- !u!1001 &504\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
        "    m_RemovedComponents:\n    - {fileID: 102, guid: " PREFAB ", type: 3}\n  m_SourcePrefab: {fileID: 100100000, guid: " PREFAB ", type: 3}\n",
        NULL,
    };
    unity_sources s;
    static char said[32768];
    for (int turned = 0; turned < 2; turned++) {
        make_project(scene, turned ? OBSTACLES("") : AGENTS(""));
        write_asset("Island.prefab", PREFAB, crate);
        write_asset("Yard.prefab", YARD, yard);
        PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
        const char *text = text_of(&s, "Assets/Level.unity");
        PURR_CHECK(has(text, "Navigation.Obstacle { size = float3(2, 1, 2), radius = 1, carves = true };\n"));
        PURR_CHECK(has(text, "Navigation.Obstacle { shape = Navigation.ObstacleShape.Round, size = float3(2, 1, 4), radius = 1, carves = true, onlyStationary = false };\n"));
        PURR_CHECK(has(text, "Navigation.Obstacle { size = float3(2, 1, 2), radius = 1, carves = true, timeToStationary = 3 };\n"));
        // One that's off is only of the match where its code could turn it on
        PURR_CHECK((times(text, "Navigation.Obstacle { enabled = false, size = float3(2, 1, 2), radius = 1, carves = true };\n") == 1) == (turned == 1));
        PURR_CHECK(times(text, "Navigation.Obstacle {") == 3 + turned);
        PURR_CHECK(has(text_of(&s, "Assets/Island.prefab"), "    Navigation.Obstacle { size = float3(2, 1, 2), radius = 1, carves = true };\n"));
        PURR_CHECK(has(text_of(&s, "Assets/Yard.prefab"), "Navigation.Obstacle { size = float3(2, 1, 2), radius = 1, carves = true, timeToStationary = 3 };\n"));
        unity_sources_free(&s);
    }
}

// One on an object saved off is in nobody's way until it's on
PURR_TEST(unity_obstacles_of_an_object_thats_off)
{
    static const char *const off[] = {WALKED, NODE(11, "Late", "0", ZERO, 0, " []") SIMULATED(11, 2) OBSTACLE(11, 3, "1", ""), NULL};
    make_project(off, AGENTS(", \"active\": true"));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(has(text_of(&s, "Assets/Level.unity"), "        Navigation.Obstacle;\n        Navigation.Off;\n"));
    unity_sources_free(&s);
}

// Where no code of the match walks a NavMesh or turns an obstacle, none is of the match; and one that turns one has it, with
// nobody there to walk
PURR_TEST(unity_obstacles_nobody_walks_around)
{
    static const char *const scene[] = {WALKED, OBJECT(11, "Door") SIMULATED(11, 2) OBSTACLE(11, 3, "1", ""), OBJECT(12, "Crate") OBSTACLE(12, 2, "1", ""), NULL};
    make_project(scene, FACTS(""));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(lacks(text_of(&s, "Assets/Level.unity"), "Navigation") && lacks(text_of(&s, "Assets/Level.unity"), "Crate"));
    unity_sources_free(&s);
    make_project(scene, FACTS("], \"navigation_obstacles\": true, \"unused\": ["));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(times(text_of(&s, "Assets/Level.unity"), "        Navigation.Obstacle;\n") == 2 && lacks(text_of(&s, "Assets/Level.unity"), "Navigation.Surfaces"));
    unity_sources_free(&s);
}

// A hole is as much wider as who walks the NavMesh is, which a NavMesh says where the match has obstacles: as it was baked, or
// as an older export doesn't say, as its agent type is now
PURR_TEST(unity_obstacles_have_navmeshes_say_who_walks)
{
    static const char *const clear[] = {WALKED SURFACE(10, 3, "1", DATA(LARGE)), NULL};
    static const char *const blocked[] = {WALKED SURFACE(10, 3, "1", DATA(LARGE)), OBJECT(11, "Crate") OBSTACLE(11, 2, "1", ""), NULL};
    unity_sources s;
    static char said[32768];
    make_project(clear, AGENTS(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(lacks(text_of(&s, UNITY_NAVMESHES_PATH), "radius =") && lacks(text_of(&s, UNITY_NAVMESHES_PATH), "height ="));
    unity_sources_free(&s);
    make_project(blocked, AGENTS(""));
    write_navmesh("Floor", FLOOR, "0", HERE ", \"radius\": 0.25, \"height\": 1", 4);
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *rows = text_of(&s, UNITY_NAVMESHES_PATH);
    PURR_CHECK(has(rows, "agent = \"Humanoid\", first = true, radius = 0.25, height = 1\n") && has(rows, "agent = \"Large\", radius = 1.5, height = 2\n"));
    unity_sources_free(&s);
    // ...and where its code may make one
    make_project(clear, OBSTACLES(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(has(text_of(&s, UNITY_NAVMESHES_PATH), ", radius = 0.5, height = 2\n"));
    unity_sources_free(&s);
}

// An agent and a carving obstacle of one object are both on in no match: said where they were put, and once
PURR_TEST(unity_obstacles_of_an_agent)
{
    static const char both[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(1, "Wolf", "1", ZERO, 0, " []") SIMULATED(1, 2) AGENT(1, 3, "1", "") OBSTACLE(1, 4, "1", "  m_Carve: 1\n");
    static const char one[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(1, "Wolf", "1", ZERO, 0, " []") SIMULATED(1, 2) AGENT(1, 3, "1", "") OBSTACLE(1, 4, "0", "  m_Carve: 1\n");
#define SAYS "has a PurrNavMeshAgent and a carving NavMeshObstacle that are both on, so the agent would cut away the ground it stands on. Turn one of them off in the " \
             "Inspector, and turn it on in simulated code once the other is off, or turn off Carve\n"
    static const char *const scene[] = {WALKED, ISLAND(500, " []"), NULL};
    static const char *const turned[] = {
        WALKED, ISLAND(500, " []"),
        ISLAND(501, "\n    - target: {fileID: 104, guid: " PREFAB ", type: 3}\n      propertyPath: m_Enabled\n      value: 1\n      objectReference: {fileID: 0}"), NULL,
    };
    unity_sources s;
    static char said[32768];
    make_project(scene, OBSTACLES(""));
    write_asset("Island.prefab", PREFAB, both);
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Island.prefab: error: Wolf (\"\") " SAYS) && times(said, "both on") == 1);
    unity_sources_free(&s);
    // A wolf that blocks the way once it's dead
    make_project(scene, OBSTACLES(""));
    write_asset("Island.prefab", PREFAB, one);
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(has(text_of(&s, "Assets/Level.unity"), "        Navigation.Agent;\n        Navigation.Obstacle { enabled = false, carves = true };\n"));
    unity_sources_free(&s);
    make_project(turned, OBSTACLES(""));
    write_asset("Island.prefab", PREFAB, one);
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: ") && times(said, SAYS) == 1);
    unity_sources_free(&s);
    // One that has no hole is in the others' way, and not in its own agent's
    static const char *const shut[] = {WALKED, OBJECT(12, "Wolf") SIMULATED(12, 2) AGENT(12, 3, "1", "") OBSTACLE(12, 4, "1", ""), NULL};
    make_project(shut, OBSTACLES(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(has(text_of(&s, "Assets/Level.unity"), "        Navigation.Agent;\n        Navigation.Obstacle;\n"));
    unity_sources_free(&s);
    // ...and so is one that's carried, on an object under the agent
    static const char *const carried[] = {
        WALKED, NODE(12, "Wolf", "1", ZERO, 0, "\n  - {fileID: 1301}") SIMULATED(12, 2) AGENT(12, 3, "1", ""),
        NODE(13, "Shield", "1", "{x: 0, y: 0, z: 1}", 1201, " []") OBSTACLE(13, 2, "1", ""), NULL,
    };
    make_project(carried, OBSTACLES(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(times(text, "        Navigation.Agent;\n") == 1 && times(text, "Navigation.Obstacle;\n") == 1);
    unity_sources_free(&s);
}

// One that Unity's own physics moves is somewhere else on each machine: it's left out, and said, but where the object says
// it's to stay Unity's. One that a kinematic body moves is where the match puts it
PURR_TEST(unity_obstacles_unitys_physics_moves)
{
#define ONLY(id, n) "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
                    "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ONLY_PHYSICS_GUID ", type: 3}\n"
    static const char *const scene[] = {
        WALKED, OBJECT(11, "Barrel") UNITY_BODY(11, 2, "0") OBSTACLE(11, 3, "1", ""),
        NODE(12, "Cart", "1", ZERO, 0, "\n  - {fileID: 1301}") UNITY_BODY(12, 2, "0"), NODE(13, "Load", "1", ZERO, 1201, " []") OBSTACLE(13, 2, "1", ""),
        OBJECT(14, "Litter") ONLY(14, 4) UNITY_BODY(14, 2, "0") OBSTACLE(14, 3, "1", ""),
        OBJECT(15, "Gate") UNITY_BODY(15, 2, "1") OBSTACLE(15, 3, "1", ""),
        OBJECT(16, "Crate") BODY(16, 2, "0") BOX(16, 4) OBSTACLE(16, 3, "1", ""),
        NULL,
    };
#define DRIFTS " has a NavMeshObstacle on a Rigidbody of Unity's own, which each machine moves by itself, so simulated agents walk through it. Convert it to a " \
               "PurrRigidbody (right-click the object > PurrNet Cheetah > Make Bodies Simulated), or add UnityOnlyPhysics to keep Unity's physics\n"
    unity_sources s;
    static char said[32768];
    make_project(scene, AGENTS(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Barrel (\"Barrel\")" DRIFTS) && has(said, "Load (\"Cart/Load\")" DRIFTS));
    PURR_CHECK(times(said, "NavMeshObstacle") == 2 && lacks(said, "error"));
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(times(text, "Navigation.Obstacle") == 2 && has(text, "Gate") && lacks(text, "Barrel") && lacks(text, "Litter"));
    unity_sources_free(&s);
}

// A class whose code reaches its own object's NavMeshObstacle needs one there
PURR_TEST(unity_obstacles_a_class_needs)
{
    static const char needs[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", \"class\": \"Thing\", "
        "\"file\": \"Assets/Thing.cs\", \"line\": 1, \"fields\": [], \"requires\": [\"Navigation.Obstacle\"], \"methods\": [], \"commands\": []}], "
        "\"navigation_obstacles\": true}\n";
    static const char *const scene[] = {OBJECT(11, "Bare") SIMULATED(11, 2), OBJECT(13, "Has") SIMULATED(13, 2) OBSTACLE(13, 3, "0", ""), NULL};
    unity_sources s;
    static char said[32768];
    make_project(scene, needs);
    sys_remove(SCRATCH "/Assets/Island.prefab");
    sys_remove(SCRATCH "/Assets/Island.prefab.meta");
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Bare (\"Bare\") has Thing, which needs a NavMeshObstacle on the same object. Add a NavMeshObstacle to it\n"));
    PURR_CHECK(times(said, "error") == 1);
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}

// An agent whose Auto Repath is off keeps the way it has
PURR_TEST(unity_agents_that_dont_look_again)
{
    static const char *const agents[] = {WALKED, OBJECT(11, "Stubborn") AGENT(11, 2, "1", "  m_AutoRepath: 0\n"),
                                         OBJECT(12, "Both") AGENT(12, 2, "1", "  m_AutoRepath: 0\n  m_WalkableMask: 9\n"),
                                         OBJECT(13, "Plain") AGENT(13, 2, "1", "  m_AutoRepath: 1\n"), NULL};
    make_project(agents, AGENTS(""));
    unity_sources s;
    static char said[32768];
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "Navigation.Agent { way = Navigation.Walker { repaths = false } };\n") && has(text, "Navigation.Agent;\n"));
    PURR_CHECK(has(text, "Navigation.Agent { way = Navigation.Walker { mask = 9, repaths = false } };\n"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}

// ---- The ways over ----

// The AI Navigation package's NavMeshLink as it saves one now (`fields`: what isn't as it starts), and Unity's old OffMeshLink
#define NAVLINK(id, n, enabled, fields) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: " enabled "\n" \
    "  m_Script: {fileID: 11500000, guid: " NAVMESH_LINK_GUID ", type: 3}\n  m_SerializedVersion: 1\n" fields
#define OLDER_NAVLINK(id, n, fields) \
    "--- !u!114 &" #id "0" #n "\nMonoBehaviour:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" \
    "  m_Script: {fileID: 11500000, guid: " NAVMESH_LINK_GUID ", type: 3}\n" fields
#define OFFMESH(id, n, start, end, fields) \
    "--- !u!191 &" #id "0" #n "\nOffMeshLink:\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n  serializedVersion: 3\n" \
    "  m_Start: {fileID: " start "}\n  m_End: {fileID: " end "}\n" fields
#define PLAIN(more) "Navigation.Link { info = Navigation.LinkInfo { start = float3(0, 0, -2.5), end = float3(0, 0, 2.5), " more
#define POINT "reach = -1, rise = -1, single = true, sized = false"
#define LINKS(more) AGENTS(", \"navigation_links\": true" more)

// A NavMeshLink is the package's Link, with Unity's rules and every setting of its Inspector: on scenery the match has nothing else of too
PURR_TEST(unity_links_carried)
{
    static const char *const scene[] = {
        WALKED, OBJECT(11, "Plain") NAVLINK(11, 2, "1", "  m_CostModifier: 1\n  m_IsOverridingCost: 0\n  m_Bidirectional: 1\n  m_Area: 0\n"),
        NODE(12, "Ladder", "1", "{x: 5, y: 0, z: 2}", 0, " []")
            NAVLINK(12, 2, "1", "  m_AgentTypeID: -1372625422\n  m_StartPoint: {x: 0, y: 0, z: 0}\n  m_EndPoint: {x: 1, y: 3, z: 0}\n  m_Width: 2\n  m_CostModifier: 4\n"
                                "  m_IsOverridingCost: 1\n  m_Bidirectional: 0\n  m_AutoUpdatePosition: 1\n  m_Area: 2\n"),
        // One of an older package: its cost is below 0 where the area says it, and an end at its own object is none
        OBJECT(13, "Old") OLDER_NAVLINK(13, 2, "  m_CostModifier: -1\n  m_Area: 3\n  m_StartTransform: {fileID: 1301}\n"),
        OBJECT(14, "Old cost") OLDER_NAVLINK(14, 2, "  m_CostModifier: 1\n  m_Area: 31\n"), // (the last there is)
        // Between two objects, which nothing else has in the match
        OBJECT(15, "Rope") NAVLINK(15, 2, "1", "  m_StartTransform: {fileID: 1601}\n  m_EndTransform: {fileID: 1701}\n"),
        NODE(16, "Near", "1", "{x: 1, y: 0, z: 0}", 0, " []"), NODE(17, "Far", "1", "{x: 9, y: 0, z: 0}", 0, " []"),
        OBJECT(18, "Off") NAVLINK(18, 2, "0", ""), OBJECT(19, "Shut") NAVLINK(19, 2, "1", "  m_Activated: 0\n"),
        NULL,
    };
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    make_project(scene, AGENTS(", \"navigation_ground\": [null]"));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "        " PLAIN("everyAgent = false, mask = 1, area = 0, " POINT ", follows = false } };\n")));
    PURR_CHECK(has(text, "        Navigation.Link { info = Navigation.LinkInfo { end = float3(1, 3, 0), width = 2, bothWays = false, everyAgent = false, agent = \"Large\", "
                         "mask = 4, cost = 4, reach = 0, rise = -1, single = true, sized = false } };\n"));
    PURR_CHECK(has(text, PLAIN("everyAgent = false, mask = 8, area = 3, " POINT ", follows = false } };\n")));
    PURR_CHECK(has(text, PLAIN("everyAgent = false, mask = 0x80000000, " POINT ", follows = false } };\n")));
    PURR_CHECK(has(text, "Navigation.Link { info = Navigation.LinkInfo { startOf = Near, endOf = Far, everyAgent = false, mask = 1, area = 0, " POINT ", follows = false } };\n"));
    PURR_CHECK(has(text, "entity Near") && has(text, "entity Far") && times(text, "Navigation.Link {") == 5 && lacks(text, "Shut"));
    unity_sources_free(&s);
    // ...and those that are off, where the code may turn them on
    make_project(scene, LINKS(", \"navigation_ground\": [null]"));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "Navigation.LinkInfo { enabled = false, start = float3") && has(text, "Navigation.LinkInfo { closed = true, start = float3") && times(text, "Navigation.Link {") == 7);
    unity_sources_free(&s);
}

// Any number of them on one object, in the Inspector's order: each past the first is an entity of its own there, which a field
// set to it names
PURR_TEST(unity_links_of_one_object)
{
    static const char *const scene[] = {
        WALKED,
        "--- !u!1 &1100\nGameObject:\n  m_Component:\n  - component: {fileID: 1101}\n  - component: {fileID: 1104}\n  - component: {fileID: 1102}\n  - component: {fileID: 1103}\n"
        "  m_Name: Ways\n  m_IsActive: 1\n--- !u!4 &1101\nTransform:\n  m_GameObject: {fileID: 1100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: " ZERO "\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        NAVLINK(11, 2, "1", "  m_Area: 2\n") NAVLINK(11, 3, "1", "  m_Area: 3\n") NAVLINK(11, 4, "1", "  m_Area: 4\n"),
        "--- !u!114 &1202\nMonoBehaviour:\n  m_GameObject: {fileID: 1200}\n  m_Enabled: 1\n  m_Script: {fileID: 11500000, guid: " THING ", type: 3}\n"
        "  first: {fileID: 1104}\n  second: {fileID: 1102}\n  third: {fileID: 1103}\n" OBJECT(12, "Keeper"),
        NULL,
    };
    static const char keeps[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", \"class\": \"Thing\", \"file\": \"Assets/Thing.cs\", \"line\": 1, \"fields\": ["
        "{\"name\": \"first\", \"key\": \"first\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, {\"name\": \"second\", \"key\": \"second\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}, {\"name\": \"third\", \"key\": \"third\", \"kind\": \"state\", \"serialized\": true, \"shape\": 0}], "
        "\"requires\": [], \"methods\": [], \"commands\": []}], \"shapes\": [{\"form\": \"entity\", \"type\": \"Entity\", \"of\": \"NavMeshLink\"}], \"navigation\": [], \"navigation_agents\": true, "
        "\"navigation_links\": true, \"navigation_ground\": [null]}\n";
    unity_sources s;
    static char said[32768];
    make_project(scene, keeps);
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "        " PLAIN("everyAgent = false, mask = 16, area = 4, ")));
    PURR_CHECK(has(text, "        entity NavMeshLink_2 // Ways's second link\n        {\n            offered Transform { localPosition = float3(0, 0, 0), "
                         "localRotation = quaternion(0, 0, 0, 1), localScale = float3(1, 1, 1) };\n            " PLAIN("everyAgent = false, mask = 4, area = 2, ")));
    PURR_CHECK(has(text, "        entity NavMeshLink_3 // Ways's third link\n") && times(text, "follows = false }, of = Ways };\n") == 2);
    PURR_CHECK(has(text, "first = Ways") && has(text, "second = Ways.NavMeshLink_2") && has(text, "third = Ways.NavMeshLink_3"));
    unity_sources_free(&s);
}

// As a prefab has it, and as a scene changes it where it places the prefab: a setting, an end, off, and taken away
PURR_TEST(unity_links_of_prefabs)
{
    static const char gate[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n" NODE(1, "Gate", "1", ZERO, 0, "\n  - {fileID: 201}") SIMULATED(1, 2)
        NAVLINK(1, 3, "1", "  m_StartTransform: {fileID: 201}\n  m_Width: 1\n") NODE(2, "Foot", "1", "{x: 0, y: 0, z: -3}", 101, " []");
#define OF_GATE(path, value, object) "\n    - target: {fileID: 103, guid: " PREFAB ", type: 3}\n      propertyPath: " path "\n      value: " value "\n      objectReference: " object
    static const char *const scene[] = {
        WALKED, ISLAND(500, " []"),
        ISLAND(501, OF_GATE("m_Width", "3", "{fileID: 0}") OF_GATE("m_EndPoint.y", "2", "{fileID: 0}") OF_GATE("m_StartTransform", "", "{fileID: 0}")),
        ISLAND(502, OF_GATE("m_EndTransform", "", "{fileID: 1101}")), OBJECT(11, "There"), ISLAND(503, OF_GATE("m_Enabled", "0", "{fileID: 0}")),
        "--- !u!1001 &504\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications: []\n"
        "    m_RemovedComponents:\n    - {fileID: 103, guid: " PREFAB ", type: 3}\n  m_SourcePrefab: {fileID: 100100000, guid: " PREFAB ", type: 3}\n",
        NULL,
    };
    unity_sources s;
    static char said[32768];
    make_project(scene, AGENTS(", \"navigation_ground\": [null]"));
    write_asset("Island.prefab", PREFAB, gate);
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(has(text_of(&s, "Assets/Island.prefab"), "    Navigation.Link { info = Navigation.LinkInfo { startOf = Foot, end = float3(0, 0, 2.5), width = 1, everyAgent = false, "
                                                        "mask = 1, area = 0, reach = 0, rise = -1, single = true, sized = false, follows = false } };\n"));
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, ".Foot, end = float3(0, 0, 2.5), width = 1, "));
    PURR_CHECK(has(text, "Navigation.LinkInfo { start = float3(0, 0, -2.5), end = float3(0, 2, 2.5), width = 3, "));
    PURR_CHECK(has(text, ".Foot, endOf = There, width = 1, ") && times(text, "Navigation.Link {") == 3);
    unity_sources_free(&s);
}

// Unity's old OffMeshLink, which goes between two objects
PURR_TEST(unity_links_old)
{
    static const char *const scene[] = {
        WALKED, OBJECT(11, "Pole") OFFMESH(11, 2, "1201", "1301", "  m_AreaIndex: 2\n  m_CostOverride: -1\n  m_BiDirectional: 1\n  m_Activated: 1\n  m_AutoUpdatePositions: 0\n")
            OFFMESH(11, 3, "1201", "1301", "  m_AreaIndex: 2\n  m_CostOverride: 7\n  m_BiDirectional: 0\n  m_Activated: 1\n  m_AutoUpdatePositions: 1\n"),
        NODE(12, "Top", "1", "{x: 0, y: 3, z: 0}", 0, " []"), NODE(13, "Bottom", "1", ZERO, 0, " []"),
        // One end isn't set: it goes nowhere in Unity either
        OBJECT(14, "Loose") OFFMESH(14, 2, "1201", "0", ""), NULL,
    };
    unity_sources s;
    static char said[32768];
    make_project(scene, AGENTS(", \"navigation_ground\": [null]"));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *text = text_of(&s, "Assets/Level.unity");
    PURR_CHECK(has(text, "        Navigation.Link { info = Navigation.LinkInfo { startOf = Top, endOf = Bottom, everyAgent = false, mask = 4, area = 2, " POINT ", follows = false } };\n"));
    PURR_CHECK(has(text, "entity OffMeshLink_2") && has(text, "startOf = Top, endOf = Bottom, bothWays = false, everyAgent = false, mask = 4, cost = 7, " POINT " }, of = Pole };\n"));
    PURR_CHECK(times(text, "Navigation.Link {") == 2);
    unity_sources_free(&s);
}

// The ones Unity made as it baked a NavMesh are in its row, which says who walks there too: they reach as far as those are wide
PURR_TEST(unity_links_that_unity_made)
{
    static const char *const scene[] = {WALKED, NULL};
    unity_sources s;
    static char said[32768];
    make_project(scene, AGENTS(""));
    sys_write_text(EXPORTS AT(FLOOR) ".navmesh",
        "{ \"purrnavmesh\": 1, \"agentTypeID\": 0, " HERE ", \"radius\": 0.25, \"height\": 1,\n\"vertices\": [0,0,0,0,0,4,4,0,0,4,0,4],\n\"indices\": [0,1,2,2,1,3],\n"
        "\"areas\": [0,3],\n\"links\": [{ \"start\": [1,0,1], \"end\": [2,0,1], \"bothWays\": false, \"mask\": 4, \"area\": 2, \"reach\": 0.5, \"rise\": -1, \"single\": true, \"kind\": 2 }] }\n");
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    const char *rows = text_of(&s, UNITY_NAVMESHES_PATH);
    PURR_CHECK(has(rows, "Navigation.BakedLink { start = float3(1, 0, 1), end = float3(2, 0, 1), reach = 0.5, rise = -1, area = 2, mask = 4, bothWays = false, single = true, kind = 2 }"));
    PURR_CHECK(has(rows, "radius = 0.25"));
    unity_sources_free(&s);
}

// An end that no NavMesh of the scene is near enough to is said, with how far off the nearest is: but for one that may move, and where
// ground may come from elsewhere
PURR_TEST(unity_links_that_join_nothing)
{
    // (the ground is a triangle's half and another of a square from 0 to 4)
    static const char *const scene[] = {
        WALKED, NODE(11, "Good", "1", "{x: 2, y: 0.5, z: 1}", 0, " []") NAVLINK(11, 2, "1", "  m_StartPoint: {x: 0, y: 0, z: 0}\n  m_EndPoint: {x: 0, y: 0, z: 2}\n"),
        NODE(12, "Wide", "1", "{x: 2, y: 0, z: 1}", 0, " []") NAVLINK(12, 2, "1", "  m_StartPoint: {x: 0, y: 0, z: 0}\n  m_EndPoint: {x: 0, y: 0, z: 5}\n  m_Width: 1\n"),
        NODE(13, "Aside", "1", "{x: 2, y: 0, z: 2}", 0, " []") NAVLINK(13, 2, "1", "  m_StartPoint: {x: 0, y: 0, z: 0}\n  m_EndPoint: {x: 4, y: 0, z: 0}\n"),
        NODE(14, "High", "1", "{x: 2, y: 0, z: 2}", 0, " []") NAVLINK(14, 2, "1", "  m_StartPoint: {x: 0, y: -2, z: 0}\n  m_EndPoint: {x: 6, y: 1, z: 0}\n"),
        NODE(15, "Turned", "1", "{x: 2, y: 0, z: 2}", 0, "\n  - {fileID: 1601}"),
        NODE(16, "Lift", "1", ZERO, 1501, " []") BODY(16, 2, "1") BOX(16, 4) NAVLINK(16, 3, "1", "  m_EndPoint: {x: 20, y: 0, z: 0}\n"),
        // Another agent type's, which has no NavMesh here
        OBJECT(17, "Large") NAVLINK(17, 2, "1", "  m_AgentTypeID: -1372625422\n  m_EndPoint: {x: 20, y: 0, z: 0}\n"),
        OBJECT(18, "Gone") NAVLINK(18, 2, "1", "  m_AgentTypeID: 77\n"),
        // (a wide one joins only ground that's under its end, however near)
        NODE(19, "Near", "1", "{x: 2, y: 0, z: 1}", 0, " []") NAVLINK(19, 2, "1", "  m_StartPoint: {x: 0, y: 0, z: 0}\n  m_EndPoint: {x: 0, y: 0, z: 3.05}\n  m_Width: 2\n"), NULL,
    };
    unity_sources s;
    static char said[32768];
    make_project(scene, AGENTS(""));
    sys_remove(SCRATCH "/Assets/Island.prefab");
    sys_remove(SCRATCH "/Assets/Island.prefab.meta");
    PURR_CHECK(bake_saying(&s, said, sizeof said));
#define NEAREST " the nearest NavMesh, so no simulated agent crosses it. Move that end "
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Wide (\"Wide\") has a NavMeshLink that ends 2 m beside" NEAREST "over the NavMesh, or bake the NavMesh again\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Aside (\"Aside\") has a NavMeshLink that ends 2 m beside" NEAREST "to within 0.5 m of it, or bake the NavMesh again\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: High (\"High\") has a NavMeshLink that starts 2 m below" NEAREST "to within 0.8 m of its height, or bake the NavMesh again\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: High (\"High\") has a NavMeshLink that ends 4 m beside and 1 m above" NEAREST
                         "to within 0.5 m of it and within 0.8 m of its height, or bake the NavMesh again\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Gone (\"Gone\") has a NavMeshLink, whose agent type isn't in the Navigation window any more, so no simulated agent crosses "
                         "it. Pick another Agent Type in its Inspector\n"));
    PURR_CHECK(has(said, "Assets/Level.unity: warning: Near (\"Near\") has a NavMeshLink that ends 0.05 m beside" NEAREST "over the NavMesh, or bake the NavMesh again\n"));
    PURR_CHECK(times(said, "warning") == 6 && lacks(said, "error"));
    unity_sources_free(&s);
    // The prefab has ground too, which may be spawned anywhere
    make_project(scene, AGENTS(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && times(said, "warning") == 1);
    unity_sources_free(&s);
}

// One that Unity's own physics moves is left out, and said; one on an object that's saved off is out of the match until it's on; and with
// no code that walks a NavMesh or turns a link, none is of the match
PURR_TEST(unity_links_left_out)
{
    static const char *const scene[] = {
        WALKED, OBJECT(11, "Raft") UNITY_BODY(11, 2, "0") NAVLINK(11, 3, "1", ""), OBJECT(12, "Pole") UNITY_BODY(12, 2, "0") OFFMESH(12, 3, "1301", "1301", ""),
        NODE(13, "Late", "0", ZERO, 0, " []") SIMULATED(13, 2) NAVLINK(13, 3, "1", "") NAVLINK(13, 4, "1", ""), NULL,
    };
#define ADRIFT " on a Rigidbody of Unity's own, which each machine moves by itself, so simulated agents don't cross it. Convert it to a PurrRigidbody (right-click the object > " \
               "PurrNet Cheetah > Make Bodies Simulated), or add UnityOnlyPhysics to keep Unity's physics\n"
    unity_sources s;
    static char said[32768];
    make_project(scene, AGENTS(", \"active\": true, \"navigation_ground\": [null]"));
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Raft (\"Raft\") has a NavMeshLink" ADRIFT) && has(said, "Pole (\"Pole\") has an OffMeshLink" ADRIFT) && times(said, "warning") == 2);
    PURR_CHECK(times(text_of(&s, "Assets/Level.unity"), "Navigation.Link {") == 2 && times(text_of(&s, "Assets/Level.unity"), "        Navigation.Off;\n") == 1);
    unity_sources_free(&s);
    make_project(scene, FACTS(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(lacks(text_of(&s, "Assets/Level.unity"), "Navigation"));
    unity_sources_free(&s);
    make_project(scene, FACTS("], \"active\": true, \"navigation_links\": true, \"unused\": ["));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && times(text_of(&s, "Assets/Level.unity"), "Navigation.Link {") == 2);
    unity_sources_free(&s);
}

// `NavMesh.GetAreaFromName("Mud")` and `link.agentTypeID` are the project's own numbers and names, declared where code asks them
PURR_TEST(unity_links_names_of_the_project)
{
    static const char *const scene[] = {WALKED, OBJECT(11, "Plain") NAVLINK(11, 2, "1", ""), NULL};
    unity_sources s;
    static char said[32768];
    make_project(scene, LINKS(", \"navigation_names\": true"));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    bool declared = false;
    for (int i = 0; i < s.count; i++) declared |= strstr(s.items[i].text, "namespace UnityEngine.NavMeshNames\n{\n"
        "    string AgentType(int id)\n    {\n        if (id == 0) return \"\";\n        if (id == -1372625422) return \"Large\";\n        return $\"{id}\";\n    }\n\n"
        "    int AgentTypeID(string name)\n    {\n        if (name == \"Humanoid\" || name == \"\") return 0;\n        if (name == \"Large\") return -1372625422;\n        return -1;\n    }\n\n"
        "    int Area(string name)\n    {\n        if (name == \"Walkable\") return 0;\n        if (name == \"Not Walkable\") return 1;\n        if (name == \"Jump\") return 2;\n"
        "        if (name == \"Mud\") return 3;\n        return -1;\n    }\n}\n") != NULL;
    PURR_CHECK(declared);
    unity_sources_free(&s);
    make_project(scene, LINKS(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said));
    for (int i = 0; i < s.count; i++) PURR_CHECK(lacks(s.items[i].text, "NavMeshNames"));
    unity_sources_free(&s);
}

// A class whose code reaches its own object's NavMeshLink needs one there; and an agent whose Auto Traverse is off crosses by code
PURR_TEST(unity_links_a_class_needs)
{
    static const char needs[] =
        "{\"version\": 1, \"assembly\": \"Game\", \"identities\": [{\"name\": \"Thing\", \"class\": \"Thing\", "
        "\"file\": \"Assets/Thing.cs\", \"line\": 1, \"fields\": [], \"requires\": [\"Navigation.Link\"], \"methods\": [], \"commands\": []}], "
        "\"navigation_links\": true}\n";
    static const char *const scene[] = {OBJECT(11, "Bare") SIMULATED(11, 2), OBJECT(13, "Has") SIMULATED(13, 2) NAVLINK(13, 3, "0", ""), NULL};
    unity_sources s;
    static char said[32768];
    make_project(scene, needs);
    sys_remove(SCRATCH "/Assets/Island.prefab");
    sys_remove(SCRATCH "/Assets/Island.prefab.meta");
    PURR_CHECK(!bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Level.unity: error: Bare (\"Bare\") has Thing, which needs a NavMeshLink on the same object. Add a NavMeshLink to it\n"));
    PURR_CHECK(times(said, "error") == 1);
    unity_sources_free(&s);
    static const char *const leaper[] = {WALKED, OBJECT(11, "Leaper") AGENT(11, 2, "1", "  m_AutoTraverseOffMeshLink: 0\n"), OBJECT(12, "Plain") AGENT(12, 2, "1", "  m_AutoTraverseOffMeshLink: 1\n"), NULL};
    make_project(leaper, AGENTS(""));
    PURR_CHECK(bake_saying(&s, said, sizeof said) && !said[0]);
    PURR_CHECK(has(text_of(&s, "Assets/Level.unity"), "Navigation.Agent { crossesLinks = false };\n") && has(text_of(&s, "Assets/Level.unity"), "Navigation.Agent;\n"));
    unity_sources_free(&s);
    sys_remove_tree(SCRATCH);
}
