#include <stdlib.h>
#include <string.h>

#include "purr/entity.h"
#include "purr/text.h"
#include "purr_test.h"

PURR_TEST(entity_null_is_never_alive)
{
    purr_entities t = {0};
    const purr_entity null = {0};
    PURR_CHECK(purr_entity_is_null(null));
    PURR_CHECK(!purr_entity_alive(&t, null));
    purr_entities_free(&t);
}

PURR_TEST(entity_create_is_alive_and_pending)
{
    purr_entities t = {0};
    const purr_entity e = purr_entity_create(&t);
    PURR_CHECK(!purr_entity_is_null(e));
    PURR_CHECK(purr_entity_alive(&t, e));
    PURR_CHECK(purr_entity_location(&t, e).archetype == PURR_ARCHETYPE_NONE);
    purr_entities_free(&t);
}

PURR_TEST(entity_location_round_trips)
{
    purr_entities t = {0};
    const purr_entity e = purr_entity_create(&t);
    purr_entity_set_location(&t, e, (purr_location){3, 42});
    const purr_location loc = purr_entity_location(&t, e);
    PURR_CHECK(loc.archetype == 3);
    PURR_CHECK(loc.row == 42);
    purr_entities_free(&t);
}

PURR_TEST(entity_destroy_invalidates_handle)
{
    purr_entities t = {0};
    const purr_entity e = purr_entity_create(&t);
    PURR_CHECK(purr_entity_destroy(&t, e));
    PURR_CHECK(!purr_entity_alive(&t, e));
    PURR_CHECK(!purr_entity_destroy(&t, e));
    PURR_CHECK(purr_entity_location(&t, e).archetype == PURR_ARCHETYPE_NONE);
    purr_entities_free(&t);
}

PURR_TEST(entity_reuse_keeps_identity_independent_of_storage)
{
    purr_entities t = {0};
    const purr_entity a = purr_entity_create(&t);
    purr_entity_destroy(&t, a);
    const purr_entity b = purr_entity_create(&t);
    PURR_CHECK(purr_entity_slot_index(&t, b) == 0);
    PURR_CHECK(!purr_entity_equal(b, a));
    PURR_CHECK(purr_entity_alive(&t, b));
    PURR_CHECK(!purr_entity_alive(&t, a));
    purr_entities_free(&t);
}

PURR_TEST(entity_reuse_order_is_lifo)
{
    purr_entities t = {0};
    const purr_entity a = purr_entity_create(&t);
    const purr_entity b = purr_entity_create(&t);
    purr_entity_destroy(&t, a);
    purr_entity_destroy(&t, b);
    PURR_CHECK(purr_entity_slot_index(&t, purr_entity_create(&t)) == 1);
    PURR_CHECK(purr_entity_slot_index(&t, purr_entity_create(&t)) == 0);
    purr_entities_free(&t);
}

PURR_TEST(entity_table_grows)
{
    purr_entities t = {0};
    const uint32_t n = 5u << PURR_ENTITY_PAGE_SHIFT;
    for (uint32_t i = 0; i < n; i++) {
        const purr_entity e = purr_entity_create(&t);
        PURR_REQUIRE(purr_entity_slot_index(&t, e) == i);
        purr_entity_set_location(&t, e, (purr_location){1, i});
    }
    PURR_CHECK(t.pages == 5);
    PURR_CHECK(purr_entity_location(&t, (purr_entity){0, n}).row == n - 1u);
    purr_entities_free(&t);
    PURR_CHECK(t.pages == 0 && t.next_unused == 0);
}

PURR_TEST(entity_snapshots_share_until_changed)
{
    purr_entities t = {0};
    purr_entities snapshot = {0};
    const purr_entity a = purr_entity_create(&t);
    const purr_entity b = purr_entity_create(&t);
    purr_entities_copy(&snapshot, &t);
    PURR_CHECK(snapshot.page[0] == t.page[0]);
    PURR_CHECK(purr_entities_hash(1, &snapshot) == purr_entities_hash(1, &t));

    purr_entity_destroy(&t, a);
    purr_entity_set_location(&t, b, (purr_location){2, 7});
    PURR_CHECK(snapshot.page[0] != t.page[0]);
    PURR_CHECK(purr_entity_alive(&snapshot, a) && !purr_entity_alive(&t, a));
    PURR_CHECK(purr_entity_location(&snapshot, b).archetype == PURR_ARCHETYPE_NONE);
    PURR_CHECK(purr_entities_hash(1, &snapshot) != purr_entities_hash(1, &t));

    purr_entities_copy(&t, &snapshot);
    PURR_CHECK(purr_entity_alive(&t, a));
    PURR_CHECK(purr_entities_hash(1, &snapshot) == purr_entities_hash(1, &t));
    purr_entities_free(&t);
    purr_entities_free(&snapshot);
}

PURR_TEST(entity_table_packs_and_unpacks)
{
    purr_entities t = {0};
    for (uint32_t i = 0; i < 1500; i++) purr_entity_create(&t);
    purr_entity_destroy(&t, (purr_entity){0, 8});
    purr_entity_destroy(&t, (purr_entity){0, 1201});
    const uint32_t size = purr_entities_packed_size(&t);
    uint8_t *bytes = malloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_entities_pack(&t, &w);
    PURR_CHECK(!w.overflow && w.size == size);

    purr_entities back = {0};
    purr_reader r = {bytes, size, 0, false};
    PURR_REQUIRE(purr_entities_unpack(&back, &r));
    PURR_CHECK(purr_entities_hash(1, &back) == purr_entities_hash(1, &t));
    PURR_CHECK(purr_entity_slot_index(&back, purr_entity_create(&back)) == 1200);
    PURR_CHECK(purr_entity_slot_index(&back, purr_entity_create(&back)) == 7);

    purr_entities broken = {0};
    const size_t slot_offset = 28u + 7u * sizeof(purr_entity_slot);
    purr_entity_slot slot;
    memcpy(&slot, bytes + slot_offset, sizeof slot);
    slot.row = 1201;
    memcpy(bytes + slot_offset, &slot, sizeof slot);
    purr_reader again = {bytes, size, 0, false};
    PURR_CHECK(!purr_entities_unpack(&broken, &again));
    purr_entities_free(&broken);
    free(bytes);
    purr_entities_free(&t);
    purr_entities_free(&back);
}

// An erased entity leaves nothing of its key: the table still packs, unpacks and takes the key again
PURR_TEST(entity_erase_leaves_a_table_that_packs_and_takes_the_key_again)
{
    purr_entities t = {0};
    purr_entity kept[40];
    for (uint32_t i = 0; i < 40; i++) kept[i] = purr_entity_create(&t);
    PURR_REQUIRE(purr_entity_erase(&t, kept[3]));
    PURR_REQUIRE(purr_entity_erase(&t, kept[17]));
    PURR_CHECK(!purr_entity_erase(&t, kept[17]));
    PURR_CHECK(!purr_entity_alive(&t, kept[3]) && !purr_entity_died_here(&t, kept[3]));
    const uint32_t size = purr_entities_packed_size(&t);
    uint8_t *bytes = malloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_entities_pack(&t, &w);
    purr_entities back = {0};
    purr_reader r = {bytes, size, 0, false};
    PURR_REQUIRE(purr_entities_unpack(&back, &r));
    PURR_CHECK(purr_entities_hash(1, &back) == purr_entities_hash(1, &t));
    // Its key can be installed again, in either table, and a slot freed this way is reused
    PURR_CHECK(purr_entity_install(&back, kept[17]) && purr_entity_alive(&back, kept[17]));
    PURR_CHECK(purr_entity_install(&t, kept[3]) && purr_entity_alive(&t, kept[3]));
    PURR_CHECK(purr_entity_slot_index(&t, kept[3]) == 17u);
    free(bytes);
    purr_entities_free(&t);
    purr_entities_free(&back);
}

PURR_TEST(entity_logical_keys_ignore_hidden_allocations_and_recycled_slots)
{
    purr_entities server = {0}, client = {0};
    const purr_entity public = {1, 0x1234567800000001ull};
    const purr_entity hidden = {1, 0x1234567800000002ull};
    purr_entity_create_key(&server, hidden);
    purr_entity_create_key(&server, public);
    PURR_REQUIRE(purr_entity_install(&client, public));
    PURR_CHECK(purr_entity_slot_index(&server, public) == 1);
    PURR_CHECK(purr_entity_slot_index(&client, public) == 0);
    purr_entity_destroy(&server, hidden);
    const purr_entity bullet = {2, 0xFEDCBA9876543210ull};
    PURR_CHECK(purr_entity_equal(purr_entity_create_key(&server, bullet), purr_entity_create_key(&client, bullet)));
    PURR_CHECK(purr_entity_slot_index(&server, bullet) == 0);
    PURR_CHECK(purr_entity_slot_index(&client, bullet) == 1);
    PURR_CHECK(purr_entity_equal(purr_entity_in_slot(&server, 1), public));
    PURR_CHECK(purr_entity_compare(public, bullet) < 0);
    PURR_CHECK(!purr_entity_equal(public, (purr_entity){public.birth + (1ull << 32), public.lineage}));
    PURR_CHECK(purr_entity_hash(1, public) != purr_entity_hash(1, (purr_entity){public.birth, public.lineage ^ (1ull << 63)}));
    purr_entities_free(&server);
    purr_entities_free(&client);
}

