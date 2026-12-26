// The scene of compiler/tests/e2e/identity_sweeps_run_test.c, which ticks the Purr this folder lowers to with the Box3D
// package. A Mover at the origin, kinematic, on layer 1; along x a trigger 0.2 thick at 3, a wall 0.2 thick on layer 2,
// which layer 1 doesn't meet, at 4, and a wall a meter thick and 8 tall at 8. An Asker of a ball at z 100, 5 before a wall.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody sweeps, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var movers = new CollisionFilter { category = 1 << 1, mask = ~(1 << 2) };
        var mover = Spawn(new Mover(), new Body { type = BodyType.Kinematic }, new Box(), movers, new Transform());
        Spawn(new Part { of = mover }, new Box { offset = new float3(1, 2, 0) }, movers);
        Spawn(new Body { type = BodyType.Static, position = new float3(3, 0, 0) }, new Box { size = new float3(0.2f, 1, 8), sensor = true });
        Spawn(new Body { type = BodyType.Static, position = new float3(4, 0, 0) }, new Box { size = new float3(0.2f, 8, 8) },
            new CollisionFilter { category = 1 << 2, mask = ~(1 << 1) });
        Spawn(new Wall(), new Body { type = BodyType.Static, position = new float3(8, 0, 0) }, new Box { size = new float3(1, 8, 8) });
        Spawn(new Body { type = BodyType.Kinematic, position = new float3(0, 0, 100) }, new Sphere());
        Spawn(new Body { type = BodyType.Static, position = new float3(5, 0, 100) }, new Box());
        Spawn(new Asker());
    }
}
