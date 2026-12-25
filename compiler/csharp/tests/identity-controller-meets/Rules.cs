// The scene of compiler/tests/e2e/identity_controller_meets_run_test.c, which ticks the Purr this folder lowers to with
// the Box3D package, at 50 ticks a second. Striders, each on a CharacterController of Unity's defaults as the build
// bakes one (a kinematic body with the controller's capsule, 2 m tall and 0.5 wide, its center a meter up, the
// controller, a Target and the filter, spawned here by hand), in lanes 4 m apart along z over a floor whose top is at
// y 0:
//
// - z 0: from a meter up, at 3 m/s, through a trigger 1 m wide about x 2 (Gate), and up a step 0.25 high from x 4;
// - z 4: as it, but with a step offset of 0.1, which stops it at the step;
// - z 8: standing, turned off at its 10th tick; a box dropped on it from 4 m;
// - z 12: standing, letting bodies through; a box dropped on it;
// - z 16: standing; a box dropped on it, which lands on its head;
// - z 20: a Croucher, on an object twice its size.
//
// glue.purr (identity-controller's) is what unity.json adds a Unity project's game for the controllers.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's CharacterController meeting bodies and triggers, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 8) }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Gate(), new Body { type = BodyType.Static, position = new float3(2, 1, 0) }, new Box { size = new float3(1, 2, 2), sensor = true });
        Spawn(new Body { type = BodyType.Static, position = new float3(6, 0.125f, 2) }, new Box { size = new float3(4, 0.25f, 6) });
        Spawn(new Strider(), new Transform { localPosition = new float3(0, 1.08f, 0), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter());
        Spawn(new Strider { step = 0.1f }, new Transform { localPosition = new float3(0, 0.08f, 4), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter());
        Spawn(new Strider { speed = 0, offAt = 10 }, new Transform { localPosition = new float3(0, 0.08f, 8), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter());
        Spawn(new Strider { speed = 0, through = true }, new Transform { localPosition = new float3(0, 0.08f, 12), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter());
        Spawn(new Strider { speed = 0 }, new Transform { localPosition = new float3(0, 0.08f, 16), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter());
        Spawn(new Croucher(), new Transform { localPosition = new float3(0, 0.08f, 20), localRotation = quaternion.identity, localScale = new float3(2, 2, 2) },
            new Body { type = BodyType.Kinematic }, new Capsule { radius = 1, height = 4, offset = new float3(0, 2, 0) }, new CharacterController { scale = new float3(2, 2, 2) }, new Target(), new CollisionFilter());
        for (int i = 0; i < 3; i++)
            Spawn(new Body { position = new float3(0, 4, 8 + 4 * i) }, new Box());
    }
}
