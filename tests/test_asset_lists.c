#include <stdlib.h>
#include <string.h>

#include "purr/list.h"
#include "purr/pack.h"
#include "purr/sha256.h"
#include "purr_test.h"

#define ASSET_BYTES 130123u

static uint8_t *asset_pack(size_t *size, uint8_t *values)
{
    uint32_t state = 17;
    for (uint32_t i = 0; i < ASSET_BYTES; i++) {
        state ^= state << 13; state ^= state >> 17; state ^= state << 5;
        values[i] = (uint8_t)state;
    }
    uint8_t id[32];
    purr_sha256_of(values, ASSET_BYTES, id);
    purr_pack_builder builder = {0};
    uint32_t chars;
    const uint64_t at = purr_pack_bytes(&builder, id, values, ASSET_BYTES, &chars);
    purr_pack_name(&builder, "bytes", PURR_PACK_BYTES, at, ASSET_BYTES, 0);
    return purr_pack_end(&builder, size);
}

static purr_list packed_bytes(void)
{
    const purr_pack_entry *entry = purr_pack_find("bytes", PURR_PACK_BYTES);
    return (purr_list){purr_handle_of(PURR_IN_SCRATCH, PURR_PACK_BASE | entry->offset)};
}

static uint8_t *delta(const purr_heaps *heap, const purr_heaps *base, const uint8_t *need,
    const uint32_t need_size, const bool assets, uint32_t *size)
{
    purr_delta_writer writer;
    purr_delta_begin(&writer, base != NULL, need, need_size, purr_heaps_hash(0, heap));
    writer.assets = assets;
    purr_heaps_pack_delta(heap, base, &writer);
    return purr_delta_end(&writer, size);
}

static bool undelta(purr_heaps *heap, const purr_heaps *base, const uint8_t *bytes, const uint32_t size)
{
    purr_delta_reader reader;
    uint64_t hash;
    return purr_delta_open(&reader, bytes, size, base != NULL, &hash)
        && purr_heaps_unpack_delta(heap, base, &reader) && reader.bytes.at == size
        && purr_heaps_hash(0, heap) == hash;
}

