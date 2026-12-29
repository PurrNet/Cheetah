#include "recipient_delta.h"

#include "purr/delta.h"
#include "delta_asset.h"

#include <stdlib.h>
#include <string.h>

#define REGION 16384u
#define SLOTS 65536u
#define MATCH 8u
#define FRESH_LEAST (256u * 1024u)
enum { XOR_REGIONS, COPY_SPANS, LITERALS };

// One candidate per hash, no chains or unbounded searches. Collisions can only
// reduce compression: every match is compared byte for byte before being used.
static uint32_t slot_of(const uint8_t *p)
{
    uint32_t a, b;
    memcpy(&a, p, 4);
    memcpy(&b, p + 4, 4);
    return ((a * 0x9e3779b1u) ^ (b * 0x85ebca77u)) >> 16;
}

static uint32_t match_size(const uint8_t *now, uint32_t at, uint32_t count,
                           const uint8_t *source, uint32_t from, uint32_t source_count)
{
    uint32_t n = 0;
    const uint32_t most = count - at < source_count - from ? count - at : source_count - from;
    while (n < most && now[at + n] == source[from + n]) n++;
    return n;
}

static void literals(purr_writer *w, const uint8_t *now, uint32_t from, uint32_t to)
{
    purr_write_varint(w, to - from);
    purr_write_bytes(w, now + from, to - from);
}

_Static_assert(PURR_RECIPIENT_INDEX_BYTES == SLOTS * 2u * sizeof(uint32_t), "copy_spans' index");

// `room`: PURR_RECIPIENT_INDEX_BYTES to use, whatever they hold, or NULL for its own
static uint8_t *copy_spans(const uint8_t *now, uint32_t count,
                           const uint8_t *base, uint32_t base_count, uint32_t *size, uint32_t *room)
{
    uint32_t *indexes = room ? room : purr_alloc_zeroed(SLOTS * 2u, sizeof *indexes);
    if (room) memset(room, 0, PURR_RECIPIENT_INDEX_BYTES);
    uint32_t *old = indexes, *current = indexes + SLOTS;
    // Sparse baseline anchors avoid drowning the fixed index in nearby keys.
    // The current scan visits every byte, so shifts retain the opportunity to
    // find an anchor at any alignment. Hash collisions only lose compression.
    uint32_t step = ((base_count / SLOTS) + 31u) & ~31u;
    if (step < 32u) step = 32u;
    for (uint32_t i = 0; base_count >= MATCH && i <= base_count - MATCH; i += step) {
        old[slot_of(base + i)] = i + 1u;
        if (base_count - MATCH - i < step) break;
    }
    purr_writer w = {.grows = true};
    uint32_t at = 0, literal = 0;
    while (count - at >= MATCH) {
        const uint32_t slot = slot_of(now + at);
        uint32_t length = 0, source = 0;
        bool self = false;
        if (old[slot]) {
            source = old[slot] - 1u;
            length = match_size(now, at, count, base, source, base_count);
        }
        if (current[slot]) {
            const uint32_t from = current[slot] - 1u;
            const uint32_t n = match_size(now, at, count, now, from, count);
            if (n > length) { length = n; source = from; self = true; }
        }
        if (length < MATCH) {
            current[slot] = at + 1u;
            at++;
            continue;
        }
        literals(&w, now, literal, at);
        purr_write_varint(&w, length);
        purr_write_varint64(&w, (uint64_t)source * 2u + (self ? 1u : 0u));
        const uint32_t end = at + length;
        // A matched span needs no further search. Sparse indexing retains
        // future self-copy opportunities without hashing every copied byte.
        for (uint32_t i = at; i < end;) {
            if (count - i >= MATCH) current[slot_of(now + i)] = i + 1u;
            if (end - i < MATCH) break;
            i += MATCH;
        }
        at = end;
        literal = at;
    }
    if (literal < count) literals(&w, now, literal, count);
    if (!room) free(indexes);
    *size = w.size;
    return w.data;
}

uint8_t *purr_recipient_delta_pack(const uint8_t *now, uint32_t count,
    const uint8_t *base, uint32_t base_count, uint32_t *size)
{
    return purr_recipient_delta_pack_with(now, count, base, base_count, size, NULL);
}

