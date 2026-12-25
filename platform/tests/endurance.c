#if defined(__linux__)
#define _POSIX_C_SOURCE 200809L
#include <time.h>
#endif
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/platform.h"
#include "purr/time.h"
#include "purr/text.h"

static void sample(void *user, uint32_t tick, void *input)
{
    const uint32_t stream = (uint32_t)(uintptr_t)user;
    *(Motion *)input = (Motion){.steering = (int32_t)(((tick / 7u + stream) * 2654435761u) >> 24) - 128};
}

typedef struct replay {
    purr_world one, pool;
    const purr_jobs *jobs;
    uint64_t digest, worlds;
    uint32_t next;
    bool failed;
} replay;

static void journal(void *user, uint32_t tick, const uint8_t *record, uint32_t size)
{
    replay *r = user;
    if (r->failed) return;
    uint64_t expected, actual;
    if (tick != r->next ||
        purr_replay_check(&purr_game_api, &r->one, record, size, NULL, &expected, &actual) != PURR_REPLAY_SAME ||
        !purr_replay(&purr_game_api, &r->pool, record, size, r->jobs)) {
        fprintf(stderr, "journal mismatch at tick %u (expected %u)\n", tick, r->next);
        r->failed = true;
        return;
    }
    for (uint32_t i = 0; i < size; i++) r->digest = (r->digest ^ record[i]) * UINT64_C(1099511628211);
    // Pin the simulation independently of the journal encoding. Hash each replayed value low byte first.
    for (unsigned i = 0; i < 64; i += 8)
        r->worlds = (r->worlds ^ (uint8_t)(actual >> i)) * UINT64_C(1099511628211);
    r->next++;
}

static int verify(void)
{
    static replay r;
    r.jobs = purr_platform_jobs();
    r.digest = r.worlds = UINT64_C(14695981039346656037);
    purr_loopback *net = purr_loopback_create(1847);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = .03, .jitter = .01, .loss = .05});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
        .journal_user = &r, .journal = journal, .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    if (!server) return 1;
    purr_world_copy(&r.one, purr_server_world(server));
    purr_world_copy(&r.pool, purr_server_world(server));
    purr_client *clients[4] = {0};
    for (uint32_t frame = 0; frame < 1200 && !r.failed; frame++) {
        const double now = (frame + 1) / 60.0;
        purr_loopback_set_time(net, now);
        for (uint32_t p = 0; p < 4; p++) {
            if (frame == p * 60) {
                clients[p] = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
                    .transport = purr_loopback_endpoint(net, 2 + p), .server = purr_loopback_address(1),
                    .sample = sample, .user = (void *)(uintptr_t)p, .lead = 2}, now);
                if (!clients[p]) return 1;
            }
            if (clients[p]) purr_client_update(clients[p], now);
        }
        purr_server_update(server, now);
    }
    bool ok = !r.failed && r.next == 1200 && r.digest == UINT64_C(0xc7c44447220845ed) &&
              r.worlds == UINT64_C(0x5d6eeeb87cc441be) && r.one.MatchStats.joins == 4;
    for (uint32_t i = 0; i < 4; i++) {
        if (!clients[i]) { ok = false; continue; }
        const purr_client_status s = purr_client_status_of(clients[i]);
        if (s.state != PURR_SESSION_CONNECTED || s.resyncs || s.verified_tick < 1150) ok = false;
        purr_client_destroy(clients[i]);
    }
    printf("ticks=%u threads=%u journal=%016" PRIx64 " worlds=%016" PRIx64 "\n",
           r.next, r.jobs ? r.jobs->threads : 1, r.digest, r.worlds);
    purr_world_free(&r.pool);
    purr_world_free(&r.one);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return ok ? 0 : 1;
}


#if defined(__clang__)
#if __has_feature(address_sanitizer)
#include <sanitizer/asan_interface.h>
#include <sanitizer/allocator_interface.h>
#define CHECK_RELEASE 1
#endif
#endif

