// What a client's update costs in a kind of game (perf_predict.purr), where it predicts everything (ALL), what's within 25
// units of its player (RANGE) or what is its own (OWNED), over a network. Each is played with the other player far away and
// beside this one, who presses the same thing all along (every guess is right) and another each tick (every guess is wrong).
//
//     purr_perf_predict_<kind>_<mode> [units] [rounds] [frames] [latency, ms each way] [threads] [check] [apart]
//
// The cases are played in turn, `rounds` times, and the best round of each is told: what else the machine did then is in the
// others. The mean of an update is what a game pays, and the 95th in a hundred says how even it is. `run` and `again` are ticks
// for each confirmed one. `match` is the server's last hash and `sure` that of each confirmed world the client had: they are
// the same before and after a change that only makes this faster, and so is `guess`, of each predicted one, unless it changes
// how old what isn't predicted may be. `drawn` is the mean of what a view that reads every unit costs a frame, on top.
//
// SHARDS runs the root and two regions together. Far is in the interior, beside is two units from the border.
// Times include every shard the machine follows. Tick counters, sure and guess are its home's. Match hashes all shards.
//
// `threads`, but for 0: the client's ticks run on the machine's threads, as an engine's do. `check`, but for 0: with no clock,
// so nothing goes by the machine's speed. Only then are the hashes the same each time, and the times are not to be read.
//
// `apart`: the field is this many times as wide. Fewer of the same units are within the range. It's 1 but for the two of
// physics, which have 2400 bodies at 2: about a tenth of them are near. With `600 3 200 40 0 0 1` nearly all are.
//
// A machine too slow for a case stops at it and says so: ticks that take longer than a client may spend on them give it input
// delay (purr_prediction), and with enough of that it predicts nothing, which is another thing than what's measured.

#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/platform.h"
#include "purr/session.h"
#include "purr/time.h"
#ifdef BENCH_SHARDS
#include "purr/shards.h"
#include "purr/shard_client.h"
#endif

