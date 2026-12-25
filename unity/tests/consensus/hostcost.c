// Compare the native dedicated server with the Unity consensus fixture on
// identical closed ticks. The scripted peers carry real session datagrams.
// Keep fixture decoding and the independent replay out of the host timings.
#include "game.h"
#include "purr/session.h"
#include "purr/sha256.h"
#include "purr/time.h"

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <psapi.h>
#include <fcntl.h>
#include <io.h>
#else
#include <sys/resource.h>
#endif

enum { RATE = 60, PLAYERS = 2, HELLO = 1, WELCOME = 2, CLIENT = 5, SERVER = 6, COMMAND = 9, READY_BYTES = 19 };
// Eleven zero camera varints, then orthographic (false) and Space. A closed
// tick has a zero before each, for an input that is whole and not a difference.
enum { RACE_INPUT = 12 };

static void fail(const char *why)
{
    fprintf(stderr, "Dedicated race benchmark: %s\n", why);
    exit(EXIT_FAILURE);
}

static uint32_t number(const char *s, uint32_t limit)
{
    uint64_t n = 0;
    for (; *s; s++) {
        if (*s < '0' || *s > '9') return 0;
        n = n * 10 + (unsigned)(*s - '0');
        if (n > limit) return 0;
    }
    return (uint32_t)n;
}

static double cpu_ms(void)
{
#ifdef _WIN32
    FILETIME created, exited, kernel, user;
    if (!GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user)) fail("GetProcessTimes failed.");
    const uint64_t k = ((uint64_t)kernel.dwHighDateTime << 32) | kernel.dwLowDateTime;
    const uint64_t u = ((uint64_t)user.dwHighDateTime << 32) | user.dwLowDateTime;
    return (double)(k + u) / 10000.0;
#else
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) fail("getrusage failed.");
    return (usage.ru_utime.tv_sec + usage.ru_stime.tv_sec) * 1000.0 +
           (usage.ru_utime.tv_usec + usage.ru_stime.tv_usec) / 1000.0;
#endif
}

static uint64_t peak_rss(void)
{
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters;
    if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters)) fail("GetProcessMemoryInfo failed.");
    return counters.PeakWorkingSetSize;
#else
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) fail("getrusage failed.");
#ifdef __APPLE__
    return (uint64_t)usage.ru_maxrss;
#else
    return (uint64_t)usage.ru_maxrss * 1024u;
#endif
#endif
}

typedef struct decision {
    uint8_t active, late;
    const uint8_t *input[PLAYERS];
} decision;

typedef struct peer {
    uint64_t tag;
    uint16_t echo;
    uint8_t heard;
    uint32_t request, reply, command, ready_at;
    const uint8_t *ready;
    uint8_t cmd[48];
    uint8_t in[128], out[PURR_NET_MTU];
} peer;

typedef struct room {
    purr_server *server;
    peer players[PLAYERS];
    uint32_t size;
    uint8_t *archive;
    decision *decisions;
    uint64_t *hashes;
    uint64_t bytes_in, bytes_out;
} room;

