#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// predictionRange: a client's predicted ticks leave out what's farther than
// that from its player's own entities. A far walker stays in its predicted
// world as the server last confirmed it, so it ticks once, as each tick is
// confirmed; a near one is predicted as before. Every confirmed tick still
// comes out as the server's.
//
// Two walkers, one 4 units from where the players start and one 100 units
// away, with a range of 10. The mover stays put for its first five seconds,
// then runs to x = 96 in a second, beside the other walker: the two change
// places. The other player stays where it started: its own client predicts
// the first walker throughout.

#define RUN_FROM 300u
#define RUN_TO 360u

static purr_loopback *net;
static purr_server *server;
static purr_client *mover;
static purr_client *other;
static double now;

static void move_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    Controls *c = input;
    *c = (Controls){0};
    if (tick >= RUN_FROM && tick < RUN_TO) c->move = purr_f2(1.6f, 0.0f);
}

static void still_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){0};
}

static purr_client *join(const uint32_t endpoint, const purr_sample_fn sample)
{
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, endpoint),
        .server = purr_loopback_address(1),
        .sample = sample,
        .lead = 2,
    };
    return purr_client_create(&desc, now);
}

static void start(const purr_net_conditions conditions)
{
    now = 0.0;
    net = purr_loopback_create(17);
    purr_loopback_set_conditions(net, conditions);
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    mover = join(2, move_sample);
    other = join(3, still_sample);
}

static void finish(void)
{
    purr_client_destroy(mover);
    purr_client_destroy(other);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// A walker's body in a world: false while it has none.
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

// What a client shows of a near walker and a far one, against what it knows
// of them, frame by frame while it runs ahead.
typedef struct watched {
    int frames;     // Frames with both walkers in both worlds
    int far_same;   // ...in which it showed the far walker exactly as it knew it
    int near_ahead; // ...and the near one run every tick it predicted past that
    int far_counted; // ...and `with Far` run for the far one alone, in each tick it predicted
} watched;

static void watch(const purr_client *c, const int32_t near, const int32_t far, watched *out)
{
    const purr_client_status status = purr_client_status_of(c);
    if (status.state != PURR_SESSION_CONNECTED || status.predicted_tick <= status.verified_tick) return;
    Body shown_near, known_near, shown_far, known_far;
    const void *shown = purr_client_world(c), *known = purr_client_verified_world(c);
    if (!walker(shown, near, &shown_near) || !walker(known, near, &known_near) || !walker(shown, far, &shown_far)
        || !walker(known, far, &known_far)) return;
    out->frames++;
    if (memcmp(&shown_far, &known_far, sizeof shown_far) == 0) out->far_same++;
    // Run every predicted tick: by Purr's system and by the one written in C
    const int ahead = (int)(status.predicted_tick - status.verified_tick);
    if (shown_near.ran - known_near.ran == ahead && shown_near.aged - known_near.aged == ahead) out->near_ahead++;
    const int counted = ((const purr_world *)shown)->FarSeen.ticks - ((const purr_world *)known)->FarSeen.ticks;
    if (counted == ahead) out->far_counted++;
}

typedef struct phase {
    watched mover;  // Walker 1 near, 2 far; then, once it has run, the other way round
    watched other;  // Walker 1 near, 2 far, throughout
} phase;

// Runs everything until `until`, in frames of 11 and 22 milliseconds.
static void run(const double until, phase *seen, const bool ran)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        purr_client_update(mover, now);
        purr_client_update(other, now);
        purr_server_update(server, now);
        if (!seen) continue;
        watch(mover, ran ? 2 : 1, ran ? 1 : 2, &seen->mover);
        watch(other, 1, 2, &seen->other);
    }
}

static void check_all_of(const watched *w)
{
    PURR_CHECK(w->frames > 100);
    PURR_CHECK(w->far_same == w->frames); // Never run in a predicted tick
    PURR_CHECK(w->near_ahead == w->frames); // Run in every one
    PURR_CHECK(w->far_counted == w->frames);
}