#define MUST(condition) \
    do { \
        if (!(condition)) { \
            printf("%s:%d: %s\n", __FILE__, __LINE__, #condition); \
            exit(1); \
        } \
    } while (0)

enum { WARMUP = 200, CASES = 4 };

typedef struct cost {
    double mean, median, late, drawn, run, again, kept;
    uint64_t match, sure, guess;
} cost;

typedef struct machine {
    purr_local local;
    purr_views views;
#ifdef BENCH_SHARDS
    purr_loopback *net;
    purr_shard_client *shards;
#endif
    bool other; // The other player's
} machine;

static bool restless;
static float wide;

static void sample(void *user, const uint32_t tick, void *input)
{
    const float way = (tick / 40u) & 1u ? 1.0f : -1.0f;
    *(Controls *)input = (Controls){.move = ((const machine *)user)->other ? purr_f2(restless && tick & 1u ? 1.0f : 0.0f, 0.0f) : purr_f2(way, 0.0f)};
}

static void correct(void *user, const purr_view_correction *correction)
{
    purr_local_correct(&((machine *)user)->local, correction);
}

#ifdef BENCH_SHARDS
static void transports(void *user, uint32_t shard, purr_transport out[2])
{
    out[0] = purr_loopback_endpoint(user, 1u + shard);
}

static bool reach(void *user, uint32_t shard, uint64_t match, purr_transport *transport, purr_address *server)
{
    (void)match;
    machine *m = user;
    *transport = purr_loopback_endpoint(m->net, (m->other ? 200u : 100u) + shard);
    *server = purr_loopback_address(1u + shard);
    return true;
}
#endif

static purr_client *update(machine *m, purr_client *client, double now)
{
#ifdef BENCH_SHARDS
    (void)client;
    purr_shard_client_update(m->shards, now);
    return purr_shard_client_home(m->shards);
#else
    (void)m;
    purr_client_update(client, now);
    return client;
#endif
}

static int by_size(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static cost play(const int32_t units, const float apart, const int frames, const double latency, const purr_jobs *jobs, const bool check)
{
    uint64_t *times = calloc((size_t)frames, sizeof *times);
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latency});
    // 4 square units each: about 625 within the range, wherever its player is
    float side = 1.0f;
    while (side * side < (float)units) side += 1.0f;
#ifdef BENCH_SHARDS
    const double extent = side * wide;
    purr_shards *server = purr_shards_create(&(purr_shards_desc){.game = &purr_game_api, .tick_rate = 60,
        .world = {{-extent, -extent, 0}, {extent, extent, 0}}, .split = {2, 1, 1}, .transports = transports, .user = net}, now);
    MUST(times && server);
    purr_world *world = (purr_world *)(uintptr_t)purr_shards_world(server, 0);
#else
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    MUST(times && server);
    purr_world *world = (purr_world *)(uintptr_t)purr_server_world(server);
#endif
    world->Field.wanted = units;
    world->Field.side = side * wide;
    world->Field.apart = apart;
    purr_client *clients[2] = {0};
    static machine machines[2];
    for (uint32_t i = 0; i < 2u; i++) {
        purr_local_init(&machines[i].local);
        machines[i].other = i != 0;
    }
    purr_client_status from = {0};
    cost out = {0};
    uint64_t slowest = 0;
    for (int f = -WARMUP; f < frames; f++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
#ifdef BENCH_SHARDS
        purr_shards_update(server, now);
#else
        purr_server_update(server, now);
#endif
        for (uint32_t i = 0; i < 2u; i++) {
            if (clients[i] || f < -WARMUP + (int)i * 40) continue; // One after the other: the first is the first player
            purr_client_desc desc = {.game = &purr_game_api,
                .server = purr_loopback_address(1), .sample = sample, .user = &machines[i], .lead = 2, .correct_views = i ? NULL : correct,
                .now_ns = check ? NULL : purr_time_now_ns, .jobs = i ? NULL : jobs};
#ifdef BENCH_SHARDS
            machines[i].net = net;
            desc.transport = purr_loopback_endpoint(net, 100u + i * 100u);
            machines[i].shards = purr_shard_client_create(&(purr_shard_client_desc){.client = desc, .reach = reach, .user = &machines[i]}, now);
            MUST(machines[i].shards);
            clients[i] = purr_shard_client_home(machines[i].shards);
#else
            desc.transport = purr_loopback_endpoint(net, 2u + i);
            clients[i] = purr_client_create(&desc, now);
#endif
            MUST(clients[i]);
        }
        if (clients[1]) clients[1] = update(&machines[1], clients[1], now);
#ifdef BENCH_COMMANDS
        if (clients[1] && purr_client_status_of(clients[1]).state == PURR_SESSION_CONNECTED) {
            machine *m = &machines[1];
            purr_local_set_session(&m->local, PURR_SESSION_CONNECTED, purr_client_status_of(clients[1]).player, 0, false, false, "");
            m->local.Orders.send = true;
            purr_frame(purr_client_world(clients[1]), NULL, 1, NULL, NULL, 1, &m->local, &m->views);
            uint32_t size = 0;
            const uint8_t *bytes = purr_local_command(&m->local, 0, &size);
            if (bytes) {
                MUST(purr_client_send_command(clients[1], bytes, size));
                purr_local_command_sent(&m->local, 0);
            } else MUST(f < 0);
        }
#endif
        if (!f) from = purr_client_status_of(clients[0]);
        const uint64_t began = purr_time_now_ns();
        clients[0] = update(&machines[0], clients[0], now);
        const uint64_t updated = purr_time_now_ns();
#ifdef BENCH_SHARDS
        const purr_client_status status = purr_client_status_of(clients[0]);
        purr_local_set_session(&machines[0].local, status.state, status.player, 0, false, false, "");
        purr_view_worlds more[PURR_SESSION_VIEWS];
        uint32_t ids[PURR_SESSION_VIEWS];
        const uint32_t n = purr_shard_client_views(machines[0].shards, more, ids, PURR_SESSION_VIEWS);
        purr_frame_shards(more, n);
#endif
        const purr_view_worlds v = purr_client_view(clients[0]);
        purr_local_frame_time(&machines[0].local, 1.0f / 60.0f);
        purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &machines[0].local, &machines[0].views);
        purr_client_mark_presented(clients[0]);
#ifdef BENCH_SHARDS
        purr_shard_client_mark_presented(machines[0].shards);
#endif
        if (f < 0) continue;
        times[f] = updated - began;
        if (times[f] > slowest) slowest = times[f];
        out.mean += (double)times[f];
        out.drawn += (double)(purr_time_now_ns() - updated);
        if (!check) continue;
        out.guess = out.guess * 0x9e3779b97f4a7c15u + purr_world_hash(purr_client_world(clients[0]));
        out.sure = out.sure * 0x9e3779b97f4a7c15u + purr_world_hash(purr_client_verified_world(clients[0]));
    }
    const purr_client_status to = purr_client_status_of(clients[0]);
    MUST(to.state == PURR_SESSION_CONNECTED);
    MUST(!to.resyncs && purr_client_status_of(clients[1]).resyncs == 0);
    if (to.predicted_tick <= to.verified_tick) {
        printf("%s %s with %d units: the client predicts no tick at the end, with %u ticks of input delay, for a slow update of %.1f ms.%s\n",
               KIND, MODE, (int)units, (unsigned)to.delay_ticks, (double)slowest * 1e-6,
               check ? "" : " This machine is too slow for it, or was busy: run it again, or with fewer units.");
        exit(1);
    }
    qsort(times, (size_t)frames, sizeof *times, by_size);
    const double ticks = to.verified_tick - from.verified_tick;
    out.mean *= 1e-6 / frames;
    out.drawn *= 1e-6 / frames;
    out.median = (double)times[frames / 2] * 1e-6;
    out.late = (double)times[frames * 95 / 100] * 1e-6;
    out.run = (to.run_ticks - from.run_ticks) / ticks;
    out.again = (to.again_ticks - from.again_ticks) / ticks;
    out.kept = (to.near_kept - from.near_kept) / ticks;
