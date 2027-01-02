#include "purr/net.h"
#include "purr_test.h"
#include "skipped_events.h"

#include <stdlib.h>
#include <string.h>

// What a server keeps of its ticks' events for a player it may have to send the world again, and what goes with that
// world (engine/src/skipped_events.h): what handlers that wait for confirmation take, in order, the newest where it's
// too much, with the exact count of the others.

#define BUILD 7u
#define BOTH ((uint8_t)(PURR_HEARD_PREDICTED | PURR_HEARD_VERIFIED))

static uint32_t seed;
static uint32_t roll(const uint32_t below)
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % below;
}

static uint64_t same_of(const purr_heard *heard)
{
    return purr_hash((const uint8_t *)heard + sizeof *heard, heard->size - (uint32_t)sizeof *heard);
}

static bool waits(purr_heard *heard)
{
    if (!(heard->wants & PURR_HEARD_VERIFIED)) return false;
    heard->wants &= (uint8_t)~PURR_HEARD_PREDICTED;
    return true;
}

static bool check(const uint8_t *data, const uint32_t size, uint32_t *build, uint32_t *count)
{
    *build = BUILD;
    *count = 0;
    for (uint32_t at = 0; at < size; (*count)++) {
        const purr_heard *heard = (const purr_heard *)(const void *)(data + at);
        if (size - at < sizeof *heard || heard->size < sizeof *heard || heard->size > size - at) return false;
        if (heard->event != PURR_HEARD_ROWS && heard->size < sizeof *heard + 8u) return false;
        at += heard->size;
    }
    return true;
}

static const purr_game game = {.verified_event = waits, .client_event_same = same_of, .check_client_events = check};

// What one tick says: each event's first word is its number in the match, and the others are as good as noise
static uint64_t numbers;
static void say(purr_event_log *tick, const uint8_t wants, const uint32_t words)
{
    purr_heard *heard = purr_event_log_push(tick, (uint32_t)sizeof *heard + words * 8u, BUILD);
    heard->event = (uint16_t)roll(5u);
    heard->wants = wants;
    uint64_t *fields = (uint64_t *)(void *)(heard + 1);
    fields[0] = numbers++;
    for (uint32_t i = 1; i < words; i++) fields[i] = (uint64_t)roll(1u << 24u) << 40u ^ (uint64_t)roll(1u << 24u) << 20u ^ roll(1u << 24u);
    heard->same = same_of(heard);
}

static void rows(purr_event_log *tick, const uint8_t wants, const uint64_t which, const uint32_t count)
{
    purr_heard *heard = purr_event_log_push(tick, (uint32_t)sizeof *heard + count * 8u, BUILD);
    heard->event = PURR_HEARD_ROWS;
    heard->handlers = which;
    heard->same = count;
    heard->wants = wants;
    for (uint32_t i = 0; i < count; i++) ((uint64_t *)(void *)(heard + 1))[i] = which * 100u + i;
}

static uint64_t number_of(const purr_heard *heard) { return *(const uint64_t *)(const void *)(heard + 1); }

// What comes with a world of `world_tick`, as a machine that has every tick before `from` reads it
static bool sent(const skipped_events *k, const uint32_t from, const uint32_t world_tick, purr_event_log *log,
                 uint32_t *left_out, uint32_t *packed)
{
    purr_writer out = {.grows = true};
    purr_skipped_pack(k, &game, from, world_tick, &out);
    *log = (purr_event_log){0};
    *left_out = *packed = 0;
    if (!out.size) return true;
    *packed = out.size;
    purr_write_bytes(&out, (const uint8_t *)"world", 5u);
    const uint8_t *data = out.data;
    uint32_t size = out.size;
    const bool read = purr_skipped_read(&game, &data, &size, world_tick, from, log, left_out);
    const bool right = read && size == 5u && !memcmp(data, "world", 5u); // The world's own bytes are what's left
    free(out.data);
    return right;
}

