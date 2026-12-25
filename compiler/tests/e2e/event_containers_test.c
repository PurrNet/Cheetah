#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "purr_test.h"

static purr_views views;
static void deliver(purr_world *w, purr_local *l, purr_event_log *events)
{
    purr_local_events(l, events);
    purr_frame(w, NULL, 1, NULL, NULL, 1, l, &views);
}

PURR_TEST(event_containers_capture_turn_and_tick_values_and_own_local_copies)
{
    purr_world w = {0}, quiet = {0}; purr_local l = {0}; purr_event_log events = {0};
    purr_world_init(&w, 1.0f / 60); purr_world_init(&quiet, 1.0f / 60); purr_local_init(&l);
    w.Actions.fire = quiet.Actions.fire = 2;
    purr_world_tick_events(&w, NULL, &events); purr_world_tick(&quiet);
    PURR_CHECK(purr_world_hash(&w) == purr_world_hash(&quiet));
    const uint64_t hash = purr_world_hash(&w);
    deliver(&w, &l, &events);
    PURR_CHECK(l.Seen.direct == 72 && l.Seen.rows == 42 && l.Seen.scalar == 2);
    PURR_CHECK(l.Seen.payload == 14 && l.Seen.sure == 32);
    PURR_CHECK(purr_world_hash(&w) == hash);
    purr_text_use(&w.heap, &l.heap);
    PURR_CHECK(purr_str_eq(purr_text_view(l.Seen.title), purr_str_from_cstr("turn")));
    PURR_CHECK(purr_str_eq(purr_text_view(l.Seen.word), purr_str_from_cstr("world")));
    PURR_CHECK(*(const int32_t *)purr_list_at(l.Seen.saved, 0, sizeof(int32_t)) == 21);
    purr_world_free(&w); purr_world_free(&quiet);
    purr_text_use(NULL, &l.heap);
    PURR_CHECK(*(const int32_t *)purr_list_at(l.Seen.saved, 0, sizeof(int32_t)) == 21);
    purr_event_log_free(&events); purr_local_free(&l);
}

PURR_TEST(event_containers_unread_large_fields_add_no_journal_bytes)
{
    purr_world a = {0}, b = {0}; purr_event_log x = {0}, y = {0};
    purr_world_init(&a, 1.0f / 60); purr_world_init(&b, 1.0f / 60);
    a.Actions.fire = b.Actions.fire = 1; b.Actions.grow = 5000;
    purr_world_tick_events(&a, NULL, &x); purr_world_tick_events(&b, NULL, &y);
    PURR_REQUIRE(x.size == y.size);
    PURR_CHECK(x.count == y.count && x.build == y.build && !memcmp(x.bytes, y.bytes, x.size));
    uint32_t at = 0, rows = 0;
    for (const purr_heard *h; (h = purr_event_log_next(&x, &at));) if (h->event == PURR_HEARD_ROWS) rows++;
    PURR_CHECK(rows == 1); // The scalar and container query readers share one record.
    purr_event_log_free(&x); purr_event_log_free(&y); purr_world_free(&a); purr_world_free(&b);
}

PURR_TEST(event_containers_record_survives_source_destruction_and_log_copy)
{
    purr_world w = {0}; purr_local l = {0}; purr_event_log events = {0}, copy = {0};
    purr_world_init(&w, 1.0f / 60); purr_local_init(&l);
    w.Actions.fire = 1; w.Actions.kill = true;
    purr_world_tick_events(&w, NULL, &events);
    uint32_t at = 0;
    for (const purr_heard *h; (h = purr_event_log_next(&events, &at));) purr_event_log_copy(&copy, &events, h, 0);
    purr_event_log_free(&events); purr_world_free(&w);
    purr_world_init(&w, 1.0f / 60);
    deliver(&w, &l, &copy);
    PURR_CHECK(l.Seen.direct == 31 && l.Seen.rows == 0 && l.Seen.deaths == 11);
    purr_event_log_free(&copy); purr_local_free(&l); purr_world_free(&w);
}

PURR_TEST(event_containers_replay_dedup_and_delayed_confirmation)
{
    purr_world w = {0}, before = {0}; purr_local l = {0}; purr_event_log events = {.taken = true}; purr_hearing hearing = {0};
    purr_world_init(&w, 1.0f / 60); purr_local_init(&l); purr_world_copy(&before, &w);
    purr_hearing_init(&hearing, 8, &events);
    for (int repeat = 0; repeat < 2; repeat++) {
        purr_world_copy(&w, &before); w.Actions.fire = 1;
        purr_world_tick_events(&w, NULL, purr_hearing_begin(&hearing, 0));
        purr_hearing_end(&hearing, 0); deliver(&w, &l, &events);
        PURR_CHECK(l.Seen.direct == 31 && l.Seen.sure == 0);
    }
    purr_hearing_confirm(&hearing, 0); deliver(&w, &l, &events);
    PURR_CHECK(l.Seen.direct == 31 && l.Seen.sure == 11);
    purr_hearing_free(&hearing); purr_event_log_free(&events); purr_local_free(&l); purr_world_free(&before); purr_world_free(&w);
}

