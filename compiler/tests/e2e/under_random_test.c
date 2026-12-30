// What a run sees above and under entities as it moves them, for many random runs: compiler/tests/e2e/under_random.purr

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static void runs(const int above)
{
    static purr_world w;
    int checks = 0;
    for (int seed = 1; seed <= 600; seed++) {
        purr_world_init(&w, 0.05f);
        w.Board.seed = seed * 7919;
        w.Board.above = above;
        for (int i = 0; i < 3; i++) purr_world_tick(&w);
        if (w.Board.bad) printf("    seed %d: %d wrong, the first check %d\n", seed, w.Board.bad, w.Board.firstWhat);
        PURR_CHECK(w.Board.bad == 0 && w.Board.step == 3);
        checks += w.Board.checks;
        purr_world_free(&w);
    }
    PURR_CHECK(checks > 80000);
}

PURR_TEST(made_ones_moved) { runs(0); }

PURR_TEST(ones_with_rows_moved_too) { runs(1); }
