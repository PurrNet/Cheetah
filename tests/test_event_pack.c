#include "event_pack.h"
#include "purr/net.h"
#include "purr_test.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A player's journal of a tick as sessions send it (engine/src/event_pack.h): the same records once unpacked, smaller,
// and any bytes that aren't one refused or read as some records, never past their end

static uint32_t seed;
static uint32_t roll(const uint32_t below)
{
    seed = seed * 1664525u + 1013904223u;
    return (seed >> 8) % below;
}

// What a game's own says of a record: its header's `same`, from the fields after it
static uint64_t same_of(const purr_heard *heard)
{
    return purr_hash((const uint8_t *)heard + sizeof *heard, heard->size - (uint32_t)sizeof *heard);
}

static purr_heard *add(purr_event_log *log, const uint16_t event, const uint32_t words, const uint32_t tick, const uint32_t of)
{
    purr_heard *heard = purr_event_log_push(log, (uint32_t)sizeof *heard + words * 8u, 7u);
    heard->event = event;
    heard->tick = tick;
    heard->wants = 3u;
    heard->handlers = 5u;
    if (of) heard->target = (purr_entity){100u + of % 3u, UINT64_C(0x9E3779B97F4A7C15) * of};
    uint64_t *fields = (uint64_t *)(void *)(heard + 1);
    for (uint32_t i = 0; i < words; i++) {
        // A word the last had, one of a few, a small change, or anything
        const uint32_t kind = roll(4u);
        fields[i] = kind == 0u ? 0u : kind == 1u ? UINT64_C(0x9E3779B97F4A7C15) * (1u + roll(6u))
            : kind == 2u ? (uint64_t)roll(200u) << 40u : (uint64_t)roll(1u << 24u) << 40u ^ (uint64_t)roll(1u << 24u) << 20u ^ roll(1u << 24u);
    }
    return heard;
}

static void fill(purr_event_log *log, const uint32_t records, const uint32_t tick)
{
    for (uint32_t i = 0; i < records; i++) {
        const uint16_t events[] = {0, 1, 9, 300, PURR_HEARD_ROWS, PURR_HEARD_DESTROYED_CAUSE};
        purr_heard *heard = add(log, events[roll(6u)], roll(5u), tick + roll(3u) - 1u, roll(5u));
        if (roll(8u)) heard->same = same_of(heard); // (Not always what follows from the rest)
        else heard->same = roll(1u << 24u);
    }
}

PURR_TEST(event_pack_gives_the_same_records_back)
{
    seed = 7u;
    uint64_t from = 0, to = 0;
    for (uint32_t round = 0; round < 400u; round++) {
        purr_event_log log = {0};
        const uint32_t tick = round % 5u ? round * 1000u : 0u; // (Ticks before 0 are ones before the last: a zigzag each way)
        fill(&log, 1u + roll(40u), tick);
        for (int derived = 0; derived < 2; derived++) {
            purr_writer out = {.grows = true};
            purr_events_pack(&out, &log, tick, derived ? same_of : NULL);
            PURR_REQUIRE(!out.overflow && out.size);
            uint32_t size = 0;
            uint8_t *back = purr_events_unpack(out.data, out.size, tick, derived ? same_of : NULL, &size);
            PURR_CHECK(back && size == log.size && !memcmp(back, log.bytes, size));
            if (derived) from += log.size, to += out.size;
            free(back);
            free(out.data);
        }
        purr_event_log_free(&log);
    }
    PURR_CHECK(to * 3u < from);
}

// What makes it small: one event many times over, of entities the log had before, is a few bytes a record
PURR_TEST(event_pack_says_what_records_have_in_common_once)
{
    seed = 11u;
    purr_event_log log = {0};
    for (uint32_t i = 0; i < 100u; i++) {
        purr_heard *heard = add(&log, 4u, 0u, 50u, 1u + i % 5u);
        heard->same = same_of(heard);
    }
    purr_writer out = {.grows = true};
    purr_events_pack(&out, &log, 50u, same_of);
    PURR_CHECK(log.size == 4800u && out.size < 600u);
    free(out.data);
    purr_event_log_free(&log);
}

PURR_TEST(event_pack_reads_any_bytes_without_harm)
{
    seed = 3u;
    uint32_t refused = 0;
    for (uint32_t round = 0; round < 4000u; round++) {
        purr_event_log log = {0};
        fill(&log, 1u + roll(6u), 9u);
        purr_writer out = {.grows = true};
        purr_events_pack(&out, &log, 9u, same_of);
        uint32_t size = out.size;
        if (round % 3u == 0u) size = roll(size + 1u);                     // Cut short
        else if (round % 3u == 1u) out.data[roll(size)] ^= (uint8_t)(1u << roll(8u));
        else for (uint32_t i = 0; i < size; i++) out.data[i] = (uint8_t)roll(256u);
        // (In memory of just that size, so a read past its end is one a sanitizer sees)
        uint8_t *exact = malloc(size ? size : 1u);
        PURR_REQUIRE(exact);
        memcpy(exact, out.data, size);
        uint32_t count = 0;
        uint8_t *back = purr_events_unpack(exact, size, 9u, same_of, &count);
        if (!back) refused++;
        else {
            PURR_CHECK(count && count <= size * 32u);
            uint32_t at = 0;
            while (at < count) { // Records one after another, to the end
                const purr_heard *heard = (const purr_heard *)(const void *)(back + at);
                PURR_REQUIRE(heard->size >= sizeof *heard && heard->size % 8u == 0u && heard->size <= count - at);
                at += heard->size;
            }
        }
        free(back);
        free(exact);
        free(out.data);
        purr_event_log_free(&log);
    }
    PURR_CHECK(refused > 1000u);
}

PURR_TEST(event_pack_digest_tells_journals_apart)
{
    seed = 5u;
    purr_event_log a = {0}, b = {0};
    fill(&a, 12u, 30u);
    seed = 5u;
    fill(&b, 12u, 30u);
    PURR_CHECK(a.size == b.size && purr_events_digest(&a) == purr_events_digest(&b));
    b.bytes[roll(b.size)] ^= 1u;
    PURR_CHECK(purr_events_digest(&a) != purr_events_digest(&b));
    purr_event_log_free(&a);
    purr_event_log_free(&b);
}
