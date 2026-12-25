// Unity's `gameObject.layer` set from simulated code, in a game written in C# (compiler/csharp/tests/identity-layers-set,
// whose lowered Purr this is), run with the Box3D package: the object goes to the layer (what its code reads of
// `gameObject.layer`) and its collider with it (its CollisionFilter's category, which a query's layer mask finds it
// by). Every number below is worked out by hand from the C#'s comments: 50 ticks a second, nothing moves.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

#define FIND(type)                                                                     \
    static bool find_##type(type *out)                                                 \
    {                                                                                  \
        for (uint32_t i = 0; i < world.entities.next_unused; i++) {                    \
            const purr_entity e = purr_entity_in_slot(&world.entities, i);             \
            if (!purr_has_##type(&world, e)) continue;                                 \
            *out = purr_get_##type(&world, e);                                         \
            return true;                                                               \
        }                                                                              \
        return false;                                                                  \
    }
FIND(Shifter)
FIND(Looker)

// The Shifter's collider's filter
static bool shifter_filter(Box3D_CollisionFilter *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Shifter(&world, e) || !purr_has_Box3D_CollisionFilter(&world, e)) continue;
        *out = purr_get_Box3D_CollisionFilter(&world, e);
        return true;
    }
    return false;
}

static bool near1(const char *what, const int tick, const float v, const float want)
{
    if (fabsf(v - want) <= 1e-4f) return true;
    printf("    %s at tick %d is %.7g, not %g\n", what, tick, v, want);
    return false;
}

// Before the set the Default ray meets the Shifter's top and the Ghost ray nothing; the set moves the collider to
// Ghost, in the category 1 << 8 with Ghost's row of the matrix (every layer) and bit 32 as its mask, so the Default ray
// goes through to the floor and the Ghost ray meets the Shifter, from the tick after the set at the latest. Its code
// reads 8 of its layer the tick after the set, and a layer of 40 changes nothing
PURR_TEST(identity_layers_set_run_an_object_and_its_collider_go_to_the_layer)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Shifter s = {0};
    Looker l = {0};
    int tick = 0;
    // The bodies are made in the first tick's step, so the rays meet them from the second
    while (tick < 2) {
        purr_world_tick(&world);
        tick++;
    }
    PURR_REQUIRE(find_Shifter(&s) && find_Looker(&l));
    PURR_CHECK(s.ticks == 2);
    PURR_CHECK(near1("Looker.onDefault", tick, l.onDefault, 4.5f));
    PURR_CHECK(near1("Looker.onGhost", tick, l.onGhost, -1));
    PURR_CHECK(s.mine == 0);
    Box3D_CollisionFilter filter = {0};
    PURR_REQUIRE(shifter_filter(&filter));
    PURR_CHECK(filter.category == 1);
    // Tick 3 sets it
    purr_world_tick(&world);
    tick++;
    PURR_REQUIRE(find_Shifter(&s) && s.ticks == 3);
    PURR_REQUIRE(shifter_filter(&filter));
    if (filter.category != 1LL << 8) printf("    the filter's category after the set is 0x%llX\n", (unsigned long long)filter.category);
    PURR_CHECK(filter.category == 1LL << 8);
    PURR_CHECK(filter.mask == 0x1FFFFFFFFLL);
    // ...and from the next, the rays see it there and its code reads it
    purr_world_tick(&world);
    tick++;
    PURR_REQUIRE(find_Shifter(&s) && find_Looker(&l));
    PURR_CHECK(s.mine == 8);
    PURR_CHECK(near1("Looker.onDefault", tick, l.onDefault, 6));
    PURR_CHECK(near1("Looker.onGhost", tick, l.onGhost, 4.5f));
    // Tick 5 sets 40, which changes nothing
    for (int i = 0; i < 2; i++) {
        purr_world_tick(&world);
        tick++;
    }
    PURR_REQUIRE(find_Shifter(&s) && find_Looker(&l));
    PURR_CHECK(s.ticks == 6);
    PURR_CHECK(s.mine == 8);
    PURR_REQUIRE(shifter_filter(&filter));
    PURR_CHECK(filter.category == 1LL << 8);
    PURR_CHECK(near1("Looker.onGhost", tick, l.onGhost, 4.5f));
    purr_world_free(&world);
}
