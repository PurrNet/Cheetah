#include <string.h>

#include "game.h"
#include "purr_test.h"

// Local handlers of the match's events (`local event(Hit hit) ...`), on a C
// host that ticks a world itself, on machines of a match on a loopback network
// in made-up time, and on one machine through a session.

static purr_views views;

static bool shield_at(const uint32_t tick)
{
    return (tick >= 89u && tick <= 92u) || (tick >= 149u && tick <= 152u) || (tick >= 239u && tick <= 242u);
}

static purr_entity target(const purr_world *w, const int32_t id)
{
    for (uint32_t i = 0; w && i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Target(w, e) && purr_get_Target(w, e).id == id) return e;
    }
    return (purr_entity){0};
}

static void check_rang(const Heard *heard)
{
    PURR_CHECK(heard->rang == 11 && heard->rangTicks == 0x7FF);
    PURR_CHECK(heard->rangAgain == 0 && heard->rangLate == 0);
}

// A host with one world and no server: a tick's events are heard by both kinds of handler at the next frame, and the
// world goes the same with a log as without. What the world started with is recorded as Shown by the host itself
// (purr_game.hear_arrived).
PURR_TEST(local_events_plain_host)
{
    static purr_world world, quiet, before;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_world_init(&quiet, 1.0f / 60.0f);
    purr_local_init(&local);
    PURR_REQUIRE(purr_game_api.hear_arrived != NULL);
    purr_game_api.hear_arrived(&world, NULL, &events);
    // The scene and its three targets, Shown once for each handler, then their query rows
    PURR_CHECK(events.count == 5);
    PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    PURR_CHECK(local.Heard.spawned == 0xE && local.Heard.sureSpawned == 0xE && local.Heard.entities == 4);
    for (int32_t id = 1; id <= 3; id++) PURR_CHECK(purr_get_Target_local(&local, target(&world, id)).born == id);
    // Its handlers' queries go through the world as it started: all three targets
    PURR_CHECK(local.Heard.company == 0xE && local.Heard.sureCompany == 0xE);
    // A world it had says which of them are new to it: none of its own
    purr_game_api.hear_arrived(&world, &world, &events);
    PURR_CHECK(events.count == 0);
    purr_world *both[] = {&world, &quiet};
    for (int i = 0; i < 2; i++) {
        purr_world_player_joined(both[i], purr_player_from_index(0));
        purr_world_player_joined(both[i], purr_player_from_index(1));
    }
    for (uint32_t tick = 0; tick < 260u; tick++) {
        for (int i = 0; i < 2; i++) purr_world_set_input(both[i], purr_player_from_index(1), (Controls){.shield = shield_at(tick)});
        purr_world_tick_events(&world, NULL, &events);
        purr_world_tick(&quiet);
        PURR_CHECK(purr_world_hash(&world) == purr_world_hash(&quiet));
        if (tick == 199u) purr_world_copy(&before, &world); // With target 2, and without target 5
        if (tick % 3u != 2u) continue;
        purr_local_events(&local, &events);
        PURR_CHECK(events.count == 0);
        purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
        if (tick < 30u) PURR_CHECK(local.Heard.struck == 0);
    }
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1.0f, NULL, NULL, 1.0f, &local, &views);
    const Heard *heard = &local.Heard;
    // The shield was up at 90, 150 and 240: kinds 1 and 4, no 2 or 3
    PURR_CHECK(heard->struck == 2 && heard->kinds == ((1 << 1) | (1 << 4)));
    PURR_CHECK(heard->sureStruck == 2 && heard->sure == heard->kinds);
    PURR_CHECK(heard->health == 3); // As the last hit left it: the match's handler ran first
    PURR_CHECK(heard->notes == 2);  // A local handler sends local events on
    check_rang(heard);
    PURR_CHECK(heard->sureRang == 11);
    PURR_CHECK(heard->glanced == 1 && heard->sureGlanced == 1);
    PURR_CHECK(heard->glancedAt.x == 1.5f && heard->glancedAt.y == -1.0f && heard->glancedTick == 150);
    // The three first targets came as the world started, before any tick; then the players, and target 5
    PURR_CHECK(heard->spawned == (0xE | 1 << 5) && heard->sureSpawned == (0xE | 1 << 5));
    PURR_CHECK(heard->entities == 7 && heard->shielded == 1);
    PURR_CHECK(heard->joined == 2);
    // Destroyed is heard with the entity's components as they were
    PURR_CHECK(heard->destroyed == 1 << 2 && heard->sureDestroyed == 1 << 2 && heard->destroyedHealth == 5);
    // Local fields a handler wrote are the entity's, for views to read
    PURR_CHECK(purr_get_Target_local(&local, target(&world, 1)).struck == 2 && heard->looked == 2);
    PURR_CHECK(purr_get_Target_local(&local, target(&world, 5)).born == 5);
    // Against the world as it was at tick 200: target 5 is all it has since, as it is now
    purr_game_api.hear_arrived(&world, &before, &events);
    PURR_REQUIRE(events.count == 2);
    const purr_heard *arrived = (const purr_heard *)events.bytes;
    PURR_CHECK(purr_entity_equal(arrived->target, target(&world, 5)) && arrived->tick == (uint32_t)world.Time.tick);
    PURR_CHECK(arrived->as == 0); // Straight from the game: for both kinds of handler
    // ...and the rows its handlers' queries read, which are that world's too: targets 1, 3 and 5
    const purr_heard *rows = (const purr_heard *)(events.bytes + arrived->size);
    PURR_CHECK(rows->event == PURR_HEARD_ROWS && rows->tick == arrived->tick && rows->same == 3);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&quiet);
    purr_world_free(&before);
}

