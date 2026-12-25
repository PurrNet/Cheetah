#include <string.h>

#include "game.h"
#include "purr_test.h"

// Machines on one loopback network, each a session as a host program runs it.
// What the relay does in a real room, the test does: the machine that takes
// the match over takes players on another endpoint, which the others join.

#define MACHINES 4

static purr_loopback *net;
static purr_session *machines[MACHINES];
static purr_local locals[MACHINES]; // Each machine's local state, which hears what its match sends
static purr_views views;
static bool frozen[MACHINES]; // Not updated: a machine that stopped answering
static int connected[MACHINES];
static int disconnected[MACHINES];
static purr_disconnect_reason gone[MACHINES];
static double now;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    *(Controls *)input = (Controls){.push = 1};
}

static void setup(void)
{
    now = 0.0;
    net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
    for (int i = 0; i < MACHINES; i++) {
        machines[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample});
        purr_local_init(&locals[i]);
        frozen[i] = false;
        connected[i] = disconnected[i] = 0;
    }
}

static void teardown(void)
{
    for (int i = 0; i < MACHINES; i++) {
        purr_session_destroy(machines[i]);
        purr_local_free(&locals[i]);
    }
    purr_loopback_destroy(net);
}

// A frame on a machine, as a host has them: what its session heard of the
// match goes to its local handlers, asked for before the update.
static void frame(const int i)
{
    purr_event_log *heard = purr_session_events(machines[i]);
    purr_session_update(machines[i], now);
    const purr_view_worlds view = purr_session_view(machines[i]);
    purr_local_events(&locals[i], heard);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &locals[i], &views);
}

// Whether machine `i` heard each of the `count` movers its match has spawn
// exactly once.
static bool heard_each_once(const int i, const uint32_t count)
{
    const purr_world *w = purr_session_world(machines[i]);
    uint32_t movers = 0;
    for (uint32_t slot = 0; w && slot < w->entities.next_unused; slot++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, slot);
        if (!purr_has_Mover(w, e)) continue;
        if (purr_get_Mover_local(&locals[i], e).heard != 1) return false;
        movers++;
    }
    return movers == count;
}

static void run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < MACHINES; i++) {
            if (frozen[i]) continue;
            frame(i);
            purr_session_event e;
            while (purr_session_next_event(machines[i], &e)) {
                if (e.kind == PURR_SESSION_REPLACED_EVENT) continue; // Left for another: nothing said
                if (e.kind == PURR_SESSION_CONNECTED_EVENT) {
                    connected[i]++;
                } else {
                    disconnected[i]++;
                    gone[i] = e.reason;
                }
            }
        }
    }
}

static purr_session_status status(const int i)
{
    return purr_session_status_of(machines[i]);
}

static const purr_world *server_world(const int i)
{
    return purr_session_server_world(machines[i]);
}

// The transport machine 0 takes players on: the loopback's, counting the
// times the match on it ended (purr_transport.end), as a room tells its relay.
static purr_transport wrapped;
static int ends;

static void counted_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    wrapped.send(wrapped.self, to, data, size);
}

static uint32_t counted_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    return wrapped.receive(wrapped.self, from, data, capacity);
}

static void counted_close(void *self)
{
    (void)self;
    if (wrapped.close) wrapped.close(wrapped.self);
}

static void counted_end(void *self)
{
    (void)self;
    ends++;
}

// Machine 0 runs a match in room ABCDEF, which machines 1 and 2 join.
static void play_three(void)
{
    wrapped = purr_loopback_endpoint(net, 1);
    ends = 0;
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], (purr_transport){.send = counted_send, .receive = counted_receive, .close = counted_close,
                                                    .end = counted_end});
    purr_session_set_room(machines[0], "ABCDEF", "key1");
    purr_session_join(machines[1], purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 3), purr_loopback_address(1), now);
    run(2.0);
}

