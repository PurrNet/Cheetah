using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "The calls of .NET's own that gameplay code makes", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Packs());
        Spawn(new Letters());
        Spawn(new Words());
        Spawn(new Sums());
    }
}
