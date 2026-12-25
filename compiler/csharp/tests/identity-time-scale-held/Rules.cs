// The scene of compiler/tests/e2e/identity_time_scale_held_run_test.c, which ticks the Purr this folder lowers to with
// the Box3D package, at 50 ticks a second, and pauses it: a floor whose top is at y 0, a strider on it with a
// CharacterController of Unity's defaults as the build bakes one, and, apart from it, a trigger with a ball resting
// inside. glue.purr (identity-controller's) is what unity.json adds a Unity project's game for the controllers.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "What holds with the physics step, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(80, 1, 80) });
        Spawn(new Strider(), new Transform { localPosition = new float3(0, 0.08f, 0), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter());
        Spawn(new Zone(), new Body { type = BodyType.Static, position = new float3(0, 1.1f, 10) }, new Box { size = new float3(3, 2, 3), sensor = true });
        Spawn(new Body { position = new float3(0, 0.3f, 10) }, new Sphere { radius = 0.25f });
    }
}
