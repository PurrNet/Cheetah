using System;
using System.Collections.Generic;

// A class of the game's own whose methods take a delegate of a value: one that gives nothing, one that gives an
// answer. Nothing calls `Each` and `Pair`
public class Bag
{
    public int hp;
    public List<int> ores = new List<int>();

    public void Each(Action<int> what)
    {
        foreach (var ore in ores) what(ore);
    }

    public void Pair(Action<int, int> what)
    {
        foreach (var ore in ores) what(ore, hp);
    }

    public int Best(Func<int, bool> fits)
    {
        foreach (var ore in ores) if (fits(ore)) return ore;
        return 0;
    }
}
