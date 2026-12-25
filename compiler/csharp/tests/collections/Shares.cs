// The collections rules: C#'s lists, maps and sets are shared references; Purr's are values. Each line that would
// mean something else in Purr is refused, with the copy as the fix.

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Bag : IComponent
{
    public List<int> items;
    public List<int> spare;
}

public struct Pair
{
    public List<int> items;
}

public struct Holder : ISingleton
{
    public Pair pair;
}

public static class Shares
{
    [Simulate]
    static void Borrow(ref Bag bag)
    {
        var items = bag.items;
        items.Add(1);
    }

    [Simulate]
    static void Repoint(ref Bag bag)
    {
        var items = bag.items; // expect: PCS0400
        items = bag.spare;
    }

    [Simulate]
    static void Share(ref Bag bag)
    {
        bag.spare = bag.items; // expect: PCS0402
        bag.spare = new List<int>(bag.items);
    }

    [Simulate]
    static void ThroughCopy(ref Holder holder)
    {
        var copy = holder.pair;
        copy.items.Add(2); // expect: PCS0401
    }
}
