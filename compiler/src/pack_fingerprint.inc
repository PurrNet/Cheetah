// One implementation for purrc's expected hashes and generated raw-pack checks.
// All walks have a fixed asset-kind depth; no loaded-pack state is touched.
#include "purr/pack.h"
#include "purr/page.h"
#include "purr/sha256.h"
#include "purr/skinned_data.h"
#include <stdlib.h>
#include <string.h>

#ifndef PURR_ASSET_FINGERPRINT_DESC_DEFINED
#define PURR_ASSET_FINGERPRINT_DESC_DEFINED
typedef struct purr_asset_fingerprint_desc {
    uint32_t kind, leaf_kind, vertex_size;
    purr_grid_shape grid_shape;
} purr_asset_fingerprint_desc;
#endif

#ifndef PURR_ASSET_FINGERPRINT_REQUEST_DEFINED
#define PURR_ASSET_FINGERPRINT_REQUEST_DEFINED
typedef struct purr_asset_fingerprint_request {
    const char *qualified;
    purr_asset_fingerprint_desc desc;
    const uint8_t *id; // Optional SHA-256 name ID instead of qualified; exactly one must be supplied.
} purr_asset_fingerprint_request;
#endif

typedef struct purr_asset_fp_region {
    const uint8_t *bytes;
    uint64_t size;
} purr_asset_fp_region;

typedef struct purr_asset_fp_map_row {
    int64_t order;
    purr_handle key, value;
} purr_asset_fp_map_row;
typedef struct purr_asset_fp_mesh_row {
    int64_t order;
    purr_handle key;
    purr_mesh_lists value;
} purr_asset_fp_mesh_row;
typedef struct purr_asset_fp_skinned_row {
    int64_t order;
    purr_handle key;
    purr_skinned_lists value;
} purr_asset_fp_skinned_row;
_Static_assert(sizeof(purr_asset_fp_map_row) == 24u && sizeof(purr_asset_fp_mesh_row) == 32u
               && sizeof(purr_asset_fp_skinned_row) == 40u && offsetof(purr_asset_fp_map_row, value) == 16u
               && offsetof(purr_asset_fp_mesh_row, value) == 16u && offsetof(purr_asset_fp_skinned_row, value) == 16u,
               "asset fingerprint rows must follow the pack's map ABI");

static const uint8_t *purr_asset_fp_span(const purr_asset_fp_region *r, const uint64_t at, const uint64_t size)
{
    return at <= r->size && size <= r->size - at ? r->bytes + (size_t)at : NULL;
}

