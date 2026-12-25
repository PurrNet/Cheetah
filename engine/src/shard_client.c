#include "purr/shard_client.h"

#include <stdlib.h>
#include <string.h>

// See purr/shard_client.h. Its clients are by shard: the first, the root's,
// as it was made, and each other as its route asks for it, with the cookie
// the root gave this machine's player, so every shard takes it as that player.
// What local handlers hear (purr_client_desc.events) is its home's: each
// client records into a log of its own, and the home's goes on to the host's.
// An area it watches adds the shards whose regions are near it, which it
// finds in the map every shard's world has (purr_shard_game.regions).

#define FOLLOWS_MOST 64u // Shards a route names that it reads

struct purr_shard_client {
    purr_shard_client_desc desc;
    purr_event_log *heard;  // The host's, or NULL
    purr_client **clients;  // By shard
    purr_event_log **logs;  // ...and what each heard, when the host hears
    uint32_t room;
    uint32_t home;
    uint32_t wanted; // The home its route last named
    uint32_t moves;
    uint32_t joins;
    uint64_t cookie;
    purr_player_id player;
    bool watching;
    purr_shard_box watch;
    purr_shard_region *regions; // The map, as the home's world last said
    uint32_t region_room;
};

static void make_room(purr_shard_client *c, const uint32_t shard)
{
    if (shard < c->room) return;
    uint32_t room = c->room ? c->room : 8u;
    while (room <= shard) room *= 2u;
    purr_client **clients = realloc(c->clients, room * sizeof *clients);
    if (!clients) purr_out_of_memory();
    c->clients = clients;
    purr_event_log **logs = realloc(c->logs, room * sizeof *logs);
    if (!logs) purr_out_of_memory();
    c->logs = logs;
    memset(c->clients + c->room, 0, (room - c->room) * sizeof *c->clients);
    memset(c->logs + c->room, 0, (room - c->room) * sizeof *c->logs);
    c->room = room;
}

// A client of `shard`, made as `d` says, hearing into a log of its own
static bool open_client(purr_shard_client *c, const uint32_t shard, purr_client_desc d, const double now)
{
    if (c->heard && !c->logs[shard]) {
        c->logs[shard] = purr_alloc_zeroed(1, sizeof *c->logs[shard]);
        c->logs[shard]->taken = c->heard->taken;
    }
    d.events = c->heard ? c->logs[shard] : NULL;
    c->clients[shard] = purr_client_create(&d, now);
    c->joins += c->clients[shard] != NULL;
    return c->clients[shard] != NULL;
}

void purr_shard_client_set_timeout(purr_shard_client *c, const uint32_t seconds)
{
    c->desc.client.timeout = seconds;
    for (uint32_t i = 0; i < c->room; i++) {
        if (c->clients[i]) purr_client_set_timeout(c->clients[i], seconds);
    }
}

purr_shard_client *purr_shard_client_create(const purr_shard_client_desc *desc, const double now)
{
    if (!desc || !desc->client.game || !desc->client.game->shards) return NULL;
    purr_shard_client *c = calloc(1, sizeof *c);
    if (!c) return NULL;
    c->desc = *desc;
    c->heard = desc->client.events;
    make_room(c, PURR_SHARD_ROOT);
    if (!open_client(c, PURR_SHARD_ROOT, desc->client, now)) {
        purr_shard_client_destroy(c);
        return NULL;
    }
    c->home = PURR_SHARD_ROOT;
    return c;
}

void purr_shard_client_destroy(purr_shard_client *c)
{
    if (!c) return;
    for (uint32_t i = 0; i < c->room; i++) {
        purr_client_destroy(c->clients[i]);
        if (c->logs[i]) purr_event_log_free(c->logs[i]);
        free(c->logs[i]);
    }
    free(c->clients);
    free(c->logs);
    free(c->regions);
    free(c);
}

static bool connected(const purr_client *client)
{
    return client && purr_client_status_of(client).state == PURR_SESSION_CONNECTED;
}

