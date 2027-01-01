#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#include "purr/session.h"
#include "purr/shard.h"
#include "purr_test.h"

// Plain data deliberately has no shared physical-world snapshot/packing API.
// Only canonical permitted bytes can get a client into this game.
typedef struct visibility_world {
    uint32_t tick;
    uint32_t joined;
    uint32_t inputs[3];
    uint32_t positions[2];
    uint32_t cards[2];
    uint32_t sequence[2];
    uint32_t health;
    uint32_t reveal;
    uint32_t secret;
    uint32_t partial;
    uint32_t recipient;
    uint32_t token_alive;
    uint32_t held; // Private predicted-world Far marker, excluded from projections.
    uint32_t padding[8192]; // Sparse corrections should compress, even across page regions.
} visibility_world;

static uint32_t visibility_loads;
static uint32_t visibility_load_otherwise; // The loads from now that come out with one value another: a fault made by hand
static uint32_t visibility_starts;
static uint32_t visibility_private_inputs;
static uint32_t visibility_private_commands;
static uint32_t visibility_deaths;
static uint32_t visibility_hides;
static uint32_t visibility_bulk_filters;
static uint32_t visibility_slot_filters;
static bool visibility_continuous;
static uint32_t visibility_differs_from = 90, visibility_differs_to = 570; // The ticks a continuous match's differ in
static uint32_t visibility_revealed_to = 210;
static bool visibility_large_spread;
static bool visibility_large_far;
static uint32_t visibility_far_full_ticks, visibility_far_held_ticks;

static void visibility_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt; (void)start; (void)seed;
    visibility_world *w = world;
    memset(w, 0, sizeof *w);
    w->cards[0] = 1000;
    w->cards[1] = 2000;
    w->health = 100;
    w->secret = 0x6A59F8D3u;
    w->token_alive = 1;
    uint32_t word = 0xF163AD71u;
    for (uint32_t i = 0; i < 8192; i++) {
        word ^= word << 13;
        word ^= word >> 17;
        word ^= word << 5;
        w->padding[i] = word;
    }
    visibility_starts++;
}

static void visibility_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    visibility_world *w = world;
    w->tick++;
    for (uint32_t p = 0; p < 2; p++) {
        if (!w->partial || p == w->recipient || w->reveal) {
            w->positions[p] += w->inputs[p];
            w->cards[p]++;
        }
    }
    // A consequence of genuinely hidden state cannot be reproduced locally.
    if (w->tick == 90 && w->secret) w->health -= 17;
    if (visibility_continuous && w->secret && w->tick >= visibility_differs_from && w->tick < visibility_differs_to) w->health++;
    if (w->tick == 150 && w->secret) w->reveal = 1;
    if (w->tick == visibility_revealed_to && w->secret) w->reveal = 0;
    if (w->tick == 260 && w->secret) w->token_alive = 0;
    w->secret += w->secret ? 17u : 0u;
}

static void visibility_copy(void *to, const void *from) { memcpy(to, from, sizeof(visibility_world)); }
static uint64_t visibility_hash(const void *world) { return purr_hash(world, sizeof(visibility_world)); }

static uint8_t *visibility_state(const void *world, purr_player_id player, uint32_t *size)
{
    visibility_world *out = malloc(sizeof *out);
    if (!out) return NULL;
    *out = *(const visibility_world *)world;
    out->held = 0;
    const uint32_t p = (uint32_t)purr_player_index(player);
    out->partial = 1;
    out->recipient = p;
    out->secret = 0;
    if (!out->reveal) {
        out->cards[1u - p] = 0;
        out->positions[1u - p] = 0;
        out->inputs[1u - p] = 0;
    }
    out->inputs[2] = 0;
    if (p == 1 && !out->reveal) out->token_alive = 0;
    *size = sizeof *out;
    return (uint8_t *)out;
}

static bool visibility_load(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(visibility_world)) return false;
    const visibility_world *w = (const visibility_world *)(const void *)data;
    if (w->secret || !w->partial || w->recipient > 1u) return false;
    if (!w->reveal && w->inputs[1u - w->recipient]) visibility_private_inputs++;
    memcpy(world, data, size);
    visibility_loads++;
    if (visibility_load_otherwise) {
        visibility_load_otherwise--;
        ((visibility_world *)world)->health += 1000u;
    }
    return true;
}

// A public derived payload with shifting list lengths and changing record
// fields. Same-tick client predictions reproduce it; acknowledged-tick repairs
// otherwise resend substantial evolution even for a one-field hidden effect.
static uint8_t *visibility_large_state(const void *world, purr_player_id player, uint32_t *size)
{
    uint32_t small_size = 0;
    uint8_t *small = visibility_state(world, player, &small_size);
    const visibility_world *w = world;
    const uint32_t prefix = 1u + w->tick % 7u;
    *size = small_size + prefix + 1000u * 512u;
    uint8_t *out = malloc(*size);
    if (!out) { free(small); return NULL; }
    memcpy(out, small, small_size);
    free(small);
    memset(out + small_size, 0, prefix);
    uint8_t *records = out + small_size + prefix;
    uint32_t x = 0x72ac5319u ^ (visibility_large_far ? w->padding[1] : 0u);
    for (uint32_t i = 0; i < 1000u * 512u; i++) {
        x ^= x << 13; x ^= x >> 17; x ^= x << 5;
        records[i] = (uint8_t)x;
    }
    for (uint32_t i = 0; i < 1000u; i++) for (uint32_t j = 0; j < 12u; j++)
        records[i * 512u + j] ^= (uint8_t)((w->tick * 13u + j) >> (j % 4u * 8u));
    if (visibility_large_spread) for (uint32_t i = 0; i < 8u; i++)
        records[i * 16384u + 16u] ^= (uint8_t)w->health;
    return out;
}

static bool visibility_large_load(void *world, const uint8_t *data, uint32_t size)
{
    if (size < sizeof(visibility_world)) return false;
    visibility_world header;
    memcpy(&header, data, sizeof header);
    if (size != sizeof header + 1u + header.tick % 7u + 1000u * 512u) return false;
    return visibility_load(world, data, sizeof header);
}

static uint64_t visibility_client_hash(const void *world, purr_player_id player)
{
    uint32_t size;
    uint8_t *bytes = visibility_state(world, player, &size);
    const uint64_t hash = purr_hash(bytes, size);
    free(bytes);
    return hash;
}

static void visibility_filter_value(const void *world, purr_player_id player, uint32_t slot, void *input)
{
    const visibility_world *w = world;
    if (slot == 2 || (!w->reveal && slot != (uint32_t)purr_player_index(player))) *(uint32_t *)input = 0;
}

static void visibility_filter(const void *world, purr_player_id player, uint32_t slot, void *input)
{
    visibility_slot_filters++;
    visibility_filter_value(world, player, slot, input);
}

static void visibility_filter_all(const void *world, purr_player_id player, void *all_slots)
{
    visibility_bulk_filters++;
    for (uint32_t slot = 0; slot < 3; slot++)
        visibility_filter_value(world, player, slot, (uint32_t *)all_slots + slot);
}

static void visibility_joined(void *world, purr_player_id player)
{
    (void)player;
    ((visibility_world *)world)->joined++;
}
static void visibility_left(void *world, purr_player_id player) { (void)world; (void)player; }
static void visibility_input(void *world, purr_player_id player, const void *input)
{
    ((visibility_world *)world)->inputs[purr_player_index(player)] = *(const uint32_t *)input;
}
static void visibility_server_input(void *world, const void *input) { ((visibility_world *)world)->inputs[2] = *(const uint32_t *)input; }
static void visibility_world_input(const void *world, uint32_t slot, void *input) { *(uint32_t *)input = ((const visibility_world *)world)->inputs[slot]; }
static uint32_t visibility_write_input(const void *input, uint8_t *out, uint32_t capacity)
{
    if (capacity < 4) return 0;
    memcpy(out, input, 4);
    return 4;
}
static bool visibility_read_input(const uint8_t *data, uint32_t size, void *input)
{
    if (size != 4) return false;
    memcpy(input, data, 4);
    return true;
}
static void visibility_sample(void *user, uint32_t tick, void *input) { (void)tick; *(uint32_t *)input = *(const uint32_t *)user; }

static bool visibility_check_command(const uint8_t *data, uint32_t size, uint32_t *channel)
{
    if (!data || size < 2 || size > PURR_COMMAND_LIMIT || data[0] != 0xA5) return false;
    if (channel) *channel = 0;
    return true;
}
static uint32_t visibility_sequence(const void *world, purr_player_id player, uint32_t channel)
{
    return channel == 0 ? ((const visibility_world *)world)->sequence[purr_player_index(player)] : 0;
}
static bool visibility_command(void *world, purr_player_id sender, uint32_t channel, uint32_t sequence,
                               const uint8_t *data, uint32_t size)
{
    visibility_world *w = world;
    const uint32_t player = (uint32_t)purr_player_index(sender);
    if (w->partial && !size) { // This player's own, which the server alone ran: counted, and nothing of it known
        if (channel || player != w->recipient || sequence != w->sequence[player] + 1u) return false;
        w->sequence[player] = sequence;
        return true;
    }
    if (w->partial) visibility_private_commands++;
    if (channel || player > 1 || !visibility_check_command(data, size, NULL) || sequence != w->sequence[player] + 1u) return false;
    w->sequence[player] = sequence;
    w->health += data[1];
    return true;
}

// Every command here is about what's hidden: the server's alone
static void visibility_command_runs(const void *before, const void *after, const uint8_t *data, uint32_t size,
                                    const purr_player_id *recipients, uint32_t count, bool *seen)
{
    (void)before;
    (void)after;
    (void)data;
    (void)size;
    (void)recipients;
    memset(seen, 0, count * sizeof *seen);
}

static uint32_t visibility_destroyed(const void *world, const void *had, purr_player_id player,
                                    purr_entity *out, uint32_t capacity)
{
    const visibility_world *now = world, *before = had;
    if (!before || !before->token_alive || now->token_alive || (purr_player_index(player) != 0 && !before->reveal)) return 0;
    if (out && capacity) out[0] = (purr_entity){75, 1};
    return 1;
}

static void visibility_hear(const void *world, const void *had, const purr_entity *destroyed,
                            uint32_t count, purr_event_log *events)
{
    (void)events;
    const visibility_world *now = world, *before = had;
    if (!before || !before->token_alive || now->token_alive) return;
    bool died = false;
    for (uint32_t i = 0; i < count; i++) died |= purr_entity_equal(destroyed[i], (purr_entity){75, 1});
    if (died) visibility_deaths++;
    else visibility_hides++;
}

static void visibility_tick_journal(void *world, const purr_jobs *jobs, purr_event_log *per_player, purr_event_log *all)
{
    (void)all; // No local handler of its own machine hears it
    visibility_world *w = world;
    const uint32_t alive = w->token_alive;
    visibility_tick(world, jobs);
    if (alive && !w->token_alive) {
        purr_heard *cause = purr_event_log_push(&per_player[0], sizeof(purr_heard), 0x991);
        cause->tick = w->tick - 1u;
        cause->event = PURR_HEARD_DESTROYED_CAUSE;
        cause->target = (purr_entity){75, 1};
        purr_heard *event = purr_event_log_push(&per_player[0], sizeof(purr_heard) + 8u, 0x991);
        event->tick = w->tick - 1u;
        event->event = 91;
        event->wants = PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED | PURR_HEARD_LIFECYCLE;
        event->target = (purr_entity){75, 1};
        event->handlers = 1;
        // The final event-time value differs from the previous verified tick.
        memcpy(event + 1, &w->cards[0], sizeof(uint32_t));
    }
}

static bool visibility_check_events(const uint8_t *data, uint32_t size, uint32_t *build, uint32_t *count)
{
    *count = 0;
    for (uint32_t at = 0; at < size;) {
        if (size - at < sizeof(purr_heard)) return false;
        purr_heard event;
        memcpy(&event, data + at, sizeof event);
        if (event.event == PURR_HEARD_DESTROYED_CAUSE) {
            if (event.size != sizeof(purr_heard) || event.wants || event.as || event.handlers || event.same
                || !purr_entity_equal(event.target, (purr_entity){75, 1})) return false;
            at += event.size;
            (*count)++;
            continue;
        }
        if (event.size != sizeof(purr_heard) + 8u || event.size > size - at || event.event != 91
            || event.handlers != 1 || event.wants != (PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED | PURR_HEARD_LIFECYCLE)
            || !purr_entity_equal(event.target, (purr_entity){75, 1})) return false;
        at += event.size;
        (*count)++;
    }
    *build = 0x991;
    return true;
}

