#include <stdlib.h>
#include <string.h>

#include "game.h"
#include "purr_test.h"

static purr_views views;

static purr_entity marker(const purr_world *w)
{
    for (uint32_t i = 0; i < w->entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, i);
        if (purr_has_Marker(w, e)) return e;
    }
    return (purr_entity){0};
}

static void frame(purr_local *local, const purr_world *w, purr_event_log *events)
{
    purr_local_events(local, events);
    purr_frame(w, NULL, 1.0f, NULL, NULL, 1.0f, local, &views);
}

PURR_TEST(visibility_lifecycle_component_transitions)
{
    purr_world full = {0}, partial = {0};
    purr_local local = {0};
    purr_event_log events = {0};
    purr_world_init(&full, 1.0f / 60.0f);
    purr_local_init(&local);
    const purr_entity e = marker(&full);
    PURR_REQUIRE(purr_game_api.hear_arrived && purr_game_api.hear_visibility);
    purr_game_api.hear_arrived(&full, NULL, &events);
    frame(&local, &full, &events);
    PURR_CHECK(local.Observed.shown == 1 && local.Observed.detailsShown == 1);
    PURR_CHECK(local.Observed.verifiedShown == 7 && local.Observed.spawned == 0);
    PURR_CHECK(purr_get_Marker_local(&local, e).seen == 1);
    purr_game_api.hear_arrived(&full, &full, &events);
    PURR_CHECK(events.count == 0);

    purr_world_copy(&partial, &full);
    partial.Actions.next = 1;
    purr_world_tick(&partial);
    PURR_REQUIRE(!purr_has_Details(&partial, e));
    purr_game_api.hear_visibility(&partial, &full, NULL, 0, &events);
    frame(&local, &partial, &events);
    PURR_CHECK(local.Observed.detailsHidden == 1 && local.Observed.hidden == 0);
    PURR_CHECK(local.Observed.lastSecret == 84 && local.Observed.hiddenRows == 77);
    PURR_CHECK(local.Observed.withoutShown == 1 && local.Observed.shownRows == 0);
    PURR_CHECK(local.Observed.shown == 1 && local.Observed.forgotten == 0);

    purr_game_api.hear_visibility(&full, &partial, NULL, 0, &events);
    frame(&local, &full, &events);
    PURR_CHECK(local.Observed.detailsShown == 2 && local.Observed.withoutHidden == 1);
    PURR_CHECK(local.Observed.shown == 1 && purr_get_Marker_local(&local, e).seen == 1);
    purr_game_api.hear_visibility(&full, &full, NULL, 0, &events);
    PURR_CHECK(events.count == 0);

    purr_game_api.hear_visibility(NULL, &full, NULL, 0, &events);
    frame(&local, NULL, &events);
    PURR_CHECK(local.Observed.hidden == 7 && local.Observed.detailsHidden == 2);
    PURR_CHECK(local.Observed.destroyed == 0 && local.Observed.forgotten == 1);
    purr_game_api.hear_arrived(&full, NULL, &events);
    frame(&local, &full, &events);
    PURR_CHECK(local.Observed.shown == 2 && purr_get_Marker_local(&local, e).seen == 1);

    purr_world_free(&partial);
    purr_world_copy(&partial, &full);
    partial.Actions.next = 3;
    purr_world_tick(&partial);
    purr_game_api.hear_visibility(&partial, &full, &e, 1, &events);
    PURR_CHECK(events.count == 0); // Genuine destruction is never fabricated as Hidden or Destroyed.
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&partial);
    purr_world_free(&full);
}

