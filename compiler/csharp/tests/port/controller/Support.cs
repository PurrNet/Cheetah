// The scene, as Unity's bake would spawn it: a floor, and the walker on it with its CharacterController as the bake
// writes one (unity_physics.inc, physics_controller_write): a kinematic body, the controller's capsule, the
// controller, a Target and the filter. Simulated already, and not chosen (chosen.txt): compiled beside the script
// ported, and never changed. glue.purr is what unity.json adds a Unity project's game for it.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Port", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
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
