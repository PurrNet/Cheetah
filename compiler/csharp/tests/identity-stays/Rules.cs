// The scene of compiler/tests/e2e/identity_stays_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package a tick at a time and checks when each class's Stay messages ran, against when Unity's PhysX sends
// them (unity/Physics' StaysMeasured):
//
// - the floor, 40 by 1 by 40 meters, its top at y 0, with a Floor on it;
// - a crate, a meter wide, dropped with its bottom half a meter over the floor, which lands, rests and falls asleep,
//   and which the test throws up later (an Exit) to land again;
// - a nudged crate beside it, which the test pushes along the floor once it sleeps (its Stays again, with no Enter);
// - a pair: a body with a box of its own and a part beside it, both on the floor (two Stays a tick);
// - a zone, a trigger 3 meters wide with a Zone and a Hum (two classes on one entity that hear a Stay), and a ball
//   resting on the floor inside it;
// - a passer, a kinematic body that goes through a second trigger along x.
// Each trigger's bottom is a tenth of a meter over the floor, which a static sensor meeting a static box would
// otherwise touch (Unity sends nothing of two colliders with no Rigidbody between them).

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using Chimes;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's Stay messages, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Floor(), new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Crate(), new Body { position = new float3(0, 1, 0) }, new Box());
        Spawn(new Nudged(), new Body { position = new float3(-5, 1, 0) }, new Box());
        var pair = Spawn(new Pair(), new Body { position = new float3(5, 0.6f, 0) }, new Box { size = new float3(0.5f, 0.5f, 0.5f) });
        Spawn(new Part { of = pair }, new Box { size = new float3(0.5f, 0.5f, 0.5f), offset = new float3(0.6f, 0, 0) });
        Spawn(new Zone(), new Hum(), new Body { type = BodyType.Static, position = new float3(10, 1.1f, 0) }, new Box { size = new float3(3, 2, 3), sensor = true });
        Spawn(new Ball(), new Body { position = new float3(10, 0.3f, 0) }, new Sphere { radius = 0.25f });
        Spawn(new Body { type = BodyType.Static, position = new float3(20, 1.1f, 5) }, new Box { size = new float3(2, 2, 2), sensor = true });
        Spawn(new Passer(), new Body { type = BodyType.Kinematic, position = new float3(16, 1, 5), velocity = new float3(2, 0, 0) }, new Box { size = new float3(0.5f, 0.5f, 0.5f) });
    }
}
