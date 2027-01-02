using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "What is found, and has none of what is asked", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var sailor = Spawn(new Sailor { hp = 3 });
        Spawn(new Crew { spare = sailor.GetComponent<Sailor>() });
    }
}
