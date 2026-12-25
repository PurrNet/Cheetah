using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Own input", tickRate = 60, maxPlayers = 4)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.PlayerJoined>]
    static void AddPlayer(Events.PlayerJoined joined)
    {
        Spawn(new Diver(), new Owner { player = joined.player });
    }
}
