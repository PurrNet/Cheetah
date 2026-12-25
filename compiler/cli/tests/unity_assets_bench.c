// Repeatable benchmark for purr unity's native asset scan (unity_assets_stamp,
// unity_physics_packages, unity_assets_read) on large Unity projects:
//   1. unrelated-large: thousands of non-simulated metas, prefabs, scenes, and
//      assets with no Cheetah code and no colliders (first-install scenario).
//   2. colliders-large: large existing project with Unity colliders, scenes,
//      prefab instances, and modifications (expansion, YAML, and memory residency).
//   3. deep-prefabs: 120-deep unrelated prefab chain plus a 3,000-object scene
//      (recursion depth, resident memory in relevant(), and large-scene expansion).
// ...and of finding the packages the game's code names (packages_resolve_project), walking the folder (`names`) and
// from the list of the game's files a build has already (`listed`).
//
// Usage:
//   purr_cli_unity_assets_bench [--work <dir>] [--scenario <all|unrelated-large|colliders-large|deep-prefabs>]

#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include <inttypes.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#include <time.h>
#endif

#include "folders.h"
#include "packages.h"
#include "sys.h"
#include "unity_assets.h"

static double now_ms(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq;
    if (!freq.QuadPart) QueryPerformanceFrequency(&freq);
    LARGE_INTEGER t;
    QueryPerformanceCounter(&t);
    return (double)t.QuadPart * 1000.0 / (double)freq.QuadPart;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1e6;
#endif
}

static double current_rss_mb(void)
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc)) return (double)pmc.WorkingSetSize / (1024.0 * 1024.0);
    return 0.0;
#else
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0) return 0.0;
#ifdef __APPLE__
    return (double)ru.ru_maxrss / (1024.0 * 1024.0);
#else
    return (double)ru.ru_maxrss / 1024.0;
#endif
#endif
}

static double peak_rss_mb(void)
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof pmc))
        return (double)pmc.PeakWorkingSetSize / (1024.0 * 1024.0);
    return 0.0;
#else
    return current_rss_mb();
#endif
}

static void make_guid(char out[33], const uint32_t kind, const uint32_t index)
{
    snprintf(out, 33, "%08x000040008000%012x", kind, index);
}

static uint64_t fnv1a(uint64_t h, const void *data, const size_t n)
{
    const uint8_t *b = data;
    for (size_t i = 0; i < n; i++) h = (h ^ b[i]) * 0x100000001B3ull;
    return h;
}

static uint64_t sources_hash(const unity_sources *s)
{
    uint64_t h = 0xCBF29CE484222325ull;
    for (int i = 0; i < s->count; i++) {
        if (s->items[i].path) h = fnv1a(h, s->items[i].path, strlen(s->items[i].path));
        if (s->items[i].text) h = fnv1a(h, s->items[i].text, strlen(s->items[i].text));
    }
    if (s->map) h = fnv1a(h, s->map, strlen(s->map));
    return h;
}

static void write_file_checked(const char *path, const char *data, const size_t n)
{
    if (!sys_write_file(path, data, n)) {
        fprintf(stderr, "bench: failed to write %s\n", path);
        exit(1);
    }
}

static void write_meta(const char *asset_path, const char *guid, const bool large)
{
    char path[1024];
    snprintf(path, sizeof path, "%s.meta", asset_path);
    if (!large) {
        char buf[256];
        const int n = snprintf(buf, sizeof buf,
                               "fileFormatVersion: 2\nguid: %s\nDefaultImporter:\n  externalObjects: {}\n  userData: \n",
                               guid);
        write_file_checked(path, buf, (size_t)n);
        return;
    }
    // Simulate a large SpriteSheet / FBX importer .meta (~48 KB) whose GUID is still on line 2
    size_t cap = 52 * 1024;
    char *buf = malloc(cap);
    if (!buf) abort();
    size_t pos = (size_t)snprintf(buf, cap, "fileFormatVersion: 2\nguid: %s\nModelImporter:\n  internalIDToNameTable:\n", guid);
    for (int i = 0; i < 650 && pos + 80 < cap; i++) {
        pos += (size_t)snprintf(buf + pos, cap - pos,
                                "  - first:\n      43: %d\n    second: MeshPart_LOD0_SubMesh_%04d\n", 4300000 + i, i);
    }
    write_file_checked(path, buf, pos);
    free(buf);
}

