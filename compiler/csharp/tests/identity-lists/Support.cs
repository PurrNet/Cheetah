// The scene and what is spawned: three units (hp 3, 0 and 5) and one depot, which names the three and keeps 5, 1
// and 3 in `extra`.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Lists", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Unit { hp = 3 });
        var b = Spawn(new Unit { hp = 0 });
        var c = Spawn(new Unit { hp = 5 });
        Spawn(new Depot
        {
            extra = new List<int> { 5, 1, 3 },
            units = new List<Unit> { a.GetComponent<Unit>(), b.GetComponent<Unit>(), c.GetComponent<Unit>() },
        });
    }
}
