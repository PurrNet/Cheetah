#include "game.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// e2e/events_catching_up.purr: two players on a server, the first pressing something else every few ticks, which the
// second's machine guesses wrong. That one stands still, or its network carries nothing or next to nothing, for up to
// 3.5 seconds at a time. So it has seconds of confirmed ticks to run while it predicts, and predicts far past a tick that
// hasn't come whole: its handlers hear each event once and in order all the same.

static purr_loopback *net;
static double now;
static uint32_t rolled;

typedef struct machine {
    purr_session *session;
    purr_local local;
    purr_views views;
    purr_devices devices;
    purr_transport link;
    uint32_t cut; // Of a hundred datagrams, how many its network loses beside the others
} machine;

static machine machines[2];

static uint32_t roll(const uint32_t below)
{
    rolled = rolled * 1664525u + 1013904223u;
    return (rolled >> 8) % below;
}

static void sample(void *user, const uint32_t tick, void *input)
{
    *(Controls *)input = (Controls){.push = user == &machines[0] ? (int)(tick / 7u % 5u) : 0};
}

static void send_cut(void *self, const purr_address to, const void *data, const uint32_t size)
{
    const machine *m = self;
    if (!m->cut || roll(100u) >= m->cut) m->link.send(m->link.self, to, data, size);
}

static uint32_t receive_cut(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    const machine *m = self;
    for (uint32_t size; (size = m->link.receive(m->link.self, from, data, capacity)) != 0u;) {
        if (!m->cut || roll(100u) >= m->cut) return size;
    }
    return 0;
}

static void close_cut(void *self) { machine *m = self; if (m->link.close) m->link.close(m->link.self); }

static void frame(machine *m)
{
    purr_session_events(m->session);
    purr_session_update(m->session, now);
    const purr_view_worlds view = purr_session_view(m->session);
    purr_local_events(&m->local, purr_session_events(m->session));
    purr_views_begin(&m->views, &m->devices);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha,
               &m->local, &m->views);
}

static void run(purr_server *server, const double seconds, const bool still)
{
    for (const double until = now + seconds; now < until;) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        purr_server_update(server, now);
        frame(&machines[0]);
        if (!still) frame(&machines[1]);
    }
}

// `last`: how many of them the match had sent before this machine was this far
static bool all_heard(const Count c, const int last) { return c.first > 0 && c.wrong == 0 && c.last >= last; }

// The match goes back to where its scene wasn't made yet, and the other player's machine had made that scene for the
// very same tick: it makes it again, and what it sent the first time is gone with the world it was in
PURR_TEST(events_of_a_scene_made_again_for_the_same_tick_are_heard_once)
{
    for (uint32_t back = 0; back < 2u; back++) {
        now = 0.0;
        memset(machines, 0, sizeof machines);
        net = purr_loopback_create(5u);
        for (uint32_t i = 0; i < 2u; i++) {
            machine *m = &machines[i];
            purr_local_init(&m->local);
            m->session = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .user = m});
            m->link = purr_loopback_endpoint(net, i + 1u);
            purr_session_events(m->session);
            const purr_transport link = {.self = m, .send = send_cut, .receive = receive_cut, .close = close_cut};
            if (i == 0u) {
                purr_session_start(m->session, NULL, now);
                purr_session_open(m->session, link);
            } else purr_session_join(m->session, link, purr_loopback_address(1), now);
        }
        uint32_t went_back = 0;
        for (int frames = 0; frames < 600; frames++) {
            now += 1.0 / 60.0;
            purr_loopback_set_time(net, now);
            frame(&machines[0]);
            purr_world then = {0};
            const purr_world *at = purr_server_world(purr_session_server(machines[0].session));
            const bool unmade = frames > 120 && purr_game_api.prepare_pending(at);
            if (unmade) purr_world_copy(&then, at);
            frame(&machines[1]);
            const purr_world *other = purr_session_view(machines[1].session).verified;
            if (back && unmade && other && other->Time.tick == then.Time.tick && !purr_game_api.prepare_pending(other)) {
                PURR_REQUIRE(purr_session_rewind(machines[0].session, &then));
                went_back++;
            }
            purr_world_free(&then);
        }
        PURR_CHECK(back ? went_back > 3u : went_back == 0u);
        const Match sent = ((const purr_world *)purr_server_world(purr_session_server(machines[0].session)))->Match;
        for (uint32_t i = 0; i < 2u; i++) {
            const Ears *e = &machines[i].local.Ears;
            const bool heard = all_heard(e->sure, sent.beats - 30) && all_heard(e->sureGuests, sent.guests - 1);
            PURR_CHECK(heard);
            if (heard) continue;
            printf("went back %u times, machine %u: of %d beats %d..%d (%d not the next one) confirmed; of %d guests %d..%d (%d)\n",
                   went_back, i, sent.beats, e->sure.first, e->sure.last, e->sure.wrong, sent.guests, e->sureGuests.first,
                   e->sureGuests.last, e->sureGuests.wrong);
        }
        for (uint32_t i = 2; i-- > 0;) {
            purr_session_destroy(machines[i].session);
            purr_local_free(&machines[i].local);
        }
        purr_loopback_destroy(net);
    }
}

