#include "game.h"
#include "purr/filtered.h"
#include "purr_test.h"

#include <stdio.h>
#include <string.h>

// One player who joins a server, frame by frame as an engine has it. Things 1 and 2 are what a filter always says no and
// yes to, and 3 is predicted for a second and a half and then left out for as long, as it goes on along x.

enum { THINGS = 4, TICKS = 2048 };

typedef struct look {
    Ran ran[THINGS]; // With no id, one that isn't there
    float x;
} look;

static struct player {
    purr_loopback *net;
    purr_server *server;
    purr_session *session;
    purr_local local;
    purr_views views;
    double now;
    uint32_t first, sure, tick; // The first tick it had, and the last that is confirmed and that it predicted
    look match[TICKS], seen;
} of;

static void still(void *user, const uint32_t tick, void *input)
{
    (void)user, (void)tick;
    *(Controls *)input = (Controls){0};
}

static void corrected(void *user, const purr_view_correction *correction)
{
    (void)user;
    purr_local_correct(&of.local, correction);
}

static void see(const purr_world *w, look *out)
{
    *out = (look){0};
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Ran(w, e)) continue;
        const Ran ran = purr_get_Ran(w, e);
        out->ran[ran.id] = ran;
        if (purr_has_Turns(w, e)) out->x = purr_get_Turns(w, e).at.x;
    }
}

static void frame(void)
{
    of.now += 1.0 / 60.0;
    purr_loopback_set_time(of.net, of.now);
    purr_server_update(of.server, of.now);
    if (purr_server_tick(of.server) < TICKS) see(purr_server_world(of.server), &of.match[purr_server_tick(of.server)]);
    purr_session_update(of.session, of.now);
    const purr_client_status is = purr_session_status_of(of.session).client;
    purr_local_frame_time(&of.local, 1.0f / 60.0f);
    purr_local_age_views(&of.local, 1.0f / 60.0f, purr_session_ease_seconds(of.session));
    purr_local_set_session(&of.local, is.state, is.player, 0, false, false, "");
    of.sure = of.tick = 0;
    if (is.state != PURR_SESSION_CONNECTED) return;
    const purr_view_worlds v = purr_session_view(of.session);
    if (!v.current) return;
    purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &of.local, &of.views);
    purr_session_mark_presented(of.session);
    uint32_t size = 0;
    const uint8_t *bytes = purr_local_command(&of.local, 0, &size);
    if (bytes) {
        PURR_CHECK(purr_session_send_command(of.session, bytes, size));
        purr_local_command_sent(&of.local, 0);
    }
    of.sure = is.verified_tick;
    of.tick = is.predicted_tick;
    see(purr_session_world(of.session), &of.seen);
}

static void start(const purr_game *game)
{
    of = (struct player){.net = purr_loopback_create(51)};
    purr_loopback_set_conditions(of.net, (purr_net_conditions){.latency = 0.08f});
    of.server = purr_server_create(&(purr_server_desc){.game = &purr_game_api, .tick_rate = 60, .transports = {purr_loopback_endpoint(of.net, 1)}}, of.now);
    of.session = purr_session_create(&(purr_session_desc){.game = game, .tick_rate = 60, .sample = still, .correct_views = corrected});
    purr_local_init(&of.local);
    purr_session_join(of.session, purr_loopback_endpoint(of.net, 2), purr_loopback_address(1), of.now);
}

static void finish(void)
{
    purr_session_destroy(of.session);
    purr_server_destroy(of.server);
    purr_local_free(&of.local);
    purr_loopback_destroy(of.net);
}

// Whether what the client has of 1 and 2 is right in the next `frames` ones, as soon as its predicted ticks began by now
static void right_for(const char *when, const int frames)
{
    int compared = 0, wrong = 0;
    for (int f = 0; f < frames; f++) {
        frame();
        if (of.tick <= of.sure + 2u) continue;
        compared++;
        const Ran *const left = &of.seen.ran[1], *const sure = &of.match[of.sure].ran[1], *const ran = &of.seen.ran[2];
        const int32_t since = (int32_t)(of.tick - of.sure);
        const bool stands = left->ticks <= sure->ticks && left->ticks + 20 > sure->ticks && left->beats <= sure->beats && left->beats + 20 > sure->beats;
        const bool runs = ran->ticks == of.match[of.sure].ran[2].ticks + since && ran->beats == of.match[of.sure].ran[2].beats + since;
        if ((stands && runs) || wrong++ > 3) continue;
        printf("%s, tick %u (confirmed %u): 1 ran %d ticks and %d beats (%d and %d as confirmed), 2 ran %d and %d (%d and %d)\n", when, of.tick, of.sure,
               left->ticks, left->beats, sure->ticks, sure->beats, ran->ticks, ran->beats, of.match[of.sure].ran[2].ticks, of.match[of.sure].ran[2].beats);
    }
    PURR_CHECK(compared > frames / 2);
    PURR_CHECK(wrong == 0);
}

