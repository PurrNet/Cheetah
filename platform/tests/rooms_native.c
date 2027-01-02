// Desktop only: rooms through the relay, run by rooms.mjs, which starts a
// relay on this machine and sets PURR_RELAY to it.
//
//     purr_platform_rooms host              hosts a match in a room, says its code
//     purr_platform_rooms join <code>       joins it
//     purr_platform_rooms busy-host         hosts one, and says when it hears each of the other's presses
//     purr_platform_rooms busy-join <code>  plays in it with ticks that take most of their time, and says when it pressed
//     purr_platform_rooms handover-host     hosts a match with host migration, and leaves it when told
//     purr_platform_rooms handover-join <code> <n>  plays in it, as player n, until it changed hands
//     purr_platform_rooms end-host          says its room's code and key, and ends its match (host migration) when told
//     purr_platform_rooms end-host-early    ...as soon as it has a room, which the relay may not know yet
//     purr_platform_rooms migrate <code> <key>  goes to that room again, and says what the relay answered
//     purr_platform_rooms echo-host         hosts a room, for a browser that echoes
//     purr_platform_rooms echo-join <code>  joins a browser's room that echoes
//     purr_platform_rooms host-no-relay     hosts on a port and in a room PURR_RELAY can't make (CTest's own)
//
// The first two play a match, like web_rooms.c: each says "ok" once the
// other's input reaches it, and keeps playing so the other can finish. Told
// "say", they and the handover players say how far the match is. The
// echo ones send datagrams of every size up to the biggest sessions send,
// through a browser's WebRTC and back, and end with 0 once all came back.
//
// "When told" is a line on stdin from rooms.mjs, which knows when the others
// are ready (the players, or the relay), as no wait could: on a busy machine,
// they can take any time.

#if !defined(_WIN32) && !defined(__APPLE__)
#define _DEFAULT_SOURCE // nanosleep, clock_gettime and poll under strict C
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "purr/platform.h"
#include "purr/session.h"
#include "purrlay.h" // purrlay_failed: whether the room failed yet

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static void nap(void)
{
    Sleep(2);
}
#else
#include <poll.h>
#include <time.h>
static void nap(void)
{
    const struct timespec t = {0, 2000000};
    nanosleep(&t, NULL);
}
#endif

// Whether rooms.mjs said `what` on stdin. Never waits for it: the program
// goes on playing meanwhile.
static bool told(const char *what)
{
    static char line[64]; // ...which stays until it's what's asked for
    if (line[0] && strncmp(line, what, strlen(what)) != 0) return false;
    if (line[0]) return line[0] = '\0', true;
#ifdef _WIN32
    DWORD waiting = 0;
    if (!PeekNamedPipe(GetStdHandle(STD_INPUT_HANDLE), NULL, 0, NULL, &waiting, NULL) || waiting == 0) return false;
#else
    struct pollfd in = {.fd = 0, .events = POLLIN};
    if (poll(&in, 1, 0) <= 0) return false;
#endif
    return fgets(line, sizeof line, stdin) && told(what);
}

static double clock_seconds(void);

// How far the match is, once told "say": the newest tick its server confirmed to this player
static void say_when_told(const purr_session *session)
{
    if (!told("say")) return;
    const purr_session_status status = purr_session_status_of(session);
    printf("at %u%s\n", (unsigned)status.client.verified_tick, status.server ? ", hosting" : "");
}

static double clock_seconds(void)
{
#ifdef _WIN32
    LARGE_INTEGER frequency, now;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&now);
    return (double)now.QuadPart / (double)frequency.QuadPart;
#else
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
#endif
}

// ---------------------------------------------------------------------------
// A match: the game from web_rooms.c

typedef struct world {
    uint32_t tick;
    uint32_t joined;
    uint32_t left;
    int32_t inputs[PURR_PLAYERS_DEFAULT + 1];
} world;

static void start(void *w, const float dt, const void *s, const uint32_t seed)
{
    (void)dt;
    (void)s;
    (void)seed;
    memset(w, 0, sizeof(world));
}

static void copy(void *to, const void *from)
{
    memcpy(to, from, sizeof(world));
}

static uint64_t hash(const void *w)
{
    return purr_hash(w, sizeof(world));
}

static void tick(void *w, const purr_jobs *jobs)
{
    (void)jobs;
    ((world *)w)->tick++;
}

