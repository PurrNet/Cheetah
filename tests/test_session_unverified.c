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
    uint8_t inputs[EARLY_PLAYERS][EARLY_INPUT], before[EARLY_PLAYERS][EARLY_INPUT]; // Of this tick, and of the last
    uint32_t releases;                                                              // How often a first byte went to 0
    uint64_t mix; // Of every input of every tick so far
    uint32_t seated[EARLY_PLAYERS]; // How many had each seat, up to who has it
    uint32_t given;                 // Whose input came for the next tick (early_tick_moving)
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
        w->releases += w->before[p][0] && !w->inputs[p][0];
    }
    w->mix = (w->mix ^ w->releases) * 1099511628211ull;
    memcpy(w->before, w->inputs, sizeof w->before);
    w->mix = (w->mix ^ w->active) * 1099511628211ull;
    w->tick++;
}

static void early_copy(void *to, const void *from) { *(early_world *)to = *(const early_world *)from; }
static uint64_t early_hash(const void *world) { return ((const early_world *)world)->mix; }

static void early_joined(void *world, purr_player_id p)
{
    ((early_world *)world)->active |= 1u << purr_player_index(p);
    ((early_world *)world)->seated[purr_player_index(p)]++;
}

static void early_left(void *world, purr_player_id player)
{
    early_world *w = world;
    const int32_t p = purr_player_index(player);
    w->active &= ~(1u << p);
    memset(w->inputs[p], 0, EARLY_INPUT);
    memset(w->before[p], 0, EARLY_INPUT);
}

static void early_set(void *world, purr_player_id player, const void *input)
{
    memcpy(((early_world *)world)->inputs[purr_player_index(player)], input, EARLY_INPUT);
}

// A game whose last byte is movement, which goes into one tick (purr_game.spend_input), and whose Sanitize changes
// another byte by it
static bool early_spend(void *input)
{
    uint8_t *in = input;
    const bool moved = in[2] != 0;
    in[2] = 0;
    return !moved;
}

static void early_owe(const void *missed, void *input)
{
    ((uint8_t *)input)[2] = (uint8_t)(((uint8_t *)input)[2] + ((const uint8_t *)missed)[2]);
}

static void early_set_moving(void *world, purr_player_id player, const void *input)
{
    early_world *w = world;
    early_set(world, player, input);
    uint8_t *in = w->inputs[purr_player_index(player)];
    if (in[2]) in[1] = 7;
    w->given |= 1u << purr_player_index(player);
}

// ...or whose Sanitize moves who said they don't
static void early_set_stepping(void *world, purr_player_id player, const void *input)
{
    early_world *w = world;
    early_set(world, player, input);
    uint8_t *in = w->inputs[purr_player_index(player)];
    if (in[1] == 1) in[2] = 1;
    w->given |= 1u << purr_player_index(player);
}

// A Sanitize that makes another input of its own
static void early_set_doubling(void *world, purr_player_id player, const void *input)
{
    early_set(world, player, input);
    ((early_world *)world)->inputs[purr_player_index(player)][1] *= 2;
}

static void early_tick_moving(void *world, const purr_jobs *jobs)
{
    early_world *w = world;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (!(w->given >> p & 1u)) early_spend(w->inputs[p]);
    }
    w->given = 0;
    early_tick(world, jobs);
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

// Everyone's input but `keep`'s goes back to nothing held, with no release for the tick to see
static bool early_let_go(void *world, const purr_player_set *keep)
{
    static const uint8_t none[EARLY_INPUT];
    early_world *w = world;
    bool any = false;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (purr_players_has(keep, p) || !memcmp(w->inputs[p], none, EARLY_INPUT)) continue;
        memset(w->inputs[p], 0, EARLY_INPUT);
        memset(w->before[p], 0, EARLY_INPUT);
        any = true;
    }
    return any;
}

// The first byte alone isn't guessed to stay as it was, as with [DontExtrapolate]
static bool early_predict(void *world, const purr_player_set *keep)
{
    early_world *w = world;
    bool any = false;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (purr_players_has(keep, p) || !w->inputs[p][0]) continue;
        w->inputs[p][0] = 0;
        memcpy(w->before[p], w->inputs[p], EARLY_INPUT);
        any = true;
    }
    return any;
}

