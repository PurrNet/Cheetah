#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// A machine guesses another player's input by their last one for a while
// (purr_client_desc.guess_seconds), and past that as if they'd let go: every
// field back to its default, but for the ones the game marks [Absolute].
//
// Two players, each a quarter of a second from the server, so each runs half a
// second and more ahead of the last tick it had confirmed. One runs for three
// seconds, a unit a tick, with fire and a key held, then stops; the other
// watches. What the watcher shows of the runner is its predicted world, and
// what's known of them is its verified one, so the two say how far a guess
// carries what the runner was doing, and how far the runner's body moves in
// one update when a guess turns out wrong.

#define RUN_FROM 300u // The runner's ticks
#define RUN_TO 480u
#define WALK_FROM 600u // ...and the watcher's own, later
#define WALK_TO 700u
#define GUESS 9 // 0.15 seconds at 60 ticks a second

static purr_loopback *net;
static purr_server *server;
static purr_client *runner;
static purr_client *watcher;
static double now;

static void run_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    Controls *c = input;
    *c = (Controls){0};
    c->aim = purr_f2(0.0f, 1.0f); // Where it points, whatever it does
    if (tick < RUN_FROM || tick >= RUN_TO) return;
    c->move = purr_f2(1.0f, 0.0f);
    c->fire = true;
    c->boostHeld = true;
    c->purr_dev.keyboard.space.pressed = true;
}

static void watch_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    Controls *c = input;
    *c = (Controls){0};
    if (tick >= WALK_FROM && tick < WALK_TO) c->move = purr_f2(0.0f, 1.0f);
}

static purr_client *join(const uint32_t endpoint, const purr_sample_fn sample, const double guess_seconds)
{
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, endpoint),
        .server = purr_loopback_address(1),
        .sample = sample,
        .lead = 2,
        .guess_seconds = guess_seconds,
    };
    return purr_client_create(&desc, now);
}

static void start(const purr_net_conditions conditions, const double guess_seconds)
{
    now = 0.0;
    net = purr_loopback_create(41);
    purr_loopback_set_conditions(net, conditions);
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    runner = join(2, run_sample, guess_seconds);
    watcher = NULL;
}

static void finish(void)
{
    purr_client_destroy(runner);
    purr_client_destroy(watcher);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

// Which player a client is: whichever of the two the server heard from first.
static int32_t player_of(const purr_client *c)
{
    return purr_player_index(purr_client_status_of(c).player);
}

// A player's body in a world: false while it has none.
static bool body_of(const void *world, const int32_t player, Body *out)
{
    const purr_world *w = world;
    for (uint32_t row = 0; w && row < w->arch0_Owner_Body.count; row++) {
        if (purr_player_index(PURR_AT(w, arch0_Owner_Body, Owner, row).player) != player) continue;
        *out = PURR_AT(w, arch0_Owner_Body, Body, row);
        return true;
    }
    return false;
}

// What a client shows of a player's body, and what it knows of it.
typedef struct seen {
    bool both;
    Body shown;
    Body known;
} seen;

static seen see(const purr_client *c, const purr_client *whose)
{
    seen s = {0};
    const int32_t player = player_of(whose);
    s.both = body_of(purr_client_world(c), player, &s.shown) && body_of(purr_client_verified_world(c), player, &s.known);
    return s;
}

// What the watcher saw of the runner over a run, update by update.
typedef struct watched {
    int carried_most;  // The most ticks of running it showed past what it knew
    int carried_least; // ...and the least (under 0: it showed the runner behind what it knew)
    int at_guess;      // Updates it showed exactly GUESS ticks of running past what it knew
    int step_most;     // The most the runner's body moved in an update, past the ticks the update confirmed
    int ahead_most;    // The most ticks it ran ahead of the last one confirmed
    bool edges;        // It showed a press, a release or a lift it didn't know of
    bool turned;       // It showed the runner pointing anywhere but where it points
    int pushes_most;   // The most ticks of the held key it showed past what it knew
    int remote_hold_frames;
    int unexpected_holds;
} watched;

static watched seen_so_far;
static float last_x;
static uint32_t last_verified;
static bool last_known;

static void watch(void)
{
    if (!watcher) return;
    const purr_client_status status = purr_client_status_of(watcher);
    const seen s = see(watcher, runner);
    if (status.state != PURR_SESSION_CONNECTED || !s.both) return;
    watched *w = &seen_so_far;
    const int carried = (int)(s.shown.position.x - s.known.position.x);
    if (carried > w->carried_most) w->carried_most = carried;
    if (carried < w->carried_least) w->carried_least = carried;
    if (carried == GUESS) w->at_guess++;
    const int ahead = (int)(status.predicted_tick - status.verified_tick);
    if (ahead > w->ahead_most) w->ahead_most = ahead;
    // Both buttons have identical samples. Only the absolute one should stay
    // visible at the predicted frontier while the verified player holds them.
    if (ahead > GUESS && s.known.boosting) {
        w->remote_hold_frames++;
        if (s.shown.boosting) w->unexpected_holds++;
    }
    if (s.shown.showingBoost != s.known.boosting) w->unexpected_holds++;
    const int pushes = s.shown.pushes - s.known.pushes;
    if (pushes > w->pushes_most) w->pushes_most = pushes;
    w->edges |= s.shown.presses != s.known.presses || s.shown.releases != s.known.releases || s.shown.lifts != s.known.lifts;
    w->turned |= s.shown.facing.x != s.known.facing.x || s.shown.facing.y != s.known.facing.y;
    if (last_known) {
        const int moved = (int)(s.shown.position.x - last_x);
        const int confirmed = (int)(status.verified_tick - last_verified);
        const int step = (moved < 0 ? -moved : moved) - confirmed;
        if (step > w->step_most) w->step_most = step;
    }
    last_x = s.shown.position.x;
    last_verified = status.verified_tick;
    last_known = true;
}

// Runs everything until `until`, in frames of 11 and 22 milliseconds.
static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        purr_client_update(runner, now);
        if (watcher) purr_client_update(watcher, now);
        purr_server_update(server, now);
        watch();
    }
}

