using System.Collections.Generic;
using PurrNet.Cheetah;

// A value made the first time its key is met, each way it is written, and one kept by number
public class Accounts : SimulatedIdentity
{
    Dictionary<int, Stock> byId = new Dictionary<int, Stock>();
    public int ticks, state, met, late, removed, sum;

    [Simulate]
    void Tick()
    {
        ticks++;
        state = (state * 1103 + 12345) % 65536;
        int id = state % 6;

        if (!byId.TryGetValue(id, out var account))
        {
            account = new Stock { label = "n" + id };
            account.count = 3;
            byId[id] = account;
            met++;
        }
        account.count++;
        account.prices.Add(ticks);

        int other = (id + 1) % 6;
        if (!byId.TryGetValue(other, out var second)) byId[other] = second = new Stock();
        second.Sell(2);

        int third = state % 4;
        if (!byId.TryGetValue(third, out var added))
        {
            added = new Stock { sold = 1 };
            byId.Add(third, added);
        }
        added.sold += 2;

        if (byId.TryGetValue(5, out var last))
        {
            last.count += 4;
            if (last.count > 25) { byId.Remove(5); removed++; }
        }
        if (byId.ContainsKey(2)) byId[2].label += ".";
        if (byId.TryGetValue(2, out var read) && read.label.Length > 5) { late = late * 3 + read.count; read.label = ""; }

        sum = 0;
        for (int i = 0; i < 6; i++)
            if (byId.TryGetValue(i, out var each)) sum = sum * 3 + each.count + each.sold * 2 + each.prices.Count + each.label.Length;
    }
}