PURR_TEST(skipped_events_are_those_that_wait_for_confirmation)
{
    skipped_events k = {0};
    purr_event_log tick = {0}, log;
    uint32_t left_out, packed;
    numbers = 0;
    seed = 3u;

    // (What was in the log before the tick isn't the tick's)
    say(&tick, BOTH, 1);
    const uint32_t before = tick.size;
    say(&tick, BOTH, 2);                                                // 1
    say(&tick, PURR_HEARD_PREDICTED | PURR_HEARD_READS_ROWS, 2);        // 2: nobody waits for it, and its rows go with it
    say(&tick, PURR_HEARD_VERIFIED, 2);                                 // 3
    rows(&tick, BOTH, 0, 4);
    purr_skipped_keep(&k, &game, &tick, before, 10);

    purr_event_log_clear(&tick);
    say(&tick, BOTH | PURR_HEARD_READS_ROWS, 2);                        // 4
    say(&tick, BOTH, 2);                                                // 5
    rows(&tick, BOTH, 0, 4);
    rows(&tick, PURR_HEARD_PREDICTED, 1, 2);
    rows(&tick, PURR_HEARD_VERIFIED, 2, 3);
    purr_skipped_keep(&k, &game, &tick, 0, 11);

    purr_event_log_clear(&tick);
    say(&tick, PURR_HEARD_PREDICTED | PURR_HEARD_READS_ROWS, 2);        // 6: its rows aren't for the tick before
    rows(&tick, BOTH, 0, 4);
    purr_skipped_keep(&k, &game, &tick, 0, 12);

    purr_event_log_clear(&tick);
    say(&tick, BOTH, 2);                                                // 7
    rows(&tick, BOTH, 0, 4);                                            // (Nor for an event that reads none)
    purr_skipped_keep(&k, &game, &tick, 0, 13);

    PURR_CHECK(sent(&k, 10, 20, &log, &left_out, &packed) && !left_out);
    const uint64_t numbered[] = {1, 3, 4, 5, 7};
    const uint32_t ticks[] = {10, 10, 11, 11, 13};
    uint32_t events = 0, at = 0, tables = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(&log, &at));) {
        PURR_CHECK(heard->wants & PURR_HEARD_VERIFIED && !(heard->wants & PURR_HEARD_PREDICTED));
        if (heard->event == PURR_HEARD_ROWS) {
            PURR_CHECK(heard->tick == 11 && events == 4 && heard->handlers == (tables ? 2u : 0u));
            PURR_CHECK(purr_heard_row_count(heard, 8) == (tables ? 3u : 4u));
            tables++;
            continue;
        }
        PURR_REQUIRE(events < 5u);
        PURR_CHECK(number_of(heard) == numbered[events] && heard->tick == ticks[events]);
        PURR_CHECK(heard->same == same_of(heard));
        events++;
    }
    PURR_CHECK(events == 5 && tables == 2);
    purr_event_log_free(&log);

    // From the tick after, without the one before; and where there's nothing, nothing goes with a world
    PURR_CHECK(sent(&k, 11, 20, &log, &left_out, &packed) && log.count == 5 && !left_out);
    purr_event_log_free(&log);
    PURR_CHECK(sent(&k, 14, 20, &log, &left_out, &packed) && !packed && !log.count);
    purr_skipped_let_go(&k, 13);
    PURR_CHECK(sent(&k, 10, 20, &log, &left_out, &packed) && log.count == 1 && !left_out);
    purr_event_log_free(&log);
    purr_skipped_let_go(&k, 14);
    PURR_CHECK(sent(&k, 10, 20, &log, &left_out, &packed) && !packed);

    purr_event_log_free(&tick);
    purr_skipped_free(&k);
}

// The numbers of the match's events that handlers which wait take, and each one's tick: what was kept is checked by it
typedef struct told { uint32_t *tick; uint64_t *number; uint32_t count, room; } told;

static void tell(told *t, const purr_event_log *log, const uint32_t tick)
{
    uint32_t at = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(log, &at));) {
        if (heard->event == PURR_HEARD_ROWS || !(heard->wants & PURR_HEARD_VERIFIED)) continue;
        if (t->count == t->room) {
            t->room = t->room ? t->room * 2u : 1024u;
            t->tick = realloc(t->tick, t->room * sizeof *t->tick);
            t->number = realloc(t->number, t->room * sizeof *t->number);
            if (!t->tick || !t->number) abort();
        }
        t->tick[t->count] = tick;
        t->number[t->count++] = number_of(heard);
    }
}

