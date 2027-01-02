#include "asset_store.h"

#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "purr/nan.h"
#include "purr/pack.h"
#include "purr/sha256.h"
#include "purr/skinned_data.h"

static atomic_flag pack_lock = ATOMIC_FLAG_INIT;
static purr_asset_pool *current;

static uint32_t slot_of(const uint8_t id[32], const uint32_t slots)
{
    uint32_t word;
    memcpy(&word, id, sizeof word);
    return word & (slots - 1u);
}

static purr_asset_entry *entry_of(purr_asset_pool *pool, const uint8_t id[32])
{
    uint32_t at = slot_of(id, pool->slots);
    while (pool->entries[at].data && memcmp(pool->entries[at].data->id, id, 32) != 0) at = (at + 1u) & (pool->slots - 1u);
    return &pool->entries[at];
}

void purr_asset_retain(purr_asset_data *data)
{
    if (data) __atomic_add_fetch(&data->refs, 1u, __ATOMIC_RELAXED);
}

void purr_asset_release(purr_asset_data *data)
{
    if (data && __atomic_sub_fetch(&data->refs, 1u, __ATOMIC_ACQ_REL) == 0) free(data);
}

void purr_asset_pool_retain(purr_asset_pool *pool)
{
    if (pool) __atomic_add_fetch(&pool->refs, 1u, __ATOMIC_RELAXED);
}

void purr_asset_pool_release(purr_asset_pool *pool)
{
    if (!pool || __atomic_sub_fetch(&pool->refs, 1u, __ATOMIC_ACQ_REL) != 0) return;
    for (uint32_t i = 0; i < pool->slots; i++) {
        purr_asset_release(pool->entries[i].data);
        free(pool->entries[i].blocks);
    }
    free(pool);
}

static void append(purr_asset_entry *entry, const uint64_t block)
{
    if (entry->users == entry->room) {
        const uint32_t room = entry->room ? entry->room * 2u : 4u;
        uint64_t *blocks = purr_alloc((size_t)room * sizeof *blocks);
        if (entry->users) memcpy(blocks, entry->blocks, (size_t)entry->users * sizeof *blocks);
        free(entry->blocks);
        entry->blocks = blocks;
        entry->room = room;
    }
    entry->blocks[entry->users++] = block;
}

static purr_asset_entry copied(const purr_asset_entry entry)
{
    purr_asset_entry made = {.data = entry.data};
    purr_asset_retain(made.data);
    for (uint32_t i = 0; i < entry.users; i++) append(&made, entry.blocks[i]);
    return made;
}

static void remove_block(purr_asset_entry *entry, const uint64_t block)
{
    for (uint32_t i = 0; i < entry->users; i++) {
        if (entry->blocks[i] != block) continue;
        entry->blocks[i] = entry->blocks[--entry->users];
        return;
    }
}

static void lease(purr_asset_pool *pool, const purr_asset_data *data, const uint64_t block, const bool add)
{
    const uint64_t id = purr_hash(data->id, sizeof data->id);
    const uint64_t hash = purr_hash_more(id, &block, sizeof block);
    if (add) { pool->leases += hash; pool->descriptors++; }
    else { pool->leases -= hash; pool->descriptors--; }
}

static purr_asset_pool *changed(const purr_asset_pool *was, purr_asset_data *data, const uint64_t block, const int change)
{
    uint32_t count = was ? was->count : 0u;
    const purr_asset_entry *old = was ? entry_of((purr_asset_pool *)(uintptr_t)was, data->id) : NULL;
    const uint32_t users = old && old->data ? old->users : 0u;
    if (change > 0 && users == 0) count++;
    if (change < 0 && users == 1u) count--;
    uint32_t slots = 8u;
    while (slots / 2u < count) slots *= 2u;
    purr_asset_pool *pool = purr_alloc_zeroed(1, sizeof *pool + (size_t)slots * sizeof *pool->entries);
    pool->refs = 1;
    pool->count = count;
    pool->slots = slots;
    pool->leases = was ? was->leases : 0;
    pool->descriptors = was ? was->descriptors : 0;
    lease(pool, data, block, change > 0);
    for (uint32_t i = 0; was && i < was->slots; i++) {
        purr_asset_entry item = was->entries[i];
        if (!item.data || memcmp(item.data->id, data->id, 32) == 0) continue;
        *entry_of(pool, item.data->id) = copied(item);
    }
    const uint32_t next = change > 0 ? users + 1u : users - 1u;
    if (next) {
        purr_asset_entry item = old && old->data ? copied(*old) : (purr_asset_entry){.data = data};
        if (!old || !old->data) purr_asset_retain(data);
        if (change > 0) append(&item, block); else remove_block(&item, block);
        *entry_of(pool, data->id) = item;
    }
    return pool;
}

