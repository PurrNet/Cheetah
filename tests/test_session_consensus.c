#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr/sha256.h"
#include "purr_test.h"

// Two ordinary sessions, each with a different sample stream. Only closed
// records reach the other player. Four slots exercise a larger game than
// the two-seat local room, including a distinct unowned input slot.
typedef struct room_world {
    uint32_t tick, seed, active, numbered;
    uint32_t inputs[9], sequence[8], score;
} room_world;

static uint32_t room_rate = 60; // What a room's start is given, over 1

static void room_start(void *world, float dt, const void *start, uint32_t seed)
{
    PURR_CHECK(dt == 1.0f / (float)room_rate && !start);
    *(room_world *)world = (room_world){.seed = seed};
}

static void room_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    room_world *w = world;
    w->score += w->inputs[0] + 2u * w->inputs[1];
    w->tick++;
}

static void room_copy(void *to, const void *from)
{
    *(room_world *)to = *(const room_world *)from;
}

static uint64_t room_hash(const void *world)
{
    const room_world *w = world;
    return (uint64_t)w->seed << 56 | (uint64_t)w->active << 48 | (uint64_t)w->tick << 32 | w->score;
}

static bool room_finished(const void *world)
{
    return ((const room_world *)world)->score >= 30;
}

static void room_events(void *world, const purr_jobs *jobs, purr_event_log *events)
{
    room_tick(world, jobs);
    if (!room_finished(world)) return;
    purr_heard *event = purr_event_log_push(events, sizeof *event, 1);
    event->wants = PURR_HEARD_VERIFIED;
    event->handlers = 1;
    event->tick = ((room_world *)world)->tick - 1u;
    event->same = room_hash(world);
}

static void room_numbered(void *world, purr_player_id player, uint32_t number)
{
    PURR_REQUIRE(player.id >= 1u && player.id <= 8u && number == player.id);
    ((room_world *)world)->numbered |= 1u << (number - 1u);
}

static void room_joined(void *world, purr_player_id player)
{
    room_world *w = world;
    const uint32_t bit = 1u << purr_player_index(player);
    PURR_CHECK((w->numbered & bit) && !(w->active & bit));
    w->active |= bit;
}

static void room_left(void *world, purr_player_id player)
{
    room_world *w = world;
    const uint32_t slot = (uint32_t)purr_player_index(player);
    w->active &= ~(1u << slot);
    w->inputs[slot] = 0;
}

static void room_input(void *world, purr_player_id player, const void *input)
{
    ((room_world *)world)->inputs[purr_player_index(player)] = *(const uint8_t *)input;
}

static bool room_predict(void *world, const purr_player_set *keep)
{
    PURR_CHECK(purr_players_has(keep, 4) && !((room_world *)world)->inputs[4]);
    return false;
}

static void room_get(const void *world, uint32_t slot, void *input)
{
    *(uint8_t *)input = (uint8_t)((const room_world *)world)->inputs[slot];
}

static bool room_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (n != 1 || *bytes > 10) return false;
    *(uint8_t *)input = *bytes;
    return true;
}

static uint32_t room_write(const void *input, uint8_t *out, uint32_t capacity)
{
    if (!capacity) return 0;
    *out = *(const uint8_t *)input;
    return 1;
}

static bool room_command_valid(const uint8_t *bytes, uint32_t n, uint32_t *channel)
{
    if (channel) *channel = 0;
    return n && *bytes < 10;
}

static uint32_t room_sequence(const void *world, purr_player_id player, uint32_t channel)
{
    PURR_CHECK(!channel);
    return ((const room_world *)world)->sequence[purr_player_index(player)];
}

static bool room_command(void *world, purr_player_id player, uint32_t channel, uint32_t sequence,
                         const uint8_t *bytes, uint32_t n)
{
    room_world *w = world;
    if (n != 1 || sequence != room_sequence(world, player, channel) + 1u || !room_command_valid(bytes, n, NULL)) return false;
    w->sequence[purr_player_index(player)]++;
    w->score += *bytes;
    return true;
}

static const uint8_t room_build[32] = {0x51, 0x11, [31] = 0xA4};
static const purr_game room_game = {
    .simulation = room_build, .pure_start = true, .max_players = 4,
    .world_size = sizeof(room_world), .start = room_start, .tick = room_tick,
    .tick_events = room_events, .hears_match_events = true,
    .hash_world = room_hash, .copy_world = room_copy, .uses_finish = true, .ended = room_finished,
    .player_numbered = room_numbered, .player_joined = room_joined, .player_left = room_left,
    .input_size = 1, .max_input_bytes = 1, .set_input = room_input, .read_input = room_read,
    .write_input = room_write, .world_input = room_get, .predict_inputs = room_predict,
    .let_go_inputs = room_predict, .check_command = room_command_valid,
    .command_sequence = room_sequence, .command = room_command,
};

typedef struct room_record {
    uint8_t bytes[32];
    uint32_t size;
} room_record;

enum { ROOM_PAGE = 256 * 1024, ROOM_MAX_WORLD = 8 * 1024 * 1024 };

typedef struct room_link {
    purr_session *s;
    const uint8_t *packet;
    uint32_t size;
    const room_record *batch;
    uint32_t queued, samples;
    uint8_t sample;
    uint32_t hellos, inputs, commands, reports, changes, closes, farewells;
    uint64_t active, rejoined, before; // The last note of who's in the match, and who was in the one before it
    uint32_t first_report, first_input, old_commands;
    uint32_t limit, pulls, cursor;
    uint32_t next, target; // The relay's side of them: the only cursor it answers, and the ticks it said there are
    uint32_t readies, opening_count;
    uint8_t opening[6];
    bool tap;
    uint8_t *upload;
    uint32_t boundary, capacity, offset, parts, declines, page_requests;
    uint64_t hash;
    uint32_t claims, claim_tick; // The world it came back with (0x1a)
    uint64_t claim_hash;
    uint8_t claim_chain[32];
} room_link;

static void room_sample(void *user, uint32_t tick, void *input)
{
    PURR_CHECK(tick < ((room_link *)user)->limit);
    room_link *link = user;
    link->samples++;
    *(uint8_t *)input = link->tap ? (uint8_t)(link->samples == 1) : link->sample;
}

static void room_send(void *self, purr_address to, const void *data, uint32_t size)
{
    room_link *link = self;
    PURR_REQUIRE(!link->closes && purr_address_equal(to, purr_loopback_address(1)));
    purr_reader r = {data, size, 0, false};
    uint8_t kind = purr_read_u8(&r);
    if (!link->hellos) {
        PURR_REQUIRE(kind == 1 && size == 33 && !memcmp(r.data + 1, room_build, 32));
        link->hellos++;
        return;
    }
    if (kind == 2) {
        PURR_CHECK(size == 17);
        link->before = link->active;
        link->active = purr_read_u64(&r);
        link->rejoined = purr_read_u64(&r);
        PURR_CHECK(!(link->rejoined & ~link->active));
        link->changes++;
    } else if (kind == 0x10) {
        PURR_CHECK(purr_read_u32(&r) == link->first_input + link->inputs);
        PURR_CHECK(purr_read_u8(&r) == link->sample);
        link->inputs++;
    } else if (kind == 0x11) {
        link->commands++;
        PURR_CHECK(purr_read_u32(&r) == link->old_commands + link->commands);
        PURR_CHECK(purr_read_u8(&r) == 3);
    } else if (kind == 0x14) {
        PURR_CHECK(purr_read_u32(&r) == link->boundary);
        const uint32_t total = purr_read_u32(&r), offset = purr_read_u32(&r);
        if (!total) {
            PURR_CHECK(!offset);
            link->declines++;
        } else {
            PURR_REQUIRE(link->upload && total == link->capacity && offset == link->offset && offset < total);
            const uint32_t count = total - offset < 1024u ? total - offset : 1024u;
            const uint8_t *chunk = purr_read_bytes(&r, count);
            PURR_REQUIRE(chunk);
            memcpy(link->upload + offset, chunk, count);
            link->offset += count;
            link->parts++;
        }
    } else if (kind == 0x15) {
        link->cursor = purr_read_u32(&r);
        if (!link->cursor) link->next = 0; // It takes none of the world it was sent
        PURR_CHECK(link->cursor == link->next); // Each page once and in order, or the relay doesn't answer
        link->next += link->target - link->next < 128u ? link->target - link->next : 128u;
        link->pulls++;
    } else if (kind == 0x18) {
        link->cursor = purr_read_u32(&r);
        link->readies++;
        uint32_t count = 0;
        if (size == 6) {
            PURR_CHECK(purr_read_u8(&r) == 0);
        } else while (r.at < size) {
            PURR_REQUIRE(count < sizeof link->opening && purr_read_u8(&r) == 1);
            const uint8_t sample = purr_read_u8(&r);
            if (link->readies > 1) PURR_CHECK(link->opening[count] == sample);
            link->opening[count++] = sample;
        }
        if (link->readies > 1) PURR_CHECK(link->opening_count == count);
        link->opening_count = count;
    } else if (kind == 0x19) {
        link->farewells++;
    } else if (kind == 0x1a) {
        PURR_REQUIRE(link->hellos == 1 && !link->claims && !link->pulls);
        link->claim_tick = purr_read_u32(&r);
        link->claim_hash = purr_read_u64(&r);
        const uint8_t *chain = purr_read_bytes(&r, 32);
        PURR_REQUIRE(chain);
        memcpy(link->claim_chain, chain, 32);
        link->claims++;
    } else if (kind == 0x16) {
        link->page_requests++;
        PURR_CHECK(purr_read_u32(&r) == link->boundary);
        PURR_CHECK(purr_read_u32(&r) == link->page_requests * ROOM_PAGE);
    } else {
        PURR_REQUIRE(kind == 0x13 && link->active);
        PURR_CHECK(purr_read_u32(&r) == link->first_report + link->reports);
        link->hash = purr_read_u64(&r);
        link->reports++;
    }
    PURR_CHECK(!r.failed && r.at == size);
}

static uint32_t room_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    room_link *link = self;
    if (!link->size && link->queued) {
        link->packet = link->batch->bytes;
        link->size = link->batch->size;
        link->queued--;
        link->batch++;
    }
    const uint32_t size = link->size;
    if (!size || size > capacity) return 0;
    *from = purr_loopback_address(1);
    memcpy(data, link->packet, size);
    link->size = 0;
    const uint8_t *m = data;
    if (size >= 56u && m[0] == 0x80 && m[1] == 3) {
        memcpy(&link->target, m + 16, 4);
        memcpy(&link->next, m + 52, 4);
    } else if (size == 38u && m[0] == 0x87) { // Whose page comes unasked
        memcpy(&link->target, m + 1, 4);
        link->next += link->target - link->next < 128u ? link->target - link->next : 128u;
    }
    return size;
}

static void room_close(void *self)
{
    ((room_link *)self)->closes++;
}

static void room_open(room_link *link, const purr_game *game)
{
    *link = (room_link){.sample = 10, .limit = 600};
    link->s = purr_session_create(&(purr_session_desc){.game = game, .sample = room_sample, .user = link});
    const purr_transport network = {.self = link, .send = room_send, .receive = room_receive,
                                    .close = room_close};
    purr_session_join_consensus(link->s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(link->s, 0);
}

static void room_deliver(room_link *link, double now, const uint8_t *bytes, uint32_t n)
{
    link->packet = bytes;
    link->size = n;
    purr_session_update(link->s, now);
    PURR_CHECK(!link->size);
}

static void room_welcome(room_link *link, uint8_t protocol, uint8_t slot)
{
    const uint8_t welcome[20] = {0x80, protocol, 2, slot, 87, 0, 0, 0, 0x58, 2, 0, 0, 60};
    room_deliver(link, 0.1, welcome, sizeof welcome);
    const purr_session_status status = purr_session_status_of(link->s);
    PURR_CHECK(!status.server && !status.open && status.client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status.client.player.id == slot + 1u);
}

// A page that stood still wakes before its browser hands over what the room sent meanwhile: it is in the room still.
// The room's silence from then on ends it as always
PURR_TEST(consensus_session_time_a_machine_stood_still_is_not_the_rooms_silence)
{
    room_link link;
    room_open(&link, &room_game);
    room_welcome(&link, 1, 0);
    purr_session_update(link.s, 60);
    PURR_CHECK(!link.closes && purr_session_status_of(link.s).client.state == PURR_SESSION_CONNECTED);
    for (double now = 60.1; now < 63.0; now += 0.1) purr_session_update(link.s, now);
    PURR_CHECK(!link.closes);
    for (double now = 63.0; now < 66.0; now += 0.1) purr_session_update(link.s, now);
    const purr_client_status gone = purr_session_status_of(link.s).client;
    PURR_CHECK(link.closes == 1 && gone.reason == PURR_DISCONNECT_TIMED_OUT);
    PURR_CHECK(strcmp(gone.message, "Lost the connection to the room. Join the same room to take your place in it again.") == 0);
    purr_session_destroy(link.s);
}

// Only a player who goes on purpose says farewell: one byte, before the
// close. The room waits for a lost network or a backgrounded phone.
PURR_TEST(consensus_session_waits_for_a_silent_room_as_long_as_the_timeout_says)
{
    room_link link;
    room_open(&link, &room_game);
    room_welcome(&link, 1, 0);
    purr_session_set_timeout(link.s, 9u);
    for (double now = 0.0; now < 8.5; now += 0.1) purr_session_update(link.s, now);
    PURR_CHECK(!link.closes && purr_session_status_of(link.s).client.state == PURR_SESSION_CONNECTED);
    for (double now = 8.5; now < 10.0; now += 0.1) purr_session_update(link.s, now);
    PURR_CHECK(link.closes == 1 && purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_TIMED_OUT);
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_says_farewell_only_when_its_player_goes_on_purpose)
{
    for (uint32_t way = 0; way < 6; way++) {
        room_link link;
        room_open(&link, &room_game);
        if (way != 5) room_welcome(&link, 1, 0);
        if (way == 0) purr_session_leave(link.s);
        if (way == 1) purr_session_fail(link.s, PURR_DISCONNECT_LEFT);
        if (way == 2) purr_session_fail(link.s, PURR_DISCONNECT_FAILED);
        if (way == 3) purr_session_room_lost(link.s, "");
        if (way == 4) {
            purr_session_away(link.s);
            purr_session_leave(link.s);
        }
        PURR_CHECK(link.closes == (way < 5 ? 1u : 0u) && link.farewells == (way < 2 ? 1u : 0u));
        purr_session_destroy(link.s); // Still joining, in the last case: the stop is the player's too.
        PURR_CHECK(link.closes == 1 && link.farewells == (way < 2 || way == 5 ? 1u : 0u));
    }
}

// A build of another simulation waits until everyone in the room has it (test_consensus_rebuild.c). Forced on a match that
// goes on it ends it with its reason, and one that ended takes it with nothing said twice.
PURR_TEST(consensus_session_takes_no_other_build_until_its_player_left)
{
    static const uint8_t another[32] = {0x51, 0x12, [31] = 0xA4};
    purr_game next = room_game;
    next.simulation = another;
    next.hash++;
    for (uint32_t way = 0; way < 3; way++) {
        room_link link;
        room_open(&link, &room_game);
        PURR_CHECK(purr_session_hostless(link.s) && !purr_session_can_reload(link.s));
        room_welcome(&link, 1, 0);
        PURR_CHECK(purr_session_hostless(link.s) && !purr_session_can_reload(link.s));
        purr_session_event event;
        while (purr_session_next_event(link.s, &event)) {}
        if (way == 0) purr_session_leave(link.s);
        if (way == 1) purr_session_room_lost(link.s, "");
        PURR_CHECK(purr_session_hostless(link.s) == (way == 2) && purr_session_can_reload(link.s) == (way != 2));
        purr_session_set_game(link.s, &next);
        PURR_CHECK(purr_session_game(link.s) == &next && !purr_session_hostless(link.s));
        PURR_REQUIRE(purr_session_next_event(link.s, &event));
        PURR_CHECK(event.kind == PURR_SESSION_DISCONNECTED_EVENT);
        PURR_CHECK(event.reason == (way ? PURR_DISCONNECT_FAILED : PURR_DISCONNECT_LEFT));
        PURR_CHECK(!purr_session_next_event(link.s, &event) && link.closes == 1);
        purr_session_destroy(link.s);
    }
}

PURR_TEST(consensus_session_applies_closed_ticks_and_keeps_playing_when_creator_leaves)
{
    room_link creator, peer;
    room_open(&creator, &room_game);
    room_open(&peer, &room_game);
    PURR_REQUIRE(creator.hellos == 1 && peer.hellos == 1);
    purr_event_log *creator_events = purr_session_events(creator.s);
    purr_event_log *peer_events = purr_session_events(peer.s);
    peer.sample = 2;
    room_welcome(&creator, 1, 0);
    room_welcome(&peer, 1, 1);
    purr_session_end(creator.s);
    purr_session_end(peer.s);
    PURR_CHECK(!creator.closes && !peer.closes && creator.inputs && peer.inputs);
    PURR_CHECK(room_finished(purr_session_world(creator.s)) && !creator_events->count && !creator.farewells);
    // The creator predicted a finish. Correct it using the closed input,
    // then accept a malformed input as late and hold the last good one.
    const uint8_t first[] = {0x82, 0, 2, 0, 0, 0, 1, 0, 1, 1, 1, 2, 0};
    room_deliver(&creator, 0.25, first, sizeof first);
    room_deliver(&peer, 0.25, first, sizeof first);
    room_world expected = {.seed = 87, .tick = 1, .active = 3, .score = 5};
    PURR_CHECK(creator.reports == 1 && peer.reports == 1 && creator.hash == room_hash(&expected));
    PURR_CHECK(creator.hash == peer.hash && peer.active == 3 && peer.changes == 1);
    PURR_CHECK(purr_session_send_command(peer.s, (const uint8_t[]){3}, 1));
    purr_session_update(peer.s, 0.251);
    PURR_CHECK(peer.commands == 1);
    const uint8_t next[] = {0x82, 1, 0, 2, 1, 255, 3, 0, 1, 1, 255, 0, 2, 1, 4, 1, 1, 1, 3};
    room_deliver(&creator, 0.267, next, sizeof next);
    room_deliver(&peer, 0.267, next, sizeof next);
    expected.tick = 2;
    expected.score = 17;
    PURR_CHECK(creator.hash == room_hash(&expected) && peer.hash == creator.hash && peer.commands == 1);
    PURR_CHECK(!creator_events->count && !peer_events->count);
    purr_session_leave(creator.s);
    PURR_CHECK(creator.closes == 1 && !peer.closes && creator.farewells == 1);
    purr_session_destroy(creator.s);
    PURR_CHECK(creator.farewells == 1);
    for (uint8_t i = 2; i < 6; i++) {
        const uint8_t left[] = {0x82, i, 1, 1, 0, 2, 0}, same[] = {0x82, i, 0, 0, 1, 2, 0};
        room_deliver(&peer, 0.25 + i / 60.0, i == 2 ? left : same, sizeof same);
        expected.active = 2;
        expected.tick++;
        expected.score += 4;
        PURR_CHECK(peer.reports == i + 1u && peer.hash == room_hash(&expected));
        PURR_CHECK(peer_events->count == (i == 5 ? 1u : 0u));
        PURR_CHECK(peer.farewells == (i == 5 ? 1u : 0u) && !peer.closes);
    }
    uint32_t at = 0;
    const purr_heard *event = purr_event_log_next(peer_events, &at);
    PURR_CHECK(event && event->as == PURR_HEARD_VERIFIED && event->tick == 5 && event->same == peer.hash);
    const purr_view_worlds view = purr_session_view(peer.s);
    PURR_REQUIRE(view.verified && view.current);
    PURR_CHECK(room_hash(view.verified) == peer.hash && room_hash(view.current) == peer.hash);
    PURR_CHECK(peer.active == 2 && peer.changes == 2);
    purr_session_update(peer.s, 0.4);
    PURR_CHECK(peer.closes == 1 && purr_session_status_of(peer.s).client.reason == PURR_DISCONNECT_ENDED);
    purr_session_destroy(peer.s);
    PURR_CHECK(peer.farewells == 1); // The relay cannot see the game's verified finish.
}

// Generated games with no input may still have a one-byte wire encoding.
// Check both forms, including delayed playback at the last tick.
static void room_full_match(bool encoded, bool corrupt)
{
    purr_game game = room_game;
    game.input_size = 0;
    game.tick_rate = 60;
    game.uses_finish = false;
    game.ended = NULL;
    if (!encoded) {
        game.prediction = PURR_PREDICTION_DELAY;
        game.max_input_bytes = 0;
        game.set_input = NULL;
        game.write_input = NULL;
        game.read_input = NULL;
    }
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    room_welcome(&link, 2, 0);
    purr_sha256 digest;
    purr_sha256_init(&digest);
    for (uint32_t t = 0; t < 600; t++) {
        uint8_t bytes[24];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, t);
        purr_write_u8(&w, t ? 0 : 2);
        if (!t) purr_write_bytes(&w, (const uint8_t[]){0, 0, 0, 1}, 4);
        purr_write_u8(&w, encoded ? 0 : 3);
        if (encoded) purr_write_bytes(&w, (const uint8_t[]){1, 0, 1, 0}, 4);
        purr_write_u8(&w, 0);
        purr_sha256_add(&digest, bytes + 1, w.size - 1);
        room_deliver(&link, 0.25 + t / 60.0, bytes, w.size);
        PURR_REQUIRE(!link.closes);
    }
    uint8_t end[33] = {0x83};
    purr_sha256_end(&digest, end + 1);
    if (corrupt) end[32] ^= 1;
    room_deliver(&link, 10.25, end, sizeof end);
    if (corrupt) {
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(status.reason == PURR_DISCONNECT_FAILED && strstr(status.message, "digest"));
    } else {
        for (uint32_t i = 1; i < 60 && link.reports < 600; i++)
            purr_session_update(link.s, 10.25 + i / 60.0);
        PURR_CHECK(link.reports == 600 && link.inputs == (encoded ? 600u : 0u));
        PURR_CHECK(link.hash == room_hash(&(room_world){.seed = 87, .tick = 600, .active = 3}));
        const purr_view_worlds view = purr_session_view(link.s);
        PURR_CHECK(view.verified_tick == 600 && view.verified && room_hash(view.verified) == link.hash);
        purr_session_update(link.s, 11.25);
        PURR_CHECK(purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_ENDED);
    }
    PURR_CHECK(link.closes == 1 && link.changes == 1);
    purr_session_destroy(link.s);
    PURR_CHECK(!link.farewells); // The relay itself closed the room at its tick limit.
}

PURR_TEST(consensus_session_checks_digest_and_presents_tick_600_with_or_without_input)
{
    room_full_match(true, false);
    room_full_match(false, false);
    room_full_match(true, true);
}

static double room_at, room_takes; // The machine's clock, and the seconds each tick takes of it

static void room_long_tick(void *world, const purr_jobs *jobs)
{
    room_tick(world, jobs);
    room_at += room_takes;
}

static uint64_t room_long_clock(void) { return (uint64_t)(room_at * 1e9); }

// (It gives up on inputs that would come too late, so there are ticks it sends none of)
static void room_long_send(void *self, purr_address to, const void *data, uint32_t size)
{
    if (*(const uint8_t *)data != 0x10) room_send(self, to, data, size);
}

// A machine too slow for its match still has seconds of it to run when the room is done, which says nothing after its seal
PURR_TEST(consensus_session_plays_out_a_match_its_room_ended)
{
    purr_game game = room_game;
    game.tick = room_long_tick;
    game.tick_events = NULL;
    game.hears_match_events = false;
    game.uses_finish = false;
    game.ended = NULL;
    room_link link = {.sample = 0, .limit = 600};
    link.s = purr_session_create(&(purr_session_desc){.game = &game, .sample = room_sample, .user = &link, .now_ns = room_long_clock});
    purr_session_join_consensus(link.s, (purr_transport){.self = &link, .send = room_long_send, .receive = room_receive,
                                                         .close = room_close}, purr_loopback_address(1), NULL, 0);
    room_at = room_takes = 0.0;
    purr_session_update(link.s, 0);
    room_welcome(&link, 2, 0);
    static room_record rows[600];
    uint8_t seal[33] = {0x83};
    purr_sha256 digest;
    purr_sha256_init(&digest);
    for (uint32_t t = 0; t < 600; t++) {
        purr_writer w = {rows[t].bytes, sizeof rows[t].bytes, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, t);
        purr_write_u8(&w, t ? 0 : 2);
        if (!t) purr_write_bytes(&w, (const uint8_t[]){0, 0, 0, 1}, 4);
        purr_write_bytes(&w, (const uint8_t[]){0, 1, 0, 1, 0, 0}, 6);
        rows[t].size = w.size;
        purr_sha256_add(&digest, rows[t].bytes + 1, w.size - 1);
    }
    purr_sha256_end(&digest, seal + 1);
    room_takes = 2.5 / 60.0;
    link.batch = rows;
    uint32_t closed = 0;
    double sealed = 0.0;
    for (double now = 0.25; now < 120.0 && !link.closes; now = room_at > now + 1.0 / 60.0 ? room_at : now + 1.0 / 60.0) {
        const uint32_t due = now < 10.25 ? (uint32_t)((now - 0.25) * 60.0) : 600u;
        link.queued += due - closed;
        closed = due;
        if (closed == 600u && !link.queued && !link.size && sealed == 0.0) {
            link.packet = seal;
            link.size = sizeof seal;
            sealed = now;
        }
        room_at = now;
        purr_session_update(link.s, now);
    }
    PURR_CHECK(link.reports == 600u && link.hash == room_hash(&(room_world){.seed = 87, .tick = 600, .active = 3}));
    PURR_CHECK(room_at - sealed > 6.0 && purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_ENDED);
    purr_session_destroy(link.s);
    room_takes = 0.0;
}

PURR_TEST(consensus_session_checks_repeated_samples_without_a_world_input_reader)
{
    purr_game game = room_game;
    game.world_input = NULL;
    room_link link;
    room_open(&link, &game);
    room_welcome(&link, 1, 0);
    // Both samples disagree with our local prediction. The second sample
    // matches the previous closed input, so it needs no new input bytes.
    const uint8_t first[] = {0x82, 0, 2, 0, 0, 0, 1, 0, 1, 1, 1, 2, 0};
    const uint8_t second[] = {0x82, 1, 0, 0, 1, 1, 1, 2, 0};
    room_deliver(&link, 0.25, first, sizeof first);
    room_deliver(&link, 0.267, second, sizeof second);
    PURR_CHECK(link.hash == room_hash(&(room_world){.seed = 87, .tick = 2, .active = 3, .score = 10}));
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_rejects_bad_envelopes_and_unsupported_games)
{
    room_link link;
    purr_game settings = room_game;
    settings.tick_rate = 121;
    room_open(&link, &settings);
    PURR_CHECK(!link.hellos && link.closes == 1);
    PURR_CHECK(strstr(purr_session_status_of(link.s).client.message, "120 ticks a second"));
    purr_session_destroy(link.s);
    settings.tick_rate = 60;
    settings.max_players = 1;
    room_open(&link, &settings);
    PURR_CHECK(!link.hellos && link.closes == 1);
    PURR_CHECK(strstr(purr_session_status_of(link.s).client.message, "Increase the player limit"));
    purr_session_destroy(link.s);
    // A room has 64 seats: a game for more is refused, not given 64 and left to find out
    settings.max_players = 65;
    room_open(&link, &settings);
    PURR_CHECK(!link.hellos && link.closes == 1);
    PURR_CHECK(strstr(purr_session_status_of(link.s).client.message, "up to 64 players"));
    purr_session_destroy(link.s);
    purr_game too_big = room_game;
    too_big.max_input_bytes = 255;
    room_open(&link, &too_big);
    PURR_CHECK(!link.hellos && link.closes == 1);
    PURR_CHECK(strstr(purr_session_status_of(link.s).client.message, "254 bytes"));
    purr_session_destroy(link.s);
    const uint8_t wrong[20] = {0x80, 3, 2, 0, 87, 0, 0, 0, 0x58, 2, 0, 0, 60};
    room_open(&link, &room_game);
    purr_session_update(link.s, 60);
    PURR_CHECK(link.hellos == 1 && !link.closes && !link.inputs);
    room_deliver(&link, 61, wrong, sizeof wrong);
    PURR_CHECK(link.closes == 1 && purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_FAILED);
    purr_session_destroy(link.s);
    room_open(&link, &room_game);
    room_welcome(&link, 1, 0);
    const uint8_t first[] = {0x82, 0, 2, 0, 0, 0, 1, 3, 0};
    room_deliver(&link, 0.25, first, sizeof first);
    room_deliver(&link, 0.26, first, sizeof first);
    PURR_CHECK(link.reports == 1 && link.closes == 1);
    PURR_CHECK(purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_FAILED);
    purr_session_destroy(link.s);
    room_open(&link, &room_game);
    room_welcome(&link, 1, 1);
    PURR_CHECK(!purr_session_send_command(link.s, (const uint8_t[65]){3}, 65));
    purr_session_update(link.s, 0.15);
    PURR_CHECK(!link.commands && link.closes == 1);
    PURR_CHECK(strstr(purr_session_status_of(link.s).client.message, "64 bytes"));
    purr_session_destroy(link.s);
}

static bool room_unloaded(const void *world)
{
    return ((const room_world *)world)->tick >= 2;
}

static void room_prefix(uint8_t welcome[52], uint8_t slot, uint32_t count, purr_sha256 digest)
{
    memcpy(welcome, (const uint8_t[20]){0x80, 2, 2, slot, 87, 0, 0, 0, 0x58, 2, 0, 0, 60}, 20);
    welcome[16] = (uint8_t)count;
    welcome[17] = (uint8_t)(count >> 8);
    purr_sha256_end(&digest, welcome + 20);
}

