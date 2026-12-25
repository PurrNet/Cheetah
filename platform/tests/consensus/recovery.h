#pragma once

#include "relay.h"

// The caller reports asynchronously for slot 1 after the predicting client catches up.
// The other players use the same relay. No server state or server hashes are available.
typedef struct cr_recovery cr_recovery;
cr_recovery *cr_recovery_create(uint32_t seed);
bool cr_recovery_step(cr_recovery *test, cr_relay *room, const uint8_t *bytes, uint32_t size);
void cr_recovery_destroy(cr_recovery *test);
