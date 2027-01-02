#include <string.h>

#include "purr/events.h"
#include "purr_test.h"

// What a client remembers of the ticks it ran (purr/events.h): each event is heard once however often its tick runs, and again as verified once confirmed.

#define BUILD 7u

static void sent(purr_event_log *run, const uint16_t event, const uint32_t index, const uint64_t same,
                 const uint8_t wants)
{
    purr_heard *heard = purr_event_log_push(run, (uint32_t)sizeof *heard + 4u, BUILD);
    heard->event = event;
    heard->target = (purr_entity){index, index ? 1u : 0u};
    heard->same = same;
    heard->wants = wants;
}

static uint32_t count(const purr_event_log *log, const uint8_t as, const uint16_t event)
{
    uint32_t n = 0, at = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(log, &at));) {
        if (heard->as == as && (!event || heard->event == event)) n++;
    }
    return n;
}

static const uint8_t BOTH = PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED;

PURR_TEST(events_a_tick_run_again_says_nothing_twice)
{
    purr_event_log out = {.taken = true};
    purr_hearing h = {0};
    purr_hearing_init(&h, 8, &out);

    purr_event_log *run = purr_hearing_begin(&h, 5);
    PURR_REQUIRE(run != NULL);
    sent(run, 1, 10, 0xA, BOTH);
    sent(run, 2, 0, 0xB, BOTH);
    purr_hearing_end(&h, 5);
    PURR_CHECK(out.count == 2 && count(&out, PURR_HEARD_PREDICTED, 0) == 2);
    purr_event_log_clear(&out);

    run = purr_hearing_begin(&h, 5);
    sent(run, 1, 10, 0xA, BOTH);
    sent(run, 3, 10, 0xC, BOTH);
    purr_hearing_end(&h, 5);
    PURR_CHECK(out.count == 1 && count(&out, PURR_HEARD_PREDICTED, 3) == 1);
    purr_event_log_clear(&out);

    run = purr_hearing_begin(&h, 5);
    sent(run, 1, 10, 0xA, BOTH);
    sent(run, 2, 0, 0xB, BOTH);
    purr_hearing_end(&h, 5);
    PURR_CHECK(out.count == 0);

    purr_hearing_confirm(&h, 5);
    PURR_CHECK(out.count == 2 && count(&out, PURR_HEARD_VERIFIED, 1) == 1 && count(&out, PURR_HEARD_VERIFIED, 2) == 1);
    purr_hearing_confirm(&h, 5);
    PURR_CHECK(out.count == 2);
    purr_hearing_free(&h);
    purr_event_log_free(&out);
}

PURR_TEST(events_alike_in_one_tick_are_each_heard_once)
{
    purr_event_log out = {.taken = true};
    purr_hearing h = {0};
    purr_hearing_init(&h, 8, &out);
    purr_event_log *run = purr_hearing_begin(&h, 3);
    sent(run, 1, 10, 0xA, PURR_HEARD_PREDICTED);
    sent(run, 1, 10, 0xA, PURR_HEARD_PREDICTED);
    purr_hearing_end(&h, 3);
    PURR_CHECK(out.count == 2);
    purr_event_log_clear(&out);
    run = purr_hearing_begin(&h, 3);
    for (int i = 0; i < 3; i++) sent(run, 1, 10, 0xA, PURR_HEARD_PREDICTED);
    purr_hearing_end(&h, 3);
    PURR_CHECK(out.count == 1);
    purr_event_log_clear(&out);
    purr_hearing_confirm(&h, 3);
    PURR_CHECK(out.count == 0);
    run = purr_hearing_begin(&h, 4);
    sent(run, 1, 10, 0xA, PURR_HEARD_PREDICTED);
    purr_hearing_end(&h, 4);
    PURR_CHECK(out.count == 1);
    purr_hearing_free(&h);
    purr_event_log_free(&out);
}

PURR_TEST(events_targets_use_full_permanent_identity)
{
    purr_event_log out = {.taken = true};
    purr_hearing h = {0};
    purr_hearing_init(&h, 8, &out);
    purr_event_log *run = purr_hearing_begin(&h, 9);
    sent(run, 1, 10, 0xA, PURR_HEARD_PREDICTED);
    sent(run, 1, 11, 0xA, PURR_HEARD_PREDICTED);
    purr_hearing_end(&h, 9);
    PURR_CHECK(out.count == 2);
    purr_event_log_clear(&out);

// Changing old presentation metadata cannot change identity; a new target with the same metadata is distinct.
    run = purr_hearing_begin(&h, 9);
    sent(run, 1, 10, 0xA, PURR_HEARD_PREDICTED);
    sent(run, 1, 12, 0xA, PURR_HEARD_PREDICTED);
    sent(run, 1, 11, 0xA, PURR_HEARD_PREDICTED);
    purr_hearing_end(&h, 9);
    PURR_CHECK(out.count == 1);
    uint32_t at = 0;
    const purr_heard *heard = purr_event_log_next(&out, &at);
    PURR_CHECK(heard && purr_entity_equal(heard->target, (purr_entity){12, 1}) && heard->tick == 9);
    purr_hearing_free(&h);
    purr_event_log_free(&out);
}

