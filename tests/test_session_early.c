#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "early_game.h"
#include "purr/session.h"
#include "purr/sha256.h"
#include "purr_test.h"

// The others' inputs before a Consensus room's relay closes their ticks (engine/src/session_early_room.h). The relay is
// played here in full: it closes a tick a step, tells inputs early in every form a real one does, and leaves what it told
// out of the tick that closes. Whatever it told, replaced, had too late or never said, every closed tick has to come out
// as the relay's, and so does what the room signs.

enum { HEARD_LIMIT = 100000, HEARD_KEPT = 256, HEARD_STEPS = 1200, HEARD_AHEAD = 68 };

typedef struct heard_message {
    uint32_t at, size; // The step it gets here
    uint8_t data[512];
} heard_message;

typedef struct heard_raw {
    uint32_t tick, size; // As the relay carries it: 0 bytes for none
    uint8_t data[8];
} heard_raw;

typedef struct heard_way {
    uint32_t told;             // Out of 100 of the inputs, how many are told before their ticks...
    uint32_t replaced;         // ...and then replaced by others, which only their closed ticks have
    uint32_t broken;           // Out of 100, how many are no input of the game's
    uint32_t relay_late;       // Out of 100, how many miss their tick at the relay
    uint32_t uneven;           // The most steps a message waits for, on top of its own time
    bool deltas, slow, leaves; // Whether inputs go as what differs, ticks cost a lot, and players come and go
    bool predicts, ends;       // heard_predict, heard_ended
    bool sanitizes;            // The game says what its Sanitize does, so inputs it makes alike are
    double guess;              // How long others' inputs are guessed to stay as they are: 0 for as long as a session does
    enum heard_kind {
        HEARD_PLAIN,
        HEARD_MOVING,   // heard_set_moving
        HEARD_STEPPING, // heard_set_stepping
        HEARD_DOUBLING, // heard_set_doubling
        HEARD_UNREAD,   // heard_tick_unread
        HEARD_KINDS
    } kind;             // What the game does with an input
    uint8_t forms;      // What the welcome says of the room's: 3 where nothing is said here
    uint32_t limit;
} heard_way;

typedef struct heard_room {
    purr_session *s;
    purr_game game;
    heard_way way;
    uint32_t dice, forms; // (Of their own for how things are told, so that the match is the same without)
    heard_message messages[HEARD_KEPT]; // On their way here, in order
    uint32_t sent, heard, step, last;   // What's due by this step is there to receive
    heard_raw raw[HEARD_PLAYERS][HEARD_KEPT];               // What the relay has, by tick: ours too
    uint32_t told[HEARD_KEPT];                              // Whose of a tick are told, a bit a seat, as they came...
    uint32_t once[HEARD_KEPT];                              // ...and whose ever were, replaced since or not
    struct { uint32_t tick, player; } waits[64];            // Those to tell in the next message
    uint32_t waiting;
    uint8_t wire[HEARD_PLAYERS][8], wire_size[HEARD_PLAYERS]; // As the tick before had them
    uint8_t held[HEARD_PLAYERS][HEARD_INPUT];               // Whole, as the last closed tick has them...
    uint8_t past[HEARD_KEPT][HEARD_PLAYERS][HEARD_INPUT];   // ...and as those before did
    uint8_t now[HEARD_PLAYERS][HEARD_INPUT];                // What the others hold down as they send
    uint32_t have, active;                                  // Whose held input there is, and who is there
    uint32_t stands;                                        // Whose, given again, would leave the world as it is
    uint32_t settled;                                       // Whose came since the last checkpoint: others' have no differences
    uint32_t closed;                                        // Ticks the relay closed
    uint8_t chain[32];                                      // Of every tick, as everyone has it
    heard_world world;                                      // The relay's match, which the relay itself doesn't run
    uint64_t hashes[HEARD_STEPS + 200];                     // ...and what each of its ticks came to
    uint32_t reports, wrong, closes, guessed, whole;        // Hashes this machine said, and how it said its inputs
    uint64_t reported;                                      // Every hash
    uint8_t said[2 + 34];                                   // A command of player `says` for the next tick
    uint32_t says, said_size, commands[HEARD_PLAYERS];
} heard_room;

static uint32_t heard_throw(uint32_t *dice, const uint32_t sides)
{
    *dice = *dice * 1664525u + 1013904223u;
    return (*dice >> 8) % sides;
}

static uint32_t heard_roll(heard_room *room, const uint32_t sides) { return heard_throw(&room->dice, sides); }

static void heard_send(void *self, purr_address to, const void *data, uint32_t size)
{
    (void)to;
    heard_room *room = self;
    purr_reader r = {data, size, 0, false};
    const uint8_t kind = purr_read_u8(&r);
    if (kind == 0x10 || kind == 0x1d) {
        const uint32_t tick = purr_read_u32(&r);
        heard_raw *mine = &room->raw[0][tick % HEARD_KEPT];
        *mine = (heard_raw){.tick = tick, .size = size - r.at};
        PURR_REQUIRE(mine->size <= sizeof mine->data);
        memcpy(mine->data, r.data + r.at, mine->size);
        if (kind == 0x1d) room->guessed++;
        else room->whole++;
    } else if (kind == 0x13) {
        const uint32_t tick = purr_read_u32(&r);
        PURR_CHECK(tick == room->reports);
        const uint64_t hash = purr_read_u64(&r);
        if (hash != room->hashes[room->reports++]) room->wrong++;
        room->reported = (room->reported ^ hash) * 1099511628211ull;
    }
}

static uint32_t heard_receive(void *self, purr_address *from, void *data, uint32_t capacity)
{
    heard_room *room = self;
    if (room->heard == room->sent) return 0;
    const heard_message *next = &room->messages[room->heard % HEARD_KEPT];
    if (next->at > room->step || next->size > capacity) return 0;
    *from = purr_loopback_address(1);
    memcpy(data, next->data, next->size);
    room->heard++;
    return next->size;
}

static void heard_close(void *self) { ((heard_room *)self)->closes++; }

static void heard_sample(void *user, uint32_t tick, void *input)
{
    const heard_room *room = user;
    uint8_t held[HEARD_INPUT] = {(uint8_t)(tick / 11u % 3u), (uint8_t)(tick / 29u % 2u), 0};
    if (room && room->way.kind == HEARD_UNREAD) held[2] = (uint8_t)tick;
    if (room && room->game.spend_input) held[2] = tick % 3u != 0;
    if (room && room->way.kind == HEARD_STEPPING) held[1] = 0; // The others' alone are what's tried
    memcpy(input, held, HEARD_INPUT);
}

static purr_writer heard_message_to(heard_room *room, const uint32_t at)
{
    PURR_CHECK(room->sent - room->heard < HEARD_KEPT);
    if (at > room->last) room->last = at; // In order, as a WebSocket has them
    heard_message *message = &room->messages[room->sent % HEARD_KEPT];
    message->at = room->last;
    return (purr_writer){message->data, sizeof message->data, 0, false, false};
}

