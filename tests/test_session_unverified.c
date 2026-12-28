#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/session.h"
#include "purr_test.h"

// Players' inputs that come before Consensus closes their ticks (purr_session_add_unverified_input), and this machine's
// own for the others to have so (purr_session_next_input). A relay is played here in full: it closes a tick a step, and
// its frames and the other players' inputs take a while each. Whatever comes of those inputs, wrong, late, twice or
// never, every closed tick has to come out as the relay's.

enum { EARLY_PLAYERS = 4, EARLY_INPUT = 3, EARLY_LIMIT = 100000, EARLY_FRAMES = 128, EARLY_STEPS = 1500, EARLY_AHEAD = 68 };

typedef struct early_world {
    uint32_t tick, active;
    uint8_t inputs[EARLY_PLAYERS][EARLY_INPUT];
    uint64_t mix; // Of every input of every tick so far
} early_world;

static void early_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt, (void)start;
    *(early_world *)world = (early_world){.mix = seed};
}

static void early_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    early_world *w = world;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        for (uint32_t i = 0; i < EARLY_INPUT; i++) w->mix = (w->mix ^ w->inputs[p][i]) * 1099511628211ull;
    }
    w->mix = (w->mix ^ w->active) * 1099511628211ull;
    w->tick++;
}

static void early_copy(void *to, const void *from) { *(early_world *)to = *(const early_world *)from; }
static uint64_t early_hash(const void *world) { return ((const early_world *)world)->mix; }
static void early_joined(void *world, purr_player_id p) { ((early_world *)world)->active |= 1u << purr_player_index(p); }

static void early_left(void *world, purr_player_id player)
{
    early_world *w = world;
    const int32_t p = purr_player_index(player);
    w->active &= ~(1u << p);
    memset(w->inputs[p], 0, EARLY_INPUT);
}

static void early_set(void *world, purr_player_id player, const void *input)
{
    memcpy(((early_world *)world)->inputs[purr_player_index(player)], input, EARLY_INPUT);
}

static void early_get(const void *world, uint32_t slot, void *input)
{
    memset(input, 0, EARLY_INPUT);
    if (slot < EARLY_PLAYERS) memcpy(input, ((const early_world *)world)->inputs[slot], EARLY_INPUT);
}

static bool early_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (n != EARLY_INPUT || bytes[0] > 200) return false;
    memcpy(input, bytes, n);
    return true;
}

static uint32_t early_write(const void *input, uint8_t *out, uint32_t capacity)
{
    if (capacity < EARLY_INPUT) return 0;
    memcpy(out, input, EARLY_INPUT);
    return EARLY_INPUT;
}

static uint32_t early_write_delta(const void *input, const void *previous, uint8_t *out, uint32_t capacity)
{
    const uint8_t *now = input, *was = previous;
    uint32_t at = 0;
    while (at < EARLY_INPUT && now[at] == was[at]) at++;
    if (at == EARLY_INPUT || capacity < 2 || memcmp(now + at + 1, was + at + 1, EARLY_INPUT - at - 1u) != 0) return 0;
    out[0] = (uint8_t)at;
    out[1] = now[at];
    return 2;
}

static bool early_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    if (size != 2 || data[0] >= EARLY_INPUT) return false;
    memcpy(input, previous, EARLY_INPUT);
    ((uint8_t *)input)[data[0]] = data[1];
    return ((uint8_t *)input)[0] <= 200;
}

// Everyone's input but `keep`'s goes back to nothing held
static bool early_let_go(void *world, const purr_player_set *keep)
{
    static const uint8_t none[EARLY_INPUT];
    early_world *w = world;
    bool any = false;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (purr_players_has(keep, p) || !memcmp(w->inputs[p], none, EARLY_INPUT)) continue;
        memset(w->inputs[p], 0, EARLY_INPUT);
        any = true;
    }
    return any;
}

static const uint8_t early_build[32] = {0x51, 0x77, [31] = 0xA4};
static const purr_game early_game = {
    .simulation = early_build, .pure_start = true, .max_players = EARLY_PLAYERS, .tick_rate = 60,
    .world_size = sizeof(early_world), .start = early_start, .tick = early_tick, .hash_world = early_hash,
    .copy_world = early_copy, .player_joined = early_joined, .player_left = early_left, .input_size = EARLY_INPUT,
    .max_input_bytes = EARLY_INPUT, .set_input = early_set, .read_input = early_read, .write_input = early_write,
    .world_input = early_get, .let_go_inputs = early_let_go,
};

