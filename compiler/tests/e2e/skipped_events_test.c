#include "game.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// e2e/skipped_events.purr: a machine that stood still or had no network for longer than the server keeps ticks goes on
// from the match's world. Its handlers that wait for confirmation hear what the ticks between sent, each once and in
// order, as they do on a machine that never fell behind: machine 0, whose network is as good as any. What's left out as
// it's too much is the oldest, and counted.
//
// SKIPPED_HIDDEN: the game hides some guests from the third player, so each is sent events of its own.

#define MACHINES 4u

typedef struct machine {
    purr_session *session;
    purr_local local;
    purr_views views;
    purr_devices devices;
    purr_transport link;
    bool cut, still, lacks; // No network; no frames; nothing here waits for confirmation
    bool swaps;             // What it sends in one frame comes the other way round
    uint32_t held;
    struct { purr_address to; uint32_t size; uint8_t data[1500]; } sent[4];
    int loud;
    uint32_t missed;
} machine;

// Where the game hides things, a player's machine can't make a scene ready itself: it's sent the world again each time
#ifdef SKIPPED_HIDDEN
enum { HIDDEN = 1 };
#else
enum { HIDDEN = 0 };
#endif

static machine machines[MACHINES];
static purr_loopback *net;
static purr_server *server; // NULL where machine 0 runs the match
static double now;
static uint32_t rolled;

static uint32_t roll(const uint32_t below)
{
    rolled = rolled * 1664525u + 1013904223u;
    return (rolled >> 8) % below;
}

static void sample(void *user, const uint32_t tick, void *input)
{
    (void)tick;
    *(Controls *)input = (Controls){.loud = ((const machine *)user)->loud};
}

static void send_cut(void *self, const purr_address to, const void *data, const uint32_t size)
{
    machine *m = self;
    if (m->cut) return;
    if (!m->swaps || m->held == sizeof m->sent / sizeof *m->sent || size > sizeof m->sent->data) {
        m->link.send(m->link.self, to, data, size);
        return;
    }
    m->sent[m->held].to = to;
    m->sent[m->held].size = size;
    memcpy(m->sent[m->held++].data, data, size);
}

static uint32_t receive_cut(void *self, purr_address *from, void *data, const uint32_t capacity)
{
    const machine *m = self;
    for (uint32_t size; (size = m->link.receive(m->link.self, from, data, capacity)) != 0u;) {
        if (!m->cut) return size;
    }
    return 0;
}

static void close_cut(void *self) { machine *m = self; if (m->link.close) m->link.close(m->link.self); }

static machine *come(const uint32_t index, const uint32_t timeout)
{
    machine *m = &machines[index];
    purr_local_init(&m->local);
    m->session = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .sample = sample, .user = m, .timeout = timeout});
    m->link = purr_loopback_endpoint(net, index + 2u);
    const purr_transport link = {.self = m, .send = send_cut, .receive = receive_cut, .close = close_cut};
    purr_session_events(m->session);
    purr_session_join(m->session, link, purr_loopback_address(1), now);
    return m;
}

// The match's latest beat
static int match_beat(void)
{
    const purr_world *w = purr_server_world(server ? server : purr_session_server(machines[0].session));
    return w->Match.beats;
}

static void frame(machine *m)
{
    purr_session_events(m->session);
    purr_session_hears_verified(m->session, !m->lacks);
    purr_session_update(m->session, now);
    while (m->held) {
        m->held--;
        m->link.send(m->link.self, m->sent[m->held].to, m->sent[m->held].data, m->sent[m->held].size);
    }
    m->missed += purr_session_missed_events(m->session);
    const purr_view_worlds view = purr_session_view(m->session);
    purr_local_events(&m->local, purr_session_events(m->session));
    purr_views_begin(&m->views, &m->devices);
    purr_frame(view.current, view.previous, view.alpha, view.verified, view.verified_previous, view.verified_alpha,
               &m->local, &m->views);
}

static void step(void)
{
    // A server updates more often than it ticks: what an update finds done since the last tick is the next one's
    for (int i = 0; i < 4; i++) {
        now += 1.0 / 240.0;
        purr_loopback_set_time(net, now);
        if (server) purr_server_update(server, now);
    }
    for (uint32_t i = 0; i < MACHINES; i++) {
        if (machines[i].session && !machines[i].still) frame(&machines[i]);
    }
}

