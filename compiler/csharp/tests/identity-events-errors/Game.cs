// What the simulation can't do with a C# event between simulated scripts, each refused with the line to write.
// says.expected holds what each advises.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Event errors", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var siren = Spawn(new Siren()).GetComponent<Siren>();
        Spawn(new Listener { siren = siren });
    }
}
