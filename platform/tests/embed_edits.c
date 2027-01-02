// A debugger's change of a field of the match (purr_embed_match_field, an Inspector's in Play) runs the handlers that
// watch it: the match's at once, and each machine's local ones as they hear a tick's.

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr/embed.h"
#include "purr/embed_game.h"
#include "purr/layout.h"
#include "purr/network.h"
#include "purr/run.h"
#include "purr/session.h"
#include "purr_test.h"

extern const purr_layout purr_game_layout;
extern const purr_embed_game purr_game_embed;

// What the game's local handlers heard, and its views saw at the last frame
static int heard_hp, heard_old, heard_value, heard_breaks, heard_paint, paint_old, paint_value, heard_broke, broke_by, sure_broke, sure_by;
static purr_entity door;
static int seen_hp, seen_breaks, seen_old, seen_paint, seen_rings, chips;

void HeardHp(const int old, const int value, const int breaks)
{
    heard_hp++;
    heard_old = old;
    heard_value = value;
    heard_breaks = breaks;
}

void HeardPaint(const int old, const int value)
{
    heard_paint++;
    paint_old = old;
    paint_value = value;
}

void HeardSureBroke(const int by)
{
    sure_broke++;
    sure_by = by;
}

void HeardBroke(const int by)
{
    heard_broke++;
    broke_by = by;
}

void SawDoor(const purr_entity e, const int hp, const int breaks, const int old, const int paint, const int rings)
{
    door = e;
    seen_hp = hp;
    seen_breaks = breaks;
    seen_old = old;
    seen_paint = paint;
    seen_rings = rings;
}

void SawChip(const int of)
{
    (void)of;
    chips++;
}

static void forget(void)
{
    heard_hp = heard_old = heard_value = heard_breaks = heard_paint = paint_old = paint_value = heard_broke = broke_by = sure_broke = sure_by = 0;
}

static int32_t type_named(const char *name)
{
    for (uint32_t i = 0; i < purr_game_layout.type_count; i++) {
        if (strcmp(purr_game_layout.types[i].name, name) == 0) return (int32_t)i;
    }
    return -1;
}

static purr_embed *start(void)
{
    static char program[] = "embed", begin[] = "--start";
    char *argv[] = {program, begin};
    forget();
    return purr_embed_create(&(purr_embed_desc){.game = &purr_host_game_api, .argc = 2, .argv = argv});
}

static void frames(purr_embed *e, const int count)
{
    for (int i = 0; i < count; i++) {
        chips = 0;
        purr_embed_frame(e, 1.0f / 60.0f, NULL, 800.0f, 600.0f);
    }
}

static bool put(purr_embed *e, const size_t offset, const int32_t value)
{
    return purr_embed_match_field(e, (uint32_t)type_named("Door"), (uint32_t)offset, door.birth, door.lineage, &value, sizeof value);
}

