// The scene: a crate with Health falls on a bed of spikes. What is pinned is the lowering, compiled with the Box3D
// package.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Game.Box3D;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "What a Touched handler reads of the other", tickRate = 50, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Spikes(), new Body { type = BodyType.Static }, new Box { size = new float3(4, 1, 4) });
        Spawn(new Health(), new Body { position = new float3(0, 3, 0), mass = 1 }, new Box());
    }
}
