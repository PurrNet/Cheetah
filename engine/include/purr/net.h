#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "purr/nan.h"

// What sessions (purr/session.h) send datagrams with: addresses, transports,
// an in-process loopback network, and writing and reading bytes and bits.
//
// Real networks come from the platform layer (purr_platform_udp_open); this
// file never touches the operating system.

#define PURR_NET_MTU 1200u // The largest datagram sessions send, on a network that carries any
// The least a network may say is the largest it carries (purr_transport.datagram): a session's datagrams that
// can't be made shorter (a CLIENT's own part, a goodbye and its message) fit it
#define PURR_NET_MTU_LEAST 800u

typedef enum purr_address_kind {
    PURR_ADDRESS_NONE,
    PURR_ADDRESS_LOOPBACK, // An endpoint of a purr_loopback network: `host` is its number
    PURR_ADDRESS_IPV4,     // `host` in host byte order
    // A player in a room (purr_platform_room_host): `port` is its number there,
    // 0 for the room's host. To the players who join, `host` is also the room's
    // code, packed (PURR_ROOM_CODE_BIT and 5 bits a character), so each room's
    // host is a server of its own.
    PURR_ADDRESS_ROOM,
    // A machine on a game's own network (purr/network.h): `host` and `port`
    // are that network's to give a meaning.
    PURR_ADDRESS_NETWORK,
} purr_address_kind;

#define PURR_ROOM_CODE_BIT 0x80000000u
// A room's code: 6 of these characters, which leave out look-alikes (0 and O,
// 1 and I).
#define PURR_ROOM_CODE_LETTERS "23456789ABCDEFGHJKLMNPQRSTUVWXYZ"
#define PURR_ROOM_CODE_LENGTH 6
// A room's key, as many characters at most: what lets the players of its match
// meet there again when its host goes (see purr_session_set_room).
#define PURR_ROOM_KEY_LENGTH 32

typedef struct purr_address {
    uint32_t kind;
    uint32_t host;
    uint16_t port;
} purr_address;

bool purr_address_equal(purr_address a, purr_address b);

// "192.168.1.5" or "192.168.1.5:7777". Names like "localhost" need the platform
// layer (purr_platform_resolve).
bool purr_address_parse(const char *text, uint16_t default_port, purr_address *out);

// Writes "192.168.1.5:7777", "loopback 2", "room K7QF2M, player 0" or
// "network 3:0" into `out`.
void purr_address_format(purr_address a, char *out, size_t size);

// Seconds of the time since the last update that nobody could be heard in: this machine stood still (a level loading, a
// page locked while it compiles shaders, a debugger's break, a computer asleep), and what arrived meanwhile may be handed
// over only after this update, as a browser does. It isn't the other side's silence, so whatever waits to hear from
// someone waits that much longer. One update counts a second at most.
static inline double purr_stood_still(const double before, const double now)
{
    return now - before > 1.0 ? now - before - 1.0 : 0.0;
}

// Carries datagrams, unreliably: they can be lost, duplicated or come out of
// order, and sessions make up for all of it.
typedef struct purr_transport {
    void *self;
    void (*send)(void *self, purr_address to, const void *data, uint32_t size);
    // The next datagram that arrived, copied into `data`: its size, or 0 when
    // there's none. Longer ones are dropped.
    uint32_t (*receive)(void *self, purr_address *from, void *data, uint32_t capacity);
    void (*close)(void *self);
    // The match on it ended for good, just before it closes: no one is to
    // take it over (host migration), as a room's relay then makes sure.
    // NULL where that means nothing.
    void (*end)(void *self);
    // The transport's own clock, in seconds from whenever, and when the
    // datagram `receive` last gave arrived by it: some time before the frame
    // that read it. A session's ping is the network's round trip, measured
    // between the two, so it counts no wait for a frame. Both NULL where a
    // transport can't say when datagrams arrive: a ping there counts from
    // when they're read.
    double (*clock)(void *self);
    double (*arrived)(void *self);
    // The largest datagram it carries, in bytes: 0 where it carries PURR_NET_MTU, which is the most a session
    // sends on any. A session hands `send` nothing longer, and sizes what it sends in parts (a world's chunks, a
    // tick's pieces, a big command's) by the lesser of its two ends', which a client says as it joins and the
    // server answers. Under PURR_NET_MTU_LEAST no match goes: purr_network_match_host and _join refuse it.
    uint32_t datagram;
    // On a host: what this network calls the player whose datagrams come from `peer` (a connection's or a lobby
    // member's number in the program that carries it), which the match tells every machine before that player's
    // join where the game keeps it (purr_game.player_numbered). 0: nothing. NULL where a network has none.
    uint32_t (*number)(void *self, purr_address peer);
    // The network watches its own connections and says when one is lost: purr_session_lost for a player of a match this
    // machine hosts, purr_session_host_lost or purr_session_fail for the host it joined. A session then drops nobody in
    // the match for their silence, however long: the network's own timeout decides. (Joining still has a limit, as a
    // connection that lives says nothing of a match at its other end.) False where datagrams simply stop coming.
    bool says_lost;
    // Whether this machine's own connection on the way to `to` brings everything now, once and in order, as a WebSocket
    // does. Each end tells the other, and where both ends' do a session sends everything once, and again only what
    // turns out missing, as after a connection that was lost and made again. What keeps lost datagrams from costing
    // time would only wait in line there, before what's new. NULL where datagrams can be lost.
    bool (*reliable)(void *self, purr_address to);
    // What was sent so far goes out now, not with the rest of the frame's: a machine whose ticks take long sends its
    // inputs before it runs them. NULL where nothing waits for the frame's end.
    void (*flush)(void *self);
} purr_transport;