static bool early_ended(const void *world) { return ((const early_world *)world)->tick >= 60; }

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
    uint64_t reported;                               // Every hash this machine said
    uint8_t said[2 + 34];                            // A command of player `says` for the relay's next tick: `said_size` bytes
    uint32_t says, said_size, commands[EARLY_PLAYERS];
} early_room;

static uint32_t early_throw(uint32_t *dice, const uint32_t sides)
{
    *dice = *dice * 1664525u + 1013904223u;
    return (*dice >> 8) % sides;
}

static uint32_t early_roll(early_room *room, const uint32_t sides) { return early_throw(&room->dice, sides); }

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
        const uint64_t hash = purr_read_u64(&r);
        if (hash != room->hashes[room->reports++]) room->wrong++;
        room->reported = (room->reported ^ hash) * 1099511628211ull;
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
    const early_room *room = user;
    uint8_t held[EARLY_INPUT] = {(uint8_t)(tick / 11u % 3u), (uint8_t)(tick / 29u % 2u), 0};
    if (room && room->game.spend_input) held[2] = tick % 3u != 0;
    if (room && room->game.set_input == early_set_stepping) held[1] = 0; // The others' alone are what's tried
    memcpy(input, held, EARLY_INPUT);
}

static early_bytes *early_queue(early_room *room, const uint32_t at)
{
    PURR_CHECK(room->sent - room->heard < EARLY_FRAMES);
    early_bytes *frame = &room->frames[room->sent++ % EARLY_FRAMES];
    frame->at = at;
    return frame;
}

// What the next room opened has that others don't
static struct {
    double guess;         // How long others' inputs are guessed to stay as they are: 0 for as long as a session does
    bool predicts, ends;  // early_predict, early_ended
    enum early_kind {
        EARLY_PLAIN,
        EARLY_MOVING,   // early_set_moving
        EARLY_STEPPING, // early_set_stepping
        EARLY_DOUBLING, // early_set_doubling
        EARLY_KINDS
    } kind;
} early_with;

static uint64_t early_clock_now;
static uint64_t early_clock(void) { return early_clock_now += 700000u; } // A slow machine: every look takes most of a ms

static void early_open(early_room *room, const uint32_t dice, const bool deltas, const bool slow)
{
    *room = (early_room){.game = early_game, .dice = dice, .world = {.mix = 87}};
    if (deltas) room->game.write_input_delta = early_write_delta, room->game.read_input_delta = early_read_delta;
    if (early_with.predicts) room->game.predict_inputs = early_predict;
    if (early_with.ends) room->game.ended = early_ended;
    if (early_with.kind == EARLY_MOVING || early_with.kind == EARLY_STEPPING) {
        room->game.spend_input = early_spend, room->game.owe_input = early_owe;
        room->game.set_input = early_with.kind == EARLY_MOVING ? early_set_moving : early_set_stepping;
        room->game.tick = early_tick_moving;
    }
    if (early_with.kind == EARLY_DOUBLING) room->game.set_input = early_set_doubling;
    early_queued_step = 0;
    room->s = purr_session_create(&(purr_session_desc){.game = &room->game, .sample = early_sample, .user = room,
                                                       .now_ns = slow ? early_clock : NULL, .guess_seconds = early_with.guess});
    memset(&early_with, 0, sizeof early_with);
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
        if (late >> p & 1u && room->game.spend_input) room->game.spend_input(room->held[p]);
    }
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        if (!((room->active & ~late) >> p & 1u)) continue;
        const early_bytes *sent = p ? &room->theirs[p][tick % EARLY_FRAMES] : &room->mine[tick % EARLY_FRAMES];
        purr_write_u8(&w, (uint8_t)sent->size);
        purr_write_bytes(&w, sent->data, sent->size);
        uint8_t whole[EARLY_INPUT];
        if (!early_whole(room, sent, p, deltas, whole)) continue;
        // One the same as what's held stays as the world has it, but where the last one's movement goes with it
        const bool stays = room->have >> p & 1u && (!room->game.spend_input || room->game.spend_input(room->held[p]));
        if (stays && !memcmp(room->held[p], whole, EARLY_INPUT)) continue;
        memcpy(room->held[p], whole, EARLY_INPUT);
        room->have |= 1u << p;
        room->game.set_input(&room->world, purr_player_from_index((int32_t)p), whole);
    }
    purr_write_u8(&w, room->said_size != 0);
    if (room->said_size) {
        purr_write_u8(&w, (uint8_t)room->says);
        purr_write_varint(&w, ++room->commands[room->says]);
        purr_write_u8(&w, (uint8_t)room->said_size);
        purr_write_bytes(&w, room->said, room->said_size);
        room->said_size = 0;
    }
    PURR_CHECK(!w.overflow);
    frame->size = w.size;
    for (uint32_t p = 0; p < EARLY_PLAYERS; p++) {
        memcpy(room->past[tick % EARLY_FRAMES][p], room->held[p], EARLY_INPUT);
        if (!(room->have >> p & 1u)) room->past[tick % EARLY_FRAMES][p][0] = 255; // None to differ from
    }
    room->game.tick(&room->world, NULL);
    room->hashes[tick] = room->world.mix;
    room->closed++;
}