// Concatenated little-endian lengths and v3 closed-tick archives, one per
// room. Two ordered joins, optionally followed by the two Ready commands. A late bit means the relay
// took no sample. Preserve this even if repeating a sample looks identical.
static void read_room(room *m, uint32_t frames)
{
    uint8_t length[4];
    if (fread(length, 1, sizeof length, stdin) != sizeof length) fail("Missing archive length.");
    purr_reader head = {.data = length, .size = sizeof length};
    m->size = purr_read_u32(&head);
    if (m->size < 4u * frames || m->size > (6u + PLAYERS * (RACE_INPUT + 2u)) * frames +
        4u + PLAYERS * (READY_BYTES + 3u)) fail("Invalid archive length.");
    m->archive = malloc(m->size);
    m->decisions = calloc(frames, sizeof *m->decisions);
    m->hashes = calloc(frames, sizeof *m->hashes);
    if (!m->archive || !m->decisions || !m->hashes) fail("Couldn't allocate the race trace.");
    if (fread(m->archive, 1, m->size, stdin) != m->size) fail("Truncated archive.");
    purr_reader r = {.data = m->archive, .size = m->size};
    uint8_t active = 0, ready = 0;
    for (uint32_t t = 0; t < frames; t++) {
        decision *d = m->decisions + t;
        if (purr_read_varint(&r) != t) fail("Unexpected tick index.");
        const uint32_t events = purr_read_u8(&r);
        for (uint32_t e = 0; e < events; e++) {
            if (active >= PLAYERS || purr_read_u8(&r) != 0 || purr_read_u8(&r) != active)
                fail("Expected ordered joins for slots 0 and 1.");
            active++;
        }
        d->active = active;
        d->late = purr_read_u8(&r);
        if (!active || (d->late >> active)) fail("Invalid player mask.");
        for (uint32_t i = 0; i < active; i++) {
            if (d->late & (1u << i)) continue;
            const uint32_t n = purr_read_u8(&r);
            const uint8_t *input = purr_read_bytes(&r, n);
            if (!input || n != RACE_INPUT + 1 || memcmp(input, (uint8_t[RACE_INPUT]){0}, RACE_INPUT) ||
                (input[RACE_INPUT] & ~2u)) fail("Expected the whole race camera and Space input.");
            d->input[i] = input + 1;
        }
        const uint32_t commands = purr_read_u8(&r);
        for (uint32_t j = 0; j < commands; j++) {
            if (ready >= active || purr_read_u8(&r) != ready || purr_read_varint(&r) != 1 ||
                purr_read_u8(&r) != READY_BYTES) fail("Expected one Ready command per player, in order.");
            peer *p = m->players + ready;
            p->ready_at = t;
            p->ready = purr_read_bytes(&r, READY_BYTES);
            uint32_t channel = 0;
            if (!p->ready || !purr_game_api.check_command(p->ready, READY_BYTES, &channel) ||
                channel || p->ready[18] != (ready ? 4u : 1u)) fail("Expected Ready(-1) then Ready(2).");
            ready++;
        }
        if (r.failed) fail("Expected complete ticks.");
    }
    if (ready && ready != PLAYERS) fail("Missing Ready(2).");
    if (active != PLAYERS || r.at != r.size) fail("Expected two players and an exact tick count.");
}

static void send_packet(void *self, purr_address to, const void *data, uint32_t size)
{
    room *m = self;
    if (to.host < 1 || to.host > PLAYERS || !size || size > PURR_NET_MTU) fail("Invalid server datagram.");
    peer *p = &m->players[to.host - 1u];
    if (p->reply) fail("Unexpected extra packet in a single-frame response.");
    memcpy(p->out, data, size);
    p->reply = size;
    m->bytes_out += size;
}

static uint32_t receive_packet(void *self, purr_address *from, void *data, uint32_t capacity)
{
    room *m = self;
    for (uint32_t i = 0; i < PLAYERS; i++) {
        peer *p = m->players + i;
        const bool command = !p->request;
        const uint32_t size = command ? p->command : p->request;
        if (!size) continue;
        if (size > capacity) fail("Oversized client datagram.");
        *from = purr_loopback_address(i + 1u);
        memcpy(data, command ? p->cmd : p->in, size);
        if (command) p->command = 0;
        else p->request = 0;
        m->bytes_in += size;
        return size;
    }
    return 0;
}

static uint32_t player_number(void *self, purr_address address)
{
    (void)self;
    return address.host; // Same external player numbers as consensus.
}

static void close_transport(void *self) { (void)self; }

// Protocol 33, as in platform/tests/consensus/reference.c. Nonce 1, fresh
// connection. No real credentials, sockets, retransmits or snapshot requests.
static void hello(peer *p)
{
    purr_writer w = {.data = p->in, .capacity = sizeof p->in};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 33);
    purr_write_u8(&w, HELLO);
    purr_write_u64(&w, purr_game_api.hash);
    purr_write_bytes(&w, purr_game_simulation(&purr_game_api), 32);
    purr_write_u32(&w, 1);
    purr_write_u16(&w, 0);
    purr_write_u64(&w, 0);
    purr_write_u8(&w, 0);
    purr_write_bytes(&w, (const uint8_t[32]){0}, 32);
    purr_write_u16(&w, PURR_NET_MTU);
    if (w.overflow) fail("HELLO overflow.");
    p->request = w.size;
}

