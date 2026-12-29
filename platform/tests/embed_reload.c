// A new build of the game taken in while its match is on the network the other program supplies (purr/embed.h):
// the embed loading the game's libraries from a folder, as the host purr builds for Unity's editor does, with this
// file standing for that program and its network. One end of each match is the embed and the other the engine's own
// client or server of the same game (tests/reload_game.c's, written again here so the test says when that end has
// the new code too: the other machine of a match has to be given the same build).
//
//   purr_platform_embed_reload <folder> <game> <the same layout, other code> <another layout>

#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <direct.h>
#define make_folder(path) _mkdir(path)
#define LIBRARY_SUFFIX ".dll"
#else
#include <dlfcn.h>
#include <sys/stat.h>
#include <unistd.h>
#define make_folder(path) mkdir(path, 0777)
#ifdef __APPLE__
#define LIBRARY_SUFFIX ".dylib"
#else
#define LIBRARY_SUFFIX ".so"
#endif
#endif

#include "purr/embed.h"
#include "purr/platform.h"
#include "purr/session.h"

static int failures;

#define CHECK(expr) \
    do { \
        if (!(expr)) { \
            printf("    %s:%d: check failed: %s\n", __FILE__, __LINE__, #expr); \
            failures++; \
        } \
    } while (0)

// ---------------------------------------------------------------------------
// The other end's game: reload_game.c's, whose tick adds what the test says (its RELOAD_TICK_STEP)

typedef struct world { uint32_t ticks; } world;

static uint32_t remote_step = 1u;

static void start(void *w, float dt, const void *scene, uint32_t seed)
{
    (void)dt;
    (void)scene;
    (void)seed;
    memset(w, 0, sizeof(world));
}

static void tick(void *w, const purr_jobs *jobs)
{
    (void)jobs;
    ((world *)w)->ticks += remote_step;
}

static void copy(void *to, const void *from) { memcpy(to, from, sizeof(world)); }
static uint64_t hash(const void *w) { return purr_hash_finish(((const world *)w)->ticks); }
static void player(void *w, purr_player_id id) { (void)w; (void)id; }

static uint8_t *pack(const void *w, const void *base, const uint8_t *need, uint32_t need_size, bool assets, uint32_t *size)
{
    (void)base;
    (void)need;
    (void)need_size;
    (void)assets;
    uint8_t *bytes = malloc(sizeof(world));
    if (!bytes) abort();
    memcpy(bytes, w, sizeof(world));
    *size = sizeof(world);
    return bytes;
}

static bool unpack(void *w, const void *base, const uint8_t *bytes, uint32_t size)
{
    (void)base;
    if (size != sizeof(world)) return false;
    memcpy(w, bytes, size);
    return true;
}

static const purr_game remote_game = {
    .hash = 4242,
    .world_size = sizeof(world),
    .start_size = 1,
    .start = start,
    .tick = tick,
    .copy_world = copy,
    .hash_world = hash,
    .pack_delta = pack,
    .unpack_delta = unpack,
    .player_joined = player,
    .player_left = player,
};

// ---------------------------------------------------------------------------
// The network between the two ends: every datagram arrives, a frame after it was sent

#define QUEUE 512u

typedef struct queue {
    uint32_t count;
    uint32_t sizes[QUEUE];
    uint8_t data[QUEUE][PURR_NET_MTU];
} queue;

static queue to_remote; // What the embed's match wrote
static uint8_t to_embed[1u << 20]; // ...and a batch for it, as the other program hands one in
static uint32_t to_embed_size;
static uint32_t to_embed_count;
static const purr_address embed_at = {.kind = PURR_ADDRESS_NETWORK, .host = 9000u, .port = 0u};
#define PEER 7u // The number this program knows the other machine by

static void remote_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    (void)to;
    const uint32_t padded = (size + 3u) & ~3u;
    if (!size || size > PURR_NET_MTU || to_embed_size + 8u + padded > sizeof to_embed) return;
    const uint32_t head[2] = {PEER, size};
    memcpy(to_embed + to_embed_size, head, sizeof head);
    memcpy(to_embed + to_embed_size + 8u, data, size);
    memset(to_embed + to_embed_size + 8u + size, 0, padded - size);
    to_embed_size += 8u + padded;
    to_embed_count++;
}

static uint32_t remote_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    while (to_remote.count) {
        const uint32_t size = to_remote.sizes[0];
        uint8_t first[PURR_NET_MTU];
        memcpy(first, to_remote.data[0], size);
        to_remote.count--;
        memmove(to_remote.sizes, to_remote.sizes + 1, to_remote.count * sizeof to_remote.sizes[0]);
        memmove(to_remote.data, to_remote.data + 1, (size_t)to_remote.count * PURR_NET_MTU);
        if (size > capacity) continue;
        memcpy(data, first, size);
        *from = embed_at;
        return size;
    }
    return 0u;
}

static purr_transport remote_transport(void)
{
    return (purr_transport){.self = &to_remote, .send = remote_send, .receive = remote_receive};
}

// ---------------------------------------------------------------------------
// The other program

