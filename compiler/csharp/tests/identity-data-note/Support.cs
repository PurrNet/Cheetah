// What the examples in examples.md leave out: the scene and
// what is in it. The other files are those examples to the letter. ../data is the same game written by
// hand with structs in static methods, each element taken out and put back as a person writes it: its schedule must
// be this one's (twin.txt).

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Data", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new WaveSpawner { waves = new List<Wave> { new Wave { count = 2 }, new Wave { count = 4, rate = 2f } } });
        var inventory = Spawn(new Inventory { slots = new List<Slot> { new Slot { count = 1, item = "key" }, new Slot { count = 3 } } }).GetComponent<Inventory>();
        Spawn(new Shop { customer = inventory });
    }
}
