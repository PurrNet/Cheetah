using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public class Crate
{
    public int weight;
    public Crate() { }
    public Crate(int w) { weight = w; }
}

public static class Pick
{
    public static int Most(params int[] values)
    {
        int most = values.Length == 0 ? -1 : values[0];
        foreach (var v in values) if (v > most) most = v;
        return most;
    }

    public static float Mean(params float[] values)
    {
        float sum = 0f;
        for (int i = 0; i < values.Length; i++) sum += values[i];
        return values.Length == 0 ? 0f : sum / values.Length;
    }

    public static bool Any<T>(T wanted, params T[] of) where T : IComparable<T>
    {
        foreach (var o in of) if (o.CompareTo(wanted) == 0) return true;
        return false;
    }

    // One before it left to its default, which a call with nothing leaves too
    public static int Scaled(int by = 3, params int[] values)
    {
        int sum = by;
        foreach (var v in values) sum += v * by;
        return sum;
    }

    // The array itself is changed: the caller's, where it hands one
    public static int Doubled(params int[] values)
    {
        int sum = 0;
        for (int i = 0; i < values.Length; i++) { values[i] *= 2; sum += values[i]; }
        return sum;
    }

    public static int Letters(params string[] words)
    {
        int n = 0;
        foreach (var w in words) n = n * 10 + w.Length;
        return n;
    }

    public static int Rows(params int[][] rows)
    {
        int n = 0;
        foreach (var row in rows) n = n * 10 + row.Length;
        return n;
    }

    public static int Weigh(params Crate[] crates)
    {
        int n = 0;
        foreach (var c in crates) n += c.weight;
        return n;
    }

    public static int Tail(this List<int> list, params int[] more) => list.Count * 100 + more.Length;

    public static Vector3 Sum(params Vector3[] of)
    {
        var sum = Vector3.zero;
        foreach (var v in of) sum += v;
        return sum;
    }
}

public class Packs : SimulatedIdentity
{
    public int ticks;
    public int most, single, none, handed;
    public float mean, whole;
    public bool any, anyText;
    public int scaled, scaledNone, scaledNamed;
    public int doubled, kept;
    public int letters, rows, weigh, tail, own, local, sum;
    readonly List<int> list = new List<int>();
    readonly int[] table = { 4, 9, 2 };

    int Own(string of, params int[] v) => of.Length * 1000 + Pick.Most(v);

    [Simulate]
    void Tick()
    {
        ticks++;
        most = Pick.Most(ticks % 5, ticks % 7, 3);
        single = Pick.Most(ticks);
        none = Pick.Most();
        handed = Pick.Most(table) + Pick.Most(new[] { ticks, 5 }) + Pick.Most(new int[] { });
        mean = Pick.Mean(1, 2.5f, ticks);
        whole = Pick.Mean(ticks % 2 == 0 ? 1 : 2);
        any = Pick.Any(ticks % 4, 1, 3);
        anyText = Pick.Any(ticks * 0.5f, 1, 2.5f, table[0]);
        scaled = Pick.Scaled(2, ticks, 1);
        scaledNone = Pick.Scaled();
        scaledNamed = Pick.Scaled(values: ticks);
        var made = new[] { ticks, 2, 3 };
        doubled = Pick.Doubled(made);
        kept = made[0] * 100 + made[2];
        letters = Pick.Letters("a", $"n{ticks}", "");
        rows = Pick.Rows(table, new[] { 1, 2 }, new int[ticks % 3]);
        weigh = Pick.Weigh(new Crate(ticks), new Crate { weight = 7 });
        if (list.Count < 6) list.Add(ticks);
        tail = list.Tail(1, 2, 3) + list.Tail();
        own = Own("ab", ticks % 6, 2) + this.Own("");

        int now = ticks;
        int Inner(params int[] v) => v.Length + now;
        local = Inner(1, 2) * 100 + Inner();
        var at = Pick.Sum(Vector3.up, new Vector3(ticks, 1f, 2f), Vector3.right * 2f);
        sum = (int)(at.x * 100f + at.y * 10f + at.z);
    }
}