static void heard_sent(heard_room *room, const purr_writer *w)
{
    PURR_CHECK(!w->overflow);
    room->messages[room->sent++ % HEARD_KEPT].size = w->size;
}

static uint64_t heard_clock_now, heard_clock_step = 700000u;
static uint64_t heard_clock(void) { return heard_clock_now += heard_clock_step; } // A slow machine: every look takes most of a ms

static void heard_open(heard_room *room, const uint32_t dice, const heard_way way)
{
    *room = (heard_room){.game = heard_game, .way = way, .dice = dice, .forms = dice, .world = {.mix = 87}};
    purr_game *g = &room->game;
    if (way.deltas) g->write_input_delta = heard_write_delta, g->read_input_delta = heard_read_delta;
    if (way.predicts) g->predict_inputs = heard_predict;
    if (way.ends) g->ended = heard_ended;
    if (way.kind == HEARD_MOVING || way.kind == HEARD_STEPPING) {
        g->spend_input = heard_spend, g->owe_input = heard_owe, g->tick = heard_tick_moving;
        g->set_input = way.kind == HEARD_MOVING ? heard_set_moving : heard_set_stepping;
    }
    if (way.kind == HEARD_DOUBLING) g->set_input = heard_set_doubling;
    if (way.kind == HEARD_UNREAD) g->tick = heard_tick_unread, g->hash_world = heard_hash_unread, g->give_unread = heard_give_unread;
    static void (*const sanitizes[HEARD_KINDS])(void *) = {NULL, heard_sanitize_moving, heard_sanitize_stepping, heard_sanitize_doubling, NULL};
    if (way.sanitizes) g->sanitize_input = sanitizes[way.kind];
    room->s = purr_session_create(&(purr_session_desc){.game = g, .sample = heard_sample, .user = room,
                                                       .now_ns = way.slow ? heard_clock : NULL, .guess_seconds = way.guess});
    purr_session_join_consensus(room->s, (purr_transport){.self = room, .send = heard_send, .receive = heard_receive,
                                                          .close = heard_close}, purr_loopback_address(1), NULL, 0);
    purr_session_update(room->s, 0);
    purr_writer w = heard_message_to(room, 0);
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, HEARD_PLAYERS, 0}, 4);
    purr_write_u32(&w, 87);
    purr_write_u32(&w, way.limit ? way.limit : HEARD_LIMIT);
    purr_write_u32(&w, 60);
    purr_write_u32(&w, 0);
    purr_write_bytes(&w, (const uint8_t[32]){0}, 32);
    purr_write_u32(&w, 0);
    purr_write_u8(&w, 64);
    purr_write_u8(&w, way.forms ? way.forms : 3);
    heard_sent(room, &w);
    purr_session_update(room->s, 0.1);
}

// Player `p`'s input of `tick` reaches the relay, whole or as what differs from a tick that closed
static void heard_play(heard_room *room, const uint32_t p, const uint32_t tick, const uint8_t input[HEARD_INPUT])
{
    heard_raw *raw = &room->raw[p][tick % HEARD_KEPT];
    room->told[tick % HEARD_KEPT] &= ~(1u << p); // Another than was told
    *raw = (heard_raw){.tick = tick};
    purr_writer w = {raw->data, sizeof raw->data, 0, false, false};
    if (room->way.deltas && room->closed > 8 && room->active >> p & 1u) {
        const uint32_t base = room->closed - 1u - heard_roll(room, 4);
        const uint8_t *was = room->past[base % HEARD_KEPT][p];
        uint8_t less[2];
        if (tick - base < 64 && base / 300u == tick / 300u && (room->have >> p & 1u) && was[0] != 255
            && heard_write_delta(input, was, less, 2)) {
            purr_write_u8(&w, (uint8_t)(tick - base));
            purr_write_bytes(&w, less, 2);
            raw->size = w.size;
            return;
        }
    }
    if (room->way.deltas) purr_write_u8(&w, 0);
    purr_write_bytes(&w, input, HEARD_INPUT);
    raw->size = w.size;
}

static bool heard_whole(const heard_room *room, const heard_raw *raw, const uint32_t p, uint8_t out[HEARD_INPUT])
{
    if (!room->way.deltas) return heard_read(raw->data, raw->size, out);
    if (!raw->data[0]) return heard_read(raw->data + 1, raw->size - 1u, out);
    const uint32_t base = raw->tick - raw->data[0];
    const uint8_t *was = room->past[base % HEARD_KEPT][p];
    if (raw->data[0] >= 64 || base > raw->tick || base / 300u != raw->tick / 300u || was[0] == 255) return false;
    return heard_read_delta(raw->data + 1, raw->size - 1u, was, out);
}

// Has `p`'s input of `tick` told with the next message. An input is told once at the most, whatever comes for its tick later.
static bool heard_tell(heard_room *room, const uint32_t p, const uint32_t tick)
{
    const heard_raw *raw = &room->raw[p][tick % HEARD_KEPT];
    const uint32_t at = tick % HEARD_KEPT;
    if (tick < room->closed || tick - room->closed >= 64 || !raw->size || raw->tick != tick) return false;
    if ((room->once[at] >> p & 1u) || !(room->active >> p & 1u) || room->waiting == 64) return false;
    uint32_t i = room->waiting++;
    for (; i && room->waits[i - 1].tick > tick; i--) room->waits[i] = room->waits[i - 1]; // By tick
    room->waits[i].tick = tick;
    room->waits[i].player = p;
    room->once[at] |= 1u << p;
    room->told[at] |= 1u << p;
    return true;
}

// Writes those that wait, in any form there is
static void heard_write_waiting(heard_room *room, purr_writer *w)
{
    for (uint32_t i = 0, n; i < room->waiting; i += n) {
        const uint32_t tick = room->waits[i].tick;
        uint8_t mask = 0;
        for (n = 0; i + n < room->waiting && room->waits[i + n].tick == tick; n++) mask |= (uint8_t)(1u << room->waits[i + n].player);
        const uint8_t ahead = (uint8_t)(tick - room->closed);
        if (n == 1 && i + 1 == room->waiting && heard_throw(&room->forms, 2)) { // The last alone
            const heard_raw *raw = &room->raw[room->waits[i].player][tick % HEARD_KEPT];
            purr_write_u8(w, ahead | 128);
            purr_write_u8(w, (uint8_t)room->waits[i].player);
            purr_write_bytes(w, raw->data, raw->size);
            break;
        }
        const bool by_mask = heard_throw(&room->forms, 2) != 0;
        purr_write_u8(w, by_mask ? ahead | 64 : ahead);
        purr_write_u8(w, by_mask ? mask : (uint8_t)n);
        for (uint32_t k = 0, p = 0; k < n; k++, p++) {
            if (by_mask) while (!(mask >> p & 1u)) p++;
            else p = room->waits[i + k].player;
            const heard_raw *raw = &room->raw[p][tick % HEARD_KEPT];
            if (!by_mask) purr_write_u8(w, (uint8_t)p);
            purr_write_u8(w, (uint8_t)raw->size);
            purr_write_bytes(w, raw->data, raw->size);
        }
    }
    room->waiting = 0;
}

