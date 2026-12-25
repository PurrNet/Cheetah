// The scene of compiler/tests/e2e/identity_joints_code_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and checks what each class's joints did. Every joint here is made by the code (AddComponent), found by
// it (GetComponent), changed and destroyed by it, as a scene's joint the bake made is: an entity under its object's.
//
// - a sticky ball at x 0, over a crate on the floor: it falls onto the crate and is welded to it;
// - a door at x 10, hinged at its left edge about the up axis, driven by its motor to its limits;
// - a box at x 20, welded to the world, which reads the force its weld holds and then lowers its Break Force;
// - a safe hinge at x 30, given NaN and infinities, its own body and a destroyed one;
// - a tether at x 40, hinged to one post and then to another, the second destroyed;
// - a strong hinge at x 50, its motor's force an infinity, then NaN.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's joints from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(100, 1, 10) });
        Spawn(new Body { position = new float3(0, 0.5f, 0), mass = 4 }, new Box());
        Spawn(new Sticky(), new Body { position = new float3(0, 3, 0), mass = 1 }, new Sphere { radius = 0.5f });
        Spawn(new Door(), new Body { position = new float3(10, 3, 0), mass = 1 }, new Box { size = new float3(1, 2, 0.1f) });
        Spawn(new Snapper(), new Body { position = new float3(20, 5, 0), mass = 1 }, new Box());
        Spawn(new Safe(), new Body { position = new float3(30, 5, 0), mass = 1 }, new Box());
        Spawn(new Post(), new Body { type = BodyType.Kinematic, position = new float3(40, 6, 0) }, new Box());
        Spawn(new Post { second = true }, new Body { type = BodyType.Kinematic, position = new float3(42, 6, 0) }, new Box());
        Spawn(new Tether(), new Body { position = new float3(40, 4, 0), mass = 1 }, new Box());
        Spawn(new Strong(), new Body { position = new float3(50, 5, 0), mass = 1 }, new Box());
    }
}
