#pragma once

// Lists, maps and objects that are in a value more than once (purr_packet_hold), for who goes through such a value: in
// the packet each is one entry, and its handle says PURR_PACKET_AGAIN from the second time on. A component has its own, so
// one of its fields may begin with what another had first.

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include "purr/embed_game.h"

// The entries of two packets that were found in the same place of two values so far, or those of one with themselves
typedef struct purr_packet_pairs {
    uint32_t *at; // {an entry's place and which packet's it is, the other's place}, none where both are 0
    uint32_t count, capacity;
} purr_packet_pairs;

static inline uint32_t *purr_packet_pair_at(uint32_t *at, const uint32_t capacity, const uint32_t key)
{
    uint32_t i = key * 2654435761u >> 7 & (capacity - 1u);
    while (at[i * 2u] && at[i * 2u] != key) i = (i + 1u) & (capacity - 1u);
    return &at[i * 2u];
}

// Whether what two handles name can be the same thing in two values: none in both, or in each what was in the same places so
// far. `first` where it's in neither value yet, to be compared, or gone through, now
static inline bool purr_packet_pair(purr_packet_pairs *p, const uint32_t a, const uint32_t b, bool *first)
{
    const uint32_t key[2] = {(a & ~PURR_PACKET_AGAIN) << 1, (b & ~PURR_PACKET_AGAIN) << 1 | 1u};
    *first = false;
    if (!key[0] || key[1] == 1u) return !key[0] && key[1] == 1u;
    if (p->count * 2u >= p->capacity) {
        const uint32_t grown = p->capacity ? p->capacity * 2u : 32u;
        uint32_t *const more = calloc((size_t)grown * 2u, sizeof *more);
        if (!more) return false;
        for (uint32_t i = 0; i < p->capacity; i++) {
            if (!p->at[i * 2u]) continue;
            uint32_t *const to = purr_packet_pair_at(more, grown, p->at[i * 2u]);
            to[0] = p->at[i * 2u];
            to[1] = p->at[i * 2u + 1u];
        }
        free(p->at);
        p->at = more;
        p->capacity = grown;
    }
    uint32_t *const one = purr_packet_pair_at(p->at, p->capacity, key[0]);
    if (one[0]) return one[1] == key[1];
    *first = true;
    one[0] = key[0];
    one[1] = key[1];
    uint32_t *const two = purr_packet_pair_at(p->at, p->capacity, key[1]);
    if (two[0]) return false; // (Another's in the first)
    two[0] = key[1];
    two[1] = key[0];
    p->count += 2u;
    return true;
}

static inline void purr_packet_pairs_free(purr_packet_pairs *p)
{
    free(p->at);
    *p = (purr_packet_pairs){0};
}