PURR_TEST(events_nobody_takes_are_not_recorded)
{
    purr_event_log out = {0};
    purr_hearing h = {0};
    purr_hearing_init(&h, 8, &out);
    PURR_CHECK(purr_hearing_begin(&h, 1) == NULL);
    out.taken = true;
    purr_event_log *run = purr_hearing_begin(&h, 1);
    PURR_REQUIRE(run != NULL);
    sent(run, 1, 0, 0xA, BOTH);
    purr_hearing_end(&h, 1);
    PURR_CHECK(out.count == 1);
    purr_hearing_skip_to(&h, 4);
    purr_hearing_confirm(&h, 1);
    PURR_CHECK(out.count == 1);
    // However far the ticks of one update go: a host that takes each update's hears them all
    PURR_CHECK(purr_hearing_begin(&h, 100000) != NULL);
    purr_hearing_end(&h, 100000);
    PURR_CHECK(out.count == 1 && out.taken);
    for (uint32_t i = 0; i < PURR_HEARD_UPDATES; i++) purr_event_log_waits(&out);
    PURR_CHECK(out.count == 1 && purr_hearing_begin(&h, 100001) != NULL);
    purr_hearing_end(&h, 100001);
    purr_event_log_waits(&out); // One more: nobody takes them
    PURR_CHECK(out.count == 0 && !out.taken);
    PURR_CHECK(purr_hearing_begin(&h, 100002) == NULL);
    // ...until it's asked for again, and one that takes them as they come never waits
    out.taken = true;
    for (uint32_t i = 0; i < 3u * PURR_HEARD_UPDATES; i++) {
        purr_event_log_waits(&out);
        PURR_REQUIRE((run = purr_hearing_begin(&h, 100003 + i)) != NULL);
        sent(run, 1, 0, 0xA, BOTH);
        purr_hearing_end(&h, 100003 + i);
        PURR_CHECK(out.count == 1);
        purr_event_log_clear(&out);
    }
    purr_hearing_free(&h);
    purr_event_log_free(&out);
}

PURR_TEST(events_of_another_build_are_dropped)
{
    purr_event_log log = {0};
    purr_event_log taker = {0};
    sent(&log, 1, 0, 0xA, BOTH);
    sent(&log, 2, 0, 0xB, BOTH);
    PURR_CHECK(log.count == 2 && log.build == BUILD);
    purr_event_log_take(&taker, &log);
    PURR_CHECK(taker.count == 2 && taker.build == BUILD && log.count == 0);
    purr_heard *other = purr_event_log_push(&log, (uint32_t)sizeof *other, BUILD + 1u);
    other->event = 9;
    PURR_CHECK(log.count == 1 && log.build == BUILD + 1u);
    purr_event_log_take(&taker, &log);
    PURR_CHECK(taker.count == 1 && taker.build == BUILD + 1u);
    uint32_t at = 0;
    PURR_CHECK(purr_event_log_next(&taker, &at)->event == 9 && purr_event_log_next(&taker, &at) == NULL);
    purr_event_log_free(&log);
    purr_event_log_free(&taker);
}

static void recorded(purr_event_log *run, const uint64_t which, const uint32_t rows, const uint8_t wants)
{
    purr_heard *heard = purr_event_log_push(run, (uint32_t)sizeof *heard + rows * 8u + 64u, BUILD);
    heard->event = PURR_HEARD_ROWS;
    heard->handlers = which;
    heard->same = rows;
    heard->wants = wants;
    for (uint32_t i = 0; i < rows; i++) ((uint64_t *)(heard + 1))[i] = which * 100u + i;
    purr_event_log_trim(run, heard, (uint32_t)sizeof *heard + rows * 8u);
}

static const purr_heard *find(const purr_event_log *log, const uint16_t event, uint32_t *at)
{
    *at = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(log, at));) {
        if (heard->event == event) return heard;
    }
    return NULL;
}