static struct {
    purr_embed *e;
    purr_embed_input input;
    purr_embed_network state;
    purr_client *client; // The other machine, as a player of the match the embed hosts
    purr_server *server; // ...or as the host of the match the embed joined
    double now;
    uint32_t reloaded, over, problems; // What the embed's log said so far, by kind
    char last[1024];                   // ...and its last line of a build taking over
    uint32_t in_refused;               // Batches the embed didn't take whole
} bench;

static char said[4096]; // The last problem of the embed's log

static void hear(void)
{
    for (purr_embed_said line; purr_embed_log_next(bench.e, &line);) {
        printf("    [%u] %s\n", (unsigned)line.kind, line.text);
        if (line.kind == PURR_EMBED_LOG_PROBLEM) {
            bench.problems++;
            snprintf(said, sizeof said, "%s", line.text);
        }
        if (line.kind == PURR_EMBED_LOG_RELOADED || line.kind == PURR_EMBED_LOG_STARTED_OVER) {
            // A reload is progress; one that started the game over is something to know of
            CHECK(line.weight == (line.kind == PURR_EMBED_LOG_RELOADED ? PURR_EMBED_QUIET : PURR_EMBED_WARNING));
            if (line.kind == PURR_EMBED_LOG_RELOADED) bench.reloaded++;
            else bench.over++;
            snprintf(bench.last, sizeof bench.last, "%s", line.text);
        }
    }
}

// One frame of a 60th of a second, in the order purr/embed.h says
static void step(void)
{
    bench.now += 1.0 / 60.0;
    purr_embed_network_of(bench.e, &bench.state);
    if (to_embed_count) {
        const uint32_t took = purr_embed_network_in(bench.e, bench.state.serial, to_embed, to_embed_size);
        if (took != to_embed_count && bench.state.ask != PURR_EMBED_NETWORK_IDLE) bench.in_refused++;
        to_embed_size = to_embed_count = 0u;
    }
    purr_embed_frame(bench.e, 1.0f / 60.0f, &bench.input, 800.0f, 600.0f);
    uint32_t size = 0;
    const uint8_t *records = purr_embed_network_out(bench.e, &size);
    for (uint32_t at = 0; records && at + 8u <= size;) {
        uint32_t head[2];
        memcpy(head, records + at, sizeof head);
        if (!head[1] || head[1] > size - at - 8u) break;
        if (to_remote.count < QUEUE && head[1] <= PURR_NET_MTU) {
            to_remote.sizes[to_remote.count] = head[1];
            memcpy(to_remote.data[to_remote.count++], records + at + 8u, head[1]);
        }
        at += 8u + ((head[1] + 3u) & ~3u);
    }
    const uint32_t reloaded = bench.reloaded;
    hear();
    // The other machine was given the same build: its code is the new one's from the frame this one's is
    if (bench.reloaded != reloaded) remote_step = 2u;
    purr_embed_network_of(bench.e, &bench.state);
    if (bench.client) purr_client_update(bench.client, bench.now);
    if (bench.server) purr_server_update(bench.server, bench.now);
}

#define RUN_UNTIL(seconds, condition) \
    do { \
        const double run_until = bench.now + (seconds); \
        while (!(condition) && bench.now < run_until) step(); \
    } while (0)

static void run(const double seconds)
{
    RUN_UNTIL(seconds, false);
}

static purr_embed_status status(void)
{
    purr_embed_status s;
    purr_embed_status_of(bench.e, &s);
    return s;
}

// ---------------------------------------------------------------------------
// The folder purr writes the game's libraries to

static char folder[2048];

static bool copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    FILE *out = in ? fopen(to, "wb") : NULL;
    bool ok = out != NULL;
    char bytes[65536];
    size_t count;
    while (ok && (count = fread(bytes, 1, sizeof bytes, in)) > 0) ok = fwrite(bytes, 1, count, out) == count;
    if (in) fclose(in);
    if (out && fclose(out) != 0) ok = false;
    return ok;
}

// A build as purr publishes one: whole under another name, then renamed into place
static bool publish_in(const char *where, const char *library, const unsigned build)
{
    char part[2304], path[2304];
    snprintf(part, sizeof part, "%s/game-%u.part", where, build);
    snprintf(path, sizeof path, "%s/game-%u" LIBRARY_SUFFIX, where, build);
    remove(path);
    return copy_file(library, part) && rename(part, path) == 0;
}

static bool publish(const char *library, const unsigned build)
{
    return publish_in(folder, library, build);
}

static void (*before_start)(const char *library); // What a test does between the first build and the embed's start

static bool begin(const char *root, const char *name, const char *library, int argc, char **argv)
{
    memset(&bench, 0, sizeof bench);
    memset(&to_remote, 0, sizeof to_remote);
    to_embed_size = to_embed_count = 0u;
    remote_step = 1u;
    make_folder(root);
    snprintf(folder, sizeof folder, "%s/%s", root, name);
    make_folder(folder);
    for (unsigned build = 1; build <= 40; build++) { // What a run before this one left, of another purr by now
        char path[2304];
        snprintf(path, sizeof path, "%s/game-%u" LIBRARY_SUFFIX, folder, build);
        remove(path);
        snprintf(path, sizeof path, "%s/loaded-%u" LIBRARY_SUFFIX, folder, build);
        remove(path);
    }
    if (!publish(library, 1)) return false;
    if (before_start) before_start(library);
    bench.e = purr_embed_create(&(purr_embed_desc){.library_dir = folder, .argc = argc, .argv = argv});
    hear();
    return bench.e != NULL;
}

