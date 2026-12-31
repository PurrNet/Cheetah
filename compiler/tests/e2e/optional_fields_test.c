#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;

// The Main scene is slot 0; its Setup spawns these in order.
static purr_entity HOLDER;
static purr_entity CLEARED;
static purr_entity BODY;

// The game's C: a T? field is its value and whether there is one, zeros when there's none
int32_t PickItem(const Plain value)
{
    return value.item.ok ? value.item.value : -1;
}

void FillItem(Plain *value)
{
    value->item = (purr_optional_int){.value = 41, .ok = true};
    value->rank = (purr_optional_Rank){0};
}

static bool is(const purr_str s, const char *expected)
{
    return s.bytes == (int32_t)strlen(expected) && memcmp(s.ptr, expected, strlen(expected)) == 0;
}

static void frame(const purr_world *now, const purr_world *previous, const float alpha)
{
    purr_views_begin(&views, &devices);
    purr_frame((purr_world *)now, previous, alpha, (purr_world *)now, NULL, 1.0f, &local, &views);
}

PURR_TEST(optional_fields_all_checks_pass)
{
    purr_world_init(&world, 1.0f / 60.0f);
    HOLDER = purr_entity_in_slot(&world.entities, 1);
    CLEARED = purr_entity_in_slot(&world.entities, 2);
    BODY = purr_entity_in_slot(&world.entities, 3);
    purr_world_tick(&world);
    PURR_REQUIRE(purr_has_Results(&world, HOLDER));
    const Results r = purr_get_Results(&world, HOLDER);
    if (r.firstFailure) printf("    check %d failed\n", (int)r.firstFailure);
    if (r.checks != 135) printf("    %d checks\n", (int)r.checks);
    PURR_CHECK(r.checks == 135);
    PURR_CHECK(r.passed == r.checks);
    PURR_CHECK(purr_scratch_mark() == 0); // Every run cleared what it made
    // null given by a prefab, and by a field's default in the struct it is
    int dials = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Dial(&world, e)) continue;
        const Dial dial = purr_get_Dial(&world, e);
        PURR_CHECK(!dial.turned.ok && !dial.tuned.level.ok && dial.tuned.kept == 5);
        dials++;
    }
    PURR_CHECK(dials == 1);
    // Events: one with its fields and one with none of them
    PURR_CHECK(world.Game.hits == 102);
    PURR_CHECK(world.Game.motto.ok && is(purr_text_read(&world.heap, world.Game.motto.value), "check!"));
    PURR_CHECK(world.Game.round == 1 && world.Game.titled);
    PURR_CHECK(world.Game.fast == 4 && world.Game.got == 1);
    purr_world_tick(&world);
    PURR_CHECK(world.Game.round == 2 && !world.Game.titled);
    PURR_CHECK(world.Game.fast == 0 && world.Game.got == 0);
    // A task that waits, with the world as bytes and back in the middle of it
    PURR_CHECK(!world.Game.winner.ok && !world.Game.waited.ok);
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    purr_world restored = {0};
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    for (int i = 0; i < 4; i++) {
        purr_world_tick(&world);
        purr_world_tick(&restored);
    }
    PURR_CHECK(world.Game.waited.ok && world.Game.waited.value == 12);
    PURR_CHECK(world.Game.winner.ok && world.Game.winner.value == 2);
    PURR_CHECK(world.Game.said.ok && is(purr_text_read(&world.heap, world.Game.said.value), "check! waited"));
    PURR_CHECK(purr_world_hash(&restored) == purr_world_hash(&world));
    purr_world_free(&restored);
    purr_world_free(&world);
}

