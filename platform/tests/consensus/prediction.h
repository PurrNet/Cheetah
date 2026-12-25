#pragma once

#include "relay.h"
#include "presentation.h"
#include "lead.h"

typedef struct cr_prediction cr_prediction;

typedef struct cr_progress {
    uint32_t settled, replayed, peak, late, reused;
    uint32_t downloads, waiting, retries, part_bytes;
} cr_progress;

// Slot 1. Only closed bytes and the local clock go in. Every settled hash comes back out.
cr_prediction *cr_prediction_create(uint32_t seed);
void cr_prediction_destroy(cr_prediction *p);
bool cr_prediction_publish(cr_prediction *p, uint32_t tick, const cr_attachment *attachment);
bool cr_prediction_step(cr_prediction *p, uint32_t now, const uint8_t *bytes, uint32_t size);
cr_progress cr_progress_of(const cr_prediction *p);
// Read the hashes for ticks settled by the most recent step before advancing again.
uint64_t cr_settled_hash(const cr_prediction *p, uint32_t tick);
// The socket supplies complete records. The local clock can advance without one.
enum { CR_SAMPLE_MARGIN = 3, CR_LIVE_BATCH = 8 };
cr_prediction *cr_predict_live(uint32_t seed, uint32_t slot, const purr_world *base,
                               const purr_input *neutral, cr_presentation *view);
bool cr_predict_queue(cr_prediction *p, const cr_frame *closed);
bool cr_predict_update(cr_prediction *p, uint32_t clock, uint32_t lead);
uint32_t cr_sampled(const cr_prediction *p);
bool cr_sampled_input(const cr_prediction *p, uint32_t tick, cr_payload *input);
const purr_world *cr_verified(const cr_prediction *p);
bool cr_prediction_cases(void);
bool cr_prediction_bad_payloads(const cr_payload *boost, const cr_attachment *bad);