// Count distinct snapshot buffers exposed by the public client API. Once the
// clock settles, consecutive ticks walk the entire retained ring.
static int stalls(bool warm)
{
    (void)warm;
#ifdef CHECK_RELEASE
    const size_t initial = __sanitizer_get_current_allocated_bytes();
#endif
    purr_loopback *net = purr_loopback_create(1847);
    if (!net) return 1;
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *clients[4] = {0};
    uintptr_t seen[4][256] = {0};
    uint32_t count[4] = {0};
    bool ok = false;
    if (!server) goto done;
    for (unsigned i = 0; i < 4; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
            .transport = purr_loopback_endpoint(net, 2 + i), .server = purr_loopback_address(1),
            .sample = sample, .user = (void *)(uintptr_t)i, .lead = 2}, 0);
        if (!clients[i]) goto done;
    }
    const unsigned pauses[] = {0, 8, 24, 24, 24, 0, 32, 32, 0};
    uint32_t retained = 0, longest = 0;
    for (unsigned pass = 0; pass < sizeof pauses / sizeof pauses[0]; pass++) {
        const uint32_t start = purr_server_tick(server);
        uint32_t depth = 0, total = 0;
        for (unsigned step = 0; step < 600; step++) {
            const double now = (pass * 600 + step + 1) / 60.0;
            purr_loopback_set_time(net, now);
            for (unsigned i = 0; i < 4; i++) {
                purr_client_update(clients[i], now);
                const purr_client_status s = purr_client_status_of(clients[i]);
                if (s.resyncs || (step == 599 && (s.state != PURR_SESSION_CONNECTED ||
                    s.verified_tick + 10 < purr_server_tick(server)))) goto done;
                if (s.predicted_tick - s.verified_tick > depth) depth = s.predicted_tick - s.verified_tick;
                const uintptr_t world = (uintptr_t)purr_client_world(clients[i]);
                if (!world) continue;
                unsigned k = 0;
                while (k < count[i] && seen[i][k] != world) k++;
                if (k == count[i]) {
                    if (k >= sizeof seen[i] / sizeof seen[i][0]) goto done;
                    seen[i][count[i]++] = world;
                }
            }
            if (step >= pauses[pass]) purr_server_update(server, now);
        }
        for (unsigned i = 0; i < 4; i++) total += count[i];
        printf("pause=%u frames server=%u depth=%u worlds=%u/%u/%u/%u headers=%zu\n",
            pauses[pass], purr_server_tick(server), depth, count[0], count[1], count[2], count[3],
            (size_t)total * purr_game_api.world_size);
#ifdef CHECK_RELEASE
        printf("live_bytes=%zu\n", __sanitizer_get_current_allocated_bytes());
#endif
        if (purr_server_tick(server) < start + 550 || depth < pauses[pass]) goto done;
        if (pass && pauses[pass] <= longest && total != retained) goto done;
        if (pauses[pass] > longest) longest = pauses[pass];
        retained = total;
    }
    ok = true;
done:
    for (unsigned i = 0; i < 4; i++) {
        if (!clients[i]) continue;
        purr_client_destroy(clients[i]);
#ifdef CHECK_RELEASE
        for (unsigned k = 0; k < count[i]; k++)
            if (!__asan_address_is_poisoned((void *)seen[i][k])) ok = false;
#endif
    }
    if (server) purr_server_destroy(server);
    purr_loopback_destroy(net);
#ifdef CHECK_RELEASE
    printf("before_page_drain=%zu\n", __sanitizer_get_current_allocated_bytes());
    purr_pages_free();
    purr_scratch_free();
    const size_t after = __sanitizer_get_current_allocated_bytes();
    printf("before_open=%zu after_close=%zu\n", initial, after);
    if (warm && after > initial + 65536) ok = false;
#endif
    return ok ? 0 : 1;
}