// While it plays: the match's handlers run once for the change, with what it was, and their own changes and events are
// heard; the next tick's change by the same handler makes a thing of its own
PURR_TEST(an_edit_runs_the_handlers_that_watch_the_field)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    frames(e, 20);
    PURR_REQUIRE(seen_hp == 10 && seen_breaks == 0 && chips == 0 && heard_hp == 0);

    PURR_CHECK(put(e, offsetof(Door, hp), 4));
    frames(e, 10);
    // 10 to 4 by the edit, then 4 to 3 by the tick after it
    PURR_CHECK(seen_hp == 3 && seen_breaks == 2 && seen_old == 4 && seen_rings == 2);
    PURR_CHECK(chips == 2);
    PURR_CHECK(heard_hp == 2 && heard_old == 4 && heard_value == 3 && heard_broke == 2 && broke_by == 1);
    // The game's own handlers of confirmed events count, whatever the program around it says of its own: a machine that
    // falls far behind hears them (purr_embed_hears_verified)
    PURR_CHECK(sure_broke == 2 && sure_by == 1 && purr_game_api.waits_for_verified);

    // The edit alone, with no tick's change after it
    forget();
    PURR_CHECK(put(e, offsetof(Door, hp), 8));
    frames(e, 10);
    PURR_CHECK(seen_hp == 8 && seen_breaks == 3 && seen_old == 3 && seen_rings == 3 && chips == 3);
    PURR_CHECK(heard_hp == 1 && heard_old == 3 && heard_value == 8 && heard_breaks == 3 && heard_broke == 1 && broke_by == -5);
    PURR_CHECK(heard_paint == 0);

    // A field that local handlers alone watch
    forget();
    PURR_CHECK(put(e, offsetof(Door, paint), 6));
    frames(e, 10);
    PURR_CHECK(seen_paint == 6 && heard_paint == 1 && paint_old == 0 && paint_value == 6);
    PURR_CHECK(heard_hp == 0 && seen_breaks == 3);

    // The value it has is no change, and one that's refused changes nothing
    forget();
    PURR_CHECK(put(e, offsetof(Door, hp), 8));
    PURR_CHECK(put(e, offsetof(Door, paint), 6));
    PURR_CHECK(!put(e, offsetof(Door, hp) + 1u, 1));
    frames(e, 10);
    PURR_CHECK(seen_hp == 8 && seen_breaks == 3 && heard_hp == 0 && heard_paint == 0 && heard_broke == 0 && chips == 3);

    // The recording, replayed, makes each tick's world again with the match's hashes
    purr_embed_status status;
    purr_embed_status_of(e, &status);
    PURR_CHECK(status.resyncs == 0u && status.world_resends == 0u);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1);
    uint32_t size = 0;
    const uint8_t *saved = purr_embed_recording(e, &size);
    PURR_REQUIRE(saved != NULL);
    uint8_t *copy = malloc(size);
    PURR_REQUIRE(copy != NULL);
    memcpy(copy, saved, size);
    PURR_REQUIRE(purr_embed_replay(e, copy, size));
    purr_embed_travel t;
    purr_embed_travel_of(e, &t);
    for (uint32_t tick = t.first; tick <= t.last; tick++) PURR_REQUIRE(purr_embed_show(e, tick));
    purr_embed_travel_of(e, &t);
    PURR_CHECK(t.differs == 0u && t.unreadable == 0u);
    purr_embed_replay_end(e);
    free(copy);
    purr_embed_destroy(e);
}

// Paused: what the handlers did shows at once, and is heard once, then and not again as the match goes on
PURR_TEST(an_edit_of_a_paused_match_runs_them_too)
{
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    frames(e, 30);
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 2);
    forget();
    PURR_CHECK(put(e, offsetof(Door, hp), 5));
    frames(e, 1);
    PURR_CHECK(seen_hp == 5 && seen_breaks == 1 && seen_old == 10 && seen_rings == 1 && chips == 1);
    PURR_CHECK(heard_hp == 1 && heard_old == 10 && heard_value == 5 && heard_breaks == 1 && heard_broke == 1 && broke_by == 5);
    frames(e, 5);
    PURR_CHECK(seen_hp == 5 && heard_hp == 1 && heard_broke == 1);

    forget();
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 30);
    PURR_CHECK(seen_hp == 4 && seen_breaks == 2 && chips == 2);
    PURR_CHECK(heard_hp == 1 && heard_old == 5 && heard_value == 4 && heard_broke == 1); // The tick's after it alone

    // At a tick before the latest, which the match goes on from; a look at the ticks before it repeats nothing of it
    PURR_REQUIRE(purr_embed_pause(e, true));
    frames(e, 1);
    purr_embed_travel t;
    purr_embed_travel_of(e, &t);
    PURR_REQUIRE(purr_embed_show(e, t.last - 5u));
    frames(e, 1);
    forget();
    PURR_CHECK(put(e, offsetof(Door, hp), 9));
    frames(e, 1);
    PURR_CHECK(seen_hp == 9 && seen_breaks == 3 && heard_hp == 1 && heard_old == 4 && heard_value == 9 && heard_broke == 1);
    PURR_REQUIRE(purr_embed_show(e, t.last - 6u));
    frames(e, 2);
    PURR_CHECK(seen_hp == 4 && heard_hp == 1 && heard_broke == 1);
    PURR_REQUIRE(purr_embed_pause(e, false));
    frames(e, 10);
    PURR_CHECK(seen_hp == 9 && seen_breaks == 3 && heard_hp == 1 && heard_broke == 1);
    purr_embed_destroy(e);
}

