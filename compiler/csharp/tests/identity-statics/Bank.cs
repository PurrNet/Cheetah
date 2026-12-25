using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// The game's counters, as a Unity script keeps them
public class Bank : SimulatedIdentity
{
    public static int Money;
    public static int Lives = 20;
    public static int Rounds { get; private set; }
    public static Vector3 wind = new Vector3(1, 0, 0);
    public static bool over;
    public static List<int> payments = new List<int>();

    // Constants stay constants, and a static only plain C# uses stays this machine's
    public const int Cap = 99;
    static readonly int Least = 1;
    static int shownFrames;

    public int startMoney = 400;
    public int spent;
    [Local] public int warned;

    [On<Events.EarlySpawned>]
    void Setup(Events.EarlySpawned spawned)
    {
        Money = startMoney;
        Rounds = 0;
    }

    // Reads only: the singleton is handed with no `mut`, and the method keeps its threads
    [Simulate]
    void Watch()
    {
        if (Lives <= 0 || over) spent = Money;
        if (wind.x > Least) spent += 1;
    }

    // Writes: `mut`. A field of a struct kept in a static is written where it is, and a list changed where it is.
    // The method reads what it changes, so its entities take turns, and a hint says so
    [Simulate]
    void Count()
    {
        Rounds++; // expect: PCS0931
        if (Money > Cap) Money = Cap;
        wind.x += 0.5f;
        if (Rounds % 4 == 0) payments.Add(Money);
        over = Broke();
    }

    // A static method of the class is a function handed the singleton by whoever calls it
    public static bool Broke() => Money <= 0 && payments.Count > 2;

    public static void Pay(int amount)
    {
        Money += amount;
    }

    // A view reads the match's value
    [View]
    void Show()
    {
        if (Lives < 3) warned += 1;
    }

    // Plain C# keeps a static of its own
    void Update() => shownFrames++;
}