#if defined(__linux__) && !defined(__ANDROID__)
// One dedicated server and four independent UDP players. The supervisor starts
// the server first and leaves it running long enough for every player to finish.
static int live(const char *remote, uint32_t frames)
{
    purr_server *server = NULL;
    purr_client *players[4] = {0};
    purr_address address;
    if (remote) {
        if (!purr_platform_resolve(remote, 17777, &address)) return 2;
        for (unsigned i = 0; i < 4; i++) {
            purr_transport udp;
            if (!purr_platform_udp_open(0, &udp)) return 2;
            players[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = udp,
                .server = address, .lead = 2, .sample = sample, .user = (void *)(uintptr_t)i}, 0);
            if (!players[i]) return 2;
        }
    } else {
        purr_transport udp;
        if (!purr_platform_udp_open(17777, &udp)) return 2;
        server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
            .transports = {udp}, .entropy = purr_platform_entropy}, 0);
        if (!server) return 2;
    }
    const uint64_t start = purr_time_now_ns();
    uint32_t prior = 0, peak_us = 0, stale = 0;
    bool complete = false;
    for (uint32_t frame = 1; frame <= frames; frame++) {
        const uint64_t deadline = start + (uint64_t)frame * 1000000000 / 60;
        const uint64_t now = purr_time_now_ns();
        if (deadline > now) {
            const uint64_t delay = deadline - now;
            const struct timespec duration = {(time_t)(delay / 1000000000), (long)(delay % 1000000000)};
            nanosleep(&duration, NULL);
        }
        const uint64_t begin = purr_time_now_ns();
        const double seconds = (double)(begin - start) * 1e-9;
        uint32_t tick = UINT32_MAX, connected = 0, ping = 0, resyncs = 0;
        uint64_t replayed = 0;
        if (server) {
            purr_server_update(server, seconds);
            tick = purr_server_tick(server);
            connected = purr_server_player_count(server);
        } else for (unsigned i = 0; i < 4; i++) {
            purr_client_update(players[i], seconds);
            const purr_client_status s = purr_client_status_of(players[i]);
            if (s.state == PURR_SESSION_CONNECTED) connected++;
            if (tick > s.verified_tick) tick = s.verified_tick;
            if (ping < s.ping_ms) ping = s.ping_ms;
            resyncs += s.resyncs;
            replayed += s.again_ticks;
        }
        const uint32_t us = (uint32_t)((purr_time_now_ns() - begin) / 1000);
        if (us > peak_us) peak_us = us;
        if (connected == 4 && tick > 0) complete = true;
        stale = tick > prior ? 0 : stale + 1;
        prior = tick;
        const bool failed = resyncs || stale > 600 || (remote && complete && connected != 4) ||
                            (!complete && seconds > 300) || (frame == frames && !complete);
        if (failed || frame == frames || frame == 60 || frame % 3600 == 0) {
            printf("frame=%u seconds=%.3f tick=%u connected=%u resyncs=%u replayed=%" PRIu64
                   " ping_ms=%u peak_update_us=%u status=%s\n", frame, seconds, tick, connected, resyncs, replayed,
                   ping, peak_us, failed ? "failed" : frame == frames ? "passed" : "running");
            fflush(stdout);
            peak_us = 0;
        }
        if (failed) return 1;
    }
    if (server) purr_server_destroy(server);
    else for (unsigned i = 0; i < 4; i++) purr_client_destroy(players[i]);
    return 0;
}
#endif

int main(int argc, char **argv)
{
    if (argc == 1) return verify();
    // Compare shutdown with a warmed process so one-time allocations are excluded.
    if (argc == 2 && !strcmp(argv[1], "--stalls")) return stalls(false) || stalls(true);
#if defined(__linux__) && !defined(__ANDROID__)
    if ((argc == 4 || argc == 5) && strcmp(argv[1], "--frames") == 0) {
        char *end = NULL;
        const unsigned long frames = strtoul(argv[2], &end, 10);
        if (!*end && frames > 0 && frames <= 16000000) {
            if (argc == 4 && !strcmp(argv[3], "--server")) return live(NULL, (uint32_t)frames);
            if (argc == 5 && !strcmp(argv[3], "--client")) return live(argv[4], (uint32_t)frames);
        }
    }
#else
    (void)argv;
#endif
    return 2;
}