PURR_TEST(entity_key_registry_survives_destroy_snapshot_and_wire)
{
    purr_entities t = {0}, copy = {0}, loaded = {0};
    const purr_entity a = {0x100000001ull, 3}, b = {0x100000001ull, 7};
    purr_entity_create_key(&t, a);
    purr_entity_create_key(&t, b);
    purr_entity_destroy(&t, a);
    purr_entities_copy(&copy, &t);
    const uint32_t size = purr_entities_packed_size(&t);
    uint8_t *bytes = purr_alloc(size);
    purr_writer w = {bytes, size, 0, false, false};
    purr_entities_pack(&t, &w);
    purr_reader r = {bytes, size, 0, false};
    PURR_REQUIRE(purr_entities_unpack(&loaded, &r));
    PURR_CHECK(loaded.key_clock == a.birth);
    PURR_CHECK(purr_entities_hash(3, &loaded) == purr_entities_hash(3, &copy));
    // Destroyed keys remain in the current-clock registry, including on wire.
    PURR_CHECK(size == 28u + 2u * sizeof(purr_entity_slot) + 2u * sizeof(purr_entity));
    for (uint32_t cut = 0; cut < size; cut++) {
        purr_entities bad = {0};
        purr_reader short_read = {bytes, cut, 0, false};
        PURR_CHECK(!purr_entities_unpack(&bad, &short_read));
        purr_entities_free(&bad);
    }
    // A repeated logical key in physical storage is rejected transactionally.
    const size_t slots_offset = 28u + 2u * sizeof(purr_entity);
    purr_entity_slot duplicate_slot;
    memcpy(&duplicate_slot, bytes + slots_offset + sizeof duplicate_slot, sizeof duplicate_slot);
    memcpy(bytes + slots_offset, &duplicate_slot, sizeof duplicate_slot);
    purr_reader duplicate = {bytes, size, 0, false};
    const uint64_t before = purr_entities_hash(3, &loaded);
    PURR_CHECK(!purr_entities_unpack(&loaded, &duplicate));
    PURR_CHECK(purr_entities_hash(3, &loaded) == before);
    free(bytes);
    purr_entities_free(&loaded);
    purr_entities_free(&copy);
    purr_entities_free(&t);
}

PURR_TEST(entity_lookup_capacity_tracks_live_population_not_lifetime_churn)
{
    purr_entities t = {0};
    purr_entity live[32];
    for (uint32_t i = 0; i < 32; i++) {
        live[i] = purr_entity_create(&t);
        purr_entity_set_location(&t, live[i], (purr_location){1, i});
    }
    // The private index descriptor starts with its capacity; inspect bytes rather
    // than exposing storage policy as a public API or aliasing its private type.
    uint64_t capacity = 0;
    memcpy(&capacity, t.index, sizeof capacity);
    for (uint32_t tick = 0; tick < 20000; tick++) {
        const uint32_t at = tick % 32u;
        PURR_REQUIRE(purr_entity_destroy(&t, live[at]));
        live[at] = purr_entity_create(&t);
        PURR_REQUIRE(purr_entity_alive(&t, live[at]));
        purr_entities_settle(&t);
    }
    uint64_t after = 0;
    memcpy(&after, t.index, sizeof after);
    PURR_CHECK(after == capacity && t.next_unused == 32u);
    for (uint32_t i = 0; i < 32; i++) PURR_CHECK(purr_entity_alive(&t, live[i]));
    purr_entities_free(&t);
}

PURR_TEST(entity_death_requires_the_exact_retained_key)
{
    purr_entities t = {0};
    const purr_entity e = purr_entity_create(&t);
    PURR_CHECK(!purr_entity_died_here(&t, (purr_entity){7, 9}));
    PURR_CHECK(!purr_entity_died_here(&t, e));
    purr_entity_destroy(&t, e);
    PURR_CHECK(purr_entity_died_here(&t, e));
    const purr_entity next = purr_entity_create(&t);
    PURR_CHECK(!purr_entity_died_here(&t, e));
    PURR_CHECK(purr_entity_alive(&t, next));
    purr_entities_free(&t);
}

// A player's world takes back an entity its own tick destroyed and the server's didn't (purr_client_take_changes)
PURR_TEST(entity_erased_after_its_death_is_installed_again)
{
    purr_entities t = {0};
    const purr_entity kept = purr_entity_create(&t), e = {5, 11};
    PURR_REQUIRE(purr_entity_install(&t, e));
    PURR_CHECK(purr_entity_destroy(&t, e));
    PURR_CHECK(purr_entity_died_here(&t, e));
    PURR_CHECK(!purr_entity_install(&t, e)); // Dead is dead until someone says otherwise
    PURR_CHECK(purr_entity_erase(&t, e));
    PURR_CHECK(!purr_entity_died_here(&t, e) && !purr_entity_alive(&t, e));
    PURR_CHECK(!purr_entity_erase(&t, e));
    PURR_REQUIRE(purr_entity_install(&t, e));
    PURR_CHECK(purr_entity_alive(&t, e) && purr_entity_alive(&t, kept));
    PURR_CHECK(t.next_unused == 2u); // In the slot it left: the list of free ones is as it was
    purr_entities_free(&t);
}

PURR_TEST(entity_ordered_cache_survives_changes_and_snapshots)
{
    purr_entities t = {0}, snapshot = {0};
    purr_entity_install(&t, (purr_entity){3, 7});
    purr_entity_install(&t, (purr_entity){1, 9});
    purr_entity_install(&t, (purr_entity){1, 2});
    uint32_t count;
    const purr_entity *first = purr_entities_ordered(&t, &count);
    PURR_REQUIRE(count == 3);
    PURR_CHECK(purr_entity_equal(first[0], (purr_entity){1, 2}));
    PURR_CHECK(purr_entity_equal(first[1], (purr_entity){1, 9}));
    PURR_CHECK(purr_entity_equal(first[2], (purr_entity){3, 7}));
    purr_entity_set_location(&t, first[0], (purr_location){4, 10});
    purr_entity_snap(&t, first[1]);
    PURR_CHECK(first == purr_entities_ordered(&t, &count));
    const uint64_t hash = purr_entities_hash(3, &t);
    purr_entities_copy(&snapshot, &t);
    const purr_entity *saved = purr_entities_ordered(&snapshot, &count);
    PURR_CHECK(saved == first && count == 3); // A copy has its source's order until either changes
    PURR_CHECK(purr_entities_hash(3, &t) == hash);
    purr_entity_forget(&t, first[1], true);
    purr_entity_destroy(&t, first[0]);
    purr_entity_create_key(&t, (purr_entity){4, 8});
    const purr_entity *current = purr_entities_ordered(&t, &count);
    PURR_CHECK(current != first && count == 2);
    PURR_CHECK(purr_entity_equal(current[0], (purr_entity){3, 7}));
    PURR_CHECK(purr_entity_equal(current[1], (purr_entity){4, 8}));
    // An outer query keeps its immutable original list until settlement.
    PURR_CHECK(purr_entity_equal(first[0], (purr_entity){1, 2}));
    PURR_CHECK(purr_entity_equal(saved[1], (purr_entity){1, 9}));
    purr_entities_settle(&t);
    PURR_CHECK(current == purr_entities_ordered(&t, &count));
    purr_entities_free(&snapshot);
    purr_entities_free(&t);
}

PURR_TEST(entity_ordered_archetypes_cache_membership_lifetime_and_snapshot)
{
    purr_entities t = {0}, copy = {0};
    const purr_entity a = purr_entity_create_key(&t, (purr_entity){1, 9});
    const purr_entity b = purr_entity_create_key(&t, (purr_entity){1, 3});
    const purr_entity c = purr_entity_create_key(&t, (purr_entity){1, 7});
    purr_entity_set_location(&t, a, (purr_location){2, 10});
    purr_entity_set_location(&t, b, (purr_location){4, 20});
    purr_entity_set_location(&t, c, (purr_location){6, 30});
    uint32_t count;
    uint32_t arches[] = {2, 4};
    const purr_entity *first = purr_entities_ordered_archetypes(&t, arches, 2, &count);
    PURR_REQUIRE(count == 2 && purr_entity_equal(first[0], b) && purr_entity_equal(first[1], a));
    arches[0] = 0; // Caller storage is not retained, including across code reload.
    const uint32_t same[] = {2, 4};
    PURR_CHECK(first == purr_entities_ordered_archetypes(&t, same, 2, &count));
    purr_entity_set_location(&t, a, (purr_location){2, 100});
    PURR_CHECK(first == purr_entities_ordered_archetypes(&t, same, 2, &count));
    const uint64_t hash = purr_entities_hash(7, &t);
    purr_entities_copy(&copy, &t);
    const purr_entity *saved = purr_entities_ordered_archetypes(&copy, same, 2, &count);
    PURR_CHECK(saved == first && count == 2 && purr_entities_hash(7, &t) == hash);
    const purr_entity *all = purr_entities_ordered(&t, &count);
    purr_entity_set_location(&t, c, (purr_location){2, 30});
    PURR_CHECK(all == purr_entities_ordered(&t, &count));
    const purr_entity *next = purr_entities_ordered_archetypes(&t, same, 2, &count);
    PURR_REQUIRE(next != first && count == 3);
    PURR_CHECK(purr_entity_equal(next[0], b) && purr_entity_equal(next[1], c));
    PURR_CHECK(purr_entity_equal(first[1], a) && purr_entity_equal(saved[1], a));
    purr_entity_destroy(&t, b);
    PURR_CHECK(purr_entities_ordered_archetypes(&t, same, 2, &count) != next && count == 2);
    PURR_CHECK(purr_entities_ordered_archetypes(&t, NULL, 0, &count) == NULL && count == 0);
    purr_entities_settle(&t);
    purr_entities_free(&copy);
    purr_entities_free(&t);
}

