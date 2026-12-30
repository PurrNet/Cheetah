// Places under a parent the same code has just spawned: compiler/tests/e2e/position_made.purr

#include <stdio.h>

#include "game.h"
#include "purr/list.h"
#include "purr_test.h"

static void places(const purr_world *w, const purr_list list, const float *want, const int count)
{
    PURR_REQUIRE(purr_list_count(list) == count);
    for (int i = 0; i < count; i++) {
        const float *at = purr_list_read(&w->heap, list, i, sizeof *at);
        if (!at || *at != want[i]) printf("    place %d is %g, not %g\n", i, at ? (double)*at : 0.0, (double)want[i]);
        PURR_CHECK(at && *at == want[i]);
    }
}

PURR_TEST(position_under_one_just_spawned_is_where_it_ends_up)
{
    static purr_world w;
    purr_world_init(&w, 0.05f);
    purr_world_tick(&w);
    places(&w, w.Seen.before, (const float[]){3, 0, 3, 4, 4, 4}, 6);
    places(&w, w.Seen.now, (const float[]){16, 10, 16, 18, 16, 5, 32, 104, 104}, 9);
    purr_world_tick(&w);
    places(&w, w.Seen.after, (const float[]){16, 10, 16, 18, 16, 5, 104, 104}, 8);
    purr_world_free(&w);
}
