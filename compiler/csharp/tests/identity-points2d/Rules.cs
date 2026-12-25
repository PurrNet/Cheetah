// The scene of compiler/tests/e2e/identity_points2d_run_test.c, which ticks the Purr this folder lowers to with the
// Box2D package and holds the numbers each class's comments work out. No body falls (a gravity scale of nothing), and
// each box is a meter across of density 1: a kilogram, whose inertia about its middle is a sixth.
//
// - three Pushers, each a box at rest: the first's box on its place, at (-10, 0); the second's the same, at (-5, 0);
//   the third's a meter along x from its place, at (0, 0);
// - a Gauge made going 1 m/s along x and turning a quarter of a turn a second, its box a meter along x from its
//   place, at (10, 0);
// - a Gauge at rest at (20, 5) of a box on its place and a circle half a meter across two meters above it;
// - a Kicker at (30, 0), and a box at rest at (32, 0) with no code, which it kicks.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Rigidbody2D pushed at a point, and its center of mass, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Kicked : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Pusher { kind = 0 }, new Body { gravityScale = 0, position = new float2(-10, 0) }, new Box());
        Spawn(new Pusher { kind = 1 }, new Body { gravityScale = 0, position = new float2(-5, 0) }, new Box());
        Spawn(new Pusher { kind = 2 }, new Body { gravityScale = 0, position = new float2(0, 0) }, new Box { offset = new float2(1, 0) });
        Spawn(new Gauge(), new Body { gravityScale = 0, position = new float2(10, 0), velocity = new float2(1, 0), spin = math.PI * 0.5f },
            new Box { offset = new float2(1, 0) });
        Spawn(new Gauge(), new Body { gravityScale = 0, position = new float2(20, 5) }, new Box(),
            new Circle { radius = 0.5f, offset = new float2(0, 2) });
        Spawn(new Kicker(), new Body { gravityScale = 0, position = new float2(30, 0) }, new Box());
        Spawn(new Kicked(), new Body { gravityScale = 0, position = new float2(32, 0) }, new Box());
    }
}