// A client of a shard its route names, as the same player
static void follow(purr_shard_client *c, const purr_shard_link link, const double now)
{
    make_room(c, link.shard);
    purr_client *client = c->clients[link.shard];
    if (client) {
        const purr_client_status status = purr_client_status_of(client);
        const bool lost = status.reason == PURR_DISCONNECT_TIMED_OUT || status.reason == PURR_DISCONNECT_SERVER_LEFT
                       || status.reason == PURR_DISCONNECT_ENDED;
        if (link.shard != c->home && status.state == PURR_SESSION_OFFLINE && lost) {
            // A needed neighbour can time out while home still works. Drop its
            // failed endpoint so reach can admit it again with the same cookie.
            // Leave it absent for this update: a session releases the previous
            // hosting admission before handing a replacement endpoint to us.
            purr_client_destroy(client);
            c->clients[link.shard] = NULL;
            if (c->logs[link.shard]) purr_event_log_clear(c->logs[link.shard]);
        }
        return;
    }
    if (!c->desc.reach) return;
    purr_client_desc d = c->desc.client;
    if (!c->desc.reach(c->desc.user, link.shard, link.match, &d.transport, &d.server)) return;
    d.cookie = c->cookie;
    (void)open_client(c, link.shard, d, now);
}

// What each shard it follows heard goes on to the host, the home's first: the
// events its code sent, each where it ran. What's available in each world
// (Shown and Hidden) is the home's alone: the frame works it out across every
// world it draws (purr_frame_shards), as an entity is in several at once.
static void pass_heard(purr_shard_client *c)
{
    if (!c->heard) return;
    // Each records once the host takes what's heard (purr_session_events), as the host's own log would
    for (uint32_t i = 0; i < c->room; i++) {
        if (c->logs[i]) c->logs[i]->taken = c->heard->taken;
    }
    if (c->logs[c->home]) purr_event_log_take(c->heard, c->logs[c->home]);
    for (uint32_t i = 0; i < c->room; i++) {
        purr_event_log *log = c->logs[i];
        if (!log || i == c->home) continue;
        uint32_t at = 0;
        for (const purr_heard *r; c->clients[i] && (r = purr_event_log_next(log, &at));) {
            if (!(r->wants & PURR_HEARD_AVAILABILITY)) purr_event_log_copy(c->heard, log, r, r->as);
        }
        purr_event_log_clear(log);
    }
}

// The shards whose regions are within the game's reach of the area it
// watches, added to `links` (`n` of them) where they aren't yet: how many
// there are then
static uint32_t add_watched(purr_shard_client *c, const void *world, purr_shard_link *links, uint32_t n)
{
    const purr_shard_game *api = c->desc.client.game->shards;
    const uint32_t count = api->regions(world, c->regions, c->region_room);
    if (count > c->region_room) {
        free(c->regions);
        c->region_room = count * 2u;
        c->regions = purr_alloc(c->region_room * sizeof *c->regions);
        (void)api->regions(world, c->regions, c->region_room);
    }
    for (uint32_t i = 0; i < count && n < FOLLOWS_MOST; i++) {
        const purr_shard_region *r = &c->regions[i];
        if (!purr_shard_box_near(&c->watch, &r->box, api->range, api->dims)) continue;
        bool named = false;
        for (uint32_t k = 0; k < n && !named; k++) named = links[k].shard == r->shard;
        if (!named) links[n++] = (purr_shard_link){r->shard, r->match};
    }
    return n;
}

// Its home's server ended under it while it follows another: a region merged
// into another ends once what it owned has gone there, which this machine's
// verified world, behind the server's by its corrections (a second, under
// visibility), may not show it yet. It plays on in the shard its route last
// named as its home, or else one it follows, or else it comes back in at the
// root, which every route reaches, and goes on from there.
static void outlive_home(purr_shard_client *c, const double now)
{
    purr_client *home = c->clients[c->home];
    if (!home || purr_client_status_of(home).state != PURR_SESSION_OFFLINE) return;
    const purr_disconnect_reason reason = purr_client_status_of(home).reason;
    if (reason != PURR_DISCONNECT_TIMED_OUT && reason != PURR_DISCONNECT_SERVER_LEFT && reason != PURR_DISCONNECT_ENDED) return;
    uint32_t next = c->wanted < c->room && c->wanted != c->home && connected(c->clients[c->wanted]) ? c->wanted : c->room;
    for (uint32_t i = 0; i < c->room && next == c->room; i++) {
        if (i != c->home && connected(c->clients[i])) next = i;
    }
    if (next == c->room && c->home != PURR_SHARD_ROOT && c->cookie) {
        follow(c, (purr_shard_link){PURR_SHARD_ROOT, 0u}, now);
        if (c->clients[PURR_SHARD_ROOT]) next = PURR_SHARD_ROOT;
    }
    if (next == c->room) return;
    pass_heard(c);
    purr_client_destroy(home);
    c->clients[c->home] = NULL;
    if (c->logs[c->home]) purr_event_log_clear(c->logs[c->home]);
    c->home = next;
    c->moves++;
}

