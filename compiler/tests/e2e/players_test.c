#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// A match of 270 players, each a session on one loopback network, in a game
// whose maxPlayers is 300: more than a 32-bit set of players held, and more
// digests than one datagram does.

#define MACHINES 270

static purr_loopback *net;
static purr_session *machines[MACHINES];
static double now;
static purr_game full_world_game;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    // Each machine pushes its own number plus one, so whose input reached whom shows in the sums
    *(Controls *)input = (Controls){.push = (int32_t)(intptr_t)user + 1};
}

static void setup(void)
{
    // This case explicitly exercises the trusted full-world handover path.
    // The same generated game tests actual private projection separately below;
    // partial clients must never be promoted into authoritative hosts.
    full_world_game = purr_game_api;
    full_world_game.client_state = NULL;
    full_world_game.load_client_state = NULL;
    full_world_game.client_hash = NULL;
    full_world_game.filter_client_input = NULL;
    full_world_game.filter_client_inputs = NULL;
    full_world_game.client_destroyed = NULL;
    full_world_game.hear_visibility = NULL;
    full_world_game.tick_client_events = NULL;
    full_world_game.check_client_events = NULL;
    full_world_game.host_migration = true; // (A game that hides state can't set it: the source doesn't)
    now = 0.0;
    net = purr_loopback_create(5);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
    for (int i = 0; i < MACHINES; i++) {
        machines[i] = purr_session_create(&(purr_session_desc){.game = &full_world_game, .sample = sample, .user = (void *)(intptr_t)i});
    }
}

static void teardown(void)
{
    for (int i = 0; i < MACHINES; i++) purr_session_destroy(machines[i]);
    purr_loopback_destroy(net);
}

static void run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < MACHINES; i++) {
            purr_session_update(machines[i], now);
            purr_session_event e;
            while (purr_session_next_event(machines[i], &e)) {
            }
        }
    }
}

static purr_session_status status(const int i)
{
    return purr_session_status_of(machines[i]);
}

// Count the scene root's effective audience across every configured word.
static int seated(const purr_world *w)
{
    int n = 0;
    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++)
        n += purr_world_visible(w, w->Match.table, purr_player_from_index(i));
    return n;
}

PURR_TEST(players_a_game_says_how_many_its_matches_take)
{
    PURR_CHECK(PURR_GAME_PLAYERS == 300u);
    PURR_CHECK(purr_game_api.max_players == 300u);
    PURR_CHECK(purr_game_players(&purr_game_api) == 300u);
    // The world keeps an input for each, and the server's after them
    PURR_CHECK(sizeof(((purr_world *)0)->inputs) == 301u * sizeof(Controls));
    // Players past the game's are no one's: their input goes nowhere
    static purr_world world;
    purr_world_init(&world, 1.0f);
    purr_world_set_input(&world, purr_player_from_index(299), (Controls){.push = 7});
    purr_world_set_input(&world, purr_player_from_index(300), (Controls){.push = 9});
    PURR_CHECK(world.inputs[299].push == 7);
    PURR_CHECK(world.inputs[PURR_SERVER_INPUT].push == 0);
    purr_world_free(&world);
}

PURR_TEST(players_private_scene_projects_membership_across_all_300_players)
{
    purr_world server = {0}, member = {0}, excluded = {0};
    purr_world_init(&server, 1.0f / 60.0f);
    for (int32_t player = 0; player < (int32_t)PURR_GAME_PLAYERS; player++)
        purr_world_player_joined(&server, purr_player_from_index(player));
    purr_world_tick(&server);
    const purr_entity table = server.Match.table;
    PURR_CHECK(server.Match.joined == 300 && seated(&server) == 300);
    PURR_REQUIRE(purr_game_api.client_state && purr_game_api.load_client_state);
    const purr_player_id last = purr_player_from_index(299);
    uint32_t size;
    uint8_t *bytes = purr_game_api.client_state(&server, last, &size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_game_api.load_client_state(&member, bytes, size));
    PURR_CHECK(purr_has_Table(&member, table));
    PURR_CHECK(purr_game_api.client_hash(&member, last) == purr_game_api.client_hash(&server, last));
    free(bytes);

    // The last configured bit of the tenth word restricts state delivery too.
    purr_world_player_left(&server, last);
    purr_world_tick(&server);
    PURR_CHECK(server.Match.left == 1 && seated(&server) == 299);
    bytes = purr_game_api.client_state(&server, last, &size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_game_api.load_client_state(&excluded, bytes, size));
    PURR_CHECK(!purr_entity_alive(&excluded.entities, table) && !purr_has_Table(&excluded, table));
    free(bytes);
    bytes = purr_game_api.client_state(&server, purr_player_from_index(298), &size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_game_api.load_client_state(&member, bytes, size));
    PURR_CHECK(purr_has_Table(&member, table));
    free(bytes);
    purr_world_free(&excluded);
    purr_world_free(&member);
    purr_world_free(&server);
}

