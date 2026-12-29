#include "recipient_records.h"

#include "purr/net.h"

#include <stdlib.h>
#include <string.h>

#define RC_TOP (1u << 24)
#define RC_BITS 12u
#define RC_SCALE (1u << RC_BITS)
#define RC_INIT (RC_SCALE >> 1)
#define RC_SHIFT 5u
#define REC_ARCH_SLOTS 64u

// Carry-safe integer adaptive binary range coder (64-bit low, 32-bit range).
// The first shifted byte is always 0 (low + range < 2^32) and is omitted: flush is 4 bytes.
typedef struct rc_enc {
    purr_writer out;
    uint64_t low;
    uint32_t range;
    uint64_t cache_size;
    uint8_t cache;
    bool skipped_first;
} rc_enc;

typedef struct rc_dec {
    const uint8_t *data;
    uint32_t size, at;
    uint32_t range, code;
    bool failed;
} rc_dec;

static void rc_emit(rc_enc *e, const uint8_t b)
{
    if (!e->skipped_first) { e->skipped_first = true; return; }
    purr_write_u8(&e->out, b);
}

static void rc_shift_low(rc_enc *e)
{
    if ((uint32_t)e->low < 0xFF000000u || (e->low >> 32) != 0u) {
        uint8_t temp = e->cache;
        do {
            rc_emit(e, (uint8_t)(temp + (uint8_t)(e->low >> 32)));
            temp = 0xFFu;
        } while (--e->cache_size != 0u);
        e->cache = (uint8_t)((uint32_t)e->low >> 24);
    }
    e->cache_size++;
    e->low = (uint64_t)((uint32_t)e->low << 8);
}

static void rc_put_bit(rc_enc *e, uint16_t *prob, const uint32_t bit)
{
    const uint32_t p = *prob;
    const uint32_t bound = (e->range >> RC_BITS) * p;
    if (!bit) {
        e->range = bound;
        *prob = (uint16_t)(p + ((RC_SCALE - p) >> RC_SHIFT));
    } else {
        e->low += bound;
        e->range -= bound;
        *prob = (uint16_t)(p - (p >> RC_SHIFT));
    }
    if (e->range < RC_TOP) { e->range <<= 8; rc_shift_low(e); }
}

static void rc_put_direct(rc_enc *e, const uint32_t val, const uint32_t bits)
{
    for (uint32_t i = bits; i-- > 0;) {
        e->range >>= 1;
        if ((val >> i) & 1u) e->low += e->range;
        if (e->range < RC_TOP) { e->range <<= 8; rc_shift_low(e); }
    }
}

static void rc_enc_finish(rc_enc *e)
{
    for (uint32_t i = 0; i < 5u; i++) rc_shift_low(e);
}

static bool rc_dec_init(rc_dec *d, const uint8_t *data, const uint32_t size)
{
    *d = (rc_dec){.data = data, .size = size, .range = 0xFFFFFFFFu};
    if (size < 4u) { d->failed = true; return false; }
    for (uint32_t i = 0; i < 4u; i++) d->code = (d->code << 8) | data[d->at++];
    return true;
}

static uint32_t rc_get_bit(rc_dec *d, uint16_t *prob)
{
    if (d->failed) return 0u;
    const uint32_t p = *prob;
    const uint32_t bound = (d->range >> RC_BITS) * p;
    uint32_t bit;
    if (d->code < bound) {
        d->range = bound;
        *prob = (uint16_t)(p + ((RC_SCALE - p) >> RC_SHIFT));
        bit = 0u;
    } else {
        d->code -= bound;
        d->range -= bound;
        *prob = (uint16_t)(p - (p >> RC_SHIFT));
        bit = 1u;
    }
    if (d->range < RC_TOP) {
        if (d->at >= d->size) { d->failed = true; return 0u; }
        d->range <<= 8;
        d->code = (d->code << 8) | d->data[d->at++];
    }
    return bit;
}

static uint32_t rc_get_direct(rc_dec *d, const uint32_t bits)
{
    uint32_t v = 0;
    for (uint32_t i = 0; i < bits && !d->failed; i++) {
        d->range >>= 1;
        if (d->code < d->range) {
            v <<= 1;
        } else {
            d->code -= d->range;
            v = (v << 1) | 1u;
        }
        if (d->range < RC_TOP) {
            if (d->at >= d->size) { d->failed = true; return 0u; }
            d->range <<= 8;
            d->code = (d->code << 8) | d->data[d->at++];
        }
    }
    return v;
}