PURR_TEST(asset_lists_share_immutable_values_detach_and_survive_pack_unload)
{
    uint8_t *values = malloc(ASSET_BYTES);
    size_t size;
    uint8_t *pack = asset_pack(&size, values);
    PURR_REQUIRE(purr_pack_load(pack, size));
    purr_pack_use();
    purr_heaps heap = {0}, snapshot = {0}, back = {0};
    purr_text_use(&heap, NULL);
    purr_list lists[100] = {{0}};
    const purr_list source = packed_bytes();
    for (uint32_t i = 0; i < 100u; i++) purr_list_set(&lists[i], source, 1u, PURR_IN_MATCH);
    PURR_CHECK(purr_heaps_of(&heap, 0u)->taken < 8192u);
    const purr_handle kept_at = lists[0].at;
    const uint64_t kept_used = purr_heaps_of(&heap, 0u)->most;
    for (uint32_t i = 0; i < 100u; i++) purr_list_set(&lists[0], source, 1u, PURR_IN_MATCH);
    PURR_CHECK(lists[0].at == kept_at && purr_heaps_of(&heap, 0u)->most == kept_used && !purr_heaps_of(&heap, 0u)->pending);
    const void *shared = purr_list_at(lists[0], 0, 1u);
    for (uint32_t i = 0; i < 100u; i++) PURR_CHECK(purr_list_at(lists[i], 0, 1u) == shared);
    PURR_CHECK(!purr_list_at_mut(lists[0], 0, 1u));
    const uint64_t original = purr_heaps_hash(0, &heap);
    purr_heaps_copy(&snapshot, &heap);
    purr_list local = purr_list_copy(lists[0], 1u);
    purr_list_prepare(&local, 1u, PURR_IN_SCRATCH);
    *(uint8_t *)purr_list_at_mut(local, 3, 1u) ^= 255u;
    PURR_CHECK(purr_heaps_hash(0, &heap) == original);
    purr_list_prepare(&lists[0], 1u, PURR_IN_MATCH);
    *(uint8_t *)purr_list_at_mut(lists[0], 3, 1u) ^= 7u;
    PURR_CHECK(*(const uint8_t *)purr_list_at(lists[1], 3, 1u) == values[3]);
    PURR_CHECK(*(const uint8_t *)purr_list_read(&snapshot, lists[1], 3, 1u) == values[3]);
    purr_list_resize(&lists[2], 7, 1u, PURR_IN_MATCH);
    purr_list_out out;
    purr_list_out_begin(&out, 1u);
    purr_list_out_room(&out, 0);
    purr_list_out_end(&out, &lists[3], PURR_IN_MATCH);
    PURR_CHECK(!lists[3].at);
    const uint32_t bytes_size = purr_heaps_packed_size(&heap);
    uint8_t *bytes = malloc(bytes_size);
    purr_writer writer = {bytes, bytes_size, 0, false, false};
    purr_heaps_pack(&heap, &writer);
    PURR_REQUIRE(!writer.overflow && writer.size == bytes_size);
    purr_pack_unload();
    PURR_CHECK(!memcmp(purr_list_at(lists[1], 0, 1u), values, ASSET_BYTES));
    purr_reader reader = {bytes, bytes_size, 0, false};
    PURR_REQUIRE(purr_heaps_unpack(&back, &reader));
    PURR_CHECK(reader.at == bytes_size && purr_heaps_hash(0, &back) == purr_heaps_hash(0, &heap));
    PURR_CHECK(!memcmp(purr_list_read(&back, lists[1], 0, 1u), values, ASSET_BYTES));
    purr_heaps_free(&heap);
    PURR_CHECK(!memcmp(purr_list_read(&snapshot, lists[1], 0, 1u), values, ASSET_BYTES));
    purr_heaps_free(&snapshot); purr_heaps_free(&back);
    purr_text_use(NULL, NULL); purr_scratch_reset(0);
    free(bytes); free(pack); free(values);
}