static void heard_tell_now(heard_room *room, const uint32_t at)
{
    if (!room->waiting) return;
    purr_writer w = heard_message_to(room, at);
    purr_write_u8(&w, 0x93);
    heard_write_waiting(room, &w);
    heard_sent(room, &w);
}

// What a tick with none of a player's leaves of theirs
static void heard_spend_held(heard_room *room, const uint32_t p)
{
    if (room->game.spend_input && (room->have >> p & 1u) && !room->game.spend_input(room->held[p])) room->stands &= ~(1u << p);
}

// The relay closes its next tick with what it has, but `late`'s inputs. `going` leave in it, or come back. `with`: what
// waits to be told goes at its end.
static void heard_close_tick(heard_room *room, const uint32_t at, uint32_t late, const uint32_t going, const bool with)
{
    const uint32_t tick = room->closed;
    uint8_t row[256];
    purr_writer w = heard_message_to(room, at), all = {row, sizeof row, 0, false, false};
    const uint32_t events = tick ? going : (1u << HEARD_PLAYERS) - 1u;
    uint8_t said[2 * HEARD_PLAYERS], count = 0;
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        if (!(events >> p & 1u)) continue;
        const bool leaves = room->active >> p & 1u;
        said[2 * count] = leaves;
        said[2 * count++ + 1] = (uint8_t)p;
        if (leaves) heard_left(&room->world, purr_player_from_index((int32_t)p));
        else heard_joined(&room->world, purr_player_from_index((int32_t)p));
        room->active ^= 1u << p;
        room->have &= ~(1u << p);
        room->stands &= ~(1u << p);
        room->wire_size[p] = 0;
        for (uint32_t t = tick; t < tick + HEARD_AHEAD; t++) { // What there is of who left goes with them
            if (room->raw[p][t % HEARD_KEPT].tick == t) room->raw[p][t % HEARD_KEPT].size = 0;
            room->told[t % HEARD_KEPT] &= ~(1u << p);
        }
        uint32_t kept = 0;
        for (uint32_t i = 0; i < room->waiting; i++) if (room->waits[i].player != p) room->waits[kept++] = room->waits[i];
        room->waiting = kept;
    }
    if (tick % 300u == 0) {
        memset(room->wire_size, 0, sizeof room->wire_size);
        room->settled = 0;
    }
    room->settled &= room->active & ~(tick ? going : 0u);
    uint32_t same = 0;
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        const heard_raw *raw = &room->raw[p][tick % HEARD_KEPT];
        if (!raw->size || raw->tick != tick) late |= 1u << p;
        else if (raw->size == room->wire_size[p] && !memcmp(raw->data, room->wire[p], raw->size)) same |= 1u << p;
    }
    late &= room->active;
    same &= room->active & ~late;
    uint32_t kept = 0; // One this tick has isn't told after it
    for (uint32_t i = 0; i < room->waiting; i++) {
        if (room->waits[i].tick == tick) room->told[tick % HEARD_KEPT] &= ~(1u << room->waits[i].player);
        else room->waits[kept++] = room->waits[i];
    }
    room->waiting = kept;
    const uint32_t told = room->told[tick % HEARD_KEPT] & room->active & ~late & ~same;
    const uint8_t flags = (uint8_t)((count ? 1 : 0) | (late ? 2 : 0) | (same ? 4 : 0) | (room->said_size ? 8 : 0));
    const bool early = (room->way.forms ? room->way.forms : 3) == 3, tail = early && with && room->waiting;
    purr_write_u8(&w, early ? 0x92 : 0x8a);
    purr_write_u8(&w, late & 1u ? 255 : 40); // How early this machine's own came
    for (uint32_t k = 0; k < 2; k++) { // As it goes, and as everyone has it
        purr_writer *to = k ? &all : &w;
        purr_write_varint(to, tick);
        purr_write_u8(to, k ? flags : (uint8_t)(flags | (told ? 16 : 0) | (tail ? 32 : 0)));
        if (count) purr_write_varint(to, count);
        purr_write_bytes(to, said, 2u * count);
        if (late) purr_write_u8(to, (uint8_t)late);
        if (same) purr_write_u8(to, (uint8_t)same);
        if (told && !k) purr_write_u8(to, (uint8_t)told);
        for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
            const heard_raw *raw = &room->raw[p][tick % HEARD_KEPT];
            if (!((room->active & ~late & ~same) >> p & 1u) || (!k && (told >> p & 1u))) continue;
            purr_write_u8(to, (uint8_t)raw->size);
            purr_write_bytes(to, raw->data, raw->size);
        }
        if (!room->said_size) continue;
        purr_write_u8(to, 1);
        purr_write_u8(to, (uint8_t)room->says);
        purr_write_varint(to, room->commands[room->says] + 1u);
        purr_write_u8(to, (uint8_t)room->said_size);
        purr_write_bytes(to, room->said, room->said_size);
    }
    if (room->said_size) room->commands[room->says]++;
    room->said_size = 0;
    PURR_CHECK(!all.overflow);
    purr_sha256 chain;
    purr_sha256_init(&chain);
    purr_sha256_add(&chain, room->chain, sizeof room->chain);
    purr_sha256_add(&chain, row, all.size);
    purr_sha256_end(&chain, room->chain);
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        if (room->active >> p & 1u) heard_spend_held(room, p);
        if (late >> p & 1u) room->wire_size[p] = 0; // The next goes whole
        if (!((room->active & ~late) >> p & 1u)) continue;
        const heard_raw *raw = &room->raw[p][tick % HEARD_KEPT];
        room->wire_size[p] = (uint8_t)raw->size;
        memcpy(room->wire[p], raw->data, raw->size);
        uint8_t whole[HEARD_INPUT];
        if (!heard_whole(room, raw, p, whole)) continue;
        room->settled |= 1u << p;
        // One the same as what's held stays as the world has it, but where the last one's movement goes with it
        if (room->stands >> p & 1u && !memcmp(room->held[p], whole, HEARD_INPUT)) continue;
        memcpy(room->held[p], whole, HEARD_INPUT);
        room->have |= 1u << p;
        room->stands |= 1u << p;
        room->game.set_input(&room->world, purr_player_from_index((int32_t)p), whole);
    }
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        memcpy(room->past[tick % HEARD_KEPT][p], room->held[p], HEARD_INPUT);
        if (!(room->settled >> p & 1u)) room->past[tick % HEARD_KEPT][p][0] = 255; // None to differ from
    }
    room->game.tick(&room->world, NULL);
    room->hashes[tick] = room->game.hash_world(&room->world);
    room->told[tick % HEARD_KEPT] = room->once[tick % HEARD_KEPT] = 0; // For the tick that has their place next
    room->closed++;
    if (tail) heard_write_waiting(room, &w);
    heard_sent(room, &w);
}

