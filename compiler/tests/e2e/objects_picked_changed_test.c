#include <stdio.h>

#include "game.h"
#include "purr_test.h"

// What each function of the game says, in the order they run, worked out by hand
static const int says[] = {
    5051, 2, 440, 93,                      // Picked
    8029, 4, 200, 18343, 15302, 21,        // Given
    7063, 115, 638941, 141,                // Classes
    1236, 123243, 2408, 21, 26, 2628, 7778, // Ordered
    211441, 12340, 1076,                   // Made
    217006, 21671, 872                     // Inside
};
enum { SAYS = sizeof says / sizeof *says };

PURR_TEST(what_a_call_gives_or_a_line_picks_is_changed_where_it_is)
{
    static purr_world w;
    purr_world_init(&w, 1.0f);
    purr_world_tick(&w);
    PURR_CHECK(w.Said.count == SAYS);
    for (int i = 0; i < SAYS; i++) {
        if (w.Said.all.at[i] != says[i]) printf("%d: %d, not %d\n", i, w.Said.all.at[i], says[i]);
        PURR_CHECK(w.Said.all.at[i] == says[i]);
    }
    purr_world_free(&w);
}
