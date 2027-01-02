#include <stdlib.h>

#include "shard_map.h"
#include "purr/shard.h"
#include "purr_test.h"

PURR_TEST(shard_dependencies_keep_entity_bits_separate_from_singletons)
{
    purr_shard_tick tick = {0};
    const purr_entity target = {UINT64_MAX, UINT64_MAX};
    purr_shard_code = 7;
    purr_shard_occurrence = 3;
    purr_shard_this = (purr_entity){UINT64_C(0x100000001), UINT64_C(0x200000002)};
    purr_shard_note(&tick, target);
    purr_shard_note_singleton(&tick, 2);
    purr_shard_note(&tick, target);
    PURR_REQUIRE(purr_shard_tick_again(&tick));
    purr_shard_ref refs[2];
    PURR_CHECK(purr_shard_touched(&tick, 7, purr_shard_this, 3, refs, 2) == 2);
    PURR_CHECK(purr_entity_equal(refs[0].entity, target) && refs[0].singleton == 0);
    PURR_CHECK(purr_entity_is_null(refs[1].entity) && refs[1].singleton == 3);
    PURR_CHECK(purr_shard_skips(&tick, 7, purr_shard_this, 3));
    PURR_CHECK(!purr_shard_skips(&tick, 7, (purr_entity){1, 2}, 3));
    purr_shard_tick_free(&tick);
    purr_shard_code = purr_shard_occurrence = 0;
    purr_shard_this = (purr_entity){0};
}

PURR_TEST(shard_directory_uses_complete_keys_and_reclaims_clusters)
{
    map64 map = {0};
    for (uint32_t i = 0; i < 512; i++) {
        const purr_entity key = {UINT64_MAX, UINT64_MAX - i};
        map_put(&map, key, i + 1u);
    }
    PURR_CHECK(map.count == 512u && map.room == 1024u);
    PURR_CHECK(map_find(&map, (purr_entity){0}) == NULL);
    for (uint32_t i = 0; i < 512; i += 3) map_remove(&map, (purr_entity){UINT64_MAX, UINT64_MAX - i});
    for (uint32_t i = 0; i < 512; i++) {
        const uint64_t *value = map_find(&map, (purr_entity){UINT64_MAX, UINT64_MAX - i});
        if (i % 3 == 0) PURR_CHECK(value == NULL);
        else PURR_CHECK(value && *value == i + 1u);
    }
    PURR_CHECK(!map_find(&map, (purr_entity){UINT64_MAX - 1u, UINT64_MAX}));
    map_free(&map);
}

PURR_TEST(shard_outbox_carries_both_full_identity_words)
{
    purr_writer w = {.grows = true};
    purr_write_u32(&w, PURR_SHARD_TO_OWNER);
    purr_write_u32(&w, 123);
    write_entity(&w, (purr_entity){UINT64_MAX, UINT64_C(0xabcdef0123456789)});
    purr_write_u32(&w, 7);
    purr_write_u32(&w, 1);
    purr_write_u8(&w, PURR_SHARD_GONE);
    purr_shard_outgoing message;
    purr_reader r = {w.data, w.size, 0, false};
    PURR_REQUIRE(purr_shard_next_outgoing(&r, &message));
    PURR_CHECK(message.entity.birth == UINT64_MAX && message.entity.lineage == UINT64_C(0xabcdef0123456789));
    PURR_CHECK(message.route == PURR_SHARD_TO_OWNER && message.target == 123 && message.number == 7);
    PURR_CHECK(r.at == w.size);
    for (uint32_t size = 0; size < w.size; size++) {
        r = (purr_reader){w.data, size, 0, false};
        PURR_CHECK(!purr_shard_next_outgoing(&r, &message));
    }
    free(w.data);
}
#include "purr/shard_agent.h"
#include "purr/shard_coordinator.h"

static uint32_t applied_batch; // The last instructions the next reports say their shard applied

