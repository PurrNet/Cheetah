// visibility_inputs.purr: whose inputs a player is told, asked in each way the session can, and what it costs a match
// where a player owns something that's theirs alone.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

enum { PLAYERS = PURR_GAME_PLAYERS, SERVER = PLAYERS };

static void joined(purr_world *w)
{
    purr_world_init(w, 0.1f);
    purr_world_tick(w);
    for (int i = 0; i < PLAYERS; i++) purr_game_api.player_joined(w, purr_player_from_index(i));
    purr_world_tick(w);
    purr_world_tick(w);
}

static void play(purr_world *w, const Controls *inputs)
{
    for (int i = 0; i < PLAYERS; i++) purr_game_api.set_input(w, purr_player_from_index(i), &inputs[i]);
    purr_world_tick(w);
}

// What each player is sent of a world is what the server's hash for them says of it, inputs and all: one that goes by
// another rule than the other has their world sent again and again
static void check_projections(const purr_world *w)
{
    for (int i = 0; i < PLAYERS; i++) {
        const purr_player_id player = purr_player_from_index(i);
        uint32_t size;
        uint8_t *bytes = purr_game_api.client_state(w, player, &size);
        purr_world has = {0};
        PURR_CHECK(purr_game_api.load_client_state(&has, bytes, size));
        PURR_CHECK(purr_game_api.client_hash(&has, player) == purr_game_api.client_hash(w, player));
        PURR_CHECK(has.inputs[i].move == w->inputs[i].move && has.inputs[i].fire == w->inputs[i].fire);
        purr_world_free(&has);
        free(bytes);
    }
}

// Whether player `to` is told slot `of`'s input, the same however it's asked
static bool told(const purr_world *w, const int to, const uint32_t of)
{
    const purr_player_id player = purr_player_from_index(to);
    Controls one = {.move = 7, .fire = true}, all[SERVER + 1], none = {.move = 1};
    purr_game_api.filter_client_input(w, player, of, &one);
    for (int i = 0; i <= SERVER; i++) all[i] = (Controls){.move = 7, .fire = true};
    purr_game_api.filter_client_inputs(w, player, all);
    const purr_player_id both[2] = {purr_player_from_index(PLAYERS - 1), player};
    uint8_t masks[2][SERVER + 1];
    purr_game_api.client_input_masks(w, both, 2, masks[0], &none);
    PURR_CHECK(none.move == 0 && !none.fire);
    const bool is = one.move == 7 && one.fire;
    PURR_CHECK(is || (one.move == 0 && !one.fire));
    PURR_CHECK((all[of].move == 7) == is && (masks[1][of] != 0) == is);
    return is;
}

static void check_told(const purr_world *w, const int to, const uint32_t of, const bool want, const char *why)
{
    const bool is = told(w, to, of);
    if (is != want) printf("    player %d is%s told player %u's input: %s\n", to, is ? "" : " not", of, why);
    PURR_CHECK(is == want);
}

