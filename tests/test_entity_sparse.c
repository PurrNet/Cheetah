#include <stdlib.h>
#include <string.h>

#include "purr/entity.h"
#include "purr_test.h"

static purr_entities projected_entities(const purr_entity e)
{
    purr_entities t = {0};
    purr_entity_install(&t, e);
    purr_entity_set_location(&t, e, (purr_location){3, 7});
    purr_entity_set_snaps(&t, e, 2);
    return t;
}

PURR_TEST(entity_projection_reserves_only_known_pages)
{
    const purr_entity e = {(1u << 20) + 123u, 7};
    purr_entities t = projected_entities(e);
    PURR_CHECK(purr_entity_alive(&t, e));
    PURR_CHECK(!purr_entity_alive(&t, (purr_entity){1, 1}));
    PURR_CHECK(purr_entity_is_null(purr_entity_in_slot(&t, 1)));
    PURR_CHECK(purr_entity_location(&t, e).row == 7);
    uint32_t populated = 0;
    for (uint32_t p = 0; p < t.pages; p++) populated += t.page[p] != NULL;
    PURR_CHECK(populated == 1);

    purr_entities snapshot = {0};
    purr_entities_copy(&snapshot, &t);
    purr_entity_snap(&t, e);
    PURR_CHECK(purr_entity_snaps(&snapshot, e) == 2);
    PURR_CHECK(purr_entity_snaps(&t, e) == 3);
    const purr_entity predicted = purr_entity_create(&t);
    PURR_CHECK(purr_entity_slot_index(&t, predicted) == 1);
    PURR_CHECK(!purr_entity_alive(&snapshot, predicted));
    PURR_CHECK(purr_entity_destroy(&t, e));
    PURR_CHECK(purr_entity_alive(&snapshot, e));
    PURR_CHECK(purr_entity_slot_index(&t, purr_entity_create(&t)) == 0);
    purr_entities_free(&snapshot);
    purr_entities_free(&t);
}

PURR_TEST(entity_projection_roundtrips_sparse_pages_and_deltas)
{
    const purr_entity e = {(1u << 20) + 123u, 7};
    purr_entities t = projected_entities(e);
    const uint64_t expected = purr_entities_hash(123, &t);
    const uint32_t size = purr_entities_packed_size(&t);
    PURR_CHECK(size < 4096);
    uint8_t *bytes = purr_alloc(size);
    purr_writer out = {bytes, size, 0, false, false};
    purr_entities_pack(&t, &out);
    PURR_REQUIRE(!out.overflow && out.size == size);
    purr_entities loaded = {0};
    purr_reader in = {bytes, size, 0, false};
    PURR_REQUIRE(purr_entities_unpack(&loaded, &in));
    PURR_CHECK(in.at == size && purr_entities_hash(123, &loaded) == expected);
    PURR_CHECK(loaded.pages == 1 && loaded.next_unused == 1);

    const uint32_t cuts[] = {0, 4, 8, 12, 16, 20, size - 1u};
    for (uint32_t i = 0; i < sizeof cuts / sizeof cuts[0]; i++) {
        purr_entities broken = {0};
        purr_reader cut = {bytes, cuts[i], 0, false};
        PURR_CHECK(!purr_entities_unpack(&broken, &cut));
        purr_entities_free(&broken);
    }

    purr_entity_snap(&t, e);
    purr_delta_writer delta;
    purr_delta_begin(&delta, true, NULL, 0, 91);
    purr_entities_pack_delta(&t, &loaded, &delta);
    uint32_t delta_size;
    uint8_t *packet = purr_delta_end(&delta, &delta_size);
    PURR_CHECK(delta_size < 256);
    purr_delta_reader reader;
    uint64_t hash = 0;
    purr_entities repaired = {0};
    PURR_REQUIRE(purr_delta_open(&reader, packet, delta_size, true, &hash));
    PURR_REQUIRE(purr_entities_unpack_delta(&repaired, &loaded, &reader));
    PURR_CHECK(hash == 91 && !reader.bytes.failed && reader.bytes.at == delta_size);
    PURR_CHECK(purr_entity_snaps(&repaired, e) == 3);
    PURR_CHECK(purr_entities_hash(123, &repaired) == purr_entities_hash(123, &t));
    free(packet);

    purr_writer hashes = {.grows = true};
    purr_entities_hash_pages(&t, &hashes);
    PURR_CHECK(hashes.size < 32);
    uint8_t needed[16];
    purr_needs needs;
    purr_needs_begin(&needs, hashes.data, hashes.size, needed, sizeof needed);
    purr_entities_need_pages(&loaded, &needs);
    const uint32_t need_size = purr_needs_end(&needs);
    purr_delta_begin(&delta, false, needed, need_size, 92);
    purr_entities_pack_delta(&t, NULL, &delta);
    packet = purr_delta_end(&delta, &delta_size);
    purr_entities by_need = {0};
    PURR_REQUIRE(purr_delta_open(&reader, packet, delta_size, true, &hash));
    PURR_REQUIRE(purr_entities_unpack_delta(&by_need, &loaded, &reader));
    PURR_CHECK(purr_entity_snaps(&by_need, e) == 3);
    PURR_CHECK(purr_entities_hash(123, &by_need) == purr_entities_hash(123, &t));
    free(hashes.data);
    free(packet);
    purr_entities_free(&by_need);
    free(bytes);
    purr_entities_free(&repaired);
    purr_entities_free(&loaded);
    purr_entities_free(&t);
}

