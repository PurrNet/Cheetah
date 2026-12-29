// Exercises server stored_frame inline/heap reuse, all_empty / all_full / partial / changing
// input masks, shared_ready with a single player's local event fallback, and journaled vs
// unjournaled tick_begin input packing over a real loopback session.

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

extern const purr_game purr_game_api;

enum { PLAYERS = 4, TICKS = 1024 };

typedef struct player_input_state {
    Controls next;
} player_input_state;

static void sample_player(void *user, uint32_t tick, void *out)
{
    (void)tick;
    *(Controls *)out = ((const player_input_state *)user)->next;
}

static void record_journal(void *context, uint32_t tick, const uint8_t *record, uint32_t size)
{
    uint64_t *sum = context;
    *sum += tick + size + (size ? record[0] : 0u);
}

// What the server says each player's world hashes to after each tick, and how many of the ticks the players confirmed
// were looked at against it
typedef struct agreement {
    uint64_t server[TICKS][PLAYERS];
    uint32_t said;
    uint32_t seen[PLAYERS];
    uint32_t compared[PLAYERS];
} agreement;

static void update_all(purr_server *server, purr_client *const *clients, purr_loopback *net, double *now, agreement *a)
{
    *now += 1.0 / 120.0; // Half a tick: never more than one of the server's
    purr_loopback_set_time(net, *now);
    for (int i = 0; i < PLAYERS; i++) purr_client_update(clients[i], *now);
    purr_server_update(server, *now);
    const uint32_t tick = purr_server_tick(server);
    PURR_REQUIRE(tick < TICKS);
    if (tick != a->said) {
        PURR_REQUIRE(tick == a->said + 1u || !a->said);
        for (int i = 0; i < PLAYERS; i++) {
            a->server[tick][i] = purr_game_api.client_hash(purr_server_world(server), purr_client_status_of(clients[i]).player);
        }
        a->said = tick;
    }
    for (int i = 0; i < PLAYERS; i++) {
        const purr_client_status st = purr_client_status_of(clients[i]);
        if (st.state != PURR_SESSION_CONNECTED || st.verified_tick == a->seen[i] || !a->server[st.verified_tick][i]) continue;
        a->seen[i] = st.verified_tick;
        a->compared[i]++;
        PURR_CHECK(purr_game_api.client_hash(purr_client_verified_world(clients[i]), st.player) == a->server[st.verified_tick][i]);
    }
}

