// The scene: each of the three hung from a static body by a weld that breaks at once (the box weighs 10 newtons, the
// Break Force is 5), as identity-joint-breaks' Rules hangs its own. Simulated already, and not chosen (chosen.txt):
// compiled beside the scripts ported, and never changed.

using PurrNet.Cheetah;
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
        Hang(Spawn(new Lamp(), new Body { position = new float3(0, 10, 0), mass = 1 }, new Box()), 0);
        Hang(Spawn(new Bulb(), new Body { position = new float3(3, 10, 0), mass = 1 }, new Box()), 3);
        Hang(Spawn(new Sign(), new Body { position = new float3(6, 10, 0), mass = 1 }, new Box()), 6);
    }

    // A weld from a static body half a meter over the box's middle to the box's top
    static void Hang(Entity box, float x)
    {
        var top = Spawn(new Body { type = BodyType.Static, position = new float3(x, 10.5f, 0) });
        Spawn(new Joint { a = top, b = box, anchorB = new float3(0, 0.5f, 0) }, new WeldJoint(), new Measured { breakForce = 5 });
    }
}
