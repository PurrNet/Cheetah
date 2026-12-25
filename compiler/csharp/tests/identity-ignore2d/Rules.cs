// The scene of compiler/tests/e2e/identity_ignore2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what each class's comments say:
//
// - the floor, static, 40 by 1 meters, its top at y 0;
// - a Faller2D, a box a meter across at rest on it at x -5;
// - a Sinker2D, the same at x 5;
// - a Vaulter2D, the same at x -12.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Physics2D.IgnoreCollision, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(40, 1) });
        Spawn(new Faller2D(), new Body { position = new float2(-5, 0.5f) }, new Box { size = new float2(1, 1) });
        Spawn(new Sinker2D(), new Body { position = new float2(5, 0.5f) }, new Box { size = new float2(1, 1) });
        Spawn(new Vaulter2D(), new Body { position = new float2(-12, 0.5f) }, new Box { size = new float2(1, 1) });
    }
}