PURR_TEST(asset_lists_transfer_references_sparse_patches_and_full_fallback)
{
    uint8_t *values = malloc(ASSET_BYTES);
    size_t pack_size;
    uint8_t *pack = asset_pack(&pack_size, values);
    PURR_REQUIRE(purr_pack_load(pack, pack_size));
    purr_pack_use();
    purr_heaps heap = {0}, back = {0}, snapshot = {0};
    purr_text_use(&heap, NULL);
    purr_list list = {0}, other = {0};
    purr_list_set(&list, packed_bytes(), 1u, PURR_IN_MATCH);
    purr_list_set(&other, packed_bytes(), 1u, PURR_IN_MATCH);
    uint32_t ref_size, full_size;
    uint8_t *reference = delta(&heap, NULL, NULL, 0, true, &ref_size);
    uint8_t *full = delta(&heap, NULL, NULL, 0, false, &full_size);
    PURR_CHECK(ref_size < 256u && full_size > ASSET_BYTES);
    PURR_REQUIRE(undelta(&back, NULL, reference, ref_size));
    purr_heaps_free(&back);
    // Every incomplete reference packet rejects cleanly, including identity and shape records.
    for (uint32_t end = 0; end < ref_size; end++) {
        PURR_CHECK(!undelta(&back, NULL, reference, end));
        purr_heaps_free(&back);
    }
    // A sender cannot supply false leases or unknown descriptor identities.
    uint8_t *spoiled = malloc(ref_size);
    memcpy(spoiled, reference, ref_size);
    const uint32_t one = 1;
    memcpy(spoiled + 53u, &one, sizeof one);
    PURR_CHECK(!undelta(&back, NULL, spoiled, ref_size));
    purr_heaps_free(&back);
    // Also remove the omitted lease's wire offset, leaving otherwise valid
    // dictionary/page framing. The authenticated registry must still reject it.
    memcpy(spoiled, reference, 65u);
    memcpy(spoiled + 53u, &one, sizeof one);
    memcpy(spoiled + 65u, reference + 69u, ref_size - 69u);
    PURR_CHECK(!undelta(&back, NULL, spoiled, ref_size - 4u));
    purr_heaps_free(&back);
    free(spoiled);
    purr_heaps_copy(&snapshot, &heap);
    ((uint8_t *)(purr_heap_write(purr_heaps_of(&snapshot, 0u), purr_handle_offset(list.at)) + 1))[0] ^= 1u;
    uint32_t bad_size;
    uint8_t *bad = delta(&snapshot, NULL, NULL, 0, true, &bad_size);
    PURR_CHECK(!undelta(&back, NULL, bad, bad_size));
    purr_heaps_free(&back); purr_heaps_free(&snapshot); free(bad);
    free(reference); free(full);
    purr_list_prepare(&list, 1u, PURR_IN_MATCH);
    *(uint8_t *)purr_list_at_mut(list, 50000, 1u) ^= 1u;
    reference = delta(&heap, NULL, NULL, 0, true, &ref_size);
    full = delta(&heap, NULL, NULL, 0, false, &full_size);
    PURR_CHECK(ref_size < 2048u && full_size > ASSET_BYTES * 2u);
    PURR_REQUIRE(undelta(&back, NULL, reference, ref_size));
    PURR_CHECK(*(const uint8_t *)purr_list_read(&back, list, 50000, 1u) == (uint8_t)(values[50000] ^ 1u));
    purr_heaps_free(&back);
    purr_heaps_copy(&snapshot, &heap);
    *(uint8_t *)purr_list_at_mut(list, 50001, 1u) ^= 4u;
    uint32_t changed_size;
    uint8_t *changed = delta(&heap, &snapshot, NULL, 0, true, &changed_size);
    PURR_REQUIRE(undelta(&back, &snapshot, changed, changed_size));
    purr_heaps_free(&back); free(changed);
    purr_writer hashes = {.grows = true};
    purr_heaps_hash_pages(&heap, &hashes);
    uint8_t needs[512];
    purr_needs need;
    purr_needs_begin(&need, hashes.data, hashes.size, needs, sizeof needs);
    purr_heaps_need_pages(&snapshot, &need);
    const uint32_t need_size = purr_needs_end(&need);
    changed = delta(&heap, NULL, needs, need_size, true, &changed_size);
    PURR_REQUIRE(undelta(&back, &snapshot, changed, changed_size));
    purr_heaps_free(&back); free(changed); free(hashes.data);
    purr_pack_unload();
    PURR_CHECK(!undelta(&back, NULL, reference, ref_size));
    purr_heaps_free(&back);
    // An explicit shared base already owns the immutable dictionary, even
    // without a loaded pack. Reuse it rather than sending the payload again.
    changed = delta(&heap, &snapshot, NULL, 0, false, &changed_size);
    PURR_CHECK(changed_size < 2048u);
    PURR_REQUIRE(undelta(&back, &snapshot, changed, changed_size));
    PURR_CHECK(*(const uint8_t *)purr_list_read(&back, other, 0, 1u) == values[0]);
    purr_heaps_free(&back); free(changed);
    PURR_REQUIRE(undelta(&back, NULL, full, full_size));
    purr_heaps_free(&back);
    free(reference); free(full);
    PURR_REQUIRE(purr_pack_load(pack, pack_size));
    purr_pack_use();
    // Dense replacement must choose ordinary full regions when they encode smaller.
    for (uint32_t i = 0; i < ASSET_BYTES; i++) *(uint8_t *)purr_list_at_mut(list, (int32_t)i, 1u) = 0;
    reference = delta(&heap, NULL, NULL, 0, true, &ref_size);
    full = delta(&heap, NULL, NULL, 0, false, &full_size);
    PURR_REQUIRE(undelta(&back, NULL, reference, ref_size));
    PURR_CHECK(ref_size < 1024u && ref_size <= full_size);
    purr_heaps_free(&back); purr_heaps_free(&snapshot); purr_heaps_free(&heap);
    purr_pack_unload(); purr_text_use(NULL, NULL); purr_scratch_reset(0);
    free(reference); free(full); free(pack); free(values);
}