static void rc_put_varint(rc_enc *e, uint32_t v)
{
    do {
        uint32_t b = v & 0x7Fu;
        v >>= 7;
        if (v) b |= 0x80u;
        rc_put_direct(e, b, 8u);
    } while (v);
}

static bool rc_get_varint(rc_dec *d, uint32_t *out)
{
    uint32_t v = 0;
    for (uint32_t shift = 0; shift < 35u; shift += 7u) {
        const uint32_t b = rc_get_direct(d, 8u);
        if (d->failed) return false;
        if (shift == 28u && b >= 16u) { d->failed = true; return false; }
        if (shift > 0u && b == 0u) { d->failed = true; return false; } // Reject non-canonical trailing 0
        v |= (b & 0x7Fu) << shift;
        if (!(b & 0x80u)) { *out = v; return true; }
    }
    d->failed = true;
    return false;
}

// Per-repair adaptive probabilities and archetype history (stack-only, no per-record allocation).
typedef struct rec_probs {
    uint16_t zero[3u * 16u]; // Context: h (0/1/2) * 16 + prev4
    uint16_t byte[256u];     // 8-bit bit-tree (nodes 1..255) for non-zero XOR values
    uint16_t same_len;
    uint16_t has_tail;
} rec_probs;

typedef struct rec_arch {
    uint32_t archetype;
    uint32_t last_start, last_len;       // Last coded record of this archetype (changed or new)
    uint32_t diff_start[2], diff_len[2]; // Last diff-bit span for kind 0 (new) and kind 1 (had)
    bool used, has_rec, has_diff[2];
} rec_arch;

static void rec_probs_init(rec_probs *m)
{
    for (uint32_t i = 0; i < 48u; i++) m->zero[i] = RC_INIT;
    for (uint32_t i = 0; i < 256u; i++) m->byte[i] = RC_INIT;
    m->same_len = RC_INIT;
    m->has_tail = RC_INIT;
}

static rec_arch *rec_find_arch(rec_arch *slots, const uint32_t archetype)
{
    const uint32_t h = (archetype * 2654435761u) & (REC_ARCH_SLOTS - 1u);
    for (uint32_t i = 0; i < REC_ARCH_SLOTS; i++) {
        rec_arch *s = &slots[(h + i) & (REC_ARCH_SLOTS - 1u)];
        if (!s->used) {
            *s = (rec_arch){.archetype = archetype, .used = true};
            return s;
        }
        if (s->archetype == archetype) return s;
    }
    slots[h] = (rec_arch){.archetype = archetype, .used = true};
    return &slots[h];
}

static void enc_span(rc_enc *e, rec_probs *m, const uint8_t *now, const uint32_t start, const uint32_t len,
                     const uint8_t *ref, const uint32_t ref_len, uint8_t *diff_bits,
                     const bool has_h, const uint32_t h_start, const uint32_t h_len)
{
    uint32_t prev4 = 0;
    for (uint32_t j = 0; j < len; j++) {
        const uint32_t h = has_h && j < h_len
            ? (uint32_t)((diff_bits[(h_start + j) >> 3] >> ((h_start + j) & 7u)) & 1u)
            : 2u;
        const uint8_t rb = j < ref_len ? ref[j] : 0u;
        const uint8_t diff = now[start + j] ^ rb;
        const uint32_t differed = diff != 0u ? 1u : 0u;
        rc_put_bit(e, &m->zero[h * 16u + prev4], differed);
        if (differed) {
            uint32_t node = 1u;
            for (uint32_t bit = 8u; bit-- > 0;) {
                const uint32_t b = (diff >> bit) & 1u;
                rc_put_bit(e, &m->byte[node], b);
                node = (node << 1) | b;
            }
            diff_bits[(start + j) >> 3] |= (uint8_t)(1u << ((start + j) & 7u));
        }
        prev4 = ((prev4 << 1) | differed) & 15u;
    }
}

