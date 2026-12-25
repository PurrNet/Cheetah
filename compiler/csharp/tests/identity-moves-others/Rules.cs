// The scene of compiler/tests/e2e/identity_moves_others_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and holds what each class's comments say:
//
// - a Slab, a kinematic box 2 meters square and 0.2 thick about (-4, 1, 0);
// - a Ball, a kinematic ball of radius 0.25 at (4, 0.25, 0);
// - a box a meter across at (0, 5, 8), dynamic, with no code;
// - the Lever, which has no body, and holds the first two.
//
// Each body has the Box3D package's Target and BodySettings, as the build gives every body of a game whose code moves
// or holds another object's ("sendsEveryBody", "locksEveryBody"): spawned here by hand, as a folder's C# has no bake.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Another object's Rigidbody sent to a place and held, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var slab = Spawn(new Slab(), new Body { type = BodyType.Kinematic, position = new float3(-4, 1, 0) },
            new Box { size = new float3(2, 0.2f, 2) }, new Target(), new BodySettings());
        var ball = Spawn(new Ball(), new Body { type = BodyType.Kinematic, position = new float3(4, 0.25f, 0) }, new Sphere { radius = 0.25f },
            new Target(), new BodySettings());
        Spawn(new Crate(), new Body { type = BodyType.Dynamic, position = new float3(0, 5, 8) }, new Box(), new Target(), new BodySettings());
        Spawn(new Lever { slab = slab.GetComponent<Slab>(), ball = ball.GetComponent<Ball>() });
    }
}
