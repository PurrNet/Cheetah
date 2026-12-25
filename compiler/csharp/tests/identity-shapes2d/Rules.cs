// The scene of compiler/tests/e2e/identity_shapes2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what Prober's comments say. A floor 10 m across whose top is at nothing; a Prober, a box a
// meter across held still at (0, 3); a ball a meter across held still at (3, 3).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's 2D questions of a shape, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(10, 1) });
        Spawn(new Prober(), new Body { type = BodyType.Static, position = new float2(0, 3) }, new Box());
        Spawn(new Body { type = BodyType.Static, position = new float2(3, 3) }, new Circle());
    }
}