static bool dec_span(rc_dec *d, rec_probs *m, uint8_t *out, const uint32_t start, const uint32_t len,
                     const uint8_t *ref, const uint32_t ref_len, uint8_t *diff_bits,
                     const bool has_h, const uint32_t h_start, const uint32_t h_len)
{
    uint32_t prev4 = 0;
    for (uint32_t j = 0; j < len; j++) {
        const uint32_t h = has_h && j < h_len
            ? (uint32_t)((diff_bits[(h_start + j) >> 3] >> ((h_start + j) & 7u)) & 1u)
            : 2u;
        const uint8_t rb = j < ref_len ? ref[j] : 0u;
        const uint32_t differed = rc_get_bit(d, &m->zero[h * 16u + prev4]);
        if (d->failed) return false;
        uint8_t diff = 0;
        if (differed) {
            uint32_t node = 1u;
            for (uint32_t i = 0; i < 8u; i++) node = (node << 1) | rc_get_bit(d, &m->byte[node]);
            diff = (uint8_t)(node - 256u);
            if (d->failed || !diff) { d->failed = true; return false; }
            diff_bits[(start + j) >> 3] |= (uint8_t)(1u << ((start + j) & 7u));
        }
        out[start + j] = rb ^ diff;
        prev4 = ((prev4 << 1) | differed) & 15u;
    }
    return true;
}

uint8_t *purr_recipient_records_pack(const uint8_t *now, const uint32_t now_size, const uint8_t *was,
                                     const uint32_t was_size, const uint8_t *ends, const uint32_t ends_size,
                                     uint32_t *out_size)
{
    if (!now || !now_size || now_size > PURR_RECIPIENT_RECORDS_MAX || (was_size && !was) || !ends || !ends_size || !out_size)
        return NULL;
    purr_reader er = {ends, ends_size, 0, false};
    const uint32_t records = purr_read_u32(&er);
    const uint32_t now_shared = purr_read_u32(&er);
    if (er.failed || now_shared > now_size || records > (ends_size - er.at) / 9u) return NULL;
    // Locate the `was` boundaries section right after the `records` (now_end, archetype, had) tuples.
    purr_reader wr = {ends, ends_size, er.at + records * 9u, false};
    const uint32_t was_shared = purr_read_u32(&wr);
    if (wr.failed || was_shared > was_size) return NULL;

    rec_probs probs;
    rec_probs_init(&probs);
    rec_arch slots[REC_ARCH_SLOTS] = {0};
    uint8_t diff_bits[(PURR_RECIPIENT_RECORDS_MAX + 7u) / 8u] = {0};
    rc_enc enc = {.out = {.grows = true}, .range = 0xFFFFFFFFu, .cache_size = 1u};

    // Shared header
    rc_put_bit(&enc, &probs.same_len, now_shared == was_shared ? 0u : 1u);
    if (now_shared != was_shared) rc_put_varint(&enc, now_shared);
    enc_span(&enc, &probs, now, 0u, now_shared, was, was_shared, diff_bits, false, 0u, 0u);

    uint32_t now_at = now_shared, was_at = was_shared;
    for (uint32_t i = 0; i < records; i++) {
        const uint32_t now_end = purr_read_u32(&er);
        const uint32_t arch = purr_read_u32(&er);
        const uint8_t had = purr_read_u8(&er);
        if (er.failed || had > 1u || now_end < now_at || now_end > now_size) { free(enc.out.data); return NULL; }
        const uint32_t len = now_end - now_at;
        rec_arch *slot = rec_find_arch(slots, arch);
        const uint8_t *ref = NULL;
        uint32_t ref_len = 0;
        if (had) {
            const uint32_t was_end = purr_read_u32(&wr);
            if (wr.failed || was_end < was_at || was_end > was_size) { free(enc.out.data); return NULL; }
            ref = was_end > was_at ? was + was_at : NULL;
            ref_len = was_end - was_at;
            was_at = was_end;
        } else if (slot->has_rec) {
            ref = now + slot->last_start;
            ref_len = slot->last_len;
        }
        rc_put_bit(&enc, &probs.same_len, len == ref_len ? 0u : 1u);
        if (len != ref_len) rc_put_varint(&enc, len);
        enc_span(&enc, &probs, now, now_at, len, ref, ref_len, diff_bits,
                 slot->has_diff[had], slot->diff_start[had], slot->diff_len[had]);
        slot->diff_start[had] = now_at;
        slot->diff_len[had] = len;
        slot->has_diff[had] = true;
        slot->last_start = now_at;
        slot->last_len = len;
        slot->has_rec = true;
        now_at = now_end;
    }
    if (wr.at != ends_size) { free(enc.out.data); return NULL; }
    const bool tail = now_at < now_size;
    rc_put_bit(&enc, &probs.has_tail, tail ? 1u : 0u);
    if (tail) {
        const uint32_t now_tail = now_size - now_at;
        const uint32_t was_tail = was_size - was_at;
        rc_put_bit(&enc, &probs.same_len, now_tail == was_tail ? 0u : 1u);
        if (now_tail != was_tail) rc_put_varint(&enc, now_tail);
        enc_span(&enc, &probs, now, now_at, now_tail, was_tail ? was + was_at : NULL, was_tail,
                 diff_bits, false, 0u, 0u);
    }
    rc_enc_finish(&enc);
    if (enc.out.overflow) { free(enc.out.data); return NULL; }
    *out_size = enc.out.size;
    return enc.out.data;
}

