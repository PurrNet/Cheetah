// The scene, a struct with a property of its own, and what is spawned: a spare, a prey that names the spare as its
// next and leaves the match after its third tick, a seeker that names both, and a loner that names nothing and has a
// Health of its own.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Nulls", tickRate = 10, maxPlayers = 1)]

public struct Pair
{
    public int a, b;

    public int Sum => a + b;
}

public struct Main : IScene { }

// What a Health breeds
public struct Token : IComponent { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var spare = Spawn(new Health { hp = 9 });
        var prey = Spawn(new Health { hp = 4, mortal = true, next = spare.GetComponent<Health>() });
        Spawn(new Seeker { target = prey.GetComponent<Health>(), spare = spare.GetComponent<Health>() });
        Spawn(new Seeker(), new Health { hp = 7 });
    }
}
