// A method of another object that uses that object's own components:
// `target.TakeDamage(5)` where TakeDamage reads the
// target's Armor and moves the target's own transform. Through a reference, a property's get, `Previous()`, a
// virtual call, an interface, the rows of a FindAll, and a cycle of calls between two classes.
// compiler/tests/e2e/identity_reach_others_test.c runs it, tick by tick.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Another object's own", tickRate = 30, maxPlayers = 1)]

public struct Main : IScene { }

public interface IHittable
{
    void Hit(int n);
}

public static class Rules
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        var a = Spawn(new Enemy { hp = 100 }, new Armor { value = 1 }).GetComponent<Enemy>();
        var b = Spawn(new Enemy { hp = 50 }, new Armor { value = 2 }).GetComponent<Enemy>();
        var barrel = Spawn(new Barrel()).GetComponent<Barrel>();
        var crate = Spawn(new Crate()).GetComponent<Crate>();
        var safe = Spawn(new Safe { weight = 4 }).GetComponent<Safe>();
        Spawn(new Attacker { target = a, mark = b, crate = crate, power = 5 });
        Spawn(new Attacker { target = b, mark = barrel, crate = safe, power = 3 });
        Spawn(new Watcher { target = a });
        Spawn(new Sweeper());
        var bell = Spawn(new Bell()).GetComponent<Bell>();
        var echo = Spawn(new Echo { bell = bell }).GetComponent<Echo>();
        Spawn(new Ringer { bell = bell, echo = echo });
    }
}
