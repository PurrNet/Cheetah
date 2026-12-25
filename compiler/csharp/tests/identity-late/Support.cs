// The scene and the count the methods stamp themselves with: `next` is the order each ran in.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Late", tickRate = 30, maxPlayers = 1)]

public struct Stamps : ISingleton
{
    public int next;
}

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var leader = Spawn(new Leader());
        Spawn(new Follower { leader = leader.GetComponent<Leader>() });
        Spawn(new Clamp());
        Spawn(new Walker());
        Spawn(new Hopper());
    }
}