static const purr_game visibility_game = {
    .hash = 0x5B2B39157u, .world_size = sizeof(visibility_world),
    .input_size = 4, .max_input_bytes = 4, .max_players = 2,
    .start = visibility_start, .tick = visibility_tick, .copy_world = visibility_copy, .hash_world = visibility_hash,
    .player_joined = visibility_joined, .player_left = visibility_left,
    .set_input = visibility_input, .set_server_input = visibility_server_input,
    .write_input = visibility_write_input, .read_input = visibility_read_input, .world_input = visibility_world_input,
    .client_state = visibility_state, .load_client_state = visibility_load, .client_hash = visibility_client_hash,
    .filter_client_input = visibility_filter, .filter_client_inputs = visibility_filter_all, .pure_start = true,
    .check_command = visibility_check_command, .command_sequence = visibility_sequence, .command = visibility_command,
    .command_runs = visibility_command_runs,
    .client_destroyed = visibility_destroyed, .hear_visibility = visibility_hear,
    .tick_client_events = visibility_tick_journal, .check_client_events = visibility_check_events,
};

typedef struct visibility_replay {
    const purr_game *game;
    visibility_world world;
    uint32_t records;
} visibility_replay;

static void visibility_replay_record(void *user, uint32_t tick, const uint8_t *record, uint32_t size)
{
    visibility_replay *replay = user;
    PURR_CHECK(tick == replay->records);
    PURR_CHECK(purr_replay(replay->game, &replay->world, record, size, NULL));
    replay->records++;
}

static bool visibility_receive_shard(void *world, const uint8_t *data, uint32_t size)
{
    visibility_world *w = world;
    for (uint32_t i = 0; i < size; i++) w->health += data[i];
    return true;
}

PURR_TEST(visibility_journal_replays_private_small_and_large_shard_messages)
{
    const purr_shard_game shards = {.receive = visibility_receive_shard};
    purr_game game = visibility_game;
    game.shards = &shards;
    visibility_replay replay = {.game = &game};
    visibility_continuous = false;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game,
        .journal = visibility_replay_record, .journal_user = &replay}, 0);
    PURR_REQUIRE(server);
    replay.world = *(const visibility_world *)purr_server_world(server);
    uint8_t message[5000];
    memset(message, 7, sizeof message);
    PURR_CHECK(purr_server_inject(server, message, 3));
    PURR_CHECK(purr_server_inject(server, message, sizeof message));
    for (uint32_t i = 1; i <= 120; i++) purr_server_update(server, i / 60.0);
    PURR_CHECK(replay.records > 100);
    PURR_CHECK(visibility_hash(&replay.world) == visibility_hash(purr_server_world(server)));
    purr_server_destroy(server);
}

static void visibility_pack_input(const void *input, const void *previous, purr_bits *bits)
{
    purr_bits_put(bits, *(const uint32_t *)input ^ *(const uint32_t *)previous, 32);
}

static void visibility_unpack_input(purr_bits *bits, const void *previous, void *input)
{
    *(uint32_t *)input = purr_bits_get(bits, 32) ^ *(const uint32_t *)previous;
}

PURR_TEST(visibility_journal_delimits_packed_inputs_before_private_commands)
{
    visibility_continuous = false;
    purr_game game = visibility_game;
    game.write_input_delta_bits = visibility_pack_input;
    game.read_input_delta_bits = visibility_unpack_input;
    visibility_replay replay = {.game = &game};
    purr_loopback *net = purr_loopback_create(541254);
    PURR_REQUIRE(net);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)},
        .journal = visibility_replay_record, .journal_user = &replay}, 0);
    PURR_REQUIRE(server);
    replay.world = *(const visibility_world *)purr_server_world(server);
    uint32_t sampled = 0;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled, .lead = 2}, 0);
    PURR_REQUIRE(client);
    for (uint32_t step = 1; step <= 240; step++) {
        const double now = step / 120.0;
        purr_loopback_set_time(net, now);
        sampled = step; // No unchanged input to elide on the command tick.
        if (step == 120) {
            const uint8_t command[] = {0xA5, 5};
            PURR_REQUIRE(purr_client_send_command(client, command, sizeof command));
        }
        purr_client_update(client, now);
        purr_server_update(server, now);
    }
    PURR_CHECK(replay.world.sequence[0] + replay.world.sequence[1] == 1);
    PURR_CHECK(visibility_hash(&replay.world) == visibility_hash(purr_server_world(server)));
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

static void visibility_run_case(purr_net_conditions conditions, bool commands, bool recover, bool continuous)
{
    visibility_loads = visibility_starts = visibility_private_inputs = 0;
    visibility_private_commands = 0;
    visibility_deaths = visibility_hides = 0;
    visibility_bulk_filters = visibility_slot_filters = 0;
    visibility_continuous = continuous;
    purr_loopback *net = purr_loopback_create(541254);
    PURR_REQUIRE(net);
    purr_loopback_set_conditions(net, conditions);
    visibility_replay replay = {.game = &visibility_game};
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &visibility_game,
        .transports = {purr_loopback_endpoint(net, 1)},
        .journal = visibility_replay_record, .journal_user = &replay}, 0);
    PURR_REQUIRE(server);
    replay.world = *(const visibility_world *)purr_server_world(server);
    uint32_t sampled[2] = {3, 7};
    purr_client *clients[2];
    purr_event_log events[2] = {{.taken = true}, {.taken = true}};
    for (uint32_t p = 0; p < 2; p++) clients[p] = purr_client_create(&(purr_client_desc){.game = &visibility_game,
        .transport = purr_loopback_endpoint(net, p + 2u), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled[p], .lead = 2, .events = &events[p]}, 0);
    PURR_REQUIRE(server && clients[0] && clients[1]);
    bool commands_sent = false;
    uint32_t most_lag = 0;
    for (uint32_t step = 1; step <= 1400; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        for (uint32_t p = 0; p < 2; p++) {
            if (!(recover && p == 0 && step >= 480 && step < 984)) purr_client_update(clients[p], now);
        }
        purr_server_update(server, now);
        for (uint32_t p = 0; continuous && step >= 360 && p < 2; p++) {
            const visibility_world *confirmed = purr_client_verified_world(clients[p]);
            if (confirmed && purr_server_tick(server) >= confirmed->tick) {
                const uint32_t lag = purr_server_tick(server) - confirmed->tick;
                if (lag > most_lag) most_lag = lag;
            }
        }
        if (commands && !commands_sent && step >= 120
            && purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED) {
            commands_sent = true;
            const uint8_t small[] = {0xA5, 5};
            PURR_CHECK(purr_client_send_command(clients[0], small, sizeof small));
            uint8_t *large = malloc(100000);
            PURR_REQUIRE(large);
            memset(large, 0xCC, 100000);
            large[0] = 0xA5;
            large[1] = 9;
            PURR_CHECK(purr_client_send_command(clients[0], large, 100000));
            large[1] = 11;
            PURR_CHECK(purr_client_send_command(clients[0], large, 100000));
            free(large);
        }
    }
    PURR_CHECK(replay.records > 600);
    PURR_CHECK(visibility_hash(&replay.world) == visibility_hash(purr_server_world(server)));
    PURR_CHECK(visibility_starts == 1); // No client ever reconstructs private starting state.
    PURR_CHECK(visibility_loads >= 8); // Initial joins plus hidden interaction/reveal/conceal corrections.
    PURR_CHECK(visibility_private_inputs == 0);
    PURR_CHECK(visibility_private_commands == 0);
    PURR_CHECK(visibility_bulk_filters > 0 && visibility_slot_filters == 0);
    PURR_CHECK(visibility_deaths == 1);
    PURR_CHECK(visibility_hides == 1);
    // Under the ticks a client predicts past its confirmed world (60), so its own input never waits for a repair
    if (continuous) PURR_CHECK(most_lag < 60u);
    const uint32_t command_sender = (uint32_t)purr_player_index(purr_client_status_of(clients[0]).player);
    for (uint32_t p = 0; p < 2; p++) {
        const purr_client_status status = purr_client_status_of(clients[p]);
        if (continuous && getenv("PURR_VISIBILITY_METRICS")) {
            printf("visibility client %u: server=%u verified=%u most_lag=%u world_bytes=%llu loads=%u resyncs=%u\n",
                p, purr_server_tick(server), status.verified_tick, most_lag,
                (unsigned long long)status.world_bytes, visibility_loads, status.resyncs);
        }
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == (recover && p == 0 ? 1u : 0u)); // Too far behind, not wrong
        // Random unchanged regions are expensive to send whole. Historical
        // corrections must reuse their acknowledged bytes rather than do so.
        PURR_CHECK(status.world_bytes < sizeof(visibility_world) * (recover && p == 0 ? 3u : 2u));
        const visibility_world *w = purr_client_verified_world(clients[p]);
        PURR_REQUIRE(w);
        PURR_CHECK(w->tick > 600);
        PURR_CHECK(w->partial == 1 && w->secret == 0 && !w->reveal);
        PURR_CHECK(w->health == (continuous ? 563u : commands ? 108u : 83u));
        // The server alone can compute the damage at tick 90. Even on
        // clean loopback the client needs a correction to public health.
        if (!recover && !conditions.loss && !conditions.latency) PURR_CHECK(status.repairs > 0);
        if (commands) {
            PURR_CHECK(w->sequence[command_sender] == 3);
        }
        PURR_CHECK(w->cards[1u - w->recipient] == 0 && w->positions[1u - w->recipient] == 0);
        PURR_CHECK(w->cards[w->recipient] == 1000u * (w->recipient + 1u) + w->tick);
        uint32_t predicted = 0, verified = 0, causes = 0;
        for (uint32_t at = 0; at < events[p].size;) {
            const purr_heard *heard = (const purr_heard *)(events[p].bytes + at);
            at += heard->size;
            if (heard->event == PURR_HEARD_DESTROYED_CAUSE) {
                PURR_CHECK(heard->size == sizeof *heard && heard->wants == 0 && heard->handlers == 0);
                PURR_CHECK(heard->as == (PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED));
                PURR_CHECK(purr_entity_equal(heard->target, (purr_entity){75, 1}) && heard->tick == 259u);
                causes++;
                continue;
            }
            uint32_t card;
            memcpy(&card, heard + 1, sizeof card);
            PURR_CHECK(heard->event == 91 && card == 1260u && heard->tick == 259u);
            predicted += heard->as == PURR_HEARD_PREDICTED;
            verified += heard->as == PURR_HEARD_VERIFIED;
        }
        const uint32_t expected_events = w->recipient == 0 && !(recover && p == 0) ? 1u : 0u;
        PURR_CHECK(predicted == expected_events && verified == expected_events);
        PURR_CHECK(causes == (w->recipient == 0 ? 1u : 0u));
        purr_client_destroy(clients[p]);
        purr_event_log_free(&events[p]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(visibility_inputs_and_historical_repairs_preserve_private_state)
{
    visibility_run_case((purr_net_conditions){0}, false, false, false);
}

// Told early (purr_game.early_inputs), others' inputs go only to who may have them: never while they're hidden, and before
// their ticks once they aren't
static uint32_t visibility_early_private, visibility_early_truth[2][1024];

static void visibility_early_sample(void *user, uint32_t tick, void *input)
{
    visibility_sample(user, tick, input);
    const uint32_t p = *(const uint32_t *)input / 100u;
    if (tick < 1024) visibility_early_truth[p][tick] = *(const uint32_t *)input;
}

static void visibility_early_input(void *world, purr_player_id player, const void *input)
{
    const visibility_world *w = world;
    const uint32_t p = (uint32_t)purr_player_index(player);
    if (w->partial && p != w->recipient) {
        // (Shown from the tick that runs at 149 on: told then, it can come before what shows them here)
        visibility_early_private += !w->reveal && (w->tick < 149 || w->tick >= visibility_revealed_to) && *(const uint32_t *)input != 0;
    }
    visibility_input(world, player, input);
}

// Whose input each may have, as visibility_filter says it, for all of them at once
static void visibility_masks(const void *world, const purr_player_id *players, uint32_t count, uint8_t *allowed, void *none)
{
    const visibility_world *w = world;
    *(uint32_t *)none = 0;
    for (uint32_t i = 0; i < count; i++) {
        for (uint32_t slot = 0; slot < 3; slot++) {
            allowed[i * 3u + slot] = slot < 2 && (w->reveal || slot == (uint32_t)purr_player_index(players[i]));
        }
    }
}

static uint32_t visibility_early_case(const bool early, const bool bits)
{
    visibility_loads = visibility_starts = visibility_private_inputs = 0;
    visibility_early_private = 0;
    visibility_continuous = false;
    visibility_revealed_to = 600;
    purr_game game = visibility_game;
    game.early_inputs = early;
    game.set_input = visibility_early_input;
    game.client_input_masks = visibility_masks;
    if (bits) game.write_input_delta_bits = visibility_pack_input, game.read_input_delta_bits = visibility_unpack_input;
    purr_loopback *net = purr_loopback_create(541254);
    PURR_CHECK(net);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.02});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    uint32_t sampled[2] = {0};
    purr_client *clients[2];
    for (uint32_t p = 0; p < 2; p++) clients[p] = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, p + 2u), .server = purr_loopback_address(1),
        .sample = visibility_early_sample, .user = &sampled[p], .lead = 2}, 0);
    PURR_CHECK(server && clients[0] && clients[1]);
    static uint32_t seen[2800][3]; // The other, a tick, and their input as shown: what it was is only known later
    uint32_t known = 0, frames = 0;
    for (uint32_t step = 1; step <= 1400; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        for (uint32_t p = 0; p < 2; p++) {
            sampled[p] = 1u + p * 100u + step / 30u % 50u;
            purr_client_update(clients[p], now);
            const visibility_world *shown = purr_client_world(clients[p]);
            if (!shown || !shown->reveal || !shown->partial || shown->tick >= 600) continue;
            PURR_CHECK(frames < sizeof seen / sizeof *seen); // (Two an update)
            seen[frames][0] = 1u - shown->recipient;
            seen[frames][1] = shown->tick - 1u;
            seen[frames++][2] = shown->inputs[1u - shown->recipient];
        }
        purr_server_update(server, now);
    }
    PURR_CHECK(visibility_early_private == 0 && visibility_private_inputs == 0);
    for (uint32_t p = 0; p < 2; p++) PURR_CHECK(purr_client_status_of(clients[p]).resyncs == 0);
    for (uint32_t i = 0; i < frames; i++) known += visibility_early_truth[seen[i][0]][seen[i][1]] == seen[i][2];
    visibility_revealed_to = 210;
    for (uint32_t p = 0; p < 2; p++) purr_client_destroy(clients[p]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return known;
}

