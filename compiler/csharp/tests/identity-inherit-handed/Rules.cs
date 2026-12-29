using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Classes handed to methods", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var boss = Spawn(new Boss { Rage = 5 }).GetComponent<Boss>();
        Spawn(new Fighter { Health = 10 });
        Spawn(new Hunter { Enemy = boss });
    }
}
