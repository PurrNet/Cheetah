using PurrNet.Cheetah;

[assembly: Settings(title = "What lists had as the tick started", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var first = Match.Spawn(new Runner { id = 1 }).GetComponent<Runner>();
        var second = Match.Spawn(new Runner { id = 2, target = first }).GetComponent<Runner>();
        Match.Spawn(new Runner { id = 3, target = second });
    }
}
