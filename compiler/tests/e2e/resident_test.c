#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/resident.h"
#include "purr_test.h"

// Resident state: resident_c.c keeps eight counters in the engine's arena; snapshots, rollbacks,
// packing and deltas carry them, and the hash covers the digest only.

int64_t resident_test_cell(const purr_resident *r, int i);
purr_arena *resident_test_arena(void);
int resident_test_packs(void);
int resident_test_unpacks(void);

static purr_world world;
static purr_world snapshot;
static purr_world twin;
static purr_world again;

static uint64_t tick(purr_world *w)
{
    purr_world_tick(w);
    return purr_world_hash(w);
}

PURR_TEST(resident_arenas_survive_local_state_reinitialization)
{
    purr_world_init(&world, 1.0f / 60.0f);
    tick(&world);
    purr_arena *arena = resident_test_arena();
    const uint64_t kind = world.Tally.state.kind;
    const uint64_t hash = purr_world_hash(&world);
    purr_local local = {0};
    purr_local_init(&local);
    PURR_CHECK(purr_resident_arena(kind) == arena);
    purr_local_init(&local);
    PURR_CHECK(purr_resident_arena(kind) == arena);
    purr_local_free(&local);
    memset(&local, 0xa5, sizeof local);
    PURR_CHECK(purr_resident_arena(kind) == arena);
    purr_local next = {0};
    purr_local_init(&next);
    PURR_CHECK(purr_resident_arena(kind) == arena);
    bool kept = false;
    for (int i = 0; i < PURR_RESIDENT_KINDS; i++) kept = kept || next.purr_residents.arena[i] == arena;
    PURR_CHECK(kept && purr_world_hash(&world) == hash);
    purr_local_free(&next);
    purr_world_free(&world);
}

static bool same_cells(const purr_resident *a, const purr_resident *b)
{
    for (int i = 0; i < 8; i++) {
        if (resident_test_cell(a, i) != resident_test_cell(b, i)) return false;
    }
    return true;
}

PURR_TEST(resident_state_rides_in_the_world_and_rolls_back_with_it)
{
    purr_world_init(&world, 1.0f / 60.0f);
    uint64_t hashes[8];
    for (int t = 0; t < 2; t++) hashes[t] = tick(&world);
    PURR_CHECK(world.Tally.steps == 2);
    PURR_CHECK(world.Tally.state.kind == purr_resident_kind_of("tally"));
    PURR_CHECK(world.Tally.state.stamp == 2 && world.Tally.state.pages != NULL);
    PURR_CHECK(world.Tally.seen == resident_test_cell(&world.Tally.state, 3));
    PURR_CHECK(hashes[0] != hashes[1]);
    PURR_CHECK(purr_arena_stamp(resident_test_arena()) == 2);

    purr_world_copy(&snapshot, &world);
    PURR_CHECK(snapshot.Tally.state.pages == world.Tally.state.pages && world.Tally.state.pages->refs == 2);
    PURR_CHECK(purr_world_hash(&snapshot) == hashes[1]);

    // On to tick 5: the world's pages part from the snapshot's as they're committed into
    for (int t = 2; t < 5; t++) hashes[t] = tick(&world);
    PURR_CHECK(snapshot.Tally.state.pages != world.Tally.state.pages && snapshot.Tally.state.pages->refs == 1);
    PURR_CHECK(snapshot.Tally.state.stamp == 2 && world.Tally.state.stamp == 5);
    int64_t at_five = 0, at_two = 0;
    for (int i = 0; i < 8; i++) at_five += resident_test_cell(&world.Tally.state, i);
    for (int i = 0; i < 8; i++) at_two += resident_test_cell(&snapshot.Tally.state, i); // Restores the arena to the snapshot's state
    PURR_CHECK(purr_arena_stamp(resident_test_arena()) == 2);
    PURR_CHECK(at_two < at_five);

    // A rollback: the snapshot ticks on from where it was, and comes out as the world did
    PURR_CHECK(tick(&snapshot) == hashes[2]);
    PURR_CHECK(snapshot.Tally.state.stamp == 3);
    // ...and the world, at tick 5, goes on from its own state, which the arena no longer held
    hashes[5] = tick(&world);
    PURR_CHECK(world.Tally.state.stamp == 6);
    purr_world_init(&twin, 1.0f / 60.0f);
    for (int t = 0; t < 6; t++) tick(&twin);
    PURR_CHECK(purr_world_hash(&twin) == hashes[5]);
    PURR_CHECK(same_cells(&twin.Tally.state, &world.Tally.state));

    purr_world_free(&snapshot);
    purr_world_free(&twin);
    PURR_CHECK(world.Tally.state.pages->refs == 1);
    purr_world_free(&world);
}

