#include "event_pack.h"

#include <stdlib.h>
#include <string.h>

#include "purr/page.h"

// A packed log is its records one after another, to the end of the bytes:
//
//   varint   the event's code << 2, | HEAD_SIZE where the record is another size than the last of its event, | HEAD_TICK
//            where it's of another tick than the record before it
//   varint   with HEAD_SIZE, its size in words of eight bytes
//   varint   with HEAD_TICK, how much later its tick is, as a zigzag
//   2 bits   for each of its words after the first (its size and tick), four to a byte: WORD_*
//   ...      what those words need, in order
enum { HEAD_TICK = 1, HEAD_SIZE = 2 };
enum {
    WORD_SAME = 0,   // As the last record of its event has it, or 0
    WORD_KEPT = 1,   // A byte: where `kept` has it
    WORD_SPARSE = 2, // A byte of which of its bytes differ from that record's, and those, XORed with them
    WORD_WHOLE = 3,  // Its eight bytes
};
#define HEADER_WORDS ((uint32_t)(sizeof(purr_heard) / 8u))
_Static_assert(sizeof(purr_heard) == 48, "a record's header is six words, packed by what each holds");

// The last record of an event, as its words are packed: the header's with what follows from the rest taken out, and
// the others where the log has them
typedef struct last_record {
    uint32_t event;
    uint32_t words;
    uint32_t at; // Of the record in the log
    uint64_t header[HEADER_WORDS];
} last_record;

typedef struct packing {
    last_record *last;
    uint32_t count, room;
    uint64_t kept[256];
} packing;

static uint32_t code_of(const uint32_t event)
{
    return event == PURR_HEARD_ROWS ? 0u : event == PURR_HEARD_DESTROYED_CAUSE ? 1u : event + 2u;
}

static uint32_t event_of(const uint32_t code)
{
    return code == 0u ? PURR_HEARD_ROWS : code == 1u ? PURR_HEARD_DESTROYED_CAUSE : code - 2u;
}

static last_record *last_of(packing *p, const uint32_t event)
{
    for (uint32_t i = 0; i < p->count; i++) {
        if (p->last[i].event == event) return &p->last[i];
    }
    if (p->count == p->room) {
        const uint32_t room = p->room ? p->room * 2u : 8u;
        p->last = purr_realloc(p->last, (size_t)p->room * sizeof *p->last, (size_t)room * sizeof *p->last);
        p->room = room;
    }
    last_record *fresh = &p->last[p->count++];
    *fresh = (last_record){.event = event};
    return fresh;
}

static uint32_t kept_at(const uint64_t word)
{
    return (uint32_t)((word * UINT64_C(0x9E3779B97F4A7C15)) >> 56);
}

static uint64_t word_at(const uint8_t *bytes, const uint32_t word)
{
    uint64_t v;
    memcpy(&v, bytes + (size_t)word * 8u, sizeof v);
    return v;
}

// A header's words without what goes apart (its size, its tick and its event) and what follows from the rest of the
// record, which the reader works out as this does
static void header_words(const uint8_t *record, purr_event_same *same, uint64_t *words)
{
    purr_heard heard;
    memcpy(&heard, record, sizeof heard);
    heard.size = heard.tick = 0;
    heard.event = 0;
    if (same) heard.same ^= same((const purr_heard *)(const void *)record);
    memcpy(words, &heard, sizeof heard);
}

static uint64_t before_at(const last_record *last, const uint8_t *log, const uint32_t word)
{
    if (word >= last->words) return 0;
    return word < HEADER_WORDS ? last->header[word] : word_at(log + last->at, word);
}