static bool report_identity_at(purr_shard_coordinator *c, const uint32_t shard, const uint32_t request,
                               const purr_entity key, const bool advertise, const uint64_t clock,
                               const purr_shard_outgoing *outgoing)
{
    purr_writer w = {.grows = true};
    purr_write_u32(&w, PURR_SHARD_REPORT);
    purr_write_u32(&w, shard);
    purr_write_u32(&w, applied_batch);
    purr_write_u32(&w, 1); // Tick
    purr_write_u32(&w, 0); // Injected
    purr_write_u32(&w, 0); // Busy float bits
    purr_write_u32(&w, shard);
    purr_write_u32(&w, shard == 0 ? PURR_SHARD_ROOT_ROLE : PURR_SHARD_REGION);
    purr_write_u32(&w, advertise ? 1 : 0);
    for (uint32_t i = 0; i < 4; i++) purr_write_u32(&w, 0); // ghosts/waiting/outbox/lent
    purr_write_u64(&w, clock);
    purr_write_u32(&w, 0); // Connected
    purr_write_u32(&w, 0); // Presence
    purr_write_u32(&w, request || outgoing ? 1 : 0);
    if (request) {
        purr_writer message = {.grows = true};
        purr_shard_header(&message, PURR_SHARD_BORROW, shard, request);
        purr_write_u32(&message, shard);
        write_entity(&message, key);
        purr_write_u32(&w, PURR_SHARD_TO_OWNER);
        purr_write_u32(&w, 0);
        write_entity(&w, key);
        purr_write_u32(&w, request);
        purr_write_u32(&w, message.size);
        purr_write_bytes(&w, message.data, message.size);
        free(message.data);
    } else if (outgoing) {
        purr_write_u32(&w, outgoing->route);
        purr_write_u32(&w, outgoing->target);
        write_entity(&w, outgoing->entity);
        purr_write_u32(&w, outgoing->number);
        purr_write_u32(&w, outgoing->size);
        purr_write_bytes(&w, outgoing->data, outgoing->size);
    }
    purr_write_u32(&w, 0); // Ghost messages
    purr_write_u8(&w, 0);  // No sample
    purr_write_u8(&w, advertise ? 1 : 0);
    if (advertise) {
        purr_write_u32(&w, 1);
        write_entity(&w, key);
    }
    purr_write_u8(&w, 0); // Ghost ownership
    purr_write_u8(&w, 0); // Checkpoint
    purr_write_u32(&w, 0); // Packets
    const bool ok = !w.overflow && purr_shard_coordinator_report(c, w.data, w.size);
    free(w.data);
    return ok;
}

static bool report_identity(purr_shard_coordinator *c, const uint32_t shard, const uint32_t request,
                            const purr_entity key, const bool advertise)
{
    return report_identity_at(c, shard, request, key, advertise, UINT64_C(0x100000001), NULL);
}

static uint32_t matching_instructions(purr_shard_coordinator *c, const uint32_t shard, const uint8_t kind)
{
    uint32_t size = 0, count = 0;
    uint8_t *bytes = purr_shard_coordinator_instructions(c, shard, &size);
    if (bytes) {
        purr_reader r = {bytes, size, 0, false};
        (void)purr_read_u32(&r);
        (void)purr_read_u32(&r);
        (void)purr_read_u8(&r);
        const uint32_t messages = purr_read_u32(&r);
        for (uint32_t i = 0; i < messages && !r.failed; i++) {
            const uint32_t n = purr_read_u32(&r);
            const uint8_t *message = purr_read_bytes(&r, n);
            if (message && n && message[0] == kind) count++;
        }
        PURR_CHECK(!r.failed);
    }
    free(bytes);
    return count;
}

static uint32_t borrowed_instructions(purr_shard_coordinator *c, const uint32_t shard)
{
    return matching_instructions(c, shard, PURR_SHARD_BORROW);
}

