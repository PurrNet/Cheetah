#include "game.h"
#include "purr/embed_game.h"
#include "purr/inspect.h"
#include "purr/layout.h"
#include "purr_test.h"

extern const purr_embed_game purr_game_embed;
extern const purr_layout purr_game_layout;

static void fire(void *user, uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.fire = tick == 120};
}

static int age(const purr_world *w)
{
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Shot(w, e)) return purr_get_Shot(w, e).age + 1;
    }
    return 0;
}

PURR_TEST(predict_flight)
{
    static purr_local local;
    static purr_views views;
    purr_packet packet = {0};
    purr_local_init(&local);
    purr_loopback *net = purr_loopback_create(42);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *client = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1), .sample = fire, .lead = 2}, 0);
    int ahead = 0, shown = 0, gaps = 0, missed = 0;
    for (int f = 1; f < 240; f++) {
        const double now = (double)f / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        purr_client_update(client, now);
        const purr_view_worlds v = purr_client_view(client);
        if (!v.current || !v.verified) continue;
        purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_client_status_of(client).player, 0, false, false, "");
        local.Picture.age = 0;
        purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &local, &views);
        packet.far_world = v.verified;
        packet.far_previous = v.verified_previous;
        packet.far_alpha = v.verified_alpha;
        purr_game_embed.view(v.current, v.previous, v.alpha, &local, 0, &packet);
        uint32_t at = 0;
        purr_packet_part part;
        int drawn = 0;
        while (purr_packet_next(packet.bytes, packet.size, &at, &part)) {
            if (part.kind != PURR_PACKET_COMPONENT || strcmp(purr_game_layout.types[part.type].name, "Shot") || !part.count) continue;
            Shot shot;
            memcpy(&shot, part.values, sizeof shot);
            drawn = shot.age + 1;
        }
        const int known = age(v.verified), predicted = age(v.current);
        if (predicted && !known) {
            ahead++;
#ifdef DRAW_OWNED
            if (drawn || local.Picture.age) missed++;
#else
            if (drawn != predicted || local.Picture.age != predicted || predicted != ahead) missed++;
#endif
        }
        if (drawn) shown++;
        else if (shown) gaps++;
        purr_client_mark_presented(client);
    }
    PURR_CHECK(ahead > 3 && shown > 60);
    PURR_CHECK(!gaps);
    PURR_CHECK(!missed);
    purr_packet_free(&packet);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_local_free(&local);
}
