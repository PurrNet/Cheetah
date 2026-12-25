// The order the simulation's methods run in between files, for a game written in C# (compiler/csharp/tests/
// identity-order, whose lowered Purr this is). Every method there changes one singleton, so each waits for the one
// before it, and each leaves its own digit: the digits of a tick are the order they ran in. The files' order is the
// order of their paths from the project's folder (effects/Glow.cs, Enemies/Orc.cs, Game.cs, Unit/Stats.cs, Unit.cs,
// Units/Archer.cs), then a file's methods as written.

#include "game.h"
#include "purr_test.h"

static purr_world world;

static bool made(void)
{
    bool glow = false, orc = false, stats = false, unit = false, archer = false;
    for (uint32_t i = 0; i < world.entities.next_unused; i++) {
        const purr_entity e = purr_entity_in_slot(&world.entities, i);
        glow = glow || purr_has_Glow(&world, e);
        orc = orc || purr_has_Orc(&world, e);
        stats = stats || purr_has_Stats(&world, e);
        unit = unit || purr_has_Unit(&world, e);
        archer = archer || purr_has_Archer(&world, e);
    }
    return glow && orc && stats && unit && archer;
}

PURR_TEST(identity_order_run_the_files_run_in_the_order_of_their_paths)
{
    purr_world_init(&world, 1.0f / 30.0f);
    // The scene's entities are made in the first tick: the ticks until they are all there count for nothing
    for (int i = 0; i < 3 && !made(); i++) purr_world_tick(&world);
    PURR_CHECK(made());
    for (int i = 0; i < 2; i++) {
        world.Trace.steps = 0;
        purr_world_tick(&world);
        PURR_CHECK(world.Trace.steps == 1234567);
    }
    purr_world_free(&world);
}
