// The match's clock in a program that never sets its time scale (match_clock_plain.purr): what reads of the scaled clock
// is the plain one, to the bit, every tick has the fixed step, and the world has nothing of a scale.
#include <string.h>

#include "game.h"
#include "purr_test.h"

PURR_TEST(match_clock_plain_reads_the_ticks_own)
{
    static purr_world world;
    const float dt = 1.0f / 50.0f;
    purr_world_init(&world, dt);
    const purr_entity e = purr_entity_in_slot(&world.entities, 1);
    PURR_REQUIRE(purr_has_Reader(&world, e));
    for (int i = 1; i <= 12; i++) {
        purr_world_tick(&world);
        const Reader r = purr_get_Reader(&world, e);
        PURR_CHECK(r.ticks == i && r.steps == i && r.bumps == i && r.stepping);
        PURR_CHECK(r.delta == dt && r.dt == dt && r.stepDelta == dt && r.bumpDelta == dt);
        PURR_CHECK(r.t == (float)(i - 1) * dt && r.now == r.t && r.stepNow == r.t);
        PURR_CHECK(r.count == (double)(i - 1) && r.scale == 1.0f);
        PURR_CHECK(r.loops == i - 1); // Begun in the first tick, it goes round once in each after
    }
    const Reader r = purr_get_Reader(&world, e);
    PURR_CHECK(r.seconds == 6 && r.real == 6 && r.step == 3);
    // Time as it always was: nothing the scale would need
    PURR_CHECK(sizeof(Time) == 3 * sizeof(int32_t) + sizeof(float));
    purr_world_free(&world);
}