// The creator plays alone, then the second seat joins. Both leave, with
// several empty decisions before either returns. A later leave and rejoin
// happen within a single tick, without changing the active mask.
static room_record room_decision(uint32_t tick, uint32_t history, purr_sha256 *digest)
{
    room_record record;
    purr_writer w = {record.bytes, sizeof record.bytes, 0, false, false};
    purr_write_u8(&w, tick < history ? 0x81 : 0x82);
    purr_write_varint(&w, tick);
    switch (tick) {
    case 0:   purr_write_bytes(&w, (const uint8_t[]){1, 0, 0, 0, 1, 1, 1, 0, 1, 1, 3}, 11); break;
    // One bad command still consumes its position in the relay stream.
    case 80:  purr_write_bytes(&w, (const uint8_t[]){0, 1, 2, 0, 2, 1, 255, 0, 3, 1, 3}, 11); break;
    case 151: purr_write_bytes(&w, (const uint8_t[]){1, 0, 1, 3, 0}, 5); break;
    case 250: purr_write_bytes(&w, (const uint8_t[]){1, 1, 0, 2, 0}, 5); break;
    case 275: purr_write_bytes(&w, (const uint8_t[]){1, 1, 1, 0, 0}, 5); break;
    case 279: purr_write_bytes(&w, (const uint8_t[]){1, 0, 1, 2, 0}, 5); break;
    case 390: purr_write_bytes(&w, (const uint8_t[]){1, 0, 0, 3, 0}, 5); break;
    case 391: purr_write_bytes(&w, (const uint8_t[]){0, 3, 1, 0, 4, 1, 3}, 7); break;
    case 392: purr_write_bytes(&w, (const uint8_t[]){2, 1, 1, 0, 1, 3, 0}, 7); break;
    default: {
        const uint8_t late = tick < 151 ? 1 : tick < 250 ? 3 : tick < 275 ? 2 : tick < 279 ? 0 : tick < 390 ? 2 : 3;
        purr_write_bytes(&w, (const uint8_t[]){0, late, 0}, 3);
    }
    }
    PURR_CHECK(!w.overflow);
    record.size = w.size;
    purr_sha256_add(digest, record.bytes + 1, record.size - 1);
    return record;
}

static void room_hidden(const room_link *link)
{
    const purr_client_status status = purr_session_status_of(link->s).client;
    PURR_CHECK(status.state == (link->closes ? PURR_SESSION_OFFLINE : PURR_SESSION_CONNECTING));
    PURR_CHECK(!status.player.id && !status.verified_tick && !status.predicted_tick);
    PURR_CHECK(!purr_session_world(link->s) && !purr_session_view(link->s).verified);
    PURR_CHECK(!purr_session_events(link->s)->count && link->samples == link->opening_count && !link->inputs);
    PURR_CHECK(!link->commands && !link->reports && !link->changes);
    PURR_CHECK(!purr_session_send_command(link->s, (const uint8_t[]){3}, 1));
}

static void room_old_start(void *world, float dt, const void *start, uint32_t seed, purr_event_log *events)
{
    // Rebuilding an old start must never ask the game for presentation.
    (void)events;
    PURR_CHECK(false);
    room_start(world, dt, start, seed);
}

static void room_arrived(const void *world, const void *had, purr_event_log *events)
{
    const room_world *w = world;
    PURR_CHECK(!had && w->tick);
    purr_heard *event = purr_event_log_push(events, sizeof *event, 1);
    event->event = 2;
    event->wants = PURR_HEARD_VERIFIED;
    event->handlers = 1;
    event->same = w->tick;
}

static void room_restore(uint32_t history, uint8_t slot, uint32_t score, uint32_t rejoined, purr_prediction prediction)
{
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    game.start_events = room_old_start;
    game.hear_arrived = room_arrived;
    game.prediction = prediction;
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.first_input = history + 1;
    link.first_report = history;
    purr_event_log *events = purr_session_events(link.s);
    purr_sha256 digest;
    purr_sha256_init(&digest);
    room_record records[600];
    for (uint32_t t = 0; t < history; t++) records[t] = room_decision(t, history, &digest);
    uint8_t welcome[52];
    room_prefix(welcome, slot, history, digest);
    room_deliver(&link, 0.1, welcome, sizeof welcome);
    room_hidden(&link);
    link.batch = records;
    link.queued = history;
    for (uint32_t i = 1; link.queued && i < 10; i++) {
        const uint32_t before = link.queued;
        purr_session_update(link.s, 0.1 + i / 60.0);
        PURR_REQUIRE(!link.closes && link.queued < before && before - link.queued <= 128);
        room_hidden(&link);
    }
    PURR_REQUIRE(!link.queued);
    const room_record first = room_decision(history, history, &digest);
    room_deliver(&link, 0.3, first.bytes, first.size);
    const purr_client_status status = purr_session_status_of(link.s).client;
    PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED && status.player.id == slot + 1u);
    const purr_view_worlds initial = purr_session_view(link.s);
    PURR_CHECK(status.verified_tick == history + 1 && initial.verified_tick == history + 1);
    PURR_CHECK(initial.verified && !initial.verified_previous && room_hash(initial.verified) == link.hash);
    PURR_CHECK(!initial.previous || ((const room_world *)initial.previous)->tick > history);
    PURR_CHECK(link.reports == 1 && link.changes == 1 && link.active == 3 && link.rejoined == rejoined);
    PURR_CHECK(link.hash == room_hash(&(room_world){.seed = 87, .tick = history + 1, .active = 3, .score = score}));
    uint32_t at = 0;
    const purr_heard *shown = purr_event_log_next(events, &at);
    const purr_heard *event = purr_event_log_next(events, &at);
    PURR_CHECK(shown && shown->event == 2 && shown->tick == history && shown->same == history);
    PURR_CHECK(events->count == 2 && event && event->as == PURR_HEARD_VERIFIED && event->tick == history);
    if (slot == 0) {
        link.old_commands = 3;
        PURR_CHECK(purr_session_send_command(link.s, (const uint8_t[]){3}, 1));
        purr_session_update(link.s, 0.301);
        PURR_CHECK(link.commands == 1);
        for (uint32_t t = history + 1; t < 600; t++) {
            const room_record live = room_decision(t, history, &digest);
            room_deliver(&link, 0.3 + (t - history) / 60.0, live.bytes, live.size);
            PURR_REQUIRE(!link.closes);
        }
        uint8_t end[33] = {0x83};
        purr_sha256_end(&digest, end + 1);
        room_deliver(&link, 0.3 + (600 - history) / 60.0, end, sizeof end);
        const purr_view_worlds view = purr_session_view(link.s);
        PURR_REQUIRE(view.verified_tick == 600 && view.verified);
        const room_world *world = view.verified;
        PURR_CHECK(world->score == 259 && world->sequence[0] == 3 && link.commands == 1);
        PURR_CHECK(link.changes == 2 && link.active == 3 && link.rejoined == 2);
        PURR_CHECK(link.reports == 600 - history && link.inputs == 599 - history);
        purr_session_update(link.s, 4.0);
        PURR_CHECK(link.closes == 1 && purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_ENDED);
    }
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_rebuilds_long_history_silently_then_resumes_live_commands_and_hashes)
{
    room_restore(151, 1, 158, 0, PURR_PREDICTION_DELAY);
    room_restore(390, 0, 256, 1, PURR_PREDICTION_ROLLBACK);
    room_restore(392, 1, 259, 2, PURR_PREDICTION_OWNED);
}

static uint32_t room_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (capacity >= sizeof(room_world)) memcpy(out, world, sizeof(room_world));
    return sizeof(room_world);
}

static bool room_unpack(void *world, const uint8_t *bytes, uint32_t n)
{
    if (n != sizeof(room_world)) return false;
    memcpy(world, bytes, n);
    return true;
}

static bool room_preparing(const void *world)
{
    const room_world *w = world;
    return w->tick == 1 && w->score < 7;
}

static void room_prepare(void *world, const purr_jobs *jobs, purr_event_log *per_player, purr_event_log *events)
{
    (void)jobs;
    (void)per_player;
    ((room_world *)world)->score++;
    // These are old preparation effects, even when the last historical tick
    // caused them. They must never reach the live tick's listeners.
    purr_heard *event = purr_event_log_push(events, sizeof *event, 1);
    event->wants = PURR_HEARD_VERIFIED;
    event->handlers = 1;
}

static bool room_finished_preparing(const void *world)
{
    return ((const room_world *)world)->score == 7;
}

static purr_entity room_ready_scene(const void *world, uint32_t ordinal)
{
    const room_world *w = world;
    PURR_CHECK(w->tick >= 2 && w->active == 3);
    return ordinal ? (purr_entity){0} : (purr_entity){75, 1};
}

static uint32_t room_ready_command(purr_entity scene, uint8_t *bytes, uint32_t capacity)
{
    PURR_CHECK(capacity && purr_entity_equal(scene, (purr_entity){75, 1}));
    if (!capacity) return 0;
    bytes[0] = 3;
    return 1;
}

static void room_wait_for_preparation(bool ends)
{
    purr_game game = room_game;
    if (ends) game.ended = room_finished_preparing;
    game.prediction = PURR_PREDICTION_DELAY;
    game.hear_arrived = room_arrived;
    game.pack_world = room_pack;
    game.unpack_world = room_unpack;
    game.prepare_pending = room_preparing;
    game.prepare = room_prepare;
    game.prepared_scene = room_ready_scene;
    game.prepared_command = room_ready_command;
    purr_sha256 digest;
    purr_sha256_init(&digest);
    const room_record batch[] = {room_decision(0, 1, &digest), {{0x82, 1, 1, 0, 1, 3, 0}, 7}};
    uint8_t welcome[52];
    room_prefix(welcome, 1, 1, digest);
    room_link link;
    room_open(&link, &game);
    link.first_report = 1;
    link.first_input = 2;
    link.sample = 0;
    link.batch = batch;
    link.queued = 2;
    purr_event_log *events = purr_session_events(link.s);
    room_deliver(&link, 0.1, welcome, sizeof welcome);
    room_hidden(&link);
    purr_session_update(link.s, 6.1); // The room waits on us, which is no silence of its
    room_hidden(&link);
    PURR_REQUIRE(!link.closes);
    purr_session_update(link.s, 6.2);
    if (ends) {
        PURR_CHECK(link.closes == 1 && purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_ENDED);
        room_hidden(&link);
        purr_session_destroy(link.s);
        return;
    }
    PURR_REQUIRE(!link.closes && !link.queued && link.changes == 1 && link.reports == 1);
    PURR_CHECK(link.hash == room_hash(&(room_world){.seed = 87, .tick = 2, .active = 3, .score = 8}));
    uint32_t at = 0;
    const purr_heard *shown = purr_event_log_next(events, &at);
    PURR_CHECK(events->count == 1 && shown && shown->event == 2 && shown->same == 1);
    // Readiness is an ordinary ordered command, once per prepared scene.
    purr_session_update(link.s, 6.21);
    purr_session_update(link.s, 6.22);
    PURR_CHECK(!link.closes && link.commands == 1);
    purr_session_destroy(link.s);
}

// A room closes the ticks a second it was opened with, whatever the game's own
PURR_TEST(consensus_session_runs_at_the_rate_its_room_was_opened_with)
{
    const uint32_t rates[] = {30, 60, 120};
    for (uint32_t i = 0; i < 3; i++) {
        for (uint8_t slot = 0; slot < 2; slot++) {
            room_link link = {.sample = 10, .limit = 600};
            // The one who opens it (its first seat) asked for its rate. Who joins wants another, the game's
            link.s = purr_session_create(&(purr_session_desc){.game = &room_game, .sample = room_sample, .user = &link,
                                                              .tick_rate = slot ? 0 : rates[i]});
            const purr_transport network = {.self = &link, .send = room_send, .receive = room_receive, .close = room_close};
            purr_session_join_consensus(link.s, network, purr_loopback_address(1), NULL, 0);
            purr_session_update(link.s, 0);
            const uint8_t welcome[20] = {0x80, 2, 2, slot, 87, 0, 0, 0, 0x58, 2, 0, 0, (uint8_t)rates[i]};
            room_rate = rates[i];
            room_deliver(&link, 0.1, welcome, sizeof welcome);
            room_rate = 60;
            PURR_CHECK(!link.closes && purr_session_status_of(link.s).client.state == PURR_SESSION_CONNECTED);
            purr_session_destroy(link.s);
        }
    }
    // A relay from before rooms had a rate opens it at 60 a second all the same: the one who asked for 30 is told
    room_link link = {.sample = 10, .limit = 600};
    link.s = purr_session_create(&(purr_session_desc){.game = &room_game, .sample = room_sample, .user = &link, .tick_rate = 30});
    const purr_transport network = {.self = &link, .send = room_send, .receive = room_receive, .close = room_close};
    purr_session_join_consensus(link.s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(link.s, 0);
    const uint8_t welcome[20] = {0x80, 2, 2, 0, 87, 0, 0, 0, 0x58, 2, 0, 0, 60};
    room_deliver(&link, 0.1, welcome, sizeof welcome);
    const purr_client_status status = purr_session_status_of(link.s).client;
    PURR_CHECK(link.closes == 1 && status.reason == PURR_DISCONNECT_FAILED);
    PURR_CHECK(strstr(status.message, "60 ticks a second and the game runs at 30"));
    purr_session_destroy(link.s);
    PURR_CHECK(strstr(purr_session_consensus_refusal(&room_game, 121), "120 ticks a second"));
    PURR_CHECK(!purr_session_consensus_refusal(&room_game, 120) && !purr_session_consensus_refusal(&room_game, 0));
}

// The adapter says how long the relay took to answer its hello, and the first inputs go that far ahead at once: a
// player whose round trip is longer than three ticks would have all of them come too late.
PURR_TEST(consensus_session_starts_as_far_ahead_as_the_round_trip_takes)
{
    const struct { uint32_t ms, rate, past; } trips[] = { // `past` three ticks, the least; 400 ms and two ticks at most
        {0, 60, 0}, {30, 60, 0}, {100, 60, 3}, {200, 60, 9}, {200, 30, 3}, {200, 120, 21}, {4000000000u, 60, 23},
    };
    for (uint32_t i = 0; i < sizeof trips / sizeof *trips; i++) {
        room_link link = {.sample = 10, .limit = 600, .first_input = trips[i].past};
        link.s = purr_session_create(&(purr_session_desc){.game = &room_game, .sample = room_sample, .user = &link,
                                                          .tick_rate = trips[i].rate});
        const purr_transport network = {.self = &link, .send = room_send, .receive = room_receive, .close = room_close};
        purr_session_join_consensus(link.s, network, purr_loopback_address(1), NULL, 0);
        purr_session_update(link.s, 0);
        const uint32_t ms = trips[i].ms;
        const uint8_t trip[5] = {PURR_CONSENSUS_TRIP, (uint8_t)ms, (uint8_t)(ms >> 8u), (uint8_t)(ms >> 16u), (uint8_t)(ms >> 24u)};
        room_deliver(&link, 0.05, trip, sizeof trip);
        const uint8_t welcome[20] = {0x80, 2, 2, 0, 87, 0, 0, 0, 0x58, 2, 0, 0, (uint8_t)trips[i].rate};
        room_rate = trips[i].rate;
        room_deliver(&link, 0.1, welcome, sizeof welcome);
        room_rate = 60;
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(!link.closes && status.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(link.inputs == 3); // For the ticks just before it: earlier ones have closed
        PURR_CHECK(status.ping_ms == (ms < 10000u ? ms : 10000u) && !status.inputs_late);
        room_deliver(&link, 0.11, trip, sizeof trip); // The adapter's word comes before the welcome: later it's a relay's
        PURR_CHECK(link.closes == 1);
        purr_session_destroy(link.s);
    }
    room_link link;
    room_open(&link, &room_game);
    room_deliver(&link, 0.05, (const uint8_t[]){PURR_CONSENSUS_TRIP, 1, 0, 0}, 4);
    PURR_CHECK(link.closes == 1);
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_prepares_in_private_before_the_first_live_tick)
{
    room_wait_for_preparation(false);
    room_wait_for_preparation(true);
}

static purr_consensus_record room_archive(const uint8_t *bytes, uint32_t size, uint32_t ticks, uint8_t digest[32])
{
    purr_sha256_of(bytes, size, digest);
    return (purr_consensus_record){.simulation = room_build, .digest = digest, .data = bytes,
        .size = size, .players = 3, .seed = 87, .ticks = ticks};
}

// No reports accompany the decisions. The first command is malformed,
// the second input for seat 0 is invalid (hold 3), and that seat leaves
// and rejoins in the winning tick. Two more decisions close afterwards.
static const uint8_t room_archive_decisions[] = {
    0, 2, 0, 0, 0, 2, 4, 1, 3, 2, 0, 1, 1, 255, 0, 2, 1, 4,
    1, 2, 1, 2, 0, 1, 0, 1, 255, 1, 2, 1, 0, 3, 1, 2,
    2, 2, 1, 0, 0, 0, 0, 1, 8, 1, 4, 0,
    3, 1, 1, 1, 1, 1, 0, 4, 1, 3,
    4, 1, 1, 0, 0, 0,
};

PURR_TEST(consensus_session_verifies_outcome_from_seed_and_stops_at_first_finish)
{
    uint8_t digest[32];
    purr_consensus_record record = room_archive(room_archive_decisions, sizeof room_archive_decisions, 5, digest);
    uint64_t hashes[5] = {0, 0, 0, 91, 92};
    uint32_t applied = 0;
    room_world world = {0};
    PURR_REQUIRE(purr_consensus_verify(&room_game, &record, &world, hashes, &applied));
    PURR_CHECK(applied == 3 && world.tick == 3 && world.score == 32 && room_finished(&world));
    PURR_CHECK(world.active == 3 && world.numbered == 7 && world.sequence[0] == 2);
    PURR_CHECK(hashes[0] == room_hash(&(room_world){.seed = 87, .tick = 1, .active = 5, .score = 7}));
    PURR_CHECK(hashes[1] == room_hash(&(room_world){.seed = 87, .tick = 2, .active = 3, .score = 16}));
    PURR_CHECK(hashes[2] == room_hash(&world) && hashes[3] == 91 && hashes[4] == 92);

    // The room's own rate, where it isn't the game's
    record.rate = room_rate = 30;
    world = (room_world){0};
    PURR_CHECK(purr_consensus_verify(&room_game, &record, &world, hashes, &applied) && applied == 3);
    record.rate = 0;
    room_rate = 60;

    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    world = (room_world){0};
    PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied));
    PURR_CHECK(applied == 5 && world.tick == 5 && world.score == 43 && !world.active && world.sequence[0] == 3);
    PURR_CHECK(hashes[4] == room_hash(&world));
}

typedef struct room_opening {
    int32_t scene;
    uint32_t size, by;
    uint8_t bytes[8];
} room_opening;

static uint32_t room_opener; // The seat that joined first, whose the opening is

static void room_open_start(void *world, float dt, const void *start, uint32_t seed)
{
    const room_opening *in = start;
    PURR_REQUIRE(in && in->scene == -1 && in->size == 4 && in->by == room_opener);
    PURR_REQUIRE(!memcmp(in->bytes, (const uint8_t[]){2, 0, 4, 9}, 4));
    room_start(world, dt, NULL, seed);
    ((room_world *)world)->score = 100;
}

// What the room's creator opened it with is in the first tick, from whoever joined first in it (any seat, in a match with
// a pass for each player): the start's and no command's. From another seat, or later, it's nothing, and the game's own
// commands count without it.
PURR_TEST(consensus_session_starts_with_the_opening_its_first_tick_has)
{
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    game.start = room_open_start;
    game.start_size = sizeof(room_opening);
    game.start_opening = offsetof(room_opening, size);
    game.opening_bytes = 8;
    for (uint8_t by = 0; by < 2; by++) {
        const uint8_t other = 1 - by;
        const uint8_t decisions[] = {
            0, 2, 0, by, 0, other, 0, 1, 3, 1, 2, 3, by, 1, 4, 255, 255, 4, 9, other, 1, 3, 255, 255, 8, by, 2, 1, 5,
            1, 0, 3, 1, by, 3, 3, 255, 255, 6,
        };
        uint8_t digest[32];
        const purr_consensus_record record = room_archive(decisions, sizeof decisions, 2, digest);
        uint64_t hashes[2];
        uint32_t applied = 0;
        room_world world = {0};
        room_opener = by;
        PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied));
        PURR_CHECK(applied == 2 && world.sequence[by] == 1 && !world.sequence[other]);
        PURR_CHECK(hashes[0] == room_hash(&(room_world){.seed = 87, .tick = 1, .active = 3, .score = 112}));
        PURR_CHECK(hashes[1] == room_hash(&(room_world){.seed = 87, .tick = 2, .active = 3, .score = 119}));
    }
}

PURR_TEST(consensus_session_playback_exposes_only_applied_worlds_and_requires_the_tail)
{
    uint8_t bytes[sizeof room_archive_decisions], digest[32];
    memcpy(bytes, room_archive_decisions, sizeof bytes);
    for (int bad = 0; bad <= 1; ++bad) {
        if (bad) bytes[sizeof bytes - 1] = 1; // Missing command after the winning tick.
        purr_consensus_record record = room_archive(bytes, sizeof bytes, 5, digest);
        room_world world = {0};
        purr_consensus_playback play;
        PURR_REQUIRE(purr_consensus_playback_open(&play, &room_game, &record, &world));
        uint64_t hash;
        for (uint32_t t = 0; t < 3; t++) {
            PURR_REQUIRE(purr_consensus_playback_next(&play, &hash) == 1);
            PURR_CHECK(hash == room_hash(&world) && world.tick == t + 1);
            PURR_CHECK(play.active == (t ? 3 : 5) && play.rejoined == (t == 2 ? 1 : 0));
        }
        PURR_CHECK(purr_consensus_playback_next(&play, &hash) == (bad ? -1 : 0));
        PURR_CHECK(world.tick == 3 && world.score == 32);
        if (bad) PURR_CHECK(purr_consensus_playback_next(&play, &hash) == -1);
        else PURR_CHECK(play.finished);
        purr_consensus_playback_close(&play);
    }
}

static bool room_ends_at_start(const void *world)
{
    return ((const room_world *)world)->tick == 0;
}

PURR_TEST(consensus_session_verifier_handles_start_and_preparation_finishes)
{
    const uint8_t bytes[] = {0, 1, 0, 0, 0, 1, 5, 0, 1, 0, 1, 0};
    uint8_t digest[32];
    purr_consensus_record record = room_archive(bytes, sizeof bytes, 2, digest);
    purr_game game = room_game;
    game.pack_world = room_pack;
    game.unpack_world = room_unpack;
    game.prepare_pending = room_preparing;
    game.prepare = room_prepare;
    for (uint32_t count = 0; count <= 2; ++count) {
        game.ended = count == 0 ? room_ends_at_start : count == 1 ? room_finished_preparing : room_finished;
        uint32_t applied = UINT32_MAX;
        uint64_t hashes[2] = {0};
        room_world world = {0};
        PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied));
        PURR_CHECK(world.seed == 87 && applied == count && world.tick == count);
        PURR_CHECK(world.score == (count == 0 ? 0u : count == 1 ? 7u : 12u));
        // Preparation runs between ticks. The first endpoint predates it.
        if (count) PURR_CHECK(hashes[0] == room_hash(&(room_world){.seed = 87, .tick = 1, .active = 1, .score = 5}));
        if (count == 2) PURR_CHECK(hashes[1] == room_hash(&world));
    }
}

PURR_TEST(consensus_session_verifier_reads_the_complete_eight_seat_hour)
{
    enum { ticks = 216000 };
    uint8_t *bytes = malloc(16 + 6 * ticks);
    uint64_t *hashes = calloc(ticks, sizeof *hashes);
    PURR_REQUIRE(bytes && hashes);
    purr_writer w = {bytes, 16 + 6 * ticks, 0, false, false};
    for (uint32_t t = 0; t < ticks; t++) {
        purr_write_varint(&w, t);
        purr_write_u8(&w, t ? 0 : 8);
        if (!t) {
            for (uint8_t p = 0; p < 8; p++) {
                purr_write_u8(&w, 0);
                purr_write_u8(&w, p);
            }
        }
        purr_write_u8(&w, 255);
        purr_write_u8(&w, 0);
    }
    PURR_REQUIRE(!w.overflow);
    uint8_t digest[32];
    purr_consensus_record record = room_archive(bytes, w.size, ticks, digest);
    record.players = 8;
    purr_game game = room_game;
    game.max_players = 8;
    room_world world = {0};
    uint32_t applied = 0;
    PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied));
    PURR_CHECK(applied == ticks && world.tick == ticks && world.active == 255 && world.numbered == 255);
    for (uint32_t t = 0; t < ticks; t++)
        PURR_CHECK(hashes[t] == room_hash(&(room_world){.seed = 87, .tick = t + 1u, .active = 255}));
    free(bytes);
    free(hashes);
}

PURR_TEST(consensus_session_verifier_checks_each_inline_limit_including_legacy_rooms)
{
    // Both protocols allow 2x600. Only v2 can use the space v3 reserves for
    // reports. Fill it with ignored player payloads in otherwise valid rows.
    for (uint32_t length = 1189; length <= 1199; length++) {
        uint8_t bytes[4300], digest[32], payload[64] = {255};
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        purr_write_bytes(&w, (const uint8_t[]){0, 2, 0, 0, 0, 1, 0}, 7);
        for (uint32_t slot = 0; slot < 2; slot++) {
            purr_write_u8(&w, 64);
            purr_write_bytes(&w, payload, 64);
        }
        purr_write_u8(&w, 16);
        for (uint32_t i = 0; i < 16; i++) {
            purr_write_u8(&w, (uint8_t)(i % 2));
            purr_write_varint(&w, 1 + i / 2);
            const uint8_t n = i < 15 ? 64 : (uint8_t)(length - w.size - 1);
            PURR_REQUIRE(n && n <= 64);
            purr_write_u8(&w, n);
            purr_write_bytes(&w, payload, n);
        }
        PURR_REQUIRE(w.size == length);
        for (uint32_t t = 1; t < 600; t++) {
            purr_write_varint(&w, t);
            purr_write_bytes(&w, (const uint8_t[]){0, 3, 0}, 3);
        }
        PURR_REQUIRE(!w.overflow);
        purr_consensus_record record = room_archive(bytes, w.size, 600, digest);
        record.players = 2;
        for (int legacy = 0; legacy <= 1; legacy++) {
            record.legacy = legacy != 0;
            uint32_t applied = 0;
            uint64_t hashes[600];
            room_world world = {0};
            const bool valid = length <= (legacy ? 1198u : 1189u);
            PURR_CHECK(purr_consensus_verify(&room_game, &record, &world, hashes, &applied) == valid);
            PURR_CHECK(applied == (valid ? 600u : 0u) && world.tick == applied);
        }
    }
}

static void room_bad_archive(const purr_consensus_record *record)
{
    uint64_t hashes[6] = {0};
    uint32_t applied = UINT32_MAX;
    room_world world = {0};
    PURR_CHECK(!purr_consensus_verify(&room_game, record, &world, hashes, &applied));
    PURR_CHECK(!applied && !memcmp(&world, &(room_world){0}, sizeof world));
    PURR_CHECK(!memcmp(hashes, (uint64_t[6]){0}, sizeof hashes));
}

PURR_TEST(consensus_session_verifier_rejects_bad_config_digest_and_malformed_suffix)
{
    uint8_t digest[32];
    const uint32_t n = sizeof room_archive_decisions;
    const purr_consensus_record good = room_archive(room_archive_decisions, n, 5, digest);
    purr_consensus_record bad = good;
    bad.simulation = (uint8_t[32]){42};
    room_bad_archive(&bad);
    bad = good;
    bad.seed = 0;
    room_bad_archive(&bad);
    bad.seed = UINT32_MAX;
    room_bad_archive(&bad);
    bad = good;
    bad.players = 1;
    room_bad_archive(&bad);
    bad.players = 5;
    room_bad_archive(&bad);
    bad = good;
    bad.legacy = true;
    room_bad_archive(&bad);
    bad = good;
    bad.ticks = 4;
    room_bad_archive(&bad);
    bad.ticks = 6;
    room_bad_archive(&bad);
    bad.ticks = 216001;
    room_bad_archive(&bad);
    digest[31] ^= 1;
    room_bad_archive(&good);

    // Reseal every malformed stream. Digest equality alone must never
    // admit a truncated or fabricated decision even beyond Match.Finish.
    for (uint32_t i = 0; i < n; ++i) {
        bad = room_archive(room_archive_decisions, i, 5, digest);
        room_bad_archive(&bad);
    }
    uint8_t bytes[sizeof room_archive_decisions + 1] = {0};
    memcpy(bytes, room_archive_decisions, n);
    bad = room_archive(bytes, n + 1, 5, digest);
    room_bad_archive(&bad);
    const uint8_t changes[][2] = {
        {0, 1}, {5, 0}, {6, 8}, {7, 0}, {11, 2}, {18, 0},
        {46, 2}, {49, 2}, {50, 2}, {52, 1}, {53, 5}, {56, 5}, {61, 1},
    };
    for (size_t i = 0; i < sizeof changes / sizeof changes[0]; i++) {
        memcpy(bytes, room_archive_decisions, n);
        bytes[changes[i][0]] = changes[i][1];
        bad = room_archive(bytes, n, 5, digest);
        room_bad_archive(&bad);
    }
    const uint32_t varints[] = {0, 11, 46, 53};
    for (size_t i = 0; i < sizeof varints / sizeof varints[0]; i++) {
        const uint32_t at = varints[i];
        memcpy(bytes, room_archive_decisions, at + 1);
        bytes[at] |= 128;
        bytes[at + 1] = 0;
        memcpy(bytes + at + 2, room_archive_decisions + at + 1, n - at - 1);
        bad = room_archive(bytes, n + 1, 5, digest);
        room_bad_archive(&bad);
    }
}

