#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;
static purr_local local;
static purr_views views;
static purr_devices devices;
static purr_entity first;
static purr_entity second;

static void start(void)
{
    purr_world_init(&world, 1.0f / 60.0f);
    second = purr_entity_in_slot(&world.entities, 2);
    first = purr_entity_in_slot(&world.entities, 1);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
    local.UI.target = first;
}

static void frame(void)
{
    purr_views_begin(&views, &devices);
    purr_frame(&world, NULL, 1, &world, NULL, 1.0f, &local, &views);
}

// The oldest command waiting in the default channel, copied out
static uint32_t pending(uint8_t bytes[PURR_COMMAND_BYTES])
{
    uint32_t size = 0;
    const uint8_t *data = purr_local_command(&local, 0, &size);
    PURR_CHECK(data && size > 0 && size <= PURR_COMMAND_BYTES);
    if (!data || !size || size > PURR_COMMAND_BYTES) return 0;
    memcpy(bytes, data, size);
    uint32_t channel = 7;
    PURR_CHECK(purr_game_api.check_command(bytes, size, &channel));
    PURR_CHECK(channel == 0);
    return size;
}

PURR_TEST(commands_view_submission_copies_text_and_waits_for_match_tick)
{
    start();
    local.UI.send = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = pending(bytes);
    // The next frame and changes to the field cannot invalidate submitted bytes.
    purr_text_use(&world.heap, &local.heap);
    purr_text_set(&local.UI.text, purr_str_from_cstr("changed"), PURR_IN_LOCAL);
    frame();
    uint32_t again_size = 0;
    const uint8_t *again = purr_local_command(&local, 0, &again_size);
    PURR_REQUIRE(again && again_size == size);
    PURR_CHECK(memcmp(bytes, again, size) == 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    PURR_CHECK(world.Seen.calls == 0);
    PURR_CHECK(purr_game_api.command_sequence(&world, purr_player_from_index(0), 0) == 1);
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.calls == 1);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, purr_get_Name(&world, first).value)), "Alice") == 0);
    PURR_CHECK(world.Seen.count == -2);
    PURR_CHECK(world.Seen.claimed.id == 8);
    PURR_CHECK(purr_entity_equal(world.Seen.other, first));
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.note)), "view") == 0);
    purr_local_command_sent(&local, 0);
    uint32_t left = 1;
    PURR_CHECK(purr_local_command(&local, 0, &left) == NULL && left == 0);
}

PURR_TEST(commands_sender_is_supplied_separately_and_guard_returns_reject)
{
    start();
    local.UI.target = second;
    local.UI.send = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = pending(bytes);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.calls == 0);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, purr_get_Name(&world, second).value)), "before") == 0);
    // Consumed IDs include application-level guard returns; resending can't run again.
    PURR_CHECK(!purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    PURR_CHECK(!purr_game_api.command(&world, purr_player_from_index(-1), 0, 1, bytes, size));
    PURR_CHECK(!purr_game_api.command(&world, purr_player_from_index(PURR_GAME_PLAYERS), 0, 1, bytes, size));
}

PURR_TEST(commands_world_submission_and_local_handler_submission)
{
    start();
    local.UI.announce = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    uint32_t size = pending(bytes);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.announcement)), "Alice") == 0);
    purr_local_command_sent(&local, 0);
    local.UI.handler = true;
    frame();
    size = pending(bytes);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 2, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.calls == 1);
    PURR_CHECK(world.Seen.count == 2);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.note)), "handler") == 0);
}

PURR_TEST(commands_of_another_namespace_are_sent_for_an_entity)
{
    start();
    local.UI.target = second;
    local.UI.buy = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = pending(bytes);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.count == 40);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, purr_get_Name(&world, second).value)), "bought") == 0);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, purr_get_Name(&world, first).value)), "before") == 0);
}