PURR_TEST(visibility_lifecycle_structural_changes)
{
    purr_world world = {0};
    purr_local local = {0};
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_game_api.hear_arrived(&world, NULL, &events);
    frame(&local, &world, &events);
    world.Actions.next = 1;
    purr_world_tick_events(&world, NULL, &events);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.detailsHidden == 1 && local.Observed.withoutShown == 1);
    PURR_CHECK(local.Observed.hiddenRows == 77); // Last delivered permitted query snapshot.
    world.Actions.next = 2;
    purr_world_tick_events(&world, NULL, &events);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.detailsShown == 2 && local.Observed.withoutHidden == 1);
    PURR_CHECK(local.Observed.lastSecret == 106 && local.Observed.shown == 1);
    purr_world_tick_events(&world, NULL, &events); // Replacing an existing component is no availability change.
    PURR_CHECK(events.count == 0);
    world.Actions.next = 4;
    purr_world_tick_events(&world, NULL, &events);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.spawned == 8 && local.Observed.shown == 2);
    PURR_CHECK(local.Observed.detailsShown == 3 && local.Observed.verifiedShown == 15);
    world.Actions.next = 3;
    purr_world_tick_events(&world, NULL, &events);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.destroyed == 15 && local.Observed.hidden == 0);
    PURR_CHECK(local.Observed.detailsHidden == 1 && local.Observed.forgotten == 2);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(visibility_lifecycle_replay_discovers_new_listener)
{
    purr_world full = {0}, partial = {0};
    purr_local local = {0};
    purr_event_log events = {.taken = true};
    purr_hearing hearing = {0};
    purr_world_init(&full, 1.0f / 60.0f);
    purr_world_copy(&partial, &full);
    partial.Actions.next = 1;
    purr_world_tick(&partial);
    purr_local_init(&local);
    purr_hearing_init(&hearing, 4, &events);
    purr_game_api.hear_arrived(&partial, NULL, purr_hearing_begin(&hearing, 17));
    purr_hearing_end(&hearing, 17);
    frame(&local, &partial, &events);
    PURR_CHECK(local.Observed.shown == 1 && local.Observed.detailsShown == 0);

    // Same tick/entity/event, but correction makes another listener eligible.
    // Marker presentation stays initialized once; Details initializes late.
    purr_game_api.hear_arrived(&full, NULL, purr_hearing_begin(&hearing, 17));
    purr_hearing_end(&hearing, 17);
    frame(&local, &full, &events);
    PURR_CHECK(local.Observed.shown == 1 && local.Observed.detailsShown == 1);
    purr_game_api.hear_arrived(&full, NULL, purr_hearing_begin(&hearing, 17));
    purr_hearing_end(&hearing, 17);
    PURR_CHECK(events.count == 0);
    purr_hearing_confirm(&hearing, 17);
    frame(&local, &full, &events);
    PURR_CHECK(local.Observed.verifiedShown == 7 && local.Observed.shown == 1);
    purr_hearing_free(&hearing);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&partial);
    purr_world_free(&full);
}

PURR_TEST(visibility_lifecycle_same_tick_toggles_preserve_final_resources)
{
    purr_world base = {0}, world = {0};
    purr_local local = {0};
    purr_event_log events = {.taken = true};
    purr_hearing hearing = {0};
    purr_world_init(&base, 1.0f / 60.0f);
    base.Actions.next = 1;
    purr_world_tick(&base); // Details is initially unavailable.
    purr_local_init(&local);
    frame(&local, &base, &events);
    purr_hearing_init(&hearing, 4, &events);
    for (int replay = 0; replay < 2; replay++) {
        purr_world_copy(&world, &base);
        world.Actions.next = 10; // Add, Remove, Add inside one tick.
        purr_world_tick_events(&world, NULL, purr_hearing_begin(&hearing, 17));
        purr_hearing_end(&hearing, 17);
        frame(&local, &world, &events);
        PURR_CHECK(purr_has_Details(&world, marker(&world)) && local.Observed.active == 1);
        PURR_CHECK(local.Observed.detailsShown == 1 && local.Observed.detailsHidden == 0);
    }
    purr_hearing_free(&hearing);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&base);
}

