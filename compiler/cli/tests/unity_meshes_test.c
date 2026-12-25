// Unity's MeshCollider from the mesh the editor exported (unity_meshes.inc): what the bake
// writes of one it carries, a Convex one's hull on any body, what it says of each it leaves out and why, a player's
// build's error for a mesh not exported, a scene's meshes past their room, meshes kept in a scene or a prefab, and the
// meshes it lists for the editor to export.

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L // fileno, dup, utime's time_t
#endif
#include <math.h>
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

#define MESHES_SCRATCH PURR_UNITY_SCRATCH "_meshes"
#define EXPORTS MESHES_SCRATCH "/Library/Purr/meshes/"
#define CUBE_GUID "0000000000000000e000000000000000"
#define CUBE "{fileID: 10202, guid: " CUBE_GUID ", type: 0}"
// Models of the project's, each a .fbx with its .meta (no bytes of a model: the bake reads its export)
#define ROCK_GUID "5ee5000000000000000000000000000a"   // Not exported
#define BROKEN_GUID "5ee5000000000000000000000000000b" // Exported as no mesh is
#define OLD_GUID "5ee5000000000000000000000000000c"    // Exported before the model last changed
#define MANY_GUID "5ee5000000000000000000000000000d"   // A mesh of more points than a mesh can have
#define BIG_GUID "5ee5000000000000000000000000000e"    // 1,000,000 triangles: about 34 MiB cooked
#define CRATE_GUID "5ee5000000000000000000000000000f"  // A unit cube's eight corners
#define BALL_GUID "5ee50000000000000000000000000010"   // 400 points on a ball: more corners than a hull can keep
#define SPIKED_GUID "5ee50000000000000000000000000011" // A cube's corners, one of them no number
#define PEBBLE_GUID "5ee50000000000000000000000000012" // 60 points on a ball: a hull of 60 corners has 174 edges
#define BEAD_GUID "5ee50000000000000000000000000013"   // 40 points on a ball: 114 edges, which a hull keeps whole
#define MESH_OF(guid) "{fileID: 4300000, guid: " guid ", type: 3}"

// A root GameObject of the scene, `id` its number (its documents id00, id01, ...), scaled
#define SCALED(id, name, x, y, z) \
    "--- !u!1 &" #id "00\nGameObject:\n  m_Component:\n  - component: {fileID: " #id "01}\n  m_Name: " name "\n  m_IsActive: 1\n" \
    "--- !u!4 &" #id "01\nTransform:\n  m_GameObject: {fileID: " #id "00}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n" \
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: " x ", y: " y ", z: " z "}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
#define OBJECT(id, name) SCALED(id, name, "1", "1", "1")
#define COMPONENT(id, n, kind, values) "--- !u!999 &" #id "0" #n "\n" kind ":\n  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" values
#define MESH(id, n, values) COMPONENT(id, n, "MeshCollider", values)
#define SOLID(mesh) "  m_IsTrigger: 0\n  m_Convex: 0\n  m_Mesh: " mesh "\n"
#define CONVEX(mesh) "  m_IsTrigger: 0\n  m_Convex: 1\n  m_Mesh: " mesh "\n"
// (the match's body, the package's PurrRigidbody: a MonoBehaviour of its script)
#define TWIN(id, n, yaml, values) "--- !u!114 &" #id "0" #n "\n" yaml "  m_GameObject: {fileID: " #id "00}\n  m_Enabled: 1\n" values
#define BODY(id, n) TWIN(id, n, PURR_RIGIDBODY_YAML, "  m_Mass: 1\n  m_IsKinematic: 0\n")

static const char *const scene[] = {
    // Carried: the cube, scaled with a mirror; and two on one object, the second a part of its body
    SCALED(10, "Ground", "2", "1", "-3") MESH(10, 2, SOLID(CUBE)),
    OBJECT(11, "Twice") MESH(11, 2, SOLID(CUBE)) MESH(11, 3, SOLID(CUBE)),
    // Left out, each said
    OBJECT(12, "Flat") MESH(12, 2, CONVEX(CUBE)), // The test's cube is three points in a plane
    OBJECT(13, "Zone") MESH(13, 2, "  m_IsTrigger: 1\n  m_Convex: 0\n  m_Mesh: " CUBE "\n"),
    OBJECT(14, "Cart") TWIN(14, 2, PURR_RIGIDBODY_YAML, "  m_Mass: 1\n  m_IsKinematic: 1\n") MESH(14, 3, SOLID(CUBE)),
    OBJECT(15, "Meshless") MESH(15, 2, SOLID("{fileID: 0}")),
    OBJECT(16, "Built") MESH(16, 2, SOLID("{fileID: 2100000}")),
    OBJECT(17, "Missing") MESH(17, 2, SOLID(MESH_OF(ROCK_GUID))),
    OBJECT(18, "Broken") MESH(18, 2, SOLID(MESH_OF(BROKEN_GUID))),
    OBJECT(19, "Many") MESH(19, 2, SOLID(MESH_OF(MANY_GUID))),
    "--- !u!1 &2000\nGameObject:\n  m_Component:\n  - component: {fileID: 2001}\n  m_Name: Off\n  m_IsActive: 1\n"
    "--- !u!4 &2001\nTransform:\n  m_GameObject: {fileID: 2000}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
    "--- !u!999 &2002\nMeshCollider:\n  m_GameObject: {fileID: 2000}\n  m_Enabled: 0\n" SOLID(MESH_OF(ROCK_GUID)),
    // Carried, its export older than its model: said
    OBJECT(21, "Aged") MESH(21, 2, SOLID(MESH_OF(OLD_GUID))),
    NULL,
};

