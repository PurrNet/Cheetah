using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A dictionary of a class, whose values are changed", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ledger());
        Spawn(new Accounts());
        Spawn(new Rooms());
    }
}
