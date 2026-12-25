#pragma once

#include "round.h"

enum { CR_DELIVERY_DELAY = 12 };

typedef struct cr_delivery cr_delivery;
typedef struct cr_delivery_stats {
    uint32_t delivered, lost, repaired, reordered, duplicates, max_batch, max_lag;
    uint32_t published, waiting, retries, part_bytes;
} cr_delivery_stats;

typedef enum cr_receipt { CR_INVALID, CR_ACCEPTED, CR_WAIT } cr_receipt;

cr_delivery *cr_delivery_create(uint32_t seed);
void cr_delivery_destroy(cr_delivery *d);
cr_delivery_stats cr_delivery_status(const cr_delivery *d);

// Publications have their own delivery schedule. The link owns its copy for a bounded retry.
bool cr_delivery_publish(cr_delivery *d, uint32_t tick, const cr_attachment *attachment);
bool cr_delivery_retry(cr_delivery *d, uint32_t number);
bool cr_delivery_parts(cr_delivery *d, uint32_t now, bool (*accept)(void *, const cr_upload *), void *user);

// Post one closed envelope per tick, then drain at the same tick from zero onward.
// CR_WAIT retains a complete envelope until its attachment arrives or the window expires.
// After the last post, drain for CR_DELIVERY_DELAY more ticks.
bool cr_delivery_post(cr_delivery *d, uint32_t tick, const uint8_t *bytes, uint32_t size);
bool cr_delivery_drain(cr_delivery *d, uint32_t now,
                       cr_receipt (*receive)(void *user, const uint8_t *bytes, uint32_t size), void *user);
bool cr_delivery_cases(void);
