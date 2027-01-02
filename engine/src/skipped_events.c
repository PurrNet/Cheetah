#include "skipped_events.h"

#include <stdlib.h>
#include <string.h>

#include "event_pack.h"

static const purr_heard *record_at(const purr_event_log *log, const uint32_t at)
{
    return (const purr_heard *)(const void *)(log->bytes + at);
}

// What handlers that wait for confirmation take of a tick's log, from `at` on, goes to the end of `to`. Its rows go where
// one of those events reads rows: with none they'd be nobody's.
static void copy_records(purr_event_log *to, const purr_event_log *from, uint32_t at, const purr_game *g,
                         const uint32_t tick)
{
    bool reads = false;
    for (const purr_heard *heard; (heard = purr_event_log_next(from, &at));) {
        purr_event_log_copy(to, from, heard, 0);
        purr_heard *const copy = (purr_heard *)(void *)(to->bytes + to->size - heard->size);
        copy->tick = tick;
        const bool rows = copy->event == PURR_HEARD_ROWS, takes = g->verified_event(copy) && (!rows || reads);
        if (takes) {
            reads |= !rows && (copy->wants & PURR_HEARD_READS_ROWS) != 0u;
            continue;
        }
        to->size -= copy->size;
        to->count--;
    }
}

// The first record kept goes
static void let_first_go(skipped_events *k)
{
    k->at += record_at(&k->log, k->at)->size;
    k->log.count--;
}

static void count_gone(skipped_events *k, const uint32_t tick, const uint32_t count)
{
    skipped_gone *gone = k->gone;
    if (!gone) k->gone = gone = purr_alloc(SKIPPED_TICKS * sizeof *gone);
    if (!k->gone_count) k->gone_each = 1u;
    while (k->gone_count == SKIPPED_TICKS && gone[k->gone_count - 1u].tick / k->gone_each != tick / k->gone_each) {
        k->gone_each *= 2u;
        uint32_t had = 1;
        for (uint32_t i = 1; i < SKIPPED_TICKS; i++) {
            const skipped_gone next = gone[i];
            if (gone[had - 1u].tick / k->gone_each != next.tick / k->gone_each) gone[had++] = next;
            else gone[had - 1u] = (skipped_gone){next.tick, gone[had - 1u].count + next.count};
        }
        k->gone_count = had;
    }
    if (!k->gone_count || gone[k->gone_count - 1u].tick / k->gone_each != tick / k->gone_each) {
        gone[k->gone_count++] = (skipped_gone){tick, count};
        return;
    }
    gone[k->gone_count - 1u].tick = tick;
    gone[k->gone_count - 1u].count += count;
}

// What was let go of makes room again, once it's as much as what's kept: each record moves once or twice at most
static void tidy(skipped_events *k)
{
    if (!k->at || k->at < k->log.size - k->at) return;
    memmove(k->log.bytes, k->log.bytes + k->at, k->log.size - k->at);
    k->log.size -= k->at;
    k->at = 0;
}

void purr_skipped_keep(skipped_events *k, const purr_game *g, const purr_event_log *log, const uint32_t at, const uint32_t tick)
{
    if (at >= log->size) return;
    if (k->log.build != log->build) { // Another build's: laid out its own way
        purr_event_log_clear(&k->log);
        k->at = 0;
    }
    tidy(k);
    copy_records(&k->log, log, at, g, tick);
    while (k->log.size - k->at > SKIPPED_KEPT) {
        const purr_heard *first = record_at(&k->log, k->at);
        if (first->event != PURR_HEARD_ROWS) count_gone(k, first->tick, 1u);
        let_first_go(k);
    }
}

void purr_skipped_let_go(skipped_events *k, const uint32_t tick)
{
    while (k->at < k->log.size && record_at(&k->log, k->at)->tick < tick) let_first_go(k);
    tidy(k);
    uint32_t had = 0;
    while (had < k->gone_count && k->gone[had].tick < tick) had++;
    if (!had) return;
    k->gone_count -= had;
    memmove(k->gone, k->gone + had, k->gone_count * sizeof *k->gone);
}

void purr_skipped_free(skipped_events *k)
{
    purr_event_log_free(&k->log);
    free(k->gone);
    *k = (skipped_events){0};
}

