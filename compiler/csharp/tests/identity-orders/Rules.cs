// The scene the closed hierarchy's fixture runs in: a board of orders, and the two workers who carry them out.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Orders", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Worker { stamina = 100 }).GetComponent<Worker>();
        var second = Spawn(new Worker { stamina = 50 }).GetComponent<Worker>();
        Spawn(new Board { first = first, second = second, way = 1 });
    }
}
