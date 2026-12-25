#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// PlayerJoined.rejoined, over a network that loses and delays datagrams: every client checks each tick's hash against
// the server's, so one with no resyncs worked the same out by itself, and guessed no other.

#define MACHINES 4

static purr_loopback *net;
static purr_server *server;
static purr_client *clients[MACHINES];
static purr_event_log logs[MACHINES];
static purr_local locals[MACHINES];
static purr_views views;
static double now;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.jump = tick % 7u == 0u};
}

static void start(const uint64_t seed)
{
    now = 0.0;
    net = purr_loopback_create(seed);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60,
                                                    .transports = {purr_loopback_endpoint(net, 1)}}, now);
    memset(clients, 0, sizeof clients);
    memset(logs, 0, sizeof logs);
    for (int i = 0; i < MACHINES; i++) purr_local_init(&locals[i]);
}

static void join(const int number, const uint64_t cookie)
{
    logs[number].taken = true;
    clients[number] = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, (uint32_t)number + 2u), .server = purr_loopback_address(1),
        .sample = sample, .lead = 2, .cookie = cookie, .events = &logs[number]}, now);
}

// This machine goes, without a word or with one
static uint64_t go(const int number, const bool cut)
{
    const uint64_t cookie = purr_client_status_of(clients[number]).cookie;
    if (cut) purr_loopback_set_conditions(net, (purr_net_conditions){.loss = 1.0});
    purr_client_destroy(clients[number]);
    if (cut) purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05});
    clients[number] = NULL;
    return cookie;
}

static void run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < MACHINES; i++) {
            if (!clients[i]) continue;
            purr_client_update(clients[i], now);
            const purr_view_worlds view = purr_client_view(clients[i]);
            purr_local_events(&locals[i], &logs[i]);
            purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha,
                       &locals[i], &views);
        }
        purr_server_update(server, now);
    }
}