PURR_TEST(commands_wire_rejects_truncation_unknown_types_trailing_bytes_and_bad_utf8)
{
    start();
    local.UI.send = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = pending(bytes);
    for (uint32_t n = 0; n < size; n++) PURR_CHECK(!purr_game_api.check_command(bytes, n, NULL));
    uint8_t altered[PURR_COMMAND_BYTES];
    memcpy(altered, bytes, size);
    altered[0] = 255; altered[1] = 255;
    PURR_CHECK(!purr_game_api.check_command(altered, size, NULL));
    memcpy(altered, bytes, size); altered[size] = 0;
    PURR_CHECK(!purr_game_api.check_command(altered, size + 1, NULL));
    memcpy(altered, bytes, size); altered[2 + sizeof(purr_entity) + 2] = 0xC0;
    PURR_CHECK(!purr_game_api.check_command(altered, size, NULL));
    memcpy(altered, bytes, size); altered[2 + sizeof(purr_entity)] = 255; altered[3 + sizeof(purr_entity)] = 255;
    PURR_CHECK(!purr_game_api.check_command(altered, size, NULL));
    PURR_CHECK(purr_game_api.command_sequence(&world, purr_player_from_index(0), 0) == 0);
}

PURR_TEST(commands_delivery_ids_survive_copy_pack_delta_and_restore)
{
    start();
    local.UI.send = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = pending(bytes);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    purr_world copy = {0};
    purr_world_copy(&copy, &world);
    PURR_CHECK(purr_game_api.command_sequence(&copy, purr_player_from_index(0), 0) == 1);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    uint32_t packed_size = purr_world_pack(&world, NULL, 0);
    uint8_t *packed = malloc(packed_size);
    PURR_REQUIRE(purr_world_pack(&world, packed, packed_size) == packed_size);
    purr_world restored = {0};
    PURR_REQUIRE(purr_world_unpack(&restored, packed, packed_size));
    PURR_CHECK(purr_game_api.command_sequence(&restored, purr_player_from_index(0), 0) == 1);
    PURR_CHECK(!purr_game_api.command(&restored, purr_player_from_index(0), 0, 1, bytes, size));
    PURR_CHECK(purr_world_hash(&restored) == purr_world_hash(&world));
    free(packed);
    purr_world_free(&copy);
    purr_world_free(&restored);
}

PURR_TEST(commands_disconnect_discards_local_outbox)
{
    start();
    local.UI.send = true;
    frame();
    uint32_t size = 0;
    PURR_REQUIRE(purr_local_command(&local, 0, &size) != NULL && size > 0);
    PURR_CHECK(purr_local_command(&local, 1, &size) == NULL); // No channel but the default in this game
    PURR_CHECK(purr_local_command(&local, PURR_COMMAND_UNORDERED, &size) == NULL);
    PURR_CHECK(purr_local_command(&local, 0, NULL) != NULL); // The size can go unasked
    purr_local_disconnected(&local, PURR_DISCONNECT_LEFT, "");
    PURR_CHECK(purr_local_command(&local, 0, &size) == NULL);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(1), 0, false, false, "");
    frame();
    PURR_CHECK(purr_local_command(&local, 0, &size) == NULL);
}

PURR_TEST(commands_floats_enums_and_nested_bounds_repaired_before_handler)
{
    start();
    local.UI.send = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    (void)pending(bytes);
    purr_bits b = {bytes, sizeof bytes, 16u + (uint32_t)sizeof(purr_entity) * 8u, false};
    purr_bits_put(&b, 5, 16);
    for (const char *s = "Alice"; *s; s++) purr_bits_put(&b, (uint8_t)*s, 8);
    purr_bits_put_f32(&b, NAN);
    purr_bits_put_varint(&b, purr_zigzag(99));
    purr_bits_put_f32(&b, INFINITY);
    purr_bits_put_f32(&b, -INFINITY);
    purr_bits_put(&b, 3, 16);
    for (const char *s = "new"; *s; s++) purr_bits_put(&b, (uint8_t)*s, 8);
    purr_bits_put_varint(&b, purr_zigzag(99));
    purr_bits_put_varint(&b, 8); // Claimed PlayerID is data; permission checks use the injected sender.
    purr_bits_put_varint64(&b, second.birth);
    purr_bits_put_varint64(&b, second.lineage);
    const uint32_t size = purr_bits_end(&b);
    PURR_REQUIRE(purr_game_api.check_command(bytes, size, NULL));
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(world.Seen.calls == 1);
    PURR_CHECK(world.Seen.rating == 3);
    PURR_CHECK(world.Seen.choice == Choice_First);
    PURR_CHECK(world.Seen.aim.x == 0 && world.Seen.aim.y == 0);
    PURR_CHECK(world.Seen.count == 2);
}

