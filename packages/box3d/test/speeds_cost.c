// What a touch's handler pays to ask how fast the two met (speeds_cost.purr, Box2D's and Box3D's): the
// fastest of 300 rounds of ten ticks, nanoseconds, in each of which 1,000 crates land, still and then spinning. Run the
// build that asks, the one that looks back and the one that reads nothing turn about; the difference over the touches a
// round is a touch's cost. Built by name in the release preset, and no part of the suites.

#include <inttypes.h>
#include <stdio.h>

#include "purr/time.h"
#include "speeds_cost.h"

enum { warmup = 20, rounds = 300, ticks = 10 };

int main(void)
{
    static purr_world w;
    for (int spins = 0; spins < 2; spins++) {
        purr_world_init(&w, 1.0f / 50.0f);
        w.Bench.spin = spins ? 0.5f : 0;
        for (int i = 0; i < warmup * ticks; i++) purr_world_tick(&w);
        const int before = w.Bench.touches;
        uint64_t fastest = UINT64_MAX;
        for (int i = 0; i < rounds; i++) {
            const uint64_t from = purr_time_now_ns();
            for (int k = 0; k < ticks; k++) purr_world_tick(&w);
            const uint64_t took = purr_time_now_ns() - from;
            if (took < fastest) fastest = took;
        }
        printf("%s: %" PRIu64 " ns a round, %d touches a round, sum %g\n", spins ? "spinning" : "still", fastest,
               (w.Bench.touches - before) / rounds, (double)w.Bench.sum);
        purr_world_free(&w);
    }
    return 0;
}
