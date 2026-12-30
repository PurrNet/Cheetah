// The scene of compiler/tests/e2e/identity_joint_breaks_run_test.c, which ticks the Purr this folder lowers to with the
// Box3D package and checks what each class's handler heard. Each is a box of a kilogram welded at its top to a
// static body, the weld's Break Force set as the Inspector sets it (Box3D.Measured, as the bake writes it): its weight
// is 10 newtons (the package's gravity), so a Break Force of 5 breaks once the step's start has settled, and one of
// 100 holds:
//
// - a lamp at x 0, a Break Force of 5;
// - a lamp at x 3, a Break Force of 100, which never breaks;
// - a sign at x 6, a Break Force of 5;
// - a chime at x 9, a Break Force of 5, which rings on this machine alone;
// - a hook at x 12, which makes its own, a Break Force of 5, and asks at every tick whether it's there.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unity's OnJointBreak, run", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Hang(Spawn(new Lamp(), new Body { position = new float3(0, 10, 0), mass = 1 }, new Box()), 0, 5);
        Hang(Spawn(new Lamp(), new Body { position = new float3(3, 10, 0), mass = 1 }, new Box()), 3, 100);
        Hang(Spawn(new Sign(), new Body { position = new float3(6, 10, 0), mass = 1 }, new Box()), 6, 5);
        Hang(Spawn(new Chime(), new Body { position = new float3(9, 10, 0), mass = 1 }, new Box()), 9, 5);
        Spawn(new Hook(), new Body { position = new float3(12, 10, 0), mass = 1 }, new Box());
    }

    // A weld from a static body half a meter over the box's middle to the box's top
    static void Hang(Entity box, float x, float breakForce)
    {
        var top = Spawn(new Body { type = BodyType.Static, position = new float3(x, 10.5f, 0) });
        Spawn(new Joint { a = top, b = box, anchorB = new float3(0, 0.5f, 0) }, new WeldJoint(), new Measured { breakForce = breakForce });
    }
}