static void replace(purr_heap *heap, purr_asset_pool *pool)
{
    purr_heap_use(heap);
    purr_asset_pool *was = __atomic_load_n(&heap->assets, __ATOMIC_ACQUIRE);
    if (was) {
        // Retirement belongs to this heap, not the shared immutable pool.
        purr_asset_retired *item = purr_alloc(sizeof *item);
        *item = (purr_asset_retired){was, __atomic_load_n(&heap->assets_retired, __ATOMIC_ACQUIRE)};
        __atomic_store_n(&heap->assets_retired, item, __ATOMIC_RELEASE);
    }
    __atomic_store_n(&heap->assets, pool, __ATOMIC_RELEASE);
}

void purr_asset_settle(purr_heap *heap)
{
    while (heap->assets_retired) {
        purr_asset_retired *item = heap->assets_retired;
        heap->assets_retired = item->next;
        purr_asset_pool_release(item->pool);
        free(item);
    }
}

purr_asset_data *purr_asset_find(const purr_heap *heap, const uint8_t id[32])
{
    purr_asset_pool *pool = __atomic_load_n(&heap->assets, __ATOMIC_ACQUIRE);
    purr_asset_data *data = pool ? entry_of(pool, id)->data : NULL;
    // A local value may still name a just-released field until the routine ends.
    for (purr_asset_retired *old = __atomic_load_n(&heap->assets_retired, __ATOMIC_ACQUIRE);
         !data && old; old = old->next) data = entry_of(old->pool, id)->data;
    return data;
}

void purr_asset_use(purr_heap *heap, purr_asset_data *data, const uint64_t block)
{
    purr_asset_pool *pool = heap->assets;
    purr_asset_entry *entry = pool ? entry_of(pool, data->id) : NULL;
    if (pool && __atomic_load_n(&pool->refs, __ATOMIC_RELAXED) == 1u && entry->data) {
        append(entry, block);
        lease(pool, data, block, true);
        return;
    }
    replace(heap, changed(pool, data, block, 1));
}

void purr_asset_drop(purr_heap *heap, const uint8_t id[32], const uint64_t block)
{
    purr_asset_pool *pool = heap->assets;
    purr_asset_entry *entry = pool ? entry_of(pool, id) : NULL;
    if (!entry || !entry->data) return;
    if (__atomic_load_n(&pool->refs, __ATOMIC_RELAXED) == 1u && entry->users > 1u) {
        remove_block(entry, block);
        lease(pool, entry->data, block, false);
        return;
    }
    replace(heap, changed(pool, entry->data, block, -1));
}

static void identity(const void *bytes, const uint32_t count, const uint32_t element, uint8_t out[32])
{
    const uint32_t shape[2] = {count, element};
    purr_sha256 hash;
    purr_sha256_init(&hash);
    purr_sha256_add(&hash, "PurrListAsset1", 14);
    purr_sha256_add(&hash, shape, sizeof shape);
    purr_nan_sha256(&hash, bytes, (size_t)count * element);
    purr_sha256_end(&hash, out);
}

static purr_asset_data *make(const void *bytes, const uint32_t count, const uint32_t element, const uint64_t pack_at)
{
    purr_asset_data *data = purr_alloc_zeroed(1, sizeof *data + (size_t)count * element);
    data->refs = 1;
    data->count = count;
    data->element = element;
    data->pack_at = pack_at;
    memcpy(data->bytes, bytes, (size_t)count * element);
    identity(bytes, count, element, data->id);
    // Validation is once, on the immutable owned copy. A raw byte asset may
    // qualify too, but malformed or later detached bytes never inherit it.
    purr_skinned_data_view view;
    if (element == 1u && purr_skinned_data_open(data->bytes, count, &view) && purr_skinned_data_validate(data->bytes, count)) {
        data->skinned = true;
        data->nonnegative = true;
        for (uint32_t i = 0; i < view.channels; i++) {
            purr_skinned_channel_data channel;
            float time, value[4], in[4], out[4];
            if (!purr_skinned_data_channel(&view, i, &channel)
                || !purr_skinned_data_key(&view, &channel, 0, &time, value, in, out)
                || !(time >= 0.0f)) data->nonnegative = false;
        }
        data->version = purr_hash(data->bytes, count);
    }
    return data;
}

