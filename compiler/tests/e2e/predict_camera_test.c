// predict_camera.purr: what no code of the match reads of a near player's input has no predicted tick run again, whatever
// someone far off did in the same tick (purr_game.near_same, give_unread), and the ticks that stand have it for the views.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr/session.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

typedef struct hand {
    int number;
    int each; // For how many ticks it holds a value: 0, one for good
    bool still; // Its camera stays where it is
} hand;

static void look(void *user, uint32_t tick, void *input)
{
    static purr_local local;
    static const purr_devices none;
    const hand *h = user;
    purr_local_init(&local);
    const int moved = h->still ? 0 : (int)tick;
    local.PurrCameraNow.camera.position = (purr_int3){moved * 100, h->number, 0};
    local.PurrCameraNow.camera.angles = (purr_int3){0, moved << 10, 0};
    local.PurrCameraNow.camera.lens.fieldOfView = 6000;
    purr_input in = purr_input_sample(&none, &local);
    purr_local_free(&local);
    in.held = h->each ? (int)tick / h->each : 1;
    memcpy(input, &in, sizeof in);
}

enum { FAR_OFF, MINE, BESIDE, PLAYERS };

// How many of 200 confirmed ticks the client kept its predicted ones after, and how much older the camera of the player
// beside is in what it draws than in what the server said. `spreads`: it runs its ticks again for their age a few a frame
// (session_anew.h). `ran`: the ticks it ran meanwhile
static uint32_t kept(const int each, const bool still, const bool spreads, uint32_t *behind, uint32_t *ran)
{
    hand hands[PLAYERS] = {{FAR_OFF, 1, false}, {MINE, 0, false}, {BESIDE, each, still}};
    purr_loopback *net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)}}, 0);
    purr_client *clients[PLAYERS];
    for (uint32_t i = 0; i < PLAYERS; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + i),
            .server = purr_loopback_address(1), .sample = look, .user = &hands[i], .lead = 2,
            .resim_budget = spreads ? -1.0 : 0.0}, 0);
    }
    uint32_t before = 0, from = 0, to = 0;
    *behind = 0;
    for (int f = 1; f < 480; f++) {
        const double now = (double)f / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        for (uint32_t i = 0; i < PLAYERS; i++) purr_client_update(clients[i], now);
        const purr_client_status s = purr_client_status_of(clients[MINE]);
        if (f == 240) before = s.near_kept, from = s.verified_tick, *ran = s.run_ticks;
        to = s.verified_tick;
        const purr_view_worlds v = purr_client_view(clients[MINE]);
        if (f > 240 && v.current && v.verified) {
            const purr_world *ahead = v.current, *sure = v.verified;
            const int seen = ahead->inputs[BESIDE].purrCamera.position.x, known = sure->inputs[BESIDE].purrCamera.position.x;
            if (known > seen && (uint32_t)(known - seen) > *behind) *behind = (uint32_t)(known - seen);
        }
        for (uint32_t i = 0; i < PLAYERS; i++) purr_client_mark_presented(clients[i]);
    }
    const uint32_t stood = purr_client_status_of(clients[MINE]).near_kept - before;
    *ran = purr_client_status_of(clients[MINE]).run_ticks - *ran;
    PURR_CHECK(to > from + 200u);
    for (uint32_t i = 0; i < PLAYERS; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    return to > from ? stood * 200u / (to - from) : 0u;
}

#ifndef EARLY
PURR_TEST(predict_camera)
{
    PURR_CHECK(purr_game_api.give_unread && purr_game_api.near_same);
    for (int spreads = 0; spreads < 2; spreads++) {
        uint32_t behind, ran;
        const uint32_t looking = kept(0, false, spreads, &behind, &ran);
        printf("    beside one who looks about, %u of 200 confirmed ticks left the predicted ones as they were, and %u ticks ran\n", looking, ran);
        PURR_CHECK(looking > 180u); // All but the run again each quarter second
        PURR_CHECK(behind == 0u);   // What it draws of the other's camera is the last the server said, or later
        const uint32_t pressing = kept(40, false, spreads, &behind, &ran); // Another value each 40 ticks is a wrong guess, once
        PURR_CHECK(pressing > 150u);
        PURR_CHECK(behind == 0u);
    }
}
#else
// Where the others' inputs are heard before their ticks, the camera of one who looks about comes with each: the ticks that
// run beside those in use are given it as those are, so they go on as beside one who stands still, and get to take their place
PURR_TEST(predict_camera_moves_while_ticks_run_beside)
{
    PURR_REQUIRE(purr_game_api.give_unread && purr_game_api.near_same);
    uint32_t behind, still, moving;
    PURR_CHECK(kept(0, true, true, &behind, &still) == 200u);
    PURR_CHECK(kept(0, false, true, &behind, &moving) == 200u);
    PURR_CHECK(behind == 0u);
    printf("    %u ticks run beside one who stands still, %u beside one who looks about\n", still, moving);
    PURR_CHECK(still > 480u && moving == still);
}
#endif
