// The scene the data classes' fixtures run in, and what is in it.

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
        Spawn(new WaveSpawner
        {
            waves = new List<Wave>
            {
                new Wave { count = 2, rate = 0.5f, reward = new Reward { gold = 10, title = "first" }, bonus = new List<int> { 1, 2 } },
                new Wave { count = 4, reward = new Reward { gold = 20 } },
            },
            steps = new List<WaveSpawner.Step> { new WaveSpawner.Step { at = 1, worth = 7 }, new WaveSpawner.Step { at = 0 } },
            boss = new Wave { count = 1, reward = new Reward { gold = 100 } },
        });
        var inventory = Spawn(new Inventory
        {
            slots = new List<Slot> { new Slot { count = 5 }, new Slot { count = 9, name = "nine" }, new Slot { count = -1 } },
            bags = new List<Bag> { new Bag { slots = new List<Slot> { new Slot { count = 1 } } } },
            bag = new Bag { slots = new List<Slot> { new Slot { count = 2 } } },
        }).GetComponent<Inventory>();
        Spawn(new Porter { target = inventory });
        Spawn(new Only { slots = new List<Slot> { new Slot { count = 4 } }, pockets = new List<Pocket> { new Pocket { slot = new Slot { count = 1 }, n = 2 } }, spare = new List<Slot> { new Slot { count = 1 } } });
    }
}
