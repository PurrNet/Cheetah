using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Classes under classes", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var aura = Spawn(new Aura { radius = 3 }).GetComponent<Aura>();
        var blade = Spawn(new Blade { level = 2 }).GetComponent<Blade>();
        var a = Spawn(new Unit { health = 20, gear = blade }).GetComponent<Unit>();
        var h = Spawn(new Harvester { health = 15, carried = 2, target = a, gear = aura }).GetComponent<Harvester>();
        Spawn(new Unit { health = 30, target = h });
        var e = Spawn(new Elite { health = 40, target = h, rank = 2 }).GetComponent<Elite>();
        Spawn(new Unit { health = 50, target = e });
        Spawn(new Tally());
        Spawn(new Crate());
        var chest = Spawn(new Chest { gold = 5 }).GetComponent<Chest>();
        Spawn(new Knocker { box = chest });
    }
}
