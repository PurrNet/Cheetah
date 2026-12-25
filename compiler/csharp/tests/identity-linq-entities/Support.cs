// The scene: four units, the second and the third owned by the first and the fourth by the second, and a roster that
// keeps the first, a missing one, the third, the second, the fourth and the first again.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Chains of entities", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Unit { team = 2 });
        var b = Spawn(new Unit { team = 1, owner = a.GetComponent<Unit>() });
        var c = Spawn(new Unit { team = 2, owner = a.GetComponent<Unit>() });
        var d = Spawn(new Unit { team = 1, owner = b.GetComponent<Unit>() });
        Spawn(new Roster
        {
            units = new List<Unit> { a.GetComponent<Unit>(), null, c.GetComponent<Unit>(), b.GetComponent<Unit>(), d.GetComponent<Unit>(), a.GetComponent<Unit>() },
        });
    }
}
