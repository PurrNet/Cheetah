// Several players of one game in one program, each as a host runs it: a
// local state, a session, and what the session asks of the game's own
// network (purr/network.h), through the functions the standard host uses
// (purr/host.h). Nothing here knows which network the game registered: its
// Purr asks Session.Open() and Session.Join(text), and this serves them as a
// host does.
//
// Include after the game's generated header. A game without rooms here: with
// no network registered, an Open or a Join does nothing.
#pragma once

#include <stdio.h>
#include <string.h>

#include "purr/network.h"
#include "purr/session.h"

#define PLAYER_TICKS 64u // Verified ticks whose hashes a player keeps

typedef struct player {
    const char *name;
    purr_local local;
    purr_views views;
    purr_devices devices;
    purr_session *session;
    purr_network_match network;
    purr_start start;
    purr_session_status status;
    char room[PURR_NETWORK_ADDRESS_BYTES]; // Session.room, as the game was last told
    int connected;                         // Connected and Disconnected events so far
    int disconnected;
    uint32_t reason;                       // ...and the last one's reason
    uint32_t ticks[PLAYER_TICKS];          // The last verified ticks, and its world's hash after each
    uint64_t hashes[PLAYER_TICKS];
    // Before anything of this player runs: for a game whose C keeps who's
    // playing, where one program is one player (NULL for none)
    void (*enter)(struct player *p);
} player;

static void player_sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
#ifdef PURR_HAS_INPUT
    player *p = user;
    *(purr_input *)input = purr_input_sample(&p->devices, &p->local);
#else
    (void)user;
    (void)input;
#endif
}

// A player as its program starts: in no match where Main is local, and else
// in one of its own.
static void player_init(player *p, const char *name)
{
    p->name = name;
    if (p->enter) p->enter(p);
    purr_local_init(&p->local);
    p->session = purr_session_create(&(purr_session_desc){
        .game = &purr_game_api, .tick_rate = 60, .sample = player_sample, .user = p});
#ifndef PURR_MAIN_IS_LOCAL
    purr_session_start(p->session, NULL, 0.0); // Main is the match's: one of this machine's own, from the start
#endif
}

static void player_free(player *p)
{
    if (p->enter) p->enter(p);
    purr_session_destroy(p->session);
    p->session = NULL;
    purr_network_match_leave(&p->network);
    purr_local_free(&p->local);
}

// What local code asked of the session, as purr_run_request serves it.
static void player_request(player *p, const purr_session_request *request, const double now)
{
    purr_session *s = p->session;
    const purr_network *own = purr_network_get();
    purr_transport network;
    purr_address server;
    switch (request->kind) {
    case PURR_REQUEST_START:
        purr_network_match_leave(&p->network);
        purr_session_start(s, &p->start, now);
        break;
    case PURR_REQUEST_OPEN:
        if (!purr_session_status_of(s).server || purr_session_open(s, (purr_transport){0})) break;
        if (own && purr_network_match_host(&p->network, own, &network)) purr_session_open(s, network);
        break;
    case PURR_REQUEST_CLOSE:
        purr_session_close(s);
        break;
    case PURR_REQUEST_JOIN:
        purr_network_match_leave(&p->network);
        if (!own || !purr_network_match_join(&p->network, own, request->text, &network, &server)) {
            purr_session_leave(s);
            purr_session_fail(s, PURR_DISCONNECT_FAILED);
            break;
        }
        purr_session_join(s, network, server, now);
        break;
    case PURR_REQUEST_LEAVE:
        purr_session_leave(s);
        purr_network_match_leave(&p->network);
        break;
    case PURR_REQUEST_END:
        if (!purr_session_status_of(s).server) break;
        purr_session_end(s);
        purr_network_match_leave(&p->network);
        break;
    default:
        break;
    }
}

// One frame of a player's program, as purr_run_frame goes: the network's
// callbacks, the session, what it has to say, the views and the tasks, and
// what they asked of the session.
static void player_frame(player *p, const double now, const float seconds)
{
    if (p->enter) p->enter(p);
    purr_session *s = p->session;
    purr_local_frame_time(&p->local, seconds);
#ifdef PURR_HAS_VIEW_CORRECTIONS
    purr_local_age_views(&p->local, seconds, 0.075f);
#endif
    purr_event_log *heard = purr_session_events(s);
    purr_network_match_update(&p->network, purr_network_get());
    purr_session_update(s, now);
    purr_network_match_after(&p->network, s, now);
    purr_session_event event;
    while (purr_session_next_event(s, &event)) {
        if (event.kind == PURR_SESSION_REPLACED_EVENT) {
            purr_local_match_over(&p->local);
        } else if (event.kind == PURR_SESSION_CONNECTED_EVENT) {
            p->connected++;
            purr_local_connected(&p->local);
        } else {
            p->disconnected++;
            p->reason = event.reason;
            purr_local_disconnected(&p->local, event.reason, event.message);
        }
    }
    p->status = purr_session_status_of(s);
    p->room[0] = '\0';
    if (p->status.open || !p->status.server) purr_network_match_address(&p->network, p->room);
    purr_local_set_session(&p->local, p->status.client.state, p->status.client.player, p->status.client.ping_ms,
                           p->status.server, p->status.open, p->room);
    const purr_view_worlds view = purr_session_view(s);
    if (view.verified && p->status.client.state == PURR_SESSION_CONNECTED) {
        const uint32_t slot = view.verified_tick % PLAYER_TICKS;
        p->ticks[slot] = view.verified_tick;
        p->hashes[slot] = purr_world_hash(view.verified);
    }
    purr_touches_poll(&p->devices.touchscreen);
    purr_pointer_poll(&p->devices, true);
    purr_views_begin(&p->views, &p->devices);
    purr_local_events(&p->local, heard);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha,
               &p->local, &p->views);
    purr_session_mark_presented(s);
    if (p->status.client.state != PURR_SESSION_CONNECTED) purr_devices_consume(&p->devices);
    purr_session_request request = {0};
    while (purr_local_take_request(&p->local, &request, &p->start)) player_request(p, &request, now);
}

static bool player_in(const player *p)
{
    return p->status.client.state == PURR_SESSION_CONNECTED;
}

// The verified tick both players have a hash of, the newest, and whether
// their worlds were the same after it: 0 with no tick in common.
static uint32_t players_agree(const player *a, const player *b, bool *same)
{
    uint32_t newest = 0;
    for (uint32_t i = 0; i < PLAYER_TICKS; i++) {
        const uint32_t tick = a->ticks[i];
        if (!tick || tick <= newest || b->ticks[tick % PLAYER_TICKS] != tick) continue;
        newest = tick;
        *same = a->hashes[i] == b->hashes[tick % PLAYER_TICKS];
    }
    return newest;
}

static const char *player_text(player *p, const purr_text text, char *out, const size_t room)
{
    const purr_str read = purr_text_read(&p->local.heap, text);
    const size_t bytes = (size_t)read.bytes < room - 1 ? (size_t)read.bytes : room - 1;
    memcpy(out, read.ptr, bytes);
    out[bytes] = 0;
    return out;
}

static void player_set_text(player *p, purr_text *field, const char *value)
{
    purr_text_use(NULL, &p->local.heap);
    purr_text_set(field, purr_str_from_cstr(value), PURR_IN_LOCAL);
}
