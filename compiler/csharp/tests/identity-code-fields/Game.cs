using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Code", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

// A static helper that takes code: the lambda handed in is called twice
public static class Rules
{
    public static int Twice(System.Func<int, int> change, int value) => change(change(value));
}

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var hero = Spawn(new Hero()).GetComponent<Hero>();
        var helper = Spawn(new Helper()).GetComponent<Helper>();
        Spawn(new Door { hero = hero, helper = helper });
        Spawn(new Shop { hero = hero });
        Spawn(new Alarm { hero = hero });
    }
}
