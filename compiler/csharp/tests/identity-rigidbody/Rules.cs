// The scene of compiler/tests/e2e/identity_rigidbody_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and holds the numbers each class's comments work out: a body of 2 kilograms (a box of a cubic meter,
// 2 kilograms a cubic meter) for each class, ten meters apart, with no gravity, so what a body does is its pushes'.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Kicker(), new Body { gravityScale = 0 }, new Box { density = 2 });
        Spawn(new Spinner(), new Body { gravityScale = 0, position = new float3(10, 0, 0) }, new Box { density = 2 });
        Spawn(new Switches(), new Body { gravityScale = 0, position = new float3(20, 0, 0) }, new Box { density = 2 });
        // Its mass said, as purr writes every Rigidbody's from the Inspector: a body made with none reads 0, the
        // package's "what its shapes' densities make it"
        Spawn(new Weigher(), new Body { gravityScale = 0, position = new float3(30, 0, 0), mass = 2 }, new Box { density = 2 });
    }
}