static void end(void)
{
    purr_client_destroy(bench.client);
    if (bench.server) purr_server_destroy(bench.server);
    purr_embed_destroy(bench.e);
}

static char program[] = "embed", network[] = "--network", bytes[] = "1200";

// The embed hosts, a player of another machine in its match: a build of the same layout takes over and the match
// goes on, on the same network; one that can't be carried over starts the game over, and the network is told
static void hosted(const char *root, const char *game, const char *again, const char *next)
{
    printf("hosted\n");
    char *argv[] = {program, network, bytes, (char *)"--start"};
    if (!begin(root, "hosted", game, 4, argv)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    CHECK(purr_embed_request(bench.e, PURR_REQUEST_OPEN, NULL, 7777u));
    run(0.2);
    CHECK(bench.state.supplied && bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.port == 7777u);
    const uint32_t serial = bench.state.serial;
    CHECK(serial != 0u);
    bench.client = purr_client_create(&(purr_client_desc){.game = &remote_game, .transport = remote_transport(),
                                                          .server = embed_at, .lead = 2},
                                      bench.now);
    RUN_UNTIL(5.0, purr_client_status_of(bench.client).state == PURR_SESSION_CONNECTED
                       && purr_client_status_of(bench.client).verified_tick > 40u);
    purr_client_status before = purr_client_status_of(bench.client);
    CHECK(before.state == PURR_SESSION_CONNECTED && before.verified_tick > 40u && before.resyncs == 0u);
    const world *had = purr_client_verified_world(bench.client);
    CHECK(had != NULL);
    const uint32_t ticks_before = had ? had->ticks : 0u;
    // Each tick so far added one: the world after n ticks says n
    CHECK(ticks_before == before.verified_tick);
    const uint32_t host_before = status().predicted_tick;
    CHECK(status().server && status().open && bench.reloaded == 0u && bench.over == 0u);

    // The same layout, other code (each tick adds two), with datagrams on their way both ways
    CHECK(publish(again, 2));
    RUN_UNTIL(3.0, bench.reloaded == 1u);
    CHECK(bench.reloaded == 1u && bench.over == 0u && bench.problems == 0u);
    CHECK(strcmp(bench.last, "purr: reloaded") == 0);
    // The network was asked nothing new: the same number, still hosting on the same port
    CHECK(bench.state.serial == serial && bench.state.ask == PURR_EMBED_NETWORK_HOST && bench.state.port == 7777u);
    run(1.0);
    const purr_client_status settled = purr_client_status_of(bench.client);
    const world *first = purr_client_verified_world(bench.client);
    const uint32_t first_ticks = first ? first->ticks : 0u;
    run(1.0);
    const purr_client_status after = purr_client_status_of(bench.client);
    const world *second = purr_client_verified_world(bench.client);
    const uint32_t second_ticks = second ? second->ticks : 0u;
    // The player never left: its match went on from the world it had, with the new code on both machines
    CHECK(settled.state == PURR_SESSION_CONNECTED && after.state == PURR_SESSION_CONNECTED);
    CHECK(after.player.id == before.player.id && after.cookie == before.cookie);
    CHECK(after.verified_tick >= settled.verified_tick + 50u);
    CHECK(second_ticks - first_ticks == 2u * (after.verified_tick - settled.verified_tick));
    // ...which is the old world gone on, not a new one: n ticks of one, then the rest of two
    CHECK(first_ticks > settled.verified_tick && first_ticks < 2u * settled.verified_tick - ticks_before + 2u);
    // The ticks it had predicted with the old code were put right by the host's, and none since
    CHECK(after.resyncs == settled.resyncs);
    CHECK(status().predicted_tick > host_before + 100u && status().server && status().open);
    CHECK(bench.state.serial == serial && bench.in_refused == 0u);
    printf("    the player's world was sent again %u time%s around the build\n", (unsigned)after.resyncs,
           after.resyncs == 1u ? "" : "s");

    // Another layout that says nothing of itself can't be carried over: the game starts over, saying why, and the
    // match that was on the network is over for both machines
    CHECK(publish(next, 3));
    RUN_UNTIL(3.0, bench.over == 1u);
    CHECK(bench.over == 1u && bench.reloaded == 1u);
    CHECK(strstr(bench.last, "started over: a build doesn't describe its data layout") != NULL);
    run(0.2);
    CHECK(bench.state.serial != serial && bench.state.ask == PURR_EMBED_NETWORK_IDLE);
    CHECK(status().predicted_tick < 60u && !status().open); // A match of its own, from its start
    RUN_UNTIL(8.0, purr_client_status_of(bench.client).state != PURR_SESSION_CONNECTED);
    CHECK(purr_client_status_of(bench.client).state != PURR_SESSION_CONNECTED);
    printf("    the player was told the match is over: reason %u\n", (unsigned)purr_client_status_of(bench.client).reason);
    end();
}

// The embed joined a match another machine hosts: the build takes over and it stays in the match, on the same
// connection
static void joined(const char *root, const char *game, const char *again)
{
    printf("joined\n");
    char *argv[] = {program, network, bytes, (char *)"--start"};
    if (!begin(root, "joined", game, 4, argv)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    bench.server = purr_server_create(&(purr_server_desc){.game = &remote_game, .transports = {remote_transport()}}, bench.now);
    CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "the host", 0u));
    run(0.1);
    CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN && strcmp(bench.state.text, "the host") == 0);
    const uint32_t serial = bench.state.serial;
    CHECK(purr_embed_network_peer(bench.e, serial, 0u, true));
    RUN_UNTIL(5.0, status().state == PURR_SESSION_CONNECTED && status().verified_tick > 40u);
    const purr_embed_status before = status();
    CHECK(before.state == PURR_SESSION_CONNECTED && !before.server && before.verified_tick > 40u && before.resyncs == 0u);

    CHECK(publish(again, 2));
    RUN_UNTIL(3.0, bench.reloaded == 1u);
    CHECK(bench.reloaded == 1u && bench.over == 0u && bench.problems == 0u);
    CHECK(bench.state.serial == serial && bench.state.ask == PURR_EMBED_NETWORK_JOIN && bench.state.connected);
    run(1.0);
    const purr_embed_status settled = status();
    run(1.0);
    const purr_embed_status after = status();
    // Still the same player of the same match, following the host's ticks, its world the host's with no help: the
    // code that makes it is the new build's, as the host's is
    CHECK(settled.state == PURR_SESSION_CONNECTED && after.state == PURR_SESSION_CONNECTED && !after.server);
    CHECK(after.player == before.player);
    CHECK(after.verified_tick >= settled.verified_tick + 50u);
    CHECK(after.resyncs == settled.resyncs);
    CHECK(bench.state.serial == serial && bench.state.connected && bench.in_refused == 0u);
    printf("    its world was sent again %u time%s around the build\n", (unsigned)after.resyncs, after.resyncs == 1u ? "" : "s");
    end();
}

