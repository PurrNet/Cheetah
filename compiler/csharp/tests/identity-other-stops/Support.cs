// The scene of the test of stops on another object: seven targets, a striker for each (its mode the target's
// number; the seventh target stops its own), and six nests, the sixth's `Inner` stopped by a robber.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Other stops", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var t0 = Spawn(new Target());
        var t1 = Spawn(new Target());
        var t2 = Spawn(new Target());
        var t3 = Spawn(new Target());
        var t4 = Spawn(new Target());
        var t5 = Spawn(new Target());
        var t6 = Spawn(new Target { mode = 9 });
        Spawn(new Striker { target = t0.GetComponent<Target>() });
        Spawn(new Striker { target = t1.GetComponent<Target>(), mode = 1 });
        Spawn(new Striker { target = t2.GetComponent<Target>(), mode = 2 });
        Spawn(new Striker { target = t3.GetComponent<Target>(), mode = 3 });
        Spawn(new Striker { target = t4.GetComponent<Target>(), mode = 4 });
        Spawn(new Striker { target = t5.GetComponent<Target>(), mode = 5 });
        Spawn(new Striker { target = t6.GetComponent<Target>() });
        Spawn(new Nest());
        Spawn(new Nest { mode = 1 });
        Spawn(new Nest { mode = 2 });
        Spawn(new Nest { mode = 3 });
        Spawn(new Nest { mode = 4 });
        var robbed = Spawn(new Nest());
        Spawn(new Robber { nest = robbed.GetComponent<Nest>() });
    }
}
