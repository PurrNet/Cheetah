using System;
using System.Collections.Generic;

public struct Bag
{
    public List<int> gems;

    public static int CountOf<T>(List<T> list) => list.Count;
    public static T Smaller<T>(T a, T b) where T : IComparable<T> => a.CompareTo(b) < 0 ? a : b;
}