// Another process of the same game (a second instance an engine starts from one project, as Godot's "run several
// instances" or a test of two machines does) has the folder's build loaded already, through its own copy of it: this
// one keeps a copy of its own, rather than write over the one that process has open, and starts
static void shared(const char *root, const char *game)
{
    printf("shared\n");
    char other[2304], held[2304];
    make_folder(root);
    snprintf(other, sizeof other, "%s/shared", root);
    make_folder(other);
    snprintf(held, sizeof held, "%s/loaded-1" LIBRARY_SUFFIX, other);
#ifdef _WIN32
    void *by_other = copy_file(game, held) ? (void *)LoadLibraryA(held) : NULL;
#else
    void *by_other = copy_file(game, held) ? dlopen(held, RTLD_NOW | RTLD_LOCAL) : NULL;
#endif
    CHECK(by_other != NULL);
    char *argv[] = {program, (char *)"--start"};
    CHECK(begin(root, "shared", game, 2, argv));
    if (bench.e) {
        run(0.2);
        CHECK(status().state == PURR_SESSION_CONNECTED && status().predicted_tick > 0u);
        end();
    }
#ifdef _WIN32
    if (by_other) FreeLibrary((HMODULE)by_other);
#else
    if (by_other) dlclose(by_other);
#endif
}

// A game of this process that never ended has its copy of the build loaded still, under the name the next one would
// give its own (what an editor is left with where a Play's end went wrong): the next one takes another name, starts,
// takes builds and starts over as any does, and the copy that was there is as it was
static char stuck[2304];
static void *stuck_library;

static void leave_loaded(const char *library)
{
#ifdef _WIN32
    snprintf(stuck, sizeof stuck, "%s/loaded-1-%lu" LIBRARY_SUFFIX, folder, (unsigned long)GetCurrentProcessId());
    stuck_library = copy_file(library, stuck) ? (void *)LoadLibraryA(stuck) : NULL;
#else
    snprintf(stuck, sizeof stuck, "%s/loaded-1-%lu" LIBRARY_SUFFIX, folder, (unsigned long)getpid());
    stuck_library = copy_file(library, stuck) ? dlopen(stuck, RTLD_NOW | RTLD_LOCAL) : NULL;
#endif
}