static void finish(void)
{
    for (int i = 0; i < MACHINES; i++) {
        purr_client_destroy(clients[i]);
        purr_event_log_free(&logs[i]);
        purr_local_free(&locals[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}

static const Said *said(void)
{
    return &((const purr_world *)purr_server_world(server))->Said;
}

// Each connected machine has the server's world, tick for tick, and never had to be sent it again
static void agree(void)
{
    for (int i = 0; i < MACHINES; i++) {
        if (!clients[i]) continue;
        const purr_client_status s = purr_client_status_of(clients[i]);
        PURR_CHECK(s.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(s.resyncs == 0 && s.world_resends == 0);
        const Said *mine = &((const purr_world *)purr_client_verified_world(clients[i]))->Said;
        PURR_CHECK(mine->first == said()->first && mine->second == said()->second && mine->third == said()->third);
    }
}

PURR_TEST(rejoined_says_who_was_here_before)
{
    for (int cut = 0; cut < 2; cut++) {
        start(5);
        join(0, 0);
        run(1.0);
        join(1, 0);
        run(1.0);
        PURR_CHECK(said()->first == 1 && said()->second == 1); // Both new
        agree();

        // They leave (or their connection does, and PlayerLeft runs once the server gives up on them), and come back
        const uint64_t cookie = go(1, cut != 0);
        run(cut ? 7.0 : 1.0);
        PURR_REQUIRE(said()->left == 1);
        join(1, cookie);
        run(1.0);
        PURR_CHECK(purr_client_status_of(clients[1]).player.id == 2u);
        PURR_CHECK(said()->first == 1 && said()->second == 12);
        agree();
        PURR_CHECK(locals[0].Heard.second == 12); // The other machine's own code heard both joins, each once
        PURR_CHECK(locals[0].Heard.first == 1);

        // ...as often as they do
        const uint64_t again = go(1, false);
        PURR_CHECK(again == cookie);
        run(1.0);
        join(1, cookie);
        run(1.0);
        PURR_CHECK(said()->second == 122);
        agree();
        finish();
    }
}

PURR_TEST(rejoined_a_connection_that_came_back_in_time_is_no_join)
{
    start(6);
    join(0, 0);
    join(1, 0);
    run(1.0);
    const uint64_t cookie = go(1, true);
    run(1.0);
    join(1, cookie);
    run(1.0);
    PURR_CHECK(said()->left == 0 && said()->first == 1 && said()->second == 1);
    agree();
    finish();
}

// The first two players stay, and the third's number is the one that changes hands
static void start_full(const uint64_t seed)
{
    start(seed);
    join(0, 0);
    run(0.5);
    join(3, 0);
    run(0.5);
    join(1, 0);
    run(1.0);
    PURR_CHECK(purr_client_status_of(clients[1]).player.id == 3u);
    PURR_CHECK(said()->third == 1);
}

PURR_TEST(rejoined_a_number_given_to_somebody_else_is_no_return)
{
    start_full(7);
    const uint64_t first = go(1, false);
    run(1.0);
    join(2, 0); // The match has no number nobody had: this one is given the third player's
    run(1.0);
    PURR_CHECK(purr_client_status_of(clients[2]).player.id == 3u);
    PURR_CHECK(said()->third == 11 && locals[0].Heard.third == 11);
    agree();

    // The new one is who has it now: they come back as themselves
    const uint64_t second = go(2, false);
    run(1.0);
    join(2, second);
    run(1.0);
    PURR_CHECK(said()->third == 112);
    agree();

    // ...and whoever had it before them comes back to a number that is somebody else's: as somebody new
    go(2, false);
    run(1.0);
    join(1, first);
    run(1.0);
    PURR_CHECK(purr_client_status_of(clients[1]).player.id == 3u && purr_client_status_of(clients[1]).cookie != first);
    PURR_CHECK(said()->third == 1121);
    agree();
    finish();
}

// Somebody given another's number goes before they are in the match, and yet another is given it: nobody returned
PURR_TEST(rejoined_a_number_given_away_twice_before_a_join)
{
    start_full(8);
    go(1, false);
    run(1.0);
    const uint64_t before = purr_server_cookie(server, purr_player_from_index(2));
    join(2, 0);
    // Until the number is theirs, but not yet their first word after
    for (int i = 0; i < 60 && purr_server_cookie(server, purr_player_from_index(2)) == before; i++) run(1.0 / 60.0);
    PURR_CHECK(purr_server_cookie(server, purr_player_from_index(2)) != before && said()->third == 1);
    go(2, true);
    run(7.0);
    PURR_CHECK(said()->third == 1);
    join(1, 0);
    run(1.0);
    PURR_CHECK(purr_client_status_of(clients[1]).player.id == 3u);
    PURR_CHECK(said()->third == 11);
    agree();
    finish();
}

// The world itself: the same however its ticks are run again (a rollback across a join runs from a snapshot of before
// it), packed or copied, and one who leaves and returns between two ticks was here
PURR_TEST(rejoined_is_in_the_world_and_every_copy_of_it)
{
    const purr_player_id p = purr_player_from_index(0), q = purr_player_from_index(1);
    purr_world a = {0}, b = {0}, c = {0};
    purr_world_init(&a, 1.0f / 60.0f);
    purr_world_player_joined(&a, p);
    purr_world_tick(&a);
    PURR_CHECK(a.Said.first == 1);
    purr_world_player_left(&a, p);
    purr_world_tick(&a);
    purr_world_copy(&b, &a); // Before they return
    const uint32_t size = purr_game_api.pack_world(&a, NULL, 0);
    uint8_t *packed = malloc(size);
    PURR_REQUIRE(packed != NULL);
    purr_game_api.pack_world(&a, packed, size);
    purr_world_init(&c, 1.0f / 60.0f);
    PURR_REQUIRE(purr_game_api.unpack_world(&c, packed, size));
    free(packed);
    PURR_CHECK(purr_world_hash(&a) == purr_world_hash(&b) && purr_world_hash(&a) == purr_world_hash(&c));
    purr_world *worlds[] = {&a, &b, &c};
    for (int i = 0; i < 3; i++) {
        purr_world *w = worlds[i];
        purr_world_player_joined(w, p);
        purr_world_player_joined(w, q);
        purr_world_tick(w);
        PURR_CHECK(w->Said.first == 12 && w->Said.second == 1);
        purr_world_player_left(w, q);
        purr_world_player_joined(w, q);
        purr_world_tick(w);
        PURR_CHECK(w->Said.second == 12);
        purr_world_player_left(w, q);
        purr_world_tick(w);
        purr_world_player_replaced(w, q); // Somebody else, says the server
        purr_world_player_joined(w, q);
        purr_world_tick(w);
        PURR_CHECK(w->Said.second == 121);
        PURR_CHECK(purr_world_hash(w) == purr_world_hash(&a));
    }
    purr_world_free(&a);
    purr_world_free(&b);
    purr_world_free(&c);
}

// ---------------------------------------------------------------------------
// Sessions: a match on this machine, its saved worlds, and one that changes hands

static purr_session *machines[MACHINES];

static void sessions_start(void)
{
    now = 0.0;
    net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
    for (int i = 0; i < MACHINES; i++)
        machines[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
}

static void sessions_run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < MACHINES; i++) if (machines[i]) purr_session_update(machines[i], now);
    }
}

static void sessions_stop(void)
{
    for (int i = 0; i < MACHINES; i++) {
        purr_session_destroy(machines[i]);
        machines[i] = NULL;
    }
    purr_loopback_destroy(net);
}

static purr_client_status client_of(const int i)
{
    return purr_session_status_of(machines[i]).client;
}

static const Said *said_on(const int host)
{
    return &((const purr_world *)purr_session_server_world(machines[host]))->Said;
}

static void visit(const int machine, const uint32_t from, const uint32_t host)
{
    purr_session_join(machines[machine], purr_loopback_endpoint(net, from), purr_loopback_address(host), now);
}

// Whoever saves a match (the host, or after a migration one whose number isn't the first) is themselves in it; who had
// another number of it isn't known, so whoever has it now is taken to be them. A number the match never gave is new.
PURR_TEST(rejoined_a_saved_match_knows_its_numbers)
{
    for (uint32_t saver = 0; saver < 2; saver++) {
        sessions_start();
        purr_session_start(machines[0], NULL, now);
        purr_session_open(machines[0], purr_loopback_endpoint(net, 1));
        visit(1, 2, 1);
        sessions_run(1.0);
        PURR_REQUIRE(client_of(1).state == PURR_SESSION_CONNECTED && said_on(0)->second == 1);
        purr_world saved = {0};
        purr_world_copy(&saved, purr_session_server_world(machines[0]));
        const int joined_first = saved.Said.first, joined_second = saved.Said.second;
        purr_session_leave(machines[0]);
        purr_session_leave(machines[1]);
        purr_player_set only = {0};
        purr_players_add(&only, saver);
        purr_session_start_from(machines[0], &saved, only, now);
        sessions_run(1.0);
        PURR_CHECK(client_of(0).state == PURR_SESSION_CONNECTED);
        PURR_CHECK(client_of(0).player.id == saver + 1u);
        PURR_CHECK(said_on(0)->first == joined_first && said_on(0)->second == joined_second); // The saver joins no second time

        purr_session_open(machines[0], purr_loopback_endpoint(net, 3));
        visit(2, 4, 3); // Another machine than the one that had the number, which nobody can tell
        sessions_run(1.0);
        PURR_CHECK(client_of(2).state == PURR_SESSION_CONNECTED && client_of(2).player.id == 2u - saver);
        PURR_CHECK((saver ? said_on(0)->first : said_on(0)->second) == 12);
        sessions_run(21.0); // Nobody of the saved world is still waited for
        PURR_CHECK(client_of(0).state == PURR_SESSION_CONNECTED && said_on(0)->left == 0);
        purr_world_free(&saved);
        sessions_stop();
    }
}

// A match that changes hands: who was in it hears no join, one who had left it comes back to the new host as
// themselves, in their number, and somebody new isn't taken for one who was in it
PURR_TEST(rejoined_through_a_migration)
{
    sessions_start();
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1));
    purr_session_set_room(machines[0], "ABCDEF", "key1");
    visit(1, 2, 1);
    sessions_run(0.5);
    visit(2, 3, 1);
    sessions_run(1.0);
    PURR_REQUIRE(client_of(2).state == PURR_SESSION_CONNECTED && client_of(2).player.id == 3u);
    const uint64_t cookie = client_of(2).cookie;
    purr_session_leave(machines[2]);
    sessions_run(1.5); // Its going, and the word of it to the one who takes the match over
    PURR_REQUIRE(said_on(0)->left == 1);
    purr_session_leave(machines[0]);
    sessions_run(0.2);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(machines[1], code, key));
    purr_session_take_over(machines[1], purr_loopback_endpoint(net, 4), now);
    sessions_run(1.0);
    PURR_REQUIRE(client_of(1).state == PURR_SESSION_CONNECTED && purr_session_status_of(machines[1]).server);
    PURR_CHECK(client_of(1).player.id == 2u);
    const Said *w = said_on(1);
    PURR_CHECK(w->first == 1 && w->second == 1 && w->third == 1 && w->left == 2); // Nobody joined again

    // The one who had left, by the cookie the last host gave them (a session keeps it for its server's address, which in
    // a room is the room's: here it is another endpoint)
    purr_client *back = purr_client_create(&(purr_client_desc){.game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, 6), .server = purr_loopback_address(4), .sample = sample, .lead = 1,
        .cookie = cookie}, now);
    // ...and somebody new, once they are back, who is given the number of the one away the longest: the last host's
    for (int i = 0; i < 120; i++) {
        if (i == 60) visit(3, 5, 4);
        purr_client_update(back, now);
        sessions_run(1.0 / 60.0);
    }
    const purr_client_status status = purr_client_status_of(back);
    PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.player.id == 3u && status.resyncs == 0);
    PURR_CHECK(client_of(3).state == PURR_SESSION_CONNECTED && client_of(3).player.id == 1u);
    PURR_CHECK(said_on(1)->first == 11 && said_on(1)->second == 1 && said_on(1)->third == 12);
    purr_client_destroy(back);
    sessions_stop();
}