PURR_TEST(event_containers_chunked_values_and_changed_event_contents)
{
    purr_world w = {0}, before = {0}; purr_local l = {0}; purr_event_log events = {.taken = true}; purr_hearing hearing = {0};
    purr_world_init(&w, 1.0f / 60); purr_local_init(&l); purr_world_copy(&before, &w);
    purr_hearing_init(&hearing, 8, &events);
    for (int repeat = 0; repeat < 2; repeat++) {
        purr_world_copy(&w, &before); w.Actions.fire = 1; w.Actions.readGrow = 5000; w.Actions.payload = 7 + repeat;
        purr_world_tick_events(&w, NULL, purr_hearing_begin(&hearing, 0));
        purr_hearing_end(&hearing, 0); deliver(&w, &l, &events);
        purr_text_use(&w.heap, &l.heap);
        PURR_CHECK(purr_list_count(l.Seen.saved) == 5002);
        PURR_CHECK(*(const int32_t *)purr_list_at(l.Seen.saved, 5001, sizeof(int32_t)) == 4999);
    }
    PURR_CHECK(l.Seen.payload == 15 && l.Seen.direct == 62);
    purr_hearing_free(&hearing); purr_event_log_free(&events); purr_local_free(&l); purr_world_free(&before); purr_world_free(&w);
}

PURR_TEST(event_containers_recipient_privacy_and_checked_variable_tails)
{
    purr_world a = {0}, b = {0}; purr_event_log x[2] = {{0}}, y[2] = {{0}};
    purr_world_init(&a, 1.0f / 60); purr_world_init(&b, 1.0f / 60);
    a.Actions.spawn = b.Actions.spawn = true;
    a.Actions.secret = 0x13572468; b.Actions.secret = 0x24681357;
    purr_game_api.tick_client_events(&a, NULL, x, NULL); purr_game_api.tick_client_events(&b, NULL, y, NULL);
    PURR_REQUIRE(x[1].size == y[1].size);
    PURR_CHECK(!memcmp(x[1].bytes, y[1].bytes, x[1].size));
    for (int player = 0; player < 2; player++) {
        purr_event_log *log = &x[player];
        PURR_REQUIRE(purr_game_api.check_client_events(log->bytes, log->size, NULL, NULL));
        for (uint32_t cut = 1; cut < log->size; cut++) {
            // Record boundaries can be complete valid prefixes; interior truncations cannot.
            if (cut & 7u) PURR_CHECK(!purr_game_api.check_client_events(log->bytes, cut, NULL, NULL));
        }
        uint8_t *bad = malloc(log->size); PURR_REQUIRE(bad != NULL);
        memcpy(bad, log->bytes, log->size);
        if (log->size) bad[log->size - 1u] ^= 0xFFu;
        PURR_CHECK(!purr_game_api.check_client_events(bad, log->size, NULL, NULL));
        free(bad);
        purr_local l = {0}; purr_local_init(&l); deliver(&a, &l, log);
        PURR_CHECK(l.Seen.secret == (player ? 0 : 2 * 0x13572468));
        purr_local_free(&l);
    }
    for (int i = 0; i < 2; i++) { purr_event_log_free(&x[i]); purr_event_log_free(&y[i]); }
    purr_world_free(&a); purr_world_free(&b);
}

PURR_TEST(event_containers_availability_uses_each_endpoints_heap)
{
    purr_world w = {0}; purr_local l = {0}; purr_event_log events = {0};
    purr_world_init(&w, 1.0f / 60); purr_local_init(&l);
    deliver(&w, &l, &events);
    PURR_CHECK(l.Seen.shown == 1);
    w.Actions.fire = 1; w.Actions.kill = true;
    purr_world_tick(&w); deliver(&w, &l, &events);
    PURR_CHECK(l.Seen.hidden == 1 && l.Seen.hiddenRows == 1);
    w.Actions.fire = 0; w.Actions.kill = false; w.Actions.spawn = true;
    purr_world_tick(&w); deliver(&w, &l, &events);
    PURR_CHECK(l.Seen.shown == 2);
    purr_event_log_free(&events); purr_local_free(&l); purr_world_free(&w);
}