static void welcome(peer *p, uint32_t index, uint32_t tick)
{
    purr_reader r = {.data = p->out, .size = p->reply};
    if (purr_read_u16(&r) != 0x5449u || purr_read_u8(&r) != 33 || purr_read_u8(&r) != WELCOME ||
        purr_read_u32(&r) != 1 || purr_read_varint(&r) != index || purr_read_u8(&r) != 0 ||
        purr_read_u32(&r) != RATE || purr_read_u32(&r) != tick)
        fail("Server refused a player or welcomed it on the wrong tick.");
    purr_read_bytes(&r, 17); // No snapshot requested.
    p->echo = purr_read_u16(&r);
    purr_read_bytes(&r, 4);
    const uint64_t cookie = purr_read_u64(&r);
    if (!cookie || purr_read_u16(&r) != PURR_NET_MTU || r.failed || r.at != r.size) fail("Invalid WELCOME.");
    p->tag = cookie ^ purr_hash_end(PURR_HASH_START ^ UINT64_C(0x9E3779B97F4A7C15));
    p->reply = 0;
}

static void client(peer *p, uint32_t tick, const uint8_t *input)
{
    purr_writer w = {.data = p->in, .capacity = sizeof p->in};
    purr_write_u16(&w, 0x5449u);
    purr_write_u8(&w, 0x80u | CLIENT);
    purr_write_u64(&w, p->tag);
    purr_write_u16(&w, (uint16_t)(tick * 1000u / RATE));
    purr_write_u16(&w, p->echo);
    purr_write_u8(&w, input ? 1u << 6 : 0u);
    purr_write_varint(&w, tick); // Caught up through the previous frame.
    purr_write_u8(&w, p->heard);
    if (input) {
        purr_write_varint(&w, 0);
        purr_write_bytes(&w, input, RACE_INPUT);
    }
    if (w.overflow) fail("CLIENT overflow.");
    p->request = w.size;
    if (p->ready && p->ready_at == tick) {
        w = (purr_writer){.data = p->cmd, .capacity = sizeof p->cmd};
        purr_write_u16(&w, 0x5449u);
        purr_write_u8(&w, 0x80u | COMMAND);
        purr_write_u64(&w, p->tag);
        purr_write_varint(&w, 1);
        purr_write_varint(&w, READY_BYTES);
        purr_write_bytes(&w, p->ready, READY_BYTES);
        if (w.overflow) fail("COMMAND overflow.");
        p->command = w.size;
    }
}

// With immediate acknowledgement, this race fits one complete new frame
// per peer. Read the actual hash sent on the wire, without a second hash
// pass on the server or enabling optional server-side journals.
static uint64_t server_reply(peer *p, uint32_t tick, uint8_t late)
{
    purr_reader r = {.data = p->out, .size = p->reply};
    if (purr_read_u16(&r) != 0x5449u || purr_read_u8(&r) != (0x80u | SERVER) || purr_read_u64(&r) != p->tag)
        fail("Missing or invalid SERVER packet.");
    p->echo = purr_read_u16(&r);
    purr_read_u16(&r);
    const uint8_t flags = purr_read_u8(&r);
    if (flags & 1u) purr_read_varint(&r); // Held time.
    if (purr_read_varint(&r) != tick + 1u) fail("Unexpected server tick.");
    purr_read_varint(&r);
    if (flags & 4u) purr_read_varint(&r); // Waited time.
    if ((flags & 0x1au) != 8u || purr_read_varint(&r) != 1) fail("Expected one new frame.");
    const uint32_t size = purr_read_varint(&r);
    if (size != r.size - r.at) fail("Incomplete SERVER frame.");
    const uint64_t hash = purr_read_u64(&r);
    const uint8_t parts = purr_read_u8(&r);
    const uint32_t events = (parts & 1u) ? purr_read_varint(&r) : 0;
    for (uint32_t j = 0; j < events; j++) {
        const uint8_t kind = purr_read_u8(&r);
        const uint32_t slot = purr_read_varint(&r);
        if (kind == 3 && purr_read_varint(&r) != slot + 1u) fail("Unexpected player number.");
    }
    if (parts & 2u) purr_read_varint(&r);
    if (((parts & 4u) ? purr_read_varint(&r) : 0u) != late || r.failed) fail("Late mask differs from PurrLay.");
    p->heard++;
    p->reply = 0;
    return hash;
}

static uint64_t prepare(room *m, uint32_t t)
{
    const decision *d = m->decisions + t;
    const uint8_t previous = t ? d[-1].active : 0;
    uint64_t elapsed = 0;
    if (d->active > previous) {
        for (uint32_t i = previous; i < d->active; i++) hello(m->players + i);
        const uint64_t start = purr_time_now_ns();
        purr_server_update(m->server, (double)t / RATE);
        elapsed = purr_time_now_ns() - start;
        // A join update may repeat the last frame for an existing player
        // before that player's next CLIENT carries its acknowledgement.
        for (uint32_t i = 0; i < previous; i++) m->players[i].reply = 0;
        for (uint32_t i = previous; i < d->active; i++) welcome(m->players + i, i, t);
    }
    for (uint32_t i = 0; i < d->active; i++)
        client(m->players + i, t, d->input[i]);
    return elapsed;
}

