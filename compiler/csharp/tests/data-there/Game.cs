using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "A method that asks whether it was handed an object", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Ward());
    }
}