PURR_TEST(shard_new_foreign_keys_route_after_advertisement_without_unknown_bounce)
{
    const purr_shard_coordinator_desc desc = {
        .range = 5, .dims = 2, .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {2, 1, 1},
    };
    purr_shard_coordinator *c = purr_shard_coordinator_create(&desc, 0);
    PURR_REQUIRE(c);
    const purr_entity key = {UINT64_C(0x100000001), UINT64_C(0xfedcba9876543210)};
    PURR_CHECK(purr_shard_coordinator_owner(c, key) == -1);
    PURR_REQUIRE(report_identity(c, 0, 1, key, false));
    purr_shard_coordinator_step(c, 1.0 / 60.0);
    PURR_CHECK(borrowed_instructions(c, 0) == 0);
    PURR_CHECK(borrowed_instructions(c, 1) == 0);
    PURR_CHECK(borrowed_instructions(c, 2) == 0);
    PURR_REQUIRE(report_identity(c, 2, 0, key, true));
    PURR_CHECK(purr_shard_coordinator_owner(c, key) == 2);
    PURR_REQUIRE(report_identity(c, 0, 2, key, false)); // A later bounded retry
    purr_shard_coordinator_step(c, 32.0 / 60.0);
    PURR_CHECK(borrowed_instructions(c, 0) == 0);
    PURR_CHECK(borrowed_instructions(c, 2) == 1);
    PURR_CHECK(purr_shard_coordinator_owner(c, (purr_entity){key.birth, key.lineage - 1u}) == -1);
    purr_shard_coordinator_destroy(c);
}

static uint8_t *checkpoint_payload(void *user, const uint32_t shard, uint32_t *size, uint32_t *tick)
{
    (void)user;
    uint8_t *bytes = malloc(1);
    if (!bytes) return NULL;
    *bytes = (uint8_t)shard;
    *size = 1;
    *tick = 42;
    return bytes;
}

PURR_TEST(shard_checkpoint_bounds_full_keys_and_directory_uniqueness)
{
    const purr_shard_coordinator_desc desc = {
        .range = 5, .dims = 2, .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {2, 1, 1},
    };
    purr_shard_coordinator *source = purr_shard_coordinator_create(&desc, 0);
    PURR_REQUIRE(source);
    const purr_entity key = {UINT64_MAX, UINT64_C(0xfedcba9876543210)};
    PURR_REQUIRE(report_identity(source, 2, 0, key, true));
    uint32_t size = 0;
    uint8_t *bytes = purr_shard_coordinator_save(source, checkpoint_payload, NULL, &size);
    enum { ID = 61 }; // The checkpoint's identity, between its version and its directory
    PURR_REQUIRE(bytes && size >= 32 + ID);
    purr_shard_coordinator *copy = purr_shard_coordinator_load(&desc, bytes, size, 0);
    PURR_REQUIRE(copy);
    PURR_CHECK(purr_shard_coordinator_owner(copy, key) == 2);
    purr_shard_coordinator_destroy(copy);

    uint8_t *bad = malloc((size_t)size + 20u);
    PURR_REQUIRE(bad);
    memcpy(bad, bytes, size);
    memset(bad + ID + 12u, 0, 16u); // Null directory key
    PURR_CHECK(!purr_shard_coordinator_load(&desc, bad, size, 0));
    memcpy(bad, bytes, size);
    memset(bad + ID + 28u, 0xff, 4u); // Owner outside the checkpoint's shard set
    PURR_CHECK(!purr_shard_coordinator_load(&desc, bad, size, 0));
    memcpy(bad, bytes, ID + 32u);
    memcpy(bad + ID + 32u, bytes + ID + 12u, 20u);
    memcpy(bad + ID + 52u, bytes + ID + 32u, size - ID - 32u);
    bad[ID + 8] = 2; // Duplicate full key, with a valid count and byte span
    PURR_CHECK(!purr_shard_coordinator_load(&desc, bad, size + 20u, 0));

    // A huge count must not wrap when converted to a byte span.
    memcpy(bad, bytes, size);
    memset(bad + ID + 8u, 0xff, 4u);
    const uint8_t *world = (const uint8_t *)(uintptr_t)1;
    uint32_t world_size = 77, tick = 88, rewritten_size = 99;
    PURR_CHECK(!purr_shard_checkpoint_world(bad, size, 0, &world, &world_size, &tick));
    PURR_CHECK(world == (const uint8_t *)(uintptr_t)1 && world_size == 77 && tick == 88);
    PURR_CHECK(!purr_shard_checkpoint_rewrite(bad, size, NULL, NULL, NULL, 0, &rewritten_size));
    PURR_CHECK(rewritten_size == 99);
    free(bad);
    free(bytes);
    purr_shard_coordinator_destroy(source);
}