PURR_TEST(players_a_match_takes_more_than_a_word_of_them)
{
    setup();
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1));
    purr_session_set_room(machines[0], "ABCDEF", "key1");
    for (int i = 1; i < MACHINES; i++) {
        purr_session_join(machines[i], purr_loopback_endpoint(net, (uint32_t)i + 1u), purr_loopback_address(1), now);
    }
    run(3.0);
    // Everyone's in, each a player of their own
    bool taken[PURR_GAME_PLAYERS] = {false};
    int highest = -1;
    for (int i = 0; i < MACHINES; i++) {
        PURR_REQUIRE(status(i).client.state == PURR_SESSION_CONNECTED);
        const int32_t player = purr_player_index(status(i).client.player);
        PURR_REQUIRE(player >= 0 && player < (int32_t)PURR_GAME_PLAYERS && !taken[player]);
        taken[player] = true;
        if (player > highest) highest = player;
    }
    PURR_CHECK(highest == MACHINES - 1);
    const purr_world *w = purr_session_server_world(machines[0]);
    PURR_REQUIRE(w);
    PURR_CHECK(w->Match.joined == MACHINES && w->Match.left == 0);
    PURR_CHECK(seated(w) == MACHINES); // Players past the first word too

    // Every player's input reaches the match: a second of ticks adds each one's push 60 times
    const int64_t before = w->Match.pushes;
    const int32_t ticks = w->Match.ticks;
    run(1.0);
    w = purr_session_server_world(machines[0]);
    const int64_t each = (int64_t)MACHINES * (MACHINES + 1) / 2;
    PURR_CHECK(w->Match.pushes - before == each * (w->Match.ticks - ticks));
    // ...and every machine agrees on the world
    const uint32_t verified = status(MACHINES - 1).client.verified_tick;
    PURR_CHECK(verified + 30u > (uint32_t)w->Match.ticks);

    // The host leaves: its record of 269 players and their digests came in parts,
    // and the player who takes the match over has them all back as themselves
    uint32_t ids[MACHINES];
    for (int i = 0; i < MACHINES; i++) ids[i] = status(i).client.player.id;
    purr_session_leave(machines[0]);
    run(0.2);
    char code[PURR_ROOM_CODE_LENGTH + 1];
    char key[PURR_ROOM_KEY_LENGTH + 1];
    for (int i = 1; i < MACHINES; i++) PURR_REQUIRE(purr_session_migrating(machines[i], code, key));
    PURR_CHECK(strcmp(code, "ABCDEF") == 0 && strcmp(key, "key1") == 0);
    purr_session_take_over(machines[1], purr_loopback_endpoint(net, 300), now);
    for (int i = 2; i < MACHINES; i++) {
        purr_session_join(machines[i], purr_loopback_endpoint(net, 300u + (uint32_t)i), purr_loopback_address(300), now);
    }
    run(3.0);
    for (int i = 1; i < MACHINES; i++) {
        PURR_REQUIRE(status(i).client.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(status(i).client.player.id == ids[i]);
    }
    w = purr_session_server_world(machines[1]);
    PURR_REQUIRE(w);
    PURR_CHECK(w->Match.joined == MACHINES);
    PURR_CHECK(w->Match.left == 1);
    PURR_CHECK(seated(w) == MACHINES - 1);
    teardown();
}