PURR_TEST(visibility_early_inputs_go_only_to_who_may_have_them)
{
    for (uint32_t bits = 0; bits < 2; bits++) {
        const uint32_t without = visibility_early_case(false, bits), with = visibility_early_case(true, bits);
        printf("    %s: the other's input right in %u frames, %u with none told early\n", bits ? "in bits" : "whole", with, without);
        PURR_CHECK(with > without);
    }
}

PURR_TEST(visibility_repairs_survive_packet_loss_and_reordering)
{
    visibility_run_case((purr_net_conditions){.latency = 0.08, .jitter = 0.06, .loss = 0.2}, false, false, false);
}

PURR_TEST(visibility_private_commands_and_chunked_uploads_stay_on_server)
{
    visibility_run_case((purr_net_conditions){.latency = 0.08, .jitter = 0.06, .loss = 0.2}, true, false, false);
}

PURR_TEST(visibility_recovery_retains_destruction_causes_past_frame_history)
{
    visibility_run_case((purr_net_conditions){0}, false, true, false);
}

PURR_TEST(visibility_continuous_hidden_effects_coalesce_without_rtt_per_tick)
{
    visibility_run_case((purr_net_conditions){.latency = 0.08, .jitter = 0.06, .loss = 0.2}, false, false, true);
}

static uint32_t visibility_recorded_ticks;

static void visibility_record_tick(void *world, const purr_jobs *jobs, purr_event_log *events)
{
    visibility_world *w = world;
    const uint32_t tick = w->tick;
    visibility_tick(world, jobs);
    visibility_recorded_ticks++;
    purr_heard *heard = purr_event_log_push(events, sizeof *heard, 0x991);
    heard->tick = tick;
    heard->event = 92;
    heard->handlers = 1;
    heard->wants = PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED;
    heard->target = (purr_entity){1, 1};
}

PURR_TEST(visibility_delay_repair_candidates_do_not_deliver_future_events)
{
    visibility_continuous = true;
    visibility_recorded_ticks = 0;
    purr_game game = visibility_game;
    game.prediction = PURR_PREDICTION_DELAY;
    game.tick_events = visibility_record_tick;
    game.client_state = visibility_large_state;
    game.load_client_state = visibility_large_load;
    purr_loopback *net = purr_loopback_create(91741);
    PURR_REQUIRE(net);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.08, .jitter = 0.04, .loss = 0.1});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    uint32_t sampled = 3;
    purr_event_log events = {.taken = true};
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled, .lead = 2, .events = &events}, 0);
    PURR_REQUIRE(server && client);
    uint32_t read = 0;
    bool predicted[800] = {false}, verified[800] = {false};
    for (uint32_t step = 1; step <= 1400; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(client);
        for (; read < events.size;) {
            const purr_heard *heard = (const purr_heard *)(events.bytes + read);
            read += heard->size;
            if (heard->event != 92) continue;
            PURR_REQUIRE(heard->tick < 800u);
            // Quiet comparison ticks must neither present nor publish events.
            PURR_CHECK(heard->tick <= status.verified_tick);
            bool *seen = heard->as == PURR_HEARD_VERIFIED ? verified : predicted;
            PURR_CHECK(!seen[heard->tick]);
            seen[heard->tick] = true;
        }
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
    PURR_CHECK(status.repairs > 5u && status.verified_tick > 600u);
    // Delay normally records every tick it runs. Additional work here is the
    // private repair comparison replay, which must not use that recording path.
    PURR_CHECK(status.run_ticks > visibility_recorded_ticks + 10u);
    purr_client_destroy(client);
    purr_event_log_free(&events);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    visibility_continuous = false;
}

// The large game's host and one client, whose builds a test swaps under a
// stream of its repairs: every tick from 90 to 570 differs on the client, and
// each repair is half a megabyte's hashes and then a patch.
enum { RELOAD_HOST = 1, RELOAD_CLIENT = 2 };

// The client's end of the network, which says what the server names in its
// WELCOMEs, and can give the client one of them again, late
typedef struct visibility_wire {
    purr_transport inner;
    uint32_t number, tick; // What the newest WELCOME read names, and its kind (SEND_*: 2 a whole
    uint8_t kind;          // projection, 3 a repair, 4 a repair's hashes, 5 its patch)
    uint8_t held[PURR_NET_MTU]; // The newest WELCOME or repair chunk of `hold`'s kind
    uint32_t held_size, held_number;
    purr_address held_from;
    uint8_t hold;
    bool again; // The held one is what's read next
    bool lose_hashes;     // No chunk comes of the next repair's hashes a WELCOME names, nor of any after it
    uint32_t lose_number; // ...which is this one, the last so far
    // For the spare chunks' tests: every `lose_servers`th SERVER is lost (so the server counts a network that loses
    // datagrams); of the transfer `watch`, the chunk `lose_index` is lost `lose_times` times and its spares are
    // lost with `lose_spares`; and what came of it is counted, lost or not
    uint32_t lose_servers, servers;
    uint32_t watch, watch_chunks, lose_index, lose_times;
    bool lose_spares;
    uint32_t chunks_seen, index_seen, spares_seen, spares_all; // (spares_all: of any transfer)
    uint32_t worlds_again; // Whole projections named after it
    uint8_t spare[1100]; // Its spare that's of the lost chunk, as it came
    uint32_t spare_size;
    purr_address spare_from;
    uint8_t forged[1100]; // A datagram a test made, read next
    uint32_t forged_size;
} visibility_wire;

static void visibility_wire_send(void *self, purr_address to, const void *data, uint32_t size)
{
    visibility_wire *w = self;
    w->inner.send(w->inner.self, to, data, size);
}

static uint32_t visibility_wire_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    visibility_wire *w = self;
    if (w->again && w->held_size && w->held_size <= capacity) {
        w->again = false;
        memcpy(data, w->held, w->held_size);
        *from = w->held_from;
        return w->held_size;
    }
    if (w->forged_size && w->forged_size <= capacity) {
        memcpy(data, w->forged, w->forged_size);
        *from = w->spare_from;
        const uint32_t forged = w->forged_size;
        w->forged_size = 0;
        return forged;
    }
    uint32_t size = w->inner.receive(w->inner.self, from, data, capacity);
    const uint8_t *bytes = data;
    // Connected packets: 3-byte header (magic2, 0x80|type) + 8-byte session tag (11 bytes total).
    // CHUNK (4): u8 flags at 11 (bits 0..1: repair kind 1..3, bit 3: multi-chunk, bit 4: has_index), varint number,
    // optional varint tick & total_size, optional varint index, then payload bytes to end of datagram.
    // SPARE (14): u32 number at 11, u32 first at 15, stride at 19, group at 20.
    // SERVER is connected type 6.
    for (; size >= 4u; size = w->inner.receive(w->inner.self, from, data, capacity)) {
        const uint8_t kind = (bytes[2] & 0x80u) ? (uint8_t)(bytes[2] & 0x7Fu) : 0u;
        uint32_t number = 0, index = 0;
        if (kind == 4u && size >= 12u) {
            const uint8_t flags = bytes[11];
            const uint8_t repair_code = flags & 3u;
            purr_reader r = {bytes, size, 12u, false};
            if (repair_code) {
                const bool multi = (flags & 8u) != 0;
                const bool has_index = (flags & 16u) != 0;
                number = purr_read_varint(&r);
                const uint32_t tick = purr_read_varint(&r);
                const uint32_t declared_total = multi ? purr_read_varint(&r) : 0u;
                index = has_index ? purr_read_varint(&r) : 0u;
                const uint32_t total_size = multi ? declared_total : (r.at < size ? size - r.at : 0u);
                if (!r.failed) {
                    const uint8_t transfer_kind = (uint8_t)(3u + repair_code - 1u);
                    if (number > w->number) {
                        w->number = number;
                        w->tick = tick;
                        w->kind = transfer_kind;
                        if (w->lose_hashes && w->kind == 4u) w->lose_number = number;
                        if (number == w->watch) w->watch_chunks = total_size / (PURR_NET_MTU - 200u) + (total_size % (PURR_NET_MTU - 200u) != 0u);
                    }
                    if (number && transfer_kind == w->hold && number >= w->held_number && size <= sizeof w->held) {
                        memcpy(w->held, bytes, size);
                        w->held_size = size;
                        w->held_number = number;
                        w->held_from = *from;
                    }
                }
            } else {
                number = purr_read_u32(&r);
                index = purr_read_u32(&r);
            }
        } else if (kind == 14u && size >= 19u) {
            memcpy(&number, bytes + 11, 4);
            memcpy(&index, bytes + 15, 4);
        }
        if (kind == 6u && w->lose_servers && ++w->servers % w->lose_servers == 0u) continue;
        if (kind == 4u && w->lose_number && number == w->lose_number) continue;
        if (kind == 4u && w->watch && number == w->watch) {
            w->chunks_seen++;
            if (index == w->lose_index) {
                w->index_seen++;
                if (w->lose_times) {
                    w->lose_times--;
                    continue;
                }
            }
        }
        if (kind == 14u) w->spares_all++;
        if (kind == 14u && w->watch && number == w->watch) {
            w->spares_seen++;
            // (The block the lost chunk is in, and the spare of that block it's in: its stride at 19, its group at 20)
            if (size >= 21u && size <= sizeof w->spare && index == w->lose_index / 64u * 64u && bytes[19]
                && bytes[20] == w->lose_index % 64u % bytes[19]) {
                memcpy(w->spare, bytes, size);
                w->spare_size = size;
                w->spare_from = *from;
            }
            if (w->lose_spares) continue;
        }
        break;
    }
    // A WELCOME: its header, a nonce, the player, flags, the tick rate, the server's tick, then what's sent
    if (size >= 27u && size <= sizeof w->held && !(bytes[2] & 0x80u) && bytes[3] == 2u) {
        uint32_t number, tick;
        memcpy(&tick, bytes + 18, 4);
        memcpy(&number, bytes + 22, 4);
        if (number > w->number) {
            w->worlds_again += w->watch && number > w->watch && bytes[26] == 2u;
            w->number = number;
            w->tick = tick;
            w->kind = bytes[26];
            if (w->lose_hashes && w->kind == 4u) w->lose_number = number;
            if (number == w->watch && size >= 35u) memcpy(&w->watch_chunks, bytes + 31, 4);
        }
        if (number && bytes[26] == w->hold && number >= w->held_number) {
            memcpy(w->held, bytes, size);
            w->held_size = size;
            w->held_number = number;
            w->held_from = *from;
        }
    }
    return size;
}

