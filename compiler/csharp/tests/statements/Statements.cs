// C#'s own statements and forms in static methods, beside ../forms (the twin of ../forms-run): what a component's
// code writes besides. A tuple in a component and in a list, a map taken apart entry by entry, patterns on a
// struct's fields and on Unity's vectors, a `switch` on a call (kept in a local first) with `case var`, a `ref`
// local into a component's array, `sizeof` and `$@"..."`, local functions of a method that takes the World.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Statements", tickRate = 30, maxPlayers = 2)]

public enum Kind { Small, Big, Huge }

public struct Item
{
    public int weight;
    public Kind kind;
    public Vector2 at;
}

public struct Bag : IComponent
{
    public List<Item> items;
    public Dictionary<int, int> counts;
    public List<(int id, float score)> scores;
    public (int, int) range;
    [Length(4)] public int[] lanes;
    public int total;
    public int steps;
    public string label;
}

public struct Counter : IComponent
{
    public Entity bag;
    public int seen;
}

public struct Main : IScene { }

public static class Game
{
    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Counter { bag = Spawn(new Bag()) });

    static (int min, int max) Range(List<Item> items)
    {
        int min = int.MaxValue, max = -int.MaxValue;
        foreach (var it in items)
        {
            if (it.weight < min) min = it.weight;
            if (it.weight > max) max = it.weight;
        }
        return (min, max);
    }

    static string Describe(Item item) => item switch
    {
        { weight: 0 } => "empty",
        { kind: Kind.Huge, weight: > 50 } => "huge",
        { at: { x: > 0 } } => "right",
        _ => "other",
    };

    static int Score(string label, int n) => (label, n) switch
    {
        ("a", 0) => 1,
        ("a", _) => 2,
        (_, > 10) => 3,
        _ => 0,
    };

    static int Pick(int n) => n % 17;

    [Simulate]
    static void Work(ref Bag bag)
    {
        // Tuples returned, kept, compared, and taken apart from a list's elements and a map's entries
        var (min, max) = Range(bag.items);
        bag.range = (min, max);
        if (bag.range == (0, 0)) bag.total++;
        if ((min, max) != (1, 2)) bag.total--;
        foreach (var (id, score) in bag.scores)
            if (score > 1) bag.total += id;
        foreach (var (key, count) in bag.counts)
            bag.total += key * count;

        // Patterns: a property pattern, a nested one, and a `switch` with `when` and a `var` pattern
        foreach (var it in bag.items)
        {
            bag.label = Describe(it);
            if (it is { weight: > 3, kind: not Kind.Small }) bag.steps++;
            switch (it)
            {
                case { kind: Kind.Big } when it.weight > 10:
                    bag.total += 10;
                    break;
                case { weight: var w } when w < 0:
                    bag.total -= w;
                    break;
            }
        }
        bag.total += Score(bag.label, bag.total);

        // A switch on a call: worked out once, kept in a local first
        switch (Pick(bag.total))
        {
            case > 10 when bag.total % 2 == 0:
                bag.total /= 2;
                break;
            case var small:
                bag.total += small;
                break;
        }

        // `ref` locals into the component's own array, one at an index that changes after it is named
        for (int k = 0; k < 4; k++)
        {
            ref int lane = ref bag.lanes[k];
            lane += k;
        }
        int j = 0;
        ref int first = ref bag.lanes[j];
        j = 3;
        first = j;

        // `sizeof` of a number type is its size, and a verbatim interpolated string on one line is the same text
        bag.steps += sizeof(int) + sizeof(double);
        bag.label = $@"C:\games\{bag.label} ""{bag.steps}"" {{kept}}";
        // ...and over two lines, and text with a tab, a carriage return and escapes written another way
        bag.label = $@"first {bag.steps}
second";
        bag.label += "tab\there\r\n" + "it\'s \u00e9" + @"C:\dir" + "\x41";
        int floor = -2147483648;
        bag.steps += floor + int.MaxValue + 1;
    }

    // Local functions and the World: one that reads it, captured as the method has it, and one that changes a
    // component through it, handed it as `ref` (C# keeps a `ref` parameter out of a local function)
    [Simulate]
    static void Peek(ref Counter counter, World world)
    {
        int Weight(Entity e) => world.Has<Bag>(e) ? world.Get<Bag>(e).total : 0;
        counter.seen = Weight(counter.bag);
    }

    [Simulate]
    static void Count(in Counter counter, ref World world)
    {
        if (counter.seen > 100)
            Bump(ref world, counter.bag);
        static void Bump(ref World w, Entity e) => w.Edit(e, (ref Bag other) => other.steps++); // expect: PCS0938
    }
}