typedef struct early_way {
    uint32_t peers;            // Out of 100 of the others' inputs, how many are passed on ahead of their ticks...
    uint32_t wrong, late;      // ...with other bytes than the relay got, or long after they were sent
    uint32_t relay_late;       // Out of 100 inputs, how many miss their tick at the relay
    uint32_t uneven;           // The most steps a frame waits for, on top of its own time
    bool deltas, slow, leaves; // Whether inputs go as what differs, frames cost a lot, and players come and go
    enum early_kind kind;      // What the game does with an input
} early_way;

typedef struct early_played {
    uint32_t again, wrong, taken;
    uint64_t world; // The relay's, after the last tick
    double known; // How much of what the others did was right in the newest predicted tick
} early_played;

// A match of EARLY_STEPS ticks. The relay is `far` steps away each way, and the others send `lead` steps ahead of it
static early_played early_match(const uint32_t dice, const early_way way)
{
    static early_room room;
    const uint32_t far = 5, lead = 12;
    static early_bytes passed[EARLY_PLAYERS][EARLY_FRAMES]; // The others' inputs on their way straight here
    memset(passed, 0, sizeof passed);
    early_with.kind = way.kind;
    early_open(&room, dice, way.deltas, way.slow);
    early_played played = {0};
    static uint8_t truth[EARLY_FRAMES][EARLY_PLAYERS][EARLY_INPUT];
    uint32_t known = 0, asked = 0, last = 0;
    uint32_t passing = ~dice; // Dice of their own for what's passed on, so that the match is the same without
    for (uint32_t step = 0; step < EARLY_STEPS; step++) {
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) {
            const uint32_t tick = step + lead;
            if (!early_roll(&room, 15)) room.now[p][early_roll(&room, EARLY_INPUT)] = (uint8_t)early_roll(&room, 3);
            if (way.kind == EARLY_MOVING) room.now[p][2] = (uint8_t)early_roll(&room, 2);
            early_play(&room, p, tick, way.deltas);
            memcpy(truth[tick % EARLY_FRAMES][p], room.now[p], EARLY_INPUT);
            early_bytes *pass = &passed[p][tick % EARLY_FRAMES];
            pass->size = 0;
            if (early_throw(&passing, 100) >= way.peers) continue;
            pass->tick = tick;
            pass->size = EARLY_INPUT; // Whole, however the relay has it
            memcpy(pass->data, room.now[p], EARLY_INPUT);
            pass->at = step + 1u + early_throw(&passing, 3) + (early_throw(&passing, 100) < way.late ? 5u + early_throw(&passing, 30) : 0u);
            if (early_throw(&passing, 100) < way.wrong) {
                pass->data[early_throw(&passing, pass->size)] = (uint8_t)early_throw(&passing, 256);
                if (!early_throw(&passing, 4)) pass->size = early_throw(&passing, 8);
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
    played.world = room.world.mix;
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
            .kind = (enum early_kind)(i / 8 % EARLY_KINDS),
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
        PURR_CHECK(alone.world == with.world);
        PURR_CHECK(!alone.wrong && !with.wrong && !alone.taken && with.taken > 3 * (EARLY_STEPS - 100));
        PURR_CHECK(with.known > alone.known + 0.2);
        PURR_CHECK(with.again < alone.again / 2);
        printf("    known %.3f -> %.3f, again %u -> %u\n", alone.known, with.known, alone.again, with.again);
    }
}

// The room's next `ticks`, with nobody passing anything on
static void early_run(early_room *room, const uint32_t ticks)
{
    for (uint32_t step = room->closed, last = step + ticks; step < last; step++) {
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) early_play(room, p, step, false);
        early_close_tick(room, step, 0, 0, false);
        early_queued_step = step;
        purr_session_update(room->s, 0.1 + (step + 1u) / 60.0);
    }
    PURR_CHECK(room->reports == room->closed && !room->wrong);
}