static double heard_at(const double step) { return 0.1 + (step + 1.0) / 60.0; }

typedef struct heard_played {
    uint32_t again, wrong, told;
    uint32_t runs, close, delay; // Updates that ran ticks again, those less than 3 after another, and the most input delay
    uint64_t world; // The relay's, after the last tick
    double known; // How much of what the others did was right in the newest predicted tick
} heard_played;

// A match of HEARD_STEPS ticks. The relay is `far` steps away each way, and the others' inputs reach it `lead` steps ahead
static heard_played heard_match(const uint32_t dice, heard_way way)
{
    static heard_room room;
    const uint32_t far = 5, lead = 8;
    way.limit = HEARD_STEPS;
    heard_open(&room, dice, way);
    heard_played played = {0};
    static uint8_t truth[HEARD_KEPT][HEARD_PLAYERS][HEARD_INPUT];
    uint32_t known = 0, asked = 0, ran = 0, own_late = 0;
    uint32_t telling = ~dice; // Dice of their own for what's told, so that the match is the same without
    for (uint32_t step = 0; step < HEARD_STEPS; step++) {
        const uint32_t tick = step + lead;
        for (uint32_t p = 1; p < HEARD_PLAYERS; p++) {
            if (!heard_roll(&room, 15)) room.now[p][heard_roll(&room, HEARD_INPUT)] = (uint8_t)heard_roll(&room, 3);
            if (way.kind == HEARD_MOVING) room.now[p][2] = (uint8_t)heard_roll(&room, 2);
            if (way.kind == HEARD_UNREAD && step / 40u % 3u) room.now[p][2] = (uint8_t)step; // It walks, and stands at times
            uint8_t input[HEARD_INPUT];
            memcpy(input, room.now[p], HEARD_INPUT);
            const bool broken = heard_roll(&room, 100) < way.broken;
            if (broken) input[0] = (uint8_t)(201 + heard_roll(&room, 55)); // No input of the game's
            heard_play(&room, p, tick, input);
            if (broken && room.raw[p][tick % HEARD_KEPT].size) room.raw[p][tick % HEARD_KEPT].size -= heard_roll(&room, 2);
            memcpy(truth[tick % HEARD_KEPT][p], room.now[p], HEARD_INPUT);
        }
        // Soon after they came, or a while after, or never
        for (uint32_t i = 0; i < 6; i++) {
            const uint32_t p = heard_throw(&telling, HEARD_PLAYERS), of = room.closed + heard_throw(&telling, lead + 1u);
            if (heard_throw(&telling, 100) < way.told) played.told += heard_tell(&room, p, of);
        }
        for (uint32_t p = 1; way.told == 100 && p < HEARD_PLAYERS; p++) played.told += heard_tell(&room, p, tick);
        uint32_t late = 0, going = 0;
        for (uint32_t p = 0; p < HEARD_PLAYERS; p++) late |= (uint32_t)(heard_roll(&room, 100) < way.relay_late) << p;
        if (way.leaves && step && !heard_roll(&room, 40)) going = 1u << (1u + heard_roll(&room, HEARD_PLAYERS - 1));
        const uint32_t at = step + far + heard_roll(&room, way.uneven + 1u);
        if (heard_throw(&telling, 3)) heard_tell_now(&room, at);
        for (uint32_t p = 1; p < HEARD_PLAYERS; p++) { // After it was told, or while it waits to be
            const uint32_t of = step + 1u + heard_roll(&room, lead);
            if (heard_roll(&room, 100) >= way.replaced || room.raw[p][of % HEARD_KEPT].tick != of) continue;
            bool waits = false;
            for (uint32_t i = 0; i < room.waiting; i++) waits |= room.waits[i].player == p && room.waits[i].tick == of;
            if (waits) heard_tell_now(&room, at);
            const uint8_t other[HEARD_INPUT] = {(uint8_t)heard_roll(&room, 3), (uint8_t)heard_roll(&room, 3), 0};
            heard_play(&room, p, of, other);
            memcpy(truth[of % HEARD_KEPT][p], other, HEARD_INPUT);
        }
        heard_close_tick(&room, at, late, going, heard_throw(&telling, 2) != 0);
        room.step = step;
        purr_session_update(room.s, heard_at(step));
        PURR_CHECK(!room.closes);
        if (room.closes) {
            printf("    step %u: %s\n", step, purr_session_status_of(room.s).client.message);
            played.wrong = 1;
            purr_session_destroy(room.s);
            return played;
        }
        const heard_world *current = purr_session_world(room.s);
        if (step < 100 || !current->tick) continue;
        const uint32_t newest = current->tick - 1u;
        for (uint32_t p = 1; p < HEARD_PLAYERS; p++, asked++) {
            if (newest <= tick) known += !memcmp(current->inputs[p], truth[newest % HEARD_KEPT][p], HEARD_INPUT);
        }
        const purr_client_status status = purr_session_status_of(room.s).client;
        if (step > 100 && status.again_ticks != played.again) {
            played.close += status.late_ticks == own_late && step - ran < 3u; // (One of its own that was late waits for none)
            played.runs++;
            ran = step;
        }
        played.again = status.again_ticks;
        own_late = status.late_ticks;
        if (status.delay_ticks > played.delay) played.delay = status.delay_ticks;
    }
    // What the room signs is of the ticks as everyone has them
    purr_writer w = heard_message_to(&room, HEARD_STEPS + far);
    purr_write_u8(&w, 0x83);
    purr_write_bytes(&w, room.chain, sizeof room.chain);
    heard_sent(&room, &w);
    for (uint32_t step = HEARD_STEPS; step < HEARD_STEPS + 60; step++) {
        room.step = step;
        purr_session_update(room.s, heard_at(step));
    }
    const purr_client_status end = purr_session_status_of(room.s).client;
    PURR_CHECK(end.reason == PURR_DISCONNECT_ENDED);
    if (end.reason != PURR_DISCONNECT_ENDED) printf("    end: %s\n", end.message);
    PURR_CHECK(room.reports == HEARD_STEPS);
    played.wrong = room.wrong + (end.reason != PURR_DISCONNECT_ENDED);
    played.world = room.world.mix;
    played.known = (double)known / (double)asked;
    purr_session_destroy(room.s);
    return played;
}

