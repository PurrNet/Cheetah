#include "game.h"
#include "purr_test.h"

#include <stdio.h>

// A match that hides state, played by a host and a guest over a loopback.
// The host's player reads the server's world (mirror_tick in
// engine/src/session.c) and sees the whole match, so a piece goes from it only
// as the match destroys it: its local handlers hear Destroyed, never Hidden.
// The guest hears Destroyed for what it saw destroyed and Hidden for what was
// hidden from it, a piece hidden and destroyed in one tick included, as it
// couldn't see it at its destruction; but for one its own run of the tick
// destroyed (kind 5), which its predicted handlers hear as it ran it. Forgotten
// comes once on each machine for each piece that leaves it. The host hears the
// hidden clock's changes, the guest none.
//
// Kind 5's counts pin one choice of two: a guest's predicted handlers hear
// the Destroyed its own run made, its verified ones Hidden. The checks
// that rest on it are marked below.

// The ticks the pieces come, are hidden and go at, as the game has them
enum { SPAWN = 120, HIDE = 180, GO = 240 };

static purr_views views;

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)user;
    (void)tick;
    (void)input;
}

static void frame(purr_session *s, purr_local *local, const bool server, const bool takes)
{
    // Who this machine's player is, for `with ownership`, as purr/run.h tells local code
    const purr_session_status status = purr_session_status_of(s);
    purr_local_set_session(local, status.client.state, status.client.player, 0, server, server, "");
    if (takes) purr_local_events(local, purr_session_events(s));
    const purr_view_worlds view = purr_session_view(s);
    if (!view.current) return;
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha, local,
               &views);
}

typedef struct heard_by {
    Heard host;
    Heard guest;
    Heard host_before; // ...just before the pieces go, after two were hidden
    Heard guest_before;
    int ticks; // The match's, each one a change of its clock
} heard_by;

// `late`: the host takes what its handlers hear only from tick 60, after the first preparation
static heard_by play(const purr_net_conditions conditions, const bool late)
{
    heard_by h = {0};
    static purr_local host, guest;
    purr_local_init(&host);
    purr_local_init(&guest);
    purr_loopback *net = purr_loopback_create(3);
    purr_loopback_set_conditions(net, conditions);
    purr_session *s = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
    purr_session *other = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample});
    double t = 0.0;
    if (!late) purr_session_events(s); // Before their first ticks, so they record from there
    purr_session_events(other);
    purr_session_start(s, NULL, t);
    PURR_CHECK(purr_session_open(s, purr_loopback_endpoint(net, 1)));
    purr_session_join(other, purr_loopback_endpoint(net, 2), purr_loopback_address(1), t);
    bool before = false;
    for (int n = 0; n < 2000; n++) {
        // Frames a little apart, so some updates run no tick and some two
        t += n % 3 == 0 ? 0.6 / 60.0 : 1.2 / 60.0;
        purr_loopback_set_time(net, t);
        purr_session_update(s, t);
        purr_session_update(other, t);
        const purr_world *server = purr_session_server_world(s);
        frame(s, &host, true, !late || server->Time.tick >= 60);
        frame(other, &guest, false, true);
        if (n == 0) {
            PURR_CHECK(server->Time.tick < SPAWN);
        }
        // Both have heard the hiding by now, and nothing has gone yet
        if (!before && server->Time.tick >= (HIDE + GO) / 2) {
            before = true;
            h.host_before = host.Heard;
            h.guest_before = guest.Heard;
        }
        if (server->Time.tick >= GO + 90) break;
    }
    PURR_CHECK(before);
    PURR_CHECK(((const purr_world *)purr_session_server_world(s))->Time.tick >= GO + 90);
    const purr_session_status mine = purr_session_status_of(s), theirs = purr_session_status_of(other);
    PURR_CHECK(mine.client.state == PURR_SESSION_CONNECTED && theirs.client.state == PURR_SESSION_CONNECTED);
    // The guest takes the server's prepared world once, for the preparation in play,
    // and kept up through it: asking for that world after ticks it had heard of left it waiting for
    // good at the preparation's tick
    PURR_CHECK(mine.client.resyncs == 0 && mine.client.world_resends == 0 && theirs.client.resyncs == 0 && theirs.client.world_resends == 1);
    PURR_CHECK(theirs.client.verified_tick + 30u >= mine.client.verified_tick);
    // Pieces 1 and 3 are PlayerID(0)'s, 5 PlayerID(1)'s
    PURR_CHECK(purr_player_equal(mine.client.player, purr_player_from_index(0)));
    PURR_CHECK(purr_player_equal(theirs.client.player, purr_player_from_index(1)));
    h.host = host.Heard;
    h.guest = guest.Heard;
    h.ticks = ((const purr_world *)purr_session_server_world(s))->Time.tick;
    purr_session_destroy(other);
    purr_session_destroy(s);
    purr_loopback_destroy(net);
    purr_local_free(&guest);
    purr_local_free(&host);
    return h;
}

static void print(const char *who, const Heard *h)
{
    printf("%s: spawned %d/%d shown %d/%d hidden %d/%d destroyed %d/%d forgotten %d changes %d/%d\n", who, h->spawned,
           h->sureSpawned, h->shown, h->sureShown, h->hidden, h->sureHidden, h->destroyed, h->sureDestroyed, h->forgotten,
           h->changes, h->sureChanges);
    printf("    mine destroyed %d, rows %d in %d, mark shown %d hidden %d/%d, prepared %d/%d shown %d\n", h->destroyedMine,
           h->destroyedRows, h->destructions, h->markShown, h->markHidden, h->sureMarkHidden, h->prepared, h->surePrepared,
           h->preparedShown);
}