static void run(const double seconds)
{
    for (const double until = now + seconds; now < until;) step();
}

static void begin(const bool hosted, const uint32_t timeout, const purr_net_conditions conditions, const uint32_t seed)
{
    now = 0.0;
    rolled = seed;
    memset(machines, 0, sizeof machines);
    net = purr_loopback_create(seed);
    purr_loopback_set_conditions(net, conditions);
    server = NULL;
    if (!hosted) {
        server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .timeout = timeout,
                                                        .transports = {purr_loopback_endpoint(net, 1)}}, now);
        come(0, timeout);
        return;
    }
    machine *m = &machines[0];
    purr_local_init(&m->local);
    m->session = purr_session_create(&(purr_session_desc){.game = &purr_game_api, .tick_rate = 60, .sample = sample, .user = m, .timeout = timeout});
    purr_session_events(m->session);
    purr_session_start(m->session, NULL, now);
    purr_session_open(m->session, purr_loopback_endpoint(net, 1));
}

static void finish(void)
{
    for (uint32_t i = MACHINES; i-- > 0;) {
        if (!machines[i].session) continue;
        purr_session_destroy(machines[i].session);
        purr_local_free(&machines[i].local);
    }
    if (server) purr_server_destroy(server);
    purr_loopback_destroy(net);
}

static void tell(const uint32_t index)
{
    const Ears *e = &machines[index].local.Ears;
    printf("  %u: beats %d (%d..%d, again %d, gaps %d in %d), fillers %d (%d..%d, again %d, gaps %d), guessed %d (%d..%d, again %d, gaps %d in %d), hits %d, came %d, went %d, hidden %d, joined %d, left %d, phases %d; missed %u, resends %u\n",
           index, e->beats.heard, e->beats.first, e->beats.last, e->beats.again, e->beats.gaps, e->beats.holes, e->fillers.heard, e->fillers.first,
           e->fillers.last, e->fillers.again, e->fillers.gaps, e->guessed.heard, e->guessed.first, e->guessed.last, e->guessed.again, e->guessed.gaps,
           e->guessed.holes, e->hits, e->came, e->went, e->hidden, e->joined, e->left, e->phases, machines[index].missed,
           purr_session_status_of(machines[index].session).client.world_resends);
}

static uint32_t resends(const machine *m) { return purr_session_status_of(m->session).client.world_resends; }

// What's true of every machine, whatever became of it: nothing twice, nothing out of order, each as it was sent, and what
// its numbers lack is no more than it says it missed
static void check_ears(const uint32_t index, const char *what)
{
    const machine *m = &machines[index];
    const Ears *e = &m->local.Ears;
    const int wrong = e->wrong & ~(m->missed ? 64 : 0); // A phase it missed is what the next one it heard changed
    PURR_CHECK(wrong == 0 && e->beats.again == 0 && e->fillers.again == 0);
    PURR_CHECK(e->beats.gaps + e->fillers.gaps <= (int)m->missed);
    if (!wrong && !e->beats.again && !e->fillers.again && e->beats.gaps + e->fillers.gaps <= (int)m->missed) return;
    printf("%s, wrong %x:\n", what, (unsigned)wrong);
    tell(index);
}

static const Told *told(const machine *m, const int i)
{
    return purr_list_read(&m->local.heap, m->local.Ears.told, i, sizeof(Told));
}

// Machine `index` heard what machine 0 did, in the same order, as of the end of each tick since the beat `from`. Those it
// missed: as many as it says
static void check_same(const uint32_t index, const int from, const char *what)
{
    const machine *m = &machines[index], *all = &machines[0];
    int both = 0, other = 0, k = 0;
    for (int i = 0; told(m, i); i++) {
        const Told *a, *b = told(m, i);
        if (b->beat < from || b->holes < m->local.Ears.beats.holes + m->local.Ears.fillers.holes) continue; // (Or before the last it missed)
        while ((a = told(all, k)) != NULL && a->beat < b->beat) k++;
        if (!a) break; // Not told there yet
        const bool same = a->beat == b->beat && a->heard == b->heard + (int)m->missed && (m->missed || a->sum == b->sum);
        if (!same && !other++) printf("%s: machine %u: %d heard by beat %d, and %d by %d on machine 0\n", what, index, b->heard, b->beat, a->heard, a->beat);
        both++;
    }
    PURR_CHECK(both > 60 && other == 0);
    if (both <= 60 || other) tell(index);
}

