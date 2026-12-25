// The scene: the floor, 40 by 1 by 40 meters, its top at y 0; a crate, a meter wide, dropped with its bottom 2.5 meters
// over it, which lands and stays.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Touches heard on this machine", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Floor(), new Body { type = BodyType.Static, position = new float3(0, -0.5f, 0) }, new Box { size = new float3(40, 1, 40) });
        Spawn(new Crate(), new Body { position = new float3(0, 3, 0) }, new Box());
    }
}
