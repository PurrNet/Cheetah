using System.Collections.Generic;

// Long enough before the comparisons that a place in Ladder.cs is none in this file, and the other way round: the
// sort's parameters are named by what is there where the sort is, and the comparison's lines are read where they are.
public static class Orders
{
    public static int HighestFirst(int a, int b)
    {
        int highest = b.CompareTo(a);
        return highest;
    }
}

public class LowestFirst : IComparer<int>
{
    public int Compare(int a, int b) => a.CompareTo(b);
}
