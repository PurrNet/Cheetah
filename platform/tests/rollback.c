#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr/platform.h"
#include "purr/time.h"

static void sample(void *user, uint32_t tick, void *input)
{
    const uint32_t stream = (uint32_t)(uintptr_t)user;
    *(Motion *)input = (Motion){.steering = (int32_t)(((tick / 7u + stream) * 2654435761u) >> 24) - 128};
}

static void changing_input(void *user, uint32_t tick, void *input)
{
    (void)user;
    *(Motion *)input = (Motion){.steering = (int32_t)(tick % 17u) - 8};
}

static int order_time(const void *a, const void *b)
{
    const uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static uint32_t extra;

static void start_match(void *world, float dt, const void *start, uint32_t seed)
{
    purr_game_api.start(world, dt, start, seed);
    ((purr_world *)world)->CrowdSize.extra = (int32_t)extra;
}

static int rollback(uint32_t depth, uint64_t *reference)
{
    enum { warmup = 480, samples = 300 };
    uint64_t times[samples];
    // One predicted tick is confirmed before replay starts in this zero-latency loopback.
    const uint32_t lead = depth + 1u;
    purr_game game = purr_game_api;
    game.start = start_match;
    purr_loopback *net = purr_loopback_create(1847);
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &game, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    if (!server) { purr_loopback_destroy(net); return 1; }
    purr_client *peer = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, 2), .server = purr_loopback_address(1),
        .sample = changing_input, .lead = 2}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &game,
        .transport = purr_loopback_endpoint(net, 3), .server = purr_loopback_address(1),
        .sample = sample, .lead = lead}, 0);
    int result = 1;
    if (!peer || !client) goto done;
    uint64_t digest = UINT64_C(14695981039346656037);
    for (uint32_t frame = 1; frame <= warmup + samples; frame++) {
        const double now = frame / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(peer, now);
        purr_server_update(server, now);
        const purr_client_status before = purr_client_status_of(client);
        const uint64_t start = purr_time_now_ns();
        purr_client_update(client, now);
        const uint64_t elapsed = purr_time_now_ns() - start;
        if (frame <= warmup) continue;
        const purr_client_status after = purr_client_status_of(client);
        const uint32_t actual = after.again_ticks - before.again_ticks;
        const purr_world *world = purr_server_world(server);
        const purr_client_status other = purr_client_status_of(peer);
        if (after.state != PURR_SESSION_CONNECTED || after.resyncs || after.world_resends ||
            other.state != PURR_SESSION_CONNECTED || other.resyncs || other.world_resends ||
            after.verified_tick != purr_server_tick(server) || after.verified_tick != before.verified_tick + 1u ||
            actual != depth || world->MatchStats.joins != 2 || world->arch1_Spark.count - world->arch1_Spark.holes != 300u + extra) {
            fprintf(stderr, "frame=%u verified=%u server=%u depth=%u resyncs=%u\n", frame, after.verified_tick,
                    purr_server_tick(server), actual, after.resyncs);
            fprintf(stderr, "expected=%u prior=%u sparks=%u joins=%d resends=%u peer_resends=%u peer_resyncs=%u\n",
                    depth, before.verified_tick, world->arch1_Spark.count - world->arch1_Spark.holes, world->MatchStats.joins, after.world_resends,
                    other.world_resends, other.resyncs);
            goto done;
        }
        const uint64_t hash = purr_world_hash(purr_server_world(server));
        if (purr_world_hash(purr_client_verified_world(client)) != hash) goto done;
        digest = (digest ^ hash) * UINT64_C(1099511628211);
        times[frame - warmup - 1] = elapsed;
    }
    if (depth && digest != *reference) {
        fprintf(stderr, "authoritative history changed at depth %u\n", depth);
        goto done;
    }
    *reference = digest;
    qsort(times, samples, sizeof *times, order_time);
    printf("sparks=%u replayed=%u samples=%u p50_ns=%" PRIu64 " p95_ns=%" PRIu64 " p99_ns=%" PRIu64
           " digest=%016" PRIx64 "\n", 300u + extra, depth, samples, times[(samples - 1) / 2],
           times[(95 * samples - 1) / 100], times[(99 * samples - 1) / 100], digest);
    result = 0;
done:
    if (client) purr_client_destroy(client);
    if (peer) purr_client_destroy(peer);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return result;
}

// A retained destination either already shares all the source pages, or alternates
// between independently allocated worlds with identical entities and no shared pages.
static int copies(uint32_t count, bool alternate)
{
    enum { samples = 300 };
    uint64_t times[samples];
    purr_entities src[2] = {0}, dest = {0};
    for (unsigned j = 0; j < 2; j++) {
        for (uint32_t i = 0; i < count; ++i)
            purr_entity_create_key(&src[j], (purr_entity){1, i});
        purr_entities_settle(&src[j]);
    }
    const uint64_t expected = purr_entities_hash(1, &src[0]);
    for (int i = -32; i < samples; i++) {
        const purr_entities *from = &src[alternate && i % 2 != 0];
        const uint64_t start = purr_time_now_ns();
        purr_entities_copy(&dest, from);
        const uint64_t elapsed = purr_time_now_ns() - start;
        if (i >= 0) times[i] = elapsed;
        if (purr_entities_hash(1, &dest) != expected) return 1;
    }
    qsort(times, samples, sizeof *times, order_time);
    printf("entities=%u shared=%s p50_ns=%" PRIu64 " p95_ns=%" PRIu64 " p99_ns=%" PRIu64 "\n",
           count, alternate ? "none" : "all", times[149], times[284], times[296]);
    purr_entities_free(&dest);
    purr_entities_free(&src[0]);
    purr_entities_free(&src[1]);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "--copies")) {
        const uint32_t sizes[] = {300, 10000, 100000};
        for (unsigned i = 0; i < sizeof sizes / sizeof *sizes; ++i)
            if (copies(sizes[i], false) || copies(sizes[i], true)) return 1;
        return 0;
    }
    if (argc != 1) return 2;
    const uint32_t depths[] = {0, 1, 5, 15, 30};
    for (unsigned i = 0; i < 2; ++i) {
        extra = i ? 9700u : 0u;
        uint64_t reference = 0;
        for (unsigned j = 0; j < sizeof depths / sizeof *depths; ++j)
            if (rollback(depths[j], &reference)) return 1;
    }
    return 0;
}