static void room_refuse_prefix(const uint8_t *welcome, uint32_t size, const room_record *batch,
                               uint32_t count, purr_disconnect_reason reason)
{
    purr_game game = room_game;
    game.hear_arrived = room_arrived;
    if (reason == PURR_DISCONNECT_ENDED) game.ended = room_unloaded;
    room_link link;
    room_open(&link, &game);
    purr_session_events(link.s);
    link.batch = batch;
    link.queued = count;
    room_deliver(&link, 0.1, welcome, size);
    if (reason == PURR_DISCONNECT_TIMED_OUT) {
        room_hidden(&link);
        for (double now = 0.2; now < 6.0 && !link.closes; now += 0.1) purr_session_update(link.s, now);
    }
    PURR_CHECK(link.closes == 1 && purr_session_status_of(link.s).client.reason == reason);
    room_hidden(&link);
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_never_publishes_invalid_incomplete_or_finished_history)
{
    purr_sha256 digest;
    purr_sha256_init(&digest);
    room_record records[4];
    for (uint32_t t = 0; t < 3; t++) records[t] = room_decision(t, 3, &digest);
    uint8_t welcome[52];
    room_prefix(welcome, 1, 3, digest);
    room_refuse_prefix(welcome, 51, NULL, 0, PURR_DISCONNECT_FAILED);
    welcome[1] = 1; // The original protocol has no history.
    room_refuse_prefix(welcome, 52, NULL, 0, PURR_DISCONNECT_FAILED);
    room_prefix(welcome, 1, 600, digest);
    room_refuse_prefix(welcome, 52, NULL, 0, PURR_DISCONNECT_FAILED);
    room_prefix(welcome, 1, 0, digest);
    room_refuse_prefix(welcome, 52, NULL, 0, PURR_DISCONNECT_FAILED);
    room_prefix(welcome, 1, 3, digest);
    welcome[51] ^= 1;
    room_refuse_prefix(welcome, 52, records, 3, PURR_DISCONNECT_FAILED);
    welcome[51] ^= 1;
    room_refuse_prefix(welcome, 52, records, 2, PURR_DISCONNECT_TIMED_OUT);
    room_refuse_prefix(welcome, 52, records + 1, 2, PURR_DISCONNECT_FAILED);
    records[2].bytes[0] = 0x82;
    room_refuse_prefix(welcome, 52, records, 3, PURR_DISCONNECT_FAILED);
    records[2].bytes[0] = 0x81;
    records[3] = room_decision(3, 4, &digest);
    room_refuse_prefix(welcome, 52, records, 4, PURR_DISCONNECT_FAILED);
    records[3].bytes[0] = 0x82; // The first live decision must actually join us.
    room_refuse_prefix(welcome, 52, records, 4, PURR_DISCONNECT_FAILED);
    // The game can reject a command at application even after validation.
    records[3] = (room_record){{0x82, 3, 1, 0, 1, 3, 1, 1, 1, 2, 3, 3}, 12};
    room_refuse_prefix(welcome, 52, records, 4, PURR_DISCONNECT_FAILED);
    records[3] = (room_record){{0x82, 3, 1, 0, 1, 3, 0}, 7};
    room_refuse_prefix(welcome, 52, records, 4, PURR_DISCONNECT_ENDED);
}

// Protocol 3 restores a verified world and the relay's wire cursors before
// replaying any suffix. Make the test snapshot span two upload budgets.
enum { ROOM_SNAPSHOT = 4096 + sizeof(room_world) };

typedef struct room_checkpoint {
    room_world world;
    uint32_t wire[8];
    uint8_t chain[32];
    const uint8_t *packed;
    uint32_t size;
} room_checkpoint;

static int32_t room_time(const void *world)
{
    return (int32_t)((const room_world *)world)->tick;
}

static uint64_t room_full_hash(const void *world)
{
    // Include all held inputs, player events and command cursors.
    uint8_t digest[32];
    purr_sha256_of(world, sizeof(room_world), digest);
    purr_reader r = {digest, sizeof digest, 0, false};
    return purr_read_u64(&r);
}

// A game with assets of its own: its world says them by name to the room's others, who run the same build
static bool room_has_assets;
static void room_assets(uint8_t digest[32])
{
    memset(digest, room_has_assets ? 7 : 0, 32);
}

static uint8_t *room_pack_delta(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                                bool assets, uint32_t *size)
{
    PURR_CHECK(!base && !need && !need_size && assets == room_has_assets);
    *size = ROOM_SNAPSHOT;
    uint8_t *bytes = calloc(1, *size);
    if (bytes) memcpy(bytes, world, sizeof(room_world));
    return bytes;
}

static bool room_unpack_delta(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    PURR_CHECK(!base);
    return size == ROOM_SNAPSHOT && !bytes[size - 1] && room_unpack(world, bytes, sizeof(room_world));
}

static purr_game room_extended(void)
{
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    game.world_tick = room_time;
    game.hash_world = room_full_hash;
    game.pack_delta = room_pack_delta;
    game.unpack_delta = room_unpack_delta;
    game.pack_digest = room_assets;
    return game;
}

static uint32_t room_offer(uint8_t out[192], uint8_t players, uint8_t slot, uint32_t ticks,
                           uint32_t history, const uint8_t chain[32], const room_checkpoint *base)
{
    purr_writer w = {out, 192, 0, false, false};
    purr_write_u8(&w, 0x80);
    purr_write_u8(&w, 3);
    purr_write_u8(&w, players);
    purr_write_u8(&w, slot);
    purr_write_u32(&w, 87);
    purr_write_u32(&w, ticks);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, history);
    purr_write_bytes(&w, chain, 32);
    purr_write_u32(&w, base ? base->world.tick : 0);
    if (base) {
        purr_write_bytes(&w, base->chain, 32);
        purr_write_u64(&w, room_full_hash(&base->world));
        purr_write_u8(&w, (uint8_t)base->world.active);
        purr_write_u8(&w, (uint8_t)base->world.numbered);
        const bool alone = base->world.active == 1; // Slot 0 says its own world: nobody else had one.
        purr_write_u8(&w, alone ? 1 : 3); // Slots 0 and 1 agree, slot 1 donates.
        purr_write_u8(&w, alone ? 0 : 1);
        for (uint32_t i = 0; i < players; i++) purr_write_u32(&w, base->wire[i]);
        uint8_t digest[32], bytes[ROOM_SNAPSHOT] = {0};
        memcpy(bytes, &base->world, sizeof base->world);
        const uint32_t size = base->packed ? base->size : sizeof bytes;
        purr_sha256_of(base->packed ? base->packed : bytes, size, digest);
        purr_write_u32(&w, size);
        purr_write_bytes(&w, digest, sizeof digest);
    }
    PURR_CHECK(!w.overflow);
    return w.size;
}

static void room_chunks(room_link *link, uint32_t boundary, const uint8_t *bytes, uint32_t size, uint32_t until)
{
    link->boundary = boundary;
    for (uint32_t offset = 0; offset < until; offset += 1024) {
        uint8_t chunk[1033];
        purr_writer w = {chunk, sizeof chunk, 0, false, false};
        purr_write_u8(&w, 0x86);
        purr_write_u32(&w, boundary);
        purr_write_u32(&w, offset);
        const uint32_t left = size - offset;
        purr_write_bytes(&w, bytes + offset, left < 1024 ? left : 1024);
        room_deliver(link, 0.11, chunk, w.size);
        room_hidden(link);
        PURR_REQUIRE(!link->closes);
        PURR_CHECK(link->page_requests == (left > 1024 ? offset + 1024 : offset) / ROOM_PAGE);
        PURR_CHECK((link->pulls != 0) == (left <= 1024));
    }
}

static void room_download(room_link *link, const room_world *world)
{
    uint8_t bytes[ROOM_SNAPSHOT] = {0};
    memcpy(bytes, world, sizeof *world);
    room_chunks(link, world->tick, bytes, sizeof bytes, sizeof bytes);
}

static room_record room_next(const room_world *after, const uint8_t *body, uint32_t size, bool historical,
                             uint8_t chain[32])
{
    room_record record;
    purr_writer w = {record.bytes, sizeof record.bytes, 0, false, false};
    purr_write_u8(&w, historical ? 0x81 : 0x82);
    if (historical) {
        purr_write_u8(&w, 1);
        purr_write_u64(&w, room_full_hash(after));
    }
    const uint32_t start = w.size;
    purr_write_varint(&w, after->tick - 1);
    purr_write_bytes(&w, body, size);
    PURR_CHECK(!w.overflow);
    record.size = w.size;
    uint8_t joined[32 + sizeof record.bytes];
    memcpy(joined, chain, 32);
    memcpy(joined + 32, record.bytes + start, w.size - start);
    purr_sha256_of(joined, 32 + w.size - start, chain);
    return record;
}

static void room_more(room_link *link, double now, uint32_t next, const uint8_t chain[32], uint8_t final)
{
    uint8_t data[38];
    purr_writer w = {data, sizeof data, 0, false, false};
    purr_write_u8(&w, 0x87);
    purr_write_u32(&w, next);
    purr_write_bytes(&w, chain, 32);
    purr_write_u8(&w, final);
    room_deliver(link, now, data, w.size);
    room_hidden(link);
}

static void room_seal(room_link *link, double now, const uint8_t chain[32])
{
    uint8_t seal[33] = {0x83};
    memcpy(seal + 1, chain, 32);
    room_deliver(link, now, seal, sizeof seal);
    const purr_view_worlds view = purr_session_view(link->s);
    PURR_CHECK(view.verified_tick == link->limit && view.verified && room_full_hash(view.verified) == link->hash);
    purr_session_update(link->s, now + 0.02);
    PURR_CHECK(link->closes == 1 && purr_session_status_of(link->s).client.reason == PURR_DISCONNECT_ENDED);
}

static bool room_eight_predict(void *world, const purr_player_set *keep)
{
    PURR_CHECK(purr_players_has(keep, 8) && !((room_world *)world)->inputs[8]);
    return false;
}

static void room_request_limit(room_link *link, double now, uint32_t boundary, uint64_t hash, uint32_t limit)
{
    uint8_t bytes[17];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_u8(&w, 0x85);
    purr_write_u32(&w, boundary);
    purr_write_u64(&w, hash);
    if (limit) purr_write_u32(&w, limit);
    link->boundary = boundary;
    room_deliver(link, now, bytes, w.size);
}

static void room_request(room_link *link, double now, uint32_t boundary, uint64_t hash)
{
    room_request_limit(link, now, boundary, hash, 0);
}

PURR_TEST(consensus_session_eight_players_keep_ticking_during_a_chunked_verified_upload)
{
    room_has_assets = true;
    purr_game game = room_extended();
    game.max_players = 8;
    game.predict_inputs = game.let_go_inputs = room_eight_predict;
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = 660;
    uint8_t hello[192], chain[32] = {0}, upload[ROOM_SNAPSHOT];
    link.upload = upload;
    link.capacity = sizeof upload;
    const uint32_t size = room_offer(hello, 8, 7, link.limit, 0, chain, NULL);
    room_deliver(&link, 0.1, hello, size);
    PURR_REQUIRE(!link.closes && !link.pulls);
    room_world world = {.seed = 87, .numbered = 255, .active = 255, .inputs = {[7] = 7}};
    uint8_t expected[ROOM_SNAPSHOT] = {0};
    uint64_t requested = 0;
    for (uint32_t t = 0; t < link.limit; ++t) {
        const uint8_t first[] = {8, 0, 0, 0, 1, 0, 2, 0, 3, 0, 4, 0, 5, 0, 6, 0, 7, 127, 1, 7, 0};
        const uint8_t rejoin[] = {2, 1, 7, 0, 7, 255, 0}, same[] = {0, 255, 0};
        const uint8_t *body = !t ? first : t == 600 ? rejoin : same;
        const uint32_t n = !t ? sizeof first : t == 600 ? sizeof rejoin : sizeof same;
        world.tick++;
        if (t == 600) world.inputs[7] = 0;
        const room_record tick = room_next(&world, body, n, false, chain);
        const double now = 0.25 + t / 60.0;
        room_deliver(&link, now, tick.bytes, tick.size);
        PURR_REQUIRE(!link.closes && link.reports == t + 1 && link.hash == room_full_hash(&world));
        if (t == 598) {
            // Predictions already extend beyond this boundary. It is not verified yet.
            room_request(&link, now, 600, link.hash);
            PURR_CHECK(link.declines == 1 && !link.parts);
        }
        if (t == 599) {
            memcpy(expected, &world, sizeof world);
            requested = link.hash;
        }
        if (t == 649) {
            // Both the relay's request and another reporter can be delayed.
            // The ring has wrapped several times and player eight rejoined.
            room_request(&link, now, 600, requested);
            PURR_CHECK(link.parts == 4 && link.offset < ROOM_SNAPSHOT && link.declines == 1);
        }
        if (t == 600) PURR_CHECK(link.rejoined == 128 && link.active == 255);
    }
    PURR_CHECK(link.inputs == link.limit && link.changes == 2);
    PURR_CHECK(link.parts == 5 && link.offset == sizeof upload && !memcmp(upload, expected, sizeof upload));
    room_seal(&link, 0.25 + link.limit / 60.0, chain);
    purr_session_destroy(link.s);
    room_has_assets = false;
}

// ---- A copy of the world over a slow line ----

// The way to a relay that takes `rate` bytes a second, each after what was sent before it, 20 ms long each way
typedef struct thin_line {
    purr_session *s;
    double rate, now, free_at;     // `free_at`: when all of what was sent has left
    double jitter, spike;          // The most a message comes late at random, and all of them once a second
    double came_last, came[2000];  // By tick: when its input reached the relay
    uint8_t packet[64];
    uint32_t size, random;
    uint32_t boundary, asked, taken, total, late;
    bool changes_only;
    uint32_t during, after; // Inputs sent while giving the copy and in the quiet ticks that follow
    uint64_t hash; // Of the last tick reported
    double done, backlog; // When the last of the copy came, and the most seconds of it an input had to wait for
    bool loose;    // Inputs go beside the rest, and the adapter says what of that it hasn't sent (PURR_CONSENSUS_WAITING)...
    uint32_t said; // ...the last it said
    double queued; // The most there was, in bytes
} thin_line;

enum { THIN_WORLD = 1700 * 1024 };

static uint8_t *thin_pack(const void *world, const void *base, const uint8_t *need, uint32_t need_size, bool assets, uint32_t *size)
{
    (void)world, (void)base, (void)need, (void)need_size, (void)assets;
    *size = THIN_WORLD;
    return calloc(1, THIN_WORLD);
}

static void thin_sample(void *user, uint32_t tick, void *input)
{
    (void)user, (void)tick;
    *(uint8_t *)input = 1;
}

static void thin_send(void *self, purr_address to, const void *data, uint32_t size)
{
    (void)to;
    thin_line *line = self;
    purr_reader r = {data, size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    const double waits = line->free_at > line->now ? line->free_at - line->now : 0.0;
    if (kind == 0x10 && line->total) {
        if (line->taken < line->total) line->during++;
        else line->after++;
    }
    if (line->loose && kind == 0x10) { // It waits for nothing the adapter still has
        line->came[purr_read_u32(&r)] = line->now + 0.02;
        return;
    }
    if (waits * line->rate > line->queued) line->queued = waits * line->rate;
    line->free_at = line->now + waits + (size + 40.0) / line->rate;
    line->random = line->random * 1664525u + 1013904223u;
    double came = line->free_at + 0.02 + line->jitter * ((line->random >> 8) % 1000u) / 1000.0;
    if (line->spike > 0.0 && line->now - floor(line->now) < line->spike) came += line->spike - (line->now - floor(line->now));
    if (came < line->came_last) came = line->came_last; // In order
    line->came_last = came;
    if (kind == 0x10) {
        const uint32_t tick = purr_read_u32(&r);
        PURR_REQUIRE(tick < 2000);
        line->came[tick] = came;
        if (waits > line->backlog) line->backlog = waits;
    } else if (kind == 0x13) {
        const uint32_t tick = purr_read_u32(&r);
        line->hash = purr_read_u64(&r);
        if (tick + 1u == 300u) line->boundary = 300;
    } else if (kind == 0x14) {
        PURR_REQUIRE(purr_read_u32(&r) == 300u);
        line->total = purr_read_u32(&r);
        PURR_REQUIRE(purr_read_u32(&r) == line->taken);
        line->taken += size - 13u;
        line->done = came;
    }
}

static uint32_t thin_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    thin_line *line = self;
    const uint32_t waiting = line->free_at > line->now ? (uint32_t)((line->free_at - line->now) * line->rate) : 0u;
    if (line->loose && waiting != line->said) {
        const uint8_t word[5] = {PURR_CONSENSUS_WAITING, (uint8_t)waiting, (uint8_t)(waiting >> 8), (uint8_t)(waiting >> 16),
                                 (uint8_t)(waiting >> 24)};
        line->said = waiting;
        *from = purr_loopback_address(1);
        memcpy(data, word, sizeof word);
        return sizeof word;
    }
    const uint32_t size = line->size;
    if (!size || size > capacity) return 0;
    *from = purr_loopback_address(1);
    memcpy(data, line->packet, size);
    line->size = 0;
    return size;
}

static void thin_close(void *self)
{
    (void)self;
}

static void thin_deliver(thin_line *line, const uint8_t *bytes, uint32_t size)
{
    if (size > sizeof line->packet) return;
    memcpy(line->packet, bytes, size);
    line->size = size;
    purr_session_update(line->s, line->now);
    PURR_REQUIRE(!line->size);
}

