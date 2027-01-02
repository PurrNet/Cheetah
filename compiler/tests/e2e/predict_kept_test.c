#include "game.h"
#include "purr_test.h"

// predictionRange, with guesses that stay right: nobody's input changes. A
// confirmed tick runs whole, as something was far; what's near comes out as
// predicted, so the predicted ticks after it stand rather than run again
// (purr_game.near_same). Their far walker is then older than the last
// confirmed one, never by more than FAR_STALE_SECONDS (a quarter of a second,
// 15 ticks at 60), from where they run again. Every confirmed tick still
// comes out as the server's.

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

static bool walker(const void *world, const int32_t id, Body *out)
{
    const purr_world *w = world;
    for (uint32_t row = 0; w && row < w->arch0_Body_Walker.count; row++) {
        if (PURR_AT(w, arch0_Body_Walker, Walker, row).id != id) continue;
        *out = PURR_AT(w, arch0_Body_Walker, Body, row);
        return true;
    }
    return false;
}

// What the far one counted by the last confirmed tick is in the predicted ones, kept or not (purr_game.near_carry)
static bool told(const void *shown, const void *known)
{
    const purr_world *w = shown, *sure = known;
    const int32_t *last = purr_list_read_count(&w->heap, w->Tally.last) == 1 ? purr_list_read(&w->heap, w->Tally.last, 0, sizeof *last) : NULL;
    return w->Tally.value >= sure->Tally.value && (sure->Tally.value == 0 || (last && *last == w->Tally.value));
}

PURR_TEST(predict_kept_while_guesses_are_right)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(29);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    purr_client *clients[2];
    for (uint32_t k = 0; k < 2; k++) {
        const purr_client_desc cd = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2 + k),
                                     .server = purr_loopback_address(1), .sample = sample, .lead = 2};
        clients[k] = purr_client_create(&cd, now);
    }
    int births = 0, tallies = 0, frames = 0, near_ahead = 0, far_within = 0, far_older = 0;
    bool odd = false;
    while (now < 6.0) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int k = 0; k < 2; k++) purr_client_update(clients[k], now);
        purr_server_update(server, now);
        const purr_client_status status = purr_client_status_of(clients[0]);
        if (status.state != PURR_SESSION_CONNECTED || status.predicted_tick <= status.verified_tick) continue;
        Body shown_near, known_near, shown_far, known_far;
        const void *shown = purr_client_world(clients[0]), *known = purr_client_verified_world(clients[0]);
        if (!walker(shown, 1, &shown_near) || !walker(known, 1, &known_near) || !walker(shown, 2, &shown_far)
            || !walker(known, 2, &known_far)) continue;
        Body born, truth_at_birth;
        if (walker(shown, 3, &born) && !walker(known, 3, &truth_at_birth)) {
            PURR_CHECK(born.ran == 0);
            births++;
        }
        frames++;
        tallies += told(shown, known);
        near_ahead += shown_near.ran - known_near.ran == (int)(status.predicted_tick - status.verified_tick);
        const int older = known_far.ran - shown_far.ran; // How many confirmed ticks it lags the last one
        far_within += older >= 0 && older <= 15;
        far_older += older > 0;
    }
    PURR_CHECK(births > 0);
    PURR_CHECK(frames > 200);
    PURR_CHECK(near_ahead == frames); // What's near ran every tick it predicted
    PURR_CHECK(tallies == frames);
    PURR_CHECK(far_within == frames); // What's far, as confirmed, a quarter of a second old at most
    PURR_CHECK(far_older > frames / 4); // ...and older than the last, where the predicted ticks were kept
    for (int k = 0; k < 2; k++) {
        const purr_client_status s = purr_client_status_of(clients[k]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED && s.resyncs == 0 && s.world_resends == 0);
        PURR_CHECK(s.near_kept > 100); // Most confirmed ticks kept the ones after them
    }
    Body truth, known;
    PURR_CHECK(walker(purr_server_world(server), 2, &truth) && walker(purr_client_verified_world(clients[0]), 2, &known));
    PURR_CHECK(known.ran > 0 && known.ran <= truth.ran && truth.ran - known.ran < 60);
    for (int k = 0; k < 2; k++) purr_client_destroy(clients[k]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// A build whose world has more in it
#define WIDER 4096u
static void copy_wider(void *to, const void *from)
{
    purr_game_api.copy_world(to, from);
    memcpy((uint8_t *)to + purr_game_api.world_size, (const uint8_t *)from + purr_game_api.world_size, WIDER);
}

static bool widen(void *user, const void *from, void *to)
{
    (void)user;
    purr_game_api.copy_world(to, from);
    return true;
}

// The world a kept prediction is compared with is the build's: another layout's is made anew
PURR_TEST(predict_kept_after_a_build_with_a_bigger_world_comes_in)
{
    purr_game wider = purr_game_api;
    wider.hash++;
    wider.world_size += WIDER;
    wider.copy_world = copy_wider;
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(31);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.1});
    purr_session *host = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample, .tick_rate = 60});
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample, .tick_rate = 60});
    purr_session_start(host, NULL, now);
    PURR_REQUIRE(purr_session_open(host, purr_loopback_endpoint(net, 1)));
    purr_session_join(guest, purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    uint32_t before = 0;
    for (int frame = 0; frame < 360; frame++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        if (frame == 180) {
            before = purr_session_status_of(guest).client.near_kept;
            PURR_REQUIRE(purr_session_migrate(host, &wider, widen, NULL));
            PURR_REQUIRE(purr_session_migrate(guest, &wider, widen, NULL));
        }
        purr_session_update(guest, now);
        purr_session_update(host, now);
    }
    const purr_client_status status = purr_session_status_of(guest).client;
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(before > 50 && status.near_kept > before + 50);
    purr_session_destroy(guest);
    purr_session_destroy(host);
    purr_loopback_destroy(net);
}
