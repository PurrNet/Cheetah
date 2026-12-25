#pragma once

#include "purr/heap.h"
#include "purr/list.h"

// Immutable list payloads. IDs describe element layout, count and exact bytes;
// neither pack offsets nor pointers enter simulation storage.
typedef struct purr_asset_data {
    uint32_t refs, count, element;
    uint64_t pack_at; // Its block's place in the pack's region, as a handle's offset: 0 for none
    uint8_t id[32];
    uint64_t version;
    bool skinned, nonnegative;
    _Alignas(16) uint8_t bytes[];
} purr_asset_data;

typedef struct purr_asset_entry {
    purr_asset_data *data;
    uint32_t users, room;
    uint64_t *blocks; // Descriptor offsets, outside pages; grids reuse headers as cells.
} purr_asset_entry;

typedef struct purr_asset_pool {
    uint32_t refs, count, slots, descriptors;
    uint64_t leases; // Cached commutative descriptor ID/location hash.
    purr_asset_entry entries[];
} purr_asset_pool;

typedef struct purr_asset_retired {
    purr_asset_pool *pool;
    struct purr_asset_retired *next;
} purr_asset_retired;

purr_asset_data *purr_asset_pack(purr_list list, uint32_t element);
// A new caller-owned immutable canonical model, or NULL for invalid bytes.
// Not registered globally; attach it to a heap, then release this reference.
purr_asset_data *purr_asset_model(const void *bytes, uint32_t count);
purr_asset_data *purr_asset_find(const purr_heap *heap, const uint8_t id[32]);
purr_asset_data *purr_asset_list(purr_list list);
void purr_asset_use(purr_heap *heap, purr_asset_data *data, uint64_t block);
void purr_asset_drop(purr_heap *heap, const uint8_t id[32], uint64_t block);
void purr_asset_pool_retain(purr_asset_pool *pool);
void purr_asset_pool_release(purr_asset_pool *pool);
void purr_asset_settle(purr_heap *heap);
void purr_asset_retain(purr_asset_data *data);
void purr_asset_release(purr_asset_data *data);
void purr_asset_pack_clear(void);

uint32_t purr_asset_packed_size(const purr_heap *heap);
void purr_asset_pack_heap(const purr_heap *heap, purr_writer *writer, bool references, const purr_heap *base);
bool purr_asset_unpack_heap(purr_heap *heap, purr_reader *reader, const purr_heap *base);
bool purr_asset_validate_heap(const purr_heap *heap);

// Serialization hints for detached page-sized list chunks. They are outside
// match state; arbitrary edits still read/write ordinary owned pages.
typedef struct purr_asset_origin {
    purr_asset_data *data;
    uint32_t first, count; // Source bytes after a normal chunk header.
} purr_asset_origin;
typedef struct purr_asset_origins {
    uint32_t refs, room;
    purr_asset_origin pages[];
} purr_asset_origins;
void purr_asset_origins_retain(purr_asset_origins *origins);
void purr_asset_origins_release(purr_asset_origins *origins);
void purr_asset_origin_clear(purr_heap *heap, uint64_t block);
void purr_asset_origin_set(purr_heap *heap, uint32_t page, purr_asset_origin origin);
void purr_asset_origin_list(purr_heap *heap, purr_list list, purr_asset_data *data);
const purr_asset_origin *purr_asset_origin_page(const purr_heap *heap, uint32_t page);
bool purr_asset_origin_reference(const purr_asset_origin *origin);
bool purr_asset_origin_bytes(const purr_asset_origin *origin, void *bytes, uint32_t size);
