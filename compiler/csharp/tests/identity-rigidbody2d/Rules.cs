// The scene of compiler/tests/e2e/identity_rigidbody2d_run_test.c, which ticks the Purr this folder lowers to with
// the Box2D package and holds the numbers each class's comments work out: a body of 2 kilograms (a box a meter wide,
// 2 kilograms a square meter) for each class, ten meters apart, with no gravity, so what a body does is its pushes'.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody2D, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Kicker(), new Body { gravityScale = 0 }, new Box { density = 2 });
        Spawn(new Spinner(), new Body { gravityScale = 0, position = new float2(10, 0) }, new Box { density = 2 });
        Spawn(new Switches(), new Body { gravityScale = 0, position = new float2(20, 0) }, new Box { density = 2 });
    }
}
