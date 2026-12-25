// The scene of compiler/tests/e2e/identity_reach_bodies_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and holds the numbers each class's comments work out. Nothing is pulled by gravity.
//
// - a Ball, a box of 2 kilograms at the origin, that keeps its own body in a field;
// - a Puck, a box of 4 kilograms at (10, 0, 0), that asks its own with GetComponent;
// - a Kicker of the Ball, and a Striker of the Puck by the interface both implement.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Another object's own Rigidbody", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var ball = Spawn(new Ball(), new Body { gravityScale = 0, mass = 2 }, new Box { density = 2 }).GetComponent<Ball>();
        var puck = Spawn(new Puck(), new Body { gravityScale = 0, position = new float3(10, 0, 0), mass = 4 }, new Box { density = 2 }).GetComponent<Puck>();
        Spawn(new Kicker { ball = ball });
        Spawn(new Striker { struck = puck });
    }
}