// Pack/unpack carries the state as the library's canonical bytes, with no page pointers, and the same hash.
PURR_TEST(resident_state_is_packed_as_canonical_bytes)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int t = 0; t < 4; t++) tick(&world);
    const uint64_t hash = purr_world_hash(&world);
    const int packs = resident_test_packs();
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes);
    PURR_CHECK(purr_world_pack(&world, bytes, size) == size);
    PURR_CHECK(resident_test_packs() == packs + 1); // Sized and written with one call of the library's
    // The pages' pointer isn't in the bytes
    purr_world header;
    memcpy(&header, bytes, sizeof header);
    PURR_CHECK(header.Tally.state.pages == NULL && header.Tally.state.stamp == 4);

    PURR_REQUIRE(purr_world_unpack(&again, bytes, size));
    PURR_CHECK(again.Tally.state.pages != NULL && again.Tally.state.pages != world.Tally.state.pages);
    PURR_CHECK(again.Tally.state.stamp == 4 && again.Tally.state.digest == world.Tally.state.digest);
    PURR_CHECK(purr_world_hash(&again) == hash);
    PURR_CHECK(same_cells(&again.Tally.state, &world.Tally.state));
    PURR_CHECK(tick(&again) == tick(&world));
    PURR_CHECK(same_cells(&again.Tally.state, &world.Tally.state));
    free(bytes);

    // Bytes cut short are refused, and leave nothing behind
    const uint32_t whole = purr_world_pack(&world, NULL, 0);
    bytes = malloc(whole);
    PURR_REQUIRE(bytes);
    purr_world_pack(&world, bytes, whole);
    PURR_CHECK(!purr_world_unpack(&twin, bytes, whole - 20u));
    PURR_CHECK(twin.Tally.state.pages == NULL);
    free(bytes);
    purr_world_free(&again);
    purr_world_free(&world);
}