// Rebuild the entity hash from the keys the fixture issued, independent of the index and its cached sum.
static uint64_t expected_clock_hash(const purr_entities *t, uint32_t count)
{
    uint64_t born = 0;
    for (uint32_t i = 0; i < count; ++i) {
        const purr_entity key = {t->key_clock, i};
        born += purr_hash_end(purr_entity_hash(PURR_HASH_START, key));
    }
    uint64_t h = purr_hash_more(5, &t->next_unused, sizeof t->next_unused);
    h = purr_hash_more(h, &t->free_head, sizeof t->free_head);
    h = purr_hash_more(h, &t->key_clock, sizeof t->key_clock);
    h = purr_hash_more(h, &t->unkeyed_next, sizeof t->unkeyed_next);
    h = purr_hash_more(h, &count, sizeof count);
    h = purr_hash_more(h, &born, sizeof born);
    for (uint32_t i = 0; i < t->pages; ++i) {
        const uint64_t page = purr_entities_slot_page_hash(t, i);
        h = purr_hash_more(h, &page, sizeof page);
    }
    return h;
}

PURR_TEST(entity_clock_hash_preserves_destroyed_births_and_forks)
{
    purr_entities t = {0}, fork = {0};
    PURR_CHECK(purr_entities_hash(5, &t) == expected_clock_hash(&t, 0));
    for (uint32_t i = 0; i < 4096; ++i)
        purr_entity_create_key(&t, (purr_entity){1, i});
    PURR_REQUIRE(purr_entity_destroy(&t, (purr_entity){1, 128}));
    const uint64_t original = expected_clock_hash(&t, 4096);
    PURR_CHECK(purr_entities_hash(5, &t) == original);
    purr_entities_copy(&fork, &t);
    purr_entity_create_key(&fork, (purr_entity){1, 4096});
    PURR_CHECK(purr_entities_hash(5, &fork) == expected_clock_hash(&fork, 4097));
    purr_entity_create_key(&fork, (purr_entity){2, 0});
    PURR_CHECK(purr_entities_hash(5, &fork) == expected_clock_hash(&fork, 1));
    PURR_CHECK(purr_entities_hash(5, &t) == original);
    purr_entities_free(&fork);
    purr_entities_free(&t);
}

