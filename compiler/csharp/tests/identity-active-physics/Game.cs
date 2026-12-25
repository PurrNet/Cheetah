// An object turned off and on with its physics, as Unity's 3D physics has it:
// a crate resting on a floor turns itself off in its third tick, and the keeper turns it back
// on in its sixth. Turned off, its body leaves the physics, and neither it, the floor nor the trigger plate it sits in
// hears an exit; back, each hears the enter again. A turn adds and removes Box3D.Off beside UnityEngine.Inactive, and
// an exit's handler starts by asking whether either side is off, as the plate's handler of Parted does.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Active physics", tickRate = 60, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Floor(), new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        var crate = Spawn(new Crate(), new Body { position = new float3(0, 0.5f, 0) }, new Box()).GetComponent<Crate>();
        Spawn(new Keeper { crate = crate });
        Spawn(new Plate(), new Body { type = BodyType.Static, position = new float3(0, 1, 0) }, new Box { size = new float3(2, 1, 2), sensor = true });
    }
}
