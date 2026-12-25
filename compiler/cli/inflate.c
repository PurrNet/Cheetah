// What of unzip.h needs memory alone, RFC 1951 and an entry's name: for the fetch of purr too (platform/editor/unpack.c)

#include "unzip.h"

#include <stdlib.h>
#include <string.h>

// DEFLATE: blocks stored as they are, or coded with Huffman codes, fixed or
// given in the block, of literals, lengths and distances back.

typedef struct inflater {
    const uint8_t *in;
    size_t in_size, in_at;
    uint32_t bits; // Bits read but not used, from the lowest
    int bit_count;
    uint8_t *out;
    size_t out_size, out_at;
    bool broken; // Read past the end, or coded wrongly
} inflater;

static uint32_t take_bits(inflater *s, const int n)
{
    while (s->bit_count < n) {
        if (s->in_at == s->in_size) {
            s->broken = true;
            return 0;
        }
        s->bits |= (uint32_t)s->in[s->in_at++] << s->bit_count;
        s->bit_count += 8;
    }
    const uint32_t value = s->bits & ((1u << n) - 1);
    s->bits >>= n;
    s->bit_count -= n;
    return value;
}

// A canonical Huffman code: how many codes of each length, and the symbols in
// the order of their codes.
typedef struct huffman {
    uint16_t count[16];
    uint16_t symbol[320];
} huffman;

// Builds the code from each symbol's code length; false if it says more codes
// than lengths can hold.
static bool build_huffman(huffman *h, const uint8_t *lengths, const int n)
{
    memset(h->count, 0, sizeof h->count);
    for (int i = 0; i < n; i++) h->count[lengths[i]]++;
    int left = 1;
    for (int len = 1; len < 16; len++) {
        left = left * 2 - h->count[len];
        if (left < 0) return false;
    }
    uint16_t offsets[16];
    offsets[1] = 0;
    for (int len = 1; len < 15; len++) offsets[len + 1] = (uint16_t)(offsets[len] + h->count[len]);
    for (int i = 0; i < n; i++) {
        if (lengths[i]) h->symbol[offsets[lengths[i]]++] = (uint16_t)i;
    }
    return true;
}

// The next symbol: codes are read a bit at a time, from their first.
static int decode(inflater *s, const huffman *h)
{
    int code = 0, first = 0, index = 0;
    for (int len = 1; len < 16; len++) {
        code |= (int)take_bits(s, 1);
        const int count = h->count[len];
        if (code - count < first) return h->symbol[index + (code - first)];
        index += count;
        first += count;
        first <<= 1;
        code <<= 1;
        if (s->broken) return -1;
    }
    s->broken = true;
    return -1;
}

