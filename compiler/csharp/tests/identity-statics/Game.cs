// Statics of simulated classes, each form once. A static that changes and that the simulation's code uses is the
// match's: a field of a singleton made for its class (`BankStatics`), which a method is handed, `mut` where it
// writes. A static list every instance adds itself to and removes itself from, that code only goes through or
// counts, is every entity that has the class: a query, with nothing kept. `Instance` is a static like any other, a
// reference to an entity. threads.expected pins what purrc says of each method's threads.
//
// compiler/tests/e2e/identity_statics_run_test.c runs the Purr this lowers to, and holds what each class is left with.

using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Statics", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }
public struct Paid : IEvent { }

public struct Report : ISingleton
{
    public int lives;
    public int seen;
}

// For the measure of a read through `Instance` (Timed.cs): how many of each timed shape to make, and what a hand
// writes in place of a manager's state, a singleton, with the shape that reads it and one that reads nothing
public struct Crowd : ISingleton
{
    public int each;
    public int made;
}

public struct Board : ISingleton { [Default(2)] public int score; }

public struct ViaHand : IComponent { public int seen; }

public struct ViaNothing : IComponent { public int seen; }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned)
    {
        Spawn(new Manager());
        Spawn(new Manager());
        Spawn(new Bank { startMoney = 40 });
        var first = Spawn(new Creep { bounty = 5, health = 3 }).GetComponent<Creep>();
        first.transform.localPosition = new Vector3(4, 0, 0);
        var second = Spawn(new Creep { bounty = 7, health = 9 }).GetComponent<Creep>();
        second.transform.localPosition = new Vector3(1, 0, 0);
        Spawn(new Tower { range = 3 });
        Spawn(new Node { amount = 10 });
        Spawn(new Node { amount = 30 });
        Spawn(new Squad { rank = 2 });
        Spawn(new Squad { rank = 1 });
        Spawn(new Scorer { marked = first });
        Spawn(new Fallen { life = 2 });
        Spawn(new Fallen { life = 5 });
        Spawn(new Hub { mark = 3 });
        Spawn(new Hub { mark = 4 });
        Spawn(new Lead { mark = 5 });
        Spawn(new Lead { mark = 6 });
        Spawn(new Camp { mark = 7 });
        Spawn(new Camp { mark = 8 });
        Spawn(new Looks());
        Spawn(new Wisp { glow = 5, life = 2 });
        Spawn(new Wisp { glow = 9 });
        Spawn(new Wisp { glow = 2, life = 3 });
        Spawn(new Keeper { life = 4 });
        Spawn(new Keeper { life = 9 });
        Spawn(new Fan());
        Spawn(new Fan());
        Spawn(new Herald());
        var alarm = Spawn(new Alarm()).GetComponent<Alarm>();
        alarm.transform.localRotation = Quaternion.Euler(0, 90, 0);
    }

    // A static method of a static class reads another class's static: the singleton is a parameter of its own
    [Simulate]
    static void Rounds(ref Report report)
    {
        report.lives = Bank.Lives;
        report.seen = Creep.All.Count;
    }

    [Simulate]
    static void Fill(ref Crowd crowd)
    {
        while (crowd.made < crowd.each)
        {
            crowd.made += 1;
            Spawn(new ViaInstance());
            Spawn(new ViaGuard());
            Spawn(new ViaHand());
            Spawn(new ViaNothing());
        }
    }

    [Simulate]
    static void ByHand(ref ViaHand via, in Board board) => via.seen += board.score;

    [Simulate]
    static void ByNothing(ref ViaNothing via) => via.seen += 2;
}
