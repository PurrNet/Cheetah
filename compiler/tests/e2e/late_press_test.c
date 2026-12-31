// late_press.purr: which of an input's bools and keys are pressed, and that each press is in the match once on a network
// that loses and delays what players send.

#include <stdio.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

enum { KINDS = 7 };

// Its nth press, of those the match counts
static void hold(Controls *in, const int kind)
{
    switch (kind) {
    case 0: in->jump = true; break;
    case 1: in->pad.right = true; break;
    case 2: in->slots.at[2] = true; break;
    case 3: in->pads.at[1].left = true; break;
    case 4: in->dash = true; break;
    case 5: in->purr_dev.keyboard.space.pressed = true; break;
    default: in->purr_dev.mouse.left.pressed = true; break;
    }
}

static int counted(const Taker *t, const int kind)
{
    const int all[KINDS] = {t->jumps, t->rights, t->thirds, t->seconds, t->dashes, t->keys, t->clicks};
    return all[kind];
}

PURR_TEST(presses_of_an_input_are_its_bools_and_keys)
{
    PURR_REQUIRE(purr_game_api.presses == 1 + 2 + 3 + 2 * 2 + 1 + 2);
    PURR_REQUIRE(purr_game_api.pressed && purr_game_api.press);
    uint64_t all = 0;
    for (int kind = 0; kind < KINDS; kind++) { // Each has a bit of its own, which turns it and nothing else
        Controls in = {0}, back = {0};
        hold(&in, kind);
        uint64_t down = 0;
        purr_game_api.pressed(&in, &down);
        PURR_CHECK(__builtin_popcountll(down) == 1 && !(all & down));
        all |= down;
        back.count = in.count = 5;
        purr_game_api.press(&back, &down);
        PURR_CHECK(!memcmp(&back, &in, sizeof in));
        purr_game_api.press(&back, &down);
        purr_game_api.pressed(&back, &down);
        in = (Controls){.count = 5};
        PURR_CHECK(!memcmp(&back, &in, sizeof in));
    }
    Controls state = {0}; // What isn't pressed
    state.crouched = state.tapped = state.told.armed = state.told.aiming = true;
    state.maybe.ok = state.maybe.value = true;
    uint64_t down = 0;
    purr_game_api.pressed(&state, &down);
    PURR_CHECK(!down);
}

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[2];
static double now;
static bool presses;
static int made[2][KINDS], taps[2];
static bool down[2][KINDS];

// A press of each kind every 42 ticks, one to three long, far enough apart that the match has it up between
static void sample(void *user, const uint32_t tick, void *input)
{
    const int i = (int)(uintptr_t)user;
    Controls in = {0};
    for (int kind = 0; kind < KINDS; kind++) {
        const uint32_t at = tick + 6u * (uint32_t)kind + 11u * (uint32_t)i, length = 1u + at / 42u % 3u;
        const bool now_down = presses && at % 42u < length;
        if (now_down) hold(&in, kind);
        made[i][kind] += now_down && !down[i][kind];
        down[i][kind] = now_down;
    }
    in.tapped = presses && tick % 60u == 11u;
    taps[i] += in.tapped;
    *(Controls *)input = in;
}

static void run(const double seconds)
{
    bool odd = false;
    for (const double until = now + seconds; now < until; odd = !odd) {
        now += odd ? 0.022 : 0.011;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) if (clients[i]) purr_client_update(clients[i], now);
        purr_server_update(server, now);
    }
}

static Taker taker_of(const void *world, const int32_t player)
{
    const purr_world *w = world;
    const purr_entity e = w->Seats.takers.at[player];
    return purr_entity_exists(&w->entities, e, w->purr_identity_clock) ? purr_get_Taker(w, e) : (Taker){0};
}

// Plays for a while and lets everything land. Adds to `late` how many inputs came too late
static void play(const purr_net_conditions conditions, const uint64_t seed, const double slower, uint32_t *late)
{
    now = 0.0;
    presses = false;
    memset(made, 0, sizeof made);
    memset(taps, 0, sizeof taps);
    memset(down, 0, sizeof down);
    net = purr_loopback_create(seed);
    purr_loopback_set_conditions(net, conditions);
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                    .transports = {purr_loopback_endpoint(net, 1)}}, now);
    for (int i = 0; i < 2; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)i),
            .server = purr_loopback_address(1), .sample = sample, .user = (void *)(uintptr_t)i, .lead = 2}, now);
        run(1.5);
    }
    run(1.0);
    presses = true;
    for (int i = 0; i < 6; i++) { // Slower and back: each time what's on its way comes too late, a whole press with it
        run(1.5);
        purr_net_conditions other = conditions;
        if (slower > 0.0 && i % 2 == 0) other.latency += slower;
        purr_loopback_set_conditions(net, other);
    }
    run(1.0);
    presses = false;
    run(3.0);
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_REQUIRE(status.state == PURR_SESSION_CONNECTED && purr_player_index(status.player) == i);
        const Taker had = taker_of(purr_server_world(server), i), own = taker_of(purr_client_verified_world(clients[i]), i);
        *late += status.late_ticks;
        for (int kind = 0; kind < KINDS; kind++) {
            PURR_CHECK(made[i][kind] > 8 && counted(&had, kind) == made[i][kind]);
            PURR_CHECK(counted(&own, kind) == counted(&had, kind));
        }
        PURR_CHECK(had.taps == taps[i]);
        PURR_CHECK(status.resyncs == 0 && status.world_resends == 0);
    }
    for (int i = 0; i < 2; i++) {
        purr_client_destroy(clients[i]);
        clients[i] = NULL;
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(presses_are_each_in_the_match_once)
{
    uint32_t late = 0;
    play((purr_net_conditions){.latency = 0.03}, 7, 0.0, &late);
    for (uint64_t seed = 1; seed <= 6; seed++) play((purr_net_conditions){.latency = 0.02, .jitter = 0.02, .loss = 0.05}, seed, 0.11, &late);
    printf("    %u inputs came too late\n", late);
    PURR_CHECK(late > 60);
}
