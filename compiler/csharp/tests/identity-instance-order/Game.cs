using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Instance order", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    // A member made before the two singletons, the manager whose `Awake` keeps `Instance`, a second manager its guard
    // destroys, the board whose [On<T>] method keeps its own, and a member made after them all
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Member());
        Spawn(new Manager());
        Spawn(new Manager());
        Spawn(new Board());
        Spawn(new Member());
    }
}
