// Interfaces on simulated classes: fields, a list, a parameter and locals of
// an interface, whose value is the entity; `!= null`, `?.`, `is`, `as`, GetComponent, TryGetComponent and
// HasComponent of one; calls and properties through it, which run the entity's class's: a class's own method, the
// override of a class under it, an auto-property. compiler/tests/e2e/identity_interfaces_test.c runs it, and
// ../interfaces is its twin in static methods, with this one's schedule and world hash.

using PurrNet.Cheetah;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Interfaces", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public interface IDamageable
{
    void TakeDamage(int amount, Unit from);
    int Health { get; }
    int Armor { get; }
}

public interface IUsable
{
    int Use(int times);
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var crate = Spawn(new Crate { hp = 50 }).GetComponent<Crate>();
        var unit = Spawn(new Unit { health = 30 }).GetComponent<Unit>();
        var harvester = Spawn(new Harvester { health = 20, carried = 3 }).GetComponent<Harvester>();
        var lever = Spawn(new Lever()).GetComponent<Lever>();
        Spawn(new Gunner { health = 40, target = crate, other = harvester, tool = lever, ally = unit, box = crate });
    }

    // A function handed one, of whichever class
    public static int Weigh(IDamageable d, int by) => d != null ? d.Health * by : 0;
}