// Of the events from `from` on, those in `log` are the last, without a gap, and `left_out` is how many the others are
static bool newest(const told *t, const purr_event_log *log, const uint32_t from, const uint32_t left_out)
{
    uint32_t first = 0, events = 0, at = 0;
    while (first < t->count && t->tick[first] < from) first++;
    for (const purr_heard *heard; (heard = purr_event_log_next(log, &at));) events += heard->event != PURR_HEARD_ROWS;
    if (t->count - first != events + left_out) return false;
    at = 0;
    uint32_t next = t->count - events;
    for (const purr_heard *heard; (heard = purr_event_log_next(log, &at));) {
        if (heard->event == PURR_HEARD_ROWS) continue;
        if (number_of(heard) != t->number[next] || heard->tick != t->tick[next]) return false;
        next++;
    }
    return true;
}

PURR_TEST(skipped_events_past_the_most_leave_out_the_oldest)
{
    uint32_t over = 0, rounds = 0, kept_over = 0;
    for (uint32_t round = 0; round < 24u; round++) {
        seed = 100u + round;
        numbers = 0;
        skipped_events k = {0};
        purr_event_log tick = {0}, log;
        told all = {0};
        uint32_t left_out, packed;
        const uint32_t many = 1u + roll(40u), wide = 1u + roll(8u), first = roll(2u) ? roll(100000u) : 0u;
        const uint32_t ticks = 300u + roll(900u);
        uint32_t had = first; // Every player has the ticks before
        for (uint32_t i = first; i < first + ticks; i++) {
            purr_event_log_clear(&tick);
            for (uint32_t n = roll(many + 1u); n--;) {
                const uint8_t wants = (uint8_t)(1u + roll(3u)); // Predicted, verified, or both
                say(&tick, wants | (roll(4u) ? 0u : PURR_HEARD_READS_ROWS), 1u + roll(wide));
            }
            if (!roll(3u)) rows(&tick, (uint8_t)(1u + roll(3u)), roll(3u), roll(30u));
            purr_skipped_keep(&k, &game, &tick, 0, i);
            tell(&all, &tick, i);
            if (!roll(300u)) purr_skipped_let_go(&k, had += roll(i - had + 1u));
            if (i % 100u != 99u && i + 1u != first + ticks) continue;

            const uint32_t from = had + (roll(2u) ? roll(i - had + 1u) : 0u);
            PURR_CHECK(sent(&k, from, i, &log, &left_out, &packed));
            PURR_CHECK(newest(&all, &log, from, left_out));
            PURR_CHECK(packed <= SKIPPED_MOST + 5u * 3u + 10u * (i - from + 1u));
            if (left_out) PURR_CHECK(packed > SKIPPED_MOST / 2u); // As much as there's room for goes
            over += left_out != 0;
            kept_over += k.gone_count != 0;
            rounds++;
            purr_event_log_free(&log);
        }
        purr_event_log_free(&tick);
        purr_skipped_free(&k);
        free(all.tick);
        free(all.number);
    }
    PURR_CHECK(over >= 20u && over < rounds && kept_over); // (Each is met)
}

// A machine that ran ticks the server hasn't heard of yet counts what was left out of the others alone
PURR_TEST(skipped_events_left_out_are_counted_from_where_a_machine_is)
{
    seed = 9u;
    numbers = 0;
    skipped_events k = {0};
    purr_event_log tick = {0}, log;
    told all = {0};
    for (uint32_t i = 0; i < 400u; i++) {
        purr_event_log_clear(&tick);
        for (uint32_t n = 0; n < 12u; n++) say(&tick, BOTH, 6u);
        purr_skipped_keep(&k, &game, &tick, 0, i);
        tell(&all, &tick, i);
    }
    purr_writer out = {.grows = true};
    purr_skipped_pack(&k, &game, 50, 400, &out);
    for (uint32_t ran = 50; ran < 420u; ran += 7u) {
        const uint8_t *data = out.data;
        uint32_t size = out.size, left_out = 0, later = 0, at = 0;
        PURR_REQUIRE(purr_skipped_read(&game, &data, &size, 400, ran, &log, &left_out) && !size);
        for (const purr_heard *heard; (heard = purr_event_log_next(&log, &at));) later += heard->tick >= ran;
        PURR_CHECK(later + left_out == (ran < 400u ? (400u - ran) * 12u : 0u));
        purr_event_log_free(&log);
    }
    free(out.data);
    purr_event_log_free(&tick);
    purr_skipped_free(&k);
    free(all.tick);
    free(all.number);
}

