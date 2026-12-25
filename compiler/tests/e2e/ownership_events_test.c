#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr_test.h"

static purr_views views;
enum { ALL = 0x1e };

static purr_entity target(const purr_world *w, const int32_t id)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Target(w, e) && purr_get_Target(w, e).id == id) return e;
    }
    return (purr_entity){0};
}

static void init(purr_world *w, purr_local *l, const int32_t player)
{
    purr_world_init(w, 1.0f / 60.0f);
    purr_local_init(l);
    purr_local_set_session(l, PURR_SESSION_CONNECTED, purr_player_from_index(player), 0, false, false, "");
}

static void frame(purr_local *l, const purr_world *w, const purr_world *verified, purr_event_log *events)
{
    purr_local_events(l, events);
    purr_frame(w, NULL, 1, verified, NULL, 1, l, &views);
}

PURR_TEST(ownership_events_capture_before_later_transfers_and_owner_removal)
{
    purr_world w = {0}, quiet = {0};
    purr_local l = {0};
    purr_event_log events = {0};
    init(&w, &l, 0);
    w.Actions.mode = 1;
    purr_world_copy(&quiet, &w);
    purr_world_tick_events(&w, NULL, &events);
    purr_world_tick(&quiet);
    PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&quiet));
    PURR_REQUIRE(purr_set_Owner(&w, target(&w, 1), (Owner){.player = purr_player_from_index(1)}));
    w.Actions.mode = 2;
    purr_world_tick(&w); // Owner is gone before local delivery.
    PURR_CHECK(!purr_has_Owner(&w, target(&w, 1)));
    frame(&l, &w, NULL, &events);
    PURR_CHECK(l.Seen.mine == 2 && l.Seen.rest == (ALL ^ 2));
    PURR_CHECK(l.Seen.alone == 2 && l.Seen.declared == 2);
    PURR_CHECK(l.Seen.ownedRest == ((1 << 2) | (1 << 4)) && l.Seen.noOwner == (1 << 3));
    PURR_CHECK(l.Seen.sureMine == 2 && l.Seen.sureRest == (ALL ^ 2) && l.Seen.rows == 10);
    PURR_CHECK(purr_get_Target_local(&l, target(&w, 1)).hits == 1);
    purr_local_free(&l); purr_world_free(&quiet); purr_world_free(&w); purr_event_log_free(&events);
}

PURR_TEST(ownership_events_match_handlers_finish_before_capture_and_sparse_filters_apply)
{
    purr_world w = {0}; purr_local l = {0}; purr_event_log events = {0};
    init(&w, &l, 1);
    w.Actions.mode = 6;
    purr_world_tick(&w);
    w.Actions.mode = 1; w.Actions.transfer = true;
    purr_world_tick_events(&w, NULL, &events);
    frame(&l, &w, NULL, &events);
    // Transfer runs for every Owner, including the initially empty one.
    PURR_CHECK(l.Seen.mine == ((1 << 1) | (1 << 2) | (1 << 4)) && l.Seen.rest == (1 << 3));
    PURR_CHECK(l.Seen.gated == ((1 << 2) | (1 << 4)));
    PURR_CHECK(l.Seen.rows == 30);
    purr_local_free(&l); purr_world_free(&w); purr_event_log_free(&events);
}

PURR_TEST(ownership_events_absent_owner_differs_from_owner_with_no_player)
{
    purr_world w = {0}; purr_local l = {0}; purr_event_log events = {0};
    init(&w, &l, -1);
    w.Actions.mode = 1;
    purr_world_tick_events(&w, NULL, &events);
    frame(&l, &w, NULL, &events);
    PURR_CHECK(l.Seen.mine == (1 << 4) && l.Seen.rest == (ALL ^ (1 << 4)));
    PURR_CHECK(l.Seen.noOwner == (1 << 3) && l.Seen.alone == (1 << 4));
    purr_local_free(&l); purr_world_free(&w); purr_event_log_free(&events);
}

PURR_TEST(ownership_events_lifecycle_uses_recorded_owner_even_when_entity_is_gone)
{
    purr_world w = {0}; purr_local l = {0}; purr_event_log events = {0};
    init(&w, &l, 0);
    w.Actions.mode = 4;
    purr_world_tick_events(&w, NULL, &events);
    PURR_REQUIRE(purr_set_Owner(&w, target(&w, 5), (Owner){.player = purr_player_from_index(1)}));
    w.Actions.mode = 3;
    purr_world_tick_events(&w, NULL, &events);
    frame(&l, &w, NULL, &events);
    PURR_CHECK(l.Seen.spawnedMine == (1 << 5) && l.Seen.spawnedRest == 0);
    PURR_CHECK(l.Seen.lifecycleAlone == 1);
    PURR_CHECK(l.Seen.destroyedMine == 2 && l.Seen.destroyedRest == ((ALL ^ 2) | (1 << 5)));
    PURR_CHECK(l.Seen.hiddenMine == 0 && l.Seen.hiddenRest == 0);
    purr_local_free(&l); purr_world_free(&w); purr_event_log_free(&events);
}

