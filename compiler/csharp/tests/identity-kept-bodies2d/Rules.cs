// The scene of compiler/tests/e2e/identity_kept_bodies2d_run_test.c, which ticks the Purr this folder lowers to with
// the Box2D package and holds the numbers each class's comments work out. Nothing but the Faller is pulled by gravity.
// Scenery, a collider with no Rigidbody2D, is a static body, as the build makes one (unity_physics2d.inc). A box is a
// meter wide unless it says, so one of density 2 is 2 kilograms.
//
// - a Runner, a box at the origin;
// - a Pusher2D at (10, 0), a crate 2 meters by 1 two meters along x from it, and scenery under the crate;
// - a Bumper2D, a ball at (20, 0) that overlaps a block beside it and scenery under it;
// - a Prober2D, with no body: scenery at (30, -1), a box at (40, 0), and a body at (50, 0) whose box is a part's, as a
//   collider on an object under a Rigidbody2D's is;
// - a Tugger2D, with no body, and a box at (60, 0);
// - a Stopper, with no body, and a sled at (70, 0) sliding along x at 3 meters a second;
// - a Faller, a box at (80, 0) that gravity pulls;
// - an Animated2D, a box at (90, 0) its code drives along x at 3 meters a second, which hands Unity's Animator
//   its speed on a line that only shows;
// - a Weigher2D, with no body, and a box at (100, 0) given a Weight of 5 kilograms, as the build gives a body whose
//   mass is set.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody2D kept, and another's, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Runner(), new Body { gravityScale = 0 }, new Box { density = 2 });

        Spawn(new Pusher2D(), new Body { gravityScale = 0, position = new float2(10, 0) }, new Box { density = 2 });
        Spawn(new Body { gravityScale = 0, position = new float2(12, 0) }, new Box { size = new float2(2, 1), density = 2 });
        Spawn(new Body { type = BodyType.Static, position = new float2(12, -1.2f) }, new Box());

        Spawn(new Bumper2D(), new Body { gravityScale = 0, position = new float2(20, 0) }, new Circle { density = 2 });
        Spawn(new Body { gravityScale = 0, position = new float2(20.8f, 0) }, new Box { density = 2 });
        Spawn(new Body { type = BodyType.Static, position = new float2(20, -0.9f) }, new Box());

        Spawn(new Prober2D());
        Spawn(new Body { type = BodyType.Static, position = new float2(30, -1) }, new Box { size = new float2(2, 1) });
        Spawn(new Body { gravityScale = 0, position = new float2(40, 0) }, new Box { density = 2 });
        var held = Spawn(new Body { gravityScale = 0, position = new float2(50, 0) });
        Spawn(new Part { of = held }, new Box { density = 2 });

        Spawn(new Tugger2D());
        Spawn(new Body { gravityScale = 0, position = new float2(60, 0) }, new Box { density = 2 });

        Spawn(new Stopper());
        Spawn(new Body { gravityScale = 0, position = new float2(70, 0), velocity = new float2(3, 0) }, new Box { density = 2 });

        Spawn(new Faller(), new Body { position = new float2(80, 0) }, new Box { density = 2 });

        Spawn(new Animated2D(), new Body { gravityScale = 0, position = new float2(90, 0) }, new Box { density = 2 });

        Spawn(new Weigher2D());
        Spawn(new Body { gravityScale = 0, position = new float2(100, 0) }, new Box { density = 2 }, new Weight { mass = 5 });
    }
}