// A field with no value is zeros, whatever it held before: the bytes of a
// component whose fields were set and then taken away are those of one nothing
// ever set, and so is the world's heap.
PURR_TEST(optional_fields_with_no_value_are_zeros)
{
    purr_world_init(&world, 1.0f / 60.0f);
    HOLDER = purr_entity_in_slot(&world.entities, 1);
    CLEARED = purr_entity_in_slot(&world.entities, 2);
    BODY = purr_entity_in_slot(&world.entities, 3);
    const Cleared fresh = purr_get_Cleared(&world, CLEARED);
    purr_world_tick(&world);
    const Cleared set = purr_get_Cleared(&world, CLEARED);
    PURR_CHECK(set.number.ok && set.number.value == 7);
    PURR_CHECK(set.aim.ok && set.aim.value.z == 3.0f);
    PURR_CHECK(set.limits.ok && set.limits.value.min == 4 && set.limits.value.max == 5);
    PURR_CHECK(set.text.ok && is(purr_text_read(&world.heap, set.text.value), "some text"));
    PURR_CHECK(set.list.ok && purr_list_read_count(&world.heap, set.list.value) == 3);
    PURR_CHECK(set.slot.item.ok && set.slot.label.ok);
    PURR_CHECK(memcmp(&set, &fresh, sizeof set) != 0);
    purr_world_tick(&world);
    const Cleared cleared = purr_get_Cleared(&world, CLEARED);
    for (size_t i = 0; i < sizeof cleared; i++) {
        if (((const uint8_t *)&cleared)[i] != ((const uint8_t *)&fresh)[i]) printf("    byte %d of Cleared is %d\n", (int)i, (int)((const uint8_t *)&cleared)[i]);
    }
    PURR_CHECK(memcmp(&cleared, &fresh, sizeof cleared) == 0);
    static const Cleared zeros = {.slot = {.amount = 1.0f}};
    PURR_CHECK(memcmp(&cleared, &zeros, sizeof cleared) == 0);
    // And the whole world is the one where nothing ever set the ones that keep nothing in the heap: a heap that gave
    // text and lists out and took them back is as it is after any text or list
    static purr_world quiet;
    purr_world_init(&quiet, 1.0f / 60.0f);
    quiet.Game.quiet = true;
    purr_world_tick(&quiet);
    PURR_CHECK(purr_world_hash(&quiet) != purr_world_hash(&world));
    purr_world_tick(&quiet);
    quiet.Game.quiet = false;
    PURR_CHECK(purr_world_hash(&quiet) == purr_world_hash(&world));
    purr_world_free(&quiet);
    purr_world_free(&world);
}

// The world with T? fields in it, through a copy, as bytes and back, and a
// tick more on each. The hash is every platform's.
PURR_TEST(optional_fields_snapshot_pack_and_hash_the_same_everywhere)
{
    purr_world_init(&world, 1.0f / 60.0f);
    HOLDER = purr_entity_in_slot(&world.entities, 1);
    CLEARED = purr_entity_in_slot(&world.entities, 2);
    BODY = purr_entity_in_slot(&world.entities, 3);
    purr_world_tick(&world);
    const Holder holder = purr_get_Holder(&world, HOLDER);
    PURR_CHECK(holder.target.ok && holder.target.value == 9);
    PURR_CHECK(!holder.name.ok && holder.name.value.at == 0);
    PURR_CHECK(holder.kinds.inner.ok && holder.kinds.inner.value.item.ok && holder.kinds.inner.value.item.value == 12);
    PURR_CHECK(is(purr_text_read(&world.heap, holder.kinds.inner.value.label.value), "read"));
    PURR_CHECK(holder.kinds.picks.ok && purr_list_read_count(&world.heap, holder.kinds.picks.value) == 0);
    PURR_CHECK(holder.kinds.counts.ok && !holder.picks.ok);
    PURR_CHECK(sizeof(holder.target) == 8 && sizeof(holder.kinds.flag) == 2 && sizeof(holder.kinds.big) == 16);

    purr_world copy = {0};
    purr_world_copy(&copy, &world);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    const uint32_t size = purr_world_pack(&world, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(&world, bytes, size) == size);
    purr_world restored = {0};
    PURR_REQUIRE(purr_world_unpack(&restored, bytes, size));
    free(bytes);
    PURR_CHECK(purr_world_hash(&restored) == purr_world_hash(&world));
    const Holder back = purr_get_Holder(&restored, HOLDER);
    PURR_CHECK(memcmp(&back, &holder, sizeof back) == 0);
    purr_world_tick(&world);
    purr_world_tick(&restored);
    purr_world_tick(&copy);
    const uint64_t hash = purr_world_hash(&world);
    PURR_CHECK(purr_world_hash(&restored) == hash && purr_world_hash(&copy) == hash);
    if (hash != OPTIONAL_FIELDS_HASH) printf("    world: hash is %" PRIu64 "ull, expected %" PRIu64 "ull\n", hash, (uint64_t)OPTIONAL_FIELDS_HASH);
    PURR_CHECK(hash == OPTIONAL_FIELDS_HASH);

    // What changed from one tick to the next, as a delta, comes out the same world
    purr_world base = {0};
    purr_world_copy(&base, &world);
    purr_world_tick(&world);
    uint32_t delta_size = 0;
    uint8_t *delta = purr_world_pack_delta(&world, &base, NULL, 0, &delta_size);
    purr_world made = {0};
    PURR_REQUIRE(delta && purr_world_unpack_delta(&made, &base, delta, delta_size));
    free(delta);
    PURR_CHECK(purr_world_hash(&made) == purr_world_hash(&world));
    purr_world_free(&made);
    purr_world_free(&base);
    purr_world_free(&restored);
    purr_world_free(&copy);
    purr_world_free(&world);
}