static inline bool purr_transport_reliable(const purr_transport *t, const purr_address to)
{
    return t->reliable && t->reliable(t->self, to);
}

// The largest datagram `t` carries (purr_transport.datagram): PURR_NET_MTU where it says none, and never more.
static inline uint32_t purr_transport_datagram(const purr_transport *t)
{
    return t->datagram && t->datagram < PURR_NET_MTU ? t->datagram : PURR_NET_MTU;
}

// The most of a datagram that comes before a player's inputs in it, while the player's machine plays the match: the
// rest is the room an input has. (session.c counts a CLIENT's own part, and holds its count to this number.)
#define PURR_CLIENT_BEFORE_INPUTS 169u

// The longest input, packed (purr_game.max_input_bytes), that a player sends on a network whose datagrams are
// `datagram` bytes (purr_transport_datagram's): 1,029 at PURR_NET_MTU, 852 where a network carries 1,023 and 629 at
// PURR_NET_MTU_LEAST. An input goes whole in one datagram, its size before it, and nothing sends it in parts: a
// longer one would never be sent, and its player's input would do nothing for the whole match with nothing said.
// So a game whose input can pack to more than PURR_NET_MTU has room for isn't built (purrc says the number), and no
// match is opened or joined on a network too small for its game's input (purr_server_create, purr_client_create,
// purr_session_open and purr_session_join refuse, in words: purr_session_input_fits). The room is a playing
// machine's: one that is saying what its world lacks (from a world's hashes until the world's first chunk, as it
// joins or is sent the world again) has up to 522 bytes less for that while, and an input over what is left waits
// for the chunk.
static inline uint32_t purr_input_room(const uint32_t datagram)
{
    if (datagram <= PURR_CLIENT_BEFORE_INPUTS + 1u) return 0;
    const uint32_t room = datagram - PURR_CLIENT_BEFORE_INPUTS; // An input and its size, a varint
    return room - 1u < 128u ? room - 1u : room - 2u;
}

// ---------------------------------------------------------------------------
// Loopback: endpoints in one process that send each other datagrams, for
// single-player (a server and its player on one machine) and for tests, which
// can make it as bad as a real network.

typedef struct purr_net_conditions {
    double latency; // Seconds each way
    double jitter;  // Up to this many seconds more, at random, so datagrams come out of order
    double loss;    // The share of datagrams lost, 0 to 1
} purr_net_conditions;

typedef struct purr_loopback purr_loopback;

// `seed` decides which datagrams are lost and late, so tests repeat exactly.
purr_loopback *purr_loopback_create(uint64_t seed);
void purr_loopback_destroy(purr_loopback *net);
// Datagrams arrive once the network's time reaches theirs. Its owner sets it.
void purr_loopback_set_time(purr_loopback *net, double now);
void purr_loopback_set_conditions(purr_loopback *net, purr_net_conditions conditions);
// Endpoint `number` (1 and up), at address {PURR_ADDRESS_LOOPBACK, number}.
// Closing it drops what's on its way to it.
purr_transport purr_loopback_endpoint(purr_loopback *net, uint32_t number);
purr_address purr_loopback_address(uint32_t number);