PURR_TEST(entity_repeated_snapshot_replaces_changed_index_pages)
{
    purr_entities source = {0}, kept = {0}, empty = {0};
    for (uint32_t i = 0; i < 4096; ++i)
        purr_entity_create_key(&source, (purr_entity){1, i});
    purr_entities_copy(&kept, &source);
    purr_entities_copy(&kept, &source);
    const purr_entity original = {1, 42}, local = {1, 4096}, remote = {1, 4097};
    PURR_REQUIRE(purr_entity_destroy(&kept, original));
    purr_entity_create_key(&kept, local);
    purr_entity_create_key(&source, remote);
    PURR_CHECK(purr_entity_alive(&source, original));
    PURR_CHECK(!purr_entity_alive(&source, local));
    PURR_CHECK(!purr_entity_alive(&kept, remote));
    purr_entities_copy(&kept, &source);
    purr_entities_free(&source);
    PURR_CHECK(purr_entity_alive(&kept, original));
    PURR_CHECK(purr_entity_alive(&kept, remote));
    PURR_CHECK(!purr_entity_alive(&kept, local));
    purr_entity_create_key(&kept, local);
    PURR_CHECK(purr_entities_hash(5, &kept) == expected_clock_hash(&kept, 4098));
    purr_entities_copy(&kept, &empty);
    PURR_CHECK(purr_entities_hash(5, &kept) == purr_entities_hash(5, &empty));
    PURR_CHECK(!purr_entity_alive(&kept, original));
    purr_entities_free(&kept);
    purr_entities_free(&empty);
}

PURR_TEST(entity_clock_registry_delta_preserves_large_seeded_baselines)
{
    purr_entities base = {0}, current = {0}, loaded = {0};
    for (uint32_t i = 0; i < 20000; i++) purr_entity_create_key(&base, (purr_entity){1, 2u + i * 2u});
    purr_writer hashes = {.grows = true};
    purr_entities_hash_pages(&base, &hashes);
    uint8_t needs_bytes[256];
    purr_needs needs;
    purr_needs_begin(&needs, hashes.data, hashes.size, needs_bytes, sizeof needs_bytes);
    purr_entities_need_pages(&base, &needs);
    const uint32_t need_size = purr_needs_end(&needs);
    purr_delta_writer by_need;
    purr_delta_begin(&by_need, false, needs_bytes, need_size, 36);
    purr_entities_pack_delta(&base, NULL, &by_need);
    uint32_t need_packet_size;
    uint8_t *need_packet = purr_delta_end(&by_need, &need_packet_size);
    PURR_REQUIRE(need_packet_size < 256); // The receiver already has all 320KB of keys.
    purr_delta_reader need_reader;
    uint64_t need_hash;
    PURR_REQUIRE(purr_delta_open(&need_reader, need_packet, need_packet_size, true, &need_hash));
    PURR_REQUIRE(purr_entities_unpack_delta(&loaded, &base, &need_reader));
    PURR_CHECK(purr_entities_hash(5, &loaded) == purr_entities_hash(5, &base));
    const uint64_t before = purr_entities_hash(5, &loaded);
    PURR_REQUIRE(purr_delta_open(&need_reader, need_packet, need_packet_size - 1u, true, &need_hash));
    PURR_CHECK(!purr_entities_unpack_delta(&loaded, &base, &need_reader));
    PURR_CHECK(purr_entities_hash(5, &loaded) == before);
    free(need_packet);
    free(hashes.data);
    purr_entities_free(&loaded);
    purr_entities_copy(&current, &base);
    // A sorted-prefix insertion used to retransmit all 320KB of registry keys.
    purr_entity_create_key(&current, (purr_entity){1, 1});
    purr_delta_writer writer;
    purr_delta_begin(&writer, true, NULL, 0, 37);
    purr_entities_pack_delta(&current, &base, &writer);
    uint32_t size;
    uint8_t *bytes = purr_delta_end(&writer, &size);
    PURR_REQUIRE(size < 1024);
    purr_delta_reader reader;
    uint64_t hash;
    PURR_REQUIRE(purr_delta_open(&reader, bytes, size, true, &hash));
    PURR_REQUIRE(purr_entities_unpack_delta(&loaded, &base, &reader));
    PURR_CHECK(hash == 37 && purr_entities_hash(5, &loaded) == purr_entities_hash(5, &current));
    const uint32_t cuts[] = {0, 3, 8, size - 1u};
    for (uint32_t i = 0; i < sizeof cuts / sizeof *cuts; i++) {
        purr_entities broken = {0};
        if (purr_delta_open(&reader, bytes, cuts[i], true, &hash))
            PURR_CHECK(!purr_entities_unpack_delta(&broken, &base, &reader));
        purr_entities_free(&broken);
    }
    free(bytes);
    purr_entities_free(&loaded);
    purr_entities_free(&current);
    // An independently constructed same-clock fork removes one key and adds
    // another; edits must preserve the exact set, not merely append a suffix.
    for (uint32_t i = 0; i < 20000; i++)
        purr_entity_create_key(&current, (purr_entity){1, i == 1u ? 3u : 2u + i * 2u});
    purr_delta_begin(&writer, true, NULL, 0, 38);
    purr_entities_pack_delta(&current, &base, &writer);
    bytes = purr_delta_end(&writer, &size);
    PURR_REQUIRE(size < 1024);
    PURR_REQUIRE(purr_delta_open(&reader, bytes, size, true, &hash));
    PURR_REQUIRE(purr_entities_unpack_delta(&loaded, &base, &reader));
    PURR_CHECK(purr_entities_hash(5, &loaded) == purr_entities_hash(5, &current));
    purr_entities wrong_clock = {0};
    purr_entity_create_key(&wrong_clock, (purr_entity){2, 1});
    purr_entities rejected = {0};
    PURR_REQUIRE(purr_delta_open(&reader, bytes, size, true, &hash));
    PURR_CHECK(!purr_entities_unpack_delta(&rejected, &wrong_clock, &reader));
    purr_entities_free(&rejected);
    purr_entities_free(&wrong_clock);
    free(bytes);
    purr_entities_free(&loaded);
    purr_entities_free(&current);
    purr_entities_free(&base);
}

