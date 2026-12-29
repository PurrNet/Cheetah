// The scene of compiler/tests/e2e/identity_kept_controllers_run_test.c, which ticks the Purr this folder lowers to with
// the Box3D package, at 50 ticks a second: a Commander with no controller of its own, and three walkers over a floor
// whose top is at y 0, in lanes 4 m apart along z, each on a CharacterController of Unity's defaults as the build bakes
// one, a tenth of a meter up. The first two are moved by the Commander alone; the third is Unity's type's field. The
// second's size is the Fitter's to set, from tick 30. In a lane of its own stands a Mirror, on a CharacterController too.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Another object's CharacterController", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Body { type = BodyType.Static, position = new float3(0, -0.5f, 4) }, new Box { size = new float3(40, 1, 40) });
        var first = Walker(0);
        var second = Walker(1);
        var third = Walker(2);
        Spawn(new Commander { walker = first.GetComponent<PurrNet.Cheetah.PurrCharacterController>(), second = second,
            unitys = third.GetComponent<UnityEngine.CharacterController>() }, new Transform { localPosition = new float3(0, 5, 0), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) });
        var sized = second.GetComponent<PurrNet.Cheetah.PurrCharacterController>();
        Spawn(new Fitter { body = sized, same = sized });
        Spawn(new Mirror(), new Transform { localPosition = new float3(0, 0.1f, 12), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
            new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter());
    }

    static Walker Walker(int lane) => Spawn(new Walker { lane = lane }, new Transform { localPosition = new float3(0, 0.1f, 4 * lane), localRotation = quaternion.identity, localScale = new float3(1, 1, 1) },
        new Body { type = BodyType.Kinematic }, new Capsule { offset = new float3(0, 1, 0) }, new CharacterController(), new Target(), new CollisionFilter()).GetComponent<Walker>();
}
