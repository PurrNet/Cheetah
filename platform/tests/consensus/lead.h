#pragma once

#include "trace.h"
#include <stddef.h>

enum { CR_MIN_LEAD = 3, CR_SEND_LEAD = 5, CR_MAX_LEAD = 12 };
// The fault schedule is fixed across all lead settings. Hold by trace
// arrival, release at a settled boundary and drop by input tick.
enum { CR_HOLD_AT = 86, CR_HOLD_END = 106, CR_RELEASE_AT = 101, CR_DROP_AT = 120, CR_DROP_END = 140 };
static inline bool cr_held_input(const cr_arrival *a)
{
    return a->at / CR_STEP >= CR_HOLD_AT && a->at / CR_STEP < CR_HOLD_END;
}

static inline bool cr_dropped_input(uint32_t tick)
{
    return tick >= CR_DROP_AT && tick < CR_DROP_END;
}

// Protocol 1 has no server clock timestamps. The only feedback is the late
// bit for a tick we actually sent. Tag it with the setting that produced it.
typedef struct cr_lead {
    uint32_t value, generation, recent, clean;
} cr_lead;

typedef struct cr_attempt {
    double sampled;
    uint32_t generation;
    bool eligible;
} cr_attempt;

typedef struct cr_timing {
    cr_lead lead;
    cr_attempt attempts[CR_TICKS];
    double accepted[CR_TICKS];
    uint32_t eligible, missed, unsent, live, total, highest, raises, decreases;
    bool adaptive;
} cr_timing;

// One ledger for this bounded trial only. Reattach clears outstanding
// feedback, keeping the measurements of earlier live ticks.
void cr_timing_init(cr_timing *t, const cr_arrival *arrivals, uint32_t count,
                    uint32_t slot, bool impair, bool adaptive);
void cr_timing_attach(cr_timing *t, uint32_t tick);
void cr_timing_sample(cr_timing *t, uint32_t first, uint32_t end, double now);
void cr_timing_send(cr_timing *t, uint32_t tick);
bool cr_timing_close(cr_timing *t, uint32_t tick, bool late, double now);
int cr_timing_json(cr_timing *t, char *out, size_t capacity);
bool cr_lead_cases(void);
