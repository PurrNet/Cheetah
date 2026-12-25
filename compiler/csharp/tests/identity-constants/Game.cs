using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Constants", tickRate = 30)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup()
    {
        Spawn(new ArenaPlayer());
        Spawn(new ArenaProjectile());
    }
}