// How many inputs came too late while the copy was under way, after a second in which the line is as it always is
static void thin_copy(thin_line *line)
{
    static purr_game game;
    game = room_extended();
    game.pack_delta = thin_pack;
    line->s = purr_session_create(&(purr_session_desc){.game = &game, .sample = thin_sample, .changes_only = line->changes_only});
    const purr_transport network = {.self = line, .send = thin_send, .receive = thin_receive, .close = thin_close};
    purr_session_join_consensus(line->s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(line->s, 0);
    uint8_t hello[192], chain[32] = {0};
    line->now = 0.1;
    thin_deliver(line, hello, room_offer(hello, 4, 0, 2000, 0, chain, NULL));
    for (uint32_t t = 0; t < 1900 && !(line->total && line->taken == line->total && line->now > line->done + 0.2); t++) {
        const double due = 0.25 + (t + 1) / 60.0;
        const double came = line->came[t];
        const bool in_time = came > 0.0 && came < due;
        const double spare = (due - came) * 16.0 * 60.0;
        if (t > 300 && !in_time && (!line->changes_only || came > 0.0)) line->late++;
        uint8_t bytes[32];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        purr_write_u8(&w, 0x8a);
        purr_write_u8(&w, !in_time ? 255 : spare > 254.0 ? 254 : (uint8_t)spare);
        purr_write_varint(&w, t);
        purr_write_u8(&w, t ? 0 : 1); // Its roster: this player joins at first
        if (!t) purr_write_bytes(&w, (const uint8_t[]){0, 0}, 2);
        purr_write_u8(&w, in_time ? 0 : 1);
        if (in_time) purr_write_bytes(&w, (const uint8_t[]){1, 1}, 2);
        purr_write_u8(&w, 0);
        PURR_REQUIRE(!w.overflow);
        line->now = due + 0.02;
        thin_deliver(line, bytes, w.size);
        PURR_REQUIRE(purr_session_status_of(line->s).client.state == PURR_SESSION_CONNECTED);
        if (line->boundary && !line->asked) {
            line->asked = t;
            line->backlog = 0.0;
            uint8_t ask[17];
            purr_writer a = {ask, sizeof ask, 0, false, false};
            purr_write_u8(&a, 0x85);
            purr_write_u32(&a, 300);
            purr_write_u64(&a, line->hash);
            purr_write_u32(&a, PURR_CONSENSUS_SNAPSHOT_BYTES);
            thin_deliver(line, ask, a.size);
        }
    }
    purr_session_destroy(line->s);
}

// A player's inputs go first and the copy gets what's left: on a slow line they waited behind it, for seconds
PURR_TEST(consensus_session_a_copy_of_the_world_leaves_a_slow_line_to_the_inputs)
{
    static const struct { const char *name; double rate, jitter, spike; uint32_t late; double seconds; } lines[] = {
        {"1 Mbit/s", 125e3, 0, 0, 45, 24}, {"2 Mbit/s", 250e3, 0, 0, 45, 12}, {"5 Mbit/s", 625e3, 0, 0, 45, 5},
        {"100 Mbit/s", 12.5e6, 0, 0, 0, 2.6}, {"Wi-Fi", 12.5e6, 0.012, 0, 2, 3}, {"Wi-Fi that stalls", 12.5e6, 0.012, 0.08, 20, 5}};
    for (uint32_t i = 0; i < sizeof lines / sizeof *lines; i++) {
        static thin_line line;
        line = (thin_line){.rate = lines[i].rate, .jitter = lines[i].jitter, .spike = lines[i].spike, .random = 7};
        thin_copy(&line);
        const double took = line.done - (0.27 + (line.asked + 1) / 60.0);
        printf("    %s: %u of %u KB in %.1f s, %u inputs too late, %.0f ms behind the copy at most\n", lines[i].name,
               line.taken / 1024u, line.total / 1024u, took, line.late, line.backlog * 1000.0);
        PURR_CHECK(line.total == THIN_WORLD && line.taken == line.total);
        PURR_CHECK(line.late <= lines[i].late && took < lines[i].seconds); // It was 895, 448 and 176 of them
        PURR_CHECK(line.backlog < 0.15);
    }
}

// Even an idle player needs input timing to pace a copy. Once it ends the same input can stay put again.
PURR_TEST(consensus_session_changes_only_keeps_a_copy_moving)
{
    for (int loose = 0; loose < 2; loose++) {
        thin_line line = {.rate = 12.5e6, .loose = loose, .random = 7, .changes_only = true};
        thin_copy(&line);
        const double took = line.done - (0.27 + (line.asked + 1) / 60.0);
        PURR_CHECK(line.taken == THIN_WORLD && took < 2.6 && !line.late);
        PURR_CHECK(line.during > 0 && !line.after);
    }
}

// Where inputs go beside the rest and wait for none of it, they say nothing of a copy that goes too fast: what the
// adapter hasn't sent yet does. A page's connection closes over a megabyte of it.
PURR_TEST(consensus_session_a_copy_of_the_world_leaves_no_faster_than_the_line_takes_it)
{
    static const struct { const char *name; double rate, seconds; } lines[] = {
        {"1 Mbit/s", 125e3, 24}, {"5 Mbit/s", 625e3, 5}, {"100 Mbit/s", 12.5e6, 2.6}};
    for (uint32_t i = 0; i < sizeof lines / sizeof *lines; i++) {
        static thin_line line;
        line = (thin_line){.rate = lines[i].rate, .loose = true, .random = 7};
        thin_copy(&line);
        const double took = line.done - (0.27 + (line.asked + 1) / 60.0);
        printf("    %s: %u of %u KB in %.1f s, %u inputs too late, %.0f KB waiting at most\n", lines[i].name, line.taken / 1024u,
               line.total / 1024u, took, line.late, line.queued / 1024.0);
        PURR_CHECK(line.total == THIN_WORLD && line.taken == line.total && !line.late);
        PURR_CHECK(took < lines[i].seconds && line.queued < 64.0 * 1024.0);
    }
}

static void room_solo_prefix(room_link *link, room_world *world, uint8_t chain[32])
{
    uint8_t hello[192];
    *world = (room_world){.seed = 87, .numbered = 1, .active = 1, .tick = 1};
    const uint8_t join[] = {1, 0, 0, 1, 0};
    const room_record first = room_next(world, join, sizeof join, true, chain);
    const uint32_t size = room_offer(hello, 4, 1, link->limit, 1, chain, NULL);
    room_deliver(link, 0.1, hello, size);
    room_deliver(link, 0.11, first.bytes, first.size);
    room_hidden(link);
    PURR_REQUIRE(link->pulls == 2 && link->cursor == 1 && !link->readies);
}

PURR_TEST(consensus_session_ready_keeps_the_first_press_through_a_second_catchup)
{
    purr_game game = room_extended();
    room_link link;
    room_open(&link, &game);
    link.tap = true;
    link.sample = 0;
    uint8_t chain[32] = {0};
    room_world world;
    room_solo_prefix(&link, &world, chain);
    const uint8_t same[] = {0, 1, 0};
    world.tick++;
    const room_record second = room_next(&world, same, sizeof same, true, chain);
    room_more(&link, 0.12, world.tick, chain, 2);
    PURR_CHECK(!link.samples && !link.readies);
    room_deliver(&link, 0.13, second.bytes, second.size);
    room_hidden(&link);
    PURR_REQUIRE(link.readies == 1 && link.cursor == 2 && link.opening_count == 4);
    PURR_CHECK(!memcmp(link.opening, (uint8_t[]){1, 0, 0, 0}, 4));

    // The first ready was delayed by more than a page. Stay private and
    // reuse the original samples even though the relay's clock advanced.
    room_record rows[129];
    for (uint32_t t = 0; t < 129; t++) {
        world.tick++;
        rows[t] = room_next(&world, same, sizeof same, true, chain);
    }
    room_more(&link, 2.3, world.tick, chain, 0);
    link.batch = rows;
    link.queued = 128;
    purr_session_update(link.s, 2.31);
    PURR_REQUIRE(!link.queued && link.cursor == 130);
    room_deliver(&link, 2.32, rows[128].bytes, rows[128].size);
    room_more(&link, 2.33, world.tick, chain, 2);
    PURR_REQUIRE(link.readies == 2 && link.cursor == 131 && link.samples == 4);

    world.tick++;
    const room_record gap = room_next(&world, same, sizeof same, true, chain);
    room_more(&link, 2.34, world.tick, chain, 1);
    room_deliver(&link, 2.35, gap.bytes, gap.size);
    room_hidden(&link);
    link.first_report = world.tick;
    link.first_input = world.tick + link.opening_count;
    for (uint32_t t = 0; t < 6; t++) {
        const uint8_t join[] = {1, 0, 1, 1, 1, 1, 0}, held[] = {0, 1, 1, 0, 0};
        world.tick++;
        world.numbered = world.active = 3;
        world.inputs[1] = t == 0;
        world.score = 2;
        const room_record live = room_next(&world, t ? held : join, t ? sizeof held : sizeof join, false, chain);
        room_deliver(&link, 2.36 + t / 60.0, live.bytes, live.size);
        PURR_REQUIRE(!link.closes && link.hash == room_full_hash(&world));
        PURR_CHECK(link.reports == t + 1 && link.changes == 1 && link.active == 3);
        PURR_CHECK(link.samples == link.opening_count + link.inputs);
    }
    PURR_CHECK(link.inputs && !purr_session_status_of(link.s).client.late_ticks);
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_ready_accepts_neutral_and_inputless_on_the_last_tick)
{
    for (int inputless = 0; inputless < 2; inputless++) {
        purr_game game = room_extended();
        if (inputless) {
            game.set_input = NULL;
            game.read_input = NULL;
            game.write_input = NULL;
            game.max_input_bytes = game.input_size = 0;
        }
        room_link link;
        room_open(&link, &game);
        link.limit = 2;
        link.sample = 0;
        link.first_report = 1;
        uint8_t chain[32] = {0};
        room_world world;
        room_solo_prefix(&link, &world, chain);
        room_more(&link, 0.12, world.tick, chain, 2);
        PURR_REQUIRE(link.readies == 1 && link.cursor == 1);
        PURR_CHECK(link.opening_count == (inputless ? 0u : 1u) && !link.opening[0]);
        room_more(&link, 0.13, world.tick, chain, 1);
        const uint8_t neutral[] = {1, 0, 1, 1, 1, 0, 0}, none[] = {1, 0, 1, 3, 0};
        world.tick++;
        world.active = world.numbered = 3;
        const room_record live = room_next(&world, inputless ? none : neutral,
                                           inputless ? sizeof none : sizeof neutral, false, chain);
        room_deliver(&link, 0.14, live.bytes, live.size);
        PURR_REQUIRE(!link.closes && link.hash == room_full_hash(&world));
        PURR_CHECK(link.changes == 1 && link.active == 3 && link.samples == link.opening_count && !link.inputs);
        room_seal(&link, 0.15, chain);
        purr_session_destroy(link.s);
    }
}

PURR_TEST(consensus_session_ready_refuses_a_bad_prefix_duplicate_or_substituted_first_input)
{
    for (int fault = 0; fault < 6; fault++) {
        purr_game game = room_extended();
        room_link link;
        room_open(&link, &game);
        link.limit = 2;
        link.sample = 0;
        uint8_t chain[32] = {0};
        room_world world;
        room_solo_prefix(&link, &world, chain);
        if (fault == 0) chain[0] ^= 1;
        room_more(&link, 0.12, world.tick, chain, fault == 1 ? 3 : 2);
        if (fault < 2) {
            PURR_CHECK(!link.readies && !link.samples);
        } else {
            PURR_REQUIRE(link.opening_count == 1 && !link.opening[0] && link.readies == 1);
            if (fault == 2) room_more(&link, 0.13, world.tick, chain, 2);
            else if (fault == 3) room_deliver(&link, 0.13, (uint8_t[]){0x88}, 1);
            else {
                room_more(&link, 0.13, world.tick, chain, 1);
                const uint8_t wrong[] = {0x82, 1, 1, 0, 1, 1, 1, 9, 0};
                const uint8_t absent[] = {0x82, 1, 1, 0, 1, 3, 0};
                if (fault == 4) room_deliver(&link, 0.14, wrong, sizeof wrong);
                else room_deliver(&link, 0.14, absent, sizeof absent);
            }
        }
        PURR_CHECK(link.closes == 1);
        room_hidden(&link);
        purr_session_destroy(link.s);
    }
}

static uint8_t *room_oversized(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                               bool assets, uint32_t *size)
{
    PURR_CHECK(world && !base && !need && !need_size && !assets);
    *size = ROOM_MAX_WORLD + 1u;
    return calloc(1, *size);
}

PURR_TEST(consensus_session_declines_an_oversized_world_and_keeps_playing)
{
    purr_game game = room_extended();
    game.pack_delta = room_oversized;
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = 2;
    uint8_t hello[192], chain[32] = {0};
    const uint32_t size = room_offer(hello, 2, 1, link.limit, 0, chain, NULL);
    room_deliver(&link, 0.1, hello, size);
    room_world world = {.seed = 87, .numbered = 3, .active = 3};
    const uint8_t join[] = {2, 0, 0, 0, 1, 3, 0}, same[] = {0, 3, 0};
    world.tick++;
    const room_record first = room_next(&world, join, sizeof join, false, chain);
    room_deliver(&link, 0.25, first.bytes, first.size);
    PURR_REQUIRE(link.reports == 1 && link.hash == room_full_hash(&world));
    room_request_limit(&link, 0.25, 1, link.hash, ROOM_MAX_WORLD);
    PURR_CHECK(link.declines == 1 && !link.parts);
    world.tick++;
    const room_record next = room_next(&world, same, sizeof same, false, chain);
    room_deliver(&link, 0.27, next.bytes, next.size);
    PURR_CHECK(!link.closes && link.reports == 2 && link.hash == room_full_hash(&world));
    room_seal(&link, 0.29, chain);
    purr_session_destroy(link.s);
}

// A page of rows up to `cursor`, after which this player asks on, ahead of the next, unless it's the last one of all
static void room_page(room_link *link, double now, const room_record *records, uint32_t count,
                      uint32_t cursor, bool final)
{
    const uint32_t pulls = link->pulls;
    link->batch = records;
    link->queued = count;
    purr_session_update(link->s, now);
    room_hidden(link);
    PURR_CHECK(!link->closes && !link->queued);
    if (final) PURR_CHECK(link->pulls == pulls);
    else if (cursor == link->target) PURR_CHECK(link->cursor == cursor);
    else PURR_CHECK(link->cursor >= cursor && link->cursor < cursor + 1024u && link->cursor < link->target);
}

static uint8_t *room_pack_large(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                                bool assets, uint32_t *size)
{
    PURR_CHECK(!base && !need && !need_size && !assets);
    *size = ROOM_MAX_WORLD;
    uint8_t *bytes = calloc(1, *size);
    if (!bytes) return NULL;
    memcpy(bytes, world, sizeof(room_world));
    for (uint32_t at = ROOM_PAGE; at <= *size; at += ROOM_PAGE) bytes[at - 1] = (uint8_t)(at / ROOM_PAGE);
    return bytes;
}

static bool room_unpack_large(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    PURR_CHECK(!base);
    return size >= ROOM_PAGE && bytes[ROOM_PAGE - 1] == 1 && room_unpack(world, bytes, sizeof(room_world));
}

PURR_TEST(consensus_session_streams_eight_mib_while_playing_and_restores_all_pages)
{
    purr_game game = room_extended();
    game.pack_delta = room_pack_large;
    game.unpack_delta = room_unpack_large;
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = 512;
    uint8_t hello[192], chain[32] = {0};
    uint8_t *packed = malloc(ROOM_MAX_WORLD);
    PURR_REQUIRE(packed);
    link.upload = packed;
    link.capacity = ROOM_MAX_WORLD;
    const uint32_t size = room_offer(hello, 3, 1, link.limit, 0, chain, NULL);
    room_deliver(&link, 0.1, hello, size);
    room_world world = {.seed = 87, .numbered = 3, .active = 3, .inputs = {1}, .tick = 1, .score = 1};
    const uint8_t first[] = {2, 0, 0, 0, 1, 2, 1, 1, 0}, same[] = {0, 3, 0};
    const room_record join = room_next(&world, first, sizeof first, false, chain);
    room_deliver(&link, 0.25, join.bytes, join.size);
    PURR_REQUIRE(!link.closes && link.hash == room_full_hash(&world));
    // Older v3 relays cannot consume more than the first page.
    room_request(&link, 0.25, 1, link.hash);
    PURR_REQUIRE(link.declines == 1 && !link.parts);
    room_request_limit(&link, 0.25, 1, link.hash, ROOM_MAX_WORLD);
    PURR_REQUIRE(link.parts == 4);
    purr_session_update(link.s, 0.25);
    PURR_CHECK(link.parts == 4); // A second frame at the same time earns no credit.
    room_checkpoint base = {.world = world, .packed = packed, .size = ROOM_MAX_WORLD};
    memcpy(base.chain, chain, sizeof chain);
    room_record *history = calloc(510, sizeof *history);
    PURR_REQUIRE(history);
    for (uint32_t t = 1; t <= 510; t++) {
        world.tick++;
        world.score++;
        history[t - 1] = room_next(&world, same, sizeof same, true, chain);
        // The live envelope omits the historical status and hash.
        room_record live = history[t - 1];
        live.bytes[9] = 0x82;
        const uint32_t before = link.parts;
        const double now = 0.25 + t / 60.0 + (t >= 120 ? 0.125 : 0);
        room_deliver(&link, now, live.bytes + 9, live.size - 9);
        PURR_REQUIRE(!link.closes && link.reports == t + 1 && link.hash == room_full_hash(&world));
        PURR_CHECK(link.parts - before <= 32);
        if (t == 60) PURR_CHECK(link.parts > 512 && link.parts < 1024); // It gets up to speed: 17 or 18 a tick from there
        if (t == 90) PURR_CHECK(link.parts - before >= 17 && link.parts - before <= 18);
        if (t == 120) PURR_CHECK(link.parts - before == 32);
        if (t == 121) PURR_CHECK(link.parts - before == 17);
        if (t == 470) PURR_CHECK(link.offset < ROOM_MAX_WORLD);
    }
    PURR_REQUIRE(link.offset == ROOM_MAX_WORLD && link.parts == 8192);
    PURR_CHECK(!memcmp(packed, &base.world, sizeof base.world));
    for (uint32_t at = ROOM_PAGE; at <= ROOM_MAX_WORLD; at += ROOM_PAGE) PURR_CHECK(packed[at - 1] == at / ROOM_PAGE);
    purr_session_destroy(link.s);

    room_open(&link, &game);
    link.sample = 0;
    link.first_report = world.tick;
    link.limit = world.tick + 1;
    const uint32_t n = room_offer(hello, 3, 2, link.limit, world.tick, chain, &base);
    room_deliver(&link, 0.1, hello, n);
    room_chunks(&link, 1, packed, ROOM_MAX_WORLD, ROOM_MAX_WORLD);
    PURR_REQUIRE(!link.closes && link.page_requests == 31 && link.pulls == 2 && link.cursor == 129);
    for (uint32_t cursor = 0; cursor < 510; cursor += 128) {
        const uint32_t count = 510 - cursor < 128 ? 510 - cursor : 128;
        room_page(&link, 0.12 + cursor * 0.0001, history + cursor, count, 1 + cursor + count, false);
    }
    room_more(&link, 0.17, world.tick, chain, true);
    const uint8_t third[] = {1, 0, 2, 7, 0};
    world.active = world.numbered = 7;
    world.tick++;
    world.score++;
    const room_record live = room_next(&world, third, sizeof third, false, chain);
    room_deliver(&link, 0.2, live.bytes, live.size);
    PURR_CHECK(link.active == 7 && !link.rejoined && link.reports == 1 && link.hash == room_full_hash(&world));
    room_seal(&link, 0.21, chain);
    purr_session_destroy(link.s);
    free(history);
    free(packed);
}

PURR_TEST(consensus_session_checks_a_partial_last_page_and_aborts_at_the_page_boundary)
{
    enum { length = ROOM_PAGE + 1 };
    uint8_t *bytes = calloc(1, length);
    PURR_REQUIRE(bytes);
    room_checkpoint base = {
        .world = {.seed = 87, .tick = 1, .active = 3, .numbered = 3}, .chain = {0x78},
        .packed = bytes, .size = length,
    };
    memcpy(bytes, &base.world, sizeof base.world);
    bytes[ROOM_PAGE - 1] = 1;
    uint8_t hello[192];
    const uint32_t n = room_offer(hello, 3, 2, 601, 1, base.chain, &base);
    // The size sits immediately before the final 32 digest bytes.
    hello[n - 34] = 0x80; // 8 MiB + 1
    room_refuse_prefix(hello, n, NULL, 0, PURR_DISCONNECT_FAILED);
    hello[n - 34] = 4;
    for (uint32_t fault = 0; fault <= 4; fault++) {
        purr_game game = room_extended();
        game.unpack_delta = room_unpack_large;
        room_link link;
        room_open(&link, &game);
        room_deliver(&link, 0.1, hello, n);
        if (fault < 2) {
            // Only the transfer digest covers the last byte. The decoded
            // world's own hash would still match with this corruption.
            bytes[length - 1] = (uint8_t)fault;
            room_chunks(&link, 1, bytes, length, length);
            PURR_CHECK(!link.closes && link.page_requests == 1 && link.pulls == 1 && link.cursor == 1 - fault);
        } else {
            room_chunks(&link, 1, bytes, length, ROOM_PAGE);
            PURR_REQUIRE(!link.closes && link.page_requests == 1 && !link.pulls);
            if (fault == 4) room_request_limit(&link, 0.12, 1, 0, ROOM_MAX_WORLD + 1);
            else room_deliver(&link, 0.12, (uint8_t[]){fault == 2 ? 0x88 : 0x89}, 1);
            room_hidden(&link);
            const purr_client_status status = purr_session_status_of(link.s).client;
            PURR_CHECK(link.closes == 1 && !link.pulls);
            PURR_CHECK(status.reason == (fault == 2 ? PURR_DISCONNECT_ENDED : PURR_DISCONNECT_FAILED));
            if (fault == 3) PURR_CHECK(strstr(status.message, "disagree"));
        }
        purr_session_destroy(link.s);
    }
    // Legacy v3 ends at precisely one page, with no request for a second.
    base.size = ROOM_PAGE;
    purr_game game = room_extended();
    game.unpack_delta = room_unpack_large;
    room_link link;
    room_open(&link, &game);
    const uint32_t legacy = room_offer(hello, 3, 2, 601, 1, base.chain, &base);
    room_deliver(&link, 0.1, hello, legacy);
    room_chunks(&link, 1, bytes, ROOM_PAGE, ROOM_PAGE);
    PURR_CHECK(!link.closes && !link.page_requests && link.pulls == 1 && link.cursor == 1);
    purr_session_destroy(link.s);
    free(bytes);
}

// A lone creator cannot corroborate a checkpoint. Exercise the seed path
// through the 16-bit tick boundary, including the final partial page and
// a handoff with no additional rows. No history may become a live report.
PURR_TEST(consensus_session_first_guest_replays_a_long_solo_room_in_bounded_pages)
{
    enum { history = 65539 };
    room_record *rows = calloc(history, sizeof *rows);
    PURR_REQUIRE(rows);
    uint8_t hello[192], chain[32] = {0};
    room_world world = {.seed = 87, .numbered = 1, .active = 1, .inputs = {1}};
    const uint8_t first[] = {1, 0, 0, 0, 1, 1, 0}, same[] = {0, 1, 0};
    for (uint32_t t = 0; t < history; t++) {
        world.tick++;
        world.score++;
        rows[t] = room_next(&world, t ? same : first, t ? sizeof same : sizeof first, true, chain);
    }
    purr_game game = room_extended();
    game.start_events = room_old_start;
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = history + 1;
    link.first_report = history;
    const uint32_t size = room_offer(hello, 4, 1, link.limit, history, chain, NULL);
    room_deliver(&link, 0.1, hello, size);
    PURR_REQUIRE(link.pulls == 2 && link.cursor == 128);
    double now = 0.1;
    for (uint32_t cursor = 0; cursor < history; cursor += 128) {
        const uint32_t count = history - cursor < 128 ? history - cursor : 128;
        now += 0.02;
        room_page(&link, now, rows + cursor, count, cursor + count, false);
        PURR_REQUIRE(!link.closes);
    }
    free(rows);
    room_more(&link, now + 0.01, history, chain, true);
    const uint8_t join[] = {1, 0, 1, 3, 0};
    world.numbered = world.active = 3;
    world.tick++;
    world.score++;
    const room_record live = room_next(&world, join, sizeof join, false, chain);
    room_deliver(&link, now + 0.02, live.bytes, live.size);
    PURR_CHECK(link.reports == 1 && link.hash == room_full_hash(&world));
    PURR_CHECK(link.changes == 1 && link.active == 3 && !link.rejoined);
    room_seal(&link, now + 0.03, chain);
    purr_session_destroy(link.s);
}

// A game whose ticks take a while, by a clock of the test's
static uint64_t room_clock_ns;
static uint32_t room_costly_ticks;
static uint32_t room_costly_turn; // How many run before somebody needs what C keeps, 0 for none who does

static uint64_t room_clock(void)
{
    return room_clock_ns;
}

static void room_costly_tick(void *world, const purr_jobs *jobs)
{
    room_clock_ns += 1250000u;
    room_costly_ticks++;
    room_tick(world, jobs);
    if (room_costly_turn && room_costly_ticks % room_costly_turn == 0) purr_ticks_settle();
}

static void room_costly_events(void *world, const purr_jobs *jobs, purr_event_log *events)
{
    (void)events;
    room_costly_tick(world, jobs);
}

// Somebody who comes late waits to play, so an update spends 12 ms on the ticks they missed, and no more: the program's
// frames go on. The rest of a page waits for the next.
PURR_TEST(consensus_session_spends_most_of_a_frame_on_the_ticks_it_missed)
{
    enum { history = 128 };
    room_record rows[history];
    uint8_t hello[192], chain[32] = {0};
    room_world world = {.seed = 87, .numbered = 1, .active = 1, .inputs = {1}};
    const uint8_t first[] = {1, 0, 0, 0, 1, 1, 0}, same[] = {0, 1, 0};
    for (uint32_t t = 0; t < history; t++) {
        world.tick++;
        world.score++;
        rows[t] = room_next(&world, t ? same : first, t ? sizeof same : sizeof first, true, chain);
    }
    for (uint32_t own = 0; own < 2; own++) { // What the program allows for predicted ticks counts where it's more
        purr_game game = room_extended();
        game.start_events = room_old_start;
        game.tick = room_costly_tick;
        game.tick_events = room_costly_events;
        room_link link = {.limit = history + 1, .first_report = history};
        room_clock_ns = room_costly_ticks = 0;
        link.s = purr_session_create(&(purr_session_desc){.game = &game, .sample = room_sample, .user = &link,
                                                          .now_ns = room_clock, .resim_budget = own ? 0.02 : 0.001});
        purr_session_join_consensus(link.s, (purr_transport){.self = &link, .send = room_send, .receive = room_receive,
                                                             .close = room_close}, purr_loopback_address(1), NULL, 0);
        purr_session_update(link.s, 0);
        room_deliver(&link, 0.1, hello, room_offer(hello, 4, 1, link.limit, history, chain, NULL));
        PURR_REQUIRE(link.pulls == 1 && !room_costly_ticks);
        link.batch = rows;
        link.queued = history;
        const uint32_t each = own ? 16 : 10;
        for (uint32_t updates = 1; link.queued; updates++) {
            purr_session_update(link.s, 0.1 + updates / 60.0);
            room_hidden(&link);
            PURR_REQUIRE(!link.closes && updates < 20);
            PURR_CHECK(room_costly_ticks == (updates * each < history ? updates * each : history));
        }
        PURR_CHECK(link.pulls == 2 && link.cursor == history);
        purr_session_destroy(link.s);
    }
}

// A pool whose leading thread goes on when the test has it (room_lead_run), or when it's waited for
typedef struct room_lead {
    void (*work)(void *context);
    void *context;
    uint32_t handed, waited;
} room_lead;

static void room_run_alone(void *self, void (*work)(void *context, uint32_t thread), void *context)
{
    (void)self;
    work(context, 0);
}

static bool room_hand(void *self, void (*work)(void *context), void *context)
{
    room_lead *lead = self;
    PURR_CHECK(!lead->work); // One at a time
    lead->work = work;
    lead->context = context;
    lead->handed++;
    return true;
}

static void room_lead_run(room_lead *lead)
{
    void (*const work)(void *) = lead->work;
    lead->work = NULL;
    if (work) work(lead->context);
}

static void room_wait(void *self)
{
    room_lead *lead = self;
    lead->waited++;
    room_lead_run(lead);
}

static purr_jobs room_pool(room_lead *lead)
{
    return (purr_jobs){.self = lead, .threads = 2, .run = room_run_alone, .lead = room_hand, .led = room_wait};
}

// A match its creator plays alone: a point a tick
typedef struct room_solo {
    room_record *rows;
    uint32_t count;
    room_world world;
    uint8_t chain[32], hello[192];
    uint32_t size;
} room_solo;

static room_solo room_solo_match(const uint32_t count)
{
    room_solo m = {.rows = calloc(count, sizeof *m.rows), .count = count,
                   .world = {.seed = 87, .numbered = 1, .active = 1, .inputs = {1}}};
    PURR_CHECK(m.rows);
    const uint8_t first[] = {1, 0, 0, 0, 1, 1, 0}, same[] = {0, 1, 0};
    for (uint32_t t = 0; t < count; t++) {
        m.world.tick++;
        m.world.score++;
        m.rows[t] = room_next(&m.world, t ? same : first, t ? sizeof same : sizeof first, true, m.chain);
    }
    m.size = room_offer(m.hello, 4, 1, count + 1u, count, m.chain, NULL);
    return m;
}

// Joins it with `jobs`, on a clock, up to the welcome
static void room_come_late(room_link *link, const purr_game *game, const room_solo *m, const purr_jobs *jobs,
                           uint64_t (*clock)(void))
{
    *link = (room_link){.limit = m->count + 1u, .first_report = m->count};
    link->s = purr_session_create(&(purr_session_desc){.game = game, .sample = room_sample, .user = link, .jobs = jobs,
                                                       .now_ns = clock});
    purr_session_join_consensus(link->s, (purr_transport){.self = link, .send = room_send, .receive = room_receive,
                                                          .close = room_close}, purr_loopback_address(1), NULL, 0);
    purr_session_update(link->s, 0);
    room_deliver(link, 0.1, m->hello, m->size);
    room_hidden(link);
}

// An update that brings every row asked for, from the `*served`th on, after any the last one hadn't the time to read
static void room_serve(room_link *link, const room_solo *m, uint32_t *served, const double now)
{
    link->batch = m->rows + *served - link->queued;
    link->queued += link->next - *served;
    *served = link->next;
    purr_session_update(link->s, now);
}

// All of it ran: the relay puts the player on its clock, and the first tick with them in it comes
static void room_let_in(room_link *link, room_solo *m, const double now, room_lead *lead)
{
    room_more(link, now, m->count, m->chain, 1);
    const uint8_t join[] = {1, 0, 1, 3, 0};
    room_world world = m->world;
    world.numbered = world.active = 3;
    world.tick++;
    world.score++;
    uint8_t chain[32];
    memcpy(chain, m->chain, sizeof chain);
    const room_record live = room_next(&world, join, sizeof join, false, chain);
    room_deliver(link, now + 0.02, live.bytes, live.size);
    if (lead) PURR_CHECK(!lead->work);
    PURR_CHECK(!link->closes && link->reports == 1 && link->hash == room_full_hash(&world));
    PURR_CHECK(link->changes == 1 && link->active == 3 && !link->rejoined);
}

static purr_game room_costly(void)
{
    purr_game game = room_extended();
    game.start_events = room_old_start;
    game.tick = room_costly_tick;
    game.tick_events = room_costly_events;
    room_clock_ns = room_costly_ticks = room_costly_turn = 0;
    return game;
}

// With a thread to lead them, no update runs a tick this player missed, however many there are, and none waits for one
PURR_TEST(consensus_session_runs_the_ticks_it_missed_beside_the_frames)
{
    room_solo m = room_solo_match(3000);
    const purr_game game = room_costly();
    room_lead lead = {0};
    const purr_jobs jobs = room_pool(&lead);
    room_link link;
    room_come_late(&link, &game, &m, &jobs, room_clock);
    PURR_CHECK(purr_session_comes_late(link.s));
    uint32_t served = 0, most = 0, updates = 0;
    while (room_costly_ticks < m.count) {
        const uint32_t ran = room_costly_ticks;
        room_serve(&link, &m, &served, 0.1 + ++updates / 60.0);
        room_hidden(&link);
        PURR_REQUIRE(!link.closes && updates < 100);
        PURR_CHECK(room_costly_ticks == ran && !link.queued);
        if (link.next - ran > most) most = link.next - ran;
        PURR_CHECK(link.next - ran <= 1024u);
        room_lead_run(&lead); // Through all of them before the next frame: it has too little to do
    }
    PURR_CHECK(most == 1024u && updates < 12u); // So it asks further ahead, up to eight pages
    PURR_CHECK(lead.handed <= updates);
    purr_session_update(link.s, 0.1 + ++updates / 60.0);
    PURR_CHECK(link.cursor == m.count && link.next == m.count && purr_session_comes_late(link.s));
    room_let_in(&link, &m, 0.2 + updates / 60.0, &lead);
    PURR_CHECK(!purr_session_comes_late(link.s));
    PURR_CHECK(room_costly_ticks == m.count + 1u && room_clock_ns == 1250000ull * room_costly_ticks);
    purr_session_destroy(link.s);
    free(m.rows);
}

// A game whose ticks take long is never short of any, and asks for no more than two pages ahead: the relay goes by what
// was asked for in telling that a player is too slow to run them all
PURR_TEST(consensus_session_asks_no_further_ahead_than_its_ticks_need)
{
    room_solo m = room_solo_match(2000);
    const purr_game game = room_costly();
    room_lead lead = {0};
    const purr_jobs jobs = room_pool(&lead);
    room_link link;
    room_come_late(&link, &game, &m, &jobs, room_clock);
    PURR_CHECK(link.pulls == 2 && link.next == 256);
    room_costly_turn = 16; // Of a frame's time
    uint32_t served = 0;
    for (uint32_t updates = 1; room_costly_ticks < m.count; updates++) {
        const uint32_t ran = room_costly_ticks;
        room_serve(&link, &m, &served, 0.1 + updates / 60.0);
        PURR_REQUIRE(!link.closes && updates < 500);
        PURR_CHECK(link.next - ran <= 256u && (link.next == m.count || link.next - ran >= 128u));
        room_lead_run(&lead);
        PURR_CHECK(room_costly_ticks == ran + 16u); // Never short of any
    }
    purr_session_destroy(link.s);
    free(m.rows);
}

// Whatever ends a join, or starts it over, with the thread on its ticks has it back first
PURR_TEST(consensus_session_takes_its_ticks_back_before_the_join_ends_or_starts_over)
{
    for (uint32_t how = 0; how < 5; how++) {
        room_solo m = room_solo_match(600);
        const purr_game game = room_costly();
        room_lead lead = {0};
        const purr_jobs jobs = room_pool(&lead);
        room_link link;
        room_come_late(&link, &game, &m, &jobs, room_clock);
        uint32_t served = 0;
        room_serve(&link, &m, &served, 0.12);
        room_lead_run(&lead);
        room_serve(&link, &m, &served, 0.13); // Asks for more
        room_serve(&link, &m, &served, 0.14);
        const uint32_t ran = room_costly_ticks;
        PURR_REQUIRE(ran == 256 && lead.work && !link.closes);
        const uint32_t waited = lead.waited;
        if (how == 0) {
            purr_session_destroy(link.s);
        } else if (how == 1) {
            purr_session_leave(link.s);
        } else if (how == 2 || how == 3) { // The match ended, or its players disagree on it
            const uint8_t over = how == 2 ? 0x88 : 0x89;
            room_deliver(&link, 0.16, &over, 1);
            PURR_CHECK(link.closes == 1);
            PURR_CHECK(purr_session_status_of(link.s).client.reason == (how == 2 ? PURR_DISCONNECT_ENDED : PURR_DISCONNECT_FAILED));
        } else {
            // From the first tick again, with none of what ran before
            room_deliver(&link, 0.16, m.hello, m.size);
            PURR_REQUIRE(!link.closes && link.cursor == 128 && link.next == 256);
            room_hidden(&link);
        }
        // Without any more of them run: it's asked to stop, and waited for no longer than the one it's in
        PURR_CHECK(!lead.work && lead.waited == waited + 1u && room_costly_ticks == ran);
        if (how == 4) {
            room_costly_ticks = served = 0;
            for (uint32_t updates = 1; room_costly_ticks < m.count; updates++) {
                room_serve(&link, &m, &served, 0.16 + updates / 60.0);
                PURR_REQUIRE(!link.closes && updates < 100);
                room_lead_run(&lead);
            }
            purr_session_update(link.s, 1.0);
            room_let_in(&link, &m, 1.02, &lead);
        }
        if (how) purr_session_destroy(link.s);
        free(m.rows);
    }
}

// The bar goes on evenly while the match does too, never back, and is full once the player is in
PURR_TEST(consensus_session_says_how_far_a_late_join_is)
{
    room_solo m = room_solo_match(3000);
    const purr_game game = room_costly();
    room_lead lead = {0};
    const purr_jobs jobs = room_pool(&lead);
    room_link link;
    room_come_late(&link, &game, &m, &jobs, room_clock);
    PURR_CHECK(purr_session_status_of(link.s).client.join_progress < 0.1f);
    room_costly_turn = 100; // The match closes three ticks in the same time
    uint32_t served = 0, updates = 0;
    float last = 0.0f, half = 0.0f;
    bool again = false;
    while (room_costly_ticks < m.count) {
        room_serve(&link, &m, &served, 0.1 + ++updates / 20.0);
        const float now = purr_session_status_of(link.s).client.join_progress;
        PURR_REQUIRE(!link.closes && updates < 200);
        PURR_CHECK(now >= last && now < 1.0f);
        if (updates == 15) half = now;
        if (updates == 20 && !again) {
            // It starts over, from the first tick again: what's left takes as long as it did, and the bar stays
            again = true;
            PURR_CHECK(now > 0.55f && now < 0.65f);
            room_deliver(&link, 0.1 + updates / 20.0, m.hello, m.size);
            room_costly_ticks = served = 0;
            PURR_CHECK(purr_session_status_of(link.s).client.join_progress == now);
        }
        last = now;
        room_lead_run(&lead);
    }
    PURR_CHECK(half > 0.4f && half < 0.5f && updates >= 49u);
    purr_session_update(link.s, 0.1 + ++updates / 20.0);
    PURR_CHECK(purr_session_status_of(link.s).client.join_progress > 0.95f);
    room_let_in(&link, &m, 0.2 + updates / 20.0, &lead);
    PURR_CHECK(purr_session_status_of(link.s).client.join_progress == 1.0f);
    purr_session_destroy(link.s);
    free(m.rows);
}

// How this machine joins is its own to say: a world of another player's never gets in where it takes none, whatever the
// relay does
PURR_TEST(consensus_session_takes_no_players_world_where_it_checks_all)
{
    const room_checkpoint base = {.world = {.seed = 87, .tick = 300, .active = 3, .numbered = 3}, .chain = {0x78}};
    uint8_t hello[192];
    const uint32_t size = room_offer(hello, 3, 2, 601, 300, base.chain, &base);
    const struct {
        int32_t game, said;
        bool takes;
    } joins[] = {{0, 0, true}, {60, 0, true}, {PURR_LATE_JOIN_NEVER, 0, true}, {PURR_LATE_JOIN_ALWAYS, 0, false},
                 {0, PURR_LATE_JOIN_ALWAYS, false}, {PURR_LATE_JOIN_ALWAYS, 5, true}, {PURR_LATE_JOIN_ALWAYS, PURR_LATE_JOIN_NEVER, true}};
    for (uint32_t i = 0; i < sizeof joins / sizeof *joins; i++) {
        purr_game game = room_extended();
        game.late_join = joins[i].game;
        room_link link = {.limit = 601};
        link.s = purr_session_create(&(purr_session_desc){.game = &game, .sample = room_sample, .user = &link});
        purr_session_set_late_join(link.s, joins[i].said);
        PURR_CHECK(purr_session_late_join(link.s) == (joins[i].said ? joins[i].said : joins[i].game ? joins[i].game : 20));
        purr_session_join_consensus(link.s, (purr_transport){.self = &link, .send = room_send, .receive = room_receive,
                                                             .close = room_close}, purr_loopback_address(1), NULL, 0);
        purr_session_update(link.s, 0);
        room_deliver(&link, 0.1, hello, size);
        room_hidden(&link);
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(link.closes == !joins[i].takes && !link.pulls);
        if (!joins[i].takes) {
            PURR_CHECK(status.reason == PURR_DISCONNECT_FAILED && strstr(status.message, "Update the relay"));
        } else {
            // Half of it is here: a bar has that for a quarter of the way
            uint8_t bytes[ROOM_SNAPSHOT] = {0};
            memcpy(bytes, &base.world, sizeof base.world);
            room_chunks(&link, 300, bytes, sizeof bytes, sizeof bytes / 2 / 1024 * 1024);
            const float part = purr_session_status_of(link.s).client.join_progress;
            PURR_CHECK(part > 0.15f && part < 0.3f);
        }
        purr_session_destroy(link.s);
    }
}

PURR_TEST(consensus_session_says_why_a_late_player_cant_be_in)
{
    static const char *const says[] = {"disagree on this match's history", "too long to check", "too slow", "code was changed",
                                       "work out whose is right", "couldn't give", NULL};
    for (uint32_t why = 0; why <= 6; why++) {
        room_solo m = room_solo_match(300);
        const purr_game game = room_costly();
        room_link link;
        room_come_late(&link, &game, &m, NULL, room_clock);
        if (why < 6) {
            room_deliver(&link, 0.12, (const uint8_t[]){0x89, (uint8_t)why}, why ? 2u : 1u);
        } else {
            // Two others say one hash of a tick, and its inputs lead to another here
            m.rows[40].bytes[2] ^= 1;
            uint32_t served = 0;
            for (uint32_t updates = 1; !link.closes; updates++) {
                room_serve(&link, &m, &served, 0.1 + updates / 60.0);
                PURR_REQUIRE(updates < 100);
            }
        }
        room_hidden(&link);
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(link.closes == 1 && status.reason == PURR_DISCONNECT_FAILED);
        PURR_CHECK(strstr(status.message, why < 6 ? says[why] : "have another world"));
        PURR_CHECK(strstr(status.message, "oin") || strstr(status.message, "Open a new room"));
        PURR_CHECK(strlen(status.message) < PURR_MESSAGE_BYTES - 1u);
        purr_session_destroy(link.s);
        free(m.rows);
    }
}

static uint32_t room_last_point;

static bool room_scored_enough(const void *world)
{
    return ((const room_world *)world)->score >= room_last_point;
}

// What the thread finds in a tick is this machine's to say, in the update after: a world that isn't the room's, and a
// match that ended by its own rules
PURR_TEST(consensus_session_says_what_its_missed_ticks_came_to)
{
    for (uint32_t ends = 0; ends < 2; ends++) {
        room_solo m = room_solo_match(700);
        purr_game game = room_costly();
        room_last_point = 301;
        if (ends) game.ended = room_scored_enough;
        else m.rows[300].bytes[2] ^= 1; // Another world's hash
        room_lead lead = {0};
        const purr_jobs jobs = room_pool(&lead);
        room_link link;
        room_come_late(&link, &game, &m, &jobs, room_clock);
        uint32_t served = 0;
        for (uint32_t updates = 1; !link.closes; updates++) {
            room_serve(&link, &m, &served, 0.1 + updates / 60.0);
            PURR_REQUIRE(updates < 50);
            if (!link.closes) room_lead_run(&lead);
        }
        PURR_CHECK(room_costly_ticks == 301 && !lead.work);
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(status.reason == (ends ? PURR_DISCONNECT_ENDED : PURR_DISCONNECT_FAILED));
        if (ends) PURR_CHECK(served == m.count); // Told once the room's whole match is there, as it's the room's
        room_hidden(&link);
        purr_session_destroy(link.s);
        free(m.rows);
    }
}

// A scene that has to be prepared partway is, in the updates, and the ticks go on after it
PURR_TEST(consensus_session_prepares_between_the_ticks_it_missed)
{
    room_solo m = {.rows = calloc(400, sizeof *m.rows), .count = 400,
                   .world = {.seed = 87, .numbered = 1, .active = 1, .inputs = {1}}};
    PURR_REQUIRE(m.rows);
    const uint8_t first[] = {1, 0, 0, 0, 1, 1, 0}, same[] = {0, 1, 0};
    for (uint32_t t = 0; t < m.count; t++) {
        m.world.tick++;
        m.world.score++;
        m.rows[t] = room_next(&m.world, t ? same : first, t ? sizeof same : sizeof first, true, m.chain);
        if (!t) m.world.score = 7; // room_prepare's
    }
    m.size = room_offer(m.hello, 4, 1, m.count + 1u, m.count, m.chain, NULL);
    purr_game game = room_costly();
    game.pack_world = room_pack;
    game.unpack_world = room_unpack;
    game.prepare_pending = room_preparing;
    game.prepare = room_prepare;
    room_lead lead = {0};
    const purr_jobs jobs = room_pool(&lead);
    room_link link;
    room_come_late(&link, &game, &m, &jobs, room_clock);
    uint32_t served = 0, waits = 0, updates = 0;
    while (room_costly_ticks < m.count) {
        room_serve(&link, &m, &served, 10.0 * ++updates); // However long it takes, the room isn't what's silent
        room_hidden(&link);
        PURR_REQUIRE(!link.closes && updates < 100);
        if (!lead.work) waits++;
        room_lead_run(&lead);
    }
    PURR_CHECK(waits);
    purr_session_update(link.s, 10.0 * updates + 0.01);
    room_let_in(&link, &m, 10.0 * updates + 0.02, &lead);
    purr_session_destroy(link.s);
    free(m.rows);
}

#if defined(PURR_CONSENSUS_REAL_POOL)
#include "purr/platform.h"
#include "purr/time.h"

static uint32_t room_inside; // C's, which a tick and the program's own code share (atomic)

static void room_real_tick(void *world, const purr_jobs *jobs)
{
    PURR_CHECK(!__atomic_exchange_n(&room_inside, 1u, __ATOMIC_SEQ_CST)); // One tick at a time
    const uint64_t until = purr_time_now_ns() + 20000u;
    while (purr_time_now_ns() < until) {}
    room_tick(world, jobs);
    __atomic_store_n(&room_inside, 0u, __ATOMIC_SEQ_CST);
}

static void room_real_events(void *world, const purr_jobs *jobs, purr_event_log *events)
{
    (void)events;
    room_real_tick(world, jobs);
}

// ...with the platform's pool: whenever the thread is asked to stop, or left alone, the match is the same one
PURR_TEST(consensus_session_joins_late_on_the_pools_own_thread)
{
    const purr_jobs *pool = purr_platform_jobs();
    if (!pool || !pool->lead) return; // One core, or a page
    purr_game game = room_extended();
    game.start_events = room_old_start;
    game.tick = room_real_tick;
    game.tick_events = room_real_events;
    room_solo m = room_solo_match(3000);
    for (uint32_t round = 0; round < 24; round++) {
        const bool leaves = round % 4u == 3u, asks = round % 2u;
        room_link link;
        room_come_late(&link, &game, &m, pool, purr_time_now_ns);
        uint32_t served = 0, updates = 0;
        const uint64_t began = purr_time_now_ns();
        double now = 0.1;
        while (link.cursor < m.count && !(leaves && updates == round)) {
            updates++;
            now = 0.1 + (double)(purr_time_now_ns() - began) * 1e-9;
            room_serve(&link, &m, &served, now);
            PURR_REQUIRE(!link.closes && now < 20.0);
            if (asks && updates % 3u == 0) {
                purr_ticks_settle();
                for (uint32_t i = 0; i < 100; i++) PURR_CHECK(!__atomic_load_n(&room_inside, __ATOMIC_SEQ_CST));
            }
            const uint64_t frame = purr_time_now_ns() + 1000000u;
            while (purr_time_now_ns() < frame) purr_yield();
        }
        if (!leaves) room_let_in(&link, &m, now + 0.01, NULL);
        purr_session_destroy(link.s);
        PURR_CHECK(!__atomic_load_n(&room_inside, __ATOMIC_SEQ_CST));
    }
    free(m.rows);
}
#endif

// Produce a real donor checkpoint with a virtual clock. The fourth seat
// leaves after sending five commands. Invalid commands consume relay numbers
// but leave the game sequence alone. Two inputs change just before packing.
static void room_long_match(room_checkpoint *base)
{
    purr_game game = room_extended();
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = 54392;
    uint8_t hello[192], upload[ROOM_SNAPSHOT];
    link.upload = upload;
    link.capacity = sizeof upload;
    const uint32_t n = room_offer(hello, 4, 1, link.limit, 0, base->chain, NULL);
    room_deliver(&link, 0.1, hello, n);
    PURR_REQUIRE(!link.closes);
    room_world world = {.seed = 87, .numbered = 15, .active = 15};
    for (uint32_t t = 0; t < 54000; t++) {
        const uint8_t join[] = {4, 0, 0, 0, 1, 0, 2, 0, 3, 15, 0}, same[] = {0, 7, 0};
        const uint8_t leave[] = {1, 1, 3, 7, 0}, held[] = {0, 4, 1, 1, 1, 2, 0};
        uint8_t command[] = {0, 15, 1, 0, 0, 1, 0};
        const uint8_t *body = same;
        uint32_t size = sizeof same;
        if (!t) {
            body = join;
            size = sizeof join;
        } else if (t <= 8) {
            const uint8_t values[] = {255, 8, 9, 255, 9, 255, 9, 255};
            const uint8_t player = t <= 3 ? 0 : 3;
            const uint8_t value = values[t - 1];
            command[3] = player;
            command[4] = (uint8_t)++base->wire[player];
            command[6] = value;
            body = command;
            size = sizeof command;
            if (value != 255) {
                world.sequence[player]++;
                world.score += value;
            }
        } else if (t == 9) {
            body = leave;
            size = sizeof leave;
            world.active = 7;
        } else if (t == 53999) {
            body = held;
            size = sizeof held;
            world.inputs[0] = 1;
            world.inputs[1] = 2;
            world.score += 5;
        }
        world.tick++;
        const room_record tick = room_next(&world, body, size, false, base->chain);
        room_deliver(&link, 0.25 + t / 60.0, tick.bytes, tick.size);
        PURR_REQUIRE(!link.closes && link.reports == world.tick && link.hash == room_full_hash(&world));
    }
    room_request(&link, 900.24, world.tick, link.hash);
    purr_session_update(link.s, 900.26);
    uint8_t expected[ROOM_SNAPSHOT] = {0};
    memcpy(expected, &world, sizeof world);
    purr_session_destroy(link.s);
    PURR_REQUIRE(link.offset == sizeof upload && !memcmp(upload, expected, sizeof upload));
    memcpy(&base->world, upload, sizeof base->world);
}

PURR_TEST(consensus_session_rejoins_after_fifteen_minutes_from_a_verified_snapshot_and_paged_history)
{
    room_checkpoint base = {0};
    room_long_match(&base);
    PURR_REQUIRE(base.world.tick == 54000 && base.world.sequence[3] == 2 && base.wire[3] == 5);
    room_world world = base.world;
    uint8_t chain[32], hello[192], next[32];
    memcpy(chain, base.chain, 32);
    // The clock closes another 129 ticks during the first pull, then
    // one more while the last page is in flight.
    room_record history[390];
    uint32_t n = 0;
    for (uint32_t i = 0; i < 390; i++) {
        const uint8_t first[] = {0, 6, 1, 1, 1, 0, 4, 1, 4}, same[] = {0, 7, 0};
        if (!i) {
            world.sequence[0]++;
            world.score += 4;
        }
        world.tick++;
        world.score += 5; // Last held samples are still 1 and 2.
        history[i] = room_next(&world, i ? same : first, i ? sizeof same : sizeof first, true, chain);
        if (i == 259) n = room_offer(hello, 4, 3, 54392, world.tick, chain, &base);
        if (i == 388) memcpy(next, chain, 32);
    }
    purr_game game = room_extended();
    game.hear_arrived = room_arrived;
    game.start_events = room_old_start;
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = 54392;
    link.first_report = world.tick;
    link.first_input = world.tick + 1;
    link.old_commands = 5;
    purr_event_log *events = purr_session_events(link.s);
    room_deliver(&link, 0.1, hello, n);
    room_hidden(&link);
    PURR_REQUIRE(!link.pulls && !link.closes);
    // Never use an in-flight download as a source for another player.
    room_request(&link, 0.101, base.world.tick, room_full_hash(&base.world));
    PURR_CHECK(link.declines == 1 && !link.parts && !link.pulls);
    room_download(&link, &base.world);
    PURR_REQUIRE(link.pulls == 2 && link.cursor == 54128);
    room_page(&link, 0.12, history, 128, 54128, false);
    room_page(&link, 0.13, history + 128, 128, 54256, false);
    room_page(&link, 0.14, history + 256, 4, 54260, false);
    room_more(&link, 0.15, 54389, next, false);
    room_page(&link, 0.16, history + 260, 128, 54388, false);
    room_page(&link, 0.17, history + 388, 1, 54389, false);
    room_more(&link, 0.18, world.tick, chain, true);
    room_page(&link, 0.19, history + 389, 1, 0, true);
    PURR_REQUIRE(!link.closes && link.pulls == 6);

    const uint8_t rejoin[] = {1, 0, 3, 15, 0};
    world.active = 15;
    world.tick++;
    world.score += 5;
    room_record live = room_next(&world, rejoin, sizeof rejoin, false, chain);
    room_deliver(&link, 0.2, live.bytes, live.size);
    const purr_client_status status = purr_session_status_of(link.s).client;
    PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED && status.player.id == 4 && status.verified_tick == world.tick);
    PURR_CHECK(link.reports == 1 && link.changes == 1 && link.active == 15 && link.rejoined == 8);
    PURR_CHECK(link.hash == room_full_hash(&world));
    uint32_t at = 0;
    const purr_heard *shown = purr_event_log_next(events, &at);
    const purr_heard *current = purr_event_log_next(events, &at);
    PURR_CHECK(events->count == 2 && shown && shown->event == 2 && shown->same == 54390);
    PURR_CHECK(current && current->tick == 54390 && current->as == PURR_HEARD_VERIFIED);
    PURR_CHECK(purr_session_send_command(link.s, (const uint8_t[]){3}, 1));
    purr_session_update(link.s, 0.201);
    PURR_CHECK(link.commands == 1);
    const uint8_t command[] = {0, 15, 1, 3, 6, 1, 3};
    world.sequence[3]++;
    world.tick++;
    world.score += 8;
    live = room_next(&world, command, sizeof command, false, chain);
    room_deliver(&link, 0.22, live.bytes, live.size);
    PURR_CHECK(link.hash == room_full_hash(&world) && link.inputs == 1 && link.reports == 2);
    room_seal(&link, 0.23, chain);
    purr_session_destroy(link.s);
}

