// Unity's `gameObject.layer` set from simulated code on a 2D object, in a game written in C#
// (compiler/csharp/tests/identity-layers-set2d, whose lowered Purr this is), run with the Box2D package: the object goes
// to the layer (what its code reads of `gameObject.layer`) and its collider with it. On Default it had no filter, as the
// build bakes a 2D collider there, so the set gives it one, which comes in at the tick's end: the rays see it on its
// layer from the tick after next. Every number below is worked out by hand from the C#'s comments: 50 ticks a second,
// nothing moves.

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
FIND(Shifter2D)
FIND(Looker2D)

// The Shifter2D's collider's filter, where it has one
static bool shifter_filter(Box2D_CollisionFilter *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Shifter2D(&world, e) || !purr_has_Box2D_CollisionFilter(&world, e)) continue;
        *out = purr_get_Box2D_CollisionFilter(&world, e);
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

static void tick_to(int *tick, const int to)
{
    while (*tick < to) {
        purr_world_tick(&world);
        (*tick)++;
    }
}

// Before the set the Default ray meets the Shifter2D's top and the Ghost ray nothing, and it has no filter; the set
// gives it Ghost's, in the category 1 << 8 with Ghost's row of Physics 2D's matrix (every layer) and bit 32 as its mask,
// so the Default ray goes through to the floor and the Ghost ray meets the Shifter2D. Its code reads 8 of its layer the
// tick after the set. Back on Default, its filter is changed in the step of the tick that sets it, so the rays see it
// there from the next; and a layer of -1 changes nothing
PURR_TEST(identity_layers_set2d_run_an_object_and_its_collider_go_to_the_layer)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Shifter2D s = {0};
    Looker2D l = {0};
    Box2D_CollisionFilter filter = {0};
    int tick = 0;
    // The bodies are made in the first tick's step, so the rays meet them from the second
    tick_to(&tick, 2);
    PURR_REQUIRE(find_Shifter2D(&s) && find_Looker2D(&l));
    PURR_CHECK(s.ticks == 2);
    PURR_CHECK(near1("Looker2D.onDefault", tick, l.onDefault, 4.5f));
    PURR_CHECK(near1("Looker2D.onGhost", tick, l.onGhost, -1));
    PURR_CHECK(s.mine == 0);
    PURR_CHECK(!shifter_filter(&filter));
    // Tick 3 sets it: the filter is there at its end
    tick_to(&tick, 3);
    PURR_REQUIRE(shifter_filter(&filter));
    if (filter.category != 1LL << 8) printf("    the filter's category after the set is 0x%llX\n", (unsigned long long)filter.category);
    PURR_CHECK(filter.category == 1LL << 8);
    PURR_CHECK(filter.mask == 0x1FFFFFFFFLL);
    tick_to(&tick, 4);
    PURR_REQUIRE(find_Shifter2D(&s));
    PURR_CHECK(s.mine == 8);
    // ...and from the tick after next, the rays see it there
    tick_to(&tick, 5);
    PURR_REQUIRE(find_Looker2D(&l));
    PURR_CHECK(near1("Looker2D.onDefault", tick, l.onDefault, 6));
    PURR_CHECK(near1("Looker2D.onGhost", tick, l.onGhost, 4.5f));
    // Tick 6 sets Default, which the rays see from tick 7
    tick_to(&tick, 7);
    PURR_REQUIRE(find_Shifter2D(&s) && find_Looker2D(&l));
    PURR_CHECK(s.ticks == 7);
    PURR_CHECK(s.mine == 0);
    PURR_REQUIRE(shifter_filter(&filter));
    PURR_CHECK(filter.category == 1);
    PURR_CHECK(near1("Looker2D.onDefault", tick, l.onDefault, 4.5f));
    PURR_CHECK(near1("Looker2D.onGhost", tick, l.onGhost, -1));
    // Tick 8 sets -1, which changes nothing
    tick_to(&tick, 9);
    PURR_REQUIRE(find_Shifter2D(&s) && find_Looker2D(&l));
    PURR_CHECK(s.mine == 0);
    PURR_REQUIRE(shifter_filter(&filter));
    PURR_CHECK(filter.category == 1);
    PURR_CHECK(near1("Looker2D.onDefault", tick, l.onDefault, 4.5f));
    purr_world_free(&world);
}
