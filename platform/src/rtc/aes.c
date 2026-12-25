// AES-128 in Galois/Counter Mode (FIPS 197, NIST SP 800-38D), for pinned.c alone and only where the server has no
// ChaCha20: Windows' own TLS leaves that out by default, and every TLS 1.3 server has this one. Small and slow (some
// microseconds a block, which a match's hundred bytes a tick don't feel), and no table is read at a place the key
// says, as a cache would tell: eight bytes at a time go through the S-box as the arithmetic it is.

#include "rtc.h"

#include <string.h>

#define EACH 0x0101010101010101ull

// Times x in GF(2^8), each byte by itself
static uint64_t twice(const uint64_t a)
{
    return (a & 0x7f * EACH) << 1 ^ (a >> 7 & EACH) * 0x1b;
}

static uint64_t times(uint64_t a, const uint64_t b)
{
    uint64_t out = 0;
    for (int i = 0; i < 8; i++, a = twice(a)) out ^= a & (b >> i & EACH) * 0xff;
    return out;
}

static uint64_t turned(const uint64_t a, const int by)
{
    return (a & (0xffull >> by) * EACH) << by | (a >> (8 - by) & (0xffull >> (8 - by)) * EACH);
}

// The S-box: a byte's inverse, which is its 254th power, and an affine map
static uint64_t substituted(const uint64_t a)
{
    const uint64_t a2 = times(a, a), a3 = times(a2, a), a6 = times(a3, a3), a12 = times(a6, a6), a15 = times(a12, a3);
    uint64_t high = a15;
    for (int i = 0; i < 4; i++) high = times(high, high); // a^240
    const uint64_t x = times(times(high, a12), a2);
    return x ^ turned(x, 1) ^ turned(x, 2) ^ turned(x, 3) ^ turned(x, 4) ^ 0x63 * EACH;
}

static void substitute(uint8_t *bytes, const size_t size)
{
    for (size_t at = 0; at < size; at += 8) {
        const size_t n = size - at < 8 ? size - at : 8;
        uint64_t v = 0;
        memcpy(&v, bytes + at, n);
        v = substituted(v);
        memcpy(bytes + at, &v, n);
    }
}

static void round_keys(const uint8_t key[16], uint8_t keys[176])
{
    memcpy(keys, key, 16);
    uint8_t constant = 1;
    for (int i = 16; i < 176; i += 4) {
        uint8_t word[4];
        memcpy(word, keys + i - 4, 4);
        if (i % 16 == 0) {
            const uint8_t first = word[0];
            memmove(word, word + 1, 3);
            word[3] = first;
            substitute(word, 4);
            word[0] ^= constant;
            constant = (uint8_t)twice(constant);
        }
        for (int k = 0; k < 4; k++) keys[i + k] = keys[i - 16 + k] ^ word[k];
    }
}

static void encrypt(const uint8_t keys[176], const uint8_t in[16], uint8_t out[16])
{
    uint8_t s[16], t[16];
    for (int i = 0; i < 16; i++) s[i] = in[i] ^ keys[i];
    for (int round = 1; round <= 10; round++) {
        substitute(s, 16);
        for (int i = 0; i < 16; i++) t[i] = s[(i + 4 * (i % 4)) % 16]; // Each row turned by its number
        if (round < 10) { // Each column mixed
            for (int c = 0; c < 16; c += 4) {
                const uint8_t all = t[c] ^ t[c + 1] ^ t[c + 2] ^ t[c + 3];
                for (int r = 0; r < 4; r++)
                    s[c + r] = (uint8_t)(t[c + r] ^ all ^ twice((uint64_t)(t[c + r] ^ t[c + (r + 1) % 4])));
            }
        } else memcpy(s, t, 16);
        for (int i = 0; i < 16; i++) s[i] ^= keys[16 * round + i];
    }
    memcpy(out, s, 16);
}

typedef struct ghash {
    uint64_t h[2], sum[2];
} ghash;

static uint64_t get64(const uint8_t *p)
{
    return (uint64_t)rtc_get32(p) << 32 | rtc_get32(p + 4);
}

static void ghash_block(ghash *g, const uint64_t high, const uint64_t low)
{
    const uint64_t x[2] = {g->sum[0] ^ high, g->sum[1] ^ low};
    uint64_t v[2] = {g->h[0], g->h[1]}, z[2] = {0, 0};
    for (int i = 0; i < 128; i++) {
        const uint64_t take = 0 - (x[i >> 6] >> (63 - (i & 63)) & 1), carry = 0 - (v[1] & 1);
        z[0] ^= v[0] & take;
        z[1] ^= v[1] & take;
        v[1] = v[1] >> 1 | v[0] << 63;
        v[0] = v[0] >> 1 ^ (carry & 0xe100000000000000ull);
    }
    g->sum[0] = z[0];
    g->sum[1] = z[1];
}

static void ghash_padded(ghash *g, const uint8_t *data, size_t size)
{
    while (size) {
        uint8_t block[16] = {0};
        const size_t n = size < 16 ? size : 16;
        memcpy(block, data, n);
        ghash_block(g, get64(block), get64(block + 8));
        data += n;
        size -= n;
    }
}

static void counted(const uint8_t keys[176], const uint8_t nonce[12], const uint32_t count, uint8_t out[16])
{
    uint8_t in[16];
    memcpy(in, nonce, 12);
    rtc_put32(in + 12, count);
    encrypt(keys, in, out);
}

static void counter_mode(const uint8_t keys[176], const uint8_t nonce[12], const uint8_t *in, uint8_t *out, const size_t size)
{
    uint8_t stream[16];
    for (size_t i = 0; i < size; i++) {
        if (i % 16 == 0) counted(keys, nonce, (uint32_t)(i / 16) + 2u, stream);
        out[i] = in[i] ^ stream[i % 16];
    }
}

static void tag_of(const uint8_t keys[176], const uint8_t nonce[12], const uint8_t *ad, const size_t ad_size,
                   const uint8_t *sealed, const size_t size, uint8_t tag[16])
{
    static const uint8_t zeros[16];
    uint8_t h[16];
    encrypt(keys, zeros, h);
    ghash g = {{get64(h), get64(h + 8)}, {0, 0}};
    ghash_padded(&g, ad, ad_size);
    ghash_padded(&g, sealed, size);
    ghash_block(&g, (uint64_t)ad_size * 8u, (uint64_t)size * 8u);
    counted(keys, nonce, 1, tag);
    for (int i = 0; i < 16; i++) tag[i] ^= (uint8_t)(g.sum[i >> 3] >> (56 - 8 * (i & 7)));
}

void rtc_aes_seal(const uint8_t key[16], const uint8_t nonce[12], const uint8_t *ad, const size_t ad_size,
                  const uint8_t *text, const size_t size, uint8_t *out)
{
    uint8_t keys[176];
    round_keys(key, keys);
    counter_mode(keys, nonce, text, out, size);
    tag_of(keys, nonce, ad, ad_size, out, size, out + size);
}

bool rtc_aes_open(const uint8_t key[16], const uint8_t nonce[12], const uint8_t *ad, const size_t ad_size,
                  const uint8_t *sealed, const size_t sealed_size, uint8_t *out)
{
    if (sealed_size < 16) return false;
    const size_t size = sealed_size - 16;
    uint8_t keys[176], tag[16], other = 0;
    round_keys(key, keys);
    tag_of(keys, nonce, ad, ad_size, sealed, size, tag);
    for (size_t i = 0; i < 16; i++) other |= (uint8_t)(tag[i] ^ sealed[size + i]);
    if (other) return false;
    counter_mode(keys, nonce, sealed, out, size);
    return true;
}
