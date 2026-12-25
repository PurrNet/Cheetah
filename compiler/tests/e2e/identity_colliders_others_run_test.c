// Another object's colliders turned off and on and made triggers from code (compiler/csharp/tests/
// identity-colliders-others, whose lowered Purr this is), run with the Box3D package on the scene the build would write
// (yard.tprefab): a crate rests on each of the Wall's three colliders until that one is off, and on no other's account.
// 50 ticks a second.

#include <math.h>
#include <stdio.h>

#include "game.h"
#include "purr_test.h"

static purr_world world;

static Keeper keeper(void)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Keeper(&world, e)) return purr_get_Keeper(&world, e);
    }
    return (Keeper){0};
}

// How high the crate over the Wall's collider `over` is
static float crate(const int over)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Crate(&world, e) && purr_get_Crate(&world, e).over == over) return purr_get_Box3D_Body(&world, e).position.y;
    }
    return NAN;
}

static void tick_to(const int to)
{
    while (keeper().ticks < to) purr_world_tick(&world);
}

static bool rests(const int over, const float at)
{
    if (fabsf(crate(over) - at) < 0.02f) return true;
    printf("    crate %d at %.9g on tick %d, not %.9g\n", over, (double)crate(over), (int)keeper().ticks, (double)at);
    return false;
}

PURR_TEST(identity_colliders_others_run_each_alone)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(2);
    PURR_CHECK(keeper().secondOn && !keeper().ballTrigger && !keeper().hasCapsule && !keeper().noneThere);
    PURR_CHECK(rests(0, 0.7f) && rests(1, 0.7f) && rests(2, 0.7f));
    // The second off, by a field: its crate falls, the first's and the child's stay
    tick_to(9);
    PURR_CHECK(!keeper().secondOn);
    PURR_CHECK(rests(0, 0.7f) && crate(1) < 0.65f && rests(2, 0.7f));
    // The first off, the child's a trigger: all on the floor
    tick_to(59);
    PURR_CHECK(rests(0, -0.8f) && rests(1, -0.8f) && rests(2, -0.8f));
    PURR_CHECK(keeper().found == 3 && keeper().secondOn && !keeper().ballTrigger);
    // The list's off, then on
    tick_to(60);
    PURR_CHECK(!keeper().secondOn);
    tick_to(99);
    PURR_CHECK(keeper().secondOn && !keeper().rayWasSecond);
    // The ray meets the second, which it turns off; after, it meets nothing
    tick_to(102);
    PURR_CHECK(keeper().rayWasSecond && !keeper().secondOn);
    purr_world_free(&world);
}

// The child's is a trigger from the tenth tick to the thirtieth
PURR_TEST(identity_colliders_others_run_a_trigger)
{
    purr_world_init(&world, 1.0f / 50.0f);
    purr_world_tick(&world);
    tick_to(10);
    PURR_CHECK(keeper().ballTrigger);
    tick_to(29);
    PURR_CHECK(keeper().ballTrigger && crate(2) < 0.0f && crate(0) < 0.5f);
    tick_to(30);
    PURR_CHECK(!keeper().ballTrigger);
    purr_world_free(&world);
}