static void visibility_wire_close(void *self)
{
    visibility_wire *w = self;
    w->inner.close(w->inner.self);
}

static double visibility_wire_clock(void *self)
{
    visibility_wire *w = self;
    return w->inner.clock(w->inner.self);
}

static double visibility_wire_arrived(void *self)
{
    visibility_wire *w = self;
    return w->inner.arrived(w->inner.self);
}

typedef struct visibility_match {
    purr_game template, games[2][2]; // Each side has its own pair of tables, as two machines have
    uint32_t active[2], sampled, step;
    purr_session *host, *client;
    purr_loopback *net;
    visibility_wire wire;
} visibility_match;

static void visibility_match_start(visibility_match *m, const uint32_t seed, const purr_net_conditions conditions,
                                   const bool large)
{
    memset(m, 0, sizeof *m);
    visibility_continuous = large;
    m->template = visibility_game;
    if (large) {
        m->template.client_state = visibility_large_state;
        m->template.load_client_state = visibility_large_load;
    }
    for (uint32_t i = 0; i < 4u; i++) m->games[i / 2u][i % 2u] = m->template;
    m->sampled = 3;
    m->host = purr_session_create(&(purr_session_desc){.game = &m->games[0][0],
        .sample = visibility_sample, .user = &m->sampled});
    m->client = purr_session_create(&(purr_session_desc){.game = &m->games[1][0],
        .sample = visibility_sample, .user = &m->sampled});
    m->net = purr_loopback_create(seed);
    PURR_REQUIRE(m->host && m->client && m->net);
    purr_loopback_set_conditions(m->net, conditions);
    purr_session_start(m->host, NULL, 0);
    PURR_REQUIRE(purr_session_open(m->host, purr_loopback_endpoint(m->net, 1)));
    m->wire.inner = purr_loopback_endpoint(m->net, 2);
    const purr_transport wire = {.self = &m->wire, .send = visibility_wire_send, .receive = visibility_wire_receive,
        .close = m->wire.inner.close ? visibility_wire_close : NULL,
        .clock = m->wire.inner.clock ? visibility_wire_clock : NULL,
        .arrived = m->wire.inner.arrived ? visibility_wire_arrived : NULL};
    purr_session_join(m->client, wire, purr_loopback_address(1), 0);
}

static void visibility_match_step(visibility_match *m)
{
    const double now = (double)++m->step / 120.0;
    purr_loopback_set_time(m->net, now);
    purr_session_update(m->host, now);
    purr_session_update(m->client, now);
}

// The sides in `sides` take their other table, and the one they had is zeroed
static void visibility_match_reload(visibility_match *m, const uint32_t sides)
{
    purr_session *sessions[2] = {m->host, m->client};
    for (uint32_t side = 0; side < 2u; side++) {
        if (!(sides >> side & 1u)) continue;
        const uint32_t next = 1u - m->active[side];
        m->games[side][next] = m->template;
        purr_session_set_game(sessions[side], &m->games[side][next]);
        memset(&m->games[side][m->active[side]], 0, sizeof m->games[side][0]); // No retained callback may use it.
        m->active[side] = next;
    }
}

static purr_client_status visibility_match_client(const visibility_match *m)
{
    return purr_session_status_of(m->client).client;
}

// The client went on to the match's end: every hidden effect, and the
// server's ticks to within `behind` of them. False where it stopped.
static bool visibility_match_caught_up(const visibility_match *m, const uint32_t behind)
{
    const purr_session_status status = purr_session_status_of(m->client);
    const visibility_world *world = purr_session_view(m->client).verified;
    const uint32_t tick = purr_session_status_of(m->host).client.verified_tick; // The server's, on its machine
    return world && status.client.state == PURR_SESSION_CONNECTED && world->health == 563u
        && tick >= 600u && status.client.verified_tick + behind >= tick;
}

static void visibility_match_end(visibility_match *m)
{
    purr_session_destroy(m->client);
    purr_session_destroy(m->host);
    purr_loopback_destroy(m->net);
    visibility_continuous = false;
    visibility_differs_from = 90;
    visibility_differs_to = 570;
}

// From `first` to `last`, every `every` steps (120 a second), on a network
// that loses a datagram in ten. Whether the client went on to the end.
static bool visibility_reload_case(const uint32_t seed, const uint32_t sides, const uint32_t first,
                                   const uint32_t last, const uint32_t every, uint32_t *repairs)
{
    visibility_match *m = malloc(sizeof *m);
    if (!m) return false;
    visibility_match_start(m, seed, (purr_net_conditions){.latency = 0.08, .jitter = 0.04, .loss = 0.1}, true);
    while (m->step < 1800u) {
        visibility_match_step(m);
        // Hash offers, quiet candidate construction and patches overlap this
        // stream. Replacing the tables repeatedly exercises each boundary.
        if (m->step >= first && m->step <= last && (m->step - first) % every == 0u) visibility_match_reload(m, sides);
    }
    const bool ok = visibility_match_caught_up(m, 30u);
    if (repairs) *repairs = visibility_match_client(m).repairs;
    visibility_match_end(m);
    free(m);
    return ok;
}

PURR_TEST(visibility_large_repairs_release_old_callbacks_on_compatible_reload)
{
    uint32_t repairs = 0;
    PURR_CHECK(visibility_reload_case(61579, RELOAD_HOST | RELOAD_CLIENT, 400, 440, 4, &repairs));
    PURR_CHECK(repairs > 5u);
}

// Which datagrams are lost decides what a reload finds: a repair's hashes or
// its patch on their way, one loaded whose acknowledgement hasn't come, the
// whole projection the server started for the last reload. Whatever it finds,
// the client goes on: with the session before, 3 of these 64 stopped for good
// where the reload found them (seeds 25, 45 and 48).
PURR_TEST(visibility_reloads_under_repairs_stop_no_client_whatever_is_lost)
{
    uint32_t stopped = 0;
    for (uint32_t seed = 1; seed <= 64u; seed++) {
        if (visibility_reload_case(seed, RELOAD_HOST | RELOAD_CLIENT, 400, 440, 4, NULL)) continue;
        printf("    seed %u stopped\n", seed);
        stopped++;
    }
    PURR_CHECK(stopped == 0);
}

// Two machines don't swap their builds in the same update. A server's alone:
// eleven in a third of a second (the odd seeds), and one every third of a
// second all through the stream (the even ones). 45 of these 64 stopped with
// the session before.
PURR_TEST(visibility_reloads_of_the_server_alone_stop_no_client_whatever_is_lost)
{
    uint32_t stopped = 0;
    for (uint32_t seed = 1; seed <= 64u; seed++) {
        const bool often = seed % 2u == 0u;
        if (visibility_reload_case(seed, RELOAD_HOST, often ? 200 : 400, often ? 1100 : 440, often ? 37 : 4, NULL)) continue;
        printf("    seed %u stopped\n", seed);
        stopped++;
    }
    PURR_CHECK(stopped == 0);
}

// The cases beside those: the client's build alone, two reloads in one
// twelfth of a second, reloads while the first whole projection comes, and
// either side's or both all through the stream
PURR_TEST(visibility_reloads_of_either_side_at_any_time_stop_no_client)
{
    static const struct { uint32_t sides, first, last, every; } cases[] = {
        {RELOAD_CLIENT, 400, 440, 4}, {RELOAD_HOST | RELOAD_CLIENT, 400, 401, 1}, {RELOAD_HOST, 400, 401, 1},
        {RELOAD_HOST | RELOAD_CLIENT, 4, 60, 4}, {RELOAD_HOST, 4, 60, 4}, {RELOAD_CLIENT, 4, 60, 4},
        {RELOAD_HOST | RELOAD_CLIENT, 200, 1100, 37}, {RELOAD_CLIENT, 200, 1100, 37},
    };
    uint32_t stopped = 0;
    for (uint32_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        for (uint32_t seed = 101; seed <= 108u; seed++) {
            if (visibility_reload_case(seed, cases[i].sides, cases[i].first, cases[i].last, cases[i].every, NULL)) continue;
            printf("    case %u seed %u stopped\n", i, seed);
            stopped++;
        }
    }
    PURR_CHECK(stopped == 0);
}

// The state that stopped a client, on a network that loses nothing: the
// server's build changes while it is comparing a repair with the player's
// world (it has the worlds it compares, made by the old build), so it lets go
// of them and starts the whole projection. The client isn't told to want one:
// it has the repair whole and its acknowledgement is on its way (`loaded`),
// or the repair's hashes have just come (`!loaded`). It ran past the
// projection's tick, and used to refuse it: the server sent it for good, and
// answered no repair meanwhile.
static void visibility_reload_restarts(const uint32_t sides, const bool loaded)
{
    visibility_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    visibility_match_start(m, 7, (purr_net_conditions){.latency = 0.08}, true);
    uint32_t repairs = 0, number = 0;
    bool found = false;
    while (!found && m->step < 900u) {
        visibility_match_step(m);
        const purr_client_status status = visibility_match_client(m);
        found = m->step >= 300u && (loaded ? status.repairs > repairs && m->wire.kind == 5u
                                           : m->wire.number > number && m->wire.kind == 4u);
        repairs = status.repairs;
        number = m->wire.number;
    }
    PURR_REQUIRE(found);
    const uint32_t verified = visibility_match_client(m).verified_tick;
    visibility_match_reload(m, sides);
    // The whole projection, named after the repair, of a tick the client ran past
    for (uint32_t i = 0; i < 60u && m->wire.number == number; i++) visibility_match_step(m);
    PURR_REQUIRE(m->wire.number == number + 1u && m->wire.kind == 2u && m->wire.tick > verified);
    const uint32_t world = m->wire.tick;
    // ...which the client takes: its verified world is that tick's or later within two seconds
    for (uint32_t i = 0; i < 240u && visibility_match_client(m).verified_tick < world; i++) visibility_match_step(m);
    PURR_CHECK(visibility_match_client(m).verified_tick >= world);
    while (m->step < 1800u) visibility_match_step(m);
    PURR_CHECK(visibility_match_caught_up(m, 30u));
    PURR_CHECK(visibility_match_client(m).repairs > repairs);
    visibility_match_end(m);
    free(m);
}

PURR_TEST(visibility_reload_whole_projection_is_taken_after_a_repair_the_server_hasnt_heard_of)
{
    visibility_reload_restarts(RELOAD_HOST, true);
    visibility_reload_restarts(RELOAD_HOST | RELOAD_CLIENT, true);
}

PURR_TEST(visibility_reload_whole_projection_is_taken_in_place_of_a_repairs_hashes)
{
    visibility_reload_restarts(RELOAD_HOST, false);
    visibility_reload_restarts(RELOAD_HOST | RELOAD_CLIENT, false);
}

