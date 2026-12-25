#pragma once

#include "game.h"
#include "round.h"

// The default 150 ms, rounded to the closest whole tick.
enum { CR_HOLD_TICKS = (15 * CR_RATE + 50) / 100 };

// samples[0] is the local input for settled->Time.tick. No future relay data enters this check.
bool cr_oracle(const purr_world *settled, const purr_world *predicted, uint32_t slot,
               const Stride *samples, uint32_t count);