PURR_TEST(early_inputs_never_change_a_closed_tick)
{
    for (uint32_t i = 0; i < 320; i++) {
        const heard_way way = {
            .told = i % 5 == 0 ? 100 : 30 + i % 70, .replaced = i % 3 ? i % 20 : 0, .broken = i % 4 ? i % 5 : 0,
            .relay_late = i % 7 ? i % 9 : 0, .uneven = i % 6, .deltas = i % 2, .slow = i / 2 % 2, .leaves = i / 4 % 2,
            .kind = (enum heard_kind)(i / 8 % HEARD_KINDS), .predicts = i / 32 % 2,
            .sanitizes = i / 64 % 2,
        };
        const heard_played played = heard_match(i * 7919u + 1u, way);
        PURR_CHECK(played.wrong == 0 && played.told > 0);
        if (!played.wrong) continue;
        printf("    match %u\n", i);
        return;
    }
}

PURR_TEST(early_inputs_show_what_others_do_sooner)
{
    for (uint32_t deltas = 0; deltas < 2; deltas++) {
        const heard_played alone = heard_match(5, (heard_way){.deltas = deltas});
        const heard_played with = heard_match(5, (heard_way){.told = 100, .deltas = deltas});
        PURR_CHECK(alone.world == with.world);
        PURR_CHECK(!alone.wrong && !with.wrong && !alone.told && with.told > 2 * HEARD_STEPS);
        PURR_CHECK(with.known > alone.known + 0.15);
        PURR_CHECK(with.again < alone.again * 3 / 4);
        printf("    known %.3f -> %.3f, again %u -> %u\n", alone.known, with.known, alone.again, with.again);
    }
}

// The room's next `ticks`, with nobody's told
static void heard_run(heard_room *room, const uint32_t ticks)
{
    for (uint32_t step = room->closed, last = step + ticks; step < last; step++) {
        for (uint32_t p = 1; p < HEARD_PLAYERS; p++) {
            if (room->raw[p][step % HEARD_KEPT].tick != step || !room->raw[p][step % HEARD_KEPT].size) heard_play(room, p, step, room->now[p]);
        }
        heard_close_tick(room, step, 0, 0, false);
        room->step = step;
        purr_session_update(room->s, heard_at(step));
    }
    PURR_CHECK(room->reports == room->closed && !room->wrong && !room->closes);
}

// What no tick reads is another in every tick of theirs, and no tick runs again for it: told early or only with its tick,
// told and then not had by its tick, or replaced. Each newest tick still shows the last there was of it.
PURR_TEST(early_inputs_nobody_reads_run_nothing_again)
{
    for (uint32_t i = 0; i < 8; i++) {
        static heard_room room;
        heard_open(&room, i + 3u, (heard_way){.kind = HEARD_UNREAD, .deltas = i % 2});
        heard_run(&room, 50);
        const uint32_t again = purr_session_status_of(room.s).client.again_ticks;
        uint8_t closed[HEARD_PLAYERS] = {0};
        for (uint32_t step = 50; step < 250; step++) {
            uint32_t late = 0;
            for (uint32_t p = 1; p < HEARD_PLAYERS; p++) {
                room.now[p][2] = (uint8_t)(step * (p + 1u));
                heard_play(&room, p, step + 2u, room.now[p]);
                if (i / 2 % 2) heard_tell(&room, p, step + 2u);
                if (i / 4 && !heard_roll(&room, 4)) late |= 1u << p; // It was told in vain
            }
            heard_tell_now(&room, step);
            heard_close_tick(&room, step, late, 0, false);
            for (uint32_t p = 1; p < HEARD_PLAYERS; p++) closed[p] = room.world.inputs[p][2];
            room.step = step;
            purr_session_update(room.s, heard_at(step));
            const heard_world *shown = purr_session_world(room.s);
            PURR_REQUIRE(shown->tick > step + 3u);
            for (uint32_t p = 1; p < HEARD_PLAYERS; p++) {
                PURR_CHECK(shown->inputs[p][2] == (i / 2 % 2 ? (uint8_t)(step * (p + 1u)) : closed[p]));
            }
        }
        PURR_CHECK(room.reports == room.closed && !room.wrong && !room.closes);
        PURR_CHECK(purr_session_status_of(room.s).client.again_ticks == again);
        purr_session_destroy(room.s);
    }
}

// Player `p`'s input of `tick` comes to the relay and is told at once
static void heard_news(heard_room *room, const uint32_t p, const uint32_t tick, const uint8_t input[HEARD_INPUT])
{
    heard_play(room, p, tick, input);
    PURR_CHECK(heard_tell(room, p, tick));
    heard_tell_now(room, room->step);
}

// A tick was predicted with an input that another then came for, and closed with none: it runs again without either, also
// where the two only differ in what no tick reads, or the tick closes in the very update the second comes in
PURR_TEST(early_inputs_replaced_and_then_not_had_run_again)
{
    for (uint32_t i = 0; i < 8; i++) {
        static heard_room room;
        heard_open(&room, i + 3u, (heard_way){.kind = i % 2 ? HEARD_UNREAD : HEARD_PLAIN});
        heard_run(&room, 50);
        const uint32_t tick = purr_session_status_of(room.s).client.predicted_tick - 1u;
        PURR_REQUIRE(tick > room.closed);
        heard_news(&room, 1, tick, (const uint8_t[HEARD_INPUT]){1, 0, 10});
        for (uint32_t step = 50; step <= tick; step++) {
            if (step + (i / 4 ? 0u : 1u) == tick) {
                PURR_CHECK(((const heard_world *)purr_session_world(room.s))->inputs[1][0] == 1);
                room.once[tick % HEARD_KEPT] = 0;
                room.step = step;
                heard_news(&room, 1, tick, (const uint8_t[HEARD_INPUT]){i / 2 % 2 ? 2 : 1, 0, 20});
            }
            for (uint32_t p = 1; p < HEARD_PLAYERS; p++) if (p != 1 || step != tick) heard_play(&room, p, step, room.now[p]);
            heard_close_tick(&room, step, step == tick ? 1u << 1 : 0u, 0, false);
            room.step = step;
            purr_session_update(room.s, heard_at(step));
        }
        heard_run(&room, 20);
        purr_session_destroy(room.s);
    }
}

// It shows at once, stays through the ticks after it, and the closed tick that has it runs nothing again
PURR_TEST(early_inputs_are_predicted_with_until_their_ticks_close)
{
    static heard_room room;
    heard_open(&room, 3, (heard_way){0});
    heard_run(&room, 50);
    PURR_REQUIRE(purr_session_status_of(room.s).client.predicted_tick > 52);
    const uint8_t input[HEARD_INPUT] = {1, 2, 3};
    heard_news(&room, 1, 51, input);
    purr_session_update(room.s, heard_at(49.5));
    const heard_world *current = purr_session_world(room.s);
    PURR_CHECK(!memcmp(current->inputs[1], input, HEARD_INPUT));
    const uint32_t again = purr_session_status_of(room.s).client.again_ticks;
    heard_run(&room, 1);
    memcpy(room.now[1], input, HEARD_INPUT);
    heard_run(&room, 5);
    PURR_CHECK(purr_session_status_of(room.s).client.again_ticks == again);
    purr_session_destroy(room.s);
}