typedef struct early_bytes {
    uint32_t tick, at; // Which tick's, and the step it gets here
    uint32_t size;
    uint8_t data[96];
} early_bytes;

typedef struct early_room {
    purr_session *s;
    purr_game game;
    uint32_t dice;
    early_bytes frames[EARLY_FRAMES]; // On their way here, in order
    uint32_t sent, heard;
    early_bytes mine[EARLY_FRAMES];                  // This machine's inputs, by tick
    early_bytes theirs[EARLY_PLAYERS][EARLY_FRAMES]; // The others', as they sent them, by tick
    uint8_t held[EARLY_PLAYERS][EARLY_INPUT];        // Whole, as the last closed tick has them...
    uint8_t past[EARLY_FRAMES][EARLY_PLAYERS][EARLY_INPUT]; // ...and as those before did
    uint8_t now[EARLY_PLAYERS][EARLY_INPUT];         // What the others hold down as they send
    uint32_t have, active;                           // Whose held input there is, and who is there
    uint32_t closed;                                 // Ticks the relay closed
    early_world world;                               // The relay's match, which the relay itself doesn't run
    uint64_t hashes[EARLY_LIMIT / 50];               // ...and what each of its ticks came to
    uint32_t reports, wrong, closes;
} early_room;

static uint32_t early_roll(early_room *room, const uint32_t sides)
{
    room->dice = room->dice * 1664525u + 1013904223u;
    return (room->dice >> 8) % sides;
}

static void early_send(void *self, purr_address to, const void *data, uint32_t size)
{
    (void)to;
    early_room *room = self;
    purr_reader r = {data, size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    if (kind == 0x10) {
        const uint32_t tick = purr_read_u32(&r);
        early_bytes *mine = &room->mine[tick % EARLY_FRAMES];
        *mine = (early_bytes){.tick = tick, .size = size - r.at};
        memcpy(mine->data, r.data + r.at, mine->size);
    } else if (kind == 0x13) {
        const uint32_t tick = purr_read_u32(&r);
        PURR_CHECK(tick == room->reports);
        if (purr_read_u64(&r) != room->hashes[room->reports++]) room->wrong++;
    }
}

static uint32_t early_queued_step; // What's due by this step is there to receive

static uint32_t early_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    early_room *room = self;
    if (room->heard == room->sent) return 0;
    const early_bytes *next = &room->frames[room->heard % EARLY_FRAMES];
    if (next->at > early_queued_step || next->size > capacity) return 0;
    *from = purr_loopback_address(1);
    memcpy(data, next->data, next->size);
    room->heard++;
    return next->size;
}

static void early_close(void *self) { ((early_room *)self)->closes++; }

static void early_sample(void *user, uint32_t tick, void *input)
{
    (void)user;
    const uint8_t held[EARLY_INPUT] = {(uint8_t)(tick / 11u % 3u), (uint8_t)(tick / 29u % 2u), 0};
    memcpy(input, held, EARLY_INPUT);
}

static early_bytes *early_queue(early_room *room, const uint32_t at)
{
    PURR_CHECK(room->sent - room->heard < EARLY_FRAMES);
    early_bytes *frame = &room->frames[room->sent++ % EARLY_FRAMES];
    frame->at = at;
    return frame;
}

static uint64_t early_clock_now;
static uint64_t early_clock(void) { return early_clock_now += 700000u; } // A slow machine: every look takes most of a ms

