// The scene of compiler/tests/e2e/identity_query_buffers_run_test.c, which ticks the Purr this folder lowers to with
// the Box3D package. Every body is static, a sphere a meter across, so nothing falls;
// what moves is the units' Transforms, which their Separation pushes:
//
// - two units on layer 8, at (0, 0, 0) and (1, 0, 0), a meter apart, each a body with a Transform where it is and a
//   Separation that asks of layer 8; and a third at (0, 0, 10), alone;
// - three crates on the Default layer at (20, 0, 0), (21, 0, 0) and (22, 0, 0), in a row along x;
// - a Sensor and a Probe at (17, 0, 0), with no body, 2.5 meters short of the first crate's near side;
// - a Lamp at (40, 0, 0), a body, which turns itself off in its third tick.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's NonAlloc queries, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    static void Unit(float3 at) =>
        Spawn(new Separation { unitLayer = 1 << 8 }, new Body { type = BodyType.Static, position = at }, new Sphere { radius = 0.5f },
            new CollisionFilter { category = 1 << 8 }, new Transform { localPosition = at });

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Unit(new float3(0, 0, 0));
        Unit(new float3(1, 0, 0));
        Unit(new float3(0, 0, 10));
        for (int i = 0; i < 3; i++)
            Spawn(new Body { type = BodyType.Static, position = new float3(20 + i, 0, 0) }, new Sphere { radius = 0.5f },
                new CollisionFilter { category = 1 }, new Transform { localPosition = new float3(20 + i, 0, 0) });
        Spawn(new Sensor(), new Transform { localPosition = new float3(17, 0, 0) });
        Spawn(new Probe(), new Transform { localPosition = new float3(17, 0, 0) });
        Spawn(new Lamp(), new Body { type = BodyType.Static, position = new float3(40, 0, 0) }, new Sphere { radius = 0.5f },
            new CollisionFilter { category = 1 }, new Transform { localPosition = new float3(40, 0, 0) });
    }
}
