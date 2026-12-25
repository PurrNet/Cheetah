using System;
using System.Collections.Generic;
using PurrNet.Cheetah;

// Local functions that use the class: its fields read and changed, its methods, `this`, with what they read of the
// method and what they change of it, one that calls another, itself, one with a default and a named argument
public class Within : SimulatedIdentity
{
    public int ticks, power = 3, twice, spent, called, walked, summed, filled, kept, worth, block, optional;
    public bool ready;
    List<int> bag = new();
    int[] cells = new int[12];
    Loot loot = new() { weight = 3, price = 4 };

    int Boost(int by) => power + by;
    static int Half(int n) => n / 2;

    [Simulate]
    void Step()
    {
        ticks++;
        int Twice(int a) => a * power;
        twice = Twice(ticks) + Twice(2);

        int total = ticks % 6;
        var found = new List<int>();
        void Spend(int cost)
        {
            if (total < cost) return;
            total -= cost;
            spent += cost;
            found.Add(cost);
            bag.Add(total);
        }
        Spend(2);
        Spend(1);
        summed += total * 10 + found.Count;
        if (bag.Count > 9) bag.Clear();

        int Called(int n)
        {
            called++;
            return Boost(n) + this.power + Half(n);
        }
        int Both(int n) => Called(n) + Twice(n);
        kept = Both(ticks);

        for (int i = 0; i < cells.Length; i++) cells[i] = (i * 7 + ticks) % 3;
        int steps = 0;
        void Fill(int at)
        {
            if (at < 0 || at >= cells.Length || cells[at] == 2) return;
            cells[at] = 2;
            steps++;
            filled++;
            Fill(at - 1);
            Fill(at + 1);
        }
        Fill(ticks % 12);
        walked += steps;

        int Paid(int a, int b = 5, bool more = false) => a * 100 + b * power + (more ? 1 : 0) + total;
        optional = Paid(1) + Paid(2, more: true) + Paid(b: 3, a: 1);
        ready = Ready();
        worth = loot.Worth(ticks);
        loot.weight = ticks % 7;
        power = 3 + ticks % 4;
        Nested(ticks);

        bool Ready() => power > 4 && spent > total;
    }

    void Nested(int by)
    {
        if (by % 2 == 0)
        {
            int left = by;
            int Take() { left--; return left + power; }
            block += Take() + Take() + left;
        }
        else
        {
            int left = 100;
            int Take() => left + spent;
            block -= Take();
        }
    }
}
