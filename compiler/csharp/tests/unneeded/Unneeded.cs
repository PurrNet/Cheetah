// What a method is handed and doesn't need, and a local nothing names again: each is written as what it is, so that
// the simulation's compiler has nothing to say of text the C#'s author never saw. threads.expected has what that
// gives: what only reads runs beside what else only reads.

using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Unneeded", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Walker : IComponent
{
    public int at;
    public Vector3 heading;
    public List<int> steps;
    public string name;
    public Stride stride;
}

[System.Serializable]
public struct Stride
{
    public int a, b;
    public int Total() => a + b;
    public void Lengthen() => a += 1;
}

public struct Trail : IComponent
{
    public int length;
}

public struct Rules : ISingleton
{
    public int limit;
}

public struct WalkerRow : IRow
{
    public Entity entity;
    public Walker walker;
}

public static class Walking
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Walker(), new Trail());

    // A component never named is a filter: the method runs for the entities that have it, and waits for nothing
    // that writes it
    [Simulate]
    static void Walk(ref Walker walker, ref Trail trail)
    {
        walker.at += 1;
    }

    // ...as is one taken by `in`; a singleton and a query never named are not asked for
    [Simulate]
    static void Stroll(ref Walker walker, in Trail trail, in Rules rules, Query<WalkerRow> walkers)
    {
        walker.at += 2;
    }

    // A filter the method names itself is said once
    [Simulate, With<Trail>]
    static void Amble(ref Walker walker, in Trail trail)
    {
        walker.at += 3;
    }

    // A `ref` only read is handed to be read: a field, a list's Count and element, a loop over a list of numbers,
    // a method that only looks, a number's or a text's own method, a struct's own method that writes none of its
    // fields, LINQ over a list of numbers, a value handed on by `in` or as a copy
    [Simulate]
    static void Look(ref Walker walker, ref Rules rules, ref Trail trail)
    {
        int seen = walker.at + walker.steps.Count + rules.limit;
        if (walker.steps.Count > 0) seen += walker.steps[0];
        foreach (var step in walker.steps) seen += step;
        if (walker.steps.Contains(3) || walker.name.StartsWith("a") || walker.name.ToUpper() == "B") seen += 1;
        seen += Mathf.Max(walker.at, 3) + (walker.at).CompareTo(seen) + Longest(in trail) + Twice(walker);
        seen += walker.stride.Total() + walker.steps.Where(s => s > 1).Count();
        if (seen > 1000) UnityEngine.Debug.Log("far");
    }

    static int Longest(in Trail trail) => trail.length;

    static int Twice(Walker walker) => walker.at * 2;

    static void Grow(ref Trail trail) => trail.length += 1;

    // What changes it keeps `ref`'s meaning: an assignment, `++`, a value handed on by `ref`, a list's Add, a
    // vector's Normalize, a struct's own method that writes its fields, a list kept in a local (in C# the
    // component's own list) and changed there
    [Simulate]
    static void Assigns(ref Walker walker) { walker.at = 0; }

    [Simulate]
    static void Counts(ref Walker walker) { walker.at++; }

    [Simulate]
    static void HandsOn(ref Trail trail) { Grow(ref trail); }

    [Simulate]
    static void Adds(ref Walker walker) { walker.steps.Add(walker.at); }

    [Simulate]
    static void Turns(ref Walker walker) { walker.heading.Normalize(); }

    [Simulate]
    static void Strides(ref Walker walker) { walker.stride.Lengthen(); }

    [Simulate]
    static void Keeps(ref Walker walker)
    {
        var steps = walker.steps;
        steps.Add(2);
    }

    // A local nothing names again: its value is worked out, a roll rolled, and kept nowhere
    [Simulate]
    static void Drops(ref Walker walker)
    {
        int unused = 5;
        int spare = walker.at * 2;
        int rolled = UnityEngine.Random.Range(0, 6);
        walker.at += 1;
    }
}