static void joined(void *w, const purr_player_id player)
{
    (void)player;
    ((world *)w)->joined++;
}

static void left(void *w, const purr_player_id player)
{
    (void)player;
    ((world *)w)->left++;
}

static void set_input(void *w, const purr_player_id player, const void *input)
{
    const int32_t index = purr_player_index(player);
    if (index >= 0) memcpy(&((world *)w)->inputs[index], input, 4);
}

static void set_server_input(void *w, const void *input)
{
    memcpy(&((world *)w)->inputs[PURR_PLAYERS_DEFAULT], input, 4);
}

static uint32_t write_input(const void *input, uint8_t *out, const uint32_t capacity)
{
    if (capacity < 4) return 0;
    memcpy(out, input, 4);
    return 4;
}

static bool read_input(const uint8_t *data, const uint32_t size, void *input)
{
    if (size < 4) return false;
    memcpy(input, data, 4);
    return true;
}

// The world as bytes, to send it: plain data, all of it, whatever the
// receiver has.
static uint8_t *pack(const void *w, const void *base, const uint8_t *need, const uint32_t need_size, bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    uint8_t *out = malloc(sizeof(world));
    if (!out) abort();
    memcpy(out, w, sizeof(world));
    *size = sizeof(world);
    return out;
}

static bool unpack(void *w, const void *base, const uint8_t *data, const uint32_t size)
{
    (void)base;
    if (size != sizeof(world)) return false;
    memcpy(w, data, size);
    return true;
}

static const purr_game game = {
    .hash = 7,
    .world_size = sizeof(world),
    .input_size = 4,
    .max_input_bytes = 4,
    .start = start,
    .tick = tick,
    .copy_world = copy,
    .hash_world = hash,
    .pack_delta = pack,
    .unpack_delta = unpack,
    .player_joined = joined,
    .player_left = left,
    .set_input = set_input,
    .set_server_input = set_server_input,
    .write_input = write_input,
    .read_input = read_input,
};

static int32_t me;

static void sample(void *user, const uint32_t t, void *input)
{
    (void)user;
    (void)t;
    memcpy(input, &me, 4);
}

static int play(const bool host, const char *code)
{
    me = host ? 1 : 2;
    purr_session *session = purr_session_create(&(purr_session_desc){.game = &game, .tick_rate = 60, .sample = sample});
    const double begin = clock_seconds();
    purr_transport network;
    purr_address server;
    if (host) {
        if (!purr_platform_host_open(getenv("PURR_TEST_CODE"), 0, &network)) return printf("FAIL: no room to host\n"), 1;
        purr_session_start(session, NULL, 0.0);
        purr_session_open(session, network);
    } else {
        if (!purr_platform_room_join(code, &network, &server)) return printf("FAIL: no room to join\n"), 1;
        purr_session_join(session, network, server, 0.0);
    }
    const double busy = getenv("PURR_TEST_NAP") ? atof(getenv("PURR_TEST_NAP")) : 0.0; // How many ms its frames take, at least
    bool said_code = false, done = false;
    for (;;) {
        const double now = clock_seconds() - begin;
        if (now > 45.0) return printf("FAIL: the players didn't meet within 45 seconds\n"), 1;
        if (purr_platform_room_failed()) purr_session_room_lost(session, purr_platform_room_why());
        purr_session_update(session, now);
        purr_session_event event;
        while (purr_session_next_event(session, &event)) {
            if (event.kind == PURR_SESSION_DISCONNECTED_EVENT) {
                const purr_client_status had = purr_session_status_of(session).client;
                printf("FAIL: the match ended, reason %d, at tick %u, a ping of %u ms, after %.1f s\n", (int)event.reason,
                       (unsigned)had.verified_tick, (unsigned)had.ping_ms, now);
                return 1;
            }
            printf("connected\n");
        }
        char room[PURR_ROOM_CODE_LENGTH + 1];
        purr_platform_room_code(room, sizeof room);
        if (host && !said_code && room[0]) {
            printf("room %s\n", room);
            said_code = true;
        }
        const world *w = purr_session_world(session);
        const int32_t other = me == 1 ? 2 : 1;
        bool seen = false;
        for (int i = 0; w && i < (int)PURR_PLAYERS_DEFAULT; i++) seen |= w->inputs[i] == other;
        if (!done && seen && w->joined == 2) {
            const purr_session_status status = purr_session_status_of(session);
            if (status.open != host) return printf("FAIL: the match is%s open\n", status.open ? "" : "n't"), 1;
            if (!host && strcmp(room, code) != 0) return printf("FAIL: in room %s, its code reads as \"%s\"\n", code, room), 1;
            printf("ok: tick %u, verified %u, %u resyncs\n", (unsigned)w->tick, (unsigned)status.client.verified_tick,
                   (unsigned)status.client.resyncs);
            done = true;
        }
        say_when_told(session);
        fflush(stdout);
        nap();
        for (const double from = clock_seconds(); (clock_seconds() - from) * 1000.0 < busy;) nap();
    }
}

