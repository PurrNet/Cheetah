// The scene of compiler/tests/e2e/identity_joints_drives_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and checks what each class's drives did. Each box is a kilogram and a meter across, with a
// ConfigurableJoint to the world at its middle, its Axis the world's x and its secondary y, as purr unity joins one
// where the code reaches a drive (compiler/tests/e2e/identity_joints_drives_joints.purr gives it, as a folder's C# has no
// scene the build reads):
//
// - a Turner at x 0, a hinge (Angular X Free), driven to a turn of 30 degrees about x, then -20;
// - a Lifter at x 10, a slider (X Motion Free), driven to half a meter along x, then a quarter the other way;
// - a Spinner at x 20, a hinge driven at 2 radians a second about x by its damper, then -1;
// - a Baller at x 30, a ball joint (the angular three Free) in Slerp mode, driven to a turn of 30 degrees about y;
// - a Wild box at x 40, a hinge given NaN, infinities and less than none for its drive and its targets.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's ConfigurableJoint drives from code, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Turner(), new Body { position = new float3(0, 5, 0), mass = 1 }, new Box());
        Spawn(new Lifter(), new Body { position = new float3(10, 5, 0), mass = 1 }, new Box());
        Spawn(new Spinner(), new Body { position = new float3(20, 5, 0), mass = 1 }, new Box());
        Spawn(new Baller(), new Body { position = new float3(30, 5, 0), mass = 1 }, new Box());
        Spawn(new Wild(), new Body { position = new float3(40, 5, 0), mass = 1 }, new Box());
    }
}