static void check(const heard_by *h)
{
    print("host before", &h->host_before);
    print("guest before", &h->guest_before);
    print("host", &h->host);
    print("guest", &h->guest);
    // Every piece was spawned, and shown, on both machines, predicted and verified
    PURR_CHECK(h->host.spawned == 111111 && h->host.sureSpawned == 111111);
    PURR_CHECK(h->guest.spawned == 111111 && h->guest.sureSpawned == 111111);
    PURR_CHECK(h->host.shown == 111111 && h->host.sureShown == 111111);
    PURR_CHECK(h->guest.shown == 111111 && h->guest.sureShown == 111111);
    // Hiding 2 and 4 told the guest and not the host, which sees the whole match
    PURR_CHECK(h->host_before.hidden == 0 && h->host_before.sureHidden == 0 && h->host_before.forgotten == 0);
    PURR_CHECK(h->guest_before.hidden == 1010 && h->guest_before.sureHidden == 1010 && h->guest_before.forgotten == 1010);
    PURR_CHECK(h->host_before.destroyed == 0 && h->guest_before.destroyed == 0);
    // ...and 6's Mark going was Hidden for Mark's handlers alone, on both: the host's one Hidden
    PURR_CHECK(h->host_before.markShown == 1 && h->host_before.markHidden == 1 && h->host_before.sureMarkHidden == 1);
    PURR_CHECK(h->guest_before.markShown == 1 && h->guest_before.markHidden == 1 && h->guest_before.sureMarkHidden == 1);
    PURR_CHECK(h->host.markHidden == 1 && h->host.sureMarkHidden == 1 && h->guest.markHidden == 1 && h->guest.sureMarkHidden == 1);
    // The host hears 1, 2, 3 and 5 destroyed, and none of them hidden
    PURR_CHECK(h->host.destroyed == 10111 && h->host.sureDestroyed == 10111);
    PURR_CHECK(h->host.hidden == 0 && h->host.sureHidden == 0);
    PURR_CHECK(h->host.forgotten == 10111);
    // ...1 and 3 its player's (`with ownership`, its owner unscrubbed), and each Destroyed's query has what's left
    // after the tick, 4 and 6
    PURR_CHECK(h->host.destroyedMine == 101);
    PURR_CHECK(h->host.destructions == 4 && h->host.destroyedRows == 4 * 101000);
    // The guest hears 1 destroyed, as it saw it go, and 3 hidden, as it went from its sight with its group:
    // nothing of 2's destruction, which it couldn't see
    PURR_CHECK(h->guest.destroyed % 10000 == 1 && h->guest.sureDestroyed == 1);
    PURR_CHECK(h->guest.hidden % 10000 == 1110 && h->guest.sureHidden % 10000 == 1110);
    PURR_CHECK(h->guest.forgotten == 11111);
    // Kind 5: destroyed as its own tick ran it, its player's, and hidden as the server
    // confirmed it
    PURR_CHECK(h->guest.destroyed / 10000 == 1 && h->guest.sureDestroyed / 10000 == 0);
    PURR_CHECK(h->guest.hidden / 10000 == 0 && h->guest.sureHidden / 10000 == 1);
    PURR_CHECK(h->guest.destroyedMine == 10000 && h->guest.destructions == 2);
    // Each tick the clock counted, heard once by the host from its first, and never by the guest
    PURR_CHECK(h->host.changes == h->ticks && h->host.sureChanges == h->ticks);
    PURR_CHECK(h->guest.changes == 0 && h->guest.sureChanges == 0);
    // What both preparations spawned: EarlySpawned once on the host, predicted and verified, and Shown on both
    PURR_CHECK(h->host.prepared == 11 && h->host.surePrepared == 11);
    PURR_CHECK(h->host.preparedShown == 11 && h->guest.preparedShown == 11);
}

PURR_TEST(visibility_host_hears_destruction_and_a_guest_what_it_saw)
{
    const heard_by h = play((purr_net_conditions){.latency = 0.02, .jitter = 0.005}, false);
    check(&h);
}

// The same over a lossy network: what's heard doesn't depend on when the guest's repairs come
PURR_TEST(visibility_host_hears_destruction_and_a_guest_what_it_saw_over_loss)
{
    const heard_by h = play((purr_net_conditions){.latency = 0.03, .jitter = 0.01, .loss = 0.05}, false);
    check(&h);
}

// A host that takes what its handlers hear only from tick 60 hears nothing of the first preparation, which went
// before: what it sent isn't kept for it (tick_begin in engine/src/session.c), and its entity comes as Shown alone.
// The one in play comes as EarlySpawned
PURR_TEST(visibility_host_hears_what_a_preparation_sent_once_it_takes_it)
{
    const heard_by h = play((purr_net_conditions){.latency = 0.02, .jitter = 0.005}, true);
    print("host", &h.host);
    PURR_CHECK(h.host.prepared == 10 && h.host.surePrepared == 10 && h.host.preparedShown == 11);
    PURR_CHECK(h.host.destroyed == 10111 && h.host.hidden == 0);
}