static void early_open(early_room *room, const uint32_t dice, const bool deltas, const bool slow)
{
    *room = (early_room){.game = early_game, .dice = dice, .world = {.mix = 87}};
    if (deltas) room->game.write_input_delta = early_write_delta, room->game.read_input_delta = early_read_delta;
    early_queued_step = 0;
    room->s = purr_session_create(&(purr_session_desc){.game = &room->game, .sample = early_sample, .user = room,
                                                       .now_ns = slow ? early_clock : NULL});
    purr_session_join_consensus(room->s, (purr_transport){.self = room, .send = early_send, .receive = early_receive,
                                                          .close = early_close}, purr_loopback_address(1), NULL, 0);
    purr_session_update(room->s, 0);
    early_bytes *hello = early_queue(room, 0);
    purr_writer w = {hello->data, sizeof hello->data, 0, false, false};
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, EARLY_PLAYERS, 0}, 4);
    purr_write_u32(&w, 87);
    purr_write_u32(&w, EARLY_LIMIT);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, 0);
    purr_write_bytes(&w, (const uint8_t[32]){0}, 32);
    purr_write_u32(&w, 0);
    purr_write_u8(&w, 64);
    hello->size = w.size;
    purr_session_update(room->s, 0.1);
}

// Player `p` sends their input of `tick`, whole or as what differs from a tick that closed
static void early_play(early_room *room, const uint32_t p, const uint32_t tick, const bool deltas)
{
    early_bytes *sent = &room->theirs[p][tick % EARLY_FRAMES];
    *sent = (early_bytes){.tick = tick};
    purr_writer w = {sent->data, sizeof sent->data, 0, false, false};
    if (deltas && room->closed > 8 && room->active >> p & 1u) {
        const uint32_t base = room->closed - 1u - early_roll(room, 4);
        const uint8_t *was = room->past[base % EARLY_FRAMES][p];
        uint8_t less[2];
        if (tick - base < 64 && base / 300u == tick / 300u && (room->have >> p & 1u) && was[0] != 255
            && early_write_delta(room->now[p], was, less, 2)) {
            purr_write_u8(&w, (uint8_t)(tick - base));
            purr_write_bytes(&w, less, 2);
            sent->size = w.size;
            return;
        }
    }
    if (deltas) purr_write_u8(&w, 0);
    purr_write_bytes(&w, room->now[p], EARLY_INPUT);
    sent->size = w.size;
}

static bool early_whole(const early_room *room, const early_bytes *sent, const uint32_t p, const bool deltas,
                        uint8_t out[EARLY_INPUT])
{
    if (!deltas) return early_read(sent->data, sent->size, out);
    if (!sent->data[0]) return early_read(sent->data + 1, sent->size - 1u, out);
    return early_read_delta(sent->data + 1, sent->size - 1u, room->past[(sent->tick - sent->data[0]) % EARLY_FRAMES][p], out);
}

// The relay closes its next tick with what it has, but `late`'s inputs. `going` leave in it, or come back.
static void early_close_tick(early_room *room, const uint32_t at, uint32_t late, const uint32_t going, const bool deltas)
{
    const uint32_t tick = room->closed;
    early_bytes *frame = early_queue(room, at);
    purr_writer w = {frame->data, sizeof frame->data, 0, false, false};
    purr_write_u8(&w, 0x82);
    purr_write_varint(&w, tick);
    const uint32_t events = tick ? going : (1u << EARLY_PLAYERS) - 1u;
    uint8_t count = 0;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) count += events >> p & 1u;
    purr_write_u8(&w, count);
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (!(events >> p & 1u)) continue;
        const bool leaves = room->active >> p & 1u;
        purr_write_u8(&w, leaves);
        purr_write_u8(&w, (uint8_t)p);
        if (leaves) early_left(&room->world, purr_player_from_index((int32_t)p));
        else early_joined(&room->world, purr_player_from_index((int32_t)p));
        room->active ^= 1u << p;
        room->have &= ~(1u << p);
    }
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        const early_bytes *sent = p ? &room->theirs[p][tick % EARLY_FRAMES] : &room->mine[tick % EARLY_FRAMES];
        if (!sent->size || sent->tick != tick) late |= 1u << p;
    }
    late &= room->active;
    purr_write_u8(&w, (uint8_t)late);
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (!((room->active & ~late) >> p & 1u)) continue;
        const early_bytes *sent = p ? &room->theirs[p][tick % EARLY_FRAMES] : &room->mine[tick % EARLY_FRAMES];
        purr_write_u8(&w, (uint8_t)sent->size);
        purr_write_bytes(&w, sent->data, sent->size);
        uint8_t whole[EARLY_INPUT];
        if (!early_whole(room, sent, p, deltas, whole)) continue;
        memcpy(room->held[p], whole, EARLY_INPUT);
        room->have |= 1u << p;
    }
    purr_write_u8(&w, 0);
    frame->size = w.size;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (room->have >> p & 1u) early_set(&room->world, purr_player_from_index((int32_t)p), room->held[p]);
        memcpy(room->past[tick % EARLY_FRAMES][p], room->held[p], EARLY_INPUT);
        if (!(room->have >> p & 1u)) room->past[tick % EARLY_FRAMES][p][0] = 255; // None to differ from
    }
    early_tick(&room->world, NULL);
    room->hashes[tick] = room->world.mix;
    room->closed++;
}

