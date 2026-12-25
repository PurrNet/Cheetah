// The scene of compiler/tests/e2e/identity_platform_members_run_test.c, which ticks the Purr this folder lowers to with
// the Box2D package, and e2e/identity_platform_members_effector.purr, which gives the Deck the UnityPlatformEffector2D
// the build would (unity_physics2d.inc). Gravity pulls 10 meters a second each second, 50 ticks a second.
//
// - the floor, 20 meters wide, its top at y -5;
// - the Deck, 8 meters wide and half a meter deep about the origin (its top at y 0.25), on Default;
// - a crate a meter wide on layer 3 falling from (-2, 3), which the Deck's Collider Mask has no bit of by then: it falls
//   through, and rests on the floor with its middle at y -4.5;
// - one on layer 3 falling from (0, 30), which reaches the Deck 2.42 seconds in (its 121st tick), after the mask has its
//   bit back, and rests on it with its middle at y 0.75;
// - and one on layer 5 falling from (2, 3), which the mask has all along, and which rests there too.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's PlatformEffector2D set from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    const long Every = 0x1FFFFFFFFL;

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -5.5f) }, new Box { size = new float2(20, 1) });
        Spawn(new Deck(), new Body { type = BodyType.Static }, new Box { size = new float2(8, 0.5f) }, new CollisionFilter { category = 1, mask = Every },
              new OneWay { sideArc = 0.0174532925f, sideFriction = false, sideBounce = false });
        Spawn(new Crate(), new Body { position = new float2(-2, 3) }, new Box(), new CollisionFilter { category = 8, mask = Every });
        Spawn(new Crate(), new Body { position = new float2(0, 30) }, new Box(), new CollisionFilter { category = 8, mask = Every });
        Spawn(new Crate(), new Body { position = new float2(2, 3) }, new Box(), new CollisionFilter { category = 32, mask = Every });
    }
}