// The outbox is packed after the local state's struct: its count, then each
// command's channel, size and bytes, each checked as the session would
PURR_TEST(commands_local_pack_preserves_outbox_and_rejects_invalid_ring_metadata)
{
    start();
    local.UI.send = true;
    frame();
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *packed = malloc(size);
    PURR_REQUIRE(purr_local_pack(&local, packed, size) == size);
    purr_local restored = {0};
    PURR_REQUIRE(purr_local_unpack(&restored, packed, size));
    uint8_t a[PURR_COMMAND_BYTES];
    const uint32_t payload = pending(a);
    uint32_t b_size = 0;
    const uint8_t *b = purr_local_command(&restored, 0, &b_size);
    PURR_REQUIRE(b && b_size == payload);
    PURR_CHECK(memcmp(a, b, payload) == 0);
    purr_local_free(&restored);
    const size_t outbox = sizeof(purr_local); // The count: one, so a byte
    PURR_REQUIRE(packed[outbox] == 1 && packed[outbox + 1] == 0 && packed[outbox + 2] == payload); // Channel 0, then the size
    packed[outbox] = 200; // More than the outbox holds
    PURR_CHECK(!purr_local_unpack(&restored, packed, size));
    PURR_REQUIRE(purr_local_pack(&local, packed, size) == size);
    packed[outbox + 1] = 5; // A channel the game doesn't have, and not the command's own
    PURR_CHECK(!purr_local_unpack(&restored, packed, size));
    PURR_REQUIRE(purr_local_pack(&local, packed, size) == size);
    packed[outbox + 2] = (uint8_t)(payload - 1u); // Cut short
    PURR_CHECK(!purr_local_unpack(&restored, packed, size));
    PURR_REQUIRE(purr_local_pack(&local, packed, size) == size);
    packed[outbox + 3] = 255; // The command's type, which the game has none of
    packed[outbox + 4] = 255;
    PURR_CHECK(!purr_local_unpack(&restored, packed, size));
    free(packed);
    purr_local_free(&restored);
}

PURR_TEST(commands_generated_game_without_input_survives_loss_over_network)
{
    start();
    double now = 0;
    purr_loopback *net = purr_loopback_create(7731);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04, .jitter = 0.02, .loss = 0.15});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                               .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                                               .transport = purr_loopback_endpoint(net, 2),
                                               .server = purr_loopback_address(1), .lead = 2}, now);
    for (int i = 0; i < 120; i++) {
        now += 1.0 / 60;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    PURR_REQUIRE(purr_client_status_of(client).state == PURR_SESSION_CONNECTED);
    const purr_player_id sender = purr_client_status_of(client).player;
    PURR_REQUIRE(sender.id == 1);
    local.UI.send = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    uint32_t size = pending(bytes);
    PURR_REQUIRE(purr_client_send_command(client, bytes, size));
    purr_local_command_sent(&local, 0);
    local.UI.announce = true;
    frame();
    size = pending(bytes);
    PURR_REQUIRE(purr_client_send_command(client, bytes, size));
    purr_local_command_sent(&local, 0);
    for (int i = 0; i < 240; i++) {
        now += 1.0 / 60;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    const purr_world *authoritative = purr_server_world(server);
    const purr_world *verified = purr_client_verified_world(client);
    PURR_REQUIRE(authoritative && verified);
    PURR_CHECK(authoritative->Seen.calls == 1);
    PURR_CHECK(verified->Seen.calls == 1);
    PURR_CHECK(purr_game_api.command_sequence(authoritative, sender, 0) == 2);
    PURR_CHECK(purr_game_api.command_sequence(verified, sender, 0) == 2);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&authoritative->heap, authoritative->Seen.announcement)), "Alice") == 0);
    PURR_CHECK(purr_client_status_of(client).resyncs == 0 && purr_client_status_of(client).world_resends == 0);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(commands_carry_arrays_of_text)
{
    start();
    local.UI.tag = true;
    frame();
    uint8_t bytes[PURR_COMMAND_BYTES];
    const uint32_t size = pending(bytes);
    PURR_REQUIRE(size > 0);
    PURR_REQUIRE(purr_game_api.command(&world, purr_player_from_index(0), 0, 1, bytes, size));
    purr_world_tick(&world);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.tagged.at[0])), "Alice") == 0);
    PURR_CHECK(strcmp(purr_str_c(purr_text_read(&world.heap, world.Seen.tagged.at[1])), "tag") == 0);
    // A truncated one is refused, as any command's text is
    PURR_CHECK(!purr_game_api.check_command(bytes, size - 1, NULL));
}