typedef struct early_way {
    uint32_t peers;            // Out of 100 of the others' inputs, how many are passed on ahead of their ticks...
    uint32_t wrong, late;      // ...with other bytes than the relay got, or long after they were sent
    uint32_t relay_late;       // Out of 100 inputs, how many miss their tick at the relay
    uint32_t uneven;           // The most steps a frame waits for, on top of its own time
    bool deltas, slow, leaves; // Whether inputs go as what differs, frames cost a lot, and players come and go
} early_way;

typedef struct early_played {
    uint32_t again, wrong, taken;
    double known; // How much of what the others did was right in the newest predicted tick
} early_played;

// A match of EARLY_STEPS ticks. The relay is `far` steps away each way, and the others send `lead` steps ahead of it
static early_played early_match(const uint32_t dice, const early_way way)
{
    static early_room room;
    const uint32_t far = 5, lead = 12;
    static early_bytes passed[EARLY_PLAYERS][EARLY_FRAMES]; // The others' inputs on their way straight here
    memset(passed, 0, sizeof passed);
    early_open(&room, dice, way.deltas, way.slow);
    early_played played = {0};
    static uint8_t truth[EARLY_FRAMES][EARLY_PLAYERS][EARLY_INPUT];
    uint32_t known = 0, asked = 0, last = 0;
    for (uint32_t step = 0; step < EARLY_STEPS; step++) {
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) {
            const uint32_t tick = step + lead;
            if (!early_roll(&room, 15)) room.now[p][early_roll(&room, EARLY_INPUT)] = (uint8_t)early_roll(&room, 3);
            early_play(&room, p, tick, way.deltas);
            memcpy(truth[tick % EARLY_FRAMES][p], room.now[p], EARLY_INPUT);
            early_bytes *pass = &passed[p][tick % EARLY_FRAMES];
            pass->size = 0;
            if (early_roll(&room, 100) >= way.peers) continue;
            pass->tick = tick;
            pass->size = EARLY_INPUT; // Whole, however the relay has it
            memcpy(pass->data, room.now[p], EARLY_INPUT);
            pass->at = step + 1u + early_roll(&room, 3) + (early_roll(&room, 100) < way.late ? 5u + early_roll(&room, 30) : 0u);
            if (early_roll(&room, 100) < way.wrong) {
                pass->data[early_roll(&room, pass->size)] = (uint8_t)early_roll(&room, 256);
                if (!early_roll(&room, 4)) pass->size = early_roll(&room, 8);
            }
        }
        uint32_t late = 0, going = 0;
        for (uint32_t p = 0; p < EARLY_PLAYERS; p++) late |= (uint32_t)(early_roll(&room, 100) < way.relay_late) << p;
        if (way.leaves && step && !early_roll(&room, 40)) going = 1u << (1u + early_roll(&room, EARLY_PLAYERS - 1));
        uint32_t at = step + far + early_roll(&room, way.uneven + 1u);
        if (at < last) at = last; // In order, as a WebSocket has them
        last = at;
        early_close_tick(&room, at, late, going, way.deltas);
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) {
            for (uint32_t i = 0; i < EARLY_FRAMES; i++) {
                early_bytes *pass = &passed[p][i];
                if (!pass->size || pass->at != step) continue;
                const purr_player_id player = purr_player_from_index((int32_t)p);
                played.taken += purr_session_add_unverified_input(room.s, player, pass->tick, pass->data, pass->size);
                PURR_CHECK(!purr_session_add_unverified_input(room.s, player, pass->tick, pass->data, pass->size) || way.wrong);
            }
        }
        early_queued_step = step;
        purr_session_update(room.s, 0.1 + (step + 1u) / 60.0);
        PURR_CHECK(!room.closes);
        if (room.closes) return played;
        const purr_session_status status = purr_session_status_of(room.s);
        const early_world *current = purr_session_world(room.s);
        if (step < 100 || !current->tick) continue;
        const uint32_t newest = current->tick - 1u;
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++, asked++) {
            if (newest <= step + lead) known += !memcmp(current->inputs[p], truth[newest % EARLY_FRAMES][p], EARLY_INPUT);
        }
        played.again = status.client.again_ticks;
    }
    PURR_CHECK(room.reports > EARLY_STEPS - 60);
    played.wrong = room.wrong;
    played.known = (double)known / (double)asked;
    purr_session_destroy(room.s);
    return played;
}

