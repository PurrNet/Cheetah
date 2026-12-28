#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// Commands only the machine that runs a match sends (host_commands.purr), by sessions on a loopback network that is slow
// and loses datagrams, in made-up time. The match is replayed as it goes, from the records its server keeps of each tick.

enum { MACHINES = 3 }; // The one that runs the match, and two that join it

static purr_loopback *net;
static purr_session *sessions[MACHINES];
static double now;

static purr_world composed; // A world of the game's, for a view to send from
static purr_local local;
static purr_views views;
static purr_devices devices;

static struct {
    void *world;
    uint32_t ticks, differed;
} replayed;

static void replay_begin(void *user, const void *world, const uint32_t tick)
{
    (void)user;
    (void)tick;
    if (!replayed.world) {
        replayed.world = calloc(1, purr_game_api.world_size);
        PURR_REQUIRE(replayed.world != NULL);
    }
    purr_game_api.copy_world(replayed.world, world);
}

static void replay_tick(void *user, const uint32_t tick, const uint8_t *record, const uint32_t size, const void *world)
{
    (void)user;
    (void)tick;
    (void)world;
    uint64_t expected = 0, got = 0;
    replayed.ticks++;
    replayed.differed += purr_replay_check(&purr_game_api, replayed.world, record, size, NULL, &expected, &got) != PURR_REPLAY_SAME;
}

static void run(const double seconds)
{
    const double until = now + seconds;
    while (now < until) {
        now += 0.01;
        purr_loopback_set_time(net, now);
        for (int i = 0; i < MACHINES; i++) purr_session_update(sessions[i], now);
    }
}

// The match, run by a machine that plays in it or doesn't, with nobody joined yet
static void begin(const bool plays)
{
    now = 0;
    net = purr_loopback_create(411);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.03, .jitter = 0.02, .loss = 0.05});
    for (int i = 0; i < MACHINES; i++) sessions[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api});
    memset(&replayed, 0, sizeof replayed);
    purr_session_record(sessions[0], &(purr_session_recorder){.begin = replay_begin, .tick = replay_tick});
    purr_session_play(sessions[0], plays);
    purr_session_start(sessions[0], NULL, 0);
    PURR_REQUIRE(purr_session_open(sessions[0], purr_loopback_endpoint(net, 1)));
    purr_world_init(&composed, 1.0f / 60.0f);
    purr_world_tick(&composed);
    purr_local_init(&local);
    purr_local_set_session(&local, PURR_SESSION_CONNECTED, purr_player_from_index(0), 0, false, false, "");
}

static void join(const int i)
{
    purr_session_join(sessions[i], purr_loopback_endpoint(net, (uint32_t)i + 1u), purr_loopback_address(1), now);
}

static void finish(void)
{
    PURR_CHECK(replayed.ticks > 60u && replayed.differed == 0u);
    for (int i = 0; i < MACHINES; i++) purr_session_destroy(sessions[i]);
    purr_loopback_destroy(net);
    purr_game_api.free_world(replayed.world);
    free(replayed.world);
    purr_local_free(&local);
    purr_world_free(&composed);
}

// The oldest command the game's view sent, for free()
static uint8_t *made(uint32_t *size)
{
    const uint8_t *data = purr_local_command(&local, 0, size);
    if (!data) return NULL;
    uint8_t *copy = malloc(*size);
    memcpy(copy, data, *size);
    purr_local_command_sent(&local, 0);
    return copy;
}

static void frame(void)
{
    purr_views_begin(&views, &devices);
    purr_frame(&composed, NULL, 1, &composed, NULL, 1.0f, &local, &views);
}

// Sends what the view asks for: as the machine that runs the match, or by the player of `sessions[i]`. How many went
static int send(const int i, const bool as_host)
{
    int sent = 0;
    uint32_t size = 0;
    frame();
    for (uint8_t *bytes; (bytes = made(&size)) != NULL; free(bytes)) {
        sent += as_host ? purr_session_send_host_command(sessions[i], bytes, size) : purr_session_send_command(sessions[i], bytes, size);
    }
    return sent;
}

