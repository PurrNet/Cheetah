// Lists made where they're read. Purr's `[...]` takes its type from where it goes: a parameter gives it one, and a
// loop gives it none, so a loop's list is a local of the loop's own first, in a block that ends with the loop.

using System.Collections.Generic;
using PurrNet.Cheetah;

public struct Tally : ISingleton
{
    public int sum;
    public int pairs;
    public int most;
    public List<int> kept;
}

public struct Main : IScene { }

public static class MadeLists
{
    [Simulate]
    static void Count(ref Tally tally)
    {
        tally.sum = 0;
        foreach (var i in new List<int> { 0, 1, 2 })
            tally.sum += i;

        // A copy is a list of its own: the loop goes through what `kept` held, whatever it adds to `kept`
        foreach (int was in new List<int>(tally.kept))
        {
            if (was > 0) tally.kept.Add(was - 1);
        }

        // A name the code has already is left alone: this loop's list gets a number
        var jItems = 3;
        foreach (var j in new HashSet<int> { 4, 5 })
            tally.pairs += j * jItems;

        if (tally.sum > 0)
            foreach (var step in (new List<int> { 1, 2, 3 }))
                tally.most = Most(new List<int> { step, tally.most });
    }

    static int Most(List<int> values)
    {
        var most = 0;
        foreach (var value in values)
            if (value > most) most = value;
        return most;
    }
}