// A player who is silent for an hour: no more memory than a minute's silence takes, and the count is still right
PURR_TEST(skipped_events_of_a_long_silence_take_no_more_room)
{
    seed = 21u;
    numbers = 0;
    skipped_events k = {0};
    purr_event_log tick = {0}, log;
    uint64_t count = 0, before[10]; // ...those of the ticks before each sixth minute
    uint32_t left_out, packed;
    for (uint32_t i = 0; i < 60u * 60u * 60u; i++) {
        if (i % 21600u == 0) before[i / 21600u] = count;
        purr_event_log_clear(&tick);
        for (uint32_t n = roll(4u); n--; count++) say(&tick, BOTH, 4u);
        if (!roll(5u)) rows(&tick, BOTH, 0, 2);
        purr_skipped_keep(&k, &game, &tick, 0, i);
        PURR_REQUIRE(k.log.size - k.at <= SKIPPED_KEPT && k.gone_count <= SKIPPED_TICKS);
    }
    PURR_CHECK(k.log.capacity <= 4u * SKIPPED_KEPT);
    PURR_CHECK(sent(&k, 0, 216000u, &log, &left_out, &packed) && packed <= SKIPPED_MOST + SKIPPED_TICKS * 10u);
    PURR_CHECK(log.count > 500u);
    uint32_t events = 0, at = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(&log, &at));) events += heard->event != PURR_HEARD_ROWS;
    PURR_CHECK(events + (uint64_t)left_out == count);
    purr_event_log_free(&log);
    // Ticks are counted together once there are too many, two seconds of them in an hour: a machine that ran some of those
    // is told of them too
    for (uint32_t i = 1; i < 10u; i++) {
        PURR_CHECK(sent(&k, i * 21600u, 216000u, &log, &left_out, &packed));
        const uint64_t were = count - before[i], said = events + (uint64_t)left_out;
        PURR_CHECK(said >= were && said <= were + 3u * 128u);
        purr_event_log_free(&log);
    }
    purr_skipped_let_go(&k, 216000u);
    PURR_CHECK(k.at == k.log.size && !k.gone_count);
    purr_event_log_free(&tick);
    purr_skipped_free(&k);
}

PURR_TEST(skipped_events_read_any_bytes_without_harm)
{
    seed = 5u;
    numbers = 0;
    uint32_t refused = 0, read = 0;
    for (uint32_t round = 0; round < 4000u; round++) {
        skipped_events k = {0};
        purr_event_log tick = {0}, log;
        for (uint32_t i = 0; i < 4u; i++) {
            purr_event_log_clear(&tick);
            for (uint32_t n = roll(4u); n--;) say(&tick, BOTH | PURR_HEARD_READS_ROWS, 1u + roll(3u));
            rows(&tick, BOTH, 0, roll(4u));
            purr_skipped_keep(&k, &game, &tick, 0, 50u + i);
        }
        purr_writer out = {.grows = true};
        purr_skipped_pack(&k, &game, 51, 54, &out);
        purr_write_bytes(&out, (const uint8_t *)"world", 5u);
        uint32_t size = out.size;
        if (round % 3u == 0u) size = roll(size + 1u);
        else if (round % 3u == 1u) out.data[roll(size)] ^= (uint8_t)(1u << roll(8u));
        else for (uint32_t i = 0; i < size; i++) out.data[i] = (uint8_t)roll(round % 2u ? 256u : 24u);
        // (In memory of just that size, so a read past its end is one a sanitizer sees)
        uint8_t *exact = malloc(size ? size : 1u);
        PURR_REQUIRE(exact);
        memcpy(exact, out.data, size);
        const uint8_t *data = exact;
        uint32_t rest = size, left_out = 0;
        if (purr_skipped_read(&game, &data, &rest, 54, 51, &log, &left_out)) {
            read++;
            PURR_CHECK(rest <= size && data == exact + (size - rest));
            uint32_t at = 0;
            while (purr_event_log_next(&log, &at)) {}
            PURR_CHECK(at == log.size);
        } else {
            refused++;
            PURR_CHECK(!log.bytes && data == exact && rest == size);
        }
        purr_event_log_free(&log);
        free(exact);
        free(out.data);
        purr_event_log_free(&tick);
        purr_skipped_free(&k);
    }
    PURR_CHECK(refused > 500u && read > 500u);
}