void purr_events_pack(purr_writer *out, const purr_event_log *log, uint32_t tick, purr_event_same *same)
{
    packing p = {0};
    for (uint32_t at = 0; at < log->size;) {
        const uint8_t *record = log->bytes + at;
        const purr_heard *heard = (const purr_heard *)(const void *)record;
        const uint32_t words = heard->size / 8u;
        last_record *last = last_of(&p, heard->event);
        const uint32_t head = code_of(heard->event) << 2u | (words != last->words ? HEAD_SIZE : 0u)
            | (heard->tick != tick ? HEAD_TICK : 0u);
        purr_write_varint(out, head);
        if (head & HEAD_SIZE) purr_write_varint(out, words);
        if (head & HEAD_TICK) {
            const int32_t later = (int32_t)(heard->tick - tick);
            purr_write_varint(out, (uint32_t)later << 1u ^ (uint32_t)(later >> 31));
            tick = heard->tick;
        }
        uint64_t header[HEADER_WORDS];
        header_words(record, same, header);
        const uint32_t kinds_at = out->size;
        for (uint32_t i = 1; i < words; i += 4u) purr_write_u8(out, 0);
        for (uint32_t i = 1; i < words; i++) {
            const uint64_t word = i < HEADER_WORDS ? header[i] : word_at(record, i);
            const uint64_t differs = word ^ before_at(last, log->bytes, i);
            uint32_t kind = WORD_SAME;
            if (differs) {
                const uint32_t slot = kept_at(word);
                if (word && p.kept[slot] == word) {
                    kind = WORD_KEPT;
                    purr_write_u8(out, (uint8_t)slot);
                } else {
                    uint8_t mask = 0, bytes[8];
                    uint32_t n = 0;
                    for (uint32_t b = 0; b < 8u; b++) {
                        const uint8_t byte = (uint8_t)(differs >> (8u * b));
                        if (!byte) continue;
                        mask |= (uint8_t)(1u << b);
                        bytes[n++] = byte;
                    }
                    if (n < 7u) {
                        kind = WORD_SPARSE;
                        purr_write_u8(out, mask);
                        purr_write_bytes(out, bytes, n);
                    } else {
                        kind = WORD_WHOLE;
                        purr_write_u64(out, word);
                    }
                    p.kept[slot] = word;
                }
            }
            if (kind && !out->overflow) out->data[kinds_at + (i - 1u) / 4u] |= (uint8_t)(kind << ((i - 1u) % 4u * 2u));
        }
        last->words = words;
        last->at = at;
        memcpy(last->header, header, sizeof header);
        at += heard->size;
    }
    free(p.last);
}

uint8_t *purr_events_unpack(const uint8_t *data, const uint32_t size, uint32_t tick, purr_event_same *same,
                            uint32_t *count)
{
    packing p = {0};
    purr_reader r = {data, size, 0, false};
    purr_event_log log = {0}; // (Its bytes alone: purr_event_log_push keeps them where a record can be read)
    bool ok = size != 0u;
    while (ok && r.at < r.size) {
        const uint32_t head = purr_read_varint(&r);
        const uint32_t event = event_of(head >> 2u);
        ok = !r.failed && event <= UINT16_MAX;
        if (!ok) break;
        last_record *last = last_of(&p, event);
        const uint32_t words = head & HEAD_SIZE ? purr_read_varint(&r) : last->words;
        if (head & HEAD_TICK) {
            const uint32_t later = purr_read_varint(&r);
            tick += later >> 1u ^ (0u - (later & 1u));
        }
        // (Its words' kinds are there to read, a quarter of a byte each: what a few bytes can ask for is bounded)
        const uint8_t *kinds = r.failed || words < HEADER_WORDS || words > (r.size - r.at) * 4u + 1u
            || (uint64_t)log.size + (uint64_t)words * 8u > UINT32_MAX / 2u ? NULL : purr_read_bytes(&r, (words + 2u) / 4u);
        ok = kinds != NULL;
        if (!ok) break;
        const uint32_t at = log.size;
        uint8_t *record = (uint8_t *)purr_event_log_push(&log, words * 8u, 1u);
        for (uint32_t i = 1; i < words; i++) {
            const uint64_t before = before_at(last, log.bytes, i);
            uint64_t word = before;
            switch (kinds[(i - 1u) / 4u] >> ((i - 1u) % 4u * 2u) & 3u) {
            case WORD_KEPT: word = p.kept[purr_read_u8(&r)]; break;
            case WORD_SPARSE: {
                const uint8_t mask = purr_read_u8(&r);
                for (uint32_t b = 0; b < 8u; b++) {
                    if (mask >> b & 1u) word ^= (uint64_t)purr_read_u8(&r) << (8u * b);
                }
                p.kept[kept_at(word)] = word;
                break;
            }
            case WORD_WHOLE:
                word = purr_read_u64(&r);
                p.kept[kept_at(word)] = word;
                break;
            default: break;
            }
            memcpy(record + (size_t)i * 8u, &word, sizeof word);
        }
        purr_heard *heard = (purr_heard *)(void *)record;
        if (r.failed || heard->event) { ok = false; break; } // (The head says which event it is, and nothing else)
        last->words = words;
        last->at = at;
        memcpy(last->header, record, sizeof last->header);
        last->header[0] = 0;
        heard->size = words * 8u;
        heard->tick = tick;
        heard->event = (uint16_t)event;
        if (same) heard->same ^= same(heard);
    }
    free(p.last);
    if (!ok) {
        purr_event_log_free(&log);
        return NULL;
    }
    *count = log.size;
    return log.bytes;
}

uint32_t purr_events_digest(const purr_event_log *log)
{
    const uint64_t hash = purr_hash(log->bytes, log->size);
    return (uint32_t)(hash ^ hash >> 32);
}
