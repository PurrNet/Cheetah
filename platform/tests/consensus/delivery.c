#include "delivery.h"
#include "trace.h"
#include "transcript.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// A frame delayed by twelve ticks can still be in flight when the thirteenth is posted.
enum { WINDOW = CR_DELIVERY_DELAY + 1, REPAIR = 8, HOLD = 218, RELEASE = HOLD + CR_DELIVERY_DELAY };

typedef struct envelope {
    uint32_t tick, size;
    uint8_t bytes[CR_FRAME_BYTES];
} envelope;

typedef struct flight {
    envelope packet;
    uint32_t due;
    bool drop, duplicate;
} flight;

typedef struct publication {
    uint32_t tick, number, size;
    uint8_t *data;
    bool retry, retried;
} publication;

struct cr_delivery {
    uint32_t random, posted, now, highest;
    flight sent[WINDOW];
    envelope received[WINDOW];
    publication downloads[WINDOW];
    cr_delivery_stats stats;
};

cr_delivery *cr_delivery_create(uint32_t seed)
{
    cr_delivery *d = calloc(1, sizeof *d);
    if (d) d->random = seed;
    return d;
}

void cr_delivery_destroy(cr_delivery *d)
{
    if (!d) return;
    for (uint32_t i = 0; i < WINDOW; i++) free(d->downloads[i].data);
    free(d);
}
cr_delivery_stats cr_delivery_status(const cr_delivery *d) { return d->stats; }

bool cr_delivery_publish(cr_delivery *d, uint32_t tick, const cr_attachment *a)
{
    if (tick != d->now || tick >= CR_TICKS || !cr_intact(a)) return false;
    publication *p = &d->downloads[tick % WINDOW];
    if (p->data) return false;
    uint8_t *copy = malloc(a->size);
    if (!copy) return false;
    memcpy(copy, a->data, a->size);
    *p = (publication){.tick = tick, .number = a->number, .size = a->size, .data = copy};
    d->stats.published++;
    return true;
}

bool cr_delivery_retry(cr_delivery *d, uint32_t number)
{
    for (uint32_t i = 0; i < WINDOW; i++) {
        publication *p = &d->downloads[i];
        if (p->data && p->number == number && !p->retried && !p->retry) {
            p->retry = true;
            d->stats.retries++;
            return true;
        }
    }
    return false;
}

bool cr_delivery_parts(cr_delivery *d, uint32_t now, bool (*accept)(void *, const cr_upload *), void *user)
{
    if (now != d->now) return false;
    for (uint32_t i = 0; i < WINDOW; i++) {
        publication *p = &d->downloads[i];
        if (!p->data) continue;
        const uint32_t age = now - p->tick;
        // Even publications arrive before their frame. Odd ones lose the second part.
        // A damaged first download forces a fresh copy from the retained publication.
        const bool loss = (p->number & 1u) != 0;
        const bool resend = loss && age == REPAIR;
        if (p->retry || !age || resend) {
            for (uint32_t index = (p->size + CR_PART - 1u) / CR_PART; index-- > 0;) {
                if (!p->retry && loss && (index == 1) != resend) continue;
                const uint32_t left = p->size - index * CR_PART;
                uint8_t bytes[CR_PART];
                const cr_upload part = {p->number, p->size, index, left < CR_PART ? left : CR_PART, bytes};
                memcpy(bytes, p->data + index * CR_PART, part.length);
                if (!age && p->number == 1 && !index) bytes[0] ^= 1u;
                if (!accept(user, &part)) return false;
                d->stats.part_bytes += part.length;
                if (!age && !index) {
                    if (!accept(user, &part)) return false; // Duplicate at the receiver.
                    d->stats.part_bytes += part.length;
                }
            }
            if (p->retry) p->retried = true;
            p->retry = false;
        }
        if (age == CR_DELIVERY_DELAY) {
            free(p->data);
            *p = (publication){0};
        }
    }
    return true;
}

bool cr_delivery_post(cr_delivery *d, uint32_t tick, const uint8_t *bytes, uint32_t size)
{
    if (!bytes || !size || size > CR_FRAME_BYTES || tick != d->now || tick != d->posted ||
        tick >= CR_TICKS || tick - d->stats.delivered >= WINDOW) return false;
    flight *f = &d->sent[tick % WINDOW];
    f->packet.tick = tick;
    f->packet.size = size;
    memcpy(f->packet.bytes, bytes, size);
    d->posted++;
    // Keep tick zero immediate for admission. Hold the burst spanning the command budget spill.
    d->random = d->random * 1664525u + 1013904223u;
    const uint32_t noise = d->random >> 8;
    const bool hold = tick >= HOLD && tick < RELEASE - 1;
    f->due = hold ? RELEASE : tick ? tick + 1u + noise % 4u : 0;
    f->drop = tick && !hold && (tick == 42 || tick == CR_TICKS - 1 || noise % 17u == 0);
    f->duplicate = !hold && (tick == 1 || noise % 11u == 0);
    return true;
}