PURR_TEST(visibility_lifecycle_corrected_conceal_restores_resources)
{
    purr_world base = {0}, world = {0};
    purr_local local = {0};
    purr_event_log events = {.taken = true};
    purr_hearing hearing = {0};
    purr_world_init(&base, 1.0f / 60.0f);
    base.Actions.next = 1;
    purr_world_tick(&base);
    purr_local_init(&local);
    frame(&local, &base, &events);
    purr_hearing_init(&hearing, 4, &events);
    purr_world_copy(&world, &base);
    world.Actions.next = 12;
    purr_world_tick_events(&world, NULL, purr_hearing_begin(&hearing, 16));
    purr_hearing_end(&hearing, 16);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.active == 1);
    // A predicted removal was shown, then disappears from this tick's replay.
    purr_world_copy(&base, &world);
    world.Actions.next = 1;
    purr_world_tick_events(&world, NULL, purr_hearing_begin(&hearing, 17));
    purr_hearing_end(&hearing, 17);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.active == 0);
    purr_world_copy(&world, &base);
    world.Actions.next = 0;
    purr_world_tick_events(&world, NULL, purr_hearing_begin(&hearing, 17));
    purr_hearing_end(&hearing, 17);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.active == 1 && local.Observed.detailsShown == 2);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.active == 1 && local.Observed.detailsShown == 2);
    purr_hearing_free(&hearing);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
    purr_world_free(&base);
}

PURR_TEST(visibility_lifecycle_verified_endpoints_keep_their_query_snapshots)
{
    purr_world full = {0}, partial = {0}, revealed = {0};
    purr_local local = {0};
    purr_event_log events = {0};
    purr_world_init(&full, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_frame(&full, NULL, 1, &full, NULL, 1, &local, &views);
    purr_world_copy(&partial, &full);
    partial.Actions.next = 1;
    purr_world_tick(&partial);
    purr_frame(&partial, NULL, 1, &full, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.active == 0 && local.Observed.verifiedActive == 1);
    PURR_CHECK(local.Observed.hiddenRows == 77 && local.Observed.verifiedHiddenRows == 0);
    purr_frame(&partial, NULL, 1, &partial, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.verifiedActive == 0 && local.Observed.verifiedHiddenRows == 77);
    purr_world_copy(&revealed, &partial);
    revealed.Actions.next = 2;
    purr_world_tick(&revealed);
    purr_frame(&revealed, NULL, 1, &partial, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.active == 1 && local.Observed.verifiedActive == 0);
    PURR_CHECK(local.Observed.verifiedShownRows == 77);
    purr_frame(&revealed, NULL, 1, &revealed, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.verifiedActive == 1 && local.Observed.verifiedShownRows == 176);
    purr_frame(&revealed, NULL, 1, &revealed, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.verifiedShownRows == 176 && local.Observed.verifiedHiddenRows == 77);
    // A known genuine death must remain known while verified presentation lags.
    revealed.Actions.next = 3;
    purr_world_tick_events(&revealed, NULL, &events);
    purr_local_events(&local, &events);
    purr_frame(&revealed, NULL, 1, &full, NULL, 1, &local, &views);
    const int hidden = local.Observed.verifiedHiddenRows;
    purr_frame(&revealed, NULL, 1, &revealed, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.verifiedHiddenRows == hidden);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&revealed);
    purr_world_free(&partial);
    purr_world_free(&full);
}