static int32_t room_wrong_time(const void *world)
{
    return room_time(world) + 1;
}

// A checkpoint exactly at admission needs no historical ticks. Rejecting
// any part of it must reset the cursor and replay the original commands.
PURR_TEST(consensus_session_discards_all_snapshot_state_before_falling_back_to_the_seed)
{
    room_checkpoint base = {
        .world = {.seed = 87, .tick = 1, .active = 3, .numbered = 3, .score = 4, .sequence = {1}},
        .wire = {2},
    };
    const uint8_t first[] = {2, 0, 0, 0, 1, 3, 2, 0, 1, 1, 255, 0, 2, 1, 4};
    const room_record record = room_next(&base.world, first, sizeof first, true, base.chain);
    for (uint32_t fault = 0; fault <= 4; fault++) {
        purr_game game = room_extended();
        uint8_t hello[192], chain[32];
        memcpy(chain, base.chain, sizeof chain);
        const uint32_t n = room_offer(hello, 3, 2, 216000, 1, chain, &base);
        switch (fault) {
        case 1: hello[n - 1] ^= 1; break; // Corrupted transfer digest.
        case 2: hello[88] ^= 1; break; // Intact bytes but wrong corroborated world hash.
        case 3: hello[100] = 0; break; // Fewer wire positions than applied commands.
        case 4: game.world_tick = room_wrong_time; break;
        }
        room_link link;
        room_open(&link, &game);
        link.sample = 0;
        link.limit = 216000;
        link.first_report = 1;
        link.first_input = 2;
        room_deliver(&link, 0.1, hello, n);
        room_download(&link, &base.world);
        PURR_REQUIRE(!link.closes && link.cursor == (fault ? 0u : 1u));
        if (fault) room_page(&link, 0.12, &record, 1, 1, false);
        room_more(&link, 0.13, 1, chain, true);
        PURR_REQUIRE(!link.closes && link.pulls == (fault ? 2u : 1u));
        room_world world = base.world;
        world.tick++;
        world.active = world.numbered = 7;
        world.sequence[0]++;
        world.score += 3;
        const uint8_t join[] = {1, 0, 2, 7, 1, 0, 3, 1, 3};
        const room_record live = room_next(&world, join, sizeof join, false, chain);
        room_deliver(&link, 0.15, live.bytes, live.size);
        PURR_CHECK(!link.closes && link.reports == 1 && link.hash == room_full_hash(&world));
        PURR_CHECK(link.active == 7 && !link.rejoined);
        purr_session_destroy(link.s);
    }
}

PURR_TEST(consensus_session_refuses_untrusted_snapshot_headers_chunks_and_history)
{
    uint8_t hello[192], chain[32] = {0};
    const uint32_t n = room_offer(hello, 4, 3, 601, 0, chain, NULL);
    const uint8_t invalid[][2] = {
        {2, 1}, {2, 5}, {2, 9}, // Too few seats, more than the game provides, more than the wire allows.
        {3, 4}, {11, 1}, {20, 1}, // Bad slot, impossible duration, nonzero chain before tick one.
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; i++) {
        const uint8_t index = invalid[i][0], previous = hello[index];
        hello[index] = invalid[i][1];
        room_refuse_prefix(hello, n, NULL, 0, PURR_DISCONNECT_FAILED);
        hello[index] = previous;
    }
    const room_checkpoint base = {
        .world = {.seed = 87, .tick = 1, .active = 3, .numbered = 3}, .chain = {0x78},
    };
    const uint32_t size = room_offer(hello, 4, 3, 601, 1, base.chain, &base);
    const uint8_t malformed[][2] = {
        {52, 2}, {97, 1}, {98, 2}, {98, 7}, {99, 2}, // Future base, missing player, invalid witnesses or donor.
        {100, 255}, {108, 1}, {119, 1}, // Impossible command sequence, unseen sender, oversized allocation.
    };
    for (size_t i = 0; i < sizeof malformed / sizeof *malformed; i++) {
        const uint8_t index = malformed[i][0], previous = hello[index];
        hello[index] = malformed[i][1];
        room_refuse_prefix(hello, size, NULL, 0, PURR_DISCONNECT_FAILED);
        hello[index] = previous;
    }
    room_refuse_prefix(hello, size - 1, NULL, 0, PURR_DISCONNECT_FAILED);
    room_refuse_prefix(hello, size, NULL, 0, PURR_DISCONNECT_TIMED_OUT);
    for (uint32_t fault = 0; fault < 3; fault++) {
        room_link link;
        purr_game game = room_extended();
        room_open(&link, &game);
        room_deliver(&link, 0.1, hello, size);
        PURR_REQUIRE(!link.closes);
        uint8_t chunk[1033] = {0x86, 1};
        if (!fault) room_deliver(&link, 0.11, chunk, sizeof chunk); // Duplicate offset.
        if (fault == 1) chunk[1] = 2; // Different boundary.
        room_deliver(&link, 0.12, chunk, fault == 2 ? sizeof chunk - 1 : sizeof chunk);
        room_hidden(&link);
        PURR_CHECK(!link.pulls && link.closes == 1 && purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_FAILED);
        purr_session_destroy(link.s);
    }
    const uint8_t first[] = {2, 0, 0, 0, 1, 3, 0};
    const room_record record = room_next(&base.world, first, sizeof first, true, chain);
    for (uint32_t fault = 0; fault < 6; fault++) {
        room_record bad = record;
        const uint32_t count = room_offer(hello, 4, 3, 601, 1, chain, NULL);
        switch (fault) {
        case 0: bad.bytes[1] = 2; break; // Disputed.
        case 1: bad.bytes[2] ^= 1; break; // Historical world hash.
        case 2: hello[20] ^= 1; break; // History chain.
        case 3: bad.bytes[0] = 0x82; break; // Live before catch-up.
        case 4: bad = (room_record){{0x88}, 1}; break; // The clock reached the limit before the pull.
        case 5: bad = (room_record){{0x89}, 1}; break; // A late dispute invalidated a requested page.
        }
        purr_game game = room_extended();
        room_link link;
        room_open(&link, &game);
        link.batch = &bad;
        link.queued = 1;
        room_deliver(&link, 0.1, hello, count);
        room_hidden(&link);
        const purr_disconnect_reason reason = fault == 4 ? PURR_DISCONNECT_ENDED : PURR_DISCONNECT_FAILED;
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(link.closes == 1 && link.pulls == 1);
        PURR_CHECK(status.reason == reason);
        if (fault == 0 || fault == 5) PURR_CHECK(strstr(status.message, "disagree") && strstr(status.message, "new room"));
        purr_session_destroy(link.s);
    }
}

PURR_TEST(consensus_session_takes_the_only_players_world)
{
    const room_checkpoint base = {
        .world = {.seed = 87, .tick = 1, .active = 1, .numbered = 1, .inputs = {4}}, .chain = {0x78},
    };
    uint8_t hello[192];
    const uint32_t size = room_offer(hello, 4, 3, 601, 1, base.chain, &base);
    purr_game game = room_extended();
    room_link link;
    room_open(&link, &game);
    room_deliver(&link, 0.1, hello, size);
    room_hidden(&link);
    PURR_CHECK(!link.closes && !link.pulls);
    room_download(&link, &base.world);
    PURR_CHECK(!link.closes && link.pulls == 1 && link.cursor == 1);
    purr_session_destroy(link.s);
    // One witness of a room two were in isn't enough.
    hello[96] = hello[97] = 3;
    room_refuse_prefix(hello, size, NULL, 0, PURR_DISCONNECT_FAILED);
}

// What the relay asks of a player for a world that passes through it: as far as its readers have taken it, and a
// little more. More comes later, and nothing says stop.
static void room_pass(room_link *link, double now, uint32_t boundary, uint64_t hash, uint32_t credit)
{
    uint8_t bytes[21];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_u8(&w, 0x85);
    purr_write_u32(&w, boundary);
    purr_write_u64(&w, hash);
    purr_write_u32(&w, PURR_CONSENSUS_WORLD_BYTES);
    purr_write_u32(&w, credit);
    link->boundary = boundary;
    room_deliver(link, now, bytes, w.size);
}

// Four players for 1200 ticks; slot 1 is lost after tick 320, leaves at 322 and comes back at 330.
static const uint8_t *room_turn(uint32_t t, room_world *world, uint32_t *n)
{
    static const uint8_t join[] = {4, 0, 0, 0, 1, 0, 2, 0, 3, 15, 0}, leave[] = {1, 1, 1, 13, 0};
    static const uint8_t back[] = {1, 0, 1, 15, 0}, all[] = {0, 15, 0}, three[] = {0, 13, 0};
    world->tick++;
    if (t == 322) world->active = 13;
    if (t == 330) world->active = 15;
    const uint8_t *body = !t ? join : t == 322 ? leave : t == 330 ? back : t > 322 && t < 330 ? three : all;
    *n = body == join ? sizeof join : body == all || body == three ? 3u : 5u;
    return body;
}

static void room_reopen(room_link *link, double now)
{
    purr_session *s = link->s;
    *link = (room_link){.s = s, .limit = link->limit};
    const purr_transport network = {.self = link, .send = room_send, .receive = room_receive, .close = room_close};
    purr_session_join_consensus(s, network, purr_loopback_address(1), NULL, now);
    purr_session_update(s, now);
}

PURR_TEST(consensus_session_gives_a_passing_world_as_far_as_the_relay_says)
{
    purr_game game = room_extended();
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = 400;
    uint8_t hello[192], chain[32] = {0}, upload[ROOM_SNAPSHOT], expected[ROOM_SNAPSHOT] = {0};
    link.upload = upload;
    link.capacity = sizeof upload;
    room_deliver(&link, 0.1, hello, room_offer(hello, 4, 1, link.limit, 0, chain, NULL));
    room_world world = {.seed = 87, .numbered = 15, .active = 15};
    uint64_t marked = 0;
    double now = 0;
    for (uint32_t t = 0; t < 310; t++) {
        uint32_t n;
        const uint8_t *body = room_turn(t, &world, &n);
        const room_record tick = room_next(&world, body, n, false, chain);
        now = 0.25 + t / 60.0;
        room_deliver(&link, now, tick.bytes, tick.size);
        PURR_REQUIRE(!link.closes && link.reports == world.tick && link.hash == room_full_hash(&world));
        if (world.tick == 300) {
            marked = link.hash;
            memcpy(expected, &world, sizeof world);
        }
    }
    room_pass(&link, now, 300, marked, 2048);
    PURR_CHECK(link.parts == 2 && link.offset == 2048);
    purr_session_update(link.s, now + 1.0);
    PURR_CHECK(link.parts == 2); // Its readers haven't taken more
    room_pass(&link, now + 1.0, 300, marked, 3072);
    PURR_CHECK(link.parts == 3 && link.offset == 3072);
    room_pass(&link, now + 1.0, 300, marked, 0);
    purr_session_update(link.s, now + 2.0);
    PURR_CHECK(link.parts == 3 && !link.declines);
    // Asked again, it starts over and gives all of it
    link.offset = link.parts = 0;
    room_pass(&link, now + 2.0, 300, marked, 1u << 20);
    purr_session_update(link.s, now + 2.01);
    PURR_CHECK(link.parts == 5 && link.offset == sizeof upload && !memcmp(upload, expected, sizeof upload));
    // A word for more that crossed the last of it isn't a new ask; the relay's end to it lets the same be asked again
    room_pass(&link, now + 2.02, 300, marked, 2u << 20);
    purr_session_update(link.s, now + 2.03);
    PURR_CHECK(link.parts == 5 && !link.declines);
    room_pass(&link, now + 2.04, 300, marked, 0);
    link.offset = link.parts = 0;
    room_pass(&link, now + 2.05, 300, marked, 1u << 20);
    purr_session_update(link.s, now + 2.06);
    PURR_CHECK(link.parts == 5 && link.offset == sizeof upload && !link.declines && !link.closes);
    purr_session_destroy(link.s);
}

// Back from a lost connection, the player says the world it had at the last 300th tick. The relay starts it there
// when it is this room's, also after it began passing it another's or began it at the first tick; it may pass another's
// instead, or turn it away.
PURR_TEST(consensus_session_comes_back_from_a_lost_connection_with_its_own_world)
{
    for (uint32_t way = 0; way < 8; way++) {
        purr_game game = room_extended();
        if (way == 6) game.late_join = PURR_LATE_JOIN_ALWAYS; // It takes nobody else's, and this one is its own
        room_link link;
        room_open(&link, &game);
        link.sample = 0;
        link.limit = 1200;
        uint8_t hello[192], chain[32] = {0}, marked[32];
        room_deliver(&link, 0.1, hello, room_offer(hello, 4, 1, link.limit, 0, chain, NULL));
        room_world world = {.seed = 87, .numbered = 15, .active = 15}, at_mark = {0};
        double now = 0;
        for (uint32_t t = 0; t < 320; t++) {
            uint32_t n;
            const uint8_t *body = room_turn(t, &world, &n);
            const room_record tick = room_next(&world, body, n, false, chain);
            now = 0.25 + t / 60.0;
            room_deliver(&link, now, tick.bytes, tick.size);
            PURR_REQUIRE(!link.closes && link.reports == world.tick && link.hash == room_full_hash(&world));
            if (world.tick == 300) {
                at_mark = world;
                memcpy(marked, chain, sizeof marked);
            }
        }
        if (way == 5) purr_session_leave(link.s);
        else purr_session_room_lost(link.s, "");
        PURR_CHECK(link.closes == 1);
        // The ticks it missed, from the 300th
        room_world after = at_mark;
        uint8_t later[32];
        memcpy(later, marked, sizeof later);
        room_record rows[30];
        for (uint32_t t = 300; t < 330; t++) {
            uint32_t n;
            const uint8_t *body = room_turn(t, &after, &n);
            rows[t - 300] = room_next(&after, body, n, true, later);
        }
        now += 0.5;
        room_reopen(&link, now);
        link.sample = 0;
        link.first_report = 330;
        link.first_input = 331;
        room_hidden(&link);
        if (way == 5) {
            PURR_CHECK(link.hellos == 1 && !link.claims); // Its player went: nothing to come back with
            purr_session_destroy(link.s);
            continue;
        }
        PURR_REQUIRE(link.hellos == 1 && link.claims == 1 && link.claim_tick == 300);
        PURR_CHECK(link.claim_hash == room_full_hash(&at_mark) && !memcmp(link.claim_chain, marked, 32));
        room_checkpoint base = {.world = at_mark};
        memcpy(base.chain, marked, sizeof marked);
        if (way == 4) base.chain[0] ^= 1;
        const uint32_t size = room_offer(hello, 4, 1, link.limit, 330, later, &base);
        uint8_t own[192], passing[192];
        memcpy(own, hello, size);
        memset(own + size - 36, 0, 36); // A size of nothing: its own
        memcpy(passing, hello, size);
        memset(passing + size - 32, 0, 32); // A digest of nothing: another's, as it's given
        if (way == 7) { // The first tick isn't asked for meanwhile: that would say its own world is wrong
            uint8_t seed[192];
            room_deliver(&link, now + 0.01, seed, room_offer(seed, 4, 1, link.limit, 330, later, NULL));
            purr_session_update(link.s, now + 0.02);
            PURR_CHECK(!link.pulls && !link.closes);
        }
        if (way == 0 || way == 4 || way == 6 || way == 7) room_deliver(&link, now + 0.02, own, size);
        if (way == 1) {
            room_deliver(&link, now + 0.01, passing, size);
            PURR_CHECK(!link.pulls && !link.closes);
            room_download(&link, &at_mark);
        }
        if (way == 2 || way == 3) {
            room_deliver(&link, now + 0.01, passing, size);
            uint8_t bytes[ROOM_SNAPSHOT] = {0};
            memcpy(bytes, &at_mark, sizeof at_mark);
            room_chunks(&link, 300, bytes, sizeof bytes, way == 2 ? 2048 : 1024);
            if (way == 2) room_deliver(&link, now + 0.02, own, size); // The relay heard the claim after it began
            else room_deliver(&link, now + 0.02, (const uint8_t[]){0x89}, 1);
        }
        room_hidden(&link);
        if (way >= 3 && way < 6) {
            const purr_client_status status = purr_session_status_of(link.s).client;
            PURR_CHECK(link.closes == 1 && status.reason == PURR_DISCONNECT_FAILED);
            if (way == 3) PURR_CHECK(strstr(status.message, "disagree") != NULL);
            purr_session_destroy(link.s);
            continue;
        }
        PURR_REQUIRE(!link.closes && link.pulls == 1 && link.cursor == 300);
        room_page(&link, now + 0.03, rows, 30, 330, false);
        room_more(&link, now + 0.04, 330, later, true);
        uint32_t n;
        const uint8_t *body = room_turn(330, &after, &n);
        const room_record live = room_next(&after, body, n, false, later);
        room_deliver(&link, now + 0.05, live.bytes, live.size);
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.player.id == 2 && status.verified_tick == 331);
        PURR_CHECK(!link.closes && link.reports == 1 && link.hash == room_full_hash(&after));
        purr_session_destroy(link.s);
    }
}

// A relay that says nothing of the world a player came back with, as one that doesn't know it any more: after a moment they
// play the match from its first tick.
PURR_TEST(consensus_session_plays_from_the_first_tick_where_its_own_world_is_none_of_the_rooms)
{
    const purr_game game = room_extended();
    room_link link;
    room_open(&link, &game);
    link.sample = 0;
    link.limit = 1200;
    uint8_t hello[192], chain[32] = {0};
    room_deliver(&link, 0.1, hello, room_offer(hello, 4, 1, link.limit, 0, chain, NULL));
    room_world world = {.seed = 87, .numbered = 15, .active = 15};
    double now = 0;
    for (uint32_t t = 0; t < 320; t++) {
        uint32_t n;
        const uint8_t *body = room_turn(t, &world, &n);
        const room_record tick = room_next(&world, body, n, false, chain);
        now = 0.25 + t / 60.0;
        room_deliver(&link, now, tick.bytes, tick.size);
        PURR_REQUIRE(!link.closes && link.reports == world.tick);
    }
    purr_session_room_lost(link.s, "");
    now += 0.5;
    room_reopen(&link, now);
    link.sample = 0;
    PURR_REQUIRE(link.hellos == 1 && link.claims == 1 && link.claim_tick == 300);
    room_deliver(&link, now + 0.01, hello, room_offer(hello, 4, 1, link.limit, 320, chain, NULL));
    purr_session_update(link.s, now + 0.9);
    PURR_CHECK(!link.pulls && !link.closes);
    link.next = 0;
    purr_session_update(link.s, now + 1.1);
    PURR_CHECK(link.pulls >= 1 && !link.closes);
    purr_session_destroy(link.s);
}

