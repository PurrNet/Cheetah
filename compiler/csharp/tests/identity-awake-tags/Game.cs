using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Awake tags", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    // A finder made before the hero that tags itself as it wakes, and one made after it
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Finder());
        Spawn(new Hero());
        Spawn(new Finder());
    }
}