// A room of its own, `ticks` in
static void early_begin(early_room *room, const uint32_t ticks)
{
    early_open(room, 3, false, false);
    early_run(room, ticks);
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

// What the newest predicted tick should come to with the inputs that came, `came` a row of players a tick from the first
// that hasn't closed: worked out here from the relay's own world, and compared with what the machine has
enum { EARLY_NEWS = 40 };
static bool early_as_told(const early_room *room, uint8_t came[EARLY_NEWS][EARLY_PLAYERS][EARLY_INPUT + 1], const uint32_t guess)
{
    const early_world *have = purr_session_world(room->s);
    early_world w = room->world;
    while (w.tick < have->tick) {
        const uint32_t news = w.tick - room->closed;
        purr_player_set real = {.words = 1, .bits = {1}}, kept = real;
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) {
            for (uint32_t back = 0; back <= guess && back <= news; back++) {
                if (news - back < EARLY_NEWS && came[news - back][p][EARLY_INPUT]) kept.bits[0] |= 1ull << p;
            }
            if (news >= EARLY_NEWS || !came[news][p][EARLY_INPUT]) continue;
            real.bits[0] |= 1ull << p;
            memcpy(w.inputs[p], came[news][p], EARLY_INPUT);
        }
        if (room->game.predict_inputs) early_predict(&w, &real);
        if (news >= guess) early_let_go(&w, &kept);
        early_sample(NULL, w.tick, w.inputs[0]);
        early_tick(&w, NULL);
    }
    return have->tick > room->closed && w.mix == have->mix;
}

static void early_news(early_room *room, uint8_t came[EARLY_NEWS][EARLY_PLAYERS][EARLY_INPUT + 1], const uint32_t p,
                       const uint32_t tick, const uint8_t input[EARLY_INPUT])
{
    PURR_CHECK(purr_session_add_unverified_input(room->s, purr_player_from_index((int32_t)p), tick, input, EARLY_INPUT));
    memcpy(came[tick - room->closed][p], input, EARLY_INPUT);
    came[tick - room->closed][p][EARLY_INPUT] = 1;
}

// A guess lets a button go without a release for the tick to see: the real release has the same bytes, and is one
PURR_TEST(unverified_inputs_release_what_a_guess_had_let_go)
{
    static early_room room;
    static uint8_t came[EARLY_NEWS][EARLY_PLAYERS][EARLY_INPUT + 1];
    memset(came, 0, sizeof came);
    early_with.predicts = true;
    early_open(&room, 3, false, false);
    room.now[1][0] = 1;
    early_run(&room, 50);
    const uint32_t before = ((const early_world *)purr_session_world(room.s))->releases;
    early_news(&room, came, 1, 50, (const uint8_t[EARLY_INPUT]){0});
    purr_session_update(room.s, 0.1 + 50.5 / 60.0);
    PURR_CHECK(((const early_world *)purr_session_world(room.s))->releases == before + 1u);
    PURR_CHECK(early_as_told(&room, came, 9));
    purr_session_destroy(room.s);
}

// Two others hold on, and each is guessed to for two ticks past their last input: the second of them longer than the first
PURR_TEST(unverified_inputs_let_each_player_go_by_their_own)
{
    static early_room room;
    static uint8_t came[EARLY_NEWS][EARLY_PLAYERS][EARLY_INPUT + 1];
    memset(came, 0, sizeof came);
    early_with.guess = 2.0 / 60.0;
    early_open(&room, 3, false, false);
    const uint8_t held[EARLY_INPUT] = {1, 1, 1};
    memcpy(room.now[1], held, EARLY_INPUT);
    memcpy(room.now[2], held, EARLY_INPUT);
    early_run(&room, 50);
    purr_session_update(room.s, 0.1 + 57 / 60.0); // Seven ticks with nothing from the relay
    PURR_REQUIRE(purr_session_status_of(room.s).client.predicted_tick > 55);
    early_news(&room, came, 2, 51, held);
    purr_session_update(room.s, 0.1 + 58 / 60.0);
    PURR_CHECK(early_as_told(&room, came, 2));
    early_news(&room, came, 2, 53, held);
    purr_session_update(room.s, 0.1 + 59 / 60.0);
    PURR_CHECK(early_as_told(&room, came, 2));
    purr_session_destroy(room.s);
}