static const purr_net_conditions calm = {.latency = 0.02}, rough = {.latency = 0.05, .jitter = 0.02, .loss = 0.05};

// A machine that stands still, or whose network carries nothing, for a while
static void fall_behind(const bool hosted, const bool cut, const double seconds, const purr_net_conditions conditions, const uint32_t seed)
{
    char what[96];
    snprintf(what, sizeof what, "%s, %s for %.1f s, %s", hosted ? "hosted" : "served", cut ? "cut off" : "still", seconds,
             conditions.loss > 0.0 ? "rough" : "calm");
    begin(hosted, seconds > 4.5 ? 30u : 0u, conditions, seed);
    machine *m = come(1, seconds > 4.5 ? 30u : 0u);
    run(1.0);
    come(2, seconds > 4.5 ? 30u : 0u);
    run(3.0);
    const uint32_t before = resends(m);
    PURR_CHECK((HIDDEN || before == 0u) && m->local.Ears.beats.heard > 100);
    *(cut ? &m->cut : &m->still) = true;
    run(seconds);
    const int back = match_beat();
    m->cut = m->still = false;
    run(3.0);
    PURR_CHECK(resends(m) > before && purr_session_status_of(m->session).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(m->missed == 0u && machines[0].missed == 0u && machines[2].missed == 0u);
    for (uint32_t i = 0; i < 3u; i++) {
        check_ears(i, what);
        PURR_CHECK(machines[i].local.Ears.beats.first == 1 && machines[i].local.Ears.beats.gaps == 0);
    }
    // Every guest that came and went meanwhile with them, and the movers' own counts of what hit them
    check_same(1, back, what);
#ifndef SKIPPED_HIDDEN
    check_same(2, 0, what);
#else
    // The third player's machine hears nothing of what it may not see, and the other two all of it
    PURR_CHECK(machines[2].local.Ears.hidden == 0 && machines[2].local.Ears.came > 0);
    PURR_CHECK(m->local.Ears.hidden > 3);
#endif
    PURR_CHECK(m->local.Ears.came > 6 && m->local.Ears.went > 4);
    // What it predicted it heard as it did, and nothing of the time between
    PURR_CHECK(m->local.Ears.guessed.again == 0 && (HIDDEN || (m->local.Ears.guessed.holes == 1 && m->local.Ears.guessed.gaps > 200)));
    finish();
}

PURR_TEST(skipped_events_come_with_the_world)
{
    for (int hosted = 0; hosted < 2; hosted++) {
        for (int cut = 0; cut < 2; cut++) {
            fall_behind(hosted, cut, 4.4, calm, 5u);
            fall_behind(hosted, cut, 7.0, rough, 6u);
            fall_behind(hosted, cut, 20.0, calm, 7u);
        }
    }
}

// Who comes while another is behind hears what's sent from its own start on, and so does who comes back as somebody new
PURR_TEST(skipped_events_are_not_for_who_comes_later)
{
    for (int hosted = 0; hosted < 2; hosted++) {
        begin(hosted, 0u, calm, 8u);
        machine *m = come(1, 0u);
        run(4.0);
        m->still = true;
        run(2.0);
        const purr_world *match = purr_server_world(server ? server : purr_session_server(machines[0].session));
        const int beats = match->Match.beats;
        come(2, 0u);
        run(2.4);
        m->still = false;
        run(2.0);
        PURR_CHECK(HIDDEN ? resends(m) > 1u : resends(m) == 1u);
        check_ears(1, "the one behind");
        check_ears(2, "the one who came");
        PURR_CHECK(machines[2].local.Ears.beats.first > beats && machines[2].local.Ears.beats.gaps == 0 && machines[2].missed == 0u);
        PURR_CHECK(m->local.Ears.beats.first == 1 && m->local.Ears.beats.gaps == 0 && m->local.Ears.joined == machines[0].local.Ears.joined - hosted);
        PURR_CHECK(machines[2].local.Ears.joined == 1);
        finish();
    }
}

// ...also where its first world never came, as its network broke at that moment, and it's sent another: from the tick of
// the first one on
PURR_TEST(skipped_events_are_from_the_first_world_that_was_sent)
{
    int lost = 0;
    for (int k = 0; k < 20; k++) {
        const bool hosted = k % 2;
        begin(hosted, 30u, calm, 11u);
        machine *m = come(1, 30u);
        run(4.0);
        m->still = true; // So what's sent is kept from here on
        run(2.0);
        const int beats = match_beat();
        machine *late = come(2, 30u);
        for (int frames = 1 + k / 2; frames--;) step();
        const bool in = purr_session_status_of(late->session).client.state == PURR_SESSION_CONNECTED;
        late->cut = true;
        run(6.0);
        late->cut = false;
        run(3.0);
        PURR_CHECK(purr_session_status_of(late->session).client.state == PURR_SESSION_CONNECTED);
        check_ears(2, "the one whose first world was lost");
        PURR_CHECK(late->local.Ears.beats.first > beats && late->local.Ears.beats.gaps == 0 && late->missed == 0u);
        lost += !in && late->local.Ears.beats.first < beats + 60;
        finish();
    }
    PURR_CHECK(lost >= 4);
}

// More than goes with a world: the newest come, one after another to the last, and the rest are counted to the last one
static void flood(const bool hosted, const int loud, const double seconds)
{
    char what[64];
    snprintf(what, sizeof what, "%s, %d a tick for %.1f s", hosted ? "hosted" : "served", loud, seconds);
    begin(hosted, 30u, calm, 9u);
    machine *m = come(1, 30u);
    run(4.0);
    PURR_CHECK(m->local.Ears.beats.gaps == 0 && m->local.Ears.beats.first == 1);
    m->still = true;
    machines[0].loud = loud;
    run(seconds);
    machines[0].loud = 0;
    const int back = match_beat();
    m->still = false;
    run(5.0);
    PURR_CHECK((HIDDEN || resends(m) == 1u) && m->missed > 100u);
    check_ears(0, what);
    check_ears(1, what);
    check_same(1, back + 60, what);
    const Ears *e = &m->local.Ears, *all = &machines[0].local.Ears;
    PURR_CHECK(e->fillers.last == all->fillers.last && (HIDDEN || e->fillers.gaps == 0) && e->fillers.heard > 200);
    PURR_CHECK(e->beats.gaps > 0 && (HIDDEN || e->beats.holes == 1));
    finish();
}

PURR_TEST(skipped_events_past_the_most_leave_out_the_oldest)
{
    flood(false, 8, 4.6);
    flood(true, 8, 4.6);
    flood(false, 12, 25.0); // More than is kept of them, as well
}

// A machine where nothing waits for confirmation is kept nothing, and one that says so late hears what's sent from then on
PURR_TEST(skipped_events_are_kept_for_who_listens)
{
    begin(false, 30u, calm, 10u);
    machine *m = come(1, 30u);
    m->lacks = true;
    run(4.0);
    m->still = true;
    machines[0].loud = 12;
    run(8.0);
    machines[0].loud = 0;
    m->still = false;
    run(1.0);
    PURR_CHECK(m->missed == 0u && m->local.Ears.beats.gaps > 400 && (HIDDEN || (resends(m) == 1u && m->local.Ears.beats.holes == 1)));
    PURR_CHECK(m->local.Ears.beats.again == 0 && (m->local.Ears.wrong & ~64) == 0);
    m->lacks = false;
    run(1.0);
    const int gaps = m->local.Ears.beats.gaps;
    const uint32_t before = resends(m);
    run(4.0);
    m->still = true;
    run(20.0); // (The server keeps ticks for longer since the first time)
    m->still = false;
    run(1.0);
    PURR_CHECK(resends(m) > before && m->missed == 0u && m->local.Ears.beats.gaps == gaps && m->local.Ears.beats.again == 0);
    finish();
}

static bool level(const uint32_t i, const int beat)
{
    return machines[i].local.Ears.beats.last >= beat || purr_session_status_of(machines[i].session).client.state != PURR_SESSION_CONNECTED;
}

// Two that a machine sends at once can come the other way round: what the later one asks for (a tick put right, a room
// made, where the game hides things) is sent twice then. It takes the first and goes on, and what it asks for next comes
PURR_TEST(skipped_events_no_machine_is_left_waiting)
{
    for (uint32_t seed = 0; seed < 60u; seed++) {
        const uint32_t latency = 80u + seed * 2u;
        begin(false, 30u, (purr_net_conditions){.latency = latency / 1000.0, .jitter = 0.02}, seed);
        machine *m = come(1, 30u);
        m->swaps = true;
        machines[0].loud = 1;
        uint32_t stood = 0, longest = 0, at = 0;
        for (const double until = now + 12.0; now < until;) {
            step();
            const uint32_t tick = purr_session_status_of(m->session).client.verified_tick;
            stood = tick == at ? stood + 1u : 0u;
            at = tick;
            if (stood > longest) longest = stood;
        }
        PURR_CHECK(longest < 120u);
        if (longest >= 120u) printf("%u ms away: stood still for %u frames, now at tick %u\n", latency, longest, at);
        finish();
    }
}

// Machines that fall behind at any moment, for any while, some again before they're level, on networks of any kind:
// each event once, in order, and what's missed is counted
PURR_TEST(skipped_events_random_silences)
{
    uint32_t behind = 0, missed = 0, out = 0;
    for (uint32_t seed = 1; seed <= 10u; seed++) {
        rolled = seed * 7919u;
        const purr_net_conditions conditions = {.latency = roll(80u) / 1000.0, .jitter = roll(30u) / 1000.0, .loss = roll(12u) / 100.0};
        begin(seed % 3u == 0u, 30u, conditions, seed);
        for (uint32_t i = 0; i < 3u; i++) { // One after another: machine i is player i
            if (i) come(i, 30u);
            while (purr_session_status_of(machines[i].session).client.state != PURR_SESSION_CONNECTED) step();
            PURR_CHECK(purr_session_status_of(machines[i].session).client.player.id == purr_player_from_index((int32_t)i).id);
        }
        run(1.0);
        for (int k = 0; k < 9; k++) {
            machine *m = &machines[1u + roll(2u)];
            *(roll(2u) ? &m->cut : &m->still) = true;
            machines[0].loud = roll(4u) ? 0 : (int)roll(10u);
            run(roll(3u) ? 4.0 + roll(300u) / 100.0 : roll(400u) / 100.0);
            if (roll(4u)) for (uint32_t i = 1; i < 3u; i++) machines[i].cut = machines[i].still = false;
            run(roll(2u) ? roll(20u) / 100.0 : roll(200u) / 100.0);
        }
        machines[0].loud = 0;
        for (uint32_t i = 1; i < 3u; i++) machines[i].cut = machines[i].still = false;
        const int back = match_beat();
        // A while, and until both are level. One silent for too long isn't in the match any more
        run(4.0);
        for (const double late = now + 60.0; now < late && !(level(1, back + 240) && level(2, back + 240));) step();
        char what[32];
        snprintf(what, sizeof what, "seed %u", seed);
        for (uint32_t i = 0; i < 3u; i++) {
            check_ears(i, what);
            const bool in = purr_session_status_of(machines[i].session).client.state == PURR_SESSION_CONNECTED;
            if (in && i < 3u - HIDDEN) check_same(i, back + 120, what); // (The third player isn't sent all of it where the game hides things)
            out += !in;
            PURR_CHECK(machines[i].local.Ears.guessed.again == 0);
            behind += i ? resends(&machines[i]) : 0u;
            missed += machines[i].missed;
        }
        finish();
    }
    PURR_CHECK(behind > 15u && missed > 1000u && out < 2u);
    printf("%u worlds sent again, %u events missed, %u machines silent for too long\n", behind, missed, out);
}
