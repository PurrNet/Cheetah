using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "More idioms", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new More());
        Spawn(new Tables());
        Spawn(new Made());
        Spawn(new Purse());
    }
}