// ---------------------------------------------------------------------------
// A player whose ticks take long: each press is a number of its own, and the host says when it hears it first. Both
// programs' clocks are the machine's.

#define BUSY_TICK 14.0 // Milliseconds of the 16.7 a tick has
#define BUSY_PRESSES 16

static void busy_tick(void *w, const purr_jobs *jobs)
{
    tick(w, jobs);
    for (const double from = clock_seconds(); (clock_seconds() - from) * 1000.0 < BUSY_TICK;) {}
}

static bool hear_input(const uint8_t *data, const uint32_t size, void *input)
{
    static int32_t heard = 1000;
    if (!read_input(data, size, input)) return false;
    int32_t press;
    memcpy(&press, input, 4);
    if (press > heard) printf("heard %d %.1f\n", (int)(heard = press), clock_seconds() * 1000.0);
    return true;
}

static uint64_t clock_ns(void)
{
    return (uint64_t)(clock_seconds() * 1e9);
}

static int busy(const bool host, const char *code)
{
    static purr_game slow;
    slow = game;
    if (host) slow.read_input = hear_input;
    else slow.tick = busy_tick;
    me = host ? 1 : 1000;
    purr_session *session = purr_session_create(&(purr_session_desc){.game = &slow, .tick_rate = 60, .sample = sample, .now_ns = clock_ns});
    const double begin = clock_seconds();
    purr_transport network;
    purr_address server;
    if (host) {
        if (!purr_platform_host_open(NULL, 0, &network)) return printf("FAIL: no room to host\n"), 1;
        purr_session_start(session, NULL, 0.0);
        purr_session_open(session, network);
    } else {
        if (!purr_platform_room_join(code, &network, &server)) return printf("FAIL: no room to join\n"), 1;
        purr_session_join(session, network, server, 0.0);
    }
    bool said_code = false;
    double met = 0.0, pressed = 0.0;
    for (;;) {
        const double now = clock_seconds() - begin;
        if (now > 45.0) return printf("FAIL: the presses took over 45 seconds\n"), 1;
        if (purr_platform_room_failed()) purr_session_room_lost(session, purr_platform_room_why());
        const world *w = purr_session_world(session);
        if (met == 0.0 && w && w->joined == 2) met = now;
        bool press = false;
        if (host) me = 1 + (int32_t)(now * 10.0) % 2; // Another input ten times a second: the other runs its ticks again
        else if ((press = met > 0.0 && now - met > 1.5 && now - pressed > 0.4)) {
            if (me == 1000 + BUSY_PRESSES) return printf("pressed\n"), 0;
            pressed = now;
            me++;
        }
        const double from = clock_seconds();
        purr_session_update(session, now);
        if (press) printf("press %d %.1f %.1f\n", (int)me, from * 1000.0, clock_seconds() * 1000.0);
        char room[PURR_ROOM_CODE_LENGTH + 1];
        purr_platform_room_code(room, sizeof room);
        if (host && !said_code && room[0]) {
            printf("room %s\n", room);
            said_code = true;
        }
        nap();
    }
}

// ---------------------------------------------------------------------------
// Host migration: the host leaves once two players joined, and they go on

