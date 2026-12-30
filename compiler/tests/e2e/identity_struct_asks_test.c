// What a struct's method and a static one ask of the object they are handed, its layer and its tag, and change of it, in
// a game written in C# (compiler/csharp/tests/identity-struct-asks, whose lowered Purr this is). One Unit asks about
// itself and about another each tick. It puts the other on layer 8 on its first tick, tags it "Foe" on its third and
// "Boss" on its fifth: its code sees each from the tick after, on the other alone.

#include "game.h"
#include "purr_test.h"

static purr_world world;

PURR_TEST(identity_struct_asks_the_object_it_is_handed)
{
    purr_world_init(&world, 1.0f / 30.0f);
    purr_entity asker = {0};
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (purr_has_Unit(&world, e) && !purr_entity_is_null(purr_get_Unit(&world, e).other)) asker = e;
    }
    PURR_REQUIRE(!purr_entity_is_null(asker));
    const purr_entity other = purr_get_Unit(&world, asker).other;
    PURR_REQUIRE(purr_has_Unit(&world, other));
    for (int tick = 1; tick <= 7; tick++) {
        purr_world_tick(&world);
        const Unit unit = purr_get_Unit(&world, asker);
        PURR_CHECK(unit.ticks == tick);
        PURR_CHECK(unit.others == (tick >= 2));
        PURR_CHECK(unit.layer == (tick >= 2 ? 8 : 0));
        PURR_CHECK(unit.foes == (tick >= 4)); // (a Boss is one too)
        PURR_CHECK(!unit.mine && !unit.foe);
        PURR_CHECK(purr_has_UnityEngine_Tags_Foe(&world, other) == (tick == 3 || tick == 4));
        PURR_CHECK(purr_has_UnityEngine_Tags_Boss(&world, other) == (tick >= 5));
        PURR_CHECK(!purr_has_UnityEngine_Tags_Foe(&world, asker) && !purr_has_UnityEngine_Tags_Boss(&world, asker));
        PURR_CHECK(purr_get_Unit(&world, other).ticks == 0);
    }
}
