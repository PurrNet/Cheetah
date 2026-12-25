// The scene and what is spawned: an enemy (worth 3) that leaves the match at the end of its third tick; a tower at
// (2, 3, 0) with a Health of 5 that aims at it; and a second tower at (1, 1, 0) with a Health of 2, which aims at
// nothing and whose partner is the first.

using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using Unity.Mathematics;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Getters", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var enemy = Spawn(new Enemy { mortal = true });
        var first = Spawn(new Tower { target = enemy.GetComponent<Enemy>() }, new Health(), new Transform { localPosition = new float3(2, 3, 0) });
        Spawn(new Tower { partner = first.GetComponent<Tower>() }, new Health { hp = 2 }, new Transform { localPosition = new float3(1, 1, 0) });
    }
}