// ---------------------------------------------------------------------------
// With another machine in the match, which goes on behind the tick a pause shows

static purr_loopback *net;
static double now;

static bool guest_host(void *self, purr_transport *out)
{
    (void)self;
    *out = purr_loopback_endpoint(net, 1);
    return true;
}

static bool guest_join(void *self, const char *address, purr_transport *out, purr_address *server)
{
    (void)self, (void)address, (void)out, (void)server;
    return false;
}

static void guest_address(void *self, char *out, const size_t size)
{
    (void)self;
    snprintf(out, size, "loopback");
}

static const purr_network guest_network = {.host = guest_host, .join = guest_join, .address = guest_address};

static void both(purr_embed *e, purr_session *guest, const int count)
{
    for (int i = 0; i < count; i++) {
        now += 1.0 / 60.0;
        purr_loopback_set_time(net, now);
        frames(e, 1);
        purr_session_update(guest, now);
    }
}

// The frames that show the tick hear the edit, once, and the match goes on from it for both machines
PURR_TEST(an_edit_of_a_tick_shown_while_others_play_on)
{
    net = purr_loopback_create(3);
    now = 0.0;
    purr_network_set(&guest_network);
    purr_embed *e = start();
    PURR_REQUIRE(e != NULL);
    purr_embed_travel_keep(e, 100.0f);
    purr_session *guest = purr_session_create(&(purr_session_desc){.game = &purr_game_api});
    both(e, guest, 20);
    PURR_REQUIRE(purr_embed_request(e, PURR_REQUEST_OPEN, NULL, 0));
    both(e, guest, 2);
    purr_session_join(guest, purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    both(e, guest, 60);
    PURR_REQUIRE(purr_session_status_of(guest).client.state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(purr_embed_pause(e, true));
    both(e, guest, 30);
    purr_embed_travel t;
    purr_embed_travel_of(e, &t);
    PURR_REQUIRE(t.background && t.shown < t.last);
    forget();
    PURR_CHECK(put(e, offsetof(Door, hp), 7));
    both(e, guest, 1);
    // Two frames ran: the match's own, unseen behind the pause, and the one that shows the tick. Each heard it once
    PURR_CHECK(seen_hp == 7 && seen_breaks == 1 && seen_old == 10 && chips == 2);
    PURR_CHECK(heard_hp == 2 && heard_old == 10 && heard_value == 7 && heard_broke == 2);
    both(e, guest, 30);
    PURR_CHECK(seen_hp == 7 && seen_breaks == 1);
    PURR_REQUIRE(purr_session_view(guest).verified != NULL);
    PURR_CHECK(purr_get_Door(purr_session_view(guest).verified, door).hp == 6);
    PURR_CHECK(purr_get_Door(purr_session_view(guest).verified, door).breaks == 2);
    PURR_REQUIRE(purr_embed_pause(e, false));
    both(e, guest, 5);
    PURR_CHECK(seen_hp == 6 && seen_breaks == 2 && chips == 2);
    PURR_CHECK(heard_hp == 3 && heard_old == 7 && heard_value == 6 && heard_broke == 3); // The next tick's, by the match's
    purr_embed_destroy(e);
    purr_session_destroy(guest);
    purr_network_set(NULL);
    purr_loopback_destroy(net);
}

// ---------------------------------------------------------------------------
// On another machine: its world is the edited one, and its local handlers hear what changed for it

static purr_session *machines[2];
static purr_local locals[2];
static purr_views views;
static int heard_by[2], last_old[2], last_value[2], paint_by[2];

static void run_for(const double seconds)
{
    for (const double until = now + seconds; now < until; now += 1.0 / 60.0) {
        purr_loopback_set_time(net, now);
        for (int i = 0; i < 2; i++) {
            purr_session_update(machines[i], now);
            forget();
            const purr_view_worlds v = purr_session_view(machines[i]);
            purr_local_events(&locals[i], purr_session_events(machines[i]));
            purr_frame(v.current, v.previous, v.alpha, v.verified, v.verified_previous, v.verified_alpha, &locals[i], &views);
            heard_by[i] += heard_hp;
            paint_by[i] += heard_paint;
            if (heard_hp) {
                last_old[i] = heard_old;
                last_value[i] = heard_value;
            }
        }
    }
}

typedef struct edit { size_t offset; int32_t value; } edit;

static void edit_door(void *user, void *world, purr_event_log *events)
{
    const edit *to = user;
    PURR_CHECK(purr_game_embed.edit_match_field(world, type_named("Door"), (uint32_t)to->offset, door.birth, door.lineage,
                                                &to->value, sizeof to->value, events));
}

static const purr_world *server_world(void)
{
    return purr_session_server_world(machines[0]);
}

static bool edited(const size_t offset, const int32_t value)
{
    static purr_world from;
    purr_world_copy(&from, server_world());
    edit to = {offset, value};
    const bool ok = purr_session_edit(machines[0], &from, edit_door, &to);
    purr_world_free(&from);
    return ok;
}

PURR_TEST(an_edit_is_heard_on_every_machine)
{
    now = 0.0;
    net = purr_loopback_create(9);
    purr_loopback_set_conditions(net, (purr_net_conditions){.latency = 0.02, .jitter = 0.01, .loss = 0.05});
    for (int i = 0; i < 2; i++) {
        machines[i] = purr_session_create(&(purr_session_desc){.game = &purr_game_api});
        purr_local_init(&locals[i]);
        purr_session_events(machines[i]);
        heard_by[i] = paint_by[i] = 0;
    }
    purr_session_start(machines[0], NULL, now);
    purr_session_open(machines[0], purr_loopback_endpoint(net, 1));
    purr_session_join(machines[1], purr_loopback_endpoint(net, 2), purr_loopback_address(1), now);
    run_for(2.0);
    PURR_REQUIRE(purr_session_status_of(machines[1]).client.state == PURR_SESSION_CONNECTED);
    PURR_REQUIRE(heard_by[0] == 0 && heard_by[1] == 0);
    door = (purr_entity){0};
    uint32_t count;
    const purr_entity *all = purr_entities_ordered(&server_world()->entities, &count);
    for (uint32_t i = 0; i < count; i++) {
        if (purr_has_Door(server_world(), all[i])) door = all[i];
    }
    PURR_REQUIRE(!purr_entity_is_null(door));

    PURR_REQUIRE(edited(offsetof(Door, hp), 7));
    run_for(2.0);
    PURR_CHECK(purr_get_Door(server_world(), door).hp == 6 && purr_get_Door(server_world(), door).breaks == 2);
    PURR_CHECK(heard_by[0] == 2 && last_old[0] == 7 && last_value[0] == 6);
    PURR_CHECK(heard_by[1] == 2 && last_old[1] == 7 && last_value[1] == 6);
    PURR_REQUIRE(edited(offsetof(Door, paint), 3));
    run_for(2.0);
    PURR_CHECK(paint_by[0] == 1 && paint_by[1] == 1 && heard_by[0] == 2 && heard_by[1] == 2);

    // Going back to a tick with no edit tells nobody of a change, as before
    static purr_world back;
    purr_world_copy(&back, server_world());
    Door was = purr_get_Door(&back, door);
    was.hp = 1;
    PURR_REQUIRE(purr_set_Door(&back, door, was));
    PURR_REQUIRE(purr_session_rewind(machines[0], &back));
    purr_world_free(&back);
    run_for(2.0);
    PURR_CHECK(purr_get_Door(server_world(), door).hp == 1 && purr_get_Door(server_world(), door).breaks == 2);
    PURR_CHECK(heard_by[0] == 2 && heard_by[1] == 2);
    PURR_CHECK(purr_session_status_of(machines[1]).client.state == PURR_SESSION_CONNECTED);
    PURR_CHECK(purr_session_status_of(machines[1]).client.resyncs == 0u);

    for (int i = 0; i < 2; i++) {
        purr_session_destroy(machines[i]);
        purr_local_free(&locals[i]);
    }
    purr_loopback_destroy(net);
}
