// sanitize_input.purr: what a tick has of a player is what Sanitize makes of the input they sent for it, on every machine
// and however it came there: left out because it's the same as the last, sent as what differs, to a player who joined from
// a checkpoint, or in a tick that was predicted. `truth` is a world given each closed tick's inputs one by one.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/sha256.h"
#include "purr_test.h"

enum { SEATS = 3, TICKS = 1300, SEED = 87, CHECKPOINT = 300 };

// What a player sends for a tick
typedef void (*script)(uint32_t slot, uint32_t tick, Controls *in);

#define MUST(condition) \
    do { \
        if (!(condition)) { \
            printf("    %s:%d: the test's room: %s\n", __FILE__, __LINE__, #condition); \
            fflush(stdout); \
            abort(); \
        } \
    } while (0)

static Runner runner_of(const void *world, const uint32_t player)
{
    const purr_world *w = world;
    const purr_entity e = w ? w->Seats.runners.at[player] : (purr_entity){0};
    return w && purr_entity_exists(&w->entities, e, w->purr_identity_clock) ? purr_get_Runner(w, e) : (Runner){0};
}

static uint32_t rolled(uint32_t *state) // xorshift
{
    *state ^= *state << 13;
    *state ^= *state >> 17;
    *state ^= *state << 5;
    return *state;
}

static uint32_t roll_of(const uint32_t slot, const uint32_t tick, const uint32_t seed)
{
    uint32_t state = (seed * 0x9e3779b9u) ^ (slot * 0x85ebca6bu) ^ (tick * 0xc2b2ae35u) ^ 0x5bd1e995u;
    if (!state) state = 1;
    rolled(&state);
    rolled(&state);
    return rolled(&state);
}

// ---- A room with no server: its relay closes ticks as the real one does ----

#ifndef HIDDEN // It hides nothing

typedef struct message {
    uint32_t size;
    uint8_t bytes[1200];
} message;

typedef struct peer {
    purr_session *s;
    purr_game game;
    uint32_t slot, history;
    bool here, live, entering, margins;
    message *in;
    uint32_t in_from, in_count, in_room;
    uint8_t inputs[TICKS][64], sizes[TICKS];
    uint64_t hashes[TICKS];
    uint32_t said[TICKS]; // Frame of each hash report
    uint32_t sent_at[TICKS]; // Frame of each submission, even one that misses its tick
} peer;

static struct {
    peer peers[SEATS];
    script plays;
    bool (*late)(uint32_t slot, uint32_t tick);
    uint32_t frame, tick, active, seen;
    uint8_t *rows;
    uint32_t starts[TICKS + 1];
    uint8_t chains[TICKS + 1][32];
    uint32_t received[SEATS];
    uint8_t previous[SEATS][64], previous_size[SEATS]; // As the relay keeps them: the bytes that came
    // The match as its closed ticks say it
    purr_world truth;
    uint64_t hashes[TICKS];
    Controls held[TICKS][SEATS]; // What each one's last input leaves after each tick: what a later one can be told by
    bool has[TICKS][SEATS];
    uint32_t differed; // Inputs that came as what differs
    // The world of the last checkpoint, as the first player had it
    uint8_t *world;
    uint32_t world_size, world_tick;
    uint32_t received_then[SEATS], active_then, seen_then;
    uint8_t other[32];     // The simulation ID a changed build has...
    uint32_t rebuilt_from; // ...and the first tick it ran, from which `truth` isn't followed
} room;

static void tell(peer *p, const void *bytes, const uint32_t size)
{
    MUST(size <= sizeof p->in->bytes);
    if (p->in_count == p->in_room) {
        p->in_room = p->in_room ? p->in_room * 2u : 64u;
        p->in = realloc(p->in, p->in_room * sizeof *p->in);
        MUST(p->in);
    }
    message *m = &p->in[p->in_count++];
    m->size = size;
    memcpy(m->bytes, bytes, size);
}

static uint32_t row_size(const uint32_t tick) { return room.starts[tick + 1u] - room.starts[tick]; }

static void give_rows(peer *p, const uint32_t from, const uint32_t to)
{
    for (uint32_t t = from; t < to; t++) {
        uint8_t bytes[600];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        purr_write_u8(&w, 0x81);
        purr_write_u8(&w, 0); // No report
        purr_write_u64(&w, 0);
        purr_write_bytes(&w, room.rows + room.starts[t], row_size(t));
        MUST(!w.overflow);
        tell(p, bytes, w.size);
    }
}

static void peer_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)to;
    peer *p = self;
    const uint8_t *m = data;
    purr_reader r = {m, size, 1, false};
    const uint32_t number = size >= 5u ? purr_read_u32(&r) : 0;
    if (m[0] == 0x10) {
        MUST(number < TICKS && size > 5u && size - 5u <= sizeof p->inputs[0]);
        MUST(!p->sent_at[number]);
        p->sent_at[number] = room.frame;
        if (number < room.tick || (room.late && room.late(p->slot, number))) return;
        memcpy(p->inputs[number], m + 5, size - 5u);
        p->sizes[number] = (uint8_t)(size - 5u);
    } else if (m[0] == 0x11) {
        // The game has no commands: what's said of builds alone
        MUST(size - 5u <= sizeof p->inputs[0]);
        room.received[p->slot]++;
        MUST(room.received[p->slot] == number);
    } else if (m[0] == 0x13) {
        MUST(number < TICKS && !p->said[number]);
        p->hashes[number] = purr_read_u64(&r);
        p->said[number] = room.frame;
    } else if (m[0] == 0x15) {
        if (number < p->history) {
            give_rows(p, number, number + 128u < p->history ? number + 128u : p->history);
            return;
        }
        uint8_t bytes[38];
        purr_writer w = {bytes, sizeof bytes, 0, false, false};
        MUST(room.tick - number <= 128u);
        purr_write_u8(&w, 0x87);
        purr_write_u32(&w, room.tick);
        purr_write_bytes(&w, room.chains[room.tick], 32);
        purr_write_u8(&w, 1);
        tell(p, bytes, w.size);
        p->history = room.tick;
        give_rows(p, number, room.tick);
        p->entering = true;
    }
}