static uint32_t events_in(const purr_event_log *log)
{
    uint32_t events = 0, at = 0;
    for (const purr_heard *heard; (heard = purr_event_log_next(log, &at));) events += heard->event != PURR_HEARD_ROWS;
    return events;
}

// What's in front of a world:
//   varint   the bytes of the events, packed (event_pack.h)
//   varint   how many events that is
//   varint   of how many ticks some were left out, all of them older, and by tick, each from the one before:
//     varint   its tick, past the one before
//     varint   how many
//   ...      the events
void purr_skipped_pack(const skipped_events *k, const purr_game *g, const uint32_t from, const uint32_t world_tick,
                       purr_writer *out)
{
    skipped_events out_of = {0}; // What's left out: its `gone` alone
    for (uint32_t i = 0; i < k->gone_count; i++) {
        if (k->gone[i].tick >= from) count_gone(&out_of, k->gone[i].tick, k->gone[i].count);
    }
    uint32_t at = k->at;
    while (at < k->log.size && record_at(&k->log, at)->tick < from) at += record_at(&k->log, at)->size;
    purr_event_log sent = {0}; // What's kept from `at` on
    purr_writer packed = {.grows = true};
    while (at < k->log.size) {
        sent = (purr_event_log){.bytes = k->log.bytes + at, .size = k->log.size - at};
        purr_events_pack(&packed, &sent, world_tick, g->client_event_same);
        if (packed.overflow) purr_out_of_memory();
        if (packed.size <= SKIPPED_MOST) break;
        // The oldest go: as much as is too much, if what's left packs as well as all of it did, and a little more
        const uint32_t whole = k->log.size - at;
        const uint32_t fits = (uint32_t)((uint64_t)whole * (SKIPPED_MOST - SKIPPED_MOST / 16u) / packed.size);
        while (at < k->log.size && (k->log.size - at > fits || record_at(&k->log, at)->event == PURR_HEARD_ROWS)) {
            const purr_heard *first = record_at(&k->log, at);
            if (first->event != PURR_HEARD_ROWS) count_gone(&out_of, first->tick, 1u);
            at += first->size;
        }
        packed.size = 0;
        sent.size = 0;
    }
    if (packed.size || out_of.gone_count) {
        purr_write_varint(out, packed.size);
        purr_write_varint(out, events_in(&sent));
        purr_write_varint(out, out_of.gone_count);
        for (uint32_t i = 0, before = 0; i < out_of.gone_count; before = out_of.gone[i++].tick) {
            purr_write_varint(out, out_of.gone[i].tick - before);
            purr_write_varint(out, out_of.gone[i].count);
        }
        purr_write_bytes(out, packed.data, packed.size);
    }
    purr_skipped_free(&out_of);
    free(packed.data);
}

static uint32_t add_up(const uint32_t a, const uint32_t b) { return a > UINT32_MAX - b ? UINT32_MAX : a + b; }

bool purr_skipped_read(const purr_game *g, const uint8_t **data, uint32_t *size, const uint32_t world_tick,
                       const uint32_t from, purr_event_log *log, uint32_t *left_out)
{
    *log = (purr_event_log){0};
    *left_out = 0;
    purr_reader r = {*data, *size, 0, false};
    const uint32_t packed = purr_read_varint(&r), sent = purr_read_varint(&r), ticks = purr_read_varint(&r);
    uint32_t lost = 0;
    for (uint32_t i = 0, tick = 0; i < ticks && !r.failed; i++) {
        tick += purr_read_varint(&r);
        const uint32_t count = purr_read_varint(&r);
        if (tick >= from && !r.failed) lost = add_up(lost, count);
    }
    const uint8_t *bytes = packed <= SKIPPED_MOST ? purr_read_bytes(&r, packed) : NULL;
    if (r.failed || !bytes || sent > packed) return false; // (An event is two bytes at least)
    *data += r.at;
    *size -= r.at;
    *left_out = lost;
    if (!packed) return true;
    uint32_t count = 0;
    uint8_t *records = purr_events_unpack(bytes, packed, world_tick, g->client_event_same, &count);
    if (records && g->check_client_events && g->check_client_events(records, count, &log->build, &log->count)) {
        log->bytes = records;
        log->size = log->capacity = count;
        return true;
    }
    // The world is whole without them: it's taken, and they're as good as left out
    free(records);
    *log = (purr_event_log){0};
    *left_out = add_up(lost, sent);
    return true;
}