PURR_TEST(visibility_lifecycle_predicted_death_without_matching_destroyed_listener)
{
    purr_world world = {0};
    purr_local local = {0};
    purr_event_log events = {.taken = true};
    purr_hearing hearing = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    frame(&local, &world, &events);
    purr_hearing_init(&hearing, 4, &events);
    world.Actions.next = 13; // Ghost matches no local Destroyed listener.
    const uint32_t tick = (uint32_t)world.Time.tick;
    purr_world_tick_events(&world, NULL, purr_hearing_begin(&hearing, tick));
    purr_hearing_end(&hearing, tick);
    frame(&local, &world, &events);
    PURR_CHECK(local.Observed.ghostHidden == 0 && local.Observed.destroyed == 0);
    purr_hearing_free(&hearing);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(visibility_lifecycle_local_pack_excludes_endpoints_and_rebuild_prepares_again)
{
    purr_world world = {0};
    purr_local local = {0}, restored = {0};
    purr_event_log events = {0};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    frame(&local, &world, &events);
    PURR_CHECK(local.purr_available_predicted && local.purr_available_verified);
    const uint64_t hash = purr_world_hash(&world);
    const uint32_t size = purr_local_pack(&local, NULL, 0);
    uint8_t *bytes = malloc(size);
    PURR_REQUIRE(bytes != NULL);
    PURR_CHECK(purr_local_pack(&local, bytes, size) == size);
    const purr_local *header = (const purr_local *)bytes;
    PURR_CHECK(!header->purr_available_predicted && !header->purr_available_verified
               && !header->purr_available_causes.bytes);
    PURR_CHECK(purr_local_unpack(&restored, bytes, size));
    PURR_CHECK(!restored.purr_available_predicted && !restored.purr_available_verified);
    frame(&restored, &world, &events);
    PURR_CHECK(restored.Observed.shown == 2 && restored.Observed.detailsShown == 2 && restored.Observed.active == 1);
    frame(&restored, &world, &events);
    PURR_CHECK(restored.Observed.shown == 2 && restored.Observed.detailsShown == 2);
    PURR_CHECK(purr_world_hash(&world) == hash);
    free(bytes);
    purr_event_log_free(&events);
    purr_local_free(&restored);
    purr_local_free(&local);
    purr_world_free(&world);
}

PURR_TEST(visibility_lifecycle_cancelled_predicted_cause_does_not_suppress_later_hide)
{
    purr_world base = {0}, alive = {0}, hidden = {0};
    purr_local local = {0};
    purr_event_log events = {.taken = true};
    purr_hearing hearing = {0};
    purr_world_init(&base, 1.0f / 60.0f);
    purr_local_init(&local);
    purr_frame(&base, NULL, 1, &base, NULL, 1, &local, &views);
    purr_hearing_init(&hearing, 4, &events);
    purr_world_copy(&alive, &base);
    alive.Actions.next = 3;
    purr_world_tick_events(&alive, NULL, purr_hearing_begin(&hearing, 0));
    purr_hearing_end(&hearing, 0);
    // The predicted death is canceled before this presentation endpoint.
    purr_world_copy(&alive, &base);
    alive.Time.tick = 1;
    purr_local_events(&local, &events);
    purr_frame(&alive, NULL, 1, &base, NULL, 1, &local, &views);
    PURR_CHECK(local.purr_available_causes.count != 0 && local.Observed.active == 1);
    purr_frame(&alive, NULL, 1, &alive, NULL, 1, &local, &views);
    PURR_CHECK(local.purr_available_causes.count == 0);
    // No death event: the same live handle is now concealed authoritatively.
    purr_world_copy(&hidden, &alive);
    hidden.Actions.next = 3;
    purr_world_tick(&hidden);
    purr_frame(&hidden, NULL, 1, &hidden, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.hidden == 7 && local.Observed.detailsHidden == 1);
    purr_hearing_free(&hearing);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&hidden);
    purr_world_free(&alive);
    purr_world_free(&base);
}

PURR_TEST(visibility_lifecycle_bulk_duplicate_causes_and_cancelled_prediction)
{
    enum { count = 4096 };
    purr_world world = {0}, before = {0};
    purr_local local = {0};
    purr_event_log events = {0}, direct = {0};
    purr_entity *destroyed = malloc(count * sizeof *destroyed);
    PURR_REQUIRE(destroyed != NULL);
    purr_world_init(&world, 1.0f / 60.0f);
    world.Actions.next = 19;
    world.Actions.count = count;
    purr_world_tick(&world);
    purr_world_copy(&before, &world);
    uint32_t found = 0;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Ghost(&world, e) && purr_get_Ghost(&world, e).id >= 100) destroyed[count - ++found] = e;
    }
    PURR_REQUIRE(found == count && !purr_entity_equal(destroyed[0], destroyed[count - 1]));
    purr_local_init(&local);
    frame(&local, &world, &events);
    world.Actions.next = 20;
    purr_world_tick_events(&world, NULL, &events);
    PURR_REQUIRE(events.count == count);
    const uint32_t original_size = events.size;
    for (uint32_t at = 0; at < original_size;) {
        purr_heard *r = (purr_heard *)(events.bytes + at);
        const uint32_t size = r->size;
        r->as = PURR_HEARD_PREDICTED;
        purr_heard duplicate = *r;
        duplicate.as = PURR_HEARD_VERIFIED;
        *purr_event_log_push(&events, sizeof duplicate, events.build) = duplicate;
        at += size;
    }
    // This guessed cause is canceled: the confirmed endpoint still has Marker.
    purr_heard *cancelled = purr_event_log_push(&events, sizeof *cancelled, events.build);
    cancelled->event = PURR_HEARD_DESTROYED_CAUSE;
    cancelled->tick = (uint32_t)world.Time.tick - 1u;
    cancelled->target = marker(&world);
    cancelled->as = PURR_HEARD_PREDICTED;
    purr_local_events(&local, &events);
    purr_frame(&world, NULL, 1, &world, NULL, 1, &local, &views);
    PURR_CHECK(local.Observed.ghostHidden == 0 && local.purr_available_causes.count == 0);
    PURR_CHECK(purr_has_Marker(&world, marker(&world)) && local.Observed.shown == 1);
    // Callback input may arrive in arbitrary order and remains caller-owned.
    const purr_entity first = destroyed[0], last = destroyed[count - 1];
    purr_game_api.hear_visibility(&world, &before, destroyed, count, &direct);
    PURR_CHECK(direct.count == 0);
    PURR_CHECK(purr_entity_equal(destroyed[0], first) && purr_entity_equal(destroyed[count - 1], last));
    free(destroyed);
    purr_event_log_free(&direct);
    purr_event_log_free(&events);
    purr_local_free(&local);
    purr_world_free(&before);
    purr_world_free(&world);
}