static uint32_t peer_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    peer *p = self;
    if (p->in_from == p->in_count) return 0;
    const message *m = &p->in[p->in_from++];
    MUST(m->size <= capacity);
    memcpy(data, m->bytes, m->size);
    *from = purr_loopback_address(1);
    return m->size;
}

static void peer_close(void *self) { ((peer *)self)->here = false; }

static void sample(void *user, const uint32_t tick, void *input)
{
    Controls in = {0};
    room.plays(((const peer *)user)->slot, tick, &in);
    *(Controls *)input = in;
}

static void enter_with(const uint32_t slot, const bool from_checkpoint, const bool changes_only)
{
    peer *p = &room.peers[slot];
    *p = (peer){.slot = slot, .game = purr_game_api, .here = true, .margins = changes_only};
    p->s = purr_session_create(&(purr_session_desc){.game = &p->game, .sample = sample, .user = p, .changes_only = changes_only});
    purr_session_join_consensus(p->s, (purr_transport){.self = p, .send = peer_send, .receive = peer_receive, .close = peer_close},
                                purr_loopback_address(1), NULL, 0);
    uint8_t bytes[1200];
    purr_writer w = {bytes, sizeof bytes, 0, false, false};
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, SEATS, (uint8_t)slot}, 4);
    purr_write_u32(&w, SEED);
    purr_write_u32(&w, 216000);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, room.tick);
    purr_write_bytes(&w, room.chains[room.tick], 32);
    purr_write_u32(&w, from_checkpoint ? room.world_tick : 0);
    if (from_checkpoint) {
        MUST(room.world && room.world_tick);
        uint8_t digest[32];
        purr_sha256_of(room.world, room.world_size, digest);
        purr_write_bytes(&w, room.chains[room.world_tick], 32);
        purr_write_u64(&w, room.peers[0].hashes[room.world_tick - 1u]);
        purr_write_u8(&w, (uint8_t)room.active_then);
        purr_write_u8(&w, (uint8_t)room.seen_then);
        purr_write_u8(&w, (uint8_t)room.active_then); // All of them agree on it, and the first gives it
        purr_write_u8(&w, 0);
        for (uint32_t i = 0; i < SEATS; i++) purr_write_u32(&w, room.received_then[i]);
        purr_write_u32(&w, room.world_size);
        purr_write_bytes(&w, digest, 32);
    }
    purr_write_u8(&w, 254); // The longest input
    purr_write_u8(&w, 1);   // Unchanged ones are left out
    MUST(!w.overflow);
    p->history = room.tick;
    tell(p, bytes, w.size);
    for (uint32_t at = 0; from_checkpoint && at < room.world_size; at += 1024u) {
        w.size = 0;
        purr_write_u8(&w, 0x86);
        purr_write_u32(&w, room.world_tick);
        purr_write_u32(&w, at);
        purr_write_bytes(&w, room.world + at, room.world_size - at < 1024u ? room.world_size - at : 1024u);
        tell(p, bytes, w.size);
    }
    p->entering = !room.tick;
}

static void enter(const uint32_t slot, const bool from_checkpoint)
{
    enter_with(slot, from_checkpoint, false);
}

// An input as it came, whole or as what differs from the sender's of an earlier tick, given to `truth`
static void truth_takes(const uint32_t slot, const uint8_t *bytes, const uint32_t size)
{
    Controls in = {0};
    if (!bytes[0]) {
        MUST(purr_game_api.read_input(bytes + 1, size - 1u, &in));
    } else {
        const uint32_t base = room.tick - bytes[0];
        PURR_CHECK(base < room.tick && base / CHECKPOINT == room.tick / CHECKPOINT && room.has[base][slot]);
        MUST(purr_game_api.read_input_delta(bytes + 1, size - 1u, &room.held[base][slot], &in));
        room.differed++;
    }
    purr_world_set_input(&room.truth, purr_player_from_index((int32_t)slot), in);
    room.held[room.tick][slot] = in;
    room.has[room.tick][slot] = true;
}