// A copy of a table has the orders made of it, sorted once for both: a world copied each tick sorts its entities
// only when some came or went. Each side's changes are its own, and an order outlives whichever table lets go first.
PURR_TEST(entity_orders_are_shared_with_copies_until_either_changes)
{
    purr_entities t = {0}, copy = {0}, other = {0};
    purr_entity made[6];
    for (uint32_t i = 0; i < 6; i++) {
        made[i] = purr_entity_create_key(&t, (purr_entity){1, 60 - i * 10});
        purr_entity_set_location(&t, made[i], (purr_location){2 + i % 2, i});
    }
    const uint32_t two[] = {2}, both[] = {2, 3};
    uint32_t count, copied;
    const uint32_t *slots, *copied_slots;
    const purr_entity *all = purr_entities_ordered(&t, &count);
    PURR_REQUIRE(count == 6 && purr_entity_equal(all[0], made[5]));
    const purr_entity *evens = purr_entities_ordered_archetypes_slots(&t, two, 1, &count, &slots);
    PURR_REQUIRE(count == 3 && purr_entity_equal(evens[0], made[4]) && slots[0] == 4);

    // The copy has both, and makes the one its source never made
    purr_entity_create_key(&copy, (purr_entity){9, 9}); // What it had goes
    (void)purr_entities_ordered(&copy, &copied);
    purr_entities_copy(&copy, &t);
    PURR_CHECK(purr_entities_ordered(&copy, &copied) == all && copied == 6);
    PURR_CHECK(purr_entities_ordered_archetypes_slots(&copy, two, 1, &copied, &copied_slots) == evens && copied == 3
               && copied_slots == slots);
    const purr_entity *every = purr_entities_ordered_archetypes(&copy, both, 2, &copied);
    PURR_CHECK(copied == 6 && every != all && purr_entity_equal(every[5], made[0]));
    PURR_CHECK(purr_entities_ordered_archetypes(&t, both, 2, &count) != every && count == 6);

    // The copy changes: its orders are made again, its source's are as they were
    PURR_REQUIRE(purr_entity_destroy(&copy, made[4]));
    const purr_entity *fewer = purr_entities_ordered_archetypes_slots(&copy, two, 1, &copied, &copied_slots);
    PURR_CHECK(fewer != evens && copied == 2 && purr_entity_equal(fewer[0], made[2]) && copied_slots[0] == 2);
    PURR_CHECK(purr_entities_ordered(&copy, &copied) != all && copied == 5);
    PURR_CHECK(purr_entities_ordered(&t, &count) == all && count == 6);
    PURR_CHECK(purr_entities_ordered_archetypes_slots(&t, two, 1, &count, &slots) == evens && count == 3);
    purr_entities_settle(&copy);
    PURR_CHECK(purr_entity_equal(evens[0], made[4]) && purr_entity_equal(all[0], made[5])); // Still the source's

    // The source changes: a copy made before keeps what it had, one made after has the new
    purr_entities_copy(&other, &t);
    const purr_entity added = purr_entity_create_key(&t, (purr_entity){1, 5});
    purr_entity_set_location(&t, added, (purr_location){2, 6});
    const purr_entity *more = purr_entities_ordered_archetypes_slots(&t, two, 1, &count, &slots);
    PURR_CHECK(more != evens && count == 4 && purr_entity_equal(more[0], added) && slots[0] == 6);
    PURR_CHECK(purr_entities_ordered_archetypes(&other, two, 1, &copied) == evens && copied == 3);
    purr_entities_copy(&copy, &t);
    PURR_CHECK(purr_entities_ordered_archetypes(&copy, two, 1, &copied) == more && copied == 4);

    // An entity that moves to another archetype changes the subsets alone
    purr_entity_set_location(&other, made[0], (purr_location){3, 9});
    PURR_CHECK(purr_entities_ordered(&other, &copied) == all && copied == 6);
    const purr_entity *moved = purr_entities_ordered_archetypes(&other, two, 1, &copied);
    PURR_CHECK(moved != evens && copied == 2 && purr_entity_equal(moved[0], made[4]));

    // The source settles and goes: the copies' orders are theirs
    purr_entities_settle(&t);
    purr_entities_free(&t);
    PURR_CHECK(purr_entity_equal(more[0], added) && purr_entity_equal(more[3], made[0]));
    PURR_CHECK(purr_entities_ordered_archetypes(&copy, two, 1, &copied) == more && copied == 4);
    PURR_CHECK(purr_entities_ordered(&other, &copied) == all && purr_entity_equal(all[5], made[0]));
    purr_entities_free(&copy);
    purr_entities_free(&other);
}

// A walk in the keys' order reads each entity's place from its slot, and a slot that's no longer the key's own
// (destroyed since the order was made, and maybe another entity's now) gives what looking the key up gives.
PURR_TEST(entity_ordered_archetypes_slots_give_each_keys_place)
{
    purr_entities t = {0};
    purr_entity made[40];
    for (uint32_t i = 0; i < 40; i++)
    {
        made[i] = purr_entity_create_key(&t, (purr_entity){1, 1000u - i * 7u});
        purr_entity_set_location(&t, made[i], (purr_location){i % 3u, 100u + i});
    }
    const uint32_t arches[] = {0, 2};
    uint32_t count = 0, plain_count = 0;
    const uint32_t *slots = NULL;
    const purr_entity *keys = purr_entities_ordered_archetypes_slots(&t, arches, 2, &count, &slots);
    PURR_REQUIRE(count == 27 && slots != NULL);
    PURR_CHECK(keys == purr_entities_ordered_archetypes(&t, arches, 2, &plain_count) && plain_count == count);
    for (uint32_t i = 0; i < count; i++)
    {
        PURR_CHECK(i == 0 || purr_entity_compare(keys[i - 1], keys[i]) < 0);
        PURR_CHECK(slots[i] == purr_entity_slot_index(&t, keys[i]));
        const purr_location by_key = purr_entity_location(&t, keys[i]);
        const purr_location by_slot = purr_entity_location_at(&t, slots[i], keys[i]);
        PURR_CHECK(by_key.archetype == by_slot.archetype && by_key.row == by_slot.row && by_key.archetype != 1u);
    }
    // A row that moves keeps its slot: the same arrays, the new place
    purr_entity_set_location(&t, keys[3], (purr_location){2, 7777});
    PURR_CHECK(purr_entity_location_at(&t, slots[3], keys[3]).row == 7777u);
    // Destroyed, its slot taken by a newer entity: the old arrays stay (until settle), the old key finds nothing
    // and never the newcomer's place
    const purr_entity gone = keys[5];
    const uint32_t gone_slot = slots[5];
    PURR_CHECK(purr_entity_destroy(&t, gone));
    const purr_entity newer = purr_entity_create_key(&t, (purr_entity){1, 5000});
    purr_entity_set_location(&t, newer, (purr_location){0, 4242});
    PURR_CHECK(purr_entity_slot_index(&t, newer) == gone_slot);
    PURR_CHECK(purr_entity_location_at(&t, gone_slot, gone).archetype == PURR_ARCHETYPE_NONE);
    PURR_CHECK(purr_entity_location_at(&t, gone_slot, newer).row == 4242u);
    // A slot that isn't the key's at all (or none the table has) is looked up by the key
    PURR_CHECK(purr_entity_location_at(&t, slots[8], keys[9]).row == purr_entity_location(&t, keys[9]).row);
    PURR_CHECK(purr_entity_location_at(&t, UINT32_MAX, keys[9]).row == purr_entity_location(&t, keys[9]).row);
    const purr_entity *next = purr_entities_ordered_archetypes_slots(&t, arches, 2, &count, &slots);
    PURR_REQUIRE(next != keys && count == 27);
    for (uint32_t i = 0; i < count; i++)
        PURR_CHECK(slots[i] == purr_entity_slot_index(&t, next[i]));
    PURR_CHECK(purr_entities_ordered_archetypes_slots(&t, NULL, 0, &count, &slots) == NULL && count == 0 && !slots);
    purr_entities_settle(&t);
    purr_entities_free(&t);
}

// The spans of rows a subset's entities are in, by reading each key's place as a walk in entity order did before
// the table kept them: what purr_entities_ordered_archetype_spans has to give, whenever it's asked
static bool spans_are_the_places(const purr_entities *t, const uint32_t *arches, const uint32_t n)
{
    uint32_t count = 0, span_count = 0;
    const uint32_t *slots = NULL;
    const purr_entity *keys = purr_entities_ordered_archetypes_slots(t, arches, n, &count, &slots);
    const purr_entity_span *spans = purr_entities_ordered_archetype_spans(t, arches, n, &span_count);
    uint32_t at = 0;
    for (uint32_t i = 0; i < count;)
    {
        const purr_location first = purr_entity_location_at(t, slots[i], keys[i]);
        bool admitted = false;
        for (uint32_t k = 0; k < n; k++)
            admitted = admitted || arches[k] == first.archetype;
        uint32_t end = i + 1u;
        if (!admitted) // Pending, or gone since: in no span
        {
            i = end;
            continue;
        }
        while (end < count)
        {
            const purr_location next = purr_entity_location_at(t, slots[end], keys[end]);
            if (next.archetype != first.archetype || next.row != first.row + (end - i))
                break;
            end++;
        }
        if (at >= span_count || spans[at].archetype != first.archetype || spans[at].row != first.row ||
            spans[at].count != end - i)
            return false;
        at++;
        i = end;
    }
    return at == span_count;
}

