#include "purr/events.h"

#include <stdlib.h>
#include <string.h>

#include "purr/page.h"

void purr_event_log_clear(purr_event_log *log)
{
    log->size = 0;
    log->count = 0;
    log->first_tick = 0;
}

void purr_event_log_free(purr_event_log *log)
{
    free(log->bytes);
    *log = (purr_event_log){0};
}

static uint8_t *room_for(purr_event_log *log, const uint32_t size)
{
    if (size > UINT32_MAX - log->size) purr_out_of_memory();
    if (log->size + size > log->capacity) {
        uint32_t capacity = log->capacity ? log->capacity : 256u;
        while (capacity < log->size + size) {
            if (capacity > UINT32_MAX / 2u) purr_out_of_memory();
            capacity *= 2u;
        }
        log->bytes = purr_realloc(log->bytes, log->capacity, capacity);
        log->capacity = capacity;
    }
    return log->bytes + log->size;
}

purr_heard *purr_event_log_push(purr_event_log *log, uint32_t size, const uint32_t build)
{
    if (log->build != build) { // Another build's events mean nothing to this one
        purr_event_log_clear(log);
        log->build = build;
    }
    if (size < sizeof(purr_heard)) size = sizeof(purr_heard);
    if (size > UINT32_MAX - 7u) purr_out_of_memory();
    size = (size + 7u) & ~7u;
    purr_heard *heard = (purr_heard *)room_for(log, size);
    memset(heard, 0, size);
    heard->size = size;
    log->size += size;
    log->count++;
    return heard;
}

void purr_event_log_trim(purr_event_log *log, purr_heard *heard, uint32_t size)
{
    if (size < sizeof(purr_heard)) size = sizeof(purr_heard);
    size = (size + 7u) & ~7u;
    if (size >= heard->size || (uint8_t *)heard + heard->size != log->bytes + log->size) return; // Only the last, and only less
    log->size -= heard->size - size;
    heard->size = size;
}

// What the log's first event says of when it was sent, once the event is whole.
static void note_first(purr_event_log *log, const purr_heard *heard)
{
    if (log->count == 1u) log->first_tick = heard->tick;
}

void purr_event_log_copy(purr_event_log *to, const purr_event_log *from, const purr_heard *heard, const uint8_t as)
{
    if (to->build != from->build) {
        purr_event_log_clear(to);
        to->build = from->build;
    }
    const uint32_t size = heard->size;
    purr_heard *copy = (purr_heard *)room_for(to, size);
    memcpy(copy, heard, size);
    copy->as = as;
    to->size += size;
    to->count++;
    note_first(to, copy);
}

void purr_event_log_add(purr_event_log *to, const purr_event_log *from)
{
    if (from->count == 0u) return;
    if (to->build != from->build) {
        purr_event_log_clear(to);
        to->build = from->build;
    }
    memcpy(room_for(to, from->size), from->bytes, from->size);
    if (to->count == 0u) to->first_tick = from->first_tick;
    to->size += from->size;
    to->count += from->count;
}

void purr_event_log_take(purr_event_log *to, purr_event_log *from)
{
    if (from->count == 0u) return;
    purr_event_log_add(to, from);
    purr_event_log_clear(from);
}

// ---------------------------------------------------------------------------

void purr_hearing_init(purr_hearing *h, const uint32_t ring, purr_event_log *out)
{
    purr_hearing_free(h);
    h->ticks = purr_alloc_zeroed(ring ? ring : 1u, sizeof *h->ticks);
    h->ring = ring ? ring : 1u;
    h->out = out;
}

void purr_hearing_free(purr_hearing *h)
{
    for (uint32_t i = 0; h->ticks && i < h->ring; i++) {
        purr_event_log_free(&h->ticks[i].run);
        purr_event_log_free(&h->ticks[i].own);
        free(h->ticks[i].marks);
    }
    free(h->ticks);
    purr_event_log_free(&h->fresh);
    *h = (purr_hearing){0};
}

static void forget_tick(purr_heard_tick *t)
{
    purr_event_log_clear(&t->run);
    purr_event_log_clear(&t->own);
    t->owned = false;
    t->count = 0;
    t->used = false;
}

static purr_heard_tick *tick_of(purr_hearing *h, const uint32_t tick)
{
    purr_heard_tick *t = &h->ticks[tick % h->ring];
    if (!t->used || t->tick != tick) {
        forget_tick(t);
        t->used = true;
        t->tick = tick;
    }
    return t;
}

purr_event_log *purr_hearing_begin(purr_hearing *h, const uint32_t tick)
{
    purr_event_log *out = h->out;
    if (!out || !out->taken || !h->ticks) return NULL;
    // A host that stopped taking them hears nothing more until it asks again
    if (out->count && tick > out->first_tick && tick - out->first_tick > PURR_HEARD_TICKS) {
        purr_event_log_clear(out);
        out->taken = false;
        return NULL;
    }
    purr_heard_tick *t = tick_of(h, tick);
    for (uint32_t i = 0; i < t->count; i++) t->marks[i].met = false;
    purr_event_log_clear(&h->fresh);
    return &h->fresh;
}