purr_asset_data *purr_asset_model(const void *bytes, const uint32_t count)
{
    if (!bytes || count < PURR_SKINNED_HEADER_SIZE || count > PURR_SKINNED_MAX_BYTES) return NULL;
    purr_asset_data *data = make(bytes, count, 1u, 0u);
    if (data->skinned) return data;
    purr_asset_release(data);
    return NULL;
}

purr_asset_data *purr_asset_pack(const purr_list list, const uint32_t element)
{
    if (!purr_pack_holds(list.at) || !element) return NULL;
    const uint64_t offset = purr_handle_offset(list.at);
    const uint8_t *header = purr_pack_span(offset, sizeof(purr_block));
    if (!header) return NULL;
    purr_block block;
    memcpy(&block, header, sizeof block);
    if (!block.a || block.a > INT32_MAX || block.b != block.a || (uint64_t)block.a * element > SIZE_MAX / 2u) return NULL;
    const uint8_t *bytes = purr_pack_span(offset + sizeof(purr_block), (uint64_t)block.a * element);
    if (!bytes) return NULL;
    while (atomic_flag_test_and_set_explicit(&pack_lock, memory_order_acquire)) {}
    purr_asset_data *found = NULL;
    for (uint32_t i = 0; current && i < current->slots; i++) {
        purr_asset_data *data = current->entries[i].data;
        if (data && data->pack_at == offset && data->element == element) { found = data; break; }
    }
    if (!found) {
        found = make(bytes, block.a, element, offset);
        purr_asset_data *equal = current ? entry_of(current, found->id)->data : NULL;
        if (equal) {
            purr_asset_release(found);
            found = equal;
        } else {
            purr_asset_pool *next = changed(current, found, 0, 1);
            purr_asset_pool_release(current);
            current = next;
            purr_asset_release(found);
        }
    }
    atomic_flag_clear_explicit(&pack_lock, memory_order_release);
    return found;
}

void purr_asset_pack_clear(void)
{
    purr_asset_pool_release(current);
    current = NULL;
}

purr_asset_data *purr_asset_list(const purr_list list)
{
    const purr_block *block = purr_block_at(list.at);
    const purr_heap *heap = list.at ? purr_heap_read(purr_handle_where(list.at)) : NULL;
    if (!heap || !block || block->b != PURR_LIST_ASSET) return NULL;
    purr_asset_data *data = purr_asset_find(heap, (const uint8_t *)(block + 1));
    return data && data->count == block->a ? data : NULL;
}

const void *purr_list_asset_at(const purr_list list, const int32_t i, const uint32_t element)
{
    const purr_asset_data *data = purr_asset_list(list);
    return data && element == data->element && i >= 0 && (uint32_t)i < data->count
               ? data->bytes + (size_t)(uint32_t)i * element : NULL;
}

bool purr_list_asset_id(const purr_list list, const uint32_t element, uint8_t id[32])
{
    if (!list.at || !element) return false;
    const purr_asset_data *data = purr_asset_list(list);
    if (!data && purr_pack_holds(list.at)) data = purr_asset_pack(list, element);
    if (!data || data->element != element) return false;
    memcpy(id, data->id, 32);
    return true;
}

bool purr_list_asset_of(const purr_list list, const uint32_t element, purr_list_asset *asset)
{
    if (!list.at || !element) return false;
    const purr_asset_data *data = purr_asset_list(list);
    if (!data && purr_pack_holds(list.at)) data = purr_asset_pack(list, element);
    if (!data || data->element != element || !data->pack_at
        || !purr_pack_span(data->pack_at, sizeof(purr_block) + (uint64_t)data->count * element)) return false;
    const purr_list there = {purr_handle_of(PURR_IN_SCRATCH, data->pack_at)};
    const purr_asset_data *now = purr_asset_pack(there, element); // A pack loaded since may have another thing there
    if (!now || memcmp(now->id, data->id, 32) != 0) return false;
    *asset = (purr_list_asset){.at = data->pack_at, .count = data->count, .element = element};
    memcpy(asset->id, data->id, 32);
    return true;
}

