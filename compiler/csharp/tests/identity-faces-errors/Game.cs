// What a simulated class can't write of its events and ticks ([On<T>], [Simulate]), each refused with the line to write.
// says.expected holds what each advises.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Face errors", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Lamp());
        Spawn(new Fader());
    }
}
