// A player of a dedicated server: <address> [<what proves who it is>]. 0 once it has played, 3 where it was denied
#include "game.h"
#include "purr/gate.h"
#include "purr/hosting.h"
#include "purr/pack.h"
#include "purr/platform.h"
#include "purr/time.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const uint8_t purr_game_pack[];
extern const size_t purr_game_pack_size;

int main(const int argc, char **argv)
{
    if (argc < 2 || argc > 3 || !purr_assets_load(purr_game_pack, purr_game_pack_size)) return 2;
    purr_transport transport;
    purr_address server;
    const bool room = strlen(argv[1]) == PURR_ROOM_CODE_LENGTH;
    if (!(room ? purr_platform_room_join(argv[1], &transport, &server)
               : purr_platform_resolve(argv[1], 7777, &server) && purr_platform_udp_open(0, &transport))) return 2;
    double now = (double)purr_time_now_ns() * 1e-9;
    purr_gate *gate = purr_gate_create(transport, false, server, now);
    if (!gate) return 2;
    transport = purr_gate_transport(gate);
    purr_hosting_client_desc d = {.transport = transport, .server = server,
        .nonce = purr_platform_entropy(), .secure = room};
    memcpy(d.simulation, purr_game_api.simulation, 32);
    purr_hosting_client *admission = purr_hosting_client_create(&d, now);
    if (!admission) return 2;
    purr_client *client = NULL;
    // A limit, not a wait: it ends once it has verified twenty ticks. Through a room on a loaded machine the
    // connection alone has taken ten seconds, where it takes one alone
    const double deadline = now + 30;
    bool ok = false;
    while (now < deadline) {
        now = (double)purr_time_now_ns() * 1e-9;
        purr_gate_update(gate, now);
        if (purr_gate_asked(gate)) {
            const char *proof = argc > 2 ? argv[2] : "";
            (void)purr_gate_prove(gate, (const uint8_t *)proof, (uint32_t)strlen(proof));
        }
        if (purr_gate_denied(gate)) {
            fprintf(stderr, "denied: %s\n", purr_gate_denied(gate));
            return 3;
        }
        purr_hosting_client_update(admission, now);
        if (purr_hosting_client_result(admission) > PURR_HOSTING_ACCEPTED) break;
        if (!client && purr_hosting_client_result(admission) == PURR_HOSTING_ACCEPTED) {
            const purr_client_desc cd = {.game = &purr_game_api,
                .transport = purr_hosting_client_transport(admission), .server = purr_hosting_client_address(admission)};
            client = purr_client_create(&cd, now);
        }
        if (client) {
            purr_client_update(client, now);
            const purr_client_status status = purr_client_status_of(client);
            if (status.state == PURR_SESSION_CONNECTED && status.verified_tick >= 20) {
                const purr_world *w = purr_client_verified_world(client);
                const purr_str text = purr_text_read(&w->heap, w->State.source);
                ok = status.resyncs == 0 && status.world_resends == 0 && text.bytes && w->State.value == text.chars;
                break;
            }
        }
        purr_yield();
    }
    fprintf(stderr, "full-pack client / reduced-pack server: %s\n", ok ? "ok" : "FAILED");
    purr_client_destroy(client);
    purr_hosting_client_destroy(admission);
    purr_gate_destroy(gate);
    purr_pack_unload();
    return ok ? 0 : 1;
}