PURR_TEST(events_rows_go_where_an_event_that_reads_them_goes)
{
    purr_event_log out = {.taken = true};
    purr_hearing h = {0};
    purr_hearing_init(&h, 8, &out);
    const uint8_t reads = BOTH | PURR_HEARD_READS_ROWS;
    uint32_t at = 0;

    purr_event_log *run = purr_hearing_begin(&h, 5);
    sent(run, 1, 10, 0xA, reads);
    sent(run, 2, 0, 0xB, BOTH);
    recorded(run, 0, 3, BOTH);
    recorded(run, 1, 2, PURR_HEARD_VERIFIED);
    PURR_CHECK(run->count == 4 && run->size == 4u * sizeof(purr_heard) + 2u * 8u + 3u * 8u + 2u * 8u);
    purr_hearing_end(&h, 5);
    PURR_CHECK(out.count == 3 && count(&out, PURR_HEARD_PREDICTED, PURR_HEARD_ROWS) == 1);
    const purr_heard *event = find(&out, 1, &at);
    const purr_heard *rows = purr_event_log_rows(&out, at, event, 0);
    PURR_REQUIRE(event && rows);
    PURR_CHECK(rows->tick == 5 && purr_heard_row_count(rows, 8) == 3 && ((const uint64_t *)(rows + 1))[2] == 2);
    PURR_CHECK(purr_heard_row_count(rows, 16) == 0 && purr_heard_row_count(NULL, 8) == 0);
    PURR_CHECK(purr_event_log_rows(&out, at, event, 1) == NULL);
    purr_event_log_clear(&out);

    run = purr_hearing_begin(&h, 5);
    sent(run, 1, 10, 0xA, reads);
    sent(run, 2, 0, 0xB, BOTH);
    recorded(run, 0, 4, BOTH);
    recorded(run, 1, 2, PURR_HEARD_VERIFIED);
    purr_hearing_end(&h, 5);
    PURR_CHECK(out.count == 0);

    run = purr_hearing_begin(&h, 5);
    sent(run, 1, 10, 0xA, reads);
    sent(run, 3, 0, 0xC, BOTH);
    recorded(run, 0, 4, BOTH);
    purr_hearing_end(&h, 5);
    PURR_CHECK(out.count == 1 && count(&out, PURR_HEARD_PREDICTED, 3) == 1);
    purr_event_log_clear(&out);

    run = purr_hearing_begin(&h, 5);
    sent(run, 1, 10, 0xA, reads);
    sent(run, 4, 10, 0xD, reads);
    recorded(run, 0, 5, BOTH);
    recorded(run, 1, 2, PURR_HEARD_VERIFIED);
    purr_hearing_end(&h, 5);
    PURR_CHECK(out.count == 2);
    event = find(&out, 4, &at);
    PURR_REQUIRE(event != NULL);
    PURR_CHECK(purr_heard_row_count(purr_event_log_rows(&out, at, event, 0), 8) == 5);

    run = purr_hearing_begin(&h, 6);
    sent(run, 5, 0, 0xE, reads);
    recorded(run, 1, 7, BOTH);
    purr_hearing_end(&h, 6);
    event = find(&out, 4, &at);
    PURR_REQUIRE(event != NULL);
    PURR_CHECK(purr_event_log_rows(&out, at, event, 1) == NULL);
    event = find(&out, 5, &at);
    PURR_REQUIRE(event != NULL);
    PURR_CHECK(purr_heard_row_count(purr_event_log_rows(&out, at, event, 1), 8) == 7);
    purr_event_log_clear(&out);

    purr_hearing_confirm(&h, 5);
    PURR_CHECK(out.count == 4 && count(&out, PURR_HEARD_VERIFIED, 0) == 4);
    event = find(&out, 4, &at);
    PURR_REQUIRE(event != NULL);
    PURR_CHECK(purr_heard_row_count(purr_event_log_rows(&out, at, event, 0), 8) == 5);
    rows = purr_event_log_rows(&out, at, event, 1);
    PURR_CHECK(purr_heard_row_count(rows, 8) == 2 && rows && ((const uint64_t *)(rows + 1))[1] == 101);
    purr_hearing_free(&h);
    purr_event_log_free(&out);
}

static void journaled(purr_event_log *out, const uint32_t tick, const uint8_t as, const uint16_t event,
                      const uint32_t rows)
{
    if (event == PURR_HEARD_ROWS) recorded(out, 0, rows, BOTH);
    else sent(out, event, 0, event, BOTH | PURR_HEARD_READS_ROWS);
    purr_heard *last = NULL;
    for (uint32_t at = 0; at < out->size; at += last->size) last = (purr_heard *)(void *)(out->bytes + at);
    last->tick = tick;
    last->as = as;
}

// A server's journal has what a tick says as predicted and as confirmed by turns
PURR_TEST(events_rows_are_found_where_predicted_and_confirmed_take_turns)
{
    purr_event_log out = {.taken = true};
    uint32_t at = 0;
    for (uint32_t tick = 5; tick < 7; tick++) {
        journaled(&out, tick, PURR_HEARD_VERIFIED, 1, 0);
        journaled(&out, tick, PURR_HEARD_PREDICTED, 2, 0);
        journaled(&out, tick, PURR_HEARD_VERIFIED, 3, 0);
        journaled(&out, tick, PURR_HEARD_PREDICTED, PURR_HEARD_ROWS, tick);
        if (tick == 5) journaled(&out, tick, PURR_HEARD_VERIFIED, PURR_HEARD_ROWS, 2);
    }
    uint32_t seen = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(&out, &at));) {
        if (heard->event == PURR_HEARD_ROWS) continue;
        const purr_heard *rows = purr_event_log_rows(&out, at, heard, 0);
        const uint32_t count = heard->as == PURR_HEARD_PREDICTED ? heard->tick : heard->tick == 5 ? 2u : 0u;
        PURR_CHECK(purr_heard_row_count(rows, 8) == count && (rows != NULL) == (count != 0u));
        seen++;
    }
    PURR_CHECK(seen == 6);
    purr_event_log_free(&out);
}