static bool contains_value(const purr_event_log *log, const int32_t value)
{
    for (uint32_t at = 0; at + sizeof value <= log->size; at++) {
        if (memcmp(log->bytes + at, &value, sizeof value) == 0) return true;
    }
    return false;
}

static void same_journal(const purr_event_log *a, const purr_event_log *b)
{
    PURR_REQUIRE(a->size == b->size);
    PURR_CHECK(a->count == b->count && a->build == b->build);
    PURR_CHECK(!a->size || memcmp(a->bytes, b->bytes, a->size) == 0);
    PURR_CHECK(purr_hash(a->bytes, a->size) == purr_hash(b->bytes, b->size));
}

PURR_TEST(visibility_lifecycle_private_spawn_values_do_not_fingerprint_journals)
{
    for (int ghost = 0; ghost < 2; ghost++) {
        purr_world base = {0}, a = {0}, b = {0};
        purr_event_log events_a[2] = {{0}}, events_b[2] = {{0}};
        purr_world_init(&base, 1.0f / 60.0f);
        base.Actions.player = purr_player_from_index(0);
        base.Actions.next = 5;
        purr_world_tick(&base);
        const purr_entity e = marker(&base);
        purr_world_copy(&a, &base);
        purr_world_copy(&b, &base);
        PURR_REQUIRE(purr_set_Details(&a, e, (Details){.secret = 111}));
        PURR_REQUIRE(purr_set_Details(&b, e, (Details){.secret = 222}));
        a.Actions.next = b.Actions.next = ghost ? 15 : 14;
        purr_game_api.tick_client_events(&a, NULL, events_a, NULL);
        purr_game_api.tick_client_events(&b, NULL, events_b, NULL);
        const purr_player_id recipient = purr_player_from_index(1);
        PURR_CHECK(purr_game_api.client_hash(&a, recipient) == purr_game_api.client_hash(&b, recipient));
        PURR_CHECK(purr_game_api.client_hash(&a, purr_player_from_index(0)) != purr_game_api.client_hash(&b, purr_player_from_index(0)));
        same_journal(&events_a[1], &events_b[1]);
        if (!ghost) PURR_CHECK(events_a[1].count != 0);
        a.Actions.next = b.Actions.next = ghost ? 16 : 6;
        purr_game_api.tick_client_events(&a, NULL, events_a, NULL);
        purr_game_api.tick_client_events(&b, NULL, events_b, NULL);
        same_journal(&events_a[1], &events_b[1]);
        PURR_CHECK(purr_game_api.check_client_events(events_a[1].bytes, events_a[1].size, NULL, NULL));
        if (ghost) {
            // No eligible local Destroyed listener: even the private cause's
            // birth identity must not fingerprint the concealed Details value.
            PURR_REQUIRE(events_a[1].count == 1 && events_a[1].size == sizeof(purr_heard));
            PURR_CHECK(((const purr_heard *)events_a[1].bytes)->event == PURR_HEARD_DESTROYED_CAUSE);
        }
        for (int i = 0; i < 2; i++) { purr_event_log_free(&events_a[i]); purr_event_log_free(&events_b[i]); }
        purr_world_free(&b);
        purr_world_free(&a);
        purr_world_free(&base);
    }
}