static void check_confirmed_as_the_server(void)
{
    PURR_CHECK(purr_client_status_of(mover).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(other).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(mover).resyncs == 0 && purr_client_status_of(mover).world_resends == 0);
    // Nothing is Far on the server, nor in a confirmed world
    PURR_CHECK(((const purr_world *)purr_server_world(server))->FarSeen.ticks == 0);
    PURR_CHECK(((const purr_world *)purr_client_verified_world(mover))->FarSeen.ticks == 0);
    PURR_CHECK(purr_client_status_of(other).resyncs == 0 && purr_client_status_of(other).world_resends == 0);
    // Both walkers ran every tick the server did, as far as each client knows
    for (int32_t id = 1; id <= 2; id++) {
        Body truth, known;
        PURR_CHECK(walker(purr_server_world(server), id, &truth));
        PURR_CHECK(walker(purr_client_verified_world(mover), id, &known));
        PURR_CHECK(known.ran > 0 && known.ran <= truth.ran && truth.ran - known.ran < 60);
    }
}

static void check_far_walkers_wait(const purr_net_conditions conditions)
{
    start(conditions);
    phase before = {0};
    run(5.0, &before, false);
    check_all_of(&before.mover);
    check_all_of(&before.other);
    run(7.0, NULL, false); // The mover runs over
    phase after = {0};
    run(12.0, &after, true);
    check_all_of(&after.mover);
    check_all_of(&after.other);
    check_confirmed_as_the_server();
    finish();
}

// Views draw a far walker from the confirmed worlds the frame presents,
// blended on their clock: where the drawn world has it the same at both ends
// of every tick, it would only move a tick at a time. A near one is drawn
// from the predicted worlds as ever.
PURR_TEST(predict_near_draws_far_walkers_blended_as_confirmed)
{
    start((purr_net_conditions){.latency = 0.1});
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    int frames = 0, far_right = 0, between = 0, near_right = 0;
    bool odd = false;
    while (now < 5.0) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        purr_client_update(mover, now);
        purr_client_update(other, now);
        purr_server_update(server, now);
        const purr_view_worlds v = purr_client_view(mover);
        Body confirmed, before, shown, shown_before;
        if (!v.current || !v.previous || !v.verified || !v.verified_previous || !walker(v.verified, 2, &confirmed)
            || !walker(v.verified_previous, 2, &before) || !walker(v.current, 1, &shown) || !walker(v.previous, 1, &shown_before)) continue;
        purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &local, &views);
        purr_client_mark_presented(mover);
        frames++;
        const float expected = before.position.y + (confirmed.position.y - before.position.y) * v.verified_alpha;
        if (purr_abs_f(local.Drawn.secondY - expected) < 1e-6f) far_right++;
        if (purr_abs_f(local.Drawn.secondY - before.position.y) > 1e-6f && purr_abs_f(local.Drawn.secondY - confirmed.position.y) > 1e-6f) between++;
        const float near_expected = shown_before.position.y + (shown.position.y - shown_before.position.y) * v.alpha;
        if (purr_abs_f(local.Drawn.firstY - near_expected) < 1e-6f) near_right++;
    }
    PURR_CHECK(frames > 100);
    PURR_CHECK(far_right == frames);
    PURR_CHECK(between > frames / 4); // Blended, not a tick at a step
    PURR_CHECK(near_right == frames);
    purr_local_free(&local);
    finish();
}

PURR_TEST(predict_near_leaves_far_walkers_as_confirmed)
{
    check_far_walkers_wait((purr_net_conditions){.latency = 0.1});
}

PURR_TEST(predict_near_holds_on_a_bad_network)
{
    check_far_walkers_wait((purr_net_conditions){.latency = 0.12, .jitter = 0.06, .loss = 0.2});
}