// The other way a client stopped: the WELCOME of the repair's hashes the
// reload ended comes again, late (they go unordered), while the client has
// some of the whole projection that took their place. It used to go back to
// the hashes, which nobody sends any more, and then start the projection
// again with none of the chunks it had said it has, which the server doesn't
// send twice.
PURR_TEST(visibility_reload_late_welcome_of_the_repair_it_ended_costs_no_chunk)
{
    visibility_match *m = malloc(sizeof *m);
    PURR_REQUIRE(m);
    visibility_match_start(m, 7, (purr_net_conditions){.latency = 0.08}, true);
    m->wire.hold = 4u;
    while (!m->wire.lose_number && m->step < 900u) {
        m->wire.lose_hashes = m->step >= 300u; // The hashes are named, and none of them comes
        visibility_match_step(m);
    }
    const uint32_t number = m->wire.lose_number;
    PURR_REQUIRE(number && m->wire.number == number && m->wire.held_number == number);
    for (uint32_t i = 0; i < 2u; i++) visibility_match_step(m);
    const uint32_t repairs = visibility_match_client(m).repairs;
    m->wire.lose_hashes = false;
    visibility_match_reload(m, RELOAD_HOST);
    for (uint32_t i = 0; i < 60u && m->wire.number == number; i++) visibility_match_step(m);
    PURR_REQUIRE(m->wire.number == number + 1u && m->wire.kind == 2u);
    const uint32_t world = m->wire.tick;
    const uint64_t before = visibility_match_client(m).world_bytes;
    for (uint32_t i = 0; i < 3u; i++) visibility_match_step(m);
    // Some of the projection, not all of it
    PURR_REQUIRE(visibility_match_client(m).world_bytes > before && visibility_match_client(m).verified_tick < world);
    PURR_REQUIRE(visibility_match_client(m).repairs == repairs && m->wire.held_number == number);
    m->wire.again = true;
    for (uint32_t i = 0; i < 240u && visibility_match_client(m).verified_tick < world; i++) visibility_match_step(m);
    PURR_CHECK(!m->wire.again); // It was read
    PURR_CHECK(visibility_match_client(m).verified_tick >= world);
    // Nothing of the projection came twice: half a megabyte of it, and not as much again
    PURR_CHECK(visibility_match_client(m).world_bytes - before < 700000u);
    while (m->step < 1800u) visibility_match_step(m);
    PURR_CHECK(visibility_match_caught_up(m, 30u));
    visibility_match_end(m);
    free(m);
}

// Spare chunks (session.c, MSG_SPARE). The large game's client on a network the test makes lose one SERVER in
// `lose_servers` (20: the server counts 5% lost) and nothing else. Its ticks differ from 400 on, so the loss is
// counted first (800 updates). Then the server's build swaps under a repair, which starts the whole projection
// (half a megabyte, 545 chunks): the transfer the wire watches. `lose_times` of its chunk 7 are lost. The match is
// at step 2,200 after.
enum { FORGE_NONE, FORGE_REFUSED, FORGE_OTHER_BYTES };

static void visibility_spares_run(visibility_match *m, const uint32_t lose_servers, const uint32_t lose_times,
                                  const bool lose_spares, const uint32_t forge)
{
    // (Forged spares have to come before the lost chunk is sent again: a longer round trip gives them the time)
    visibility_match_start(m, 7, (purr_net_conditions){.latency = forge ? 0.12 : 0.03}, true);
    visibility_differs_from = 400;
    visibility_differs_to = 880;
    m->wire.lose_servers = lose_servers;
    uint32_t repairs = 0;
    bool found = false;
    while (!found && m->step < 1500u) {
        visibility_match_step(m);
        const purr_client_status status = visibility_match_client(m);
        found = m->step >= 1000u && status.repairs > repairs && m->wire.kind == 5u;
        repairs = status.repairs;
    }
    PURR_REQUIRE(found);
    m->wire.watch = m->wire.number + 1u;
    m->wire.lose_index = 7u;
    m->wire.lose_times = lose_times;
    m->wire.lose_spares = lose_spares;
    visibility_match_reload(m, RELOAD_HOST);
    for (uint32_t i = 0; i < 120u && m->wire.number < m->wire.watch; i++) visibility_match_step(m);
    PURR_REQUIRE(m->wire.number == m->wire.watch && m->wire.kind == 2u && m->wire.watch_chunks >= 400u);
    const uint32_t world = m->wire.tick, forgeries = forge == FORGE_REFUSED ? 7u : forge == FORGE_OTHER_BYTES ? 1u : 0u;
    uint32_t forged = 0;
    for (uint32_t i = 0; i < 480u && (visibility_match_client(m).verified_tick < world || forged < forgeries); i++) {
        // What isn't a spare of this transfer, each read once before a step, once every other chunk has come and
        // while the lost one hasn't been sent again (its own spares are lost with it): the one chunk a spare taken
        // would make. Each is the lost chunk's own spare as it came (the cookie and the nonce are the connection's)
        // with one thing of it another. Offsets: the transfer's number at 16, the block's first chunk at 20, the
        // stride at 24, the group at 25, then a chunk's bytes
        const bool forging = m->wire.spare_size && forged < forgeries && m->wire.chunks_seen >= m->wire.watch_chunks;
        const uint64_t had = visibility_match_client(m).world_bytes;
        if (forging) {
            PURR_CHECK(m->wire.index_seen == 1u); // Not sent again yet: what's forged comes first
            memcpy(m->wire.forged, m->wire.spare, m->wire.spare_size);
            m->wire.forged_size = m->wire.spare_size;
            uint8_t *f = m->wire.forged;
            const uint32_t chunks = m->wire.watch_chunks, next = m->wire.watch + 1u, uneven = 7u, past = chunks / 64u * 64u + 64u;
            if (forge == FORGE_OTHER_BYTES) memset(f + 26, 0xA5, 1000); // Its own spare, with other bytes
            else switch (forged) {
            case 0: f[19] = 0; break;                                   // No stride
            case 1: f[19] = 17; f[20] = 7; break;                       // More spares than a block has
            case 2: f[20] = f[19]; break;                               // A group past its stride
            case 3: memcpy(f + 15, &uneven, 4); break;                  // A block that starts where none does
            case 4: memcpy(f + 15, &past, 4); break;                    // ...and past the transfer's last chunk
            case 5: m->wire.forged_size -= 1u; break;                   // A chunk's bytes cut short
            default: memcpy(f + 11, &next, 4); break;                   // Of another transfer
            }
            forged++;
        }
        visibility_match_step(m);
        // Refused, it made no chunk: the client has the bytes it had
        if (forging && forge == FORGE_REFUSED) PURR_CHECK(visibility_match_client(m).world_bytes == had);
    }
    PURR_CHECK(visibility_match_client(m).verified_tick >= world);
    PURR_CHECK(forged == forgeries);
    while (m->step < 2200u) visibility_match_step(m);
    PURR_CHECK(visibility_match_caught_up(m, 30u));
}

static visibility_match *visibility_spares_case(const uint32_t lose_servers, const uint32_t lose_times, const bool lose_spares,
                                                const uint32_t forge)
{
    visibility_match *m = malloc(sizeof *m);
    if (!m) abort();
    visibility_spares_run(m, lose_servers, lose_times, lose_spares, forge);
    return m;
}

// A chunk lost once is made again from its block's spare: the server never sends it a second time. Without the
// spares (lost too), it does.
PURR_TEST(visibility_spares_make_a_lost_chunk_again_before_its_asked_for)
{
    visibility_match *m = visibility_spares_case(20, 1, false, FORGE_NONE);
    // Five in a hundred lost: a spare for each 8 chunks, so 8 to a block of 64
    const uint32_t blocks = m->wire.watch_chunks / 64u, rest = m->wire.watch_chunks % 64u;
    PURR_CHECK(m->wire.spares_seen == blocks * 8u + (rest + 7u) / 8u);
    // ...and none of anything else: the first world came before the loss was counted, and what's a few chunks has none
    PURR_CHECK(m->wire.spares_all == m->wire.spares_seen);
    PURR_CHECK(m->wire.index_seen == 1u);
    PURR_CHECK(m->wire.chunks_seen == m->wire.watch_chunks);
    visibility_match_end(m);
    free(m);
    m = visibility_spares_case(20, 1, true, FORGE_NONE);
    PURR_CHECK(m->wire.index_seen == 2u);
    visibility_match_end(m);
    free(m);
}

// A network that loses nothing gets no spares, and a chunk it does lose is sent again
PURR_TEST(visibility_spares_go_only_where_datagrams_are_lost)
{
    visibility_match *m = visibility_spares_case(0, 1, false, FORGE_NONE);
    PURR_CHECK(m->wire.spares_all == 0u && m->wire.index_seen == 2u);
    visibility_match_end(m);
    free(m);
}

// Spares that aren't ones are left: each is the lost chunk's own spare with one thing of it another, and taken it
// would make the chunk, or a chunk of other bytes (so the world would fail its check and be sent again). None makes
// one: the chunk comes when it's sent again, and the world once.
PURR_TEST(visibility_spares_that_arent_ones_are_refused)
{
    visibility_match *m = visibility_spares_case(20, 1, true, FORGE_REFUSED);
    PURR_CHECK(m->wire.index_seen == 2u);
    PURR_CHECK(m->wire.worlds_again == 0u);
    visibility_match_end(m);
    free(m);
}

// The lost chunk's own spare with other bytes is taken (nothing says they aren't the server's), and makes a chunk of
// them: the world fails its check, is asked for and sent again, and the client has it
PURR_TEST(visibility_a_spare_of_other_bytes_costs_the_world_again_and_no_more)
{
    visibility_match *m = visibility_spares_case(20, 1, true, FORGE_OTHER_BYTES);
    PURR_CHECK(m->wire.worlds_again == 1u);
    visibility_match_end(m);
    free(m);
}

// A CLIENT says which chunks it has for 512 past the first it lacks, where it said 64: with a chunk lost twice (as
// it first goes, and as it's sent again at the first word of it), the chunks after it aren't sent again while the
// server waits for it. They were, every one past the 64th, a round trip and a half after they first went.
PURR_TEST(visibility_chunks_past_a_lost_one_arent_sent_again)
{
    visibility_match *m = visibility_spares_case(0, 2, false, FORGE_NONE);
    PURR_CHECK(m->wire.index_seen == 3u);
    // (The 25 chunks past the 512 it says go again as before, and the lost one twice)
    PURR_CHECK(m->wire.chunks_seen <= m->wire.watch_chunks + 40u);
    visibility_match_end(m);
    free(m);
}

// A big command goes up in chunks of its own beside the world's, which a
// build of the same layout leaves as they are on both sides: one from each
// machine while builds swap, on a network that loses a datagram in ten. (Its
// way down, as a store's answers and shard messages go, isn't taken here: a
// player with a projection runs no command.)
PURR_TEST(visibility_reloads_during_big_command_uploads_lose_no_command)
{
    uint8_t *large = malloc(100000);
    visibility_match *m = malloc(sizeof *m);
    PURR_REQUIRE(large && m);
    memset(large, 0xCC, 100000);
    large[0] = 0xA5;
    visibility_private_commands = 0;
    for (uint32_t sides = RELOAD_HOST; sides <= (RELOAD_HOST | RELOAD_CLIENT); sides++) {
        for (uint32_t seed = 1; seed <= 4u; seed++) {
            visibility_match_start(m, seed, (purr_net_conditions){.latency = 0.08, .jitter = 0.04, .loss = 0.1}, false);
            while (m->step < 1500u) {
                visibility_match_step(m);
                if (m->step == 300u) {
                    PURR_REQUIRE(visibility_match_client(m).state == PURR_SESSION_CONNECTED);
                    large[1] = 9;
                    PURR_CHECK(purr_session_send_command(m->client, large, 100000));
                    large[1] = 11;
                    PURR_CHECK(purr_session_send_command(m->host, large, 100000));
                }
                if (m->step >= 302u && m->step <= 342u && m->step % 4u == 2u) visibility_match_reload(m, sides);
            }
            const purr_client_status status = visibility_match_client(m);
            const visibility_world *world = purr_session_view(m->client).verified;
            PURR_REQUIRE(world);
            PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.verified_tick > 700u);
            PURR_CHECK(world->health == 100u - 17u + 9u + 11u);
            PURR_CHECK(world->sequence[0] == 1u && world->sequence[1] == 1u);
            visibility_match_end(m);
        }
    }
    PURR_CHECK(visibility_private_commands == 0);
    free(m);
    free(large);
}