// The logical target identity is permanent across prediction and repairs.
static bool same_event(const purr_heard_mark *mark, const purr_heard *heard)
{
    if (mark->event != heard->event || mark->same != heard->same) return false;
    return purr_entity_equal(mark->target, heard->target);
}

purr_event_log *purr_hearing_own(purr_hearing *h, const uint32_t tick)
{
    purr_heard_tick *t = tick_of(h, tick);
    purr_event_log_clear(&t->own);
    t->owned = true;
    return &t->own;
}

purr_event_log *purr_hearing_owned(const purr_hearing *h, const uint32_t tick)
{
    purr_heard_tick *t = h->ticks ? &h->ticks[tick % h->ring] : NULL;
    return t && t->used && t->tick == tick && t->owned ? &t->own : NULL;
}

void purr_hearing_end(purr_hearing *h, const uint32_t tick)
{
    purr_heard_tick *t = tick_of(h, tick);
    purr_event_log_clear(&t->run);
    bool reads = false; // An event of this run that reads the tick's rows went out
    for (uint32_t at = 0; at < h->fresh.size;) {
        purr_heard *heard = (purr_heard *)(h->fresh.bytes + at);
        at += heard->size;
        heard->tick = tick;
        if (heard->event == PURR_HEARD_DESTROYED_CAUSE) {
            // Private presentation metadata, never a handler invocation. The
            // frame reconciler consumes each endpoint independently.
            purr_event_log_copy(&t->run, &h->fresh, heard, 0);
            purr_event_log_copy(h->out, &h->fresh, heard, PURR_HEARD_PREDICTED);
            continue;
        }
        if (heard->wants & PURR_HEARD_VERIFIED) purr_event_log_copy(&t->run, &h->fresh, heard, 0);
        if (!(heard->wants & PURR_HEARD_PREDICTED)) continue;
        if (heard->event == PURR_HEARD_ROWS) { // After the run's events: they go where one that reads them went
            if (reads) purr_event_log_copy(h->out, &h->fresh, heard, PURR_HEARD_PREDICTED);
            continue;
        }
        purr_heard_mark *mark = NULL;
        const bool availability = (heard->wants & PURR_HEARD_AVAILABILITY) != 0u;
        for (uint32_t i = 0; i < t->count && !mark; i++) {
            if ((!t->marks[i].met || availability) && same_event(&t->marks[i], heard)) mark = &t->marks[i];
        }
        uint64_t deliver = heard->handlers;
        if (mark) { // The tick delivered it already
            mark->met = true;
            if (!availability) continue;
            deliver &= ~mark->handlers;
            mark->handlers |= heard->handlers;
            if (!deliver) continue;
        } else {
            if (t->count == t->room) {
                const uint32_t room = t->room ? t->room * 2u : 8u;
                t->marks = purr_realloc(t->marks, (size_t)t->room * sizeof *t->marks, (size_t)room * sizeof *t->marks);
                t->room = room;
            }
            t->marks[t->count++] = (purr_heard_mark){.same = heard->same, .target = heard->target,
                .event = heard->event, .met = true, .handlers = heard->handlers};
        }
        const uint64_t handlers = heard->handlers;
        heard->handlers = deliver;
        purr_event_log_copy(h->out, &h->fresh, heard, PURR_HEARD_PREDICTED);
        heard->handlers = handlers;
        reads |= (heard->wants & PURR_HEARD_READS_ROWS) != 0u;
    }
    purr_event_log_clear(&h->fresh);
}

void purr_hearing_confirm(purr_hearing *h, const uint32_t tick)
{
    if (!h->ticks) return;
    purr_heard_tick *t = &h->ticks[tick % h->ring];
    if (!t->used || t->tick != tick) return;
    uint32_t at = 0;
    for (const purr_heard *heard; h->out && (heard = purr_event_log_next(&t->run, &at));) {
        purr_event_log_copy(h->out, &t->run, heard, PURR_HEARD_VERIFIED);
    }
    forget_tick(t);
}

void purr_hearing_skip_to(purr_hearing *h, const uint32_t tick)
{
    for (uint32_t i = 0; h->ticks && i < h->ring; i++) {
        if (h->ticks[i].used && h->ticks[i].tick < tick) forget_tick(&h->ticks[i]);
    }
}

void purr_hearing_rebuilt(purr_hearing *h)
{
    for (uint32_t i = 0; h->ticks && i < h->ring; i++) {
        purr_event_log_clear(&h->ticks[i].run);
        purr_event_log_clear(&h->ticks[i].own);
        h->ticks[i].owned = false;
    }
    purr_event_log_clear(&h->fresh);
    if (h->out) purr_event_log_clear(h->out);
}