// Drives host migration as purr/host.h does.
static void migrate(purr_session *session, const double now, double *since)
{
    char code[PURR_ROOM_CODE_LENGTH + 1] = "";
    char key[PURR_ROOM_KEY_LENGTH + 1] = "";
    if (purr_session_status_of(session).server) {
        purr_platform_room_code(code, sizeof code);
        purr_platform_room_key(key, sizeof key);
        purr_session_set_room(session, code, key);
    }
    if (!purr_session_migrating(session, code, key)) {
        *since = 0.0;
        return;
    }
    if (*since == 0.0) {
        *since = now;
        printf("migrating to room %s\n", code);
        purr_platform_room_migrate(code, key);
        return;
    }
    purr_transport network;
    purr_address server;
    const int moved = purr_platform_room_migrated(&network, &server);
    if (moved == 1) {
        printf("hosting now\n");
        purr_session_take_over(session, network, now);
    } else if (moved == 2) {
        printf("joining the new host\n");
        purr_session_join(session, network, server, now);
    } else if (moved < 0) {
        purr_session_fail(session, PURR_DISCONNECT_TIMED_OUT);
    }
}

// The host: says the room's code, and leaves when told, once both players said
// they're in. A player: says "ok before" once in the match, and "ok after" once
// it changed hands, with its player both times.
static int handover(const bool host, const char *code, const int number)
{
    static purr_game migrating;
    migrating = game;
    migrating.hash = 8;
    migrating.host_migration = true;
    me = number;
    purr_session *session = purr_session_create(&(purr_session_desc){.game = &migrating, .tick_rate = 60, .sample = sample});
    const double begin = clock_seconds();
    purr_transport network;
    purr_address server;
    if (host) {
        if (!purr_platform_host_open(NULL, 0, &network)) return printf("FAIL: no room to host\n"), 1;
        purr_session_start(session, NULL, 0.0);
        purr_session_open(session, network);
    } else {
        if (!purr_platform_room_join(code, &network, &server)) return printf("FAIL: no room to join\n"), 1;
        purr_session_join(session, network, server, 0.0);
    }
    bool said_code = false, before = false, after = false, moved = false;
    double since = 0.0;
    for (;;) {
        const double now = clock_seconds() - begin;
        if (now > 60.0) return printf("FAIL: not done within 60 seconds\n"), 1;
        if (purr_platform_room_failed()) purr_session_room_lost(session, purr_platform_room_why());
        purr_session_update(session, now);
        migrate(session, now, &since);
        moved |= since > 0.0;
        purr_session_event event;
        while (purr_session_next_event(session, &event)) {
            if (event.kind == PURR_SESSION_DISCONNECTED_EVENT) {
                printf("FAIL: the match ended, reason %d\n", (int)event.reason);
                return 1;
            }
            printf("connected\n");
        }
        char room[PURR_ROOM_CODE_LENGTH + 1];
        purr_platform_room_code(room, sizeof room);
        if (host && !said_code && room[0]) {
            printf("room %s\n", room);
            said_code = true;
        }
        const world *w = purr_session_world(session);
        const purr_session_status status = purr_session_status_of(session);
        const bool in = status.client.state == PURR_SESSION_CONNECTED;
        if (host && told("hang")) {
            printf("hanging\n");
            for (;;) nap(); // Until it's killed
        }
        if (host && told("leave")) {
            printf("leaving\n");
            purr_session_leave(session);
            purr_session_destroy(session);
            return 0;
        }
        if (!host && in && w && w->joined == 3 && !before) {
            printf("ok before: player %u\n", (unsigned)status.client.player.id);
            before = true;
        }
        if (!host && in && w && moved && w->left == 1 && !after) {
            printf("ok after: player %u%s\n", (unsigned)status.client.player.id, status.server ? ", hosting" : "");
            after = true;
        }
        if (!host) say_when_told(session);
        fflush(stdout);
        nap();
    }
}

// A host that ends its match, in a room with host migration, and quits at
// once: says the room's code and key first, and ends it when told, once the
// relay has its room. `early`, it ends it as soon as it has a room, which the
// relay may not know yet, and goes on as a host's frames do until stopped,
// since its goodbye to the relay is still on its way.
static int end_host(const bool early)
{
    static purr_game migrating;
    migrating = game;
    migrating.hash = 8;
    migrating.host_migration = true;
    purr_session *session = purr_session_create(&(purr_session_desc){.game = &migrating, .tick_rate = 60, .sample = sample});
    purr_transport network;
    if (!purr_platform_host_open(NULL, 0, &network)) return printf("FAIL: no room to host\n"), 1;
    purr_session_start(session, NULL, 0.0);
    purr_session_open(session, network);
    const double begin = clock_seconds();
    bool said = false;
    for (;;) {
        const double now = clock_seconds() - begin;
        if (now > 30.0) return printf(said ? "FAIL: not told to end the match within 30 seconds\n" : "FAIL: no room within 30 seconds\n"), 1;
        purr_session_update(session, now);
        char code[PURR_ROOM_CODE_LENGTH + 1];
        char key[PURR_ROOM_KEY_LENGTH + 1];
        purr_platform_room_code(code, sizeof code);
        purr_platform_room_key(key, sizeof key);
        if (!said && code[0] && key[0]) {
            printf("room %s key %s\n", code, key);
            said = true;
        }
        if (said && (early || told("end"))) {
            const double ending = clock_seconds();
            purr_session_end(session);
            printf("ended in %.0f ms\n", (clock_seconds() - ending) * 1000.0);
            if (!early) return 0; // Then quits: no time to say goodbye again
            for (;;) {
                (void)purr_platform_room_failed(); // As purr/host.h asks each frame, which moves the goodbye along
                nap();
            }
        }
        nap();
    }
}