static void taken(const char *root, const char *game, const char *again)
{
    printf("taken\n");
    char *argv[] = {program, (char *)"--start"};
    before_start = leave_loaded;
    const bool began = begin(root, "taken", game, 2, argv);
    before_start = NULL;
    CHECK(stuck_library != NULL);
    CHECK(began);
    if (began) {
        run(0.2);
        CHECK(status().state == PURR_SESSION_CONNECTED && status().predicted_tick > 0u);
        CHECK(publish(again, 2));
        RUN_UNTIL(3.0, bench.reloaded == 1u);
        CHECK(bench.reloaded == 1u && bench.over == 0u && bench.problems == 0u);
        char ask[2304]; // A full reload, which opens the copy again
        snprintf(ask, sizeof ask, "%s/restart", folder);
        FILE *asked = fopen(ask, "wb");
        if (asked) fclose(asked);
        RUN_UNTIL(3.0, bench.over == 1u);
        CHECK(bench.over == 1u && bench.problems == 0u);
        end();
    }
#ifdef _WIN32
    if (stuck_library) {
        const void *(*still)(void) = NULL;
        const FARPROC found = GetProcAddress((HMODULE)stuck_library, "purr_host_library");
        if (found) memcpy(&still, &found, sizeof still);
        CHECK(still && still() != NULL);
        FreeLibrary((HMODULE)stuck_library);
    }
#else
    if (stuck_library) dlclose(stuck_library);
#endif
    remove(stuck);
}

#ifdef _WIN32
// A build another program holds as it comes, as an antivirus does that looks at a new library first: waited for, at
// the start and while the game runs, and said once, with why and what to do, where it is never let go
static HANDLE holding;

static void hold(const unsigned build)
{
    char path[2304];
    snprintf(path, sizeof path, "%s/game-%u" LIBRARY_SUFFIX, folder, build);
    holding = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL);
    CHECK(holding != INVALID_HANDLE_VALUE);
}

static DWORD WINAPI let_go_soon(void *unused)
{
    (void)unused;
    Sleep(300);
    CloseHandle(holding);
    return 0;
}

static HANDLE letting_go;

static void hold_a_moment(const char *library)
{
    (void)library;
    hold(1);
    letting_go = CreateThread(NULL, 0, let_go_soon, NULL, 0, NULL);
}

static void hold_for_good(const char *library)
{
    (void)library;
    hold(1);
}

static void run_for_real(const DWORD ms)
{
    const ULONGLONG until = GetTickCount64() + ms;
    while (GetTickCount64() < until) {
        step();
        Sleep(10);
    }
}

// Until that many builds were taken and problems said, or 20 seconds of it: how soon is the machine's
static void run_until(const uint32_t reloaded, const uint32_t problems)
{
    const ULONGLONG until = GetTickCount64() + 20000u;
    while ((bench.reloaded < reloaded || bench.problems < problems) && GetTickCount64() < until) {
        step();
        Sleep(10);
    }
}

static void held(const char *root, const char *game, const char *again)
{
    printf("held\n");
    char *argv[] = {program, (char *)"--start"};
    before_start = hold_a_moment;
    const bool began = begin(root, "held", game, 2, argv);
    before_start = NULL;
    WaitForSingleObject(letting_go, INFINITE);
    CloseHandle(letting_go);
    CHECK(began);
    if (!began) return;
    CHECK(publish(again, 2));
    hold(2); // Before the frame that would look
    run_for_real(500);
    CHECK(bench.reloaded == 0u && bench.over == 0u && bench.problems == 0u);
    CHECK(status().state == PURR_SESSION_CONNECTED);
    CloseHandle(holding);
    run_until(1u, 0u);
    CHECK(bench.reloaded == 1u && bench.problems == 0u);
    CHECK(publish(game, 3));
    hold(3);
    run_until(1u, 1u);
    run_for_real(500);
    CHECK(bench.reloaded == 1u && bench.problems == 1u); // Said once, and the game goes on
    CHECK(status().state == PURR_SESSION_CONNECTED);
    CloseHandle(holding);
    CHECK(publish(game, 4)); // ...with the next build taken
    run_until(2u, 1u);
    CHECK(bench.reloaded == 2u && bench.problems == 1u);
    end();

    before_start = hold_for_good;
    CHECK(!begin(root, "held", game, 2, argv));
    before_start = NULL;
    CloseHandle(holding);
    CHECK(strstr(said, "game-1.dll") && strstr(said, "another program has it open (Windows error 32)")
          && strstr(said, "Delete that file and build the game again"));
}

// The copy of a build that runs, looked at as it's made by a thread that stops the game's meanwhile. `inherited`: how
// many of the files open just then in the test's folder a program started just then would hold. The copy is then open to
// be written by "another program" for a moment, as it is loaded
static struct {
    HANDLE game;  // The thread that copies and loads
    unsigned build;
    char folder[2304]; // The test's, as the system names a file open in it
    bool caught;
    unsigned open, inherited;
    atomic_bool let_go, give_up;
} watched;