static void watch_from_here(void)
{
    seen_so_far = (watched){0};
    last_known = false;
}

static const purr_net_conditions far = {.latency = 0.25};

PURR_TEST(guess_carries_what_a_player_did_only_so_far)
{
    start(far, 0.0);
    watcher = join(3, watch_sample, 0.0);
    watch_from_here();
    run(3.0);
    PURR_CHECK(purr_client_status_of(runner).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_client_status_of(watcher).state == PURR_SESSION_CONNECTED);

    // Nobody does anything: a guess with nothing to let go of is the last
    // input, so no tick runs again. Where the runner points isn't something
    // it's doing, and stays.
    const uint32_t again = purr_client_status_of(watcher).again_ticks;
    run(4.5);
    PURR_CHECK(purr_client_status_of(watcher).again_ticks == again);
    seen s = see(watcher, runner);
    PURR_CHECK(s.both && s.shown.facing.y == 1.0f && s.known.facing.y == 1.0f);

    // The runner runs, and stops. The watcher is half a second and more ahead
    // of what it knows, and shows GUESS ticks of running past that, never more:
    // so that's the most the runner's body moves in an update, as the watcher
    // learns it started and as it learns it stopped.
    run(9.5);
    const watched w = seen_so_far;
    PURR_CHECK(w.ahead_most >= 30);
    PURR_CHECK(w.carried_most == GUESS);
    PURR_CHECK(w.carried_least == 0);
    PURR_CHECK(w.at_guess > 100); // All the while it ran
    PURR_CHECK(w.remote_hold_frames > 100);
    PURR_CHECK(w.unexpected_holds == 0);
    PURR_CHECK(w.step_most <= GUESS);
    PURR_CHECK(w.step_most >= GUESS - 1); // ...which it did move, twice
    PURR_CHECK(w.pushes_most == GUESS); // What match code reads of the devices goes the same way
    // Letting go presses and lifts nothing: the runner's fire and key go up
    // when the server says they did, once
    PURR_CHECK(!w.edges);
    PURR_CHECK(!w.turned); // [Absolute]: kept, however long the guess
    PURR_CHECK(purr_client_status_of(watcher).again_ticks > again + 1000u); // The price: the ticks past the guess, again

    s = see(watcher, runner);
    PURR_CHECK(s.both && s.shown.position.x == (float)(RUN_TO - RUN_FROM) && s.known.position.x == s.shown.position.x);
    PURR_CHECK(s.shown.presses == 1 && s.shown.releases == 1 && s.shown.lifts == 1);
    PURR_CHECK(s.shown.pushes == (int)(RUN_TO - RUN_FROM));

    // Its own input is no guess: the watcher's own body goes as far as it runs
    // ahead, and the runner's machine shows it GUESS ticks past what it knows
    int own_most = 0;
    int theirs_most = 0;
    bool odd = false;
    while (now < 16.0) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        purr_client_update(runner, now);
        purr_client_update(watcher, now);
        purr_server_update(server, now);
        const seen own = see(watcher, watcher);
        const seen theirs = see(runner, watcher);
        const int own_carried = (int)(own.shown.position.y - own.known.position.y);
        const int their_carried = (int)(theirs.shown.position.y - theirs.known.position.y);
        if (own.both && own_carried > own_most) own_most = own_carried;
        if (theirs.both && their_carried > theirs_most) theirs_most = their_carried;
    }
    PURR_CHECK(own_most >= 30);
    PURR_CHECK(theirs_most == GUESS);

    // Every tick's hash matched the server's: a tick run with the others let
    // go is never taken for the tick the server ran
    PURR_CHECK(purr_client_status_of(runner).resyncs == 0 && purr_client_status_of(runner).world_resends == 0);
    PURR_CHECK(purr_client_status_of(watcher).resyncs == 0 && purr_client_status_of(watcher).world_resends == 0);
    Body truth;
    PURR_CHECK(body_of(purr_server_world(server), player_of(runner), &truth) && truth.position.x == (float)(RUN_TO - RUN_FROM));
    PURR_CHECK(body_of(purr_server_world(server), player_of(watcher), &truth) && truth.position.y == (float)(WALK_TO - WALK_FROM));
    finish();
}

