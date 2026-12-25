using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unheard", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var target = Spawn(new Target()).GetComponent<Target>();
        Spawn(new Referee { watched = target });
    }
}
