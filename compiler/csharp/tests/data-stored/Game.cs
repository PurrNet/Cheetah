using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "An object used after it is stored", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Stacks());
        Spawn(new Orders());
        Spawn(new Boosts());
    }
}
