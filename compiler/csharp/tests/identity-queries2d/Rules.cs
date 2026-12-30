// The scene of compiler/tests/e2e/identity_queries2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds the numbers each class's comments work out. Every body is static, so nothing moves:
//
// - the floor, 40 by 1 meters about (0, 0), its top at y 0.5, on the Default layer;
// - a ledge, 2 by 1 meters about (5, 1), its top at y 1.5, on layer 8, with a Target2D on it;
// - a trigger, 2 by 0.5 meters about (-5, 2), its top at y 2.25;
// - a wall, 1 by 4 meters about (10, 3), its face toward the scene at x 9.5;
// - two more of its size on its layer, about (28, 3) at z 2 and (30, 3) at z 0, which Looper2D tells apart by depth.
//
// The classes that ask have no body: each is a place, a Transform the scene puts it at.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Physics2D queries, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        // Each collider on its layer, as the build bakes them: one on Default needs no filter, Box2D's own being
        // Default's (category 1, every layer); the ledge is on 8, its mask its matrix row and the queries' bit 32
        Spawn(new Body { type = BodyType.Static }, new Box { size = new float2(40, 1) });
        Spawn(new Target2D(), new Body { type = BodyType.Static, position = new float2(5, 1) }, new Box { size = new float2(2, 1) },
            new CollisionFilter { category = 1 << 8, mask = 0x1FFFFFFFF }, new Transform { localPosition = new float3(5, 1, 0) });
        Spawn(new Body { type = BodyType.Static, position = new float2(-5, 2) }, new Box { size = new float2(2, 0.5f), sensor = true });
        Spawn(new Body { type = BodyType.Static, position = new float2(10, 3) }, new Box { size = new float2(1, 4) });
        Spawn(new Body { type = BodyType.Static, position = new float2(28, 3) }, new Box { size = new float2(1, 4) },
            new Transform { localPosition = new float3(28, 3, 2) });
        Spawn(new Body { type = BodyType.Static, position = new float2(30, 3) }, new Box { size = new float2(1, 4) });
        Spawn(new Looper2D(), new Transform { localPosition = new float3(25, 3, 0) });
        Spawn(new Grounder2D(),new Transform { localPosition = new float3(5, 3, 0) });
        Spawn(new Watcher2D(), new Transform { localPosition = new float3(-5, 3, 0) });
        Spawn(new Sweeper2D(), new Transform { localPosition = new float3(0, 3, 0) });
        Spawn(new Counter2D(), new Transform { localPosition = new float3(5, 1, 0) });
    }
}
