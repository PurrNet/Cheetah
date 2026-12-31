#pragma once

// The small game that the tests of early inputs play (test_session_early.c in a Consensus room, test_session_early_host.c
// on a server): a world that has every input of every tick so far in it, so that one given to the wrong tick shows.

#include <stdlib.h>
#include <string.h>

#include "purr/net.h"
#include "purr/session.h"

enum { HEARD_PLAYERS = 4, HEARD_INPUT = 3 };

typedef struct heard_world {
    uint32_t tick, active;
    uint8_t inputs[HEARD_PLAYERS][HEARD_INPUT], before[HEARD_PLAYERS][HEARD_INPUT]; // Of this tick, and of the last
    uint32_t releases;                                                              // How often a first byte went to 0
    uint64_t mix; // Of every input of every tick so far
    uint32_t seated[HEARD_PLAYERS]; // How many had each seat, up to who has it
    uint32_t given;                 // Whose input came for the next tick (heard_tick_moving)
    uint8_t server[HEARD_INPUT];    // The server's own, where the game has one
} heard_world;

static inline void heard_start(void *world, float dt, const void *start, uint32_t seed)
{
    (void)dt, (void)start;
    *(heard_world *)world = (heard_world){.mix = seed};
}

static inline void heard_tick(void *world, const purr_jobs *jobs)
{
    (void)jobs;
    heard_world *w = world;
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        for (uint32_t i = 0; i < HEARD_INPUT; i++) w->mix = (w->mix ^ w->inputs[p][i]) * 1099511628211ull;
        w->releases += w->before[p][0] && !w->inputs[p][0];
    }
    w->mix = (w->mix ^ w->releases) * 1099511628211ull;
    memcpy(w->before, w->inputs, sizeof w->before);
    for (uint32_t i = 0; i < HEARD_INPUT; i++) w->mix = (w->mix ^ w->server[i]) * 1099511628211ull;
    w->mix = (w->mix ^ w->active) * 1099511628211ull;
    w->tick++;
}

static inline void heard_copy(void *to, const void *from) { *(heard_world *)to = *(const heard_world *)from; }
static inline uint64_t heard_hash(const void *world) { return ((const heard_world *)world)->mix; }

static inline void heard_joined(void *world, purr_player_id p)
{
    ((heard_world *)world)->active |= 1u << purr_player_index(p);
    ((heard_world *)world)->seated[purr_player_index(p)]++;
}

static inline void heard_left(void *world, purr_player_id player)
{
    heard_world *w = world;
    const int32_t p = purr_player_index(player);
    w->active &= ~(1u << p);
    memset(w->inputs[p], 0, HEARD_INPUT);
    memset(w->before[p], 0, HEARD_INPUT);
}

static inline void heard_set(void *world, purr_player_id player, const void *input)
{
    memcpy(((heard_world *)world)->inputs[purr_player_index(player)], input, HEARD_INPUT);
}

static inline void heard_set_server(void *world, const void *input)
{
    memcpy(((heard_world *)world)->server, input, HEARD_INPUT);
    ((heard_world *)world)->given |= 1u << HEARD_PLAYERS;
}

// A game whose last byte is movement, which goes into one tick (purr_game.spend_input), and whose Sanitize changes
// another byte by it
static inline bool heard_spend(void *input)
{
    uint8_t *in = input;
    const bool moved = in[2] != 0;
    in[2] = 0;
    return !moved;
}

static inline void heard_owe(const void *missed, void *input)
{
    ((uint8_t *)input)[2] = (uint8_t)(((uint8_t *)input)[2] + ((const uint8_t *)missed)[2]);
}

static inline void heard_set_moving(void *world, purr_player_id player, const void *input)
{
    heard_world *w = world;
    heard_set(world, player, input);
    uint8_t *in = w->inputs[purr_player_index(player)];
    if (in[2]) in[1] = 7;
    w->given |= 1u << purr_player_index(player);
}

static inline void heard_sanitize_moving(void *input)
{
    if (((uint8_t *)input)[2]) ((uint8_t *)input)[1] = 7;
}

// ...or whose Sanitize moves who said they don't
static inline void heard_set_stepping(void *world, purr_player_id player, const void *input)
{
    heard_world *w = world;
    heard_set(world, player, input);
    uint8_t *in = w->inputs[purr_player_index(player)];
    if (in[1] == 1) in[2] = 1;
    w->given |= 1u << purr_player_index(player);
}

