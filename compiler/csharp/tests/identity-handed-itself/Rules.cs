using PurrNet.Cheetah;

[assembly: Settings(title = "A method handed a component itself", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Match.Spawn(new Duelist { team = 1 });
        var other = Match.Spawn(new Duelist { team = 2, done = true }).GetComponent<Duelist>();
        Match.Spawn(new Duelist { team = 3, target = other });
        Match.Spawn(new Purse(), new Armor { left = 50 });
    }
}
