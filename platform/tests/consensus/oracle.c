#include "oracle.h"

#include <inttypes.h>
#include <stdio.h>

bool cr_oracle(const purr_world *settled, const purr_world *predicted, uint32_t slot,
               const Stride *samples, uint32_t count)
{
    const purr_game *g = &purr_game_api;
    if (!settled || !predicted || (count && !samples) || slot >= PURR_GAME_PLAYERS ||
        g->tick_rate != CR_RATE || g->prediction != PURR_PREDICTION_ROLLBACK ||
        !g->let_go_inputs || g->predict_inputs || g->predict_far) return false;
    const int32_t base = settled->Time.tick, tip = predicted->Time.tick;
    if (base < 0 || tip < base || (uint32_t)(tip - base) != count) {
        fprintf(stderr, "prediction slot %u: settled=%d tip=%d samples=%u\n", slot, base, tip, count);
        return false;
    }

    // Rebuild the whole guess from scratch. The race has no speculative commands or joins.
    // Keep remote inputs for the first nine ticks. On the tenth, reset both samples so
    // letting go of a remote sprint cannot invent a button edge.
    purr_world world = {0};
    purr_world_copy(&world, settled);
    const purr_player_id me = purr_player_from_index((int32_t)slot);
    for (uint32_t i = 0; i < count; i++) {
        if (i == CR_HOLD_TICKS) {
            for (uint32_t p = 0; p < PURR_SERVER_INPUT; p++) {
                if (p != slot) world.inputs[p] = world.previous_inputs[p] = (Stride){0};
            }
        }
        purr_world_set_input(&world, me, samples[i]);
        purr_world_tick(&world);
    }
    const uint64_t expected = purr_world_hash(&world), actual = purr_world_hash(predicted);
    purr_world_free(&world);
    if (expected == actual) return true;
    fprintf(stderr, "prediction slot %u: settled=%d tip=%d expected=%016" PRIx64 " actual=%016" PRIx64 "\n",
            slot, base, tip, expected, actual);
    return false;
}