static inline void heard_sanitize_stepping(void *input)
{
    if (((uint8_t *)input)[1] == 1) ((uint8_t *)input)[2] = 1;
}

// A Sanitize that makes another input of its own
static inline void heard_set_doubling(void *world, purr_player_id player, const void *input)
{
    heard_set(world, player, input);
    ((heard_world *)world)->inputs[purr_player_index(player)][1] *= 2;
}

static inline void heard_sanitize_doubling(void *input) { ((uint8_t *)input)[1] *= 2; }

static inline void heard_tick_moving(void *world, const purr_jobs *jobs)
{
    heard_world *w = world;
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        if (!(w->given >> p & 1u)) heard_spend(w->inputs[p]);
    }
    if (!(w->given >> HEARD_PLAYERS & 1u)) heard_spend(w->server);
    w->given = 0;
    heard_tick(world, jobs);
}

// ...or one whose last byte no tick reads, as nobody's match reads the camera an input carries: the world only has it
static inline void heard_tick_unread(void *world, const purr_jobs *jobs)
{
    heard_world *w = world;
    uint8_t unread[HEARD_PLAYERS + 1];
    for (uint32_t p = 0; p <= HEARD_PLAYERS; p++) {
        uint8_t *in = p < HEARD_PLAYERS ? w->inputs[p] : w->server;
        unread[p] = in[2];
        in[2] = 0;
    }
    heard_tick(world, jobs);
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) w->inputs[p][2] = w->before[p][2] = unread[p];
    w->server[2] = unread[HEARD_PLAYERS];
}

static inline uint64_t heard_hash_unread(const void *world)
{
    const heard_world *w = world;
    uint64_t h = w->mix;
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) h = ((h ^ w->inputs[p][2]) * 1099511628211ull ^ w->before[p][2]) * 1099511628211ull;
    return (h ^ w->server[2]) * 1099511628211ull;
}

static inline void heard_give_unread(void *world, uint32_t slot, const void *input)
{
    heard_world *w = world;
    const uint8_t unread = ((const uint8_t *)input)[2];
    if (slot < HEARD_PLAYERS) w->inputs[slot][2] = w->before[slot][2] = unread;
    else w->server[2] = unread;
}

static inline void heard_get(const void *world, uint32_t slot, void *input)
{
    memset(input, 0, HEARD_INPUT);
    const heard_world *w = world;
    if (slot <= HEARD_PLAYERS) memcpy(input, slot < HEARD_PLAYERS ? w->inputs[slot] : w->server, HEARD_INPUT);
}

static inline bool heard_read(const uint8_t *bytes, uint32_t n, void *input)
{
    if (n != HEARD_INPUT || bytes[0] > 200) return false;
    memcpy(input, bytes, n);
    return true;
}

static inline uint32_t heard_write(const void *input, uint8_t *out, uint32_t capacity)
{
    if (capacity < HEARD_INPUT) return 0;
    memcpy(out, input, HEARD_INPUT);
    return HEARD_INPUT;
}

static inline uint32_t heard_write_delta(const void *input, const void *previous, uint8_t *out, uint32_t capacity)
{
    const uint8_t *now = input, *was = previous;
    uint32_t at = 0;
    while (at < HEARD_INPUT && now[at] == was[at]) at++;
    if (at == HEARD_INPUT || capacity < 2 || memcmp(now + at + 1, was + at + 1, HEARD_INPUT - at - 1u) != 0) return 0;
    out[0] = (uint8_t)at;
    out[1] = now[at];
    return 2;
}

static inline bool heard_read_delta(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    if (size != 2 || data[0] >= HEARD_INPUT) return false;
    memcpy(input, previous, HEARD_INPUT);
    ((uint8_t *)input)[data[0]] = data[1];
    return ((uint8_t *)input)[0] <= 200;
}

// The same of any number of bytes, as a server needs
static inline uint32_t heard_write_changes(const void *input, const void *previous, uint8_t *out, uint32_t capacity)
{
    const uint8_t *now = input, *was = previous;
    uint32_t size = 1;
    if (capacity < HEARD_INPUT + 1u) return 0;
    out[0] = 0;
    for (uint32_t i = 0; i < HEARD_INPUT; i++) {
        if (now[i] == was[i]) continue;
        out[0] |= (uint8_t)(1u << i);
        out[size++] = now[i];
    }
    return size;
}