// A walk in entity order that hands out rows asks for the spans its entities are in, and the table gives the ones
// it gave for as long as nothing wrote a slot: the same array. After anything came, went or moved, they're the
// places again; a copy has its source's; and an entity's snaps, which move nothing, leave them as they are.
PURR_TEST(entity_spans_are_kept_until_a_slot_is_written)
{
    purr_entities t = {0};
    purr_entity made[600];
    // Three archetypes: rows in the keys' order in the first, backwards in the second, and the third not asked for
    for (uint32_t i = 0; i < 600; i++)
    {
        made[i] = purr_entity_create_key(&t, (purr_entity){1, 10u + i});
        const uint32_t arch = i < 300 ? 0u : i < 500 ? 2u : 1u;
        purr_entity_set_location(&t, made[i], (purr_location){arch, arch == 2u ? 499u - i : i - (arch ? 500u : 0u)});
    }
    const uint32_t arches[] = {0, 2};
    uint32_t count = 0, again = 0;
    const purr_entity_span *spans = purr_entities_ordered_archetype_spans(&t, arches, 2, &count);
    PURR_REQUIRE(count == 201 && spans[0].archetype == 0 && spans[0].row == 0 && spans[0].count == 300);
    PURR_CHECK(spans[1].archetype == 2 && spans[1].row == 199 && spans[1].count == 1 && spans[200].row == 0);
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    // Asked again, with nothing written: the array it gave, nothing read of any slot
    PURR_CHECK(purr_entities_ordered_archetype_spans(&t, arches, 2, &again) == spans && again == count);
    purr_entity_snap(&t, made[7]);
    purr_entity_set_snaps(&t, made[9], 12u);
    PURR_CHECK(purr_entities_ordered_archetype_spans(&t, arches, 2, &again) == spans && again == count);
    // A copy has them too, and keeps them while its source goes on
    purr_entities copy = {0};
    purr_entities_copy(&copy, &t);
    PURR_CHECK(purr_entities_ordered_archetype_spans(&copy, arches, 2, &again) == spans && again == count);
    // A row moves (as the last row of a table does into a hole): the keys are the same, the spans aren't
    purr_entity_set_location(&t, made[150], (purr_location){0, 900});
    const purr_entity_span *moved = purr_entities_ordered_archetype_spans(&t, arches, 2, &again);
    PURR_CHECK(moved != spans && again == count + 2 && moved[0].count == 150 && moved[1].row == 900 && moved[1].count == 1);
    PURR_CHECK(moved[2].row == 151 && moved[2].count == 149);
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    PURR_CHECK(purr_entities_ordered_archetype_spans(&copy, arches, 2, &again) == spans && again == count);
    PURR_CHECK(spans_are_the_places(&copy, arches, 2));
    // One that's made and has no place yet is in no span, and ends none that isn't its neighbours' in the order
    const purr_entity pending = purr_entity_create_key(&t, (purr_entity){1, 5000});
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    purr_entity_set_location(&t, pending, (purr_location){0, 901});
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    // One that goes, one that changes archetype, into the subset and out of it
    PURR_CHECK(purr_entity_destroy(&t, made[20]));
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    purr_entity_set_location(&t, made[30], (purr_location){1, 100});
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    purr_entity_set_location(&t, made[550], (purr_location){0, 20});
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    // The table set back to the copy has the copy's, whatever it was given since
    purr_entities_copy(&t, &copy);
    PURR_CHECK(purr_entities_ordered_archetype_spans(&t, arches, 2, &again) == spans && again == count);
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    // ...and written the same number of times again, another way, it doesn't take them for its own
    purr_entity_set_location(&t, made[151], (purr_location){0, 950});
    PURR_CHECK(spans_are_the_places(&t, arches, 2));
    // Through changes picked at random, asked every round or only now and then, in the table and a copy of it
    uint32_t roll = 0x51ed270bu;
    for (uint32_t round = 0; round < 400; round++)
    {
        roll ^= roll << 13;
        roll ^= roll >> 17;
        roll ^= roll << 5;
        const purr_entity e = made[roll % 600u];
        const uint32_t what = (roll >> 12) % 5u;
        if (what == 0 && purr_entity_alive(&t, e))
            PURR_CHECK(purr_entity_destroy(&t, e));
        else if (what == 1) // A new one, after every key there is, or with no place yet
        {
            const purr_entity newer = purr_entity_create_key(&t, (purr_entity){1, 100000u + round});
            if ((roll >> 24) % 4u)
                purr_entity_set_location(&t, newer, (purr_location){(roll >> 20) % 3u, 2000u + round});
        }
        else if (what == 2 && purr_entity_alive(&t, e))
            purr_entity_set_location(&t, e, (purr_location){(roll >> 20) % 3u, 3000u + round});
        else if (what == 3 && purr_entity_alive(&t, e))
            purr_entity_snap(&t, e);
        if ((roll >> 8) % 3u == 0)
            PURR_CHECK(spans_are_the_places(&t, arches, 2));
        if (round % 37u == 0)
        {
            purr_entities_copy(&copy, &t);
            PURR_CHECK(spans_are_the_places(&copy, arches, 2));
            purr_entities_settle(&t);
        }
    }
    PURR_CHECK(spans_are_the_places(&t, arches, 2) && spans_are_the_places(&copy, arches, 2));
    PURR_CHECK(purr_entities_ordered_archetype_spans(&t, NULL, 0, &again) == NULL && again == 0);
    purr_entities_settle(&t);
    purr_entities_settle(&copy);
    purr_entities_free(&copy);
    purr_entities_free(&t);
}

// The keys of `arches` (every alive one for none) by going through every slot and sorting them, with their slots:
// what an order has to be, however it was come by
typedef struct sorted_key
{
    purr_entity key;
    uint32_t slot;
} sorted_key;
static int sorted_key_compare(const void *a, const void *b)
{
    return purr_entity_compare(((const sorted_key *)a)->key, ((const sorted_key *)b)->key);
}
static bool order_is_the_slots(const purr_entities *t, const uint32_t *arches, const uint32_t n)
{
    sorted_key *want = malloc(((size_t)t->next_unused + 1u) * sizeof *want);
    uint32_t wanted = 0;
    for (uint32_t at = 0; at < t->next_unused; at++)
    {
        const purr_entity_slot *slot = purr_entity_slot_of(t, at);
        bool in = slot->state == PURR_ENTITY_ALIVE && !arches;
        for (uint32_t k = 0; k < n && slot->state == PURR_ENTITY_ALIVE; k++)
            in = in || slot->archetype == arches[k];
        if (in)
            want[wanted++] = (sorted_key){slot->entity, at};
    }
    qsort(want, wanted, sizeof *want, sorted_key_compare);
    uint32_t count = 0;
    const uint32_t *slots = NULL;
    const purr_entity *keys = arches ? purr_entities_ordered_archetypes_slots(t, arches, n, &count, &slots)
                                     : purr_entities_ordered(t, &count);
    bool same = count == wanted;
    for (uint32_t i = 0; i < wanted && same; i++)
        same = purr_entity_equal(keys[i], want[i].key) && (!arches || slots[i] == want[i].slot);
    free(want);
    return same;
}

static uint32_t order_roll(uint32_t *state)
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

// An order asked for after entities came, went or changed archetype is the one before with those taken in. Through
// changes picked at random, each order is what sorting the slots gives: asked for every round or only now and then,
// in the table and in copies of it made between a change and the next asking, across settles, with keys that go
// and come back in another slot before anything asks, and past more changes than are kept.
PURR_TEST(entity_orders_take_in_what_came_and_went)
{
    purr_entities t = {0}, copy = {0};
    enum { MOST = 600 };
    static purr_entity alive[MOST], away[MOST];
    uint32_t alive_count = 0, away_count = 0, made = 0, state = 0x9e3779b9u;
    const uint32_t ones[] = {1}, evens[] = {0, 2}, rare[] = {3};
    for (uint32_t round = 0; round < 400; round++)
    {
        const uint32_t changes = round % 37u == 36u ? 150u : order_roll(&state) % 12u;
        for (uint32_t c = 0; c < changes; c++)
        {
            const uint32_t what = order_roll(&state) % 8u;
            if ((what < 3u || alive_count < 20u) && alive_count < MOST)
            {
                // Born out of order: an older clock than ones there are, or a newer
                const purr_entity key = {1u + order_roll(&state) % 9u, ((uint64_t)order_roll(&state) << 20) | ++made};
                PURR_REQUIRE(purr_entity_install(&t, key));
                purr_entity_set_location(&t, key, (purr_location){order_roll(&state) % 4u, made});
                alive[alive_count++] = key;
            }
            else if (what < 5u)
            {
                const uint32_t at = order_roll(&state) % alive_count;
                PURR_REQUIRE(purr_entity_destroy(&t, alive[at]));
                alive[at] = alive[--alive_count];
            }
            else if (what == 5u)
            {
                const uint32_t at = order_roll(&state) % alive_count;
                purr_entity_set_location(&t, alive[at], (purr_location){order_roll(&state) % 4u, c});
            }
            else if (what == 6u)
            {
                // Gone leaving nothing and installed again, in whichever slot is free then
                const uint32_t at = order_roll(&state) % alive_count;
                const purr_entity key = alive[at];
                PURR_REQUIRE(purr_entity_erase(&t, key));
                if (order_roll(&state) % 2u && alive_count < MOST)
                {
                    const purr_entity other = {2u, ((uint64_t)order_roll(&state) << 20) | ++made};
                    PURR_REQUIRE(purr_entity_install(&t, other));
                    purr_entity_set_location(&t, other, (purr_location){1u, made});
                    alive[alive_count++] = other;
                }
                PURR_REQUIRE(purr_entity_install(&t, key));
                purr_entity_set_location(&t, key, (purr_location){order_roll(&state) % 4u, c});
            }
            else if (away_count && alive_count < MOST && order_roll(&state) % 2u)
            {
                const purr_entity key = away[--away_count];
                PURR_REQUIRE(purr_entity_install(&t, key));
                purr_entity_set_location(&t, key, (purr_location){order_roll(&state) % 4u, c});
                alive[alive_count++] = key;
            }
            else if (away_count < MOST)
            {
                const uint32_t at = order_roll(&state) % alive_count;
                purr_entity_forget(&t, alive[at], true);
                away[away_count++] = alive[at];
                alive[at] = alive[--alive_count];
            }
        }
        if (round % 5u == 2u)
        {
            // A copy made before its source's orders took the changes in takes them in itself
            purr_entities_copy(&copy, &t);
            PURR_CHECK(order_is_the_slots(&copy, ones, 1));
            PURR_CHECK(order_is_the_slots(&copy, NULL, 0));
            if (alive_count)
            {
                PURR_REQUIRE(purr_entity_destroy(&copy, alive[0]));
                PURR_CHECK(order_is_the_slots(&copy, evens, 2));
                PURR_CHECK(order_is_the_slots(&copy, ones, 1));
            }
            purr_entities_settle(&copy);
        }
        PURR_CHECK(order_is_the_slots(&t, ones, 1));
        if (round % 3u == 0u)
            PURR_CHECK(order_is_the_slots(&t, evens, 2));
        if (round % 4u == 1u)
            PURR_CHECK(order_is_the_slots(&t, NULL, 0));
        if (round % 50u == 49u)
            PURR_CHECK(order_is_the_slots(&t, rare, 1)); // Let go while nobody asked, and made again
        if (round % 2u)
            purr_entities_settle(&t);
    }
    PURR_CHECK(order_is_the_slots(&t, evens, 2) && order_is_the_slots(&t, NULL, 0));

    // Changes that leave a subset as it was leave its arrays: nothing is made
    purr_entities_settle(&t);
    uint32_t count = 0, again = 0;
    const purr_entity *before = purr_entities_ordered_archetypes(&t, ones, 1, &count);
    const purr_entity *whole = purr_entities_ordered(&t, &again);
    const purr_entity passing = {3u, 12345u};
    PURR_REQUIRE(purr_entity_install(&t, passing));
    purr_entity_set_location(&t, passing, (purr_location){2u, 1u});
    PURR_CHECK(purr_entities_ordered_archetypes(&t, ones, 1, &again) == before && again == count);
    PURR_CHECK(purr_entities_ordered(&t, &again) != whole);
    whole = purr_entities_ordered(&t, &again);
    purr_entity_set_location(&t, passing, (purr_location){1u, 1u});
    PURR_CHECK(purr_entity_destroy(&t, passing)); // In and out again before anything asked
    PURR_CHECK(purr_entities_ordered_archetypes(&t, ones, 1, &again) == before && again == count);
    PURR_CHECK(purr_entities_ordered(&t, &again) != whole && order_is_the_slots(&t, NULL, 0));

    // More changes than are kept: every order is made from the slots, and is right
    for (uint32_t i = 0; i < 70000u; i++)
        purr_entity_set_location(&t, alive[i % alive_count], (purr_location){i % 4u, i});
    PURR_CHECK(order_is_the_slots(&t, ones, 1) && order_is_the_slots(&t, evens, 2) && order_is_the_slots(&t, NULL, 0));
    purr_entities_settle(&t);
    PURR_CHECK(order_is_the_slots(&t, ones, 1));
    purr_entities_free(&copy);
    purr_entities_free(&t);
}

