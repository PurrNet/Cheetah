// The scene, a struct with a property of its own, and what counts.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Properties", tickRate = 10, maxPlayers = 1)]

public enum Mood { Calm, Angry }

public struct Pair
{
    public int a, b;

    public int Sum => a + b;
}

public struct Tally : ISingleton
{
    public int dead, seen;
}

public struct Main : IScene { }

public static class Maths
{
    public static int Twice(int n) => n * 2;
}

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var prey = Spawn(new Health { hp = 4, pair = new Pair { a = 1, b = 2 } });
        Spawn(new Hunter { target = prey.GetComponent<Health>() }, new Health());
    }
}