static void close_tick(void)
{
    MUST(room.tick < TICKS);
    const uint32_t tick = room.tick;
    if (!room.rows) room.rows = malloc((size_t)TICKS * 256u);
    purr_writer w = {room.rows + room.starts[tick], 256, 0, false, false};
    purr_write_varint(&w, tick);
    const uint32_t flags_at = w.size;
    uint8_t flags = 0, joined[SEATS] = {0}, joins = 0;
    purr_write_u8(&w, 0);
    for (uint32_t i = 0; i < SEATS; i++) {
        if (!room.peers[i].entering) continue;
        room.peers[i].entering = false;
        room.peers[i].live = true;
        joined[joins++] = (uint8_t)i;
        room.previous_size[i] = 0;
        room.active |= 1u << i;
        purr_game_api.player_joined(&room.truth, purr_player_from_index((int32_t)i));
    }
    room.seen |= room.active;
    if (joins) {
        flags |= 1u;
        purr_write_varint(&w, joins);
        for (uint32_t i = 0; i < joins; i++) purr_write_bytes(&w, (const uint8_t[]){0, joined[i]}, 2);
    }
    uint8_t late = 0, same = 0;
    for (uint32_t i = 0; i < SEATS; i++) {
        const peer *p = &room.peers[i];
        const uint8_t bit = (uint8_t)(1u << i), size = p->sizes[tick];
        if (!(room.active & bit)) continue;
        if (tick % CHECKPOINT == 0) room.previous_size[i] = 0;
        if (!size) late |= bit;
        else if (room.previous_size[i] == size && !memcmp(room.previous[i], p->inputs[tick], size)) same |= bit;
        room.previous_size[i] = size;
        memcpy(room.previous[i], p->inputs[tick], size);
        if (size) {
            truth_takes(i, p->inputs[tick], size);
        } else if (tick && room.has[tick - 1u][i] && tick % CHECKPOINT) { // Theirs of before, whose movement is spent
            room.held[tick][i] = room.held[tick - 1u][i];
            if (purr_game_api.spend_input) purr_game_api.spend_input(&room.held[tick][i]);
            room.has[tick][i] = true;
        }
    }
    if (late) {
        flags |= 2u;
        purr_write_u8(&w, late);
    }
    if (same) {
        flags |= 4u;
        purr_write_u8(&w, same);
    }
    for (uint32_t i = 0; i < SEATS; i++) {
        if (!((room.active & ~(uint32_t)(late | same)) >> i & 1u)) continue;
        purr_write_u8(&w, room.peers[i].sizes[tick]);
        purr_write_bytes(&w, room.peers[i].inputs[tick], room.peers[i].sizes[tick]);
    }
    MUST(!w.overflow);
    w.data[flags_at] = flags;
    room.starts[tick + 1u] = room.starts[tick] + w.size;
    uint8_t linked[32 + 256];
    memcpy(linked, room.chains[tick], 32);
    memcpy(linked + 32, w.data, w.size);
    purr_sha256_of(linked, 32u + w.size, room.chains[tick + 1u]);
    for (uint32_t i = 0; i < SEATS; i++) {
        peer *p = &room.peers[i];
        if (!p->live) continue;
        uint8_t row[258] = {0x82};
        if (p->margins) {
            row[0] = 0x8a; // One tick of round trip, the rest spent waiting at the relay
            row[1] = p->sizes[tick] ? (uint8_t)((room.frame - p->sent_at[tick] - 1u) * 16u) : UINT8_MAX;
        }
        const uint32_t header = p->margins ? 2u : 1u;
        memcpy(row + header, w.data, w.size);
        tell(p, row, w.size + header);
    }
    purr_world_tick(&room.truth);
    room.hashes[tick] = purr_world_hash(&room.truth);
    room.tick++;
    if (room.tick % CHECKPOINT) return;
    memcpy(room.received_then, room.received, sizeof room.received);
    room.active_then = room.active;
    room.seen_then = room.seen;
}

static void frame(void)
{
    room.frame++;
    if (room.frame > 9u) close_tick();
    for (uint32_t i = 0; i < SEATS; i++) {
        peer *p = &room.peers[i];
        if (!p->s) continue;
        purr_session_update(p->s, room.frame / 60.0);
        purr_session_event event;
        while (purr_session_next_event(p->s, &event))
            if (event.kind == PURR_SESSION_DISCONNECTED_EVENT) printf("    tick %u: player %u is out: %s\n", room.tick, i, event.message);
    }
    const purr_view_worlds view = purr_session_view(room.peers[0].s);
    if (!view.verified || !view.verified_tick || view.verified_tick % CHECKPOINT || view.verified_tick == room.world_tick) return;
    MUST(room.peers[0].said[view.verified_tick - 1u]);
    free(room.world);
    room.world_tick = view.verified_tick;
    room.world = purr_game_api.pack_delta(view.verified, NULL, NULL, 0, false, &room.world_size);
    MUST(room.world);
}

static void play_to(const uint32_t tick)
{
    while (room.tick < tick) frame();
}

static void open_room(const uint32_t players, const script plays, bool (*late)(uint32_t slot, uint32_t tick))
{
    memset(&room, 0, sizeof room);
    room.plays = plays;
    room.late = late;
    purr_game_api.start(&room.truth, 1.0f / 60.0f, NULL, SEED);
    for (uint32_t i = 0; i < players; i++) enter(i, false);
}