static purr_asset_data *placed(const uint64_t at, const purr_list_asset *asset)
{
    if (at < PURR_PACK_BASE || at > PURR_HANDLE_OFFSET) return NULL;
    // Its count is looked at first: naming a block hashes it
    purr_block block;
    const uint8_t *header = purr_pack_span(at, sizeof block);
    if (!header) return NULL;
    memcpy(&block, header, sizeof block);
    if (block.a != asset->count) return NULL;
    purr_asset_data *data = purr_asset_pack((purr_list){purr_handle_of(PURR_IN_SCRATCH, at)}, asset->element);
    return data && data->count == asset->count && memcmp(data->id, asset->id, 32) == 0 ? data : NULL;
}

// The pack's data of an asset another machine named
static purr_asset_data *asset_named(const purr_list_asset *asset)
{
    if (!asset->count || !asset->element) return NULL;
    purr_asset_data *data = placed(asset->at, asset);
    const purr_pack_entry *e;
    for (uint32_t i = 0; !data && (e = purr_pack_entry_at(i)) != NULL; i++) {
        if (e->kind == PURR_PACK_BYTES) data = placed(purr_handle_offset(purr_pack_handle(e)), asset);
    }
    return data;
}

purr_list purr_list_of_asset(const purr_list_asset *asset)
{
    purr_pack_use();
    const purr_asset_data *data = asset_named(asset);
    return data ? (purr_list){purr_handle_of(PURR_IN_SCRATCH, data->pack_at)} : (purr_list){0};
}

// An entry's bytes before its payload, as packed: its ID, count, element's bytes, users and pack place.
#define ASSET_HEAD (32u + 3u * 4u + 8u)

uint32_t purr_asset_packed_size(const purr_heap *heap)
{
    uint64_t bytes = 4;
    const purr_asset_pool *pool = heap->assets;
    for (uint32_t i = 0; pool && i < pool->slots; i++) {
        const purr_asset_data *data = pool->entries[i].data;
        if (data) bytes += ASSET_HEAD + (uint64_t)data->count * data->element + (uint64_t)pool->entries[i].users * 8u;
    }
    if (bytes > UINT32_MAX) purr_out_of_memory();
    return (uint32_t)bytes;
}

void purr_asset_pack_heap(const purr_heap *heap, purr_writer *writer, const bool references, const purr_heap *base)
{
    const purr_asset_pool *pool = heap->assets;
    purr_write_u32(writer, pool ? pool->count : 0u);
    for (uint32_t i = 0; pool && i < pool->slots; i++) {
        const purr_asset_entry entry = pool->entries[i];
        if (!entry.data) continue;
        const purr_asset_data *data = entry.data;
        bool reference = false;
        if (references && data->pack_at && purr_pack_span(data->pack_at, sizeof(purr_block) + (uint64_t)data->count * data->element)) {
            purr_asset_data *now = purr_asset_pack((purr_list){purr_handle_of(PURR_IN_SCRATCH, data->pack_at)}, data->element);
            reference = now && memcmp(now->id, data->id, 32) == 0;
        }
        purr_write_bytes(writer, data->id, 32);
        purr_write_u32(writer, data->count);
        purr_write_u32(writer, data->element);
        purr_write_u32(writer, entry.users);
        const bool from_base = base && purr_asset_find(base, data->id) != NULL;
        purr_write_u64(writer, from_base ? UINT64_MAX : reference ? data->pack_at : 0u);
        if (!reference && !from_base) purr_write_bytes(writer, data->bytes, data->count * data->element);
        for (uint32_t j = 0; j < entry.users; j++) purr_write_u64(writer, entry.blocks[j]);
    }
}