PURR_TEST(visibility_lifecycle_private_policy_and_resident_do_not_enter_journals)
{
    purr_world base = {0}, a = {0}, b = {0};
    purr_event_log events_a[2] = {{0}}, events_b[2] = {{0}};
    purr_world_init(&base, 1.0f / 60.0f);
    base.Actions.player = purr_player_from_index(0);
    base.Actions.next = 5;
    purr_world_tick(&base);
    base.Actions.next = 17;
    purr_world_tick(&base);
    const purr_entity e = marker(&base);
    purr_world_copy(&a, &base);
    purr_world_copy(&b, &base);
    PURR_REQUIRE(purr_set_Details(&a, e, (Details){.secret = 111}));
    PURR_REQUIRE(purr_set_Details(&b, e, (Details){.secret = 222}));
    a.JournalCache.state.stamp = 111;
    a.JournalCache.state.digest = UINT64_C(0x5555555555555555);
    b.JournalCache.state.stamp = 222;
    b.JournalCache.state.digest = UINT64_C(0xAAAAAAAAAAAAAAAA);
    purr_entity scene = {0};
    for (uint32_t i = 0; i < base.entities.next_unused; i++) {
        const purr_entity candidate = purr_entity_in_slot(&base.entities, i);
        if (purr_has_JournalScene(&base, candidate)) scene = candidate;
    }
    PURR_REQUIRE(!purr_entity_is_null(scene));
    a.Actions.next = b.Actions.next = 21;
    a.Actions.count = 1;
    purr_world_tick(&a);
    purr_world_tick(&b);
    a.Actions.count = b.Actions.count = 0;
    a.Actions.next = b.Actions.next = 17;
    purr_game_api.tick_client_events(&a, NULL, events_a, NULL);
    purr_game_api.tick_client_events(&b, NULL, events_b, NULL);
    // Player 1 sees the same public scene value; membership of player 0 and
    // opaque resident state differ, including scene snapshots in query rows.
    PURR_REQUIRE(events_a[1].count != 0);
    same_journal(&events_a[1], &events_b[1]);
    PURR_CHECK(purr_game_api.client_hash(&a, purr_player_from_index(1)) == purr_game_api.client_hash(&b, purr_player_from_index(1)));
    a.Actions.next = b.Actions.next = 18;
    purr_game_api.tick_client_events(&a, NULL, events_a, NULL);
    purr_game_api.tick_client_events(&b, NULL, events_b, NULL);
    PURR_REQUIRE(events_a[1].count != 0);
    same_journal(&events_a[1], &events_b[1]);
    for (int i = 0; i < 2; i++) { purr_event_log_free(&events_a[i]); purr_event_log_free(&events_b[i]); }
    purr_world_free(&b);
    purr_world_free(&a);
    purr_world_free(&base);
}

