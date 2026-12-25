// Private Windows benchmark ABI. One caller owns a room from creation to
// destruction. Its socket layer delivers whole datagrams of the session.
#include "game.h"
#include "purr/session.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

enum { RATE = 60, PLAYERS = 2, MAX_FRAMES = 216000, MAX_PACKETS = 64 };

typedef struct inbox {
    uint8_t data[4096];
    uint32_t size, at, packets;
} inbox;

typedef struct live_room {
    purr_server *server;
    inbox in[PLAYERS];
    uint32_t frames, next;
    purr_writer out;
    bool failed;
} live_room;

// Drain in seat order, preserving each socket's order within the tick.
// Simultaneous joins must assign the same player numbers as consensus.
static uint32_t receive_packet(void *self, purr_address *from, void *data, uint32_t capacity)
{
    live_room *room = self;
    for (uint32_t slot = 0; slot < PLAYERS; slot++) {
        inbox *q = &room->in[slot];
        if (q->at == q->size) continue;
        purr_reader r = {.data = q->data, .size = q->size, .at = q->at};
        const uint32_t length = purr_read_u16(&r);
        const uint8_t *packet = purr_read_bytes(&r, length);
        if (r.failed || !length || length > capacity) {
            room->failed = true;
            return 0;
        }
        memcpy(data, packet, length);
        q->at = r.at;
        *from = purr_loopback_address(slot + 1u);
        return length;
    }
    return 0;
}

static void send_packet(void *self, purr_address to, const void *data, uint32_t size)
{
    live_room *room = self;
    if (!room->out.data) return; // Local teardown after the final frame drops BYE.
    if (to.kind != PURR_ADDRESS_LOOPBACK || !to.host || to.host > PLAYERS || !size || size > PURR_NET_MTU) {
        room->failed = true;
        return;
    }
    purr_write_u8(&room->out, (uint8_t)(to.host - 1u));
    purr_write_u16(&room->out, (uint16_t)size);
    purr_write_bytes(&room->out, data, size);
}

static uint32_t player_number(void *self, purr_address address)
{
    (void)self;
    return address.host;
}

static void close_transport(void *self) { (void)self; }

__declspec(dllexport) void *__cdecl race_create(const char *build, uint32_t seed, uint32_t frames)
{
    if (!build || !seed || seed > INT32_MAX || !frames || frames > MAX_FRAMES ||
        purr_game_players(&purr_game_api) != 8 || purr_game_api.max_input_bytes != 59 || !purr_game_api.check_command)
        return NULL;
    const char digits[] = "0123456789abcdef";
    const uint8_t *identity = purr_game_simulation(&purr_game_api);
    for (uint32_t i = 0; i < 32; i++) {
        if (build[i * 2] != digits[identity[i] >> 4] || build[i * 2 + 1] != digits[identity[i] & 15]) return NULL;
    }
    if (build[64]) return NULL;
    live_room *room = calloc(1, sizeof *room);
    if (!room) return NULL;
    room->frames = frames;
    room->server = purr_server_create(&(purr_server_desc){
        .game = &purr_game_api, .seed = seed, .tick_rate = RATE,
        .transports = {{.self = room, .receive = receive_packet, .send = send_packet,
                        .number = player_number, .close = close_transport}}}, 0.0);
    if (!room->server) {
        free(room);
        return NULL;
    }
    return room;
}

// The session itself authenticates and decodes packets. Bound the queue
// before copying anything. Overflow invalidates this run instead of silently
// converting a driver failure into a missed input deadline.
__declspec(dllexport) int __cdecl race_submit(void *handle, uint32_t slot, const uint8_t *bytes, uint32_t size)
{
    live_room *room = handle;
    if (!room || room->failed || room->next > room->frames) return 0;
    if (slot >= PLAYERS || !bytes || size < 3 || size > PURR_NET_MTU ||
        bytes[0] != 0x49 || bytes[1] != 0x54) goto invalid;
    inbox *q = &room->in[slot];
    if (room->next == 0 ? (q->packets || size < 4 || bytes[2] != 31 || bytes[3] != 1)
                        : (bytes[2] != 0x85 && bytes[2] != 0x89)) goto invalid;
    if (q->packets == MAX_PACKETS || size + 2 > sizeof q->data - q->size) goto invalid;
    purr_writer w = {.data = q->data, .size = q->size, .capacity = sizeof q->data};
    purr_write_u16(&w, (uint16_t)size);
    purr_write_bytes(&w, bytes, size);
    q->size = w.size;
    q->packets++;
    return 1;
invalid:
    room->failed = true;
    return 0;
}

// Step 0 accepts the two greetings without advancing the simulation.
// Each later step closes exactly one tick. Output belongs to the caller
// and is a sequence of [slot:u8][length:u16le][datagram].
__declspec(dllexport) int __cdecl race_step(void *handle, uint32_t tick, uint8_t *out, uint32_t capacity)
{
    live_room *room = handle;
    if (!room || room->failed) return -1;
    if (!out || !capacity || capacity > INT_MAX || tick != room->next || tick > room->frames) goto invalid;
    room->out = (purr_writer){.data = out, .capacity = capacity};
    purr_server_update(room->server, (double)tick / RATE);
    room->out.data = NULL;
    if (room->failed || room->out.overflow || purr_server_tick(room->server) != tick ||
        purr_server_player_count(room->server) != PLAYERS) goto invalid;
    for (uint32_t slot = 0; slot < PLAYERS; slot++) {
        inbox *q = &room->in[slot];
        if (q->at != q->size) goto invalid;
        q->at = q->size = q->packets = 0;
    }
    room->next++;
    return (int)room->out.size;
invalid:
    room->failed = true;
    return -1;
}

__declspec(dllexport) void __cdecl race_destroy(void *handle)
{
    live_room *room = handle;
    if (!room) return;
    purr_server_destroy(room->server);
    free(room);
}