// A checkpoint says which build made it and which world it's of, and only that build loads it
PURR_TEST(shard_checkpoint_is_its_build_s_alone)
{
    purr_shard_coordinator_desc desc = {
        .range = 5, .dims = 2, .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {2, 1, 1},
        .layout = 77, .world_id = {UINT64_C(0x1122334455667788), UINT64_C(0x99aabbccddeeff00)},
    };
    memset(desc.simulation, 0x5a, sizeof desc.simulation);
    purr_shard_coordinator *source = purr_shard_coordinator_create(&desc, 0);
    PURR_REQUIRE(source);
    uint32_t size = 0, second_size = 0;
    uint8_t *bytes = purr_shard_coordinator_save(source, checkpoint_payload, NULL, &size);
    uint8_t *second = purr_shard_coordinator_save(source, checkpoint_payload, NULL, &second_size);
    PURR_REQUIRE(bytes && second);
    purr_shard_checkpoint_id id, next;
    PURR_REQUIRE(purr_shard_checkpoint_identity(bytes, size, &id));
    PURR_REQUIRE(purr_shard_checkpoint_identity(second, second_size, &next));
    PURR_CHECK(memcmp(id.simulation, desc.simulation, 32) == 0 && id.layout == 77 && !id.sealed);
    PURR_CHECK(id.world_id[0] == desc.world_id[0] && id.world_id[1] == desc.world_id[1]);
    PURR_CHECK(next.sequence == id.sequence + 1u); // Each checkpoint of a world has its own number
    free(second);

    // The build that made it loads it, with the world's name and its checkpoints' count
    purr_shard_coordinator_desc same = desc;
    same.world_id[0] = same.world_id[1] = 5; // A host's own for a new world: the checkpoint's wins
    purr_shard_coordinator *copy = purr_shard_coordinator_load(&same, bytes, size, 0);
    PURR_REQUIRE(copy);
    uint64_t world[2] = {0};
    uint32_t sequence = 0;
    purr_shard_coordinator_world(copy, world, &sequence);
    PURR_CHECK(world[0] == desc.world_id[0] && world[1] == desc.world_id[1] && sequence == id.sequence);
    purr_shard_coordinator_destroy(copy);
    PURR_CHECK(purr_shard_checkpoint_fits(bytes, size, desc.simulation, 77) == PURR_SHARD_CHECKPOINT_FITS);
    PURR_CHECK(purr_shard_checkpoint_fits(bytes, size, desc.simulation, 78) == PURR_SHARD_CHECKPOINT_FITS); // Simulation decides

    // Another simulation doesn't, whatever its layout
    purr_shard_coordinator_desc other = desc;
    other.simulation[31] ^= 1u;
    PURR_CHECK(!purr_shard_coordinator_load(&other, bytes, size, 0));
    PURR_CHECK(purr_shard_checkpoint_fits(bytes, size, other.simulation, 77) == PURR_SHARD_CHECKPOINT_OTHER_BUILD);

    // Tables with no simulation identity go by their layout, as admission does
    purr_shard_coordinator_desc plain = desc;
    memset(plain.simulation, 0, sizeof plain.simulation);
    purr_shard_coordinator *bare = purr_shard_coordinator_create(&plain, 0);
    PURR_REQUIRE(bare);
    uint32_t bare_size = 0;
    uint8_t *bare_bytes = purr_shard_coordinator_save(bare, checkpoint_payload, NULL, &bare_size);
    PURR_REQUIRE(bare_bytes);
    PURR_CHECK(purr_shard_checkpoint_fits(bare_bytes, bare_size, plain.simulation, 77) == PURR_SHARD_CHECKPOINT_FITS);
    PURR_CHECK(purr_shard_checkpoint_fits(bare_bytes, bare_size, plain.simulation, 78) == PURR_SHARD_CHECKPOINT_OTHER_BUILD);
    plain.layout = 78;
    PURR_CHECK(!purr_shard_coordinator_load(&plain, bare_bytes, bare_size, 0));
    PURR_CHECK(purr_shard_checkpoint_fits(bare_bytes, bare_size, desc.simulation, 77) == PURR_SHARD_CHECKPOINT_OTHER_BUILD);
    free(bare_bytes);
    purr_shard_coordinator_destroy(bare);

    // An older envelope, a head cut short and flags no checkpoint has aren't checkpoints
    uint8_t *bad = malloc(size);
    PURR_REQUIRE(bad);
    memcpy(bad, bytes, size);
    bad[4] = 6;
    PURR_CHECK(purr_shard_checkpoint_fits(bad, size, desc.simulation, 77) == PURR_SHARD_CHECKPOINT_UNREADABLE);
    PURR_CHECK(!purr_shard_coordinator_load(&desc, bad, size, 0));
    PURR_CHECK(purr_shard_checkpoint_fits(bytes, 40u, desc.simulation, 77) == PURR_SHARD_CHECKPOINT_UNREADABLE);
    memcpy(bad, bytes, size);
    bad[68] = 2;
    PURR_CHECK(!purr_shard_checkpoint_identity(bad, size, &next));
    free(bad);

    // Sealed by its maker; rewritten for another build it's that build's, unsealed, the same world
    PURR_REQUIRE(purr_shard_checkpoint_seal(bytes, size));
    PURR_REQUIRE(purr_shard_checkpoint_identity(bytes, size, &next) && next.sealed);
    copy = purr_shard_coordinator_load(&desc, bytes, size, 0);
    PURR_CHECK(copy != NULL); // A sealed one loads as any
    purr_shard_coordinator_destroy(copy);
    uint32_t taken_size = 0;
    uint8_t *taken = purr_shard_checkpoint_rewrite(bytes, size, NULL, NULL, other.simulation, 91, &taken_size);
    PURR_REQUIRE(taken && taken_size == size);
    PURR_REQUIRE(purr_shard_checkpoint_identity(taken, taken_size, &next));
    PURR_CHECK(memcmp(next.simulation, other.simulation, 32) == 0 && next.layout == 91 && !next.sealed);
    PURR_CHECK(next.world_id[0] == id.world_id[0] && next.world_id[1] == id.world_id[1] && next.sequence == id.sequence);
    PURR_CHECK(memcmp(taken + 69, bytes + 69, size - 69u) == 0); // Every world as it was
    PURR_CHECK(!purr_shard_coordinator_load(&desc, taken, taken_size, 0));
    copy = purr_shard_coordinator_load(&other, taken, taken_size, 0);
    PURR_CHECK(copy != NULL);
    purr_shard_coordinator_destroy(copy);
    free(taken);
    free(bytes);
    purr_shard_coordinator_destroy(source);
}