// ---------------------------------------------------------------------------
// A match on a network

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[3];
static int who[3] = {0, 1, 2};
static double now;
static purr_local local;       // The first player's machine's
static purr_event_log heard_0; // ...and what its client hands it of the match
static purr_local late;        // The third's, who joins late
static purr_event_log heard_2;

// When the first player's machine heard things: the tick it had predicted up
// to, and the tick the server had confirmed up to
static uint32_t glanced_predicted, glanced_sure;
static uint32_t wrong_hit_predicted, wrong_hit_health;
static uint32_t spawn_sure_at, start_sure_at;
static purr_entity predicted_spawn;
static uint32_t wrong_destroy_frames;

static void sample(void *user, const uint32_t tick, void *input)
{
    const int player = *(const int *)user;
    Controls *c = input;
    *c = (Controls){0};
    c->shield = player == 1 && shield_at(tick);
}

static purr_client *join(const int number, purr_event_log *events)
{
    if (events) events->taken = true;
    const purr_client_desc desc = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u),
        .server = purr_loopback_address(1),
        .sample = sample,
        .user = &who[number],
        .lead = 2,
        .events = events,
    };
    clients[number] = purr_client_create(&desc, now);
    return clients[number];
}

// A frame on a machine: what its client heard of the match, then its views.
static void frame(purr_local *l, const purr_client *c, purr_event_log *events)
{
    const purr_view_worlds view = purr_client_view(c);
    purr_local_events(l, events);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, l, &views);
}

static void first_frame(void)
{
    const purr_client_status status = purr_client_status_of(clients[0]);
    const purr_view_worlds view = purr_client_view(clients[0]);
    const purr_world *drawn = view.current;
    const purr_world *confirmed = view.verified;
    const Heard before = local.Heard;
    const purr_entity three = target(confirmed, 3);
    const purr_entity four = target(drawn, 4);
    if (drawn && !purr_entity_is_null(three) && !purr_has_Target(drawn, three)) wrong_destroy_frames++;
    frame(&local, clients[0], &heard_0);
    const Heard *heard = &local.Heard;
    if (heard->glanced > before.glanced) glanced_predicted = status.predicted_tick;
    if (heard->sureGlanced > before.sureGlanced) glanced_sure = status.verified_tick;
    if ((heard->kinds & ~before.kinds) & (1 << 2)) {
        wrong_hit_predicted = status.predicted_tick;
        wrong_hit_health = (uint32_t)heard->health;
    }
    if ((heard->sureSpawned & ~before.sureSpawned) & (1 << 5)) spawn_sure_at = status.verified_tick;
    if ((heard->sureStarted & ~before.sureStarted) & (1 << 5)) start_sure_at = status.verified_tick;
    if (!purr_entity_is_null(four)) {
        predicted_spawn = four;
        PURR_CHECK(purr_get_Target_local(&local, four).born == 4);
    }
    // Nothing is certain before the server said so
    PURR_CHECK((heard->sure & ((1 << 2) | (1 << 3))) == 0);
    PURR_CHECK((heard->sureSpawned & (1 << 4)) == 0 && (heard->sureDestroyed & (1 << 3)) == 0);
    PURR_CHECK((heard->sureStarted & (1 << 4)) == 0);
    PURR_CHECK(heard->sureStruck <= heard->struck && heard->sureRang <= heard->rang);
}