PURR_TEST(unverified_inputs_never_change_a_closed_tick)
{
    for (uint32_t i = 0; i < 400; i++) {
        const early_way way = {
            .peers = i % 5 == 0 ? 100 : 30 + i % 70, .wrong = i % 3 ? i % 40 : 0, .late = i % 4 ? i % 50 : 0,
            .relay_late = i % 7 ? i % 9 : 0, .uneven = i % 6, .deltas = i % 2, .slow = i / 2 % 2, .leaves = i / 4 % 2,
        };
        const early_played played = early_match(i * 7919u + 1u, way);
        PURR_CHECK(played.wrong == 0);
        PURR_CHECK(played.taken > 0);
        if (played.wrong) return;
    }
}

PURR_TEST(unverified_inputs_show_what_others_do_sooner)
{
    for (uint32_t deltas = 0; deltas < 2; deltas++) {
        const early_played alone = early_match(5, (early_way){.deltas = deltas});
        const early_played with = early_match(5, (early_way){.peers = 100, .deltas = deltas});
        PURR_CHECK(!alone.wrong && !with.wrong && !alone.taken && with.taken > 3 * (EARLY_STEPS - 100));
        PURR_CHECK(with.known > alone.known + 0.2);
        PURR_CHECK(with.again < alone.again / 2);
        printf("    known %.3f -> %.3f, again %u -> %u\n", alone.known, with.known, alone.again, with.again);
    }
}

// A room of its own, `ticks` in, with nobody passing anything on yet
static void early_begin(early_room *room, const uint32_t ticks)
{
    early_open(room, 3, false, false);
    for (uint32_t step = 0; step < ticks; step++) {
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) early_play(room, p, step, false);
        early_close_tick(room, step, 0, 0, false);
        early_queued_step = step;
        purr_session_update(room->s, 0.1 + (step + 1u) / 60.0);
    }
    PURR_CHECK(room->reports == ticks && !room->wrong);
}

PURR_TEST(unverified_inputs_are_refused_where_they_cannot_be)
{
    static early_room room;
    const purr_player_id second = purr_player_from_index(1);
    const uint8_t input[EARLY_INPUT + 2] = {1, 2, 3};
    PURR_CHECK(!purr_session_add_unverified_input(NULL, second, 0, input, EARLY_INPUT));
    early_open(&room, 1, false, false);
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 1, input, EARLY_INPUT)); // Before the first closed tick
    purr_session_destroy(room.s);
    early_begin(&room, 50);
    PURR_CHECK(!purr_session_add_unverified_input(room.s, purr_player_from_index(0), 52, input, EARLY_INPUT)); // Its own
    PURR_CHECK(!purr_session_add_unverified_input(room.s, (purr_player_id){0}, 52, input, EARLY_INPUT));
    PURR_CHECK(!purr_session_add_unverified_input(room.s, (purr_player_id){EARLY_PLAYERS + 1}, 52, input, EARLY_INPUT));
    PURR_CHECK(!purr_session_add_unverified_input(room.s, (purr_player_id){UINT32_MAX}, 52, input, EARLY_INPUT));
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 49, input, EARLY_INPUT)); // Closed
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 50 + EARLY_AHEAD, input, EARLY_INPUT));
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, UINT32_MAX, input, EARLY_INPUT));
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 52, input, 0));
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 52, NULL, EARLY_INPUT));
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 52, input, EARLY_INPUT + 2));
    PURR_CHECK(purr_session_add_unverified_input(room.s, second, 50, input, EARLY_INPUT)); // The first and the last it takes
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 50, input, EARLY_INPUT));
    PURR_CHECK(purr_session_add_unverified_input(room.s, second, 49 + EARLY_AHEAD, input, EARLY_INPUT));
    // One the game can't read leaves room for one it can
    const uint8_t broken[EARLY_INPUT] = {201};
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 51, broken, EARLY_INPUT));
    PURR_CHECK(purr_session_add_unverified_input(room.s, second, 51, input, EARLY_INPUT));
    early_close_tick(&room, 50, 0, 1u << 1, false); // The player leaves
    early_queued_step = 50;
    purr_session_update(room.s, 0.1 + 52 / 60.0);
    PURR_CHECK(!purr_session_add_unverified_input(room.s, second, 53, input, EARLY_INPUT));
    PURR_CHECK(!room.wrong && !room.closes && room.reports == 51);
    purr_session_leave(room.s);
    PURR_CHECK(!purr_session_add_unverified_input(room.s, purr_player_from_index(2), 53, input, EARLY_INPUT));
    purr_session_destroy(room.s);
}