// Whatever comes in whatever order, what's predicted is what it would have been had it all been there
PURR_TEST(unverified_inputs_predict_the_same_in_any_order)
{
    for (uint32_t i = 0; i < 300; i++) {
        static early_room room;
        static uint8_t came[EARLY_NEWS][EARLY_PLAYERS][EARLY_INPUT + 1];
        memset(came, 0, sizeof came);
        const uint32_t guess = 1u + i % 9u;
        early_with.guess = guess / 60.0;
        early_with.predicts = i % 2;
        early_open(&room, i * 31u + 7u, false, false);
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) {
            for (uint32_t b = 0; b < EARLY_INPUT; b++) room.now[p][b] = (uint8_t)early_roll(&room, 2);
        }
        early_run(&room, 50);
        for (uint32_t step = 1; step < 12; step++) {
            for (uint32_t n = early_roll(&room, 4); n; n--) {
                const uint32_t p = 1u + early_roll(&room, EARLY_PLAYERS - 1), news = early_roll(&room, 16);
                if (came[news][p][EARLY_INPUT]) continue;
                uint8_t input[EARLY_INPUT];
                for (uint32_t b = 0; b < EARLY_INPUT; b++) input[b] = early_roll(&room, 3) ? room.now[p][b] : (uint8_t)early_roll(&room, 2);
                early_news(&room, came, p, 50 + news, input);
            }
            purr_session_update(room.s, 0.1 + (50 + step) / 60.0);
            const bool same = early_as_told(&room, came, guess);
            PURR_CHECK(same);
            if (!same) {
                printf("    room %u, step %u\n", i, step);
                purr_session_destroy(room.s);
                return;
            }
        }
        purr_session_destroy(room.s);
    }
}

// Between the tick that ends the match and going offline, no tick is left to predict
PURR_TEST(unverified_inputs_end_with_the_match)
{
    static early_room room;
    uint32_t tick = 0, size = 0;
    early_with.ends = true;
    early_open(&room, 3, false, false);
    early_run(&room, 59);
    const uint8_t input[EARLY_INPUT] = {1};
    PURR_CHECK(purr_session_add_unverified_input(room.s, purr_player_from_index(1), 61, input, EARLY_INPUT));
    early_run(&room, 1);
    PURR_CHECK(purr_session_status_of(room.s).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(!purr_session_add_unverified_input(room.s, purr_player_from_index(1), 62, input, EARLY_INPUT));
    PURR_CHECK(!purr_session_next_input(room.s, &tick, &size));
    purr_session_update(room.s, 0.1 + 62 / 60.0);
    PURR_CHECK(purr_session_status_of(room.s).client.state == PURR_SESSION_OFFLINE);
    purr_session_destroy(room.s);
}

// Wrong ones that come one by one, the last tick first, in frames far shorter than a tick: they run ticks again once a tick
PURR_TEST(unverified_inputs_run_ticks_again_once_a_tick)
{
    static early_room room;
    early_begin(&room, 50);
    purr_session_update(room.s, 0.1 + 57 / 60.0);
    const uint32_t ahead = purr_session_status_of(room.s).client.predicted_tick, again = purr_session_status_of(room.s).client.again_ticks;
    PURR_REQUIRE(ahead > 54);
    uint32_t runs = 0, last = again;
    for (uint32_t n = 0; n < ahead - 50; n++) {
        const uint8_t input[EARLY_INPUT] = {1, (uint8_t)n, 7};
        PURR_CHECK(purr_session_add_unverified_input(room.s, purr_player_from_index(1), ahead - 1u - n, input, EARLY_INPUT));
        purr_session_update(room.s, 0.1 + (57 + (n + 1u) / 100.0) / 60.0);
        const uint32_t now = purr_session_status_of(room.s).client.again_ticks;
        runs += now != last;
        last = now;
    }
    PURR_CHECK(runs == 1);
    purr_session_update(room.s, 0.1 + 58.5 / 60.0); // What waited goes in the next
    PURR_CHECK(purr_session_status_of(room.s).client.again_ticks > last);
    PURR_CHECK(((const early_world *)purr_session_world(room.s))->inputs[1][2] == 7);
    purr_session_destroy(room.s);
}

// The tick an input came for closes before its ticks ran again: they run once for it, and the frames after have nothing to do
PURR_TEST(unverified_inputs_of_a_tick_that_closed_meanwhile_run_once)
{
    for (uint32_t right = 0; right < 2; right++) {
        static early_room room;
        early_begin(&room, 50);
        purr_session_update(room.s, 0.1 + 55 / 60.0);
        PURR_REQUIRE(purr_session_status_of(room.s).client.predicted_tick > 54);
        const uint8_t input[EARLY_INPUT] = {1, 2, 3};
        PURR_CHECK(purr_session_add_unverified_input(room.s, purr_player_from_index(1), 50, input, EARLY_INPUT));
        if (right) memcpy(room.now[1], input, EARLY_INPUT);
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) early_play(&room, p, 50, false);
        early_close_tick(&room, 55, 0, 0, false);
        early_queued_step = 55;
        purr_session_update(room.s, 0.1 + 56 / 60.0);
        PURR_CHECK(room.reports == 51 && !room.wrong);
        PURR_CHECK(((const early_world *)purr_session_world(room.s))->inputs[1][2] == (right ? 3 : 0));
        const uint32_t again = purr_session_status_of(room.s).client.again_ticks;
        for (uint32_t step = 57; step < 64; step++) purr_session_update(room.s, 0.1 + step / 60.0);
        PURR_CHECK(purr_session_status_of(room.s).client.again_ticks == again);
        purr_session_destroy(room.s);
    }
}

