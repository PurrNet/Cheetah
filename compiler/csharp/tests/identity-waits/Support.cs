using PurrNet.Cheetah;
using PurrNet.Cheetah.Builtins;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Waits", tickRate = 10, maxPlayers = 1)]

public struct Main : IScene { }

public static class Support
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Rounds());
        Spawn(new Asker { readyAt = 2 }); // So as it's yielded, and in no tick after
        Spawn(new Asker { readyAt = 5 }); // ...and three ticks later
        for (int i = 1; i <= 6; i++) Spawn(new Halts { way = i });
        for (int i = 1; i <= 4; i++) Spawn(new Names { way = i });
        for (int i = 1; i <= 2; i++) Spawn(new Alls { way = i });
        Spawn(new Reader { readyAt = 2 });
        Spawn(new Reader { readyAt = 5 });
    }
}