// A room of every seat, with the longest inputs and commands, at the game's own rate.
enum { WIDE_INPUT = 254, WIDE_RATE = 30, WIDE_TICKS = 24 * 60 * 60 * WIDE_RATE, WIDE_ROW = 18 * 1024 };
typedef struct wide_world {
    uint64_t active;
    uint32_t tick, seed, spare, sequence[64]; // No padding: the hash reads every byte
    uint8_t inputs[65][WIDE_INPUT];
    uint8_t said[WIDE_INPUT];
} wide_world;

static void wide_start(void *world, float dt, const void *start, uint32_t seed)
{
    PURR_CHECK(dt == 1.0f / WIDE_RATE && !start);
    ((wide_world *)world)->seed = seed;
}

static void wide_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    ((wide_world *)world)->tick++;
}

static void wide_copy(void *to, const void *from)
{
    memcpy(to, from, sizeof(wide_world));
}

static uint64_t wide_hash(const void *world)
{
    return purr_hash(world, sizeof(wide_world));
}

static void wide_joined(void *world, purr_player_id player)
{
    ((wide_world *)world)->active |= UINT64_C(1) << purr_player_index(player);
}

// What each player's network calls it, for a game that keeps it: a sum, so the world says every one came
static void wide_number(void *world, purr_player_id player, uint32_t number)
{
    PURR_CHECK(number == (uint32_t)purr_player_index(player) + 1u);
    ((wide_world *)world)->spare += number;
}

static void wide_left(void *world, purr_player_id player)
{
    wide_world *w = world;
    w->active &= ~(UINT64_C(1) << purr_player_index(player));
    memset(w->inputs[purr_player_index(player)], 0, WIDE_INPUT);
}

static void wide_input(void *world, purr_player_id player, const void *input)
{
    memcpy(((wide_world *)world)->inputs[purr_player_index(player)], input, WIDE_INPUT);
}

static bool wide_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (n != WIDE_INPUT) return false;
    memcpy(input, bytes, n);
    return true;
}

static uint32_t wide_write(const void *input, uint8_t *out, uint32_t capacity)
{
    if (capacity < WIDE_INPUT) return 0;
    memcpy(out, input, WIDE_INPUT);
    return WIDE_INPUT;
}

static void wide_get(const void *world, uint32_t slot, void *input)
{
    memcpy(input, ((const wide_world *)world)->inputs[slot], WIDE_INPUT);
}

static bool wide_predict(void *world, const purr_player_set *keep)
{
    (void)world;
    (void)keep;
    return false;
}

static bool wide_check(const uint8_t *bytes, uint32_t n, uint32_t *channel)
{
    if (channel) *channel = 0;
    return bytes && n == WIDE_INPUT;
}

static uint32_t wide_sequence(const void *world, purr_player_id player, uint32_t channel)
{
    (void)channel;
    return ((const wide_world *)world)->sequence[purr_player_index(player)];
}

static bool wide_command(void *world, purr_player_id player, uint32_t channel, uint32_t sequence,
                         const uint8_t *bytes, uint32_t n)
{
    wide_world *w = world;
    if (channel || n != WIDE_INPUT || sequence != ++w->sequence[purr_player_index(player)]) return false;
    memcpy(w->said, bytes, n);
    return true;
}

static const purr_game wide_game = {
    .simulation = room_build, .pure_start = true, .max_players = 64, .tick_rate = WIDE_RATE,
    .world_size = sizeof(wide_world), .start = wide_start, .tick = wide_tick, .hash_world = wide_hash,
    .copy_world = wide_copy, .player_joined = wide_joined, .player_left = wide_left,
    .input_size = WIDE_INPUT, .max_input_bytes = WIDE_INPUT, .set_input = wide_input, .read_input = wide_read,
    .write_input = wide_write, .world_input = wide_get, .predict_inputs = wide_predict, .let_go_inputs = wide_predict,
    .check_command = wide_check, .command_sequence = wide_sequence, .command = wide_command,
};

typedef struct wide_link {
    purr_session *s;
    bool differs;              // Its game sends an input as what differs (wide_differs)
    uint8_t sent[1024][5 + 255]; // ...each kept as it went, by its tick
    uint32_t sent_sizes[1024];
    uint8_t parts[24][1200];
    uint32_t sizes[24], at, count;
    uint32_t inputs, commands, reports, closes;
    uint64_t active;
    uint64_t hash;
} wide_link;

static void wide_sample(void *user, uint32_t tick, void *input)
{
    (void)user;
    memset(input, (int)(tick & 127u) + 1, WIDE_INPUT);
}

static void wide_send(void *self, purr_address to, const void *data, uint32_t size)
{
    (void)to;
    wide_link *link = self;
    const uint8_t *m = data;
    if (m[0] == 0x10 && link->differs) {
        const uint32_t tick = m[1] | (uint32_t)m[2] << 8;
        PURR_CHECK(tick < 1024u && !link->sent_sizes[tick]);
        memcpy(link->sent[tick], m, size);
        link->sent_sizes[tick] = size;
    } else if (m[0] == 0x10) {
        PURR_CHECK(size == 5u + WIDE_INPUT && m[5] == (m[1] & 127u) + 1u);
        link->inputs++;
    } else if (m[0] == 0x11) {
        PURR_CHECK(size == 5u + WIDE_INPUT);
        link->commands++;
    } else if (m[0] == 0x02) {
        purr_reader r = {m, size, 1, false};
        PURR_CHECK(size == 17);
        link->active = purr_read_u64(&r);
    } else if (m[0] == 0x13) {
        purr_reader r = {m, size, 5, false};
        link->hash = purr_read_u64(&r);
        link->reports++;
    }
}

static uint32_t wide_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    wide_link *link = self;
    if (link->at == link->count) return 0;
    const uint32_t size = link->sizes[link->at];
    PURR_CHECK(size <= capacity);
    memcpy(data, link->parts[link->at++], size);
    *from = purr_loopback_address(1);
    return size;
}

static void wide_close(void *self)
{
    ((wide_link *)self)->closes++;
}

// As the relay sends it: a message longer than 1,200 bytes in parts
static void wide_queue(wide_link *link, const uint8_t *bytes, uint32_t size)
{
    link->at = link->count = 0;
    if (size <= 1200u) {
        memcpy(link->parts[0], bytes, size);
        link->sizes[link->count++] = size;
        return;
    }
    for (uint32_t at = 0; at < size; at += 1199u) {
        const uint32_t n = size - at < 1199u ? size - at : 1199u;
        PURR_REQUIRE(link->count < 24u);
        link->parts[link->count][0] = at + n < size ? 0x8c : 0x8d;
        memcpy(link->parts[link->count] + 1, bytes + at, n);
        link->sizes[link->count++] = n + 1u;
    }
}

static void wide_open_game(wide_link *link, const purr_game *game, void (*sample)(void *, uint32_t, void *),
                           uint8_t players, uint32_t rate, uint8_t inline_size)
{
    *link = (wide_link){.differs = game->write_input_delta != NULL};
    link->s = purr_session_create(&(purr_session_desc){.game = game, .sample = sample, .user = link});
    const purr_transport network = {.self = link, .send = wide_send, .receive = wide_receive, .close = wide_close};
    purr_session_join_consensus(link->s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(link->s, 0);
    uint8_t hello[64];
    purr_writer w = {hello, sizeof hello, 0, false, false};
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, players, (uint8_t)(players - 1u)}, 4);
    purr_write_u32(&w, 87);
    purr_write_u32(&w, WIDE_TICKS);
    purr_write_u32(&w, rate);
    purr_write_u32(&w, 0);
    purr_write_bytes(&w, (const uint8_t[32]){0}, 32);
    purr_write_u32(&w, 0);
    if (inline_size) purr_write_u8(&w, inline_size);
    wide_queue(link, hello, w.size);
    purr_session_update(link->s, 0.1);
}

static void wide_open(wide_link *link, uint32_t rate, uint8_t inline_size)
{
    wide_open_game(link, &wide_game, wide_sample, 64, rate, inline_size);
}

static uint32_t wide_first(uint8_t row[WIDE_ROW], wide_world *world)
{
    purr_writer w = {row, WIDE_ROW, 0, false, false};
    *world = (wide_world){.seed = 87, .tick = 1, .active = UINT64_MAX};
    purr_write_u8(&w, 0x82);
    purr_write_varint(&w, 0);
    purr_write_u8(&w, 64);
    for (uint8_t p = 0; p < 64; p++) purr_write_bytes(&w, (const uint8_t[]){0, p}, 2);
    purr_write_u64(&w, 0); // Nobody late, a bit each
    for (uint32_t p = 0; p < 64; p++) {
        memset(world->inputs[p], (int)p + 40, WIDE_INPUT);
        purr_write_u8(&w, WIDE_INPUT);
        purr_write_bytes(&w, world->inputs[p], WIDE_INPUT);
    }
    memset(world->said, 9, WIDE_INPUT);
    world->sequence[50] = 1;
    purr_write_bytes(&w, (const uint8_t[]){1, 50, 1, WIDE_INPUT}, 4);
    purr_write_bytes(&w, world->said, WIDE_INPUT);
    PURR_CHECK(!w.overflow);
    return w.size;
}

PURR_TEST(consensus_session_plays_a_full_wide_room_whose_ticks_come_in_parts)
{
    static wide_link link;
    static wide_world world;
    uint8_t row[WIDE_ROW];
    const uint32_t size = wide_first(row, &world);
    wide_open(&link, WIDE_RATE, 255);
    PURR_REQUIRE(!link.closes && purr_session_status_of(link.s).client.player.id == 64);
    PURR_CHECK(purr_session_send_command(link.s, world.said, WIDE_INPUT));
    wide_queue(&link, row, size);
    PURR_CHECK(link.count > 13);
    // Another player's packet, beside the stream, between two of them
    memmove(link.parts + 4, link.parts + 3, sizeof link.parts[0] * (link.count - 3u));
    memmove(link.sizes + 4, link.sizes + 3, sizeof link.sizes[0] * (link.count - 3u));
    memcpy(link.parts[3], (const uint8_t[]){0x94, 2, 7, 0, 0, 0, 1}, 7);
    link.sizes[3] = 7;
    link.count++;
    purr_session_update(link.s, 0.25);
    PURR_CHECK(!link.closes && link.reports == 1 && link.active == UINT64_MAX && link.hash == wide_hash(&world));
    PURR_CHECK(link.inputs && link.commands == 1);
    // Everyone late, then the last seat and the ninth.
    const uint8_t rows[][12] = {{0x82, 1, 0, 255, 255, 255, 255, 255, 255, 255, 255, 0},
                                {0x82, 2, 0, 0, 1, 0, 0, 0, 0, 0, 128, 0}};
    wide_queue(&link, rows[0], sizeof rows[0]);
    purr_session_update(link.s, 0.25 + 1.0 / WIDE_RATE);
    world.tick++;
    PURR_CHECK(!link.closes && link.reports == 2 && link.hash == wide_hash(&world));
    purr_writer w = {row, sizeof row, 0, false, false};
    purr_write_bytes(&w, rows[1], 11);
    for (uint32_t p = 0; p < 64; p++) {
        if (p == 8 || p == 63) continue;
        memset(world.inputs[p], (int)p + 90, WIDE_INPUT);
        purr_write_u8(&w, WIDE_INPUT);
        purr_write_bytes(&w, world.inputs[p], WIDE_INPUT);
    }
    purr_write_u8(&w, 0);
    wide_queue(&link, row, w.size);
    purr_session_update(link.s, 0.25 + 2.0 / WIDE_RATE);
    world.tick++;
    PURR_CHECK(!link.closes && link.reports == 3 && link.hash == wide_hash(&world));
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_replay_accepts_the_relays_closed_decision_sizes)
{
    PURR_CHECK(purr_consensus_record_limit(1, 2, 4, false, false) == 1189);
    PURR_CHECK(purr_consensus_record_limit(1, 2, 1190, false, false) == 0);
    PURR_CHECK(purr_consensus_record_limit(1, 4, 1693, false, false) == 1693);
    PURR_CHECK(purr_consensus_record_limit(1, 64, 17053, false, false) == 17053);
    PURR_CHECK(purr_consensus_record_limit(1, 64, 17054, false, false) == 0);
    PURR_CHECK(purr_consensus_record_limit(600, 2, 600 * 1198, true, false) == 1198);
    PURR_CHECK(purr_consensus_record_limit(600, 2, 600 * 1198, false, false) == 0);
    PURR_CHECK(purr_consensus_record_limit(600, 2, 600 * 4 - 1, false, false) == 0);
    PURR_CHECK(purr_consensus_record_limit(1, 65, 4, false, false) == 0);
    // Compact (protocol 4): minimum is 2 bytes per tick; legacy+compact is refused.
    PURR_CHECK(purr_consensus_record_limit(1, 2, 2, false, true) == 1189);
    PURR_CHECK(purr_consensus_record_limit(1, 2, 1, false, true) == 0);
    PURR_CHECK(purr_consensus_record_limit(600, 2, 600 * 2, false, true) == 1189);
    PURR_CHECK(purr_consensus_record_limit(600, 2, 600 * 2 - 1, false, true) == 0);
    PURR_CHECK(purr_consensus_record_limit(600, 2, 600 * 4, true, true) == 0);
}

PURR_TEST(consensus_session_playback_has_every_seat_of_a_wide_room)
{
    static wide_world expected, world;
    static uint8_t row[WIDE_ROW];
    const uint32_t size = wide_first(row, &expected) - 1u; // The record has no type byte
    uint8_t digest[32];
    purr_sha256_of(row + 1, size, digest);
    const purr_consensus_record record = {
        .simulation = room_build, .digest = digest, .data = row + 1, .size = size, .players = 64, .seed = 87, .ticks = 1,
    };
    purr_consensus_playback play;
    PURR_REQUIRE(purr_consensus_playback_open(&play, &wide_game, &record, &world));
    uint64_t hash = 0;
    PURR_REQUIRE(purr_consensus_playback_next(&play, &hash) == 1);
    PURR_CHECK(hash == wide_hash(&expected) && play.active == UINT64_MAX && !play.rejoined);
    PURR_CHECK(purr_consensus_playback_next(&play, &hash) == 0);
    purr_consensus_playback_close(&play);
    // A game that keeps players' numbers hears a number and a join of each: 128 in one tick, past what a byte says
    purr_game numbered = wide_game;
    numbered.player_numbered = wide_number;
    expected.spare = 64u * 65u / 2u;
    memset(&world, 0, sizeof world);
    PURR_REQUIRE(purr_consensus_playback_open(&play, &numbered, &record, &world));
    PURR_REQUIRE(purr_consensus_playback_next(&play, &hash) == 1);
    PURR_CHECK(hash == wide_hash(&expected) && world.spare == expected.spare && play.active == UINT64_MAX);
    purr_consensus_playback_close(&play);
}

PURR_TEST(consensus_session_refuses_broken_parts_and_a_relay_that_takes_less_than_the_game)
{
    static wide_link link;
    static wide_world world;
    uint8_t row[WIDE_ROW];
    const uint32_t size = wide_first(row, &world);
    for (uint32_t fault = 0; fault < 4; fault++) {
        wide_open(&link, WIDE_RATE, 255);
        PURR_REQUIRE(!link.closes);
        wide_queue(&link, row, size);
        if (fault == 0) link.at = link.count - 1u;                                     // A last part alone
        if (fault == 1) link.parts[1][0] = 0x82;                                       // Another message between
        if (fault == 2) link.sizes[2] = 1;                                             // An empty part
        if (fault == 3) for (uint32_t i = 0; i < link.count; i++) link.parts[i][0] = 0x8c; // One that never ends...
        purr_session_update(link.s, 0.25);
        if (fault == 3) { // ...and goes past the longest there is
            PURR_CHECK(!link.closes && !link.reports);
            link.at = 0;
            purr_session_update(link.s, 0.26);
        }
        PURR_CHECK(link.closes == 1 && !link.reports);
        PURR_CHECK(purr_session_status_of(link.s).client.reason == PURR_DISCONNECT_FAILED);
        purr_session_destroy(link.s);
    }
    const struct {
        uint32_t rate;
        uint8_t inline_size;
        const char *says;
    } less[] = {{WIDE_RATE, 0, "inputs of up to 64 bytes and this game's can take 254"},
                {WIDE_RATE, 200, "inputs of up to 200 bytes"},
                };
    for (size_t i = 0; i < sizeof less / sizeof *less; i++) {
        wide_open(&link, less[i].rate, less[i].inline_size);
        const purr_client_status status = purr_session_status_of(link.s).client;
        PURR_CHECK(link.closes == 1 && status.reason == PURR_DISCONNECT_FAILED && strstr(status.message, less[i].says));
        purr_session_destroy(link.s);
    }
}

// What differs from another input: each byte that does, after its place
static uint32_t wide_write_delta(const void *input, const void *previous, uint8_t *out, uint32_t capacity)
{
    const uint8_t *now = input, *was = previous;
    uint32_t n = 0;
    for (uint32_t i = 0; i < WIDE_INPUT; i++) {
        if (now[i] == was[i]) continue;
        if (n + 2u > capacity) return 0;
        out[n++] = (uint8_t)i;
        out[n++] = now[i];
    }
    return n;
}

static bool wide_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    memcpy(input, previous, WIDE_INPUT);
    for (uint32_t i = 0; i + 1u < size; i += 2) {
        if (data[i] >= WIDE_INPUT) return false;
        ((uint8_t *)input)[data[i]] = data[i + 1u];
    }
    return size && size % 2u == 0;
}

// A byte that counts the ticks in an input that is otherwise still, and starts again whole every so often
static void differing_sample(void *user, uint32_t tick, void *input)
{
    (void)user;
    memset(input, tick / 250u % 2u ? 7 : 6, WIDE_INPUT);
    ((uint8_t *)input)[tick % 3u] = (uint8_t)tick;
}

PURR_TEST(consensus_session_sends_what_differs_from_its_last_closed_input)
{
    purr_game game = wide_game;
    game.write_input_delta = wide_write_delta;
    game.read_input_delta = wide_read_delta;
    static wide_link link;
    static wide_world world;
    wide_open_game(&link, &game, differing_sample, 2, WIDE_RATE, 255);
    PURR_REQUIRE(!link.closes);
    uint8_t row[WIDE_ROW];
    world = (wide_world){.seed = 87};
    uint32_t whole = 0, short_ones = 0, bytes = 0;
    for (uint32_t t = 0; t < 700; t++) {
        PURR_REQUIRE(link.sent_sizes[t]);
        const uint8_t *mine = link.sent[t] + 5;
        const uint32_t n = link.sent_sizes[t] - 5u;
        if (mine[0]) {
            PURR_CHECK(t / 300u == (t - mine[0]) / 300u); // Never from before a checkpoint's boundary
            PURR_CHECK(n < 60);
            short_ones++;
        } else {
            PURR_CHECK(n == 1u + WIDE_INPUT);
            whole++;
        }
        bytes += n;
        // The other seat sends one whole, then what can't be read: nothing, a base too old, a base of another stretch,
        // a base that is no one's, a place past the input's end. Each is a tick without an input, for everyone.
        uint8_t other[2 + WIDE_INPUT] = {0};
        uint32_t size = 1u + WIDE_INPUT;
        memset(other + 1, 40, WIDE_INPUT);
        if (t == 1) size = 1;
        if (t == 2) other[0] = 3, other[1] = 0, other[2] = 9, size = 3;
        if (t == 100) other[0] = 64, other[1] = 0, other[2] = 9, size = 3;
        if (t == 301) other[0] = 2, other[1] = 0, other[2] = 9, size = 3;
        if (t == 302) other[0] = 1, other[1] = 254, other[2] = 9, size = 3;
        if (t == 303) other[0] = 1, other[1] = 5, other[2] = 9, size = 3; // And one that can
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, t);
        if (t) purr_write_u8(&w, 0);
        else purr_write_bytes(&w, (const uint8_t[]){2, 0, 0, 0, 1}, 5);
        purr_write_u8(&w, 0);
        purr_write_u8(&w, (uint8_t)size);
        purr_write_bytes(&w, other, size);
        purr_write_u8(&w, (uint8_t)n);
        purr_write_bytes(&w, mine, n);
        purr_write_u8(&w, 0);
        wide_queue(&link, row, w.size);
        purr_session_update(link.s, 0.25 + (double)t / WIDE_RATE);
        world.active = 3;
        world.tick++;
        if (size > 3) memset(world.inputs[0], 40, WIDE_INPUT);
        if (t == 303) world.inputs[0][5] = 9;
        differing_sample(NULL, t, world.inputs[1]);
        PURR_REQUIRE(!link.closes && link.reports == t + 1u);
        PURR_CHECK(link.hash == wide_hash(&world));
    }
    // Whole until the first tick closes, after each boundary, and where every byte changed
    PURR_CHECK(whole >= 8 && whole < 40 && short_ones == 700 - whole);
    PURR_CHECK(bytes < 700u * (1u + WIDE_INPUT) / 10u);
    purr_session_destroy(link.s);
}

// The same packets on a server connection cannot opt the client into
// consensus. On an opted-in connection, a burst must stop at the game's
// end even if more records have already arrived from the sequencer.
PURR_TEST(consensus_session_requires_opt_in_and_reports_only_through_a_confirmed_finish)
{
    for (uint32_t mode = 0; mode <= 1; mode++) {
        purr_game game = room_game;
        game.uses_finish = false;
        game.ended = room_unloaded;
        purr_loopback *net = purr_loopback_create(42);
        const purr_transport server = purr_loopback_endpoint(net, 1);
        purr_transport transport = purr_loopback_endpoint(net, 2);
        purr_session *client = purr_session_create(&(purr_session_desc){.game = &game});
        PURR_REQUIRE(client);
        if (mode) purr_session_join_consensus(client, transport, purr_loopback_address(1), NULL, 0);
        else purr_session_join(client, transport, purr_loopback_address(1), 0);
        purr_session_update(client, 0);
        const purr_address to = purr_loopback_address(2);
        const uint8_t welcome[20] = {0x80, 1, 2, 1, 87, 0, 0, 0, 0x58, 2, 0, 0, 60};
        const uint8_t first[] = {0x82, 0, 2, 0, 0, 0, 1, 3, 0};
        const uint8_t leave[] = {0x82, 1, 1, 1, 0, 2, 0};
        const uint8_t later[] = {0x82, 2, 0, 2, 0};
        server.send(server.self, to, welcome, sizeof welcome);
        server.send(server.self, to, first, sizeof first);
        server.send(server.self, to, leave, sizeof leave);
        server.send(server.self, to, later, sizeof later);
        purr_loopback_set_time(net, 0.1);
        purr_session_update(client, 0.1);
        const purr_client_status status = purr_session_status_of(client).client;
        if (mode) {
            PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.verified_tick == 2 && status.predicted_tick == 2);
            uint8_t data[PURR_NET_MTU];
            purr_address from;
            const uint8_t types[] = {1, 2, 0x13, 2, 0x13, 0x19};
            for (size_t i = 0; i < sizeof types; i++) {
                uint32_t n = server.receive(server.self, &from, data, sizeof data);
                PURR_REQUIRE(n && data[0] == types[i]);
                if (data[0] == 0x19) PURR_CHECK(n == 1);
                if (data[0] == 2) PURR_CHECK(n == 17 && !memcmp(data + 1, (const uint8_t[16]){i == 1 ? 3 : 2}, 16));
            }
            PURR_CHECK(!server.receive(server.self, &from, data, sizeof data));
        } else {
            PURR_CHECK(status.state == PURR_SESSION_CONNECTING && !status.verified_tick);
            PURR_CHECK(!purr_session_world(client));
        }
        purr_session_destroy(client);
        server.close(server.self);
        purr_loopback_destroy(net);
    }
}

static void wide_open_compact(wide_link *link, const purr_game *game, void (*sample)(void *, uint32_t, void *),
                              uint8_t players, uint32_t rate, uint8_t inline_size, uint8_t compact_byte)
{
    *link = (wide_link){.differs = game->write_input_delta != NULL};
    link->s = purr_session_create(&(purr_session_desc){.game = game, .sample = sample, .user = link});
    const purr_transport network = {.self = link, .send = wide_send, .receive = wide_receive, .close = wide_close};
    purr_session_join_consensus(link->s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(link->s, 0);
    uint8_t hello[64];
    purr_writer w = {hello, sizeof hello, 0, false, false};
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, players, (uint8_t)(players - 1u)}, 4);
    purr_write_u32(&w, 87);
    purr_write_u32(&w, WIDE_TICKS);
    purr_write_u32(&w, rate);
    purr_write_u32(&w, 0);
    purr_write_bytes(&w, (const uint8_t[32]){0}, 32);
    purr_write_u32(&w, 0);
    purr_write_u8(&w, inline_size);
    if (compact_byte) purr_write_u8(&w, compact_byte);
    wide_queue(link, hello, w.size);
    purr_session_update(link->s, 0.25);
}

static void constant_wide_sample(void *user, uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    memset(input, 11, WIDE_INPUT);
}

// Compact decisions reconstruct identical worlds across same_mask repeats, late resets,
// leave/rejoin resets, 300-tick boundary resets, and repeated malformed payloads.
PURR_TEST(consensus_session_compact_decode_resets_and_malformed_repeats)
{
    static wide_link link;
    static wide_world world;
    // Unknown trailing capability byte in Welcome is rejected.
    wide_open_compact(&link, &wide_game, wide_sample, 2, WIDE_RATE, 255, 2);
    PURR_CHECK(link.closes == 1);
    purr_session_destroy(link.s);

    wide_open_compact(&link, &wide_game, wide_sample, 2, WIDE_RATE, 255, 1);
    PURR_REQUIRE(!link.closes);
    world = (wide_world){.seed = 87};
    uint8_t row[WIDE_ROW];
    uint8_t p0_in[WIDE_INPUT], p1_in[WIDE_INPUT];
    memset(p0_in, 22, WIDE_INPUT);
    memset(p1_in, 11, WIDE_INPUT);

    // Tick 0: both join and send whole inputs (flags = 0x01).
    {
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_bytes(&w, (const uint8_t[]){0x82, 0, 0x01, 2, 0, 0, 0, 1}, 8);
        purr_write_u8(&w, WIDE_INPUT);
        purr_write_bytes(&w, p0_in, WIDE_INPUT);
        purr_write_u8(&w, WIDE_INPUT);
        purr_write_bytes(&w, p1_in, WIDE_INPUT);
        wide_queue(&link, row, w.size);
        purr_session_update(link.s, 0.25);
        world.active = 3;
        world.tick++;
        memcpy(world.inputs[0], p0_in, WIDE_INPUT);
        memcpy(world.inputs[1], p1_in, WIDE_INPUT);
        PURR_REQUIRE(!link.closes && link.reports == 1 && link.hash == wide_hash(&world));
    }
    // Tick 1: both unchanged via same_mask = 0x03 (flags = 0x04), only 4 bytes with type!
    {
        const uint8_t t1[] = {0x82, 1, 0x04, 0x03};
        wide_queue(&link, t1, sizeof t1);
        purr_session_update(link.s, 0.25 + 1.0 / WIDE_RATE);
        world.tick++;
        PURR_REQUIRE(!link.closes && link.reports == 2 && link.hash == wide_hash(&world));
    }
    // Tick 2: slot 0 sends a malformed wire payload (wrong length 3 != WIDE_INPUT), slot 1 is same.
    // Client saves slot 0's raw bytes BEFORE consensus_input_of rejects them as late.
    {
        const uint8_t t2[] = {0x82, 2, 0x04, 0x02, 3, 1, 2, 3};
        wide_queue(&link, t2, sizeof t2);
        purr_session_update(link.s, 0.25 + 2.0 / WIDE_RATE);
        world.tick++;
        PURR_REQUIRE(!link.closes && link.reports == 3 && link.hash == wide_hash(&world));
    }
    // Tick 3: slot 0 repeats that exact malformed payload via same_mask = 0x03 => MUST be accepted and treated as malformed/late!
    {
        const uint8_t t3[] = {0x82, 3, 0x04, 0x03};
        wide_queue(&link, t3, sizeof t3);
        purr_session_update(link.s, 0.25 + 3.0 / WIDE_RATE);
        world.tick++;
        PURR_REQUIRE(!link.closes && link.reports == 4 && link.hash == wide_hash(&world));
    }
    // Tick 4: slot 0 is wire-late (late_mask = 0x01), slot 1 is same (same_mask = 0x02). Clears slot 0 baseline.
    {
        const uint8_t t4[] = {0x82, 4, 0x06, 0x01, 0x02};
        wide_queue(&link, t4, sizeof t4);
        purr_session_update(link.s, 0.25 + 4.0 / WIDE_RATE);
        world.tick++;
        PURR_REQUIRE(!link.closes && link.reports == 5 && link.hash == wide_hash(&world));
    }
    // Tick 5: slot 0 sends new whole input (33), slot 1 is same.
    {
        memset(p0_in, 33, WIDE_INPUT);
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_bytes(&w, (const uint8_t[]){0x82, 5, 0x04, 0x02}, 4);
        purr_write_u8(&w, WIDE_INPUT);
        purr_write_bytes(&w, p0_in, WIDE_INPUT);
        wide_queue(&link, row, w.size);
        purr_session_update(link.s, 0.25 + 5.0 / WIDE_RATE);
        world.tick++;
        memcpy(world.inputs[0], p0_in, WIDE_INPUT);
        PURR_REQUIRE(!link.closes && link.reports == 6 && link.hash == wide_hash(&world));
    }
    // Ticks 6..299: both unchanged via same_mask = 0x03.
    for (uint32_t t = 6; t < 300; t++) {
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, t);
        purr_write_bytes(&w, (const uint8_t[]){0x04, 0x03}, 2);
        wide_queue(&link, row, w.size);
        purr_session_update(link.s, 0.25 + (double)t / WIDE_RATE);
        world.tick++;
        PURR_REQUIRE(!link.closes && link.reports == t + 1u && link.hash == wide_hash(&world));
    }
    // Tick 300 (checkpoint boundary): baseline cleared, so both send whole inputs (flags = 0x00).
    {
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, 300);
        purr_write_u8(&w, 0x00);
        purr_write_u8(&w, WIDE_INPUT);
        purr_write_bytes(&w, p0_in, WIDE_INPUT);
        purr_write_u8(&w, WIDE_INPUT);
        purr_write_bytes(&w, p1_in, WIDE_INPUT);
        wide_queue(&link, row, w.size);
        purr_session_update(link.s, 0.25 + 300.0 / WIDE_RATE);
        world.tick++;
        PURR_REQUIRE(!link.closes && link.reports == 301 && link.hash == wide_hash(&world));
    }
    // Tick 301: same_mask works again right after the boundary!
    {
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, 301);
        purr_write_bytes(&w, (const uint8_t[]){0x04, 0x03}, 2);
        wide_queue(&link, row, w.size);
        purr_session_update(link.s, 0.25 + 301.0 / WIDE_RATE);
        world.tick++;
        PURR_REQUIRE(!link.closes && link.reports == 302 && link.hash == wide_hash(&world));
    }
    purr_session_destroy(link.s);
}