// A player who missed the goodbye, going to the room again: says what the
// relay answered (see purr_platform_room_migrated).
static int migrate_to(const char *code, const char *key)
{
    purr_platform_room_migrate(code, key);
    const double begin = clock_seconds();
    while (clock_seconds() - begin < 30.0) {
        purr_transport network;
        purr_address server;
        const int answer = purr_platform_room_migrated(&network, &server);
        if (answer != 0) {
            printf("migrated %d\n", answer);
            return 0;
        }
        nap();
    }
    return printf("FAIL: no answer within 30 seconds\n"), 1;
}

// ---------------------------------------------------------------------------
// Echoes: straight on the room's transport

static int echo(const bool host, const char *code)
{
    purr_transport t;
    purr_address other = {0};
    if (host ? !purr_platform_room_host(NULL, &t) : !purr_platform_room_join(code, &t, &other)) {
        return printf("FAIL: no room\n"), 1;
    }
    const double begin = clock_seconds();
    bool said_code = false, found = !host; // A host learns the browser's address from its first datagram
    double found_at = 0.0;                 // ...and the echoes have 45 seconds from there
    static bool back[1201];
    int sizes_back = 0;
    uint8_t datagram[1500];
    double last_round = -1.0;
    for (;;) {
        const double now = clock_seconds() - begin;
        if (found && now - found_at > 45.0) {
            printf("FAIL: %d of 120 sizes came back within 45 seconds\n", sizes_back);
            return 1;
        }
        // rooms.mjs starts the browser that joins once the room is open, and
        // decides how long it may take: this only keeps a host it forgot
        // from running forever.
        if (!found && now > 300.0) return printf("FAIL: no one joined within 300 seconds\n"), 1;
        if (purr_platform_room_failed()) return printf("FAIL: the room failed\n"), 1;
        char room[PURR_ROOM_CODE_LENGTH + 1];
        purr_platform_room_code(room, sizeof room);
        if (host && !said_code && room[0]) {
            printf("room %s\n", room);
            said_code = true;
        }
        purr_address from;
        uint32_t n;
        while ((n = t.receive(t.self, &from, datagram, sizeof datagram)) != 0) {
            if (!found) {
                other = from;
                found = true;
                found_at = now;
                printf("connected\n");
            } else if (n >= 2 && datagram[0] == 0xee && n <= 1200 && !back[n]) {
                back[n] = true;
                sizes_back++;
            }
        }
        // Sizes 10, 20, ... 1200, again every half second until they're back:
        // the channel doesn't send anything twice
        if (found && now - last_round > 0.5) {
            last_round = now;
            for (uint32_t size = 10; size <= 1200; size += 10) {
                if (back[size]) continue;
                memset(datagram, (int)(size & 0xff), size);
                datagram[0] = 0xee;
                t.send(t.self, other, datagram, size);
            }
        }
        if (sizes_back == 120) {
            printf("ok: every size came back\n");
            fflush(stdout);
            t.close(t.self);
            return 0;
        }
        fflush(stdout);
        nap();
    }
}

// ---------------------------------------------------------------------------
// A host whose room can't be made (PURR_RELAY at an address nothing answers at, as CTest runs it): the room fails,
// and the match goes on on its port, where a player who connects to it after that plays

