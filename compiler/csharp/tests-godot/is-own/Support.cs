using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "IsOwn", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Spawn(new Runner()).GetComponent<Runner>();
        Spawn(new Runner { target = first });
    }
}
