using System.Collections.Generic;
using System.Text;
using PurrNet.Cheetah;
using UnityEngine;

// What the statics of a simulated class refuse (../identity-statics has what they lower to).
public class Kept : SimulatedIdentity
{
    // The name its statics are kept under is taken, below
    public static int total; // expect: PCS0019
    public static StringBuilder log = new StringBuilder();
    public static List<Kept> Ranked = new List<Kept>();
    public static readonly List<Kept> Heard = new List<Kept>();

    public int place;

    // A static of a type the simulation doesn't keep
    [Simulate]
    void Write()
    {
        if (log != null) place = 0; // expect: PCS0530
    }

    [Simulate]
    void Reads() => place = total;

    // A list that code reads by a kept number is no registry: the simulation keeps it, and Unity's messages, which
    // run on this machine alone, can't be what fills it
    [Simulate]
    void First() => place = Ranked.Count > 0 && Ranked[0] == this ? 1 : 2;

    void Awake() => Ranked.Add(this); // expect: PCS0506

    void OnDestroy() => Ranked.Remove(this); // expect: PCS0506

    // A registry kept in [On<T>] methods is every entity with the class to the simulation, and to plain C# a list
    // nothing fills
    [On<Events.EarlySpawned>]
    void Begin(Events.EarlySpawned spawned) => Heard.Add(this);

    [On<Events.Destroyed>]
    void End(Events.Destroyed destroyed) => Heard.Remove(this);

    [Simulate]
    void Counts()
    {
        place = 0;
        foreach (var other in Heard) place += other.place;
    }

    void Update()
    {
        if (Heard.Count > 3) UnityEngine.Debug.Log("many"); // expect: PCS0533
    }
}

public struct KeptStatics : IComponent { public int unused; }

// A kept static in a property, which no method hands it to
public struct Share : IComponent
{
    public int coins;
    public int Worth => coins * Kept.total; // expect: PCS0521
}

public static class Shares
{
    [Simulate]
    static void Tally(ref Share share) => share.coins = share.Worth;
}