// Whoever left does nothing more, and who comes in their place isn't them
PURR_TEST(early_inputs_of_who_left_go_with_them)
{
    static heard_room room;
    heard_open(&room, 3, (heard_way){0});
    heard_run(&room, 50);
    heard_news(&room, 1, 51, (const uint8_t[HEARD_INPUT]){1, 2, 3});
    purr_session_update(room.s, heard_at(49.5));
    const uint32_t ahead = purr_session_status_of(room.s).client.predicted_tick;
    PURR_REQUIRE(ahead > 52 && ((const heard_world *)purr_session_world(room.s))->inputs[1][2] == 3);
    for (uint32_t p = 2; p < HEARD_PLAYERS; p++) heard_play(&room, p, 50, room.now[p]);
    heard_close_tick(&room, room.step, 0, 2, false);
    purr_session_update(room.s, heard_at(50));
    PURR_CHECK(((const heard_world *)purr_session_world(room.s))->inputs[1][2] == 0);
    for (uint32_t p = 2; p < HEARD_PLAYERS; p++) heard_play(&room, p, 51, room.now[p]);
    heard_close_tick(&room, room.step, 0, 2, false);
    heard_news(&room, 1, 53, (const uint8_t[HEARD_INPUT]){2, 0, 5});
    purr_session_update(room.s, heard_at(51));
    PURR_CHECK(((const heard_world *)purr_session_world(room.s))->inputs[1][2] == 5);
    heard_run(&room, 10);
    purr_session_destroy(room.s);
}

// What the newest predicted tick should come to with the inputs that came, `came` a row of players a tick from the first
// that hasn't closed: worked out here from the relay's own world, and compared with what the machine has
enum { HEARD_NEWS = 40 };
static bool heard_as_told(const heard_room *room, uint8_t came[HEARD_NEWS][HEARD_PLAYERS][HEARD_INPUT + 1], const uint32_t guess)
{
    const heard_world *have = purr_session_world(room->s);
    heard_world w = room->world;
    while (w.tick < have->tick) {
        const uint32_t news = w.tick - room->closed;
        purr_player_set real = {.words = 1, .bits = {1}}, kept = real;
        for (uint32_t p = 1; p < HEARD_PLAYERS; p++) {
            for (uint32_t back = 0; back <= guess && back <= news; back++) {
                if (news - back < HEARD_NEWS && came[news - back][p][HEARD_INPUT]) kept.bits[0] |= 1ull << p;
            }
            if (news >= HEARD_NEWS || !came[news][p][HEARD_INPUT]) continue;
            real.bits[0] |= 1ull << p;
            memcpy(w.inputs[p], came[news][p], HEARD_INPUT);
        }
        if (room->game.predict_inputs) heard_predict(&w, &real);
        if (news >= guess) heard_let_go(&w, &kept);
        heard_sample(NULL, w.tick, w.inputs[0]);
        heard_tick(&w, NULL);
    }
    return have->tick > room->closed && w.mix == have->mix;
}

static void heard_noted(heard_room *room, uint8_t came[HEARD_NEWS][HEARD_PLAYERS][HEARD_INPUT + 1], const uint32_t p,
                        const uint32_t tick, const uint8_t input[HEARD_INPUT])
{
    heard_news(room, p, tick, input);
    memcpy(came[tick - room->closed][p], input, HEARD_INPUT);
    came[tick - room->closed][p][HEARD_INPUT] = 1;
}

// A guess lets a button go without a release for the tick to see: the real release has the same bytes, and is one
PURR_TEST(early_inputs_release_what_a_guess_had_let_go)
{
    static heard_room room;
    static uint8_t came[HEARD_NEWS][HEARD_PLAYERS][HEARD_INPUT + 1];
    memset(came, 0, sizeof came);
    heard_open(&room, 3, (heard_way){.predicts = true});
    room.now[1][0] = 1;
    heard_run(&room, 50);
    const uint32_t before = ((const heard_world *)purr_session_world(room.s))->releases;
    heard_noted(&room, came, 1, 50, (const uint8_t[HEARD_INPUT]){0});
    purr_session_update(room.s, heard_at(49.5));
    PURR_CHECK(((const heard_world *)purr_session_world(room.s))->releases == before + 1u);
    PURR_CHECK(heard_as_told(&room, came, 9));
    purr_session_destroy(room.s);
}

// Two others hold on, and each is guessed to for two ticks past their last input: the second of them longer than the first
PURR_TEST(early_inputs_let_each_player_go_by_their_own)
{
    static heard_room room;
    static uint8_t came[HEARD_NEWS][HEARD_PLAYERS][HEARD_INPUT + 1];
    memset(came, 0, sizeof came);
    heard_open(&room, 3, (heard_way){.guess = 2.0 / 60.0});
    const uint8_t held[HEARD_INPUT] = {1, 1, 1};
    memcpy(room.now[1], held, HEARD_INPUT);
    memcpy(room.now[2], held, HEARD_INPUT);
    heard_run(&room, 50);
    purr_session_update(room.s, heard_at(56)); // Seven ticks with nothing from the relay
    PURR_REQUIRE(purr_session_status_of(room.s).client.predicted_tick > 55);
    heard_noted(&room, came, 2, 51, held);
    purr_session_update(room.s, heard_at(57));
    PURR_CHECK(heard_as_told(&room, came, 2));
    heard_noted(&room, came, 2, 53, held);
    purr_session_update(room.s, heard_at(58));
    PURR_CHECK(heard_as_told(&room, came, 2));
    purr_session_destroy(room.s);
}

