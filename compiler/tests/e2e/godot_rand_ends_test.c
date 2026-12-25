// GDScript's randi_range(from, to) as Godot's, run in a match (godot/tests/lower/rand_range_ends.gd, lowered): both
// ends included, at int's top and bottom too, either way round, and the whole of int split evenly

#include "game.h"
#include "purr_test.h"

static purr_world w;

PURR_TEST(godot_randi_range_reaches_both_ends)
{
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 3; i++) purr_world_tick(&w);
    const Counts c = w.Counts;
    const int rolls = c.top + c.belowTop; // 64 a tick, as many ticks as the copy has seen
    PURR_CHECK(rolls >= 64 && rolls % 64 == 0);
    PURR_CHECK(c.top > 0 && c.belowTop > 0);
    PURR_CHECK(c.bottom > 0 && c.aboveBottom > 0 && c.bottom + c.aboveBottom == rolls);
    PURR_CHECK(c.swappedLow > 0 && c.swappedHigh > 0 && c.swappedOut == 0);
    PURR_CHECK(c.wholeNegative > rolls / 4 && c.wholePositive > rolls / 4 && c.wholeNegative + c.wholePositive == rolls);
    PURR_CHECK(c.knownLow > 0 && c.knownHigh > 0);
    purr_world_free(&w);
}