PURR_TEST(events_catching_up_are_each_heard_once)
{
    for (uint32_t seed = 1; seed <= 12u; seed++) {
        rolled = seed * 7919u;
        now = 0.0;
        memset(machines, 0, sizeof machines);
        net = purr_loopback_create(seed);
        purr_loopback_set_conditions(net, (purr_net_conditions){.latency = roll(80u) / 1000.0, .jitter = roll(30u) / 1000.0, .loss = roll(8u) / 100.0});
        purr_server *server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .timeout = 20u,
                                                                     .transports = {purr_loopback_endpoint(net, 1)}}, now);
        for (uint32_t i = 0; i < 2u; i++) {
            machine *m = &machines[i];
            purr_local_init(&m->local);
            m->session = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample, .user = m, .timeout = 20u});
            m->link = purr_loopback_endpoint(net, i + 2u);
            purr_session_events(m->session);
            purr_session_join(m->session, (purr_transport){.self = m, .send = send_cut, .receive = receive_cut, .close = close_cut},
                              purr_loopback_address(1), now);
        }
        run(server, 2.0, false);
        for (int k = 0; k < 6; k++) {
            machines[1].cut = (uint32_t[]){0u, 100u, 80u}[roll(3u)];
            run(server, roll(350u) / 100.0, !machines[1].cut);
            machines[1].cut = 0u;
            run(server, 1.0 + roll(200u) / 100.0, false);
        }
        const Match sent = ((const purr_world *)purr_server_world(server))->Match;
        run(server, 3.0, false);
        for (uint32_t i = 0; i < 2u; i++) {
            const Ears *e = &machines[i].local.Ears;
            const purr_client_status status = purr_session_status_of(machines[i].session).client;
            const bool heard = all_heard(e->guessed, sent.beats) && all_heard(e->sure, sent.beats)
                && all_heard(e->guessedGuests, sent.guests) && all_heard(e->sureGuests, sent.guests);
            PURR_CHECK(heard && status.world_resends == 0u && status.resyncs == 0u);
            PURR_CHECK(i == 0u || status.again_ticks > 50u);
            if (heard) continue;
            printf("seed %u, machine %u: of %d beats %d..%d (%d not the next one) predicted, %d..%d (%d) confirmed; of %d guests %d..%d (%d), %d..%d (%d)\n",
                   seed, i, sent.beats, e->guessed.first, e->guessed.last, e->guessed.wrong, e->sure.first, e->sure.last, e->sure.wrong,
                   sent.guests, e->guessedGuests.first, e->guessedGuests.last, e->guessedGuests.wrong, e->sureGuests.first,
                   e->sureGuests.last, e->sureGuests.wrong);
        }
        for (uint32_t i = 2; i-- > 0;) {
            purr_session_destroy(machines[i].session);
            purr_local_free(&machines[i].local);
        }
        purr_server_destroy(server);
        purr_loopback_destroy(net);
    }
}