static void collect(room *m, uint32_t t)
{
    const decision *d = m->decisions + t;
    if (purr_server_tick(m->server) != t + 1u || purr_server_player_count(m->server) != d->active)
        fail("Unexpected server tick or player count.");
    for (uint32_t i = 0; i < d->active; i++) {
        const uint64_t hash = server_reply(m->players + i, t, d->late);
        if (i && hash != m->hashes[t]) fail("Peers received different hashes.");
        m->hashes[t] = hash;
    }
}

static void check(const room *m, uint32_t index, uint32_t frames, uint32_t seed)
{
    uint8_t digest[32];
    purr_sha256_of(m->archive, m->size, digest);
    const purr_consensus_record record = {.simulation = purr_game_api.simulation, .digest = digest, .data = m->archive,
                                          .size = m->size, .players = PLAYERS, .seed = seed, .ticks = frames};
    uint64_t *hashes = calloc(frames, sizeof *hashes);
    purr_world *w = calloc(1, sizeof *w);
    uint32_t applied = 0;
    if (!hashes || !w || !purr_consensus_verify(&purr_game_api, &record, w, hashes, &applied) || applied != frames)
        fail("Native consensus replay rejected the trace or ended early.");
    for (uint32_t t = 0; t < frames; t++) {
        if (hashes[t] != m->hashes[t]) {
            fprintf(stderr, "Room %u tick %u: dedicated %016" PRIx64 ", consensus %016" PRIx64 "\n",
                    index, t, m->hashes[t], hashes[t]);
            fail("World hashes differ.");
        }
    }
    if (w->arch0_Round.count != 1) fail("Expected one Round.");
    const Round r = purr_row_Round(&w->arch0_Round, &purr_columns_arch0_Round, purr_column_arch0_Round_Round, 0);
    if (r.ticks != (int32_t)frames || r.players != PLAYERS ||
        (m->players[0].ready && (r.ready != 3 || r.racers != PLAYERS || r.speeds != 3 || r.distance <= 0)))
        fail("Check Round command target, player count and race duration.");
    purr_game_api.free_world(w);
    free(w);
    free(hashes);
}