// A seat changes hands in closed ticks this machine heard but has yet to run, as after a long frame. Its world still shows
// who had the seat, so until it has run them it takes no input for the seat and gives none of its own to pass on.
PURR_TEST(unverified_inputs_wait_for_the_seats_that_changed_hands)
{
    static early_room room;
    early_begin(&room, 50);
    const purr_player_id second = purr_player_from_index(1);
    const uint8_t input[EARLY_INPUT] = {1, 2, 3};
    uint32_t tick = 0, size = 0, behind = 0, taken = 0, given = 0;
    PURR_REQUIRE(((const early_world *)purr_session_world(room.s))->seated[1] == 1);
    while (purr_session_next_input(room.s, &tick, &size)) given++;
    PURR_CHECK(given > 0);
    given = 0;
    for (uint32_t t = 50; t < 90; t++) {
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) early_play(&room, p, t, false);
        early_close_tick(&room, 90, 0, t == 80 || t == 81 ? 2u : 0u, false);
    }
    PURR_REQUIRE(room.world.seated[1] == 2);
    early_queued_step = 90;
    for (uint32_t step = 91; step < 120; step++) {
        purr_session_update(room.s, 0.1 + step / 60.0);
        const bool shown = ((const early_world *)purr_session_world(room.s))->seated[1] == 2;
        const bool took = purr_session_add_unverified_input(room.s, second, step, input, EARLY_INPUT);
        const bool gave = purr_session_next_input(room.s, &tick, &size) != NULL;
        PURR_CHECK(shown || (!took && !gave));
        behind += !shown;
        taken += took;
        given += gave;
        PURR_CHECK(!gave || tick >= 90);
    }
    PURR_CHECK(behind > 0 && taken > 0 && given > 0);
    PURR_CHECK(room.reports == room.closed && !room.wrong);
    purr_session_destroy(room.s);
}

// Whose inputs contradict the closed ticks again and again isn't heard for a while, and everyone else is
PURR_TEST(unverified_inputs_that_keep_being_wrong_are_not_taken)
{
    static early_room room;
    early_begin(&room, 50);
    uint32_t taken[3] = {0}, honest = 0, again[2] = {0};
    for (uint32_t step = 0; step < 900; step++) {
        const uint8_t wrong[EARLY_INPUT] = {1, (uint8_t)step, 9};
        if (step >= 300) taken[step / 300] += purr_session_add_unverified_input(room.s, purr_player_from_index(1), room.closed + 3u, wrong, EARLY_INPUT);
        honest += purr_session_add_unverified_input(room.s, purr_player_from_index(2), room.closed + 3u, room.now[2], EARLY_INPUT);
        early_run(&room, 1);
        if (step == 299 || step == 899) again[step == 899] = purr_session_status_of(room.s).client.again_ticks;
    }
    PURR_CHECK(taken[1] >= 8 && taken[1] < 16); // Till the eighth of them closed
    PURR_CHECK(taken[2] > 0 && taken[2] < 16);  // Tried again since
    PURR_CHECK(honest == 900);
    PURR_CHECK(again[1] - again[0] < 600);
    purr_session_destroy(room.s);
}