// It shows at once, stays through the ticks after it, and a closed tick that has the same runs nothing again
PURR_TEST(unverified_inputs_are_predicted_with_until_their_ticks_close)
{
    static early_room room;
    early_begin(&room, 50);
    const purr_player_id second = purr_player_from_index(1);
    const uint32_t ahead = purr_session_status_of(room.s).client.predicted_tick;
    PURR_REQUIRE(ahead > 52);
    const uint8_t input[EARLY_INPUT] = {1, 2, 3};
    PURR_CHECK(purr_session_add_unverified_input(room.s, second, 51, input, EARLY_INPUT));
    purr_session_update(room.s, 0.1 + 50.5 / 60.0);
    const early_world *current = purr_session_world(room.s);
    PURR_CHECK(!memcmp(current->inputs[1], input, EARLY_INPUT));
    const uint32_t again = purr_session_status_of(room.s).client.again_ticks;
    for (uint32_t step = 50; step < 56; step++) {
        if (step == 51) memcpy(room.now[1], input, EARLY_INPUT);
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) early_play(&room, p, step, false);
        early_close_tick(&room, step, 0, 0, false);
        early_queued_step = step;
        purr_session_update(room.s, 0.1 + (step + 1u) / 60.0);
    }
    PURR_CHECK(room.reports == 56 && !room.wrong);
    PURR_CHECK(purr_session_status_of(room.s).client.again_ticks == again);
    purr_session_destroy(room.s);
}

// Each of its own once, in order and whole, though the relay gets them as what differs
PURR_TEST(unverified_inputs_of_this_machine_are_given_to_pass_on)
{
    uint32_t tick = 0, size = 0;
    PURR_CHECK(!purr_session_next_input(NULL, &tick, &size));
    for (uint32_t deltas = 0; deltas < 2; deltas++) {
        static early_room room;
        early_open(&room, 9, deltas, false);
        uint32_t next = 0, shorter = 0, given = 0;
        for (uint32_t step = 0; step < 200; step++) {
            early_close_tick(&room, step, 0, 0, deltas);
            early_queued_step = step;
            purr_session_update(room.s, 0.1 + (step + 1u) / 60.0);
            if (step >= 100 && step < 150) continue; // Nobody asks for a while
            for (const uint8_t *input; (input = purr_session_next_input(room.s, &tick, &size)); given++) {
                PURR_CHECK(step == 150 ? tick >= next : !next || tick == next);
                PURR_CHECK(tick > step); // Not of a tick that closed
                next = tick + 1u;
                uint8_t held[EARLY_INPUT];
                early_sample(NULL, tick, held);
                PURR_CHECK(size == EARLY_INPUT && !memcmp(input, held, EARLY_INPUT));
                const early_bytes *sent = &room.mine[tick % EARLY_FRAMES];
                PURR_CHECK(sent->tick == tick && sent->size);
                shorter += sent->size < EARLY_INPUT + deltas;
            }
        }
        PURR_CHECK(given > 140 && given < 180);
        PURR_CHECK(deltas ? shorter > 0 : !shorter);
        purr_session_leave(room.s);
        PURR_CHECK(!purr_session_next_input(room.s, &tick, &size));
        purr_session_destroy(room.s);
    }
}