PURR_TEST(visibility_lifecycle_authoritative_recipient_journals)
{
    purr_world world = {0};
    purr_local local[2] = {{0}};
    purr_event_log events[2] = {{0}};
    purr_world_init(&world, 1.0f / 60.0f);
    for (int i = 0; i < 2; i++) purr_local_init(&local[i]);
    world.Actions.player = purr_player_from_index(0);
    world.Actions.next = 5;
    purr_world_tick(&world); // Existing Details is private to player 0.
    PURR_REQUIRE(purr_game_api.tick_client_events && purr_game_api.check_client_events);
    const int before = world.Time.tick;
    world.Actions.next = 4;
    purr_game_api.tick_client_events(&world, NULL, events, NULL);
    PURR_CHECK(world.Time.tick == before + 1); // One authoritative tick, regardless of recipient count.
    for (int i = 0; i < 2; i++) {
        uint32_t build = 0, count = 0;
        PURR_CHECK(purr_game_api.check_client_events(events[i].bytes, events[i].size, &build, &count));
        PURR_CHECK(build == events[i].build && count == events[i].count);
        for (uint32_t cut = 1; cut < events[i].size; cut++) {
            PURR_CHECK(!purr_game_api.check_client_events(events[i].bytes, cut, &build, &count));
        }
        purr_heard *first = (purr_heard *)events[i].bytes;
        const uint64_t handlers = first->handlers;
        first->handlers |= UINT64_C(1) << 63;
        PURR_CHECK(!purr_game_api.check_client_events(events[i].bytes, events[i].size, &build, &count));
        first->handlers = handlers;
    }
    PURR_CHECK(!contains_value(&events[1], 0x13572468)); // No private query row or unused union slot.
    for (int i = 0; i < 2; i++) frame(&local[i], &world, &events[i]);
    PURR_CHECK(local[0].Observed.spawned == 8 && local[1].Observed.spawned == 8);
    PURR_CHECK(local[0].Observed.publicRows == 15 && local[1].Observed.publicRows == 15);
    PURR_CHECK(local[0].Observed.privateRows == 0x13572468 + 88 && local[1].Observed.privateRows == 88);
    PURR_CHECK(local[0].Observed.absentRows == 0 && local[1].Observed.absentRows == 7);

    world.Actions.next = 6;
    purr_game_api.tick_client_events(&world, NULL, events, NULL);
    PURR_CHECK(!contains_value(&events[1], 0x13572468 + 1000));
    for (int i = 0; i < 2; i++) {
        uint32_t build = 0, count = 0;
        PURR_CHECK(purr_game_api.check_client_events(events[i].bytes, events[i].size, &build, &count));
        const uint32_t size = events[i].size;
        for (uint32_t cut = 1; cut < sizeof(purr_heard) && cut < size; cut++) {
            PURR_CHECK(!purr_game_api.check_client_events(events[i].bytes, cut, &build, &count));
        }
        if (size) {
            const uint8_t first = events[i].bytes[0];
            events[i].bytes[0] = 0;
            PURR_CHECK(!purr_game_api.check_client_events(events[i].bytes, size, &build, &count));
            events[i].bytes[0] = first;
        }
        frame(&local[i], &world, &events[i]);
    }
    // The match's Destroyed handler changed both values before journaling.
    PURR_CHECK(local[0].Observed.destroyed == 215 && local[1].Observed.destroyed == 215);
    PURR_CHECK(local[0].Observed.destroyedDetails == 0x13572468 + 1000 + 1088);
    PURR_CHECK(local[1].Observed.destroyedDetails == 1088 && local[1].Observed.withoutDestroyed == 107);
    for (int i = 0; i < 2; i++) { purr_local_free(&local[i]); purr_event_log_free(&events[i]); }
    purr_world_free(&world);
}

PURR_TEST(visibility_lifecycle_hidden_destruction_is_not_journaled)
{
    purr_world world = {0};
    purr_event_log events[2] = {{0}};
    purr_world_init(&world, 1.0f / 60.0f);
    const purr_entity e = marker(&world);
    world.Actions.next = 7;
    purr_world_tick(&world);
    world.Actions.next = 6;
    purr_game_api.tick_client_events(&world, NULL, events, NULL);
    PURR_CHECK(events[0].count == 0 && events[1].count == 0);
    PURR_CHECK(!purr_entity_alive(&world.entities, e));
    for (int i = 0; i < 2; i++) purr_event_log_free(&events[i]);
    purr_world_free(&world);
}

PURR_TEST(visibility_lifecycle_destruction_cause_uses_event_time_visibility)
{
    for (int reveal = 0; reveal < 2; reveal++) {
        purr_world world = {0};
        purr_event_log events[2] = {{0}};
        purr_world_init(&world, 1.0f / 60.0f);
        const purr_entity target = marker(&world);
        if (reveal) { world.Actions.next = 7; purr_world_tick(&world); }
        world.Actions.next = reveal ? 9 : 8;
        purr_game_api.tick_client_events(&world, NULL, events, NULL);
        PURR_CHECK(!purr_entity_alive(&world.entities, target));
        for (int player = 0; player < 2; player++) {
            uint32_t at = 0, causes = 0;
            for (const purr_heard *h; (h = purr_event_log_next(&events[player], &at));) {
                if (h->event != PURR_HEARD_DESTROYED_CAUSE) continue;
                PURR_CHECK(purr_entity_equal(h->target, target)
                           && h->handlers == 0 && h->wants == 0);
                causes++;
            }
            PURR_CHECK(causes == (uint32_t)reveal);
            PURR_CHECK(purr_game_api.check_client_events(events[player].bytes, events[player].size, NULL, NULL));
            purr_event_log_free(&events[player]);
        }
        purr_world_free(&world);
    }
}