// An order has the entities of its archetypes whichever way the table asks whether an archetype is one of them: by
// a bit, for a list that ends among the first 2,048, and by searching the list, for one that goes further; at the
// edges of both (the list's first and last, the last bit of a word and the first of the next, the last bit there
// is and the archetype after it), made from the slots and following what came, went and changed.
PURR_TEST(entity_orders_admit_their_archetypes_whichever_way_they_ask)
{
    static const uint32_t archetypes[] = {0, 1, 62, 63, 64, 65, 127, 128, 2046, 2047, 2048, 2049, 5000, 70000};
    enum { KINDS = sizeof archetypes / sizeof archetypes[0], EACH = 5, MOST = KINDS * EACH };
    static const uint32_t near[] = {1, 63, 64, 2047};      // By bits, to the last there is
    static const uint32_t far[] = {1, 63, 64, 2047, 2048}; // One further: searched
    static const uint32_t wide[] = {0, 128, 5000, 70000};
    static const uint32_t one[] = {2046}, none_there[] = {2, 66, 3000};
    purr_entities t = {0};
    purr_entity made[MOST];
    uint32_t state = 0x2545f491u, born = 0;
    for (uint32_t i = 0; i < MOST; i++)
    {
        made[i] = (purr_entity){1u + i % 3u, ((uint64_t)order_roll(&state) << 20) | ++born};
        PURR_REQUIRE(purr_entity_install(&t, made[i]));
        purr_entity_set_location(&t, made[i], (purr_location){archetypes[i % KINDS], i});
    }
    // Made from the slots
    PURR_CHECK(order_is_the_slots(&t, near, 4) && order_is_the_slots(&t, far, 5) && order_is_the_slots(&t, wide, 4));
    PURR_CHECK(order_is_the_slots(&t, one, 1) && order_is_the_slots(&t, none_there, 3));
    uint32_t count = 0;
    (void)purr_entities_ordered_archetypes(&t, near, 4, &count);
    PURR_CHECK(count == 4 * EACH);
    (void)purr_entities_ordered_archetypes(&t, far, 5, &count);
    PURR_CHECK(count == 5 * EACH);
    (void)purr_entities_ordered_archetypes(&t, none_there, 3, &count);
    PURR_CHECK(count == 0);
    // ...and following the changes since
    for (uint32_t round = 0; round < 60; round++)
    {
        const uint32_t changes = 1u + order_roll(&state) % 6u;
        for (uint32_t c = 0; c < changes; c++)
        {
            const uint32_t i = order_roll(&state) % MOST;
            if (!purr_entity_alive(&t, made[i]))
            {
                made[i] = (purr_entity){2u, ((uint64_t)order_roll(&state) << 20) | ++born};
                PURR_REQUIRE(purr_entity_install(&t, made[i]));
                purr_entity_set_location(&t, made[i], (purr_location){archetypes[order_roll(&state) % KINDS], born});
            }
            else if (order_roll(&state) % 3u == 0u)
                PURR_REQUIRE(purr_entity_destroy(&t, made[i]));
            else
                purr_entity_set_location(&t, made[i], (purr_location){archetypes[order_roll(&state) % KINDS], born});
        }
        PURR_CHECK(order_is_the_slots(&t, near, 4) && order_is_the_slots(&t, far, 5) && order_is_the_slots(&t, wide, 4));
        PURR_CHECK(order_is_the_slots(&t, one, 1) && order_is_the_slots(&t, none_there, 3));
        if (round % 4u == 3u)
            purr_entities_settle(&t);
    }
    purr_entities_free(&t);
}

// Where an entity is by going through every slot: what a lookup has to say
static uint32_t slot_by_scan(const purr_entities *t, const purr_entity e)
{
    for (uint32_t i = 0; i < t->next_unused; i++)
    {
        if (purr_entity_equal(purr_entity_in_slot(t, i), e))
            return i;
    }
    return UINT32_MAX;
}

// A lookup first tries the slot this thread last found one in and the one a
// stride on (purr_entity_slot_index), in whichever table it's asked of. Asked
// in every order of two tables that share some slots and differ in others, it
// gives each key's own slot or none, never a slot another entity has.
PURR_TEST(entity_slot_guesses_give_only_the_keys_own_slot)
{
    purr_entities a = {0}, b = {0};
    purr_entity keys[96];
    for (uint32_t i = 0; i < 64; i++)
        keys[i] = purr_entity_create_key(&a, (purr_entity){1, 9000u - i * 13u});
    purr_entities_copy(&b, &a);
    // The copy loses every third and takes others into their slots; the first loses a few of its own
    for (uint32_t i = 0; i < 64; i += 3)
        PURR_CHECK(purr_entity_destroy(&b, keys[i]));
    for (uint32_t i = 64; i < 96; i++)
        keys[i] = purr_entity_create_key(&b, (purr_entity){2, 100u + i});
    for (uint32_t i = 5; i < 64; i += 11)
        PURR_CHECK(purr_entity_destroy(&a, keys[i]));
    uint32_t wrong = 0, found = 0;
    for (uint32_t pass = 0; pass < 6; pass++)
    {
        const uint32_t step = pass == 2 ? 2u : pass == 3 ? 7u : pass == 4 ? 37u : 1u;
        for (uint32_t n = 0; n < 96; n++)
        {
            const uint32_t i = pass == 1 ? 95u - n : n * step % 96u;
            const purr_entities *first = (n + pass) % 2u ? &a : &b, *second = first == &a ? &b : &a;
            const uint32_t one = purr_entity_slot_index(first, keys[i]), two = purr_entity_slot_index(second, keys[i]);
            wrong += one != slot_by_scan(first, keys[i]) || two != slot_by_scan(second, keys[i]);
            wrong += purr_entity_slot_index(first, keys[i]) != one; // Asked again, from its own slot
            found += one != UINT32_MAX;
        }
    }
    PURR_CHECK(wrong == 0u);
    PURR_CHECK(found > 96u);
    PURR_CHECK(purr_entity_slot_index(&a, (purr_entity){7, 7}) == UINT32_MAX);
    PURR_CHECK(purr_entity_slot_index(&a, (purr_entity){0, 0}) == UINT32_MAX);
    purr_entities empty = {0};
    PURR_CHECK(purr_entity_slot_index(&empty, keys[1]) == UINT32_MAX);
    purr_entities_settle(&a);
    purr_entities_settle(&b);
    purr_entities_free(&b);
    purr_entities_free(&a);
}

// A lookup with a hint (purr_entity_slot_hinted) gives the lookup's slot whatever the hint: the right one, another
// entity's, a freed one, one past the table, none; and for an entity that isn't there, none.
PURR_TEST(entity_slot_hinted_gives_the_lookups_slot_whatever_the_hint)
{
    purr_entities t = {0};
    purr_entity keys[40];
    for (uint32_t i = 0; i < 40; i++)
        keys[i] = purr_entity_create_key(&t, (purr_entity){1, 500u + i * 3u});
    for (uint32_t i = 4; i < 40; i += 9)
        PURR_CHECK(purr_entity_destroy(&t, keys[i]));
    uint32_t wrong = 0;
    for (uint32_t i = 0; i < 40; i++)
    {
        const uint32_t slot = slot_by_scan(&t, keys[i]);
        const uint32_t hints[] = {slot, slot + 1u, slot - 1u, 0u, 4u, 39u, 1000u, UINT32_MAX};
        for (uint32_t h = 0; h < sizeof hints / sizeof hints[0]; h++)
            wrong += purr_entity_slot_hinted(&t, keys[i], hints[h]) != slot;
    }
    PURR_CHECK(wrong == 0u);
    PURR_CHECK(purr_entity_slot_hinted(&t, (purr_entity){7, 7}, 0u) == UINT32_MAX);
    PURR_CHECK(purr_entity_slot_hinted(&t, (purr_entity){0, 0}, 0u) == UINT32_MAX);
    purr_entities_settle(&t);
    purr_entities_free(&t);
}

