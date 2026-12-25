using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Never there", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var enemy = Spawn(new Enemy { health = 3 });
        Spawn(new Body { mass = 2 });
        Spawn(new Watcher { target = enemy.GetComponent<Enemy>() });
    }
}
