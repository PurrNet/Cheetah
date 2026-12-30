// What a run sees of the components it adds, takes away, sets and edits, for many random runs: compiler/tests/e2e/added_random.purr

#include <stdio.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(added_as_a_model_says)
{
    static purr_world w;
    int checks = 0;
    for (int seed = 1; seed <= 40; seed++) {
        purr_world_init(&w, 0.05f);
        w.Board.seed = seed * 7919;
        for (int i = 0; i < 40; i++) purr_world_tick(&w);
        if (w.Board.bad) printf("    seed %d: %d wrong, the first in tick %d, check %d\n", seed, w.Board.bad, w.Board.firstBad, w.Board.firstWhat);
        PURR_CHECK(w.Board.bad == 0 && w.Board.step == 40);
        checks += w.Board.checks;
        purr_world_free(&w);
    }
    PURR_CHECK(checks > 300000);
}
