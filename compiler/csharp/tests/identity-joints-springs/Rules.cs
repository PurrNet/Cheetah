// The scene of compiler/tests/e2e/identity_joints_springs_run_test.c, which ticks the Purr this folder lowers to with
// the Box3D package and checks what each class's springs did. Every spring here is made and changed by the code:
//
// - a swing at x 0, a box hinged to the world at its middle about the up axis, its spring turning it to 45 degrees,
//   then to -30, then off;
// - a bob at x 10, a ball hung from the world by a SpringJoint, which stretches it by its weight, then lets it a meter
//   further;
// - a wild box at x 20, its hinge's and its SpringJoint's springs given NaN, infinities and less than none.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's springs from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Swing(), new Body { position = new float3(0, 3, 0), mass = 1 }, new Box());
        Spawn(new Bob(), new Body { position = new float3(10, 5, 0), mass = 1 }, new Sphere { radius = 0.25f });
        Spawn(new Wild(), new Body { position = new float3(20, 5, 0), mass = 1 }, new Box());
    }
}
