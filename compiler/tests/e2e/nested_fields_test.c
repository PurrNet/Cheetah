#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world, copy;

static Results results(const purr_world *w)
{
    for (uint32_t slot = 1; slot < 8; slot++) {
        const purr_entity e = purr_entity_in_slot(&w->entities, slot);
        if (purr_has_Results(w, e)) return purr_get_Results(w, e);
    }
    return (Results){0};
}

// What an element's fields hold, changed where it is (nested_fields.purr): each tick it is what taking the element out
// and putting it back gives, past every end too, and a world copied meanwhile goes on as the one it was copied from.
PURR_TEST(an_elements_lists_are_changed_where_they_are)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int tick = 1; tick <= 200; tick++) {
        purr_world_tick(&world);
        if (tick == 100) purr_world_copy(&copy, &world);
    }
    const Results r = results(&world);
    if (r.firstFailure) printf("    tick %d differs\n", (int)r.firstFailure);
    PURR_CHECK(r.checks >= 199);
    PURR_CHECK(r.passed == r.checks);
    PURR_CHECK(purr_scratch_mark() == 0);
    for (int tick = 101; tick <= 200; tick++) purr_world_tick(&copy);
    PURR_CHECK(purr_world_hash(&copy) == purr_world_hash(&world));
    purr_world_free(&copy);
    purr_world_free(&world);
}

// Its lists' old blocks are let go of: churning takes no more memory
PURR_TEST(an_elements_lists_reuse_their_memory)
{
    purr_world_init(&world, 1.0f / 30.0f);
    for (int i = 0; i < 360; i++) purr_world_tick(&world);
    const uint64_t used = purr_heaps_used(&world.heap);
    for (int i = 0; i < 720; i++) purr_world_tick(&world);
    PURR_CHECK(purr_heaps_used(&world.heap) <= used + used / 4);
    purr_world_free(&world);
}