// Everyone came to the same world as `truth` in every tick they were there for
static void check_room(void)
{
    for (uint32_t i = 0; i < SEATS; i++) {
        const peer *p = &room.peers[i];
        if (!p->s) continue;
        uint32_t said = 0, wrong = 0, first = 0;
        for (uint32_t t = 0; t < room.tick; t++) {
            if (!p->said[t]) continue;
            said++;
            if (p->hashes[t] != room.hashes[t] && !wrong++) first = t;
        }
        PURR_CHECK(p->here && purr_session_status_of(p->s).client.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(said > 40u);
        if (wrong) printf("    player %u came to another world in %u of %u ticks, first in %u\n", i, wrong, said, first);
        PURR_CHECK(!wrong);
    }
}

static void let_go(void *input, const void *held)
{
    (void)held;
    memset(input, 0, sizeof(Controls));
}

// The room's closed ticks, run again: by the playback, and by a hand that follows them
static void check_record(void)
{
    uint8_t digest[32];
    purr_sha256_of(room.rows, room.starts[room.tick], digest);
    const purr_consensus_record record = {.simulation = purr_game_api.simulation, .digest = digest, .data = room.rows,
        .size = room.starts[room.tick], .players = SEATS, .seed = SEED, .ticks = room.tick, .compact = true};
    static uint64_t hashes[TICKS];
    uint32_t applied = 0;
    purr_world world = {0};
    PURR_CHECK(purr_consensus_verify(&purr_game_api, &record, &world, hashes, &applied) && applied == room.tick);
    PURR_CHECK(!memcmp(hashes, room.hashes, room.tick * sizeof *hashes));
    purr_world_free(&world);

    memset(&world, 0, sizeof world);
    purr_consensus_hand *hand = purr_consensus_hand_open(&purr_game_api, &record, &world, let_go);
    PURR_REQUIRE(hand);
    uint32_t wrong = 0;
    for (uint32_t t = 0; t < room.tick; t++) {
        uint64_t hash = 0;
        PURR_REQUIRE(purr_consensus_hand_tick(hand, &hash) == 1);
        wrong += hash != room.hashes[t];
    }
    PURR_CHECK(!wrong);
    purr_consensus_hand_close(hand);
    purr_world_free(&world);

    // ...and by one that takes a player over for a while, past a checkpoint where there is one: what it wrote of it all,
    // run again, is what it came to
    memset(&world, 0, sizeof world);
    hand = purr_consensus_hand_open(&purr_game_api, &record, &world, let_go);
    PURR_REQUIRE(hand);
    uint8_t *rows = malloc((size_t)TICKS * 256u);
    MUST(rows);
    uint32_t size = 0;
    static uint64_t by_hand[TICKS];
    for (uint32_t t = 0; t < room.tick; t++) {
        const uint32_t from = 40u, until = room.tick > CHECKPOINT ? CHECKPOINT + 2u : 80u;
        if (t == from) PURR_REQUIRE(purr_consensus_hand_take(hand, 0));
        if (t == until) PURR_REQUIRE(purr_consensus_hand_give(hand, 0));
        if (t >= from && t < until && t % 3u) { // Two ticks of three told, and in the third as they were left
            Controls in = {0};
            room.plays(0, t / 9u * 9u, &in);
            *(Controls *)purr_consensus_hand_input(hand, 0) = in;
            PURR_REQUIRE(purr_consensus_hand_set(hand, 0));
        }
        PURR_REQUIRE(purr_consensus_hand_tick(hand, &by_hand[t]) == 1);
        const purr_consensus_hand_state said = purr_consensus_hand_said(hand);
        MUST(size + said.row_size <= TICKS * 256u);
        memcpy(rows + size, said.row, said.row_size);
        size += said.row_size;
    }
    purr_consensus_hand_digest(hand, digest);
    purr_consensus_hand_close(hand);
    purr_consensus_record made = record;
    made.data = rows;
    made.size = size;
    purr_world again = {0};
    PURR_CHECK(purr_consensus_verify(&purr_game_api, &made, &again, hashes, &applied) && applied == room.tick);
    PURR_CHECK(!memcmp(hashes, by_hand, room.tick * sizeof *hashes));
    purr_world_free(&again);
    purr_world_free(&world);
    free(rows);
}

static void close_room(void)
{
    for (uint32_t i = 0; i < SEATS; i++) {
        purr_session_destroy(room.peers[i].s);
        free(room.peers[i].in);
    }
    free(room.rows);
    free(room.world);
    purr_world_free(&room.truth);
}

static void hold_count(const uint32_t slot, const uint32_t tick, Controls *in)
{
    if (slot) return;
    // Sanitize doubles the count. A brief release can still be on its way when the player presses again.
    in->count = tick >= 350u && tick != 700u;
    if (tick >= 710u && tick < 730u) in->extra = (int32_t)tick; // Changing every tick between checkpoints
#ifdef MOVES
    in->steps = tick >= 750u && tick < 760u;
    in->autoStep = tick >= 800u && tick < 810u;
#endif
}

static bool late_press_and_refresh(const uint32_t slot, const uint32_t tick)
{
    return !slot && ((tick >= 350u && tick < 355u) || (tick >= 900u && tick < 910u));
}

PURR_TEST(consensus_changes_only_pairs_inputs_with_checkpoint_hashes_and_retries_late_inputs)
{
    open_room(0, hold_count, late_press_and_refresh);
    enter_with(0, false, true);
    enter(1, false); // The same relay with the default sends
    play_to(610);
    PURR_CHECK(room.world_tick == 600);
    enter_with(2, true, true);
    play_to(990);
    const peer *p = &room.peers[0];
    PURR_CHECK(p->sent_at[0]);
    uint32_t last = 0, checkpoint = 0;
    for (uint32_t t = 0; t < room.tick; t++) {
        PURR_CHECK(room.peers[1].sent_at[t] && room.peers[1].said[t]);
        PURR_CHECK(room.peers[1].hashes[t] == room.hashes[t]);
        PURR_CHECK((p->said[t] != 0) == ((t + 1u) % CHECKPOINT == 0));
        if (p->said[t]) {
            PURR_CHECK(p->hashes[t] == room.hashes[t]);
            // The checkpoint hash and a current input go in the same update.
            uint32_t next = t + 1u;
            while (next < TICKS && p->sent_at[next] != p->said[t]) next++;
            PURR_REQUIRE(next < TICKS);
            checkpoint = next;
        }
        // Confirmed idle and held inputs go again 60 ticks after the last send, including retries.
        if (p->sent_at[t]) {
            if ((t < 350u || (t >= 380u && t < 700u)) && t != checkpoint && t > last + 1u)
                PURR_CHECK(t == last + 60u && p->sent_at[t + 1u]);
            last = t;
        }
        PURR_CHECK(t - last < 60u);
        if (t >= 710u && t < 730u) PURR_CHECK(p->sent_at[t]);
    }

    PURR_CHECK(room.peers[2].said[899] && room.peers[2].hashes[899] == room.hashes[899]);
    // Frame 10 closes tick 0. Every sample up to the frame closing 355 must go, even after the first miss.
    for (uint32_t t = 350; t <= 355; t++) PURR_CHECK(p->sent_at[t]);
    PURR_CHECK(p->sent_at[356] && p->sent_at[356] < 365);
    PURR_CHECK(p->sent_at[700] && p->sent_at[701] && p->sent_at[702]);
    // The checkpoint alone never needs confirmation, even when late. It resets the idle timer.
    PURR_REQUIRE(checkpoint >= 900u && checkpoint < 910u && !p->sizes[checkpoint]);
    for (uint32_t t = checkpoint + 1u; t < checkpoint + 60u; t++) PURR_CHECK(!p->sent_at[t]);
    PURR_CHECK(p->sent_at[checkpoint + 60u] && p->sent_at[checkpoint + 61u]);
    const purr_client_status status = purr_session_status_of(p->s).client;
    PURR_CHECK(status.late_ticks == 6 && !status.inputs_late);
    PURR_CHECK(status.ping_ms == 17);
    const Runner first = runner_of(&room.truth, 0);
    PURR_CHECK(first.counted == (990 - 355 - 1) * 2);
#ifdef MOVES
    PURR_CHECK(first.steps == 20); // Movement supplied by the player and movement added by Sanitize
#endif
    check_record();
    close_room();
}

static void tap_during_retry(const uint32_t slot, const uint32_t tick, Controls *in)
{
    if (!slot) in->count = tick == 71u;
}

static bool late_except_retry(const uint32_t slot, const uint32_t tick)
{
    return !slot && tick >= 60u && tick < 80u && tick != 70u;
}

PURR_TEST(consensus_changes_only_an_old_refresh_cannot_confirm_a_new_release)
{
    open_room(0, tap_during_retry, late_except_retry);
    enter_with(0, false, true);
    play_to(110);
    const peer *p = &room.peers[0];
    // The opening sends ticks 0..2. The idle refresh starts at 62 and keeps missing until tick 70.
    PURR_CHECK(p->sent_at[2] && !p->sent_at[60] && !p->sent_at[61]);
    for (uint32_t t = 62; t <= 80; t++) PURR_CHECK(p->sent_at[t] && !p->said[t]);
    // By the time 70 closes (frame 80) the player pressed and released. Although 70 has the same
    // bytes as the release, a tick of the release itself must confirm it.
    PURR_CHECK(p->sizes[70] && p->sent_at[72] < 80);
    PURR_CHECK(p->sizes[80] && !p->sent_at[100]);
    close_room();
}

static void change_near_checkpoint(const uint32_t slot, const uint32_t tick, Controls *in)
{
    // The first player's change is last sent for 242, making an idle refresh due at 302.
    // The second has a change on its way at the checkpoint, the third changes just then.
    in->count = tick >= (slot == 0 ? 240u : slot == 1 ? 300u : 302u);
}

static bool late_near_checkpoint(const uint32_t slot, const uint32_t tick)
{
    (void)slot;
    return tick >= 300u && tick < 310u;
}

PURR_TEST(consensus_changes_only_a_checkpoint_keeps_changes_and_idle_refreshes_pending)
{
    open_room(0, change_near_checkpoint, late_near_checkpoint);
    for (uint32_t i = 0; i < SEATS; i++) enter_with(i, false, true);
    play_to(350);
    PURR_CHECK(room.peers[0].sent_at[242]);
    for (uint32_t t = 243; t < 302; t++) PURR_CHECK(!room.peers[0].sent_at[t]);
    for (uint32_t i = 0; i < SEATS; i++) {
        const peer *p = &room.peers[i];
        PURR_CHECK(p->said[299] && p->hashes[299] == room.hashes[299]);
        PURR_CHECK(p->sent_at[302] == p->said[299]); // One submission serves both purposes
        for (uint32_t t = 302; t <= 311; t++) PURR_CHECK(p->sent_at[t] && !p->said[t]);
        PURR_CHECK(p->sizes[310] && !p->sent_at[340]);
    }
    close_room();
}

#ifdef MOVES
static void steps_by_itself(const uint32_t slot, const uint32_t tick, Controls *in)
{
    (void)tick;
    in->autoStep = slot == 0;
}

PURR_TEST(sanitized_movement_is_in_every_tick_of_a_room)
{
    open_room(2, steps_by_itself, NULL);
    play_to(120);
    check_room();
    const Runner first = runner_of(&room.truth, 0), second = runner_of(&room.truth, 1);
    PURR_CHECK(first.ticks > 110 && first.steps == first.ticks && second.steps == 0);
    check_record();
    close_room();
}

static void turns_once(const uint32_t slot, const uint32_t tick, Controls *in)
{
    if (slot) return;
    in->fire = true;
    in->turn = tick == 298u;
}

static bool late_299(const uint32_t slot, const uint32_t tick) { return !slot && tick == 299u; }

// The turn of 298 took `fire` away, and 299 has no input: 300's is the same as what's left of 298's, and fires
PURR_TEST(sanitized_by_movement_then_late_is_the_same_for_who_joins_there)
{
    open_room(1, turns_once, late_299);
    play_to(302);
    enter(1, true);
    play_to(400);
    check_room();
    PURR_CHECK(runner_of(&room.truth, 0).shots == runner_of(&room.truth, 0).ticks - 2); // Not in 298 and 299
    check_record();
    close_room();
}
#endif

static void boosts_in_gear(const uint32_t slot, const uint32_t tick, Controls *in)
{
    if (slot) return;
    in->gear = tick >= 304u;
    in->boost = true;
    in->extra = 123456;
}

static bool late_300_to_303(const uint32_t slot, const uint32_t tick) { return !slot && tick >= 300u && tick < 304u; }

// 304's is told by what differs, and who joined from 300 never had what the others could tell it by
PURR_TEST(sanitized_then_late_from_a_checkpoint_is_the_same_for_who_joins_there)
{
    open_room(1, boosts_in_gear, late_300_to_303);
    play_to(302);
    enter(1, true);
    play_to(400);
    check_room();
    PURR_CHECK(runner_of(&room.truth, 0).boosts == 400 - 304);
    check_record();
    close_room();
}

static void counts_two_from_300(const uint32_t slot, const uint32_t tick, Controls *in)
{
    if (!slot) in->count = tick >= 300u ? 2 : 1;
}

PURR_TEST(sanitized_again_at_a_checkpoint_is_the_same_for_who_joins_there)
{
    open_room(1, counts_two_from_300, NULL);
    play_to(302);
    enter(1, true);
    play_to(400);
    check_room();
    PURR_CHECK(runner_of(&room.truth, 0).counted == runner_of(&room.truth, 0).ticks * 2 + 100 * 2);
    check_record();
    close_room();
}

static uint32_t seed;

// Few values, held for a while, so that ticks are the same as others in every way there is
static void rolls(const uint32_t slot, const uint32_t tick, Controls *in)
{
    const uint32_t a = roll_of(slot, tick / 7u, seed), b = roll_of(slot, tick, seed + 1000u);
    in->gear = (int32_t)(a & 1u);
    in->boost = a >> 1 & 1u;
    in->extra = a >> 2 & 1u ? 123456 : 654321;
    in->count = (int32_t)(a >> 3 & 3u);
#ifdef MOVES
    in->autoStep = (a >> 5 & 7u) == 0;
    in->fire = a >> 8 & 1u;
    in->steps = (b & 7u) == 0;
    in->turn = (b >> 3 & 3u) == 0;
#else
    (void)b;
#endif
}

static bool rolls_late(const uint32_t slot, const uint32_t tick)
{
    // Now and then, for a while, and often around a checkpoint
    if (tick < 3u) return false;
    const uint32_t near = (tick + 6u) % CHECKPOINT < 14u;
    return (roll_of(slot, tick / 3u, seed + 2000u) & (near ? 1u : 15u)) == 0;
}

PURR_TEST(sanitized_inputs_of_a_long_match_are_the_same_for_everyone)
{
    uint32_t differed = 0;
    for (seed = 1; seed <= 6; seed++) {
        open_room(1, rolls, rolls_late);
        play_to(CHECKPOINT + 1u + seed);
        enter(1, true);
        play_to(2u * CHECKPOINT + 1u + seed * 5u);
        enter(2, true);
        play_to(3u * CHECKPOINT + 60u);
        check_room();
        check_record();
        differed += room.differed;
        close_room();
    }
    PURR_CHECK(differed > 1000u); // It did happen
}
#endif

// ---- With a server ----

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static double now;
static script plays;

static void sample_for_server(void *user, const uint32_t tick, void *input)
{
    Controls in = {0};
    if (plays) plays((uint32_t)(uintptr_t)user, tick, &in);
    *(Controls *)input = in;
}

static void run(const double seconds)
{
    for (const double until = now + seconds; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) if (clients[i]) purr_client_update(clients[i], now);
        purr_server_update(server, now);
    }
}