static const purr_world *hosts(void)
{
    return purr_session_server_world(sessions[0]);
}

// Both who joined have the match as its server does
static void check_joined(void)
{
    for (int i = 1; i < MACHINES; i++) {
        const purr_client_status c = purr_session_status_of(sessions[i]).client;
        PURR_CHECK(c.state == PURR_SESSION_CONNECTED && c.resyncs == 0u && c.world_resends == 0u);
        const purr_world *has = purr_session_view(sessions[i]).verified;
        PURR_REQUIRE(has != NULL);
        PURR_CHECK(has->Tally.set == hosts()->Tally.set && has->Tally.nobodys == hosts()->Tally.nobodys
                   && has->Tally.said == hosts()->Tally.said);
    }
}

PURR_TEST(host_commands_a_match_with_no_player_waits_with_them)
{
    begin(false);
    run(0.5);
    // Said while the match waits for its first player: its first tick has them, in order
    local.UI.set = 3;
    PURR_CHECK(send(0, true) == 1);
    local.UI.set = 4;
    local.UI.give = 5;
    PURR_CHECK(send(0, true) == 3);
    run(0.5);
    PURR_CHECK(hosts()->Tally.set == 0);
    join(1);
    join(2);
    run(3.0);
    PURR_CHECK(hosts()->Tally.set == 7 && hosts()->Tally.nobodys == 2);
    check_joined();
    // ...and later, with players there: once each, between theirs
    for (int i = 0; i < 20; i++) {
        local.UI.set = 1;
        PURR_CHECK(send(0, true) == 1);
        local.UI.say = 2;
        PURR_CHECK(send(1 + i % 2, false) == 1);
        run(0.05);
    }
    run(2.0);
    PURR_CHECK(hosts()->Tally.set == 27 && hosts()->Tally.nobodys == 22 && hosts()->Tally.said == 40);
    check_joined();
    finish();
}

// More than a tick takes wait for the next, and more than may wait are refused
PURR_TEST(host_commands_beyond_a_ticks_go_in_the_next)
{
    begin(false);
    join(1);
    join(2);
    run(2.0);
    for (uint32_t i = 0; i < PURR_COMMAND_PENDING; i++) {
        local.UI.set = 1;
        PURR_CHECK(send(0, true) == 1);
    }
    local.UI.set = 1;
    PURR_CHECK(send(0, true) == 0);
    local.UI.say = 2;
    PURR_CHECK(send(1, false) == 1);
    run(2.0);
    PURR_CHECK(hosts()->Tally.set == (int)PURR_COMMAND_PENDING && hosts()->Tally.nobodys == (int)PURR_COMMAND_PENDING && hosts()->Tally.said == 2);
    check_joined();
    finish();
}

// The machine that runs the match sends one by its player too, and as the match with a player in it; another's player
// sends none
PURR_TEST(host_commands_are_nobody_elses)
{
    begin(true);
    join(1);
    join(2);
    run(2.0);
    local.UI.set = 1;
    PURR_CHECK(send(0, false) == 1);
    run(0.5);
    PURR_CHECK(hosts()->Tally.set == 1 && hosts()->Tally.nobodys == 0);
    local.UI.set = 1;
    PURR_CHECK(send(0, true) == 1);
    run(0.5);
    PURR_CHECK(hosts()->Tally.set == 2 && hosts()->Tally.nobodys == 1);
    local.UI.set = 50;
    PURR_CHECK(send(1, true) == 0); // It runs no match
    local.UI.set = 50;
    send(1, false);
    run(1.0);
    PURR_CHECK(hosts()->Tally.set == 2);
    local.UI.say = 2;
    PURR_CHECK(send(2, false) == 1);
    run(1.0);
    PURR_CHECK(hosts()->Tally.said == 2);
    // No other command is the host's to send as nobody
    local.UI.say = 2;
    PURR_CHECK(send(0, true) == 0);
    run(0.5);
    PURR_CHECK(hosts()->Tally.said == 2);
    check_joined();
    finish();
}