// Non-canonical flags/masks, overlapping late&same, same without baseline (after join, late, leave/rejoin, or 300-tick boundary).
PURR_TEST(consensus_session_compact_refuses_non_canonical_encodings)
{
    static wide_link link;
    uint8_t row[WIDE_ROW];
    uint8_t p_in[WIDE_INPUT];
    memset(p_in, 11, WIDE_INPUT);

    // Helper: prime tick 0 with both players active and baseline set, then deliver a malformed tick 1 (or 300).
    for (uint32_t fault = 0; fault < 11; fault++) {
        wide_open_compact(&link, &wide_game, wide_sample, 2, WIDE_RATE, 255, 1);
        PURR_REQUIRE(!link.closes);
        purr_writer w0 = {row, sizeof row, 0, false, false};
        purr_write_bytes(&w0, (const uint8_t[]){0x82, 0, 0x01, 2, 0, 0, 0, 1}, 8);
        purr_write_u8(&w0, WIDE_INPUT);
        purr_write_bytes(&w0, p_in, WIDE_INPUT);
        purr_write_u8(&w0, WIDE_INPUT);
        purr_write_bytes(&w0, p_in, WIDE_INPUT);
        wide_queue(&link, row, w0.size);
        purr_session_update(link.s, 0.25);
        PURR_REQUIRE(!link.closes && link.reports == 1);

        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_u8(&w, 0x82);
        if (fault == 0) {
            // Reserved flag bit 4 set.
            purr_write_bytes(&w, (const uint8_t[]){1, 0x14, 0x03}, 3);
        } else if (fault == 1) {
            // has_events = 1 with event_count = 0 (non-canonical).
            purr_write_bytes(&w, (const uint8_t[]){1, 0x05, 0, 0x03}, 4);
        } else if (fault == 2) {
            // Non-canonical varint for event_count (0x81, 0x00).
            purr_write_bytes(&w, (const uint8_t[]){1, 0x05, 0x81, 0x00, 1, 0, 0x02}, 7);
        } else if (fault == 3) {
            // has_late = 1 with late_mask = 0.
            purr_write_bytes(&w, (const uint8_t[]){1, 0x06, 0x00, 0x03}, 4);
        } else if (fault == 4) {
            // has_same = 1 with same_mask = 0.
            purr_write_bytes(&w, (const uint8_t[]){1, 0x04, 0x00}, 3);
        } else if (fault == 5) {
            // late & same overlap (slot 0 in both).
            purr_write_bytes(&w, (const uint8_t[]){1, 0x06, 0x01, 0x03}, 4);
        } else if (fault == 6) {
            // same bit set for padding/non-existent slot 2.
            purr_write_bytes(&w, (const uint8_t[]){1, 0x04, 0x07}, 3);
        } else if (fault == 7) {
            // has_commands = 1 with command_count = 0.
            purr_write_bytes(&w, (const uint8_t[]){1, 0x0c, 0x03, 0}, 4);
        } else if (fault == 8) {
            // Leave + rejoin on tick 1 then same_mask = 1 for rejoined slot 0 (baseline cleared!).
            purr_write_bytes(&w, (const uint8_t[]){1, 0x05, 2, 1, 0, 0, 0, 0x03}, 8);
        } else if (fault == 9) {
            // Tick 1 late for slot 0, then tick 2 sets same_mask for slot 0 (baseline cleared by late!).
            const uint8_t t1[] = {0x82, 1, 0x06, 0x01, 0x02};
            wide_queue(&link, t1, sizeof t1);
            purr_session_update(link.s, 0.25 + 1.0 / WIDE_RATE);
            PURR_REQUIRE(!link.closes && link.reports == 2);
            purr_write_bytes(&w, (const uint8_t[]){2, 0x04, 0x03}, 3);
        } else {
            // Advance to tick 299, then set same_mask on tick 300 (baseline cleared at 300th tick!).
            for (uint32_t t = 1; t < 300; t++) {
                purr_writer wt = {row, sizeof row, 0, false, false};
                purr_write_u8(&wt, 0x82);
                purr_write_varint(&wt, t);
                purr_write_bytes(&wt, (const uint8_t[]){0x04, 0x03}, 2);
                wide_queue(&link, row, wt.size);
                purr_session_update(link.s, 0.25 + (double)t / WIDE_RATE);
                PURR_REQUIRE(!link.closes);
            }
            purr_write_varint(&w, 300);
            purr_write_bytes(&w, (const uint8_t[]){0x04, 0x03}, 2);
        }
        wide_queue(&link, row, w.size);
        purr_session_update(link.s, 0.25 + 310.0 / WIDE_RATE);
        PURR_CHECK(link.closes == 1);
        purr_session_destroy(link.s);
    }
}

// A delta codec that writes a 1-byte zero marker for unchanged inputs (like real Purr games).
static uint32_t zero_marker_write_delta(const void *input, const void *previous, uint8_t *out, uint32_t capacity)
{
    if (!capacity) return 0;
    if (!memcmp(input, previous, WIDE_INPUT)) {
        out[0] = 0;
        return 1;
    }
    return 0;
}

static bool zero_marker_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    if (size != 1 || data[0] != 0) return false;
    memcpy(input, previous, WIDE_INPUT);
    return true;
}

// Sticky delta offset: jitter in heard_tick does not wobble said[0] while the held input is unchanged,
// so the relay receives byte-identical [offset, 0x00] payloads and omits them via same_mask.
PURR_TEST(consensus_session_sticky_delta_offset_under_jitter)
{
    purr_game game = wide_game;
    game.write_input_delta = zero_marker_write_delta;
    game.read_input_delta = zero_marker_read_delta;
    static wide_link link;
    wide_open_compact(&link, &game, constant_wide_sample, 2, WIDE_RATE, 255, 1);
    PURR_REQUIRE(!link.closes);

    uint8_t row[WIDE_ROW];
    uint8_t whole_in[1 + WIDE_INPUT] = {0};
    memset(whole_in + 1, 11, WIDE_INPUT);

    // Feed ticks with intentional bursty delivery (0 ticks one update, 2 ticks the next) to wobble heard_tick!
    uint32_t delivered = 0;
    for (uint32_t step = 0; step < 30; step++) {
        // Deliver 2 ticks on even steps (after step 0), 0 ticks on odd steps => heard_tick wobbles by +/- 1.
        const uint32_t burst = step == 0 ? 1u : (step % 2u == 0 ? 2u : 0u);
        for (uint32_t b = 0; b < burst; b++) {
            const uint32_t t = delivered++;
            purr_writer w = {row, sizeof row, 0, false, false};
            purr_write_u8(&w, 0x82);
            purr_write_varint(&w, t);
            if (t == 0) {
                purr_write_bytes(&w, (const uint8_t[]){0x01, 2, 0, 0, 0, 1}, 6);
                purr_write_u8(&w, sizeof whole_in);
                purr_write_bytes(&w, whole_in, sizeof whole_in);
                purr_write_u8(&w, sizeof whole_in);
                purr_write_bytes(&w, whole_in, sizeof whole_in);
            } else {
                purr_write_bytes(&w, (const uint8_t[]){0x04, 0x03}, 2);
            }
            wide_queue(&link, row, w.size);
            purr_session_update(link.s, 0.25 + (double)step / WIDE_RATE);
        }
        if (!burst) purr_session_update(link.s, 0.25 + (double)step / WIDE_RATE);
        PURR_REQUIRE(!link.closes);
    }

    // Once delta coding kicks in, the offset byte (sent[t][5]) must remain sticky across jittery updates.
    uint8_t sticky = 0;
    uint32_t identical = 0;
    for (uint32_t t = 5; t < 25; t++) {
        PURR_REQUIRE(link.sent_sizes[t] == 5u + 2u); // 5B header + [offset, 0x00]
        const uint8_t offset = link.sent[t][5];
        PURR_REQUIRE(offset > 0 && link.sent[t][6] == 0);
        if (!sticky) sticky = offset;
        else if (offset == sticky) identical++;
        else sticky = offset; // Can only step upward once if a lag spike outran the prior offset.
    }
    // Without sticky offset, alternating bursts wobble offset every step (< 5 consecutive matches).
    // With sticky offset, almost every tick matches the same offset byte.
    PURR_CHECK(identical >= 15);
    purr_session_destroy(link.s);
}

// Compact archive verification (protocol 4) matches v3 hashes bit-for-bit, including 2-byte empty and 3-byte all-same ticks.
PURR_TEST(consensus_session_compact_verify_matches_v3_hashes)
{
    uint8_t v3_buf[4096], c_buf[4096];
    purr_writer v3 = {v3_buf, sizeof v3_buf, 0, false, false};
    purr_writer c = {c_buf, sizeof c_buf, 0, false, false};
    const uint32_t ticks = 6;
    // Tick 0: empty room (nobody joined yet) => v3 is 4B, compact is 2B!
    purr_write_bytes(&v3, (const uint8_t[]){0, 0, 0, 0}, 4);
    purr_write_bytes(&c, (const uint8_t[]){0, 0x00}, 2);
    // Tick 1: both join with inputs 1 and 2.
    purr_write_bytes(&v3, (const uint8_t[]){1, 2, 0, 0, 0, 1, 0, 1, 1, 1, 2, 0}, 12);
    purr_write_bytes(&c, (const uint8_t[]){1, 0x01, 2, 0, 0, 0, 1, 1, 1, 1, 2}, 11);
    // Tick 2: both repeat => compact is 3 bytes!
    purr_write_bytes(&v3, (const uint8_t[]){2, 0, 0, 1, 1, 1, 2, 0}, 8);
    purr_write_bytes(&c, (const uint8_t[]){2, 0x04, 0x03}, 3);
    // Tick 3: slot 0 changes to 3, slot 1 repeats.
    purr_write_bytes(&v3, (const uint8_t[]){3, 0, 0, 1, 3, 1, 2, 0}, 8);
    purr_write_bytes(&c, (const uint8_t[]){3, 0x04, 0x02, 1, 3}, 5);
    // Tick 4: slot 0 is late, slot 1 repeats.
    purr_write_bytes(&v3, (const uint8_t[]){4, 0, 1, 1, 2, 0}, 6);
    purr_write_bytes(&c, (const uint8_t[]){4, 0x06, 0x01, 0x02}, 4);
    // Tick 5: slot 0 sends 3 again (must be whole after late), slot 1 repeats.
    purr_write_bytes(&v3, (const uint8_t[]){5, 0, 0, 1, 3, 1, 2, 0}, 8);
    purr_write_bytes(&c, (const uint8_t[]){5, 0x04, 0x02, 1, 3}, 5);

    uint8_t d_v3[32], d_c[32];
    purr_sha256_of(v3_buf, v3.size, d_v3);
    purr_sha256_of(c_buf, c.size, d_c);
    const purr_consensus_record rec_v3 = {
        .simulation = room_build, .digest = d_v3, .data = v3_buf, .size = v3.size, .players = 2, .seed = 7, .ticks = ticks,
    };
    const purr_consensus_record rec_c = {
        .simulation = room_build, .digest = d_c, .data = c_buf, .size = c.size, .players = 2, .seed = 7, .ticks = ticks, .compact = true,
    };
    room_world w_v3 = {0}, w_c = {0};
    uint64_t h_v3[6] = {0}, h_c[6] = {0};
    uint32_t a_v3 = 0, a_c = 0;
    PURR_REQUIRE(purr_consensus_verify(&room_game, &rec_v3, &w_v3, h_v3, &a_v3));
    PURR_REQUIRE(purr_consensus_verify(&room_game, &rec_c, &w_c, h_c, &a_c));
    PURR_CHECK(a_v3 == ticks && a_c == ticks);
    PURR_CHECK(!memcmp(h_v3, h_c, sizeof h_v3));
    // Compact bytes cannot verify as v3, and v3 bytes cannot verify as compact.
    purr_consensus_record wrong = rec_c;
    wrong.compact = false;
    room_world w_bad = {0};
    uint64_t h_bad[6] = {0};
    uint32_t a_bad = 0;
    PURR_CHECK(!purr_consensus_verify(&room_game, &wrong, &w_bad, h_bad, &a_bad));
    wrong = rec_v3;
    wrong.compact = true;
    PURR_CHECK(!purr_consensus_verify(&room_game, &wrong, &w_bad, h_bad, &a_bad));
}

// A match closed by hand (purr_consensus_hand): what the recording's readers check it against
typedef struct hand_kept {
    uint8_t bytes[16384], digest[32];
    uint32_t size, ticks;
    uint64_t hashes[64];
} hand_kept;

static void hand_runs(purr_consensus_hand *hand, hand_kept *kept, const uint32_t ticks)
{
    for (uint32_t i = 0; i < ticks; i++) {
        PURR_REQUIRE(kept->ticks < 64 && purr_consensus_hand_tick(hand, &kept->hashes[kept->ticks]) == 1);
        const purr_consensus_hand_state said = purr_consensus_hand_said(hand);
        PURR_REQUIRE(said.ticks == ++kept->ticks && said.row_size && kept->size + said.row_size <= sizeof kept->bytes);
        memcpy(kept->bytes + kept->size, said.row, said.row_size);
        kept->size += said.row_size;
    }
    purr_consensus_hand_digest(hand, kept->digest);
}

// What it made is a match that whoever checks one checks, to the same hashes
static void hand_checks(const purr_game *game, const hand_kept *kept, const purr_consensus_record *of, void *world)
{
    purr_consensus_record record = *of;
    record.data = kept->bytes;
    record.size = kept->size;
    record.digest = kept->digest;
    record.ticks = kept->ticks;
    record.compact = true;
    record.legacy = false;
    uint64_t hashes[64] = {0};
    uint32_t applied = 0;
    memset(world, 0, game->world_size);
    PURR_REQUIRE(purr_consensus_verify(game, &record, world, hashes, &applied));
    PURR_CHECK(applied == kept->ticks && !memcmp(hashes, kept->hashes, applied * sizeof *hashes));
}

static void hand_let_go(void *input, const void *held)
{
    *(uint8_t *)input = held && *(const uint8_t *)held == 10 ? 10 : 0; // 10 stands for an [Absolute] one
}

static void room_replaced(void *world, purr_player_id player)
{
    room_world *w = world;
    PURR_CHECK(!(w->active & 1u << purr_player_index(player)));
    w->score += 1000;
}

static purr_game room_game_of_newcomers(void)
{
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    game.player_replaced = room_replaced;
    return game;
}

// The second player leaves, and somebody else takes their seat: a tick later, then in the same one. That one leaves and
// comes back. Their commands are numbered on, whoever they are of
static const uint8_t newcomer_rows[] = {
    0, 2, 0, 0, 0, 1, 0, 1, 1, 1, 2, 1, 1, 1, 1, 5,
    1, 1, 1, 1, 0, 1, 1, 0,
    2, 1, 2, 1, 0, 1, 1, 1, 3, 1, 1, 2, 1, 4,
    3, 2, 1, 1, 2, 1, 0, 1, 1, 1, 0, 1, 1, 3, 1, 2,
    4, 2, 1, 1, 0, 1, 0, 1, 1, 1, 1, 0,
    5, 0, 0, 1, 1, 1, 1, 0,
};

PURR_TEST(consensus_somebody_new_in_a_seat_is_no_rejoin)
{
    const purr_game game = room_game_of_newcomers();
    uint8_t digest[32];
    purr_consensus_record record = room_archive(newcomer_rows, sizeof newcomer_rows, 6, digest);
    record.players = 2;
    static const uint32_t scores[6] = {10, 11, 1022, 2025, 2028, 2031};
    static const uint64_t rejoined[6] = {[4] = 2};
    uint64_t hashes[6], hash;
    uint32_t applied = 0;
    room_world world = {0};
    PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied) && applied == 6);
    purr_consensus_playback play;
    PURR_REQUIRE(purr_consensus_playback_open(&play, &game, &record, &world));
    for (uint32_t t = 0; t < 6; t++) {
        PURR_CHECK(hashes[t] == room_hash(&(room_world){.seed = 87, .tick = t + 1, .active = t == 1 ? 1 : 3, .score = scores[t]}));
        PURR_REQUIRE(purr_consensus_playback_next(&play, &hash) == 1);
        PURR_CHECK(hash == hashes[t] && play.active == (t == 1 ? 1 : 3) && play.rejoined == rejoined[t]);
    }
    purr_consensus_playback_close(&play);

    // Followed by a hand, the same match; and with a hand for the second player, they never went
    for (int taken = 0; taken <= 1; taken++) {
        world = (room_world){0};
        purr_consensus_hand *hand = purr_consensus_hand_open(&game, &record, &world, hand_let_go);
        PURR_REQUIRE(hand);
        hand_kept kept = {0};
        hand_runs(hand, &kept, 1);
        if (taken) PURR_REQUIRE(purr_consensus_hand_take(hand, 1));
        hand_runs(hand, &kept, 5);
        if (taken) PURR_CHECK(world.active == 3 && world.score < 1000);
        else PURR_CHECK(!memcmp(kept.hashes, hashes, sizeof hashes));
        purr_consensus_hand_close(hand);
        hand_checks(&game, &kept, &record, &world);
    }

    // Nobody new is in a seat its player is still in, and there's no fourth kind
    uint8_t bad[sizeof newcomer_rows];
    for (int kind = 0; kind <= 1; kind++) {
        memcpy(bad, newcomer_rows, sizeof bad);
        if (kind) bad[26] = 3;
        else bad[18] = 2;
        record = room_archive(bad, sizeof bad, 6, digest);
        record.players = 2;
        world = (room_world){0};
        PURR_CHECK(!purr_consensus_verify(&game, &record, &world, hashes, &applied));
    }
}

PURR_TEST(consensus_session_hears_who_left_before_who_has_their_seat)
{
    const purr_game game = room_game_of_newcomers();
    room_link link;
    room_open(&link, &game);
    link.sample = 1;
    room_welcome(&link, 1, 0);
    static const struct { uint8_t size, row[16]; uint32_t changes; uint64_t before, active, rejoined; uint32_t score; } ticks[] = {
        {13, {0x82, 0, 2, 0, 0, 0, 1, 0, 1, 1, 1, 2, 0}, 1, 0, 3, 0, 5},
        {9, {0x82, 1, 1, 1, 1, 0, 1, 1, 0}, 2, 3, 1, 0, 6},
        {11, {0x82, 2, 1, 2, 1, 0, 1, 1, 1, 0, 0}, 3, 1, 3, 0, 1007},
        {13, {0x82, 3, 2, 1, 1, 2, 1, 0, 1, 1, 1, 0, 0}, 5, 1, 3, 0, 2008}, // One note for each, or the second is no change
        {13, {0x82, 4, 2, 1, 1, 0, 1, 0, 1, 1, 1, 0, 0}, 6, 3, 3, 2, 2009},
    };
    for (uint32_t t = 0; t < sizeof ticks / sizeof *ticks; t++) {
        room_deliver(&link, 0.25 + t / 60.0, ticks[t].row, ticks[t].size);
        PURR_CHECK(!link.closes && link.reports == t + 1 && link.changes == ticks[t].changes);
        PURR_CHECK(link.before == ticks[t].before && link.active == ticks[t].active && link.rejoined == ticks[t].rejoined);
        PURR_CHECK(link.hash == room_hash(&(room_world){.seed = 87, .tick = t + 1, .active = (uint32_t)ticks[t].active,
                                                       .score = ticks[t].score}));
    }
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_hand_followed_to_the_end_is_the_match_it_follows)
{
    uint8_t digest[32];
    const purr_consensus_record record = room_archive(room_archive_decisions, sizeof room_archive_decisions, 5, digest);
    for (int finishes = 0; finishes <= 1; finishes++) {
        purr_game game = room_game;
        game.uses_finish = finishes != 0;
        game.ended = finishes ? room_finished : NULL;
        uint64_t hashes[5], hash;
        uint32_t applied = 0;
        room_world world = {0};
        PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied));
        world = (room_world){0};
        purr_consensus_hand *hand = purr_consensus_hand_open(&game, &record, &world, hand_let_go);
        PURR_REQUIRE(hand);
        hand_kept kept = {0};
        hand_runs(hand, &kept, applied);
        PURR_CHECK(!memcmp(kept.hashes, hashes, applied * sizeof *hashes));
        PURR_CHECK(purr_consensus_hand_said(hand).finished == (finishes != 0));
        // Then it's over, unless the match goes on: with nobody in it here
        PURR_CHECK(purr_consensus_hand_tick(hand, &hash) == !finishes);
        PURR_CHECK(purr_consensus_hand_said(hand).over == !finishes);
        purr_consensus_hand_close(hand);
        hand_checks(&game, &kept, &record, &world);
    }
}

PURR_TEST(consensus_hand_keeps_the_opening_of_the_match_it_follows)
{
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    game.start = room_open_start;
    game.start_size = sizeof(room_opening);
    game.start_opening = offsetof(room_opening, size);
    game.opening_bytes = 8;
    const uint8_t decisions[] = {0, 2, 0, 1, 0, 0, 0, 1, 3, 1, 2, 3, 1, 1, 4, 255, 255, 4, 9, 0, 1, 3, 255, 255, 8, 1, 2, 1, 5, 1, 0, 3, 1, 1, 3, 3, 255, 255, 6};
    uint8_t digest[32];
    const purr_consensus_record record = room_archive(decisions, sizeof decisions, 2, digest);
    uint64_t hashes[2];
    uint32_t applied = 0;
    room_world world = {0};
    room_opener = 1;
    PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied) && applied == 2);
    for (uint32_t taken = 0; taken < 3; taken++) { // Nobody, who opened it, the other: each comes when they did
        world = (room_world){0};
        purr_consensus_hand *hand = purr_consensus_hand_open(&game, &record, &world, hand_let_go);
        PURR_REQUIRE(hand);
        if (taken) {
            const uint32_t seat = taken - 1u;
            PURR_REQUIRE(purr_consensus_hand_take(hand, seat));
            *(uint8_t *)purr_consensus_hand_input(hand, seat) = seat ? 3 : 2;
            PURR_REQUIRE(purr_consensus_hand_set(hand, seat));
            if (seat) PURR_REQUIRE(purr_consensus_hand_command(hand, seat, (const uint8_t[]){5}, 1));
        }
        hand_kept kept = {0};
        hand_runs(hand, &kept, 1);
        purr_consensus_hand_close(hand);
        PURR_CHECK(world.score >= 100 && world.active == 3);
        if (!taken) PURR_CHECK(kept.hashes[0] == hashes[0]);
        hand_checks(&game, &kept, &record, &world);
    }
}

PURR_TEST(consensus_hand_plays_seats_of_its_own)
{
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    uint8_t digest[32] = {0};
    const purr_consensus_record none = {.simulation = room_build, .digest = digest, .players = 3, .seed = 87};
    room_world world = {0};
    purr_consensus_hand *hand = purr_consensus_hand_open(&game, &none, &world, hand_let_go);
    PURR_REQUIRE(hand);
    hand_kept kept = {0};
    hand_runs(hand, &kept, 2);
    PURR_CHECK(!world.active && !world.numbered && world.tick == 2 && purr_consensus_hand_said(hand).over);

    PURR_CHECK(!purr_consensus_hand_input(hand, 0) && strstr(purr_consensus_hand_error(hand), "Take control"));
    PURR_CHECK(!purr_consensus_hand_take(hand, 3) && strstr(purr_consensus_hand_error(hand), "players 1 to 3"));
    PURR_CHECK(!purr_consensus_hand_give(hand, 0));
    PURR_REQUIRE(purr_consensus_hand_take(hand, 0) && purr_consensus_hand_take(hand, 2));
    PURR_CHECK(!purr_consensus_hand_give(hand, 0) && strstr(purr_consensus_hand_error(hand), "no recording"));
    *(uint8_t *)purr_consensus_hand_input(hand, 0) = 4;
    PURR_REQUIRE(purr_consensus_hand_set(hand, 0));
    hand_runs(hand, &kept, 3); // Held until told otherwise
    PURR_CHECK(world.active == 5 && world.numbered == 5 && world.score == 12);
    *(uint8_t *)purr_consensus_hand_input(hand, 0) = 11; // None of its players could send it
    PURR_CHECK(!purr_consensus_hand_set(hand, 0));
    *(uint8_t *)purr_consensus_hand_input(hand, 0) = 0;
    PURR_REQUIRE(purr_consensus_hand_set(hand, 0));

    // A tick takes so many commands. One that's no command is refused where it's said
    PURR_CHECK(!purr_consensus_hand_command(hand, 0, (const uint8_t[]){99}, 1));
    PURR_CHECK(!purr_consensus_hand_command(hand, 1, (const uint8_t[]){1}, 1));
    for (uint32_t i = 0; i < PURR_COMMANDS_PER_TICK; i++) PURR_REQUIRE(purr_consensus_hand_command(hand, i % 2u ? 2 : 0, (const uint8_t[]){1}, 1));
    PURR_CHECK(!purr_consensus_hand_command(hand, 0, (const uint8_t[]){1}, 1) && strstr(purr_consensus_hand_error(hand), "16 commands"));
    hand_runs(hand, &kept, 1);
    PURR_CHECK(world.score == 28 && world.sequence[0] == 8 && world.sequence[2] == 8);

    // One who leaves says no more, and starts anew when they're back
    PURR_REQUIRE(purr_consensus_hand_command(hand, 2, (const uint8_t[]){9}, 1) && purr_consensus_hand_leave(hand, 2));
    PURR_CHECK(!purr_consensus_hand_command(hand, 2, (const uint8_t[]){9}, 1));
    hand_runs(hand, &kept, 1);
    PURR_CHECK(world.active == 1 && world.score == 28 && purr_consensus_hand_said(hand).active == 1);
    PURR_REQUIRE(purr_consensus_hand_take(hand, 2));
    hand_runs(hand, &kept, 1);
    PURR_CHECK(world.active == 5);
    purr_consensus_hand_close(hand);
    hand_checks(&game, &kept, &none, &world);
}

PURR_TEST(consensus_hand_takes_a_seat_and_gives_it_back)
{
    // Two seats: the first holds 3, 10 on tick 2 and is late on tick 3; the second 1, with a command on ticks 1 and 3
    const uint8_t rows[] = {
        0, 1, 2, 0, 0, 0, 1, 1, 3, 1, 1,    1, 4 + 8, 3, 1, 1, 1, 1, 5,    2, 4, 2, 1, 10,    3, 2 + 4 + 8, 1, 2, 1, 1, 2, 1, 5,
        4, 4, 2, 1, 3,    5, 4, 3,
    };
    uint8_t digest[32];
    purr_consensus_record record = room_archive(rows, sizeof rows, 6, digest);
    record.players = 2;
    record.compact = true;
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    uint64_t hashes[6];
    uint32_t applied = 0;
    room_world world = {0};
    PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied) && applied == 6);
    const uint32_t whole = world.score;

    // Taken after tick 2 the first keeps what's [Absolute], the second lets go; given back they hold what the recording has
    world = (room_world){0};
    purr_consensus_hand *hand = purr_consensus_hand_open(&game, &record, &world, hand_let_go);
    PURR_REQUIRE(hand);
    hand_kept kept = {0};
    hand_runs(hand, &kept, 3);
    PURR_CHECK(!memcmp(kept.hashes, hashes, 3 * sizeof *hashes));
    PURR_REQUIRE(purr_consensus_hand_take(hand, 0) && purr_consensus_hand_take(hand, 1));
    PURR_CHECK(*(uint8_t *)purr_consensus_hand_input(hand, 0) == 10 && !*(uint8_t *)purr_consensus_hand_input(hand, 1));
    const uint32_t before = world.score;
    PURR_REQUIRE(purr_consensus_hand_command(hand, 1, (const uint8_t[]){7}, 1));
    PURR_REQUIRE(purr_consensus_hand_give(hand, 1)); // What was said for them is forgotten: they do as they did
    hand_runs(hand, &kept, 1);
    PURR_CHECK(world.score == before + 10 + 2 + 5);
    PURR_REQUIRE(purr_consensus_hand_give(hand, 0));
    hand_runs(hand, &kept, 2);
    PURR_CHECK(world.inputs[0] == 3 && world.inputs[1] == 1 && purr_consensus_hand_said(hand).taken == 0);
    PURR_CHECK(world.score == whole); // A late seat held its 10 in the recording too
    // Past the end: everyone's there, and holds nothing
    PURR_CHECK(!purr_consensus_hand_said(hand).over);
    hand_runs(hand, &kept, 2);
    PURR_CHECK(purr_consensus_hand_said(hand).over && world.active == 3 && !world.inputs[0] && !world.inputs[1] && world.score == whole);
    purr_consensus_hand_close(hand);
    hand_checks(&game, &kept, &record, &world);

    // Told exactly what the recording has, a taken seat makes the match it was
    for (uint32_t from = 0; from < 6; from++) {
        const uint8_t did[] = {1, 1, 1, 1, 1, 1};
        world = (room_world){0};
        kept = (hand_kept){0};
        hand = purr_consensus_hand_open(&game, &record, &world, hand_let_go);
        PURR_REQUIRE(hand);
        hand_runs(hand, &kept, from);
        PURR_REQUIRE(purr_consensus_hand_take(hand, 1));
        for (uint32_t tick = from; tick < 6; tick++) {
            *(uint8_t *)purr_consensus_hand_input(hand, 1) = did[tick];
            PURR_REQUIRE(purr_consensus_hand_set(hand, 1));
            if (tick == 1 || tick == 3) PURR_REQUIRE(purr_consensus_hand_command(hand, 1, (const uint8_t[]){5}, 1));
            hand_runs(hand, &kept, 1);
        }
        PURR_CHECK(!memcmp(kept.hashes, hashes, sizeof hashes));
        purr_consensus_hand_close(hand);
    }
}

