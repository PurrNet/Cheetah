// The scene of compiler/tests/e2e/identity_moves2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds the numbers each class's comments work out:
//
// - the floor, 40 meters wide, its top at y 0, static;
// - a Platform, a kinematic slab 4 meters wide and 0.2 thick about (-8, 1), with friction 1;
// - a crate, a dynamic box half a meter across, with friction 1, resting on the Platform (its middle at y 1.35), with
//   no code: the Platform's friction takes it along as it's sent;
// - a Hopper, a dynamic box half a meter across, falling from (10, 30);
// - a Turner, a kinematic box a meter across at (5, 2), going 1 m/s along x.
//
// Each object whose class sends its Rigidbody2D to a place has the Box2D package's Target, as the build gives one
// (identities.json's `requires`): spawned here by hand, as a folder's C# has no bake.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody2D sent to a place over a step, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -0.5f) }, new Box { size = new float2(40, 1) });
        Spawn(new Platform(), new Body { type = BodyType.Kinematic, position = new float2(-8, 1) },
            new Box { size = new float2(4, 0.2f), friction = 1 }, new Target());
        Spawn(new Crate(), new Body { type = BodyType.Dynamic, position = new float2(-8, 1.35f) },
            new Box { size = new float2(0.5f, 0.5f), friction = 1 });
        Spawn(new Hopper(), new Body { type = BodyType.Dynamic, position = new float2(10, 30) }, new Box { size = new float2(0.5f, 0.5f) },
            new Target());
        Spawn(new Turner(), new Body { type = BodyType.Kinematic, position = new float2(5, 2), velocity = new float2(1, 0) }, new Box(),
            new Target());
    }
}