// The receiver sees only the closed tick and its bytes. Retain the last copy until slot
// reuse so conflicting repeats are detected even after the consumer has advanced.
static bool arrive(cr_delivery *d, const envelope *p)
{
    const uint32_t next = d->stats.delivered;
    if (!p->size || p->size > CR_FRAME_BYTES || p->tick > d->now ||
        (p->tick >= next && p->tick - next >= WINDOW)) return false;
    purr_reader reader = {p->bytes, p->size, 0, false};
    if (purr_read_varint(&reader) != p->tick || reader.failed) return false;
    envelope *slot = &d->received[p->tick % WINDOW];
    if (slot->size && slot->tick == p->tick) {
        if (slot->size != p->size || memcmp(slot->bytes, p->bytes, p->size)) return false;
        d->stats.duplicates++;
        return true;
    }
    if (p->tick < next) return true; // Expired. Never displace a newer tick.
    if (p->tick < d->highest) d->stats.reordered++;
    else d->highest = p->tick;
    slot->tick = p->tick;
    slot->size = p->size;
    memcpy(slot->bytes, p->bytes, p->size);
    return true;
}

bool cr_delivery_drain(cr_delivery *d, uint32_t now,
                       cr_receipt (*receive)(void *user, const uint8_t *bytes, uint32_t size), void *user)
{
    if (now != d->now || now >= CR_TICKS + CR_DELIVERY_DELAY ||
        d->posted != (now < CR_TICKS ? now + 1u : CR_TICKS)) return false;
    const uint32_t first = now > CR_DELIVERY_DELAY ? now - CR_DELIVERY_DELAY : 0;
    for (uint32_t t = first; t < d->posted; t++) {
        flight *f = &d->sent[t % WINDOW];
        if (now == f->due) {
            if (f->drop && now < t + REPAIR) {
                d->stats.lost++;
                f->due = t + REPAIR; // A timed resend from the sender's retained bytes.
                continue;
            }
            if (!arrive(d, &f->packet)) return false;
            if (f->drop) d->stats.repaired++;
        } else if (f->duplicate && now == f->due + 1u && !arrive(d, &f->packet)) return false;
    }
    const uint32_t before = d->stats.delivered;
    while (d->stats.delivered < d->posted) {
        const uint32_t t = d->stats.delivered;
        const envelope *p = &d->received[t % WINDOW];
        if (!p->size || p->tick != t) break;
        const cr_receipt result = receive(user, p->bytes, p->size);
        if (result == CR_INVALID) return false;
        if (result == CR_WAIT) {
            d->stats.waiting++;
            if (now - t >= CR_DELIVERY_DELAY) return false;
            break;
        }
        if (now - t > d->stats.max_lag) d->stats.max_lag = now - t;
        d->stats.delivered++;
    }
    const uint32_t batch = d->stats.delivered - before;
    if (batch > d->stats.max_batch) d->stats.max_batch = batch;
    d->now++;
    return true;
}

static cr_receipt consume(void *user, const uint8_t *bytes, uint32_t size)
{
    purr_reader reader = {bytes, size, 0, false};
    cr_frame frame;
    return cr_read_live(&reader, user, &frame) && reader.at == size ? CR_ACCEPTED : CR_INVALID;
}

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "delivery case failed at %s:%d: %s\n", __FILE__, __LINE__, #expr); \
    goto done; \
} } while (0)

bool cr_delivery_cases(void)
{
    bool ok = false;
    cr_delivery *d = cr_delivery_create(1);
    cr_cursor cursor = {0};
    uint8_t bytes[16];
    CHECK(d && !cr_delivery_drain(d, 0, consume, &cursor));
    CHECK(!cr_delivery_post(d, 0, bytes, CR_FRAME_BYTES + 1));
    CHECK(!arrive(d, &(envelope){.tick = 1, .size = 1, .bytes = {1}}));
    for (uint32_t t = 0; t < CR_TICKS + CR_DELIVERY_DELAY; t++) {
        if (t < CR_TICKS) {
            purr_writer w = {bytes, sizeof bytes, 0, false, false};
            CHECK(cr_append(&w, &(cr_frame){.tick = t}));
            CHECK(cr_delivery_post(d, t, bytes, w.size));
            memset(bytes, 0xff, sizeof bytes); // Sender must own its copy across retries.
        }
        CHECK(cr_delivery_drain(d, t, consume, &cursor));
        if (!t) {
            CHECK(cursor.next == 1 && !cr_delivery_post(d, 0, bytes, 1));
            envelope bad = d->sent[0].packet;
            bad.bytes[1] ^= 1u;
            CHECK(!arrive(d, &bad));
            bad.tick = 1;
            CHECK(!arrive(d, &bad)); // Envelope and encoded tick disagree.
        }
        if (t == WINDOW + REPAIR) {
            const envelope expired = {.size = 4};
            CHECK(arrive(d, &expired) && d->received[0].tick == WINDOW);
        }
        if (t == RELEASE - 1) CHECK(cursor.next == HOLD);
        if (t == RELEASE) CHECK(cursor.next >= RELEASE - 1);
        if (t == CR_TICKS - 1) CHECK(cursor.next < CR_TICKS);
    }
    const cr_delivery_stats s = cr_delivery_status(d);
    CHECK(cursor.next == CR_TICKS && s.delivered == CR_TICKS && s.max_lag == CR_DELIVERY_DELAY);
    CHECK(s.max_batch >= CR_DELIVERY_DELAY - 1 && s.lost && s.repaired == s.lost && s.reordered && s.duplicates);
    ok = true;
done:
    cr_delivery_destroy(d);
    return ok;
}
