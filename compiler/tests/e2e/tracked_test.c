#include <string.h>

#include "game.h"
#include "purr_test.h"

// A player's head and hands through a match on a real network's delay: every machine has the very same ones, a guess of
// them follows on where they were going, and a player nothing is heard from for long keeps them.

static purr_loopback *net;
static purr_server *server;
static purr_client *mover, *watcher;
static double now;
static bool moving;
static float speed; // Of the head, metres a second

static TrackedTransform hand(const double t, const double phase)
{
    const float half = (float)(0.6 * purr_sin_d(4.0 * t + phase));
    return (TrackedTransform){
        .position = purr_f3((float)(0.3 * purr_sin_d(5.0 * t + phase)) + 0.00003f, 1.2f, (float)(0.2 * purr_cos_d(5.0 * t))),
        .rotation = {{0.0f, purr_sin_f(half), 0.0f, purr_cos_f(half)}},
    };
}

static void move_sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    Rig *rig = input;
    *rig = (Rig){0};
    const double t = moving ? tick / 60.0 : 0.0;
    rig->head = (TrackedTransform){.position = purr_f3((float)(t * (double)speed), 1.7f, 0.0f), .rotation = purr_identity_q()};
    if (speed == 0.0f) rig->head = hand(t, 0.0);
    rig->hands.left = hand(t, 1.0);
    rig->hands.right = hand(t, 2.0);
    rig->feet.at[1] = hand(t, 3.0);
}

static void still_sample(void *user, const uint32_t tick, void *input)
{
    (void)user, (void)tick;
    *(Rig *)input = (Rig){0}; // Rotations nobody set: identity in the match
}

static purr_client *join(const uint32_t endpoint, const purr_sample_fn sample)
{
    const purr_client_desc desc = {.game = &purr_game_api, .transport = purr_loopback_endpoint(net, endpoint),
                                   .server = purr_loopback_address(1), .sample = sample, .lead = 2};
    return purr_client_create(&desc, now);
}

static bool body_of(const void *world, const purr_client *of, Body *out)
{
    const purr_world *w = world;
    const int32_t player = purr_player_index(purr_client_status_of(of).player);
    for (uint32_t row = 0; w && row < w->arch0_Owner_Body.count; row++) {
        if (purr_player_index(PURR_AT(w, arch0_Owner_Body, Owner, row).player) != player) continue;
        *out = PURR_AT(w, arch0_Owner_Body, Body, row);
        return true;
    }
    return false;
}

static void start(const double latency, const float loss)
{
    now = 0.0;
    net = purr_loopback_create(7);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = latency, .loss = loss});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    mover = join(2, move_sample);
    watcher = join(3, still_sample);
}

static void frame(void)
{
    now += 1.0 / 60.0;
    purr_loopback_set_time(net, now);
    purr_client_update(mover, now);
    purr_client_update(watcher, now);
    purr_server_update(server, now);
}