PURR_TEST(a_player_is_told_the_inputs_that_have_to_do_with_nothing_hidden_from_them)
{
#if defined HIDES || defined SHUTS // Who sees what goes by the inputs, so all that's hidden counts
    const bool apart = false, part = false;
#elif defined BLASTS // A thing that's hidden may be the one it destroys, and a part of one they see can't be
    const bool apart = false, part = true;
#else
    const bool apart = true, part = true;
#endif
#ifdef WATCHED
    const bool watched = true;
#else
    const bool watched = false;
#endif
    purr_world w = {0};
    joined(&w);
    Controls inputs[PLAYERS] = {0};
    for (int i = 0; i < PLAYERS; i++) inputs[i].move = i + 1; // So one told isn't one kept back
    play(&w, inputs);
    check_projections(&w);
    check_told(&w, 0, 14, true, "all of theirs is seen");
    check_told(&w, 0, 13, apart, "a barrel, where the taking code fills carts");
    check_told(&w, 0, 1, apart, "a locker nothing takes an input for");
    check_told(&w, 0, 4, apart, "a map that is only looked at");
    check_told(&w, 0, 7, part, "a part of their runner that takes no input");
    check_told(&w, 0, 8, apart, "a crate nobody rides");
    check_told(&w, 0, 11, apart, "a table, dealt as it's spawned");
    check_told(&w, 0, 12, true, "no trap is laid yet");
    check_told(&w, 0, 2, false, "a pet that takes the input");
    check_told(&w, 0, 3, false, "a vault the taking code sets");
    check_told(&w, 0, 5, false, "a door that opens as the taking code knocks");
    check_told(&w, 0, 6, false, "a part of their runner the taking code uses");
    check_told(&w, 0, 9, false, "a crate that's ridden");
    check_told(&w, 0, 10, false, "nothing of theirs is seen");
    check_told(&w, 0, 15, false, "a bomb that goes as the taking code knocks");
    check_told(&w, 0, 16, false, "a kite the taking code destroys");
    check_told(&w, 0, 17, false, "a flag the taking code gives what it never had");
    check_told(&w, 0, 18, false, "a boat the taking code gives a parent");
    check_told(&w, 0, 19, false, "a sign the taking code snaps");
    for (int i = 0; i < PLAYERS; i++) check_told(&w, i, (uint32_t)i, true, "their own");

    // Ridden no more, and another ridden
    w.Seats.step = 1;
    purr_world_tick(&w);
    check_projections(&w);
    check_told(&w, 0, 9, apart, "a crate that's ridden no more");
    check_told(&w, 0, 8, false, "a crate that's ridden now");

    // The bomb is gone and the kite with it, by what their own player did: nothing of theirs is hidden now
    inputs[15].fire = true;
    inputs[16].move = 88;
    play(&w, inputs);
    check_projections(&w);
    PURR_CHECK(!purr_has_Bomb(&w, w.Seats.things.at[15]) && !purr_has_Kite(&w, w.Seats.kite) && purr_has_Raised(&w, w.Seats.flag));
    check_told(&w, 0, 15, true, "their bomb is gone");
    check_told(&w, 0, 16, true, "their kite is gone");
    check_told(&w, 0, 17, false, "their flag is up");
    inputs[15].fire = false;
    inputs[16].move = 17;

    // One that's made hidden by what the player did
    inputs[12] = (Controls){.move = 3, .fire = true};
    play(&w, inputs);
    check_projections(&w);
    check_told(&w, 0, 12, false, "a trap laid by the input");
    check_told(&w, 12, 12, true, "their own");

    // All of it seen by who asks: every input of who has something they see
    w.Seats.step = 2;
    purr_world_tick(&w);
    check_projections(&w);
    static const uint32_t shown[] = {1, 2, 3, 4, 5, 8, 9, 10, 11, 13, 14};
    for (uint32_t i = 0; i < sizeof shown / sizeof *shown; i++) {
        // (Player 10 has a locker alone, which takes no input: nothing seen of theirs goes by one, but for a camera)
        check_told(&w, 0, shown[i], shown[i] != 10 || !part || watched, "all of theirs is seen now");
    }
    purr_world_free(&w);
}

// ---- A match with a server ----

static double now;
static purr_loopback *net;
static purr_server *server;

static void sample(void *user, const uint32_t tick, void *input)
{
    *(Controls *)input = (Controls){.move = 1 + (int32_t)((tick / 7u + (uint32_t)(uintptr_t)user) % 3u), .fire = tick % 11u == 0};
}

static void run(purr_client *const *clients, const int count, const double seconds)
{
    for (const double until = now + seconds; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < count; i++) purr_client_update(clients[i], now);
        purr_server_update(server, now);
    }
}

// Player 1 has a locker that's theirs alone, and a runner everyone sees that goes by their input: player 0's machine
// runs it as the server does, so nothing of it is ever put right
PURR_TEST(a_player_with_something_private_costs_the_others_no_repairs)
{
    purr_client *clients[2] = {0};
    now = 0.0;
    net = purr_loopback_create(5);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03});
    server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, now);
    PURR_REQUIRE(server);
    for (int i = 0; i < 2; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){.game = &purr_game_api, .transport = purr_loopback_endpoint(net, 2u + (uint32_t)i),
            .server = purr_loopback_address(1), .sample = sample, .user = (void *)(uintptr_t)i, .lead = 3}, now);
        PURR_REQUIRE(clients[i]);
        run(clients, i + 1, 1.0);
    }
    const uint32_t joins = purr_client_status_of(clients[0]).repairs;
    printf("    player 0: %u repairs, %u worlds sent again as player 1 joined\n", joins, purr_client_status_of(clients[0]).world_resends);
    run(clients, 2, 5.0);
    const purr_world *is = purr_server_world(server);
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        printf("    player %d: %u repairs, %u ticks run again, %u resyncs, %u worlds sent again\n", i, status.repairs, status.again_ticks,
               status.resyncs, status.world_resends);
        PURR_CHECK(status.state == PURR_SESSION_CONNECTED && status.resyncs == 0 && status.world_resends == 0);
        const purr_world *has = purr_client_verified_world(clients[i]);
        const uint32_t other = i ? 0u : 1u;
        const Runner seen = purr_get_Runner(has, has->Seats.runners.at[other]), truth = purr_get_Runner(is, is->Seats.runners.at[other]);
        PURR_CHECK(seen.at > 300 && truth.at - seen.at >= 0 && truth.at - seen.at < 60);
        PURR_CHECK(purr_has_Locker(has, is->Seats.things.at[1]) == (i == 1));
    }
#if !defined HIDES && !defined SHUTS && !defined BLASTS
    PURR_CHECK(purr_client_status_of(clients[0]).repairs == joins); // One a round trip, with player 1's input kept back
#else
    PURR_CHECK(purr_client_status_of(clients[0]).repairs > joins);
#endif
    for (int i = 0; i < 2; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