static purr_shard_coordinator *horizon_coordinator(void)
{
    const purr_shard_coordinator_desc desc = {
        .range = 5, .dims = 2, .world = {{-40, -10, 0}, {40, 10, 0}}, .split = {2, 1, 1},
    };
    return purr_shard_coordinator_create(&desc, 0);
}

static void report_all_past(purr_shard_coordinator *c, const uint64_t clock)
{
    for (uint32_t i = 0; i < 3; i++)
        PURR_CHECK(report_identity_at(c, i, 0, (purr_entity){0}, false, clock, NULL));
}

static bool report_lifetime_message(purr_shard_coordinator *c, const uint32_t shard, const uint64_t clock,
                                    const purr_entity key, const uint8_t kind, const uint32_t number,
                                    const bool malformed)
{
    purr_writer w = {.grows = true};
    purr_shard_header(&w, (purr_shard_kind)kind, shard, number);
    if (kind == PURR_SHARD_ARRIVE) {
        purr_write_u8(&w, 0);
        if (!malformed) {
            purr_write_u32(&w, shard);
            purr_write_u32(&w, 0); // Tick
            purr_write_u32(&w, 1); // Tree count
            purr_write_u32(&w, 16); // Only the coordinator's opaque record prefix is relevant.
            write_entity(&w, key);
        }
    } else write_entity(&w, key);
    const purr_shard_outgoing message = {
        .route = kind == PURR_SHARD_ARRIVE ? PURR_SHARD_TO_SHARD : PURR_SHARD_TO_RELEASE,
        .target = 1, .entity = key, .number = number, .data = w.data, .size = w.size,
    };
    const bool ok = report_identity_at(c, shard, 0, key, false, clock, &message);
    free(w.data);
    return ok;
}

