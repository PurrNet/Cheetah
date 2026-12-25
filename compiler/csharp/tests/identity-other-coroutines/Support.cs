// The scene of the test of coroutines started on another object: a target and a spare, a striker that names both,
// a sweeper, and a fighter with the trap that hurts it.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Other coroutines", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var target = Spawn(new Target());
        var spare = Spawn(new Target());
        Spawn(new Striker { target = target.GetComponent<Target>(), spare = spare.GetComponent<Target>() });
        Spawn(new Sweeper());
        var fighter = Spawn(new Fighter());
        Spawn(new Trap { fighter = fighter.GetComponent<Fighter>() });
    }
}