// The lookups by a key's two halves (purr_entity_slot_index_key and
// purr_entity_location_key, which rows call with the key in registers) are the
// lookups by the key: the same slot and the same place for every key, nothing
// for one that's gone, the null key or one the table never had, and a birth
// is never taken for a lineage.
PURR_TEST(entity_lookups_by_a_keys_halves_are_the_lookups_by_the_key)
{
    purr_entities t = {0};
    purr_entity keys[40];
    for (uint32_t i = 0; i < 40; i++)
    {
        keys[i] = purr_entity_create_key(&t, (purr_entity){1u + i / 14u, 500u + i * 7u});
        purr_entity_set_location(&t, keys[i], (purr_location){3u + i % 2u, i});
    }
    for (uint32_t i = 0; i < 40; i += 5)
        PURR_CHECK(purr_entity_destroy(&t, keys[i]));
    uint32_t wrong = 0, alive = 0;
    for (uint32_t pass = 0; pass < 2; pass++) // (The second from the thread's guesses)
    {
        for (uint32_t i = 0; i < 40; i++)
        {
            const uint32_t slot = purr_entity_slot_index_key(&t, keys[i].birth, keys[i].lineage);
            const purr_location by_halves = purr_entity_location_key(&t, keys[i].birth, keys[i].lineage);
            const purr_location by_key = purr_entity_location(&t, keys[i]);
            wrong += slot != slot_by_scan(&t, keys[i]) || slot != purr_entity_slot_index(&t, keys[i]);
            wrong += (slot != UINT32_MAX) != purr_entity_alive(&t, keys[i]);
            wrong += by_halves.archetype != by_key.archetype || by_halves.row != by_key.row;
            if (i % 5u == 0u)
                wrong += slot != UINT32_MAX || by_halves.archetype != PURR_ARCHETYPE_NONE;
            else
                wrong += by_halves.archetype != 3u + i % 2u || by_halves.row != i;
            alive += slot != UINT32_MAX;
            // The halves the other way round are another key, which the table hasn't got
            wrong += purr_entity_slot_index_key(&t, keys[i].lineage, keys[i].birth) != UINT32_MAX;
            wrong += purr_entity_location_key(&t, keys[i].lineage, keys[i].birth).archetype != PURR_ARCHETYPE_NONE;
        }
    }
    PURR_CHECK(wrong == 0u);
    PURR_CHECK(alive == 64u);
    PURR_CHECK(purr_entity_slot_index_key(&t, 0u, 0u) == UINT32_MAX);
    PURR_CHECK(purr_entity_location_key(&t, 0u, 0u).archetype == PURR_ARCHETYPE_NONE);
    PURR_CHECK(purr_entity_location_key(&t, 7u, 7u).archetype == PURR_ARCHETYPE_NONE);
    {
        const purr_entity null_e = {0, 0};
        purr_location null_loc = {1u, 1u};
        PURR_CHECK(purr_entity_slot_index(&t, null_e) == UINT32_MAX);
        PURR_CHECK(!purr_entity_alive(&t, null_e));
        PURR_CHECK(purr_entity_location(&t, null_e).archetype == PURR_ARCHETYPE_NONE);
        PURR_CHECK(purr_entity_location(&t, null_e).row == 0u);
        PURR_CHECK(purr_entity_slot_location(&t, null_e, &null_loc) == UINT32_MAX);
        PURR_CHECK(null_loc.archetype == PURR_ARCHETYPE_NONE && null_loc.row == 0u);
    }
    purr_entities_settle(&t);
    purr_entities_free(&t);
}

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef struct entity_order_reader { purr_entities *entities; uint32_t failed; } entity_order_reader;
static DWORD WINAPI read_entity_order(void *context)
{
    entity_order_reader *reader = context;
    for (uint32_t run = 0; run < 500; run++) {
        uint32_t count;
        const uint32_t archetypes[] = {1};
        const purr_entity *keys = run % 2u ? purr_entities_ordered(reader->entities, &count)
            : purr_entities_ordered_archetypes(reader->entities, archetypes, 1, &count);
        for (uint32_t i = 0; i < count; i++) {
            if (purr_entity_is_null(keys[i]) || (i && purr_entity_compare(keys[i - 1], keys[i]) >= 0))
                __atomic_store_n(&reader->failed, 1u, __ATOMIC_RELAXED);
        }
    }
    return 0;
}
PURR_TEST(entity_ordered_cache_publishes_safely_to_concurrent_readers)
{
    purr_entities t = {0};
    purr_entity live[32];
    for (uint32_t i = 0; i < 32; i++) {
        live[i] = purr_entity_create(&t);
        purr_entity_set_location(&t, live[i], (purr_location){1, i});
    }
    entity_order_reader reader = {&t, 0};
    HANDLE threads[4];
    for (uint32_t i = 0; i < 4; i++) { threads[i] = CreateThread(NULL, 0, read_entity_order, &reader, 0, NULL); PURR_REQUIRE(threads[i] != NULL); }
    for (uint32_t run = 0; run < 500; run++) {
        const uint32_t i = run % 32u;
        PURR_REQUIRE(purr_entity_destroy(&t, live[i]));
        live[i] = purr_entity_create(&t);
        purr_entity_set_location(&t, live[i], (purr_location){run % 2u, i});
    }
    for (uint32_t i = 0; i < 4; i++) { PURR_CHECK(WaitForSingleObject(threads[i], INFINITE) == WAIT_OBJECT_0); CloseHandle(threads[i]); }
    PURR_CHECK(__atomic_load_n(&reader.failed, __ATOMIC_RELAXED) == 0);
    purr_entities_settle(&t);
    purr_entities_free(&t);
}
#endif


// Worlds copied to and fro, as a rollback does: a copy takes the orders again only where its target hasn't those already
// (purr_entities.orders_as). Whichever of them changes, asks, settles or is copied next, each order is what sorting the
// slots gives, and each run of rows is where they are.
PURR_TEST(entity_orders_of_tables_copied_to_and_fro)
{
    enum { TABLES = 4, MOST = 120 };
    static purr_entities t[TABLES];
    static purr_entity alive[TABLES][MOST];
    uint32_t count[TABLES] = {0}, state = 0x2545f491u, made = 0, known = 0;
    memset(t, 0, sizeof t);
    const uint32_t sets[4][2] = {{1, 0}, {0, 2}, {2, 3}, {3, 0}}, sizes[4] = {1, 2, 2, 1};
    for (uint32_t step = 0; step < 30000u; step++)
    {
        const uint32_t k = order_roll(&state) % TABLES, what = order_roll(&state) % 16u, which = order_roll(&state) % 4u;
        if (what < 6u)
        {
            const uint32_t from = order_roll(&state) % TABLES;
            known += from != k && t[k].orders_as && t[k].orders_as == t[from].orders_as;
            purr_entities_copy(&t[k], &t[from]);
            memcpy(alive[k], alive[from], sizeof alive[k]);
            count[k] = count[from];
        }
        else if (what < 8u && count[k] < MOST)
        {
            const purr_entity key = {1u + order_roll(&state) % 9u, ((uint64_t)order_roll(&state) << 20) | ++made};
            PURR_REQUIRE(purr_entity_install(&t[k], key));
            purr_entity_set_location(&t[k], key, (purr_location){order_roll(&state) % 4u, made});
            alive[k][count[k]++] = key;
        }
        else if (what == 8u && count[k])
        {
            const uint32_t at = order_roll(&state) % count[k];
            PURR_REQUIRE(purr_entity_destroy(&t[k], alive[k][at]));
            alive[k][at] = alive[k][--count[k]];
        }
        else if (what == 9u && count[k])
            purr_entity_set_location(&t[k], alive[k][order_roll(&state) % count[k]], (purr_location){order_roll(&state) % 4u, order_roll(&state) % 500u});
        else if (what < 12u)
            purr_entities_settle(&t[k]);
        else if (what < 14u)
            PURR_REQUIRE(order_is_the_slots(&t[k], sets[which], sizes[which]));
        else if (what == 14u)
            PURR_REQUIRE(spans_are_the_places(&t[k], sets[which], sizes[which]));
        else if (which == 0u)
            PURR_REQUIRE(order_is_the_slots(&t[k], NULL, 0));
    }
    PURR_CHECK(known > 300u); // (Copies of one it had already)
    for (uint32_t k = 0; k < TABLES; k++)
        purr_entities_free(&t[k]);
}

// Lines written (purr/page.h): a page of slots says which of its slots were written between the hash it had before and
// the one it has, as each change writes its slot alone (a projection's check of its rows' snaps goes by it)
#define SLOT_PAGE ((1u << PURR_ENTITY_PAGE_SHIFT) * (uint32_t)sizeof(purr_entity_slot))
#define SLOT_PAGES_KEPT 8u

typedef struct kept_slots {
    uint64_t hash;
    uint32_t used;
    uint8_t bytes[SLOT_PAGE];
} kept_slots;

static uint32_t slot_used_on(const purr_entities *t, const uint32_t p)
{
    const uint32_t left = t->next_unused - (p << PURR_ENTITY_PAGE_SHIFT);
    return (left < (1u << PURR_ENTITY_PAGE_SHIFT) ? left : 1u << PURR_ENTITY_PAGE_SHIFT) * (uint32_t)sizeof(purr_entity_slot);
}

PURR_TEST(entity_pages_say_which_slots_were_written)
{
    kept_slots *kept = calloc(SLOT_PAGES_KEPT, sizeof *kept);
    PURR_REQUIRE(kept != NULL);
    purr_entities t = {0}, snapshot = {0}, old = {0};
    static purr_entity alive[6000], old_alive[6000];
    uint32_t count = 0, old_count = 0, state = 99u, told = 0;
    bool held = true;
    for (uint32_t tick = 0; tick < 300u; tick++) {
        for (uint32_t op = 0; op < 40u; op++) {
            state = state * 1664525u + 1013904223u;
            const uint32_t roll = state >> 8, what = roll % 9u;
            if ((what < 4u || !count) && count < 6000u) {
                alive[count++] = purr_entity_create(&t);
            } else if (what == 4u) {
                const uint32_t i = (roll >> 4) % count;
                PURR_CHECK(purr_entity_destroy(&t, alive[i]));
                alive[i] = alive[--count];
            } else if (what == 5u) {
                purr_entity_snap(&t, alive[(roll >> 4) % count]);
            } else if (what == 6u) {
                const uint32_t i = (roll >> 4) % count;
                PURR_CHECK(purr_entity_erase(&t, alive[i]));
                alive[i] = alive[--count];
            } else {
                purr_entity_set_location(&t, alive[(roll >> 4) % count], (purr_location){roll % 5u, roll >> 12});
            }
        }
        if (tick % 3u == 0u) purr_entities_copy(&snapshot, &t); // (Before the hash: its pages are copied written)
        (void)purr_entities_hash(0, &t);
        if (tick % 3u != 0u) purr_entities_copy(&snapshot, &t);
        // Every page that hashes to what was kept of it, now or before, is those bytes in the lines it doesn't say
        for (uint32_t p = 0; p < t.pages && p < SLOT_PAGES_KEPT; p++) {
            const purr_page *page = t.page[p];
            if (!page || !kept[p].hash) continue;
            uint64_t wrote;
            if (page->hash == kept[p].hash) wrote = 0;
            else if (page->before == kept[p].hash) wrote = page->wrote;
            else continue;
            if (wrote && wrote != PURR_PAGE_ALL_LINES) told++;
            for (uint32_t line = 0; line < 64u; line++) {
                const uint32_t from = line * (SLOT_PAGE / 64u), to = from + SLOT_PAGE / 64u < kept[p].used ? from + SLOT_PAGE / 64u : kept[p].used;
                if (wrote >> line & 1u || from >= to) continue;
                if (memcmp((const uint8_t *)purr_page_data(page) + from, kept[p].bytes + from, to - from) != 0) held = false;
            }
        }
        PURR_REQUIRE(held);
        // Now and then a world of ticks before (a rollback), whose pages are older ones
        if (tick % 40u == 10u) {
            purr_entities_free(&old);
            purr_entities_copy(&old, &t);
            memcpy(old_alive, alive, count * sizeof *alive);
            old_count = count;
        } else if (tick % 40u == 30u) {
            purr_entities_free(&t);
            purr_entities_copy(&t, &old);
            memcpy(alive, old_alive, old_count * sizeof *alive);
            count = old_count;
            (void)purr_entities_hash(0, &t);
        }
        for (uint32_t p = 0; p < SLOT_PAGES_KEPT; p++) {
            const purr_page *page = p < t.pages ? t.page[p] : NULL;
            kept[p].hash = page ? page->hash : 0u;
            if (!page) continue;
            kept[p].used = slot_used_on(&t, p);
            memcpy(kept[p].bytes, purr_page_data(page), SLOT_PAGE);
        }
    }
    PURR_CHECK(told > 300u);
    purr_entities_free(&t);
    purr_entities_free(&snapshot);
    purr_entities_free(&old);
    free(kept);
}

