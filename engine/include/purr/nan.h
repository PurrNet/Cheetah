#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include "purr/sha256.h"

// One NaN on every CPU.
//
// A float that isn't a number has other bits on one CPU than on another: x86
// makes 0xFFC00000 of 0/0, ARM 0x7FC00000, and WebAssembly whichever the CPU
// under it makes; of a double the same, in its high half. Nothing but the sign
// differs, and no operation but reading the bits tells the two apart. So the
// world keeps whichever its CPU made, which costs a game's code nothing, and
// whatever reads bits for the simulation, or compares two machines' bytes,
// reads the second as the first:
//
// - the hashes (purr_hash, purr_hash_more and purr_hash_wide), which know no
//   types: every 4 bytes from where a run starts that are 0x7FC00000, or
//   0x7FF80000 (a double's high half), go in with the sign bit set. An int of
//   2143289344 hashes as -4194304 does, and nothing else is affected.
// - the identity of a list or a mesh made while a game runs, the same way.
// - a delta's base (engine/src/delta.c), the same way, on both ends.
// - what knows its types (a Changed<T>, what a recipient is sent, Math.AsInt
//   and Math.Hash), in its floats alone: the functions here. (A map's keys
//   hold no floats.)
//
// A NaN with other bits than those, which only Math.AsFloat or C makes, is
// left as it is.

#define PURR_NAN_OTHER 0x7FC00000u
#define PURR_NAN_OTHER_HIGH 0x7FF80000u
#define PURR_NAN_SIGN 0x80000000u

static inline uint32_t purr_nan_bits(const uint32_t bits)
{
    return bits == PURR_NAN_OTHER ? bits | PURR_NAN_SIGN : bits;
}

static inline uint64_t purr_nan_bits_d(const uint64_t bits)
{
    return bits == (uint64_t)PURR_NAN_OTHER_HIGH << 32 ? bits | UINT64_C(1) << 63 : bits;
}

// Where a type's floats are, for code that has its bytes: `count` of them side
// by side from byte `at`, of 8 bytes each where `wide`.
typedef struct purr_floats {
    uint32_t at;
    uint32_t count;
    bool wide;
} purr_floats;

// The NaNs of a value whose floats are in `runs` runs, all the one.
static inline void purr_nan_one(void *value, const purr_floats *floats, const uint32_t runs)
{
    for (uint32_t r = 0; r < runs; r++) {
        uint8_t *at = (uint8_t *)value + floats[r].at;
        for (uint32_t i = 0; i < floats[r].count; i++) {
            if (floats[r].wide) {
                uint64_t bits;
                memcpy(&bits, at + (size_t)i * 8u, 8);
                bits = purr_nan_bits_d(bits);
                memcpy(at + (size_t)i * 8u, &bits, 8);
            } else {
                uint32_t bits;
                memcpy(&bits, at + (size_t)i * 4u, 4);
                bits = purr_nan_bits(bits);
                memcpy(at + (size_t)i * 4u, &bits, 4);
            }
        }
    }
}

// Whether two values of `size` bytes are the same but for which NaN they hold.
// For values memcmp found different, the rare case: `floats` are in order.
bool purr_nan_same(const void *a, const void *b, uint32_t size, const purr_floats *floats, uint32_t runs);

// purr_nan_one of each of the values of `stride` bytes that fill `bytes`. They
// are looked through for such a NaN first, many at a time.
void purr_nan_each(void *values, size_t bytes, uint32_t stride, const purr_floats *floats, uint32_t runs);

// Whether any 4 bytes of a run, from its start, are one of the other NaN's
// (or an int at or above 2143289344), and a copy of a run with those the one,
// as the hashes read it. `to` may be `from`.
bool purr_nan_any(const void *data, size_t size);
void purr_nan_words(void *to, const void *from, size_t size);

// purr_sha256_add of a run as purr_nan_words would copy it.
void purr_nan_sha256(purr_sha256 *s, const void *data, size_t size);