// Told to guess for as far as it predicts, a client carries what a player did
// all the way: what it did before there was a limit, and the body moves by as
// much when the guess was wrong.
PURR_TEST(guess_with_no_limit_carries_it_all_the_way)
{
    start(far, 2.0);
    watcher = join(3, watch_sample, 2.0);
    watch_from_here();
    run(12.0);
    const watched w = seen_so_far;
    PURR_CHECK(w.ahead_most >= 30);
    PURR_CHECK(w.carried_most >= 30);
    PURR_CHECK(w.step_most >= 30);
    PURR_CHECK(!w.turned);
    PURR_CHECK(purr_client_status_of(watcher).resyncs == 0 && purr_client_status_of(watcher).world_resends == 0);
    finish();
}

// ...and told not to guess at all, it shows the others where it knows them to be.
PURR_TEST(guess_of_no_ticks_shows_what_is_known)
{
    start(far, 1e-6);
    watcher = join(3, watch_sample, 1e-6);
    watch_from_here();
    run(12.0);
    const watched w = seen_so_far;
    PURR_CHECK(w.ahead_most >= 30);
    PURR_CHECK(w.carried_most == 0 && w.carried_least == 0);
    PURR_CHECK(w.pushes_most == 0);
    PURR_CHECK(!w.edges && !w.turned);
    PURR_CHECK(purr_client_status_of(runner).resyncs == 0 && purr_client_status_of(runner).world_resends == 0);
    PURR_CHECK(purr_client_status_of(watcher).resyncs == 0 && purr_client_status_of(watcher).world_resends == 0);
    const seen s = see(watcher, runner);
    PURR_CHECK(s.both && s.known.position.x == (float)(RUN_TO - RUN_FROM) && s.known.lifts == 1);
    finish();
}

// A network that loses, delays and reorders datagrams: frames come in bursts
// and the ticks confirmed in one update are many, some of them run as if the
// others had let go. The guess still carries no further, and no client's
// world ever differs from the server's. Some of the runner's inputs come late
// here, so how far it ran is the server's to say.
PURR_TEST(guess_holds_on_a_bad_network)
{
    start((purr_net_conditions){.latency = 0.12, .jitter = 0.06, .loss = 0.2}, 0.0);
    watcher = join(3, watch_sample, 0.0);
    watch_from_here();
    run(20.0);
    const watched w = seen_so_far;
    PURR_CHECK(w.ahead_most > GUESS + 5);
    PURR_CHECK(w.carried_most == GUESS && w.carried_least == 0);
    PURR_CHECK(w.pushes_most == GUESS);
    PURR_CHECK(!w.edges && !w.turned);
    PURR_CHECK(purr_client_status_of(runner).resyncs == 0 && purr_client_status_of(runner).world_resends == 0);
    PURR_CHECK(purr_client_status_of(watcher).resyncs == 0 && purr_client_status_of(watcher).world_resends == 0);
    const seen s = see(watcher, runner);
    Body truth = {0};
    PURR_CHECK(body_of(purr_server_world(server), player_of(runner), &truth) && truth.position.x > 100.0f && truth.lifts >= 1);
    PURR_CHECK(s.both && s.known.position.x == truth.position.x && s.known.lifts == truth.lifts);
    PURR_CHECK(s.shown.position.x == truth.position.x && s.shown.pushes == truth.pushes);
    finish();
}