PURR_TEST(shard_old_dead_key_after_private_slot_reuse_gets_authoritative_gone)
{
    purr_shard_coordinator *c = horizon_coordinator();
    PURR_REQUIRE(c);
    purr_entities entities = {0};
    const purr_entity dead = {5, UINT64_MAX};
    purr_entity_create_key(&entities, dead);
    const uint32_t slot = purr_entity_slot_index(&entities, dead);
    PURR_REQUIRE(report_identity_at(c, 2, 0, dead, true, 6, NULL));
    purr_entity_destroy(&entities, dead);
    const purr_entity replacement = {6, UINT64_MAX};
    purr_entity_create_key(&entities, replacement);
    PURR_CHECK(purr_entity_slot_index(&entities, replacement) == slot);
    PURR_CHECK(!purr_entity_died_here(&entities, dead)); // No lifetime history retained by the private slot.
    report_all_past(c, 10);
    PURR_REQUIRE(report_lifetime_message(c, 2, 10, dead, PURR_SHARD_FREED, 1, false));
    purr_shard_coordinator_step(c, 1.0 / 60.0);
    PURR_CHECK(purr_shard_coordinator_owner(c, dead) == -1);
    (void)matching_instructions(c, 0, PURR_SHARD_GONE);
    PURR_REQUIRE(report_identity_at(c, 0, 1, dead, false, 10, NULL));
    purr_shard_coordinator_step(c, 2.0 / 60.0);
    PURR_CHECK(matching_instructions(c, 0, PURR_SHARD_GONE) == 1);
    purr_entities_free(&entities);
    purr_shard_coordinator_destroy(c);
}

