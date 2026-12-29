// A level of repeated simulated prefabs. Time the bake alone, without clang or Unity's import.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr_test.h"
#include "purr/time.h"
#include "sys.h"
#include "unity_assets.h"

#define LEVEL PURR_UNITY_SCRATCH "_instances"
#define ASSETS LEVEL "/Assets"
#define BARRIER "a0123456789abcdef0123456789abcde"
#define HEADER "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"

PURR_TEST(unity_scene_repeated_prefab_roots)
{
    const char *asked = sys_env("PURR_BENCH_INSTANCES");
    const int count = asked ? atoi(asked) : 128;
    PURR_REQUIRE(count >= 4 && count <= 100000);
    sys_remove_tree(LEVEL);
    PURR_REQUIRE(sys_mkdirs(ASSETS));
    PURR_REQUIRE(sys_write_text(ASSETS "/Barrier.prefab.meta", "fileFormatVersion: 2\nguid: " BARRIER "\n"));
    PURR_REQUIRE(sys_write_text(ASSETS "/Track.unity.meta", "fileFormatVersion: 2\nguid: b0123456789abcdef0123456789abcde\n"));
    PURR_REQUIRE(sys_write_text(ASSETS "/Barrier.prefab", HEADER
        "--- !u!1 &1\nGameObject:\n  m_Name: Barrier\n"
        "--- !u!4 &2\nTransform:\n  m_GameObject: {fileID: 1}\n  m_Children: []\n"
        "--- !u!114 &3\nMonoBehaviour:\n  m_GameObject: {fileID: 1}\n"
        "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n"
        "  components:\n  - type: Part\n    values: length = 2\n  references: []\n"));

    // Scene order differs from file order. A literal Barrier_2 takes the next generated name.
    // The last instance isn't listed, and the same root appears twice.
    const size_t size = 2048 + (size_t)count * 512;
    char *scene = malloc(size);
    PURR_REQUIRE(scene);
    char *at = scene, *const end = scene + size;
    at += snprintf(at, (size_t)(end - at), "%s", HEADER);
    for (int i = 0; i < count; i++) {
        at += snprintf(at, (size_t)(end - at), "--- !u!1001 &%d\nPrefabInstance:\n  m_Modification:\n    m_TransformParent: {fileID: 0}\n", 100 + i);
        if (i == 1) at += snprintf(at, (size_t)(end - at), "    m_Modifications:\n    - target: {fileID: 1, guid: " BARRIER ", type: 3}\n"
                                     "      propertyPath: m_Name\n      value: Barrier_2\n      objectReference: {fileID: 0}\n");
        at += snprintf(at, (size_t)(end - at), "  m_SourcePrefab: {fileID: 100100000, guid: " BARRIER ", type: 3}\n");
    }
    at += snprintf(at, (size_t)(end - at), "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_Roots:\n  - {fileID: 101}\n");
    for (int i = 0; i < count - 1; i++) at += snprintf(at, (size_t)(end - at), "  - {fileID: %d}\n", 100 + i);
    PURR_REQUIRE(sys_write_text(ASSETS "/Track.unity", scene));
    free(scene);

    unity_sources s;
    const uint64_t start = purr_time_now_ns();
    PURR_REQUIRE(unity_assets_read(ASSETS, NULL, 0, &s));
    printf("[measured] Unity bake of %d simulated prefab instances: %.2f ms\n", count, (double)(purr_time_now_ns() - start) / 1e6);
    PURR_REQUIRE(s.count == 3 && s.map);
    PURR_CHECK(strstr(s.map, "\"nodes\": [\"\", \"Barrier_2\", \"Barrier\", \"Barrier#1\""));
    char last[128];
    snprintf(last, sizeof last, "\"Barrier#%d\"]", count - 2);
    PURR_CHECK(strstr(s.map, last));
    const char *track = s.items[2].text;
    PURR_REQUIRE(track && strstr(track, "entity Barrier_3 // Barrier\n"));
    snprintf(last, sizeof last, "entity Barrier_%d // Barrier\n", count);
    PURR_CHECK(strstr(track, last));
    unity_sources_free(&s);
    sys_remove_tree(LEVEL);
}
