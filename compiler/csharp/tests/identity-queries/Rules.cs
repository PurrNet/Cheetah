// The scene of compiler/tests/e2e/identity_queries_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and holds the numbers each class's comments work out. Every body is static, so nothing moves:
//
// - the floor, 40 by 40 meters, its top at y 0.5, on the Default layer;
// - a ledge, 2 by 1 by 2 meters about (5, 1, 0), its top at y 1.5, on layer 8, with a Target on it (the run test gives
//   it UnityEngine.Layer too, as the build gives an object on a layer other than Default where code reads one);
// - a trigger, 2 by 0.5 by 2 meters about (-5, 2, 0), its top at y 2.25;
// - a wall, 4 by 4 by 1 meters about (0, 3, 10), its face toward the scene at z 9.5.
//
// The classes that ask have no body: each is a place, a Transform the scene puts it at.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Physics queries, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        // Each collider in the category of its layer, Unity's Default (0) or 8: what a query's layer mask selects by
        var onDefault = new CollisionFilter { category = 1 };
        Spawn(new Body { type = BodyType.Static }, new Box { size = new float3(40, 1, 40) }, onDefault);
        // A Transform where its body is, as every object Unity bakes has: what `hit.transform.position` reads
        Spawn(new Target(), new Body { type = BodyType.Static, position = new float3(5, 1, 0) }, new Box { size = new float3(2, 1, 2) },
            new CollisionFilter { category = 1 << 8 }, new Transform { localPosition = new float3(5, 1, 0) });
        Spawn(new Body { type = BodyType.Static, position = new float3(-5, 2, 0) }, new Box { size = new float3(2, 0.5f, 2), sensor = true }, onDefault);
        Spawn(new Body { type = BodyType.Static, position = new float3(0, 3, 10) }, new Box { size = new float3(4, 4, 1) }, onDefault);
        Spawn(new Grounder(), new Transform { localPosition = new float3(5, 3, 0) });
        Spawn(new Watcher(), new Transform { localPosition = new float3(-5, 3, 0) });
        Spawn(new Sweeper(), new Transform { localPosition = new float3(0, 3, 0) });
        Spawn(new Counter(), new Transform { localPosition = new float3(5, 1, 0) });
        Spawn(new Sorter(), new Transform { localPosition = new float3(5, 3, 0) });
    }
}