// The input's T? fields: from C as a struct, repaired on the way in, and as
// bits, whole and as what changed.
PURR_TEST(optional_fields_in_the_input_pack_and_repair)
{
    purr_world_init(&world, 1.0f / 60.0f);
    HOLDER = purr_entity_in_slot(&world.entities, 1);
    CLEARED = purr_entity_in_slot(&world.entities, 2);
    BODY = purr_entity_in_slot(&world.entities, 3);
    Controls in = {0};
    in.aim = (purr_optional_float){.value = 0.25f, .ok = true};
    in.choice = (purr_optional_int){.value = -7, .ok = true};
    purr_world_set_input(&world, purr_player_from_index(0), in);
    purr_world_tick(&world);
    PURR_CHECK(world.Game.aim.ok && world.Game.aim.value == 0.25f);
    PURR_CHECK(!world.Game.fire.ok && world.Game.choice.ok && world.Game.choice.value == -7);

    // One with no value that came with bytes beside it, and padding that isn't zeros: zeros in the world
    Controls dirty = {0};
    dirty.aim.value = 9.0f;
    dirty.choice.value = 12;
    dirty.fire.value = true;
    memset(dirty.aim.purr_pad0, 0xa5, sizeof dirty.aim.purr_pad0);
    memset(dirty.choice.purr_pad0, 0xa5, sizeof dirty.choice.purr_pad0);
    purr_world_set_input(&world, purr_player_from_index(0), dirty);
    purr_world_tick(&world);
    static const Controls none = {0};
    PURR_CHECK(memcmp(&world.inputs[0], &none, sizeof none) == 0);
    PURR_CHECK(!world.Game.aim.ok && world.Game.aim.value == 0.0f && !world.Game.choice.ok && world.Game.choice.value == 0);

    uint8_t bytes[64];
    Controls out;
    memset(&out, 0xff, sizeof out);
    const uint32_t empty = purr_game_api.write_input(&none, bytes, sizeof bytes);
    if (empty != 2) printf("    an input with nothing is %d bytes\n", (int)empty);
    PURR_REQUIRE(empty == 2 && purr_game_api.read_input(bytes, empty, &out)); // A bit for each that's not there, and the slot's byte
    PURR_CHECK(memcmp(&out, &none, sizeof out) == 0);
    in.fire = (purr_optional_bool){.value = false, .ok = true};
    in.slot = 3;
    const uint32_t full = purr_game_api.write_input(&in, bytes, sizeof bytes);
    memset(&out, 0xff, sizeof out);
    PURR_REQUIRE(full > empty && purr_game_api.read_input(bytes, full, &out));
    PURR_CHECK(memcmp(&out, &in, sizeof out) == 0);
    for (int k = 0; k < 4; k++) { // To a value, to another, to nothing, and from nothing
        Controls from = k == 3 ? none : in;
        Controls to = in;
        if (k == 0) to.aim.value = 0.5f;
        if (k == 1) to.choice = (purr_optional_int){.value = 8, .ok = true};
        if (k == 2) to = none;
        const uint32_t delta = purr_game_api.write_input_delta(&to, &from, bytes, sizeof bytes);
        memset(&out, 0xff, sizeof out);
        PURR_REQUIRE(delta > 0 && purr_game_api.read_input_delta(bytes, delta, &from, &out));
        PURR_CHECK(memcmp(&out, &to, sizeof out) == 0);
    }
    purr_world_free(&world);
}