typedef struct buf {
    char *s;
    size_t n, cap;
} buf;

static void buf_append(buf *b, const char *s, const size_t n)
{
    if (b->n + n + 1 > b->cap) {
        b->cap = (b->n + n + 1) * 2;
        if (b->cap < 4096) b->cap = 4096;
        b->s = realloc(b->s, b->cap);
        if (!b->s) abort();
    }
    memcpy(b->s + b->n, s, n);
    b->n += n;
    b->s[b->n] = '\0';
}

static void buf_printf(buf *b, const char *fmt, ...) __attribute__((format(printf, 2, 3)));

static void buf_printf(buf *b, const char *fmt, ...)
{
    char tmp[1024];
    va_list ap;
    va_start(ap, fmt);
    const int n = vsnprintf(tmp, sizeof tmp, fmt, ap);
    va_end(ap);
    if (n > 0 && (size_t)n < sizeof tmp) buf_append(b, tmp, (size_t)n);
}

static void write_project_settings(const char *root)
{
    char dir[1024], path[1024];
    snprintf(dir, sizeof dir, "%s/ProjectSettings", root);
    sys_mkdirs(dir);
    snprintf(path, sizeof path, "%s/ProjectVersion.txt", dir);
    write_file_checked(path, "m_EditorVersion: 6000.0.0f1\n", strlen("m_EditorVersion: 6000.0.0f1\n"));
    snprintf(path, sizeof path, "%s/TimeManager.asset", dir);
    const char *tm = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!13 &1\nTimeManager:\n  Fixed Timestep: 0.02\n";
    write_file_checked(path, tm, strlen(tm));
}

