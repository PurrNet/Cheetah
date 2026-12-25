#include "game.h"
#include "purr_test.h"

// A match whose players see only part of it (Visibility), played on the
// server's machine: the host's player has no world of its own, it shares the
// server's after each tick (mirror_tick in engine/src/session.c). So the
// match is ticked once there, the host sees all of it, as its server does,
// and its local handlers hear everything the match sends, at once verified.
// Another machine's player still sees only its part.

static purr_views views;
static int ticks;

static void counted_tick(void *w, const purr_jobs *jobs)
{
    ticks++;
    purr_game_api.tick(w, jobs);
}

static void counted_tick_events(void *w, const purr_jobs *jobs, purr_event_log *events)
{
    ticks++;
    purr_game_api.tick_events(w, jobs, events);
}

static void counted_tick_client_events(void *w, const purr_jobs *jobs, purr_event_log *logs, purr_event_log *all)
{
    ticks++;
    purr_game_api.tick_client_events(w, jobs, logs, all);
}

// Back and forth, past the walkers, which come into sight and go out of it
static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    *(Controls *)input = (Controls){.move = {(tick / 90u) % 2u ? -1.0f : 1.0f, 0.0f}};
}

static uint32_t walkers(const purr_world *w)
{
    uint32_t count = 0;
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        count += purr_entity_alive(&w->entities, e) && purr_has_Walker(w, e);
    }
    return count;
}

typedef struct played {
    int confirmed;      // Ticks the host's player confirmed
    int ticks;          // ...and ticks run on the host's machine
    bool alike;         // Every frame, the host's world the server's
    uint32_t fewest;    // Walkers the guest saw, at the fewest and the most
    uint32_t most;
    uint32_t everywhere; // ...and the server has
    uint32_t spawned;   // Walkers the match ever had
    uint32_t tick;      // Where the match got to
    Heard heard;        // What the host's local handlers heard
} played;

static played play(const purr_game *game, const bool guest)
{
    played p = {.alike = true, .fewest = UINT32_MAX};
    static purr_local own;
    purr_local_init(&own);
    purr_loopback *net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.005, .loss = 0.03});
    purr_session *s = purr_session_create(&(purr_session_desc){.game = game, .tick_rate = 60, .sample = sample});
    purr_session *other = guest ? purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample}) : NULL;
    double t = 0.0;
    purr_session_events(s); // Before its first tick, so it records from there
    purr_session_start(s, NULL, t);
    if (other) {
        PURR_CHECK(purr_session_open(s, purr_loopback_endpoint(net, 1)));
        purr_session_join(other, purr_loopback_endpoint(net, 2), purr_loopback_address(1), t);
    }
    for (int frame = 0; frame < 60; frame++) {
        t += 1.0 / 60.0;
        purr_loopback_set_time(net, t);
        purr_session_update(s, t);
        if (other) purr_session_update(other, t);
        purr_local_events(&own, purr_session_events(s));
        const purr_view_worlds view = purr_session_view(s);
        if (!view.current) continue;
        // Drawn from the first, so every walker it ever had was shown
        purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &own, &views);
    }
    const purr_session_status before = purr_session_status_of(s);
    PURR_CHECK(before.client.state == PURR_SESSION_CONNECTED);
    if (other) PURR_CHECK(purr_session_status_of(other).client.state == PURR_SESSION_CONNECTED);
    ticks = 0;
    for (int frame = 0; frame < 360; frame++) {
        // Frames a little apart, so some updates run no tick and some two
        t += frame % 3 == 0 ? 0.6 / 60.0 : 1.2 / 60.0;
        purr_loopback_set_time(net, t);
        purr_session_update(s, t);
        const purr_view_worlds view = purr_session_view(s);
        purr_local_events(&own, purr_session_events(s));
        purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, &own, &views);
        const purr_world *mine = purr_session_world(s), *server = purr_session_server_world(s);
        p.alike &= purr_world_hash(mine) == purr_world_hash(server) && walkers(mine) == walkers(server);
        p.everywhere = walkers(server);
        if (!other) continue;
        purr_session_update(other, t); // Its ticks aren't counted: it runs the game as generated
        const purr_world *seen = purr_session_world(other);
        const uint32_t n = seen ? walkers(seen) : 0u;
        if (n < p.fewest) p.fewest = n;
        if (n > p.most) p.most = n;
    }
    const purr_session_status after = purr_session_status_of(s);
    PURR_CHECK(after.client.state == PURR_SESSION_CONNECTED && after.client.resyncs == 0 && after.client.world_resends == 0);
    if (other) PURR_CHECK(purr_session_status_of(other).client.state == PURR_SESSION_CONNECTED);
    p.confirmed = (int)(after.client.verified_tick - before.client.verified_tick);
    p.ticks = ticks;
    const purr_world *server = purr_session_server_world(s);
    p.tick = server->Time.tick;
    p.spawned = (uint32_t)server->Walkers.next;
    p.heard = own.Heard;
    purr_session_destroy(other);
    purr_session_destroy(s);
    purr_loopback_destroy(net);
    purr_local_free(&own);
    return p;
}

// The game, its ticks counted: it has visibility, and local handlers
static purr_game counted(void)
{
    purr_game g = purr_game_api;
    g.tick = counted_tick;
    g.tick_events = counted_tick_events;
    g.tick_client_events = counted_tick_client_events;
    return g;
}

// Played alone: each tick runs once, on the server, the host sees every
// walker, and hears every Rang and every walker shown, as it happens and as verified
PURR_TEST(net_alone_seen_ticks_once)
{
    PURR_REQUIRE(purr_game_api.client_state && purr_game_api.tick_client_events && purr_game_api.hears_match_events);
    const purr_game game = counted();
    const played p = play(&game, false);
    PURR_CHECK(p.confirmed >= 350);
    PURR_CHECK(p.ticks == p.confirmed);
    PURR_CHECK(p.alike && p.everywhere == 8);
    PURR_CHECK(p.heard.rang == (int)(p.tick + 29u) / 30 && p.heard.sureRang == p.heard.rang);
    PURR_CHECK(p.heard.shown == (int)p.spawned && p.heard.sureShown == p.heard.shown);
}

// With another machine's player in: still once on the host's machine, which
// sees the whole match, while the guest sees only the walkers near it
PURR_TEST(net_alone_seen_with_a_guest_ticks_once_on_the_host)
{
    const purr_game game = counted();
    const played p = play(&game, true);
    PURR_CHECK(p.confirmed >= 350);
    PURR_CHECK(p.ticks == p.confirmed);
    PURR_CHECK(p.alike && p.everywhere == 8);
    PURR_CHECK(p.most < p.everywhere && p.fewest < p.most);
    PURR_CHECK(p.heard.rang == (int)(p.tick + 29u) / 30 && p.heard.sureRang == p.heard.rang);
    PURR_CHECK(p.heard.shown == (int)p.spawned && p.heard.sureShown == p.heard.shown);
}
