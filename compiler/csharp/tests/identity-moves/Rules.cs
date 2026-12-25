// The scene of compiler/tests/e2e/identity_moves_run_test.c, which ticks the Purr this folder lowers to with the Box3D
// package and holds the numbers each class's comments work out:
//
// - the floor, 40 by 40 meters, its top at y 0, static;
// - a Platform, a kinematic slab 4 meters square and 0.2 thick about (-8, 1, 0), with friction 1;
// - a crate, a dynamic box half a meter across, with friction 1, resting on the Platform (its middle at y 1.35), with
//   no code: the Platform's friction takes it along as it's sent;
// - a Hopper, a dynamic ball of radius 0.25 resting on the floor at (10, 0.25, -3);
// - a Turner, a kinematic box a meter across floating at (5, 2, 5).
//
// Each object whose class sends its Rigidbody to a place has the Box3D package's Target, as the build gives one
// (identities.json's `requires`): spawned here by hand, as a folder's C# has no bake.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody sent to a place over a step, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Platform(), new Body { type = BodyType.Kinematic, position = new float3(-8, 1, 0) },
            new Box { size = new float3(4, 0.2f, 4), friction = 1 }, new Target());
        Spawn(new Crate(), new Body { type = BodyType.Dynamic, position = new float3(-8, 1.35f, 0) },
            new Box { size = new float3(0.5f, 0.5f, 0.5f), friction = 1 });
        Spawn(new Hopper(), new Body { type = BodyType.Dynamic, position = new float3(10, 0.25f, -3) }, new Sphere { radius = 0.25f },
            new Target());
        Spawn(new Turner(), new Body { type = BodyType.Kinematic, position = new float3(5, 2, 5) }, new Box(), new Target());
    }
}