bool purr_recipient_records_unpack(uint8_t *out_now, const uint32_t now_size, const uint8_t *was,
                                   const uint32_t was_size, const uint8_t *ends, const uint32_t ends_size,
                                   const uint8_t *packed, const uint32_t packed_size)
{
    if (!out_now || !now_size || now_size > PURR_RECIPIENT_RECORDS_MAX || (was_size && !was) || !ends || !ends_size || !packed)
        return false;
    purr_reader er = {ends, ends_size, 0, false};
    const uint32_t records = purr_read_u32(&er);
    const uint32_t was_shared = purr_read_u32(&er);
    if (er.failed || was_shared > was_size || records > (ends_size - er.at) / 5u) return false;

    rec_probs probs;
    rec_probs_init(&probs);
    rec_arch slots[REC_ARCH_SLOTS] = {0};
    uint8_t diff_bits[(PURR_RECIPIENT_RECORDS_MAX + 7u) / 8u] = {0};
    rc_dec dec;
    if (!rc_dec_init(&dec, packed, packed_size)) return false;

    // Shared header
    uint32_t now_shared = was_shared;
    if (rc_get_bit(&dec, &probs.same_len) && !rc_get_varint(&dec, &now_shared)) return false;
    if (dec.failed || now_shared > now_size) return false;
    if (!dec_span(&dec, &probs, out_now, 0u, now_shared, was, was_shared, diff_bits, false, 0u, 0u)) return false;

    uint32_t out_at = now_shared, was_at = was_shared;
    for (uint32_t i = 0; i < records; i++) {
        const uint32_t arch = purr_read_u32(&er);
        const uint8_t had = purr_read_u8(&er);
        if (er.failed || had > 1u) return false;
        rec_arch *slot = rec_find_arch(slots, arch);
        const uint8_t *ref = NULL;
        uint32_t ref_len = 0;
        if (had) {
            const uint32_t was_end = purr_read_u32(&er);
            if (er.failed || was_end < was_at || was_end > was_size) return false;
            ref = was_end > was_at ? was + was_at : NULL;
            ref_len = was_end - was_at;
            was_at = was_end;
        } else if (slot->has_rec) {
            ref = out_now + slot->last_start;
            ref_len = slot->last_len;
        }
        uint32_t len = ref_len;
        if (rc_get_bit(&dec, &probs.same_len) && !rc_get_varint(&dec, &len)) return false;
        if (dec.failed || len > now_size - out_at) return false;
        if (!dec_span(&dec, &probs, out_now, out_at, len, ref, ref_len, diff_bits,
                      slot->has_diff[had], slot->diff_start[had], slot->diff_len[had])) return false;
        slot->diff_start[had] = out_at;
        slot->diff_len[had] = len;
        slot->has_diff[had] = true;
        slot->last_start = out_at;
        slot->last_len = len;
        slot->has_rec = true;
        out_at += len;
    }
    if (er.at != ends_size) return false;
    const uint32_t tail = rc_get_bit(&dec, &probs.has_tail);
    if (dec.failed) return false;
    if (tail) {
        const uint32_t was_tail = was_size - was_at;
        uint32_t tail_len = was_tail;
        if (rc_get_bit(&dec, &probs.same_len) && !rc_get_varint(&dec, &tail_len)) return false;
        if (dec.failed || !tail_len || tail_len > now_size - out_at) return false;
        if (!dec_span(&dec, &probs, out_now, out_at, tail_len, was_tail ? was + was_at : NULL, was_tail,
                      diff_bits, false, 0u, 0u)) return false;
        out_at += tail_len;
    }
    return !dec.failed && dec.at == packed_size && out_at == now_size;
}