// One client on a network that takes no time, so a stream of repairs would
// go as fast as the session updates, while every tick from 90 to 570 differs
// on the client: how many projections it loads, how many of them in the last
// four seconds of it, and how far its verified world falls behind.
static void visibility_count_repairs(const purr_game *game, uint32_t *loads, uint32_t *late_loads, uint32_t *most_lag)
{
    visibility_loads = 0;
    visibility_continuous = true;
    purr_loopback *net = purr_loopback_create(98123);
    PURR_REQUIRE(net);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    uint32_t sampled = 3;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled, .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    uint32_t before = 0, late = 0;
    *most_lag = 0;
    for (uint32_t step = 1; step <= 1400; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        if (step == 170) before = visibility_loads; // Tick 85: joined, and nothing hidden has happened yet
        if (step == 660) late = visibility_loads;   // Tick 330, four seconds in
        if (step == 1140) *late_loads = visibility_loads - late; // Tick 570, the last of them
        const visibility_world *confirmed = purr_client_verified_world(client);
        if (step >= 170 && confirmed && purr_server_tick(server) >= confirmed->tick) {
            const uint32_t lag = purr_server_tick(server) - confirmed->tick;
            if (lag > *most_lag) *most_lag = lag;
        }
    }
    *loads = visibility_loads - before;
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
    PURR_CHECK(status.repairs > 0 && status.repairs == visibility_loads - 1u);
    const visibility_world *w = purr_client_verified_world(client);
    PURR_REQUIRE(w);
    PURR_CHECK(w->tick > 600 && w->health == 563u);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    visibility_continuous = false;
}

PURR_TEST(visibility_repairs_back_off_while_a_client_goes_on_differing)
{
    // Its first stream repairs every tick; each that has to start again as the
    // last ends repairs half as often, to one a quarter of a second. So the
    // last four of the eight seconds take a projection every 14 ticks or so,
    // where they took one a tick (240 of them, and 489 in all)
    uint32_t loads = 0, late = 0, most_lag = 0;
    visibility_count_repairs(&visibility_game, &loads, &late, &most_lag);
    if (getenv("PURR_VISIBILITY_METRICS")) printf("continuous: %u loads, %u in the last 4 s, most lag %u ticks\n", loads, late, most_lag);
    PURR_CHECK(late <= 24u);
    PURR_CHECK(loads < 180u);
    PURR_CHECK(most_lag <= 40u); // A quarter of a second's gap, and what's on its way

    // A game that rewinds for a quarter of a second backs off to a quarter of
    // that, 3 ticks: what its clients present stays young enough to rewind to
    purr_game rewinding = visibility_game;
    rewinding.max_rewind = 0.25f;
    visibility_count_repairs(&rewinding, &loads, &late, &most_lag);
    if (getenv("PURR_VISIBILITY_METRICS")) printf("rewinding: %u loads, %u in the last 4 s, most lag %u ticks\n", loads, late, most_lag);
    PURR_CHECK(late >= 60u && late <= 90u);
    PURR_CHECK(most_lag <= 8u);
}

/// What a client that sees part of the world counts when the world is sent to it again (purr_client_status): a
// `world_resends`, whatever came before. A tick that comes out otherwise on it is what something hidden looks like
// (at tick 90 the server's `secret` takes health, which no client has), and a repair puts it right: no fault was
// found, so neither the world it gets while it waits for that repair nor the world it gets because the repair
// couldn't be used is a `resyncs`, which says "this machine's world was not the server's".
enum {
    SENT_AGAIN_BEHIND,       // Nothing reaches it for 4.5 seconds from the update it finds tick 90 otherwise in
    SENT_AGAIN_REPAIR_FAILS, // The repair of tick 90 can't be used: loaded, it has a value another (the game's own loading)
};

static void visibility_sent_again(const uint32_t how, purr_client_status *said)
{
    *said = (purr_client_status){0};
    visibility_loads = 0;
    visibility_load_otherwise = 0;
    visibility_continuous = false;
    purr_loopback *net = purr_loopback_create(98124);
    PURR_REQUIRE(net);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &visibility_game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    uint32_t sampled = 3;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &visibility_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled, .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    uint32_t silent_from = 0, otherwise_at = 0, repairs_before = 0;
    for (uint32_t step = 1; step <= 1500; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        const purr_client_status status = purr_client_status_of(client);
        // The update in which it finds tick 90 otherwise: it has the ticks before it, and the frame of that one
        const bool found = status.verified_tick == 89u && status.server_tick > 89u;
        if (how == SENT_AGAIN_BEHIND && found && !silent_from) {
            silent_from = step;
            purr_loopback_set_conditions(net, (purr_net_conditions){.loss = 1.0});
        }
        if (how == SENT_AGAIN_REPAIR_FAILS && found && !otherwise_at) {
            otherwise_at = step;
            repairs_before = status.repairs;
            visibility_load_otherwise = 1;
        }
        if (silent_from && step == silent_from + 540u) purr_loopback_set_conditions(net, (purr_net_conditions){0});
        purr_server_update(server, now);
    }
    // The match was the one meant: it found the tick, and the repair's load is the one that went wrong
    PURR_CHECK(how == SENT_AGAIN_REPAIR_FAILS ? otherwise_at != 0 && visibility_load_otherwise == 0 && repairs_before == 0
                                              : silent_from != 0);
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    const visibility_world *w = purr_client_verified_world(client);
    PURR_REQUIRE(w);
    PURR_CHECK(w->tick + 30u > purr_server_tick(server)); // It has the match again
    if (getenv("PURR_VISIBILITY_METRICS")) {
        printf("sent again %u: resyncs %u, world resends %u, repairs %u; otherwise at step %u, silent from %u\n", how,
               status.resyncs, status.world_resends, status.repairs, otherwise_at, silent_from);
    }
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    visibility_load_otherwise = 0;
    *said = status;
}

PURR_TEST(visibility_a_world_sent_again_to_a_client_that_sees_part_is_no_resync)
{
    purr_client_status status;
    visibility_sent_again(SENT_AGAIN_BEHIND, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0u && status.world_resends == 1u);
    visibility_sent_again(SENT_AGAIN_REPAIR_FAILS, &status);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0u && status.world_resends == 1u);
}

PURR_TEST(visibility_host_migration_never_promotes_a_partial_world)
{
    visibility_continuous = false;
    purr_game game = visibility_game;
    game.host_migration = true;
    game.filter_client_inputs = NULL; // The optional single-slot fallback also works.
    uint32_t input = 3;
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &game,
        .sample = visibility_sample, .user = &input});
    purr_session *client = purr_session_create(&(purr_session_desc){.game = &game,
        .sample = visibility_sample, .user = &input});
    purr_loopback *net = purr_loopback_create(5211);
    PURR_REQUIRE(host && client && net);
    purr_session_start(host, NULL, 0);
    char key[PURR_ROOM_KEY_LENGTH + 1];
    memset(key, 'a', sizeof key - 1u);
    key[sizeof key - 1u] = 0;
    purr_session_set_room(host, "TEST2", key);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(net, 1)));
    purr_session_join(client, purr_loopback_endpoint(net, 2), purr_loopback_address(1), 0);
    for (uint32_t step = 1; step <= 240; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        purr_session_update(host, now);
        purr_session_update(client, now);
    }
    PURR_REQUIRE(purr_session_status_of(client).client.state == PURR_SESSION_CONNECTED);
    purr_session_leave(host);
    for (uint32_t step = 241; step <= 300; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        purr_session_update(client, now);
    }
    char code[PURR_ROOM_CODE_LENGTH + 1];
    PURR_CHECK(!purr_session_migrating(client, code, key));
    PURR_CHECK(purr_session_server_world(client) == NULL);
    purr_session_take_over(client, purr_loopback_endpoint(net, 3), 2.5);
    PURR_CHECK(purr_session_server_world(client) == NULL);
    purr_session_destroy(client);
    purr_session_destroy(host);
    purr_loopback_destroy(net);
}

static bool visibility_mark_far(void *world, purr_player_id player, purr_player_set *near)
{
    (void)player;
    for (uint32_t i = 0; near && i < 8u; i++) purr_players_add(near, i);
    ((visibility_world *)world)->held = 1;
    return true;
}

static void visibility_far_tick(void *world, const purr_jobs *jobs)
{
    visibility_world *w = world;
    visibility_tick(world, jobs);
    if (w->held) visibility_far_held_ticks++;
    else visibility_far_full_ticks++;
    if (!w->held) w->padding[1] = w->tick;
}

static void visibility_far_tick_journal(void *world, const purr_jobs *jobs, purr_event_log *per_player, purr_event_log *all)
{
    visibility_tick_journal(world, jobs, per_player, all);
    visibility_world *w = world;
    visibility_far_full_ticks++;
    if (!w->held) w->padding[1] = w->tick;
}

static void visibility_large_repairs(uint8_t prediction, bool recover)
{
    visibility_continuous = true;
    visibility_loads = 0;
    visibility_far_full_ticks = visibility_far_held_ticks = 0;
    purr_game game = visibility_game;
    game.client_state = visibility_large_state;
    game.load_client_state = visibility_large_load;
    game.prediction = prediction;
    game.max_rewind = 0.5f;
    if (visibility_large_far) {
        game.predict_far = visibility_mark_far;
        game.tick = visibility_far_tick;
        game.tick_client_events = visibility_far_tick_journal;
    }
    purr_loopback *net = purr_loopback_create(652311);
    PURR_REQUIRE(net);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04, .jitter = 0.01, .loss = 0.03});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    uint32_t input = 3;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &input, .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    uint32_t max_lag = 0;
    for (uint32_t step = 1; step <= 1440; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        if (!(recover && step >= 400u && step < 904u)) purr_client_update(client, now);
        purr_server_update(server, now);
        const visibility_world *w = purr_client_verified_world(client);
        if (w && step > 360 && purr_server_tick(server) - w->tick > max_lag) max_lag = purr_server_tick(server) - w->tick;
    }
    const purr_client_status status = purr_client_status_of(client);
    const visibility_world *w = purr_client_verified_world(client);
    PURR_REQUIRE(w);
    if (visibility_large_far && getenv("PURR_VISIBILITY_METRICS")) printf("far work mode %u: client full ticks %u, held ticks %u\n",
        prediction, visibility_far_full_ticks - ((const visibility_world *)purr_server_world(server))->tick, visibility_far_held_ticks);
    if (getenv("PURR_VISIBILITY_METRICS")) printf("large recipient mode %u: verified %u, repairs %u, resyncs %u, bytes %llu, max lag %u\n",
        prediction, status.verified_tick, status.repairs, status.resyncs, (unsigned long long)status.world_bytes, max_lag);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == (recover ? 1u : 0u));
    PURR_CHECK(status.verified_tick > 650u && status.repairs > (recover ? 2u : 10u));
    PURR_CHECK(recover || max_lag < 90u);
    PURR_CHECK(status.world_bytes < 4u * 1024u * 1024u);
    if (visibility_large_spread) PURR_CHECK(status.world_bytes < 2u * 1024u * 1024u);
    PURR_CHECK(w->health == 563u);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    visibility_continuous = false;
}

PURR_TEST(visibility_large_predicted_endpoint_repairs_reuse_matching_blocks)
{
    visibility_large_repairs(PURR_PREDICTION_ROLLBACK, false);
}

PURR_TEST(visibility_far_predictions_reconstruct_full_repair_comparisons)
{
    visibility_large_far = true;
    visibility_large_repairs(PURR_PREDICTION_ROLLBACK, false);
    visibility_large_far = false;
}

PURR_TEST(visibility_owned_predictions_reconstruct_full_repair_comparisons)
{
    visibility_large_far = true;
    visibility_large_repairs(PURR_PREDICTION_OWNED, false);
    visibility_large_far = false;
}

PURR_TEST(visibility_delay_reconstructs_same_changing_far_repair_payload)
{
    visibility_large_far = true;
    visibility_large_repairs(PURR_PREDICTION_DELAY, false);
    visibility_large_far = false;
}