// Mirrors this fixture's EarlySpawned union and scene-query row layout. These are
// private generated records: field offsets, rather than guessed byte patterns,
// let the test spoil each representation without reading it as a typed value.
typedef struct received_spawn_payload {
    EarlySpawned event;
    JournalScene scene;
    Marker marker;
    JournalCache cache;
} received_spawn_payload;

typedef struct received_scene_row {
    purr_entity entity;
    JournalScene scene;
} received_scene_row;

static void reject_journal_byte(purr_event_log *log, const size_t offset, const uint8_t bad)
{
    PURR_REQUIRE(offset < log->size);
    const uint8_t saved = log->bytes[offset];
    log->bytes[offset] = bad;
    PURR_CHECK(!purr_game_api.check_client_events(log->bytes, log->size, NULL, NULL));
    log->bytes[offset] = saved;
    PURR_CHECK(purr_game_api.check_client_events(log->bytes, log->size, NULL, NULL));
}

PURR_TEST(visibility_lifecycle_received_plain_values_are_checked_before_casts)
{
    purr_world world = {0};
    purr_local local = {0};
    purr_event_log events[2] = {{0}};
    purr_world_init(&world, 1.0f / 60.0f);
    purr_local_init(&local);
    world.Actions.next = 17;
    purr_game_api.tick_client_events(&world, NULL, events, NULL);
    purr_event_log *const log = &events[0];
    PURR_REQUIRE(purr_game_api.check_client_events(log->bytes, log->size, NULL, NULL));
    uint32_t at = 0;
    bool checked_payload = false, checked_rows = false;
    for (const purr_heard *h; (h = purr_event_log_next(log, &at));) {
        const size_t payload = at - h->size + sizeof *h;
        if (h->event != PURR_HEARD_ROWS && (h->wants & PURR_HEARD_LIFECYCLE)) {
            PURR_REQUIRE(h->size >= ((sizeof *h + sizeof(received_spawn_payload) + 7u) & ~(size_t)7u));
            const size_t cache = payload + offsetof(received_spawn_payload, cache);
            reject_journal_byte(log, cache + offsetof(JournalCache, ready), 2);
            reject_journal_byte(log, cache + offsetof(JournalCache, ready), 255);
            // The handler forwards the complete singleton to JournalItemCount.
            // A forged List offset must fail here, before that helper can read it.
            reject_journal_byte(log, cache + offsetof(JournalCache, items), 16);
            reject_journal_byte(log, cache + offsetof(JournalCache, state), 1);
            reject_journal_byte(log, cache + offsetof(JournalCache, state) + offsetof(purr_resident, stamp), 1);
            const size_t scene = payload + offsetof(received_spawn_payload, scene);
            reject_journal_byte(log, scene + offsetof(JournalScene, bits) + offsetof(JournalBits, allowed) + 1u, 2);
            checked_payload = true;
        } else if (h->event == PURR_HEARD_ROWS && h->same
                   && h->size == ((sizeof *h + h->same * sizeof(received_scene_row) + 7u) & ~UINT64_C(7))) {
            const size_t scene = payload + offsetof(received_scene_row, scene);
            reject_journal_byte(log, scene + offsetof(JournalScene, bits) + offsetof(JournalBits, allowed) + 1u, 255);
            checked_rows = true;
        }
    }
    PURR_CHECK(checked_payload && checked_rows);
    frame(&local, &world, log); // Unchanged legitimate bytes still dispatch safely.
    for (int i = 0; i < 2; i++) purr_event_log_free(&events[i]);
    purr_local_free(&local);
    purr_world_free(&world);
}
