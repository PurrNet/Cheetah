// Arrays handed to methods, made in them and returned, and .NET's own for one: `Array.Resize`, `Array.IndexOf`,
// `Array.Empty<T>()` and `Clone()`.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

public class Yard : SimulatedIdentity
{
    public int[] costs = { 10, 20, 30 };
    public int[] spare;
    public int[] kept;
    public int[] blank = { 7 };
    public int[] fresh = { 5, 6 };
    public string[] names;
    public int total;

    [On<Events.EarlySpawned>]
    void OnEarlySpawned(Events.EarlySpawned e)
    {
        spare = new int[costs.Length];
        names = new[] { "a", "b" };
        kept = Array.Empty<int>();
    }

    [Simulate] public void OnTick()
    {
        // `ref` is the caller's array, changed where it is
        Fill(ref costs);
        Bump(ref spare, 2);
        total += Total(costs);
        Array.Resize(ref spare, spare.Length + 1);
        total += Array.IndexOf(costs, 20);
        names[0] = names[1] + "c";
        // A copy is its own
        int[] copy = (int[])costs.Clone();
        copy[1] = 99;
        total += copy[1];
        // A new array where the old one was, in a statement that is no block
        if (costs.Length > 2)
            costs = new int[2];
        for (int i = 0; i < costs.Length; i++)
            costs[i] += i;
        // A length worked out as the code runs
        var grown = new int[total % 5];
        total += grown.Length;
        // Written out and handed whole: a list
        int[] pair = { 3, 4 };
        total += Total(pair);
        kept = Double(costs);
        blank = Zeros(total % 4);
        Remake(ref fresh, total % 7);
    }

    // The caller's array made anew through `ref`
    static void Remake(ref int[] values, int length)
    {
        values = new int[length];
    }

    // An array made with its length where it is returned
    static int[] Zeros(int count)
    {
        if (count > 8)
            return new int[8];
        return Blank(count);
    }

    static int[] Blank(int count) => new int[count];

    static void Fill(ref int[] values)
    {
        values[0] = 1;
    }

    static void Bump(ref int[] values, int by)
    {
        for (int i = 0; i < values.Length; i++)
            values[i] += by;
    }

    static int Total(int[] values)
    {
        int sum = 0;
        foreach (int value in values)
            sum += value;
        return sum;
    }

    static int[] Double(int[] values)
    {
        var doubled = new int[values.Length];
        for (int i = 0; i < values.Length; i++)
            doubled[i] = values[i] * 2;
        return doubled;
    }
}
