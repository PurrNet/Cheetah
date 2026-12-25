// The scene of compiler/tests/e2e/identity_constraints_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and holds the numbers Freezer's comments work out: a box of a cubic meter at (0, 5, 0), falling, with
// the BodySettings the build gives an object whose class's code names its constraints (identities.json's `requires`),
// spawned here by hand, as a folder's C# has no bake.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody constraints, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Freezer(), new Body { position = new float3(0, 5, 0) }, new Box(), new BodySettings());
    }
}