static void check_served(const script does, const purr_net_conditions conditions, const char *what)
{
    now = 0.0;
    plays = NULL;
    net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, conditions);
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    for (int i = 0; i < 2; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)i),
            .server = purr_loopback_address(1), .sample = sample_for_server, .user = (void *)(uintptr_t)i, .lead = 3,
            .changes_only = i == 1}, now);
        run(1.0);
    }
    plays = does;
    run(8.0);
    plays = NULL;
    run(1.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        printf("    %s, player %d: %u resyncs, %u worlds sent again, %u repairs, %u ticks run again, %u late\n", what, i, status.resyncs,
               status.world_resends, status.repairs, status.again_ticks, status.late_ticks);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        PURR_CHECK(status.repairs <= 1); // The other's coming, where state is hidden: no input of anyone's needs one
        const Runner own = runner_of(purr_client_verified_world(clients[i]), (uint32_t)i), is = runner_of(purr_server_world(server), (uint32_t)i);
        PURR_CHECK(is.ticks > 400 && own.counted == is.counted && own.boosts == is.boosts && own.steps == is.steps && own.shots == is.shots);
    }
}

static void end_served(void)
{
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    clients[0] = clients[1] = NULL;
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

static void counts_one(const uint32_t slot, const uint32_t tick, Controls *in)
{
    in->count = 1 + (int32_t)(tick / 40u % 2u) + (int32_t)slot;
}

PURR_TEST(sanitized_again_is_as_the_server_has_it)
{
    check_served(counts_one, (purr_net_conditions){.latency = 0.03}, "counts");
    end_served();
}

#ifdef MOVES
static void steps_with_a_server(const uint32_t slot, const uint32_t tick, Controls *in)
{
    (void)slot;
    (void)tick;
    in->autoStep = true;
}

PURR_TEST(sanitized_movement_is_in_every_tick_of_a_server)
{
    check_served(steps_with_a_server, (purr_net_conditions){.latency = 0.03}, "steps");
    for (uint32_t i = 0; i < 2; i++) PURR_CHECK(runner_of(purr_server_world(server), i).steps > 450);
    end_served();
}
#endif

static void rolls_with_a_server(const uint32_t slot, const uint32_t tick, Controls *in)
{
    const uint32_t a = roll_of(slot, tick / 7u, 5);
    in->gear = (int32_t)(a & 1u);
    in->boost = a >> 1 & 1u;
    in->extra = a >> 2 & 1u ? 123456 : 654321;
    in->count = (int32_t)(a >> 3 & 3u);
#ifdef MOVES
    in->autoStep = (a >> 5 & 7u) == 0;
    in->fire = a >> 8 & 1u;
    in->turn = (roll_of(slot, tick, 6) & 3u) == 0;
#endif
}

PURR_TEST(sanitized_inputs_are_as_the_server_has_them)
{
    check_served(rolls_with_a_server, (purr_net_conditions){.latency = 0.03}, "rolls");
    end_served();
    check_served(rolls_with_a_server, (purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.1}, "rolls, losing some");
    end_served();
}

// ---- What a player holds, where the world it went into is another by now ----

static purr_session *alone;

static void hold(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = tick < 60u ? (Controls){0} : (Controls){.gear = 1, .boost = true, .count = 3};
}

static void run_alone(const uint32_t ticks)
{
    for (const uint32_t until = purr_session_status_of(alone).client.server_tick + ticks; purr_session_status_of(alone).client.server_tick < until;) {
        now += 1.0 / 60.0;
        purr_session_update(alone, now);
    }
}

static void start_alone(const purr_game *game)
{
    now = 0.0;
    alone = purr_session_create(&(purr_session_desc){.game = game, .tick_rate = 60, .sample = hold});
    PURR_REQUIRE(alone);
    purr_session_start(alone, NULL, now);
}

PURR_TEST(held_input_goes_on_in_a_world_gone_back_to)
{
    start_alone(&purr_game_api);
    run_alone(40);
    purr_world then = {0};
    purr_world_copy(&then, purr_session_server_world(alone));
    PURR_CHECK(!then.inputs[0].boost);
    run_alone(80);
    PURR_CHECK(runner_of(purr_session_server_world(alone), 0).boosts > 40);
    PURR_REQUIRE(purr_session_rewind(alone, &then));
    run_alone(30);
    PURR_CHECK(runner_of(purr_session_server_world(alone), 0).boosts == 30);
    purr_session_destroy(alone);
    purr_world_free(&then);
}

// As a Sanitize edited to count three times as much
static void counts_three_times(void *world, const purr_player_id player, const void *input)
{
    Controls in = *(const Controls *)input;
    in.count *= 3;
    purr_world_set_input(world, player, in);
}

PURR_TEST(held_input_is_as_new_code_makes_it)
{
    static purr_game was, edited;
    was = edited = purr_game_api;
    edited.set_input = counts_three_times;
    start_alone(&was);
    run_alone(100);
    PURR_CHECK(((const purr_world *)purr_session_server_world(alone))->inputs[0].count == 6);
    PURR_REQUIRE(purr_session_can_reload(alone));
    purr_session_set_game(alone, &edited);
    run_alone(2);
    PURR_CHECK(((const purr_world *)purr_session_server_world(alone))->inputs[0].count == 18);
    purr_session_destroy(alone);
}

// Three players on a server: in HIDDEN, slot 1 is hidden from 0 and 2, so 0 and 2 take non-contiguous slices of the
// tick's packed inputs, across both idempotent (count == 0) and non-idempotent (count > 0) Sanitize steps.
static void check_three_served(const purr_game *game, const script does, const char *what)
{
    purr_client *three[SEATS] = {0};
    now = 0.0;
    plays = NULL;
    net = purr_loopback_create(11);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    server = purr_server_create(&(purr_server_desc){.game = game, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    PURR_REQUIRE(server);
    for (int i = 0; i < SEATS; i++) {
        three[i] = purr_client_create(&(purr_client_desc){.game = game, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)i),
            .server = purr_loopback_address(1), .sample = sample_for_server, .user = (void *)(uintptr_t)i, .lead = 3}, now);
        PURR_REQUIRE(three[i]);
        for (const double until = now + 0.5; now < until;) {
            now += 1.0 / 60.0;
            purr_loopback_set_time(net, now);
            for (int k = 0; k <= i; k++) purr_client_update(three[k], now);
            purr_server_update(server, now);
        }
    }
    plays = does;
    for (const double until = now + 4.0; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int k = 0; k < SEATS; k++) purr_client_update(three[k], now);
        purr_server_update(server, now);
    }
    plays = NULL;
    for (const double until = now + 0.5; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int k = 0; k < SEATS; k++) purr_client_update(three[k], now);
        purr_server_update(server, now);
    }
    for (int i = 0; i < SEATS; i++) {
        const purr_client_status status = purr_client_status_of(three[i]);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
        printf("    %s, player %d: %u resyncs, %u worlds sent again, %u repairs, %u ticks run again, %u late\n", what, i,
               status.resyncs, status.world_resends, status.repairs, status.again_ticks, status.late_ticks);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
        PURR_CHECK(status.repairs <= 2); // At most once per other visible player joining
        const Runner own = runner_of(purr_client_verified_world(three[i]), (uint32_t)i), is = runner_of(purr_server_world(server), (uint32_t)i);
        PURR_CHECK(is.ticks > 200 && own.counted == is.counted && own.boosts == is.boosts && own.extras == is.extras
                   && own.steps == is.steps && own.shots == is.shots);
        if (i != 1) {
            const uint32_t peer = i == 0 ? 2u : 0u;
            const Runner seen = runner_of(purr_client_verified_world(three[i]), peer), truth = runner_of(purr_server_world(server), peer);
            PURR_CHECK(seen.counted == truth.counted && seen.boosts == truth.boosts && seen.extras == truth.extras
                       && seen.steps == truth.steps && seen.shots == truth.shots);
        }
    }
    for (int i = 0; i < SEATS; i++) purr_client_destroy(three[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

static void settles_and_rolls(const uint32_t slot, const uint32_t tick, Controls *in)
{
    const uint32_t a = roll_of(slot, tick / 5u, 19);
    const bool settled = (tick / 30u & 1u) == 0;
    in->gear = settled ? 0 : (int32_t)(a & 1u);
    in->boost = true; // Cleared by Sanitize when gear == 0
    in->extra = (int32_t)((tick * 13u + slot * 7u) & 255u) * 8;
    in->count = settled ? 0 : (int32_t)(1u + (a >> 2 & 3u));
#ifdef MOVES
    in->autoStep = !settled && (a >> 5 & 3u) == 0;
    in->fire = a >> 7 & 1u;
    in->steps = (tick + slot) % 4u == 0;
    in->turn = (tick + slot * 2u) % 6u == 0;
#endif
}

PURR_TEST(sanitized_settled_inputs_with_hidden_slot_in_middle)
{
    check_three_served(&purr_game_api, settles_and_rolls, "three");
    purr_game without = purr_game_api;
    without.sanitize_input = NULL;
    without.clear_movement = NULL;
    check_three_served(&without, settles_and_rolls, "three, optional NULL");
}

// A game that has less of what packs and filters inputs is told the same, each in its own way: as bits or bytes, by what
// differs or whole, and every player's worked out together or one player's at a time
static void check_ways_to_tell(purr_game game, const script does, const char *what)
{
    static const char *const packs[] = {"bits", "bytes", "whole"}, *const filters[] = {"together", "a player", "a slot"};
    for (int pack = 0; pack < 3; pack++) {
        if (pack == 1) game.write_input_delta_bits = NULL, game.read_input_delta_bits = NULL;
        if (pack == 2) game.write_input_delta = NULL, game.read_input_delta = NULL;
        purr_game told = game;
        for (int filter = 0; filter < 3; filter++) {
            char name[96];
            snprintf(name, sizeof name, "%s, %s, %s", what, packs[pack], filters[filter]);
            if (filter == 1) told.client_input_masks = NULL;
            if (filter == 2) told.filter_client_inputs = NULL;
            check_three_served(&told, does, name);
        }
    }
}

PURR_TEST(sanitized_inputs_are_told_the_same_in_every_way_there_is)
{
    check_ways_to_tell(purr_game_api, settles_and_rolls, "three");
}

// Idempotent Sanitize whose output does not survive lossy packing (extra rounded to a multiple of 8 on the wire):
// sending the sanitized input would decode to 12344 instead of 12345, so the engine must fall back to the raw one.
static void lossy_sanitize_fn(Controls *in)
{
    if (in->gear == 2 && in->extra == 0) in->extra = 12345;
    if (in->gear == 0) in->boost = false;
    in->count = in->count * 2;
#ifdef MOVES
    if (in->autoStep) in->steps = 1;
    if (in->turn > 0) in->fire = false;
#endif
}

static void lossy_sanitize_input(void *input) { lossy_sanitize_fn(input); }

static void lossy_set_input(void *w, const purr_player_id player, const void *input)
{
    Controls in = *(const Controls *)input;
    lossy_sanitize_fn(&in);
    const int32_t index = purr_player_index(player);
    if (index < 0 || index >= (int32_t)PURR_GAME_PLAYERS) return;
    ((purr_world *)w)->inputs[index] = in;
#ifdef MOVES
    ((purr_world *)w)->purr_inputs_given[index >> 6] |= UINT64_C(1) << (index & 63);
#endif
}

static void lossy_set_server_input(void *w, const void *input)
{
    Controls in = *(const Controls *)input;
    lossy_sanitize_fn(&in);
    ((purr_world *)w)->inputs[PURR_SERVER_INPUT] = in;
#ifdef MOVES
    ((purr_world *)w)->purr_inputs_given[PURR_SERVER_INPUT / 64u] |= UINT64_C(1) << (PURR_SERVER_INPUT % 64u);
#endif
}

static void lossy_write_bits(const void *input, purr_bits *b)
{
    Controls rounded = *(const Controls *)input;
    rounded.extra &= ~7;
    purr_game_api.write_input_bits(&rounded, b);
}

static uint32_t lossy_write(const void *input, uint8_t *out, const uint32_t capacity)
{
    Controls rounded = *(const Controls *)input;
    rounded.extra &= ~7;
    return purr_game_api.write_input(&rounded, out, capacity);
}

static void lossy_write_delta_bits(const void *input, const void *previous, purr_bits *b)
{
    Controls rounded = *(const Controls *)input;
    rounded.extra &= ~7;
    purr_game_api.write_input_delta_bits(&rounded, previous, b);
}

static uint32_t lossy_write_delta(const void *input, const void *previous, uint8_t *out, const uint32_t capacity)
{
    Controls rounded = *(const Controls *)input;
    rounded.extra &= ~7;
    return purr_game_api.write_input_delta(&rounded, previous, out, capacity);
}

static void lossy_play(const uint32_t slot, const uint32_t tick, Controls *in)
{
    const bool round_case = ((tick / 8u + slot) & 1u) != 0;
    in->gear = round_case ? 2 : 0; // gear == 2 with extra == 0 becomes 12345 in Sanitize, which rounds to 12344 if packed
    in->boost = !round_case;       // gear == 0 clears boost to false, which survives packing
    in->extra = round_case ? 0 : 16;
    in->count = 0;
#ifdef MOVES
    in->steps = (tick + slot) % 3u == 0;
#endif
}

PURR_TEST(sanitized_lossy_packing_falls_back_to_sent)
{
    purr_game lossy = purr_game_api;
    lossy.set_input = lossy_set_input;
    lossy.set_server_input = lossy_set_server_input;
    lossy.sanitize_input = lossy_sanitize_input;
    lossy.write_input = lossy_write;
    lossy.write_input_bits = lossy_write_bits;
    lossy.write_input_delta = lossy_write_delta;
    lossy.write_input_delta_bits = lossy_write_delta_bits;
    check_ways_to_tell(lossy, lossy_play, "lossy pack");
}