PURR_TEST(visibility_large_delayed_endpoint_repairs_reuse_matching_blocks)
{
    visibility_large_repairs(PURR_PREDICTION_DELAY, false);
}

PURR_TEST(visibility_large_repair_stale_candidate_recovers)
{
    visibility_large_repairs(PURR_PREDICTION_ROLLBACK, true);
}

PURR_TEST(visibility_large_repairs_choose_cheaper_acknowledged_delta)
{
    // A handful of logical changes touch >64 KiB of random comparison blocks,
    // but remain cheap against the acknowledged endpoint. Counting missing
    // blocks alone must not force the larger patch.
    visibility_large_spread = true;
    visibility_large_repairs(PURR_PREDICTION_ROLLBACK, false);
    visibility_large_spread = false;
}


// Destruction frame metadata is a full logical key, even when the caller only
// skips it while applying an authenticated frame or replaying a journal record.
static const purr_entity full_destroyed_key = {UINT64_C(0x123456789abcdef0), UINT64_C(0xfedcba9876543210)};
static void full_destroyed_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    visibility_world *w = world;
    w->tick++;
    if (w->tick == 180u) w->token_alive = 0;
}
static uint32_t full_destroyed(const void *world, const void *previous, purr_player_id player,
                               purr_entity *out, uint32_t capacity)
{
    (void)player;
    const visibility_world *w = world, *had = previous;
    if (!had || !had->token_alive || w->token_alive) return 0;
    if (out && capacity) out[0] = full_destroyed_key;
    return 1;
}

PURR_TEST(visibility_full_entity_destroyed_frames_verify_and_replay)
{
    purr_game game = visibility_game;
    game.tick = full_destroyed_tick;
    game.tick_client_events = NULL;
    game.check_client_events = NULL;
    game.hear_visibility = NULL;
    game.client_destroyed = full_destroyed;
    visibility_continuous = false;
    purr_loopback *net = purr_loopback_create(6311);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1), .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    uint64_t repairs_before = 0;
    for (uint32_t step = 1; step <= 720; step++) {
        const double now = (double)step / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
        if (step == 120u) repairs_before = purr_client_status_of(client).repairs;
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.verified_tick > 650u);
    PURR_CHECK(status.repairs == repairs_before && status.resyncs == 0 && status.world_resends == 0);
    const visibility_world *verified = purr_client_verified_world(client);
    PURR_CHECK(verified && !verified->token_alive);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);

    visibility_world replay = {0}, expected = {0};
    visibility_start(&replay, 1.0f / 60.0f, NULL, 0);
    expected = replay;
    full_destroyed_tick(&expected, NULL);
    purr_writer frame = {.grows = true}, record = {.grows = true};
    purr_write_u64(&frame, visibility_hash(&expected));
    purr_write_u8(&frame, 16u); // FRAME_DESTROYED, with no input/command payload.
    purr_write_varint(&frame, 1u);
    purr_write_varint64(&frame, full_destroyed_key.birth);
    purr_write_varint64(&frame, full_destroyed_key.lineage);
    purr_write_u32(&record, 0u);
    purr_write_u32(&record, frame.size);
    purr_write_bytes(&record, frame.data, frame.size);
    purr_write_u32(&record, 0u); // No downloads.
    uint64_t wanted = 0, got = 0;
    const purr_replay_result replay_result = purr_replay_check(&game, &replay, record.data, record.size, NULL, &wanted, &got);
    if (replay_result != PURR_REPLAY_SAME) printf("    destroyed replay: result%d tick%u frame%u record%u expected%llu got%llu\n", replay_result, replay.tick, frame.size, record.size, (unsigned long long)wanted, (unsigned long long)got);
    PURR_CHECK(replay_result == PURR_REPLAY_SAME);
    PURR_CHECK(visibility_hash(&replay) == visibility_hash(&expected));
    free(frame.data);
    free(record.data);
}

// A transport that goes on sending while it hears nothing: what a player's machine is when datagrams reach the
// server and none come back.
typedef struct visibility_deaf {
    purr_transport inner;
    bool deaf;
} visibility_deaf;

static void visibility_deaf_send(void *self, purr_address to, const void *data, uint32_t size)
{
    visibility_deaf *d = self;
    d->inner.send(d->inner.self, to, data, size);
}

static uint32_t visibility_deaf_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    visibility_deaf *d = self;
    for (;;) {
        const uint32_t size = d->inner.receive(d->inner.self, from, data, capacity);
        if (!size || !d->deaf) return size;
    }
}

static void visibility_deaf_close(void *self)
{
    visibility_deaf *d = self;
    if (d->inner.close) d->inner.close(d->inner.self);
}

// A match with no secret: nothing a player's own run of a tick gets wrong, so no player asks for a repair.
static void visibility_calm_start(void *world, float dt, const void *start, uint32_t seed)
{
    visibility_start(world, dt, start, seed);
    ((visibility_world *)world)->secret = 0;
}

PURR_TEST(visibility_a_player_too_far_behind_takes_the_world_it_never_asked_for)
{
    // A player that hears nothing for longer than the server keeps ticks (4 s) and goes on sending is sent its world
    // again, unasked. What it sends before it hears of that says it wants nothing, as it did all along: taken as
    // "it needs nothing", that stopped the transfer before any of it went, and left the player with neither the
    // world nor the ticks before it, the same every 4 s for good. (In a match where nothing has it ask for a repair:
    // one in the midst of a repair says it wants one all along, which kept the transfer going.)
    visibility_loads = visibility_starts = visibility_private_inputs = 0;
    visibility_private_commands = 0;
    visibility_deaths = visibility_hides = 0;
    visibility_bulk_filters = visibility_slot_filters = 0;
    visibility_continuous = false;
    purr_loopback *net = purr_loopback_create(541254);
    PURR_REQUIRE(net);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    purr_game calm = visibility_game;
    calm.start = visibility_calm_start;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &calm,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    PURR_REQUIRE(server);
    uint32_t sampled[2] = {3, 7};
    visibility_deaf deaf = {.inner = purr_loopback_endpoint(net, 2)};
    purr_client *clients[2];
    clients[0] = purr_client_create(&(purr_client_desc){.game = &calm,
        .transport = {.self = &deaf, .send = visibility_deaf_send, .receive = visibility_deaf_receive,
                      .close = visibility_deaf_close},
        .server = purr_loopback_address(1), .sample = visibility_sample, .user = &sampled[0], .lead = 2}, 0);
    clients[1] = purr_client_create(&(purr_client_desc){.game = &calm,
        .transport = purr_loopback_endpoint(net, 3), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled[1], .lead = 2}, 0);
    PURR_REQUIRE(clients[0] && clients[1]);
    uint32_t behind_after = 0;
    for (uint32_t step = 1; step <= 1320; step++) { // 11 s: deaf from 3 s to 7.5 s, less than a connection's timeout
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        deaf.deaf = step >= 360 && step < 900;
        for (uint32_t p = 0; p < 2; p++) purr_client_update(clients[p], now);
        purr_server_update(server, now);
        if (step == 1080) { // A second and a half after it hears again
            const purr_client_status status = purr_client_status_of(clients[0]);
            behind_after = purr_server_tick(server) - status.verified_tick;
        }
    }
    for (uint32_t p = 0; p < 2; p++) {
        const purr_client_status status = purr_client_status_of(clients[p]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == (p == 0 ? 1u : 0u)); // Its world again, once: it was behind, not wrong
        PURR_CHECK(purr_server_tick(server) - status.verified_tick < 30u);
    }
    PURR_CHECK(behind_after < 30u);
    for (uint32_t p = 0; p < 2; p++) purr_client_destroy(clients[p]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// Everything a player may have, and 5 MiB after it: more than an update reads of whole projections before the rest
// wait (session.c's WHOLE_UPDATE_MOST, 4 MiB), so each is an update's allowance by itself. Which player's the
// session asked for, in order.
#define VISIBILITY_BULK (5u * 1024u * 1024u)
static uint8_t visibility_bulky_asked[4096];
static uint32_t visibility_bulky_count;

static uint8_t *visibility_bulky_state(const void *world, purr_player_id player, uint32_t *size)
{
    uint32_t small_size = 0;
    uint8_t *small = visibility_state(world, player, &small_size);
    if (!small) return NULL;
    uint8_t *out = calloc(1, small_size + VISIBILITY_BULK);
    if (out) memcpy(out, small, small_size);
    free(small);
    if (!out) return NULL;
    if (visibility_bulky_count < sizeof visibility_bulky_asked) {
        visibility_bulky_asked[visibility_bulky_count] = (uint8_t)purr_player_index(player);
    }
    visibility_bulky_count++;
    *size = small_size + VISIBILITY_BULK;
    return out;
}

static bool visibility_bulky_load(void *world, const uint8_t *data, uint32_t size)
{
    if (size != sizeof(visibility_world) + VISIBILITY_BULK) return false;
    return visibility_load(world, data, sizeof(visibility_world));
}

PURR_TEST(visibility_whole_projections_wait_their_turn_past_an_updates_allowance)
{
    // Two players join in the same update, and at tick 90 both find their worlds wrong in the same tick (a hidden
    // effect neither can predict), which this game repairs by a hash offer: a whole projection each, and another
    // when each says what it lacks. An update prepares the one that asked first and the other waits for the next
    // update, whatever asked for it: no update reads whole projections for two players.
    visibility_loads = visibility_starts = visibility_private_inputs = 0;
    visibility_private_commands = 0;
    visibility_deaths = visibility_hides = 0;
    visibility_bulk_filters = visibility_slot_filters = 0;
    visibility_continuous = false;
    visibility_bulky_count = 0;
    purr_game bulky = visibility_game;
    bulky.client_state = visibility_bulky_state;
    bulky.load_client_state = visibility_bulky_load;
    purr_loopback *net = purr_loopback_create(541254);
    PURR_REQUIRE(net);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &bulky,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    PURR_REQUIRE(server);
    uint32_t sampled[2] = {3, 7};
    purr_client *clients[2];
    for (uint32_t p = 0; p < 2; p++) clients[p] = purr_client_create(&(purr_client_desc){.game = &bulky,
        .transport = purr_loopback_endpoint(net, p + 2u), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled[p], .lead = 2}, 0);
    PURR_REQUIRE(clients[0] && clients[1]);
    uint32_t updates_for_both = 0, updates_with_any = 0, first_asked = UINT32_MAX;
    bool asked[2] = {false, false};
    for (uint32_t step = 1; step <= 480; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        for (uint32_t p = 0; p < 2; p++) purr_client_update(clients[p], now);
        const uint32_t before = visibility_bulky_count;
        purr_server_update(server, now);
        PURR_REQUIRE(visibility_bulky_count <= sizeof visibility_bulky_asked);
        bool of[2] = {false, false};
        for (uint32_t i = before; i < visibility_bulky_count; i++) of[visibility_bulky_asked[i]] = true;
        updates_for_both += of[0] && of[1];
        updates_with_any += of[0] || of[1];
        if (first_asked == UINT32_MAX && (of[0] || of[1])) first_asked = step;
        // The second to join has its world the update after the first's: it waited one update, not longer
        if (first_asked != UINT32_MAX && step <= first_asked + 1u) {
            asked[0] |= of[0];
            asked[1] |= of[1];
        }
    }
    PURR_CHECK(updates_for_both == 0);
    PURR_CHECK(asked[0] && asked[1]);
    PURR_CHECK(updates_with_any >= 6u); // The two worlds, and each one's repair at tick 90: its offer and what it lacked
    for (uint32_t p = 0; p < 2; p++) {
        const purr_client_status status = purr_client_status_of(clients[p]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        PURR_CHECK(status.repairs >= 1u);
        PURR_CHECK(purr_server_tick(server) - status.verified_tick < 30u);
        const visibility_world *w = purr_client_verified_world(clients[p]);
        PURR_REQUIRE(w);
        PURR_CHECK(w->health == 83u); // The hidden effect, repaired
    }
    for (uint32_t p = 0; p < 2; p++) purr_client_destroy(clients[p]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// A streamed repair is one datagram, and no spare goes with so small a transfer: lost, it went again only once it
// should have been acknowledged, a round trip and a half later, the player's confirmed world that much further
// behind. A player who loses none still gets each once; once one was lost in every datagram it went in, the next
// go in more, and one of those lost costs no wait.
PURR_TEST(visibility_small_repairs_go_in_more_datagrams_once_one_was_lost)
{
    visibility_continuous = true;
    purr_loopback *net = purr_loopback_create(8841);
    PURR_REQUIRE(net);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.08});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &visibility_game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    visibility_wire wire = {.inner = purr_loopback_endpoint(net, 2)};
    const purr_transport transport = {.self = &wire, .send = visibility_wire_send, .receive = visibility_wire_receive,
        .close = visibility_wire_close, .clock = visibility_wire_clock, .arrived = visibility_wire_arrived};
    uint32_t sampled = 3;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &visibility_game, .transport = transport,
        .server = purr_loopback_address(1), .sample = visibility_sample, .user = &sampled, .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    // Three of the stream's repairs are watched, each the one after the newest the server has named: one on a
    // network that has lost nothing, one whose only datagram is lost, and one after it whose first is lost
    enum { CLEAN, LOST, COPIED, DONE };
    uint32_t phase = CLEAN, named = 0, adopted = 0, waited[DONE] = {0}, seen[DONE] = {0};
    for (uint32_t step = 1; step <= 1100 && phase < DONE; step++) {
        const double now = (double)step / 120.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(client);
        if (purr_server_tick(server) < 200u || status.repairs < 3u) continue; // Its stream is under way
        if (!wire.watch) {
            wire.watch = wire.number + 1u;
            wire.chunks_seen = wire.index_seen = 0;
            wire.lose_index = 0;
            wire.lose_times = phase == CLEAN ? 0u : 1u;
            named = adopted = 0;
            continue;
        }
        if (wire.number < wire.watch) continue;
        if (!named) { // Its WELCOME was read in this update
            PURR_REQUIRE(wire.number == wire.watch && wire.kind == 3u); // A repair by what changed, the next one
            named = step;
        }
        if (!adopted && status.verified_tick >= wire.tick) {
            PURR_REQUIRE(wire.number == wire.watch);
            adopted = step;
        }
        // Once it's adopted, the copies still on their way are read before the next is watched
        if (!adopted || step - adopted < 40u) continue;
        waited[phase] = adopted - named;
        seen[phase] = wire.chunks_seen;
        wire.watch = 0;
        phase++;
    }
    PURR_REQUIRE(phase == DONE);
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
    // Nothing was ever lost: one datagram, as before
    PURR_CHECK(seen[CLEAN] == 1u);
    // Its one datagram lost: sent again a round trip and a half after (160 ms: 240 ms, 29 updates of 120 a second),
    // and again in the ticks after that, as the next ones are from the first
    PURR_CHECK(seen[LOST] >= 2u && seen[LOST] <= 3u && waited[LOST] >= 28u);
    // From then they go in three, in the ticks after: the first lost, the second is there a tick later
    PURR_CHECK(seen[COPIED] == 3u && waited[COPIED] <= 4u);
    if (getenv("PURR_VISIBILITY_METRICS")) {
        printf("small repairs: datagrams %u/%u/%u, updates from WELCOME to adopted %u/%u/%u\n",
            seen[CLEAN], seen[LOST], seen[COPIED], waited[CLEAN], waited[LOST], waited[COPIED]);
    }
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    visibility_continuous = false;
}

typedef struct repair_wire_probe {
    purr_transport inner;
    uint32_t welcomes_after_join;
    bool joined;
    uint64_t tag;
    uint8_t inject[PURR_NET_MTU];
    uint32_t inject_size;
    purr_address from;
} repair_wire_probe;

static void repair_probe_send(void *self, purr_address to, const void *data, uint32_t size)
{
    repair_wire_probe *p = self;
    p->inner.send(p->inner.self, to, data, size);
}

static uint32_t repair_probe_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    repair_wire_probe *p = self;
    if (p->inject_size && p->inject_size <= capacity) {
        const uint32_t n = p->inject_size;
        p->inject_size = 0;
        memcpy(data, p->inject, n);
        *from = p->from;
        return n;
    }
    const uint32_t size = p->inner.receive(p->inner.self, from, data, capacity);
    if (size >= 4u) {
        p->from = *from;
        const uint8_t *b = data;
        if ((b[2] & 0x80u) && size >= 11u) memcpy(&p->tag, b + 3, 8);
        if (p->joined && !(b[2] & 0x80u) && b[3] == 2u) p->welcomes_after_join++;
    }
    return size;
}

PURR_TEST(visibility_repairs_send_no_welcome_and_reject_bad_repair_chunks)
{
    visibility_continuous = true;
    purr_loopback *net = purr_loopback_create(9941);
    PURR_REQUIRE(net);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.04, .jitter = 0.01, .loss = 0.05});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &visibility_game,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    repair_wire_probe wire = {.inner = purr_loopback_endpoint(net, 2)};
    const purr_transport transport = {.self = &wire, .send = repair_probe_send, .receive = repair_probe_receive};
    uint32_t sampled = 5;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &visibility_game, .transport = transport,
        .server = purr_loopback_address(1), .sample = visibility_sample, .user = &sampled, .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    double now = 0.0;
    bool injected = false;
    for (uint32_t step = 1; step <= 480; step++) {
        now = (double)step / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(client);
        if (!wire.joined && status.state == PURR_SESSION_CONNECTED && status.verified_tick > 10u) wire.joined = true;
        if (!injected && step >= 180u && wire.joined && wire.tag) {
            injected = true;
            // Authenticated hostile self-describing repair chunks (bad flags, non-canonical multi/index,
            // zero total_size, bad index, past tick, empty payload) must all be ignored without corrupting state.
            for (uint32_t bad = 0; bad < 6u; bad++) {
                purr_writer w = {wire.inject, sizeof wire.inject, 0, false, false};
                purr_write_u16(&w, 0x5449u);
                purr_write_u8(&w, (uint8_t)(0x80u | 4u));
                purr_write_u64(&w, wire.tag);
                const uint8_t flags = bad == 0u ? 0x80u : bad == 1u ? (1u | 8u) : bad == 2u ? (1u | 16u)
                    : bad == 4u ? (1u | 8u | 16u) : 1u;
                purr_write_u8(&w, flags);
                purr_write_varint(&w, 9999u);
                purr_write_varint(&w, bad == 3u ? 1u : status.verified_tick + 5u);
                if (flags & 8u) purr_write_varint(&w, bad == 1u ? 10u : 2500u);
                if (flags & 16u) purr_write_varint(&w, bad == 4u ? 5u : 1u);
                if (bad != 5u) for (uint32_t k = 0; k < 10u; k++) purr_write_u8(&w, 0u);
                wire.inject_size = w.size;
                purr_client_update(client, now);
            }
        }
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(wire.joined && injected && wire.welcomes_after_join == 0u);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.repairs >= 5u && status.resyncs == 0u && status.world_resends == 0u);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    visibility_continuous = false;
}