// Convex: a hull, on a body that falls, twice; a trigger with no body; two balls of points a hull can't keep all of
// and one it can; and a point no number
static const char *const convex[] = {
    SCALED(40, "Crate", "1", "2", "-1") BODY(40, 2) MESH(40, 3, CONVEX(MESH_OF(CRATE_GUID))) MESH(40, 4, CONVEX(MESH_OF(CRATE_GUID))),
    OBJECT(41, "Lid") MESH(41, 2, "  m_IsTrigger: 1\n  m_Convex: 1\n  m_Mesh: " MESH_OF(CRATE_GUID) "\n"),
    OBJECT(42, "Ball") BODY(42, 2) MESH(42, 3, CONVEX(MESH_OF(BALL_GUID))),
    OBJECT(43, "Spiked") MESH(43, 2, CONVEX(MESH_OF(SPIKED_GUID))),
    OBJECT(44, "Pebble") MESH(44, 2, CONVEX(MESH_OF(PEBBLE_GUID))),
    OBJECT(45, "Bead") MESH(45, 2, CONVEX(MESH_OF(BEAD_GUID))),
    NULL,
};

static void write_points(const char *guid, const float *xyz, uint32_t points);

// `count` points on a ball of radius 1: a spiral down it, each point a golden angle round from the last
static void write_ball(const char *guid, const int count)
{
    static float ball[3 * 400];
    for (int i = 0; i < count; i++) {
        const double y = 1 - 2 * (i + 0.5) / count, r = sqrt(1 - y * y), around = 2.399963229728653 * i;
        ball[3 * i] = (float)(r * cos(around));
        ball[3 * i + 1] = (float)y;
        ball[3 * i + 2] = (float)(r * sin(around));
    }
    write_points(guid, ball, (uint32_t)count);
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

static const char *text_of(const unity_sources *s, const char *path)
{
    for (int i = 0; i < s->count; i++) {
        if (strcmp(s->items[i].path, path) == 0) return s->items[i].text;
    }
    return NULL;
}

static void write_scene(const char *name, const char *guid, const char *const *parts)
{
    static const char head[] = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n";
    size_t size = sizeof head;
    for (int i = 0; parts[i]; i++) size += strlen(parts[i]);
    char *whole = malloc(size);
    if (!whole) abort();
    strcpy(whole, head);
    for (int i = 0; parts[i]; i++) strcat(whole, parts[i]);
    char path[512], meta[512];
    snprintf(path, sizeof path, MESHES_SCRATCH "/Assets/%s.unity", name);
    sys_write_text(path, whole);
    free(whole);
    snprintf(path, sizeof path, MESHES_SCRATCH "/Assets/%s.unity.meta", name);
    snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: %s\n", guid);
    sys_write_text(path, meta);
}

static void write_model(const char *name, const char *guid)
{
    char path[512], meta[512];
    snprintf(path, sizeof path, MESHES_SCRATCH "/Assets/%s.fbx", name);
    sys_write_text(path, "Kaydara FBX Binary");
    snprintf(path, sizeof path, MESHES_SCRATCH "/Assets/%s.fbx.meta", name);
    snprintf(meta, sizeof meta, "fileFormatVersion: 2\nguid: %s\n", guid);
    sys_write_text(path, meta);
}

// An export as the editor writes one: `points` points, all at the origin but the first
// three, and `triangles` triangles of those three; `head` in place of "PURRMESH"
static void write_export(const char *guid, const int64_t id, const char *head, const uint32_t points, const uint32_t triangles)
{
    const size_t size = 24 + 12 * (size_t)points + 12 * (size_t)triangles;
    uint8_t *bytes = calloc(1, size);
    if (!bytes) abort();
    memcpy(bytes, head, 8);
    const uint32_t words[4] = {1, points, 3 * triangles, 0};
    memcpy(bytes + 8, words, sizeof words);
    const float corner[9] = {0, 0, 0, 1, 0, 0, 0, 0, 1};
    memcpy(bytes + 24, corner, sizeof corner);
    int32_t *indices = (int32_t *)(void *)(bytes + 24 + 12 * (size_t)points);
    for (uint32_t i = 0; i < triangles; i++) {
        indices[3 * i] = 0;
        indices[3 * i + 1] = 2;
        indices[3 * i + 2] = 1;
    }
    char path[512];
    snprintf(path, sizeof path, EXPORTS "%s_%lld.mesh", guid, (long long)id);
    sys_write_file(path, (const char *)bytes, size);
    free(bytes);
}

// An export of these points and no triangles, which is all of a mesh a hull reads
static void write_points(const char *guid, const float *xyz, const uint32_t points)
{
    const size_t size = 24 + 12 * (size_t)points;
    uint8_t *bytes = calloc(1, size);
    if (!bytes) abort();
    memcpy(bytes, "PURRMESH", 8);
    const uint32_t words[4] = {1, points, 0, 0};
    memcpy(bytes + 8, words, sizeof words);
    memcpy(bytes + 24, xyz, 12 * (size_t)points);
    char path[512];
    snprintf(path, sizeof path, EXPORTS "%s_4300000.mesh", guid);
    sys_write_file(path, (const char *)bytes, size);
    free(bytes);
}

static bool bake_saying(unity_sources *s, char *said, const size_t capacity)
{
    static const unity_package box3d[] = {{PURR_BOX3D_PACKAGE, "Box3D"}};
    said[0] = '\0';
    FILE *capture = tmpfile();
    if (!capture) return false;
    fflush(stderr);
    const int saved = test_dup(test_fileno(stderr));
    test_dup2(test_fileno(capture), test_fileno(stderr));
    const bool read = unity_assets_read(MESHES_SCRATCH "/Assets", box3d, 1, s);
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

static void make_project(void)
{
    sys_remove_tree(MESHES_SCRATCH);
    sys_mkdirs(MESHES_SCRATCH "/Assets");
    sys_mkdirs(EXPORTS);
    write_scene("Meshes", "5ee5000000000000000000000000f001", scene);
    write_model("Rock", ROCK_GUID);
    write_model("Broken", BROKEN_GUID);
    write_model("Old", OLD_GUID);
    write_model("Many", MANY_GUID);
    write_export(CUBE_GUID, 10202, "PURRMESH", 8, 12);
    write_export(BROKEN_GUID, 4300000, "NOTAMESH", 3, 1);
    write_export(MANY_GUID, 4300000, "PURRMESH", 1048577, 1);
    write_export(OLD_GUID, 4300000, "PURRMESH", 3, 1);
    // ...exported an hour before its model was saved
    char path[512];
    snprintf(path, sizeof path, EXPORTS OLD_GUID "_4300000.mesh");
    const int64_t model = sys_mtime(MESHES_SCRATCH "/Assets/Old.fbx");
    struct test_utimbuf times = {(time_t)(model - 3600), (time_t)(model - 3600)};
    test_utime(path, &times);
}

// What the bake writes of each MeshCollider, and what it says of each it leaves out
PURR_TEST(unity_meshes_carried_and_left_out)
{
    make_project();
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_REQUIRE(bake_saying(&s, said, sizeof said));
    const char *text = text_of(&s, "Assets/Meshes.unity");
    // A static body of its own, its exported mesh scaled as Unity scales it, a mirror's sign and all
    PURR_CHECK(has(text, "        Box3D.Body { type = Box3D.BodyType.Static };\n"
                         "        Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" CUBE_GUID "_10202, scale = float3(2, 1, -3) };\n"));
    // Two on one object: the first its own, the second one more part of its body
    PURR_CHECK(has(text, "            Box3D.Part;\n            Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" CUBE_GUID "_10202 };\n"));
    PURR_CHECK(has(text, "entity MeshCollider_2 // Twice's second MeshCollider"));
    // The export older than its model is carried, and said
    PURR_CHECK(has(text, "Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" OLD_GUID "_4300000 };\n"));
    PURR_CHECK(has(said, "Aged (\"Aged\") has a MeshCollider whose mesh (a mesh of Assets/Old.fbx) was exported "
                         "before its model last changed, so the simulation uses the old one. Build in the editor to "
                         "update it"));
    // Each left out is no entity, and said with what to do
    PURR_CHECK(has(text, "        Box3D.Body { type = Box3D.BodyType.Kinematic, angularDamping = 0.05, mass = 1 };\n    }\n"));
    static const char *const out[] = {"entity Flat", "entity Zone", ("UnityEngine.Meshes.M_" ROCK_GUID), "entity Meshless", "entity Built", "entity Missing", "entity Broken", "entity Many",
                                      "entity Off"};
    for (size_t i = 0; i < sizeof out / sizeof out[0]; i++) PURR_CHECK(lacks(text, out[i]));
    PURR_CHECK(has(said, "Flat (\"Flat\") has a Convex MeshCollider whose mesh (Unity's Cube) is flat, so it's left "
                         "out of the simulation. Turn Convex off if it's static scenery, or give the mesh some depth"));
    PURR_CHECK(has(said, "Zone (\"Zone\") has a MeshCollider that is a trigger and isn't Convex, which Unity doesn't "
                         "support either, so it's left out of the simulation. Turn on Convex, or use a BoxCollider, "
                         "SphereCollider or CapsuleCollider"));
    PURR_CHECK(has(said, "Cart (\"Cart\") has a MeshCollider on a PurrRigidbody that isn't Convex, which only works "
                         "for static scenery, so it's left out of the simulation. Turn on Convex, or move it to an "
                         "object with no PurrRigidbody on it or above it"));
    PURR_CHECK(has(said, "Meshless (\"Meshless\") has a MeshCollider with no Mesh, so it's left out of the "
                         "simulation. Give it a mesh, or remove it"));
    PURR_CHECK(has(said, "Built (\"Built\") has a MeshCollider whose mesh (a mesh kept in Assets/Meshes.unity) the editor "
                         "hasn't exported yet"));
    PURR_CHECK(has(said, "Assets/Meshes.unity: warning: Missing (\"Missing\") has a MeshCollider whose mesh (a mesh "
                         "of Assets/Rock.fbx) the editor hasn't exported yet, so it's left out of this build. The "
                         "editor will export it and rebuild. If you use purr alone, build in the editor first"));
    PURR_CHECK(has(said, "Broken (\"Broken\") has a MeshCollider whose mesh (a mesh of Assets/Broken.fbx) purr can't read as "
                         "the editor exported it"));
    PURR_CHECK(has(said, "Many (\"Many\") has a MeshCollider whose mesh (a mesh of Assets/Many.fbx) has 1048577 "
                         "points and 1 triangles, over the limit of 1,048,576 each, so it's left out of the "
                         "simulation. Split it, or use a simpler collision mesh"));
    PURR_CHECK(lacks(said, "Ground") && lacks(said, "Twice") && lacks(said, "Off") && lacks(said, "error"));
    // The meshes the colliders have, as the game's assets, each once; and every mesh the bake read, for the editor
    const char *declared = text_of(&s, UNITY_MESHES_PATH);
    PURR_CHECK(has(declared, "namespace UnityEngine.Meshes\n{\n"
                             "    asset List<byte> M_" CUBE_GUID "_10202 = \"meshes/" CUBE_GUID "_10202.mesh\";\n"
                             "    asset List<byte> M_" OLD_GUID "_4300000 = \"meshes/" OLD_GUID "_4300000.mesh\";\n}\n"));
    PURR_CHECK(has(s.meshes, CUBE_GUID " 10202\n") && has(s.meshes, ROCK_GUID " 4300000\n")
               && has(s.meshes, BROKEN_GUID " 4300000\n") && has(s.meshes, MANY_GUID " 4300000\n")
               && has(s.meshes, OLD_GUID " 4300000\n"));
    unity_sources_free(&s);
}

// Convex: the package's HullCollider of the mesh's points on any body, as a box is; said where its hull is past
// Box3D's or its points are no hull's
PURR_TEST(unity_meshes_convex_is_a_hull_on_any_body)
{
    sys_remove_tree(MESHES_SCRATCH);
    sys_mkdirs(MESHES_SCRATCH "/Assets");
    sys_mkdirs(EXPORTS);
    write_scene("Convex", "5ee5000000000000000000000000f003", convex);
    write_model("Crate", CRATE_GUID);
    write_model("Ball", BALL_GUID);
    write_model("Spiked", SPIKED_GUID);
    float cube[24];
    for (int i = 0; i < 8; i++) {
        cube[3 * i] = i & 1 ? 0.5f : -0.5f;
        cube[3 * i + 1] = i & 2 ? 0.5f : -0.5f;
        cube[3 * i + 2] = i & 4 ? 0.5f : -0.5f;
    }
    write_points(CRATE_GUID, cube, 8);
    cube[7] = NAN;
    write_points(SPIKED_GUID, cube, 8);
    write_model("Pebble", PEBBLE_GUID);
    write_model("Bead", BEAD_GUID);
    write_ball(BALL_GUID, 400);
    write_ball(PEBBLE_GUID, 60);
    write_ball(BEAD_GUID, 40);
    unity_sources s;
    static char said[16384];
    unity_assets_set_meshes(false);
    PURR_REQUIRE(bake_saying(&s, said, sizeof said));
    const char *text = text_of(&s, "Assets/Convex.unity");
    // On the falling body, scaled with its mirror; the second its body's part
    PURR_CHECK(has(text, "        Box3D.HullCollider { baked = UnityEngine.Meshes.M_" CRATE_GUID "_4300000, scale = float3(1, 2, -1) };\n"));
    PURR_CHECK(has(text, "entity MeshCollider_2 // Crate's second MeshCollider"));
    PURR_CHECK(has(text, "            Box3D.Part;\n            Box3D.HullCollider { baked = UnityEngine.Meshes.M_" CRATE_GUID "_4300000"));
    // A trigger: a sensor of a static body
    PURR_CHECK(has(text, "Box3D.HullCollider { baked = UnityEngine.Meshes.M_" CRATE_GUID "_4300000, sensor = true };\n"));
    // The balls are carried, and said where Box3D's hull, which the bake builds, keeps fewer corners than they have:
    // the one of 60 points too, which no count of corners short of the hull's would say
    PURR_CHECK(has(text, "Box3D.HullCollider { baked = UnityEngine.Meshes.M_" BALL_GUID "_4300000 };\n"));
    PURR_CHECK(has(said, "Ball (\"Ball\") has a Convex MeshCollider whose mesh (a mesh of Assets/Ball.fbx, 400 "
                         "points) needs a hull over the limit of 128 corners, 128 faces and 128 edges, so only the "));
    PURR_CHECK(has(said, " outermost corners are kept, and the hull is a little smaller than Unity's. Use a simpler "
                         "collision mesh (44 points or fewer always fits)"));
    PURR_CHECK(has(text, "Box3D.HullCollider { baked = UnityEngine.Meshes.M_" PEBBLE_GUID "_4300000 };\n"));
    PURR_CHECK(has(said, "Pebble (\"Pebble\") has a Convex MeshCollider whose mesh (a mesh of Assets/Pebble.fbx, 60 "
                         "points) needs a hull over the limit of 128 corners, 128 faces and 128 edges"));
    PURR_CHECK(has(text, "Box3D.HullCollider { baked = UnityEngine.Meshes.M_" BEAD_GUID "_4300000 };\n") && lacks(said, "Bead"));
    // A point no number: left out, and said
    PURR_CHECK(lacks(text, "entity Spiked") && lacks(text, SPIKED_GUID));
    PURR_CHECK(has(said, "Spiked (\"Spiked\") has a Convex MeshCollider whose mesh (a mesh of Assets/Spiked.fbx) has "
                         "an invalid point, or one over 1,000 km from its body, so it's left out of the simulation. "
                         "Fix the model's points"));
    PURR_CHECK(lacks(said, "Crate") && lacks(said, "Lid") && lacks(said, "and no collider"));
    PURR_CHECK(has(text_of(&s, UNITY_MESHES_PATH), "    asset List<byte> M_" BALL_GUID "_4300000 = "));
    unity_sources_free(&s);
}

// A player's build has every mesh it carries exported: one that isn't is an error, with what to do
PURR_TEST(unity_meshes_a_players_build_has_them_exported)
{
    make_project();
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(true);
    const bool read = bake_saying(&s, said, sizeof said);
    unity_assets_set_meshes(false);
    PURR_CHECK(!read);
    PURR_CHECK(has(said, "Assets/Meshes.unity: error: Missing (\"Missing\") has a MeshCollider whose mesh (a mesh of "
                         "Assets/Rock.fbx) the editor hasn't exported. Build the game in the editor, then build the "
                         "player again (on a build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)\n"));
    PURR_CHECK(has(said, "Assets/Meshes.unity: error: Broken (\"Broken\") has a MeshCollider whose mesh"));
    unity_sources_free(&s);
}

// `text` with each IDID in it as the first of `number` and each SIZE as the second
static void put_numbers(char *to, const size_t capacity, const char *text, char number[2][8])
{
    size_t n = 0;
    while (*text && n + 9 < capacity) {
        const int which = !strncmp(text, "IDID", 4) ? 0 : !strncmp(text, "SIZE", 4) ? 1 : -1;
        if (which < 0) {
            to[n++] = *text++;
            continue;
        }
        n += (size_t)snprintf(to + n, capacity - n, "%s", number[which]);
        text += 4;
    }
    to[n] = '\0';
}

// A scene whose meshes pass their room together is said, each place of a mesh cooked apart counted once
PURR_TEST(unity_meshes_past_their_room_together)
{
    sys_remove_tree(MESHES_SCRATCH);
    sys_mkdirs(MESHES_SCRATCH "/Assets");
    sys_mkdirs(EXPORTS);
    // Thirty places of one big mesh, each cooked apart: about 1030 MiB together, past the 1024 a match can have. And the
    // same mesh where one already is, which takes nothing more
    enum { PLACES = 30 };
    static char objects[PLACES + 1][2048];
    const char *crowded[PLACES + 2] = {0};
    for (int i = 0; i <= PLACES; i++) {
        char number[2][8];
        snprintf(number[0], sizeof number[0], "%d", 100 + i);
        snprintf(number[1], sizeof number[1], "%d", i < PLACES ? i + 1 : PLACES);
        put_numbers(objects[i], sizeof objects[i], SCALED(IDID, "Big", "SIZE", "1", "1") MESH(IDID, 2, SOLID(MESH_OF(BIG_GUID))), number);
        crowded[i] = objects[i];
    }
    write_scene("Crowded", "5ee5000000000000000000000000f002", crowded);
    write_model("Big", BIG_GUID);
    write_export(BIG_GUID, 4300000, "PURRMESH", 3, 1000000);
    unity_sources s;
    static char said[8192];
    PURR_REQUIRE(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(said, "Assets/Crowded.unity: warning: its MeshColliders and TerrainColliders need about 1030.0 MiB, "
                         "over the 1024 MiB limit, so some will have no shape. Use simpler collision meshes or lower "
                         "Heightmap Resolutions, or split the scene"));
    PURR_CHECK(has(text_of(&s, "Assets/Crowded.unity"), "scale = float3(30, 1, 1)"));
    unity_sources_free(&s);
}

// ---------------------------------------------------------------------------
// A mesh kept in the scene or prefab file itself (as ProBuilder keeps its): a reference of the file's own, `{fileID: N}`
// with no guid, which the editor exports as the file's guid and the mesh's fileID, and the bake reads as a model's

#define KEPT_SCENE "5ee5000000000000000000000000f005"  // Kept.unity
#define SHELF_PREFAB "5ee5000000000000000000000000f006" // Shelf.prefab, its mesh kept in it
#define KEPT(id) "{fileID: " #id "}"
#define KEPT_MESH(id, name) "--- !u!43 &" #id "\nMesh:\n  m_Name: " name "\n  serializedVersion: 11\n"

// The prefab: an object whose MeshCollider's mesh is kept in the prefab's file, 4300010
static const char shelf_prefab[] =
    "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
    "--- !u!1 &7000\nGameObject:\n  m_Component:\n  - component: {fileID: 7001}\n  - component: {fileID: 7002}\n"
    "  m_Name: Shelf\n  m_IsActive: 1\n"
    "--- !u!4 &7001\nTransform:\n  m_GameObject: {fileID: 7000}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
    "--- !u!64 &7002\nMeshCollider:\n  m_GameObject: {fileID: 7000}\n  m_Enabled: 1\n" SOLID(KEPT(4300010))
    KEPT_MESH(4300010, "Shelf");

// The scene: a floor and a falling Convex box whose meshes are kept in the scene, one not exported yet; an instance of
// the prefab, its mesh the prefab's; and one whose MeshCollider the instance gives a mesh kept in the scene
static const char *const kept[] = {
    OBJECT(60, "Floor") MESH(60, 2, SOLID(KEPT(4300001))),
    OBJECT(61, "Box") BODY(61, 2) MESH(61, 3, CONVEX(KEPT(4300002))),
    OBJECT(62, "Unsaved") MESH(62, 2, SOLID(KEPT(4300003))),
    KEPT_MESH(4300001, "Floor") KEPT_MESH(4300002, "Box") KEPT_MESH(4300003, "Unsaved") KEPT_MESH(4300004, "Swapped"),
    "--- !u!1001 &800\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
    "    - target: {fileID: 7000, guid: " SHELF_PREFAB ", type: 3}\n      propertyPath: m_Name\n      value: Stand\n"
    "      objectReference: {fileID: 0}\n"
    "    - target: {fileID: 7001, guid: " SHELF_PREFAB ", type: 3}\n      propertyPath: m_LocalPosition.x\n      value: 5\n"
    "      objectReference: {fileID: 0}\n"
    "    m_RemovedComponents: []\n"
    "  m_SourcePrefab: {fileID: 100100000, guid: " SHELF_PREFAB ", type: 3}\n"
    "--- !u!1001 &900\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n"
    "    - target: {fileID: 7000, guid: " SHELF_PREFAB ", type: 3}\n      propertyPath: m_Name\n      value: Swapped\n"
    "      objectReference: {fileID: 0}\n"
    "    - target: {fileID: 7002, guid: " SHELF_PREFAB ", type: 3}\n      propertyPath: m_Mesh\n      value:\n"
    "      objectReference: {fileID: 4300004}\n"
    "    m_RemovedComponents: []\n"
    "  m_SourcePrefab: {fileID: 100100000, guid: " SHELF_PREFAB ", type: 3}\n",
    NULL,
};

// The project of kept meshes: the scene and the prefab, and the exports of every mesh but the scene's Unsaved
static void make_kept(void)
{
    sys_remove_tree(MESHES_SCRATCH);
    sys_mkdirs(MESHES_SCRATCH "/Assets");
    sys_mkdirs(EXPORTS);
    write_scene("Kept", KEPT_SCENE, kept);
    sys_write_text(MESHES_SCRATCH "/Assets/Shelf.prefab", shelf_prefab);
    sys_write_text(MESHES_SCRATCH "/Assets/Shelf.prefab.meta", "fileFormatVersion: 2\nguid: " SHELF_PREFAB "\n");
    float cube[24];
    for (int i = 0; i < 8; i++) {
        cube[3 * i] = i & 1 ? 0.5f : -0.5f;
        cube[3 * i + 1] = i & 2 ? 0.5f : -0.5f;
        cube[3 * i + 2] = i & 4 ? 0.5f : -0.5f;
    }
    write_export(KEPT_SCENE, 4300001, "PURRMESH", 3, 1);
    write_export(KEPT_SCENE, 4300004, "PURRMESH", 3, 1);
    write_export(SHELF_PREFAB, 4300010, "PURRMESH", 3, 1);
    // The box's: a cube's eight corners, which its hull is of
    const size_t size = 24 + sizeof cube;
    uint8_t bytes[24 + sizeof cube];
    memcpy(bytes, "PURRMESH", 8);
    const uint32_t words[4] = {1, 8, 0, 0};
    memcpy(bytes + 8, words, sizeof words);
    memcpy(bytes + 24, cube, sizeof cube);
    sys_write_file(EXPORTS KEPT_SCENE "_4300002.mesh", (const char *)bytes, size);
}

// A mesh kept in a scene or a prefab is carried as a model's is: on the scene's floor, the Convex box's hull, the
// prefab's own, its instance in the scene as the prefab has it, and one an instance gives a mesh of the scene's, each
// named by its file's guid and the mesh's fileID; one not exported yet is said as a model's is, naming its file; and
// each is listed for the editor to export
PURR_TEST(unity_meshes_kept_in_their_scene_or_prefab)
{
    make_kept();
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_REQUIRE(bake_saying(&s, said, sizeof said));
    const char *text = text_of(&s, "Assets/Kept.unity");
    const char *prefab = text_of(&s, "Assets/Shelf.prefab");
    PURR_CHECK(has(text, "        Box3D.Body { type = Box3D.BodyType.Static };\n"
                         "        Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" KEPT_SCENE "_4300001 };\n"));
    PURR_CHECK(has(text, "        Box3D.HullCollider { baked = UnityEngine.Meshes.M_" KEPT_SCENE "_4300002 };\n"));
    PURR_CHECK(has(prefab, "Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" SHELF_PREFAB "_4300010 };\n"));
    PURR_CHECK(has(text, "Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" SHELF_PREFAB "_4300010 };\n"));
    PURR_CHECK(has(text, "Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" KEPT_SCENE "_4300004 };\n"));
    PURR_CHECK(lacks(text, "entity Unsaved") && lacks(text, KEPT_SCENE "_4300003"));
    PURR_CHECK(has(said, "Assets/Kept.unity: warning: Unsaved (\"Unsaved\") has a MeshCollider whose mesh (a mesh "
                         "kept in Assets/Kept.unity) the editor hasn't exported yet, so it's left out of this build. "
                         "The editor will export it and rebuild. If you use purr alone, build in the editor first"));
    PURR_CHECK(lacks(said, "saved inside the scene or prefab") && lacks(said, "Floor") && lacks(said, "Box")
               && lacks(said, "Stand") && lacks(said, "Swapped") && lacks(said, "Shelf"));
    const char *declared = text_of(&s, UNITY_MESHES_PATH);
    PURR_CHECK(has(declared, "    asset List<byte> M_" KEPT_SCENE "_4300001 = \"meshes/" KEPT_SCENE "_4300001.mesh\";\n"));
    PURR_CHECK(has(declared, "    asset List<byte> M_" KEPT_SCENE "_4300002 = \"meshes/" KEPT_SCENE "_4300002.mesh\";\n"));
    PURR_CHECK(has(declared, "    asset List<byte> M_" KEPT_SCENE "_4300004 = \"meshes/" KEPT_SCENE "_4300004.mesh\";\n"));
    PURR_CHECK(has(declared, "    asset List<byte> M_" SHELF_PREFAB "_4300010 = \"meshes/" SHELF_PREFAB "_4300010.mesh\";\n"));
    PURR_CHECK(has(s.meshes, KEPT_SCENE " 4300001\n") && has(s.meshes, KEPT_SCENE " 4300002\n")
               && has(s.meshes, KEPT_SCENE " 4300003\n") && has(s.meshes, KEPT_SCENE " 4300004\n")
               && has(s.meshes, SHELF_PREFAB " 4300010\n"));
    unity_sources_free(&s);
}

// A kept mesh's export older than its file (the scene saved since) is carried as it was and said; in a player's build,
// one not exported is an error, as a model's is
PURR_TEST(unity_meshes_kept_stale_and_in_a_players_build)
{
    make_kept();
    // The floor's export an hour before the scene was saved
    const int64_t scene_saved = sys_mtime(MESHES_SCRATCH "/Assets/Kept.unity");
    struct test_utimbuf times = {(time_t)(scene_saved - 3600), (time_t)(scene_saved - 3600)};
    test_utime(EXPORTS KEPT_SCENE "_4300001.mesh", &times);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_REQUIRE(bake_saying(&s, said, sizeof said));
    PURR_CHECK(has(text_of(&s, "Assets/Kept.unity"), "Box3D.MeshCollider { baked = UnityEngine.Meshes.M_" KEPT_SCENE "_4300001 };\n"));
    PURR_CHECK(has(said, "Assets/Kept.unity: warning: Floor (\"Floor\") has a MeshCollider whose mesh (a mesh kept in "
                         "Assets/Kept.unity) was exported before its file was last saved, so the simulation uses the "
                         "old one. Build in the editor to update it"));
    unity_sources_free(&s);
    unity_assets_set_meshes(true);
    const bool read = bake_saying(&s, said, sizeof said);
    unity_assets_set_meshes(false);
    PURR_CHECK(!read);
    PURR_CHECK(has(said, "Assets/Kept.unity: error: Unsaved (\"Unsaved\") has a MeshCollider whose mesh (a mesh kept "
                         "in Assets/Kept.unity) the editor hasn't exported. Build the game in the editor, then build "
                         "the player again (on a build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)"));
    PURR_CHECK(lacks(said, "Floor (\"Floor\") has a MeshCollider whose mesh (a mesh kept in Assets/Kept.unity) the editor"));
    unity_sources_free(&s);
}

// ---------------------------------------------------------------------------
// TerrainCollider: the package's HeightFieldCollider of the terrain the editor exported

#define HILL_GUID "7e550000000000000000000000000001"  // Exported: 9 by 9 heights, a hole
#define GROVE_GUID "7e550000000000000000000000000002" // Exported, with three trees that have a collider
#define WORN_GUID "7e550000000000000000000000000003"  // Exported before its TerrainData last changed
#define FAR_GUID "7e550000000000000000000000000004"   // Not exported
#define VAST_GUID "7e550000000000000000000000000005"  // 4097 by 4097 heights
#define TERRAIN_OF(guid) "{fileID: 15600000, guid: " guid ", type: 2}"
#define TERRAIN(id, n, values) COMPONENT(id, n, "TerrainCollider", values)
#define GROUND(data) "  m_IsTrigger: 0\n  m_TerrainData: " data "\n  m_EnableTreeColliders: 1\n"

static const char *const terrains[] = {
    // Carried, unscaled whatever its object's scale, as Unity's is
    SCALED(50, "Hill", "2", "3", "2") TERRAIN(50, 2, GROUND(TERRAIN_OF(HILL_GUID))),
    OBJECT(51, "Grove") TERRAIN(51, 2, GROUND(TERRAIN_OF(GROVE_GUID))),
    OBJECT(52, "Worn") TERRAIN(52, 2, GROUND(TERRAIN_OF(WORN_GUID))),
    // Left out, each said
    OBJECT(53, "Bare") TERRAIN(53, 2, GROUND("{fileID: 0}")),
    OBJECT(54, "Inline") TERRAIN(54, 2, GROUND("{fileID: 1560001}")),
    OBJECT(55, "Zone") TERRAIN(55, 2, "  m_IsTrigger: 1\n  m_TerrainData: " TERRAIN_OF(HILL_GUID) "\n"),
    OBJECT(56, "Raft") BODY(56, 2) TERRAIN(56, 3, GROUND(TERRAIN_OF(HILL_GUID))),
    "--- !u!1 &5700\nGameObject:\n  m_Component:\n  - component: {fileID: 5701}\n  m_Name: Tilted\n  m_IsActive: 1\n"
    "--- !u!4 &5701\nTransform:\n  m_GameObject: {fileID: 5700}\n  m_LocalRotation: {x: 0, y: 0.38268343, z: 0, w: 0.9238795}\n"
    "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
    TERRAIN(57, 2, GROUND(TERRAIN_OF(HILL_GUID))),
    OBJECT(58, "Far") TERRAIN(58, 2, GROUND(TERRAIN_OF(FAR_GUID))),
    OBJECT(59, "Vast") TERRAIN(59, 2, GROUND(TERRAIN_OF(VAST_GUID))),
    NULL,
};

static void write_terrain_data(const char *name, const char *guid)
{
    char path[512], text[512];
    snprintf(path, sizeof path, MESHES_SCRATCH "/Assets/%s.asset", name);
    snprintf(text, sizeof text, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!156 &15600000\nTerrainData:\n  m_Name: %s\n", name);
    sys_write_text(path, text);
    snprintf(path, sizeof path, MESHES_SCRATCH "/Assets/%s.asset.meta", name);
    snprintf(text, sizeof text, "fileFormatVersion: 2\nguid: %s\n", guid);
    sys_write_text(path, text);
}

// A terrain as the editor exports one: `columns` by `rows` heights, all 0, a hole in the first cell where `holes`; and
// beside it its line and the count of its trees that have a collider
static void write_terrain(const char *guid, const uint32_t columns, const uint32_t rows, const bool holes, const uint32_t trees)
{
    const uint32_t cells = holes ? (columns - 1) * (rows - 1) : 0;
    const size_t size = 36 + 4 * (size_t)columns * rows + cells;
    char path[512];
    snprintf(path, sizeof path, EXPORTS "%s_15600000.terrain", guid);
    FILE *f = fopen(path, "wb");
    if (!f) abort();
    const uint32_t words[4] = {1, columns, rows, cells};
    const float grid[3] = {1, 4, 1};
    fwrite("PURRTERR", 1, 8, f);
    fwrite(words, sizeof words, 1, f);
    fwrite(grid, sizeof grid, 1, f);
    // The rest is 0, but for the last byte: the first cell's hole where it has them
    fseek(f, (long)(size - 1), SEEK_SET);
    fputc(holes && cells == 1 ? 1 : 0, f);
    fclose(f);
    snprintf(path, sizeof path, EXPORTS "%s_15600000.txt", guid);
    char said[128];
    snprintf(said, sizeof said, "PURRTERR 1 0123456789abcdef0123456789abcdef\ntrees %u\n", trees);
    sys_write_text(path, said);
}

// What the bake writes of each TerrainCollider, and what it says of each it leaves out or carries short of Unity's
PURR_TEST(unity_meshes_a_terrain_is_a_height_field)
{
    sys_remove_tree(MESHES_SCRATCH);
    sys_mkdirs(MESHES_SCRATCH "/Assets");
    sys_mkdirs(EXPORTS);
    write_scene("Terrains", "5ee5000000000000000000000000f004", terrains);
    write_terrain_data("Hill", HILL_GUID);
    write_terrain_data("Grove", GROVE_GUID);
    write_terrain_data("Worn", WORN_GUID);
    write_terrain_data("Far", FAR_GUID);
    write_terrain_data("Vast", VAST_GUID);
    write_terrain(HILL_GUID, 9, 9, true, 0);
    write_terrain(GROVE_GUID, 2, 2, false, 3);
    write_terrain(WORN_GUID, 2, 2, false, 0);
    write_terrain(VAST_GUID, 4097, 4097, false, 0);
    // ...the worn one exported an hour before its TerrainData was saved
    const int64_t data = sys_mtime(MESHES_SCRATCH "/Assets/Worn.asset");
    struct test_utimbuf times = {(time_t)(data - 3600), (time_t)(data - 3600)};
    test_utime(EXPORTS WORN_GUID "_15600000.terrain", &times);
    unity_sources s;
    static char said[32768];
    unity_assets_set_meshes(false);
    PURR_REQUIRE(bake_saying(&s, said, sizeof said));
    const char *text = text_of(&s, "Assets/Terrains.unity");
    // A static body of its own, the export's grid unscaled
    PURR_CHECK(has(text, "        Box3D.Body { type = Box3D.BodyType.Static };\n"
                         "        Box3D.HeightFieldCollider { baked = UnityEngine.Meshes.T_" HILL_GUID "_15600000 };\n"));
    PURR_CHECK(has(text, "Box3D.HeightFieldCollider { baked = UnityEngine.Meshes.T_" GROVE_GUID "_15600000 };\n"));
    PURR_CHECK(has(text, "Box3D.HeightFieldCollider { baked = UnityEngine.Meshes.T_" WORN_GUID "_15600000 };\n"));
    PURR_CHECK(lacks(said, "Hill") && lacks(said, "error"));
    PURR_CHECK(has(said, "Grove (\"Grove\") has a TerrainCollider whose terrain (Assets/Grove.asset) has 3 trees with "
                         "a collider, which isn't supported yet, so only the ground is simulated. Place trees that "
                         "should collide as separate objects with colliders, or turn off Enable Tree Colliders"));
    PURR_CHECK(has(said, "Worn (\"Worn\") has a TerrainCollider whose terrain (Assets/Worn.asset) was exported before "
                         "it last changed, so the simulation uses the old one. Build in the editor to update it"));
    // Each left out is no entity, and said with what to do
    static const char *const out[] = {"entity Bare", "entity Inline", "entity Zone", "entity Tilted", "entity Far", "entity Vast",
                                      FAR_GUID, VAST_GUID};
    for (size_t i = 0; i < sizeof out / sizeof out[0]; i++) PURR_CHECK(lacks(text, out[i]));
    PURR_CHECK(has(said, "Bare (\"Bare\") has a TerrainCollider with no Terrain Data, so it's left out of the "
                         "simulation. Give it the terrain's Terrain Data, or remove it"));
    PURR_CHECK(has(said, "Inline (\"Inline\") has a TerrainCollider whose Terrain Data is saved inside the scene or "
                         "prefab"));
    PURR_CHECK(has(said, "Zone (\"Zone\") has a TerrainCollider that is a trigger, which Unity doesn't support "
                         "either, so it's left out of the simulation. Turn Is Trigger off, or use a BoxCollider"));
    PURR_CHECK(has(said, "Raft (\"Raft\") has a TerrainCollider on a PurrRigidbody"));
    PURR_CHECK(has(said, "Tilted (\"Tilted\") has a TerrainCollider on a rotated object, which Unity doesn't support "
                         "either, so it's left out of the simulation. Set the rotation of the object and those above "
                         "it to 0"));
    PURR_CHECK(has(said, "Far (\"Far\") has a TerrainCollider whose terrain (Assets/Far.asset) the editor hasn't exported yet"));
    PURR_CHECK(has(said, "Vast (\"Vast\") has a TerrainCollider whose terrain (Assets/Vast.asset) has 4097 by 4097 "
                         "heights, over the limit of 2049 by 2049, so it's left out of the simulation. Lower its "
                         "Heightmap Resolution to 2049\n"));
    // The terrains the colliders have, as the game's assets; and every one the bake read, for the editor, as terrains
    const char *declared = text_of(&s, UNITY_MESHES_PATH);
    PURR_CHECK(has(declared, "    asset List<byte> T_" HILL_GUID "_15600000 = \"meshes/" HILL_GUID "_15600000.terrain\";\n"));
    PURR_CHECK(lacks(declared, FAR_GUID) && lacks(declared, VAST_GUID));
    PURR_CHECK(has(s.meshes, HILL_GUID " 15600000 terrain\n") && has(s.meshes, FAR_GUID " 15600000 terrain\n")
               && has(s.meshes, VAST_GUID " 15600000 terrain\n") && lacks(s.meshes, GROVE_GUID " 15600000\n"));
    unity_sources_free(&s);
    // A player's build: one not exported is an error
    unity_assets_set_meshes(true);
    const bool read = bake_saying(&s, said, sizeof said);
    unity_assets_set_meshes(false);
    PURR_CHECK(!read);
    PURR_CHECK(has(said, "Assets/Terrains.unity: error: Far (\"Far\") has a TerrainCollider whose terrain "
                         "(Assets/Far.asset) the editor hasn't exported. Build the game in the editor, then build the "
                         "player again (on a build server, first run the editor with -executeMethod "
                         "PurrNet.Cheetah.Editor.PurrBuild.Batch)"));
    unity_sources_free(&s);
}

// The build's stamp of the editor's exports (unity_meshes_stamp, which purr's build holds a game to): a mesh's, a
// terrain's and a tilemap's or composite's export each makes it another, made or written again, so the build the editor
// asks for after it exported one bakes it, where a stamp that didn't move would say nothing changed
PURR_TEST(unity_meshes_stamp_has_every_export)
{
    sys_remove_tree(MESHES_SCRATCH);
    sys_mkdirs(MESHES_SCRATCH "/Assets");
    sys_mkdirs(EXPORTS);
    static const char *const exports[] = {EXPORTS CUBE_GUID "_10202.mesh", EXPORTS HILL_GUID "_15600000.terrain",
                                          EXPORTS "5ee5000000000000000000000000f004_102.shapes2d",
                                          EXPORTS KEPT_SCENE "_4300001.mesh"};
    for (size_t i = 0; i < sizeof exports / sizeof exports[0]; i++) {
        const unsigned long long before = unity_meshes_stamp(MESHES_SCRATCH "/Assets");
        sys_write_text(exports[i], "made");
        const unsigned long long made = unity_meshes_stamp(MESHES_SCRATCH "/Assets");
        if (made == before) printf("    the stamp didn't move for %s made\n", exports[i]);
        PURR_CHECK(made != before);
        // ...and written again, an hour on
        const int64_t now = sys_mtime(exports[i]);
        struct test_utimbuf times = {(time_t)(now + 3600), (time_t)(now + 3600)};
        test_utime(exports[i], &times);
        const unsigned long long again = unity_meshes_stamp(MESHES_SCRATCH "/Assets");
        if (again == made) printf("    the stamp didn't move for %s written again\n", exports[i]);
        PURR_CHECK(again != made);
    }
}