// The slots' index against a plain list of what lives where: entities made and destroyed for long enough that its
// places are all used and swept, a copy of the table taken now and then (whose pages it must leave alone) and gone
// back to, and the table made again from its bytes
PURR_TEST(entity_index_finds_each_through_churn)
{
    enum { MOST = 3000 };
    purr_entities t = {0}, copy = {0};
    purr_entity *alive = malloc(MOST * sizeof *alive), *kept = malloc(MOST * sizeof *kept);
    PURR_REQUIRE(alive && kept);
    purr_entity dead[64] = {0};
    uint32_t count = 0, kept_count = 0, dead_count = 0;
    uint64_t seed = 77u, clock = 1u, lineage = 0u;
    for (int step = 0; step < 400; step++) {
        clock++;
        const uint32_t want = step < 40 ? 60u : 40u;
        dead_count = 0;
        for (uint32_t i = 0; i < 40u && count > 500u; i++) {
            seed = seed * 6364136223846793005u + 1442695040888963407u;
            const uint32_t at = (uint32_t)((seed >> 33) % count);
            PURR_REQUIRE(purr_entity_destroy(&t, alive[at]));
            dead[dead_count++] = alive[at];
            alive[at] = alive[--count];
        }
        for (uint32_t i = 0; i < dead_count; i++) PURR_REQUIRE(!purr_entity_alive(&t, dead[i]) && purr_entity_died_here(&t, dead[i]));
        for (uint32_t i = 0; i < want && count < MOST; i++) {
            const purr_entity key = {clock, ++lineage * UINT64_C(0x9E3779B97F4A7C15)};
            PURR_REQUIRE(purr_entity_equal(purr_entity_create_key(&t, key), key));
            purr_entity_set_location(&t, key, (purr_location){1u, count});
            PURR_REQUIRE(purr_entity_location(&t, key).row == count);
            alive[count++] = key;
        }
        purr_entities_settle(&t);
        if (step % 50 == 20) {
            purr_entities_copy(&copy, &t);
            memcpy(kept, alive, count * sizeof *alive);
            kept_count = count;
        }
        if (step % 50 == 45) {
            for (uint32_t i = 0; i < kept_count; i++) PURR_REQUIRE(purr_entity_alive(&copy, kept[i]));
            if (step % 100 == 45) { // Back to it, its clock with it
                purr_entities_copy(&t, &copy);
                memcpy(alive, kept, kept_count * sizeof *alive);
                count = kept_count;
            }
        }
        for (uint32_t i = 0; i < count; i++) {
            const uint32_t at = purr_entity_slot_index(&t, alive[i]);
            PURR_REQUIRE(at != UINT32_MAX && purr_entity_equal(purr_entity_in_slot(&t, at), alive[i]));
        }
    }
    const uint32_t size = purr_entities_packed_size(&t);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    purr_writer w = {bytes, size, 0, false, false};
    purr_entities_pack(&t, &w);
    purr_reader r = {bytes, size, 0, false};
    purr_entities again = {0};
    PURR_REQUIRE(purr_entities_unpack(&again, &r));
    for (uint32_t i = 0; i < count; i++) PURR_REQUIRE(purr_entity_slot_index(&again, alive[i]) == purr_entity_slot_index(&t, alive[i]));
    PURR_CHECK(purr_entities_hash(1u, &again) == purr_entities_hash(1u, &t));
    free(bytes);
    free(alive);
    free(kept);
    purr_entities_free(&again);
    purr_entities_free(&copy);
    purr_entities_free(&t);
}

PURR_TEST(entity_create_keys_and_destroy_hinted)
{
    purr_entities batched = {0}, single = {0};
    purr_entity keys[80];
    for (uint32_t i = 0; i < 80u; i++) keys[i] = (purr_entity){1u + i / 30u, 100u + i};
    purr_entity_create_keys(&batched, keys, 80u);
    for (uint32_t i = 0; i < 80u; i++) {
        (void)purr_entity_create_key(&single, keys[i]);
        purr_entity_set_location(&batched, keys[i], (purr_location){i % 3u, i});
        purr_entity_set_location(&single, keys[i], (purr_location){i % 3u, i});
    }
    PURR_CHECK(purr_entities_hash(1u, &batched) == purr_entities_hash(1u, &single));

    // Exact hint, wrong hint (another live slot), out-of-range hint, and double-destroy
    purr_location loc = {0};
    const uint32_t s5 = purr_entity_slot_location(&batched, keys[5], &loc);
    PURR_REQUIRE(s5 != UINT32_MAX && loc.archetype == 5u % 3u && loc.row == 5u);
    PURR_CHECK(purr_entity_destroy_hinted(&batched, keys[5], s5));
    PURR_CHECK(!purr_entity_destroy_hinted(&batched, keys[5], s5)); // Already destroyed
    PURR_CHECK(purr_entity_destroy(&single, keys[5]));

    const uint32_t s7 = purr_entity_slot_location(&batched, keys[7], &loc);
    PURR_CHECK(purr_entity_destroy_hinted(&batched, keys[7], s7 == 0u ? 1u : 0u)); // Wrong slot hint falls back
    PURR_CHECK(purr_entity_destroy(&single, keys[7]));

    PURR_CHECK(purr_entity_destroy_hinted(&batched, keys[9], UINT32_MAX)); // Out-of-range hint falls back
    PURR_CHECK(purr_entity_destroy(&single, keys[9]));

    // Reuse slot s5 with a new entity, then try destroying the old keys[5] with stale hint s5
    const purr_entity newer = {4u, 9999u};
    purr_entity_create_keys(&batched, &newer, 1u);
    (void)purr_entity_create_key(&single, newer);
    PURR_CHECK(!purr_entity_destroy_hinted(&batched, keys[5], s5));
    PURR_CHECK(purr_entity_alive(&batched, newer));
    PURR_CHECK(purr_entities_hash(1u, &batched) == purr_entities_hash(1u, &single));

    purr_location absent = {0};
    PURR_CHECK(purr_entity_slot_location(&batched, keys[5], &absent) == UINT32_MAX && absent.archetype == PURR_ARCHETYPE_NONE);
    purr_entities_free(&batched);
    purr_entities_free(&single);
}

PURR_TEST(entity_births_and_order_storage_reuse_across_clocks_and_copies)
{
    purr_entities cur = {0}, snap = {0}, snap2 = {0};
    const uint32_t arch0[1] = {0u};
    const uint32_t arch01[2] = {0u, 1u};
    for (uint64_t clk = 1u; clk <= 12u; clk++) {
        for (uint32_t i = 0; i < 16u; i++) {
            const purr_entity e = {clk, clk * 100u + i};
            purr_entity_create_key(&cur, e);
            purr_entity_set_location(&cur, e, (purr_location){i & 1u, (uint32_t)(clk * 16u + i)});
        }
        uint32_t n0 = 0, n01 = 0;
        (void)purr_entities_ordered_archetypes(&cur, arch0, 1u, &n0);
        (void)purr_entities_ordered_archetypes(&cur, arch01, 2u, &n01);
        PURR_CHECK(n0 == clk * 8u - (clk - 1u) && n01 == clk * 16u - (clk - 1u));
        const uint64_t h_cur = purr_entities_hash(1u, &cur);
        purr_entities_copy(&snap, &cur);
        PURR_CHECK(purr_entities_hash(1u, &snap) == h_cur);
        // Advance clock on cur while snap still shares the previous clock's births page.
        if (clk == 6u) purr_entities_copy(&snap2, &snap);
        const purr_entity gone = {clk, clk * 100u};
        PURR_CHECK(purr_entity_destroy(&cur, gone));
        PURR_CHECK(purr_entity_alive(&snap, gone));
        PURR_CHECK(!purr_entity_unregistered_key(&snap, clk, clk * 100u + 1u));
        PURR_CHECK(purr_entities_hash(1u, &snap) == h_cur);
    }
    // Copy back from older snapshot (different clock, pages, order log) and verify isolation.
    const uint64_t h_s2 = purr_entities_hash(1u, &snap2);
    purr_entities_copy(&cur, &snap2);
    PURR_CHECK(purr_entities_hash(1u, &cur) == h_s2);
    PURR_CHECK(!purr_entity_unregistered_key(&cur, 6u, 601u));
    PURR_CHECK(purr_entity_unregistered_key(&cur, 12u, 1201u));
    purr_entities_free(&cur);
    purr_entities_free(&snap);
    purr_entities_free(&snap2);
}

