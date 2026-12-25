// The scene of compiler/tests/e2e/identity_layers_live2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds what each class's comments say. Every shape is on one of Unity's layers, with a mask of every
// layer and its filter `layered`, as the build bakes every 2D collider of a game whose code changes Physics 2D's matrix:
//
// - the floor, static, 40 by 1 meters, its top at y 0, on Default (0);
// - a Phaser2D, a box a meter across at rest on it at x -5, on layer 8;
// - a Masker2D, the same at x 5, on layer 9;
// - a box with no class at x 0, on layer 10, whose layer's pair with Default nothing changes;
// - a Vaulter2D, a box a meter across at rest on the floor at x -12, on layer 12.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Physics2D.IgnoreLayerCollision, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    static CollisionFilter On(int layer) => new CollisionFilter { category = 1L << layer, mask = 0x1FFFFFFFFL, layered = true };

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(40, 1) }, On(0));
        Spawn(new Phaser2D(), new Body { position = new float2(-5, 0.5f) }, new Box { size = new float2(1, 1) }, On(8));
        Spawn(new Masker2D(), new Body { position = new float2(5, 0.5f) }, new Box { size = new float2(1, 1) }, On(9));
        Spawn(new Body { position = new float2(0, 0.5f) }, new Box { size = new float2(1, 1) }, On(10));
        Spawn(new Vaulter2D(), new Body { position = new float2(-12, 0.5f) }, new Box { size = new float2(1, 1) }, On(12));
    }
}
