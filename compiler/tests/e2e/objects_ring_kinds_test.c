#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/migrate.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;

// A match with objects that lead back to themselves everywhere (objects_ring_kinds.purr): played again and packed, by three
// machines on a network that loses datagrams and as its recording says, and taken over by a new build of the game

enum { MACHINES = 3 };

static purr_views views;

// The state as bytes and back, as a machine that joins has it
static void packed(purr_world *w)
{
    static purr_world again;
    const uint32_t size = purr_world_pack(w, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes && purr_world_pack(w, bytes, size) == size);
    PURR_REQUIRE(purr_world_unpack(&again, bytes, size));
    PURR_CHECK(purr_world_hash(&again) == purr_world_hash(w));
    free(bytes);
    purr_world_free(w);
    *w = again;
    memset(&again, 0, sizeof again);
}

static void tick(purr_world *w, purr_local *local, const int step)
{
    purr_event_log events = {0};
    for (int p = 0; p < MACHINES; p++) purr_world_set_input(w, purr_player_from_index(p), (Aim){.steps = step, .at = step * p});
    purr_world_tick_events(w, NULL, &events);
    if (local) purr_local_events(local, &events);
    purr_event_log_free(&events);
}

PURR_TEST(objects_ring_kinds_played_again)
{
    static purr_world w, straight, was;
    static purr_local local;
    purr_world_init(&w, 0.05f);
    purr_world_init(&straight, 0.05f);
    purr_local_init(&local);
    for (int t = 1; t <= 40; t++) {
        tick(&straight, NULL, t);
        purr_world_copy(&was, &w); // A guess that was wrong, whose frame was drawn
        tick(&w, NULL, t + 100);
        purr_frame(&w, &was, 0.5f, &was, NULL, 1.0f, &local, &views);
        purr_world_copy(&w, &was);
        tick(&w, &local, t);
        if (t % 3 == 0) packed(&w);
        PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&straight));
        purr_frame(&w, &was, 0.5f, &w, NULL, 1.0f, &local, &views);
        PURR_CHECK(local.State_local.shown == 500 * 8 + 1 + 2 + 1 + 2 + 1); // Round and round this machine's own three
    }
    PURR_CHECK(local.Ui.told >= 10 && local.Ui.drawn > 0 && w.State.waited > 0 && w.State.told > 0 );
    purr_local_free(&local);
    purr_world_free(&w);
    purr_world_free(&was);
    purr_world_free(&straight);
}

// Objects of rings that nothing has any more go, however long the match is
PURR_TEST(objects_ring_kinds_go)
{
    static purr_world w;
    static purr_local local;
    purr_world_init(&w, 0.05f);
    purr_local_init(&local);
    uint32_t most[2] = {0};
    for (int t = 1; t <= 1200; t++) {
        tick(&w, &local, t);
        purr_frame(&w, NULL, 1.0f, &w, NULL, 1.0f, &local, &views);
        uint32_t *const now = &most[t > 600];
        if (w.purr_stores[0].live_count > *now) *now = w.purr_stores[0].live_count;
    }
    PURR_CHECK(most[1] > 0u && most[1] <= most[0]);
    purr_local_free(&local);
    purr_world_free(&w);
}

static struct { purr_world world; uint32_t ticks, differed; } replayed;

static void replay_begin(void *user, const void *world, const uint32_t at)
{
    (void)user;
    (void)at;
    purr_world_copy(&replayed.world, world);
}

static void replay_tick(void *user, const uint32_t at, const uint8_t *record, const uint32_t size, const void *world)
{
    (void)user;
    (void)at;
    (void)world;
    uint64_t expected = 0, got = 0;
    replayed.ticks++;
    replayed.differed += purr_replay_check(&purr_game_api, &replayed.world, record, size, NULL, &expected, &got) != PURR_REPLAY_SAME;
}