PURR_TEST(entity_compact_births_external_birth_and_direct_apply)
{
    purr_entities a = {0}, b = {0}, snap = {0};
    // Exercise compact births across 64 -> 128 -> 256 growth, clock rollover reuse, and empty-next places_remove.
    for (uint64_t clk = 1u; clk <= 6u; clk++) {
        const uint32_t count = clk == 3u ? 140u : 45u;
        purr_entity keys[140];
        for (uint32_t i = 0; i < count; i++) keys[i] = (purr_entity){clk, clk * 1000u + i + 1u};
        purr_entity_create_keys(&a, keys, count);
        for (uint32_t i = 0; i < count; i++) (void)purr_entity_create_key(&b, keys[i]);
        for (uint32_t i = 0; i < count; i++) {
            purr_entity_set_location_direct(&a, keys[i], (purr_location){i % 3u, i});
            purr_entity_set_location(&b, keys[i], (purr_location){i % 3u, i});
        }
        PURR_CHECK(a.correction_marks == 0u && b.correction_marks == 0u);
        PURR_CHECK(purr_entities_hash(1u, &a) == purr_entities_hash(1u, &b));
        purr_entities_copy(&snap, &a);
        // Destroy half via direct hinted path (including wrong hint fallback) so reuse triggers places_remove.
        for (uint32_t i = 0; i < count; i += 2u) {
            purr_location loc;
            const uint32_t slot = purr_entity_slot_location(&a, keys[i], &loc);
            PURR_REQUIRE(slot != UINT32_MAX && loc.row == i);
            PURR_REQUIRE(purr_entity_destroy_hinted_direct(&a, keys[i], i % 4u == 0u ? slot : UINT32_MAX));
            PURR_REQUIRE(purr_entity_destroy(&b, keys[i]));
        }
        PURR_CHECK(purr_entities_hash(1u, &a) == purr_entities_hash(1u, &b));
        // Previous snapshot keeps its own births intact.
        PURR_CHECK(!purr_entity_unregistered_key(&snap, clk, clk * 1000u + 1u));
        PURR_CHECK(purr_entity_unregistered_key(&snap, clk, UINT64_C(0xdeadbeef)));
    }

    // Install an external identity at a higher clock (updates external_birth), then create a non-colliding key at
    // that clock and pack/unpack/delta round-trip both.
    const purr_entity ext = {10u, UINT64_C(0xabcdef1234567890)};
    PURR_REQUIRE(purr_entity_install(&a, ext));
    PURR_REQUIRE(purr_entity_install(&b, ext));
    PURR_CHECK(a.external_birth >= 10u);
    const purr_entity after = {10u, UINT64_C(0x1111222233334444)};
    (void)purr_entity_create_key(&a, after);
    (void)purr_entity_create_key(&b, after);
    purr_entity_set_location_direct(&a, after, (purr_location){1u, 7u});
    purr_entity_set_location(&b, after, (purr_location){1u, 7u});
    PURR_CHECK(a.correction_marks == 0u && b.correction_marks == 0u);
    purr_entity_snap(&a, after);
    purr_entity_snap(&b, after);
    PURR_CHECK(a.correction_marks == 1u && b.correction_marks == 1u);
    PURR_CHECK(purr_entities_hash(1u, &a) == purr_entities_hash(1u, &b));

    const uint32_t sz = purr_entities_packed_size(&a);
    uint8_t *buf = malloc(sz);
    PURR_REQUIRE(buf);
    purr_writer w = {buf, sz, 0, false, false};
    purr_entities_pack(&a, &w);
    purr_reader r = {buf, sz, 0, false};
    purr_entities unpacked = {0};
    PURR_REQUIRE(purr_entities_unpack(&unpacked, &r));
    PURR_CHECK(unpacked.external_birth >= 10u);
    PURR_CHECK(purr_entities_hash(1u, &unpacked) == purr_entities_hash(1u, &a));
    PURR_CHECK(purr_entity_alive(&unpacked, ext) && purr_entity_alive(&unpacked, after));
    PURR_CHECK(!purr_entity_unregistered_key(&unpacked, 10u, after.lineage));
    free(buf);
    purr_entities_free(&unpacked);
    purr_entities_free(&snap);
    purr_entities_free(&a);
    purr_entities_free(&b);
}

PURR_TEST(entity_order_watch_filters_unwatched_archetypes_and_preserves_orders)
{
    purr_entities a = {0}, b = {0}, snap = {0};
    // Seed entities across archetypes 0, 1, 3, and 70 (>= 64).
    purr_entity e0 = purr_entity_create_key(&a, (purr_entity){1u, 10u});
    purr_entity e1 = purr_entity_create_key(&a, (purr_entity){1u, 20u});
    purr_entity e3 = purr_entity_create_key(&a, (purr_entity){1u, 30u});
    purr_entity e70 = purr_entity_create_key(&a, (purr_entity){1u, 40u});
    purr_entity_set_location(&a, e0, (purr_location){0u, 0u});
    purr_entity_set_location(&a, e1, (purr_location){1u, 0u});
    purr_entity_set_location(&a, e3, (purr_location){3u, 0u});
    purr_entity_set_location(&a, e70, (purr_location){70u, 0u});

    // Establish filtered order on {0, 1} only: order_watch_bits should watch only bits 0 and 1.
    const uint32_t watch01[] = {0u, 1u};
    uint32_t n01 = 0u;
    const purr_entity *ord01 = purr_entities_ordered_archetypes(&a, watch01, 2u, &n01);
    PURR_REQUIRE(n01 == 2u && purr_entity_equal(ord01[0], e0) && purr_entity_equal(ord01[1], e1));
    PURR_CHECK(!a.order_watch_all && a.order_watch_bits == 3u);

    // Churn unwatched archetype 3 and PURR_ARCHETYPE_NONE; no order_log should even be allocated.
    for (uint64_t i = 0; i < 32u; i++) {
        purr_entity s = purr_entity_create_key(&a, (purr_entity){2u, 100u + i});
        purr_entity_set_location(&a, s, (purr_location){3u, (uint32_t)i + 1u});
        if (i % 2u == 0u) PURR_REQUIRE(purr_entity_destroy(&a, s));
    }
    PURR_CHECK(a.order_log == NULL);

    // Copy snapshot and verify {0, 1} stays exact while a newly requested {3} builds from slots.
    purr_entities_copy(&snap, &a);
    PURR_CHECK(!snap.order_watch_all && snap.order_watch_bits == 3u);
    ord01 = purr_entities_ordered_archetypes(&snap, watch01, 2u, &n01);
    PURR_REQUIRE(n01 == 2u && purr_entity_equal(ord01[0], e0) && purr_entity_equal(ord01[1], e1));

    const uint32_t watch3[] = {3u};
    uint32_t n3 = 0u;
    const purr_entity *ord3 = purr_entities_ordered_archetypes(&snap, watch3, 1u, &n3);
    PURR_REQUIRE(n3 == 17u && purr_entity_equal(ord3[0], e3));
    PURR_CHECK(!snap.order_watch_all && snap.order_watch_bits == (1u | 2u | 8u));

    // Moving an entity from unwatched arch 3 into watched arch 1 MUST be logged and reflected.
    purr_entity_set_location(&a, e3, (purr_location){1u, 1u});
    ord01 = purr_entities_ordered_archetypes(&a, watch01, 2u, &n01);
    PURR_REQUIRE(n01 == 3u && purr_entity_equal(ord01[2], e3));

    // Watching archetype >= 64 sets order_watch_all and tracks mutations on arch 70.
    const uint32_t watch70[] = {70u};
    uint32_t n70 = 0u;
    const purr_entity *ord70 = purr_entities_ordered_archetypes(&a, watch70, 1u, &n70);
    PURR_REQUIRE(n70 == 1u && purr_entity_equal(ord70[0], e70));
    PURR_CHECK(a.order_watch_all);
    purr_entity e70b = purr_entity_create_key(&a, (purr_entity){3u, 50u});
    purr_entity_set_location(&a, e70b, (purr_location){70u, 1u});
    ord70 = purr_entities_ordered_archetypes(&a, watch70, 1u, &n70);
    PURR_REQUIRE(n70 == 2u && purr_entity_equal(ord70[1], e70b));

    // Full ordered query sets order_watch_all and tracks subsequent spawns/destroys.
    uint32_t nall = 0u;
    (void)purr_entities_ordered(&b, &nall);
    PURR_CHECK(b.order_watch_all);
    purr_entity eb = purr_entity_create_key(&b, (purr_entity){1u, 7u});
    const purr_entity *all_b = purr_entities_ordered(&b, &nall);
    PURR_REQUIRE(nall == 1u && purr_entity_equal(all_b[0], eb));

    purr_entities_free(&snap);
    purr_entities_free(&a);
    purr_entities_free(&b);
}

// Archetype 1 is its world's own, and the rest copies
static bool owned_there(const void *world, const purr_location at)
{
    return *(const int *)world == 7 && at.archetype == 1u;
}

// What two or more of several tables own, each once, against asking every table for every key
PURR_TEST(entities_owned_twice_are_found_once)
{
    enum { TABLES = 4, KEYS = 900 };
    static const int world = 7;
    uint32_t state = 20270102u, most = 0;
    for (uint32_t round = 0; round < 40; round++) {
        purr_entities t[TABLES] = {0};
        const purr_entities *tables[TABLES];
        const void *worlds[TABLES];
        uint8_t owners[KEYS] = {0}, seen[KEYS] = {0};
        const uint32_t count = round % (TABLES + 1u), keys = 1u + order_roll(&state) % KEYS;
        for (uint32_t k = 0; k < count; k++) {
            tables[k] = &t[k];
            worlds[k] = &world;
            for (uint32_t i = 0; i < keys; i++) {
                const uint32_t way = order_roll(&state) % 8u; // Not there, was there, a copy, in no table of its world, or its own
                if (way < 2u) continue;
                const purr_entity e = purr_entity_create_key(&t[k], (purr_entity){1u + i / 200u, 1u + i});
                if (way == 3u) purr_entity_set_location(&t[k], e, (purr_location){2u, i});
                if (way > 4u) purr_entity_set_location(&t[k], e, (purr_location){1u, i});
                if (way == 2u || way == 5u) PURR_REQUIRE(purr_entity_destroy(&t[k], e));
                owners[i] += way > 5u;
            }
        }
        const uint64_t mark = purr_scratch_mark();
        purr_entity *found;
        const uint32_t n = purr_entities_owned_twice(tables, worlds, count, owned_there, &found);
        uint32_t want = 0;
        for (uint32_t i = 0; i < keys; i++) want += owners[i] > 1u;
        PURR_CHECK(n == want);
        for (uint32_t i = 0; i < n; i++) {
            const uint32_t key = (uint32_t)(found[i].lineage - 1u);
            PURR_REQUIRE(key < keys && found[i].birth == 1u + key / 200u);
            PURR_CHECK(owners[key] > 1u && !seen[key]++);
        }
        if (n > most) most = n;
        purr_scratch_reset(mark);
        for (uint32_t k = 0; k < count; k++) purr_entities_free(&t[k]);
    }
    PURR_CHECK(most > 100u); // (More than the list has room for at first)
}
