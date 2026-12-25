// The scene, and what outlives the entities that count in it.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Clock", tickRate = 10, maxPlayers = 1)]

public struct Tally : ISingleton
{
    public int beeps, smokeGoneAt;
}

// What a Beeper's `Beep` tells the world, so the count is there once the Beeper is gone
public struct Beeped : IEvent { }

// What a Fuse is sent, and waits in the handler of
public struct Lit : IEvent { }

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var smoke = Spawn(new Smoke());
        Spawn(new Fuse());
        Spawn(new Beeper());
        Spawn(new Shell { smoke = smoke.GetComponent<Smoke>() });
        Spawn(new Spark());
    }

    [On<Beeped>]
    static void Count(Beeped beeped, ref Tally tally) => tally.beeps += 1;
}
