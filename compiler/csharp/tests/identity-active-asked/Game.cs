// A game that asks whether an object is on, and whose objects can be under others, but turns none and moves none: what
// works out the objects under a turned one is an event's handler, and nothing here would send that event.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Asked", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Pup());
}
