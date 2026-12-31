#include "game.h"
#include "purr_test.h"

static uint32_t live(const purr_world *w)
{
    uint32_t n = 0;
    for (size_t i = 0; i < sizeof w->purr_stores / sizeof w->purr_stores[0]; i++) n += w->purr_stores[i].live_count;
    return n;
}

PURR_TEST(rings_that_hold_rings_of_another_kind_go_with_them)
{
    static purr_world w;
    purr_world_init(&w, 1.0f / 60.0f);
    for (int i = 0; i < 30; i++) {
        purr_world_tick(&w);
        PURR_CHECK(w.Saw.sum == 1001 + 1101 + 1100 + 1110 + 2101 + 2110 + 3111 + 3110);
        PURR_CHECK(live(&w) == 18 + 10 + 4); // What the body, the bone and the cell lead to. Each tick makes enough to look
    }
    purr_world_free(&w);
}