PURR_TEST(entity_clock_registry_regions_reject_cross_boundary_duplicates_and_clocks)
{
    purr_entities target = {0};
    purr_entity_create_key(&target, (purr_entity){7, 8});
    const uint64_t before = purr_entities_hash(13, &target);
    purr_entity first[1024];
    for (uint32_t i = 0; i < 1024; i++) first[i] = (purr_entity){1, i + 1u};
    const purr_entity endings[] = {{1, 1024}, {1, 0}, {2, 1025}};
    for (uint32_t attempt = 0; attempt < sizeof endings / sizeof *endings; attempt++) {
        purr_delta_writer writer;
        purr_delta_begin(&writer, false, NULL, 0, 9);
        purr_delta_number(&writer, 0); // No physical slots; all births already destroyed.
        purr_delta_number(&writer, 0);
        purr_delta_number64(&writer, 1);
        purr_delta_number64(&writer, 0);
        purr_delta_number(&writer, 1025);
        purr_delta_number(&writer, 2); // Registry hash/need regions.
        purr_delta_region(&writer, first, sizeof first, NULL, 0, false, 16);
        purr_delta_region(&writer, &endings[attempt], sizeof(purr_entity), NULL, 0, false, 16);
        purr_delta_close(&writer);
        purr_delta_close(&writer);
        uint32_t size;
        uint8_t *bytes = purr_delta_end(&writer, &size);
        purr_delta_reader reader;
        uint64_t hash;
        PURR_REQUIRE(purr_delta_open(&reader, bytes, size, false, &hash));
        PURR_CHECK(!purr_entities_unpack_delta(&target, NULL, &reader));
        PURR_CHECK(purr_entities_hash(13, &target) == before);
        free(bytes);
    }
    purr_entities_free(&target);
}
