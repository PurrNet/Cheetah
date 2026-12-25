#pragma once

#include "round.h"

typedef struct cr_stats {
    uint64_t start_hash, journal_digest, journal_bytes;
    uint32_t winner;
    int32_t score;
    uint64_t serial_ns, pool_ns; // Total wall time in purr_replay_check, including hashing
} cr_stats;

// Drive an ordinary dedicated server with a sorted trace. Both output arrays hold ticks entries.
// Zero the frames before use. They own any attachments copied from the server journal.
bool cr_reference(uint32_t seed, const cr_arrival *arrivals, uint32_t count, uint32_t ticks,
                  cr_frame *frames, uint64_t *hashes, cr_stats *stats);
// After success or a partial failure. The caller still owns the array.
void cr_reference_clear(cr_frame *frames, uint32_t ticks);
bool cr_reference_cases(void);
