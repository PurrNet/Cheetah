using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

// What an array refuses. One with no length said is a list where the simulation keeps it, so what it refuses is
// what only an array of C#'s can say: two places for one array, more than three dimensions, an element changed through a parameter that is no `ref`, and
// .NET's own for an array that the simulation has nothing for.
[Serializable]
public class Stage
{
    public int weight;
    public void Add() { weight++; }
}

// A table of a class that is no simulated one is the match's only while nothing changes it
public static class Rates
{
    public static readonly Dictionary<int, int> By = new Dictionary<int, int> { { 1, 5 } }; // expect: PCS0020
}

public class Tiers : SimulatedIdentity
{
    public int[] costs;
    public int[] spare;
    public Stage[] stages;
    [Length(4)] public int[] lanes;
    // [Length] says how many, of one dimension
    [Length(0)] public int[] none; // expect: PCS0021
    [Length(4)] public int[,] sheet; // expect: PCS0021
    public int[,] cells, drawn;
    // More than three dimensions
    public int[,,,] deep; // expect: PCS0300
    public int total;

    [Simulate]
    void Tick()
    {
        // One array in two places: C# changes both through either, and the simulation's are two lists
        spare = costs; // expect: PCS0402
        drawn = cells; // expect: PCS0402
        // An element is found by the array's lengths, so the array is a place
        total += Drawn(3)[1, 1]; // expect: PCS0551
        total += cells.GetLength(total); // expect: PCS0551
        // Which object of the array one is
        total += Array.IndexOf(stages, stages[0]); // expect: PCS0535
        // .NET's own
        Array.BinarySearch(costs, 1); // expect: PCS0200
        Array.Resize(ref lanes, 8); // expect: PCS0200
        Fill(costs);
        Rates.By[2] = total;
        // One object twice in a new array, which C# changes through either: `Stage` is a class code changes
        stages[0].Add();
        Stage made = new Stage();
        stages = new[] { made, made }; // expect: PCS0534
    }

    // One whose length is said goes where no array of any length does
    [Simulate]
    void Lanes()
    {
        total += Sum(lanes); // expect: PCS0015
        total += (total > 3 ? lanes : costs)[0]; // expect: PCS0015
        total += Kept()[1];
        lanes = costs; // expect: PCS0015
    }

    int[] Kept() => lanes; // expect: PCS0015

    // An element changed through a parameter: the caller's, as in C# (the parameter is `mut`, the caller's own)
    static void Fill(int[] values)
    {
        values[0] = 1;
    }

    static int Sum(int[] values) => values.Length;
    static int[,] Drawn(int n) => new int[n, n];
}