PURR_TEST(handover_a_player_takes_the_match_over_when_its_host_leaves)
{
    setup();
    play_three();
    for (int i = 0; i < 3; i++) PURR_REQUIRE(status(i).client.state == PURR_SESSION_CONNECTED);
    const uint32_t player1 = status(1).client.player.id;
    const uint32_t player2 = status(2).client.player.id;
    const int32_t ticks = server_world(0)->Match.ticks;
    // Each machine heard each player's entity spawn: those the world it was sent had, as it came
    for (int i = 0; i < 3; i++) PURR_CHECK(heard_each_once(i, 3));
    purr_session_close(machines[0]); // Closed: no one new, but its players come back
    run(0.5);                        // ...which its players hear

    purr_session_leave(machines[0]);
    run(0.2);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(machines[2], code, key));
    PURR_REQUIRE(purr_session_migrating(machines[1], code, key));
    PURR_CHECK(strcmp(code, "ABCDEF") == 0 && strcmp(key, "key1") == 0);
    // Meanwhile, the same player, connecting, and views see the last world
    PURR_CHECK(status(1).client.state == PURR_SESSION_CONNECTING && status(1).client.player.id == player1);
    PURR_CHECK(purr_session_world(machines[1]) != NULL);

    purr_session_take_over(machines[1], purr_loopback_endpoint(net, 4), now);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 5), purr_loopback_address(4), now);
    run(2.0);
    PURR_CHECK(status(1).server && status(1).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status(1).client.player.id == player1);
    PURR_CHECK(status(2).client.state == PURR_SESSION_CONNECTED && status(2).client.player.id == player2);
    const purr_world *w = server_world(1);
    PURR_REQUIRE(w);
    PURR_CHECK(w->Match.joined == 3); // No one joined again
    PURR_CHECK(w->Match.left == 1);   // The last host's player
    PURR_CHECK(w->Match.ticks > ticks + 100); // The match went on
    // The world each came back to is one it had: none of its entities is heard again
    PURR_CHECK(heard_each_once(1, 3) && heard_each_once(2, 3));
    // Local code saw it connect once, and never leave
    PURR_CHECK(connected[1] == 1 && disconnected[1] == 0);
    PURR_CHECK(connected[2] == 1 && disconnected[2] == 0);
    PURR_CHECK(disconnected[0] == 1 && gone[0] == PURR_DISCONNECT_LEFT);
    PURR_CHECK(ends == 0); // It left: the match goes on

    // The match is still closed: someone new is turned away
    purr_session_join(machines[3], purr_loopback_endpoint(net, 6), purr_loopback_address(4), now);
    run(1.0);
    PURR_CHECK(disconnected[3] == 1 && gone[3] == PURR_DISCONNECT_CLOSED);
    teardown();
}

PURR_TEST(handover_happens_again_and_when_the_host_stops_answering)
{
    setup();
    play_three();
    const uint32_t player2 = status(2).client.player.id;
    frozen[0] = true; // Its machine went away without a word
    run(5.5);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(machines[1], code, key));
    PURR_REQUIRE(purr_session_migrating(machines[2], code, key));
    purr_session_take_over(machines[1], purr_loopback_endpoint(net, 4), now);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 5), purr_loopback_address(4), now);
    run(2.0);
    PURR_REQUIRE(status(2).client.state == PURR_SESSION_CONNECTED);

    // The new host tells its players where to meet too: the match changes hands again
    purr_session_leave(machines[1]);
    run(0.2);
    PURR_REQUIRE(purr_session_migrating(machines[2], code, key));
    PURR_CHECK(strcmp(code, "ABCDEF") == 0 && strcmp(key, "key1") == 0);
    purr_session_take_over(machines[2], purr_loopback_endpoint(net, 7), now);
    run(1.0);
    PURR_CHECK(status(2).server && status(2).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status(2).client.player.id == player2);
    PURR_CHECK(server_world(2)->Match.left == 2);
    PURR_CHECK(connected[2] == 1 && disconnected[2] == 0);
    PURR_CHECK(heard_each_once(2, 3)); // Through both handovers
    teardown();
}

PURR_TEST(handover_players_who_dont_come_back_leave)
{
    setup();
    play_three();
    purr_session_leave(machines[0]);
    run(0.2);
    purr_session_take_over(machines[1], purr_loopback_endpoint(net, 4), now);
    frozen[2] = true; // Never comes back
    run(19.0);
    PURR_CHECK(server_world(1)->Match.left == 1); // Its player waits a while...
    run(2.0);
    PURR_CHECK(server_world(1)->Match.left == 2); // ...then leaves
    teardown();
}