// Runs everything until `until`, in frames of 11 and 22 milliseconds.
static void run(const double until)
{
    bool odd = false;
    while (now < until) {
        now += (odd = !odd) ? 0.011 : 0.022;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 3; i++) {
            if (clients[i]) purr_client_update(clients[i], now);
        }
        purr_server_update(server, now);
        first_frame();
        if (clients[2]) frame(&late, clients[2], &heard_2);
    }
}

PURR_TEST(local_events_net_heard_once_through_wrong_predictions)
{
    now = 0.0;
    net = purr_loopback_create(2024);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.05});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    purr_local_init(&local);
    purr_local_init(&late);
    heard_0 = (purr_event_log){0};
    heard_2 = (purr_event_log){0};
    glanced_predicted = glanced_sure = wrong_hit_predicted = wrong_hit_health = spawn_sure_at = start_sure_at = wrong_destroy_frames = 0;
    predicted_spawn = (purr_entity){0};
    join(0, &heard_0);
    join(1, NULL);
    const Heard *heard = &local.Heard;

    // Past tick 30: a hit every machine predicted right is heard once, and
    // once more when the server confirmed it
    run(1.2);
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 40 && match->Time.tick < 80);
    PURR_CHECK(heard->struck == 1 && heard->kinds == 1 << 1 && heard->sureStruck == 1 && heard->sure == 1 << 1);
    PURR_CHECK(heard->health == 4 && heard->notes == 1);
    PURR_CHECK(purr_get_Target_local(&local, target(match, 1)).struck == 1 && heard->looked == 1);
    // The targets were in the world it was sent, spawned before it had one: heard as it came, by both
    // kinds of handler, with the scene, and then each player's entity as its tick spawned it
    PURR_CHECK(heard->spawned == 0xE && heard->sureSpawned == 0xE && heard->entities == 6);
    // ...where Spawned, a moment of the match's and not of what this machine was given, is heard of none
    PURR_CHECK(heard->started == 0 && heard->sureStarted == 0);
    for (int32_t id = 1; id <= 3; id++) PURR_CHECK(purr_get_Target_local(&local, target(match, id)).born == id);

    // Past tick 96. The shield went up at 89, which the first player's machine
    // heard of a round trip late: it ran the ticks around it again, and each
    // sent its Rang again, heard once. It predicted a hit at 90 the server
    // never had: heard as it predicted it, never confirmed, and not taken
    // back. And a destroy at 91 the server never made: heard, with the entity
    // back since.
    run(2.2);
    match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 100 && match->Time.tick < 145);
    PURR_CHECK(purr_client_status_of(clients[0]).again_ticks > 0);
    check_rang(heard);
    PURR_CHECK(heard->sureRang == 11);
    PURR_CHECK(heard->struck == 2 && heard->kinds == ((1 << 1) | (1 << 2)));
    PURR_CHECK(heard->sureStruck == 1 && heard->sure == 1 << 1);
    PURR_CHECK(wrong_hit_predicted >= 90u && wrong_hit_health == 3u); // As that tick left it, in the world that predicted it
    PURR_CHECK(match->Time.tick > 100 && purr_get_Target(match, target(match, 1)).health == 4);
    PURR_CHECK(wrong_destroy_frames > 0);
    PURR_CHECK(heard->destroyed == 1 << 3 && heard->sureDestroyed == 0);
    PURR_CHECK(!purr_entity_is_null(target(purr_client_world(clients[0]), 3)));
    PURR_CHECK(heard->entities == 7); // The corrected predicted removal restores availability once.

    // Past tick 151. The shield was up at 150, so only the tick as the server
    // ran it sent Glanced: heard late, once, with what its turn left. The hit
    // at 151 is another event than the one predicted: both are heard, and only
    // the server's is confirmed.
    join(2, &heard_2);
    run(3.2);
    match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 160 && match->Time.tick < 200);
    PURR_CHECK(heard->glanced == 1 && heard->sureGlanced == 1 && heard->glancedTick == 150);
    PURR_CHECK(heard->glancedAt.x == 1.5f && heard->glancedAt.y == -1.0f);
    PURR_CHECK(glanced_predicted > 152u); // It had run past the tick by then
    PURR_CHECK(glanced_sure > 150u);      // ...and the server had confirmed it by the time its verified handler ran
    PURR_CHECK(heard->struck == 4 && heard->kinds == ((1 << 1) | (1 << 2) | (1 << 3) | (1 << 4)));
    PURR_CHECK(heard->sureStruck == 2 && heard->sure == ((1 << 1) | (1 << 4)));
    PURR_CHECK(heard->notes == 4);
    PURR_CHECK(purr_get_Target_local(&local, target(match, 1)).struck == 4);
    // The machine that joined since hears what's sent from then on, and nothing from before
    PURR_CHECK(purr_client_status_of(clients[2]).state == PURR_SESSION_CONNECTED);
    PURR_CHECK(late.Heard.rang == 0 && late.Heard.destroyed == 0 && (late.Heard.kinds & ((1 << 1) | (1 << 2))) == 0);
    PURR_CHECK(late.Heard.sure == 1 << 4 && late.Heard.sureGlanced == 1);
    // ...but for the entities of the world it was sent, which are new to it: the scene, the targets
    // as they were by then, the two players' entities, and then its own as its tick spawned it
    PURR_CHECK(late.Heard.spawned == 0xE && late.Heard.sureSpawned == 0xE && late.Heard.entities == 7);
    PURR_CHECK(purr_get_Target_local(&late, target(match, 1)).born == 1);
    // ...whose handlers' queries go through that world, for both kinds of handler
    PURR_CHECK(late.Heard.company == 0xE && late.Heard.sureCompany == 0xE && heard->company == 0xE && heard->sureCompany == 0xE);
    // A machine hears every join from its own on: the world it was sent is from before it
    PURR_CHECK(heard->joined == 3 && heard->entities == 8 && late.Heard.joined == 1);

    // Past tick 241. Target 2 went at 200, for good. At 241 the first player's
    // machine predicted target 4, and the server had target 5 there, on the
    // same causal spawn: corrected values do not create another lifetime or
    // replay the local EarlySpawned handler. Verified handlers use confirmed values.
    run(4.6);
    match = purr_server_world(server);
    const purr_entity five = target(match, 5);
    PURR_REQUIRE(match->Time.tick > 250 && !purr_entity_is_null(five) && purr_entity_is_null(target(match, 4)));
    PURR_CHECK(heard->destroyed == ((1 << 3) | (1 << 2)) && heard->sureDestroyed == 1 << 2 && heard->destroyedHealth == 5);
    PURR_REQUIRE(purr_entity_equal(five, predicted_spawn));
    PURR_CHECK((heard->spawned & ((1 << 4) | (1 << 5))) == (1 << 4));
    PURR_CHECK(heard->sureSpawned == (0xE | 1 << 5) && spawn_sure_at > 241u);
    // Spawned of the same spawn: heard once as predicted, and as the server's confirmed tick made it once that came
    PURR_CHECK(heard->started == 1 << 4 && heard->sureStarted == 1 << 5 && start_sure_at > 241u);
    PURR_CHECK(purr_get_Target_local(&local, five).born == 4);
    PURR_CHECK(heard->shielded == 0); // The local handler ran at the original predicted spawn.
    // The machine that joined late predicted the same, and put it right the same
    PURR_CHECK(late.Heard.sureSpawned == (0xE | 1 << 5) && purr_get_Target_local(&late, five).born == 4);
    PURR_CHECK(late.Heard.started == 1 << 4 && late.Heard.sureStarted == 1 << 5);
    PURR_CHECK(late.Heard.destroyed == 1 << 2 && late.Heard.sureDestroyed == 1 << 2);
    check_rang(heard);
    PURR_CHECK(heard->sureRang == 11 && heard->struck == 4 && heard->sureStruck == 2);
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(purr_client_status_of(clients[i]).state == PURR_SESSION_CONNECTED);
        PURR_CHECK(purr_client_status_of(clients[i]).resyncs == 0 && purr_client_status_of(clients[i]).world_resends == 0);
    }
    for (int i = 0; i < 3; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_event_log_free(&heard_0);
    purr_event_log_free(&heard_2);
    purr_local_free(&local);
    purr_local_free(&late);
}