// A transport that carries `inner`'s datagrams as `conditions` say, both ways,
// as a loopback network would: the machine that uses it plays as if it were
// that much further from every other (purr run's --latency, --jitter and
// --loss). What it sends goes on to `inner` once its delay passed, and what
// `inner` brings is read once its delay did. The time is `inner`'s clock, or
// `clock`'s where it has none, in seconds, and datagrams move on only when the
// transport is used, as a session does every frame. `seed` decides which are
// lost and late. Closing it closes `inner`, and lets what was on its way out
// go at once. False, with nothing made, where there's no memory.
bool purr_net_conditioned(purr_transport inner, purr_net_conditions conditions, uint64_t seed,
                          double (*clock)(void *context), void *context, purr_transport *out);

// ---------------------------------------------------------------------------
// Bytes, little-endian. A writer that runs out of room sets `overflow` and
// writes nothing more, unless it `grows`: then it makes more room as it needs
// (realloc, starting from NULL is fine), and its owner frees `data`. A reader
// that runs past the end sets `failed` and reads zeros.

typedef struct purr_writer {
    uint8_t *data;
    uint32_t capacity;
    uint32_t size;
    bool overflow;
    bool grows;
} purr_writer;

typedef struct purr_reader {
    const uint8_t *data;
    uint32_t size;
    uint32_t at;
    bool failed;
} purr_reader;

void purr_write_u8(purr_writer *w, uint8_t v);
void purr_write_u16(purr_writer *w, uint16_t v);
void purr_write_u32(purr_writer *w, uint32_t v);
void purr_write_u64(purr_writer *w, uint64_t v);
void purr_write_bytes(purr_writer *w, const void *data, uint32_t size);
// 7 bits a byte, the lowest first: small numbers take one.
void purr_write_varint(purr_writer *w, uint32_t v);
void purr_write_varint64(purr_writer *w, uint64_t v);
// Room for the next `size` bytes, to fill in place, or NULL when there isn't.
uint8_t *purr_write_space(purr_writer *w, uint32_t size);

uint8_t purr_read_u8(purr_reader *r);
uint16_t purr_read_u16(purr_reader *r);
uint32_t purr_read_u32(purr_reader *r);
uint64_t purr_read_u64(purr_reader *r);
uint32_t purr_read_varint(purr_reader *r);
uint64_t purr_read_varint64(purr_reader *r);
// Points at the next `size` bytes, or NULL if there aren't that many.
const uint8_t *purr_read_bytes(purr_reader *r, uint32_t size);

// Bits, for inputs: generated code writes each field in as few as it needs.
typedef struct purr_bits {
    uint8_t *data;
    uint32_t capacity; // Bytes
    uint32_t bit;      // Bits written or read so far
    bool overflow;     // Writing: out of room. Reading: past the end.
} purr_bits;

void purr_bits_put(purr_bits *b, uint32_t value, uint32_t count); // The low `count` bits, up to 32
uint32_t purr_bits_get(purr_bits *b, uint32_t count);

static inline void purr_bits_put_bool(purr_bits *b, const bool v)
{
    purr_bits_put(b, v ? 1u : 0u, 1);
}

static inline bool purr_bits_get_bool(purr_bits *b)
{
    return purr_bits_get(b, 1) != 0;
}

// Floats go as their exact bits.
void purr_bits_put_f32(purr_bits *b, float v);
float purr_bits_get_f32(purr_bits *b);
uint32_t purr_f32_bits(float v);

// A value as part of a delta: whether it changed from `was`, then its 32
// bits if it did.
void purr_bits_put_changed(purr_bits *b, uint32_t now, uint32_t was);

// A varint, for numbers that are usually small: 7 bits of the value at a
// time, lowest first, each followed by a bit that says whether more come.
// Under 128 takes 8 bits, under 16384 16, and the most 40. Reading stops
// after 5 groups, whatever the last says, so bad input can't run on.
void purr_bits_put_varint(purr_bits *b, uint32_t v);
uint32_t purr_bits_get_varint(purr_bits *b);

// ...as part of a delta: whether it changed from `was`, then the varint if it did.
void purr_bits_put_changed_varint(purr_bits *b, uint32_t now, uint32_t was);

