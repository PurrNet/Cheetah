using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

// A struct's properties, with a local that changes in a `get` and in a `set`
[Serializable]
public struct Pouch
{
    public int copper, silver;

    public int Worth
    {
        get
        {
            int worth = 0;
            for (int i = 0; i < silver; i++) worth += 10;
            return worth + copper;
        }
        set
        {
            int left = value;
            silver = 0;
            while (left >= 10)
            {
                left -= 10;
                silver++;
            }
            copper = left;
        }
    }

    public int Half { get => Worth / 2; set => Worth = value * 2; }
}

// Properties hold the code a method can: a local that changes, LINQ after `=>`, a loop in a `set`. The class's own are in
// its other file, Purse.Sums.cs, which doesn't name its base again.
public partial class Purse : SimulatedIdentity
{
    public int ticks;
    public int total, most, many, worth, spent;
    public bool rich, allSmall;
    List<int> coins = new List<int>();
    Pouch pouch;

    [Simulate]
    void Fill()
    {
        ticks++;
        coins.Add(ticks * 7 % 10);
        coins.Add(ticks % 4);
        total = Total;
        most = Most;
        many = Many;
        rich = Rich;
        allSmall = AllSmall;
        if (rich) Total = total / 2;
        spent = total - Total;
        pouch.Worth = total + ticks;
        worth = pouch.Worth * 1000 + pouch.silver * 100 + pouch.copper;
        pouch.Half += 3;
        worth += pouch.Half;
    }
}