PURR_TEST(handover_not_when_the_host_ends_the_match)
{
    setup();
    play_three();
    purr_session_end(machines[0]);
    run(1.0);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    for (int i = 0; i < 3; i++) {
        PURR_CHECK(!purr_session_migrating(machines[i], code, key));
        PURR_CHECK(disconnected[i] == 1 && gone[i] == PURR_DISCONNECT_ENDED);
        PURR_CHECK(status(i).client.state == PURR_SESSION_OFFLINE);
    }
    PURR_CHECK(ends == 1); // ...where its players would meet again, which a room tells its relay
    teardown();
}

// A player whose network lets it send but hears nothing while `deaf`.
static purr_transport hearing;
static bool deaf;

static void deaf_send(void *self, const purr_address to, const void *data, const uint32_t size)
{
    (void)self;
    hearing.send(hearing.self, to, data, size);
}

static uint32_t deaf_receive(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    (void)self;
    uint32_t n;
    while ((n = hearing.receive(hearing.self, from, data, capacity)) > 0 && deaf) {
    }
    return deaf ? 0u : n;
}

static void deaf_close(void *self)
{
    (void)self;
    if (hearing.close) hearing.close(hearing.self);
}

// A kicked player who heard nothing of it times out, and goes to the room to
// take the match over. Its host is there, so the relay sends it back to it,
// which tells it it was kicked rather than let it in.
PURR_TEST(handover_not_for_a_kicked_player_who_didnt_hear_it)
{
    setup();
    deaf = false;
    hearing = purr_loopback_endpoint(net, 2);
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1));
    purr_session_set_room(machines[0], "ABCDEF", "key1");
    purr_session_join(machines[1], (purr_transport){.send = deaf_send, .receive = deaf_receive, .close = deaf_close},
                      purr_loopback_address(1), now);
    run(2.0);
    PURR_REQUIRE(status(1).client.state == PURR_SESSION_CONNECTED);

    deaf = true;
    purr_session_kick(machines[0], status(1).client.player, "Bye");
    run(5.5);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(machines[1], code, key)); // It thinks its host is gone
    deaf = false;
    purr_session_join(machines[1], purr_loopback_endpoint(net, 3), purr_loopback_address(1), now);
    run(1.0);
    PURR_CHECK(disconnected[1] == 1 && gone[1] == PURR_DISCONNECT_KICKED);
    PURR_CHECK(server_world(0)->Match.left == 1);
    teardown();
}

// A player as the same player again (its cookie), joining `server` on
// endpoint `at` while the machines go on: how it's let in, or why not.
static purr_client_status rejoin(const uint64_t cookie, const uint32_t at, const uint32_t server)
{
    purr_client *c = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, at),
                                                            .server = purr_loopback_address(server), .sample = sample,
                                                            .lead = 1, .cookie = cookie},
                                        now);
    const double until = now + 1.5;
    while (now < until) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < MACHINES; i++) {
            if (!frozen[i]) frame(i);
        }
        purr_client_update(c, now);
    }
    const purr_client_status status = purr_client_status_of(c);
    purr_client_destroy(c);
    return status;
}

// A ban goes with the match when it changes hands: the banned player, coming
// back to the new host as the same player, is refused with its message, until
// the new host lifts it.
PURR_TEST(handover_keeps_bans)
{
    setup();
    play_three();
    PURR_REQUIRE(status(2).client.state == PURR_SESSION_CONNECTED);
    const purr_player_id banned = status(2).client.player;
    const uint64_t cookie = status(2).client.cookie;
    PURR_REQUIRE(cookie != 0);
    purr_session_ban(machines[0], banned, "Cheating");
    run(1.0);
    PURR_CHECK(disconnected[2] == 1 && gone[2] == PURR_DISCONNECT_BANNED);
    frozen[2] = true; // It's out of the match, and stays where it is

    purr_session_leave(machines[0]);
    run(0.2);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(machines[1], code, key));
    purr_session_take_over(machines[1], purr_loopback_endpoint(net, 4), now);
    run(1.0);
    PURR_REQUIRE(status(1).server && status(1).client.state == PURR_SESSION_CONNECTED);
    purr_server *server = purr_session_server(machines[1]);
    PURR_REQUIRE(server);
    PURR_CHECK(purr_server_banned(server, banned));

    purr_client_status back = rejoin(cookie, 6, 4);
    PURR_CHECK(back.state == PURR_SESSION_OFFLINE && back.reason == PURR_DISCONNECT_BANNED);
    PURR_CHECK(strcmp(back.message, "Cheating") == 0);

    purr_session_unban(machines[1], banned);
    back = rejoin(cookie, 7, 4);
    PURR_CHECK(back.state == PURR_SESSION_CONNECTED && back.player.id == banned.id);
    teardown();
}

