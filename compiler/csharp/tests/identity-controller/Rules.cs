// The scene of compiler/tests/e2e/identity_controller_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package: the floor, 40 by 40 meters, its top at y 0, and a Walker standing on it at the origin, as the build
// bakes one from a CharacterController of Unity's defaults (unity_physics.inc, physics_controller_write): a kinematic
// body with the controller's capsule, 2 m tall and 0.5 wide, its center a meter up, the controller, a Target and the
// filter, spawned here by hand, as a folder's C# has no bake. glue.purr is what unity.json adds a Unity project's game
// for it.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's CharacterController moved by code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Walker(), new Transform { localPosition = new float3(0, 0.08f, 0), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(),
            new CollisionFilter());
    }
}
