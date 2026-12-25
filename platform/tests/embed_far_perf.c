// purr_perf_embed_far: a client's view packet of 11,000 entities it doesn't predict, each frame of a match over a
// network, three ways: as it is, from the confirmed worlds the frame presents; the same rows by the path of a game that
// predicts everything (those worlds as the packet's own), which is what they cost with no predictionRange; and from the
// predicted world, whose far rows stand still for up to a quarter of a second, so most are the last packet's.
// Milliseconds a packet, each way taking its turn to be first in a frame.

#include <stdio.h>
#include <stdlib.h>

#include "game.h"
#include "purr/embed_game.h"
#include "purr/run.h"
#include "purr/time.h"

#define FRAMES 600

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

static int by_size(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;
    return x < y ? -1 : x > y;
}

static double write_packet(purr_packet *p, const purr_view_worlds *v, const purr_local *local, const bool far)
{
    const uint64_t from = purr_time_now_ns();
    p->unheard = true;
    p->far_world = far ? v->verified : NULL;
    p->far_previous = far ? v->verified_previous : NULL;
    p->far_alpha = far ? v->verified_alpha : 1.0f;
    purr_game_embed.view(v->current, v->previous, v->alpha, local, 0u, p);
    return (double)(purr_time_now_ns() - from) * 1e-6;
}

int main(void)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = sample, .lead = 2}, now);
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_packet packets[3] = {0};
    static double took[3][FRAMES];
    int n = 0, seen = 0;
    while (n < FRAMES && now < 60.0) {
        now += 1.0 / 144.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        const purr_view_worlds v = purr_client_view(client);
        if (!v.current || !v.previous || !v.verified || !v.verified_previous) continue;
        purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &local, &views);
        purr_client_mark_presented(client);
        const purr_view_worlds confirmed = {.current = v.verified, .previous = v.verified_previous, .alpha = v.verified_alpha};
        double ms[3];
        for (int k = 0; k < 3; k++) {
            const int way = (seen + k) % 3;
            ms[way] = write_packet(&packets[way], way == 1 ? &confirmed : &v, &local, way == 0);
        }
        if (seen++ < 200) continue;
        for (int k = 0; k < 3; k++) took[k][n] = ms[k];
        n++;
    }
    static const char *const names[3] = {"far rows, as confirmed", "the same rows, all near", "far rows, as predicted"};
    for (int k = 0; k < 3; k++) {
        qsort(took[k], (size_t)n, sizeof took[k][0], by_size);
        printf("%-28s %.3f ms median, %.3f ms p95, %u bytes, %d frames\n", names[k],
               took[k][n / 2], took[k][n * 95 / 100], (unsigned)packets[k].size, n);
        purr_packet_free(&packets[k]);
    }
    purr_local_free(&local);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return n == FRAMES ? 0 : 1;
}