// Whatever comes in whatever order, what's predicted is what it would have been had it all been there
PURR_TEST(early_inputs_predict_the_same_in_any_order)
{
    for (uint32_t i = 0; i < 300; i++) {
        static heard_room room;
        static uint8_t came[HEARD_NEWS][HEARD_PLAYERS][HEARD_INPUT + 1];
        memset(came, 0, sizeof came);
        const uint32_t guess = 1u + i % 9u;
        heard_open(&room, i * 31u + 7u, (heard_way){.guess = guess / 60.0, .predicts = i % 2});
        for (uint32_t p = 1; p < HEARD_PLAYERS; p++) {
            for (uint32_t b = 0; b < HEARD_INPUT; b++) room.now[p][b] = (uint8_t)heard_roll(&room, 2);
        }
        heard_run(&room, 50);
        for (uint32_t step = 1; step < 12; step++) {
            for (uint32_t n = heard_roll(&room, 4); n; n--) {
                const uint32_t p = 1u + heard_roll(&room, HEARD_PLAYERS - 1), news = heard_roll(&room, 16);
                if (came[news][p][HEARD_INPUT]) continue;
                uint8_t input[HEARD_INPUT];
                for (uint32_t b = 0; b < HEARD_INPUT; b++) input[b] = heard_roll(&room, 3) ? room.now[p][b] : (uint8_t)heard_roll(&room, 2);
                heard_noted(&room, came, p, 50 + news, input);
            }
            purr_session_update(room.s, heard_at(49 + step));
            const bool same = heard_as_told(&room, came, guess);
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

// Those that come one by one, the last tick first, in frames far shorter than a tick: they run ticks again once a tick
PURR_TEST(early_inputs_run_ticks_again_once_a_tick)
{
    static heard_room room;
    heard_open(&room, 3, (heard_way){0});
    heard_run(&room, 50);
    purr_session_update(room.s, heard_at(56));
    const uint32_t ahead = purr_session_status_of(room.s).client.predicted_tick, again = purr_session_status_of(room.s).client.again_ticks;
    PURR_REQUIRE(ahead > 54);
    uint32_t runs = 0, last = again;
    for (uint32_t n = 0; n < ahead - 50; n++) {
        heard_news(&room, 1, ahead - 1u - n, (const uint8_t[HEARD_INPUT]){1, (uint8_t)n, 7});
        purr_session_update(room.s, heard_at(56 + (n + 1u) / 100.0));
        const uint32_t now = purr_session_status_of(room.s).client.again_ticks;
        runs += now != last;
        last = now;
    }
    PURR_CHECK(runs == 1);
    purr_session_update(room.s, heard_at(57.5)); // What waited goes in the next
    PURR_CHECK(purr_session_status_of(room.s).client.again_ticks > last);
    PURR_CHECK(((const heard_world *)purr_session_world(room.s))->inputs[1][2] == 7);
    purr_session_destroy(room.s);
}

// Where running ticks again costs a machine its whole budget they do every third tick, whatever they run again for: inputs
// told early, guesses that let go, and closed ticks that came out otherwise are spaced as one, so none adds input delay
PURR_TEST(early_inputs_share_a_slow_machines_pace)
{
    heard_clock_step = 1500000u;
    for (uint32_t told = 0; told <= 100; told += 25) {
        const heard_played played = heard_match(5 + told, (heard_way){.told = told, .slow = true});
        PURR_CHECK(!played.wrong);
        PURR_CHECK(played.runs > HEARD_STEPS / 10 && played.close == 0);
        PURR_CHECK(played.delay == 0);
    }
    heard_clock_step = 700000u;
}

// The tick an input came for closes before its ticks ran again: they run once for it, and the frames after have nothing to do
PURR_TEST(early_inputs_of_a_tick_that_closed_meanwhile_run_once)
{
    for (uint32_t right = 0; right < 2; right++) {
        static heard_room room;
        heard_open(&room, 3, (heard_way){0});
        heard_run(&room, 50);
        purr_session_update(room.s, heard_at(54));
        PURR_REQUIRE(purr_session_status_of(room.s).client.predicted_tick > 54);
        heard_news(&room, 1, 50, (const uint8_t[HEARD_INPUT]){1, 2, 3});
        if (!right) heard_play(&room, 1, 50, room.now[1]); // Another in its place, which only the tick has
        for (uint32_t p = 2; p < HEARD_PLAYERS; p++) heard_play(&room, p, 50, room.now[p]);
        heard_close_tick(&room, room.step, 0, 0, false);
        purr_session_update(room.s, heard_at(55));
        PURR_CHECK(room.reports == 51 && !room.wrong);
        PURR_CHECK(((const heard_world *)purr_session_world(room.s))->inputs[1][2] == (right ? 3 : 0));
        const uint32_t again = purr_session_status_of(room.s).client.again_ticks;
        for (uint32_t step = 56; step < 63; step++) purr_session_update(room.s, heard_at(step));
        PURR_CHECK(purr_session_status_of(room.s).client.again_ticks == again);
        purr_session_destroy(room.s);
    }
}

// Between the tick that ends the match and going offline, no tick is left to predict
PURR_TEST(early_inputs_end_with_the_match)
{
    static heard_room room;
    heard_open(&room, 3, (heard_way){.ends = true});
    heard_run(&room, 59);
    heard_news(&room, 1, 61, (const uint8_t[HEARD_INPUT]){1});
    heard_run(&room, 1);
    PURR_CHECK(purr_session_status_of(room.s).client.state == PURR_SESSION_CONNECTED);
    heard_news(&room, 1, 62, (const uint8_t[HEARD_INPUT]){1});
    purr_session_update(room.s, heard_at(61));
    PURR_CHECK(purr_session_status_of(room.s).client.state == PURR_SESSION_OFFLINE);
    purr_session_destroy(room.s);
}

// This machine says which of its own inputs the others guess right by its last one: movement goes into one tick, so one
// with some is never guessed
PURR_TEST(early_inputs_say_which_the_others_guess)
{
    static heard_room room;
    const struct { heard_way way; uint32_t guessed, whole; } cases[] = {
        {{0}, 178, 25},                    // One in eleven changes a byte, and one in 29 another
        {{.deltas = true}, 178, 25},       // ...and however they're said
        {{.kind = HEARD_MOVING}, 0, 200},  // It moves in two ticks of three, and the third stops it
        {{.predicts = true}, 0, 200},      // The game guesses its own way
        {{.forms = 1}, 0, 200},            // Nobody hears them early
    };
    for (uint32_t i = 0; i < sizeof cases / sizeof *cases; i++) {
        heard_open(&room, 3, cases[i].way);
        heard_run(&room, 200);
        PURR_CHECK(room.guessed + room.whole >= 200 && room.guessed + room.whole < 220);
        PURR_CHECK(cases[i].guessed ? room.guessed >= cases[i].guessed - 10 && room.guessed < cases[i].guessed + 20 : !room.guessed);
        PURR_CHECK(room.whole + 10 >= cases[i].whole);
        purr_session_destroy(room.s);
    }
}

// The room's next tick, in which player `says` says `said`. With `ahead` the others' inputs come before this machine
// predicts their ticks at all
static void heard_step(heard_room *room, const uint32_t says, const uint8_t *said, const uint32_t size, const bool ahead)
{
    const uint32_t t = room->closed;
    if (size) memcpy(room->said, said, size);
    room->says = says;
    room->said_size = size;
    for (uint32_t p = 1; p < HEARD_PLAYERS; p++) {
        if (ahead) heard_play(room, p, t + 30u, room->now[p]);
        if (room->raw[p][t % HEARD_KEPT].tick != t) heard_play(room, p, t, room->now[p]);
        if (ahead) heard_tell(room, p, t + 30u);
    }
    heard_tell_now(room, t);
    heard_close_tick(room, t, 0, 0, false);
    room->step = t;
    purr_session_update(room->s, heard_at(t));
}

// As a room changes build, what's held for a player is what their input came to in the world. One sent after that says
// the same bytes isn't given to the world again, but one that came ahead was, through a Sanitize that makes another of it.
PURR_TEST(early_inputs_come_to_the_same_after_the_room_changed_build)
{
    static const uint8_t next_build[32] = {0x52, 0x78, [31] = 0xA5};
    static heard_room rooms[2];
    for (uint32_t ahead = 0; ahead < 2; ahead++) {
        heard_room *room = &rooms[ahead];
        heard_open(room, 3, (heard_way){.kind = HEARD_DOUBLING});
        for (uint32_t p = 1; p < HEARD_PLAYERS; p++) room->now[p][1] = 1;
        heard_run(room, 50);
        uint8_t said[34] = {0xff, 0xfe}; // Which build each has ready...
        memcpy(said + 2, next_build, sizeof next_build);
        for (uint32_t p = 0; p < HEARD_PLAYERS; p++) heard_step(room, p, said, sizeof said, ahead);
        purr_game next = room->game;
        next.simulation = next_build;
        PURR_REQUIRE(purr_session_rebuild(room->s, &next));
        purr_session_set_game(room->s, &next);
        for (uint32_t p = 0; p < HEARD_PLAYERS; p++) { // ...and from which tick on their inputs are its
            const uint8_t from[6] = {0xff, 0xfd, (uint8_t)room->closed};
            room->now[p][1] = 2; // What the world has, of a 1
            heard_step(room, p, from, sizeof from, ahead);
        }
        for (uint32_t i = 0; i < 100; i++) heard_step(room, 0, NULL, 0, ahead);
        PURR_CHECK(room->reports == room->closed && !room->closes);
        purr_session_destroy(room->s);
    }
    PURR_CHECK(rooms[0].reports == rooms[1].reports);
}

// A build with earlyInputs off can't go into a room that shows inputs early: its players couldn't come back to it. One
// that turns it on goes into any, and out again of a room that shows none
PURR_TEST(early_inputs_turned_off_wait_for_the_next_room)
{
    static const uint8_t next_build[32] = {0x52, 0x79, [31] = 0xA5};
    static heard_room room;
    for (uint32_t shows = 0; shows < 2; shows++) {
        for (uint32_t another = 0; another < 2; another++) { // Of the simulation that runs, or of one that everyone has ready
            heard_open(&room, 3, (heard_way){.forms = shows ? 3 : 1});
            heard_run(&room, 50);
            purr_game off = room.game;
            off.early_inputs = false;
            if (another) off.simulation = next_build;
            uint8_t said[34] = {0xff, 0xfe}; // Which build each has ready
            memcpy(said + 2, purr_game_simulation(&off), 32);
            for (uint32_t p = 0; p < HEARD_PLAYERS && another; p++) heard_step(&room, p, said, sizeof said, false);
            PURR_CHECK(purr_session_rebuild(room.s, &off) == !shows);
            const char *why = purr_session_rebuild_refusal(room.s, &off);
            PURR_CHECK(shows ? why && strstr(why, "Early Inputs") : !why);
            PURR_CHECK(!purr_session_rebuild_refusal(room.s, &heard_game));
            PURR_CHECK(purr_session_status_of(room.s).client.state == PURR_SESSION_CONNECTED);
            purr_session_destroy(room.s);
        }
    }
}

// A room shows inputs early or it doesn't, for everyone in it
PURR_TEST(early_inputs_are_the_rooms_for_every_player)
{
    static heard_room room;
    heard_open(&room, 3, (heard_way){.forms = 1}); // An older relay, or the opener's game has them off
    heard_run(&room, 20);
    heard_news(&room, 1, 21, (const uint8_t[HEARD_INPUT]){1});
    purr_session_update(room.s, heard_at(19.5));
    PURR_CHECK(purr_session_status_of(room.s).client.reason == PURR_DISCONNECT_FAILED);
    purr_session_destroy(room.s);

    purr_game off = heard_game;
    off.early_inputs = false;
    static heard_room other;
    other = (heard_room){.game = off};
    other.s = purr_session_create(&(purr_session_desc){.game = &other.game, .sample = heard_sample, .user = &other});
    purr_session_join_consensus(other.s, (purr_transport){.self = &other, .send = heard_send, .receive = heard_receive,
                                                          .close = heard_close}, purr_loopback_address(1), NULL, 0);
    purr_session_update(other.s, 0);
    purr_writer w = heard_message_to(&other, 0);
    purr_write_bytes(&w, (const uint8_t[]){0x80, 3, HEARD_PLAYERS, 0}, 4);
    purr_write_u32(&w, 87), purr_write_u32(&w, HEARD_LIMIT), purr_write_u32(&w, 60), purr_write_u32(&w, 0);
    purr_write_bytes(&w, (const uint8_t[32]){0}, 32);
    purr_write_u32(&w, 0), purr_write_u8(&w, 64), purr_write_u8(&w, 3);
    heard_sent(&other, &w);
    purr_session_update(other.s, 0.1);
    const purr_client_status status = purr_session_status_of(other.s).client;
    PURR_CHECK(status.reason == PURR_DISCONNECT_FAILED && strstr(status.message, "earlyInputs"));
    purr_session_destroy(other.s);
}

// What no relay says ends the match rather than leaving this machine with another one than the rest
PURR_TEST(early_inputs_a_relay_cannot_have_said_are_refused)
{
    static const struct { uint8_t bytes[12]; uint32_t size; } wrong[] = {
        {{0x93}, 1},                               // Nothing
        {{0x93, 1, 0}, 3},                         // A tick with none
        {{0x93, 64, 0}, 3},                        // ...or a mask of nobody
        {{0x93, 1, 1, 9, 3, 1, 1, 1}, 8},          // A seat the room hasn't
        {{0x93, 1, 1, 1, 0}, 5},                   // No bytes
        {{0x93, 1, 1, 1, 3, 1, 1}, 7},             // Fewer than it says
        {{0x93, 129, 1}, 3},                       // None to the end
        {{0x93, 193, 1, 1}, 4},                    // Two forms at once
        {{0x92, 40, 20, 16, 0, 0}, 6},             // A tick that leaves out nobody's
        {{0x92, 40, 20, 16, 2, 3, 0, 0, 0}, 9},    // ...or one that wasn't told
        {{0x92, 40, 20, 64, 0}, 5},                // Flags there are none of
        {{0x92, 40, 20, 32 | 2, 15}, 5},           // Early inputs that aren't there
        {{0x92, 40, 20, 2, 15, 1, 1, 1, 1, 1}, 10} // Those it doesn't speak of
    };
    for (uint32_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
        static heard_room room;
        heard_open(&room, 3, (heard_way){0});
        heard_run(&room, 20);
        purr_writer w = heard_message_to(&room, room.step);
        purr_write_bytes(&w, wrong[i].bytes, wrong[i].size);
        heard_sent(&room, &w);
        purr_session_update(room.s, heard_at(19.5));
        const purr_client_status status = purr_session_status_of(room.s).client;
        PURR_CHECK(status.reason == PURR_DISCONNECT_FAILED);
        if (status.reason != PURR_DISCONNECT_FAILED) printf("    message %u\n", i);
        purr_session_destroy(room.s);
    }
}
