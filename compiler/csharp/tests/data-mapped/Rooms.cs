using System.Collections.Generic;
using System.Linq;
using PurrNet.Cheetah;

// A dictionary of lists and of sets: each list is changed where it is, and an object in one too
public class Rooms : SimulatedIdentity
{
    Dictionary<int, List<Stock>> shelves = new Dictionary<int, List<Stock>>
    {
        [1] = new List<Stock> { new Stock { count = 3 }, new Stock { count = 8 } }, [4] = new List<Stock> { new Stock { count = 1 } },
    };
    Dictionary<string, List<int>> scores = new Dictionary<string, List<int>> { ["red"] = new List<int> { 1 }, ["blue"] = new List<int>() };
    Dictionary<int, HashSet<int>> seen = new Dictionary<int, HashSet<int>> { [0] = new HashSet<int>(), [1] = new HashSet<int>() };
    public int ticks, objects, numbers, cut, sets;

    [Simulate]
    void Tick()
    {
        ticks++;
        shelves[1][0].count += 2; // expect: PCS0918
        shelves[1][1].label = "s" + ticks;
        if (shelves.TryGetValue(4, out var shelf)) { shelf[0].count++; if (shelf.Count < 4) shelf.Add(new Stock { count = ticks }); }
        foreach (var pair in shelves) foreach (var stock in pair.Value) if (stock.count > 12) stock.count -= pair.Key * 5;
        foreach (var each in shelves.Values) each[each.Count - 1].Sell(ticks % 3);
        objects = 0;
        foreach (var pair in shelves) objects = objects * 5 + pair.Value.Sum(s => s.count + s.sold * 2 + s.label.Length);

        foreach (var pair in scores) pair.Value.Add(ticks % 5 + pair.Key.Length);
        foreach (var (team, list) in scores) if (list.Count > 5) list.RemoveAll(s => s % 2 == team.Length % 2);
        foreach (var list in scores.Values) { if (list.Count > 8) { list.Clear(); cut++; } else list[0]++; }
        numbers = 0;
        foreach (var pair in scores) numbers = numbers * 7 + pair.Value.Sum() + pair.Value.Count;

        foreach (var pair in seen) { pair.Value.Add(ticks * (pair.Key + 1) % 7); if (pair.Value.Count == 6) pair.Value.Clear(); }
        sets = seen[0].Count * 10 + seen[1].Count;
    }
}