static void run_session(bool with_journal, uint64_t *out_hash)
{
    purr_loopback *net = purr_loopback_create(0x5245555345ULL);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.0, .loss = 0.0});
    uint64_t journal_sum = 0;
    double now = 0.0;
    purr_server *server = purr_server_create(&(purr_server_desc){
        .game = &purr_game_api,
        .tick_rate = 60,
        .transports = {purr_loopback_endpoint(net, 1)},
        .wait_for_first = true,
        .journal = with_journal ? record_journal : NULL,
        .journal_user = &journal_sum,
    }, now);
    PURR_REQUIRE(server != NULL);
    agreement *agreed = calloc(1, sizeof *agreed);
    PURR_REQUIRE(agreed != NULL);
    player_input_state states[PLAYERS] = {0};
    purr_client *clients[PLAYERS] = {0};
    for (int i = 0; i < PLAYERS; i++) {
        clients[i] = purr_client_create(&(purr_client_desc){
            .game = &purr_game_api,
            .transport = purr_loopback_endpoint(net, (uint32_t)(i + 2)),
            .server = purr_loopback_address(1),
            .sample = sample_player,
            .user = &states[i],
            .lead = 2,
        }, now);
        PURR_REQUIRE(clients[i] != NULL);
    }

    // Connect all 4 players
    for (int step = 0; step < 600; step++) {
        now += 1.0 / 120.0;
        purr_loopback_set_time(net, now);
        bool all = true;
        for (int i = 0; i < PLAYERS; i++) {
            purr_client_update(clients[i], now);
            if (purr_client_status_of(clients[i]).state != PURR_SESSION_CONNECTED) all = false;
        }
        purr_server_update(server, now);
        if (all) break;
    }
    for (int i = 0; i < PLAYERS; i++) {
        PURR_REQUIRE(purr_client_status_of(clients[i]).state == PURR_SESSION_CONNECTED);
    }
    uint32_t joined[PLAYERS], after[PLAYERS] = {0};
    for (int step = 0; step < 60; step++) update_all(server, clients, net, &now, agreed);
    for (int i = 0; i < PLAYERS; i++) joined[i] = purr_client_status_of(clients[i]).repairs;

    // Phase 0: idle (all_empty, inline stored_frame)
    // Phase 1: all 4 players moving (all_full, heap stored_frame) + player 0 pings (local event on shared_ready tick!)
    // Phase 2: back to idle (inline stored_frame while heap capacity remains allocated)
    // Phase 3: player 1 spawns hidden pet (masks_same == false), then moves while hidden (all_full == false)
    // Phase 4: player 1 destroys hidden pet (masks_same == false) and all 4 move again (all_full)
    for (int step = 0; step < 500; step++) {
        if (step < 60) {
            for (int i = 0; i < PLAYERS; i++) states[i].next = (Controls){0};
        } else if (step < 180) {
            for (int i = 0; i < PLAYERS; i++) {
                states[i].next = (Controls){
                    .move = {(float)(i + 1) * 0.25f + (float)(step % 7) * 0.05f, -(float)(i + 1) * 0.1f},
                    .action = 0,
                    .ping = (i == 0 && (step % 15 == 0)),
                };
            }
        } else if (step < 240) {
            for (int i = 0; i < PLAYERS; i++) states[i].next = (Controls){0};
        } else if (step < 360) {
            for (int i = 0; i < PLAYERS; i++) {
                states[i].next = (Controls){
                    .move = {(float)(step % 5) * 0.2f, (float)(i + 1) * 0.1f},
                    .action = (i == 1 && step < 270) ? 1 : 0,
                    .ping = false,
                };
            }
        } else {
            for (int i = 0; i < PLAYERS; i++) {
                states[i].next = (Controls){
                    .move = {(float)(step % 9) * 0.15f, -0.25f},
                    .action = (i == 1 && step < 390) ? 2 : 0,
                    .ping = (i == 2 && (step % 20 == 0)),
                };
            }
        }
        update_all(server, clients, net, &now, agreed);
        // Every input is everyone's until player 1 has something hidden, and again once it's gone: nobody guesses wrong
        for (int i = 0; i < PLAYERS; i++) {
            const uint32_t repairs = purr_client_status_of(clients[i]).repairs;
            if (step == 239) PURR_CHECK(repairs == joined[i]);
            if (step == 420) after[i] = repairs;
        }
    }

    for (int i = 0; i < PLAYERS; i++) states[i].next = (Controls){0};
    for (int step = 0; step < 80; step++) update_all(server, clients, net, &now, agreed);
    const uint32_t s_tick = purr_server_tick(server);
    const uint64_t world_hash = purr_world_hash(purr_server_world(server));
    for (int i = 0; i < PLAYERS; i++) {
        const purr_client_status st = purr_client_status_of(clients[i]);
        printf("    player %d: %u repairs, %u worlds sent again, %u confirmed ticks compared\n", i, st.repairs - joined[i],
               st.world_resends, agreed->compared[i]);
        PURR_CHECK(st.state == PURR_SESSION_CONNECTED);
        PURR_CHECK(st.world_resends == 0);
        PURR_CHECK(st.repairs == after[i]);
        PURR_CHECK(st.verified_tick + 10u >= s_tick);
        PURR_CHECK(agreed->compared[i] > 200u);
    }
    if (with_journal) PURR_CHECK(journal_sum > 0);

    for (int i = 0; i < PLAYERS; i++) purr_client_destroy(clients[i]);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    free(agreed);
    *out_hash = world_hash;
}

PURR_TEST(visibility_frame_reuse_inline_heap_masks_and_journal)
{
    uint64_t h_plain = 0, h_journal = 0;
    run_session(false, &h_plain);
    run_session(true, &h_journal);
    PURR_CHECK(h_plain != 0 && h_plain == h_journal);
}