static uint8_t *pack_raw(const uint8_t *now, uint32_t count, const uint8_t *base, uint32_t base_count,
                         uint32_t *size, uint32_t *index, bool with_hashes)
{
    uint32_t xor_size = UINT32_MAX, copy_size = UINT32_MAX;
    uint8_t *xor_bytes = NULL, *copy = NULL;
    // Mostly new bytes (a view arriving, a first world: at least four times the base's): there is next to nothing
    // to XOR them with, so the spans go first, and where they come to an eighth of the bytes or less the regions
    // aren't packed only to be compared with them. Whichever is chosen says so in the first byte.
    const bool fresh = count >= FRESH_LEAST && base_count <= count / 4u;
    if (fresh) copy = copy_spans(now, count, base, base_count, &copy_size, index);
    if (!fresh || copy_size > count / 8u) {
        purr_delta_writer d = {.bytes = {.grows = true}, .xor = base != NULL};
        if (count > 0u && count <= REGION) {
            const uint32_t bn = base ? (base_count < count ? base_count : count) : 0u;
            purr_delta_put_raw_bytes(&d, now, count, bn ? base : NULL, bn, 0);
        } else if (count > REGION) {
            for (uint32_t at = 0; at < count;) {
                const uint32_t n = count - at < REGION ? count - at : REGION;
                const uint32_t bn = at < base_count ? (base_count - at < REGION ? base_count - at : REGION) : 0u;
                purr_delta_region(&d, now + at, n, bn ? base + at : NULL, bn, false, 0);
                at += n;
            }
            purr_delta_close(&d);
        }
        xor_bytes = purr_delta_end(&d, &xor_size);
    }
    // The common sparse/unchanged path is already tiny. Do not build an LZ
    // index and scan the baseline just to save a few bytes on such a repair.
    if (!fresh && xor_size > 64u && xor_size > count / 32u) copy = copy_spans(now, count, base, base_count, &copy_size, index);
    const uint32_t mode = xor_size < copy_size && xor_size < count ? XOR_REGIONS
        : copy_size < count ? COPY_SPANS : LITERALS;
    purr_writer w = {.grows = true};
    purr_write_u8(&w, (uint8_t)mode);
    if (with_hashes) {
        purr_write_u64(&w, purr_hash(base, base_count));
        purr_write_u64(&w, purr_hash(now, count));
        purr_write_varint(&w, count);
    }
    purr_write_bytes(&w, mode == XOR_REGIONS ? xor_bytes : mode == COPY_SPANS ? copy : now,
                     mode == XOR_REGIONS ? xor_size : mode == COPY_SPANS ? copy_size : count);
    free(xor_bytes);
    free(copy);
    *size = w.size;
    return w.data;
}

uint8_t *purr_recipient_delta_pack_with(const uint8_t *now, uint32_t count,
    const uint8_t *base, uint32_t base_count, uint32_t *size, uint32_t *index)
{
    return pack_raw(now, count, base, base_count, size, index, true);
}

uint8_t *purr_recipient_delta_pack_raw(const uint8_t *now, uint32_t count,
    const uint8_t *base, uint32_t base_count, uint32_t *size, uint32_t *index)
{
    return pack_raw(now, count, base, base_count, size, index, false);
}

static bool read_spans(purr_reader *r, uint8_t *out, uint32_t count, const uint8_t *base, uint32_t base_count)
{
    uint32_t at = 0;
    while (at < count) {
        const uint32_t literal = purr_read_varint(r);
        if (r->failed || literal > count - at) return false;
        const uint8_t *bytes = purr_read_bytes(r, literal);
        if (!bytes) return false;
        memcpy(out + at, bytes, literal);
        at += literal;
        if (at == count) break;
        const uint32_t n = purr_read_varint(r);
        const uint64_t token = purr_read_varint64(r);
        const uint64_t from = token >> 1;
        if (r->failed || n < MATCH || n > count - at) return false;
        if (token & 1u) {
            if (from >= at) return false;
            // Forward copy deliberately supports overlap, bounded by output.
            for (uint32_t i = 0; i < n; i++) out[at + i] = out[(uint32_t)from + i];
        } else {
            if (from > base_count || n > base_count - from) return false;
            memcpy(out + at, base + (uint32_t)from, n);
        }
        at += n;
    }
    return !r->failed && r->at == r->size;
}

static bool unpack_body(uint8_t mode, purr_reader *r, uint8_t *out, uint32_t count,
                        const uint8_t *base, uint32_t base_count)
{
    if (mode == COPY_SPANS) return read_spans(r, out, count, base, base_count);
    if (mode == LITERALS) {
        const uint8_t *bytes = purr_read_bytes(r, count);
        if (!bytes || r->at != r->size) return false;
        memcpy(out, bytes, count);
        return true;
    }
    if (mode == XOR_REGIONS) {
        if (count == 0u) return r->at == r->size;
        if (count <= REGION) {
            const uint32_t bn = base ? (base_count < count ? base_count : count) : 0u;
            return purr_delta_get_raw_bytes(r, out, count, bn ? base : NULL, bn) && r->at == r->size;
        }
        memset(out, 0, count);
        purr_delta_reader d = {.bytes = {r->data + r->at, r->size - r->at, 0, false}, .xor = base != NULL};
        bool ok = true;
        for (uint32_t at = 0; ok && at < count;) {
            const uint32_t n = count - at < REGION ? count - at : REGION;
            const uint32_t bn = at < base_count ? (base_count - at < REGION ? base_count - at : REGION) : 0u;
            ok = purr_delta_get(&d, out + at, n, bn ? base + at : NULL, bn);
            at += n;
        }
        return ok && purr_delta_closed(&d) && d.bytes.at == d.bytes.size;
    }
    return false;
}

bool purr_recipient_delta_unpack_raw(uint8_t *out, uint32_t count,
    const uint8_t *base, uint32_t base_count, const uint8_t *data, uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    const uint8_t mode = purr_read_u8(&r);
    if (r.failed) return false;
    return unpack_body(mode, &r, out, count, base, base_count);
}

bool purr_recipient_delta_unpack(uint8_t *out, uint32_t count,
    const uint8_t *base, uint32_t base_count, const uint8_t *data, uint32_t size)
{
    purr_reader r = {data, size, 0, false};
    const uint8_t mode = purr_read_u8(&r);
    const uint64_t base_hash = purr_read_u64(&r);
    const uint64_t hash = purr_read_u64(&r);
    const uint32_t declared = purr_read_varint(&r);
    if (r.failed || declared != count || base_hash != purr_hash(base, base_count)) return false;
    return unpack_body(mode, &r, out, count, base, base_count) && purr_hash(out, count) == hash;
}
