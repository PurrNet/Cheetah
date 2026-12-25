#pragma once

#include "round.h"

enum { CR_TICKS = 600, CR_EXIT_TICK = 450 };

// Also sampled by the predicting client, including ticks lost on the way to the relay.
void cr_sample(uint32_t seed, uint32_t player, uint32_t tick, void *input);

uint32_t cr_large_count(uint32_t players);
// Sorted arrival log generated before either implementation sees a sample. The same allocation
// owns the upload bytes referenced by its entries. Free with free().
cr_arrival *cr_trace(uint32_t seed, uint32_t players, uint32_t *count, bool large);