void purr_shard_client_update(purr_shard_client *c, const double now)
{
    for (uint32_t i = 0; i < c->room; i++) {
        if (c->clients[i]) purr_client_update(c->clients[i], now);
    }
    outlive_home(c, now);
    purr_client *home = c->clients[c->home];
    if (!connected(home)) {
        pass_heard(c);
        return;
    }
    const purr_client_status status = purr_client_status_of(home);
    if (!c->cookie) {
        c->cookie = status.cookie;
        c->player = status.player;
    }
    const void *world = purr_client_verified_world(home);
    purr_shard_link links[FOLLOWS_MOST];
    uint32_t next_home = c->home;
    const uint32_t count = world ? c->desc.client.game->shards->route(world, c->player, &next_home, links, FOLLOWS_MOST) : 0u;
    uint32_t n = count < FOLLOWS_MOST ? count : FOLLOWS_MOST;
    if (c->watching && world) n = add_watched(c, world, links, n);
    for (uint32_t i = 0; i < n; i++) follow(c, links[i], now);
    pass_heard(c); // What the home heard up to now is the old home's
    if (!count) return; // No route for it yet: what it has, it keeps
    c->wanted = next_home;
    // Its home moves once it plays in the next one: then local code sees that one
    if (next_home != c->home && next_home < c->room && connected(c->clients[next_home])) {
        c->home = next_home;
        c->moves++;
    }
    // What each corrects of its views is its own entities' alone, but the home's
    for (uint32_t i = 0; i < c->room; i++) purr_client_set_beside(c->clients[i], i != c->home);
    // What neither its route nor the area it watches names goes, but its home
    for (uint32_t i = 0; i < c->room; i++) {
        if (!c->clients[i] || i == c->home) continue;
        bool named = false;
        for (uint32_t k = 0; k < n && !named; k++) named = links[k].shard == i;
        if (named) continue;
        purr_client_destroy(c->clients[i]);
        c->clients[i] = NULL;
        if (c->logs[i]) purr_event_log_clear(c->logs[i]);
    }
}

void purr_shard_client_rebuilt(purr_shard_client *c, const purr_game *game)
{
    c->desc.client.game = game;
}

uint32_t purr_shard_client_room(const purr_shard_client *c)
{
    return c->room;
}

purr_client *purr_shard_client_home(const purr_shard_client *c)
{
    return c->clients[c->home];
}

uint32_t purr_shard_client_home_shard(const purr_shard_client *c)
{
    return c->home;
}

purr_client *purr_shard_client_session(const purr_shard_client *c, const uint32_t shard)
{
    return shard < c->room ? c->clients[shard] : NULL;
}

uint32_t purr_shard_client_moves(const purr_shard_client *c)
{
    return c->moves;
}

uint32_t purr_shard_client_joins(const purr_shard_client *c)
{
    return c->joins;
}

void purr_shard_client_watch(purr_shard_client *c, const purr_shard_box *area)
{
    c->watching = area != NULL;
    if (area) c->watch = *area;
}

uint32_t purr_shard_client_views(const purr_shard_client *c, purr_view_worlds *out, uint32_t *shards, const uint32_t capacity)
{
    uint32_t n = 0;
    for (uint32_t i = 0; i < c->room; i++) {
        if (i == c->home || !connected(c->clients[i])) continue;
        const purr_view_worlds view = purr_client_view(c->clients[i]);
        if (!view.current) continue;
        if (n < capacity) {
            out[n] = view;
            shards[n] = i;
        }
        n++;
    }
    return n;
}

void purr_shard_client_mark_presented(purr_shard_client *c)
{
    for (uint32_t i = 0; i < c->room; i++) {
        if (i != c->home && connected(c->clients[i])) purr_client_mark_presented(c->clients[i]);
    }
}