static int no_relay(void)
{
    me = 1;
    // A port no one has: one this machine's UDP takes, let go of for the host to take
    uint16_t port = 0;
    for (uint32_t i = 0; i < 64 && !port; i++) {
        const uint16_t tried = (uint16_t)(41000u + ((uint32_t)(clock_seconds() * 1000.0) + i * 97u) % 20000u);
        purr_transport probe;
        if (!purr_platform_udp_open_local(tried, &probe)) continue;
        probe.close(probe.self);
        port = tried;
    }
    if (!port) return printf("FAIL: no free UDP port\n"), 1;
    purr_transport network;
    if (!purr_platform_host_open(NULL, port, &network)) return printf("FAIL: can't host on port %u\n", (unsigned)port), 1;
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &game, .tick_rate = 60, .sample = sample});
    purr_session *player = purr_session_create(&(purr_session_desc){.game = &game, .tick_rate = 60, .sample = sample});
    purr_session_start(host, NULL, 0.0);
    purr_session_open(host, network);
    const double begin = clock_seconds();
    bool joining = false;
    for (;;) {
        const double now = clock_seconds() - begin;
        if (now > 30.0) return printf("FAIL: %s within 30 seconds\n", joining ? "the player didn't play" : "the room didn't fail"), 1;
        // As purr/host.h does each frame: a room that failed ends a match whose way in it was
        if (purr_platform_room_failed()) return printf("FAIL: the host's room failing ended its match\n"), 1;
        if (!joining && purrlay_failed()) {
            const char *why = purr_platform_room_why();
            if (!strstr(why, "didn't answer")) return printf("FAIL: the room failed because \"%s\"\n", why), 1;
            // The room is gone: the player connects to the port, which is still there
            purr_transport udp;
            purr_address server;
            if (!purr_platform_udp_open_local(0, &udp) || !purr_platform_resolve("127.0.0.1", port, &server)) {
                return printf("FAIL: the player has no UDP\n"), 1;
            }
            purr_session_join(player, udp, server, now);
            joining = true;
        }
        purr_session_update(host, now);
        if (joining) purr_session_update(player, now);
        for (purr_session *s = host; s; s = s == host && joining ? player : NULL) {
            purr_session_event event;
            while (purr_session_next_event(s, &event)) {
                if (event.kind == PURR_SESSION_DISCONNECTED_EVENT) {
                    return printf("FAIL: the %s's match ended, reason %d\n", s == host ? "host" : "player", (int)event.reason), 1;
                }
            }
        }
        const purr_session_status status = purr_session_status_of(host);
        if (!status.server || !status.open) return printf("FAIL: the host's match is no longer open\n"), 1;
        char room[PURR_ROOM_CODE_LENGTH + 1];
        purr_platform_room_code(room, sizeof room);
        if (room[0]) return printf("FAIL: a room that failed has the code %s\n", room), 1;
        const world *w = joining ? purr_session_world(player) : NULL;
        if (w && w->joined == 2 && purr_session_status_of(player).client.verified_tick > 30) {
            printf("ok: the match went on, open on port %u with no room, and a player joined it there\n", (unsigned)port);
            purr_session_destroy(player);
            purr_session_destroy(host);
            return 0;
        }
        nap();
    }
}

int main(const int argc, char **argv)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const char *mode = argc > 1 ? argv[1] : "";
    purr_platform_room_want(getenv("PURR_TEST_ROOM"));
    const char *code = argc > 2 ? argv[2] : "";
    if (strcmp(mode, "host") == 0) return play(true, NULL);
    if (strcmp(mode, "join") == 0 && argc > 2) return play(false, code);
    if (strcmp(mode, "busy-host") == 0) return busy(true, NULL);
    if (strcmp(mode, "busy-join") == 0 && argc > 2) return busy(false, code);
    if (strcmp(mode, "handover-host") == 0) return handover(true, NULL, 1);
    if (strcmp(mode, "end-host") == 0) return end_host(false);
    if (strcmp(mode, "end-host-early") == 0) return end_host(true);
    if (strcmp(mode, "migrate") == 0 && argc > 3) return migrate_to(code, argv[3]);
    if (strcmp(mode, "handover-join") == 0 && argc > 3) return handover(false, code, atoi(argv[3]));
    if (strcmp(mode, "echo-host") == 0) return echo(true, NULL);
    if (strcmp(mode, "host-no-relay") == 0) return no_relay();
    if (strcmp(mode, "echo-join") == 0 && argc > 2) return echo(false, code);
    printf("FAIL: run it with host, join <code>, echo-host or echo-join <code>\n");
    return 1;
}
