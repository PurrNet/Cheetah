#pragma once

#include "game.h"
#include "round.h"
#include <string.h>

// Only player slots receive data. Capture the server slot from a trusted
// start, including declared defaults, bounds and the game's own Sanitize.
// Check both samples at an attach boundary so a snapshot cannot invent a
// button edge. Compare the full input encoding rather than struct padding.
static inline bool cr_neutral(const purr_world *world, const purr_input *initial)
{
    uint8_t expected[CR_BYTES], bytes[CR_BYTES];
    const purr_game *g = &purr_game_api;
    const uint32_t size = g->write_input(initial, expected, sizeof expected);
    return size && g->write_input(&world->inputs[PURR_SERVER_INPUT], bytes, sizeof bytes) == size &&
           !memcmp(bytes, expected, size) &&
           g->write_input(&world->previous_inputs[PURR_SERVER_INPUT], bytes, sizeof bytes) == size &&
           !memcmp(bytes, expected, size);
}