// The ID C keeps of an asset's list in place of its bytes (purr_list_asset_id): the pack's list and every world's
// descriptor of it give the same 32 bytes, which a snapshot and a world read from bytes keep; a list of the world's own,
// one made from the same bytes, one written once, and one of another element size give none.
PURR_TEST(asset_lists_say_their_content_id)
{
    uint8_t *values = malloc(ASSET_BYTES);
    size_t size;
    uint8_t *pack = asset_pack(&size, values);
    PURR_REQUIRE(purr_pack_load(pack, size));
    purr_pack_use();
    purr_heaps heap = {0}, snapshot = {0}, back = {0};
    purr_text_use(&heap, NULL);
    uint8_t from_pack[32], held[32], again[32], none[32];
    memset(none, 0xA5, sizeof none);
    PURR_REQUIRE(purr_list_asset_id(packed_bytes(), 1u, from_pack));
    purr_list list = {0}, other = {0};
    purr_list_set(&list, packed_bytes(), 1u, PURR_IN_MATCH);
    PURR_REQUIRE(purr_list_asset_id(list, 1u, held));
    PURR_CHECK(!memcmp(held, from_pack, 32));
    purr_heaps_copy(&snapshot, &heap);
    PURR_REQUIRE(purr_list_asset_id(list, 1u, again));
    PURR_CHECK(!memcmp(again, from_pack, 32));
    // Another element size is no reading of these bytes
    uint8_t wrong[32];
    memcpy(wrong, none, 32);
    PURR_CHECK(!purr_list_asset_id(packed_bytes(), 4u, wrong) && !memcmp(wrong, none, 32));
    PURR_CHECK(!purr_list_asset_id(list, 0u, wrong) && !memcmp(wrong, none, 32));
    // A world's own list of the same bytes says none: it's read to be compared
    purr_list_resize(&other, 3, 1u, PURR_IN_MATCH);
    PURR_CHECK(!purr_list_asset_id(other, 1u, wrong) && !memcmp(wrong, none, 32));
    PURR_CHECK(!purr_list_asset_id((purr_list){0}, 1u, wrong) && !memcmp(wrong, none, 32));
    const uint64_t mark = purr_scratch_mark();
    const purr_list made = purr_list_from(values, (int32_t)ASSET_BYTES, 1u);
    PURR_CHECK(!purr_list_asset_id(made, 1u, wrong) && !memcmp(wrong, none, 32));
    purr_scratch_reset(mark);
    // A world read from bytes, with the pack gone, keeps the descriptor and its ID
    const uint32_t bytes_size = purr_heaps_packed_size(&heap);
    uint8_t *bytes = malloc(bytes_size);
    purr_writer writer = {bytes, bytes_size, 0, false, false};
    purr_heaps_pack(&heap, &writer);
    PURR_REQUIRE(!writer.overflow && writer.size == bytes_size);
    purr_pack_unload();
    purr_reader reader = {bytes, bytes_size, 0, false};
    PURR_REQUIRE(purr_heaps_unpack(&back, &reader));
    purr_text_use(&back, NULL);
    memset(again, 0, sizeof again);
    PURR_REQUIRE(purr_list_asset_id(list, 1u, again));
    PURR_CHECK(!memcmp(again, from_pack, 32));
    // Written once, the list is its world's own and says none
    purr_text_use(&heap, NULL);
    purr_list_prepare(&list, 1u, PURR_IN_MATCH);
    *(uint8_t *)purr_list_at_mut(list, 3, 1u) ^= 7u;
    PURR_CHECK(!purr_list_asset_id(list, 1u, wrong) && !memcmp(wrong, none, 32));
    purr_heaps_free(&heap); purr_heaps_free(&snapshot); purr_heaps_free(&back);
    purr_text_use(NULL, NULL); purr_scratch_reset(0);
    free(bytes); free(pack); free(values);
}