static DWORD WINAPI watch_copy(void *unused)
{
    (void)unused;
    char path[2304];
    snprintf(path, sizeof path, "%s/loaded-%u-%lu" LIBRARY_SUFFIX, folder, watched.build, (unsigned long)GetCurrentProcessId());
    const size_t length = strlen(watched.folder);
    while (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) {
        if (watched.give_up) return 0;
    }
    if (SuspendThread(watched.game) == (DWORD)-1) return 0;
    CONTEXT stopped = {.ContextFlags = CONTEXT_CONTROL};
    GetThreadContext(watched.game, &stopped); // It has stopped once this has answered
    for (uintptr_t h = 4u; h < 0x4000u; h += 4u) {
        char name[2304];
        DWORD flags = 0;
        if (!GetHandleInformation((HANDLE)h, &flags) || GetFileType((HANDLE)h) != FILE_TYPE_DISK) continue;
        const DWORD n = GetFinalPathNameByHandleA((HANDLE)h, name, sizeof name, 0);
        if (n < length || n >= sizeof name || _strnicmp(name, watched.folder, length) != 0) continue;
        watched.open++;
        if (flags & HANDLE_FLAG_INHERIT) watched.inherited++;
    }
    const DWORD all = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE copy = CreateFileA(path, GENERIC_WRITE, all, NULL, OPEN_EXISTING, 0, NULL);
    ResumeThread(watched.game);
    watched.caught = watched.open > 0u && copy != INVALID_HANDLE_VALUE;
    Sleep(300);
    if (copy != INVALID_HANDLE_VALUE) CloseHandle(copy);
    watched.let_go = true;
    return 0;
}

static void copied(const char *root, const char *game, const char *again)
{
    printf("copied\n");
    char *argv[] = {program, (char *)"--start"};
    CHECK(begin(root, "copied", game, 2, argv));
    if (!bench.e) return;
    DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &watched.game, 0, FALSE,
                    DUPLICATE_SAME_ACCESS);
    HANDLE in = CreateFileA(folder, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    CHECK(GetFinalPathNameByHandleA(in, watched.folder, sizeof watched.folder, 0) != 0u);
    CloseHandle(in);
    unsigned caught = 0;
    // A copy is made in a millisecond: the thread comes too late for some
    for (unsigned build = 2; build <= 16u && caught < 3u; build++) {
        char first[2304], second[2304];
        snprintf(first, sizeof first, "%s/loaded-%u-%lu" LIBRARY_SUFFIX, folder, build, (unsigned long)GetCurrentProcessId());
        snprintf(second, sizeof second, "%s/loaded-%u-%lu-2" LIBRARY_SUFFIX, folder, build, (unsigned long)GetCurrentProcessId());
        DeleteFileA(first); // An earlier run's, of this very process number
        DeleteFileA(second);
        watched.build = build;
        watched.caught = watched.let_go = watched.give_up = false;
        watched.open = watched.inherited = 0u;
        HANDLE watching = CreateThread(NULL, 0, watch_copy, NULL, 0, NULL);
        CHECK(watching != NULL);
        CHECK(publish(build % 2u ? game : again, build));
        run_until(build - 1u, 0u);
        const bool waited = watched.let_go;
        watched.give_up = true;
        WaitForSingleObject(watching, INFINITE);
        CloseHandle(watching);
        CHECK(bench.reloaded == build - 1u && bench.over == 0u && bench.problems == 0u);
        if (!watched.caught) continue;
        caught++;
        CHECK(watched.inherited == 0u);
        CHECK(waited); // It's taken once it was let go...
        CHECK(GetFileAttributesA(second) == INVALID_FILE_ATTRIBUTES); // ...from the copy that was made
    }
    CHECK(caught > 0u);
    CloseHandle(watched.game);
    end();
}
#endif