// In a delta the state is what its base lacks of it (purr/resident.h, The field in a delta): whole from nothing,
// none of it from a base that has it, and what differs from a base that has another. Counted in calls of the
// library's: a state its base has is neither packed nor made again.
PURR_TEST(resident_state_in_a_delta_is_what_its_base_lacks)
{
    purr_world_init(&world, 1.0f / 60.0f);
    for (int t = 0; t < 3; t++) tick(&world);
    purr_world_copy(&snapshot, &world);
    for (int t = 0; t < 3; t++) tick(&world);
    const uint64_t hash = purr_world_hash(&world);

    // From nothing: whole, with one call to pack it and one to make it
    int packs = resident_test_packs(), unpacks = resident_test_unpacks();
    uint32_t whole;
    uint8_t *delta = purr_world_pack_delta(&world, NULL, NULL, 0, &whole);
    PURR_REQUIRE(delta);
    PURR_REQUIRE(purr_world_unpack_delta(&again, NULL, delta, whole));
    PURR_CHECK(resident_test_packs() == packs + 1 && resident_test_unpacks() == unpacks + 1);
    PURR_CHECK(purr_world_hash(&again) == hash && same_cells(&again.Tally.state, &world.Tally.state));
    free(delta);
    purr_world_free(&again);

    // From the world as it was before a tick that left the state alone (a copy: the same table of pages): none of
    // it, no call of the library's, and the world made has its base's pages
    purr_world_copy(&twin, &world);
    packs = resident_test_packs();
    unpacks = resident_test_unpacks();
    uint32_t rest;
    delta = purr_world_pack_delta(&world, &twin, NULL, 0, &rest);
    PURR_REQUIRE(delta);
    PURR_REQUIRE(purr_world_unpack_delta(&again, &twin, delta, rest));
    PURR_CHECK(resident_test_packs() == packs && resident_test_unpacks() == unpacks);
    PURR_CHECK(again.Tally.state.pages == twin.Tally.state.pages && twin.Tally.state.pages->refs == 3);
    PURR_CHECK(purr_world_hash(&again) == hash && same_cells(&again.Tally.state, &world.Tally.state));
    PURR_CHECK(rest + 8u * 9u <= whole); // Without the stamp and the eight counters, at the least
    PURR_CHECK(tick(&again) == tick(&twin)); // ...and goes on from them as its base does
    free(delta);
    purr_world_free(&again);
    purr_world_free(&twin);

    // From a base three ticks before: the bytes that differ, and a state of its own made of them
    unpacks = resident_test_unpacks();
    uint32_t near;
    delta = purr_world_pack_delta(&world, &snapshot, NULL, 0, &near);
    PURR_REQUIRE(delta);
    PURR_REQUIRE(purr_world_unpack_delta(&again, &snapshot, delta, near));
    PURR_CHECK(resident_test_unpacks() == unpacks + 1);
    PURR_CHECK(purr_world_hash(&again) == hash && same_cells(&again.Tally.state, &world.Tally.state));
    PURR_CHECK(again.Tally.state.pages != snapshot.Tally.state.pages && again.Tally.state.pages != world.Tally.state.pages);
    // It's a delta of that base: on the world itself it's turned down, and leaves nothing behind
    PURR_CHECK(!purr_world_unpack_delta(&twin, &world, delta, near));
    PURR_CHECK(twin.Tally.state.pages == NULL);
    free(delta);
    purr_world_free(&again);

    // What a receiver lacks, asked by the hashes: one whose world has the state says so by its bytes and is sent
    // none of it, whatever table of pages it has them in; one with the state of three ticks before is sent it
    uint32_t list_size;
    uint8_t *list = purr_world_hash_pages(&world, &list_size);
    uint8_t lacks[256];
    const uint32_t packed = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(packed);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, packed) == packed);
    PURR_REQUIRE(purr_world_unpack(&twin, bytes, packed)); // The same world on another machine: pages of its own
    free(bytes);
    PURR_CHECK(twin.Tally.state.pages != world.Tally.state.pages);
    uint32_t lacks_size = purr_world_need_pages(&twin, list, list_size, lacks, sizeof lacks);
    unpacks = resident_test_unpacks();
    uint32_t had;
    delta = purr_world_pack_delta(&world, NULL, lacks, lacks_size, &had);
    PURR_REQUIRE(delta);
    PURR_REQUIRE(purr_world_unpack_delta(&again, &twin, delta, had));
    PURR_CHECK(resident_test_unpacks() == unpacks && again.Tally.state.pages == twin.Tally.state.pages);
    PURR_CHECK(purr_world_hash(&again) == hash && same_cells(&again.Tally.state, &world.Tally.state));
    free(delta);
    purr_world_free(&again);
    purr_world_free(&twin);

    lacks_size = purr_world_need_pages(&snapshot, list, list_size, lacks, sizeof lacks);
    unpacks = resident_test_unpacks();
    uint32_t lacked;
    delta = purr_world_pack_delta(&world, NULL, lacks, lacks_size, &lacked);
    PURR_REQUIRE(delta);
    PURR_REQUIRE(purr_world_unpack_delta(&again, &snapshot, delta, lacked));
    PURR_CHECK(resident_test_unpacks() == unpacks + 1 && lacked > had);
    PURR_CHECK(purr_world_hash(&again) == hash && same_cells(&again.Tally.state, &world.Tally.state));
    PURR_CHECK(tick(&again) == tick(&world));
    free(delta);
    free(list);
    purr_world_free(&again);
    purr_world_free(&snapshot);
    purr_world_free(&world);
}