// Whose movement came with an input before one the relay had too late, and who then does nothing new, is right in every
// tick after: the world's input may be another than those bytes give it, which is no fault of theirs
PURR_TEST(unverified_inputs_after_a_late_one_are_still_taken)
{
    static early_room room;
    early_with.kind = EARLY_MOVING;
    early_open(&room, 3, false, false);
    early_run(&room, 50);
    const purr_player_id second = purr_player_from_index(1);
    for (uint32_t t = 50; t < 150; t++) {
        room.now[1][2] = t < 60; // Moves until the tick that has none of theirs
        const uint32_t tick = t + 3u; // (Three ticks of theirs are on their way)
        uint8_t input[EARLY_INPUT];
        memcpy(input, room.now[1], EARLY_INPUT);
        input[2] = tick < 60;
        PURR_CHECK(purr_session_add_unverified_input(room.s, second, tick, input, EARLY_INPUT));
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) early_play(&room, p, t, false);
        early_close_tick(&room, t, t == 60 ? 2u : 0u, 0, false);
        early_queued_step = t;
        purr_session_update(room.s, 0.1 + (t + 1u) / 60.0);
    }
    PURR_CHECK(room.world.inputs[1][1] == 7 && !room.now[1][1]); // As Sanitize left it when they moved
    PURR_CHECK(room.reports == room.closed && !room.wrong);
    purr_session_destroy(room.s);
}

// The room's next tick, in which player `says` says `said`. With `ahead` the others' inputs come before this machine
// predicts their ticks at all
static void early_step(early_room *room, const uint32_t says, const uint8_t *said, const uint32_t size, const bool ahead)
{
    const uint32_t t = room->closed;
    if (size) memcpy(room->said, said, size);
    room->says = says;
    room->said_size = size;
    for (uint32_t p = 1; p < EARLY_PLAYERS; p++) {
        early_play(room, p, t, false);
        if (ahead) purr_session_add_unverified_input(room->s, purr_player_from_index((int32_t)p), t + 30u, room->now[p], EARLY_INPUT);
    }
    early_close_tick(room, t, 0, 0, false);
    early_queued_step = t;
    purr_session_update(room->s, 0.1 + (t + 1u) / 60.0);
}

// As a room changes build, what's held for a player is what their input came to in the world. One sent after that says
// the same bytes isn't given to the world again, but one that came ahead was, through a Sanitize that makes another of it.
PURR_TEST(unverified_inputs_come_to_the_same_after_the_room_changed_build)
{
    static const uint8_t next_build[32] = {0x52, 0x78, [31] = 0xA5};
    static early_room rooms[2];
    for (uint32_t ahead = 0; ahead < 2; ahead++) {
        early_room *room = &rooms[ahead];
        early_with.kind = EARLY_DOUBLING;
        early_open(room, 3, false, false);
        for (uint32_t p = 1; p < EARLY_PLAYERS; p++) room->now[p][1] = 1;
        early_run(room, 50);
        uint8_t said[34] = {0xff, 0xfe}; // Which build each has ready...
        memcpy(said + 2, next_build, sizeof next_build);
        for (uint32_t p = 0; p < EARLY_PLAYERS; p++) early_step(room, p, said, sizeof said, ahead);
        purr_game next = room->game;
        next.simulation = next_build;
        PURR_REQUIRE(purr_session_rebuild(room->s, &next));
        purr_session_set_game(room->s, &next);
        for (uint32_t p = 0; p < EARLY_PLAYERS; p++) { // ...and from which tick on their inputs are its
            const uint8_t from[6] = {0xff, 0xfd, (uint8_t)room->closed};
            room->now[p][1] = 2; // What the world has, of a 1
            early_step(room, p, from, sizeof from, ahead);
        }
        for (uint32_t i = 0; i < 100; i++) early_step(room, 0, NULL, 0, ahead);
        PURR_CHECK(room->reports == room->closed && !room->closes);
        PURR_CHECK(((const early_world *)purr_session_view(room->s).verified)->inputs[1][1] == 2);
        purr_session_destroy(room->s);
    }
    PURR_CHECK(rooms[0].reports == rooms[1].reports && rooms[0].reported == rooms[1].reported);
}