// Calling purr_embed_reload_check wakes the reload check on the very next frame (without waiting for the 0.1 s poll)
static void prompt_check(const char *root, const char *game, const char *again)
{
    printf("prompt_check\n");
    char *argv[] = {program, (char *)"--start"};
    if (!begin(root, "prompt_check", game, 2, argv)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    run(0.2);
    CHECK(status().state == PURR_SESSION_CONNECTED && bench.reloaded == 0u);
    CHECK(publish(again, 2));
    purr_embed_reload_check(bench.e);
    purr_embed_frame(bench.e, 0.001f, &bench.input, 800.0f, 600.0f);
    hear();
    CHECK(bench.reloaded == 1u && bench.over == 0u && bench.problems == 0u);
    end();
}

// The schema is the build's that runs, though the host asks for it only when a packet says another layout: a build of
// the same layout comes and goes unasked in between, and the one after it can load where the first was
static void described(const char *root, const char *game, const char *again, const char *next)
{
    printf("described\n");
    char *argv[] = {program, (char *)"--start"};
    if (!begin(root, "described", game, 2, argv)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    run(0.2);
    static const char *const says[] = {"hash 4242 step 1", "hash 4242 step 2", "hash 4343 step 1"};
    CHECK(strcmp(purr_embed_schema(bench.e, NULL), says[0]) == 0);
    unsigned build = 1;
    for (unsigned round = 0; round < 4; round++) {
        const char *const comes[] = {again, next, game};
        for (unsigned i = 0; i < 3; i++) {
            const uint32_t taken = bench.reloaded + bench.over;
            char gone[2304];
            snprintf(gone, sizeof gone, "%s/game-%u" LIBRARY_SUFFIX, folder, build);
            CHECK(publish(comes[i], ++build));
            purr_embed_reload_check(bench.e);
            RUN_UNTIL(3.0, bench.reloaded + bench.over != taken);
            CHECK(bench.reloaded + bench.over == taken + 1u);
            remove(gone);
            if (i == 0) continue;
            uint32_t size = 0;
            const char *schema = purr_embed_schema(bench.e, &size);
            const char *want = says[i == 1 ? 2 : 0];
            CHECK(schema && size == strlen(want) && strcmp(schema, want) == 0);
        }
    }
    end();
}

// Newer builds are taken from `dir`, "" for library_dir again
static void take_from(const char *dir)
{
    char line[2400];
    snprintf(line, sizeof line, "from\t%s", dir);
    CHECK(purr_embed_edits_take(bench.e, line));
}

// Builds held back (purr_embed_edits_take's `from`): what purr writes to library_dir waits, what the program puts in its own
// folder is taken, and back on library_dir the newest is, however many came and went, unless it is what runs
static void held_back(const char *root, const char *game, const char *again)
{
    printf("held_back\n");
    char *argv[] = {program, (char *)"--start"};
    if (!begin(root, "held_back", game, 2, argv)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    char aside[2304], gone[2304];
    snprintf(aside, sizeof aside, "%s/aside", folder);
    make_folder(aside);
    for (unsigned build = 1; build <= 2; build++) {
        snprintf(gone, sizeof gone, "%s/game-%u" LIBRARY_SUFFIX, aside, build);
        remove(gone);
    }
    snprintf(gone, sizeof gone, "%s/game-5" LIBRARY_SUFFIX, folder);
    remove(gone);
    run(0.2);
    take_from(""); // Nothing is held: nothing to go back from
    take_from(aside);
    CHECK(publish(again, 2));
    run(0.5);
    CHECK(bench.reloaded == 0u);
    CHECK(publish_in(aside, again, 1));
    CHECK(purr_embed_edits_take(bench.e, "look"));
    run(0.1);
    CHECK(bench.reloaded == 1u);

    // Back, where the newest is the one that runs: nothing is taken again
    take_from("");
    run(0.5);
    CHECK(bench.reloaded == 1u);

    // Held again with nothing put in the folder, and purr keeps its last builds alone: 3 and 4 are gone
    remove(gone);
    snprintf(gone, sizeof gone, "%s/game-1" LIBRARY_SUFFIX, aside);
    remove(gone);
    take_from(aside);
    CHECK(publish(game, 5));
    run(0.5);
    CHECK(bench.reloaded == 1u);
    take_from("");
    run(0.2);
    CHECK(bench.reloaded == 2u);

    // A build taken from the folder goes as library_dir's own comes back, and what runs last starts over too
    take_from(aside);
    CHECK(publish_in(aside, again, 1));
    run(0.3);
    CHECK(bench.reloaded == 3u);
    CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    run(0.2);
    take_from("");
    run(0.3);
    CHECK(bench.reloaded == 4u && bench.over == 0u && bench.problems == 0u);
    take_from(aside); // Ends while held
    end();
}

static uint32_t input_field(const uint32_t offset)
{
    uint32_t size = 0, bits = 0;
    const uint8_t *field = purr_embed_read_local_field(bench.e, 0u, offset, 0u, 0u, &size);
    CHECK(field && size == 4u);
    if (field && size == 4u) memcpy(&bits, field, sizeof bits);
    return bits;
}

// The input the program set last (reload_game.c's Aim) is what's sent on with each build that comes in, and after a full
// restart, without its being set again: by its fields' names in a build of another layout, whose new one has its default
static void given(const char *root, const char *game, const char *again, const char *next)
{
    printf("given\n");
    char *argv[] = {program, (char *)"--start"};
    if (!begin(root, "given", game, 2, argv)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    run(0.2);
    const struct { float yaw; int32_t shots; } aim = {40.0f, 3};
    uint32_t yaw, range;
    memcpy(&yaw, &aim, sizeof yaw);
    memcpy(&range, &(float){7.0f}, sizeof range);
    CHECK(purr_embed_local_value(bench.e, 0u, 0u, 0u, &aim, sizeof aim));
    CHECK(input_field(0u) == yaw && input_field(4u) == 3u);
    CHECK(publish(again, 2));
    RUN_UNTIL(3.0, bench.reloaded == 1u);
    CHECK(bench.reloaded == 1u && input_field(0u) == yaw && input_field(4u) == 3u);
    CHECK(publish(next, 3));
    RUN_UNTIL(3.0, bench.over == 1u);
    CHECK(bench.over == 1u && input_field(0u) == range && input_field(4u) == yaw && input_field(8u) == 3u);
    char ask[2304];
    snprintf(ask, sizeof ask, "%s/restart", folder);
    FILE *asked = fopen(ask, "wb");
    if (asked) fclose(asked);
    RUN_UNTIL(3.0, bench.over == 2u);
    CHECK(bench.over == 2u && input_field(0u) == range && input_field(4u) == yaw && input_field(8u) == 3u);
    CHECK(bench.problems == 0u);
    end();
}

// A build that comes in, or starts the game over, leaves this machine in what it was in: in no match where it was in
// none, with no player of its own where it had none, and on its way back to the match it had joined
static void stays(const char *root, const char *game, const char *again, const char *next)
{
    printf("stays\n");
    char *none[] = {program, network, bytes};
    if (!begin(root, "stays", game, 3, none)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    run(0.2);
    CHECK(status().state == PURR_SESSION_OFFLINE && !status().server);
    CHECK(publish(again, 2));
    RUN_UNTIL(3.0, bench.reloaded == 1u);
    run(0.2);
    CHECK(bench.reloaded == 1u && status().state == PURR_SESSION_OFFLINE && !status().server);
    CHECK(publish(next, 3));
    RUN_UNTIL(3.0, bench.over == 1u);
    run(0.2);
    CHECK(bench.over == 1u && status().state == PURR_SESSION_OFFLINE && !status().server);
    // In a match and out of it again: the same
    CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, 0u));
    run(0.2);
    CHECK(status().state == PURR_SESSION_CONNECTED && status().player == 1u);
    CHECK(purr_embed_request(bench.e, PURR_REQUEST_LEAVE, NULL, 0u));
    CHECK(publish(game, 4));
    RUN_UNTIL(3.0, bench.over == 2u);
    run(0.2);
    CHECK(bench.over == 2u && status().state == PURR_SESSION_OFFLINE && !status().server);
    // A match with no player here goes on with none, and starts over with none
    CHECK(purr_embed_request(bench.e, PURR_REQUEST_START, NULL, PURR_START_UNPLAYED));
    run(0.2);
    CHECK(status().server && status().player == 0u);
    CHECK(publish(again, 5));
    RUN_UNTIL(3.0, bench.reloaded == 2u);
    run(0.2);
    CHECK(bench.reloaded == 2u && status().state == PURR_SESSION_CONNECTED && status().server && status().player == 0u);
    CHECK(publish(next, 6));
    RUN_UNTIL(3.0, bench.over == 3u);
    run(0.2);
    CHECK(bench.over == 3u && status().state == PURR_SESSION_CONNECTED && status().server && status().player == 0u);
    // One it joined is asked for again, where it was
    CHECK(purr_embed_request(bench.e, PURR_REQUEST_JOIN, "the host", 0u));
    run(0.1);
    const uint32_t serial = bench.state.serial;
    CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN && status().state == PURR_SESSION_CONNECTING);
    CHECK(publish(game, 7));
    RUN_UNTIL(3.0, bench.over == 4u);
    run(0.1);
    CHECK(bench.over == 4u && !status().server && status().state == PURR_SESSION_CONNECTING);
    CHECK(bench.state.ask == PURR_EMBED_NETWORK_JOIN && bench.state.serial != serial && strcmp(bench.state.text, "the host") == 0);
    CHECK(bench.problems == 0u);
    end();

    // A program that starts with no player of its own, as its command line says
    char *server[] = {program, network, bytes, (char *)"--host", (char *)"--no-player"};
    CHECK(begin(root, "stays", game, 5, server));
    if (!bench.e) return;
    run(0.2);
    CHECK(status().server && status().open && status().player == 0u);
    CHECK(publish(next, 2));
    RUN_UNTIL(3.0, bench.over == 1u);
    run(0.2);
    CHECK(status().server && status().open && status().player == 0u && bench.state.ask == PURR_EMBED_NETWORK_HOST);
    end();
}

// Two builds made before the embed looks again (a program at a breakpoint): purr takes the older ones away after each, so
// the number after the one that runs is missing. The newest is taken, and later ones too.
static void missed(const char *root, const char *game, const char *again)
{
    printf("missed\n");
    char *argv[] = {program, (char *)"--start"};
    if (!begin(root, "missed", game, 2, argv)) {
        CHECK(!"the embed started from the folder's build");
        return;
    }
    run(0.2);
    char gone[2304];
    snprintf(gone, sizeof gone, "%s/game-1" LIBRARY_SUFFIX, folder);
    remove(gone);
    CHECK(publish(again, 3));
    RUN_UNTIL(2.0, bench.reloaded == 1u);
    CHECK(bench.reloaded == 1u);
    snprintf(gone, sizeof gone, "%s/game-3" LIBRARY_SUFFIX, folder);
    remove(gone);
    CHECK(publish(game, 40)); // However many were missed
    RUN_UNTIL(2.0, bench.reloaded == 2u);
    CHECK(bench.reloaded == 2u);
    CHECK(publish(again, 12)); // An older one isn't gone back to
    run(0.5);
    CHECK(bench.reloaded == 2u && bench.over == 0u && bench.problems == 0u);
    end();
}

int main(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "purr_platform_embed_reload <folder> <game> <the same layout, other code> <another layout>\n");
        return 2;
    }
    hosted(argv[1], argv[2], argv[3], argv[4]);
    joined(argv[1], argv[2], argv[3]);
    shared(argv[1], argv[2]);
    prompt_check(argv[1], argv[2], argv[3]);
    held_back(argv[1], argv[2], argv[3]);
    missed(argv[1], argv[2], argv[3]);
    described(argv[1], argv[2], argv[3], argv[4]);
    taken(argv[1], argv[2], argv[3]);
    given(argv[1], argv[2], argv[3], argv[4]);
    stays(argv[1], argv[2], argv[3], argv[4]);
#ifdef _WIN32
    held(argv[1], argv[2], argv[3]);
    copied(argv[1], argv[2], argv[3]);
#endif
    printf(failures ? "FAILED: %d check%s\n" : "ok\n", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