bool purr_asset_unpack_heap(purr_heap *heap, purr_reader *reader, const purr_heap *base)
{
    const uint32_t count = purr_read_u32(reader);
    if (count > (reader->size - reader->at) / ASSET_HEAD) return false;
    for (uint32_t i = 0; i < count; i++) {
        const uint8_t *id = purr_read_bytes(reader, 32);
        const uint32_t elements = purr_read_u32(reader);
        const uint32_t element = purr_read_u32(reader);
        const uint32_t users = purr_read_u32(reader);
        const uint64_t at = purr_read_u64(reader);
        const uint64_t bytes = (uint64_t)elements * element;
        if (reader->failed || !elements || elements > INT32_MAX || !element || bytes > SIZE_MAX / 2u || !users
            || users > (reader->size - reader->at) / 8u) return false;
        purr_asset_data *data;
        if (at == UINT64_MAX) {
            data = base ? purr_asset_find(base, id) : NULL;
            if (!data || data->count != elements || data->element != element) return false;
            purr_asset_retain(data);
        } else if (at) {
            purr_list_asset asset = {.at = at, .count = elements, .element = element};
            memcpy(asset.id, id, 32);
            data = asset_named(&asset);
            if (!data) return false;
            purr_asset_retain(data);
        } else {
            const uint8_t *source = bytes <= reader->size - reader->at ? purr_read_bytes(reader, (uint32_t)bytes) : NULL;
            if (!source) return false;
            data = make(source, elements, element, 0);
            if (memcmp(data->id, id, 32) != 0) { purr_asset_release(data); return false; }
        }
        if (purr_asset_find(heap, data->id)) { purr_asset_release(data); return false; }
        if (users > (reader->size - reader->at) / 8u) { purr_asset_release(data); return false; }
        for (uint32_t j = 0; j < users; j++) purr_asset_use(heap, data, purr_read_u64(reader));
        purr_asset_release(data);
    }
    purr_asset_settle(heap);
    return !reader->failed;
}

void purr_asset_origins_retain(purr_asset_origins *origins)
{
    if (origins) __atomic_add_fetch(&origins->refs, 1u, __ATOMIC_RELAXED);
}

void purr_asset_origins_release(purr_asset_origins *origins)
{
    if (!origins || __atomic_sub_fetch(&origins->refs, 1u, __ATOMIC_ACQ_REL)) return; // (A world may be let go of on another thread)
    for (uint32_t i = 0; i < origins->room; i++) purr_asset_release(origins->pages[i].data);
    free(origins);
}

static purr_asset_origins *own_origins(purr_heap *heap, const uint32_t page)
{
    purr_asset_origins *was = heap->origins;
    if (was && __atomic_load_n(&was->refs, __ATOMIC_ACQUIRE) == 1u && page < was->room) return was;
    uint32_t room = was ? was->room : 4u;
    while (room <= page) room *= 2u;
    purr_asset_origins *made = purr_alloc_zeroed(1, sizeof *made + (size_t)room * sizeof *made->pages);
    made->refs = 1;
    made->room = room;
    if (was) {
        memcpy(made->pages, was->pages, (size_t)was->room * sizeof *was->pages);
        for (uint32_t i = 0; i < was->room; i++) purr_asset_retain(was->pages[i].data);
    }
    purr_heap_use(heap);
    heap->origins = made;
    purr_asset_origins_release(was);
    return made;
}

void purr_asset_origin_set(purr_heap *heap, const uint32_t page, const purr_asset_origin origin)
{
    purr_asset_origins *origins = own_origins(heap, page);
    purr_asset_retain(origin.data);
    purr_asset_release(origins->pages[page].data);
    origins->pages[page] = origin;
}

void purr_asset_origin_clear(purr_heap *heap, const uint64_t block)
{
    const uint64_t page = block >> PURR_HEAP_PAGE_SHIFT;
    if (!heap->origins || page >= heap->origins->room || !heap->origins->pages[page].data) return;
    purr_asset_origin_set(heap, (uint32_t)page, (purr_asset_origin){0});
}

const purr_asset_origin *purr_asset_origin_page(const purr_heap *heap, const uint32_t page)
{
    return heap->origins && page < heap->origins->room && heap->origins->pages[page].data
        ? &heap->origins->pages[page] : NULL;
}

