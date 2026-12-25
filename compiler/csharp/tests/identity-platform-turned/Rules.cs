// The scene of compiler/tests/e2e/identity_platform_turned_run_test.c, which ticks the Purr this folder lowers to with
// the Box2D package, and e2e/identity_platform_turned_effector.purr, which gives the Ledge the UnityPlatformEffector2D
// the build would (unity_physics2d.inc). Scenery, a collider with no Rigidbody2D, is a static body, as the build makes
// one; the Ledge's box is Used By Effector, its OneWay Unity's default effector's. Gravity pulls 10 meters a second
// each second, 50 ticks a second.
//
// - the floor, 20 meters wide, its top at y -5;
// - a Ledge, 8 meters wide and half a meter deep about the origin (its top at y 0.25), one-way from below;
// - a crate a meter wide falling from (-2, 5), which reaches the Ledge's top 0.92 seconds in (its 46th tick), after
//   the Ledge is turned, falls through, and rests on the floor with its middle at y -4.5;
// - a crate a meter wide falling from (2, 30), which reaches the Ledge 2.42 seconds in (its 121st tick), after it is
//   turned back, and rests on it with its middle at y 0.75.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box2D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's PlatformEffector2D turned from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public struct Crate : IComponent { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float2(0, -5.5f) }, new Box { size = new float2(20, 1) });
        Spawn(new Ledge(), new Body { type = BodyType.Static }, new Box { size = new float2(8, 0.5f) },
              new OneWay { sideArc = 0.0174532925f, sideFriction = false, sideBounce = false });
        Spawn(new Crate(), new Body { position = new float2(-2, 5) }, new Box());
        Spawn(new Crate(), new Body { position = new float2(2, 30) }, new Box());
    }
}
