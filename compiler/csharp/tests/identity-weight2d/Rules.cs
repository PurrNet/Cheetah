// The scene of compiler/tests/e2e/identity_weight2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what each class's comments say. Each body is a box a meter across in no gravity, with the
// Weight the build would give it (its mass, and its box's inertia for each kilogram, a sixth of a square meter), as a
// game whose code names another object's mass gives every Rigidbody2D one:
//
// - a Heavy2D at x 0, of mass 4;
// - an Auto2D at x 10, of density 2, with Use Auto Mass, so of mass 2;
// - a Weigher2D at x 20, of mass 1, and the box it weighs at x 30, of mass 2 with no class.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody2D.mass and inertia, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    const float Box = 1f / 6;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Heavy2D(), new Body { position = new float2(0, 0), gravityScale = 0 }, new Box { size = new float2(1, 1) },
            new Weight { mass = 4, inertiaPerKilogram = Box });
        Spawn(new Auto2D(), new Body { position = new float2(10, 0), gravityScale = 0 }, new Box { size = new float2(1, 1), density = 2 },
            new Weight { mass = 2, inertiaPerKilogram = Box, automatic = true });
        Spawn(new Weigher2D(), new Body { position = new float2(20, 0), gravityScale = 0 }, new Box { size = new float2(1, 1) },
            new Weight { mass = 1, inertiaPerKilogram = Box });
        Spawn(new Body { position = new float2(30, 0), gravityScale = 0 }, new Box { size = new float2(1, 1) },
            new Weight { mass = 2, inertiaPerKilogram = Box });
    }
}