// A game whose input has movement in it (purr_game.spend_input): what its last bits say is one tick's, and the rest is
// held. Its world lets go of the movement of whoever was given nothing as a tick starts, as a generated game's does.
typedef struct reel_world {
    uint32_t tick, seed, active, given;
    uint32_t inputs[9], turned[8], held[8];
} reel_world;

enum { REEL_TURN = 0x0f }; // The bits that say how far it turned

static void reel_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt;
    PURR_CHECK(!start);
    *(reel_world *)world = (reel_world){.seed = seed};
}

static void reel_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    reel_world *w = world;
    for (uint32_t p = 0; p < 8; p++) {
        if (!(w->given >> p & 1u)) w->inputs[p] &= ~(uint32_t)REEL_TURN;
        w->turned[p] += w->inputs[p] & REEL_TURN;
        w->held[p] += w->inputs[p] >> 4;
    }
    w->given = 0;
    w->tick++;
}

static void reel_copy(void *to, const void *from)
{
    *(reel_world *)to = *(const reel_world *)from;
}

static uint64_t reel_hash(const void *world)
{
    const reel_world *w = world;
    uint64_t hash = purr_hash_more(purr_hash_more(0, w, offsetof(reel_world, given)), w->turned, sizeof w->turned);
    return purr_hash_more(hash, w->held, sizeof w->held);
}

static void reel_numbered(void *world, purr_player_id player, uint32_t number)
{
    (void)world;
    PURR_CHECK(number == player.id);
}

static void reel_joined(void *world, purr_player_id player)
{
    ((reel_world *)world)->active |= 1u << purr_player_index(player);
}

static void reel_left(void *world, purr_player_id player)
{
    ((reel_world *)world)->active &= ~(1u << purr_player_index(player));
    ((reel_world *)world)->inputs[purr_player_index(player)] = 0;
}

static void reel_input(void *world, purr_player_id player, const void *input)
{
    ((reel_world *)world)->inputs[purr_player_index(player)] = *(const uint8_t *)input;
    ((reel_world *)world)->given |= 1u << purr_player_index(player);
}

static void reel_get(const void *world, uint32_t slot, void *input)
{
    *(uint8_t *)input = (uint8_t)((const reel_world *)world)->inputs[slot];
}

static bool reel_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (n != 1 || *bytes == 255) return false;
    *(uint8_t *)input = *bytes;
    return true;
}

static bool reel_spend(void *input)
{
    *(uint8_t *)input &= (uint8_t)~REEL_TURN;
    return true;
}

static void reel_owe(const void *missed, void *input)
{
    const uint32_t turn = (*(const uint8_t *)missed & REEL_TURN) + (*(uint8_t *)input & REEL_TURN);
    PURR_REQUIRE(turn <= REEL_TURN);
    *(uint8_t *)input = (uint8_t)((*(uint8_t *)input & ~REEL_TURN) | turn);
}

static const purr_game reel_game = {
    .simulation = room_build, .pure_start = true, .max_players = 4,
    .world_size = sizeof(reel_world), .start = reel_start, .tick = reel_tick,
    .hash_world = reel_hash, .copy_world = reel_copy,
    .player_numbered = reel_numbered, .player_joined = reel_joined, .player_left = reel_left,
    .input_size = 1, .max_input_bytes = 1, .set_input = reel_input, .read_input = reel_read,
    .write_input = room_write, .world_input = reel_get, .spend_input = reel_spend, .owe_input = reel_owe,
    .check_command = room_command_valid, .command_sequence = NULL,
};

// What two players do in twelve ticks: the first turns the same 3 in every tick, holding 1, and is late in ticks 4 and 5;
// the second turns 2 now and then, holds 2, and once sends what's no input
static const uint8_t reel_rows[] = {
    0, 1, 2, 0, 0, 0, 1, 1, 0x13, 1, 0x22, // Both join
    1, 4, 3,                               // Each again, movement and all
    2, 4, 1, 1, 0x20,                      // The second stands, holding on
    3, 4, 3,
    4, 2 + 4, 1, 2,                        // The first is late, twice: holds on and turns no further
    5, 2, 1, 1, 0x22,
    6, 4, 2, 1, 0x13,                      // Back, and the second turned as far as before
    7, 4, 1, 1, 255,                       // The second's is no input
    8, 4, 1, 1, 0x20,
    9, 4, 2, 1, 0x10,                      // The first stands
    10, 4, 2, 1, 0x13,
    11, 4, 3,
};
enum { REEL_TICKS = 12, REEL_FIRST = 9 * 3, REEL_SECOND = 4 * 2 };

PURR_TEST(consensus_what_moved_is_in_one_tick)
{
    uint8_t digest[32];
    purr_consensus_record record = room_archive(reel_rows, sizeof reel_rows, REEL_TICKS, digest);
    record.players = 2;
    record.compact = true;
    uint64_t hashes[REEL_TICKS];
    uint32_t applied = 0;
    reel_world world = {0};
    PURR_REQUIRE(purr_consensus_verify(&reel_game, &record, &world, hashes, &applied) && applied == REEL_TICKS);
    PURR_CHECK(world.turned[0] == REEL_FIRST && world.held[0] == REEL_TICKS);
    PURR_CHECK(world.turned[1] == REEL_SECOND && world.held[1] == 2 * REEL_TICKS);

    // Followed by a hand, the same match
    reel_world by_hand = {0};
    purr_consensus_hand *hand = purr_consensus_hand_open(&reel_game, &record, &by_hand, hand_let_go);
    PURR_REQUIRE(hand);
    hand_kept kept = {0};
    hand_runs(hand, &kept, REEL_TICKS);
    PURR_CHECK(!memcmp(kept.hashes, hashes, sizeof hashes));
    purr_consensus_hand_close(hand);
    hand_checks(&reel_game, &kept, &record, &by_hand);

    // A seat of its own turns once for each time it's told to, and holds until it's told otherwise
    by_hand = (reel_world){0};
    kept = (hand_kept){0};
    hand = purr_consensus_hand_open(&reel_game, &record, &by_hand, hand_let_go);
    PURR_REQUIRE(hand);
    hand_runs(hand, &kept, 1);
    PURR_REQUIRE(purr_consensus_hand_take(hand, 0));
    const uint32_t before = by_hand.turned[0], held = by_hand.held[0];
    for (int i = 0; i < 2; i++) { // The same twice is as far again
        *(uint8_t *)purr_consensus_hand_input(hand, 0) = 0x15;
        PURR_REQUIRE(purr_consensus_hand_set(hand, 0));
        hand_runs(hand, &kept, i ? 4 : 1);
        PURR_CHECK(*(uint8_t *)purr_consensus_hand_input(hand, 0) == 0x10);
    }
    PURR_CHECK(by_hand.turned[0] == before + 10 && by_hand.held[0] == held + 5);
    purr_consensus_hand_close(hand);
    hand_checks(&reel_game, &kept, &record, &by_hand);
}

// What the room had too late is in the next input this machine sends it, once
static uint8_t reel_sent[640]; // By its tick

static void reel_send(void *self, purr_address to, const void *data, uint32_t size)
{
    room_link *link = self;
    PURR_REQUIRE(purr_address_equal(to, purr_loopback_address(1)));
    purr_reader r = {data, size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    if (kind == 0x10) {
        const uint32_t tick = purr_read_u32(&r);
        PURR_REQUIRE(tick == link->inputs && tick < sizeof reel_sent && size == 6);
        reel_sent[tick] = purr_read_u8(&r);
        link->inputs++;
    } else if (kind == 0x13) {
        PURR_CHECK(purr_read_u32(&r) == link->reports);
        link->hash = purr_read_u64(&r);
        link->reports++;
    } else if (kind == 1) {
        link->hellos++;
    }
}

PURR_TEST(consensus_session_owes_what_the_room_had_too_late)
{
    room_link link = {.sample = 0x13, .limit = 600};
    link.s = purr_session_create(&(purr_session_desc){.game = &reel_game, .sample = room_sample, .user = &link});
    const purr_transport network = {.self = &link, .send = reel_send, .receive = room_receive, .close = room_close};
    purr_session_join_consensus(link.s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(link.s, 0);
    PURR_REQUIRE(link.hellos == 1);
    room_welcome(&link, 1, 0);
    reel_world expected = {.seed = 87, .active = 3};
    uint32_t turned = 0;
    for (uint32_t tick = 0; tick < 60; tick++) {
        // The room closes a tick with what this machine sent for it, but for a few that came too late
        const bool late = tick == 5 || tick == 6 || tick == 20 || tick == 40;
        PURR_REQUIRE(link.inputs > tick && !link.closes);
        const uint8_t mine = reel_sent[tick];
        uint8_t row[24];
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, tick);
        purr_write_u8(&w, tick ? 0 : 2);
        if (!tick) purr_write_bytes(&w, (const uint8_t[]){0, 0, 0, 1}, 4);
        purr_write_u8(&w, late ? 1 : 0);
        if (!late) purr_write_bytes(&w, (const uint8_t[]){1, mine}, 2);
        purr_write_bytes(&w, (const uint8_t[]){1, 0x22}, 2); // The other turns as far in every tick
        purr_write_u8(&w, 0);
        PURR_REQUIRE(!w.overflow);
        room_deliver(&link, 0.25 + tick / 60.0, row, w.size);
        reel_input(&expected, purr_player_from_index(1), &(uint8_t){0x22});
        if (!late) reel_input(&expected, purr_player_from_index(0), &mine);
        if (!late) turned += mine & REEL_TURN;
        reel_tick(&expected, NULL);
        PURR_REQUIRE(link.reports == tick + 1u);
        PURR_CHECK(link.hash == reel_hash(&expected));
    }
    PURR_CHECK(expected.turned[0] == turned && expected.turned[1] == 60 * 2);
    // Every tick's turn, those it had too late among them, but for what went to ticks still to come
    PURR_CHECK(turned == 60 * 3 && expected.held[0] == 60);
    purr_session_destroy(link.s);
}

// ...and so is a press that none of its ticks had. The game's input has four buttons, its high bits (purr_game.pressed)
static void reel_pressed(const void *input, uint64_t *down)
{
    down[0] |= *(const uint8_t *)input >> 4;
}

static void reel_press(void *input, const uint64_t *turned)
{
    *(uint8_t *)input ^= (uint8_t)(turned[0] << 4);
}

enum { PRESS_TICKS = 420 };
static uint8_t press_made[640];        // What the player holds down in each tick
static bool press_late[PRESS_TICKS];   // Whose input comes too late
static uint8_t press_had[PRESS_TICKS]; // What the match has

static void press_sample(void *user, uint32_t tick, void *input)
{
    (void)user;
    *(uint8_t *)input = (uint8_t)((tick < sizeof press_made ? press_made[tick] : 0u) << 4);
}

// Plays it in a room: what this machine sent is in reel_sent
static void press_play(const uint32_t ticks)
{
    purr_game game = reel_game;
    game.presses = 4;
    game.pressed = reel_pressed;
    game.press = reel_press;
    memset(reel_sent, 0, sizeof reel_sent);
    room_link link = {.limit = 600};
    link.s = purr_session_create(&(purr_session_desc){.game = &game, .sample = press_sample, .user = &link});
    const purr_transport network = {.self = &link, .send = reel_send, .receive = room_receive, .close = room_close};
    purr_session_join_consensus(link.s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(link.s, 0);
    room_welcome(&link, 1, 0);
    reel_world expected = {.seed = 87, .active = 3};
    for (uint32_t tick = 0; tick < ticks; tick++) {
        PURR_REQUIRE(link.inputs > tick && !link.closes);
        const uint8_t mine = reel_sent[tick];
        uint8_t row[24];
        purr_writer w = {row, sizeof row, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, tick);
        purr_write_u8(&w, tick ? 0 : 2);
        if (!tick) purr_write_bytes(&w, (const uint8_t[]){0, 0, 0, 1}, 4);
        purr_write_u8(&w, press_late[tick] ? 1 : 0);
        if (!press_late[tick]) purr_write_bytes(&w, (const uint8_t[]){1, mine}, 2);
        purr_write_bytes(&w, (const uint8_t[]){1, 0}, 2);
        purr_write_u8(&w, 0);
        room_deliver(&link, 0.25 + tick / 60.0, row, w.size);
        reel_input(&expected, purr_player_from_index(1), &(uint8_t){0});
        if (!press_late[tick]) reel_input(&expected, purr_player_from_index(0), &mine);
        reel_tick(&expected, NULL);
        press_had[tick] = (uint8_t)(expected.inputs[0] >> 4);
        PURR_REQUIRE(link.reports == tick + 1u);
        PURR_CHECK(link.hash == reel_hash(&expected));
    }
    purr_session_destroy(link.s);
}

static void press_clear(void)
{
    memset(press_made, 0, sizeof press_made);
    memset(press_late, 0, sizeof press_late);
}

static void press_from(const uint32_t from, const uint32_t to, const uint8_t buttons)
{
    for (uint32_t t = from; t < to; t++) press_made[t] |= buttons;
}

static void press_lose(const uint32_t from, const uint32_t to)
{
    for (uint32_t t = from; t < to; t++) press_late[t] = true;
}

// The ticks from `from` on that sent a button the player didn't hold, up to `most` of them: how many
static uint32_t press_added(const uint32_t from, uint32_t *at, const uint32_t most)
{
    uint32_t n = 0;
    for (uint32_t t = from; t < PRESS_TICKS; t++) {
        if ((reel_sent[t] >> 4 & ~press_made[t]) == 0) continue;
        if (n < most) at[n] = t;
        n++;
    }
    return n;
}

static bool press_sent_as_made(void)
{
    for (uint32_t t = 0; t < PRESS_TICKS; t++) if (reel_sent[t] >> 4 != press_made[t]) return false;
    return true;
}

PURR_TEST(consensus_press_no_tick_had_is_made_again_once)
{
    uint32_t at[4] = {0};
    press_clear(); // Three ticks long, and all three too late: once more, for one tick
    press_from(100, 103, 1);
    press_lose(98, 104);
    press_play(PRESS_TICKS);
    PURR_CHECK(press_added(0, at, 4) == 1 && at[0] > 103 && at[0] < 125);
    PURR_CHECK(press_had[at[0]] == 1 && !press_had[at[0] - 1u] && !press_had[at[0] + 1u]);

    press_clear(); // That one too late as well, and the one after it: again until one is in time
    press_from(100, 103, 1);
    press_lose(98, 104);
    press_lose(at[0], at[0] + 1u);
    press_play(PRESS_TICKS);
    PURR_CHECK(press_added(0, at + 1, 3) == 2 && at[1] == at[0] && at[2] > at[1] + 1u && at[2] < at[1] + 25u);
    PURR_CHECK(!press_had[at[1]] && press_had[at[2]] == 1 && !press_had[at[2] + 1u]);

    press_clear(); // Two buttons at once, one let go after the other: both, and no third that was never held
    press_from(100, 102, 2);
    press_from(101, 104, 4);
    press_lose(95, 106);
    press_play(PRESS_TICKS);
    uint32_t seen[4] = {0};
    for (uint32_t t = 0; t < PRESS_TICKS; t++) for (uint32_t b = 0; b < 4; b++) seen[b] += press_had[t] >> b & 1u;
    PURR_CHECK(!seen[0] && seen[1] == 1 && seen[2] == 1 && !seen[3]);
}

PURR_TEST(consensus_press_a_tick_had_is_not_made_again)
{
    press_clear(); // Nothing late: what's sent is what was made
    for (uint32_t t = 20; t < 400; t += 9) press_from(t, t + 1u + t % 4u, (uint8_t)(1u << t % 3u));
    press_play(PRESS_TICKS);
    PURR_CHECK(press_sent_as_made());

    press_clear();
    press_from(100, 103, 1); // Its last tick was in time
    press_lose(98, 102);
    press_from(150, 153, 1); // ...its first
    press_lose(151, 156);
    press_from(200, 260, 1); // Held on through a stall
    press_lose(210, 235);
    press_from(300, 310, 1); // Let go too late: the match has it down for longer, as always
    press_lose(308, 316);
    press_play(PRESS_TICKS);
    PURR_CHECK(press_sent_as_made());
    PURR_CHECK(press_had[102] == 1 && !press_had[101] && press_had[155] == 1 && press_had[315] == 1 && !press_had[316]);

    press_clear(); // So long ago that it answers nothing any more
    press_from(100, 103, 1);
    press_lose(95, 200);
    press_play(PRESS_TICKS);
    PURR_CHECK(!press_had[200] && press_added(200, NULL, 0) == 0);
}

PURR_TEST(consensus_press_made_again_stays_apart_from_others)
{
    press_clear(); // Two of one button in a stall: two, with it up between
    press_from(100, 102, 1);
    press_from(104, 106, 1);
    press_lose(98, 107);
    press_play(PRESS_TICKS);
    uint32_t at[4];
    PURR_REQUIRE(press_added(0, at, 4) == 2);
    PURR_CHECK(at[1] >= at[0] + 2u && press_had[at[0]] && !press_had[at[0] + 1u] && press_had[at[1]]);

    // The player's own press right after the one made again starts a tick later, and one of a single tick is in the match too
    for (uint32_t length = 1; length <= 3; length++) {
        press_from(at[1] + 1u, at[1] + 1u + length, 1);
        press_play(PRESS_TICKS);
        uint32_t presses = 0;
        for (uint32_t t = 1; t < PRESS_TICKS; t++) presses += press_had[t] && !press_had[t - 1u];
        PURR_CHECK(presses == 3);
        for (uint32_t t = at[1] + 1u; t < PRESS_TICKS; t++) press_made[t] = 0;
    }

    press_clear(); // One already held again waits until it's let go
    press_from(100, 102, 1);
    press_from(105, 140, 1);
    press_lose(98, 104);
    press_play(PRESS_TICKS);
    PURR_REQUIRE(press_added(0, at, 4) == 1);
    PURR_CHECK(at[0] == 141);
}

// Whatever is pressed and whatever comes too late: every press is in exactly one run of ticks the match had, and the match
// never counts more of them than were made
PURR_TEST(consensus_every_press_is_in_the_match_once)
{
    uint32_t dice = 1, made = 0, again = 0;
#define PRESS_ROLL(n) (dice = dice * 1664525u + 1013904223u, (dice >> 8) % (n))
    for (uint32_t round = 0; round < 60; round++) {
        press_clear();
        for (uint32_t b = 0; b < 3; b++) { // Mashed, tapped, held
            for (uint32_t t = 20 + PRESS_ROLL(9); t < PRESS_TICKS - 110;) {
                const uint32_t length = 1 + PRESS_ROLL(b == 2 ? 20 : 4);
                press_from(t, t + length, (uint8_t)(1u << b));
                t += length + (b ? 12 + PRESS_ROLL(30) : 3 + PRESS_ROLL(4));
            }
        }
        for (uint32_t t = 25; t < PRESS_TICKS - 100; t += 14 + PRESS_ROLL(30)) press_lose(t, t + 1 + PRESS_ROLL(12));
        press_play(PRESS_TICKS);
        for (uint32_t b = 0; b < 3; b++) {
            uint32_t presses = 0, had = 0, edges = 0;
            for (uint32_t t = 1, in = 0; t < PRESS_TICKS; t++) {
                presses += (press_made[t] >> b & 1u) && !(press_made[t - 1u] >> b & 1u);
                edges += (press_had[t] >> b & 1u) && !(press_had[t - 1u] >> b & 1u);
                if (!(reel_sent[t] >> (4 + b) & 1u)) in = 0;
                else if (!in && !press_late[t]) in = 1, had++; // The first of its ticks that was in time
            }
            PURR_CHECK(had == presses);
            PURR_CHECK(edges <= presses);
            made += presses;
        }
        again += press_added(0, NULL, 0);
    }
#undef PRESS_ROLL
    printf("    %u presses, %u of them made again\n", made, again);
    PURR_CHECK(again > 200);
}

enum { OUT_LATE = 48, OUT_FROM = 60, OUT_TO = 140, OUT_TICKS = 260 };

static void out_sample(void *user, uint32_t tick, void *input)
{
    press_sample(user, tick, input);
    *(uint8_t *)input |= 1;
}

// As reel_send, where a machine that stood still goes on from later ticks than it left off at
static void out_send(void *self, purr_address to, const void *data, uint32_t size)
{
    room_link *link = self;
    const uint8_t *m = data;
    if (*m == 0x10) {
        const uint32_t tick = m[1] | (uint32_t)m[2] << 8;
        PURR_REQUIRE(size == 6 && tick >= link->inputs);
        link->inputs = tick;
    }
    reel_send(self, to, data, size);
}

// The relay heard nothing of this player for the game's timeout: they leave the match, whose ticks go on coming, and their
// first word brings them back. What they did meanwhile and right before isn't in the match, and isn't added once they're
// back. `stood`: the machine stood still from OUT_LATE on and gets it all at once
static void room_out_and_back(const bool stood)
{
    purr_game game = reel_game;
    game.presses = 4;
    game.pressed = reel_pressed;
    game.press = reel_press;
    press_clear();
    press_from(OUT_LATE + 4, OUT_LATE + 6, 1); // Late, then left
    press_from(OUT_FROM + 30, OUT_FROM + 33, 2);
    press_from(OUT_TO + 60, OUT_TO + 63, 4);
    memset(reel_sent, 0, sizeof reel_sent);
    room_link link = {.limit = 600};
    link.s = purr_session_create(&(purr_session_desc){.game = &game, .sample = out_sample, .user = &link});
    const purr_transport network = {.self = &link, .send = out_send, .receive = room_receive, .close = room_close};
    purr_session_join_consensus(link.s, network, purr_loopback_address(1), NULL, 0);
    purr_session_update(link.s, 0);
    room_welcome(&link, 1, 0);
    reel_world expected = {.seed = 87, .active = 3};
    static room_record rows[OUT_TICKS];
    uint32_t queued = 0;
    for (uint32_t tick = 0; tick < OUT_TICKS; tick++) {
        const bool out = tick >= OUT_FROM && tick < OUT_TO, late = tick >= OUT_LATE && tick < OUT_FROM;
        PURR_REQUIRE(!link.closes && (out || late || link.inputs > tick));
        const uint8_t mine = out || late ? 0 : reel_sent[tick];
        room_record *row = &rows[queued++];
        purr_writer w = {row->bytes, sizeof row->bytes, 0, false, false};
        purr_write_u8(&w, 0x82);
        purr_write_varint(&w, tick);
        purr_write_u8(&w, tick == 0 ? 2 : tick == OUT_FROM || tick == OUT_TO ? 1 : 0);
        if (tick == 0) purr_write_bytes(&w, (const uint8_t[]){0, 0, 0, 1}, 4);
        if (tick == OUT_FROM || tick == OUT_TO) purr_write_bytes(&w, (const uint8_t[]){tick == OUT_FROM, 0}, 2);
        purr_write_u8(&w, late ? 1 : 0);
        if (!out && !late) purr_write_bytes(&w, (const uint8_t[]){1, mine}, 2);
        purr_write_bytes(&w, (const uint8_t[]){1, 0x22}, 2);
        purr_write_u8(&w, 0);
        PURR_REQUIRE(!w.overflow);
        row->size = w.size;
        if (tick == OUT_FROM) reel_left(&expected, purr_player_from_index(0));
        if (tick == OUT_TO) reel_joined(&expected, purr_player_from_index(0));
        reel_input(&expected, purr_player_from_index(1), &(uint8_t){0x22});
        if (!out && !late) reel_input(&expected, purr_player_from_index(0), &mine);
        reel_tick(&expected, NULL);
        if (stood && tick >= OUT_LATE && tick < OUT_TO - 1) continue; // It comes to with all of them, and speaks
        link.batch = rows;
        link.queued = queued;
        queued = 0;
        purr_session_update(link.s, 0.25 + tick / 60.0);
        for (int i = 0; i < 200 && link.reports < tick + 1u; i++) purr_session_update(link.s, 0.25 + tick / 60.0 + i * 1e-5);
        PURR_REQUIRE(!link.queued && link.reports == tick + 1u);
        PURR_CHECK(link.hash == reel_hash(&expected));
        const purr_view_worlds view = purr_session_view(link.s);
        PURR_REQUIRE(view.current);
        const reel_world *now = view.current;
        // Nothing of theirs is guessed at in a match they aren't in
        if (tick >= OUT_FROM && tick < OUT_TO) PURR_CHECK(now->active == 2 && now->turned[0] == expected.turned[0]);
        if (tick > OUT_TO) PURR_CHECK(now->active == 3 && now->turned[0] >= expected.turned[0]);
    }
    // Each tick is turned once from the return on, and only the press made then is there
    for (uint32_t t = OUT_TO; t < OUT_TICKS; t++) PURR_CHECK(reel_sent[t] == (press_made[t] << 4 | 1));
    PURR_CHECK(expected.turned[0] == 1u * (OUT_LATE + OUT_TICKS - OUT_TO) && expected.held[0] == 4 * 3);
    const purr_client_status status = purr_session_status_of(link.s).client;
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.player.id == 1);
    purr_session_destroy(link.s);
}

PURR_TEST(consensus_session_plays_on_after_the_match_had_its_player_leave)
{
    room_out_and_back(false);
    room_out_and_back(true);
}

static void wide_let_go(void *input, const void *held)
{
    (void)held;
    memset(input, 0, WIDE_INPUT);
}

// A game whose inputs go as what differs from an earlier one: the hand writes whole ones, whatever the recording did
PURR_TEST(consensus_hand_follows_inputs_sent_as_what_differs)
{
    purr_game game = wide_game;
    game.write_input_delta = wide_write_delta;
    game.read_input_delta = wide_read_delta;
    static uint8_t bytes[4096];
    static wide_world world;
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    uint8_t whole[1 + WIDE_INPUT] = {0};
    memset(whole + 1, 40, WIDE_INPUT);
    purr_write_bytes(&w, (const uint8_t[]){0, 1, 2, 0, 0, 0, 1}, 7);
    for (int p = 0; p < 2; p++) {
        purr_write_u8(&w, sizeof whole);
        purr_write_bytes(&w, whole, sizeof whole);
    }
    for (uint8_t t = 1; t < 20; t++) purr_write_bytes(&w, (const uint8_t[]){t, 4, 2, 3, 1, 5, t}, 7); // The first's fifth byte alone
    uint8_t digest[32];
    purr_sha256_of(bytes, w.size, digest);
    const purr_consensus_record record = {.simulation = room_build, .digest = digest, .data = bytes, .size = w.size, .players = 2,
        .seed = 87, .ticks = 20, .compact = true};
    uint64_t hashes[20];
    uint32_t applied = 0;
    PURR_REQUIRE(purr_consensus_verify(&game, &record, &world, hashes, &applied) && applied == 20);
    for (int taken = 0; taken <= 1; taken++) {
        memset(&world, 0, sizeof world);
        purr_consensus_hand *hand = purr_consensus_hand_open(&game, &record, &world, wide_let_go);
        PURR_REQUIRE(hand);
        static hand_kept kept;
        memset(&kept, 0, sizeof kept);
        hand_runs(hand, &kept, 10);
        if (taken) {
            PURR_REQUIRE(purr_consensus_hand_take(hand, 0));
            memset(purr_consensus_hand_input(hand, 0), 40, WIDE_INPUT);
        }
        for (uint8_t t = 10; t < 20; t++) {
            if (taken) ((uint8_t *)purr_consensus_hand_input(hand, 0))[5] = t;
            if (taken) PURR_REQUIRE(purr_consensus_hand_set(hand, 0));
            hand_runs(hand, &kept, 1);
        }
        PURR_CHECK(!memcmp(kept.hashes, hashes, sizeof hashes));
        purr_consensus_hand_close(hand);
        hand_checks(&game, &kept, &record, &world);
    }
}

// A recording that breaks off says so at the tick it does, and what ran stands
PURR_TEST(consensus_hand_refuses_a_recording_it_cannot_read)
{
    uint8_t bytes[sizeof room_archive_decisions], digest[32];
    memcpy(bytes, room_archive_decisions, sizeof bytes);
    bytes[46] = 9; // The fourth tick's number
    purr_consensus_record record = room_archive(bytes, sizeof bytes, 5, digest);
    purr_game game = room_game;
    game.uses_finish = false;
    game.ended = NULL;
    room_world world = {0};
    purr_consensus_hand *hand = purr_consensus_hand_open(&game, &record, &world, hand_let_go);
    PURR_REQUIRE(hand);
    hand_kept kept = {0};
    uint64_t hash;
    hand_runs(hand, &kept, 3);
    PURR_CHECK(purr_consensus_hand_tick(hand, &hash) == -1 && strstr(purr_consensus_hand_error(hand), "can't be read"));
    PURR_CHECK(world.tick == 3 && !purr_consensus_hand_take(hand, 0) && purr_consensus_hand_tick(hand, &hash) == -1);
    purr_consensus_hand_close(hand);
    digest[0] ^= 1;
    PURR_CHECK(!purr_consensus_hand_open(&game, &record, &world, hand_let_go));
    record.simulation = (const uint8_t[32]){1};
    PURR_CHECK(!purr_consensus_hand_open(&game, &record, &world, hand_let_go));
}
