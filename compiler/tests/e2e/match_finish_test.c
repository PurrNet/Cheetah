#include "game.h"
#include "purr_test.h"
#ifdef PURR_FINISH_THREADS
#include "purr/platform.h"
#endif

static void check_result(const purr_world *w)
{
    PURR_CHECK(purr_world_ended(w) && purr_game_api.ended(w));
    PURR_CHECK(w->Time.tick == 30 && w->Standings.ticks == 30);
    PURR_CHECK(w->Standings.winner.id && w->Standings.winner.id == w->Standings.leader.id);
    PURR_CHECK(w->Standings.score == 42);
    PURR_CHECK(purr_has_Main(w, w->Standings.arena) && purr_get_Main(w, w->Standings.arena).rounds == 30);
    PURR_CHECK(purr_has_Medal(w, w->Standings.medal) && purr_get_Medal(w, w->Standings.medal).points == 1);
    PURR_CHECK(purr_world_entity_count(w) == 258); // The original scene, its judges and one medal.
}

PURR_TEST(match_finish_keeps_the_final_tick_and_rolls_back_with_the_world)
{
    purr_world w = {0}, before = {0};
    purr_world_init(&w, 1.0f / 60.0f);
    purr_world_player_joined(&w, purr_player_from_index(0));
    for (int i = 0; i < 28; i++) {
        purr_world_tick(&w);
        PURR_CHECK(!purr_world_ended(&w));
    }
    purr_world_copy(&before, &w);
    purr_world_tick(&w);
    PURR_CHECK(!purr_world_ended(&w));
    purr_world_tick(&w);
    check_result(&w);
    PURR_CHECK(w.Standings.winner.id == 1);
    const uint64_t final = purr_world_hash(&w);
    purr_world_tick(&w);
    purr_game_api.tick(&w, NULL);
    PURR_CHECK(purr_world_hash(&w) == final);
    check_result(&w);

    // A restored final snapshot must not even start a server tick.
    purr_server *restored = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .world = &w}, 0.0);
    PURR_REQUIRE(restored);
    purr_server_update(restored, 1.0);
    PURR_CHECK(purr_server_tick(restored) == 0);
    PURR_CHECK(purr_world_hash(purr_server_world(restored)) == final);
    purr_server_destroy(restored);

    // Replay the final tick with many finish requests. The outcome is identical.
    purr_world_copy(&w, &before);
    PURR_CHECK(!purr_world_ended(&w) && !w.Standings.winner.id && w.Standings.score == 0);
    purr_world_tick(&w);
    w.Standings.duplicate = true;
#ifdef PURR_FINISH_THREADS
    purr_world_tick_on(&w, purr_platform_jobs());
#else
    purr_world_tick(&w);
#endif
    check_result(&w);
    PURR_CHECK(purr_world_hash(&w) == final);

    // A different final tick determines its own winner after the same rollback.
    purr_world_copy(&w, &before);
    purr_world_player_joined(&w, purr_player_from_index(1));
    purr_world_tick(&w); // Deliver the join before the deciding tick.
    purr_world_tick(&w);
    check_result(&w);
    PURR_CHECK(w.Standings.winner.id == 2 && purr_world_hash(&w) != final);
    purr_world_free(&before);
    purr_world_free(&w);
}

PURR_TEST(match_finish_requires_the_ended_callback)
{
    purr_game game = purr_game_api;
    game.ended = NULL;
    PURR_CHECK(!purr_server_create(&(purr_server_desc){.game = &game}, 0.0));
    PURR_CHECK(!purr_client_create(&(purr_client_desc){.game = &game}, 0.0));
}

PURR_TEST(match_finish_stops_the_server_and_both_clients_hear_ended)
{
    purr_loopback *net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02});
    purr_server *server = purr_server_create(&(purr_server_desc){
        .game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}}, 0.0);
    purr_client *clients[2];
    bool connected[2] = {false};
    for (uint32_t i = 0; i < 2; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){
            .game = &purr_game_api, .transport = purr_loopback_endpoint(net, i + 2u),
            .server = purr_loopback_address(1), .lead = 2}, 0.0);
    }
    for (int frame = 1; frame <= 120; frame++) {
        const double now = frame / 60.0;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) {
            purr_client_update(clients[i], now);
            if (purr_client_status_of(clients[i]).state == PURR_SESSION_CONNECTED) connected[i] = true;
        }
        purr_server_update(server, now);
    }
    PURR_CHECK(purr_server_tick(server) == 30);
    check_result(purr_server_world(server));
    for (int i = 0; i < 2; i++) {
        const purr_client_status status = purr_client_status_of(clients[i]);
        PURR_CHECK(connected[i] && status.state == PURR_SESSION_OFFLINE && status.reason == PURR_DISCONNECT_ENDED);
        purr_client_destroy(clients[i]);
    }
    purr_server_destroy(server);
    purr_loopback_destroy(net);
}