static inline bool heard_read_changes(const uint8_t *data, uint32_t size, const void *previous, void *input)
{
    uint32_t at = 1;
    memcpy(input, previous, HEARD_INPUT);
    for (uint32_t i = 0; size && i < HEARD_INPUT; i++) {
        if (!(data[0] >> i & 1u)) continue;
        if (at == size) return false;
        ((uint8_t *)input)[i] = data[at++];
    }
    return size && at == size && ((uint8_t *)input)[0] <= 200;
}

static inline void heard_write_bits(const void *input, const void *previous, purr_bits *b)
{
    for (uint32_t i = 0; i < HEARD_INPUT; i++) {
        const uint8_t now = ((const uint8_t *)input)[i];
        purr_bits_put_bool(b, now != ((const uint8_t *)previous)[i]);
        for (uint32_t k = 0; now != ((const uint8_t *)previous)[i] && k < 8; k++) purr_bits_put_bool(b, now >> k & 1u);
    }
}

static inline void heard_read_bits(purr_bits *b, const void *previous, void *input)
{
    uint8_t *to = input;
    memcpy(to, previous, HEARD_INPUT);
    for (uint32_t i = 0; i < HEARD_INPUT; i++) {
        if (!purr_bits_get_bool(b)) continue;
        to[i] = 0;
        for (uint32_t k = 0; k < 8; k++) to[i] |= (uint8_t)(purr_bits_get_bool(b) << k);
    }
}

// Everyone's input but `keep`'s goes back to nothing held, with no release for the tick to see
static inline bool heard_let_go(void *world, const purr_player_set *keep)
{
    static const uint8_t none[HEARD_INPUT];
    heard_world *w = world;
    bool any = false;
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        if (purr_players_has(keep, p) || !memcmp(w->inputs[p], none, HEARD_INPUT)) continue;
        memset(w->inputs[p], 0, HEARD_INPUT);
        memset(w->before[p], 0, HEARD_INPUT);
        any = true;
    }
    return any;
}

// The first byte alone isn't guessed to stay as it was, as with [DontExtrapolate]
static inline bool heard_predict(void *world, const purr_player_set *keep)
{
    heard_world *w = world;
    bool any = false;
    for (uint32_t p = 0; p < HEARD_PLAYERS; p++) {
        if (purr_players_has(keep, p) || !w->inputs[p][0]) continue;
        w->inputs[p][0] = 0;
        memcpy(w->before[p], w->inputs[p], HEARD_INPUT);
        any = true;
    }
    return any;
}

static inline uint32_t heard_pack(const void *world, uint8_t *out, uint32_t capacity)
{
    if (out && capacity >= sizeof(heard_world)) memcpy(out, world, sizeof(heard_world));
    return sizeof(heard_world);
}

static inline bool heard_unpack(void *world, const uint8_t *bytes, uint32_t size)
{
    if (size != sizeof(heard_world)) return false;
    memcpy(world, bytes, size);
    return true;
}

static inline uint8_t *heard_pack_delta(const void *world, const void *base, const uint8_t *need, uint32_t need_size,
                                        bool assets, uint32_t *size)
{
    (void)base, (void)need, (void)need_size, (void)assets;
    uint8_t *bytes = malloc(sizeof(heard_world));
    if (bytes) memcpy(bytes, world, sizeof(heard_world));
    *size = sizeof(heard_world);
    return bytes;
}

static inline bool heard_unpack_delta(void *world, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    return heard_unpack(world, bytes, size);
}

static inline bool heard_ended(const void *world) { return ((const heard_world *)world)->tick >= 60; }

static const uint8_t heard_build[32] = {0x51, 0x77, [31] = 0xA4};
static const purr_game heard_game = {
    .simulation = heard_build, .pure_start = true, .max_players = HEARD_PLAYERS, .tick_rate = 60,
    .world_size = sizeof(heard_world), .start = heard_start, .tick = heard_tick, .hash_world = heard_hash,
    .copy_world = heard_copy, .player_joined = heard_joined, .player_left = heard_left, .input_size = HEARD_INPUT,
    .max_input_bytes = HEARD_INPUT, .set_input = heard_set, .read_input = heard_read, .write_input = heard_write,
    .world_input = heard_get, .let_go_inputs = heard_let_go, .early_inputs = true,
    .pack_world = heard_pack, .unpack_world = heard_unpack,
    .pack_delta = heard_pack_delta, .unpack_delta = heard_unpack_delta,
};
