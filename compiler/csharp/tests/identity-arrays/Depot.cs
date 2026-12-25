// Arrays of what the simulation keeps its own way: a class of the game's data that code changes, references to
// other objects, arrays in an array, and an array that is a table of the code's.

using System;
using System.Collections.Generic;
using PurrNet.Cheetah;
using UnityEngine;

[Serializable]
public class Bin
{
    public int count;
    public string label = "bin";
    public int[] sizes = { 1, 2 };
}

public class Depot : SimulatedIdentity
{
    static readonly int[] Table = { 3, 5, 8 };

    public Bin[] bins;
    public Depot[] neighbours;
    public GameObject[] crates;
    public int[][] rows;
    public List<int> list = new List<int>();
    public int[] costs = { 1, 2, 3 };
    public int[] spare = { 7 };
    public int total;
    public Depot next;

    [Simulate] public void OnTick()
    {
        if (bins.Length == 0) return;
        // A class in an array is the object itself: changed where the array keeps it, by an index, through a
        // local that names it and in a loop
        bins[0].count++;
        bins[0].label = "first";
        Bin bin = bins[bins.Length - 1];
        bin.count += 2;
        bin.sizes[0] += 5;
        foreach (Bin each in bins)
            each.count++;
        // Arrays of such a class made here, in each of C#'s spellings: each is its place's own
        Bin[] own = { new Bin { count = 9 } };
        own[0].count++;
        total += own[0].count - 10;
        if (total > 1000)
            bins = new Bin[] { new Bin { count = 1 }, new Bin() };
        if (total > 2000)
            bins = new[] { new Bin { count = 2 } };
        // ...and one written with its elements alone is the method's own until it is kept
        if (total > 3000)
            bins = own;
        // References: read through, and changed through
        foreach (Depot other in neighbours)
            total += other.total; // expect: PCS0902 PCS0938
        if (neighbours.Length > 0) // expect: PCS0906
            neighbours[0].total += 3; // expect: PCS0938
        // (a GameObject says no class, so the hint that this asks of another entity is said where the schedule gives
        // it as the method's reason, which here is the change above)
        foreach (GameObject crate in crates)
            total += crate.GetComponent<Depot>() != null ? 1 : 0;
        total += Table[total % Table.Length];
        // Rows of their own lengths
        total += rows.Length > 0 ? rows[0].Length : 0;
        if (rows.Length > 1)
            rows[1][0] += 1;
        // A list as an array is a copy; a local given an array that is kept is a name for it
        int[] made = list.ToArray();
        total += made.Length;
        int[] alias = costs;
        alias[0] += 4;
        // Another object's array made anew, in a statement of its own: nothing is made where there is no other
        next.spare = new int[costs.Length]; // expect: PCS0906 PCS0938
        total += Pick().Length;
        // ...and under what is asked of the other object
        if (next != null && next.costs.Length == 3) // expect: PCS0906
            next.costs = new int[2];
    }

    int[] Pick() => costs;
}