PURR_TEST(ownership_events_replay_stays_silent_and_verified_uses_its_recording)
{
    purr_world w = {0}, base = {0}; purr_local l = {0}; purr_event_log events = {.taken = true}; purr_hearing hearing = {0};
    init(&w, &l, 0);
    w.Actions.mode = 1;
    purr_world_copy(&base, &w);
    purr_hearing_init(&hearing, 8, &events);
    const uint32_t tick = (uint32_t)w.Time.tick;
    purr_world_tick_events(&w, NULL, purr_hearing_begin(&hearing, tick));
    purr_hearing_end(&hearing, tick);
    frame(&l, &w, NULL, &events);
    PURR_CHECK(l.Seen.mine == 2 && l.Seen.sureMine == 0);
    // The same occurrence stays silent on replay, even if captured state changed.
    purr_world_copy(&w, &base);
    w.Actions.transfer = true;
    purr_world_tick_events(&w, NULL, purr_hearing_begin(&hearing, tick));
    purr_hearing_end(&hearing, tick);
    PURR_CHECK(events.count == 0);
    purr_hearing_confirm(&hearing, tick);
    frame(&l, &w, NULL, &events);
    PURR_CHECK(l.Seen.mine == 2 && l.Seen.sureMine == 0 && l.Seen.sureRest == ALL);
    PURR_CHECK(purr_get_Target_local(&l, target(&w, 1)).hits == 1);
    purr_hearing_free(&hearing); purr_local_free(&l); purr_world_free(&w); purr_world_free(&base); purr_event_log_free(&events);
}

PURR_TEST(ownership_events_availability_tracks_owner_values_presence_and_verified_endpoints)
{
    purr_world w = {0}, before = {0}; purr_local l = {0}; purr_event_log events = {0};
    init(&w, &l, 0);
    frame(&l, &w, &w, &events);
    PURR_CHECK(l.Seen.shownMine == 2 && l.Seen.shownRest == (ALL ^ 2) && l.Seen.sureShown == 2);
    purr_world_copy(&before, &w);
    PURR_REQUIRE(purr_set_Owner(&w, target(&w, 1), (Owner){.player = purr_player_from_index(1)}));
    frame(&l, &w, &before, &events);
    PURR_CHECK(l.Seen.hiddenMine == 2 && l.Seen.shownRest == ALL && l.Seen.sureHidden == 0);
    frame(&l, &w, &w, &events);
    PURR_CHECK(l.Seen.sureHidden == 2);
    w.Actions.mode = 5;
    purr_world_tick(&w);
    frame(&l, &w, &w, &events);
    PURR_CHECK(l.Seen.shownMine == 10 && l.Seen.hiddenRest == 8 && l.Seen.sureShown == 10);
    frame(&l, &before, &before, &events); // Corrected ownership restores its availability.
    PURR_CHECK(l.Seen.shownMine == 12 && l.Seen.hiddenMine == 10 && l.Seen.sureHidden == 10);
    const Seen seen = l.Seen;
    frame(&l, &before, &before, &events);
    PURR_CHECK(memcmp(&seen, &l.Seen, sizeof seen) == 0);
    purr_local_free(&l); purr_world_free(&w); purr_world_free(&before); purr_event_log_free(&events);
}

// The generated journal prefix; following union slots are intentionally private.
typedef struct owner_prefix { EarlySpawned event; purr_player_id owner; uint32_t present; } owner_prefix;

PURR_TEST(ownership_events_recipient_journals_hide_private_owner_and_validate_metadata)
{
    purr_world w = {0}, other = {0}; purr_local l = {0};
    purr_event_log logs[PURR_GAME_PLAYERS] = {0}, variants[PURR_GAME_PLAYERS] = {0}, empty = {0};
    init(&w, &l, 1);
    w.Actions.mode = 4; w.Actions.privateOwner = true;
    purr_world_copy(&other, &w);
    other.Actions.owner = 1;
    purr_game_api.tick_client_events(&w, NULL, logs, NULL);
    purr_game_api.tick_client_events(&other, NULL, variants, NULL);
    PURR_CHECK(logs[1].size == variants[1].size && logs[1].count == variants[1].count);
    PURR_CHECK(memcmp(logs[1].bytes, variants[1].bytes, logs[1].size) == 0);
    PURR_CHECK(purr_game_api.check_client_events(logs[0].bytes, logs[0].size, NULL, NULL));
    PURR_CHECK(purr_game_api.check_client_events(logs[1].bytes, logs[1].size, NULL, NULL));
    const purr_heard *r = (const purr_heard *)logs[1].bytes;
    PURR_REQUIRE(r && logs[1].size >= sizeof *r + sizeof(owner_prefix));
    owner_prefix prefix;
    memcpy(&prefix, r + 1, sizeof prefix);
    PURR_CHECK(prefix.present == 0 && purr_player_equal(prefix.owner, (purr_player_id){0}));
    uint8_t *bad = malloc(logs[1].size);
    PURR_REQUIRE(bad != NULL);
    memcpy(bad, logs[1].bytes, logs[1].size);
    prefix.present = 2;
    memcpy(bad + sizeof *r, &prefix, sizeof prefix);
    PURR_CHECK(!purr_game_api.check_client_events(bad, logs[1].size, NULL, NULL));
    prefix.present = 0; prefix.owner = purr_player_from_index(0);
    memcpy(bad + sizeof *r, &prefix, sizeof prefix);
    PURR_CHECK(!purr_game_api.check_client_events(bad, logs[1].size, NULL, NULL));
    free(bad);
    purr_local_events(&l, &logs[1]);
    frame(&l, NULL, NULL, &empty); // No current world is needed for the captured event.
    PURR_CHECK(l.Seen.spawnedMine == 0 && l.Seen.spawnedRest == (1 << 5));
    PURR_CHECK(l.Seen.lifecycleAlone == 0);
    for (uint32_t i = 0; i < PURR_GAME_PLAYERS; i++) { purr_event_log_free(&logs[i]); purr_event_log_free(&variants[i]); }
    purr_local_free(&l); purr_world_free(&w); purr_world_free(&other);
}
