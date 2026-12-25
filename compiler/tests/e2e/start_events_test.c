#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

// What the match's start sends, heard (start_events.purr): on a C host that starts
// its own world, by a session's own player beside the server that ran the start, and, not built, by a player on
// another machine.

static purr_views views;

#define LIT(id) (1 << (id))
static const int lamps_kept = LIT(1) | LIT(3);
static const int lit_all = LIT(1) | LIT(2) | LIT(3) | LIT(11) | LIT(13);
static const int lit_kept = LIT(1) | LIT(3) | LIT(11) | LIT(13); // Sent to the lamps still there

static void frame(const purr_view_worlds view, purr_local *local, purr_event_log *events)
{
    purr_local_events(local, events);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, local, &views);
}

// The world comes out of a start that records the same as out of one that doesn't, byte for byte, through the world's
// functions and through the game's table.
PURR_TEST(start_events_world_is_the_same)
{
    static purr_world plain, heard, by_table, by_table_heard;
    purr_event_log events = {0}, table_events = {0};
    const float dt = 1.0f / 60.0f;
    purr_world_start(&plain, dt, NULL);
    purr_world_start_events(&heard, dt, NULL, &events);
    PURR_REQUIRE(purr_game_api.start_events != NULL && purr_game_api.hear_start != NULL);
    purr_game_api.start(&by_table, dt, NULL, 0u);
    purr_game_api.start_events(&by_table_heard, dt, NULL, 0u, &table_events);
    PURR_CHECK(events.count > 0 && table_events.count == events.count && table_events.size == events.size);
    const purr_world *worlds[] = {&plain, &heard, &by_table, &by_table_heard};
    const uint32_t size = purr_game_api.pack_world(&plain, NULL, 0);
    uint8_t *first = malloc(size), *other = malloc(size);
    PURR_REQUIRE(first && other && purr_game_api.pack_world(&plain, first, size) == size);
    for (int i = 1; i < 4; i++) {
        PURR_CHECK(purr_world_hash(worlds[i]) == purr_world_hash(&plain));
        PURR_CHECK(purr_game_api.pack_world(worlds[i], other, size) == size && memcmp(first, other, size) == 0);
    }
    // Recorded in the tick the start leaves the world at, its rows with its events
    for (uint32_t at = 0; at < events.size;) {
        const purr_heard *r = purr_event_log_next(&events, &at);
        PURR_CHECK(r->tick == (uint32_t)heard.Time.tick && r->as == 0);
    }
    free(first);
    free(other);
    purr_event_log_free(&events);
    purr_event_log_free(&table_events);
    purr_world_free(&plain);
    purr_world_free(&heard);
    purr_world_free(&by_table);
    purr_world_free(&by_table_heard);
}

// A host that starts its own world hears all the start sent, lamp 2's too, as a tick's events: the lamps made and lamp
// 2 destroyed, Shown of the two still there at the frame, the events their handlers sent, and the lamps as the start
// left them for a query.
PURR_TEST(start_events_plain_host)
{
    static purr_world world;
    static purr_local local;
    purr_event_log events = {0};
    purr_world_start_events(&world, 1.0f / 60.0f, NULL, &events);
    purr_local_init(&local);
    frame((purr_view_worlds){.current = &world, .alpha = 1.0f, .verified_alpha = 1.0f}, &local, &events);
    const Heard *heard = &local.Heard;
    PURR_CHECK(heard->lit == lit_all && heard->litTimes == 5 && heard->sure == lit_all && heard->sureTimes == 5);
    PURR_CHECK(heard->said == 1);
    PURR_CHECK(heard->among == lamps_kept);
    PURR_CHECK(heard->early == (LIT(1) | LIT(2) | LIT(3)) && heard->gone == LIT(2));
    PURR_CHECK(heard->shown == lamps_kept && heard->shownTimes == 2);

    // What a player whose first world is this one hears of it (purr_game.hear_start): what went to the world and to
    // lamps 1 and 3, four Lits and a Said, and the rows their handlers read; the lamps' own moments are the world's
    purr_event_log_clear(&events);
    purr_world_start_events(&world, 1.0f / 60.0f, NULL, &events);
    purr_event_log after = {0};
    purr_game_api.hear_start(&world, &events, &after);
    PURR_CHECK(after.count == 6);
    for (uint32_t at = 0; at < after.size;) {
        const purr_heard *r = purr_event_log_next(&after, &at);
        PURR_CHECK(r->event == PURR_HEARD_ROWS || purr_entity_is_null(r->target) || purr_has_Lamp(&world, r->target));
    }
    purr_event_log_free(&after);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

// A session runs the server and its own player: the player's first world is the server's, some ticks after the
// start, and it hears what the start sent to the world and to the lamps still there, once, by both kinds of handler,
// beside the lamps arriving as Shown. Nothing is made up of the lamps' own moments.
PURR_TEST(start_events_own_player)
{
    static purr_local own;
    purr_local_init(&own);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60});
    double at = 0.0;
    purr_session_events(s); // Taken from before the start, as a host that hears the match does
    purr_session_start(s, NULL, at);
    bool odd = false;
    while (at < 1.0) {
        at += (odd = !odd) ? 0.011 : 0.022;
        purr_session_update(s, at);
        frame(purr_session_view(s), &own, purr_session_events(s));
    }
    const purr_world *match = purr_session_server_world(s);
    PURR_REQUIRE(match && match->Time.tick > 20);
    const Heard *heard = &own.Heard;
    PURR_CHECK(heard->lit == lit_kept && heard->litTimes == 4 && heard->sure == lit_kept && heard->sureTimes == 4);
    PURR_CHECK(heard->said == 1);
    PURR_CHECK(heard->among == lamps_kept);
    PURR_CHECK(heard->shown == lamps_kept && heard->shownTimes == 2);
    PURR_CHECK(heard->early == 0 && heard->gone == 0);
    purr_session_destroy(s);
    purr_local_free(&own);
}

// Not built (the owner's): a player on another machine runs no start, and hears none of what it sent. Its lamps
// arrive with its first world, as Shown.
PURR_TEST(start_events_not_heard_over_the_network)
{
    double now = 0.0;
    purr_loopback *net = purr_loopback_create(5);
    purr_loopback_set_time(net, now);
    const purr_server_desc desc = {.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(net, 1)}};
    purr_server *server = purr_server_create(&desc, now);
    purr_event_log events = {.taken = true};
    const purr_client_desc player = {
        .game = &purr_game_api,
        .transport = purr_loopback_endpoint(net, 2),
        .server = purr_loopback_address(1),
        .lead = 2,
        .events = &events,
    };
    purr_client *client = purr_client_create(&player, now);
    static purr_local local;
    purr_local_init(&local);
    PURR_REQUIRE(server && client);
    while (now < 1.0) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_client_update(client, now);
        purr_server_update(server, now);
        frame(purr_client_view(client), &local, &events);
    }
    PURR_REQUIRE(purr_client_status_of(client).state == PURR_SESSION_CONNECTED);
    const Heard *heard = &local.Heard;
    PURR_CHECK(heard->shown == lamps_kept && heard->early == 0);
    PURR_CHECK(heard->lit == 0 && heard->said == 0);
    purr_client_destroy(client);
    purr_server_destroy(server);
    purr_loopback_destroy(net);
    purr_event_log_free(&events);
    purr_local_free(&local);
}
