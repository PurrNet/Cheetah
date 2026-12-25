// A class given to an entity later, for a game written in C# (compiler/csharp/tests/identity-added, whose lowered Purr
// this is). The scene, made as the world starts, has two torches, the first with a Burning of heat 2, the second
// without; in its first tick the second gives itself one of heat 7, which it has from the tick's end, and sends itself
// a Lit after the add. Burning's [On<T>] handler of EarlySpawned runs for the first, made with it, and not for the second:
// the moments are the entity's. Its handler of Lit runs at the tick's end with it there. Each
// Burning counts the ticks it has been there for: the second's from the tick after. What PCS0512's advice says.

#include "game.h"
#include "purr_test.h"

static purr_world world;

// The torch of `number`
static purr_entity torch(const int32_t number)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Torch(&world, e) && purr_get_Torch(&world, e).number == number) return e;
    }
    return (purr_entity){0};
}

PURR_TEST(a_class_given_later_hears_no_early_spawned)
{
    purr_world_init(&world, 1.0f / 30.0f); // The scene and its torches are made
    const purr_entity made = torch(0), given = torch(1);
    PURR_REQUIRE(purr_has_Torch(&world, made) && purr_has_Torch(&world, given));
    PURR_REQUIRE(purr_has_Burning(&world, made) && !purr_has_Burning(&world, given));
    PURR_CHECK(purr_get_Burning(&world, made).setUp == 1);

    purr_world_tick(&world); // The torches' first tick: the second is given its Burning at the tick's end
    PURR_REQUIRE(purr_has_Burning(&world, given));
    PURR_CHECK(purr_get_Torch(&world, given).ticks == 1);
    PURR_CHECK(purr_get_Burning(&world, given).heat == 7 && purr_get_Burning(&world, given).burned == 0);
    PURR_CHECK(purr_get_Burning(&world, given).lit == 12); // The Lit sent after the add found it, heat 7, and 5
    PURR_CHECK(purr_get_Burning(&world, made).lit == 0);

    for (int i = 0; i < 3; i++) purr_world_tick(&world);
    const Burning first = purr_get_Burning(&world, made), second = purr_get_Burning(&world, given);
    PURR_CHECK(first.setUp == 1 && first.heat == 2 && first.burned == 4);
    PURR_CHECK(second.setUp == 0); // Its Setup never ran
    PURR_CHECK(second.heat == 7 && second.burned == 3); // There from the tick after it was given
    purr_world_free(&world);
}