// The server and two who join it, each with frames of its own and commands of its player's
PURR_TEST(objects_ring_kinds_between_machines)
{
    static purr_local locals[MACHINES];
    purr_session *machines[MACHINES];
    purr_loopback *net = purr_loopback_create(77);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.05});
    double now = 0;
    for (int i = 0; i < MACHINES; i++) {
        machines[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api});
        purr_local_init(&locals[i]);
    }
    memset(&replayed, 0, sizeof replayed);
    purr_session_record(machines[0], &(purr_session_recorder){.begin = replay_begin, .tick = replay_tick});
    purr_session_start(machines[0], NULL, 0);
    PURR_REQUIRE(purr_session_open(machines[0], purr_loopback_endpoint(net, 1)));
    for (int i = 1; i < MACHINES; i++) purr_session_join(machines[i], purr_loopback_endpoint(net, (uint32_t)i + 1u), purr_loopback_address(1), now);
    for (int f = 0; f < 900; f++) {
        now += 0.01;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < MACHINES; i++) {
            purr_event_log *heard = purr_session_events(machines[i]);
            purr_session_update(machines[i], now);
            const purr_view_worlds view = purr_session_view(machines[i]);
            purr_local_events(&locals[i], heard);
            const purr_session_status s = purr_session_status_of(machines[i]);
            purr_local_set_session(&locals[i], s.client.state, s.client.player, 0, false, false, "");
            if (f > 200 && f < 700 && f % 100 == 10 * i) locals[i].Ui.ask = 1000 * (i + 1) + f;
            purr_views_begin(&views, &(purr_devices){0});
            purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &locals[i], &views);
            uint32_t size = 0;
            for (const uint8_t *bytes; (bytes = purr_local_command(&locals[i], 0, &size)) != NULL; purr_local_command_sent(&locals[i], 0)) {
                PURR_CHECK(purr_session_send_command(machines[i], bytes, size));
            }
        }
    }
    const purr_world *const server = purr_session_server_world(machines[0]);
    PURR_CHECK(server->State.asked >= 4 && replayed.ticks > 200u && replayed.differed == 0u);
    for (int i = 1; i < MACHINES; i++) {
        const purr_client_status c = purr_session_status_of(machines[i]).client;
        PURR_CHECK(c.state == PURR_SESSION_CONNECTED && c.resyncs == 0u && c.world_resends == 0u);
        const purr_world *const has = purr_session_view(machines[i]).verified;
        PURR_REQUIRE(has != NULL);
        PURR_CHECK(has->State.asked == server->State.asked && has->State.given == server->State.given && locals[i].Ui.told > 3 && locals[i].Ui.asked > 0);
    }
    for (int i = 0; i < MACHINES; i++) {
        purr_session_destroy(machines[i]);
        purr_local_free(&locals[i]);
    }
    purr_loopback_destroy(net);
    purr_world_free(&replayed.world);
}

// What the match has and what this machine keeps of it, in a new build of the game
PURR_TEST(objects_ring_kinds_carried)
{
    static purr_world w, to;
    static purr_local local, local_to;
    purr_world_init(&w, 0.05f);
    purr_local_init(&local);
    for (int t = 1; t <= 21; t++) {
        tick(&w, &local, t);
        purr_frame(&w, NULL, 1.0f, &w, NULL, 1.0f, &local, &views);
    }
    const uint32_t size = purr_world_pack(&w, NULL, 0), local_size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size), *local_bytes = malloc(local_size);
    PURR_REQUIRE(bytes && local_bytes);
    purr_world_pack(&w, bytes, size);
    purr_local_pack(&local, local_bytes, local_size);
    void *made = NULL, *local_made = NULL;
    uint32_t made_size = 0, local_made_size = 0;
    purr_migration m = {0};
    if (!purr_migrate_world(&purr_game_layout, &purr_game_layout.match, bytes, size, &purr_game_layout, &purr_game_layout.match, &made, &made_size, &m)) printf("    %s\n", m.failed);
    PURR_REQUIRE(made && purr_world_unpack(&to, made, made_size));
    if (!purr_migrate_local(&purr_game_layout, local_bytes, local_size, bytes, size, &purr_game_layout, &local_made, &local_made_size, &m)) printf("    %s\n", m.failed);
    PURR_REQUIRE(local_made && purr_local_unpack(&local_to, local_made, local_made_size));
    for (int t = 22; t <= 40; t++) {
        PURR_CHECK(purr_world_hash(&to) == purr_world_hash(&w));
        tick(&w, &local, t);
        tick(&to, &local_to, t);
        purr_frame(&w, NULL, 1.0f, &w, NULL, 1.0f, &local, &views);
        purr_frame(&to, NULL, 1.0f, &to, NULL, 1.0f, &local_to, &views);
        PURR_CHECK(local.Ui.seen == local_to.Ui.seen && local.Ui.same == local_to.Ui.same && local.Ui.drawn == local_to.Ui.drawn
                   && local.State_local.shown == local_to.State_local.shown);
        PURR_CHECK(local.purr_stores[0].live_count == local_to.purr_stores[0].live_count);
    }
    free(bytes);
    free(local_bytes);
    free(made);
    free(local_made);
    purr_local_free(&local);
    purr_local_free(&local_to);
    purr_world_free(&w);
    purr_world_free(&to);
}
