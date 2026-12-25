// Checking RSA signatures, for a server whose certificate has an RSA key (pinned.c). Everything here is public, so
// nothing has to take the same time whatever the numbers are; a private key never comes near it.

#include "rtc.h"

#include <string.h>

#define LIMBS (RTC_RSA_BYTES / 4)

typedef struct number {
    uint32_t limb[LIMBS]; // The least first
} number;

static void read_number(number *n, const uint8_t *data, const size_t size)
{
    memset(n, 0, sizeof *n);
    for (size_t i = 0; i < size; i++) n->limb[i / 4] |= (uint32_t)data[size - 1 - i] << (8 * (i % 4));
}

static bool less(const number *a, const number *b, const size_t limbs)
{
    for (size_t i = limbs; i-- > 0;) {
        if (a->limb[i] != b->limb[i]) return a->limb[i] < b->limb[i];
    }
    return false;
}

static void subtract(number *a, const number *b, const size_t limbs)
{
    uint64_t borrow = 0;
    for (size_t i = 0; i < limbs; i++) {
        const uint64_t d = (uint64_t)a->limb[i] - b->limb[i] - borrow;
        a->limb[i] = (uint32_t)d;
        borrow = d >> 63;
    }
}

// a * b / 2^(32 * limbs) mod n (Montgomery's product, a limb at a time)
static void multiply(number *out, const number *a, const number *b, const number *n, const uint32_t inverse, const size_t limbs)
{
    uint32_t t[LIMBS + 2] = {0};
    for (size_t i = 0; i < limbs; i++) {
        uint64_t carry = 0;
        for (size_t j = 0; j < limbs; j++) {
            carry += (uint64_t)a->limb[i] * b->limb[j] + t[j];
            t[j] = (uint32_t)carry;
            carry >>= 32;
        }
        carry += t[limbs];
        t[limbs] = (uint32_t)carry;
        t[limbs + 1] = (uint32_t)(carry >> 32);
        const uint32_t m = t[0] * inverse;
        carry = ((uint64_t)m * n->limb[0] + t[0]) >> 32;
        for (size_t j = 1; j < limbs; j++) {
            carry += (uint64_t)m * n->limb[j] + t[j];
            t[j - 1] = (uint32_t)carry;
            carry >>= 32;
        }
        carry += t[limbs];
        t[limbs - 1] = (uint32_t)carry;
        t[limbs] = t[limbs + 1] + (uint32_t)(carry >> 32);
    }
    number result = {{0}};
    memcpy(result.limb, t, limbs * sizeof t[0]);
    if (t[limbs] || !less(&result, n, limbs)) subtract(&result, n, limbs);
    *out = result;
}

// signature^65537 mod n
static bool power(const rtc_rsa_key *key, const uint8_t *signature, uint8_t out[RTC_RSA_BYTES])
{
    const size_t limbs = key->size / 4;
    number n, s, x, r = {{0}};
    read_number(&n, key->n, key->size);
    read_number(&s, signature, key->size);
    if (!less(&s, &n, limbs)) return false;
    uint32_t inverse = 1;
    for (int i = 0; i < 5; i++) inverse *= 2 - n.limb[0] * inverse; // Of n's lowest limb, which is odd
    inverse = 0u - inverse;
    // 2^(64 * limbs) mod n, by doubling 1
    r.limb[0] = 1;
    for (size_t i = 0; i < 64 * limbs; i++) {
        const uint32_t top = r.limb[limbs - 1] >> 31;
        for (size_t j = limbs; j-- > 1;) r.limb[j] = r.limb[j] << 1 | r.limb[j - 1] >> 31;
        r.limb[0] <<= 1;
        if (top || !less(&r, &n, limbs)) subtract(&r, &n, limbs);
    }
    multiply(&s, &s, &r, &n, inverse, limbs);
    x = s;
    for (int i = 0; i < 16; i++) multiply(&x, &x, &x, &n, inverse, limbs);
    multiply(&x, &x, &s, &n, inverse, limbs);
    const number one = {{1}};
    multiply(&x, &x, &one, &n, inverse, limbs);
    for (size_t i = 0; i < key->size; i++) out[key->size - 1 - i] = (uint8_t)(x.limb[i / 4] >> (8 * (i % 4)));
    return true;
}

// EMSA-PSS (RFC 8017, 9.1.2), with a salt as long as the hash, as TLS has it
bool rtc_rsa_pss_verify(const rtc_rsa_key *key, const uint8_t hash[32], const uint8_t *signature, const size_t size)
{
    uint8_t em[RTC_RSA_BYTES], checked[8 + 32 + 32] = {0}, again[32];
    if (size != key->size || !power(key, signature, em)) return false;
    const size_t db = size - 32 - 1; // The masked part, then the hash and 0xbc: every key's top bit is set (rtc_cert_rsa)
    if (em[size - 1] != 0xbc || em[0] & 0x80) return false;
    const uint8_t *h = em + db;
    for (size_t at = 0, block = 0; at < db; at += 32, block++) { // MGF1
        uint8_t seed[36], mask[32];
        memcpy(seed, h, 32);
        rtc_put32(seed + 32, (uint32_t)block);
        rtc_sha256_of(seed, sizeof seed, mask);
        for (size_t i = 0; i < 32 && at + i < db; i++) em[at + i] ^= mask[i];
    }
    em[0] &= 0x7f;
    for (size_t i = 0; i < db - 33; i++) {
        if (em[i]) return false;
    }
    if (em[db - 33] != 1) return false;
    memcpy(checked + 8, hash, 32);
    memcpy(checked + 40, em + db - 32, 32);
    rtc_sha256_of(checked, sizeof checked, again);
    return memcmp(again, h, 32) == 0;
}