// A machine that stopped for longer than the server keeps ticks is sent the
// world again. What was spawned in the ticks it missed and is still there is
// new to it: Shown as the world comes, once, to both kinds of handler, and
// nothing it had is Shown again. What those ticks sent, their handlers that
// wait for confirmation hear with that world, and the others don't.
PURR_TEST(local_events_a_world_sent_again_says_what_is_new)
{
    now = 0.0;
    net = purr_loopback_create(77);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    server = purr_server_create(&desc, now);
    memset(clients, 0, sizeof clients);
    purr_local_init(&local);
    purr_local_init(&late);
    heard_0 = (purr_event_log){0};
    heard_2 = (purr_event_log){0};
    wrong_destroy_frames = 0;
    join(0, &heard_0);
    join(1, NULL);
    run(3.0);
    const Heard *heard = &local.Heard;
    const purr_world *match = purr_server_world(server);
    PURR_REQUIRE(match->Time.tick > 160 && match->Time.tick < 199);
    PURR_CHECK(heard->spawned == 0xE && heard->sureSpawned == 0xE && heard->entities == 7);
    const Heard before = *heard;

    // Its machine stops: the server goes past target 2's end, at 200, and target 5's spawn, at 241
    purr_client *stopped = clients[0];
    clients[0] = NULL;
    while (now < 7.5) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(clients[1], now);
        purr_server_update(server, now);
    }
    clients[0] = stopped;
    run(10.0);
    match = purr_server_world(server);
    const purr_entity five = target(match, 5);
    PURR_REQUIRE(purr_client_status_of(clients[0]).state == PURR_SESSION_CONNECTED && !purr_entity_is_null(five));
    // Further behind than the server keeps ticks for: the world again, with nothing wrong with the one it had
    PURR_CHECK(purr_client_status_of(clients[0]).resyncs == 0 && purr_client_status_of(clients[0]).world_resends == 1);
    // Target 5 is all that's new to it: heard once, with what its handler wrote for it
    PURR_CHECK(heard->spawned == (0xE | 1 << 5) && heard->sureSpawned == (0xE | 1 << 5));
    PURR_CHECK(heard->entities == before.entities + 1);
    PURR_CHECK(purr_get_Target_local(&local, five).born == 5);
    // The match's own events of that time: confirmed, and never predicted here
    PURR_CHECK(heard->destroyed == before.destroyed && heard->started == before.started);
    PURR_CHECK(before.sureDestroyed == 0 && heard->sureDestroyed == 1 << 2);
    PURR_CHECK(before.sureStarted == 0 && heard->sureStarted == 1 << 5);
    PURR_CHECK(heard->joined == before.joined);
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_event_log_free(&heard_0);
    purr_event_log_free(&heard_2);
    purr_local_free(&local);
    purr_local_free(&late);
}