static void finish(void)
{
    purr_client_destroy(mover);
    purr_client_destroy(watcher);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

PURR_TEST(tracked_is_the_same_on_every_machine)
{
    moving = true;
    speed = 0.0f;
    start(0.05, 0.05f);
    while (now < 12.0) frame();
    const purr_client_status a = purr_client_status_of(mover), b = purr_client_status_of(watcher);
    PURR_CHECK(a.state == PURR_SESSION_CONNECTED && b.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(a.resyncs == 0 && b.resyncs == 0 && a.world_resends == 0 && b.world_resends == 0);
    Body body;
    PURR_CHECK(body_of(purr_client_verified_world(watcher), mover, &body));
    PURR_CHECK(body.headTurn.value.w > 0.0f && body.head.y == 1.2f);
    // In steps of a tenth of a millimetre, and of a millimetre and a centimetre where the game says so
    PURR_CHECK(purr_abs_f(body.left.x * 1e4f - purr_round_f(body.left.x * 1e4f)) < 0.001f);
    PURR_CHECK(purr_abs_f(body.right.x * 1e3f - purr_round_f(body.right.x * 1e3f)) < 0.001f);
    PURR_CHECK(purr_abs_f(body.foot.x * 1e2f - purr_round_f(body.foot.x * 1e2f)) < 0.001f);
    PURR_CHECK(body_of(purr_client_verified_world(mover), watcher, &body));
    PURR_CHECK(body.headTurn.value.w == 1.0f && body.kept.rotation.value.w == 1.0f);
    finish();
}

PURR_TEST(tracked_guess_goes_on_where_it_was_going)
{
    moving = true;
    speed = 1.0f; // A straight line, so how far a guess went past what's known is what it says
    start(0.06, 0.0f);
    float least = 1000.0f, most = -1000.0f;
    uint32_t seen = 0;
    while (now < 6.0) {
        frame();
        Body shown, known;
        if (now < 3.0 || !body_of(purr_client_world(watcher), mover, &shown) || !body_of(purr_client_verified_world(watcher), mover, &known)) continue;
        const float past = shown.head.x - known.head.x;
        least = purr_min_f(least, past);
        most = purr_max_f(most, past);
        seen++;
    }
    PURR_CHECK(seen > 100);
    PURR_CHECK(least > 0.02f);  // It went on...
    PURR_CHECK(most < 0.055f); // ...no further than 50 ms of it
    PURR_CHECK(purr_client_status_of(watcher).resyncs == 0);
    finish();
}

PURR_TEST(tracked_stays_where_nothing_is_heard)
{
    moving = false;
    speed = 0.0f;
    start(0.3, 0.0f); // Far further ahead than the 0.15 seconds an input is guessed for
    bool kept = true;
    uint32_t seen = 0;
    while (now < 8.0) {
        frame();
        Body shown;
        if (now < 5.0 || !body_of(purr_client_world(watcher), mover, &shown)) continue;
        kept &= shown.left.y == 1.2f && shown.right.y == 1.2f && shown.head.y == 1.2f && shown.foot.y == 1.2f;
        seen++;
    }
    PURR_CHECK(seen > 100 && kept);
    const uint32_t again = purr_client_status_of(watcher).again_ticks;
    while (now < 9.0) frame();
    PURR_CHECK(purr_client_status_of(watcher).again_ticks == again); // Still hands are guessed right: no tick runs again
    finish();
}

// A wrong guess of a hand that a match keeps isn't put right at once on screen: what is drawn goes there
PURR_TEST(tracked_kept_is_eased_after_a_wrong_guess)
{
    moving = false;
    speed = 0.0f;
    start(0.02, 0.0f);
    while (now < 1.0) frame();
    purr_world before = {0}, after = {0};
    purr_world_copy(&before, purr_client_world(watcher));
    purr_world_copy(&after, &before);
    PURR_REQUIRE(before.arch0_Owner_Body.count == 2);
    for (uint32_t row = 0; row < 2; row++) {
        const purr_entity e = PURR_ENTITY_AT(&before, arch0_Owner_Body, row);
        Body body = purr_get_Body(&before, e);
        body.kept = (TrackedTransform){.position = purr_f3(1.0f, 1.2f, 0.0f), .rotation = purr_identity_q()};
        purr_set_Body(&before, e, body);
        body.kept = (TrackedTransform){.position = purr_f3(1.2f, 1.2f, 0.0f), .rotation = {{0.0f, 1.0f, 0.0f, 0.0f}}};
        purr_set_Body(&after, e, body);
    }
    static purr_local local;
    static purr_views views;
    purr_local_init(&local);
    purr_local_correct(&local, &(purr_view_correction){.before = &before, .after = &after, .alpha = 1.0f});
    purr_frame(&after, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(purr_abs_f(local.Drawn.position.x - 1.0f) < 0.001f);
    PURR_CHECK(purr_abs_f(local.Drawn.rotation.value.w) > 0.999f);
    for (int i = 0; i < 120; i++) purr_local_age_views(&local, 1.0f / 60.0f, 0.075f);
    purr_frame(&after, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Drawn.position.x == 1.2f && purr_abs_f(local.Drawn.rotation.value.y) > 0.999f);
    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&after);
    finish();
}