static void purr_asset_fp_word(purr_sha256 *hash, const uint32_t value)
{
    const uint8_t bytes[4] = {(uint8_t)value, (uint8_t)(value >> 8), (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    purr_sha256_add(hash, bytes, sizeof bytes);
}

static uint32_t purr_asset_fp_u32(const uint8_t *bytes)
{
    uint32_t word;
    memcpy(&word, bytes, sizeof word);
    return word;
}

static uint64_t purr_asset_fp_u64(const uint8_t *bytes)
{
    uint64_t word;
    memcpy(&word, bytes, sizeof word);
    return word;
}

static bool purr_asset_fp_handle(const purr_asset_fp_region *r, const purr_handle handle, uint64_t *offset)
{
    const uint64_t at = purr_handle_offset(handle);
    if (purr_handle_where(handle) != PURR_IN_SCRATCH || at < PURR_PACK_BASE || at - PURR_PACK_BASE >= r->size
        || ((at - PURR_PACK_BASE) & 15u)) return false;
    *offset = at - PURR_PACK_BASE;
    return true;
}

static bool purr_asset_fp_block(const purr_asset_fp_region *r, const uint64_t at, purr_block *block)
{
    const uint8_t *bytes = (at & 15u) ? NULL : purr_asset_fp_span(r, at, sizeof *block);
    if (!bytes) return false;
    memcpy(block, bytes, sizeof *block);
    return true;
}

static bool purr_asset_fp_flat(const purr_asset_fp_region *r, const uint64_t at, const uint32_t stride,
                               uint32_t *count, const uint8_t **data)
{
    purr_block b;
    if (!stride || !purr_asset_fp_block(r, at, &b) || b.a != b.b || (b.b & PURR_LIST_CHUNKED)) return false;
    *data = purr_asset_fp_span(r, (uint64_t)at + sizeof b, (uint64_t)b.a * stride);
    if (!*data) return false;
    *count = b.a;
    return true;
}

static bool purr_asset_fp_text(const purr_asset_fp_region *r, const uint64_t at, purr_sha256 *hash,
                               uint32_t *length, uint32_t *chars)
{
    purr_block b;
    if (!purr_asset_fp_block(r, at, &b) || b.a > INT32_MAX || b.b > b.a) return false;
    const uint8_t *data = purr_asset_fp_span(r, (uint64_t)at + sizeof b, (uint64_t)b.a + 1u);
    if (!data || data[b.a]) return false;
    purr_asset_fp_word(hash, b.a);
    purr_asset_fp_word(hash, b.b);
    purr_sha256_add(hash, data, b.a);
    if (length) *length = b.a;
    if (chars) *chars = b.b;
    return true;
}

static bool purr_asset_fp_grid(const purr_asset_fp_region *r, const uint64_t at,
                               const purr_grid_shape *shape, purr_sha256 *hash)
{
    purr_block b;
    if (shape->cell != sizeof(purr_color) || shape->dims != 2u || shape->shift[0] > 30u
        || shape->shift[1] > 30u || shape->shift[2] || shape->shift[0] + shape->shift[1] > 30u
        || !purr_asset_fp_block(r, at, &b)) return false;
    const uint64_t chunk_bytes = (uint64_t)shape->cell << (shape->shift[0] + shape->shift[1]);
    const uint8_t *head = purr_asset_fp_span(r, (uint64_t)at + sizeof b, sizeof(purr_grid_dir));
    if (!head) return false;
    purr_grid_dir d;
    memcpy(&d, head, sizeof d);
    if (d.size[0] <= 0 || d.size[1] <= 0 || d.size[2] || d.dims != 2u || d.records > d.room || d.flat > 1u) return false;
    const uint32_t across = 1u << shape->shift[0], down = 1u << shape->shift[1];
    const uint32_t chunks_x = (uint32_t)(((uint64_t)d.size[0] + across - 1u) / across);
    const uint32_t chunks_y = (uint32_t)(((uint64_t)d.size[1] + down - 1u) / down);
    if (d.chunks[0] != (int32_t)chunks_x || d.chunks[1] != (int32_t)chunks_y || d.chunks[2] != 1
        || !d.slots || (d.flat && (uint64_t)chunks_x * chunks_y != d.slots)
        || (!d.flat && ((d.slots & (d.slots - 1u)) || (uint64_t)d.records * 2u > d.slots))) return false;
    const uint64_t records_at = (uint64_t)at + sizeof b + sizeof d;
    const uint8_t *records = purr_asset_fp_span(r, records_at, (uint64_t)d.room * sizeof(purr_grid_record));
    const uint8_t *table = purr_asset_fp_span(r, records_at + (uint64_t)d.room * sizeof(purr_grid_record),
                                             (uint64_t)d.slots * sizeof(uint32_t));
    if (!records || !table) return false;
    purr_asset_fp_word(hash, shape->cell);
    purr_asset_fp_word(hash, shape->shift[0]);
    purr_asset_fp_word(hash, shape->shift[1]);
    purr_asset_fp_word(hash, (uint32_t)d.size[0]);
    purr_asset_fp_word(hash, (uint32_t)d.size[1]);
    purr_asset_fp_word(hash, d.records);
    purr_asset_fp_word(hash, d.flat);
    purr_asset_fp_word(hash, d.slots);
    uint32_t occupied = 0;
    for (uint32_t i = 0; i < d.slots; i++) {
        const uint32_t record = purr_asset_fp_u32(table + (size_t)i * sizeof(uint32_t));
        if (record > d.records) return false;
        occupied += record != 0u;
    }
    if (occupied != d.records) return false;
    purr_sha256_add(hash, table, (size_t)d.slots * sizeof(uint32_t));
    for (uint32_t i = 0; i < d.records; i++) {
        purr_grid_record record;
        memcpy(&record, records + (size_t)i * sizeof record, sizeof record);
        if (record.chunk[0] < 0 || record.chunk[1] < 0 || record.chunk[2]
            || (uint32_t)record.chunk[0] >= chunks_x || (uint32_t)record.chunk[1] >= chunks_y
            || record.block < PURR_PACK_BASE || ((record.block - PURR_PACK_BASE) & 15u)) return false;
        const uint8_t *cells = purr_asset_fp_span(r, record.block - PURR_PACK_BASE, chunk_bytes);
        if (!cells) return false;
        if (d.flat && purr_asset_fp_u32(table + ((size_t)record.chunk[1] * chunks_x + (uint32_t)record.chunk[0]) * sizeof(uint32_t))
                          != i + 1u) return false;
        purr_asset_fp_word(hash, (uint32_t)record.chunk[0]);
        purr_asset_fp_word(hash, (uint32_t)record.chunk[1]);
        // Authenticate the builder's complete canonical chunk payload. Its
        // unused edge cells are zero; this does not normalize custom grids.
        purr_sha256_add(hash, cells, (size_t)chunk_bytes);
    }
    return true;
}

static bool purr_asset_fp_leaf_kind(const uint32_t kind)
{
    return kind == PURR_PACK_TEXT || kind == PURR_PACK_BYTES || kind == PURR_PACK_GRID || kind == PURR_PACK_LIST;
}

static bool purr_asset_fp_leaf(const purr_asset_fp_region *r, const uint64_t at, const uint32_t kind,
                               const purr_asset_fingerprint_desc *desc, purr_sha256 *hash)
{
    purr_asset_fp_word(hash, kind);
    if (kind == PURR_PACK_LIST) {
        // An animation catalog is a bounded second level of byte-list
        // handles. Recurse only into bytes, never another arbitrary list.
        uint32_t count;
        const uint8_t *sources;
        if (!purr_asset_fp_flat(r, at, sizeof(purr_handle), &count, &sources)) return false;
        purr_asset_fp_word(hash, count);
        for (uint32_t i = 0; i < count; i++) {
            uint64_t source;
            if (!purr_asset_fp_handle(r, purr_asset_fp_u64(sources + (size_t)i * sizeof(purr_handle)), &source)
                || !purr_asset_fp_leaf(r, source, PURR_PACK_BYTES, desc, hash)) return false;
        }
        return true;
    }
    if (kind == PURR_PACK_TEXT) return purr_asset_fp_text(r, at, hash, NULL, NULL);
    if (kind == PURR_PACK_GRID) return purr_asset_fp_grid(r, at, &desc->grid_shape, hash);
    if (kind == PURR_PACK_BYTES) {
        uint32_t count;
        const uint8_t *data;
        if (!purr_asset_fp_flat(r, at, 1u, &count, &data)) return false;
        purr_asset_fp_word(hash, count);
        purr_sha256_add(hash, data, count);
        return true;
    }
    return false;
}

static bool purr_asset_fp_versioned(const purr_asset_fp_region *r, const uint64_t at, const uint32_t stride,
                                    uint32_t *count, const uint8_t **data)
{
    purr_block b;
    if (!purr_asset_fp_flat(r, at, stride, count, data) || !purr_asset_fp_block(r, at, &b)
        || (uint64_t)sizeof b + (uint64_t)*count * stride > purr_block_next(&b)) return false;
    // Its version, an element's bytes and its levels, 8 bytes each (pack.c's versioned_list)
    const uint8_t *trailer = purr_asset_fp_span(r, at + purr_block_next(&b), 24u);
    return trailer && purr_asset_fp_u64(trailer + sizeof(uint64_t)) == stride;
}

static bool purr_asset_fp_mesh(const purr_asset_fp_region *r, const uint64_t vertices, const uint64_t indices,
                               const purr_asset_fingerprint_desc *desc, purr_sha256 *hash,
                               uint32_t *vertex_count, uint32_t *index_count)
{
    const uint8_t *v, *ix;
    if (!desc->vertex_size || !purr_asset_fp_versioned(r, vertices, desc->vertex_size, vertex_count, &v)
        || !purr_asset_fp_versioned(r, indices, sizeof(uint32_t), index_count, &ix)) return false;
    for (uint32_t i = 0; i < *index_count; i++) {
        if (purr_asset_fp_u32(ix + (size_t)i * sizeof(uint32_t)) >= *vertex_count) return false;
    }
    purr_asset_fp_word(hash, desc->vertex_size);
    purr_asset_fp_word(hash, *vertex_count);
    purr_sha256_add(hash, v, (size_t)*vertex_count * desc->vertex_size);
    purr_asset_fp_word(hash, *index_count);
    purr_sha256_add(hash, ix, (size_t)*index_count * sizeof(uint32_t));
    return true;
}

static bool purr_asset_fp_model(const purr_asset_fp_region *r, const uint8_t *row, const bool skinned,
                                const purr_asset_fingerprint_desc *desc, purr_sha256 *hash)
{
    uint64_t data = 0, vertices, indices;
    if (skinned && !purr_asset_fp_handle(r, purr_asset_fp_u64(row), &data)) return false;
    if (!purr_asset_fp_handle(r, purr_asset_fp_u64(row + (skinned ? 8u : 0u)), &vertices)
        || !purr_asset_fp_handle(r, purr_asset_fp_u64(row + (skinned ? 16u : 8u)), &indices)) return false;
    uint32_t vertex_count, index_count;
    if (!purr_asset_fp_mesh(r, vertices, indices, desc, hash, &vertex_count, &index_count)) return false;
    if (skinned) {
        uint32_t count;
        const uint8_t *bytes;
        purr_skinned_data_view view;
        if (!purr_asset_fp_flat(r, data, 1u, &count, &bytes) || !purr_skinned_data_open(bytes, count, &view)
            || view.vertices != vertex_count || view.indices != index_count) return false;
        purr_asset_fp_word(hash, count);
        purr_sha256_add(hash, bytes, count);
    }
    return true;
}

static bool purr_asset_fp_map(const purr_asset_fp_region *r, const purr_pack_entry *e,
                              const purr_asset_fingerprint_desc *desc, purr_sha256 *hash)
{
    const bool mesh = e->kind == PURR_PACK_MESHES, skinned = e->kind == PURR_PACK_SKINNED_MAP;
    const uint32_t stride = skinned ? (uint32_t)sizeof(purr_asset_fp_skinned_row)
                                   : mesh ? (uint32_t)sizeof(purr_asset_fp_mesh_row) : (uint32_t)sizeof(purr_asset_fp_map_row);
    const uint32_t leaf = desc->leaf_kind;
    if (!mesh && !skinned && !purr_asset_fp_leaf_kind(leaf)) return false;
    uint32_t count, slots;
    const uint8_t *rows, *table;
    if (!purr_asset_fp_flat(r, e->offset, stride, &count, &rows)
        || (!mesh && !skinned && e->extra != count)
        || !purr_asset_fp_flat(r, e->size, sizeof(uint32_t), &slots, &table)
        || slots < 8u || (slots & (slots - 1u)) || (uint64_t)count * 2u > slots) return false;
    purr_asset_fp_word(hash, count);
    purr_asset_fp_word(hash, slots);
    uint32_t occupied = 0;
    for (uint32_t i = 0; i < slots; i++) {
        const uint32_t row = purr_asset_fp_u32(table + (size_t)i * sizeof(uint32_t));
        if (row > count) return false;
        occupied += row != 0u;
    }
    if (occupied != count) return false;
    purr_sha256_add(hash, table, (size_t)slots * sizeof(uint32_t));
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *row = rows + (size_t)i * stride;
        int64_t order;
        uint64_t key;
        memcpy(&order, row, sizeof order);
        if (order != (int64_t)i + 1 || !purr_asset_fp_handle(r, purr_asset_fp_u64(row + 8u), &key)
            || !purr_asset_fp_text(r, key, hash, NULL, NULL)) return false;
        purr_asset_fp_word(hash, (uint32_t)order);
        if (mesh || skinned) {
            if (!purr_asset_fp_model(r, row + 16u, skinned, desc, hash)) return false;
        } else {
            uint64_t value;
            if (!purr_asset_fp_handle(r, purr_asset_fp_u64(row + 16u), &value)
                || !purr_asset_fp_leaf(r, value, leaf, desc, hash)) return false;
        }
    }
    return true;
}

static bool purr_asset_fp_entry(const purr_asset_fp_region *r, const purr_pack_entry *entry,
                                const purr_asset_fingerprint_desc *desc, uint8_t out[32])
{
    const purr_pack_entry e = *entry;
    const purr_asset_fp_region region = *r;
    purr_sha256 hash;
    purr_sha256_init(&hash);
    purr_sha256_add(&hash, "Purr asset content 1", sizeof("Purr asset content 1") - 1u);
    purr_asset_fp_word(&hash, e.kind);
    bool ok = false;
    if (e.kind != PURR_PACK_LIST && purr_asset_fp_leaf_kind(e.kind)) {
        if (e.kind == PURR_PACK_TEXT) {
            uint32_t length, chars;
            ok = purr_asset_fp_text(&region, e.offset, &hash, &length, &chars) && length == e.size && chars == e.extra;
        } else if (e.kind == PURR_PACK_BYTES) {
            purr_block b;
            ok = purr_asset_fp_block(&region, e.offset, &b) && b.a == e.size
                && purr_asset_fp_leaf(&region, e.offset, e.kind, desc, &hash);
        } else ok = purr_asset_fp_leaf(&region, e.offset, e.kind, desc, &hash);
    } else if (e.kind == PURR_PACK_MAP || e.kind == PURR_PACK_MESHES || e.kind == PURR_PACK_SKINNED_MAP) {
        if (e.kind == PURR_PACK_MESHES || e.kind == PURR_PACK_SKINNED_MAP) purr_asset_fp_word(&hash, e.extra);
        ok = purr_asset_fp_map(&region, &e, desc, &hash);
    } else if (e.kind == PURR_PACK_MESH) {
        uint32_t vertices, indices;
        purr_asset_fp_word(&hash, e.extra);
        ok = purr_asset_fp_mesh(&region, e.offset, e.size, desc, &hash, &vertices, &indices);
    } else if (e.kind == PURR_PACK_LIST || e.kind == PURR_PACK_MESH_LIST || e.kind == PURR_PACK_SKINNED
               || e.kind == PURR_PACK_SKINNEDS) {
        const bool skinned = e.kind == PURR_PACK_SKINNED || e.kind == PURR_PACK_SKINNEDS;
        const bool mesh = e.kind == PURR_PACK_MESH_LIST;
        const uint32_t stride = skinned ? (uint32_t)sizeof(purr_skinned_lists)
                                       : mesh ? (uint32_t)sizeof(purr_mesh_lists) : (uint32_t)sizeof(purr_handle);
        const uint32_t leaf = desc->leaf_kind;
        uint32_t count;
        const uint8_t *rows;
        if (purr_asset_fp_flat(&region, e.offset, stride, &count, &rows) && count == e.size
            && (e.kind != PURR_PACK_SKINNED || count == 1u)
            && ((mesh || skinned) || (purr_asset_fp_leaf_kind(leaf) && (e.kind != PURR_PACK_LIST || e.extra == leaf)))) {
            purr_asset_fp_word(&hash, count);
            if (mesh || skinned) purr_asset_fp_word(&hash, e.extra);
            ok = true;
            for (uint32_t i = 0; ok && i < count; i++) {
                const uint8_t *row = rows + (size_t)i * stride;
                if (mesh || skinned) ok = purr_asset_fp_model(&region, row, skinned, desc, &hash);
                else {
                    uint64_t at;
                    ok = purr_asset_fp_handle(&region, purr_asset_fp_u64(row), &at)
                        && purr_asset_fp_leaf(&region, at, leaf, desc, &hash);
                }
            }
        }
    }
    if (ok) purr_sha256_end(&hash, out);
    return ok;
}

typedef struct purr_asset_fp_selected {
    uint8_t name[32];
    uint32_t entry; // 0 missing, index + 1 found, UINT32_MAX duplicated
} purr_asset_fp_selected;

// Select all requested names in one directory pass. The index holds request
// places, never pointers into a loaded pack, and survives only for this call.
static bool purr_asset_fingerprints(const uint8_t *bytes, const size_t size,
                                    const purr_asset_fingerprint_request *requests, const uint32_t count,
                                    uint8_t (*out)[32], const uint8_t (*expected)[32], uint32_t *failed)
{
    if (failed) *failed = UINT32_MAX;
    if (!bytes || size < sizeof(purr_pack_header)
        || (count && (!requests || ((out == NULL) == (expected == NULL))))) return false;
    purr_pack_header h;
    memcpy(&h, bytes, sizeof h);
    const uint64_t table_end = (uint64_t)sizeof h + (uint64_t)h.entries * sizeof(purr_pack_entry);
    if (memcmp(h.magic, PURR_PACK_MAGIC, sizeof h.magic) || h.version != PURR_PACK_VERSION
        || table_end > h.region_at || (h.region_at & 15u) || h.region_size > size
        || h.region_at != size - h.region_size || count > h.entries) return false;
    if (!count) return true;

    uint64_t slots = 8u;
    while (slots < (uint64_t)count * 2u) slots *= 2u;
    const uint64_t scratch_size = (uint64_t)count * sizeof(purr_asset_fp_selected) + slots * sizeof(uint32_t);
    if (slots > UINT32_MAX || scratch_size > SIZE_MAX || (uint64_t)count * 32u > SIZE_MAX
        || (uint64_t)count * sizeof *requests > SIZE_MAX) return false;
    purr_asset_fp_selected *selected = malloc((size_t)scratch_size);
    if (!selected) return false;
    purr_memory_sync(); // Before clearing memory a WebAssembly worker just grew
    memset(selected, 0, (size_t)scratch_size);
    uint32_t *index = (uint32_t *)(void *)(selected + count);
    const uint32_t mask = (uint32_t)slots - 1u;
    bool ok = true;
    for (uint32_t i = 0; ok && i < count; i++) {
        if ((!requests[i].qualified) == (!requests[i].id)) {
            if (failed) *failed = i;
            ok = false;
            break;
        }
        if (requests[i].id) memcpy(selected[i].name, requests[i].id, sizeof selected[i].name);
        else purr_sha256_of(requests[i].qualified, strlen(requests[i].qualified), selected[i].name);
        uint32_t place = purr_asset_fp_u32(selected[i].name) & mask;
        while (index[place]) {
            if (!memcmp(selected[index[place] - 1u].name, selected[i].name, sizeof selected[i].name)) {
                if (failed) *failed = i;
                ok = false; // The caller must select a set of unique names.
                break;
            }
            place = (place + 1u) & mask;
        }
        if (ok) index[place] = i + 1u;
    }
    for (uint32_t i = 0; ok && i < h.entries; i++) {
        const uint8_t *name = bytes + sizeof h + (size_t)i * sizeof(purr_pack_entry);
        uint32_t place = purr_asset_fp_u32(name) & mask;
        while (index[place]) {
            purr_asset_fp_selected *s = &selected[index[place] - 1u];
            if (!memcmp(name, s->name, sizeof s->name)) {
                s->entry = s->entry ? UINT32_MAX : i + 1u;
                break;
            }
            place = (place + 1u) & mask;
        }
    }
    const purr_asset_fp_region region = {bytes + h.region_at, h.region_size};
    for (uint32_t i = 0; ok && i < count; i++) {
        purr_pack_entry e;
        uint8_t digest[32];
        if (!selected[i].entry || selected[i].entry == UINT32_MAX) ok = false;
        else {
            memcpy(&e, bytes + sizeof h + (size_t)(selected[i].entry - 1u) * sizeof e, sizeof e);
            ok = e.kind == requests[i].desc.kind && purr_asset_fp_entry(&region, &e, &requests[i].desc, digest)
                && (!expected || !memcmp(digest, expected[i], sizeof digest));
        }
        if (!ok) {
            if (failed) *failed = i;
        } else if (out) memcpy(out[i], digest, sizeof digest);
    }
    free(selected);
    return ok;
}
