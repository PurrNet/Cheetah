#include <string.h>
#include <time.h>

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
    PURR_CHECK(out.first_tick == 5);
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
    PURR_CHECK(purr_hearing_begin(&h, 1 + PURR_HEARD_TICKS) != NULL);
    purr_hearing_end(&h, 1 + PURR_HEARD_TICKS);
    PURR_CHECK(purr_hearing_begin(&h, 2 + PURR_HEARD_TICKS) == NULL);
    PURR_CHECK(out.count == 0 && !out.taken);
    PURR_CHECK(purr_hearing_begin(&h, 3 + PURR_HEARD_TICKS) == NULL);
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

// What a tick delivered, told by looking at every mark in turn: what the index by identity has to agree with.
typedef struct told_mark {
    uint64_t same, handlers;
    uint32_t target;
    uint16_t event;
    bool met;
} told_mark;

// The handlers `heard` goes out to, or 0 when the tick delivered it already.
static uint64_t told(told_mark *marks, uint32_t *marked, const purr_heard *heard)
{
    const bool availability = (heard->wants & PURR_HEARD_AVAILABILITY) != 0u;
    for (uint32_t i = 0; i < *marked; i++) {
        told_mark *m = &marks[i];
        if (m->event != heard->event || m->same != heard->same || m->target != (uint32_t)heard->target.birth) continue;
        if (m->met && !availability) continue;
        m->met = true;
        if (!availability) return 0;
        const uint64_t deliver = heard->handlers & ~m->handlers;
        m->handlers |= heard->handlers;
        return deliver;
    }
    marks[(*marked)++] = (told_mark){heard->same, heard->handlers, (uint32_t)heard->target.birth, heard->event, true};
    return heard->handlers;
}

PURR_TEST(events_run_again_at_random_go_out_as_when_every_mark_is_looked_at)
{
    static told_mark marks[4][4096];
    uint32_t marked[4] = {0};
    purr_event_log out = {.taken = true};
    purr_hearing h = {0};
    purr_hearing_init(&h, 4, &out);
    uint32_t seed = 12345, wrong = 0, went = 0;
    for (uint32_t round = 0; round < 600; round++) {
        const uint32_t tick = (seed = seed * 1664525u + 1013904223u) >> 30; // Each of the ring's, run again and again
        if (round % 37 == 36) { // Confirmed: it starts anew
            purr_hearing_confirm(&h, tick);
            purr_event_log_clear(&out);
            marked[tick] = 0;
        }
        purr_event_log *run = purr_hearing_begin(&h, tick);
        PURR_REQUIRE(run != NULL);
        for (uint32_t i = 0; i < marked[tick]; i++) marks[tick][i].met = false;
        static uint64_t expected[256];
        const uint32_t sends = ((seed = seed * 1664525u + 1013904223u) >> 16) % 120u;
        for (uint32_t i = 0; i < sends; i++) {
            const uint32_t r = (seed = seed * 1664525u + 1013904223u) >> 8;
            purr_heard *heard = purr_event_log_push(run, (uint32_t)sizeof *heard, BUILD);
            heard->event = (uint16_t)(1u + r % 3u);
            heard->target = (purr_entity){1u + (r >> 2) % 5u, 1u};
            heard->same = (r >> 6) % 4u;
            heard->handlers = 1u + (r >> 9) % 7u;
            heard->wants = (uint8_t)(PURR_HEARD_PREDICTED | ((r >> 13) % 4u == 0u ? PURR_HEARD_AVAILABILITY : 0u));
            expected[i] = told(marks[tick], &marked[tick], heard);
        }
        purr_event_log_clear(&out);
        purr_hearing_end(&h, tick);
        uint32_t at = 0;
        const purr_heard *heard = purr_event_log_next(&out, &at);
        for (uint32_t i = 0; i < sends; i++) {
            if (!expected[i]) continue;
            if (!heard || heard->handlers != expected[i]) wrong++;
            heard = heard ? purr_event_log_next(&out, &at) : NULL;
            went++;
        }
        if (heard) wrong++;
    }
    PURR_CHECK(wrong == 0);
    PURR_CHECK(went > 1000);
    purr_hearing_free(&h);
    purr_event_log_free(&out);
}

// The seconds `ticks` ticks of `events` events each take, each run twice, as a tick predicted again is.
static double heard_in(const uint32_t ticks, const uint32_t events, const uint32_t alike)
{
    purr_event_log out = {.taken = true};
    purr_hearing h = {0};
    purr_hearing_init(&h, 64, &out);
    const clock_t began = clock();
    for (uint32_t tick = 0; tick < ticks; tick++) {
        for (uint32_t again = 0; again < 2; again++) {
            purr_event_log *run = purr_hearing_begin(&h, tick);
            for (uint32_t i = 0; i < events; i++) sent(run, 1, 1u + i / alike, 0xA, PURR_HEARD_PREDICTED);
            purr_hearing_end(&h, tick);
            purr_event_log_clear(&out);
        }
        purr_hearing_confirm(&h, tick);
    }
    const double seconds = (double)(clock() - began) / CLOCKS_PER_SEC;
    purr_hearing_free(&h);
    purr_event_log_free(&out);
    return seconds;
}

PURR_TEST(events_of_a_tick_cost_what_as_many_in_several_do)
{
    for (uint32_t alike = 1; alike <= 32768u; alike *= 32768u) { // Each event another, then all alike
        const double apart = heard_in(256, 128, alike), together = heard_in(1, 32768, alike);
        // 128 times the time when each is looked for among all the others
        PURR_CHECK(together < 0.1 + apart * 10.0);
    }
}
