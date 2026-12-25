// A match's own time scale set as the match starts: the waits its start begins (Time.Scale, Wait.Seconds, Wait.Steps).
#include "game.h"
#include "purr_test.h"

static purr_world world;

// Each counts from the first tick, at the scale that tick runs at, whichever of the start's handlers began it
PURR_TEST(match_clock_start_a_wait_is_as_long_whichever_handler_begins_it)
{
    static const struct {
        float scale;
        int seconds, steps; // The ticks run by when each goes on: the first, and five ticks' time or three steps after it
    } matches[] = {{1.0f, 6, 4}, {0.5f, 11, 6}, {0.3f, 18, 10}, {0.25f, 21, 12}, {0.0f, 0, 0}};
    for (size_t i = 0; i < sizeof matches / sizeof *matches; i++) {
        const purr_start start = {.scene = 0, .value.Slowed = {.scale = matches[i].scale}};
        purr_world_start(&world, 1.0f / 50.0f, &start);
        purr_entity waiter = {0};
        for (uint32_t slot = 0; slot < 4 && !purr_has_Waiter(&world, waiter); slot++) waiter = purr_entity_in_slot(&world.entities, slot);
        PURR_REQUIRE(purr_has_Waiter(&world, waiter));
        for (int tick = 0; tick < 60; tick++) purr_world_tick(&world);
        const Waiter w = purr_get_Waiter(&world, waiter);
        PURR_CHECK(w.after == matches[i].seconds && w.before == w.after && w.beside == w.after);
        PURR_CHECK(w.stepsAfter == matches[i].steps && w.steps == w.stepsAfter);
        purr_world_free(&world);
    }
}
