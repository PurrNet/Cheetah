// What of C#'s own statements and forms the simulation's code refuses, each once, with what to write instead
// (says.expected). ../statements and ../forms have what it takes; Owned.cs is a simulated class's.

using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;
using static PurrNet.Cheetah.Match;

[assembly: Settings(title = "Refused", tickRate = 30, maxPlayers = 2)]

public struct Main : IScene { }

public struct Point
{
    public int x, y;

    public void Deconstruct(out int a, out int b)
    {
        a = x;
        b = y;
    }

    // Its own hash is C#'s alone
    public override int GetHashCode() => x * 31 + y;
    public int Key() => GetHashCode(); // expect: PCS0200
}

public struct Box : IComponent
{
    public List<int> items;
    public int total;
    public Vector3 at;
}

public static class Game
{
    static int Level { get; set; }

    [On<Events.EarlySpawned>, With<Main>]
    static void Setup(Events.EarlySpawned spawned) => Spawn(new Box());

    static int Next(ref int n) => ++n;

    static int Walk<T>(T v)
    {
        T Same() => v; // expect: PCS0112
        Same();
        return 1;
    }

    [Simulate]
    static void Places(ref Box box)
    {
        int a = 1, b = 2;
        // `ref` locals: one place or another, a place given again, a place in an array given again
        ref int either = ref box.total > 0 ? ref a : ref b; // expect: PCS0201
        ref int moved = ref a; // expect: PCS0201
        moved = ref b;
        var cells = new int[2];
        ref int cell = ref cells[0]; // expect: PCS0201
        cells = new int[3];
        cell = 4;
        either++;
        box.total += Walk(3);
    }

    [Simulate]
    static void Switches(ref Box box)
    {
        int a = 0;
        switch (box.total)
        {
            case > 3:
                if (a > 0) break; // expect: PCS0117
                box.total = 0;
                break;
            default:
                box.total++;
                break;
        }
        switch (box.total)
        {
            case 1:
                box.total = 2;
                if (a > 1) goto case 2; // expect: PCS0115
                break;
            case 2:
                goto case 1; // expect: PCS0115
        }
        switch (box.total)
        {
            case > 5:
                int kept = 1;
                box.total += kept;
                break;
            case > 2:
                kept = 2; // expect: PCS0117
                box.total += kept;
                break;
        }
        box.total = box.total switch { > 0 => 1, < 0 => -1 }; // expect: PCS0148
        box.total = Next(ref a) switch { > 3 => 1, _ => 0 }; // expect: PCS0148
        if (box.items is { Count: > 2 } many && many.Count < 9) box.total++; // expect: PCS0149
    }

    [Simulate]
    static void Tuples(ref Box box)
    {
        int a = 0, i = 0;
        var (px, py) = new Point(); // expect: PCS0133
        if ((box.at, 1) == (Vector3.zero, 1)) box.total++; // expect: PCS0133
        (i, box.items[i]) = (1, 2); // expect: PCS0133
        (Level, a) = (1, 2); // expect: PCS0133
        var made = ((a, i) = (1, 2)); // expect: PCS0133
        box.total += px + py + made.Item1;
    }

    [Simulate]
    static void Functions(ref Box box)
    {
        int a = box.total;
        IEnumerable<int> Counted() // expect: PCS0112
        {
            yield return a;
        }
        int Twice(int v) => v * a;
        System.Func<int, int> twice = Twice; // expect: PCS0583
        foreach (var n in Counted()) box.total += twice(n);
    }

    // What C# has that the simulation's code has no form of at all
    [Simulate]
    static void Others(ref Box box)
    {
        var made = new { size = 1 }; // expect: PCS0102
        box.total += "a\0b".Length; // expect: PCS0104
        box.total += made.size;
        float half = box.total * 0.5f;
        box.total += System.Convert.ToInt32(half + 1f); // expect: PCS0200
        box.total += System.Convert.ToInt32("12"); // expect: PCS0200
        box.total ^= System.HashCode.Combine(box.total, 3); // expect: PCS0200
        box.total ^= System.HashCode.Combine(box.total + 1, box.at, half); // expect: PCS0200
        box.total ^= "text".GetHashCode(); // expect: PCS0200
        box.total ^= 2.5.GetHashCode(); // expect: PCS0200
        box.total ^= new Point { x = 1 }.GetHashCode(); // expect: PCS0200
        box.total ^= unchecked((int)(Unity.Mathematics.math.hash(box.at) + 1u)); // expect: PCS0200
        box.total ^= (int)Unity.Mathematics.math.hash(new Unity.Mathematics.bool2(true, false)); // expect: PCS0200
        if (((ulong)box.total & 1UL << 40) != 0) box.total++; // expect: PCS0300
    }

    // Assignments whose value is taken in the middle of a line, and a chain whose place depends on another of its own
    [Simulate]
    static void Assigned(ref Box box)
    {
        int at = 0;
        if ((at = box.total) > 2) box.total++; // expect: PCS0200
        box.total += (at = 3) * 2; // expect: PCS0200
        var cells = new int[4];
        cells[at] = at = 2; // expect: PCS0133
        box.total += box.total = 2; // expect: PCS0133
        cells[at] += cells[box.total] = 2; // expect: PCS0133
        box.total += cells[2];
        // (in a list, a map or a switch's arm too)
        var items = new List<int> { 1, (at = 4) }; // expect: PCS0200
        var named = new Dictionary<int, int> { [1] = (at = 5) }; // expect: PCS0200
        box.total += items.Count + named.Count + at switch { 1 => 2, _ => (at = 6) }; // expect: PCS0200
        for (at = 0; at < 2; at++) box.total = at = 1 + at;
    }
}
