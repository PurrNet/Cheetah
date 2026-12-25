// Unity's `collider.enabled` set from simulated code, in a game written in C# (compiler/csharp/tests/
// identity-colliders-enabled, whose lowered Purr this is), run with the Box3D package: off, the collider's filter is of
// no category and no mask, so the crate resting on it falls through and no query finds it; a layer set while it's off
// leaves it off; on again, it's on its object's layer, the new one. Every number below is worked out by hand from the
// C#'s comments: 50 ticks a second.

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
FIND(Switcher)
FIND(Looker)

// The Switcher's collider's filter, and its layer (0 with none)
static bool switcher_filter(Box3D_CollisionFilter *out, int *layer)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Switcher(&world, e) || !purr_has_Box3D_CollisionFilter(&world, e)) continue;
        *out = purr_get_Box3D_CollisionFilter(&world, e);
        *layer = purr_has_UnityEngine_Layer(&world, e) ? purr_get_UnityEngine_Layer(&world, e).value : 0;
        return true;
    }
    return false;
}

// The crate's height
static bool crate_height(float *y)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_has_Crate(&world, e) || !purr_has_Box3D_Body(&world, e)) continue;
        *y = purr_get_Box3D_Body(&world, e).position.y;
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

// On, the Default ray meets the Switcher's top and the crate rests on it. Off from the third tick: the filter is of no
// category and no mask at once, the rays go through to the floor from the next tick (a query is of the world the last
// step left), and the crate falls through and rests on the floor. A layer set on the fifth tick puts the object on
// Ghost and leaves its collider off. On the sixtieth it's on again, on Ghost: the Ghost ray meets it from the next tick
// and the Default ray still goes through to the floor (past the crate, which the Looker isn't over)
PURR_TEST(identity_colliders_enabled_run_off_meets_nothing_and_comes_back_on_its_layer)
{
    purr_world_init(&world, 1.0f / 50.0f);
    Switcher s = {0};
    Looker l = {0};
    Box3D_CollisionFilter filter = {0};
    int layer = -1, tick = 0;
    float y = 0;
    // The bodies are made in the first tick's step, so the rays meet them from the second
    tick_to(&tick, 2);
    PURR_REQUIRE(find_Switcher(&s) && find_Looker(&l));
    PURR_CHECK(s.ticks == 2);
    PURR_CHECK(s.on);
    PURR_CHECK(near1("Looker.onDefault", tick, l.onDefault, 4.5f));
    PURR_CHECK(near1("Looker.onGhost", tick, l.onGhost, -1));
    PURR_CHECK(l.metOn);
    PURR_REQUIRE(crate_height(&y));
    if (!(y > 0.65f)) printf("    the crate at tick %d is at %.7g, not on the Switcher\n", tick, y);
    PURR_CHECK(y > 0.65f);
    // Tick 3 turns it off
    tick_to(&tick, 3);
    PURR_REQUIRE(switcher_filter(&filter, &layer));
    PURR_CHECK(filter.category == 0);
    PURR_CHECK(filter.mask == 0);
    // ...and from the next the rays go through it and its code reads it off
    tick_to(&tick, 4);
    PURR_REQUIRE(find_Switcher(&s) && find_Looker(&l));
    PURR_CHECK(!s.on);
    PURR_CHECK(near1("Looker.onDefault", tick, l.onDefault, 6));
    PURR_CHECK(near1("Looker.onGhost", tick, l.onGhost, -1));
    PURR_CHECK(l.metOn);
    // Tick 5 sets Ghost, which leaves it off
    tick_to(&tick, 6);
    PURR_REQUIRE(switcher_filter(&filter, &layer));
    PURR_CHECK(layer == 8);
    if (filter.category != 0) printf("    the filter's category after the layer set is 0x%llX\n", (unsigned long long)filter.category);
    PURR_CHECK(filter.category == 0);
    PURR_CHECK(filter.mask == 0);
    // By tick 59 the crate has fallen through and rests on the floor
    tick_to(&tick, 59);
    PURR_REQUIRE(find_Switcher(&s) && find_Looker(&l) && crate_height(&y));
    PURR_CHECK(!s.on);
    PURR_CHECK(near1("Looker.onGhost", tick, l.onGhost, -1));
    if (!(fabsf(y + 0.8f) < 0.02f)) printf("    the crate at tick %d is at %.7g, not on the floor\n", tick, y);
    PURR_CHECK(fabsf(y + 0.8f) < 0.02f);
    // Tick 60 turns it on, on Ghost
    tick_to(&tick, 60);
    PURR_REQUIRE(switcher_filter(&filter, &layer));
    PURR_CHECK(filter.category == 1LL << 8);
    PURR_CHECK(filter.mask == 0x1FFFFFFFFLL);
    tick_to(&tick, 61);
    PURR_REQUIRE(find_Switcher(&s) && find_Looker(&l) && crate_height(&y));
    PURR_CHECK(s.on);
    PURR_CHECK(near1("Looker.onDefault", tick, l.onDefault, 6));
    PURR_CHECK(near1("Looker.onGhost", tick, l.onGhost, 4.5f));
    PURR_CHECK(l.metOn);
    PURR_CHECK(fabsf(y + 0.8f) < 0.02f);
    purr_world_free(&world);
}