typedef struct upload_probe {
    purr_transport inner;
    uint64_t tag;
    purr_address from;
    uint32_t assets_seen;
    uint8_t inject[PURR_NET_MTU];
    uint32_t inject_size;
} upload_probe;

static void upload_probe_send(void *self, purr_address to, const void *data, uint32_t size)
{
    upload_probe *p = self;
    p->inner.send(p->inner.self, to, data, size);
}

static uint32_t upload_probe_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    upload_probe *p = self;
    if (p->inject_size && p->inject_size <= capacity) {
        const uint32_t n = p->inject_size;
        p->inject_size = 0;
        memcpy(data, p->inject, n);
        *from = p->from;
        return n;
    }
    const uint32_t size = p->inner.receive(p->inner.self, from, data, capacity);
    if (size >= 17u) {
        const uint8_t *b = data;
        // Authenticated MSG_CLIENT (kind 5): header(11) + times(4) + cflags(1) + optional ext_flags(1).
        if ((b[2] & 0x80u) && (b[2] & 0x0Fu) == 5u) {
            p->from = *from;
            memcpy(&p->tag, b + 3, 8);
            if ((b[15] & 1u) && (b[16] & 16u)) p->assets_seen++;
        }
    }
    return size;
}

PURR_TEST(visibility_server_rejects_malformed_own_run_uploads)
{
    visibility_continuous = true;
    purr_loopback *net = purr_loopback_create(9943);
    PURR_REQUIRE(net);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    upload_probe wire = {.inner = purr_loopback_endpoint(net, 1)};
    const purr_transport srv_transport = {.self = &wire, .send = upload_probe_send, .receive = upload_probe_receive};
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &visibility_game, .transports = {srv_transport}}, 0);
    uint32_t sampled = 5;
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &visibility_game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = visibility_sample, .user = &sampled, .lead = 2}, 0);
    PURR_REQUIRE(server && client);
    double now = 0.0;
    bool injected = false;
    for (uint32_t step = 1; step <= 480; step++) {
        now = (double)step / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(client);
        if (!injected && step >= 180u && status.state == PURR_SESSION_CONNECTED && status.verified_tick > 10u && wire.tag) {
            injected = true;
            // 11 hostile MSG_CLIENT packets carrying malformed own_run payloads.
            for (uint32_t bad = 0; bad < 11u; bad++) {
                purr_writer w = {wire.inject, sizeof wire.inject, 0, false, false};
                purr_write_u16(&w, 0x5449u);
                purr_write_u8(&w, (uint8_t)(0x80u | 5u)); // Authenticated MSG_CLIENT
                purr_write_u64(&w, wire.tag);
                purr_write_u16(&w, 1u); // their_time
                purr_write_u16(&w, 0u); // echo
                purr_write_u8(&w, 1u);  // CLIENT_PKT_EXT (0 inputs)
                purr_write_u8(&w, (uint8_t)(1u | 2u | 32u)); // WANTS | HAS | REPAIR
                purr_write_varint(&w, bad == 10u ? UINT32_MAX : status.verified_tick); // frame_ack
                purr_write_u8(&w, 0u); // servers_read
                if (bad == 0u) purr_write_u8(&w, 0x82u); // Reserved bit 7 set
                else if (bad == 1u) purr_write_u8(&w, 11u); // groups_code > 10 (512 groups)
                else if (bad == 2u) { purr_write_u8(&w, (uint8_t)(2u | 0x40u)); purr_write_varint(&w, 0u); } // MULTI_TICK with past=0
                else if (bad == 3u) { purr_write_u8(&w, (uint8_t)(2u | 0x40u)); purr_write_varint(&w, 32u); } // past >= OWN_TICKS
                else if (bad == 4u) { purr_write_u8(&w, (uint8_t)(2u | 0x10u)); purr_write_varint(&w, 0u); } // HAS_JOURNALS with jmask=0
                else if (bad == 5u) { purr_write_u8(&w, (uint8_t)(2u | 0x10u)); purr_write_varint(&w, 2u); purr_write_u32(&w, 9u); } // jmask bit >= ticks
                else if (bad == 6u) { purr_write_u8(&w, (uint8_t)(2u | 0x10u)); purr_write_varint(&w, 1u); purr_write_u32(&w, 0u); } // zero digest
                else if (bad == 7u) { purr_write_u8(&w, (uint8_t)(2u | 0x20u)); purr_write_u8(&w, 0x02u); } // unused mask bit for 1 group
                else if (bad == 8u) { purr_write_u8(&w, (uint8_t)(5u | 0x20u)); purr_write_u8(&w, 0x01u); purr_write_u16(&w, 0u); } // zero sparse sum
                else if (bad == 9u) { purr_write_u8(&w, (uint8_t)(5u | 0x20u)); purr_write_u8(&w, 0xFFu); purr_write_u16(&w, 7u); } // truncated sparse sums
                else purr_write_u8(&w, 0u); // OWN_NONE with UINT32_MAX frame_ack
                wire.inject_size = w.size;
                purr_server_update(server, now);
            }
        }
    }
    const purr_client_status status = purr_client_status_of(client);
    PURR_CHECK(injected && wire.assets_seen == 0u);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.repairs >= 5u && status.resyncs == 0u && status.world_resends == 0u);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    visibility_continuous = false;
}
