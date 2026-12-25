// A game whose only functions that take a World are ones nothing calls
// (world_unused.purr): that it builds is the test, and it runs.

#include "game.h"
#include "purr_test.h"

PURR_TEST(functions_that_take_a_world_and_are_never_called_are_written)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    purr_world_tick(&w);
    PURR_CHECK(w.Probe.total == 11 + 12);
    purr_world_free(&w);
}