static void wait_for(const int frames)
{
    for (int f = 0; f < frames; f++) frame();
}

PURR_TEST(what_is_left_out_stands_still_with_its_tasks_and_hears_commands)
{
    start(&purr_game_api);
    wait_for(120);
    right_for("at first", 60);
    for (int id = 1; id <= 2; id++) {
        of.local.Drawn.poke = id;
        right_for("as a command is on its way", 40);
        PURR_CHECK(of.local.Drawn.poke == 0);
        PURR_CHECK(of.seen.ran[id].pokes == 2 && of.match[of.sure].ran[id].pokes == 2);
    }
    const purr_client_status is = purr_session_status_of(of.session).client;
    PURR_CHECK(is.resyncs == 0u && is.world_resends == 0u);
    finish();
}

PURR_TEST(what_turns_is_drawn_without_a_jump)
{
    start(&purr_game_api);
    wait_for(150);
    float was = of.local.Drawn.x, least = 1, most = -1;
    int ahead = 0, behind = 0;
    for (int f = 0; f < 540; f++) {
        frame();
        const float step = of.local.Drawn.x - was;
        was = of.local.Drawn.x;
        if (step < least) least = step;
        if (step > most) most = step;
        ahead += was > of.match[of.sure].x + 0.2f; // As predicted, or as confirmed
        behind += was < of.match[of.sure].x + 0.05f;
    }
    printf("    a step of %.3f to %.3f a frame (0.05 in the match), %d frames as predicted and %d as confirmed\n", (double)least, (double)most, ahead, behind);
    PURR_CHECK(ahead > 150 && behind > 120);
    PURR_CHECK(least > -0.1f && most < 0.2f);
    finish();
}

// Another build's filters, which say yes to all for long yet: an answer's place among them says nothing of this one's
static void ask_others(void *confirmed, const void *before, const purr_player_id player, const uint32_t hold, const uint32_t ticks)
{
    (void)before, (void)player, (void)hold, (void)ticks;
    purr_world *const w = confirmed;
    if (w->purr_filtered) return;
    w->purr_filtered = purr_filtered_make(8);
    for (uint32_t k = 0; k < 8u; k++) memset(purr_filtered_room(w->purr_filtered, k, 64), (int)PURR_FILTERED_MOST, 64);
}

PURR_TEST(a_reload_asks_the_new_filters)
{
    static purr_game other;
    other = purr_game_api;
    other.ask_filters = ask_others;
    start(&other);
    wait_for(200);
    for (int k = 0; k < 4; k++) {
        purr_session_set_game(of.session, &purr_game_api);
        wait_for(40);
        right_for("after a reload", 30);
        purr_session_set_game(of.session, &other);
        wait_for(20 + k);
    }
    PURR_CHECK(purr_session_status_of(of.session).client.resyncs == 0u);
    finish();
}

PURR_TEST(a_world_sent_again_asks_again)
{
    start(&purr_game_api);
    wait_for(150);
    // What this machine has of 2 isn't the match's from here on
    purr_world *const w = (purr_world *)(uintptr_t)purr_session_world(of.session);
    for (uint32_t i = 0; i < purr_entity_slots_used(&w->entities); i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (!purr_entity_alive(&w->entities, e) || !purr_has_Ran(w, e)) continue;
        Ran ran = purr_get_Ran(w, e);
        ran.pokes = 9;
        purr_set_Ran(w, e, ran);
    }
    wait_for(100);
    PURR_CHECK(of.seen.ran[2].pokes == 0);
    right_for("after a world that was sent again", 60);

    purr_session_leave(of.session);
    wait_for(20);
    purr_session_join(of.session, purr_loopback_endpoint(of.net, 3), purr_loopback_address(1), of.now);
    wait_for(90);
    right_for("after joining again", 60);
    finish();
}