PURR_TEST(shard_absence_horizon_waits_for_missing_reports_recovery_and_birth_clock)
{
    for (uint32_t scenario = 0; scenario < 5; scenario++) {
        purr_shard_coordinator *c = horizon_coordinator();
        PURR_REQUIRE(c);
        purr_entity key = {5, UINT64_MAX};
        if (scenario == 0) {
            PURR_REQUIRE(report_identity_at(c, 0, 0, key, false, 10, NULL));
            PURR_REQUIRE(report_identity_at(c, 1, 0, key, false, 10, NULL)); // Shard2 unheard.
        } else {
            report_all_past(c, 10);
            if (scenario == 1) purr_shard_coordinator_restarted(c, 2);
            if (scenario == 2) key.birth = 10; // Same clock.
            if (scenario == 3) key.birth = 11; // Future.
            if (scenario == 4) key.birth = 0;  // Unkeyed trusted C.
        }
        PURR_REQUIRE(report_identity_at(c, 0, 1, key, false, 10, NULL));
        purr_shard_coordinator_step(c, 1.0 / 60.0);
        PURR_CHECK(matching_instructions(c, 0, PURR_SHARD_GONE) == 0);
        // A late birth announcement still resolves the pending logical reference.
        PURR_REQUIRE(report_identity_at(c, 2, 0, key, true, key.birth + 1u, NULL));
        PURR_CHECK(purr_shard_coordinator_owner(c, key) == 2);
        if (scenario == 1) {
            // From before it applied what asks for its messages again from the start: a later one of them alone would
            // pass over those before it, so it isn't carried
            PURR_REQUIRE(report_identity_at(c, 0, 2, key, false, 12, NULL));
            purr_shard_coordinator_step(c, 1.5 / 60.0);
            PURR_CHECK(matching_instructions(c, 2, PURR_SHARD_BORROW) == 0);
            applied_batch = 1;
        }
        PURR_REQUIRE(report_identity_at(c, 0, 2, key, false, 12, NULL));
        applied_batch = 0;
        purr_shard_coordinator_step(c, 2.0 / 60.0);
        PURR_CHECK(matching_instructions(c, 2, PURR_SHARD_BORROW) == 1);
        purr_shard_coordinator_destroy(c);
    }
}

PURR_TEST(shard_pending_and_delayed_handoffs_never_prove_a_birth_absent)
{
    purr_shard_coordinator *c = horizon_coordinator();
    PURR_REQUIRE(c);
    const purr_entity key = {5, UINT64_MAX};
    report_all_past(c, 10);
    // Requester0 is carried before sender2, and a same-tick spawn+handoff has
    // never appeared in an owned-key report. The pending ARRIVE protects it.
    PURR_REQUIRE(report_identity_at(c, 0, 1, key, false, 10, NULL));
    PURR_REQUIRE(report_lifetime_message(c, 2, 10, key, PURR_SHARD_ARRIVE, 1, false));
    purr_shard_coordinator_step(c, 1.0 / 60.0);
    PURR_CHECK(matching_instructions(c, 0, PURR_SHARD_GONE) == 0);
    PURR_CHECK(purr_shard_coordinator_owner(c, key) == 1);
    // Destination1 has not applied/reported the queued ARRIVE, yet its
    // directory key must survive further requests beyond the birth horizon.
    PURR_REQUIRE(report_identity_at(c, 0, 2, key, false, 20, NULL));
    purr_shard_coordinator_step(c, 2.0 / 60.0);
    PURR_CHECK(matching_instructions(c, 0, PURR_SHARD_GONE) == 0);
    PURR_CHECK(matching_instructions(c, 1, PURR_SHARD_BORROW) == 1);
    PURR_CHECK(purr_shard_coordinator_owner(c, key) == 1);
    purr_shard_coordinator_destroy(c);
}

PURR_TEST(shard_malformed_pending_arrive_disables_absence_proof)
{
    purr_shard_coordinator *c = horizon_coordinator();
    PURR_REQUIRE(c);
    const purr_entity unknown = {5, UINT64_MAX};
    report_all_past(c, 10);
    PURR_REQUIRE(report_identity_at(c, 0, 1, unknown, false, 10, NULL));
    PURR_REQUIRE(report_lifetime_message(c, 2, 10, (purr_entity){6, 99}, PURR_SHARD_ARRIVE, 1, true));
    purr_shard_coordinator_step(c, 1.0 / 60.0);
    PURR_CHECK(matching_instructions(c, 0, PURR_SHARD_GONE) == 0);
    purr_shard_coordinator_destroy(c);
}