void purr_asset_origin_list(purr_heap *heap, const purr_list list, purr_asset_data *data)
{
    if (!data || !list.at || purr_handle_where(list.at) == PURR_IN_SCRATCH) return;
    const purr_block *block = purr_heap_block(heap, purr_handle_offset(list.at));
    if (!(block->b & PURR_LIST_CHUNKED)) return;
    const uint32_t per = PURR_LIST_CHUNK / data->element;
    const uint32_t chunks = block->b & ~PURR_LIST_CHUNKED;
    const uint64_t *directory = (const uint64_t *)(const void *)(block + 1);
    for (uint32_t k = 0; k < chunks; k++) {
        const uint64_t first = (uint64_t)k * per * data->element;
        const uint64_t length = (uint64_t)data->count * data->element;
        if (first >= length) break;
        const uint32_t left = (uint32_t)(length - first);
        const uint32_t count = left < per * data->element ? left : per * data->element;
        purr_asset_origin_set(heap, (uint32_t)(directory[k] >> PURR_HEAP_PAGE_SHIFT), (purr_asset_origin){data, (uint32_t)first, count});
    }
}

bool purr_asset_origin_reference(const purr_asset_origin *origin)
{
    if (!origin || !origin->data->pack_at) return false;
    const purr_asset_data *data = origin->data;
    if (!purr_pack_span(data->pack_at, sizeof(purr_block) + (uint64_t)data->count * data->element)) return false;
    const purr_asset_data *now = purr_asset_pack((purr_list){purr_handle_of(PURR_IN_SCRATCH, data->pack_at)}, data->element);
    return now && memcmp(now->id, data->id, 32) == 0;
}

bool purr_asset_origin_bytes(const purr_asset_origin *origin, void *bytes, const uint32_t size)
{
    if (!origin || size != 1u << PURR_HEAP_PAGE_SHIFT || origin->count > PURR_LIST_CHUNK
        || (uint64_t)origin->first + origin->count > (uint64_t)origin->data->count * origin->data->element) return false;
    memset(bytes, 0, size);
    purr_block header = {.link = purr_block_link(PURR_HEAP_PAGE_SHIFT - 4u, 0)};
    memcpy(bytes, &header, sizeof header);
    memcpy((uint8_t *)bytes + sizeof header, origin->data->bytes + origin->first, origin->count);
    return true;
}

// Check registered descriptors before received state is published. Live grid
// chunks overwrite allocation headers with cells, so never scan all heap bytes
// as headers. Free/pending blocks are checked separately and cannot be leased.
bool purr_asset_validate_heap(const purr_heap *heap)
{
    const purr_asset_pool *pool = heap->assets;
    if (!pool || !pool->count) return true; // Ordinary heaps retain their existing unpack path.
    const uint64_t extent = (uint64_t)heap->pages << PURR_HEAP_PAGE_SHIFT;
    if (pool && pool->count > extent / 64u) return false;
    const uint64_t cells = (extent + 15u) / 16u;
    if ((cells + 7u) / 8u + 1u > SIZE_MAX) return false;
    uint8_t *released = purr_alloc_zeroed((size_t)((cells + 7u) / 8u + 1u), 1u);
    bool ok = true;
    // The blocks waiting to be freed (each page's free ones are its own, purr_heap_handed_out)
    for (uint64_t at = heap->pending; ok && at;) {
        if (at % 16u || !purr_heap_has(heap, at, sizeof(purr_block))) { ok = false; break; }
        const uint64_t cell = at / 16u;
        const uint8_t bit = (uint8_t)(1u << (cell % 8u));
        if (released[cell / 8u] & bit) { ok = false; break; }
        released[cell / 8u] |= bit;
        at = purr_block_next(purr_heap_block(heap, at));
    }
    for (uint32_t i = 0; ok && pool && i < pool->slots; i++) {
        const purr_asset_entry entry = pool->entries[i];
        for (uint32_t j = 0; ok && entry.data && j < entry.users; j++) {
            const uint64_t at = entry.blocks[j];
            if (at % 16u || !purr_heap_has(heap, at, 64u) || !purr_heap_handed_out(heap, at, 2u)) { ok = false; break; }
            const uint64_t cell = at / 16u;
            const uint8_t bit = (uint8_t)(1u << (cell % 8u));
            if (released[cell / 8u] & bit) { ok = false; break; }
            released[cell / 8u] |= bit;
            const purr_block *block = purr_heap_block(heap, at);
            if (purr_block_class(block) != 2u || block->b != PURR_LIST_ASSET || block->a != entry.data->count
                || memcmp(block + 1, entry.data->id, 32) != 0) ok = false;
        }
    }
    free(released);
    return ok;
}
