#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// A client that may lose little of a frame to ticks run again runs those near its player a few a frame, beside the ones in
// use, and one that may lose a lot all in one (purr_client_desc.resim_budget). Both have the same match, and as soon as the
// first has caught up it draws the very world the other does. A clock that counts how often it's asked says what a tick costs.

enum { FRAMES = 1500 };

typedef struct seen {
    uint64_t sure[FRAMES], drawn[FRAMES]; // Hashes of the confirmed world and the predicted one
    uint32_t ran[FRAMES];                 // Ticks run in the frame
    bool predicts[FRAMES];
    Heard heard;
    uint32_t delay;
} seen;

static uint64_t asked;
static bool pushes; // The second player pushes what's near the first now and then

static uint64_t clock_ns(void)
{
    return asked += 100000u; // A tenth of a millisecond: what every tick costs
}

static void sample(void *user, const uint32_t tick, void *input)
{
    const bool second = user != NULL;
    *(Controls *)input = second ? (Controls){.push = pushes && tick % 50 == 0 ? (int32_t)(tick / 50 % 11) + 1 : 0}
                                : (Controls){.move = purr_f2(tick / 60 % 2 ? 0.05f : -0.05f, 0.0f)};
}

static void play(const double budget, seen *out)
{
    static purr_local local;
    static purr_views views;
    double now = 0.0;
    asked = 0;
    purr_event_log heard = {.taken = true};
    purr_local_init(&local);
    purr_loopback *net = purr_loopback_create(29);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    purr_server *server = purr_server_create(
        &(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    purr_client *clients[2] = {0};
    uint32_t ran = 0;
    for (int f = 0; f < FRAMES; f++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        if (f % 30 == 0 && f < 60) {
            const int i = f / 30;
            clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)i),
                .server = purr_loopback_address(1), .sample = sample, .user = i ? &pushes : NULL, .lead = 2, .events = i ? NULL : &heard,
                .now_ns = i ? NULL : clock_ns, .resim_budget = budget}, now);
        }
        for (int i = 0; i < 2; i++) if (clients[i]) purr_client_update(clients[i], now);
        purr_server_update(server, now);
        const purr_view_worlds v = purr_client_view(clients[0]);
        purr_local_events(&local, &heard);
        purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &local, &views);
        const purr_client_status s = purr_client_status_of(clients[0]);
        out->predicts[f] = s.state == PURR_SESSION_CONNECTED && s.predicted_tick > s.verified_tick;
        out->sure[f] = out->predicts[f] ? purr_world_hash(purr_client_verified_world(clients[0])) : 0u;
        out->drawn[f] = out->predicts[f] ? purr_world_hash(purr_client_world(clients[0])) : 0u;
        out->ran[f] = s.run_ticks - ran;
        ran = s.run_ticks;
        if (f == FRAMES - 1) {
            PURR_CHECK(s.state == PURR_SESSION_CONNECTED && !s.resyncs && !s.world_resends);
            out->delay = s.delay_ticks;
        }
    }
    out->heard = local.Heard;
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_event_log_free(&heard);
    purr_local_free(&local);
}

// How often the second's worlds were others than the first's, for how many frames in all and at the most
static void compare(const seen *once, const seen *spread, int *times, int *frames, int *longest, uint32_t most[2])
{
    int apart = 0;
    *times = *frames = *longest = 0;
    most[0] = most[1] = 0;
    for (int f = 200; f < FRAMES; f++) {
        PURR_CHECK(once->predicts[f] && spread->predicts[f]);
        PURR_CHECK(once->sure[f] == spread->sure[f]); // The match
        if (once->ran[f] > most[0]) most[0] = once->ran[f];
        if (spread->ran[f] > most[1]) most[1] = spread->ran[f];
        apart = once->drawn[f] == spread->drawn[f] ? 0 : apart + 1;
        *times += apart == 1;
        *frames += apart != 0;
        if (apart > *longest) *longest = apart;
    }
    PURR_CHECK(once->delay == 0 && spread->delay == 0);
    // Each event heard once, whenever it was
    PURR_CHECK(once->heard.sure > 300 && once->heard.sure == spread->heard.sure && once->heard.sureSum == spread->heard.sureSum);
}

static seen once, spread;

PURR_TEST(predict_anew_draws_what_a_run_in_one_frame_would)
{
    pushes = false;
    play(0.004, &once);
    play(0.0003, &spread);
    int times, frames, longest;
    uint32_t most[2];
    compare(&once, &spread, &times, &frames, &longest, most);
    printf("    %d times apart, for %d frames at the most; at the most %u ticks a frame, and %u in one\n", times, longest, most[1], most[0]);
    PURR_CHECK(times > 50);
    PURR_CHECK(longest <= 8); // About as many ticks as it's ahead
    PURR_CHECK(most[0] >= 9 && most[1] <= 5);
    PURR_CHECK(once.heard.times == spread.heard.times && once.heard.sum == spread.heard.sum);
}

// What the first player's machine guessed wrong runs again at once, whatever runs beside it then. What came into the range a
// few frames ago is only wrong on the machine that ran its ticks again since: the two are each at a tick of their own from
// there, until both guess wrong
PURR_TEST(predict_anew_goes_where_a_guess_was_wrong)
{
    pushes = true;
    play(0.004, &once);
    play(0.0003, &spread);
    int times, frames, longest;
    uint32_t most[2];
    compare(&once, &spread, &times, &frames, &longest, most);
    printf("    %d times apart, for %d of %d frames; at the most %u ticks a frame\n", times, frames, FRAMES - 200, most[1]);
    PURR_CHECK(times > 25);
    PURR_CHECK(frames < (FRAMES - 200) * 3 / 4);
    PURR_CHECK(most[1] >= 9);
}