// ---------------------------------------------------------------------------
// One machine: a session runs the server and its own player

static void sample_own(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.shield = shield_at(tick)};
}

PURR_TEST(local_events_single_machine)
{
    static purr_local own;
    purr_local_init(&own);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample_own});
    double at = 0.0;
    purr_session_events(s); // Before its first tick, so it records from there
    purr_session_start(s, NULL, at);
    bool odd = false;
    while (at < 4.6) {
        at += (odd = !odd) ? 0.011 : 0.022;
        purr_session_update(s, at);
        const purr_view_worlds view = purr_session_view(s);
        purr_local_events(&own, purr_session_events(s));
        purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &own, &views);
        PURR_CHECK(own.Heard.sureStruck <= own.Heard.struck);
    }
    const purr_world *match = purr_session_server_world(s);
    PURR_REQUIRE(match && match->Time.tick > 250);
    const Heard *heard = &own.Heard;
    // Its own shield is its own input: nothing was predicted wrong, and each
    // event was heard once, and once more as verified
    PURR_CHECK(heard->struck == 2 && heard->kinds == ((1 << 1) | (1 << 4)) && heard->sureStruck == 2 && heard->sure == heard->kinds);
    check_rang(heard);
    PURR_CHECK(heard->sureRang == 11 && heard->glanced == 1 && heard->sureGlanced == 1);
    // What its match started with is new to it too: its own player's world is one it was sent
    PURR_CHECK(heard->spawned == (0xE | 1 << 5) && heard->sureSpawned == (0xE | 1 << 5));
    PURR_CHECK(heard->entities == 6);
    PURR_CHECK(heard->destroyed == 1 << 2 && heard->sureDestroyed == 1 << 2);
    PURR_CHECK(heard->notes == 2 && heard->looked == 2);
    PURR_CHECK(purr_session_status_of(s).client.resyncs == 0 && purr_session_status_of(s).client.world_resends == 0);
    purr_session_destroy(s);
    purr_local_free(&own);
}