static void write_unrelated_prefab(const char *path, const char *guid, const int index, const int base_refs,
                                   const int ref_count, const int extra_objects, const bool with_collider)
{
    buf b = {0};
    buf_printf(&b, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n");
    buf_printf(&b,
               "--- !u!1 &1000\nGameObject:\n  m_Component:\n  - component: {fileID: 1001}\n%s  m_Layer: 0\n"
               "  m_Name: Prop_%d\n  m_TagString: Untagged\n  m_IsActive: 1\n",
               with_collider ? "  - component: {fileID: 1002}\n" : "", index);
    buf_printf(&b,
               "--- !u!4 &1001\nTransform:\n  m_GameObject: {fileID: 1000}\n"
               "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: %d, y: 0, z: 0}\n"
               "  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children:\n",
               index % 50);
    for (int i = 0; i < extra_objects; i++) buf_printf(&b, "  - {fileID: %d}\n", 2000 + i * 10 + 1);
    buf_printf(&b, "  m_Father: {fileID: 0}\n");
    if (with_collider) {
        buf_printf(&b,
                   "--- !u!65 &1002\nBoxCollider:\n  m_GameObject: {fileID: 1000}\n  m_Enabled: 1\n"
                   "  m_IsTrigger: 0\n  m_Size: {x: 1, y: 2, z: 1}\n  m_Center: {x: 0, y: 1, z: 0}\n");
    }
    for (int i = 0; i < extra_objects; i++) {
        const int go = 2000 + i * 10;
        const int tr = go + 1;
        const int mr = go + 2;
        buf_printf(&b,
                   "--- !u!1 &%d\nGameObject:\n  m_Component:\n  - component: {fileID: %d}\n  - component: {fileID: %d}\n"
                   "  m_Name: Part_%d\n  m_IsActive: 1\n"
                   "--- !u!4 &%d\nTransform:\n  m_GameObject: {fileID: %d}\n"
                   "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: %d, y: 0, z: 0}\n"
                   "  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 1001}\n"
                   "--- !u!23 &%d\nMeshRenderer:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n"
                   "  m_Materials:\n  - {fileID: 2100000, guid: aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa, type: 2}\n",
                   go, tr, mr, i, tr, go, i, mr, go);
    }
    for (int r = 0; r < ref_count; r++) {
        char ref_guid[33];
        make_guid(ref_guid, 0x20000000u, (uint32_t)(base_refs + r));
        buf_printf(&b,
                   "--- !u!1001 &%d\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n"
                   "  m_Modification:\n    m_TransformParent: {fileID: 1001}\n    m_Modifications:\n"
                   "    - target: {fileID: 1001, guid: %s, type: 3}\n      propertyPath: m_LocalPosition.x\n"
                   "      value: %d\n      objectReference: {fileID: 0}\n"
                   "    m_RemovedComponents: []\n    m_RemovedGameObjects: []\n"
                   "  m_SourcePrefab: {fileID: 100100000, guid: %s, type: 3}\n",
                   90000 + r, ref_guid, r, ref_guid);
    }
    write_file_checked(path, b.s, b.n);
    free(b.s);
    write_meta(path, guid, false);
}

static void write_scene(const char *path, const char *guid, const int objects, const int instances,
                        const int mods_per_instance, const int collider_every, const int prefab_pool)
{
    buf b = {0};
    buf_printf(&b, "%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n");
    for (int i = 0; i < objects; i++) {
        const int go = 10000 + i * 10;
        const int tr = go + 1;
        const int col = go + 2;
        const bool has_col = collider_every > 0 && (i % collider_every == 0);
        buf_printf(&b, "--- !u!1 &%d\nGameObject:\n  m_Component:\n  - component: {fileID: %d}\n", go, tr);
        if (has_col) buf_printf(&b, "  - component: {fileID: %d}\n", col);
        buf_printf(&b,
                   "  m_Layer: 0\n  m_Name: Env_%d\n  m_TagString: Untagged\n  m_IsActive: 1\n"
                   "--- !u!4 &%d\nTransform:\n  m_GameObject: {fileID: %d}\n"
                   "  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n  m_LocalPosition: {x: %d, y: 0, z: %d}\n"
                   "  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n",
                   i, tr, go, i % 100, i / 100);
        if (has_col) {
            buf_printf(&b,
                       "--- !u!65 &%d\nBoxCollider:\n  m_GameObject: {fileID: %d}\n  m_Enabled: 1\n"
                       "  m_IsTrigger: 0\n  m_Size: {x: 2, y: 2, z: 2}\n  m_Center: {x: 0, y: 0, z: 0}\n",
                       col, go);
        }
    }
    for (int i = 0; i < instances; i++) {
        char ref_guid[33];
        make_guid(ref_guid, 0x20000000u, (uint32_t)(i % prefab_pool));
        const int pid = 500000 + i;
        buf_printf(&b,
                   "--- !u!1001 &%d\nPrefabInstance:\n  m_ObjectHideFlags: 0\n  serializedVersion: 2\n"
                   "  m_Modification:\n    m_TransformParent: {fileID: 0}\n    m_Modifications:\n",
                   pid);
        for (int m = 0; m < mods_per_instance; m++) {
            static const char *const props[] = {"m_LocalPosition.x", "m_LocalPosition.y", "m_LocalPosition.z",
                                                "m_LocalScale.x", "m_LocalScale.y", "m_LocalScale.z", "m_Name"};
            const char *prop = props[m % 7];
            const int target = (m % 7 == 6) ? 1000 : 1001;
            buf_printf(&b,
                       "    - target: {fileID: %d, guid: %s, type: 3}\n      propertyPath: %s\n"
                       "      value: %d\n      objectReference: {fileID: 0}\n",
                       target, ref_guid, prop, i + m);
        }
        buf_printf(&b,
                   "    m_RemovedComponents: []\n    m_RemovedGameObjects: []\n"
                   "  m_SourcePrefab: {fileID: 100100000, guid: %s, type: 3}\n",
                   ref_guid);
    }
    buf_printf(&b, "--- !u!1660057539 &9223372036854775807\nSceneRoots:\n  m_ObjectHideFlags: 0\n  m_Roots:\n");
    for (int i = 0; i < objects; i++) buf_printf(&b, "  - {fileID: %d}\n", 10000 + i * 10 + 1);
    for (int i = 0; i < instances; i++) buf_printf(&b, "  - {fileID: %d}\n", 500000 + i);
    write_file_checked(path, b.s, b.n);
    free(b.s);
    write_meta(path, guid, false);
}

static void no_files(void *user, const char *path)
{
    (void)user;
    (void)path;
}

// The packages the game's code names, in ms: `listed` as a build that has the list of the game's files (none, here)
static double packages_ms(const char *assets_dir, const bool listed)
{
    static const char *const none[1];
    game_packages g;
    const double from = now_ms();
    packages_resolve_project(assets_dir, NULL, listed ? none : NULL, 0, &g, NULL, NULL, NULL);
    const double took = now_ms() - from;
    packages_free(&g);
    return took;
}

static void run_measure(const char *label, const char *assets_dir)
{
    packages_set_builtin_folder(PURR_BOX3D_PACKAGE "/..");
    char *folder = path_join(assets_dir, "");
    folder_find_own(folder, "", no_files, NULL); // The system has the folder's entries at hand, as after a build's own walk
    const double names = packages_ms(assets_dir, false);
    const double from_list = packages_ms(assets_dir, true);
    free(folder);
    packages_set_builtin_folder(NULL);
    const double t0 = now_ms();
    const unsigned long long stamp = unity_assets_stamp(assets_dir);
    const double t1 = now_ms();
    const char *builtins[16] = {0};
    const int pkg_count = unity_physics_packages(assets_dir, builtins);
    const double t2 = now_ms();
    unity_package pkgs[4];
    int n_pkgs = 0;
    for (int i = 0; i < pkg_count; i++) {
        if (strcmp(builtins[i], "box3d") == 0) pkgs[n_pkgs++] = (unity_package){PURR_BOX3D_PACKAGE, "box3d"};
    }
    unity_sources s = {0};
    const bool ok = unity_assets_read(assets_dir, n_pkgs ? pkgs : NULL, n_pkgs, &s);
    const double t3 = now_ms();
    const uint64_t hash = sources_hash(&s);
    const int source_count = s.count;
    const double rss_now = current_rss_mb();
    const double rss_peak = peak_rss_mb();
    unity_sources_free(&s);

    printf("%-16s ok=%d sources=%-4d pkgs=%d stamp=%7.1f ms  pkgs=%7.1f ms  read=%7.1f ms  total=%7.1f ms  names=%7.1f ms  listed=%7.1f ms  rss=%.1f MB  peak=%.1f MB  hash=%016" PRIx64 " stamp_h=%016llx\n",
           label, ok ? 1 : 0, source_count, pkg_count, t1 - t0, t2 - t1, t3 - t2, t3 - t0, names, from_list, rss_now, rss_peak, hash, stamp);
    fflush(stdout);
    if (!ok) {
        fprintf(stderr, "bench: scenario %s failed!\n", label);
        exit(1);
    }
}

static void bench_unrelated_large(const char *work)
{
    char root[1024], assets[1024], dir[1024], path[1024], guid[33];
    snprintf(root, sizeof root, "%s/unrelated_large", work);
    snprintf(assets, sizeof assets, "%s/Assets", root);
    write_project_settings(root);

    // 10,000 unrelated non-prefab/non-scene assets (textures, scripts, materials, models), 150 with large .meta
    const int folders = 50;
    for (int f = 0; f < folders; f++) {
        snprintf(dir, sizeof dir, "%s/Art/Pack_%02d", assets, f);
        sys_mkdirs(dir);
    }
    for (int i = 0; i < 10000; i++) {
        make_guid(guid, 0x10000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Art/Pack_%02d/Asset_%05d.png", assets, i % folders, i);
        write_meta(path, guid, (i % 67) == 0);
    }
    // 2,000 non-simulated prefabs (first 500 leaf prefabs, next 1,500 nesting 6 leaf prefabs each)
    for (int f = 0; f < 20; f++) {
        snprintf(dir, sizeof dir, "%s/Prefabs/Group_%02d", assets, f);
        sys_mkdirs(dir);
    }
    for (int i = 0; i < 2000; i++) {
        make_guid(guid, 0x20000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Prefabs/Group_%02d/Prop_%04d.prefab", assets, i % 20, i);
        const int refs = i >= 500 ? 6 : 0;
        const int base = (i * 7) % 490;
        write_unrelated_prefab(path, guid, i, base, refs, 4, false);
    }
    // 40 non-simulated scenes (each with 80 GameObjects + 60 PrefabInstances)
    snprintf(dir, sizeof dir, "%s/Scenes", assets);
    sys_mkdirs(dir);
    for (int i = 0; i < 40; i++) {
        make_guid(guid, 0x30000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Scenes/Level_%02d.unity", assets, i);
        write_scene(path, guid, 80, 60, 4, 0, 2000);
    }
    // 400 non-simulated ScriptableObject .asset files
    snprintf(dir, sizeof dir, "%s/Data", assets);
    sys_mkdirs(dir);
    for (int i = 0; i < 400; i++) {
        make_guid(guid, 0x40000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Data/Config_%04d.asset", assets, i);
        const char *txt = "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n--- !u!114 &11400000\nMonoBehaviour:\n  m_Name: Config\n  m_Script: {fileID: 11500000, guid: bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb, type: 3}\n";
        write_file_checked(path, txt, strlen(txt));
        write_meta(path, guid, false);
    }

    run_measure("unrelated-large", assets);
    sys_remove_tree(root);
}

static void bench_colliders_large(const char *work)
{
    char root[1024], assets[1024], dir[1024], path[1024], guid[33];
    snprintf(root, sizeof root, "%s/colliders_large", work);
    snprintf(assets, sizeof assets, "%s/Assets", root);
    write_project_settings(root);

    for (int f = 0; f < 30; f++) {
        snprintf(dir, sizeof dir, "%s/Art/Pack_%02d", assets, f);
        sys_mkdirs(dir);
    }
    for (int i = 0; i < 6000; i++) {
        make_guid(guid, 0x10000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Art/Pack_%02d/Asset_%05d.png", assets, i % 30, i);
        write_meta(path, guid, (i % 100) == 0);
    }
    for (int f = 0; f < 10; f++) {
        snprintf(dir, sizeof dir, "%s/Prefabs/Set_%02d", assets, f);
        sys_mkdirs(dir);
    }
    for (int i = 0; i < 300; i++) {
        make_guid(guid, 0x20000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Prefabs/Set_%02d/Block_%04d.prefab", assets, i % 10, i);
        write_unrelated_prefab(path, guid, i, 0, 0, 12, (i % 2) == 0);
    }
    snprintf(dir, sizeof dir, "%s/Scenes", assets);
    sys_mkdirs(dir);
    for (int i = 0; i < 12; i++) {
        make_guid(guid, 0x30000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Scenes/Zone_%02d.unity", assets, i);
        write_scene(path, guid, 250, 80, 7, 10, 300);
    }
    // 1 Cheetah PurrEntity prefab
    make_guid(guid, 0x50000000u, 1u);
    snprintf(path, sizeof path, "%s/Prefabs/Player.prefab", assets);
    const char *player =
        "%YAML 1.1\n%TAG !u! tag:unity3d.com,2011:\n"
        "--- !u!1 &100\nGameObject:\n  m_Component:\n  - component: {fileID: 101}\n  - component: {fileID: 102}\n"
        "  m_Name: Player\n  m_IsActive: 1\n"
        "--- !u!4 &101\nTransform:\n  m_GameObject: {fileID: 100}\n  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}\n"
        "  m_LocalPosition: {x: 0, y: 0, z: 0}\n  m_LocalScale: {x: 1, y: 1, z: 1}\n  m_Children: []\n  m_Father: {fileID: 0}\n"
        "--- !u!114 &102\nMonoBehaviour:\n  m_GameObject: {fileID: 100}\n  m_Enabled: 1\n"
        "  m_Script: {fileID: 11500000, guid: " PURR_UNITY_ENTITY_GUID ", type: 3}\n  components:\n  - type: Health\n    values: hp = 10\n  references: []\n";
    write_file_checked(path, player, strlen(player));
    write_meta(path, guid, false);

    run_measure("colliders-large", assets);
    sys_remove_tree(root);
}

static void bench_deep_prefabs(const char *work)
{
    char root[1024], assets[1024], dir[1024], path[1024], guid[33];
    snprintf(root, sizeof root, "%s/deep_prefabs", work);
    snprintf(assets, sizeof assets, "%s/Assets", root);
    write_project_settings(root);

    snprintf(dir, sizeof dir, "%s/Chain", assets);
    sys_mkdirs(dir);
    // 120-deep chain of ~40 KB unrelated prefabs (tests relevant() recursion and resident memory)
    for (int i = 0; i < 120; i++) {
        make_guid(guid, 0x20000000u, (uint32_t)i);
        snprintf(path, sizeof path, "%s/Chain/Link_%03d.prefab", assets, i);
        write_unrelated_prefab(path, guid, i, i > 0 ? i - 1 : 0, i > 0 ? 1 : 0, 80, false);
    }
    // 1 large scene with 3,000 GameObjects + 1 BoxCollider (6,000+ YAML documents)
    snprintf(dir, sizeof dir, "%s/Scenes", assets);
    sys_mkdirs(dir);
    make_guid(guid, 0x30000000u, 1u);
    snprintf(path, sizeof path, "%s/Scenes/Huge.unity", assets);
    write_scene(path, guid, 3000, 0, 0, 3000, 1);

    run_measure("deep-prefabs", assets);
    sys_remove_tree(root);
}

int main(int argc, char **argv)
{
    const char *work = "unity_assets_bench_work";
    const char *scenario = "all";
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--work") == 0 && i + 1 < argc) work = argv[++i];
        else if (strcmp(argv[i], "--scenario") == 0 && i + 1 < argc) scenario = argv[++i];
        else {
            fprintf(stderr, "usage: %s [--work <dir>] [--scenario <all|unrelated-large|colliders-large|deep-prefabs>]\n", argv[0]);
            return 2;
        }
    }
    if (!*work || strlen(work) > 800 || (strcmp(scenario, "all") && strcmp(scenario, "unrelated-large")
        && strcmp(scenario, "colliders-large") && strcmp(scenario, "deep-prefabs"))) return 2;
    const char *folders[] = {"unrelated_large", "colliders_large", "deep_prefabs"};
    for (int i = 0; i < 3; i++) {
        char root[1024];
        snprintf(root, sizeof root, "%s/%s", work, folders[i]);
        if (sys_exists(root)) {
            fprintf(stderr, "bench: %s exists. Pass an empty scratch folder with --work.\n", root);
            return 2;
        }
    }
    if (strcmp(scenario, "all") == 0 || strcmp(scenario, "unrelated-large") == 0) bench_unrelated_large(work);
    if (strcmp(scenario, "all") == 0 || strcmp(scenario, "colliders-large") == 0) bench_colliders_large(work);
    if (strcmp(scenario, "all") == 0 || strcmp(scenario, "deep-prefabs") == 0) bench_deep_prefabs(work);
    return 0;
}