static const uint16_t length_base[] = {3,  4,  5,  6,  7,  8,  9,  10, 11,  13,  15,  17,  19,  23, 27,
                                       31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
static const uint8_t length_extra[] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
static const uint16_t distance_base[] = {1,   2,   3,   4,   5,   7,    9,    13,   17,   25,   33,   49,   65,    97,    129,
                                         193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
static const uint8_t distance_extra[] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

static bool inflate_codes(inflater *s, const huffman *lengths, const huffman *distances)
{
    for (;;) {
        const int symbol = decode(s, lengths);
        if (symbol < 0) return false;
        if (symbol < 256) {
            if (s->out_at == s->out_size) return false;
            s->out[s->out_at++] = (uint8_t)symbol;
            continue;
        }
        if (symbol == 256) return true; // The block's end
        const int l = symbol - 257;
        if (l >= 29) return false;
        const size_t length = length_base[l] + take_bits(s, length_extra[l]);
        const int d = decode(s, distances);
        if (d < 0 || d >= 30) return false;
        const size_t distance = distance_base[d] + take_bits(s, distance_extra[d]);
        if (s->broken || distance > s->out_at || length > s->out_size - s->out_at) return false;
        for (size_t i = 0; i < length; i++, s->out_at++) s->out[s->out_at] = s->out[s->out_at - distance];
    }
}

static bool inflate_stored(inflater *s)
{
    s->bits = 0; // To the next byte
    s->bit_count = 0;
    if (s->in_size - s->in_at < 4) return false;
    const size_t length = (size_t)s->in[s->in_at] | (size_t)s->in[s->in_at + 1] << 8;
    const size_t check = (size_t)s->in[s->in_at + 2] | (size_t)s->in[s->in_at + 3] << 8;
    s->in_at += 4;
    if ((length ^ 0xffff) != check || length > s->in_size - s->in_at || length > s->out_size - s->out_at) return false;
    memcpy(s->out + s->out_at, s->in + s->in_at, length);
    s->in_at += length;
    s->out_at += length;
    return true;
}

static bool inflate_fixed(inflater *s)
{
    static huffman lengths, distances;
    static bool built;
    if (!built) {
        uint8_t l[288];
        for (int i = 0; i < 144; i++) l[i] = 8;
        for (int i = 144; i < 256; i++) l[i] = 9;
        for (int i = 256; i < 280; i++) l[i] = 7;
        for (int i = 280; i < 288; i++) l[i] = 8;
        build_huffman(&lengths, l, 288);
        uint8_t d[30];
        for (int i = 0; i < 30; i++) d[i] = 5;
        build_huffman(&distances, d, 30);
        built = true;
    }
    return inflate_codes(s, &lengths, &distances);
}

// A block that gives its codes: their lengths, coded themselves.
static bool inflate_dynamic(inflater *s)
{
    static const uint8_t order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
    const int literal_count = (int)take_bits(s, 5) + 257;
    const int distance_count = (int)take_bits(s, 5) + 1;
    const int code_count = (int)take_bits(s, 4) + 4;
    if (literal_count > 286 || distance_count > 30) return false;
    uint8_t lengths[320] = {0};
    for (int i = 0; i < code_count; i++) lengths[order[i]] = (uint8_t)take_bits(s, 3);
    huffman code;
    if (!build_huffman(&code, lengths, 19)) return false;
    memset(lengths, 0, sizeof lengths);
    for (int i = 0; i < literal_count + distance_count;) {
        const int symbol = decode(s, &code);
        if (symbol < 0) return false;
        if (symbol < 16) {
            lengths[i++] = (uint8_t)symbol;
            continue;
        }
        uint8_t repeated = 0;
        int times;
        if (symbol == 16) {
            if (i == 0) return false;
            repeated = lengths[i - 1];
            times = 3 + (int)take_bits(s, 2);
        } else if (symbol == 17) {
            times = 3 + (int)take_bits(s, 3);
        } else {
            times = 11 + (int)take_bits(s, 7);
        }
        if (i + times > literal_count + distance_count) return false;
        while (times--) lengths[i++] = repeated;
    }
    if (lengths[256] == 0) return false; // No way to end the block
    huffman literals, distances;
    if (!build_huffman(&literals, lengths, literal_count) || !build_huffman(&distances, lengths + literal_count, distance_count)) {
        return false;
    }
    return inflate_codes(s, &literals, &distances);
}

bool unzip_inflate(const uint8_t *in, const size_t in_size, uint8_t *out, const size_t out_size)
{
    inflater s = {in, in_size, 0, 0, 0, out, out_size, 0, false};
    bool last = false;
    while (!last) {
        last = take_bits(&s, 1) != 0;
        const uint32_t kind = take_bits(&s, 2);
        bool ok;
        if (kind == 0) ok = inflate_stored(&s);
        else if (kind == 1) ok = inflate_fixed(&s);
        else if (kind == 2) ok = inflate_dynamic(&s);
        else ok = false;
        if (!ok || s.broken) return false;
    }
    return s.out_at == out_size;
}

bool unzip_stays(const char *name)
{
    if (name[0] == '/' || name[0] == '\0' || strchr(name, ':')) return false;
    for (const char *part = name; part; part = strchr(part, '/')) {
        if (*part == '/') part++;
        if (strncmp(part, "..", 2) == 0 && (part[2] == '/' || part[2] == '\0')) return false;
    }
    return true;
}
