// A hitbox's class that a clip turns on and off, in a game written in C# whose code turns nothing (compiler/csharp/tests/
// identity-active-clips, whose lowered Purr this is, with its bake.purr for what Unity's build declares and its
// objects.tprefab for the Fighter). In Unity the class hears OnEnable as each swing starts and OnDisable as it ends, and has
// no Update between them.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool fist(Fist *out)
{
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        if (!purr_entity_alive(&world.entities, e) || !purr_has_Fist(&world, e)) continue;
        *out = purr_get_Fist(&world, e);
        return true;
    }
    return false;
}

PURR_TEST(identity_active_clips_a_class_hears_its_turns)
{
    purr_world_init(&world, 1.0f / 30.0f);
    Fist f = {0}, was = {0};
    // The clip has it on for 3 ticks of every 10: saved off, it hears nothing until then. Its last tick is the one it's turned
    // off in, and none is in the one it's turned on in, as Unity's animator goes after Update
    for (int i = 0; i < 40; i++, was = f) {
        purr_world_tick(&world);
        if (!fist(&f)) continue;
        const bool on = was.swings > was.rests;
        PURR_CHECK(f.ticks - was.ticks == on);
        PURR_CHECK(on ? f.swings == was.swings : f.rests == was.rests);
        PURR_CHECK(f.hits == (f.swings ? 0 : 1)); // OnEnable comes after Awake, and not as it's made off
    }
    PURR_CHECK(f.swings == 4 && f.rests == 4 && f.ticks == 12);
    purr_world_free(&world);
}