// The room a match met in is gone (the relay closed it as its host left, with
// nowhere to meet again): a player who was in the match hears its server left,
// and why, not that the match failed; one still joining hears that it failed.
PURR_TEST(handover_a_lost_room_is_a_server_that_left)
{
    setup();
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1)); // No room key: the match can't change hands
    purr_session_join(machines[1], purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    run(2.0);
    PURR_REQUIRE(status(1).client.state == PURR_SESSION_CONNECTED);
    purr_session_join(machines[2], purr_loopback_endpoint(net, 3), purr_loopback_address(9), now); // Nobody there
    purr_session_room_lost(machines[1], "");
    purr_session_room_lost(machines[2], "");
    purr_session_event e1 = {0}, e2 = {0};
    PURR_CHECK(purr_session_next_event(machines[1], &e1) && e1.kind == PURR_SESSION_DISCONNECTED_EVENT);
    PURR_CHECK(e1.reason == PURR_DISCONNECT_SERVER_LEFT && strstr(e1.message, "host left"));
    PURR_CHECK(purr_session_next_event(machines[2], &e2) && e2.reason == PURR_DISCONNECT_FAILED);
    PURR_CHECK(status(1).client.state == PURR_SESSION_OFFLINE && status(2).client.state == PURR_SESSION_OFFLINE);
    teardown();
}

// The next host goes too, before a player on the way to it is there (it left at once, or the relay introduced the
// player to a host it hadn't heard had left): the room is asked again, and the match goes on. A room that never has
// a host again ends it, 30 seconds after the first host left.
PURR_TEST(handover_goes_on_past_a_host_that_left_before_it_was_reached)
{
    setup();
    play_three();
    PURR_REQUIRE(status(2).client.state == PURR_SESSION_CONNECTED);
    const uint32_t player2 = status(2).client.player.id;
    purr_session_leave(machines[0]);
    run(0.2);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    PURR_REQUIRE(purr_session_migrating(machines[2], code, key));
    purr_session_join(machines[2], purr_loopback_endpoint(net, 5), purr_loopback_address(1), now); // It left already
    run(0.1);
    PURR_CHECK(status(2).client.state == PURR_SESSION_CONNECTING);
    purr_session_room_lost(machines[2], "the host closed room ABCDEF");
    PURR_REQUIRE(purr_session_migrating(machines[2], code, key));
    PURR_CHECK(strcmp(code, "ABCDEF") == 0 && strcmp(key, "key1") == 0);
    PURR_CHECK(status(2).client.state == PURR_SESSION_CONNECTING && purr_session_world(machines[2]) != NULL);
    purr_session_take_over(machines[2], purr_loopback_endpoint(net, 6), now);
    run(1.0);
    PURR_CHECK(status(2).server && status(2).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(status(2).client.player.id == player2);
    PURR_CHECK(connected[2] == 1 && disconnected[2] == 0);

    // Machine 1 is sent to hosts that are gone, again and again
    PURR_REQUIRE(purr_session_migrating(machines[1], code, key));
    int asked = 0;
    while (purr_session_migrating(machines[1], code, key) && asked < 100) {
        purr_session_join(machines[1], purr_loopback_endpoint(net, 7), purr_loopback_address(1), now);
        run(1.0);
        purr_session_room_lost(machines[1], "the host closed room ABCDEF");
        asked++;
    }
    run(0.1);
    PURR_CHECK(asked >= 28 && asked <= 31);
    PURR_CHECK(disconnected[1] == 1 && gone[1] == PURR_DISCONNECT_FAILED);
    teardown();
}

PURR_TEST(handover_not_without_a_room)
{
    setup();
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1)); // No room: nowhere to meet again
    purr_session_join(machines[1], purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    run(2.0);
    purr_session_leave(machines[0]);
    run(0.5);
    PURR_CHECK(disconnected[1] == 1 && gone[1] == PURR_DISCONNECT_SERVER_LEFT);
    teardown();
}
