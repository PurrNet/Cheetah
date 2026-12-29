// The scene of compiler/tests/e2e/identity_kept_bodies_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and holds the numbers each class's comments work out. Nothing is pulled by gravity. Scenery, a collider
// with no Rigidbody, is a static body with no Transform, as the build makes one (unity_physics.inc).
//
// - a Car, a box of 2 kilograms at the origin;
// - a Pusher at (10, 0, 0), a crate of 4 kilograms two meters along x from it, and scenery under the crate;
// - a Bumper, a ball at (20, 0, 0) that overlaps a block of 3 kilograms beside it and scenery under it;
// - a Prober at (30, 3, 0), with no body: scenery under it at (30, -1, 0), a box of 5 kilograms at (40, 0, 0), and a
//   body of 6 kilograms at (50, 0, 0) whose box is a part's, as a collider on an object under a Rigidbody's is;
// - a Tugger, with no body, and a box of 2 kilograms at (60, 0, 0);
// - a Weigher, with no body, and a box of 7 kilograms at (70, 0, 0);
// - a Twin, a box of 2 kilograms at (80, 0, 0).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody kept, and another's, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Car(), new Body { gravityScale = 0, mass = 2 }, new Box { density = 2 });

        Spawn(new Pusher(), new Body { gravityScale = 0, position = new float3(10, 0, 0), mass = 2 }, new Box { density = 2 });
        Spawn(new Body { gravityScale = 0, position = new float3(12, 0, 0), mass = 4 }, new Box { density = 2 });
        Spawn(new Body { type = BodyType.Static, position = new float3(12, -1.2f, 0) }, new Box());

        Spawn(new Bumper(), new Body { gravityScale = 0, position = new float3(20, 0, 0), mass = 1 }, new Sphere { density = 2 });
        Spawn(new Body { gravityScale = 0, position = new float3(20.8f, 0, 0), mass = 3 }, new Box { density = 2 });
        Spawn(new Body { type = BodyType.Static, position = new float3(20, -0.9f, 0) }, new Box());

        Spawn(new Prober());
        Spawn(new Body { type = BodyType.Static, position = new float3(30, -1, 0) }, new Box { size = new float3(2, 1, 2) });
        Spawn(new Body { gravityScale = 0, position = new float3(40, 0, 0), mass = 5 }, new Box { density = 2 });
        var held = Spawn(new Body { gravityScale = 0, position = new float3(50, 0, 0), mass = 6 });
        Spawn(new Part { of = held }, new Box { density = 2 });

        Spawn(new Tugger());
        Spawn(new Body { gravityScale = 0, position = new float3(60, 0, 0), mass = 2 }, new Box { density = 2 });

        Spawn(new Weigher());
        Spawn(new Body { gravityScale = 0, position = new float3(70, 0, 0), mass = 7 }, new Box { density = 2 });

        Spawn(new Twin(), new Body { gravityScale = 0, position = new float3(80, 0, 0), mass = 2 }, new Box { density = 2 });
    }
}