#ifdef BENCH_SHARDS
    MUST(purr_shard_client_home_shard(machines[0].shards) && from.state == PURR_SESSION_CONNECTED && ticks > 0);
    MUST(purr_shards_count(server) == 3 && (apart != 0 || purr_shard_client_joins(machines[0].shards) >= 3));
    for (uint32_t i = 0; i < purr_shards_count(server); i++)
        out.match = out.match * 0x9e3779b97f4a7c15u + purr_world_hash(purr_shards_world(server, i));
#else
    out.match = purr_world_hash(purr_server_world(server));
#endif
    for (uint32_t i = 0; i < 2u; i++) {
#ifdef BENCH_SHARDS
        purr_shard_client_destroy(machines[i].shards);
#else
        purr_client_destroy(clients[i]);
#endif
        purr_local_free(&machines[i].local);
    }
#ifdef BENCH_SHARDS
    purr_shards_destroy(server);
#else
    purr_server_destroy(server);
#endif
    purr_loopback_destroy(net);
    free(times);
    return out;
}

int main(const int argc, char **argv)
{
    static const struct { const char *kind; int32_t units; float wide; } sizes[] = {{"SHARDS", 20000, 1.0f}, {"CROWD", 800, 1.0f}, {"SHOTS", 1000, 1.0f},
        {"PHYSICS", 2400, 2.0f}, {"PHYSICS2D", 2400, 2.0f}, {"JOINTS", 2400, 2.0f}, {"JOINTS2D", 2400, 2.0f}, {"LOOT", 600, 1.0f}, {"LISTS", 1000, 1.0f}, {"TASKS", 1000, 1.0f},
        {"CENSUS", 1000, 1.0f}, {"HIDDEN", 80, 1.0f}, {"COMMANDS", 1000, 1.0f}};
    int32_t units = argc > 1 ? atoi(argv[1]) : 0;
    wide = 1.0f;
    for (uint32_t i = 0; i < sizeof sizes / sizeof *sizes; i++) {
        if (strcmp(sizes[i].kind, KIND)) continue;
        if (units <= 0) units = sizes[i].units;
        wide = sizes[i].wide;
    }
    if (units <= 0) units = 10000;
    const int rounds = argc > 2 ? atoi(argv[2]) : 3, frames = argc > 3 ? atoi(argv[3]) : 200;
    const double latency = (argc > 4 ? atof(argv[4]) : 40.0) * 1e-3;
    const purr_jobs *jobs = argc > 5 && atoi(argv[5]) ? purr_platform_jobs() : NULL;
    const bool check = argc > 6 && atoi(argv[6]);
    if (argc > 7) wide = (float)atof(argv[7]);
    MUST(rounds > 0 && frames > 0 && wide > 0.0f);
    cost best[CASES] = {0};
    for (int r = 0; r < rounds; r++) {
        for (int k = 0; k < CASES; k++) {
            restless = k & 1;
            const cost one = play(units, k & 2 ? 0.0f : 200.0f, frames, latency, jobs, check);
            if (!r || one.mean < best[k].mean) best[k] = one;
        }
    }
    for (int k = 0; k < CASES; k++) {
        const cost *c = &best[k];
        printf("%-8s %-5s %-6s %-5s %7.3f ms mean %7.3f median %7.3f p95 %7.3f drawn | run %5.2f again %5.2f kept %4.2f", KIND, MODE,
               k & 2 ? "beside" : "far", k & 1 ? "wrong" : "right", c->mean, c->median, c->late, c->drawn, c->run, c->again, c->kept);
        if (check) printf(" | match %016" PRIx64 " sure %016" PRIx64 " guess %016" PRIx64, c->match, c->sure, c->guess);
        printf("\n");
    }
    return 0;
}