static int compare_time(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

// Wire order, independent of host endianness. The socket trial computes
// the same digest from the sequence of new frames the player receives.
static void print_trace(const room *m, uint32_t frames)
{
    uint8_t bytes[8], digest[32];
    purr_sha256 sha;
    purr_sha256_init(&sha);
    for (uint32_t t = 0; t < frames; t++) {
        purr_writer w = {.data = bytes, .capacity = sizeof bytes};
        purr_write_u64(&w, m->hashes[t]);
        purr_sha256_add(&sha, bytes, sizeof bytes);
    }
    purr_sha256_end(&sha, digest);
    putchar('"');
    for (size_t i = 0; i < sizeof digest; i++) printf("%02x", (unsigned)digest[i]);
    putchar('"');
}

int main(int argc, char **argv)
{
    const bool traces = argc == 10 && !strcmp(argv[9], "--traces");
    if ((!traces && argc != 9) || strcmp(argv[1], "--frames") || strcmp(argv[3], "--rooms") ||
        strcmp(argv[5], "--seed") || strcmp(argv[7], "--build"))
        fail("Usage: --frames <ticks> --rooms <count> --seed <seed> --build <simulation hex> [--traces]");
    const uint32_t frames = number(argv[2], 216000), rooms = number(argv[4], 4096), seed = number(argv[6], INT32_MAX);
    if (!frames || !rooms || !seed) fail("Expected 1..216000 ticks, 1..4096 rooms and a positive 31-bit seed.");
    char build[65];
    for (unsigned i = 0; i < 32; i++) snprintf(build + 2 * i, 3, "%02x", (unsigned)purr_game_api.simulation[i]);
    if (strcmp(build, argv[8]) || purr_game_players(&purr_game_api) != 8 ||
        purr_game_api.max_input_bytes != 59 || !purr_game_api.check_command)
        fail("Rebuild with the same 8-seat Unity race as the WebAssembly worker.");
#ifdef _WIN32
    if (_setmode(_fileno(stdin), _O_BINARY) < 0) fail("Cannot read binary stdin.");
#endif
    room *matches = calloc(rooms, sizeof *matches);
    uint64_t *times = calloc(frames, sizeof *times);
    if (!matches || !times) fail("Couldn't allocate room bookkeeping.");
    for (uint32_t i = 0; i < rooms; i++) {
        read_room(matches + i, frames);
        if (!!matches[i].players[0].ready != !!matches[0].players[0].ready) fail("Mixed race and idle traces.");
    }
    if (fgetc(stdin) != EOF || ferror(stdin)) fail("Expected end of input after the final room.");

    const uint64_t baseline = peak_rss();
    const double cpu_start = cpu_ms();
    const uint64_t start = purr_time_now_ns();
    for (uint32_t i = 0; i < rooms; i++) {
        room *m = matches + i;
        m->server = purr_server_create(&(purr_server_desc){
            .game = &purr_game_api, .tick_rate = RATE, .seed = seed,
            .transports = {{.self = m, .send = send_packet, .receive = receive_packet,
                            .number = player_number, .close = close_transport}}}, 0.0);
        if (!m->server) fail("Couldn't create a dedicated match.");
    }
    const uint64_t setup = purr_time_now_ns() - start;
    uint64_t host = setup;
    for (uint32_t t = 0; t < frames; t++) {
        for (uint32_t i = 0; i < rooms; i++) times[t] += prepare(matches + i, t);
        const double deadline = (double)(t + 1u) / RATE;
        const uint64_t before = purr_time_now_ns();
        for (uint32_t i = 0; i < rooms; i++) purr_server_update(matches[i].server, deadline);
        times[t] += purr_time_now_ns() - before;
        host += times[t];
        for (uint32_t i = 0; i < rooms; i++) collect(matches + i, t);
    }
    const uint64_t closing = purr_time_now_ns();
    for (uint32_t i = 0; i < rooms; i++) purr_server_destroy(matches[i].server);
    const uint64_t end = purr_time_now_ns();
    const double cpu = cpu_ms() - cpu_start;
    const uint64_t peak = peak_rss();
    host += end - closing;

    uint64_t bytes_in = 0, bytes_out = 0;
    for (uint32_t i = 0; i < rooms; i++) {
        check(matches + i, i, frames, seed);
        bytes_in += matches[i].bytes_in;
        bytes_out += matches[i].bytes_out;
    }
    qsort(times, frames, sizeof *times, compare_time);
    printf("{\"build\":\"%s\",\"rooms\":%u,\"frames\":%u,\"seed\":%u,\"rate\":%u,\"players\":%u,"
           "\"racers\":%u,\"cpuMs\":%.3f,\"elapsedMs\":%.3f,\"hostMs\":%.3f,\"driverMs\":%.3f,"
           "\"setupMs\":%.3f,\"closeMs\":%.3f,\"tickP95Ms\":%.3f,\"tickMaxMs\":%.3f,"
           "\"baselineRssBytes\":%" PRIu64 ",\"peakRssBytes\":%" PRIu64 ","
           "\"bytesIn\":%" PRIu64 ",\"bytesOut\":%" PRIu64 ",\"hashes\":[",
           build, rooms, frames, seed, RATE, PLAYERS, matches[0].players[0].ready ? 2u : 0u,
           cpu, (double)(end - start) / 1e6, (double)host / 1e6, (double)(end - start - host) / 1e6,
           (double)setup / 1e6, (double)(end - closing) / 1e6, (double)times[frames - 1u - frames / 20u] / 1e6,
           (double)times[frames - 1u] / 1e6, baseline, peak, bytes_in, bytes_out);
    for (uint32_t i = 0; i < rooms; i++)
        printf("%s\"%016" PRIx64 "\"", i ? "," : "", matches[i].hashes[frames - 1u]);
    if (traces) {
        printf("],\"traces\":[");
        for (uint32_t i = 0; i < rooms; i++) {
            if (i) putchar(',');
            print_trace(matches + i, frames);
        }
    }
    for (uint32_t i = 0; i < rooms; i++) {
        free(matches[i].archive);
        free(matches[i].decisions);
        free(matches[i].hashes);
    }
    free(times);
    free(matches);
    puts("]}");
    return ferror(stdout) || fflush(stdout) == EOF;
}
