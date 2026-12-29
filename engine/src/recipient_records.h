#pragma once

#include <stdbool.h>
#include <stdint.h>

// Maximum `now` byte count coded by purr_recipient_records_pack; larger bodies use purr_recipient_delta_pack_raw.
#define PURR_RECIPIENT_RECORDS_MAX 16384u

// Leading mode byte distinguishing record-coded payloads from purr_recipient_delta_pack_raw (modes 0, 1, 2).
#define PURR_RECIPIENT_MODE_RECORDS 3u

// Adaptive byte-level XOR range coder over the shared header and entity records of a visibility repair.
// `ends` is the in-memory boundary stream written by purr_game.client_changes (for pack) or
// purr_game.client_changes_base (for unpack). Returns malloc'd bytes (without the mode byte) or NULL.
uint8_t *purr_recipient_records_pack(const uint8_t *now, uint32_t now_size, const uint8_t *was, uint32_t was_size,
                                     const uint8_t *ends, uint32_t ends_size, uint32_t *out_size);

// Whether that took so little off `now_size` bytes that spans that moved may be most of them (a list that lost its
// first), which purr_recipient_delta_pack_raw copies from where they were: worth packing that way too, for the smaller.
static inline bool purr_recipient_records_took_little(const uint32_t packed_size, const uint32_t now_size)
{
    return packed_size > now_size / 4u;
}

// Decodes `packed` (without the mode byte) into `out_now` (exact `now_size` bytes).
// Rejects malformed, truncated, or trailing input and any size sum other than `now_size`.
bool purr_recipient_records_unpack(uint8_t *out_now, uint32_t now_size, const uint8_t *was, uint32_t was_size,
                                   const uint8_t *ends, uint32_t ends_size, const uint8_t *packed,
                                   uint32_t packed_size);
