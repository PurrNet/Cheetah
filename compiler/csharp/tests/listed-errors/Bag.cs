// C# 12's collection expressions in places the simulation has no collection for, and what each is told to write

using System;
using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

public class Bag : SimulatedIdentity
{
    public int total;
    public List<int> items = [];

    static int Sum(ReadOnlySpan<int> values) // expect: PCS0300
    {
        int sum = 0;
        foreach (int v in values) sum += v;
        return sum;
    }

    [Simulate]
    void Fill()
    {
        total = Sum([1, 2]); // expect: PCS0102
        SortedSet<int> sorted = [..items]; // expect: PCS0300 PCS0102
        foreach (int i in sorted) total += i;
        List<int> picked = total switch { 0 => [..items, 1], _ => [] }; // expect: PCS0916
        total += picked.Count;
    }
}