// An int as part of a delta: 1 bit for whether it changed from `was`, then
// (when it did) the wrapping difference zig-zagged minus 1 as a stride-2
// Exp-Golomb code of order `k` (unary bucket `m` as `m` zeros and a `1`, then
// `k + 2*m` payload bits with bijective bucket offsets; values past `max_m`
// escape as `max_m` zeros and the raw 32-bit difference, capping every field
// at <= 42 bits). Read the change after reading true from the bit before it.
// `purr_bits_put_changed_difference` / `purr_bits_get_difference` use `k = 2`
// (-2..2 takes 4 bits, -10..10 takes 7, -42..42 takes 10, -170..170 takes 13).
void purr_bits_put_changed_difference_k(purr_bits *b, uint32_t now, uint32_t was, uint32_t k);
uint32_t purr_bits_get_difference_k(purr_bits *b, uint32_t was, uint32_t k);
void purr_bits_put_changed_difference(purr_bits *b, uint32_t now, uint32_t was);
uint32_t purr_bits_get_difference(purr_bits *b, uint32_t was);

// The same for 64-bit values (longs): a varint of up to 10 groups (80 bits),
// which reading stops after whatever the last says.
void purr_bits_put_varint64(purr_bits *b, uint64_t v);
uint64_t purr_bits_get_varint64(purr_bits *b);
void purr_bits_put_changed_difference64(purr_bits *b, uint64_t now, uint64_t was);
uint64_t purr_bits_get_difference64(purr_bits *b, uint64_t was);

// A float's bits as part of a delta: whether they changed from `was`, then
// their XOR with `was`, which is zeros where they're the same: nearby values
// share their sign, exponent and first digits, and round ones end in zeros.
// So it goes as where the bits between those zeros start (5 bits), how many
// there are (5 bits) and those bits, or as the float's own 32 bits when that's
// shorter, with a bit to say which. It comes back bit for bit, NaNs and -0
// too. Read it after reading true from the bit before it; a window that
// can't be one marks the bits overflowed.
void purr_bits_put_changed_xor(purr_bits *b, uint32_t now, uint32_t was);
uint32_t purr_bits_get_xor(purr_bits *b, uint32_t was);
float purr_f32_from_bits(uint32_t bits);

// Signed values zig-zag into varints, so small negative numbers stay small:
// 0, -1, 1, -2, 2 become 0, 1, 2, 3, 4.
static inline uint32_t purr_zigzag(const int32_t v)
{
    return (uint32_t)v << 1 ^ (v < 0 ? UINT32_MAX : 0u);
}

static inline int32_t purr_unzigzag(const uint32_t u)
{
    return (int32_t)(u >> 1 ^ (0u - (u & 1u)));
}

static inline uint64_t purr_zigzag64(const int64_t v)
{
    return (uint64_t)v << 1 ^ (v < 0 ? UINT64_MAX : 0ull);
}

static inline int64_t purr_unzigzag64(const uint64_t u)
{
    return (int64_t)(u >> 1 ^ (0ull - (u & 1ull)));
}

// Done writing: clears the rest of the last byte, so the same value always
// packs to the same bytes, and returns how many there are (0 if out of room).
uint32_t purr_bits_end(purr_bits *b);

// ---------------------------------------------------------------------------
// A 64-bit hash of `size` bytes, the same on every platform. Sessions compare
// worlds by it to find divergence.
uint64_t purr_hash(const void *data, size_t size);

// The same over several pieces: start from PURR_HASH_START, add each piece,
// and end. What a world hashes is its live parts (see purr_world_hash).
#define PURR_HASH_START 0x9E3779B97F4A7C15ull
uint64_t purr_hash_more(uint64_t h, const void *data, size_t size);
uint64_t purr_hash_end(uint64_t h);

// Inline word-sized hashing matching purr_hash_more/purr_hash_end bit-for-bit,
// including canonical NaN folding via purr_nan_words on the rare NaN path.
static inline uint64_t purr_hash_add_word(uint64_t h, const uint64_t word)
{
    h ^= word * 0xBF58476D1CE4E5B9ull;
    return (h << 27 | h >> 37) * 0x94D049BB133111EBull;
}

static inline uint64_t purr_hash_finish(uint64_t h)
{
    h ^= h >> 33;
    h *= 0xFF51AFD7ED558CCDull;
    h ^= h >> 33;
    h *= 0xC4CEB9FE1A85EC53ull;
    h ^= h >> 33;
    return h;
}

static inline uint64_t purr_hash_one_nan(uint64_t word)
{
    const uint64_t past = (word & 0x7FFFFFFF7FFFFFFFull) + 0x0040000000400000ull;
    if (__builtin_expect((past & ~word & 0x8000000080000000ull) != 0, 0)) purr_nan_words(&word, &word, sizeof word);
    return word;
}

