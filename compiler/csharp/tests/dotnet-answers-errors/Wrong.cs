// C# that the match would answer another way, each refused where it is written and with what to write instead.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Point { public int x, y; public void Add(int by) { x += by; } }
public struct Bag { public List<int> items; }
public struct Pair { public int a, b; public int this[int i] => i == 0 ? a : b; }
public struct Fixed
{
    public int raw;
    public static implicit operator Fixed(int value) => new Fixed { raw = value * 100 };
    public static explicit operator int(Fixed value) => value.raw / 100;
    public static Fixed operator ++(Fixed value) => new Fixed { raw = value.raw + 100 };
    public static bool operator true(Fixed value) => value.raw != 0;
    public static bool operator false(Fixed value) => value.raw == 0;
}
public struct Count { public int n; public int Next { get { n++; return n; } } } // expect: PCS0157
public record struct Seat(int Row, int Number);
public enum Phase { Wait, Play }

public class Wrong : SimulatedIdentity
{
    public int hp;
    public Phase phase;
    public Bag bag;
    public Pair pair;
    public Count count;
    public int[] row = new int[4];
    public List<int> items = new List<int>(), other;
    public List<Point> points = new List<Point>();
    public List<List<int>> rows = new List<List<int>>();
    public Dictionary<Point, int> byPoint; // expect: PCS0300
    public HashSet<float> speeds; // expect: PCS0300
    public Seat seat; // expect: PCS0300

    int Next() => ++hp;
    List<int> Items() => items;
    int Take(ref int from) { row[0] = 9; return from--; }
    static int Twice(ref int to) { to *= 2; return to; }

    static bool Find(int n, out int found) { found = n * 2; return n > 0; }

    [Simulate]
    void Arguments()
    {
        string part = "abcdef";
        if (int.TryParse(result: out row[Next()], s: part + Next())) hp = 0; // expect: PCS0200 PCS0158
        hp = Take(ref row[0]); // expect: PCS0158
        hp = Twice(ref row[1]) + row[1]; // expect: PCS0158
        if (hp > 2 && Twice(ref row[1]) > 2) hp = 0; // expect: PCS0158
        if (Find(hp, out row[Next()])) hp += part.Length; // expect: PCS0158
    }

    [Simulate]
    void Lists()
    {
        other = items; // expect: PCS0402
        items.Add(2);
        Items().Add(3); // expect: PCS0403
        points[0].Add(5); // expect: PCS0401
        var held = new List<int> { 1 };
        rows.Add(held); // expect: PCS0402
        held.Add(2);
        var copy = bag;
        bag.items.Add(1); // expect: PCS0401
        hp = copy.items.Count;
        if (items == other) hp = 1; // expect: PCS0155
        if (points.Contains(new Point { x = 1 })) hp = points.IndexOf(new Point()); // expect: PCS0156 PCS0156
    }

    [Simulate]
    void Moved()
    {
        var second = rows[1];
        rows.RemoveAt(0);
        second.Add(7); // expect: PCS0536
    }

    [Simulate]
    void Numbers()
    {
        uint seed = 4000000000; // expect: PCS0300 PCS0300
        var was = phase++; // expect: PCS0133
        int? best = hp;
        if (!(best is int kept)) return; // expect: PCS0149
        best = 9;
        hp = kept + (int)was;
        if ((int?)hp != null) hp = 2; // expect: PCS0145
        float? half = (float?)best; // expect: PCS0145
    }

    [Simulate]
    void Forms()
    {
        Fixed speed = 3; // expect: PCS0154
        hp = (int)speed; // expect: PCS0154
        speed++; // expect: PCS0154
        if (speed) hp = pair[1]; // expect: PCS0154 PCS0154
        hp = count.Next;
    }
}
