// The scene and what is spawned: five units (hp, reach, team) and one squad, which names the first, the third and
// the fourth of them and keeps five scores.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Chains", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Unit { hp = 3, reach = 1.5f });
        Spawn(new Unit { hp = 8, reach = 0.5f, team = 1 });
        var c = Spawn(new Unit { hp = 0, reach = 4f });
        var d = Spawn(new Unit { hp = 6, reach = 2.5f, team = 1 });
        Spawn(new Unit { hp = 8, reach = 3f });
        Spawn(new Squad
        {
            scores = new List<int> { 4, -1, 7, 2, 7 },
            units = new List<Unit> { a.GetComponent<Unit>(), c.GetComponent<Unit>(), d.GetComponent<Unit>() },
        });
    }
}