// Commands with T? fields: packed with a bit for each, and the value only
// where there is one; local events and local entities keep theirs too.
PURR_TEST(optional_fields_cross_the_wire_in_commands)
{
    purr_world_init(&world, 1.0f / 60.0f);
    HOLDER = purr_entity_in_slot(&world.entities, 1);
    CLEARED = purr_entity_in_slot(&world.entities, 2);
    BODY = purr_entity_in_slot(&world.entities, 3);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    purr_world_tick(&world);
    local.Seen.send = true;
    frame(&world, NULL, 1.0f);
    PURR_CHECK(local.Seen.winner.ok && local.Seen.winner.value == 2);
    PURR_CHECK(local.Seen.motto.ok && is(purr_text_read(&local.heap, local.Seen.motto.value), "check!"));
    PURR_CHECK(local.Seen.best == 2.5f);
    uint8_t bytes[PURR_COMMAND_BYTES];
    uint32_t sizes[2] = {0, 0};
    for (uint32_t i = 0; i < 2; i++) {
        const uint8_t *data = purr_local_command(&local, 0, &sizes[i]);
        PURR_REQUIRE(data && sizes[i] > 0 && sizes[i] <= PURR_COMMAND_BYTES);
        memcpy(bytes, data, sizes[i]);
        PURR_CHECK(purr_game_api.check_command(bytes, sizes[i], NULL));
        for (uint32_t n = 0; n < sizes[i]; n++) PURR_CHECK(!purr_game_api.check_command(bytes, n, NULL));
        PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, i + 1, bytes, sizes[i]));
        purr_local_command_sent(&local, 0);
        purr_world_tick(&world);
        if (i == 0) {
            PURR_CHECK(world.Game.renamed == 21);
            PURR_CHECK(world.Game.renamedTo.ok && is(purr_text_read(&world.heap, world.Game.renamedTo.value), "Ada"));
            PURR_CHECK(!world.Game.renamedLevel.ok && world.Game.renamedLevel.value == 0);
        } else {
            PURR_CHECK(world.Game.renamed == 121);
            PURR_CHECK(!world.Game.renamedTo.ok && world.Game.renamedTo.value.at == 0);
            PURR_CHECK(world.Game.renamedLevel.ok && world.Game.renamedLevel.value == 5);
        }
    }
    // 18 bytes of type and logical target, then: a name's bit, 16 of its length and 3 bytes, a bit, a bit and two ints of a byte,
    // an int (67 bits); and a bit, a bit and an int, a bit, an int of two bytes (27 bits)
    if (sizes[0] != 27 || sizes[1] != 22) printf("    commands of %d and %d bytes\n", (int)sizes[0], (int)sizes[1]);
    PURR_CHECK(sizes[0] == 27 && sizes[1] == 22);
    // The frame's local events and local entity
    frame(&world, NULL, 1.0f);
    PURR_CHECK(!local.Seen.heard.ok && local.Seen.heard.value.at == 0); // The second Heard, with none, was the last
    PURR_CHECK(local.Seen.localSeen.ok && local.Seen.localSeen.value == 1); // A local field, kept from the frame before
    PURR_CHECK(is(purr_text_read(&local.heap, local.Seen.shown), "seen 2"));
    purr_local_free(&local);
    purr_world_free(&world);
}

// A view between two ticks: a T? field is the later tick's, value or nothing, while the float beside it blends.
PURR_TEST(optional_fields_snap_in_views)
{
    static purr_world before;
    purr_world_init(&world, 1.0f / 60.0f);
    HOLDER = purr_entity_in_slot(&world.entities, 1);
    CLEARED = purr_entity_in_slot(&world.entities, 2);
    BODY = purr_entity_in_slot(&world.entities, 3);
    purr_local_init(&local);
    purr_world_tick(&world); // x 10, a speed
    purr_world_copy(&before, &world);
    purr_world_tick(&world); // x 20, none
    frame(&world, &before, 0.5f);
    PURR_CHECK(local.Seen.bodyX == 15.0f);
    PURR_CHECK(!local.Seen.hasSpeed && local.Seen.bodySpeed == -1.0f);
    purr_world_copy(&before, &world);
    purr_world_tick(&world); // x 30, a speed again
    frame(&world, &before, 0.5f);
    PURR_CHECK(local.Seen.bodyX == 25.0f);
    PURR_CHECK(local.Seen.hasSpeed && local.Seen.bodySpeed == 4.0f);
    PURR_CHECK(purr_get_Body(&world, BODY).speed.ok);
    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&world);
}