static inline uint64_t purr_hash_u64(uint64_t h, const uint64_t word)
{
    h = purr_hash_add_word(h, 8ull);
    return purr_hash_add_word(h, purr_hash_one_nan(word));
}

static inline uint64_t purr_hash_u64x2(uint64_t h, const uint64_t a, const uint64_t b)
{
    h = purr_hash_add_word(h, 16ull);
    h = purr_hash_add_word(h, purr_hash_one_nan(a));
    return purr_hash_add_word(h, purr_hash_one_nan(b));
}

// Inline equivalent of purr_hash for small or compile-time-sized buffers.
static inline uint64_t purr_hash_inline_seeded(const uint64_t seed, const void *data, const size_t size, const bool check_nan)
{
    const uint8_t *p = (const uint8_t *)data;
    uint64_t h = purr_hash_add_word(seed, (uint64_t)size);
    size_t i = 0;
    for (; i + 8u <= size; i += 8u) {
        uint64_t word;
        memcpy(&word, p + i, 8u);
        h = purr_hash_add_word(h, check_nan ? purr_hash_one_nan(word) : word);
    }
    if (i < size) {
        uint64_t tail = 0;
        for (size_t k = 0; i + k < size; k++) tail |= (uint64_t)p[i + k] << (8u * k);
        h = purr_hash_add_word(h, check_nan ? purr_hash_one_nan(tail) : tail);
    }
    return purr_hash_finish(h);
}

static inline uint64_t purr_hash_inline(const void *data, const size_t size)
{
    return purr_hash_inline_seeded(PURR_HASH_START, data, size, true);
}

// Inline equivalent of purr_hash_inline_seeded over `count` 4-byte or 8-byte SoA lanes of `row`,
// hashing directly in registers without gathering into a stack struct first.
static inline uint64_t purr_hash_lanes4(const uint64_t seed, const uint8_t *const *lanes, const uint32_t row,
                                        const uint32_t count, const bool check_nan)
{
    uint64_t h = purr_hash_add_word(seed, (uint64_t)count * 4u);
    const size_t off = (size_t)row * 4u;
    uint32_t k = 0;
    for (; k + 2u <= count; k += 2u) {
        uint32_t pair[2];
        memcpy(&pair[0], lanes[k] + off, 4u);
        memcpy(&pair[1], lanes[k + 1u] + off, 4u);
        uint64_t word;
        memcpy(&word, pair, 8u);
        h = purr_hash_add_word(h, check_nan ? purr_hash_one_nan(word) : word);
    }
    if (k < count) {
        uint32_t last;
        memcpy(&last, lanes[k] + off, 4u);
        uint64_t tail = (uint64_t)last;
        h = purr_hash_add_word(h, check_nan ? purr_hash_one_nan(tail) : tail);
    }
    return purr_hash_finish(h);
}

static inline uint64_t purr_hash_lanes8(const uint64_t seed, const uint8_t *const *lanes, const uint32_t row,
                                        const uint32_t count, const bool check_nan)
{
    uint64_t h = purr_hash_add_word(seed, (uint64_t)count * 8u);
    const size_t off = (size_t)row * 8u;
    for (uint32_t k = 0; k < count; k++) {
        uint64_t word;
        memcpy(&word, lanes[k] + off, 8u);
        h = purr_hash_add_word(h, check_nan ? purr_hash_one_nan(word) : word);
    }
    return purr_hash_finish(h);
}

// A hash for a run that's long, like a page of a world: another number than
// purr_hash's of the same bytes, and the same on every platform too. It's
// XXH3's accumulation, 64 bytes a stripe into eight sums of 32 by 32-bit
// products, which SSE2, NEON and WebAssembly's SIMD each do two or four at a
// time, ending in purr_hash's steps (net.c defines it). What a world's pages keep is this one's (purr_page_hash).
uint64_t purr_hash_wide(const void *data, size_t size);

// The same number by the vectors every CPU of a platform has (SSE2's, NEON's,
// WebAssembly's SIMD), where purr_hash_wide takes AVX2's where it finds them:
// for tests that check both ways.
uint64_t purr_hash_wide_baseline(const void *data, size_t size);

// Compares `had` 4-byte rows (at most 64) of `now` against `was`, returning a
// bit for each row that differed, and updates `was` to match all `rows` rows
// of `now` when any differed or `rows > had`.
uint64_t purr_diff_copy_u32(const uint8_t *now, uint8_t *was, uint32_t had, uint32_t rows);
uint64_t purr_diff_copy_u32_baseline(const uint8_t *now, uint8_t *was, uint32_t had, uint32_t rows);
