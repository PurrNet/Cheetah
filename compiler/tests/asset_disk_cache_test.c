#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "asset_import_cache.h"
#include "asset_files.h"
#include "folders.h"
#include "purr/sha256.h"
#include "purr_test.h"

static bool put(const char *path, const void *bytes, const size_t size)
{
    FILE *f = fopen(path, "wb");
    if (!f) return false;
    const bool ok = fwrite(bytes, 1, size, f) == size;
    return fclose(f) == 0 && ok;
}

PURR_TEST(asset_disk_cache_rejects_wrong_keys_damage_and_every_truncation)
{
    uint8_t source[32] = {1}, key[32], other[32], payload[128];
    memset(payload, 0xA5, sizeof payload);
    asset_cache_key(key, "test", source, NULL, 0);
    asset_cache_key(other, "another-kind", source, NULL, 0);
    PURR_CHECK(memcmp(key, other, 32) != 0);
    size_t size = 999;
    PURR_CHECK(!asset_cache_read(NULL, key, &size) && size == 999);
    asset_cache_write(ASSET_FILES_WORK, key, payload, sizeof payload);
    uint8_t *got = asset_cache_read(ASSET_FILES_WORK, key, &size);
    PURR_REQUIRE(got && size == sizeof payload);
    PURR_CHECK(memcmp(got, payload, size) == 0);
    free(got);
    PURR_CHECK(!asset_cache_read(ASSET_FILES_WORK, other, &size));
    char path[4096];
    PURR_REQUIRE(asset_cache_path(path, ASSET_FILES_WORK, key));
    uint8_t encoded[64 + sizeof payload];
    memcpy(encoded, key, 32);
    purr_sha256_of(payload, sizeof payload, encoded + 32);
    memcpy(encoded + 64, payload, sizeof payload);
    for (size_t n = 0; n < sizeof encoded; n++) {
        PURR_REQUIRE(put(path, encoded, n));
        got = asset_cache_read(ASSET_FILES_WORK, key, &size);
        PURR_CHECK(!got);
        free(got);
    }
    for (size_t i = 0; i < sizeof encoded; i++) {
        encoded[i] ^= 1;
        PURR_REQUIRE(put(path, encoded, sizeof encoded));
        got = asset_cache_read(ASSET_FILES_WORK, key, &size);
        PURR_CHECK(!got);
        free(got);
        encoded[i] ^= 1;
    }
    asset_cache_write(ASSET_FILES_WORK, key, payload, sizeof payload);
    got = asset_cache_read(ASSET_FILES_WORK, key, &size);
    PURR_CHECK(got && size == sizeof payload && !memcmp(got, payload, size));
    free(got);
    remove(path);
}

PURR_TEST(asset_mesh_disk_representation_preserves_streams_and_checks_bounds)
{
    static const char obj[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    mesh_file original = {0}, copy = {0};
    char why[256], note[256];
    PURR_REQUIRE(mesh_file_read((const uint8_t *)obj, sizeof obj - 1, "triangle.obj", NULL, NULL, &original, why, note));
    size_t size;
    uint8_t *bytes = asset_mesh_cache_encode(&original, &size);
    PURR_REQUIRE(bytes);
    PURR_REQUIRE(asset_mesh_cache_decode(bytes, size, &copy));
    PURR_CHECK(copy.vertices == original.vertices && copy.indices == original.indices);
    PURR_CHECK(!memcmp(copy.hash, original.hash, 32));
    PURR_CHECK(!memcmp(copy.position, original.position, original.vertices * 12u));
    PURR_CHECK(!memcmp(copy.normal, original.normal, original.vertices * 12u));
    PURR_CHECK(!memcmp(copy.uv, original.uv, original.vertices * 8u));
    PURR_CHECK(!memcmp(copy.uv2, original.uv2, original.vertices * 8u));
    PURR_CHECK(!memcmp(copy.color, original.color, original.vertices * 16u));
    PURR_CHECK(!memcmp(copy.tangent, original.tangent, original.vertices * 16u));
    PURR_CHECK(!memcmp(copy.index, original.index, original.indices * 4u));
    PURR_CHECK(!memcmp(copy.sources, original.sources, original.vertices));
    mesh_file_free(&copy);
    for (size_t n = 0; n < size; n++) PURR_CHECK(!asset_mesh_cache_decode(bytes, n, &copy));
    const uint32_t invalid = UINT32_MAX;
    uint32_t saved;
    memcpy(&saved, bytes, 4); memcpy(bytes, &invalid, 4);
    PURR_CHECK(!asset_mesh_cache_decode(bytes, size, &copy));
    memcpy(bytes, &saved, 4);
    uint32_t mask;
    memcpy(&mask, bytes + 12, 4);
    const uint32_t widths[] = {12, 12, 8, 8, 16, 16};
    size_t index_at = 52;
    for (int i = 0; i < 6; i++) index_at += (size_t)widths[i] * (mask & (1u << (i + 8)) ? 1u : original.vertices);
    memcpy(bytes + index_at, &invalid, 4);
    PURR_CHECK(!asset_mesh_cache_decode(bytes, size, &copy));
    free(bytes);
    mesh_file_free(&original);
}
